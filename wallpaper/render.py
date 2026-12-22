"""Glowing code page wallpaper with depth. Usage: render.py <out.png>"""
import re, sys
import numpy as np
from PIL import Image, ImageDraw, ImageFont, ImageFilter
W, H, SS = 2560, 1600, 2
F, CX, CY = 1900., 1150., 640.
rng = np.random.default_rng(7)
FONT = r"C:\Windows\Fonts\CascadiaCode.ttf"
def font(px, weight=400):
    try:
        f = ImageFont.truetype(FONT, px)
        try: f.set_variation_by_axes([weight])
        except Exception: pass
        return f
    except OSError:
        return ImageFont.truetype(r"C:\Windows\Fonts\consola.ttf", px)

CODE = '''import { Scene, Light, Camera, Star } from "./cosmos";

// Every window is a small universe.
const GOLDEN = 1.61803398875;
const palette = ["#7dd3fc", "#c084fc", "#f472b6"];

export async function ignite(scene: Scene) {
  const camera = new Camera({ depth: 2400, blur: 0.8 });
  const stars: Star[] = [];

  for (let i = 0; i < 1024; i++) {
    const angle = i * GOLDEN * Math.PI * 2;
    const radius = Math.sqrt(i) * 12.5;
    stars.push({
      x: Math.cos(angle) * radius,
      y: Math.sin(angle) * radius,
      glow: palette[i % palette.length],
    });
  }
  await scene.add(new Light({ power: 0.92 }));
  scene.render(stars, (star, time) => {
    star.z -= Math.sin(time) * 0.4;
    return star.z > 0 ? star : reborn(star);
  });
  return "hello, world";
}'''.split("\n")
FAR = '''fn main() -> Result<()> {
    let mut world = World::new();
    world.spawn(Light::at(0.0, 4.2));
    while let Some(event) = queue.next() {
        match event {
            Event::Tick(dt) => world.step(dt),
            Event::Key(code) => input.push(code),
            _ => continue,
        }
    }
    Ok(())
}

impl Orbit {
    pub fn at(&self, t: f32) -> Vec3 {
        let angle = self.phase + t * self.speed;
        Vec3::new(angle.cos(), 0.0, angle.sin())
    }
}

struct Node<T> { value: T, next: Option<Box<Node<T>>> }

pub fn blend(a: Color, b: Color, k: f32) -> Color {
    a * (1.0 - k) + b * k
}'''.split("\n")
COL = dict(kw=(196, 132, 255), str=(255, 176, 112), num=(255, 214, 120), com=(108, 128, 176),
           fn=(96, 208, 255), type=(86, 240, 206), op=(150, 172, 220), id=(206, 222, 255), prop=(255, 132, 190))
TOK = re.compile(r'''(?P<com>//.*)|(?P<str>"[^"]*")|(?P<num>\b\d[\d.]*\b)|(?P<kw>\b(?:import|from|type|const|export|async|function|await|for|let|new|return|fn|mut|while|match|impl|pub|struct|Some|continue|self)\b)|(?P<type>\b[A-Z]\w*)|(?P<fn>\b\w+(?=\())|(?P<prop>(?<=\.)\w+|\b\w+(?=:))|(?P<id>\w+)|(?P<op>[^\w\s])|(?P<sp>\s+)''')

def write(d, lines, x, y, size, lead, numbers=True, weight=400):
    f, n = font(size, weight), font(size, 300)
    cw = f.getlength("0")
    for i, line in enumerate(lines):
        yy = y + i * lead
        if numbers:
            d.text((x - cw * 2.2, yy), f"{i + 1:>2}", font=n, fill=(84, 98, 146, 255), anchor="ra" if False else None)
        cx = x + (cw * 2 if numbers else 0)
        for m in TOK.finditer(line):
            if m.lastgroup != "sp":
                d.text((cx + m.start() * cw, yy), m.group(), font=f, fill=COL[m.lastgroup] + (255,))
    return cw

def homography(o, u, v, tw, th):
    K = np.array([[F, 0, CX], [0, F, CY], [0, 0, 1.]])
    return K @ np.column_stack([np.array(u) / tw, np.array(v) / th, np.array(o, float)])

def warp(tex, h):
    """Texture to screen, supersampled; also 1/z per screen pixel."""
    S = np.diag([SS, SS, 1.])
    inv = np.linalg.inv(S @ h)
    c = (inv / inv[2, 2]).ravel()[:8]
    pre = np.asarray(tex, np.float32); a = pre[..., 3:] / 255
    pre = np.dstack([pre[..., :3] * a, pre[..., 3:]])
    im = Image.fromarray(pre.astype(np.uint8), "RGBA").transform((W * SS, H * SS), Image.PERSPECTIVE, c, Image.BICUBIC)
    out = np.asarray(im.reduce(SS), np.float32) / 255
    i2 = np.linalg.inv(h); gy, gx = np.mgrid[0:H, 0:W].astype(np.float32)
    w = i2[2, 0] * gx + i2[2, 1] * gy + i2[2, 2]
    # Behind the camera or past the horizon the plane does not exist.
    out[w <= 1e-6] = 0
    return out, w

