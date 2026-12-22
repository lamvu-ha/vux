"""The red GitHub profile as raised slabs on a tilted window. Usage: python -X utf8 build_github.py"""
import html as H, os, random, re, subprocess, tempfile
D_ = os.path.dirname(os.path.abspath(__file__)); ROOT = os.path.dirname(D_); SRC = os.path.join(ROOT, "github", "build.py")
part = open(SRC, encoding="utf-8").read().split("html = f'''")[0].replace("COLS = 70", "COLS = 86")
env = {"__file__": SRC, "__name__": "profile"}; exec(compile(part, SRC, "exec"), env)      # same data and drawings as the flat picture
g = lambda k: env[k]
css = re.search(r"<style>(.*?)</style>", open(os.path.join(ROOT, "github", "page.html"), encoding="utf-8").read(), re.S)[1]
FAR = re.search(r"FAR = '''(.*?)'''", open(os.path.join(ROOT, "render.py"), encoding="utf-8").read(), re.S)[1]
far = H.escape(FAR + "\n\n" + FAR)
login = g("user")["login"]; f = g("f"); C, COLS, ROWS = g("C"), g("COLS"), g("ROWS")

EDGE = "linear-gradient(90deg,#ff9a92,#7c2029 5%,#2a0d13 40%,#160a0f)"
slabs = lambda n, step=1.2: "".join(f'<div class="slab" style="transform:translateZ(-{i*step:.1f}px)"></div>' for i in range(n, 0, -1))
def raised(x, y, w, h, z, body, cls=""):
    """A slab floating `z` above the window, with its shadow on the window."""
    return (f'<div class="r" style="left:{x}px;top:{y}px;width:{w}px;height:{h}px"><div class="sh" style="transform:translate3d({z*.45:.0f}px,{z*.55:.0f}px,1.5px);filter:blur({4+z*.22:.0f}px)"></div></div>'
            f'<div class="r" style="left:{x}px;top:{y}px;width:{w}px;height:{h}px;transform:translateZ({z}px)">{slabs(7)}<div class="p face {cls}">{body}</div></div>')

hero = f'''<svg style="position:absolute;left:8px;top:5px;filter:drop-shadow(0 0 3px #ff2a2a55)" width="116" height="116">{g("leds")}</svg>
<svg style="position:absolute;left:138px;top:7px" width="{COLS*C:.0f}" height="{ROWS*C:.0f}">{g("dots")}</svg>
<div style="position:absolute;left:138px;width:{COLS*C:.0f}px;top:87px;text-align:center"><b style="font-size:12.5px;color:#fff;text-shadow:0 0 8px #ff5a5a66">AI apps, web platforms, data science &amp; quantum research</b><div style="color:#e99;margin-top:2px;font-size:9.5px"><span style="color:#ff4646">●</span> github.com/{login}</div></div>'''
log = f'<h2>$ git log --graph</h2><div style="position:absolute;left:12px;right:12px;top:27px">{g("log")}</div>'
stats = f'<h2>$ git stats</h2><div style="position:absolute;left:6px;right:6px;top:20px;bottom:8px;display:flex">{g("bars")}</div>'
stack = f'<h2>$ ls stack/</h2><div class="stk">{g("stack")}</div>'
cloc = f'<h2>$ cloc --languages</h2><div class="waf" style="width:118px;height:136px">{g("waffle")}</div><div class="leg" style="position:absolute;left:138px;right:11px;top:29px">{g("legend")}</div><div style="position:absolute;left:12px;right:12px;bottom:9px;border-top:1px solid #4a2a33;padding-top:7px;color:#a39aa1;font-size:8px">{len(g("repos"))} public repos · joined {f(g("user")["created_at"][:10])}</div>'
cal = f'''<h2 style="font-size:11.5px">$ git log --since="1 year ago"</h2><svg style="position:absolute;left:14px;top:27px;overflow:visible" width="484" height="78">{g("months")}{g("cal").replace("#25161b", "#41222b")}</svg>
<div class="sum"><span><b>{g("total")}</b> contributions</span><span><b>{len(g("current"))}</b> days, current streak</span><span><b>{len(g("longest"))}</b> days, longest streak</span></div>'''

