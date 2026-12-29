"""Builds the one-file packages. Usage: dong_goi.py   (needs cai.exe and the clean dock build)"""
import ctypes, io, json, os, py_compile, re, shutil, struct, subprocess, sys, zipfile
from ctypes import wintypes as w
from concurrent.futures import ThreadPoolExecutor
HERE = os.path.dirname(os.path.abspath(__file__)); HOME = os.path.expanduser('~'); LOCAL = os.environ['LOCALAPPDATA']
RAIN = r'C:\Program Files\Rainmeter'; SKIN = HOME + r'\Documents\Rainmeter\Skins\MacWidgets'; PY = LOCAL + r'\Programs\Python\Python312'
WAVE, WALLS = r'E:\MacUI\wallpaper\wave', r'E:\MacUI\wallpaper'; BUILD = r'E:\MacUI\build\target-goi\release'
files = {}
def add(name, data): files[name] = data
def put(name, path): add(name, open(path, 'rb').read())
def u16(p): return open(p, encoding='utf-16').read()
def to16(s): return b'\xff\xfe' + s.replace('\r\n', '\n').replace('\n', '\r\n').encode('utf-16-le')
def tree(name, path, skip=lambda r: False):
    for d, ds, fs in os.walk(path):
        ds[:] = [x for x in ds if x != '__pycache__']
        for f in fs:
            r = os.path.relpath(os.path.join(d, f), path).replace('\\', '/')
            if not skip(r): put(name + '/' + r, os.path.join(d, f))

# The dock
dock = os.path.join(HERE, 'muelle.exe'); shutil.copy(BUILD + r'\muelle.exe', dock)
subprocess.run([sys.executable, '-X', 'utf8', r'E:\MacUI\build\tools\copy_resources.py', r'E:\MacUI\backup\muelle-truoc-menu.exe', dock], check=True, capture_output=True)
put('D/muelle.exe', dock); put('D/muelle_hook.dll', BUILD + r'\muelle_hook.dll'); put('D/muelle-settings.exe', LOCAL + r'\Programs\Muelle\muelle-settings.exe')
c = json.load(open(os.environ['APPDATA'] + r'\Muelle\config.json', encoding='utf-8'))
# An empty list the dock compares with the taskbar's pins at its start: it takes over that PC's own.
c.update(pinned=[], taskbarPins=[], recent=[], groups=[], iconTileColors={}, checkUpdates=False, autoUpdate=False, weatherLocation=None, weatherAutoCity=None, weatherCity=None, shortcutsFolder=None, menuBarMusicFolder=None, menuBarIconFile=None, dockMonitor=None, dockPositionByDisplay={})
add('C/config.json', json.dumps(c, ensure_ascii=False, indent=2).encode())

# Rainmeter, portable: its settings lie beside it
for f in ('Rainmeter.exe', 'Rainmeter.dll', 'Rainmeter.exe.config'): put('M/Rainmeter/' + f, RAIN + '\\' + f)
tree('M/Rainmeter/Languages', RAIN + r'\Languages')
ini = u16(os.environ['APPDATA'] + r'\Rainmeter\Rainmeter.ini')
add('M/Rainmeter/Rainmeter.ini', to16('[Rainmeter]\nLogging=0\nDisableVersionCheck=1\n\n' + '\n'.join(s for s in re.split(r'\n(?=\[)', ini.replace('\r\n', '\n')) if s.lstrip('\ufeff').startswith('[MacWidgets\\'))))

# The widgets
S = 'M/Rainmeter/Skins/MacWidgets/'; R = S + '@Resources/'
old = PY + r'\pythonw.exe'; panel = u16(SKIN + r'\Panel\Panel.ini'); assert panel.count(old) == 3
add(S + 'Panel/Panel.ini', to16(panel.replace(old, r'#@#Python\pythonw.exe'))); add(S + 'Clock/Clock.ini', to16(u16(SKIN + r'\Clock\Clock.ini').split('IfTrueAction=[!SetWindowPosition')[0] + 'IfTrueAction=[]\n' + u16(SKIN + r'\Clock\Clock.ini').split('IfTrueAction=[!SetWindowPosition')[1].split('\n', 1)[1]))
put(S + 'Panel/Music.lua', SKIN + r'\Panel\Music.lua'); put(S + 'Panel/Calendar.lua', SKIN + r'\Panel\Calendar.lua')
tree(R + 'Glass', SKIN + r'\@Resources\Glass', lambda r: r in ('art.py', 'days.json', 'state.json', 'glass.png', 'glass-music.png') or r.endswith('.tmp'))
put(R + 'zguard.py', os.path.join(HERE, 'zguard.py')); put(R + 'Wave/wave.exe', WAVE + r'\wave.exe'); put(R + 'Wave/wave.hlsl', WAVE + r'\wave.hlsl'); put(R + 'Wave/bai-hoc.txt', WAVE + r'\bai-hoc.txt'); put(R + 'Wave/de-thi.txt', WAVE + r'\de-thi.txt'); tree(R + 'Wave/Tranh', WAVE + r'\Tranh')
put(R + 'Wave/cham.py', WAVE + r'\cham.py'); put(R + 'Wave/tai-nghe.npz', WAVE + r'\tai-nghe.npz')      # marks the answers; the model itself is fetched when asked for
for f in ('msvcp140.dll', 'vcruntime140.dll', 'vcruntime140_1.dll'): put(R + 'Wave/VC/' + f, r'C:\Windows\System32' + '\\' + f)

