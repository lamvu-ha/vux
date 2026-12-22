"""Renders the frosted glass behind MacWidgets\\Panel from the current wallpaper.

Usage: glass.py <Panel.ini path> [--force] [--at X Y W H]
Writes glass.png and glass-music.png, with the icons of art.py on them, beside this file at the
exact size on screen: Rainmeter spends far more on scaling pictures. Exits at once when position, size and wallpaper are unchanged.
"""
import ctypes, json, os, sys, winreg
from ctypes import wintypes
import numpy as np
from PIL import Image, ImageFilter

HERE = os.path.dirname(os.path.abspath(__file__))
PAD, UNITS_W, UNITS_H = 14, 388, 820          # must match Panel.ini
VERSION = 17

# The frosted glass of the menu bar, in its two tones: the bar follows Windows' light or dark
# mode, and so do the widgets. Lit from the top left, on a soft shadow.
def pale():
    try:
        with winreg.OpenKey(winreg.HKEY_CURRENT_USER, r"Software\Microsoft\Windows\CurrentVersion\Themes\Personalize") as key:
            return bool(winreg.QueryValueEx(key, "SystemUsesLightTheme")[0])
    except OSError:
        return False


PALE = pale()
GREY, STRENGTH = ((178, 172, 175), .80) if PALE else ((46, 47, 54), .62)
SATURATION, BLUR = .50, 10
SHINE, DEPTH = (1.03, .045) if PALE else (1.16, .24)      # brightness at the top, and what it loses below

def tile(x, y, w, h, r, shade=0., shadow=.55):
    """A widget, or (shadow 0) an inset: `shade` lightens it, or darkens below 0."""
    return dict(x=x + PAD, y=y + PAD, w=w, h=h, r=r, shade=shade, shadow=shadow)

BASE = [
    tile(0, 0, 172, 172, 26),        # clock
    tile(188, 0, 172, 172, 26),      # weather
    tile(0, 206, 70, 70, 18),        # calendar app
    tile(102, 206, 70, 70, 18),      # folder
    tile(0, 308, 70, 70, 18),        # settings
    tile(102, 308, 70, 70, 18),      # appearance
    tile(188, 206, 172, 172, 26),    # volume, battery
    tile(0, 410, 360, 166, 26),      # month
    tile(0, 612, 172, 150, 26),      # music
    tile(188, 612, 172, 150, 26),    # system
]
# While music plays: a tall music card on the left, and the month made small beside it.
MUSIC = BASE[:7] + [
    tile(0, 410, 172, 352, 28),      # music
    tile(188, 410, 172, 166, 26),    # month
    BASE[9],                         # system
]
INNER = [
    tile(208, 222, 58, 140, 29, -.10, 0),
    tile(282, 222, 58, 140, 29, -.10, 0),
]


def sdf(px, py, x, y, w, h, r, p=2.35):
    """Signed distance to a rounded rectangle with continuous corners."""
    if r * 2 >= min(w, h) - .5:
        p = 2.0
    qx = np.abs(px - (x + w / 2)) - w / 2 + r
    qy = np.abs(py - (y + h / 2)) - h / 2 + r
    ax, ay = np.maximum(qx, 0), np.maximum(qy, 0)
    return (ax ** p + ay ** p) ** (1 / p) + np.minimum(np.maximum(qx, qy), 0) - r


def blurred(arr, sigma):
    if arr.ndim == 2:
        im = Image.fromarray((np.clip(arr, 0, 1) * 255).astype(np.uint8))
        return np.asarray(im.filter(ImageFilter.GaussianBlur(sigma)), np.float32) / 255
    im = Image.fromarray((np.clip(arr, 0, 1) * 255).astype(np.uint8))
    return np.asarray(im.filter(ImageFilter.GaussianBlur(sigma)), np.float32) / 255


def draw(canvas, frost, alpha, spec, s, m, cast=False):
    """Draws one tile, or only the shadow it casts, onto `canvas` (margin m), in place."""
    x, y, w, h, r = (spec[k] * s for k in "xywhr")
    out = int(44 * s)
    x0, y0 = max(int(x + m) - out, 0), max(int(y + m) - out, 0)
    x1 = min(int(x + w + m) + out, canvas.shape[1])
    y1 = min(int(y + h + m) + out, canvas.shape[0])
    gy, gx = np.mgrid[y0:y1, x0:x1].astype(np.float32)
    d = sdf(gx + .5 - m, gy + .5 - m, x, y, w, h, r)
    inside = np.clip(.5 - d, 0, 1)
    region = (slice(y0, y1), slice(x0, x1))
    a = inside[..., None]

    if not spec["shadow"]:                    # an inset only shades its widget
        k = spec["shade"]
        canvas[region] += ((1.0 if k > 0 else 0.0) - canvas[region]) * abs(k) * a
        return

    if cast:
        ds = sdf(gx + .5 - m, gy + .5 - m - 6 * s, x, y, w, h, r)
        soft = blurred(np.clip(.5 - ds, 0, 1), 7.5 * s) * spec["shadow"]
        canvas[region] *= (1 - soft)[..., None]
        alpha[region] = np.maximum(alpha[region], soft)
        return
    alpha[region] = np.maximum(alpha[region], inside)

    v = np.clip((gy - m - y) / h, 0, 1)[..., None]
    u = np.clip((gx - m - x) / w, 0, 1)[..., None]
    ny, nx = np.gradient(d)
    lit = -(nx * .6 + ny * .8)[..., None]     # 1 facing the light, -1 away
    near, far = np.clip(lit, 0, 1), np.clip(-lit, 0, 1)
    deep = np.maximum(-d, 0)[..., None] / s
    glass = frost[region] * (SHINE - DEPTH * v - DEPTH / 3 * u)
    glass = glass + (1 - glass) * np.clip((.72 - u - v) * h / 2, 0, 1) * .035   # sheen
    glass = glass + (1 - glass) * np.exp(-(deep / 5) ** 2) * near * .10         # bevel
    glass = glass * (1 - np.exp(-(deep / 5) ** 2) * far * (.10 if PALE else .30))
    edge = np.exp(-((deep - .6) / .55) ** 2)
    glass = glass + (1 - glass) * edge * (.16 + .42 * near + .12 * far)
    canvas[region] = canvas[region] * (1 - a) + np.clip(glass, 0, 1) * a


