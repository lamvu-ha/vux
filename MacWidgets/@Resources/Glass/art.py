"""Draws the raised icons over the widgets with Edge: art.png and art-music.png for dark glass, art-sang.png and art-music-sang.png for light, weather-*.png."""
import json, math, os, random, subprocess, sys, tempfile
from PIL import Image
HERE = os.path.dirname(os.path.abspath(__file__))
EDGE = r"C:\Program Files (x86)\Microsoft\Edge\Application\msedge.exe"
DEFS = '''<defs><linearGradient id="red" x2="0" y2="1"><stop stop-color="#ff7166"/><stop offset="1" stop-color="#e02d38"/></linearGradient>
<linearGradient id="pink" x2="0" y2="1"><stop stop-color="#ff6f7f"/><stop offset="1" stop-color="#f0213f"/></linearGradient>
<linearGradient id="fb" x2="0" y2="1"><stop stop-color="#4aa6ea"/><stop offset="1" stop-color="#1f78c8"/></linearGradient>
<linearGradient id="ff" x2="0" y2="1"><stop stop-color="#8fd6ff"/><stop offset="1" stop-color="#3a9ff0"/></linearGradient>
<linearGradient id="met" x2=".6" y2="1"><stop stop-color="#e4e6ec"/><stop offset=".5" stop-color="#9a9daa"/><stop offset="1" stop-color="#5a5d6b"/></linearGradient>
<linearGradient id="moon" x2=".5" y2="1"><stop stop-color="#f4f5fa"/><stop offset="1" stop-color="#9aa0b8"/></linearGradient>
<radialGradient id="sun" cx=".4" cy=".35"><stop stop-color="#fff3b0"/><stop offset=".55" stop-color="#ffc83c"/><stop offset="1" stop-color="#ff9a1f"/></radialGradient>
<radialGradient id="halo"><stop offset=".45" stop-color="#ffc83c" stop-opacity=".55"/><stop offset="1" stop-color="#ffc83c" stop-opacity="0"/></radialGradient>
<linearGradient id="cl" x2="0" y2="1"><stop stop-color="#ffffff"/><stop offset="1" stop-color="#a9c4e6"/></linearGradient>
<linearGradient id="dk" x2="0" y2="1"><stop stop-color="#c3cedd"/><stop offset="1" stop-color="#6f819b"/></linearGradient>
<linearGradient id="gl" x2="0" y2="1"><stop stop-color="#fff" stop-opacity=".45"/><stop offset=".5" stop-color="#fff" stop-opacity="0"/></linearGradient>
<radialGradient id="disc" cx=".4" cy=".3"><stop stop-color="#2b3645"/><stop offset="1" stop-color="#10161f"/></radialGradient>
<linearGradient id="paper" x2="0" y2="1"><stop stop-color="#ffffff"/><stop offset="1" stop-color="#e9e7ef"/></linearGradient>
<linearGradient id="lw"><stop stop-color="#7c5fd0" stop-opacity=".35"/><stop offset="1" stop-color="#b08cf5"/></linearGradient><linearGradient id="rw"><stop stop-color="#7f8cf2"/><stop offset="1" stop-color="#4f8fe0" stop-opacity=".35"/></linearGradient>
<linearGradient id="lwd"><stop stop-color="#4b2bb0" stop-opacity=".45"/><stop offset="1" stop-color="#5a30c8"/></linearGradient><linearGradient id="rwd"><stop stop-color="#3a45d0"/><stop offset="1" stop-color="#0f57b8" stop-opacity=".45"/></linearGradient>
<linearGradient id="none" x2=".6" y2="1"><stop stop-color="#5b4a8c"/><stop offset="1" stop-color="#2a2145"/></linearGradient>
<filter id="bl" x="-40%" y="-40%" width="180%" height="190%"><feGaussianBlur stdDeviation="2.4"/></filter><filter id="sh" x="-40%" y="-40%" width="180%" height="190%"><feDropShadow dy="2.5" stdDeviation="2.4" flood-opacity=".55"/></filter>
<filter id="gw" x="-60%" y="-60%" width="220%" height="220%"><feGaussianBlur stdDeviation="2.2" result="b"/><feMerge><feMergeNode in="b"/><feMergeNode in="SourceGraphic"/></feMerge></filter></defs>'''
rnd = random.Random(4)

