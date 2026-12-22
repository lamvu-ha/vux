"""Builds the GitHub-profile wallpaper (HTML + Edge). Usage: python -X utf8 build.py"""
import json, base64, glob, os, re, subprocess, datetime as D, tempfile
import numpy as np
from PIL import Image, ImageDraw, ImageFilter
HERE = os.path.dirname(os.path.abspath(__file__))
P = lambda *a: os.path.join(HERE, *a)
load = lambda f: json.load(open(P(f), encoding="utf-8"))
b64 = lambda f: base64.b64encode(open(P(f), "rb").read()).decode()

user, repos, days = load("user.json"), load("repos.json"), load("days.json")
count = lambda f: load(f)["total_count"]
stats = [("commits", count("commits.json")), ("PRs", count("prs.json")), ("issues", count("issues.json")),
         ("stars", sum(r["stargazers_count"] for r in repos)), ("repos", user["public_repos"])]

# --- portrait: the profile picture as a grid of red LEDs
im = Image.open(P("avatar_big.img")).convert("RGB")
mask = Image.new("L", im.size, 0); d = ImageDraw.Draw(mask)
d.polygon([(191,178),(190,158),(200,142),(222,134),(246,137),(262,152),(264,178),(267,186),(263,202),(256,206),(250,222),(253,230),
           (268,238),(298,252),(314,268),(322,300),(120,300),(134,268),(152,252),(184,240),(202,229),(205,218),(196,205),(190,200),(188,186)], fill=255)
box, N = (167, 126, 287, 246), 50
g = np.asarray(im.convert("L").filter(ImageFilter.UnsharpMask(3, 160, 0)).crop(box).resize((N, N), Image.BOX), np.float32) / 255
m = np.asarray(mask.crop(box).resize((N, N), Image.BOX), np.float32) / 255
yy = np.linspace(box[1], box[3], N)[:, None]
skin = g[(m > .9) & (yy > 165) & (yy < 215)]
lo, hi = np.percentile(skin, 3), np.percentile(skin, 97)
face = .13 + .87 * np.clip((g - lo) / (hi - lo), 0, 1) ** 1.05
shirt = np.clip((g - .45) / .55, 0, 1) ** 2 * .60
v = np.where(yy > 233, shirt, face) * m
edge = np.clip(m - np.asarray(mask.filter(ImageFilter.MinFilter(5)).crop(box).resize((N, N), Image.BOX), np.float32) / 255, 0, 1)
v = np.clip(v + edge * .42 * (yy < 176), 0, 1)                # rim light, so dark hair reads
def red(k):
    a, b, c = np.array([48, 14, 20.]), np.array([238, 38, 48.]), np.array([255, 178, 170.])
    return a + (b - a) * k / .62 if k < .62 else b + (c - b) * (k - .62) / .38
S = 116 / N
leds = "".join(f'<rect x="{x*S+.2:.2f}" y="{y*S+.2:.2f}" width="{S-.5:.2f}" height="{S-.5:.2f}" rx=".5" fill="rgb({",".join(str(int(c)) for c in (red(v[y,x]) if m[y,x]>.35 else (30,15,20)))})"/>'
               for y in range(N) for x in range(N))

# --- name in a dot-matrix font
G = {"L":"10000 10000 10000 10000 10000 10000 11111","A":"01110 10001 10001 11111 10001 10001 10001","M":"10001 11011 10101 10101 10001 10001 10001",
     "V":"10001 10001 10001 10001 10001 01010 00100","U":"10001 10001 10001 10001 10001 10001 01110","-":"00000 00000 00000 11111 00000 00000 00000",
     "H":"10001 10001 10001 11111 10001 10001 10001"}
name = user["login"].upper(); C, ROWS = 8.3, 9; COLS = 70
on = set(); x0 = (COLS - (len(name) * 7 - 2)) // 2
for i, ch in enumerate(name):
    for r, row in enumerate(G[ch].split()):
        on |= {(x0 + i * 7 + c, r + 1) for c, bit in enumerate(row) if bit == "1"}
dots = "".join(f'<circle cx="{(c+.5)*C:.2f}" cy="{(r+.5)*C:.2f}" r="{3.3 if (c,r) in on else 2.5}" class="{"on" if (c,r) in on else "off"}"/>' for r in range(ROWS) for c in range(COLS))

