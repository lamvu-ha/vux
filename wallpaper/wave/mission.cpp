// Mission Control in place of Windows' Task View: the windows shrink from where they are until none
// covers another, with the desktops along the top. Opened by Win+Tab, by the menu bar's button (which
// presses Win+Tab) and by whatever else makes Windows open Task View, as three fingers swiped up do.
#include "desk.h"
#include <windowsx.h>
#include <dwmapi.h>
#include <objectarray.h>
#include <propkey.h>
#include <propsys.h>
#include <servprov.h>
#include <shellapi.h>
#include <shlobj.h>
#include <shobjidl.h>
#include <winstring.h>
#include <atomic>
#include <thread>
#include "now.h"

static const WORD MASK = 0xE8;                      // a key that does nothing: Muelle's sign that the Windows key was used
static const int TOGGLE = WM_APP + 4, LEAVE = WM_APP + 5;
static const ULONG_PTR OURS = 0x4D43;               // on the keys sent to Windows' Task View
static std::atomic<bool> showing{false};

// ---- the desktops, as Explorer keeps them ----
// There is no public way to them. Asked for by its identifier, the interface is either this one or absent,
// and then there is one desktop to show and the keys of Windows to work with.
struct Shown { HWND h; RECT r; };                    // r: on its screen
struct Space { GUID id{}; Str name; bool here = true; std::vector<Shown> windows; };
static const GUID SHELL{0xC2F03A33, 0x21F5, 0x47FA, {0xB4, 0xBB, 0x15, 0x63, 0x62, 0xA2, 0xF2, 0x39}}, MANAGER{0xC5E0CDCA, 0x7B6E, 0x41B2, {0x9F, 0xC4, 0xD9, 0x39, 0x75, 0xCC, 0x46, 0x7B}}, IMANAGER{0x53F5CA0B, 0x158F, 0x4124, {0x90, 0x0C, 0x05, 0x71, 0x58, 0x06, 0x0B, 0x27}},
    IDESKTOP{0x3F07F4BE, 0xB107, 0x441A, {0xAF, 0x0F, 0x39, 0xD8, 0x25, 0x29, 0x07, 0x2C}}, IVIEWS{0x1841C6D7, 0x4F9D, 0x42C0, {0xAF, 0x41, 0x87, 0x47, 0x53, 0x8F, 0x10, 0xE5}};
template <class... A> static HRESULT ask(IUnknown* o, int slot, A... a) { return ((HRESULT(WINAPI*)(IUnknown*, A...))(*(void***)o)[slot])(o, a...); }
enum { MOVE_VIEW = 4, CURRENT = 6, DESKTOPS = 7, SWITCH = 9, CREATE = 11, REMOVE = 13, ID = 4, NAME = 5, VIEW_OF = 6 };
struct Desktops {
    Ptr<IServiceProvider> shell; Ptr<IUnknown> manager; std::vector<Ptr<IUnknown>> all; std::vector<GUID> ids; GUID here{};
    Desktops() {
        if (FAILED(CoCreateInstance(SHELL, nullptr, CLSCTX_LOCAL_SERVER, IID_PPV_ARGS(shell.put()))) || FAILED(shell->QueryService(MANAGER, IMANAGER, manager.put_void())) || !manager) { manager = nullptr; return; }
        Ptr<IUnknown> now; if (SUCCEEDED(ask(manager.get(), CURRENT, (void**)now.put())) && now) ask(now.get(), ID, &here);
        Ptr<IObjectArray> list; UINT n = 0; if (FAILED(ask(manager.get(), DESKTOPS, (void**)list.put())) || !list) { manager = nullptr; return; } list->GetCount(&n);
        for (UINT i = 0; i < n; i++) { Ptr<IUnknown> d; GUID id{}; if (SUCCEEDED(list->GetAt(i, IDESKTOP, d.put_void())) && d && SUCCEEDED(ask(d.get(), ID, &id))) { all.push_back(d); ids.push_back(id); } }
    }
    IUnknown* find(const GUID& id) { for (size_t i = 0; i < all.size(); i++) if (ids[i] == id) return all[i].get(); return nullptr; }
};
static std::mutex shownLock; static RECT shownRect{}; static RECT shownAt() { std::lock_guard g(shownLock); return shownRect; }        // the screen Mission Control is for
bool app(HWND h, bool any) {                        // a window of an app, wherever it is; any: also a minimized one, or on another display
    if (!IsWindowVisible(h) || (IsIconic(h) && !any)) return false; LONG ex = GetWindowLongW(h, GWL_EXSTYLE), st = GetWindowLongW(h, GWL_STYLE); if (ex & WS_EX_TOOLWINDOW && !(ex & WS_EX_APPWINDOW)) return false;
    if ((GetWindow(h, GW_OWNER) || ex & WS_EX_NOACTIVATE) && !(ex & WS_EX_APPWINDOW) && (st & WS_CAPTION) != WS_CAPTION) return false; BYTE a = 255; COLORREF k; DWORD f = 0; if (ex & WS_EX_LAYERED && GetLayeredWindowAttributes(h, &k, &a, &f) && f & LWA_ALPHA && a < 10) return false;
    wchar_t c[64]{}; GetClassNameW(h, c, 64); for (auto x : {L"Progman", L"WorkerW", L"Shell_TrayWnd", L"RainmeterMeterWindow", L"XamlExplorerHostIslandWindow", L"Windows.UI.Core.CoreWindow"}) if (!wcscmp(c, x)) return false; if (!wcsncmp(c, L"MacUI", 5) || (!wcsncmp(c, L"Muelle", 6) && !GetWindowTextLengthW(h))) return false;
    if (!GetWindowTextLengthW(h)) return false; if (any) return true; RECT r; return SUCCEEDED(DwmGetWindowAttribute(h, DWMWA_EXTENDED_FRAME_BOUNDS, &r, sizeof r)) && r.right - r.left > 60 && r.bottom - r.top > 40 && [&] { RECT s = screenOf(h), on = shownAt(); return EqualRect(&s, &on); }();
}
DWORD hidden(HWND h) { DWORD c = 0; DwmGetWindowAttribute(h, DWMWA_CLOAKED, &c, sizeof c); return c; }
static std::vector<Shown> windowsHere() {           // lowest first
    std::vector<Shown> v; EnumWindows([](HWND h, LPARAM p) -> BOOL { if (app(h) && !hidden(h)) { Shown s{h, {}}; DwmGetWindowAttribute(h, DWMWA_EXTENDED_FRAME_BOUNDS, &s.r, sizeof s.r); RECT o = shownAt(); OffsetRect(&s.r, -o.left, -o.top); ((std::vector<Shown>*)p)->push_back(s); } return TRUE; }, (LPARAM)&v); std::reverse(v.begin(), v.end()); return v;
}
static std::vector<Space> readSpaces() {            // asks Explorer: not for the drawing thread
    Desktops d; std::vector<Space> v; if (!d.manager || d.all.empty()) { v.push_back({}); v[0].name = L"Desktop 1"; v[0].windows = windowsHere(); return v; }
    for (size_t i = 0; i < d.all.size(); i++) { Space s; s.id = d.ids[i]; s.here = d.ids[i] == d.here; HSTRING n = nullptr; if (SUCCEEDED(ask(d.all[i].get(), NAME, &n)) && n) { s.name = WindowsGetStringRawBuffer(n, nullptr); WindowsDeleteString(n); } if (s.name.empty()) s.name = L"Desktop " + std::to_wstring(i + 1); if (s.here) s.windows = windowsHere(); v.push_back(std::move(s)); }
    if (v.size() > 1) if (Ptr<IVirtualDesktopManager> m; SUCCEEDED(CoCreateInstance(__uuidof(VirtualDesktopManager), nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(m.put())))) {
        std::vector<HWND> away; EnumWindows([](HWND h, LPARAM p) -> BOOL { if (hidden(h) & DWM_CLOAKED_SHELL && app(h)) ((std::vector<HWND>*)p)->push_back(h); return TRUE; }, (LPARAM)&away); std::reverse(away.begin(), away.end());
        for (HWND h : away) { GUID id{}; if (FAILED(m->GetWindowDesktopId(h, &id))) continue; for (auto& s : v) if (!s.here && s.id == id) { Shown w{h, {}}; DwmGetWindowAttribute(h, DWMWA_EXTENDED_FRAME_BOUNDS, &w.r, sizeof w.r); RECT o = shownAt(); OffsetRect(&w.r, -o.left, -o.top); s.windows.push_back(w); } }
    }
    return v;
}
void pressKeys(std::initializer_list<WORD> k) { std::vector<INPUT> in; auto put = [&](WORD c, DWORD f) { INPUT i{}; i.type = INPUT_KEYBOARD; i.ki.wVk = c; i.ki.dwFlags = f | (c == VK_LWIN || c == VK_LEFT || c == VK_RIGHT ? KEYEVENTF_EXTENDEDKEY : 0); in.push_back(i); }; for (auto c : k) put(c, 0); for (auto i = k.end(); i != k.begin();) put(*--i, KEYEVENTF_KEYUP); SendInput((UINT)in.size(), in.data(), sizeof(INPUT)); }