ticks = "".join(f'<line x1="100" y1="{24 if i % 5 else 23}" x2="100" y2="{27 if i % 5 else 29}" stroke="#fff" stroke-opacity="{.45 if i % 5 else .95}" stroke-width="{.8 if i % 5 else 1.7}" transform="rotate({i * 6} 100 100)"/>' for i in range(60))
def gear(cx, cy, r):
    t = "".join(f'<rect x="{cx - 1.5}" y="{cy - r}" width="3" height="6" rx="1" transform="rotate({i * 15} {cx} {cy})"/>' for i in range(24))
    ring = lambda a, b: f'M{cx - a} {cy}a{a} {a} 0 1 0 {2 * a} 0a{a} {a} 0 1 0 {-2 * a} 0zM{cx - b} {cy}a{b} {b} 0 1 1 {2 * b} 0a{b} {b} 0 1 1 {-2 * b} 0z'
    spokes = "".join(f'<rect x="{cx - 1.7}" y="{cy - 17}" width="3.4" height="17" transform="rotate({i * 120} {cx} {cy})"/>' for i in range(3))
    return f'<g fill="url(#met)" filter="url(#sh)">{t}<path fill-rule="evenodd" d="{ring(21, 15.5)}"/><path fill-rule="evenodd" d="{ring(13.2, 11.6)}" opacity=".55"/>{spokes}<circle cx="{cx}" cy="{cy}" r="4.6"/></g><circle cx="{cx}" cy="{cy}" r="1.9" fill="#2a2638"/>'
def sound(x0, way):                          # decorative sound wave beside the music icon
    env = lambda k: math.exp(-((k - .55) / .33) ** 2) * (.40 + .60 * abs(math.sin(k * 23 + way)))
    return "".join(f'<rect x="{x0 + i * 2.7:.1f}" y="{671 - h:.1f}" width="1.5" height="{2 * h:.1f}" rx=".7"/>' for i, h in ((i, 1.6 + 17 * env(i / 17 if way else 1 - i / 17)) for i in range(18)))
days = json.load(open(os.path.join(HERE, "days.json"), encoding="utf-8"))[-96:]      # GitHub contributions: two days a column
GREEN = ["#6fd99a2b", "#1f7a45", "#2fa95c", "#4fd67c", "#8bf7a8"]
def cells(days, x, y):                        # GitHub contributions: two days a column
    return "".join(f'<rect x="{x + i // 2 * 7:.1f}" y="{y + i % 2 * 7.6:.1f}" width="5.8" height="6.2" rx="1.1" fill="{GREEN[d[1]]}"/>' for i, d in enumerate(days))
# What moves is not in the glass: wave.exe (live.cpp) draws it from hinh.png, twelve cells of 100 x 100, and luoi.txt
ART = ""
plain = gear(50, 50, 25).replace(' filter="url(#sh)"', "")
cell = lambda i, b: f'<g transform="translate({i % 4 * 100} {i // 4 * 100})">{b}</g>'
SPRITES = "".join(cell(*a) for a in ((0, plain), (1, '<g filter="url(#bl)" opacity=".6">' + plain.replace("url(#met)", "#000") + '</g>'), (2, '''<g transform="translate(-101 -307)"><path d="M143 335a23 23 0 1 0 30 31a21 21 0 0 1-30-31z" fill="url(#moon)" filter="url(#sh)"/></g>'''),
    (3, '''<g transform="translate(-101 -205)" filter="url(#sh)"><path d="M125 238a4 4 0 0 1 4-4h13l5 5h26a4 4 0 0 1 4 4v29h-52z" fill="url(#fb)"/></g>'''), (4, '''<g transform="translate(-101 -205)" filter="url(#sh)"><rect x="125" y="243" width="52" height="34" rx="4.5" fill="url(#ff)"/><rect x="125.6" y="243.6" width="50.8" height="14" rx="4" fill="url(#gl)"/></g>'''), (5, '''<g transform="translate(-50 -621)"><g filter="url(#sh)"><rect x="71" y="642" width="58" height="58" rx="14" fill="url(#pink)"/></g><rect x="71.6" y="642.6" width="56.8" height="28" rx="13.5" fill="url(#gl)" opacity=".6"/>
<g transform="translate(100 671) scale(1.12) translate(-100 -659)"><path transform="translate(100 659) scale(1.18) translate(-99.5 -659.5)" d="M93 669.5v-17.2l15-3.6v16.4" fill="none" stroke="#fff" stroke-width="2.6" stroke-linejoin="round"/><path d="M92.5 653.5l18-4.3" stroke="#fff" stroke-width="4.4"/><ellipse cx="89.3" cy="671" rx="4.6" ry="3.7" fill="#fff"/><ellipse cx="107" cy="666" rx="4.6" ry="3.7" fill="#fff"/></g></g>'''),
    (6, '<circle cx="50" cy="50" r="30" fill="url(#sun)"/>'), (11, '''<g transform="translate(1 -205)"><rect x="14" y="220" width="70" height="70" rx="18" fill="url(#paper)"/><path d="M14 243v-5a18 18 0 0 1 18-18h34a18 18 0 0 1 18 18v5z" fill="url(#red)"/></g>''')))
