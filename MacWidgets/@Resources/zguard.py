"""Keeps the MacWidgets skins behind every app.

Rainmeter raises "On desktop" skins above everything while it believes the
desktop is being shown (Win+D), and can go on believing it with an app in view.
So the skins rest at Bottom (-1), where they can never cover an app, and are
"On desktop" (-2) only while no app window is in view. The real window order is
read on every check, never assumed: a skin found above an app is sent back down.
With no app in view, Win+D can put the desktop itself over the skins; they are
then lifted back above it.
An app can also be left always-on-top by Win+D, or just by switching to it from
an elevated one such as Task Manager; one that was not before is put back.

Started by Panel.ini; one copy runs, and it ends with Rainmeter.
"""
import ctypes
import subprocess
import sys
import time
from ctypes import wintypes as w

RAINMETER = sys.argv[1]
SKINS = [r"MacWidgets\Clock", r"MacWidgets\Panel"]
TOPMOST, TOOLWINDOW, NOACTIVATE = 0x8, 0x80, 0x08000000
SHELL = ("Muelle", "Rainmeter", "Shell_", "WorkerW", "Windows.UI.", "XamlExplorer",
         "NarratorHelper", "EdgeUi", "ThumbnailDevice", "#")

u = ctypes.WinDLL("user32", use_last_error=True)
k = ctypes.WinDLL("kernel32", use_last_error=True)
dwm = ctypes.WinDLL("dwmapi")
ENUM = ctypes.WINFUNCTYPE(w.BOOL, w.HWND, w.LPARAM)
HOOK = ctypes.WINFUNCTYPE(None, w.HANDLE, w.DWORD, w.HWND, w.LONG, w.LONG, w.DWORD, w.DWORD)
u.EnumWindows.argtypes = [ENUM, w.LPARAM]
u.FindWindowW.argtypes, u.FindWindowW.restype = [w.LPCWSTR, w.LPCWSTR], w.HWND
u.FindWindowExW.argtypes, u.FindWindowExW.restype = [w.HWND, w.HWND, w.LPCWSTR, w.LPCWSTR], w.HWND
u.GetWindowThreadProcessId.argtypes = [w.HWND, ctypes.POINTER(w.DWORD)]
u.GetClassNameW.argtypes = [w.HWND, w.LPWSTR, ctypes.c_int]
u.GetWindowTextW.argtypes = [w.HWND, w.LPWSTR, ctypes.c_int]
u.SetWindowPos.argtypes = [w.HWND, w.HWND] + [ctypes.c_int] * 4 + [w.UINT]
u.SetWinEventHook.argtypes = [w.DWORD, w.DWORD, w.HMODULE, HOOK, w.DWORD, w.DWORD, w.DWORD]
u.SetWinEventHook.restype = w.HANDLE
u.GetPropW.argtypes, u.GetPropW.restype = [w.HWND, w.LPCWSTR], w.HANDLE
u.KillTimer.argtypes = [w.HWND, ctypes.c_size_t]
u.SetTimer.restype = ctypes.c_size_t
u.SetTimer.argtypes = [w.HWND, ctypes.c_size_t, w.UINT, ctypes.c_void_p]
for f in (u.IsWindowVisible, u.IsIconic, u.GetWindowTextLengthW):
    f.argtypes = [w.HWND]
u.SendMessageTimeoutW.argtypes = [w.HWND, w.UINT, w.WPARAM, ctypes.c_void_p, w.UINT, w.UINT, ctypes.c_void_p]
u.GetWindowLongW.argtypes = [w.HWND, ctypes.c_int]
u.GetWindowRect.argtypes = [w.HWND, ctypes.POINTER(w.RECT)]
dwm.DwmGetWindowAttribute.argtypes = [w.HWND, w.DWORD, ctypes.c_void_p, w.DWORD]
k.CreateMutexW.argtypes = [ctypes.c_void_p, w.BOOL, w.LPCWSTR]
k.CreateMutexW.restype = w.HANDLE


def look():
    """App windows above the desktop, {hwnd: always on top}, the skins that are
    above one of them, and the skins buried under the desktop."""
    found, skins, covering, buried, below = {}, [], [], [], []

    def visit(hwnd, _):
        name = ctypes.create_unicode_buffer(128)
        u.GetClassNameW(hwnd, name, 128)
        if name.value == "Progman":
            below.append(hwnd)                # the rest is behind the desktop
            return True
        if below and name.value != "RainmeterMeterWindow":
            return True
        if name.value == "RainmeterMeterWindow" and u.IsWindowVisible(hwnd):
            title = ctypes.create_unicode_buffer(300)
            u.GetWindowTextW(hwnd, title, 300)
            if "\\MacWidgets\\" in title.value:
                (buried if below else skins).append(hwnd)
            return True
        if not u.IsWindowVisible(hwnd) or u.IsIconic(hwnd) or name.value.startswith(SHELL):
            return True
        style = u.GetWindowLongW(hwnd, -20)
        if style & (TOOLWINDOW | NOACTIVATE) or not u.GetWindowTextLengthW(hwnd):
            return True
        cloaked, r = w.DWORD(), w.RECT()
        dwm.DwmGetWindowAttribute(hwnd, 14, ctypes.byref(cloaked), 4)
        u.GetWindowRect(hwnd, ctypes.byref(r))
        if not cloaked.value and r.right - r.left > 160 and r.bottom - r.top > 100:
            found[hwnd] = bool(style & TOPMOST)
            covering[:] = skins
        return True

    u.EnumWindows(ENUM(visit), 0)
    return found, covering, buried


