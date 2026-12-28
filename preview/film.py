"""Raw frames of the face -> a film or a picture that looks like the panel itself.

    ./build/story | python3 preview/film.py film out.mp4
    ./build/moods | python3 preview/film.py sheet out.png
"""
import subprocess
import sys

import numpy as np
from PIL import Image

SIZE = 64
FPS = 30


def light_spot(pitch):
    """What one light looks like: a bright middle and a faint glow around it."""
    axis = (np.arange(pitch) + 0.5) / pitch - 0.5
    distance = np.hypot(*np.meshgrid(axis, axis))
    core = np.clip((0.36 - distance) / 0.06, 0, 1)
    glow = np.exp(-(distance / 0.42) ** 2) * 0.28
    return np.clip(core + glow, 0, 1).astype(np.float32)


def as_panel(frame, pitch):
    light = np.kron(np.minimum(frame.astype(np.float32) * 1.25, 255), np.ones((pitch, pitch, 1), np.float32))
    spots = np.tile(light_spot(pitch), (SIZE, SIZE))[..., None]
    return np.clip(9 + light * spots, 0, 255).astype(np.uint8)


def film(frames, path, pitch=10):
    side = SIZE * pitch
    encoder = subprocess.Popen(
        ["ffmpeg", "-y", "-loglevel", "error", "-f", "rawvideo", "-pix_fmt", "rgb24", "-s", f"{side}x{side}",
         "-r", str(FPS), "-i", "-", "-c:v", "libx264", "-crf", "20", "-preset", "medium", "-pix_fmt", "yuv420p",
         "-movflags", "+faststart", path], stdin=subprocess.PIPE)
    for frame in frames:
        encoder.stdin.write(as_panel(frame, pitch).tobytes())
    encoder.stdin.close()
    if encoder.wait() != 0:
        raise SystemExit("ffmpeg failed")


def sheet(frames, path, pitch=5, columns=4, gap=12):
    tile = SIZE * pitch
    rows = -(-len(frames) // columns)
    page = np.full((rows * (tile + gap) + gap, columns * (tile + gap) + gap, 3), 30, np.uint8)
    for index, frame in enumerate(frames):
        top = gap + index // columns * (tile + gap)
        left = gap + index % columns * (tile + gap)
        page[top:top + tile, left:left + tile] = as_panel(frame, pitch)
    Image.fromarray(page).save(path)


if __name__ == "__main__":
    kind, target = sys.argv[1:3]
    pictures = np.frombuffer(sys.stdin.buffer.read(), np.uint8).reshape(-1, SIZE, SIZE, 3)
    {"film": film, "sheet": sheet}[kind](pictures, target)
