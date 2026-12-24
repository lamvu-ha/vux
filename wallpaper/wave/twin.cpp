// The widgets on the other screens: live pictures of those on the main one, kept by Windows itself, so they cost
// next to nothing and always show the same. What the mouse does on them is passed on to the real ones.
#include "desk.h"
#include <windowsx.h>
#include <mutex>
#include "now.h"

namespace {
struct Leaf { HWND h; int x, y, w, h1; bool operator==(const Leaf& o) const { return h == o.h && x == o.x && y == o.y && w == o.w && h1 == o.h1; } };        // a window of the widget, from its corner
struct Twin {
    HWND src = nullptr, wnd = nullptr; RECT screen{}, from{}, at{}; float k = 1; bool own = false, stays = true; std::vector<Leaf> parts; std::vector<std::unique_ptr<Thumb>> live; Ptr<IDCompositionTarget> target; Ptr<IDCompositionVisual2> root;        // own: one of the user's widgets
    ~Twin() { live.clear(); root = nullptr; target = nullptr; if (wnd && IsWindow(wnd)) DestroyWindow(wnd); }
};
struct Place { HWND wnd, src; RECT from; float k; };
std::vector<std::unique_ptr<Twin>> all; Ptr<IDCompositionDesktopDevice> dev; HWND held = nullptr, over1 = nullptr;
std::mutex lock1; std::vector<Place> places; std::atomic<bool> any{false};
bool is(HWND h, const wchar_t* c) { wchar_t n[40]{}; return h && GetClassNameW(h, n, 40) && !wcscmp(n, c); }
Twin* of(HWND h) { for (auto& t : all) if (t->wnd == h) return t.get(); return nullptr; }

BOOL CALLBACK skin(HWND h, LPARAM out) { wchar_t t[400]{}; if (is(h, L"RainmeterMeterWindow") && IsWindowVisible(h) && GetWindowTextW(h, t, 400) && wcsstr(t, L"\\MacWidgets\\")) ((std::vector<HWND>*)out)->push_back(h); return TRUE; }
std::vector<Leaf> leaves(HWND src, HWND panel) {        // the lowest first
    std::vector<Leaf> v; RECT r; if (!GetWindowRect(src, &r)) return v; auto add = [&](HWND h) { RECT q; if (IsWindowVisible(h) && GetWindowRect(h, &q) && q.right > q.left && q.bottom > q.top) v.push_back({h, q.left - r.left, q.top - r.top, q.right - q.left, q.bottom - q.top}); }; add(src);
    if (src == panel) { std::vector<HWND> on; EnumWindows([](HWND h, LPARAM p) -> BOOL { for (auto n : {L"MacUILive", L"MacUIMusic", L"MacUIRings", L"MacUIPills"}) if (is(h, n)) ((std::vector<HWND>*)p)->push_back(h); return TRUE; }, (LPARAM)&on); for (size_t i = on.size(); i--;) if (GetWindow(on[i], GW_OWNER) == panel) add(on[i]); }
    return v;
}
// Where a widget goes on another screen: as far from the nearer side and from the top as on the main one, in proportion.
RECT where(const RECT& r, const RECT& main, const RECT& s, float& k) {
    float H = (float)(main.bottom - main.top); k = std::min((s.bottom - s.top) / H, (s.right - s.left) / (1100 * H / 950)); int w = (int)std::lround((r.right - r.left) * k), h = (int)std::lround((r.bottom - r.top) * k);
    int x = r.left + r.right > main.left + main.right ? s.right - (int)std::lround((main.right - r.right) * k) - w : s.left + (int)std::lround((r.left - main.left) * k), y = s.top + (int)std::lround((r.top - main.top) * k); return {x, y, x + w, y + h};
}
// The window of the widget under a point of its twin, and that point on it.
HWND aim(const Twin& t, int x, int y, POINT& p) {
    p = {(LONG)std::lround(x / t.k), (LONG)std::lround(y / t.k)}; for (size_t i = t.parts.size(); i-- > 1;) { auto& l = t.parts[i]; if ((is(l.h, L"MacUIPills") || is(l.h, L"MacUIRings")) && p.x >= l.x && p.y >= l.y && p.x < l.x + l.w && p.y < l.y + l.h1) { p.x -= l.x; p.y -= l.y; return l.h; } } return t.src;
}
POINT inside(const Twin& t, HWND h, int x, int y) { POINT p{(LONG)std::lround(x / t.k), (LONG)std::lround(y / t.k)}; for (auto& l : t.parts) if (l.h == h) { p.x -= l.x; p.y -= l.y; } return p; }
void leaves1() { if (over1) PostMessageW(over1, WM_MOUSELEAVE, 0, 0); over1 = nullptr; }
LRESULT CALLBACK proc(HWND h, UINT m, WPARAM w, LPARAM l) {
    Twin* t = of(h); if (!t) return DefWindowProcW(h, m, w, l); int x = GET_X_LPARAM(l), y = GET_Y_LPARAM(l); POINT p; auto send = [&](HWND to, UINT what) { bool ours = !is(to, L"RainmeterMeterWindow"); PostMessageW(to, what, ours ? w | FROM_TWIN : w, MAKELPARAM(p.x, p.y)); };
    switch (m) {
    case WM_MOUSEACTIVATE: return MA_NOACTIVATE;
    case WM_ERASEBKGND: return 1;
    case WM_PAINT: ValidateRect(h, nullptr); return 0;
    case WM_SETCURSOR: { POINT q; GetCursorPos(&q); ScreenToClient(h, &q); HWND to = aim(*t, q.x, q.y, p); SetCursor(LoadCursorW(nullptr, (LPCWSTR)(held || is(to, L"MacUIPills") || is(to, L"MacUIRings") ? IDC_HAND : IDC_ARROW))); return TRUE; }
    case WM_LBUTTONDOWN: case WM_LBUTTONDBLCLK: held = aim(*t, x, y, p); SetCapture(h); send(held, WM_LBUTTONDOWN); return 0;
    case WM_MOUSEMOVE: { HWND to = held; if (to) p = inside(*t, to, x, y); else to = aim(*t, x, y, p); if (is(to, L"RainmeterMeterWindow")) { leaves1(); return 0; } if (to != over1) { leaves1(); over1 = to; } TRACKMOUSEEVENT k{sizeof k, TME_LEAVE, h, 0}; TrackMouseEvent(&k); send(to, m); return 0; }
    case WM_MOUSELEAVE: if (!held) leaves1(); return 0;
    case WM_LBUTTONUP: if (held) { HWND to = held; held = nullptr; p = inside(*t, to, x, y); send(to, m); ReleaseCapture(); } return 0;
    case WM_CAPTURECHANGED: if (held) { PostMessageW(held, WM_CAPTURECHANGED, 0, 0); held = nullptr; } return 0;
    case WM_RBUTTONUP: if (t->own) { aim(*t, x, y, p); send(t->src, m); } else { POINT q; GetCursorPos(&q); askMenu(q.x, q.y); } return 0;
    case WM_MOUSEWHEEL: { POINT q{x, y}; ScreenToClient(h, &q); HWND to = aim(*t, q.x, q.y, p); if (!is(to, L"RainmeterMeterWindow")) { RECT r; GetWindowRect(to, &r); PostMessageW(to, m, w, MAKELPARAM(r.left + p.x, r.top + p.y)); } return 0; }
    }
    return DefWindowProcW(h, m, w, l);
}
Ptr<IDCompositionVisual2> visual() { Ptr<IDCompositionVisual2> v; check_hresult(dev->CreateVisual(v.put())); return v; }
void show(Twin& t) {                                 // its pictures anew
    t.live.clear(); check_hresult(t.root->RemoveAllVisuals());
    for (auto& l : t.parts) if (auto i = thumb(l.h, t.wnd, dev.get())) { check_hresult(i->visual->SetTransform(put(l.x * t.k, l.y * t.k, t.k * l.w / i->size.cx, t.k * l.h1 / i->size.cy))); check_hresult(t.root->AddVisual(i->visual.get(), FALSE, nullptr)); t.live.push_back(std::move(i)); }
    check_hresult(dev->Commit());
}
void sync() {
    HWND panel = panelWindow(); auto s = screens(); if (s.size() < 2 || !panel || !IsWindowVisible(panel)) { held = nullptr; over1 = nullptr; all.clear(); dev = nullptr; std::lock_guard g(lock1); places.clear(); any = false; return; }
    if (!dev) check_hresult(DCompositionCreateDevice3(nullptr, __uuidof(IDCompositionDesktopDevice), dev.put_void()));
    std::vector<HWND> v; EnumWindows(skin, (LPARAM)&v); for (HWND h = nullptr; (h = FindWindowExW(nullptr, h, L"MacUIWidget", nullptr));) if (IsWindowVisible(h)) v.push_back(h);
    for (auto& t : all) t->stays = false;
    for (size_t i = 1; i < s.size(); i++) for (HWND src : v) {
        RECT r; if (!GetWindowRect(src, &r) || r.right - r.left < 20 || r.bottom - r.top < 20) continue; float k; RECT at = where(r, s[0], s[i], k); Twin* t = nullptr; for (auto& x : all) if (x->src == src && !x->stays && x->k == k && EqualRect(&x->screen, &s[i])) { t = x.get(); break; }
        if (t && (!IsWindow(t->wnd) || GetWindow(t->wnd, GW_OWNER) != panel)) t = nullptr; int w = at.right - at.left, h = at.bottom - at.top; bool own = is(src, L"MacUIWidget");
        if (!t) {
            auto n = std::make_unique<Twin>(); t = n.get(); t->src = src; t->screen = s[i]; t->k = k; t->own = own; DWORD through = !own && GetWindowLongW(src, GWL_EXSTYLE) & WS_EX_TRANSPARENT ? WS_EX_LAYERED | WS_EX_TRANSPARENT : 0;
            t->wnd = CreateWindowExW(WS_EX_NOREDIRECTIONBITMAP | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE | through, L"MacUITwin", L"", WS_POPUP, at.left, at.top, w, h, panel, nullptr, GetModuleHandleW(nullptr), nullptr); if (!t->wnd) continue; if (through) SetLayeredWindowAttributes(t->wnd, 0, 255, LWA_ALPHA);
            check_hresult(dev->CreateTargetForHwnd(t->wnd, TRUE, t->target.put())); t->root = visual(); check_hresult(t->target->SetRoot(t->root.get())); all.push_back(std::move(n));
        }
        t->stays = true; t->from = r; auto parts = leaves(src, panel); if (parts != t->parts) { t->parts = parts; show(*t); }
        if (at.right - at.left != t->at.right - t->at.left || at.bottom - at.top != t->at.bottom - t->at.top) SetWindowPos(t->wnd, nullptr, at.left, at.top, w, h, SWP_NOACTIVATE | SWP_NOZORDER | SWP_NOOWNERZORDER);
        t->at = at; if (!IsWindowVisible(t->wnd)) ShowWindow(t->wnd, SW_SHOWNOACTIVATE); layOver(t->wnd, panel, at.left, at.top, w, h);
    }
    std::erase_if(all, [](auto& t) { return !t->stays; }); std::lock_guard g(lock1); places.clear(); for (auto& t : all) places.push_back({t->wnd, t->src, t->from, t->k}); any = !places.empty();
}
}

