"""Functional checks use virtual time and, for HTTP, only an ephemeral loopback server."""

import argparse
from contextlib import contextmanager, redirect_stderr, redirect_stdout
from http.server import BaseHTTPRequestHandler, HTTPServer
import io
import json
import threading
import unittest
from unittest.mock import patch

import check_link as link


class VirtualClock:
    def __init__(self):
        self.t = 0.0

    def now(self):
        return self.t

    def sleep(self, seconds):
        self.t += seconds


def reported(t, *, eyes=True, sees=None, revision=17, uptime=None):
    if sees is None:
        sees = 3 <= t < 7
    return link.Sample(eyes, sees, int(120 + t) if uptime is None else uptime, revision)


def json_status(sample):
    return {
        'product': 'igortret', 'canvasWidth': 64, 'canvasHeight': 64,
        'power': {'on': True}, 'streaming': False, 'uptimeSeconds': sample.uptime,
        'guest': {'onScreen': True, 'showing': 'face', 'checking': False, 'playing': False,
                  'eyes': sample.eyes, 'sees': sample.sees, 'revision': sample.revision},
    }


@contextmanager
def fixture_server(reply):
    calls = []

    class Handler(BaseHTTPRequestHandler):
        def do_GET(self):
            calls.append((self.command, self.path))
            status, body = reply()
            self.send_response(status)
            self.send_header('Content-Type', 'application/json')
            self.send_header('Content-Length', str(len(body)))
            self.end_headers()
            self.wfile.write(body)

        def log_message(self, *_):
            pass

    with HTTPServer(('127.0.0.1', 0), Handler) as server:
        worker = threading.Thread(target=server.serve_forever, kwargs={'poll_interval': 0.01})
        worker.start()
        try:
            yield server.server_address, calls
        finally:
            server.shutdown()
            worker.join()