class CopyData(ctypes.Structure):
    _fields_ = [("kind", ctypes.c_size_t), ("size", w.DWORD), ("data", ctypes.c_wchar_p)]


def windows(cls):
    hwnd = None
    while hwnd := u.FindWindowExW(None, hwnd, cls, None):
        yield hwnd


def owner(hwnd):
    pid = w.DWORD()
    u.GetWindowThreadProcessId(hwnd, ctypes.byref(pid))
    return pid.value


def rainmeter(cls):
    """The window of the Rainmeter that shows our skins; another one may be running too."""
    title = ctypes.create_unicode_buffer(300)
    for skin in windows("RainmeterMeterWindow"):
        u.GetWindowTextW(skin, title, 300)
        if "\\MacWidgets\\" in title.value:
            return next((h for h in windows(cls) if owner(h) == owner(skin)), None)
    return None


def bang(text):
    """Hands a bang to the running Rainmeter; False if it did not take it."""
    for name in ("DummyRainWClass", "RainmeterTrayClass"):
        hwnd = rainmeter(name)
        if hwnd:
            data = CopyData(1, (len(text) + 1) * 2, text)
            answer = ctypes.c_size_t()
            if u.SendMessageTimeoutW(hwnd, 0x4A, 0, ctypes.byref(data), 2, 500,
                                     ctypes.byref(answer)) and answer.value:
                return True
    return False


def place(z):
    for skin in SKINS:
        if not bang(f'[!ZPos {z} "{skin}"]'):
            subprocess.run([RAINMETER, "!ZPos", str(z), skin], check=False, timeout=10)


class Guard:
    def __init__(self):
        self.level, self.known, self.repair_until, self.missing = None, {}, 0, 0
        self.switched = 0

    def check(self):
        (apps, covering, buried), now = look(), time.monotonic()
        level = -1 if apps else -2
        if level != self.level:
            if self.level is not None:
                self.repair_until = now + 10
            self.level = level
            place(level)
            covering, buried = look()[1:]
        if buried and not apps:
            place(-2)
            for hwnd in look()[2]:            # Rainmeter did not lift it
                for after in (-1, -2):        # to the top, without staying on top
                    u.SetWindowPos(hwnd, w.HWND(after), 0, 0, 0, 0, 0x13)
        if covering:
            place(-1)
            for hwnd in look()[1]:            # Rainmeter did not lower it
                u.SetWindowPos(hwnd, w.HWND(1), 0, 0, 0, 0, 0x13)
        for hwnd, top in apps.items():
            # Only an app seen as a normal window can have been left on top, and
            # only around a switch: one that goes on top while in use was asked
            # to. Which app is in front is no guide, as Windows may still name
            # the previous one.
            left = now < self.repair_until or now - self.switched < 1.5
            pinned = u.GetPropW(hwnd, "AlwaysOnTop_Pinned")     # by PowerToys
            if top and left and not pinned and self.known.get(hwnd) is False:
                u.SetWindowPos(hwnd, w.HWND(-2), 0, 0, 0, 0, 0x13)
            else:
                self.known[hwnd] = top
        if len(self.known) > 500:
            self.known = dict(apps)


def main():
    mutex = k.CreateMutexW(None, False, "MacWidgetsZGuard")
    if not mutex or ctypes.get_last_error() == 183:   # already running
        return
    guard = Guard()

    soon = {}                                 # timer id: checks left

    @HOOK
    def changed(*_):
        guard.switched = time.monotonic()
        guard.check()
        # Windows and Rainmeter go on reordering for a moment after the event.
        for timer in list(soon):
            u.KillTimer(None, timer)
        soon.clear()
        soon[u.SetTimer(None, 0, 120, None)] = 6

    for event in (0x3, 0x16, 0x17):           # foreground, minimized, restored
        u.SetWinEventHook(event, event, None, changed, 0, 0, 2)
    u.SetTimer(None, 0, 1000, None)
    guard.check()
    msg = w.MSG()
    while u.GetMessageW(ctypes.byref(msg), None, 0, 0) > 0:
        if msg.message == 0x113 and msg.wParam in soon:
            guard.check()
            soon[msg.wParam] = soon.get(msg.wParam, 0) - 1
            if soon[msg.wParam] <= 0:
                u.KillTimer(None, msg.wParam)
                del soon[msg.wParam]
        elif msg.message == 0x113:
            gone = not rainmeter("RainmeterTrayClass")
            guard.missing = guard.missing + 1 if gone else 0
            if guard.missing > 6:
                return
            if not gone:
                guard.check()
        u.DispatchMessageW(ctypes.byref(msg))


main()
