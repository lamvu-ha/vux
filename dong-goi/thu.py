"""Installs the package into a made-up user's folders, looks at it, takes it off, and puts this PC's own set back."""
import ctypes, json, os, shutil, subprocess, sys, time, winreg
from ctypes import wintypes as w
from PIL import ImageGrab
name = sys.argv[1]; HERE = os.path.dirname(os.path.abspath(__file__)); T = os.path.join(HERE, 'thu', 'Nguyễn Văn Thử'); OUT = os.path.join(HERE, 'thu')
u = ctypes.windll.user32; u.SetProcessDpiAwarenessContext(ctypes.c_void_p(-4)); LOCAL = os.environ['LOCALAPPDATA']; HID = 0x08000000
class L(ctypes.Structure): _fields_ = [('n', w.UINT), ('t', w.DWORD)]
def idle(): l = L(8); u.GetLastInputInfo(ctypes.byref(l)); return (ctypes.windll.kernel32.GetTickCount() - l.t) / 1000
def reg(k, n):
    try:
        with winreg.OpenKey(winreg.HKEY_CURRENT_USER, k) as h: return winreg.QueryValueEx(h, n)
    except OSError: return None
D, TH, HI = r'Control Panel\Desktop', r'Software\Microsoft\Windows\CurrentVersion\Themes\Personalize', r'Software\Microsoft\Windows\CurrentVersion\Explorer\Wallpapers'
LOOK = [(D, 'WallPaper'), (D, 'WallpaperStyle'), (D, 'TileWallpaper'), (TH, 'AppsUseLightTheme'), (TH, 'SystemUsesLightTheme'), (r'Software\Microsoft\Windows\CurrentVersion\Run', 'MacUI')]
def look(): return [reg(*a) for a in LOOK]
def procs():
    r = subprocess.run(['powershell', '-NoProfile', '-Command', "[Console]::OutputEncoding=[Text.Encoding]::UTF8; Get-Process muelle,Rainmeter,wave,pythonw -EA 0 | %{ \"$($_.Id)|$($_.Path)|$([int]($_.WorkingSet64/1MB))MB\" }"], capture_output=True, creationflags=HID)
    return [x.split('|') for x in r.stdout.decode('utf-8').split('\r\n') if x]
def ours(): return [p for p in procs() if p[1].startswith(T)]
def panel():
    found = []
    @ctypes.WINFUNCTYPE(w.BOOL, w.HWND, w.LPARAM)
    def f(h, _):
        c, t = ctypes.create_unicode_buffer(60), ctypes.create_unicode_buffer(400); u.GetClassNameW(w.HWND(h), c, 60); u.GetWindowTextW(w.HWND(h), t, 400)
        if c.value in ('RainmeterMeterWindow', 'MacUIWave', 'MacUIPills', 'MacUIRings', 'MacUILive', 'MacUIMusic', 'MuelleMenuBar') and u.IsWindowVisible(w.HWND(h)):
            r = w.RECT(); u.GetWindowRect(w.HWND(h), ctypes.byref(r)); found.append((c.value, t.value.split('\\')[-1], r.left, r.top, r.right - r.left, r.bottom - r.top))
        return True
    u.EnumWindows(f, 0); return found
t0 = time.time()
while idle() < 6:
    if time.time() - t0 > 90: print('ban dang dung may, chua thu'); sys.exit(3)
    time.sleep(.5)