# Python, only what glass.py and zguard.py use
P = R + 'Python/'
for f in ('pythonw.exe', 'python312.dll', 'python3.dll', 'vcruntime140.dll', 'vcruntime140_1.dll'): put(P + f, PY + '\\' + f)
for f in ('_ctypes.pyd', 'libffi-8.dll', '_wmi.pyd', '_socket.pyd', 'select.pyd', '_bz2.pyd', '_lzma.pyd', 'unicodedata.pyd', '_uuid.pyd'): put(P + f, PY + '\\DLLs\\' + f)
add(P + 'python312._pth', b'python312.zip\r\n.\r\n')
tmp = os.path.join(HERE, 'tam.pyc')
def pyc(src, shown): py_compile.compile(src, tmp, dfile=shown, doraise=True, optimize=0); return open(tmp, 'rb').read()
z = io.BytesIO()
with zipfile.ZipFile(z, 'w', zipfile.ZIP_STORED) as out:
    lib = PY + r'\Lib'
    for d, ds, fs in os.walk(lib):
        ds[:] = [x for x in ds if x not in ('__pycache__', 'site-packages', 'test', 'tests', 'idlelib', 'tkinter', 'turtledemo', 'ensurepip', 'venv', 'lib2to3', 'pydoc_data', 'distutils', 'msilib', 'sqlite3', 'asyncio')]
        for f in fs:
            if f.endswith('.py'):
                r = os.path.relpath(os.path.join(d, f), lib).replace('\\', '/'); out.writestr(zipfile.ZipInfo(r + 'c'), pyc(os.path.join(d, f), r))
add(P + 'python312.zip', z.getvalue())
def pack(top, skip):
    base = PY + '\\Lib\\site-packages\\'
    for d, ds, fs in os.walk(base + top):
        ds[:] = [x for x in ds if x != '__pycache__']
        for f in fs:
            r = os.path.relpath(os.path.join(d, f), base).replace('\\', '/')
            if skip(r): continue
            if f.endswith('.py'): add(P + r + 'c', pyc(os.path.join(d, f), r))
            elif f.endswith(('.pyd', '.dll')): put(P + r, os.path.join(d, f))
pack('numpy', lambda r: re.search(r'/(tests|f2py|_pyinstaller|doc)/|_tests\.|/random/|_simd\.', r) and not r.endswith('/random/__init__.py'))
pack('numpy.libs', lambda r: False)
pack('PIL', lambda r: re.search(r'_avif|_imagingft|_imagingcms|_imagingtk', r) and r.endswith('.pyd'))
os.remove(tmp)

# Licences of what is passed on
L = 'M/Giay phep/'
put(L + 'Muelle (MIT).txt', r'E:\MacUI\Muelle\LICENSE'); put(L + 'Python.txt', PY + r'\LICENSE.txt'); add(L + 'TOEIC marking.txt', """The part that marks the TOEIC answers (Wave/cham.py) runs on this PC only and sends nothing.
Wave/tai-nghe.npz was trained on speechocean762 (Zhang et al., 2021, https://www.openslr.org/101/), CC BY 4.0.
Fetched only when asked for, from their own addresses:
  llama.cpp, MIT, https://github.com/ggml-org/llama.cpp
  Gemma 4 E4B, Google, Apache License 2.0, https://huggingface.co/ggml-org/gemma-4-E4B-it-GGUF
  wav2vec 2.0 base, Meta, Apache License 2.0, https://huggingface.co/facebook/wav2vec2-base
Wave/VC: Microsoft Visual C++ runtime, redistributed unchanged.
TOEIC is a registered trademark of ETS. This is not an ETS product; its marks are estimates.
""".encode()); put(L + 'Rainmeter (GPL 2).txt', os.path.join(HERE, 'gpl2.txt'))
for n in ('numpy-2.5.5', 'pillow-13.0.0'):
    base = PY + '\\Lib\\site-packages\\' + n + '.dist-info'
    for d, _, fs in os.walk(base):
        for f in fs:
            if re.match(r'(?i)licen[cs]e|copying', f): add(L + n + '.txt', files.get(L + n + '.txt', b'') + open(os.path.join(d, f), 'rb').read() + b'\n')
