"""Прогнать сет снимков через детекторы глаз на самой плате и сравнить настройки.

    pio run -d eyes -e s3-replay -t upload --upload-port COM28
    python eyes/tools/replay.py --port COM28 --pictures D:/private/set --labels D:/private/set.json

Снимки — любые, что читает Pillow; на плату уходят 320x240. Разметка — JSON «имя файла: [x, y, ширина, высота]» в точках
320x240, или null, если лица нет; ею занимается любой детектор на компьютере или человек. Печатается таблица: масштаб
первого детектора, сколько лиц найдено, сколько лишних, время. Нужны pyserial и Pillow. Снимки людей в репозиторий не класть.
"""

from __future__ import annotations

import argparse
import json
import sys
import time
from pathlib import Path

SIZE = (320, 240)
FOUND, EXTRA = 0.3, 0.1  # пересечение рамок: с какого лицо найдено и до какого рамка лишняя


def rgb565(raw: bytes) -> bytes:
    """RGB по байту на цвет → RGB565, старший байт первым: так отдаёт сенсор."""
    out = bytearray(len(raw) // 3 * 2)
    for index in range(len(raw) // 3):
        red, green, blue = raw[index * 3 : index * 3 + 3]
        value = (red >> 3) << 11 | (green >> 2) << 5 | blue >> 3
        out[index * 2], out[index * 2 + 1] = value >> 8, value & 0xFF
    return bytes(out)


def answer_of(line: str) -> dict:
    """Строка платы «R …» → масштаб, время и рамки."""
    parts = line.split()
    boxes = [tuple(float(value) for value in item.split(",")) for item in parts[7:]]
    return {"scale": float(parts[2]), "ms": int(parts[3]) + int(parts[4]), "boxes": boxes}


def overlap(box: tuple, truth: list) -> float:
    left, top = max(box[1], truth[0]), max(box[2], truth[1])
    right, bottom = min(box[3], truth[0] + truth[2]), min(box[4], truth[1] + truth[3])
    shared = max(0.0, right - left) * max(0.0, bottom - top)
    whole = (box[3] - box[1]) * (box[4] - box[2]) + truth[2] * truth[3] - shared
    return shared / whole if whole > 0 else 0.0


def compare(answers: dict, labels: dict, sure: float = 0.5) -> list[dict]:
    """По каждому масштабу: найдено, было, лишних и время посередине."""
    rows = []
    for scale in sorted({one["scale"] for picture in answers.values() for one in picture}):
        found = extra = there = 0
        times = []
        for name, picture in answers.items():
            one = next(item for item in picture if item["scale"] == scale)
            boxes, truth = [box for box in one["boxes"] if box[0] >= sure], labels.get(name)
            times.append(one["ms"])
            if truth:
                there += 1
                found += any(overlap(box, truth) >= FOUND for box in boxes)
                extra += sum(overlap(box, truth) < EXTRA for box in boxes)
            else:
                extra += len(boxes)
        rows.append({"scale": scale, "found": found, "there": there, "extra": extra, "ms": sorted(times)[len(times) // 2]})
    return rows


def wait_ready(port, seconds: float = 8, clock=time.monotonic) -> bool:
    """Дождаться слова платы. Загрузчик чипа говорит на другой скорости, и оно приходит в хвосте его мусора."""
    until = clock() + seconds
    while clock() < until:
        line = port.readline()
        if b"REPLAY NO PSRAM" in line:
            return False
        if b"REPLAY READY" in line:
            return True
    return False


def ask_board(port_name: str, pictures: list[Path]) -> dict:
    import serial
    from PIL import Image

    port = serial.Serial()
    port.port, port.baudrate, port.timeout, port.write_timeout = port_name, 2000000, 3, 10
    port.dtr, port.rts = False, True
    port.open()
    time.sleep(0.15)
    port.rts = False  # плата начинает заново и говорит, готова ли
    if not wait_ready(port):
        raise SystemExit("плата не готова: прошита ли сборка s3-replay и есть ли у платы PSRAM?")
    answers = {}
    for number, path in enumerate(pictures):
        port.write(b"FRAM" + bytes([number % 256]) + rgb565(Image.open(path).convert("RGB").resize(SIZE, Image.BOX).tobytes()))
        said = []
        while (line := port.readline().decode("ascii", "replace").strip()) and not line.startswith(("D ", "ERR")):
            if line.startswith("R "):
                said.append(answer_of(line))
        if line.startswith("D "):
            answers[path.name] = said
        else:
            print("не дошёл:", path.name, file=sys.stderr)
            port.reset_input_buffer()
    port.close()
    return answers


def main() -> int:
    options = argparse.ArgumentParser(description="Сет снимков через детекторы глаз на плате.")
    options.add_argument("--port", required=True)
    options.add_argument("--pictures", required=True, type=Path)
    options.add_argument("--labels", required=True, type=Path)
    options.add_argument("--most", type=int, default=100, help="сколько снимков взять, поровну по порядку имён")
    chosen = options.parse_args()
    sys.stdout.reconfigure(encoding="utf-8")
    labels = json.loads(chosen.labels.read_text(encoding="utf-8"))
    pictures = [path for path in sorted(chosen.pictures.iterdir()) if path.name in labels]
    pictures = pictures[:: max(1, len(pictures) // chosen.most)][: chosen.most]
    answers = ask_board(chosen.port, pictures)
    print(f"снимков {len(answers)}\nмасштаб  найдено  лишних  мс")
    for row in compare(answers, labels):
        print(f"  {row['scale']:.2f}   {row['found']:3}/{row['there']:<3} {row['extra']:6} {row['ms']:5}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
