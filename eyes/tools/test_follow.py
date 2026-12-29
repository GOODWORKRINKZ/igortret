"""Мостик камера → экран: дальше идёт только целая строка камеры."""

import follow


class _Port:
    def __init__(self, *lines):
        self.lines, self.written = list(lines), []

    def readline(self):
        return self.lines.pop(0) if self.lines else b""

    def reset_input_buffer(self):
        pass

    def write(self, data):
        self.written.append(data)


def _clock(step=0.1):
    now = [0.0]

    def tick():
        now[0] += step
        return now[0]

    return tick


def _line(text: str) -> bytes:
    raw = text.encode()
    return raw + b"*%02X" % (sum(raw) & 0xFF)


def test_the_examples_of_the_protocol_are_reports():
    # include/EyesProtocol.h
    for line in (b"P -0.42 0.10 0.31*22", b"N*4E", b"H 1*99"):
        assert follow.is_report(line), line


def test_health_messages_and_broken_lines_are_not():
    for line in (b"", b"Eyes: valid frames; UART link active.", b"N*4F", b"P -0.42 0.10*22", b"42 0.10 0.31*22", b'{"face":true}'):
        assert not follow.is_report(line), line


def test_only_reports_reach_the_display_and_only_changes_are_told():
    person, said = _line("P 0.10 -0.20 0.05"), []
    camera = _Port(b"Eyes: sensor 0x3660 ready.\r\n", b"H 1*99\r\n", b"N*4E\n", b"N*4E\n", person + b"\n", person[:-1] + b"\n", person + b"\n")
    display = _Port()
    told = follow.follow(camera, display, seconds=3, say=said.append, clock=_clock())
    assert display.written == [b"H 1*99\n", b"N*4E\n", b"N*4E\n", person + b"\n", person + b"\n"]
    assert told == {"P": 2, "N": 2, "H": 1, "not a report": 2}
    assert [line.split(" ", 1)[1] for line in said] == ["камера включилась", "никого", "вижу человека"]


def test_tuning_numbers_are_printed_on_request_and_never_sent():
    numbers = b"# light 41/255, coarse best 0.30 (2 found)"
    for asked, expected in ((False, []), (True, ["light 41/255, coarse best 0.30 (2 found)"])):
        said, display = [], _Port()
        follow.follow(_Port(numbers + b"\n"), display, seconds=1, say=said.append, clock=_clock(), tuning=asked)
        assert [line.split(" ", 1)[1] for line in said] == expected
        assert not display.written


def test_a_silent_camera_is_named():
    said = []
    follow.follow(_Port(b"N*4E\n"), _Port(), seconds=30, say=said.append, clock=_clock(0.5))
    assert [line.split(" ", 1)[1] for line in said] == ["никого", "камера молчит"]
