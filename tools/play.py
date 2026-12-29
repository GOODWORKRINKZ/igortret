"""Кино на рамке: ролик или гифка с компьютера, кадр за кадром по сети.

    python tools/play.py клип.mp4
    python tools/play.py гифка.gif --loop 5 --host 192.168.2.244
    python tools/play.py --waves 10            # волны на десять секунд: проверить рамку без файла и без ffmpeg

Кадры 64 × 64 готовит ffmpeg, он должен быть в PATH: картина вписывается целиком, поля тёмные; с --fill она обрезается
по краям. Рамке уходит DDP, протокол WLED, xLights и LedFx: порт 4048, девять пакетов на кадр. Кончилось кино или нажали
Ctrl+C — на рамку сразу возвращается лицо. Звука у рамки нет.
"""

from __future__ import annotations

import argparse
import math
import socket
import struct
import subprocess
import sys
import time
from typing import Iterable, Iterator

SIDE = 64
FRAME_BYTES = SIDE * SIDE * 3
PART_BYTES = 1440  # 480 точек: столько кладут в пакет и другие отправители DDP
PORT = 4048
VERSION_1, PUSH, RGB, LIGHTS = 0x40, 0x01, 0x0B, 1
NUMBERS = 15  # номера пакетов идут по кругу с единицы, ноль значит «без номера»


class Frame:
    """Рамка, которой шлют кадры."""

    def __init__(self, host: str, port: int = PORT) -> None:
        # Имя ищем один раз: поиск igortret.local на каждый пакет остановил бы кино.
        self._where = socket.getaddrinfo(host, port, socket.AF_INET, socket.SOCK_DGRAM)[0][4]
        self._door = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
        self._number = 0

    def show(self, pixels: bytes) -> None:
        """Кадр целиком: строки сверху вниз, три байта на точку."""
        if len(pixels) != FRAME_BYTES:
            raise ValueError(f"в кадре {len(pixels)} байт, а нужно {FRAME_BYTES}")
        for offset in range(0, FRAME_BYTES, PART_BYTES):
            self._send(pixels[offset:offset + PART_BYTES], offset, last=offset + PART_BYTES >= FRAME_BYTES)

    def goodbye(self) -> None:
        """Кадров больше не будет. Пакет могут и потерять, поэтому трижды."""
        for _ in range(3):
            self._send(b"", 0, last=True)

    def close(self) -> None:
        self._door.close()

    def _send(self, pixels: bytes, offset: int, last: bool) -> None:
        self._number = self._number % NUMBERS + 1
        head = struct.pack(">BBBBIH", VERSION_1 | (PUSH if last else 0), self._number, RGB, LIGHTS, offset, len(pixels))
        self._door.sendto(head + pixels, self._where)


def movie(source: str, fps: float, fill: bool = False, times: int = 1) -> Iterator[bytes]:
    """Кадры ролика по порядку, как их нарезал ffmpeg."""
    if fill:
        fit = f"scale={SIDE}:{SIDE}:force_original_aspect_ratio=increase:flags=area,crop={SIDE}:{SIDE}"
    else:
        fit = (f"scale={SIDE}:{SIDE}:force_original_aspect_ratio=decrease:flags=area,"
               f"pad={SIDE}:{SIDE}:(ow-iw)/2:(oh-ih)/2")
    command = ["ffmpeg", "-v", "error", "-nostdin", "-stream_loop", str(times - 1), "-i", source, "-an",
               "-vf", f"fps={fps},{fit}", "-f", "rawvideo", "-pix_fmt", "rgb24", "-"]
    with subprocess.Popen(command, stdout=subprocess.PIPE) as cutter:
        try:
            while len(pixels := cutter.stdout.read(FRAME_BYTES)) == FRAME_BYTES:
                yield pixels
        finally:
            cutter.kill()


def waves(seconds: float, fps: float) -> Iterator[bytes]:
    """Цветные волны: видно и плавность, и рвётся ли кадр на полосы."""
    for index in range(int(seconds * fps)):
        moment = index / fps
        across = [math.sin(x * 9 / SIDE + moment * 2) for x in range(SIDE)]
        down = [math.sin(y * 7 / SIDE - moment * 1.5) for y in range(SIDE)]
        slope = [math.sin(d * 6 / SIDE + moment) for d in range(2 * SIDE)]
        pixels = bytearray()
        for y in range(SIDE):
            for x in range(SIDE):
                height = 1.5 * (across[x] + down[y] + slope[x + y])
                pixels += bytes(int(60 + 50 * math.sin(height + shift)) for shift in (0.0, 2.1, 4.2))
        yield bytes(pixels)


def play(frame: Frame, pictures: Iterable[bytes], fps: float, clock=time.monotonic, pause=time.sleep) -> int:
    """Показать кадры ровно по часам и вернуть, сколько их было. Задумался компьютер — дальше с этого места, а не бегом
    вдогонку."""
    began, shown = clock(), 0
    for pixels in pictures:
        frame.show(pixels)
        shown += 1
        left = began + shown / fps - clock()
        if left > 0:
            pause(left)
        else:
            began -= left
    return shown


def main() -> int:
    options = argparse.ArgumentParser(description="Показать на рамке ролик или гифку.")
    options.add_argument("source", nargs="?", help="файл или адрес, который понимает ffmpeg")
    options.add_argument("--host", default="igortret.local", help="имя или адрес рамки")
    options.add_argument("--fps", type=float, default=20, help="кадров в секунду; надёжно до 25")
    options.add_argument("--fill", action="store_true", help="на весь экран, обрезая края")
    options.add_argument("--loop", type=int, default=1, metavar="РАЗ", help="сколько раз подряд")
    options.add_argument("--waves", type=float, metavar="СЕКУНД", help="вместо файла — цветные волны")
    chosen = options.parse_args()
    if (chosen.source is None) == (chosen.waves is None):
        options.error("нужен файл или --waves")
    if not 1 <= chosen.fps <= 30 or chosen.loop < 1:
        options.error("--fps от 1 до 30, --loop от одного раза")
    sys.stdout.reconfigure(encoding="utf-8")
    pictures = (waves(chosen.waves, chosen.fps) if chosen.source is None else
                movie(chosen.source, chosen.fps, chosen.fill, chosen.loop))
    frame = Frame(chosen.host)
    try:
        print("показано кадров:", play(frame, pictures, chosen.fps))
    except KeyboardInterrupt:
        print("остановлено")
    except FileNotFoundError:
        print("нет ffmpeg: поставьте его или попробуйте --waves 10", file=sys.stderr)
        return 1
    finally:
        frame.goodbye()
        frame.close()
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
