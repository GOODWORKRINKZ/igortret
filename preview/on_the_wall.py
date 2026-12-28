"""Sketch of the mirror on a wall: a golden frame, dark glass, the mask from the panel behind it."""
import subprocess
import sys
from multiprocessing import Pool

import numpy as np
from PIL import Image
from scipy import ndimage

sys.path.insert(0, "scripts")
import mask

FPS = 25
SECONDS = 15.0


def frame_and_glass(width=560, height=760):
    axis_x = (np.arange(width) - width / 2) / 360
    axis_y = (np.arange(height) - height / 2) / 360
    x, y = np.meshgrid(axis_x, axis_y)
    a, b = 0.485, 0.640
    rho = np.hypot(x / a, y / b)
    angle = np.arctan2(y / b, x / a)
    reach = np.hypot(np.cos(angle) * a, np.sin(angle) * b)
    d = (rho - 1) * reach

    def ridge(center, half, tall):
        return tall * np.sqrt(np.clip(1 - ((d - center) / half) ** 2, 0, 1))

    def beads(center, half, count, tall):
        pitch = 2 * np.pi / count
        local = (np.mod(angle + pitch / 2, pitch) - pitch / 2) * reach
        return tall * np.sqrt(np.clip(1 - ((d - center) / half) ** 2 - (local / (pitch * 0.47 * reach)) ** 2, 0, 1))

    relief = np.where((d > 0) & (d < 0.228), 0.020, 0.0)
    for part in (ridge(0.018, 0.016, 0.042), beads(0.064, 0.028, 60, 0.054), ridge(0.106, 0.013, 0.048),
                 ridge(0.160, 0.042, 0.064)):
        relief = np.maximum(relief, part)
    relief += np.where((d > 0.121) & (d < 0.199), 0.011 * (0.5 + 0.5 * np.sin(angle * 90 + d * 210)), 0)
    relief = np.maximum(relief, ridge(0.214, 0.013, 0.042))

    def volute(cx, cy, size, turn, spin):
        px, py = np.abs(x) - cx, y - cy
        r = np.hypot(px, py) + 1e-6
        th = np.arctan2(py, px) * spin + turn
        curl = np.zeros_like(r)
        for loop in range(-1, 5):
            winding = th + 2 * np.pi * loop
            target = size * np.exp(-0.21 * winding)
            alive = (winding > 0) & (target > size * 0.13)
            t = np.clip(1 - ((r - target) / (0.20 * np.maximum(target, size * 0.30))) ** 2, 0, 1) * alive
            curl = np.maximum(curl, np.sqrt(t) * (0.045 + 0.030 * target / size))
        return np.maximum(curl, np.sqrt(np.clip(1 - (r / (size * 0.22)) ** 2, 0, 1)) * 0.080)

    for place in [(0.150, -0.935, 0.098, 3.05, 1), (0.330, -0.850, 0.074, 0.2, -1), (0.640, -0.475, 0.104, 1.35, -1),
                  (0.640, 0.475, 0.104, 1.35, 1), (0.150, 0.930, 0.082, 3.05, -1), (0.320, 0.850, 0.066, 0.2, 1)]:
        relief = np.maximum(relief, volute(*place))
    for cy, rx, ry, tall in [(-0.955, 0.066, 0.084, 0.095), (0.945, 0.054, 0.066, 0.080)]:
        relief = np.maximum(relief, np.sqrt(np.clip(1 - (x / rx) ** 2 - ((y - cy) / ry) ** 2, 0, 1)) * tall)

    solid = ndimage.gaussian_filter((relief > 0.004).astype(float), 0.7)
    relief = ndimage.gaussian_filter(relief, 0.8)
    gy, gx = np.gradient(relief * 360)
    normal = np.stack([-gx, -gy, np.ones_like(gx)], -1)
    normal /= np.linalg.norm(normal, axis=-1, keepdims=True)
    key = np.array([-0.45, -0.65, 0.62])
    lit = np.clip((normal * key).sum(-1), 0, 1)
    half = key + np.array([0, 0, 1])
    half /= np.linalg.norm(half)
    shine = np.clip((normal * half).sum(-1), 0, 1) ** 26
    warm = np.clip(normal[..., 0] * 0.6 + normal[..., 1] * 0.5, 0, 1)
    gold = np.array([0.80, 0.55, 0.16]) * (0.13 + 0.95 * lit)[..., None]
    gold += shine[..., None] * np.array([1.0, 0.90, 0.60]) * 0.85 + warm[..., None] * np.array([0.18, 0.07, 0.01])
    glass = ndimage.gaussian_filter((d < 0.004).astype(float), 0.7)
    wall = np.stack([0.235 - 0.03 * y, 0.245 - 0.03 * y, 0.270 - 0.03 * y], -1)
    shadow = np.roll(ndimage.gaussian_filter(np.maximum(solid, glass), 13), (12, 10), (0, 1))
    wall = wall * (1 - 0.62 * shadow)[..., None]
    inner = np.clip(1 - np.abs(d) / 0.10, 0, 1) * (d < 0.004)
    return np.clip(wall * (1 - solid[..., None]) + gold * solid[..., None], 0, 1), glass, inner


