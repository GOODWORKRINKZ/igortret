"""The mask in the mirror as a surface: height over the glass, light on it, eyes and mouth.

The same shape goes two ways: sketches on a computer (this file draws them) and tables for the
firmware (scripts/make_mask.py cuts them out of here).
"""
import numpy as np
from scipy import ndimage

EYE = {"x": 0.32, "y": -0.115, "rx": 0.150, "ry": 0.092, "iris": 0.074, "pupil": 0.034}
FACE_SCALE = 0.86  # how much of the panel the mask takes; the rest is the dark around it


def gauss(u, v, cu, cv, su, sv):
    return np.exp(-(((u - cu) / su) ** 2 + ((v - cv) / sv) ** 2) / 2)


def smooth(edge0, edge1, x):
    t = np.clip((x - edge0) / (edge1 - edge0), 0, 1)
    return t * t * (3 - 2 * t)


def mouth_line(u, pose):
    """Where the lips meet."""
    bend = np.clip(np.abs(u) / (0.22 * pose.get("width", 1.0)), 0, 1.35) ** 2
    return 0.480 - pose.get("smile", 0.0) * 0.050 * (bend - 0.35)


def height(u, v, pose):
    """How far the mask stands out: skull, brows, sockets, eyeballs, nose, cheeks, lips, chin."""
    base = np.clip(1 - np.abs(u / 0.80) ** 2.3 - np.abs(v / 1.03) ** 2.3, 0, 1) ** 0.5 * 0.62
    z = base.copy()
    smile = pose.get("smile", 0.0)
    opened = pose.get("open", 0.0)
    frown = pose.get("frown", 0.0)
    for side, brow in ((-1, pose.get("brow_left", 0.0)), (1, pose.get("brow_right", 0.0))):
        lean = -0.10 * frown * side * (u - side * 0.32)
        z += 0.062 * np.exp(-((v + 0.335 + 0.075 * brow - 0.02 * frown - lean) / 0.050) ** 2 / 2
                            - ((u - side * 0.32) / 0.18) ** 2 / 2)
        z -= 0.150 * gauss(u, v, side * 0.32, -0.125, 0.155, 0.110)
        z += 0.105 * gauss(u, v, side * 0.32, -0.115, 0.105, 0.080)
        z += (0.060 + 0.030 * max(0.0, smile)) * gauss(u, v, side * 0.43, 0.14 - 0.05 * smile, 0.14, 0.09)
        z -= 0.050 * gauss(u, v, side * 0.47, 0.43, 0.12, 0.15)
        z -= 0.035 * gauss(u, v, side * 0.62, -0.42, 0.12, 0.20)
        z += 0.050 * gauss(u, v, side * 0.085, 0.250, 0.040, 0.036)
        fold = side * (0.15 + 0.12 * smooth(0.25, 0.55, v))
        z -= 0.022 * max(0.0, smile) * np.exp(-((u - fold) / 0.026) ** 2 / 2) * smooth(0.24, 0.34, v) * (1 - smooth(0.46, 0.60, v))
    rise = smooth(-0.24, 0.21, v) * (1 - smooth(0.25, 0.315, v))
    bridge = 0.045 + 0.035 * smooth(-0.2, 0.2, v)
    z += (0.05 + 0.17 * rise) * np.exp(-(u / bridge) ** 2 / 2) * smooth(-0.36, -0.12, v) * (1 - smooth(0.25, 0.315, v))
    z += 0.060 * gauss(u, v, 0, 0.205, 0.060, 0.055)
    line = mouth_line(u, pose)
    half = pose.get("width", 1.0) * 0.20
    z += 0.055 * np.exp(-((v - line + 0.042 + 0.030 * opened) / 0.030) ** 2 / 2) * np.exp(-(u / (half * 0.80)) ** 2 / 2)
    z += 0.062 * np.exp(-((v - line - 0.050 - 0.215 * opened) / 0.036) ** 2 / 2) * np.exp(-(u / (half * 0.70)) ** 2 / 2)
    z -= 0.050 * np.exp(-((v - line - 0.10 * opened) / (0.014 + 0.085 * opened)) ** 2 / 2) * np.exp(-(u / half) ** 4 / 2)
    z -= 0.045 * gauss(u, v, 0, 0.625 + 0.20 * opened, 0.15, 0.035)
    z += 0.075 * gauss(u, v, 0, 0.785 + 0.10 * opened, 0.13, 0.085)
    return z, base


def surface(pose, yaw, pitch, size):
    """Which point of the mask every point of the panel shows, and how it is lit."""
    axis = ((np.arange(size) + 0.5) / size * 2 - 1) * 1.06 / FACE_SCALE
    sx, sy = np.meshgrid(axis, axis)
    u, v = sx.copy(), sy.copy()
    for _ in range(9):
        z, _base = height(u, v, pose)
        u = 0.45 * u + 0.55 * (sx - (z - 0.45) * np.sin(yaw)) / np.cos(yaw)
        v = 0.45 * v + 0.55 * (sy - (z - 0.45) * np.sin(pitch)) / np.cos(pitch)
    step = 0.012
    z, base = height(u, v, pose)
    zu = (height(u + step, v, pose)[0] - height(u - step, v, pose)[0]) / (2 * step)
    zv = (height(u, v + step, pose)[0] - height(u, v - step, pose)[0]) / (2 * step)
    normal = np.stack([-zu, -zv, np.ones_like(z)], -1)
    normal /= np.linalg.norm(normal, axis=-1, keepdims=True)
    nx = normal[..., 0] * np.cos(yaw) + normal[..., 2] * np.sin(yaw)
    nz = normal[..., 2] * np.cos(yaw) - normal[..., 0] * np.sin(yaw)
    ny = normal[..., 1] * np.cos(pitch) + nz * np.sin(pitch)
    nz = nz * np.cos(pitch) - normal[..., 1] * np.sin(pitch)
    key = np.array([-0.45, -0.62, 0.64])
    key /= np.linalg.norm(key)
    lit = np.clip(nx * key[0] + ny * key[1] + nz * key[2], 0, 1)
    rim = np.clip(nx * 0.80 + ny * 0.25 + nz * 0.1, 0, 1) ** 2
    hollow = np.clip(1 + (z - ndimage.gaussian_filter(z, size * 0.035 * FACE_SCALE)) * 11, 0.18, 1.3)
    tone = (0.05 + 1.0 * lit ** 1.6) * hollow
    return u, v, base, 0.92 * (1 - np.exp(-1.5 * tone)), rim