SOLO = ""
CARD = f"""<g filter="url(#sh)"><rect x="26" y="436" width="148" height="148" rx="9" fill="url(#none)"/></g><g transform="translate(100 510) scale(2.1) translate(-100 -659)" opacity=".9"><path transform="translate(100 659) scale(1.18) translate(-99.5 -659.5)" d="M93 669.5v-17.2l15-3.6v16.4" fill="none" stroke="#fff" stroke-width="2.6" stroke-linejoin="round"/><path d="M92.500 653.5l18-4.3" stroke="#fff" stroke-width="4.4"/><ellipse cx="89.3" cy="671" rx="4.6" ry="3.7" fill="#fff"/><ellipse cx="107" cy="666" rx="4.6" ry="3.7" fill="#fff"/></g>
<g fill="#fff" fill-opacity=".55" stroke="#fff" stroke-opacity=".55"><path d="M27.500 711.300h1.800l3-2.500v8.400l-3-2.500h-1.800z" stroke-width=".8" stroke-linejoin="round"/><path d="M162 711.300h1.800l3-2.500v8.400l-3-2.500h-1.800z" stroke-width=".8" stroke-linejoin="round"/><path d="M168.600 711.200a2.600 2.600 0 0 1 0 3.600M170.300 709.800a4.700 4.700 0 0 1 0 6.400M172 708.400a6.800 6.800 0 0 1 0 9.200" fill="none" stroke-width=".85" stroke-linecap="round"/></g>
<rect x="70" y="735" width="60" height="19" rx="9.500" fill="#fff" fill-opacity=".14"/>
<g transform="translate(-4.5 0)"><g fill="none" stroke="#fff" stroke-width=".8" stroke-linecap="round"><path d="M83.800 747.400a3.900 3.900 0 1 1 4.400 0M83.900 745.300a2.300 2.300 0 1 1 4.200 0M83.100 749a5.600 5.600 0 1 1 5.800 0" /></g><path d="M86 744.9l3.1 4.2h-6.2z" fill="#fff"/></g>"""

cloud = lambda x, y, k, f: f'<g transform="translate({x} {y}) scale({k})" filter="url(#sh)"><path d="M16 46a15 15 0 0 1 1-30a21 21 0 0 1 40-3a16.500 16.500 0 0 1 3 33z" fill="url(#{f})"/><path d="M19 20a18 18 0 0 1 32-6" fill="none" stroke="#fff" stroke-opacity=".8" stroke-width="2.4" stroke-linecap="round"/></g>'
sun = lambda x, y, r: f'<circle cx="{x}" cy="{y}" r="{r * 1.75}" fill="url(#halo)"/><circle cx="{x}" cy="{y}" r="{r}" fill="url(#sun)" filter="url(#sh)"/>'
drops = lambda c: "".join(f'<path d="M{x} {y}l-4 10" stroke="{c}" stroke-width="3" stroke-linecap="round"/>' for x, y in ((28, 63), (43, 67), (58, 63), (72, 67)))
moon = lambda x, y, k: f'<path transform="translate({x} {y}) scale({k})" d="M-8-20a22 22 0 1 0 28 29a19 19 0 0 1-28-29z" fill="url(#moon)" filter="url(#sh)"/>'
W = {"clear": sun(50, 42, 24), "clear-night": moon(48, 44, 1.25), "partly-night": moon(64, 30, .95) + cloud(8, 24, 1.05, "cl"), "none": "", "partly": sun(62, 30, 19) + cloud(8, 24, 1.05, "cl"), "cloudy": sun(64, 32, 21) + cloud(6, 25, 1.12, "cl"), "cloudy-night": moon(72, 26, 1.0) + cloud(6, 25, 1.12, "cl"),
     "fog": cloud(12, 6, 1.02, "dk") + "".join(f'<path d="M{x} {y}h{l}" stroke="#d6e4f5" stroke-opacity=".85" stroke-width="4" stroke-linecap="round"/>' for x, y, l in ((16, 62, 58), (28, 71, 56), (18, 80, 44))),
     "rain": cloud(12, 8, 1.05, "dk") + drops("#5bbcff"), "storm": cloud(12, 6, 1.05, "dk") + drops("#5bbcff") + '<path d="M50 50l-12 18h9l-5 17 17-22h-9l6-13z" fill="url(#sun)" filter="url(#sh)"/>',
     "snow": cloud(12, 8, 1.05, "cl") + "".join(f'<circle cx="{x}" cy="{y}" r="3" fill="#fff"/>' for x, y in ((28, 66), (44, 74), (58, 65), (72, 74)))}