// ---- what is on screen ----
struct Tile { HWND h = nullptr; R real{}, from{}, to{}, now{}; double since = 0, dur = 0; std::unique_ptr<Thumb> live; Ptr<IDCompositionVisual2> holder, box; Ptr<IDCompositionRectangleClip> clip; Ptr<IDCompositionEffectGroup> fade; Sheet shade; float alpha = 1, square = 0; bool gone = false; Str name; Pic icon; };
struct Mini { GUID id{}; std::vector<std::unique_ptr<Thumb>> live; Ptr<IDCompositionVisual2> box; Ptr<IDCompositionEffectGroup> fade; float x = -1; bool gone = false; Str seen; };
struct Ghost { std::unique_ptr<Thumb> live; Ptr<IDCompositionVisual2> box; Ptr<IDCompositionEffectGroup> fade; };
enum { NONE, WINDOW, SPACE, SHUT, PLUS };
struct Aim { int what = NONE; size_t i = 0; bool operator==(const Aim& o) const { return what == o.what && i == o.i; } };
static struct Mission {
    HWND wnd = nullptr, front = nullptr; RECT scr{}; Ptr<IDCompositionDesktopDevice> dev; Ptr<IDCompositionTarget> target; Ptr<IDCompositionVisual2> root, under, middle, strip, lift; std::unique_ptr<Thumb> wall; Sheet dim, band, ink; Ptr<IDCompositionEffectGroup> dimFade, inkFade; Ptr<IDCompositionRectangleClip> bandClip;
    std::vector<std::unique_ptr<Tile>> tiles; std::vector<Ghost> ghosts; std::vector<std::unique_ptr<Mini>> minis; std::vector<Space> spaces; double since = 0, closing = 0, asked = 0, calm = 0, nudged = 0, clock = 0, real = 0; bool wide = false, moving = false, sliding = false, dirty = true, asking = false, leaveHeld = false; float open = 0; Aim hover, held; POINT at{}; float gx = 0, gy = 0; bool drag = false; int session = 0;
} m;
static std::map<Str, Pic> icons;
static const float BAR = 33.3f, LOW = 40, TALL = 146, TH = 84, FOOT = 104, OPEN = .38f, SHUT_TIME = .30f;
bool missionOpen() { return m.wnd; }
// Time for what moves: a frame that comes late holds everything back a little, instead of making it jump.
static double tick() { double r = clockNow(); if (!m.moving) { m.clock += r - m.real; m.real = r; } return m.clock; }
static void begin() { tick(); m.moving = true; }
static float lerp(float a, float b, float t) { return a + (b - a) * t; }
static R mix(R a, R b, float t) { return {lerp(a.x, b.x, t), lerp(a.y, b.y, t), lerp(a.w, b.w, t), lerp(a.h, b.h, t)}; }
static float stripTall() { return lerp(LOW, TALL, m.open); }
D2D_MATRIX_3X2_F put(float x, float y, float k, float ky) { D2D_MATRIX_3X2_F t{}; t._11 = k; t._22 = ky ? ky : k; t._31 = x; t._32 = y; return t; }
void rounded(IDCompositionRectangleClip* c, float w, float h, float r) { c->SetLeft(0.f); c->SetTop(0.f); c->SetRight(w); c->SetBottom(h); c->SetTopLeftRadiusX(r); c->SetTopLeftRadiusY(r); c->SetTopRightRadiusX(r); c->SetTopRightRadiusY(r); c->SetBottomLeftRadiusX(r); c->SetBottomLeftRadiusY(r); c->SetBottomRightRadiusX(r); c->SetBottomRightRadiusY(r); }
std::unique_ptr<Thumb> thumb(HWND h, HWND on, IDCompositionDesktopDevice* dev) {
    typedef HRESULT(WINAPI * Make)(HWND, HWND, DWORD, DWM_THUMBNAIL_PROPERTIES*, void*, void**, HTHUMBNAIL*); static auto make = (Make)GetProcAddress(LoadLibraryW(L"dwmapi.dll"), (LPCSTR)147); if (!make) return nullptr;
    auto l = std::make_unique<Thumb>(); HTHUMBNAIL t = nullptr; if (FAILED(DwmRegisterThumbnail(on, h, &t))) return nullptr; DwmQueryThumbnailSourceSize(t, &l->size); DwmUnregisterThumbnail(t); if (l->size.cx < 1 || l->size.cy < 1) return nullptr;
    DWM_THUMBNAIL_PROPERTIES p{}; p.dwFlags = DWM_TNP_VISIBLE | DWM_TNP_RECTDESTINATION | DWM_TNP_RECTSOURCE | DWM_TNP_OPACITY | DWM_TNP_SOURCECLIENTAREAONLY; p.opacity = 255; p.fVisible = TRUE; p.rcDestination = {0, 0, l->size.cx, l->size.cy}; p.rcSource = p.rcDestination;
    if (RECT o, e; GetWindowRect(h, &o) && SUCCEEDED(DwmGetWindowAttribute(h, DWMWA_EXTENDED_FRAME_BOUNDS, &e, sizeof e)) && e.right - e.left == l->size.cx) OffsetRect(&p.rcSource, e.left - o.left, e.top - o.top);        // past the borders nobody sees
    return SUCCEEDED(make(on, h, 2, &p, dev, l->visual.put_void(), &l->id)) && l->visual ? std::move(l) : nullptr;
}
static void atHome(Thumb& t, HWND desktop) { RECT r{}; GetWindowRect(desktop, &r); t.visual->SetOffsetX((float)(r.left - scr.left)); t.visual->SetOffsetY((float)(r.top - scr.top)); }        // the desktop is one window over all screens
static std::unique_ptr<Thumb> live(HWND h) { return thumb(h, m.wnd, m.dev.get()); }
static Ptr<IDCompositionVisual2> visual() { Ptr<IDCompositionVisual2> v; check_hresult(m.dev->CreateVisual(v.put())); return v; }
static Ptr<IDCompositionEffectGroup> fading(IDCompositionVisual2* v, float a) { Ptr<IDCompositionEffectGroup> f; check_hresult(m.dev->CreateEffectGroup(f.put())); check_hresult(f->SetOpacity(a)); check_hresult(v->SetEffect(f.get())); return f; }
static void over(IDCompositionVisual2* p, IDCompositionVisual2* c) { check_hresult(p->AddVisual(c, FALSE, nullptr)); }        // above its brothers


