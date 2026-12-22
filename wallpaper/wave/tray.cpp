// The notification icons Windows keeps hidden: what they are, and pressing one of them.
// Windows only takes a press through its own flyout, so that is opened unseen, pressed and shut.
#include <windows.h>
#include <shellapi.h>
#include <shlobj.h>
#include <tlhelp32.h>
#include <uiautomation.h>
#include <winrt/base.h>
#include <algorithm>
#include <atomic>
#include <map>
#include "tray.h"
using Str = std::wstring; template <class T> using Ptr = winrt::com_ptr<T>;
static const wchar_t ROOT[] = L"Control Panel\\NotifyIconSettings\\";
static Str text(const Str& id, const wchar_t* v) { wchar_t s[1024]{}; DWORD n = sizeof s; return RegGetValueW(HKEY_CURRENT_USER, (ROOT + id).c_str(), v, RRF_RT_REG_SZ, nullptr, s, &n) ? L"" : s; }
static bool number(const Str& id, const wchar_t* v, DWORD& d) { DWORD n = 4; return !RegGetValueW(HKEY_CURRENT_USER, (ROOT + id).c_str(), v, RRF_RT_REG_DWORD, nullptr, &d, &n); }
static Str lower(Str s) { CharLowerBuffW(s.data(), (DWORD)s.size()); return s; }
static std::map<Str, std::vector<HWND>> owners() {
    std::vector<HWND> w; EnumWindows([](HWND h, LPARAM p) -> BOOL { ((std::vector<HWND>*)p)->push_back(h); return TRUE; }, (LPARAM)&w); for (HWND h = nullptr; (h = FindWindowExW(HWND_MESSAGE, h, nullptr, nullptr)) && w.size() < 8192;) w.push_back(h);
    std::map<DWORD, Str> paths; std::map<Str, std::vector<HWND>> out; for (HWND h : w) { DWORD pid = 0; GetWindowThreadProcessId(h, &pid); auto [i, fresh] = paths.try_emplace(pid); if (fresh) if (HANDLE p = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid)) { wchar_t s[1024]; DWORD n = 1024; if (QueryFullProcessImageNameW(p, 0, s, &n)) i->second = lower(s); CloseHandle(p); } if (!i->second.empty()) out[i->second].push_back(h); }
    return out;
}
static bool place(const TrayIcon& t, const std::map<Str, std::vector<HWND>>& all, RECT& r) {
    NOTIFYICONIDENTIFIER n{sizeof n}; if (t.guid != GUID{}) { n.guidItem = t.guid; return SUCCEEDED(Shell_NotifyIconGetRect(&n, &r)); }
    auto o = all.find(lower(t.path)); if (o == all.end()) return false; n.uID = t.uid; for (HWND h : o->second) { n.hWnd = h; if (SUCCEEDED(Shell_NotifyIconGetRect(&n, &r))) return true; } return false;
}
static const GUID GHOST{0x6da68f06, 0x00f1, 0x4e6e, {0x81, 0x58, 0x7f, 0x1f, 0xfd, 0x4f, 0x9d, 0xb9}};       // Explorer's own, never shown
// Programs of the system whose path cannot be read, by file name: their icon is told by its name.
static bool sealed(const Str& path) {
    static Str names; static ULONGLONG at = 0; if (!at || GetTickCount64() - at > 1000) { at = GetTickCount64(); names = L"|"; HANDLE s = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0); PROCESSENTRY32W e{sizeof e}; if (Process32FirstW(s, &e)) do { HANDLE h = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, e.th32ProcessID); if (h) CloseHandle(h); else names += lower(e.szExeFile) + L"|"; } while (Process32NextW(s, &e)); CloseHandle(s); }
    return names.find(L"|" + lower(path.substr(path.find_last_of(L'\\') + 1)) + L"|") != Str::npos;
}
std::vector<TrayIcon> trayIcons() {
    std::vector<TrayIcon> out; HKEY k; if (RegOpenKeyExW(HKEY_CURRENT_USER, L"Control Panel\\NotifyIconSettings", 0, KEY_READ, &k)) return out; auto all = owners(); wchar_t name[256];
    for (DWORD i = 0, n = 256; !RegEnumKeyExW(k, i, name, &n, nullptr, nullptr, nullptr, nullptr); i++, n = 256) {
        TrayIcon t; t.id = name; DWORD d = 0; if (number(t.id, L"IsPromoted", d) && d) continue; bool uid = number(t.id, L"UID", d); t.uid = d; Str g = text(t.id, L"IconGuid"); if (!g.empty()) CLSIDFromString(g.c_str(), &t.guid); if ((t.guid == GUID{} && !uid) || t.guid == GHOST) continue;
        t.path = text(t.id, L"ExecutablePath"); if (auto e = t.path.find(L'}'); t.path[0] == L'{' && e != Str::npos) { GUID f; PWSTR p = nullptr; if (SUCCEEDED(CLSIDFromString(t.path.substr(0, e + 1).c_str(), &f)) && SUCCEEDED(SHGetKnownFolderPath(f, 0, nullptr, &p))) t.path = p + t.path.substr(e + 1); CoTaskMemFree(p); }
        RECT r{}; if (!place(t, all, r)) { if (t.guid != GUID{} || !sealed(t.path)) continue; t.sealed = true; } t.at = r; t.tip = text(t.id, L"InitialTooltip"); DWORD z = 0; if (!RegGetValueW(HKEY_CURRENT_USER, (ROOT + t.id).c_str(), L"IconSnapshot", RRF_RT_REG_BINARY, nullptr, nullptr, &z) && z < 1 << 20) { t.png.resize(z); if (RegGetValueW(HKEY_CURRENT_USER, (ROOT + t.id).c_str(), L"IconSnapshot", RRF_RT_REG_BINARY, nullptr, t.png.data(), &z)) t.png.clear(); }
        out.push_back(std::move(t));
    }
    RegCloseKey(k); return out;
}