FRAME, GLASS, INNER = frame_and_glass()


def on_the_wall(face):
    """What the eye sees: soft light of the panel through a matte film and dark glass."""
    height, width = GLASS.shape
    side = 470
    dots = np.kron(face, np.ones((8, 8, 1)))
    light = ndimage.gaussian_filter(dots, (4.2, 4.2, 0)) * 1.16 + ndimage.gaussian_filter(dots, (24, 24, 0)) * 0.20
    light = np.asarray(Image.fromarray((np.clip(light, 0, 1) * 255).astype(np.uint8)).resize((side, side), Image.LANCZOS)) / 255
    layer = np.zeros((height, width, 3))
    top, left = (height - side) // 2, (width - side) // 2
    layer[top:top + side, left:left + side] = light
    yy, xx = np.mgrid[0:height, 0:width]
    slant = np.clip(1 - np.abs((xx - yy * 0.55) - 40) / 70, 0, 1) * 0.030
    dark = np.stack([0.018 + slant, 0.022 + slant, 0.030 + slant], -1) + INNER[..., None] * np.array([0.05, 0.035, 0.012])
    seen = FRAME * (1 - GLASS[..., None]) + np.clip(dark + layer, 0, 1) * GLASS[..., None]
    return (np.clip(seen, 0, 1) * 255).astype(np.uint8)


def ease(t, start, end):
    s = min(1.0, max(0.0, (t - start) / (end - start)))
    return s * s * (3 - 2 * s)


def moment(t):
    """The story: mist, the mask comes out of it, follows somebody, speaks, winks and is gone."""
    presence = ease(t, 0.9, 3.0) * (1 - ease(t, 13.0, 14.7))
    walk = ease(t, 3.6, 4.6) * -1 + ease(t, 4.8, 7.4) * 2 - ease(t, 7.8, 8.6)
    pose = {"smile": 0.35, "lid_left": 0.0, "lid_right": 0.0}
    awake = ease(t, 2.6, 3.2)
    blink = max(np.exp(-((t - at) / 0.055) ** 2) for at in (4.7, 7.6, 9.9))
    talk = ease(t, 8.7, 8.9) * (1 - ease(t, 11.0, 11.2))
    syllable = abs(np.sin(t * 11.3)) * (0.55 + 0.45 * np.sin(t * 5.1))
    pose["open"] = 0.80 * talk * max(0.0, syllable)
    pose["width"] = 1.0 - 0.22 * talk * (0.5 + 0.5 * np.sin(t * 7.7))
    joy = ease(t, 11.1, 11.5)
    pose["smile"] = 0.35 + 0.65 * joy
    pose["brow_left"] = 0.7 * joy + 0.5 * talk * max(0.0, np.sin(t * 2.9))
    pose["brow_right"] = -0.3 * joy + 0.5 * talk * max(0.0, np.sin(t * 2.9))
    pose["squint"] = 0.4 * joy
    wink = ease(t, 11.6, 11.75) * (1 - ease(t, 12.2, 12.4))
    pose["lid_left"] = max(1 - awake, blink)
    pose["lid_right"] = max(1 - awake, blink, wink)
    lead = ease(t, 3.6, 4.2) * -1 + ease(t, 4.8, 7.0) * 2 - ease(t, 7.7, 8.2)
    return pose, 0.52 * walk, 0.05 * np.sin(t * 1.4), (lead * 0.9, 0.0), presence


def render(index):
    t = index / FPS
    pose, yaw, pitch, gaze, presence = moment(t)
    if presence < 0.01:
        face = mask.picture({"lid_left": 1, "lid_right": 1}, size=128, seconds=t, presence=0.0)
    else:
        face = mask.picture(pose, yaw, pitch, gaze, 128, t, min(presence, 1.0))
    return on_the_wall(face.reshape(64, 2, 64, 2, 3).mean((1, 3))).tobytes()


if __name__ == "__main__":
    height, width = GLASS.shape
    encoder = subprocess.Popen(
        ["ffmpeg", "-y", "-loglevel", "error", "-f", "rawvideo", "-pix_fmt", "rgb24", "-s", f"{width}x{height}",
         "-r", str(FPS), "-i", "-", "-c:v", "libx264", "-crf", "19", "-preset", "medium", "-pix_fmt", "yuv420p",
         "-movflags", "+faststart", sys.argv[1]], stdin=subprocess.PIPE)
    with Pool(10) as pool:
        for picture in pool.imap(render, range(int(SECONDS * FPS)), chunksize=4):
            encoder.stdin.write(picture)
    encoder.stdin.close()
    raise SystemExit(encoder.wait())
