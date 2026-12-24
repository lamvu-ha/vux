// Alt+Tab in the manner of macOS: the open windows as live pictures on a sheet of glass, the last used first, each
// with the icon of its app and its title, as Mission Control labels them.
#include "desk.h"
#include <windowsx.h>
#include <dwmapi.h>
#include <shlobj.h>
#include <shobjidl.h>
#include "now.h"

std::atomic<bool> rowHeld{false};                   // Alt is down and the row is ours
namespace { struct Item { HWND h = nullptr; Str id, title; std::unique_ptr<Thumb> live; Ptr<IDCompositionVisual2> box; R cell{}, pic{}; int line = 0; };       // cell: with its title, pic: the window's picture
struct Row {
    HWND wnd = nullptr; Ptr<IDCompositionDesktopDevice> dev; Ptr<IDCompositionTarget> target; Ptr<IDCompositionVisual2> root; Ptr<IDCompositionEffectGroup> fade; Sheet under, over; Pic back; std::vector<Item> items; size_t pick = 0;
    bool live = false, dirty = false; double since = 0, closing = 0, loose = 0; float w = 0, h = 0; POINT at{-1, -1}; RECT scr{}; bool mirror = false; std::vector<Str> names;        // mirror: Windows' own switcher does the choosing
} r; }
static void wipe() { HWND h = r.wnd; r = {}; if (h) DestroyWindow(h); }
static std::vector<HWND> used;                      // windows by last use
static std::map<Str, Pic> big; static std::map<HWND, std::pair<DWORD, std::pair<Str, bool>>> known;
static const float EDGE = 18, SIDE = 40, WAIT = .09f, PAD = 11, BADGE = 34, FOOT = 40;        // FOOT: the badge's lower half and the title
bool rowOpen() { return r.live || r.wnd; }

static std::pair<Str, bool> whose(HWND h) {         // the app of a window, asked for once
    DWORD p = 0; GetWindowThreadProcessId(h, &p); auto i = known.find(h); if (i != known.end() && i->second.first == p) return i->second.second; if (known.size() > 400) known.clear(); bool id; Str k = key(h, id); if (!id) CharLowerBuffW(k.data(), (DWORD)k.size()); auto v = std::make_pair(k, id); known[h] = {p, v}; return v;
}
static void learn(const Str& k, bool id) {          // its icon, off this thread
    if (k.empty() || big.count(k)) return; big[k] = nullptr; job([=] { auto px = std::make_shared<Pixels>(); try { *px = id ? appIcon(k, 256) : fileIcon(k, 256); } catch (...) {} later([=] { if (px->w) big[k] = g.pic(*px); r.dirty = true; }); });
}
void rowLost() { wipe(); rowHeld = false; big.clear(); }
static void shut() { if (r.wnd && !r.closing) { r.closing = clockNow(); r.live = false; } else if (!r.wnd) r = {}; }