// ---- where the windows go ----
// In rows, keeping who is above and who is to the left; the number of rows that leaves them largest wins. All in pixels.
static void arrange(double dur) {
    begin();     std::vector<Tile*> v; for (auto& t : m.tiles) if (!t->gone) v.push_back(t.get()); if (v.empty()) return; float top = (m.wide ? TALL : LOW) + 26, gapX = 30 * u, gapY = 46 * u; R area{44 * u, top * u, (SW - 88) * u, (950 - FOOT - top - 22) * u};
    auto grow = [&](Tile* t) { return lerp(1.45f, 1, std::min(1.f, t->real.h / (800 * u))); }; std::sort(v.begin(), v.end(), [](Tile* a, Tile* b) { return a->real.y + a->real.h / 2 < b->real.y + b->real.h / 2; });
    std::vector<std::vector<Tile*>> best; float k = 0, all = 0; for (auto* t : v) all += t->real.w * grow(t);
    for (size_t n = 1; n <= v.size() && n <= 6; n++) {
        std::vector<std::vector<Tile*>> rows(1); float w = 0, width = 0, tall = 0; for (auto* t : v) { float a = t->real.w * grow(t); if (!rows.back().empty() && rows.size() < n && w + a / 2 > all / n) { rows.emplace_back(); w = 0; } rows.back().push_back(t); w += a; }
        float s = 9; for (auto& r : rows) { float a = 0, h = 0; for (auto* t : r) { a += t->real.w * grow(t); h = std::max(h, t->real.h * grow(t)); } s = std::min(s, (area.w - gapX * (r.size() - 1)) / a); width = std::max(width, a); tall += h; }
        s = std::min(s, (area.h - gapY * (rows.size() - 1)) / tall); if (s > k * 1.02f) { k = s; best = rows; }
    }
    k = std::min(k, .86f); float tall = -gapY; for (auto& r : best) { float h = 0; for (auto* t : r) h = std::max(h, t->real.h * std::min(1.f, grow(t) * k)); tall += h + gapY; } float y = area.y + std::max(0.f, (area.h - tall) / 2); double now = tick();
    for (auto& r : best) {
        std::sort(r.begin(), r.end(), [](Tile* a, Tile* b) { return a->real.x + a->real.w / 2 < b->real.x + b->real.w / 2; }); float w = -gapX, h = 0; for (auto* t : r) { float s = std::min(1.f, grow(t) * k); w += t->real.w * s + gapX; h = std::max(h, t->real.h * s); } float x = area.x + (area.w - w) / 2;
        for (auto* t : r) { float s = std::min(1.f, grow(t) * k); t->from = t->now; t->to = {x, y + (h - t->real.h * s) / 2, t->real.w * s, t->real.h * s}; t->since = now; t->dur = dur; x += t->real.w * s + gapX; } y += h + gapY;
    }
}
Str key(HWND h, bool& id) {                  // what its icon is found by
    Str r; id = false; Ptr<IPropertyStore> s; if (SUCCEEDED(SHGetPropertyStoreForWindow(h, IID_PPV_ARGS(s.put())))) { PROPVARIANT v; PropVariantInit(&v); if (SUCCEEDED(s->GetValue(PKEY_AppUserModel_ID, &v)) && v.vt == VT_LPWSTR && v.pwszVal && wcschr(v.pwszVal, L'!')) { r = v.pwszVal; id = true; } PropVariantClear(&v); } if (id) return r;
    DWORD p = 0; GetWindowThreadProcessId(h, &p); if (HANDLE q = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, p)) { wchar_t t[1024]; DWORD n = 1024; if (QueryFullProcessImageNameW(q, 0, t, &n)) r = t; CloseHandle(q); } return r;
}
static void findIcon(HWND h) {
    int session = m.session; job([=] { bool id; Str k = key(h, id); if (k.empty()) return; auto px = std::make_shared<Pixels>(); try { *px = id ? appIcon(k, 96) : fileIcon(k, 96); } catch (...) {} later([=] { if (session != m.session || !m.wnd) return; Pic& p = icons[k]; if (!p && px->w) p = g.pic(*px); for (auto& t : m.tiles) if (t->h == h) t->icon = p; m.dirty = true; }); });
}
static bool addTile(const Shown& s) {
    auto t = std::make_unique<Tile>(); t->h = s.h; t->live = live(s.h); if (!t->live) return false; t->real = {(float)s.r.left, (float)s.r.top, (float)(s.r.right - s.r.left), (float)(s.r.bottom - s.r.top)}; t->from = t->to = t->now = t->real; t->square = IsZoomed(s.h) ? 1 : 0; wchar_t n[300]{}; GetWindowTextW(s.h, n, 300); t->name = n;
    t->holder = visual(); t->box = visual(); check_hresult(m.dev->CreateRectangleClip(t->clip.put())); check_hresult(t->box->SetClip(t->clip.get())); over(t->box.get(), t->live->visual.get()); t->fade = fading(t->holder.get(), 1);
    // its shadow, at a quarter of the size it is seen at: there is nothing sharp in it
    float w = t->real.w * .5f / u, h = t->real.h * .5f / u; t->shade.make(m.dev.get(), (UINT)((w + 60) * u / 3), (UINT)((h + 60) * u / 3)); t->shade.draw([&] { At a(D2D1::Matrix3x2F::Scale(u / 3, u / 3)); for (int i = 0; i < 24; i++) { float d = i * 1.15f; g.dc->DrawRoundedRectangle({{30 - d, 30 - d, 30 + w + d, 30 + h + d}, 6 + d, 6 + d}, g.ink({0, 0, 0, .40f * std::exp(-d * d / 150)}), 1.25f); } });
    over(t->holder.get(), t->shade.visual.get()); over(t->holder.get(), t->box.get()); over(m.middle.get(), t->holder.get()); findIcon(s.h); m.tiles.push_back(std::move(t)); return true;
}
static void place(Tile& t, float in) {              // in: how far from its real place, for what only shrunk windows have
    float k = t.now.w / t.real.w, w = t.now.w, h = t.now.h; t.box->SetTransform(put(t.now.x, t.now.y, w / t.live->size.cx, h / t.live->size.cy)); rounded(t.clip.get(), (float)t.live->size.cx, (float)t.live->size.cy, lerp(t.square ? 0 : 8 * u / 1.684f * 2, 9 * u, in) / std::max(k, .05f));
    float sw = t.real.w * .5f, sh = t.real.h * .5f, kx = w / sw, ky = h / sh; t.shade.visual->SetTransform(put(t.now.x - 30 * u * kx, t.now.y - 30 * u * ky + 7 * u * in, 3 * kx, 3 * ky)); t.fade->SetOpacity(t.alpha);
}