def wallpaper():
    with winreg.OpenKey(winreg.HKEY_CURRENT_USER, r"Control Panel\Desktop") as key:
        path = winreg.QueryValueEx(key, "WallPaper")[0]
    if not path or not os.path.isfile(path):
        path = os.path.join(os.environ["APPDATA"], r"Microsoft\Windows\Themes\TranscodedWallpaper")
    return path


def backdrop(path, sw, sh, x, y, w, h, m):
    """The wallpaper as Windows' "Fill" shows it, cut behind the panel."""
    im = Image.open(path).convert("RGB")
    k = max(sw / im.width, sh / im.height)
    if abs(k - 1) > 1e-3:
        im = im.resize((max(sw, round(im.width * k)), max(sh, round(im.height * k))), Image.LANCZOS)
    left, top = (im.width - sw) // 2, (im.height - sh) // 2
    a = np.asarray(im.crop((left, top, left + sw, top + sh)), np.float32) / 255
    ys = np.clip(np.arange(y - m, y + h + m), 0, sh - 1)
    xs = np.clip(np.arange(x - m, x + w + m), 0, sw - 1)
    return a[np.ix_(ys, xs)].copy()


def save(im, name):
    tmp = os.path.join(HERE, name + ".tmp")
    im.save(tmp, "PNG", compress_level=1)
    os.replace(tmp, os.path.join(HERE, name))


ART = ("art-sang.png", "art-music-sang.png") if PALE else ("art.png", "art-music.png")


def render(x, y, w, h, sw, sh, path):
    for tiles, art, out in ((BASE, ART[0], "glass.png"), (MUSIC, ART[1], "glass-music.png")):
        render_one(x, y, w, h, sw, sh, path, tiles, art, out)


def render_one(x, y, w, h, sw, sh, path, BASE, art, glass):
    s, m = sh / 950, 90                      # the same scale as #S# in Panel.ini
    canvas = backdrop(path, sw, sh, x, y, w, h, m)
    alpha = np.zeros(canvas.shape[:2], np.float32)
    frost = blurred(canvas, BLUR * s)
    luma = (frost @ np.array([.299, .587, .114], np.float32))[..., None]
    frost = luma + (frost - luma) * SATURATION
    frost = frost * (1 - STRENGTH) + np.array(GREY, np.float32) / 255 * STRENGTH
    for spec in BASE:
        draw(canvas, frost, alpha, spec, s, m, cast=True)
    for spec in BASE + INNER:
        draw(canvas, frost, alpha, spec, s, m)
    canvas, alpha = canvas[m:-m, m:-m], alpha[m:-m, m:-m]
    # Shadows are black at their own opacity; glass is opaque.
    solid = np.zeros(alpha.shape, np.float32)
    gy, gx = np.mgrid[0:h, 0:w].astype(np.float32)
    for t in BASE:
        d = sdf(gx + .5, gy + .5, *(t[k] * s for k in "xywhr"))
        solid = np.maximum(solid, np.clip(.5 - d, 0, 1))
    rgba = np.zeros((h, w, 4), np.float32)
    rgba[..., :3] = canvas * (solid > 0)[..., None]
    rgba[..., 3] = np.maximum(solid, alpha * (solid == 0))
    im = Image.fromarray((np.clip(rgba, 0, 1) * 255 + .5).astype(np.uint8))

    def fitted(name):
        a = Image.open(os.path.join(HERE, name)).convert("RGBA")
        a = a.resize((round(UNITS_W * s), round(UNITS_H * s)), Image.LANCZOS)
        out = Image.new("RGBA", im.size)
        out.paste(a, (0, 0))
        return out

    im.alpha_composite(fitted(art))
    save(im, glass)


def main():
    user = ctypes.windll.user32
    user.SetProcessDPIAware()
    user.FindWindowW.restype = wintypes.HWND
    sw, sh = user.GetSystemMetrics(0), user.GetSystemMetrics(1)
    args = sys.argv[1:]

    def where():
        if "--at" in args:
            i = args.index("--at")
            return tuple(int(v) for v in args[i + 1:i + 5])
        hwnd = user.FindWindowW("RainmeterMeterWindow", args[0])
        r = wintypes.RECT()
        if not hwnd or not user.GetWindowRect(wintypes.HWND(hwnd), ctypes.byref(r)):
            return None
        return r.left, r.top, r.right - r.left, r.bottom - r.top

    state = os.path.join(HERE, "state.json")
    force = "--force" in args
    for _ in range(4):                       # again if it moved meanwhile
        at = where()
        if not at or not 50 < at[2] < sw / 2 or at[3] > sh:   # not the panel's size: never feed it back
            return
        path = wallpaper()
        key = [VERSION, PALE, *at, sw, sh, path, os.path.getmtime(path),
               *(os.path.getmtime(os.path.join(HERE, n)) for n in ART)]
        try:
            with open(state, encoding="utf-8") as f:
                done = json.load(f) == key
        except (OSError, ValueError):
            done = False
        if done and not force:
            return
        force = False
        render(*at, sw, sh, path)
        with open(state, "w", encoding="utf-8") as f:
            json.dump(key, f)


main()
