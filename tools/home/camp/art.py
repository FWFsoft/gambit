"""How a cut-out drawing becomes camp art: one ink weight, one size, a normal
map for the lights, and the line along which it touches the ground.

Shared by add_hero.py and add_prop.py. Needs numpy and opencv-python.
Pictures here are float RGBA, 0..1, not premultiplied.
"""

import os

import cv2
import numpy as np

HOME = os.path.join(os.path.dirname(os.path.abspath(__file__)),
                    "../../../assets/home")
TEXELS = 2.4  # picture pixels for each pixel of the 1920 x 1080 scene
GROUND_POINTS = 49  # Camp::GROUND_POINTS

LUMA = np.array((.3, .59, .11), np.float32)


def blur(i, s):
    return cv2.GaussianBlur(i.astype(np.float32), (0, 0), s)


def read(path):
    i = cv2.imread(path, cv2.IMREAD_UNCHANGED)
    if i is None or i.ndim != 3 or i.shape[2] != 4:
        raise SystemExit(f"{path}: not a picture with a transparent background")
    q = i.astype(np.float32)[..., [2, 1, 0, 3]] / np.iinfo(i.dtype).max
    ys, xs = np.nonzero(q[..., 3] > .05)
    if len(ys) == 0:
        raise SystemExit(f"{path}: nothing in it")
    return q[ys.min():ys.max() + 1, xs.min():xs.max() + 1]


def resize(q, k):
    q = q.copy()
    q[..., :3] *= q[..., 3:]
    r = cv2.resize(q, None, fx=k, fy=k,
                   interpolation=cv2.INTER_AREA if k < 1 else cv2.INTER_CUBIC)
    a = np.clip(r[..., 3:], 0, 1)
    c = np.clip(r[..., :3] / np.maximum(a, 1e-3), 0, 1)
    return np.dstack([c, a]).astype(np.float32)


def _edge(c, a):
    return np.percentile(np.abs(cv2.Laplacian(c @ LUMA, cv2.CV_32F))[a > .95],
                         97)


def _solve(high, good):
    """The largest amount in 0..high for which good() still holds."""
    lo, hi = 0., high
    for _ in range(9):
        m = (lo + hi) / 2
        if good(m):
            lo = m
        else:
            hi = m
    return lo, hi


def even(q, tone=True, sharp=.30):
    """Brings a drawing to the crew's ink weight and tone, so that art from
    different sources looks drawn on one page."""
    c, a = q[..., :3], q[..., 3]
    for _ in range(2):
        c = cv2.bilateralFilter(c, 7, .07, 2.2)
    if _edge(c, a) > sharp:
        _, s = _solve(2.2, lambda m: _edge(blur(c, max(m, .05)), a) > sharp)
        w = blur(a, s)[..., None]
        c = np.where(a[..., None] > .02,
                     blur(c * a[..., None], s) / np.maximum(w, .05), c)
    else:
        b = blur(c, 1.1)
        s, _ = _solve(1.6, lambda m: _edge(np.clip(c + (c - b) * m, 0, 1), a)
                      < sharp)
        c = np.clip(c + (c - b) * s, 0, 1)
    if tone:
        l = (c @ LUMA)[..., None]
        paint = (a > .95) & (l[..., 0] > .14)
        g = np.log(.40) / np.log(np.median(l[..., 0][paint]))
        n = np.clip(l, 1e-3, 1) ** (1 + (g - 1) * .55)
        c = np.clip(c * n / np.maximum(l, 1e-3), 0, 1)
        sat = cv2.cvtColor(c.astype(np.float32), cv2.COLOR_RGB2HSV)[..., 1]
        k = min(1, .58 / np.percentile(sat[paint], 90))
        l = (c @ LUMA)[..., None]
        c = np.clip((l + (c - l) * (.35 + .65 * k)) * .94 + .012, 0, 1)
    return np.dstack([c, a]).astype(np.float32)


