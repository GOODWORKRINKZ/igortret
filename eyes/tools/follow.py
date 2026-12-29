"""Провод от камеры к экрану, пока обе платы сидят на USB одного компьютера.

    python eyes/tools/follow.py --camera COM28 --display COM27

Камера — со сборкой igortret-s3-ov3660-usb: она повторяет в USB строки для экрана (H, N, P). Здесь они проверяются по
сумме и уходят экрану как есть. Снимков камера не передаёт, координаты никуда не записываются: печатаются только
перемены — «вижу человека», «никого», «камера молчит». Остановить — Ctrl+C.
"""

from __future__ import annotations

import argparse
import re
import sys
import time

LINE = re.compile(rb"(?:H \d+|N|P -?\d+\.\d+ -?\d+\.\d+ \d+\.\d+)\*([0-9A-F]{2})")
SILENCE_S = 10.0  # столько же ждёт сам экран, прежде чем решить, что камеры нет


def is_report(line: bytes) -> bool:
    """Целая строка камеры: известный вид и верная сумма. Сообщения о состоянии и обрывки сюда не проходят."""
    found = LINE.fullmatch(line)
    return bool(found) and int(found.group(1), 16) == sum(line[:-3]) & 0xFF


def state_of(line: bytes) -> str:
    return {b"P": "вижу человека", b"N": "никого", b"H": "камера включилась"}[line[:1]]


def open_port(name: str):
    """Порт без сброса платы: DTR и RTS не трогаем."""
    import serial

    port = serial.Serial()
    port.port, port.baudrate, port.timeout, port.write_timeout = name, 115200, 0.5, 1.0
    port.dtr = False
    port.rts = False
    port.open()
    port.reset_input_buffer()
    return port


def follow(camera, display, seconds: float, say=print, clock=time.monotonic, tuning: bool = False) -> dict:
    """Передавать строки, пока не выйдет время (0 — пока не остановят). Вернуть, сколько чего прошло."""
    told = {"P": 0, "N": 0, "H": 0, "not a report": 0}
    shown, heard, until = "", clock(), clock() + seconds if seconds else None
    while until is None or clock() < until:
        line = camera.readline().strip()
        display.reset_input_buffer()  # экран пишет своё; отвечать на строки камеры он не станет
        if is_report(line):
            display.write(line + b"\n")
            told[line[:1].decode()] += 1
            heard, state = clock(), state_of(line)
        elif clock() - heard > SILENCE_S:
            state = "камера молчит"
        else:
            told["not a report"] += bool(line)
            if tuning and line.startswith(b"# "):
                say(f"{time.strftime('%H:%M:%S')} {line[2:].decode('ascii', 'replace')}")
            continue
        if state != shown:
            say(f"{time.strftime('%H:%M:%S')} {state}")
            shown = state
    return told


def main() -> int:
    options = argparse.ArgumentParser(description="Передать строки камеры экрану по USB.")
    options.add_argument("--camera", required=True, help="порт ESP32-S3 с камерой")
    options.add_argument("--display", required=True, help="порт ESP32 экрана")
    options.add_argument("--seconds", type=float, default=0, help="сколько работать; 0 — до Ctrl+C")
    options.add_argument("--tuning", action="store_true", help="печатать и числа для настройки: свет, уверенность, время")
    chosen = options.parse_args()
    if chosen.camera == chosen.display:
        options.error("камера и экран — разные порты")
    sys.stdout.reconfigure(encoding="utf-8", line_buffering=True)
    with open_port(chosen.camera) as camera, open_port(chosen.display) as display:
        try:
            print("передано:", follow(camera, display, chosen.seconds, tuning=chosen.tuning))
        except KeyboardInterrupt:
            print("остановлено")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