before = look(); hist = {n: reg(HI, n) for n in ['BackgroundHistoryPath%d' % i for i in range(5)]}
shutil.rmtree(os.path.join(HERE, 'thu'), ignore_errors=True); os.makedirs(T + r'\Local'); os.makedirs(T + r'\Roaming')
shutil.copytree(os.environ['APPDATA'] + r'\Microsoft\Internet Explorer\Quick Launch\User Pinned', T + r'\Roaming\Microsoft\Internet Explorer\Quick Launch\User Pinned')
env = dict(os.environ, LOCALAPPDATA=T + r'\Local', APPDATA=T + r'\Roaming', PATH=r'C:\Windows\System32;C:\Windows'); [env.pop(k, None) for k in ('PYTHONHOME', 'PYTHONPATH')]
wave = os.path.expanduser('~') + r'\Documents\Rainmeter\Skins\MacWidgets\@Resources\Wave\wave.exe'; M = T + r'\Local\Programs\MacUI'
try:
    subprocess.run([wave, '--quit'], creationflags=HID); subprocess.run([LOCAL + r'\Programs\Muelle\muelle.exe', '--quit'], creationflags=HID, timeout=20)
    for p in procs():
        if 'Program Files\\Rainmeter' in p[1] or 'Python312\\pythonw' in p[1]: subprocess.run(['taskkill', '/F', '/PID', p[0]], capture_output=True, creationflags=HID)
    time.sleep(1); print('con lai truoc khi cai', procs())
    t = time.time(); r = subprocess.run([os.path.join(HERE, 'ra', name), '--thu', '--im-lang'], env=env, timeout=60); print('cai: ma', r.returncode, 'mat', round(time.time() - t, 1), 's')
    time.sleep(12); state = M + r'\Rainmeter\Skins\MacWidgets\@Resources\Glass\state.json'
    print('dang chay:'); [print('  ', p[1][len(T):], p[2]) for p in ours()]; print('cua so', panel()); print('hinh nen', look())
    print('kinh', open(state).read() if os.path.exists(state) else 'CHUA VE')
    c = json.load(open(T + r'\Roaming\Muelle\config.json', encoding='utf-8')); print('ghim', len(c['pinned']), c['appearance'], c['menuBarAppearance'])
    im = ImageGrab.grab(); W, H = im.size; im.crop((0, 0, W, 58)).save(OUT + '\\g-bar.png'); im.crop((W // 4, H - 170, W * 3 // 4, H)).save(OUT + '\\g-dock.png')
    g = M + r'\Rainmeter\Skins\MacWidgets\@Resources\Glass\glass.png'; os.path.exists(g) and shutil.copy(g, OUT + '\\g-glass.png')
    before2 = [p[0] for p in ours()]; ini = M + r'\Rainmeter\Rainmeter.ini'; open(M + r'\Rainmeter\Skins\MacWidgets\@Resources\Wave\tien-ich.txt', 'w').write('')
    mau = M + r'\Rainmeter\Skins\MacWidgets\@Resources\Wave\mau.txt'; open(mau, 'w').write('1 0.5\n2f86ff\n')
    tat = T + r'\Roaming\Muelle\dock-tat'; open(tat, 'w').close()
    hook = ctypes.WinDLL(T + r'\Local\Programs\Muelle\muelle_hook.dll') if os.environ.get('GIU') else None
    # as an earlier version left it: the dock on one screen only, which reinstalling changes once
    conf = T + r'\Roaming\Muelle\config.json'; c = json.load(open(conf, encoding='utf-8')); c['dockAllDisplays'] = False; json.dump(c, open(conf, 'w', encoding='utf-8'), ensure_ascii=False)
    with winreg.OpenKey(winreg.HKEY_CURRENT_USER, r'Software\MacUI', 0, winreg.KEY_SET_VALUE) as h: winreg.DeleteValue(h, 'MoiManHinh')
    r = subprocess.run([os.path.join(HERE, 'ra', name), '--thu', '--im-lang'], env=env, timeout=60); time.sleep(5); print('mau con', open(mau).read().split()); print('cai de len: ma', r.returncode, 'so chuong trinh', len(ours()), 'tien-ich con', os.path.exists(M + r'\Rainmeter\Skins\MacWidgets\@Resources\Wave\tien-ich.txt')); c2 = json.load(open(conf, encoding='utf-8')); print('dock moi man hinh', c2['dockAllDisplays'], 'con lai nhu cu', {**c2, 'dockAllDisplays': 0} == {**c, 'dockAllDisplays': 0})
    print('dock van tat sau khi cai de', os.path.exists(tat))
    if len(sys.argv) > 2:
        task = "(Get-ScheduledTask 'Muelle*').Actions.Execute"; ps = lambda: subprocess.run(['powershell', '-NoProfile', '-Command', "[Console]::OutputEncoding=[Text.Encoding]::UTF8; " + task], capture_output=True, creationflags=HID).stdout.decode('utf-8').strip()
        d = T + r'\Local\Programs\Muelle\muelle.exe'; a = ps()
        subprocess.run([d, '--autostart', 'on'], env=env, creationflags=HID); b = ps(); subprocess.run([d, '--autostart', 'off'], env=env, creationflags=HID); c = ps()
        subprocess.run([LOCAL + r'\Programs\Muelle\muelle.exe', '--autostart', 'on'], creationflags=HID); print('tu chay: bat', b.endswith(d[-40:]), 'tat', repr(c), 'tra lai', ps() == a, a)
    # the marking part under the packaged Python alone, on a trial answer, with this PC's own kit; then a made-up kit that must go with the set
    W = M + r'\Rainmeter\Skins\MacWidgets\@Resources'; d = T + r'\Ngày 01'; os.makedirs(d, exist_ok=True); shutil.copy(os.path.join(HERE, '..', 'cham-diem', 'thu', 'mau0.wav'), d + r'\noi-1.wav'); t = time.time()
    r = subprocess.run([W + r'\Python\pythonw.exe', W + r'\Wave\cham.py', d, 'noi'], env=dict(env, CHAM_KIT=LOCAL + r'\MacUI-cham'), timeout=200, creationflags=HID); print('cham: ma', r.returncode, round(time.time() - t), 's', open(d + r'\diem-noi.txt', encoding='utf-8').read()[:300] if os.path.exists(d + r'\diem-noi.txt') else 'KHONG CO DIEM', os.listdir(W + r'\Wave\VC'))
    kit = T + r'\Local\MacUI-cham'; os.makedirs(kit + r'\may'); open(kit + r'\may\x', 'w').close()
    e2 = dict(env, TEMP=T, TMP=T); subprocess.run([M + r'\Go-MacUI.exe', '--thu', '--im-lang'], env=e2, timeout=60)
    for _ in range(40):
        time.sleep(.5)
        if not os.path.exists(M) and reg(r'Software\MacUI', 'Installed') is None: break
    print('go: con dau tat dock', os.path.exists(tat), 'con bo cham', os.path.exists(kit)); print('go: con thu muc', os.path.exists(M), os.path.exists(T + r'\Local\Programs\Muelle'), 'dang chay', ours(), 'tra lai dung', look() == before, 'muc go', reg(r'Software\Microsoft\Windows\CurrentVersion\Uninstall\MacUI', 'DisplayName'))
finally:
    for p in ours(): subprocess.run(['taskkill', '/F', '/PID', p[0]], capture_output=True, creationflags=HID)
    if look() != before: print('KHAC', look(), before)
    with winreg.OpenKey(winreg.HKEY_CURRENT_USER, HI, 0, winreg.KEY_SET_VALUE) as h:
        for n, v in hist.items():
            if v: winreg.SetValueEx(h, n, 0, v[1], v[0])
    for x in (r'C:\Program Files\Rainmeter\Rainmeter.exe', LOCAL + r'\Programs\Muelle\muelle.exe'): subprocess.Popen(['powershell', '-NoProfile', '-Command', f"Start-Process '{x}'"], creationflags=HID)
    time.sleep(8); print('bo cua ban:'); [print('  ', p[1]) for p in procs()]
