"""Layered code desktop: far code, page, terminal, calendar, floor. Usage: python -X utf8 build.py"""
import base64, html, json, os, random, re, subprocess, tempfile, datetime as D
HERE = os.path.dirname(os.path.abspath(__file__)); GH = os.path.join(HERE, "..", "github")
b64 = lambda f: base64.b64encode(open(os.path.join(GH, "font", f), "rb").read()).decode()
src = open(os.path.join(HERE, "..", "render.py"), encoding="utf-8").read()
CODE = re.search(r"CODE = '''(.*?)'''", src, re.S)[1]; FAR = re.search(r"FAR = '''(.*?)'''", src, re.S)[1]
TOK = re.compile(re.search(r"TOK = re.compile\(r'''(.*?)'''\)", src, re.S)[1])
def paint(t):
    return "".join(html.escape(m.group()) if m.lastgroup == "sp" else f'<i class="{m.lastgroup}">{html.escape(m.group())}</i>' for m in TOK.finditer(t))
lines = "".join(f'<div class="{"cur" if "await" in l else ""}"><u>{i}</u>{paint(l)}{"<q></q>" if "await" in l else ""}</div>' for i, l in enumerate(CODE.split("\n"), 1))
far = "".join(f"<div>{paint(l) or '&nbsp;'}</div>" for l in (FAR + "\n\n" + FAR).split("\n"))
days = json.load(open(os.path.join(GH, "days.json"))); a = D.date(2026, 7, 5)
pick = [d for d in days if a <= D.date.fromisoformat(d[0]) < a + D.timedelta(98)]
cal = "".join(f'<s class="l{l}"></s>' for _, l, _ in pick)
R = random.Random(5)
dust = "".join(f'<circle cx="{R.uniform(150,1270):.0f}" cy="{R.uniform(30,790):.0f}" r="{R.choice([.5,.7,.9,1.3])}" opacity="{R.uniform(.25,.9):.2f}"/>' for _ in range(110))
nodes = [(700,618),(812,664),(905,610),(884,452),(934,330),(960,190),(870,96),(1010,40),(1120,30),(770,712),(620,742),(470,722),(180,664),(120,700),(212,610),(560,640)]
links = [(0,1),(1,2),(2,3),(3,4),(4,5),(5,6),(6,7),(7,8),(1,9),(9,10),(12,13),(12,14)]
net = "".join(f'<path d="M{nodes[p][0]} {nodes[p][1]}L{nodes[q][0]} {nodes[q][1]}"/>' for p, q in links) + "".join(f'<circle cx="{x}" cy="{y}" r="1.7"/>' for x, y in nodes)
slab = lambda n, c: "".join(f'<div class="slab" style="transform:translateZ(-{i*1.2:.1f}px);background:{c}"></div>' for i in range(n, 0, -1))
page = f'''<!doctype html><meta charset="utf-8"><style>
@font-face{{font-family:J;src:url(data:font/woff2;base64,{b64("la400.woff2")})}} @font-face{{font-family:J;font-weight:700;src:url(data:font/woff2;base64,{b64("la700.woff2")})}}
*{{box-sizing:border-box;margin:0}} i{{font-style:normal}} body{{width:1280px;height:800px;overflow:hidden;position:relative;font:400 11px J;background:#060b13}}
.bg{{position:absolute;inset:0;background:radial-gradient(560px 420px at 43% 34%,#1c4a7a88,transparent 72%),radial-gradient(520px 420px at 80% 30%,#123a5a77,transparent 72%),radial-gradient(420px 300px at 62% 66%,#14507066,transparent 72%),radial-gradient(500px 360px at 8% 40%,#1a2f5c66,transparent 72%),linear-gradient(#0a1422,#050910)}}
.kw{{color:#c792ff}} .str{{color:#ffb37a}} .num{{color:#ffd37a}} .com{{color:#71819f}} .fn{{color:#62d0ff}} .type{{color:#5af0d0}} .op{{color:#a9b9d6}} .id{{color:#dbe6ff}} .prop{{color:#ff86bd}}
.far{{position:absolute;white-space:pre;line-height:1.55;transform-origin:0 0}} .fars{{position:absolute;inset:0;-webkit-mask:linear-gradient(#000 60%,transparent 80%)}}
.stage{{position:absolute;inset:0;perspective:900px;perspective-origin:560px 316px}} .stage>*{{position:absolute;transform-style:preserve-3d}}
.slab{{position:absolute;inset:0;border-radius:inherit}}
.win{{left:240px;top:53px;width:773px;height:447px;border-radius:15px;transform-origin:0 50%;transform:rotateY(25.9deg)}}
.face{{position:absolute;inset:0;border-radius:inherit;overflow:hidden;background:linear-gradient(115deg,#2b3646f2,#1a2230f4 38%,#121926f6 75%,#1a2536f2);box-shadow:inset 0 0 0 1px #8fb4e03d,inset 2px 1.5px 0 #d8ecff66,inset -1px -1px 0 #5a86b84d,inset 0 34px 60px -34px #a8d0ff33}}
.face:after{{content:"";position:absolute;inset:0;background:linear-gradient(112deg,#ffffff14 0,#ffffff08 22%,transparent 22.3%)}}
.bar{{height:34px;display:flex;align-items:center;gap:8px;padding:0 16px;background:linear-gradient(#ffffff12,#ffffff05);border-bottom:1px solid #9cc4f024;color:#c9d6ea}} .bar b{{width:11px;height:11px;border-radius:9px;box-shadow:0 0 7px currentColor,inset 0 1px 1px #ffffff90}} .bar em{{position:absolute;left:0;right:0;text-align:center;font-style:normal;font-size:11px}}
.code{{padding:7px 0;font-size:11.4px;line-height:15.35px;white-space:pre;text-shadow:0 0 7px color-mix(in srgb,currentColor 60%,transparent)}} .code i{{text-shadow:0 0 1px currentColor,0 0 9px color-mix(in srgb,currentColor 65%,transparent)}}
.code u{{display:inline-block;width:46px;padding-right:18px;text-align:right;color:#5f6f8c;text-decoration:none;text-shadow:none}} .cur{{background:linear-gradient(90deg,#4f8fd84d,#4f8fd81a)}} .cur q{{quotes:none;display:inline-block;width:2px;height:12px;background:#9be4ff;box-shadow:0 0 9px 1px #5fd0ff;vertical-align:-2px;margin-left:2px}}
.sb{{position:absolute;right:7px;top:44px;width:5px;height:150px;border-radius:5px;background:#a9c6ea3d}}
.cast{{position:absolute;filter:blur(26px);background:#000}}
.term{{left:484px;top:453px;width:398px;height:120px;border-radius:11px;transform-origin:0 50%;transform:translateZ(1px) rotateZ(-3.4deg) rotateY(19deg) rotateX(3deg)}}
.term .face{{background:linear-gradient(115deg,#3a4859f5,#222c3bf6 45%,#1a2331f7);box-shadow:inset 0 0 0 1px #a6caf04d,inset 1.5px 1.5px 0 #e4f2ff80,inset -1px -1px 0 #6fa0d455}}
.term .bar{{height:31px;font-weight:700;color:#f2f7ff;font-size:13px;justify-content:space-between}} .term pre{{font:11px/16.6px J;padding:9px 14px;color:#e6eefc}}
.cal{{left:893px;top:402px;width:212px;height:122px;border-radius:10px;transform-origin:0 50%;transform:rotateY(-14deg) rotateZ(1deg)}} .cal .face{{background:linear-gradient(130deg,#22303af0,#111a22f4);padding:9px 10px}}
.grid{{display:grid;grid-template-rows:repeat(7,11px);grid-auto-flow:column;grid-auto-columns:11px;gap:2.6px;margin-top:5px}} .grid s{{border-radius:2px;background:#1d2a30}} .grid .l1{{background:#1c6b3c}} .grid .l2{{background:#2aa556}} .grid .l3{{background:#4bd675;box-shadow:0 0 5px #4bd67599}} .grid .l4{{background:#8dfba6;box-shadow:0 0 8px #6dff93}}
.floor{{position:absolute;left:-700px;top:560px;width:2700px;height:900px;transform-origin:50% 0;transform:perspective(520px) rotateX(72deg);background:repeating-linear-gradient(90deg,#59b8ff66 0 1.2px,transparent 1.2px 90px),repeating-linear-gradient(0deg,#59b8ff66 0 1.2px,transparent 1.2px 90px);-webkit-mask:radial-gradient(46% 62% at 50% 22%,#000,transparent)}}
</style><div class="bg"></div>
<div class="fars"><div class="far" style="left:-60px;top:70px;font-size:13px;opacity:.42;filter:blur(2.6px);transform:perspective(900px) rotateY(24deg)">{far}</div>
<div class="far" style="left:610px;top:-26px;font-size:12px;opacity:.40;filter:blur(2.2px);transform:perspective(900px) rotateY(24deg)">{far}</div>
<div class="far" style="left:240px;top:-40px;font-size:8px;opacity:.26;filter:blur(1.6px);transform:perspective(900px) rotateY(24deg)">{far}</div>
<div class="far" style="left:850px;top:260px;font-size:9px;opacity:.26;filter:blur(1.8px);transform:perspective(900px) rotateY(24deg)">{far}</div></div>
<div class="floor" style="filter:blur(3px);opacity:.55"></div><div class="floor" style="opacity:.42"></div>
<svg style="position:absolute;inset:0" width="1280" height="800"><g stroke="#5cc0ff" stroke-width=".8" fill="#a8e4ff" opacity=".30">{net}</g><g fill="#8fdcff" stroke="none" style="filter:drop-shadow(0 0 4px #4cc3ff)">{"".join(f'<circle cx="{x}" cy="{y}" r="1.8"/>' for x, y in nodes)}{dust}</g></svg>
<div class="cast" style="left:262px;top:110px;width:600px;height:430px;opacity:.75;transform:skewY(-4deg);border-radius:40px"></div>
<div class="stage"><div class="cal">{slab(7, "#0c1319")}<div class="face"><div style="font-size:7px;color:#8fa6b8;display:flex;justify-content:space-between;width:188px"><span>Jul</span><span>Aug</span><span>Sep</span><span>Oct</span></div><div class="grid">{cal}</div></div></div></div>
<div class="stage"><div class="win">{slab(11, "linear-gradient(90deg,#8fb3d8,#26374c 6%,#0c131d)")}<div class="face"><div class="bar"><b style="background:#ff5f57;color:#ff5f5780"></b><b style="background:#febc2e;color:#febc2e80"></b><b style="background:#28c840;color:#28c84080"></b><em>universe.ts</em></div><div class="code">{lines}</div><div class="sb"></div></div></div></div>
<div class="cast" style="left:488px;top:486px;width:362px;height:112px;opacity:.85;filter:blur(20px);transform:rotate(-5deg)"></div>
<div class="stage" style="perspective-origin:640px 400px"><div class="term">{slab(9, "linear-gradient(90deg,#9dbfe0,#2a3b50 8%,#0e1621)")}<div class="face"><div class="bar">Terminal<span style="font-weight:400;font-size:14px;color:#b9c8dc">×</span></div><pre>$ npm run dev --host
<span style="color:#58e38a">✓</span> <span style="color:#6fdcff">Vite</span> · <span style="color:#6be79a">dev server running at</span> <span style="color:#6fdcff">http://localhost:5173/</span>
<span style="color:#ffd37a">[git:main]</span> · github.com/lamvu-ha
<span style="color:#6fb6ff">[build]</span> <span style="color:#6be79a">compiled successfully</span></pre></div></div></div>
<div style="position:absolute;inset:0;background:radial-gradient(75% 85% at 47% 42%,transparent 55%,#02050acc)"></div>'''
open(os.path.join(HERE, "page.html"), "w", encoding="utf-8").write(page)
out = os.path.join(HERE, "..", "hinh-nen-chieu-sau.png")
with tempfile.TemporaryDirectory(ignore_cleanup_errors=True) as t:
    subprocess.run([r"C:\Program Files (x86)\Microsoft\Edge\Application\msedge.exe", "--headless=new", "--disable-gpu", "--hide-scrollbars", "--user-data-dir=" + t,
                    "--force-device-scale-factor=2", "--window-size=1280,800", "--screenshot=" + os.path.abspath(out), "file:///" + os.path.join(HERE, "page.html").replace("\\", "/")], timeout=60, capture_output=True)
