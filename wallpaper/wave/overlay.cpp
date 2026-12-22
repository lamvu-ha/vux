// The moving parts of the music card: song and artist gliding past when they are too long, and
// the little sound wave, which follows what is being played. A small click-through window that
// belongs to the Panel skin and lies on it; Rainmeter itself redraws only once a second.
#define UNICODE
#define NOMINMAX
#include <windows.h>
#include <audiopolicy.h>
#include <d2d1_1.h>
#include <d3d11.h>
#include <dcomp.h>
#include <dwrite.h>
#include <dxgi1_3.h>
#include <endpointvolume.h>
#include <mmdeviceapi.h>
#include <winrt/base.h>
#include <algorithm>
#include <atomic>
#include <cmath>
#include <map>
#include <mutex>
#include <string>
#include <vector>
#include "now.h"
// Missing from the compiler's own headers.
MIDL_INTERFACE("C02216F6-8C67-4B5B-9D00-D008E73E0064") IAudioMeterInformation : public IUnknown {
    virtual HRESULT STDMETHODCALLTYPE GetPeakValue(float*) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetMeteringChannelCount(UINT*) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetChannelsPeakValues(UINT32, float*) = 0;
    virtual HRESULT STDMETHODCALLTYPE QueryHardwareSupport(DWORD*) = 0;
};
__CRT_UUID_DECL(IAudioMeterInformation, 0xC02216F6, 0x8C67, 0x4B5B, 0x9D, 0x00, 0xD0, 0x08, 0xE7, 0x3E, 0x00, 0x64)
template <class T> using Ptr = winrt::com_ptr<T>;
using winrt::check_hresult;
extern std::atomic<bool> saving;
static const float LEFT = 26, TOP = 590, WIDE = 152, HIGH = 36, TEXT = 129;      // in the units of Panel.ini

// How loud the apps are, before the PC's own volume, 0..1.
struct Ear {
    std::vector<Ptr<IAudioMeterInformation>> m; ULONGLONG listed = 0; float most = 0; double quiet = 0;
    void list() {
        m.clear(); listed = GetTickCount64();
        Ptr<IMMDeviceEnumerator> e; Ptr<IMMDevice> d; Ptr<IAudioSessionManager2> a; Ptr<IAudioSessionEnumerator> s; int n = 0;
        if (FAILED(CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL, IID_PPV_ARGS(e.put()))) || FAILED(e->GetDefaultAudioEndpoint(eRender, eMultimedia, d.put())) ||
            FAILED(d->Activate(__uuidof(IAudioSessionManager2), CLSCTX_ALL, nullptr, a.put_void())) || FAILED(a->GetSessionEnumerator(s.put())) || FAILED(s->GetCount(&n))) return;
        for (int i = 0; i < n; i++) {
            Ptr<IAudioSessionControl> c; AudioSessionState st; if (FAILED(s->GetSession(i, c.put())) || FAILED(c->GetState(&st)) || st != AudioSessionStateActive) continue;
            if (auto p = c.try_as<IAudioMeterInformation>()) m.push_back(p);
        }
    }
    float level(double dt, double t) {
        if (GetTickCount64() - listed > 2000) list();
        float v = 0; for (auto& p : m) { float x = 0; if (SUCCEEDED(p->GetPeakValue(&x))) v = std::max(v, x); }
        most = std::max(v, most * (float)std::exp(-dt / 6)); quiet = v > .004f ? 0 : quiet + dt;
        if (quiet > 1.2) return (float)(.5 + .3 * std::sin(t * 5.1) * std::sin(t * 3.3 + 1));      // muted at the source: a calm motion of its own
        return std::pow(std::clamp(v / std::max(most, .02f), 0.f, 1.f), 1.4f);
    }
};

struct Line {
    Ptr<IDWriteTextLayout> text; float width = 0, height = 0; double t = 0;
    bool moving(float room) const { return width > room; }
    bool gliding(float room) const { return moving(room) && t > 2.3; }
};

struct Card {
    HWND wnd; float u; UINT w, h; bool light = pale();
    Ptr<ID3D11Device> d3; Ptr<ID2D1Factory1> f2; Ptr<ID2D1DeviceContext> dc; Ptr<IDXGISwapChain1> sc; Ptr<IDCompositionDevice> comp; Ptr<IDCompositionTarget> target; Ptr<IDCompositionVisual> visual;
    Ptr<IDWriteFactory> dw; Ptr<IDWriteTextFormat> bold, thin; Line title, artist; Ptr<ID2D1SolidColorBrush> white; Ptr<ID2D1Bitmap1> page; std::map<std::pair<int, int>, Ptr<ID2D1LinearGradientBrush>> brush; float bar[6]{};