// ---- the desktops along the top ----
static float tileW() { return TH * SW / 950; }
static R spaceAt(size_t i) { float w = tileW(), all = m.spaces.size() * (w + 22) - 22; return {(SW - all) / 2 + i * (w + 22), 24 - (1 - m.open) * (TH + 30), w, TH}; }        // in units
static R plusAt() { return {SW - 66, 24 - (1 - m.open) * (TH + 30) + 14, 46, TH - 28}; }
static void fillMinis() {
    HWND desktop = FindWindowW(L"Progman", nullptr); for (auto& o : m.minis) { o->gone = true; for (auto& s : m.spaces) if (s.id == o->id) o->gone = false; }
    for (size_t i = 0; i < m.minis.size();) if (m.minis[i]->gone) { m.strip->RemoveVisual(m.minis[i]->box.get()); m.minis.erase(m.minis.begin() + i); } else i++;
    for (auto& s : m.spaces) {
        Str seen; for (auto& w : s.windows) seen += std::to_wstring((size_t)w.h) + L"," + std::to_wstring(w.r.left) + L"," + std::to_wstring(w.r.top) + L"," + std::to_wstring(w.r.right) + L"," + std::to_wstring(w.r.bottom) + L";"; Mini* o = nullptr; for (auto& x : m.minis) if (x->id == s.id) o = x.get(); if (o && o->seen == seen) continue;
        if (!o) { m.minis.push_back(std::make_unique<Mini>()); o = m.minis.back().get(); o->id = s.id; o->box = visual(); o->fade = fading(o->box.get(), 1); Ptr<IDCompositionRectangleClip> c; check_hresult(m.dev->CreateRectangleClip(c.put())); rounded(c.get(), SW * u, 950 * u, 7 * u * 950 / TH); check_hresult(o->box->SetClip(c.get())); over(m.strip.get(), o->box.get()); }
        o->seen = seen; o->box->RemoveAllVisuals(); o->live.clear(); if (auto l = live(desktop)) { atHome(*l, desktop); over(o->box.get(), l->visual.get()); o->live.push_back(std::move(l)); }
        for (auto& w : s.windows) if (auto l = live(w.h)) { l->visual->SetOffsetX((float)w.r.left); l->visual->SetOffsetY((float)w.r.top); over(o->box.get(), l->visual.get()); o->live.push_back(std::move(l)); }
    }
}
static bool sameWindows(const std::vector<Shown>& v) { size_t n = 0; for (auto& t : m.tiles) if (!t->gone) n++; if (n != v.size()) return false; for (auto& s : v) { bool ok = false; for (auto& t : m.tiles) ok |= !t->gone && t->h == s.h && t->live->size.cx == s.r.right - s.r.left && t->live->size.cy == s.r.bottom - s.r.top; if (!ok) return false; } return true; }
static void drop(Tile& t) { t.gone = true; m.middle->RemoveVisual(t.holder.get()); }
static void takeWindows(const std::vector<Shown>& v) {        // what has come and gone while this is open
    if (m.drag || sameWindows(v)) return; m.hover = m.held = {}; for (auto& t : m.tiles) { bool stays = false; for (auto& s : v) stays |= s.h == t->h && t->live->size.cx == s.r.right - s.r.left && t->live->size.cy == s.r.bottom - s.r.top; if (!stays) drop(*t); } std::erase_if(m.tiles, [](auto& t) { return t->gone; });
    for (auto& s : v) { bool known = false; for (auto& t : m.tiles) known |= t->h == s.h; if (!known && addTile(s)) { auto& t = *m.tiles.back(); t.alpha = 0; } } arrange(.26); for (auto& t : m.tiles) if (!t->alpha) { t->now = t->to; t->now.x += t->to.w * .06f; t->now.y += t->to.h * .06f; t->now.w *= .88f; t->now.h *= .88f; t->from = t->now; } m.dirty = true;
}
static void askSpaces(std::function<void()> first = nullptr) {
    if (m.asking && !first) return; m.asking = true; int session = m.session; job([=] { if (first) first(); auto v = std::make_shared<std::vector<Space>>(readSpaces()); later([=] {
        if (session != m.session || !m.wnd) return; On on(m.scr); m.asking = false; m.asked = tick(); if (m.closing) return; m.spaces = *v; for (auto& s : m.spaces) if (s.here) takeWindows(s.windows); if (m.open > 0 || tick() - m.since > OPEN + .05) fillMinis(); m.dirty = true; }); });
}

// ---- opening and leaving ----
static void close() { if (!m.wnd) return; HWND h = m.wnd; int s = m.session + 1; m.minis.clear(); m.tiles.clear(); m.ghosts.clear(); m.wall.reset(); m = {}; m.session = s; showing = false; DestroyWindow(h); if (g.d3) { g.dev->ClearResources(); if (auto t = g.d3.try_as<IDXGIDevice3>()) t->Trim(); } }
void missionLost() { close(); icons.clear(); }
static void leave(HWND to, bool own = true) {       // own: ours to say which window comes forward
    if (!m.wnd || m.closing) return; begin(); m.closing = tick(); if (m.drag && m.held.i < m.tiles.size()) { auto* v = m.tiles[m.held.i]->holder.get(); m.lift->RemoveVisual(v); over(m.middle.get(), v); } m.hover = m.held = {}; m.drag = false; m.dirty = true; HWND front = to ? to : m.front; if (own && front && IsWindow(front) && !IsIconic(front)) SetForegroundWindow(front);
    if (to) for (auto& t : m.tiles) if (t->h == to) { m.middle->RemoveVisual(t->holder.get()); over(m.middle.get(), t->holder.get()); }
    for (auto& t : m.tiles) { t->from = t->now; t->to = t->real; t->since = m.closing; t->dur = SHUT_TIME; t->gone = false; }
}
static Aim under(float x, float y) {                // in units
    if (y < stripTall()) { if (m.open < .5f) return {}; if (plusAt().has(x, y)) return {PLUS, 0}; for (size_t i = 0; i < m.spaces.size(); i++) { R r = spaceAt(i); if (m.spaces.size() > 1 && std::hypot(x - r.x, y - r.y) < 12) return {SHUT, i}; if (r.has(x, y) || R{r.x, r.y, r.w, r.h + 24}.has(x, y)) return {SPACE, i}; } return {}; }
    for (size_t i = m.tiles.size(); i--;) { R r = m.tiles[i]->now; if (R{r.x / u, r.y / u, r.w / u, r.h / u}.has(x, y)) return {WINDOW, i}; } return {};
}
static void onSpace(size_t i) {
    if (i >= m.spaces.size()) return; if (m.spaces[i].here) { leave(nullptr); return; } GUID id = m.spaces[i].id; int session = m.session; m.calm = tick() + 1.2; m.front = nullptr;
    job([=] { { Desktops d; if (auto* s = d.manager ? d.find(id) : nullptr) ask(d.manager.get(), SWITCH, s); } Sleep(140); auto v = std::make_shared<std::vector<Shown>>(windowsHere()); later([=] { if (session != m.session || !m.wnd || m.closing) return; On on(m.scr); takeWindows(*v); for (auto& t : m.tiles) t->now = t->from = t->to; leave(m.tiles.empty() ? nullptr : m.tiles.back()->h); }); });
}
static void shutSpace(size_t i) { if (i >= m.spaces.size() || m.spaces.size() < 2) return; GUID id = m.spaces[i].id, next = m.spaces[i ? i - 1 : 1].id; m.calm = tick() + 1.2; askSpaces([=] { { Desktops d; auto *a = d.manager ? d.find(id) : nullptr, *b = a ? d.find(next) : nullptr; if (b) ask(d.manager.get(), REMOVE, a, b); } Sleep(120); }); }
static void newSpace() { m.calm = tick() + 1.2; askSpaces([=] { { Desktops d; Ptr<IUnknown> n; if (d.manager) ask(d.manager.get(), CREATE, (void**)n.put()); else pressKeys({VK_LWIN, VK_CONTROL, 'D'}); } Sleep(60); }); }
static void sendTo(HWND h, size_t i) { GUID id = m.spaces[i].id; askSpaces([=] { { Desktops d; auto* s = d.manager ? d.find(id) : nullptr; Ptr<IUnknown> views, view; if (s && SUCCEEDED(d.shell->QueryService(IVIEWS, IVIEWS, views.put_void())) && views && SUCCEEDED(ask(views.get(), VIEW_OF, h, (void**)view.put())) && view) ask(d.manager.get(), MOVE_VIEW, view.get(), s); } Sleep(120); }); }