static void add(HWND h, Str title) {
    Item t; t.h = h; t.title = title; if (h) { auto k = whose(h); t.id = k.first; if (!t.id.empty()) learn(k.first, k.second); wchar_t s[300]{}; GetWindowTextW(h, s, 300); if (*s) t.title = s; } r.items.push_back(std::move(t));
}
static void list() {
    std::vector<HWND> all; EnumWindows([](HWND h, LPARAM p) -> BOOL { if (app(h, true) && !hidden(h)) ((std::vector<HWND>*)p)->push_back(h); return TRUE; }, (LPARAM)&all);
    std::erase_if(used, [](HWND h) { return !IsWindow(h); }); HWND f = GetForegroundWindow(); if (f) { std::erase(used, f); used.insert(used.begin(), f); }
    std::stable_sort(all.begin(), all.end(), [](HWND a, HWND b) { auto at = [](HWND h) { return std::find(used.begin(), used.end(), h) - used.begin(); }; return at(a) < at(b); });
    for (HWND h : all) add(h, L"");
}
static LRESULT CALLBACK proc(HWND h, UINT m, WPARAM w, LPARAM l) {
    On on(r.scr);
    float x = GET_X_LPARAM(l) / u - SIDE, y = GET_Y_LPARAM(l) / u - SIDE; auto over = [&] { for (size_t i = 0; i < r.items.size(); i++) if (r.items[i].cell.has(x, y)) return (int)i; return -1; };
    switch (m) {
    case WM_MOUSEACTIVATE: return MA_NOACTIVATE;
    case WM_SETCURSOR: SetCursor(LoadCursorW(nullptr, (LPCWSTR)IDC_ARROW)); return TRUE;
    case WM_MOUSEMOVE: { POINT p; GetCursorPos(&p); if (r.at.x == -1) r.at = p; if (p.x == r.at.x && p.y == r.at.y) return 0; r.at = p; int i = over(); if (i >= 0 && r.live && !r.mirror && (size_t)i != r.pick) { r.pick = i; r.dirty = true; } return 0; }        // a pointer that only lay there chooses nothing
    case WM_LBUTTONUP: { int i = over(); if (i >= 0 && r.live) { r.pick = i; rowHeld = false; rowKey(ROW_PICK, nullptr); } return 0; }
    }
    return DefWindowProcW(h, m, w, l);
}
void takeKeys(HWND h) {                              // the keys of the PC go to h: Windows only hands them to who was last pressed for
    pressKeys({0xE8}); SetForegroundWindow(h); HWND f = GetForegroundWindow(); if (f == h || !f || IsHungAppWindow(f)) return;
    DWORD a = GetCurrentThreadId(), b = GetWindowThreadProcessId(f, nullptr); if (a != b && AttachThreadInput(a, b, TRUE)) { SetForegroundWindow(h); AttachThreadInput(a, b, FALSE); }
}
static void bring(HWND h) {
    if (!h || !IsWindow(h)) return; bool low = IsIconic(h); if (HWND p = GetLastActivePopup(h); p && p != h && IsWindowVisible(p) && !low) h = p; if (low) ShowWindowAsync(h, SW_RESTORE);
    AllowSetForegroundWindow(ASFW_ANY); takeKeys(h);
}
void rowKey(int what, HWND h) {
    if (what == ROW_FRONT) { if (!app(h, true)) return; std::erase(used, h); used.insert(used.begin(), h); if (used.size() > 100) used.pop_back(); if (!hidden(h)) { auto k = whose(h); learn(k.first, k.second); appUsed(k.first); } return; }
    if (r.mirror && r.live && what != ROW_PICK) return; if (what == ROW_LEAVE) { shut(); return; }
    if (what == ROW_PICK) { if (!r.live) return; HWND to = r.pick < r.items.size() ? r.items[r.pick].h : nullptr; shut(); if (to != GetForegroundWindow()) bring(to); return; }
    auto same = [] { size_t n = r.items.size(); for (size_t k = 1; k < n; k++) if (size_t i = (r.pick + k) % n; r.items[i].id == r.items[r.pick].id) return i; return r.pick; };       // the next window of this app
    if (!r.live) {
        if (missionOpen()) missionLeave(); wipe(); list(); if (r.items.empty()) return; r.live = r.dirty = true; r.scr = mouseScreen(); r.since = clockNow(); HWND f = GetForegroundWindow(); size_t n = r.items.size(); bool in = r.items[0].h == f || GetAncestor(f, GA_ROOTOWNER) == r.items[0].h;
        r.pick = what == ROW_BACK ? n - 1 : what == ROW_WINDOW && in ? same() : what == ROW_NEXT && in && n > 1 ? 1 : 0; return;
    }
    size_t n = r.items.size(); r.dirty = true; if (what == ROW_NEXT) r.pick = (r.pick + 1) % n; if (what == ROW_BACK) r.pick = (r.pick + n - 1) % n; if (what == ROW_WINDOW) r.pick = same();
    if (what == ROW_UP || what == ROW_DOWN) { auto& c = r.items[r.pick]; int line = c.line + (what == ROW_UP ? -1 : 1); float x = c.cell.x + c.cell.w / 2, best = 1e9f; size_t to = r.pick; for (size_t i = 0; i < n; i++) if (auto& t = r.items[i]; t.line == line && r.wnd) if (float d = std::abs(t.cell.x + t.cell.w / 2 - x); d < best) { best = d; to = i; } r.pick = to; }
}
// What Windows' switcher lists, in its order.
void rowMirror(const std::vector<Str>& names, int at) {
    if (!r.mirror || !r.live || names != r.names) {
        if (missionOpen()) missionLeave(); wipe(); rowHeld = false; r.mirror = true; r.names = names;
        std::vector<HWND> all; EnumWindows([](HWND h, LPARAM p) -> BOOL { if (app(h, true) && !hidden(h)) ((std::vector<HWND>*)p)->push_back(h); return TRUE; }, (LPARAM)&all);
        for (auto& n : names) { HWND h = nullptr; for (bool close : {false, true}) if (!h) for (auto& w : all) if (w) { wchar_t s[600]{}; GetWindowTextW(w, s, 600); Str t = s; if (t.empty() || (close ? n.find(t) == Str::npos : n != t)) continue; h = w; w = nullptr; break; } add(h, n); }
        if (r.items.empty()) { r = {}; return; } r.live = true; r.scr = mirrored ? screenOf(mirrored) : mouseScreen(); r.since = clockNow();
    }
    if (at >= 0 && (size_t)at < r.items.size()) r.pick = at; r.dirty = true;
}
void rowMirrorEnd() { if (r.mirror) shut(); }
void rowBack(HWND from) { if (GetForegroundWindow() == from) for (HWND h : used) if (IsWindow(h) && !IsIconic(h) && app(h, true) && !hidden(h)) { takeKeys(h); return; } }
// Rows of pictures of one height: as high as they can be with everything on the screen, and the rows about equally long.
static void arrange(const std::vector<float>& shape) {
    size_t n = r.items.size(); float most = SW * .88f - 2 * EDGE, tall = 950 * .84f - 2 * EDGE, H = 176;
    auto wide = [&](size_t i) { return std::clamp(shape[i], .72f, 1.9f) * H + 2 * PAD; };
    auto lines = [&](float limit, bool keep) { int l = 0; float x = 0; for (size_t i = 0; i < n; i++) { float w = wide(i); if (x > 0 && x + w > limit) { l++; x = 0; } if (keep) { r.items[i].line = l; r.items[i].cell = {x, 0, w, 0}; } x += w; } return l + 1; };
    while (H > 60 && lines(most, false) * (H + 2 * PAD + FOOT - 4) > tall) H -= 3;
    int rows = lines(most, false); float limit = most; for (float l = most; l > most * .3f; l -= 8) { float widest = 0; for (size_t i = 0; i < n; i++) widest = std::max(widest, wide(i)); if (l < widest || lines(l, false) > rows) break; limit = l; }
    lines(limit, true); std::vector<float> len(rows); for (auto& t : r.items) len[t.line] = std::max(len[t.line], t.cell.x + t.cell.w); float w = *std::max_element(len.begin(), len.end()), row = H + 2 * PAD + FOOT - 4;
    for (size_t i = 0; i < n; i++) { auto& t = r.items[i]; t.cell = {EDGE + t.cell.x + (w - len[t.line]) / 2, EDGE + t.line * row, t.cell.w, row}; R p{t.cell.x + PAD, t.cell.y + PAD, t.cell.w - 2 * PAD, H}; float a = shape[i], k = p.w / p.h; if (a > k) { float h = p.w / a; p.y += p.h - h; p.h = h; } else { float q = p.h * a; p.x += (p.w - q) / 2; p.w = q; } t.pic = p; }        // very wide or narrow windows whole, standing on the same line
    r.w = w + 2 * EDGE; r.h = rows * row + 2 * EDGE;
}
static Ptr<IDCompositionVisual2> visual() { Ptr<IDCompositionVisual2> v; check_hresult(r.dev->CreateVisual(v.put())); return v; }
static void draw() {                                // under the pictures: the glass, what is chosen, the titles
    r.under.draw([] {
        At s(D2D1::Matrix3x2F::Scale(u, u)); At o(move(SIDE, SIDE)); RECT q; GetWindowRect(r.wnd, &q); float sx = (q.left - scr.left) / u + SIDE, sy = (q.top - scr.top) / u + SIDE; R b{0, 0, r.w, r.h};
        shadow(b, 30, 1); { At still(move(-sx, -sy)); glassOver({sx, sy, b.w, b.h}, 30, pale() ? rgb(0xffffff, .82f) : rgb(0x211d27, .62f), 1, r.back.get()); }
        for (size_t i = 0; i < r.items.size(); i++) {
            auto& t = r.items[i]; bool on = i == r.pick; R p = t.pic, c = t.cell; if (on) g.rect({c.x + 1, c.y + 1, c.w - 2, c.h - 2}, 17, pen(pale() ? .13f : .17f));
            for (int d = 7; d > 0; d--) g.rect({p.x - d * .9f, p.y - d * .9f + 3, p.w + d * 1.8f, p.h + d * 1.8f}, 9 + d * .9f, rgb(0, .030f)); if (on) g.rect({p.x - 3, p.y - 3, p.w + 6, p.h + 6}, 11.5f, rgb(0x0a7aff)); if (!t.live) g.rect(p, 9, pale() ? rgb(0xeceaf0) : rgb(0x3a3640));
            g.text(t.title, {c.x + 7, c.y + c.h - 24, c.w - 14, 20}, 12.2f, on ? 600 : 500, pen(on ? 1.f : .78f), "c");
        }
    });
    r.over.draw([] {                                // over them: the icons
        At s(D2D1::Matrix3x2F::Scale(u, u)); At o(move(SIDE, SIDE));
        for (auto& t : r.items) { R p = t.pic; float z = t.live ? BADGE : std::min(64.f, p.h * .6f), x = p.x + p.w / 2, y = t.live ? p.y + p.h - 1 : p.y + p.h / 2; R k{x - z / 2, y - z / 2, z, z};
            if (t.live) for (int d = 5; d > 0; d--) g.rect({k.x + 3 - d, k.y + 4 - d, z - 6 + 2.f * d, z - 6 + 2.f * d}, 7.f + d, rgb(0, .035f));
            if (Pic e = big[t.id]) g.dc->DrawBitmap(e.get(), k.d(), 1.f, D2D1_INTERPOLATION_MODE_HIGH_QUALITY_CUBIC); else { g.rect(k, z * .24f, pale() ? rgb(0xffffff) : rgb(0x4a4550)); g.text(t.title.substr(0, 1), k, z * .5f, 600, pen(.7f), "c"); } }
    });
}
static bool show() {
    static bool made = false; if (!made) { WNDCLASSW k{}; k.lpfnWndProc = proc; k.hInstance = GetModuleHandleW(nullptr); k.lpszClassName = L"MacUISwitch"; RegisterClassW(&k); made = true; }
    r.back = freeze(); int sw = scr.right - scr.left, sh = scr.bottom - scr.top; r.wnd = CreateWindowExW(WS_EX_NOREDIRECTIONBITMAP | WS_EX_TOOLWINDOW | WS_EX_TOPMOST | WS_EX_NOACTIVATE, L"MacUISwitch", L"", WS_POPUP, scr.left, scr.top, 10, 10, nullptr, nullptr, GetModuleHandleW(nullptr), nullptr); if (!r.wnd) return false;
    check_hresult(DCompositionCreateDevice3(g.d3.as<IDXGIDevice>().get(), __uuidof(IDCompositionDesktopDevice), r.dev.put_void())); check_hresult(r.dev->CreateTargetForHwnd(r.wnd, TRUE, r.target.put())); r.root = visual(); check_hresult(r.target->SetRoot(r.root.get())); check_hresult(r.dev->CreateEffectGroup(r.fade.put())); check_hresult(r.fade->SetOpacity(1.f)); check_hresult(r.root->SetEffect(r.fade.get()));
    std::vector<float> shape; for (auto& t : r.items) {
        if (t.h) t.live = thumb(t.h, r.wnd, r.dev.get()); if (t.live && IsIconic(t.h) && t.live->size.cy < 60) t.live = nullptr; float a = 1.6f;
        if (t.live) a = (float)t.live->size.cx / t.live->size.cy; else if (WINDOWPLACEMENT p{sizeof p}; t.h && GetWindowPlacement(t.h, &p) && p.rcNormalPosition.bottom > p.rcNormalPosition.top) a = (float)(p.rcNormalPosition.right - p.rcNormalPosition.left) / (p.rcNormalPosition.bottom - p.rcNormalPosition.top);
        shape.push_back(std::clamp(a, .3f, 4.f)); }
    arrange(shape); int W = (int)((r.w + 2 * SIDE) * u), H = (int)((r.h + 2 * SIDE) * u); SetWindowPos(r.wnd, HWND_TOPMOST, scr.left + (sw - W) / 2, scr.top + (sh - H) / 2, W, H, SWP_NOACTIVATE);
    r.under.make(r.dev.get(), W, H); r.over.make(r.dev.get(), W, H); check_hresult(r.root->AddVisual(r.under.visual.get(), FALSE, nullptr));
    for (auto& t : r.items) if (t.live) { auto& z = t.live->size; R p = t.pic; t.box = visual(); check_hresult(t.box->AddVisual(t.live->visual.get(), FALSE, nullptr)); Ptr<IDCompositionRectangleClip> c; check_hresult(r.dev->CreateRectangleClip(c.put())); rounded(c.get(), (float)z.cx, (float)z.cy, 9 * u / (p.w * u / z.cx)); check_hresult(t.box->SetClip(c.get())); check_hresult(t.box->SetTransform(put((p.x + SIDE) * u, (p.y + SIDE) * u, p.w * u / z.cx, p.h * u / z.cy))); check_hresult(r.root->AddVisual(t.box.get(), FALSE, nullptr)); }
    check_hresult(r.root->AddVisual(r.over.visual.get(), FALSE, nullptr)); return true;
}
bool rowFrame() {
    static bool first = true; if (first) { first = false; std::vector<HWND> all; EnumWindows([](HWND h, LPARAM p) -> BOOL { if (app(h, true) && !hidden(h)) ((std::vector<HWND>*)p)->push_back(h); return TRUE; }, (LPARAM)&all); for (HWND h : all) { auto k = whose(h); learn(k.first, k.second); used.push_back(h); } }
    if (!r.live && !r.wnd) return false; On on(r.scr); double t = clockNow(); if (r.closing) { float a = 1 - (float)((t - r.closing) / .13); if (a <= 0) { wipe(); return false; } check_hresult(r.fade->SetOpacity(a)); check_hresult(r.dev->Commit()); return true; }
    if (!r.mirror && GetAsyncKeyState(VK_MENU) >= 0) { if (!r.loose) r.loose = t; else if (t - r.loose > .25) { rowHeld = false; shut(); return true; } } else r.loose = 0;        // Alt was let go where we could not hear it: the lock screen
    if (!r.wnd) { if (!r.mirror && t - r.since < WAIT) return true; if (!show()) { wipe(); return false; } draw(); check_hresult(r.dev->Commit()); ShowWindow(r.wnd, SW_SHOWNOACTIVATE); r.dirty = false; return false; }
    if (r.dirty) { r.dirty = false; draw(); } return false;
}