LOG = [("978c4f2", "(HEAD -> main) ", "AI_MAYHOMES: WhatsApp v0.4.11", "Dec 22, 2026"),
       ("e8d0335", "", "crm: publish source with audited fixes", "Oct 3, 2026"),
       ("c137925", "", "poker: end-to-end collusion detection", "Sep 21, 2026"),
       ("7b775f1", "", "kaggle: PS-s6e9 Top 25 solution", "Sep 8, 2026"),
       ("bb3f892", "", "VTK_Quantum: research and web app", "Jul 24, 2026")]
shas = {c["sha"][:7] for c in load("commits.json")["items"]}; assert all(l[0] in shas for l in LOG)
log = "".join(f'<div class="lg"><i></i><b>{h}</b><span><em>{r}</em>{t}</span><u>{w}</u></div>' for h, r, t, w in LOG)

ICONS = [("typescript","TypeScript"),("javascript","JavaScript"),("python","Python"),("rust","Rust"),("svelte","Svelte"),("react","React"),("vite","Vite"),("tailwindcss","Tailwind"),
         ("nodedotjs","Node.js"),("express","Express"),("fastapi","FastAPI"),("firebase","Firebase"),("pytorch","PyTorch"),("qiskit","Qiskit"),("jupyter","Jupyter"),("docker","Docker")]
def svg(i):
    s = open(P("icons", i + ".svg"), encoding="utf-8").read()
    return f'<svg viewBox="0 0 24 24"><path d="{re.search(r" d=.([^>]*?).(?:/>|>)", s)[1].rstrip(chr(34))}"/></svg>'
stack = "".join(f'<div class="tile">{svg(i)}<span>{t}</span></div>' for i, t in ICONS)

top = max(v for _, v in stats)
def bar(v):
    n = 0 if v == 0 else max(1, round((v / top) ** .5 * 8))   # square root: 1 and 67 both stay visible
    return "".join(f'<s style="background:{c}"></s>' * 3 for c in ["#ff6b6b","#fb4a4d","#ee3338","#d0282e","#b02229","#8d1d25","#6d1a21","#51161c"][8 - n:])
bars = "".join(f'<div class="bar"><b>{v}</b><div class="cells">{bar(v)}</div><span>{k}</span></div>' for k, v in stats)

tot = {}
for f in glob.glob(P("lang", "*.json")):
    for k, n in json.load(open(f, encoding="utf-8")).items():
        if isinstance(n, int): tot[k] = tot.get(k, 0) + n
al = sum(tot.values()); top6 = sorted(tot.items(), key=lambda t: -t[1])[:6]
rows = [(k, n / al * 100) for k, n in top6]; rows.append(("other", 100 - sum(p for _, p in rows)))
LC = ["#ff7472", "#f03a3e", "#b9262d", "#7c1c24", "#d9744a", "#a39a9a", "#55555c"]
cells = [int(p) for _, p in rows]
for i in sorted(range(len(rows)), key=lambda i: cells[i] - rows[i][1])[:100 - sum(cells)]: cells[i] += 1
waffle = "".join(f'<s style="background:{LC[i]}"></s>' * n for i, n in enumerate(cells))
legend = "".join(f'<div><s style="background:{LC[i]}"></s><span>{k.replace("Jupyter Notebook", "Jupyter")}</span><b>{p:.0f}%</b></div>' for i, (k, p) in enumerate(rows))

runs, cur = [], []
for day, lvl, n in days:
    if n: cur.append(day)
    elif cur: runs.append(cur); cur = []
if cur: runs.append(cur)
longest = max(runs, key=len); current = cur or (runs[-1] if days[-2][2] else [])
f = lambda s: D.date.fromisoformat(s).strftime("%b %d, %Y").replace(" 0", " ")
CG = 9.05; start = D.date.fromisoformat(days[0][0]); cal, months, seen = "", "", {(start.year, start.month)}
for day, lvl, n in days:
    t = D.date.fromisoformat(day); k = (t - start).days; wk, wd = divmod(k, 7)
    o = ' stroke="#ffd0cc" stroke-width=".9"' if day in longest else ""
    cal += f'<rect x="{wk*CG+.5:.2f}" y="{wd*CG+12:.2f}" width="7.4" height="7.4" rx="1.4" fill="{["#25161b","#6b1b23","#b3262e","#ee3b40","#ff8a86"][lvl]}"{o}/>'
    if (t.year, t.month) not in seen and wd == 0:
        seen.add((t.year, t.month)); months += f'<text x="{wk*CG:.1f}" y="7">{t:%b}</text>'