static void grab(); static void layer();
static LRESULT CALLBACK proc(HWND h, UINT msg, WPARAM w, LPARAM l) {
    On on(m.scr); float x = GET_X_LPARAM(l) / u, y = GET_Y_LPARAM(l) / u; switch (msg) {
    case WM_SETCURSOR: SetCursor(LoadCursorW(nullptr, (LPCWSTR)IDC_ARROW)); return TRUE;
    case WM_ERASEBKGND: return 1;
    case WM_MOUSEMOVE: {
        POINT p{GET_X_LPARAM(l), GET_Y_LPARAM(l)}; if (m.closing || (p.x == m.at.x && p.y == m.at.y)) return 0; bool first = m.at.x == -1; m.at = p; if (first) return 0;
        if (m.held.what == WINDOW && !m.drag && std::hypot(x - m.gx, y - m.gy) > 7) { m.drag = true; auto t = std::move(m.tiles[m.held.i]); m.tiles.erase(m.tiles.begin() + m.held.i); m.middle->RemoveVisual(t->holder.get()); over(m.lift.get(), t->holder.get()); m.tiles.push_back(std::move(t)); m.held.i = m.tiles.size() - 1; m.hover = {}; }
        if (tick() - m.since > OPEN && y < stripTall() + (m.drag ? 60 : 0) && !m.wide) { m.wide = true; fillMinis(); arrange(.30); } m.dirty = true; if (!m.drag) { Aim n = under(x, y); if (!(n == m.hover)) m.hover = n; } else { m.hover = {}; for (size_t i = 0; i < m.spaces.size(); i++) { R r = spaceAt(i); if (R{r.x - 8, r.y - 20, r.w + 16, r.h + 44}.has(x, y)) m.hover = {SPACE, i}; } } return 0; }
    case WM_LBUTTONDOWN: if (!m.closing) { m.held = under(x, y); m.gx = x; m.gy = y; SetCapture(h); } return 0;
    case WM_LBUTTONUP: {
        ReleaseCapture(); if (m.closing) return 0; Aim a = m.held, b = under(x, y); m.held = {}; m.dirty = true;
        if (m.drag) { m.drag = false; if (a.i < m.tiles.size()) { Tile& t = *m.tiles[a.i]; m.lift->RemoveVisual(t.holder.get()); over(m.middle.get(), t.holder.get()); if (m.hover.what == SPACE && m.hover.i < m.spaces.size() && !m.spaces[m.hover.i].here) { size_t i = m.hover.i; HWND w1 = t.h; drop(t); m.tiles.erase(m.tiles.begin() + a.i); arrange(.26); sendTo(w1, i); } else { begin(); t.from = t.now; t.since = tick(); t.dur = .24; } } m.hover = {}; return 0; }
        if (!(a == b)) return 0; if (a.what == WINDOW) leave(m.tiles[a.i]->h); else if (a.what == SPACE) onSpace(a.i); else if (a.what == SHUT) shutSpace(a.i); else if (a.what == PLUS) newSpace(); else if (y > stripTall()) leave(nullptr); return 0; }
    case WM_KEYDOWN: if (w == VK_ESCAPE && (ULONG_PTR)GetMessageExtraInfo() != OURS) leave(nullptr); return 0;
    case WM_ACTIVATE: if (LOWORD(w) == WA_INACTIVE && m.wnd == h && !m.closing) { if (tick() - m.since < .25) PostMessageW(h, WM_APP, 0, 0); else if (tick() > m.calm) leave(nullptr, false); } return 0;
    case WM_APP: if (m.wnd == h && !m.closing) grab(); return 0;
    case WM_CLOSE: leave(nullptr); return 0;
    }
    return DefWindowProcW(h, msg, w, l);
}
static void grab() {                                // the keys of the PC go to us: Windows only hands them to who was last pressed for
    pressKeys({MASK}); SetForegroundWindow(m.wnd); HWND f = GetForegroundWindow(); if (f == m.wnd || !f || IsHungAppWindow(f)) { layer(); return; }        // coming forward put it over the dock
    DWORD a = GetCurrentThreadId(), b = GetWindowThreadProcessId(f, nullptr); if (a != b && AttachThreadInput(a, b, TRUE)) { BringWindowToTop(m.wnd); SetForegroundWindow(m.wnd); AttachThreadInput(a, b, FALSE); } layer();
}
static HWND menuBar() {                             // the one on this screen
    for (auto c : {L"MuelleMenuBar", L"MuelleMenuBarMirror"}) for (HWND h = nullptr; (h = FindWindowExW(nullptr, h, c, nullptr));) if (RECT s = screenOf(h); IsWindowVisible(h) && EqualRect(&s, &m.scr)) return h; return nullptr;
}
static void layer() {                               // over the menu bar, under the dock
    HWND low = nullptr, bar = menuBar(); for (auto c : {L"MuelleVisualWindow", L"MuelleWindow", L"MuelleDockMirror"}) for (HWND h = nullptr; (h = FindWindowExW(nullptr, h, c, nullptr));) if (GetWindowLongW(h, GWL_EXSTYLE) & WS_EX_TOPMOST) { if (!low) low = h; else for (HWND n = low; n; n = GetWindow(n, GW_HWNDNEXT)) if (n == h) { low = h; break; } }
    SetWindowPos(m.wnd, low ? low : HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE); for (HWND n = m.wnd; bar && n; n = GetWindow(n, GW_HWNDPREV)) if (n == bar) { SetWindowPos(bar, m.wnd, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_ASYNCWINDOWPOS); break; }
}
void missionToggle(bool instead) {
    if (m.wnd) { if (!m.closing) leave(nullptr); return; }        // instead: of Task View, which is still there
    static bool known = false; if (!known) { WNDCLASSW k{}; k.lpfnWndProc = proc; k.hInstance = GetModuleHandleW(nullptr); k.lpszClassName = L"MacUIMission"; RegisterClassW(&k); known = true; }
    On on(mouseScreen()); m.scr = scr; { std::lock_guard g(shownLock); shownRect = scr; } m.front = GetForegroundWindow(); int W = scr.right - scr.left, H = scr.bottom - scr.top; auto here = windowsHere(); { wchar_t c[60]{}; if (m.front) GetClassNameW(m.front, c, 60); if ((!m.front || !wcscmp(c, L"XamlExplorerHostIslandWindow") || !wcscmp(c, L"ForegroundStaging")) && !here.empty()) m.front = here.back().h; } m.wnd = CreateWindowExW(WS_EX_NOREDIRECTIONBITMAP | WS_EX_TOOLWINDOW | WS_EX_TOPMOST, L"MacUIMission", L"", WS_POPUP, scr.left, scr.top, W, H, nullptr, nullptr, GetModuleHandleW(nullptr), nullptr); if (!m.wnd) return;
    m.at = {-1, -1}; check_hresult(DCompositionCreateDevice3(g.d3.as<IDXGIDevice>().get(), __uuidof(IDCompositionDesktopDevice), m.dev.put_void())); check_hresult(m.dev->CreateTargetForHwnd(m.wnd, TRUE, m.target.put())); m.root = visual(); m.under = visual(); m.middle = visual(); m.strip = visual(); m.lift = visual(); check_hresult(m.target->SetRoot(m.root.get()));
    HWND desktop = FindWindowW(L"Progman", nullptr); m.wall = live(desktop); if (!m.wall) { close(); return; } atHome(*m.wall, desktop); over(m.root.get(), m.wall->visual.get()); over(m.root.get(), m.under.get());
    m.dim.make(m.dev.get(), 8, 8); m.dim.draw([] { g.dc->Clear(D2D1::ColorF(0, 0, 0, 1)); }); m.dim.visual->SetTransform(put(0, 0, W / 8.f, H / 8.f)); m.dimFade = fading(m.dim.visual.get(), 0); over(m.root.get(), m.dim.visual.get()); over(m.root.get(), m.middle.get());
    // the band has the colour of the menu bar, which it takes the place of
    m.band.make(m.dev.get(), W, (UINT)(TALL * u) + 1); m.band.draw([&] { D2D1_RECT_F r{0, 0, (float)W, TALL * u + 1}; if (g.frost) g.dc->DrawBitmap(g.frost.get(), D2D1::RectF(0, 0, (float)W, (float)H), 1.f, D2D1_INTERPOLATION_MODE_LINEAR); else g.dc->FillRectangle(r, g.ink(rgb(pale() ? 0x9c9698 : 0x3c3d44))); }); check_hresult(m.dev->CreateRectangleClip(m.bandClip.put())); check_hresult(m.band.visual->SetClip(m.bandClip.get())); over(m.root.get(), m.band.visual.get()); over(m.root.get(), m.strip.get()); over(m.root.get(), m.lift.get()); m.ink.make(m.dev.get(), W, H); m.inkFade = fading(m.ink.visual.get(), 0); over(m.root.get(), m.ink.visual.get());
    auto ghost = [&](HWND h, IDCompositionVisual2* in) { RECT r; if (!h || !IsWindowVisible(h) || hidden(h) || !GetWindowRect(h, &r)) return; if (RECT s = screenOf(h); !EqualRect(&s, &scr)) return; Ghost o; o.live = live(h); if (!o.live) return; o.box = visual(); o.box->SetOffsetX((float)(r.left - scr.left)); o.box->SetOffsetY((float)(r.top - scr.top)); o.fade = fading(o.box.get(), 1); over(o.box.get(), o.live->visual.get()); over(in, o.box.get()); m.ghosts.push_back(std::move(o)); };
    std::vector<HWND> lying; EnumWindows([](HWND h, LPARAM p) -> BOOL { wchar_t c[40]{}; GetClassNameW(h, c, 40); if (!wcscmp(c, L"RainmeterMeterWindow") || !wcscmp(c, L"MacUIWidget") || !wcscmp(c, L"MacUIPills") || !wcscmp(c, L"MacUITwin")) ((std::vector<HWND>*)p)->push_back(h); return TRUE; }, (LPARAM)&lying); for (size_t i = lying.size(); i--;) ghost(lying[i], m.under.get()); ghost(menuBar(), m.root.get());
    for (auto& s : here) addTile(s); m.spaces.push_back({}); m.spaces[0].name = L"Desktop 1"; m.spaces[0].windows = here; m.since = tick() + 1; arrange(OPEN); missionFrame(tick()); check_hresult(m.dev->Commit()); layer(); ShowWindow(m.wnd, SW_SHOWNA); grab(); DwmFlush(); m.real = clockNow(); m.since = m.clock; for (auto& t : m.tiles) t->since = m.since; if (instead) m.calm = m.since + 1.2; showing = true; askSpaces();
}