def normals(q, bulge=.6, ink=.18, fine=.24):
    """Which way each part of the drawing faces: the whole outline swells
    toward us, and so, a little, does each area between ink lines. The third
    channel is how near the outline is, for the rim lights."""
    c, a = q[..., :3], q[..., 3]
    pad = 26
    grow = lambda i: cv2.copyMakeBorder(i, pad, pad, pad, pad,
                                        cv2.BORDER_CONSTANT)
    on = grow((a > .5).astype(np.uint8))
    l = grow(blur(c @ LUMA, .8))

    def dome(mask, r):
        d = cv2.distanceTransform(mask, cv2.DIST_L2, 5)
        return d, np.sqrt(np.clip(1 - (1 - np.clip(d / r, 0, 1)) ** 2, 0, 1))
    d, whole = dome(on, 46.)
    lines = ((l < ink) & (on > 0)).astype(np.uint8)
    _, part = dome(on * (1 - lines), 17.)
    h = blur(whole * 46. * .9, 5) * bulge + blur(part * 17., 2.6) * fine
    gx = cv2.Sobel(h, cv2.CV_32F, 1, 0, ksize=3) / 8
    gy = cv2.Sobel(h, cv2.CV_32F, 0, 1, ksize=3) / 8
    n = np.dstack([-gx * 1.5, -gy * 1.5, np.ones_like(h)])
    n /= np.linalg.norm(n, axis=2, keepdims=True)
    cut = (slice(pad, -pad), slice(pad, -pad))
    near = np.clip(1 - d[cut] / 9., 0, 1)
    n = n[cut]
    return np.dstack([n[..., 0] * .5 + .5, n[..., 1] * .5 + .5,
                      near]).astype(np.float32)


def ground_line(q, reach=.12):
    """How far down the picture it meets the ground, at 49 places across: the
    shadows start here. Only parts within `reach` of the lowest point touch."""
    a = q[..., 3] > .5
    h, w = a.shape
    low = np.where(a.any(0), h - 1 - np.argmax(a[::-1], 0), -1).astype(float)
    ok = low > h * (1 - reach)
    x = np.arange(w)
    g = np.interp(x, x[ok], low[ok]).astype(np.float32)[None]
    k = max(3, w // 60) | 1
    g = cv2.blur(cv2.dilate(g, np.ones((1, k))), (k, 1))[0]
    return np.interp(np.linspace(0, w - 1, GROUND_POINTS), x, g) / h


def _bytes(i):
    return (np.clip(i, 0, 1) * 255).round().astype(np.uint8)


def write(path, q, **bulge):
    """assets/home/<path>.png and its normal map, <path>_n.jpg."""
    q = q.copy()
    # Colour runs on under the transparent edge, so shrinking it never pulls
    # in black.
    clear = q[..., 3:] < .02
    w = blur(q[..., 3], 4)[..., None]
    f = blur(q[..., :3] * q[..., 3:], 4) / np.maximum(w, .01)
    q[..., :3] = np.where(clear, np.clip(f, 0, 1), q[..., :3])
    at = os.path.join(HOME, path)
    cv2.imwrite(at + ".png", _bytes(q[..., [2, 1, 0, 3]]),
                [cv2.IMWRITE_PNG_COMPRESSION, 9])
    cv2.imwrite(at + "_n.jpg", _bytes(normals(q, **bulge)[..., ::-1]),
                [cv2.IMWRITE_JPEG_QUALITY, 93,
                 cv2.IMWRITE_JPEG_SAMPLING_FACTOR,
                 cv2.IMWRITE_JPEG_SAMPLING_FACTOR_444])


def entry(kind, name, at, q, thick, reach):
    """The lines for heroes.txt or camp.txt."""
    h, w = q.shape[:2]
    line = " ".join(f"{v:.4f}" for v in ground_line(q, reach))
    return (f"{kind} {name}\n  at {at[0]:g} {at[1]:g}\n"
            f"  size {w / TEXELS:.1f} {h / TEXELS:.1f}\n  thick {thick:g}\n"
            f"  ground {line}\n")