add(L + 'Doc truoc.txt', ('\ufeffMacUI dùng các phần mềm mã nguồn mở sau, giấy phép nằm trong thư mục này:\r\n- Muelle (có sửa đổi): https://github.com/crafter-station/Muelle, giấy phép MIT\r\n- Rainmeter 5.0.1, giữ nguyên bản gốc, giấy phép GPL 2, mã nguồn: https://github.com/rainmeter/rainmeter\r\n- Python 3.12.10, NumPy 2.5.5, Pillow 13.0.0\r\n').encode())
put('M/Go-MacUI.exe', os.path.join(HERE, 'go.exe'))

mine = {}
for f in ('hinh-nen-github-3d.png', 'hinh-nen-github.png', 'hinh-nen-chieu-sau.png', 'hinh-nen-code.png'): mine['M/Hinh nen/' + f] = open(WALLS + '\\' + f, 'rb').read()
for f in ('back.png', 'front.png'): mine[R + 'Wave/' + f] = open(WAVE + '\\' + f, 'rb').read()

k = ctypes.WinDLL('kernel32', use_last_error=True); cab = ctypes.WinDLL('cabinet', use_last_error=True); SZ = ctypes.c_size_t
k.BeginUpdateResourceW.restype = w.HANDLE; k.BeginUpdateResourceW.argtypes = [w.LPCWSTR, w.BOOL]; k.EndUpdateResourceW.argtypes = [w.HANDLE, w.BOOL]
k.UpdateResourceW.argtypes = [w.HANDLE, ctypes.c_void_p, ctypes.c_void_p, w.WORD, ctypes.c_char_p, w.DWORD]
cab.Compress.argtypes = [w.HANDLE, ctypes.c_char_p, SZ, ctypes.c_void_p, SZ, ctypes.POINTER(SZ)]; cab.SetCompressorInformation.argtypes = [w.HANDLE, ctypes.c_int, ctypes.c_void_p, SZ]
def squeeze(b):
    h = w.HANDLE(); assert cab.CreateCompressor(5, None, ctypes.byref(h)); s = w.DWORD(64 << 20); assert cab.SetCompressorInformation(h, 1, ctypes.byref(s), 4), ctypes.get_last_error()
    out = ctypes.create_string_buffer(len(b) + (1 << 20)); n = SZ(); assert cab.Compress(h, b, len(b), out, len(out), ctypes.byref(n)), ctypes.get_last_error()
    return out.raw[:n.value]
def make(name, content):
    blob = b''.join(struct.pack('<IQ', len(n.encode()), len(d)) + n.encode() + d for n, d in sorted(content.items(), key=lambda x: (os.path.splitext(x[0])[1], x[0])))
    fn = ctypes.CDLL(os.path.join(HERE, 'sum.dll')).sum; fn.restype = ctypes.c_uint64; fn.argtypes = [ctypes.c_char_p, SZ]
    data = struct.pack('<QQ', len(blob), fn(blob, len(blob))) + squeeze(blob)
    os.makedirs(os.path.join(HERE, 'ra'), exist_ok=True); exe = os.path.join(HERE, 'ra', name); shutil.copy(os.path.join(HERE, 'go.exe'), exe)
    h = k.BeginUpdateResourceW(exe, False); goi = ctypes.create_unicode_buffer('GOI')
    assert h and k.UpdateResourceW(h, 10, ctypes.addressof(goi), 1033, data, len(data)) and k.EndUpdateResourceW(h, False), ctypes.get_last_error()
    print(name, 'giai nen', len(blob) >> 20, 'MB, file', os.path.getsize(exe) >> 20, 'MB,', len(content), 'file')
# Nothing that names this PC or its user may leave it; rieng-tu.txt holds more words to look for, one a line
extra = os.path.join(HERE, 'rieng-tu.txt')
WORDS = [x.strip().lower() for x in [os.environ['USERNAME'], os.environ['COMPUTERNAME'], *(open(extra, encoding='utf-8') if os.path.exists(extra) else ())] if x.strip()]
for n, d in files.items():
    low = d.lower()
    for word in WORDS:
        for enc in ('utf-8', 'utf-16-le'):
            if word.encode(enc) in low: i = low.find(word.encode(enc)); print('RIENG TU', n, word, d[max(0, i - 60):i + 60])
with ThreadPoolExecutor(2) as t: list(t.map(lambda a: make(*a), [('MacUI.exe', files | mine), ('MacUI-khong-hinh-nen.exe', files)]))