// ---- drawing ----
static float widthOf(const Str& s, float size) { Ptr<IDWriteTextFormat> f; Ptr<IDWriteTextLayout> l; DWRITE_TEXT_METRICS t{}; if (FAILED(g.dw->CreateTextFormat(L"Segoe UI", nullptr, DWRITE_FONT_WEIGHT_SEMI_BOLD, DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL, size, L"vi", f.put())) || FAILED(g.dw->CreateTextLayout(s.c_str(), (UINT32)s.size(), f.get(), 4000, 50, l.put())) || FAILED(l->GetMetrics(&t))) return 100; return t.width; }
static void drawInk() {                             // everything that is drawn: the names, the outline, the buttons
    m.ink.draw([&] {
        At a(D2D1::Matrix3x2F::Scale(u, u)); float few = 1 - m.open, many = m.open;
        if (few > .01f) { std::vector<float> w; float all = -34; for (auto& s : m.spaces) { w.push_back(widthOf(s.name, 13)); all += w.back() + 34; } float x = (SW - all) / 2, y = LOW; for (size_t i = 0; i < m.spaces.size(); i++) { auto& s = m.spaces[i]; if (s.here && m.spaces.size() > 1) g.rect({x - 13, y / 2 - 12, w[i] + 26, 24}, 12, pen(.16f * few)); g.text(s.name, {x - 20, 0, w[i] + 40, y}, 13, 600, pen((s.here ? 1.f : .7f) * few), "c"); x += w[i] + 34; } }
        if (many > .01f) {
            for (size_t i = 0; i < m.spaces.size(); i++) {
                auto& s = m.spaces[i]; R r = spaceAt(i); bool h = (m.hover.what == SPACE || m.hover.what == SHUT) && m.hover.i == i; if (s.here) g.dc->DrawRoundedRectangle({{r.x - 3, r.y - 3, r.x + r.w + 3, r.y + r.h + 3}, 10, 10}, g.ink(white(.95f * many)), 2.4f); else if (h) g.dc->DrawRoundedRectangle({{r.x - 3, r.y - 3, r.x + r.w + 3, r.y + r.h + 3}, 10, 10}, g.ink(m.drag ? rgb(0x2f7cf6, many) : white(.5f * many)), 2.4f);
                g.text(s.name, {r.x - 12, r.y + r.h + 7, r.w + 24, 20}, 12.5f, s.here ? 700 : 500, pen(many), "c"); if (h && m.spaces.size() > 1 && !m.drag) { g.dot(r.x, r.y, 11, rgb(0x3a3840, many)); g.dc->DrawEllipse({{r.x, r.y}, 11, 11}, g.ink(white(.55f * many)), 1); g.line(r.x - 3.6f, r.y - 3.6f, r.x + 3.6f, r.y + 3.6f, 1.8f, white(many)); g.line(r.x + 3.6f, r.y - 3.6f, r.x - 3.6f, r.y + 3.6f, 1.8f, white(many)); }
            }
            R p = plusAt(); bool h = m.hover.what == PLUS; g.rect(p, 10, pen((h ? .24f : .12f) * many)); float x = p.x + p.w / 2, y = p.y + p.h / 2; g.line(x - 9, y, x + 9, y, 2.2f, pen(many)); g.line(x, y - 9, x, y + 9, 2.2f, pen(many));
        }
        if (m.hover.what == WINDOW && m.hover.i < m.tiles.size() && !m.closing) {
            auto& t = *m.tiles[m.hover.i]; R r{t.now.x / u, t.now.y / u, t.now.w / u, t.now.h / u}; g.dc->DrawRoundedRectangle({{r.x - 2.5f, r.y - 2.5f, r.x + r.w + 2.5f, r.y + r.h + 2.5f}, 11, 11}, g.ink(rgb(0x2f7cf6)), 4);
            float w = std::min(widthOf(t.name, 13.5f), 430.f), side = t.icon ? 30 : 0, all = w + side + 30, x = std::clamp(r.x + r.w / 2 - all / 2, 8.f, SW - 8 - all), y = r.y + r.h + 9; g.rect({x, y, all, 32}, 16, rgb(0x1d1b22, .80f)); g.dc->DrawRoundedRectangle({{x + .5f, y + .5f, x + all - .5f, y + 31.5f}, 15.5f, 15.5f}, g.ink(white(.16f)), 1); if (t.icon) g.dc->DrawBitmap(t.icon.get(), D2D1::RectF(x + 12, y + 5, x + 34, y + 27), 1.f, D2D1_INTERPOLATION_MODE_HIGH_QUALITY_CUBIC); g.text(t.name, {x + 15 + side, y, w + 2, 31}, 13.5f, 600, white(.96f));
        }
    });
}
bool missionFrame(double) {
    if (!m.wnd) return false; On on(m.scr); if (m.moving) { double r = clockNow(); m.clock += std::min(r - m.real, .014); m.real = r; } double now = tick(); bool busy = false; float in = m.closing ? 1 - ease((now - m.closing) / SHUT_TIME) : ease((now - m.since) / OPEN); if (now < m.since) in = 0; if (m.closing && now - m.closing >= SHUT_TIME) { close(); return false; } if (m.closing || now - m.since < OPEN) busy = true;
    if (!m.closing && now - m.since < .8 && now - m.nudged > .08 && GetForegroundWindow() != m.wnd && now > m.since) { m.nudged = now; grab(); }
    float want = m.wide && !m.closing ? 1.f : 0.f; if (m.open != want) { m.open += (want - m.open) * .2f; if (std::abs(want - m.open) < .003f) m.open = want; busy = m.dirty = true; }
    for (size_t i = 0; i < m.tiles.size(); i++) {
        auto& t = *m.tiles[i]; if (t.gone) continue; if (m.drag && m.held.i == i) { float px = m.at.x, py = m.at.y, near1 = std::clamp((stripTall() + 210 - py / u) / 210, 0.f, 1.f), k = lerp(1, std::min(1.f, tileW() * u * .75f / t.to.w), near1), fx = (m.gx * u - t.to.x) / t.to.w, fy = (m.gy * u - t.to.y) / t.to.h; R goal{px - t.to.w * k * fx, py - t.to.h * k * fy, t.to.w * k, t.to.h * k}; t.now = mix(t.now, goal, .45f); if (std::abs(t.now.x - goal.x) + std::abs(t.now.w - goal.w) + std::abs(t.now.y - goal.y) > 1) busy = true; }
        else if (now - t.since < t.dur + .03 && now >= t.since) { t.now = mix(t.from, t.to, ease((now - t.since) / t.dur)); busy = true; if (m.hover.what == WINDOW && m.hover.i == i) m.dirty = true; } else if (now >= t.since) t.now = t.to;
        if (t.alpha < 1) { t.alpha = std::min(1.f, t.alpha + .07f); busy = true; } place(t, in);
    }
    if (!m.dirty && !busy && !m.sliding) { if (!m.closing && now - m.asked > .5 && !m.held.what) { layer(); askSpaces(); } m.moving = false; return false; }
    m.dimFade->SetOpacity(.26f * in); m.inkFade->SetOpacity(in); for (auto& o : m.ghosts) o.fade->SetOpacity(1 - in); m.bandClip->SetLeft(0.f); m.bandClip->SetTop(0.f); m.bandClip->SetRight(SW * u); m.bandClip->SetBottom(lerp(BAR, stripTall(), in) * u);
    m.sliding = false; for (auto& o : m.minis) for (size_t i = 0; i < m.spaces.size(); i++) if (m.spaces[i].id == o->id) { R r = spaceAt(i); if (o->x < 0) o->x = r.x + (i ? 60 : 0); float d = r.x - o->x; if (std::abs(d) > .3f) { o->x += d * .22f; busy = m.sliding = true; } else o->x = r.x; o->box->SetTransform(put(o->x * u, r.y * u, r.w / SW)); o->fade->SetOpacity(m.open * in); }
    if (m.dirty) { m.dirty = false; drawInk(); } check_hresult(m.dev->Commit()); m.moving = busy; return busy;
}