total = sum(n for *_, n in days)

html = f'''<!doctype html><meta charset="utf-8"><style>
@font-face{{font-family:J;font-weight:400;src:url(data:font/woff2;base64,{b64("font/la400.woff2")})}}
@font-face{{font-family:J;font-weight:700;src:url(data:font/woff2;base64,{b64("font/la700.woff2")})}}
*{{box-sizing:border-box;margin:0}} body{{width:1280px;height:800px;overflow:hidden;font:400 9px/1.3 J,Consolas,monospace;color:#e9e4e6;
background:radial-gradient(620px 420px at 46% 12%,#3a0f1880,transparent 70%),radial-gradient(520px 520px at 100% 60%,#2a0d1770,transparent 70%),radial-gradient(500px 420px at 4% 100%,#250c1470,transparent 70%),#090b11}}
body:before{{content:"";position:absolute;inset:0;background-image:radial-gradient(#ffffff0c .6px,transparent .8px);background-size:10px 10px}}
.p{{position:absolute;border:1px solid #3a2a31;border-radius:8px;background:radial-gradient(260px 120px at 0 0,#4a121b66,transparent 70%),linear-gradient(#12151dee,#0d1017ee);box-shadow:0 10px 26px #0009,0 0 22px #ff2a3a0d,inset 0 1px 0 #ffffff0d}}
h2{{font:700 10px J;position:absolute;left:11px;top:8px;color:#fff}} h2:first-letter{{color:#ff5a5a}}
.hero{{border-color:#7a2a33;box-shadow:0 0 34px #ff2a3a2e,0 12px 30px #000a,inset 0 0 40px #ff20300f}}
.hero:before,.hero:after{{content:"";position:absolute;left:20%;right:20%;height:1.5px;background:linear-gradient(90deg,transparent,#ff6a62,transparent);filter:drop-shadow(0 0 5px #ff3b3b)}}
.hero:before{{top:-1px}} .hero:after{{bottom:-1px}}
.on{{fill:#ff4646;filter:drop-shadow(0 0 2.4px #ff2a2a)}} .off{{fill:#2c151a}}
.lg{{display:flex;align-items:center;height:15px;position:relative;white-space:nowrap}} .lg i{{width:6px;height:6px;border-radius:9px;background:#ff3b40;box-shadow:0 0 6px #ff3b40;margin-right:9px;z-index:1}}
.lg:first-child i{{background:#ff9a94}} .lg:not(:last-child):after{{content:"";position:absolute;left:2.4px;top:8px;width:1.2px;height:15px;background:#c92a31}}
.lg b{{color:#ff5f5f;font-weight:400;flex:none;width:52px}} .lg em{{color:#ff6d6a;font-style:normal}} .lg span{{flex:1}} .lg u{{color:#8d8a92;text-decoration:none;font-size:8px}}
.tile{{border:1px solid #38303a;border-radius:6px;background:linear-gradient(#241a21,#14161e);display:flex;align-items:center;justify-content:center;gap:6px;font-size:8.6px;box-shadow:inset 0 1px 0 #ff6a6a26}}
.tile svg{{width:15px;height:15px;fill:#fff}}
.bar{{flex:1;display:flex;flex-direction:column;align-items:center;justify-content:flex-end}} .bar b{{font-size:10px;margin-bottom:3px}} .bar span{{font-size:8px;color:#a9a4ab;margin-top:4px}}
.cells{{display:grid;grid-template-columns:repeat(3,9px);gap:1.4px}} .cells s{{height:4.4px;border-radius:1px}} s{{display:block}}
.waf{{position:absolute;left:12px;top:28px;display:grid;grid-template-columns:repeat(10,1fr);gap:2px;width:130px;height:130px}} .waf s{{border-radius:1.6px}}
.leg div{{display:flex;align-items:center;height:18.9px;font-size:9px}} .leg s{{width:7px;height:7px;border-radius:1.5px;margin-right:6px}} .leg span{{flex:1}} .leg b{{font-weight:400;color:#b9b3b8}}
.st{{position:absolute;right:12px;top:5px;width:190px;display:grid;grid-template-columns:auto 1fr;column-gap:10px;row-gap:3px;align-items:baseline}} .st b{{color:#ff4d4f;font-size:15px;text-align:right;text-shadow:0 0 9px #ff2a2a80}} .st span{{font-size:8px;color:#a9a4ab;line-height:1.25}} .st em{{font-style:normal;color:#dcd6da;display:block}}
text{{font:7.4px J;fill:#99949b}}</style>
<div style="position:absolute;left:232px;top:31px;font-size:8.6px;color:#8d8a92"><b style="color:#e9e4e6;font-weight:400">{user["login"]}</b> / README.md</div>
<div class="p hero" style="left:230px;top:46px;width:726px;height:128px"><svg style="position:absolute;left:8px;top:5px;filter:drop-shadow(0 0 3px #ff2a2a55)" width="116" height="116">{leds}</svg>
<svg style="position:absolute;left:134px;top:7px" width="{COLS*C:.0f}" height="{ROWS*C:.0f}">{dots}</svg>
<div style="position:absolute;left:134px;width:581px;top:88px;text-align:center"><b style="font-size:11px;color:#fff;text-shadow:0 0 8px #ff5a5a66">AI apps, web platforms, data science &amp; quantum research</b><div style="color:#d88;margin-top:3px"><span style="color:#ff4646">●</span> github.com/{user["login"]}</div></div></div>
<div class="p" style="left:230px;top:180px;width:436px;height:109px"><h2>$ git log --graph</h2><div style="position:absolute;left:12px;right:12px;top:27px">{log}</div></div>
<div class="p" style="left:672px;top:180px;width:284px;height:109px"><h2>$ git stats</h2><div style="position:absolute;left:10px;right:10px;top:20px;bottom:8px;display:flex">{bars}</div></div>
<div class="p" style="left:230px;top:295px;width:726px;height:93px"><h2>$ ls stack/</h2><div style="position:absolute;left:11px;right:11px;top:26px;bottom:9px;display:grid;grid-template-columns:repeat(8,1fr);gap:5px">{stack}</div></div>
<div class="p" style="left:230px;top:394px;width:726px;height:103px"><h2>$ git log --since="1 year ago"</h2><svg style="position:absolute;left:12px;top:24px" width="484" height="78">{months}{cal}</svg>
<div class="st"><b>{total}</b><span><em>contributions</em>{f(days[0][0])} – {f(days[-1][0])}</span><b>{len(current)}</b><span><em>days, current streak</em>{f(current[0])} – {f(current[-1])}</span><b>{len(longest)}</b><span><em>days, longest streak</em>{f(longest[0])} – {f(longest[-1])}</span></div></div>
<div class="p" style="left:230px;top:503px;width:458px;height:219px;background:radial-gradient(260px 120px at 0 0,#4a121b40,transparent 70%),#0d1017aa"><h2 style="left:auto;right:12px">$ date &amp;&amp; news</h2></div>
<div class="p" style="left:694px;top:503px;width:262px;height:219px"><h2>$ cloc --languages</h2><div class="waf">{waffle}</div><div class="leg" style="position:absolute;left:150px;right:11px;top:27px">{legend}</div>
<div style="position:absolute;left:12px;right:12px;bottom:12px;border-top:1px solid #33262d;padding-top:8px;color:#8d8a92;font-size:8px">{len(repos)} public repos · joined GitHub {f(user["created_at"][:10])}</div></div>'''
open(P("page.html"), "w", encoding="utf-8").write(html)
out = os.path.join(os.path.dirname(HERE), "hinh-nen-github.png")
with tempfile.TemporaryDirectory(ignore_cleanup_errors=True) as t:
    subprocess.run([r"C:\Program Files (x86)\Microsoft\Edge\Application\msedge.exe", "--headless=new", "--disable-gpu", "--hide-scrollbars", "--user-data-dir=" + t,
                    "--force-device-scale-factor=2", "--window-size=1280,800", "--screenshot=" + out, "file:///" + P("page.html").replace("\\", "/")], timeout=60, capture_output=True)
print(Image.open(out).size, stats, [(k, round(p, 1)) for k, p in rows], len(current), len(longest))
