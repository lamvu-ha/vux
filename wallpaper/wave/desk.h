// The user's own widgets: shared by desk.cpp (windows, menu, gallery) and kinds.cpp (what each one shows).
#pragma once
#include <algorithm>
#include <atomic>
#define UNICODE
#define NOMINMAX
#include <windows.h>
#include <d2d1_1.h>
#include <d3d11.h>
#include <dcomp.h>
#include <dwmapi.h>
#include <dwrite.h>
#include <dxgi1_3.h>
#include <winrt/base.h>
#include <cmath>
#include <functional>
#include <map>
#include <memory>
#include <string>
#include <vector>
template <class T> using Ptr = winrt::com_ptr<T>;
using winrt::check_hresult; using Str = std::wstring; using Col = D2D1_COLOR_F;
extern Str folder;
struct R { float x, y, w, h; bool has(float a, float b) const { return a >= x && b >= y && a < x + w && b < y + h; } D2D1_RECT_F d() const { return {x, y, x + w, y + h}; } };
inline Col rgb(unsigned c, float a = 1) { return {(c >> 16 & 255) / 255.f, (c >> 8 & 255) / 255.f, (c & 255) / 255.f, a}; }
inline Col white(float a = 1) { return {1, 1, 1, a}; }
bool pale(); inline Col pen(float a = 1) { return pale() ? Col{.07f, .067f, .086f, a < .25f ? a : std::min(1.f, a * 1.12f)} : white(a); }        // what is written on the widgets' glass

struct Pixels { UINT w = 0, h = 0; std::vector<BYTE> p; Str note; };        // premultiplied BGRA
using Pic = Ptr<ID2D1Bitmap1>;

// Everything is drawn by one thread, in the units of Panel.ini (screen height / 950).
struct Ink {
    Ptr<ID3D11Device> d3; Ptr<IDXGIFactory2> dxgi; Ptr<ID2D1Factory1> f2; Ptr<ID2D1Device> dev; Ptr<ID2D1DeviceContext> dc; Ptr<IDCompositionDevice> comp; Ptr<IDWriteFactory> dw;
    Ptr<ID2D1SolidColorBrush> one; std::map<Str, Ptr<IDWriteTextFormat>> fonts; Ptr<ID2D1StrokeStyle> round; Pic frost; std::map<Str, Pic> files;
    void open();
    void flush() { Ptr<ID3D11DeviceContext> c; d3->GetImmediateContext(c.put()); c->Flush(); }      // to the graphics card now, not with the next Present
    ID2D1SolidColorBrush* ink(Col c) { one->SetColor(c); return one.get(); }
    Ptr<ID2D1LinearGradientBrush> fade(Col a, Col b, float x0, float y0, float x1, float y1);
    Ptr<ID2D1PathGeometry> shape(R r, float corner);                          // the skin's rounded corners
    Ptr<ID2D1PathGeometry> poly(std::initializer_list<D2D1_POINT_2F> p, bool closed = true);
    void rect(R r, float corner, Col c) { dc->FillRoundedRectangle({r.d(), corner, corner}, ink(c)); }
    void dot(float x, float y, float r, Col c) { dc->FillEllipse({{x, y}, r, r}, ink(c)); }
    void line(float x0, float y0, float x1, float y1, float wide, Col c) { dc->DrawLine({x0, y0}, {x1, y1}, ink(c), wide, round.get()); }
    void ring(float x, float y, float r, float wide, float from, float to, Col c);        // in turns, from the top
    // how: 'l' 'c' 'r', and 'w' to wrap over several lines from the top; face 'i' for icons
    void text(const Str& s, R r, float size, int weight, Col c, const char* how = "l");
    void icon(wchar_t g, float x, float y, float size, Col c) { text(Str(1, g), {x - size, y - size, size * 2, size * 2}, size, 400, c, "ci"); }
    Pic pic(const Pixels& p); Pic file(const Str& path);                       // a small picture that never changes
    void cover(ID2D1Bitmap1* b, R r, float corner, float alpha = 1);           // fills r, cutting what is too much
};
struct Kind; struct Surface;
struct Widget {
    const Kind* kind = nullptr; int c = 0, k = 0; Str data;                    // place on the grid, and what it was given
    float x = 0, y = 0; std::shared_ptr<Surface> on; HWND wnd = nullptr; bool dirty = true, leaving = false; double born = -9, left = 0; float dx = 0, dy = 0; ULONGLONG next = 0;
    std::vector<Pic> pics; int at = 0; bool loading = false; Str seen, note;    // for the kinds themselves
    std::vector<Str> lines; double until = 0, rest = 1500; bool sample = false;
};
struct Kind {
    const wchar_t *id, *name, *about, *words; float w, h; int every;           // seconds between drawings
    void (*draw)(Ink&, Widget&, R); void (*click)(Widget&, float, float); void (*start)(Widget&); const wchar_t* choose; void (*chosen)(Widget&);
};
extern const std::vector<Kind> kinds; extern const Kind appKind;
double clockNow();                                  // seconds, steady
void job(std::function<void()> f);                  // on a thread of its own
void later(std::function<void()> f);                // back on the drawing thread
void launch(Str what, Str with = L"");              // opens a file, address or app
void changed(Widget* w, bool keep = false);         // draw it again; keep: write the list down too
bool alive(Widget* w);
Pixels picture(const Str& path, UINT w, UINT h);    // reads a picture and scales it to cover w x h
std::vector<Str> askPictures(bool many);
Pixels appIcon(const Str& id, UINT side); Pixels fileIcon(const Str& path, UINT side);