// ---- what opens it ----
static HWND desk1() { return FindWindowExW(HWND_MESSAGE, nullptr, L"MacUIDesk", nullptr); }
static Str exeOf(HWND h) { DWORD p = 0; GetWindowThreadProcessId(h, &p); Str r; if (HANDLE q = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, p)) { wchar_t t[1024]; DWORD n = 1024; if (QueryFullProcessImageNameW(q, 0, t, &n)) if (auto b = wcsrchr(t, L'\\')) r = b + 1; CloseHandle(q); } return r; }
static bool away() {                                // the keys are for another PC, through PowerToys' Mouse Without Borders: its own window is then in front
    static HWND last; static bool is; HWND f = GetForegroundWindow(); if (f == last) return is; last = f; wchar_t c[40]{}; GetClassNameW(f, c, 40); return is = !wcsncmp(c, L"WindowsForms10.", 15) && !lstrcmpiW(exeOf(f).c_str(), L"PowerToys.MouseWithoutBordersHelper.exe");
}
// Alt+Tab: the first Tab opens the row of apps, more of them move along it, and letting Alt go picks. Alt+` goes through one app's windows.
static bool rowKeys(const KBDLLHOOKSTRUCT& k, bool down) {        // true: nobody else hears of this key
    static std::vector<DWORD> eaten; DWORD v = k.vkCode; auto held = [](int c) { return GetAsyncKeyState(c) < 0; }; if (k.dwExtraInfo == OURS || (mirrored && !rowHeld)) return false;
    if (!down) { if (v == VK_LMENU || v == VK_RMENU || v == VK_MENU) { if (rowHeld.exchange(false)) if (HWND d = desk1()) PostMessageW(d, ROW, ROW_PICK, 0); return false; } auto i = std::find(eaten.begin(), eaten.end(), v); if (i == eaten.end()) return false; eaten.erase(i); return true; }
    bool on = rowHeld, start = (v == VK_TAB || v == VK_OEM_3) && k.flags & LLKHF_ALTDOWN && !held(VK_CONTROL) && !held(VK_LWIN) && !held(VK_RWIN); if (!on && !start) return false; HWND d = desk1(); if (!d) return false;
    int what = v == VK_TAB ? (held(VK_SHIFT) ? ROW_BACK : ROW_NEXT) : v == VK_OEM_3 ? ROW_WINDOW : v == VK_RIGHT ? ROW_NEXT : v == VK_LEFT ? ROW_BACK : v == VK_UP ? ROW_UP : v == VK_DOWN ? ROW_DOWN : v == VK_ESCAPE ? ROW_LEAVE : 0; if (!what) return false;
    if (std::find(eaten.begin(), eaten.end(), v) == eaten.end()) eaten.push_back(v); rowHeld = what != ROW_LEAVE; pressKeys({MASK}); PostMessageW(d, ROW, what, 0); return true;        // the key that does nothing keeps Alt alone from opening the app's menu
}
static LRESULT CALLBACK keys(int code, WPARAM w, LPARAM l) {
    static bool tab = false, esc = false; if (code == HC_ACTION) {
        auto& k = *(KBDLLHOOKSTRUCT*)l; bool down = w == WM_KEYDOWN || w == WM_SYSKEYDOWN; auto held = [](int v) { return GetAsyncKeyState(v) < 0; };
        if (down && !rowHeld && (k.vkCode == VK_TAB || k.vkCode == VK_OEM_3) && away()) return CallNextHookEx(nullptr, code, w, l);
        if (rowKeys(k, down)) return 1;
        if (k.vkCode == VK_TAB && k.dwExtraInfo != OURS) { if (!down && tab) { tab = false; return 1; } if (down && tab) return 1; if (down && (held(VK_LWIN) || held(VK_RWIN)) && !held(VK_MENU) && !held(VK_CONTROL) && !held(VK_SHIFT)) if (HWND d = desk1()) { tab = true; pressKeys({MASK}); PostMessageW(d, TOGGLE, 0, 0); return 1; } }
        if (k.vkCode == VK_ESCAPE) { if (!down && esc) { esc = false; return 1; } if (down && esc) return 1; if (down && showing && k.dwExtraInfo != OURS) if (HWND d = desk1()) { esc = true; PostMessageW(d, LEAVE, 0, 0); return 1; } }
    }
    return CallNextHookEx(nullptr, code, w, l);
}
// Task View has come to the front, and shows some 40 ms later: it is made clear and ours opens over it.
static HWND veiled; static ULONGLONG veiledAt;
static void unveil() { if (veiled && IsWindow(veiled)) { SetLayeredWindowAttributes(veiled, 0, 255, LWA_ALPHA); SetWindowLongPtrW(veiled, GWL_EXSTYLE, GetWindowLongPtrW(veiled, GWL_EXSTYLE) & ~(LONG_PTR)WS_EX_LAYERED); } veiled = nullptr; }
static void veil(HWND h) { veiled = h; veiledAt = GetTickCount64(); SetWindowLongPtrW(h, GWL_EXSTYLE, GetWindowLongPtrW(h, GWL_EXSTYLE) | WS_EX_LAYERED); SetLayeredWindowAttributes(h, 0, 0, LWA_ALPHA); }
static bool passing(HWND h) { wchar_t c[60]{}; GetClassNameW(h, c, 60); return !wcscmp(c, L"XamlExplorerHostIslandWindow"); }        // Task View, Alt+Tab and the snap choices
static HWND meant;                                  // ours has been asked to open for this one
// Windows' own Start. The dock takes the Windows key, but not every press gets to it: with a program run as administrator in front, just after
// signing in, or when Windows has dropped its hook. So Start is kept clear, and once it opens it is closed and ours opens in its place.
static std::atomic<HWND> start, before; static ULONGLONG startAt, startTried; static HWINEVENTHOOK startHook;        // before: what was in front of it
static bool startOpen() { DWORD c = 1; HWND h = start; return h && SUCCEEDED(DwmGetWindowAttribute(h, DWMWA_CLOAKED, &c, sizeof c)) && !c && IsWindowVisible(h); }
static bool shellOwn(HWND h) { wchar_t c[40]{}; GetClassNameW(h, c, 40); if (wcscmp(c, L"Windows.UI.Core.CoreWindow")) return false; Str e = exeOf(h); return !lstrcmpiW(e.c_str(), L"StartMenuExperienceHost.exe") || !lstrcmpiW(e.c_str(), L"SearchHost.exe"); }        // Start itself, and its search field, which gets the keys
static void clearStart(HWND h) { LONG_PTR x = GetWindowLongPtrW(h, GWL_EXSTYLE); if (!(x & WS_EX_LAYERED)) SetWindowLongPtrW(h, GWL_EXSTYLE, x | WS_EX_LAYERED); SetLayeredWindowAttributes(h, 0, 0, LWA_ALPHA); }
static void askStart() { if (HWND t = FindWindowW(L"Shell_TrayWnd", nullptr)) PostMessageW(t, WM_SYSCOMMAND, SC_TASKLIST, 0); }        // opens it, or closes it when open
static void CALLBACK startEvent(HWINEVENTHOOK, DWORD, HWND h, LONG o, LONG, DWORD, DWORD) {
    if (o || h != start || startAt) return; HWND d = desk1(); if (!d) return; clearStart(h); startAt = startTried = GetTickCount64(); askStart(); PostMessageW(d, PANEL, 1, 0);
}
static void findStart() {                           // its process now and then starts anew
    if (HWND s = start; s && IsWindow(s)) return; start = nullptr; if (startHook) UnhookWinEvent(startHook); startHook = nullptr; if (!desk1()) return;
    for (HWND h = nullptr; (h = FindWindowExW(nullptr, h, L"Windows.UI.Core.CoreWindow", nullptr));) if (!lstrcmpiW(exeOf(h).c_str(), L"StartMenuExperienceHost.exe")) { DWORD p = 0; GetWindowThreadProcessId(h, &p); start = h; clearStart(h); startHook = SetWinEventHook(EVENT_OBJECT_UNCLOAKED, EVENT_OBJECT_UNCLOAKED, nullptr, startEvent, p, 0, WINEVENT_OUTOFCONTEXT); return; }
}
void startBack() { HWND h = start; if (h && IsWindow(h)) { SetLayeredWindowAttributes(h, 0, 255, LWA_ALPHA); SetWindowLongPtrW(h, GWL_EXSTYLE, GetWindowLongPtrW(h, GWL_EXSTYLE) & ~(LONG_PTR)WS_EX_LAYERED); } }
HWND beforeStart() { return before; }
static HWINEVENTHOOK births; static DWORD explorer;
static void CALLBACK event(HWINEVENTHOOK, DWORD e, HWND h, LONG o, LONG, DWORD, DWORD) {
    if (o || !h || e == EVENT_OBJECT_DESTROY) return; if (e == EVENT_SYSTEM_FOREGROUND) if (HWND d = desk1()) { if (!shellOwn(h)) before = h; PostMessageW(d, ROW, ROW_FRONT, (LPARAM)h); } if (!passing(h) || h == meant) return; HWND d = desk1(); if (!d) return;
    if (mirrored == h) return; if (e == EVENT_OBJECT_CREATE) { if (GetAsyncKeyState(VK_MENU) >= 0) veil(h); return; }      // its name comes later: by then it must not be seen
    wchar_t t[60]{}; GetWindowTextW(h, t, 60); bool ours = false; for (auto n : {L"Task View", L"Chế độ xem tác vụ", L"Dạng xem tác vụ"}) ours |= !lstrcmpiW(t, n);
    if (!ours && mirrorStart(h)) { if (veiled == h) veiled = nullptr; return; }
    if (GetAsyncKeyState(VK_MENU) < 0) { if (veiled == h) unveil(); return; }
    if (!ours) { if (veiled == h && (t[0] || e == EVENT_OBJECT_SHOW)) unveil(); return; } meant = h; PostMessageW(d, TOGGLE, 1, 0); if (veiled != h) veil(h); else veiledAt = GetTickCount64();
}
static void watchExplorer() { DWORD p = 0; GetWindowThreadProcessId(FindWindowW(L"Shell_TrayWnd", nullptr), &p); if (!p || p == explorer) return; if (births) UnhookWinEvent(births); explorer = p; births = SetWinEventHook(EVENT_OBJECT_CREATE, EVENT_OBJECT_SHOW, nullptr, event, p, 0, WINEVENT_OUTOFCONTEXT); }
void missionKeys() {
    std::thread([] {
        SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_HIGHEST); HHOOK on = SetWindowsHookExW(WH_KEYBOARD_LL, keys, GetModuleHandleW(nullptr), 0); SetTimer(nullptr, 0, 30000, nullptr);        // Windows drops it without a word if the PC was once too busy: so it is put in again now and then
        for (MSG q; GetMessageW(&q, nullptr, 0, 0) > 0;) { if (q.message == WM_TIMER && !rowHeld) { if (HHOOK n = SetWindowsHookExW(WH_KEYBOARD_LL, keys, GetModuleHandleW(nullptr), 0)) { if (on) UnhookWindowsHookEx(on); on = n; } } DispatchMessageW(&q); }
    }).detach();
    std::thread([] {                                // apart from the keys, as Explorer may keep it waiting
        SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_HIGHEST); SetWinEventHook(EVENT_SYSTEM_FOREGROUND, EVENT_SYSTEM_FOREGROUND, nullptr, event, 0, 0, WINEVENT_OUTOFCONTEXT | WINEVENT_SKIPOWNPROCESS); bool shown = false; ULONGLONG tried = 0; watchExplorer();
        for (MSG q;;) {
            while (PeekMessageW(&q, nullptr, 0, 0, PM_REMOVE)) DispatchMessageW(&q);
            if (veiled) {                           // it goes when ours takes the keys from it; Escape if it does not
                ULONGLONG n = GetTickCount64(); bool seen = IsWindow(veiled) && IsWindowVisible(veiled); shown |= seen;
                if (seen && GetForegroundWindow() == veiled && n - std::max(tried, veiledAt) > 250) { INPUT i[2]{}; for (auto& x : i) { x.type = INPUT_KEYBOARD; x.ki.wVk = VK_ESCAPE; x.ki.dwExtraInfo = OURS; } i[1].ki.dwFlags = KEYEVENTF_KEYUP; SendInput(2, i, sizeof(INPUT)); tried = n; }
                if ((shown && !seen) || n - veiledAt > (meant == veiled ? 3000 : 700)) { unveil(); meant = nullptr; shown = false; tried = 0; }
            }
            if (!startAt && startOpen()) startEvent(nullptr, 0, start, 0, 0, 0, 0);        // the word of it was missed
            if (startAt) { ULONGLONG n = GetTickCount64(); if (!startOpen()) startAt = 0; else if (n - startTried > 450) { askStart(); startTried = n; } }        // still there: asked once more
            MsgWaitForMultipleObjects(0, nullptr, FALSE, veiled ? 8 : startAt ? 60 : 5000, QS_ALLINPUT); if (!veiled) { meant = nullptr; watchExplorer(); findStart(); }
        }
    }).detach();
}
void missionLeave() { leave(nullptr); }