R = random.Random(8)
nodes = [(700,618),(812,664),(905,610),(960,470),(934,330),(975,190),(870,60),(1010,40),(1130,34),(770,716),(620,742),(180,664),(120,706),(212,600),(30,560)]
links = [(0,1),(1,2),(2,3),(3,4),(4,5),(5,6),(6,7),(7,8),(1,9),(9,10),(11,12),(11,13),(12,14)]
net = "".join(f'<path d="M{nodes[a][0]} {nodes[a][1]}L{nodes[b][0]} {nodes[b][1]}"/>' for a, b in links)
pts = "".join(f'<circle cx="{x}" cy="{y}" r="1.8"/>' for x, y in nodes) + "".join(f'<circle cx="{R.uniform(10,1270):.0f}" cy="{R.uniform(30,790):.0f}" r="{R.choice([.5,.7,.9,1.4])}" opacity="{R.uniform(.25,.9):.2f}"/>' for _ in range(120))
fars = "".join(f'<div class="far" style="left:{x}px;top:{y}px;font-size:{s}px;opacity:{o};filter:blur({b}px)">{far}</div>' for x, y, s, o, b in
               ((-60, 70, 13, .34, 2.6), (610, -26, 12, .30, 2.2), (240, -40, 8, .20, 1.6), (860, 240, 9, .22, 1.8)))