class ProtocolTests(unittest.TestCase):
    def test_every_request_on_the_success_path_is_a_get_of_the_display_status(self):
        clock = VirtualClock()
        prompts = []

        def snapshot():
            payload = json_status(reported(clock.t))
            payload['extra'] = 'unrelated fixture field'
            return 200, json.dumps(payload).encode('utf-8')

        with fixture_server(snapshot) as (address, calls):
            link.run_check(lambda: link.read_display(address), clock=clock.now, pause=clock.sleep,
                           announce=lambda prompt: prompts.append((clock.t, prompt)))
        self.assertEqual([p[1] for p in prompts], [step[2] for step in link.STEPS])
        self.assertEqual([p[0] for p in prompts], [0, 2.5, 5.5])
        self.assertEqual(clock.t, 18)
        self.assertGreater(len(calls), 3)
        self.assertEqual(set(calls), {('GET', '/api/status')})

    def test_unplugging_at_departure_cannot_pass_as_an_empty_room(self):
        # One last P at t=6. The two firmware timeouts leave a tempting false empty period.
        clock = VirtualClock()
        with self.assertRaisesRegex(link.NotConfirmed, 'eyes=false'):
            link.run_check(lambda: reported(clock.t, eyes=clock.t < 16, sees=3 <= clock.t < 7.8),
                           clock=clock.now, pause=clock.sleep, announce=lambda _: None)
        self.assertEqual(clock.t, 16)

    def test_one_remembered_detection_cannot_complete_the_presence_step(self):
        clock = VirtualClock()
        with self.assertRaisesRegex(link.NotConfirmed, 'Шаг 2/3'):
            link.run_check(lambda: reported(clock.t, sees=3 <= clock.t < 4.8), phase_timeout=12,
                           clock=clock.now, pause=clock.sleep, announce=lambda _: None)

    def test_a_late_positive_resets_the_empty_hold_time(self):
        clock = VirtualClock()
        link.run_check(lambda: reported(clock.t, sees=(3 <= clock.t < 7 or clock.t == 15)),
                       clock=clock.now, pause=clock.sleep, announce=lambda _: None)
        self.assertEqual(clock.t, 26.5)

    def test_an_absent_camera_times_out_at_step_one(self):
        clock = VirtualClock()
        with self.assertRaisesRegex(link.NotConfirmed, 'Шаг 1/3'):
            link.run_check(lambda: reported(clock.t, eyes=False, sees=False), phase_timeout=4,
                           clock=clock.now, pause=clock.sleep, announce=lambda _: None)

    def test_new_command_reboot_or_frozen_status_invalidates_the_run(self):
        cases = (
            lambda t: reported(t, revision=18 if t >= 5 else 17),
            lambda t: reported(t, uptime=0 if t >= 5 else int(120 + t)),
            lambda t: reported(t, uptime=120),
        )
        for sample in cases:
            with self.subTest(case=sample):
                clock = VirtualClock()
                with self.assertRaisesRegex(link.NotConfirmed, 'сеанс экрана'):
                    link.run_check(lambda: sample(clock.t), clock=clock.now, pause=clock.sleep, announce=lambda _: None)

    def test_a_polling_gap_cannot_be_counted_as_observation(self):
        clock = VirtualClock()

        def interrupted(seconds):
            clock.sleep(4 if clock.t == 4 else seconds)

        with self.assertRaisesRegex(link.NotConfirmed, 'перерыв'):
            link.run_check(lambda: reported(clock.t), clock=clock.now, pause=interrupted, announce=lambda _: None)

    def test_wrong_product_occupied_screen_and_incomplete_telemetry_are_inconclusive(self):
        modifications = (
            ('product', 'mylamp'), ('canvasHeight', 32), ('streaming', True), ('power', {'on': False}),
            ('guest.showing', 'text'), ('guest.onScreen', False), ('guest.checking', True), ('guest.playing', True),
            ('guest.sees', 'false'), ('guest.eyes', None), ('guest.revision', True), ('uptimeSeconds', -1),
        )
        for field, value in modifications:
            with self.subTest(field=field):
                data = json_status(reported(0))
                if field.startswith('guest.'):
                    data['guest'][field[6:]] = value
                else:
                    data[field] = value
                with self.assertRaises(link.NotConfirmed):
                    link.decode_status(data)
        with self.assertRaisesRegex(link.NotConfirmed, 'противоречив'):
            link.decode_status(json_status(reported(0, eyes=False, sees=True)))

    def test_bad_http_replies_are_not_printed_or_followed(self):
        for code, raw in ((302, b''), (503, b'not shown'), (200, b'not shown'), (200, b'x' * (link.STATUS_LIMIT + 1))):
            with self.subTest(code=code, length=len(raw)):
                with fixture_server(lambda: (code, raw)) as (address, requests):
                    with self.assertRaises(link.NotConfirmed) as caught:
                        link.read_display(address)
                self.assertEqual(requests, [('GET', '/api/status')])
                self.assertNotIn('not shown', str(caught.exception))

    def test_only_one_explicit_device_is_accepted_and_the_cli_requires_opt_in(self):
        self.assertEqual(link.endpoint('igortret.local'), ('igortret.local', 80))
        self.assertEqual(link.endpoint('[::1]:9000'), ('::1', 9000))
        for invalid in ('', 'http://igortret.local', 'screen.local/path', 'a,b c', 'user@screen', 'screen:0', 'screen:70000'):
            with self.subTest(invalid=invalid), self.assertRaises(argparse.ArgumentTypeError):
                link.endpoint(invalid)
        with patch.object(link, 'read_display') as read, redirect_stderr(io.StringIO()), self.assertRaises(SystemExit) as err:
            link.main(['--host', 'igortret.local'])
        self.assertEqual(err.exception.code, 2)
        read.assert_not_called()

    def test_cli_exit_code_distinguishes_an_inconclusive_check_from_success(self):
        argv = ['--host', 'igortret.local', '--on-device']
        with redirect_stdout(io.StringIO()), redirect_stderr(io.StringIO()):
            with patch.object(link, 'run_check', side_effect=link.NotConfirmed('no data')):
                self.assertEqual(link.main(argv), 1)
            with patch.object(link, 'run_check', return_value=None):
                self.assertEqual(link.main(argv), 0)
            with patch.object(link, 'run_check', side_effect=KeyboardInterrupt()):
                self.assertEqual(link.main(argv), 130)


if __name__ == '__main__':
    unittest.main()