def blur(a, s):
    a = a.astype(np.float32)                   # Pillow reads the bytes as 32 bit
    if s < .3: return a
    k = max(1, int(s / 6))                     # blur large radii at low resolution
    chans = []
    for c in range(a.shape[2]):
        im = Image.fromarray(a[..., c], "F")
        if k > 1: im = im.resize((W // k, H // k), Image.BOX)
        arr = np.asarray(im)
        pad = int(3 * s / k) + 1; arr = np.pad(arr, pad, mode="edge")
        n = np.arange(-pad, pad + 1); g = np.exp(-n ** 2 / (2 * (s / k) ** 2)); g = (g / g.sum()).astype(np.float32)
        fy = np.fft.rfft(arr, axis=0); fy *= np.fft.rfft(np.roll(np.pad(g, (0, arr.shape[0] - g.size)), -pad))[:, None]
        arr = np.fft.irfft(fy, arr.shape[0], axis=0)
        fx = np.fft.rfft(arr, axis=1); fx *= np.fft.rfft(np.roll(np.pad(g, (0, arr.shape[1] - g.size)), -pad))[None]
        arr = np.fft.irfft(fx, arr.shape[1], axis=1)[pad:-pad, pad:-pad].astype(np.float32)
        if k > 1: arr = np.asarray(Image.fromarray(arr, "F").resize((W, H), Image.BICUBIC))
        chans.append(arr)
    return np.dstack(chans)

def dof(layer, w, focus, strength, cap=16):
    """Depth of field: each pixel takes the blur its own distance asks for."""
    want = np.clip(np.abs(w / focus - 1) * strength, 0, cap)
    levels = [0, 1.2, 2.6, 5, 9, cap]
    stack = [blur(layer, s) for s in levels]
    out = np.zeros_like(layer)
    for i in range(len(levels) - 1):
        lo, hi = levels[i], levels[i + 1]
        k = np.clip((want - lo) / (hi - lo), 0, 1)
        sel = (want >= lo) & ((want < hi) | (i == len(levels) - 2))
        out += ((stack[i] * (1 - k[..., None]) + stack[i + 1] * k[..., None])) * sel[..., None]
    return out

def over(canvas, layer, gain=1.):
    return canvas * (1 - np.clip(layer[..., 3:], 0, 1)) + layer[..., :3] * gain

def light(canvas, layer, gain):               # glowing text only adds light
    return canvas + layer[..., :3] * gain

def plane_text(lines, w, h, size, lead, x, y, **k):
    t = Image.new("RGBA", (w, h), (0, 0, 0, 0)); write(ImageDraw.Draw(t), lines, x, y, size, lead, **k); return t

gy, gx = np.mgrid[0:H, 0:W].astype(np.float32)
def spot(x, y, rx, ry, col, k):
    return np.exp(-(((gx - x) / rx) ** 2 + ((gy - y) / ry) ** 2))[..., None] * np.array(col, np.float32) / 255 * k

base = np.zeros((H, W, 3), np.float32) + np.array([5, 7, 16], np.float32) / 255
base += spot(1250, 520, 1050, 620, (46, 60, 170), .42) + spot(560, 260, 760, 520, (20, 120, 170), .22)
base += spot(1950, 700, 700, 700, (130, 40, 160), .26)

# Sheets of code receding behind the page.
yaw = np.deg2rad(27); ux, uz = np.cos(yaw), np.sin(yaw)
def sheet(o, w, h): return homography(o, (w * ux, 0, w * uz), (0, h, 0), 2400, 1600)
far = plane_text(FAR + FAR[:6], 2400, 1600, 40, 52, 160, 60)
far2 = plane_text(FAR[12:] + FAR[:18], 2400, 1600, 40, 52, 160, 60)
for tex, o, size, b, gain in ((far2, (-2600, -2100, 5200), (5200, 3500), 9, .20), (far, (-300, -1700, 4100), (4000, 2700), 6, .26),
                              (far2, (-2350, -1350, 3300), (2700, 1850), 4.5, .24)):
    lay, _ = warp(tex, sheet(o, *size)); lay = blur(lay, b)
    base = light(base, lay, gain * 2.1) + blur(lay, 40)[..., :3] * gain * 1.2

# The page itself: smoked glass, then its light.
TW, TH = 2700, 1590
glass = Image.new("RGBA", (TW, TH), (0, 0, 0, 0)); d = ImageDraw.Draw(glass)
d.rounded_rectangle((20, 20, TW - 20, TH - 20), 46, fill=(9, 12, 28, 214))
d.rounded_rectangle((20, 20, TW - 20, TH - 20), 46, outline=(130, 160, 255, 150), width=4)
d.rectangle((24, 128, TW - 24, 131), fill=(110, 135, 230, 70))
LEAD, TOP = 53, 172
active = next(i for i, line in enumerate(CODE) if "await" in line)
d.rectangle((24, TOP + active * LEAD - 6, TW - 24, TOP + (active + 1) * LEAD - 8), fill=(70, 90, 190, 66))
ink = Image.new("RGBA", (TW, TH), (0, 0, 0, 0)); d = ImageDraw.Draw(ink)
for i, c in enumerate(((255, 95, 87), (254, 188, 46), (40, 200, 64))):
    d.ellipse((70 + i * 58, 58, 104 + i * 58, 92), fill=c + (255,))
d.text((TW / 2, 75), "universe.ts", font=font(36, 400), fill=(150, 170, 225, 255), anchor="mm")
cw = write(d, CODE, 190, TOP, 40, LEAD, weight=500)
cur = 190 + cw * (2 + len(CODE[active])) + 6
d.rectangle((cur, TOP + active * LEAD - 2, cur + 6, TOP + (active + 1) * LEAD - 12), fill=(140, 230, 255, 255))

X0, Y0, PW = -612, -492, 1410.
PH = PW * TH / TW
hp = homography((X0, Y0, 1700), (PW * ux, 0, PW * uz), (0, PH, 0), TW, TH)
g, w = warp(glass, hp); t, _ = warp(ink, hp)
focus = 1 / 2020.
g, t = dof(g, w, focus, 9), dof(t, w, focus, 13)

# Its reflection on a dark, glossy floor.
floor = Y0 + PH + 30
hr = homography((X0, floor * 2 - Y0, 1700), (PW * ux, 0, PW * uz), (0, -PH, 0), TW, TH)
rg, rw = warp(glass, hr); rt, _ = warp(ink, hr)
drop = np.clip((gy / 1 - (CY + F * floor * np.maximum(rw, 0))) / 520, 0, 1)
fade = ((1 - drop) ** 2.2)[..., None]
rt = blur(rt, 5) * fade; rg = blur(rg, 5) * fade
base = base + blur(t, 70)[..., :3] * 1.5                       # the light it throws around
base = over(base, rg * .30) + rt[..., :3] * .55 + blur(rt, 22)[..., :3] * .7
sh = blur(g[..., 3:], 40); base *= 1 - .5 * np.clip(sh, 0, 1)
img = over(base, g)
core = t[..., :3]
grey = core.mean(axis=2, keepdims=True)
core = np.clip(grey + (core - grey) * 1.55, 0, None)       # neon, not pastel
img = img + core * 1.05 + np.clip(core - .45, 0, 1) * .5
for s, k in ((2.5, .9), (8, 1.15), (24, 1.25), (70, 1.3)):
    img += blur(core, s) * k
img += np.clip(g[..., :3] - g[..., 3:] * .12, 0, 1) * .35

# Dust in the light.
dust = np.zeros((H, W, 3), np.float32)
for _ in range(150):
    x, y, r = rng.uniform(0, W), rng.uniform(0, H * .92), rng.choice([1.2, 1.8, 3, 6, 11], p=[.4, .3, .17, .09, .04])
    c = np.array(COL[rng.choice(["fn", "kw", "type", "prop"])], np.float32) / 255
    y0, y1, x0, x1 = max(int(y - r * 2), 0), min(int(y + r * 2) + 2, H), max(int(x - r * 2), 0), min(int(x + r * 2) + 2, W)
    q = np.hypot(gx[y0:y1, x0:x1] - x, gy[y0:y1, x0:x1] - y)
    dust[y0:y1, x0:x1] += np.clip(r + .5 - q, 0, 1)[..., None] * c * rng.uniform(.25, .8) / (1 + r * .55)
img += dust + blur(dust, 7) * 1.5

vig = 1 - .50 * np.clip(np.hypot((gx - 1180) / 1750, (gy - 620) / 1250), 0, 1.3) ** 2.4
img *= vig[..., None]
img = 1 - np.exp(-np.clip(img, 0, None) * 1.25)               # soft shoulder, no clipping
img = np.clip(img * 255 + rng.normal(0, .9, img.shape) , 0, 255).astype(np.uint8)
Image.fromarray(img).save(sys.argv[1])