page = f'''<!doctype html><meta charset="utf-8"><style>{css}
body{{background:radial-gradient(560px 420px at 43% 34%,#6e152299,transparent 72%),radial-gradient(520px 420px at 82% 30%,#4a101c88,transparent 72%),radial-gradient(440px 300px at 60% 68%,#5a121f77,transparent 72%),radial-gradient(500px 360px at 6% 45%,#3a0f1a77,transparent 72%),linear-gradient(#14090f,#07050a)}} body:before{{display:none}}
.far{{position:absolute;white-space:pre;line-height:1.55;color:#ff5d5d;transform-origin:0 0;transform:perspective(900px) rotateY(24deg)}} .fars{{position:absolute;inset:0;-webkit-mask:linear-gradient(#000 58%,transparent 78%)}}
.stage{{position:absolute;inset:0;perspective:1000px;perspective-origin:560px 300px}} .board,.float,.r{{position:absolute;transform-style:preserve-3d}}
.slab{{position:absolute;inset:0;border-radius:inherit;background:{EDGE}}} .r{{border-radius:9px}} .sh{{position:absolute;inset:0;border-radius:12px;background:#000;opacity:.8}}
.board{{left:240px;top:61px;width:884px;height:381px;border-radius:14px;transform-origin:0 50%;transform:rotateY(27deg) scale3d(1.06,1.06,1.06)}}
.glass{{position:absolute;inset:0;border-radius:inherit;background:linear-gradient(115deg,#3b2028f4,#22131bf6 38%,#180d14f8 75%,#28121bf4);box-shadow:inset 0 0 0 1px #ff9a9440,inset 2px 1.5px 0 #ffd8d470,inset -1px -1px 0 #c0404a55,inset 0 40px 60px -34px #ff8a8433}}
.glass:after{{content:"";position:absolute;inset:0;border-radius:inherit;background:linear-gradient(112deg,#ffffff12 0,#ffffff07 24%,transparent 24.3%)}}
.tb{{position:absolute;left:13px;right:13px;top:0;height:25px;display:flex;align-items:center;gap:7px;color:#d9ccd0}} .tb i{{width:9px;height:9px;border-radius:9px;box-shadow:inset 0 1px 1px #ffffff90}} .tb em{{margin-left:8px;font-style:normal;font-size:9.5px}}
.p.face{{inset:0;border:0;border-radius:9px;background:radial-gradient(300px 130px at 0 0,#6a1a2680,transparent 70%),linear-gradient(115deg,#2a1a23,#161119 45%,#120e15);box-shadow:inset 0 0 0 1px #ff8f8a3d,inset 1.5px 1.5px 0 #ffd2ce70,inset -1px -1px 0 #a83a4455}}
.p.hero{{box-shadow:inset 0 0 0 1px #ff7a7480,inset 1.5px 1.5px 0 #ffdcd8a0,inset 0 0 40px #ff203022,0 0 30px #ff2a3a3d}} .off{{fill:#3a1a21}} h2{{font-size:10.5px}}
.lg u{{color:#a8a0a6}} .bar span{{color:#c2b9bf}} .stk{{position:absolute;left:10px;right:10px;top:26px;bottom:9px;display:grid;grid-template-columns:repeat(8,1fr);gap:4px}}
.tile{{font-size:7.7px;gap:4px;border-color:#5a343d;background:linear-gradient(#43242d,#1c131b);box-shadow:inset 0 1px 0 #ffb0aa55,0 2px 4px #0009}} .tile svg{{width:13px;height:13px}}
.leg div{{height:19.4px;font-size:8.8px}} .leg b{{color:#d5cbd0}}
.float{{left:474px;top:466px;width:512px;height:136px;border-radius:11px;transform-origin:0 50%;transform:rotateZ(-3.2deg) rotateY(17deg) rotateX(4deg)}} .float .face{{border-radius:11px}}
.sum{{position:absolute;left:14px;right:14px;top:107px;display:flex;justify-content:space-between;align-items:baseline;font-size:9.5px;color:#d8ced3}} .sum b{{font-size:15px;color:#ff5a5a;text-shadow:0 0 9px #ff2a2a90;margin-right:2px}}
.cast{{position:absolute;background:#000;filter:blur(26px)}}
.floor{{position:absolute;left:-700px;top:560px;width:2700px;height:900px;transform-origin:50% 0;transform:perspective(520px) rotateX(72deg);background:repeating-linear-gradient(90deg,#ff4a5266 0 1.2px,transparent 1.2px 90px),repeating-linear-gradient(0deg,#ff4a5266 0 1.2px,transparent 1.2px 90px);-webkit-mask:radial-gradient(46% 62% at 50% 22%,#000,transparent)}}
</style><div class="fars">{fars}</div><div class="floor" style="filter:blur(3px);opacity:.6"></div><div class="floor" style="opacity:.45"></div>
<svg class="net" style="position:absolute;inset:0" width="1280" height="800"><g stroke="#ff5a5a" stroke-width=".8" opacity=".32">{net}</g><g fill="#ff9d96" style="filter:drop-shadow(0 0 4px #ff3b3b)">{pts}</g></svg>
<div class="cast" style="left:270px;top:110px;width:690px;height:400px;opacity:.8;transform:skewY(-4deg);border-radius:40px"></div>
<div class="stage"><div class="board">{slabs(12)}<div class="glass"></div><div class="tb"><i style="background:#ff5f57"></i><i style="background:#febc2e"></i><i style="background:#28c840"></i><em>{login} / README.md</em></div>
{raised(7, 28, 870, 128, 30, hero, "hero")}{raised(7, 164, 398, 109, 14, log)}{raised(412, 164, 212, 109, 34, stats)}{raised(7, 280, 617, 93, 24, stack)}{raised(631, 164, 246, 209, 46, cloc)}</div></div>
<div class="cast" style="left:482px;top:492px;width:450px;height:112px;opacity:.9;filter:blur(20px);transform:rotate(-5deg)"></div>
<div class="stage" style="perspective-origin:640px 400px"><div class="float">{slabs(10)}<div class="p face hero">{cal}</div></div></div>
<div class="vig" style="position:absolute;inset:0;background:radial-gradient(75% 85% at 47% 42%,transparent 55%,#050206cc)"></div>'''

from concurrent.futures import ThreadPoolExecutor
HIDE = {"back": ".cast,.stage,.vig{display:none!important}", "front": "html,body{background:transparent!important} .fars,.floor,.net{display:none!important}"}
def shot(layer):
    """back.png and front.png: the light waves (wave/wave.cpp) run between the two."""
    out = os.path.join(ROOT, "wave", layer + ".png"); path = os.path.join(D_, f"page_{layer}.html")
    open(path, "w", encoding="utf-8").write(page.replace("</style>", HIDE[layer] + "</style>", 1))
    with tempfile.TemporaryDirectory(ignore_cleanup_errors=True) as t:
        subprocess.run([r"C:\Program Files (x86)\Microsoft\Edge\Application\msedge.exe", "--headless=new", "--disable-gpu", "--hide-scrollbars", "--user-data-dir=" + t, "--default-background-color=00000000",
                        "--force-device-scale-factor=2", "--window-size=1280,800", "--screenshot=" + out, "file:///" + path.replace("\\", "/")], timeout=60, capture_output=True)
    return out
with ThreadPoolExecutor() as ex: print(list(ex.map(shot, HIDE)))