// ---- shared drawing (desk.cpp) ----
extern Ink g; extern float u, SW;                   // pixels in a unit, and the width of the screen in units
extern RECT scr;                                    // the screen these are of: the main one, except while something on another is handled
struct On { RECT s = scr; float a = u, b = SW; On(const RECT& r) { if (r.bottom > r.top && r.right > r.left) { scr = r; u = (r.bottom - r.top) / 950.f; SW = (r.right - r.left) / u; } } On(const On&) = delete; ~On() { scr = s; u = a; SW = b; } };
struct Surface {
    Ptr<IDXGISwapChain1> sc; Ptr<IDCompositionTarget> target; Ptr<IDCompositionVisual> visual; Ptr<ID2D1Bitmap1> page; UINT w, h;
    Surface(HWND wnd, UINT w, UINT h) : w(w), h(h) {
        DXGI_SWAP_CHAIN_DESC1 d{}; d.Width = w; d.Height = h; d.Format = DXGI_FORMAT_B8G8R8A8_UNORM; d.SampleDesc.Count = 1; d.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT; d.BufferCount = 2; d.SwapEffect = DXGI_SWAP_EFFECT_FLIP_SEQUENTIAL; d.AlphaMode = DXGI_ALPHA_MODE_PREMULTIPLIED; d.Scaling = DXGI_SCALING_STRETCH;
        check_hresult(g.dxgi->CreateSwapChainForComposition(g.d3.get(), &d, nullptr, sc.put())); check_hresult(g.comp->CreateTargetForHwnd(wnd, TRUE, target.put())); check_hresult(g.comp->CreateVisual(visual.put())); check_hresult(visual->SetContent(sc.get())); check_hresult(target->SetRoot(visual.get())); check_hresult(g.comp->Commit());
        Ptr<IDXGISurface> s; check_hresult(sc->GetBuffer(0, __uuidof(IDXGISurface), s.put_void())); auto p = D2D1::BitmapProperties1(D2D1_BITMAP_OPTIONS_TARGET | D2D1_BITMAP_OPTIONS_CANNOT_DRAW, D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED)); check_hresult(g.dc->CreateBitmapFromDxgiSurface(s.get(), &p, page.put()));
    }
    void begin() { g.dc->SetTarget(page.get()); g.dc->BeginDraw(); g.dc->SetTransform(D2D1::Matrix3x2F::Identity()); g.dc->Clear(D2D1::ColorF(0, 0, 0, 0)); g.dc->SetTextAntialiasMode(D2D1_TEXT_ANTIALIAS_MODE_GRAYSCALE); }
    void end() { check_hresult(g.dc->EndDraw()); g.dc->SetTarget(nullptr); check_hresult(sc->Present(0, 0)); }
};
// ---- windows of ours made of several visuals (mission.cpp, switch.cpp) ----
struct Sheet {                                      // a page of ours among the visuals
    Ptr<IDXGISwapChain1> sc; Pic page; Ptr<IDCompositionVisual2> visual; UINT w = 0, h = 0;
    void make(IDCompositionDevice2* d, UINT W, UINT H) {
        w = std::max(1u, W); h = std::max(1u, H); DXGI_SWAP_CHAIN_DESC1 s{}; s.Width = w; s.Height = h; s.Format = DXGI_FORMAT_B8G8R8A8_UNORM; s.SampleDesc.Count = 1; s.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT; s.BufferCount = 2; s.SwapEffect = DXGI_SWAP_EFFECT_FLIP_SEQUENTIAL; s.AlphaMode = DXGI_ALPHA_MODE_PREMULTIPLIED; s.Scaling = DXGI_SCALING_STRETCH;
        check_hresult(g.dxgi->CreateSwapChainForComposition(g.d3.get(), &s, nullptr, sc.put())); check_hresult(d->CreateVisual(visual.put())); check_hresult(visual->SetContent(sc.get())); Ptr<IDXGISurface> f; check_hresult(sc->GetBuffer(0, __uuidof(IDXGISurface), f.put_void()));
        auto p = D2D1::BitmapProperties1(D2D1_BITMAP_OPTIONS_TARGET | D2D1_BITMAP_OPTIONS_CANNOT_DRAW, D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED)); check_hresult(g.dc->CreateBitmapFromDxgiSurface(f.get(), &p, page.put()));
    }
    template <class F> void draw(F f) { g.dc->SetTarget(page.get()); g.dc->BeginDraw(); g.dc->SetTransform(D2D1::Matrix3x2F::Identity()); g.dc->Clear(D2D1::ColorF(0, 0, 0, 0)); g.dc->SetTextAntialiasMode(D2D1_TEXT_ANTIALIAS_MODE_GRAYSCALE); f(); check_hresult(g.dc->EndDraw()); g.dc->SetTarget(nullptr); check_hresult(sc->Present(0, 0)); }
};
struct Thumb {                                       // a window's own picture, kept live by Windows
    HTHUMBNAIL id = nullptr; Ptr<IDCompositionVisual2> visual; SIZE size{};
    ~Thumb() { if (id) DwmUnregisterThumbnail(id); }
};
std::unique_ptr<Thumb> thumb(HWND h, HWND on, IDCompositionDesktopDevice* dev);
D2D_MATRIX_3X2_F put(float x, float y, float k, float ky = 0); void rounded(IDCompositionRectangleClip* c, float w, float h, float r);
struct At { D2D1_MATRIX_3X2_F was; At(D2D1::Matrix3x2F m) { g.dc->GetTransform(&was); g.dc->SetTransform(m * *(D2D1::Matrix3x2F*)&was); } ~At() { g.dc->SetTransform(was); } };
D2D1::Matrix3x2F move(float x, float y);
void rim(R b, float r, float a); void shadow(R b, float r, float a); float ease(double t);
void glassOver(R b, float r, Col tint, float a, ID2D1Bitmap1* back);
Pic freeze();                                       // the screen as it is now, blurred
// ---- the cards of the menu bar (bar.cpp) ----
// ---- Mission Control (mission.cpp) ----
void missionKeys(); void missionToggle(bool instead); void missionLeave(); bool missionFrame(double t); bool missionOpen(); void missionLost();
bool app(HWND h, bool any = false); DWORD hidden(HWND h); Str key(HWND h, bool& id); void pressKeys(std::initializer_list<WORD> k);
// ---- the Applications panel (apps.cpp) ----
void panelToggle(bool instead = false); void appUsed(const Str& key); HWND beforeStart(); void startBack(); bool panelFrame(); bool panelOpen(); void panelLost(); void takeKeys(HWND h); Str fold(const Str& s);
bool dockThere(), dockOff(); void dockSwitch();     // Muelle's dock, or Windows' taskbar in its place: bar.cpp
// ---- the panel of the colours (hue.cpp) ----
const float HUE_W = 380, HUE_H = 550; void hueOpen(); void hueDraw(float a); bool hueMouse(UINT m, float x, float y); void hueKey(wchar_t c); int hueHover(); void stillSoon(int ms);       // the last: the wallpaper itself, once the colours are chosen, desk.cpp
// ---- TOEIC every day (hoc.cpp) ----
extern const Kind learnKind; const float LEARN_W = 780, LEARN_H = 640; void learnOpen(int tab); void learnLeave();     // these two: the window, desk.cpp
bool learnStart(int tab); void learnClose(); void learnDraw(); int learnHover(); bool learnMouse(UINT m, float x, float y); bool learnWheel(float x, float y, float d); bool learnKey(WPARAM k); bool learnChar(wchar_t c); bool learnTick(); bool learnHeld();
// ---- things with a mass (rings.cpp, live.cpp, pills.cpp) ----
struct Spring { float x = 0, v = 0; void step(float to, float w, float damp, float dt) { v += ((to - x) * w * w - 2 * damp * w * v) * dt; x += v * dt; } };
inline Col mix(Col a, Col b, float t) { return {a.r + (b.r - a.r) * t, a.g + (b.g - a.g) * t, a.b + (b.b - a.b) * t, a.a + (b.a - a.a) * t}; }
inline Col thin(Col c, float a) { c.a *= a; return c; }
std::string fetchText(const wchar_t* host, const Str& path); Str panelValue(const wchar_t* name);      // kinds.cpp
void rings(); void live(); bool panelSeen(HWND panel, float u);     // panelSeen: whether any of the skin can be seen, live.cpp
// ---- the windows of Alt+Tab (switch.cpp) ----
enum { ROW = WM_APP + 6, PANEL = WM_APP + 7, ROW_NEXT = 1, ROW_BACK, ROW_WINDOW, ROW_PICK, ROW_LEAVE, ROW_FRONT, ROW_UP, ROW_DOWN };
extern std::atomic<HWND> mirrored; bool mirrorStart(HWND h); void rowMirror(const std::vector<Str>& names, int at); void rowMirrorEnd(); void rowBack(HWND from);      // Windows' own switcher, shown as ours: mirror.cpp
extern std::atomic<bool> rowHeld; void rowKey(int what, HWND h); bool rowFrame(); bool rowOpen(); void rowLost();
void card(int kind, int x, int y); bool cardFrame(double t); bool cardOpen(); void cardLost();