// Whether p lies on a twin of the skin: then it becomes that point of the skin itself.
bool twinPoint(HWND src, POINT& p) {
    if (!any) return false; HWND h = GetAncestor(WindowFromPoint(p), GA_ROOT); std::lock_guard g(lock1);
    for (auto& t : places) if (t.wnd == h && t.src == src) { RECT r; if (!GetWindowRect(h, &r)) return false; p = {t.from.left + (LONG)std::lround((p.x - r.left) / t.k), t.from.top + (LONG)std::lround((p.y - r.top) / t.k)}; return true; } return false;
}
void twins() {
    winrt::init_apartment(winrt::apartment_type::multi_threaded); WNDCLASSW c{}; c.lpfnWndProc = proc; c.hInstance = GetModuleHandleW(nullptr); c.lpszClassName = L"MacUITwin"; RegisterClassW(&c); ULONGLONG checked = 0;
    for (;;) {
        MSG m; while (PeekMessageW(&m, nullptr, 0, 0, PM_REMOVE)) DispatchMessageW(&m); ULONGLONG every = held ? 16 : all.empty() ? 400 : 150, t = GetTickCount64();
        if (t - checked >= every) { checked = t; try { sync(); } catch (...) { all.clear(); dev = nullptr; Sleep(1000); } }
        t = GetTickCount64(); MsgWaitForMultipleObjects(0, nullptr, FALSE, checked + every > t ? (DWORD)(checked + every - t) : 1, QS_ALLINPUT);
    }
}