def noise(size, seed, cells):
    rng = np.random.default_rng(seed)
    grid = rng.random((cells + 3, cells + 3))
    return ndimage.zoom(grid, size / cells, order=3)[:size, :size]


def mist(size, seconds):
    big, small = noise(size * 2, 3, 9), noise(size * 2, 4, 19)
    a = np.roll(big, (int(seconds * size * 0.05), int(seconds * size * 0.07)), (0, 1))[:size, :size]
    b = np.roll(small, (int(-seconds * size * 0.08), int(seconds * size * 0.04)), (0, 1))[:size, :size]
    gx, gy = np.meshgrid(np.linspace(-1, 1, size), np.linspace(-1, 1, size))
    edge = 1 - smooth(0.62, 1.0, np.hypot(gx / 0.80, gy))
    return np.clip((a * 0.65 + b * 0.45 - 0.42) * 1.9, 0, 1) * edge


def picture(pose, yaw=0.0, pitch=0.0, gaze=(0.0, 0.0), size=128, seconds=0.0, presence=1.0, tint=(0.80, 0.94, 1.08)):
    """The mask as the panel shows it: size x size x 3, 0..1."""
    u, v, base, tone, rim = surface(pose, yaw, pitch, size)
    seen = smooth(0.12, 0.34, base)
    color = tone[..., None] * np.array(tint) + rim[..., None] * np.array([0.03, 0.12, 0.26])
    opened = pose.get("open", 0.0)
    line = mouth_line(u, pose)
    half = pose.get("width", 1.0) * 0.20
    arch = np.sqrt(np.clip(1 - (u / half) ** 2, 0, 1))
    top, bottom = line - 0.014 * opened * arch, line + 0.195 * opened * arch
    hole = np.clip(np.minimum(v - top, bottom - v) / 0.012 + 0.5, 0, 1) * (arch > 0) * (opened > 0.03)
    teeth = np.clip((0.050 * opened + 0.010 - (v - top)) / 0.012, 0, 1) * (np.abs(u) < half * 0.75) * (opened > 0.25)
    inside = np.array([0.010, 0.020, 0.045]) + teeth[..., None] * np.array([0.42, 0.50, 0.58])
    color = color * (1 - hole[..., None]) + inside * hole[..., None]
    for side, lid in ((-1, pose.get("lid_left", 0.0)), (1, pose.get("lid_right", 0.0))):
        ex, ey = side * EYE["x"], EYE["y"]
        across = np.clip(1 - ((u - ex) / EYE["rx"]) ** 2, 0, 1) ** 0.55
        upper = ey - EYE["ry"] * across * (1 - 1.55 * lid)
        lower = ey + EYE["ry"] * across * (0.86 - 0.55 * pose.get("squint", 0.0))
        eye = np.clip(np.minimum(v - upper, lower - v) / 0.014 + 0.5, 0, 1) * (across > 0)
        ix, iy = ex + 0.060 * gaze[0], ey + 0.026 * gaze[1]
        far = np.hypot(u - ix, v - iy)
        iris = np.clip((EYE["iris"] - far) / 0.014 + 0.5, 0, 1)[..., None]
        ring = np.clip((EYE["iris"] * 0.74 - far) / 0.014 + 0.5, 0, 1)[..., None]
        pupil = np.clip((EYE["pupil"] - far) / 0.012 + 0.5, 0, 1)[..., None]
        spark = np.clip((0.018 - np.hypot(u - ix + 0.026, v - iy + 0.028)) / 0.010 + 0.5, 0, 1)[..., None]
        ball = (0.66 + 0.30 * tone)[..., None] * np.array([0.92, 0.98, 1.02])
        ball = ball * (1 - iris) + np.array([0.02, 0.13, 0.26]) * iris
        ball = ball * (1 - ring) + np.array([0.10, 0.55, 0.86]) * ring
        ball = ball * (1 - pupil) * (1 - spark) + spark
        ball *= (1 - 0.55 * np.clip((upper + 0.035 - v) / 0.035, 0, 1))[..., None]
        color = color * (1 - eye[..., None]) + ball * eye[..., None]
        color *= (1 - np.exp(-((v - upper) / 0.012) ** 2 / 2) * (across > 0.02) * 0.75)[..., None]
    shown = smooth(0.0, 0.35, presence * 1.4 - noise(size, 9, 13) * 0.95 - 0.02) if presence < 1 else 1.0
    alpha = (seen * shown)[..., None]
    back = mist(size, seconds)[..., None] * np.array([0.07, 0.13, 0.26]) * (0.55 + 0.9 * (1 - presence))
    return np.clip(color * alpha + back * (1 - 0.8 * alpha), 0, 1)