def shot(body, w, h, out):
    with tempfile.TemporaryDirectory(ignore_cleanup_errors=True) as t:
        page, png = os.path.join(t, "p.html"), os.path.join(t, "p.png")
        open(page, "w", encoding="utf-8").write(f'<!doctype html><meta charset="utf-8"><body style="margin:0;background:transparent"><svg xmlns="http://www.w3.org/2000/svg" width="{w}" height="{h}">{DEFS}{body}</svg>')
        subprocess.run([EDGE, "--headless=new", "--disable-gpu", "--hide-scrollbars", "--user-data-dir=" + os.path.join(t, "u"), "--default-background-color=00000000",
                        "--force-device-scale-factor=2", "--window-size=900,900", "--screenshot=" + png, "file:///" + page.replace("\\", "/")], timeout=60, capture_output=True)
        im = Image.open(png).convert("RGBA").crop((0, 0, w * 2, h * 2)); im.load()
    return im
def light(body):                              # the same drawing for light glass: dark lines, deeper colours
    for a, b in INKS: body = body.replace(a, b)
    return body
INKS = [('stroke="#fff" stroke-opacity=".13"', 'stroke="#141218" stroke-opacity=".20"'), ('r="78" fill="#fff" fill-opacity=".055"', 'r="78" fill="#fff" fill-opacity=".13"'), *((f'stroke="#fff" stroke-opacity="{a}" stroke-width="{b}" transform="rotate', f'stroke="#141218" stroke-opacity="{c}" stroke-width="{b}" transform="rotate') for a, b, c in ((.45, .8, .55), (.95, 1.7, .95))),
        *zip(GREEN, ("#14121822", "#1f8a49", "#17763d", "#0f6030", "#084a22")), ('<g fill="url(#lw)">', '<g fill="url(#lwd)">'), ('<g fill="url(#rw)">', '<g fill="url(#rwd)">'),
        ('<g fill="#fff" fill-opacity=".55" stroke="#fff" stroke-opacity=".55">', '<g fill="#141218" fill-opacity=".72" stroke="#141218" stroke-opacity=".72">'), ('rx="9.500" fill="#fff" fill-opacity=".14"', 'rx="9.500" fill="#fff" fill-opacity=".34"'), ('<g fill="none" stroke="#fff" stroke-width=".8" stroke-linecap="round">', '<g fill="none" stroke="#141218" stroke-width=".8" stroke-linecap="round">'), ('<path d="M86 744.9l3.1 4.2h-6.2z" fill="#fff"/>', '<path d="M86 744.9l3.1 4.2h-6.2z" fill="#141218"/>')]
shot(ART + SOLO, 388, 820, "").save(os.path.join(HERE, "art.png")); shot(ART + CARD, 388, 820, "").save(os.path.join(HERE, "art-music.png"))
shot(light(ART + SOLO), 388, 820, "").save(os.path.join(HERE, "art-sang.png")); shot(light(ART + CARD), 388, 820, "").save(os.path.join(HERE, "art-music-sang.png"))
sheet = shot("".join(f'<g transform="translate({i % 4 * 100} {i // 4 * 100})">{b}</g>' for i, b in enumerate(W.values())), 400, 300, "")
for i, n in enumerate(W): sheet.crop((i % 4 * 200, i // 4 * 200, i % 4 * 200 + 200, i // 4 * 200 + 200)).save(os.path.join(HERE, f"weather-{n}.png"))
sheet.save(os.path.join(sys.argv[1], "sheet.png")) if len(sys.argv) > 1 else None
more = (cell(7, cloud(10, 22, 1.05, "cl")), cell(8, cloud(10, 22, 1.05, "dk")), cell(9, moon(50, 50, 1.25)), cell(10, '<path d="M54 22l-17 27h13l-8 27 25-33h-13l9-21z" fill="url(#sun)" filter="url(#sh)"/>'))
shot(SPRITES + "".join(more), 400, 300, "").save(os.path.join(HERE, "hinh.png"))
open(os.path.join(HERE, "luoi.txt"), "w").write("".join(str(d[1]) for d in days))
