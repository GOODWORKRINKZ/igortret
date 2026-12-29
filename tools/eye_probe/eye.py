"""Глаз на рамку: снимок с камеры ESP32-S3 по USB-UART и команды экрану Игортрета.

    python eye.py snap out.jpg [size] [exposure] — снимок; size: QVGA, VGA, SVGA, XGA; exposure: auto или 0..1200
    python eye.py set "exposure 200" "gain 0"     — настройки камеры (живут на плате и после сброса)
    python eye.py info                            — что за сенсор и PSRAM
    python eye.py show "Привет" [секунд]          — текст на рамке (штатный POST /api/display)
    python eye.py face                            — вернуть лицо
    python eye.py frame out.png                   — кадр, который рамка сама отдаёт (GET /api/frame, 64×64)

Порт открывается без сброса платы (DTR и RTS не трогаем). Порт и адрес рамки — `EYE_PORT` (COM28) и `IGORTRET_URL`
(http://igortret.local).
"""

import json
import os
import sys
import time
import urllib.request
from pathlib import Path

import serial

PORT = os.environ.get("EYE_PORT", "COM28")
BAUD = 921600
FRAME = os.environ.get("IGORTRET_URL", "http://igortret.local").rstrip("/")


def open_port() -> serial.Serial:
    port = serial.Serial()
    port.port = PORT
    port.baudrate = BAUD
    port.timeout = 3
    port.dtr = False
    port.rts = False
    port.open()
    port.reset_input_buffer()
    return port


def command(port: serial.Serial, line: str) -> str:
    port.write((line + "\n").encode("ascii"))
    return port.readline().decode("utf-8", "replace").strip()


def ready(port: serial.Serial) -> None:
    """Открытие порта у CH343 бывает со сбросом платы: тогда ждём её «READY», иначе — сразу дальше."""
    port.write(b"info\n")
    deadline = time.monotonic() + 6
    while time.monotonic() < deadline:
        line = port.readline().decode("utf-8", "replace").strip()
        if line.startswith("INFO"):
            return
        if line == "READY":
            port.reset_input_buffer()
            return
    raise RuntimeError("камера не отвечает")


def snap(path: Path, size: str = "", exposure: str = "") -> dict:
    with open_port() as port:
        ready(port)
        if size:
            print("size:", command(port, f"size {size}"))
        if exposure:
            print("exposure:", command(port, f"exposure {exposure}"))
            time.sleep(0.3)
        port.timeout = 10  # в темноте сенсор удлиняет выдержку, а после смены размера пропускает кадры
        # Первый кадр лежал в буфере с прошлого раза, а после смены размера бывает битым (29.12, 02:10: полосы
        # вместо картинки, 66 КБ вместо 7) — его выбрасываем.
        grab(port)
        data, width, height, tail = grab(port)
    path.write_bytes(data)
    return {"bytes": len(data), "width": width, "height": height, "tail": tail}


def grab(port: serial.Serial) -> tuple:
    """Один кадр: JPEG, ширина, высота и что пришло после него."""
    port.write(b"snap\n")
    header = port.readline().decode("ascii", "replace").strip()
    while header and not header.startswith(("JPEG", "ERR")):
        header = port.readline().decode("ascii", "replace").strip()
    if not header.startswith("JPEG"):
        raise RuntimeError(f"камера ответила: {header!r}")
    _, length, width, height = header.split()
    data = port.read(int(length))
    if len(data) != int(length):
        raise RuntimeError(f"пришло {len(data)} из {length} байт")
    tail = (port.readline() + port.readline()).decode("ascii", "replace").strip()
    return data, int(width), int(height), tail


def frame_call(path: str, body: dict | None = None) -> dict:
    data = json.dumps(body, ensure_ascii=False).encode("utf-8") if body is not None else None
    request = urllib.request.Request(FRAME + path, data=data, method="POST" if data else "GET",
                                     headers={"Content-Type": "application/json"} if data else {})
    with urllib.request.urlopen(request, timeout=8) as answer:
        raw = answer.read()
    try:
        return json.loads(raw.decode("utf-8"))
    except ValueError:
        return {"bytes": len(raw), "raw": raw}


def main(argv: list) -> None:
    verb = argv[1] if len(argv) > 1 else "info"
    if verb == "info":
        with open_port() as port:
            print(command(port, "info"))
    elif verb == "set":
        with open_port() as port:
            ready(port)
            for setting in argv[2:]:
                print(setting, "→", command(port, setting))
    elif verb == "snap":
        print(snap(Path(argv[2]), *(argv[3:5])))
    elif verb == "show":
        seconds = int(argv[3]) if len(argv) > 3 else 20
        answer = frame_call("/api/display", {"text": argv[2], "seconds": seconds})
        print({key: answer.get(key) for key in ("showing", "left", "revision")})
    elif verb == "face":
        answer = frame_call("/api/display", {"face": True})
        print({key: answer.get(key) for key in ("showing", "left", "revision")})
    elif verb == "frame":
        from PIL import Image

        answer = frame_call("/api/frame")
        Image.frombytes("RGB", (64, 64), answer["raw"]).resize((256, 256), Image.NEAREST).save(argv[2])
        print("кадр рамки:", argv[2])
    else:
        raise SystemExit(__doc__)


if __name__ == "__main__":
    main(sys.argv)