    Card(HWND wnd, float u, UINT w, UINT h) : wnd(wnd), u(u), w(w), h(h) {
        check_hresult(D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, D3D11_CREATE_DEVICE_BGRA_SUPPORT, nullptr, 0, D3D11_SDK_VERSION, d3.put(), nullptr, nullptr));
        auto dx = d3.as<IDXGIDevice1>(); dx->SetMaximumFrameLatency(1);
        check_hresult(D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED, __uuidof(ID2D1Factory1), nullptr, f2.put_void()));
        Ptr<ID2D1Device> dev; check_hresult(f2->CreateDevice(dx.get(), dev.put())); check_hresult(dev->CreateDeviceContext(D2D1_DEVICE_CONTEXT_OPTIONS_NONE, dc.put()));
        Ptr<IDXGIAdapter> ad; check_hresult(dx->GetAdapter(ad.put())); Ptr<IDXGIFactory2> fac; check_hresult(ad->GetParent(__uuidof(IDXGIFactory2), fac.put_void()));
        DXGI_SWAP_CHAIN_DESC1 d{}; d.Width = w; d.Height = h; d.Format = DXGI_FORMAT_B8G8R8A8_UNORM; d.SampleDesc.Count = 1; d.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT; d.BufferCount = 2;
        d.SwapEffect = DXGI_SWAP_EFFECT_FLIP_SEQUENTIAL; d.AlphaMode = DXGI_ALPHA_MODE_PREMULTIPLIED; d.Scaling = DXGI_SCALING_STRETCH;
        check_hresult(fac->CreateSwapChainForComposition(d3.get(), &d, nullptr, sc.put()));
        check_hresult(DCompositionCreateDevice(dx.get(), __uuidof(IDCompositionDevice), comp.put_void())); check_hresult(comp->CreateTargetForHwnd(wnd, TRUE, target.put())); check_hresult(comp->CreateVisual(visual.put()));
        check_hresult(visual->SetContent(sc.get())); check_hresult(target->SetRoot(visual.get())); check_hresult(comp->Commit());
        check_hresult(DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED, __uuidof(IDWriteFactory), (IUnknown**)dw.put_void()));
        auto fmt = [&](DWRITE_FONT_WEIGHT wt, float size, Ptr<IDWriteTextFormat>& to) { check_hresult(dw->CreateTextFormat(L"Segoe UI", nullptr, wt, DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL, size * u, L"vi", to.put())); to->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP); };
        fmt(DWRITE_FONT_WEIGHT_SEMI_BOLD, 12.8f, bold); fmt(DWRITE_FONT_WEIGHT_NORMAL, 12, thin);
        check_hresult(dc->CreateSolidColorBrush(light ? D2D1::ColorF(.07f, .067f, .086f, .95f) : D2D1::ColorF(1, 1, 1, .95f), white.put()));
    }
    void write(Line& l, const std::wstring& s, IDWriteTextFormat* f) {
        l = {}; if (s.empty()) return; check_hresult(dw->CreateTextLayout(s.c_str(), (UINT32)s.size(), f, 20000, 100, l.text.put()));
        DWRITE_TEXT_METRICS m; check_hresult(l.text->GetMetrics(&m)); l.width = m.widthIncludingTrailingWhitespace; l.height = m.height;
    }
    void line(Line& l, float middle, float alpha, double dt) {
        if (!l.text) return; float room = TEXT * u, gap = 34 * u, off = 0, y = middle * u - l.height / 2;
        if (l.moving(room)) {                    // rest, glide a full turn, rest
            double speed = 26 * u, rest = 2.4 /* as in gliding() */, turn = (l.width + gap) / speed + .5; l.t = std::fmod(l.t + dt, rest + turn);
            double g = l.t - rest; if (g > 0) off = (float)(g < 1 ? speed * g * g / 2 : speed * (g - .5));   // sets off gently
            off = std::min(off, l.width + gap);
        }
        int in = l.moving(room) ? (int)std::lround(std::clamp(std::min(off, l.width + gap - off) / (6 * u), 0.f, 1.f) * 12) : -1;
        auto& b = brush[{(int)(alpha * 100), in}];             // made once each: they are costly
        if (!b) {
            float edge = 9 * u / room, c = light ? .07f : 1; D2D1_GRADIENT_STOP st[]{{0, {c, c, c, alpha * (1 - std::max(in, 0) / 12.f)}}, {edge, {c, c, c, alpha}}, {1 - edge * 1.4f, {c, c, c, alpha}}, {1, {c, c, c, in < 0 ? alpha : 0}}};
            Ptr<ID2D1GradientStopCollection> sc; check_hresult(dc->CreateGradientStopCollection(st, 4, sc.put()));
            check_hresult(dc->CreateLinearGradientBrush(D2D1::LinearGradientBrushProperties({u, 0}, {u + room, 0}), sc.get(), b.put()));
        }
        dc->PushAxisAlignedClip({0, 0, u + room, (float)h}, D2D1_ANTIALIAS_MODE_ALIASED);
        dc->DrawTextLayout({u - off, y}, l.text.get(), b.get(), D2D1_DRAW_TEXT_OPTIONS_ENABLE_COLOR_FONT);
        if (l.moving(room)) dc->DrawTextLayout({u - off + l.width + gap, y}, l.text.get(), b.get(), D2D1_DRAW_TEXT_OPTIONS_ENABLE_COLOR_FONT);
        dc->PopAxisAlignedClip();
    }
    bool gliding() const { return title.gliding(TEXT * u) || artist.gliding(TEXT * u); }
    // False once nothing moves any more.
    bool draw(double t, double dt, float level, bool playing, int refreshes) {
        if (!page) {
            Ptr<IDXGISurface> s; check_hresult(sc->GetBuffer(0, __uuidof(IDXGISurface), s.put_void()));
            auto pr = D2D1::BitmapProperties1(D2D1_BITMAP_OPTIONS_TARGET | D2D1_BITMAP_OPTIONS_CANNOT_DRAW, D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED));
            check_hresult(dc->CreateBitmapFromDxgiSurface(s.get(), &pr, page.put()));
        }
        dc->SetTarget(page.get()); dc->BeginDraw(); dc->Clear(D2D1::ColorF(0, 0, 0, 0)); dc->SetTextAntialiasMode(D2D1_TEXT_ANTIALIAS_MODE_GRAYSCALE);
        if (!playing) title.t = artist.t = 0;
        line(title, 11, 1, dt); line(artist, 26, light ? .78f : .65f, dt);
        static const float peak[]{10, 15, 19, 18, 15, 10.5f}, pace[]{7.3f, 9.1f, 6.1f, 8.3f, 10.2f, 7.9f}; bool busy = playing;
        for (int i = 0; i < 6; i++) {
            float want = playing ? 2 + (peak[i] - 2) * level * (float)(.25 + .75 * std::abs(std::sin(t * pace[i] * .55 + i * 1.9))) : 2;
            bar[i] += (want - bar[i]) * (float)(1 - std::exp(-dt * (want > bar[i] ? 28 : 11))); if (std::abs(bar[i] - want) > .05f) busy = true;
            float x = (134.6f + i * 2.45f) * u, b = std::max(bar[i], 1.6f) * u / 2, r = .57f * u;
            dc->FillRoundedRectangle({{x, 19 * u - b, x + 1.15f * u, 19 * u + b}, r, r}, white.get());
        }
        check_hresult(dc->EndDraw()); dc->SetTarget(nullptr); check_hresult(sc->Present((UINT)refreshes, 0));
        return busy;
    }
};

