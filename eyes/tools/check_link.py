"""Read-only operator check for the display side of the Igortret eyes link (Python 3.8+)."""

import argparse
from dataclasses import dataclass
import http.client
import json
import sys
import time
from urllib.parse import urlsplit


class NotConfirmed(Exception):
    """Do not interpret an inconclusive check as a failure of the camera itself."""


@dataclass(frozen=True)
class Sample:
    eyes: bool
    sees: bool
    uptime: int
    revision: int


# The display remembers a person for 1.8 s and the camera for 10 s (face/Face.h).
# In particular, a disconnected camera can briefly look just like an empty room.
STEPS = (
    (False, 2.5, "Оставьте поле зрения камеры пустым. Жду связь и пустой кадр."),
    (True, 2.5, "Теперь войдите в кадр и останьтесь перед камерой."),
    (False, 11.0, "Выйдите из кадра. Камеру не отключайте: проверяю, что связь сохраняется."),
)
POLL_SECONDS = 0.5
MAX_GAP = 1.8
STATUS_LIMIT = 32 * 1024


def endpoint(value):
    """One operator-supplied host (optionally :port); no URLs, discovery or redirects."""
    invalid = argparse.ArgumentTypeError("Нужен один адрес HOST[:PORT], без схемы, пути и учётных данных.")
    if not value or any(char.isspace() or char in '/\\?#@%' for char in value) or value.endswith(':'):
        raise invalid
    try:
        address = urlsplit('//' + value)
        host = address.hostname
        port = address.port
    except ValueError:
        raise invalid from None
    if not host or port == 0:
        raise invalid
    return host, 80 if port is None else port


def decode_status(payload):
    def count(value):
        return type(value) is int and 0 <= value <= 0xffffffff

    if not isinstance(payload, dict) or payload.get('product') != 'igortret':
        raise NotConfirmed("Указанный узел не подтвердил, что он Игортрет.")
    if (payload.get('canvasWidth'), payload.get('canvasHeight')) != (64, 64):
        raise NotConfirmed("Ожидался экран Игортрета 64×64.")
    guest = payload.get('guest')
    power = payload.get('power')
    if not isinstance(guest, dict) or not isinstance(power, dict):
        raise NotConfirmed("В статусе нет данных экрана или питания.")
    if (power.get('on') is not True or payload.get('streaming') is not False or
            guest.get('onScreen') is not True or guest.get('showing') != 'face' or
            guest.get('checking') is not False or guest.get('playing') is not False):
        raise NotConfirmed("Экран выключен, занят или не показывает обычное лицо. Ничего не переключаю.")
    eyes = guest.get('eyes')
    sees = guest.get('sees')
    uptime = payload.get('uptimeSeconds')
    revision = guest.get('revision')
    if type(eyes) is not bool or type(sees) is not bool or not count(uptime) or not count(revision):
        raise NotConfirmed("В статусе не хватает корректных eyes, sees, uptimeSeconds или revision.")
    if sees and not eyes:
        raise NotConfirmed("Статус противоречив: лицо отмечено без связи с камерой.")
    return Sample(eyes, sees, uptime, revision)


def read_display(address):
    host, port = address
    connection = http.client.HTTPConnection(host, port, timeout=1.5)
    try:
        connection.request('GET', '/api/status', headers={'Cache-Control': 'no-cache', 'Connection': 'close'})
        response = connection.getresponse()
        if response.status != 200:
            raise NotConfirmed(f"Статус рамки недоступен: HTTP {response.status}.")
        data = response.read(STATUS_LIMIT + 1)
        if len(data) > STATUS_LIMIT:
            raise NotConfirmed("Получен неожиданный по размеру ответ.")
        return decode_status(json.loads(data))
    except (OSError, http.client.HTTPException):
        raise NotConfirmed("Не удалось прочитать статус по сети. Проверьте адрес и доступность рамки.") from None
    except (ValueError, UnicodeError, RecursionError):
        raise NotConfirmed("Рамка не вернула ожидаемый JSON-статус.") from None
    finally:
        connection.close()


def run_check(read, *, phase_timeout=60, clock=time.monotonic, pause=time.sleep, announce=print):
    index = 0
    started = clock()
    previous_time = None
    first_time = None
    first = None
    previous = None
    linked = False
    matching_since = None
    announce(STEPS[0][2])
    while True:
        sample = read()
        now = clock()
        if now - started >= phase_timeout:
            raise NotConfirmed(f"Шаг {index + 1}/3: ожидаемое состояние не удержалось за отведённое время.")
        if previous_time is not None and (now < previous_time or now - previous_time > MAX_GAP):
            raise NotConfirmed("Слишком большой перерыв между опросами для непрерывной проверки.")
        if first is None:
            first, first_time = sample, now
        if (sample.revision != first.revision or (previous is not None and sample.uptime < previous.uptime) or
                abs((sample.uptime - first.uptime) - (now - first_time)) > 2.0):
            raise NotConfirmed("Изменился сеанс экрана либо его счётчик времени не соответствует ходу проверки.")
        previous, previous_time = sample, now
        if linked and not sample.eyes:
            raise NotConfirmed("Рамка перестала получать сообщения камеры (eyes=false). Это не пустой кадр.")
        linked |= sample.eyes
        expected, duration, _ = STEPS[index]
        if not sample.eyes or sample.sees != expected:
            matching_since = None
        else:
            if matching_since is None:
                matching_since = now
            if now - matching_since >= duration:
                index += 1
                if index == len(STEPS):
                    return
                started, matching_since = now, None
                announce(STEPS[index][2])
        pause(POLL_SECONDS)


def main(argv=None):
    parser = argparse.ArgumentParser(description="Проверить три состояния глаз по статусу рамки, ничего не переключая.")
    parser.add_argument('--on-device', action='store_true', required=True, help='явно начать проверку на устройстве')
    parser.add_argument('--host', type=endpoint, required=True, metavar='HOST[:PORT]', help='известный адрес именно экрана')
    options = parser.parse_args(argv)
    try:
        run_check(lambda: read_display(options.host), announce=lambda message: print(message, flush=True))
    except NotConfirmed as error:
        print('НЕ ПОДТВЕРЖДЕНО:', error, file=sys.stderr)
        return 1
    except KeyboardInterrupt:
        print('Проверка прервана.', file=sys.stderr)
        return 130
    print('Подтверждено по статусу: пусто → лицо появилось → пусто, камера осталась на связи.')
    print('Направление взгляда нужно проверить глазами. Снимки и координаты не запрашивались.')
    return 0


if __name__ == '__main__':
    sys.exit(main())