// ---- Windows' flyout ----
static const wchar_t OVER[] = L"TopLevelWindowForOverflowXamlIsland";
static HWND flyout(bool shown) { for (HWND h = nullptr; (h = FindWindowExW(nullptr, h, OVER, nullptr));) if (!shown || IsWindowVisible(h)) return h; return nullptr; }
struct Veil { HWND h = nullptr; LONG_PTR was = 0; void on(HWND w) { if (h || !w) return; h = w; was = GetWindowLongPtrW(h, GWL_EXSTYLE); SetWindowLongPtrW(h, GWL_EXSTYLE, was | WS_EX_LAYERED | WS_EX_TRANSPARENT); SetLayeredWindowAttributes(h, 0, 0, LWA_ALPHA); } ~Veil() { if (!h) return; SetLayeredWindowAttributes(h, 0, 255, LWA_ALPHA); SetWindowLongPtrW(h, GWL_EXSTYLE, was & ~(LONG_PTR)WS_EX_TRANSPARENT); } };
static Ptr<IUIAutomationElementArray> all(IUIAutomation* a, HWND w, const wchar_t* id) { Ptr<IUIAutomationElement> e; Ptr<IUIAutomationCondition> c; Ptr<IUIAutomationElementArray> r; VARIANT v; v.vt = VT_BSTR; v.bstrVal = SysAllocString(id); if (SUCCEEDED(a->ElementFromHandle(w, e.put())) && SUCCEEDED(a->CreatePropertyCondition(UIA_AutomationIdPropertyId, v, c.put()))) e->FindAll(TreeScope_Descendants, c.get(), r.put()); SysFreeString(v.bstrVal); return r; }
static bool invoke(IUIAutomationElement* e) { Ptr<IUIAutomationInvokePattern> p; AllowSetForegroundWindow(ASFW_ANY); return SUCCEEDED(e->GetCurrentPatternAs(UIA_InvokePatternId, IID_PPV_ARGS(p.put()))) && p && SUCCEEDED(p->Invoke()); }
static bool chevron(IUIAutomation* a) {
    HWND bar = FindWindowW(L"Shell_TrayWnd", nullptr); std::vector<HWND> in; EnumChildWindows(bar, [](HWND h, LPARAM p) -> BOOL { wchar_t c[100]; GetClassNameW(h, c, 100); if (!wcscmp(c, L"Windows.UI.Composition.DesktopWindowContentBridge") || !wcscmp(c, L"Windows.UI.Input.InputSite.WindowClass")) ((std::vector<HWND>*)p)->push_back(h); return TRUE; }, (LPARAM)&in);
    Ptr<IUIAutomationTreeWalker> raw; a->get_RawViewWalker(raw.put()); for (HWND h : in) if (auto l = all(a, h, L"SystemTrayIcon")) { int n = 0; l->get_Length(&n); for (int i = 0; i < n; i++) { Ptr<IUIAutomationElement> e, k; if (FAILED(l->GetElement(i, e.put()))) continue; BSTR c = nullptr; e->get_CurrentClassName(&c); bool b = c && !wcscmp(c, L"SystemTray.NormalButton"); SysFreeString(c); if (!b) continue;
        raw->GetFirstChildElement(e.get(), k.put()); while (k) { BSTR s = nullptr; k->get_CurrentName(&s); bool hit = false; for (wchar_t* q = s; q && *q; q++) hit |= *q == 0xE971 || *q == 0xE972 || *q == 0xE70E || *q == 0xE70D; SysFreeString(s); if (hit) return invoke(e.get()); Ptr<IUIAutomationElement> m; raw->GetNextSiblingElement(k.get(), m.put()); k = m; } } }
    return false;
}
// Presses the icon `id`, or asks for its menu; on a thread of its own. `log`, for checks, gets what it saw.
bool pressTray(const Str& id, bool menu, Str* log) {
    static std::atomic<bool> busy{false}; if (busy.exchange(true)) return false; struct Free { ~Free() { busy = false; } } release;
    Ptr<IUIAutomation2> a; if (FAILED(CoCreateInstance(__uuidof(CUIAutomation8), nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(a.put())))) return false; a->put_ConnectionTimeout(600); a->put_TransactionTimeout(600); a->put_AutoSetFocus(FALSE);
    HWND front = GetForegroundWindow(); Veil veil; veil.on(flyout(false)); if (!flyout(true) && !chevron(a.get())) return false; HWND w = nullptr; for (int i = 0; i < 150 && !(w = flyout(true)); i++) Sleep(8); if (!w) return false; veil.on(w);
    bool done = false; auto icons = trayIcons(); auto own = owners(); for (int tries = 0; tries < 12 && !done; tries++) { Sleep(tries ? 60 : 30); auto l = all(a.get(), w, L"NotifyItemIcon"); int n = 0; if (l) l->get_Length(&n); if (!n) continue;
        std::vector<std::pair<RECT, Ptr<IUIAutomationElement>>> v; for (int i = 0; i < n; i++) { Ptr<IUIAutomationElement> e; RECT r{}; if (SUCCEEDED(l->GetElement(i, e.put())) && SUCCEEDED(e->get_CurrentBoundingRectangle(&r))) v.push_back({r, e}); }
        for (auto& t : icons) { if (!log && t.id != id) continue; RECT r{}; if (!t.sealed && !place(t, own, r)) continue; LONG x = (r.left + r.right) / 2, y = (r.top + r.bottom) / 2; Str base = lower(t.path.substr(t.path.find_last_of(L'\\') + 1)); base = base.substr(0, base.find_last_of(L'.')); for (auto& [b, e] : v) if (t.sealed ? [&] { BSTR s = nullptr; e->get_CurrentName(&s); bool is = s && lower(s).find(base) != Str::npos; SysFreeString(s); return is; }() : x >= b.left && x < b.right && y >= b.top && y < b.bottom) { if (done) break; if (log) { BSTR s = nullptr; e->get_CurrentName(&s); *log += t.id + L" " + t.path.substr(t.path.find_last_of(L'\\') + 1) + L" -> " + (s ? s : L"") + L"\n"; SysFreeString(s); }
            if (t.id == id) { POINT p; RECT f, now; GetCursorPos(&p); GetWindowRect(w, &f); SetWindowPos(w, nullptr, f.left + p.x - (b.left + b.right) / 2, f.top + p.y - (b.top + b.bottom) / 2, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE); Sleep(40); e->get_CurrentBoundingRectangle(&now); if (log) *log += L"moved to " + std::to_wstring(now.left) + L"," + std::to_wstring(now.top) + L"\n";
                if (menu) { Ptr<IUIAutomationElement3> m; e.as(m); AllowSetForegroundWindow(ASFW_ANY); done = m && SUCCEEDED(m->ShowContextMenu()); } else done = invoke(e.get()); } } }
        if (log) for (auto& [b, e] : v) { bool met = false; for (auto& t : icons) { RECT r; if (place(t, own, r)) { LONG x = (r.left + r.right) / 2, y = (r.top + r.bottom) / 2; met |= x >= b.left && x < b.right && y >= b.top && y < b.bottom; } } if (!met) { BSTR s = nullptr; e->get_CurrentName(&s); *log += L"unmatched button: " + Str(s ? s : L"") + L"\n"; SysFreeString(s); } }
        if (log) { *log += L"buttons " + std::to_wstring(n) + L", icons " + std::to_wstring(icons.size()) + L"\n"; if (id.empty()) break; } }
    // Windows keeps its flyout for as long as the app's menu is open: it stays unseen until then.
    auto popup = [] { for (HWND h = nullptr; (h = FindWindowExW(nullptr, h, L"#32768", nullptr));) if (IsWindowVisible(h)) return true; return false; }; auto touched = [] { bool t = false; for (int k : {VK_LBUTTON, VK_RBUTTON, VK_ESCAPE, VK_RETURN}) t |= GetAsyncKeyState(k) != 0; return t; };
    Sleep(done ? 500 : 0); touched(); bool used = false; int calm = 0; for (int i = 0; i < 9000 && IsWindowVisible(w) && calm < 15; i++) { Sleep(20); used |= touched(); bool ours = GetForegroundWindow() == w; calm = popup() || (!ours && !used) ? 0 : calm + 1; }
    if (IsWindowVisible(w)) { if (GetForegroundWindow() == w) SetForegroundWindow(front); for (int i = 0; i < 20 && IsWindowVisible(w); i++) Sleep(20); if (IsWindowVisible(w)) chevron(a.get()); for (int i = 0; i < 40 && IsWindowVisible(w); i++) Sleep(20); }
    if (log) *log += IsWindowVisible(w) ? L"still open\n" : L"shut\n"; return done;
}
#ifdef PROBE
#include <cstdio>
int wmain(int n, wchar_t** v) {
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2); CoInitializeEx(nullptr, COINIT_MULTITHREADED); ULONGLONG t = GetTickCount64(); auto a = trayIcons(); Str s; for (auto& i : a) s += i.id + L" " + i.path.substr(i.path.find_last_of(L'\\') + 1) + L" [" + i.tip + L"] png " + std::to_wstring(i.png.size()) + L" at " + std::to_wstring(i.at.left) + L"," + std::to_wstring(i.at.top) + L"\n"; s += std::to_wstring(GetTickCount64() - t) + L" ms\n----\n"; t = GetTickCount64();
    pressTray(n > 1 ? v[1] : L"", n > 2, &s); s += std::to_wstring(GetTickCount64() - t) + L" ms\n"; char b[20000]; WideCharToMultiByte(CP_UTF8, 0, s.c_str(), -1, b, 20000, nullptr, nullptr); fputs(b, stdout);
}
#endif