static BOOL CALLBACK find(HWND h, LPARAM out) {
    wchar_t c[40]{}, t[400]{}; GetClassNameW(h, c, 40); if (wcscmp(c, L"RainmeterMeterWindow")) return TRUE;
    GetWindowTextW(h, t, 400); if (!wcsstr(t, L"\\MacWidgets\\Panel\\Panel.ini")) return TRUE;
    *(HWND*)out = h; return FALSE;
}

// The widgets' glass follows Windows' light or dark mode exactly as the menu bar does.
bool pale() {
    static std::atomic<ULONGLONG> at{0}; static std::atomic<bool> is{true}; ULONGLONG t = GetTickCount64();
    if (t - at > 120) { DWORD v = 0, n = 4; RegGetValueW(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize", L"SystemUsesLightTheme", RRF_RT_REG_DWORD, nullptr, &v, &n); is = v != 0; at = t; }
    return is;
}

HWND panelWindow() { HWND h = nullptr; EnumWindows(find, (LPARAM)&h); return h; }

void layOver(HWND wnd, HWND panel, int x, int y, int w, int h) {
    HWND above = GetWindow(panel, GW_HWNDPREV), p = above; wchar_t c[40]{};      // several of ours may lie on it
    while (p && p != wnd && GetClassNameW(p, c, 40) && !wcsncmp(c, L"MacUI", 5)) p = GetWindow(p, GW_HWNDPREV);
    bool there = p == wnd; RECT q; GetWindowRect(wnd, &q);
    if (!there || q.left != x || q.top != y) SetWindowPos(wnd, there || !above ? HWND_TOP : above, x, y, w, h, SWP_NOACTIVATE | SWP_NOOWNERZORDER | (there ? SWP_NOZORDER : 0));
}

void overlay() {
    winrt::init_apartment(winrt::apartment_type::multi_threaded);
    WNDCLASSW c{}; c.lpfnWndProc = DefWindowProcW; c.hInstance = GetModuleHandleW(nullptr); c.lpszClassName = L"MacUIMusic"; RegisterClassW(&c);
    HWND wnd = nullptr, panel = nullptr; std::unique_ptr<Card> card; Ear ear; int seen = -1; bool shown = false, rest = false, busy = true, wasPlaying = false;
    ULONGLONG checked = 0; LARGE_INTEGER hz, last, qpc; QueryPerformanceFrequency(&hz); QueryPerformanceCounter(&last); double t = 0; std::wstring title, artist; bool on = false, playing = false;
    DEVMODEW mode{}; mode.dmSize = sizeof mode; EnumDisplaySettingsW(nullptr, ENUM_CURRENT_SETTINGS, &mode); double rate = mode.dmDisplayFrequency > 1 ? mode.dmDisplayFrequency : 60;
    for (;;) {
        MSG m; while (PeekMessageW(&m, nullptr, 0, 0, PM_REMOVE)) DispatchMessageW(&m);
        try {
            { std::lock_guard g(now.lock); on = now.on; playing = now.playing; if (now.version != seen) { seen = now.version; title = now.title; artist = now.artist; if (card) { card->write(card->title, title, card->bold.get()); card->write(card->artist, artist, card->thin.get()); } busy = true; } }
            if (playing != wasPlaying) { wasPlaying = playing; busy = true; }
            if (GetTickCount64() - checked > 150) {
                checked = GetTickCount64(); panel = panelWindow();
                if (wnd && (!IsWindow(wnd) || !panel || GetWindow(wnd, GW_OWNER) != panel)) { card.reset(); if (IsWindow(wnd)) DestroyWindow(wnd); wnd = nullptr; shown = false; }
                RECT r{}; if (panel) GetWindowRect(panel, &r);
                int sh = GetSystemMetrics(SM_CYSCREEN), sw = GetSystemMetrics(SM_CXSCREEN); float u = sh / 950.f; int x = r.left + (int)std::lround(LEFT * u), y = r.top + (int)std::lround(TOP * u), w = (int)std::lround(WIDE * u), h = (int)std::lround(HIGH * u);
                if (panel && on && !wnd) wnd = CreateWindowExW(WS_EX_NOREDIRECTIONBITMAP | WS_EX_LAYERED | WS_EX_TRANSPARENT | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE, L"MacUIMusic", L"", WS_POPUP, x, y, w, h, panel, nullptr, GetModuleHandleW(nullptr), nullptr);
                if (wnd && card && (card->w != (UINT)w || card->h != (UINT)h || card->light != pale())) card.reset();
                if (wnd && !card && on) { SetLayeredWindowAttributes(wnd, 0, 255, LWA_ALPHA); card = std::make_unique<Card>(wnd, u, (UINT)w, (UINT)h); card->write(card->title, title, card->bold.get()); card->write(card->artist, artist, card->thin.get()); busy = true; }
                bool want = wnd && card && on && IsWindowVisible(panel);
                if (want != shown && wnd) { ShowWindow(wnd, want ? SW_SHOWNOACTIVATE : SW_HIDE); shown = want; busy = true; }
                if (shown) {
                    layOver(wnd, panel, x, y, w, h);
                    rest = covered(sw, sh) || locked();
                }
            }
            if (!shown || rest || !busy) { MsgWaitForMultipleObjects(0, nullptr, FALSE, shown ? 100 : 200, QS_ALLINPUT); QueryPerformanceCounter(&last); continue; }
            QueryPerformanceCounter(&qpc); double dt = std::min((qpc.QuadPart - last.QuadPart) / (double)hz.QuadPart, .1); last = qpc; t += dt;
            busy = card->draw(t, dt, playing ? ear.level(dt, t) : 0, playing, (int)std::clamp(std::round(rate / (saving || !card->gliding() ? 30 : 60)), 1., 4.));
        } catch (...) { card.reset(); Sleep(1000); }
    }
}
