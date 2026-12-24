// The two pills of the Panel skin: sound and screen brightness, set by dragging, clicking or the
// wheel. A small window that belongs to the skin and lies on it, since Rainmeter knows no dragging.
#define UNICODE
#define NOMINMAX
#include <windows.h>
#include <windowsx.h>
#include <d2d1_1.h>
#include <d3d11.h>
#include <dcomp.h>
#include <dwrite.h>
#include <dxgi1_3.h>
#include <endpointvolume.h>
#include <mmdeviceapi.h>
#include <wbemcli.h>
#include <winrt/base.h>
#include <algorithm>
#include <atomic>
#include <cmath>
#include <memory>
#include <string>
#include <thread>
#include "desk.h"
#include "now.h"
extern std::atomic<bool> saving;
static const float LEFT = 218, TOP = 232, WIDE = 140, HIGH = 148, PW = 58, PH = 140, PY = 4, PX[2]{4, 78}, ICON = 100;    // in the units of Panel.ini

// ---- brightness, through WMI, which can take a while: on threads of its own ----
static std::atomic<int> light{-1}, wish{-1}; static std::atomic<ULONGLONG> wished{0}; static std::atomic<bool> hears{false}, seen{false};
static std::atomic<ULONGLONG> looked{0}; static HANDLE bell = CreateEventW(nullptr, FALSE, FALSE, nullptr);
struct Text { BSTR s; Text(const wchar_t* t) : s(SysAllocString(t)) {} ~Text() { SysFreeString(s); } operator BSTR() const { return s; } Text(const Text&) = delete; };
static Ptr<IWbemServices> wmi() {
    auto l = winrt::create_instance<IWbemLocator>(CLSID_WbemLocator); Ptr<IWbemServices> s;
    check_hresult(l->ConnectServer(Text(L"ROOT\\WMI"), nullptr, nullptr, nullptr, 0, nullptr, nullptr, s.put()));
    check_hresult(CoSetProxyBlanket(s.get(), RPC_C_AUTHN_WINNT, RPC_C_AUTHZ_NONE, nullptr, RPC_C_AUTHN_LEVEL_CALL, RPC_C_IMP_LEVEL_IMPERSONATE, nullptr, EOAC_NONE)); return s;
}
static Ptr<IWbemClassObject> first(IWbemServices* s, const wchar_t* q) {
    Ptr<IEnumWbemClassObject> e; check_hresult(s->ExecQuery(Text(L"WQL"), Text(q), WBEM_FLAG_FORWARD_ONLY | WBEM_FLAG_RETURN_IMMEDIATELY, nullptr, e.put()));
    CoSetProxyBlanket(e.get(), RPC_C_AUTHN_WINNT, RPC_C_AUTHZ_NONE, nullptr, RPC_C_AUTHN_LEVEL_CALL, RPC_C_IMP_LEVEL_IMPERSONATE, nullptr, EOAC_NONE);
    Ptr<IWbemClassObject> o; ULONG n = 0; check_hresult(e->Next(4000, 1, o.put(), &n)); return n ? o : nullptr;
}
static int number(IWbemClassObject* o, const wchar_t* name) {
    VARIANT v; VariantInit(&v); int r = -1; if (SUCCEEDED(o->Get(name, 0, &v, nullptr, nullptr)) && SUCCEEDED(VariantChangeType(&v, &v, 0, VT_I4))) r = v.lVal; VariantClear(&v); return r;
}
static void heard(int v) { if (v >= 0 && wish < 0 && GetTickCount64() - wished > 700) light = v; }
static void lamp() {
    winrt::init_apartment(winrt::apartment_type::multi_threaded);
    for (;;) {
        try {
            auto s = wmi(); Ptr<IWbemClassObject> cls, in, args; check_hresult(s->GetObject(Text(L"WmiMonitorBrightnessMethods"), 0, nullptr, cls.put(), nullptr));
            check_hresult(cls->GetMethod(L"WmiSetBrightness", 0, in.put(), nullptr)); check_hresult(in->SpawnInstance(0, args.put()));
            auto o = first(s.get(), L"SELECT * FROM WmiMonitorBrightnessMethods WHERE Active=TRUE"); if (!o) { light = -1; Sleep(20000); continue; }
            VARIANT p; VariantInit(&p); check_hresult(o->Get(L"__PATH", 0, &p, nullptr, nullptr)); std::wstring path = p.bstrVal; VariantClear(&p);
            ULONGLONG asked = 0;
            for (;;) {
                if (int w = wish.exchange(-1); w >= 0) {
                    wished = GetTickCount64(); VARIANT t, b; VariantInit(&t); VariantInit(&b); t.vt = VT_I4; t.lVal = 0; b.vt = VT_UI1; b.bVal = (BYTE)w;
                    check_hresult(args->Put(L"Timeout", 0, &t, 0)); check_hresult(args->Put(L"Brightness", 0, &b, 0));
                    check_hresult(s->ExecMethod(Text(path.c_str()), Text(L"WmiSetBrightness"), 0, nullptr, args.get(), nullptr, nullptr)); wished = GetTickCount64(); continue;
                }
                if ((seen || GetTickCount64() - looked < 3000) && GetTickCount64() - asked > (hears ? 30000 : 2000)) {
                    asked = GetTickCount64(); auto now = first(s.get(), L"SELECT CurrentBrightness FROM WmiMonitorBrightness WHERE Active=TRUE"); if (!now) break; heard(number(now.get(), L"CurrentBrightness"));
                }
                WaitForSingleObject(bell, 1000);
            }
        } catch (...) { Sleep(3000); }
    }
}
static void keys() {                           // the keyboard's keys, Windows' own slider
    winrt::init_apartment(winrt::apartment_type::multi_threaded);
    for (;;) {
        try {
            auto s = wmi(); Ptr<IEnumWbemClassObject> e; check_hresult(s->ExecNotificationQuery(Text(L"WQL"), Text(L"SELECT * FROM WmiMonitorBrightnessEvent"), WBEM_FLAG_FORWARD_ONLY | WBEM_FLAG_RETURN_IMMEDIATELY, nullptr, e.put()));
            CoSetProxyBlanket(e.get(), RPC_C_AUTHN_WINNT, RPC_C_AUTHZ_NONE, nullptr, RPC_C_AUTHN_LEVEL_CALL, RPC_C_IMP_LEVEL_IMPERSONATE, nullptr, EOAC_NONE);
            for (;;) { Ptr<IWbemClassObject> o; ULONG n = 0; HRESULT hr = e->Next(5000, 1, o.put(), &n); check_hresult(hr); hears = true; if (n) heard(number(o.get(), L"Brightness")); }
        } catch (...) { hears = false; Sleep(30000); }
    }
}

int lightNow() { looked = GetTickCount64(); if (light < 0) SetEvent(bell); return light; }
void setLight(int v) { if (light < 0) return; light = std::clamp(v, 0, 100); wished = GetTickCount64(); wish = light.load(); SetEvent(bell); }

// ---- sound ----
struct Sound {
    Ptr<IAudioEndpointVolume> v; ULONGLONG got = 0; float level = 0; bool mute = false;
    void read() {
        if (!v || GetTickCount64() - got > 3000) {
            got = GetTickCount64(); v = nullptr; Ptr<IMMDeviceEnumerator> e; Ptr<IMMDevice> d;
            if (FAILED(CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL, IID_PPV_ARGS(e.put()))) || FAILED(e->GetDefaultAudioEndpoint(eRender, eMultimedia, d.put())) ||
                FAILED(d->Activate(__uuidof(IAudioEndpointVolume), CLSCTX_ALL, nullptr, v.put_void()))) { v = nullptr; level = 0; return; }
        }
        BOOL m = FALSE; if (FAILED(v->GetMasterVolumeLevelScalar(&level)) || FAILED(v->GetMute(&m))) v = nullptr; mute = m;
    }
    void set(float x) { level = x; if (!v) return; v->SetMasterVolumeLevelScalar(x, nullptr); if (mute && x > 0) { v->SetMute(FALSE, nullptr); mute = false; } }
    void toggle() { if (v) { mute = !mute; v->SetMute(mute, nullptr); } }
};

// What fills a pill is a liquid: a row of columns that pull on their neighbours, so a push runs along as a wave.
struct Liquid {
    static const int N = 22; float h[N]{}, v[N]{}, was = -1, t = 0, stir = 0; struct { float x, y, r, s; } bub[5]{}; Spring turn, bump;
    void push(float d) { for (int j = 0; j < N; j++) { float x = j / (N - 1.f); v[j] += d * (x - .5f) * 15 + d * 5 * std::sin(x * 9 + t * 5); } stir = std::min(1.f, stir + std::abs(d) * .25f); }
    void step(float level, float dt) {
        t += dt; if (was < 0) was = level; float d = (level - was) * PH; was = level; if (std::abs(d) > .01f) { push(d); bump.v += std::min(3.f, std::abs(d) * .5f); }
        for (float left = dt; left > 1e-5f; left -= .004f) { float e = std::min(left, .004f), a[N]; for (int j = 0; j < N; j++) a[j] = 620 * (h[std::max(j - 1, 0)] + h[std::min(j + 1, N - 1)] - 2 * h[j]) - 55 * h[j] - 1.9f * v[j]; for (int j = 0; j < N; j++) { v[j] += a[j] * e; h[j] = std::clamp(h[j] + v[j] * e, -9.f, 9.f); } turn.step(level, 9, .32f, e); bump.step(0, 17, .22f, e); }
        stir *= std::exp(-1.2f * dt); for (int i = 0; i < 5; i++) { auto& b = bub[i]; b.y += b.s * dt; if (b.r == 0 || b.y > level * PH - 3) b = {8 + std::fmod(i * 17.3f + t * 7, PW - 16), std::fmod(i * 23.7f, 30.f) * (b.r == 0), 1.f + std::fmod(i * 1.7f + t, 1.5f), 9 + std::fmod(i * 5.3f, 9.f)}; }
    }
    float at(float x, int back) const { float q = std::clamp(x, 0.f, 1.f) * (N - 1); int j = std::min((int)q, N - 2); float s = h[j] + (h[j + 1] - h[j]) * (q - j); return back ? -s * .7f - 1.6f + 1.5f * std::sin(x * 6.6f - t * 1.5f + 2) : s + 1.1f * std::sin(x * 5.4f + t * 1.9f) + .5f * std::sin(x * 11 - t * 2.7f); }
};
static Liquid liquid[2];
// ---- the window ----
static Sound sound; static float want[2]{}, from = 0; static int held = -1, startY = 0; static bool sliding = false, relative = false;
static void put(int i, float x) {
    x = std::round(std::clamp(x, 0.f, 1.f) * 100) / 100; if (i == 1 && light < 0) return;
    if (x == want[i]) return;
    want[i] = x; if (i == 0) sound.set(x); else { light = (int)std::lround(x * 100); wished = GetTickCount64(); wish = light.load(); SetEvent(bell); }
}
static int pill(int x, int y) { for (int i = 0; i < 2; i++) if (x >= PX[i] * u && x < (PX[i] + PW) * u && y >= PY * u && y < (PY + PH) * u) return i; return -1; }
static LRESULT CALLBACK proc(HWND h, UINT m, WPARAM w, LPARAM l) {
    int x = GET_X_LPARAM(l), y = GET_Y_LPARAM(l); auto at = [&](int y) { return 1 - (y - PY * u) / (PH * u); };
    switch (m) {
    case WM_MOUSEACTIVATE: return MA_NOACTIVATE;
    case WM_SETCURSOR: { POINT p; GetCursorPos(&p); ScreenToClient(h, &p); SetCursor(LoadCursorW(nullptr, (LPCWSTR)(held >= 0 || pill(p.x, p.y) >= 0 ? IDC_HAND : IDC_ARROW))); return TRUE; }
    case WM_LBUTTONDOWN: case WM_LBUTTONDBLCLK:
        if ((held = pill(x, y)) < 0) return 0;
        if (!(w & FROM_TWIN)) SetCapture(h);
        startY = y; from = want[held]; relative = y > ICON * u; sliding = !relative; if (sliding) put(held, at(y)); return 0;     // on the icon: a click, or pushing it from where it is
    case WM_MOUSEMOVE:
        if (held < 0) return 0;
        if (!sliding && std::abs(y - startY) > 4 * u) sliding = true;
        if (sliding) put(held, relative ? from + (startY - y) / (PH * u) : at(y));
        return 0;
    case WM_LBUTTONUP: if (held == 0 && !sliding) { sound.toggle(); liquid[0].push(7); } if (held >= 0) { held = -1; ReleaseCapture(); } return 0;
    case WM_CAPTURECHANGED: held = -1; return 0;
    case WM_RBUTTONUP: { POINT p; GetCursorPos(&p); askMenu(p.x, p.y); return 0; }
    case WM_MOUSEWHEEL: { POINT p{x, y}; ScreenToClient(h, &p); if (int i = pill(p.x, p.y); i >= 0) put(i, want[i] + GET_WHEEL_DELTA_WPARAM(w) / 120.f * .04f); return 0; }
    }
    return DefWindowProcW(h, m, w, l);
}

struct Pills {
    UINT w, h; bool light = pale(); float shown[2]{}, high[2]{26, 26};      // high: where the number stands
    Ptr<ID3D11Device> d3; Ptr<ID2D1Factory1> f2; Ptr<ID2D1DeviceContext> dc; Ptr<IDXGISwapChain1> sc; Ptr<IDCompositionDevice> comp; Ptr<IDCompositionTarget> target; Ptr<IDCompositionVisual> visual; Ptr<ID2D1Bitmap1> page;
    Ptr<IDWriteFactory> dw; Ptr<IDWriteTextFormat> digits, icons; Ptr<ID2D1SolidColorBrush> ink; Ptr<ID2D1LinearGradientBrush> fill[2]; Ptr<ID2D1PathGeometry> gloss; Ptr<ID2D1RoundedRectangleGeometry> glass[2]; Ptr<ID2D1StrokeStyle> round;
    Pills(HWND wnd, UINT w, UINT h) : w(w), h(h) {
        check_hresult(D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, D3D11_CREATE_DEVICE_BGRA_SUPPORT | D3D11_CREATE_DEVICE_PREVENT_INTERNAL_THREADING_OPTIMIZATIONS, nullptr, 0, D3D11_SDK_VERSION, d3.put(), nullptr, nullptr));
        auto dx = d3.as<IDXGIDevice1>(); dx->SetMaximumFrameLatency(1);
        check_hresult(D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED, __uuidof(ID2D1Factory1), nullptr, f2.put_void()));
        Ptr<ID2D1Device> dev; check_hresult(f2->CreateDevice(dx.get(), dev.put())); check_hresult(dev->CreateDeviceContext(D2D1_DEVICE_CONTEXT_OPTIONS_NONE, dc.put()));
        Ptr<IDXGIAdapter> ad; check_hresult(dx->GetAdapter(ad.put())); Ptr<IDXGIFactory2> fac; check_hresult(ad->GetParent(__uuidof(IDXGIFactory2), fac.put_void()));
        DXGI_SWAP_CHAIN_DESC1 d{}; d.Width = w; d.Height = h; d.Format = DXGI_FORMAT_B8G8R8A8_UNORM; d.SampleDesc.Count = 1; d.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT; d.BufferCount = 2;
        d.SwapEffect = DXGI_SWAP_EFFECT_FLIP_SEQUENTIAL; d.AlphaMode = DXGI_ALPHA_MODE_PREMULTIPLIED; d.Scaling = DXGI_SCALING_STRETCH;
        check_hresult(fac->CreateSwapChainForComposition(d3.get(), &d, nullptr, sc.put()));
        check_hresult(DCompositionCreateDevice(dx.get(), __uuidof(IDCompositionDevice), comp.put_void())); check_hresult(comp->CreateTargetForHwnd(wnd, TRUE, target.put())); check_hresult(comp->CreateVisual(visual.put()));
        check_hresult(visual->SetContent(sc.get())); check_hresult(target->SetRoot(visual.get())); check_hresult(comp->Commit());
        Ptr<IDXGISurface> s; check_hresult(sc->GetBuffer(0, __uuidof(IDXGISurface), s.put_void()));
        auto pr = D2D1::BitmapProperties1(D2D1_BITMAP_OPTIONS_TARGET | D2D1_BITMAP_OPTIONS_CANNOT_DRAW, D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED)); check_hresult(dc->CreateBitmapFromDxgiSurface(s.get(), &pr, page.put()));
        check_hresult(DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED, __uuidof(IDWriteFactory), (IUnknown**)dw.put_void()));
        auto fmt = [&](const wchar_t* face, DWRITE_FONT_WEIGHT wt, float size, Ptr<IDWriteTextFormat>& to) {
            check_hresult(dw->CreateTextFormat(face, nullptr, wt, DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL, size * u, L"vi", to.put())); to->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);
            to->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_CENTER); to->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER); };
        fmt(L"Segoe UI", DWRITE_FONT_WEIGHT_SEMI_BOLD, 13, digits); fmt(L"Segoe Fluent Icons", DWRITE_FONT_WEIGHT_NORMAL, 22, icons);
        check_hresult(dc->CreateSolidColorBrush(D2D1::ColorF(1, 1, 1), ink.put()));
        const D2D1_COLOR_F c[2]{{1, 1, 1, .97f}, {.93f, .92f, .96f, .95f}};
        for (int i = 0; i < 2; i++) {
            check_hresult(f2->CreateRoundedRectangleGeometry({{PX[i] * u, PY * u, (PX[i] + PW) * u, (PY + PH) * u}, 29 * u, 29 * u}, glass[i].put()));
            D2D1_GRADIENT_STOP st[]{{0, c[0]}, {1, c[1]}}; Ptr<ID2D1GradientStopCollection> g; check_hresult(dc->CreateGradientStopCollection(st, 2, g.put()));
            check_hresult(dc->CreateLinearGradientBrush(D2D1::LinearGradientBrushProperties({0, PY * u}, {0, (PY + PH) * u}), g.get(), fill[i].put()));
        }
        Ptr<ID2D1GeometrySink> k; check_hresult(f2->CreatePathGeometry(gloss.put())); check_hresult(gloss->Open(k.put())); k->BeginFigure({7 * u, 30 * u}, D2D1_FIGURE_BEGIN_HOLLOW);
        k->AddArc({{51 * u, 30 * u}, {22 * u, 22 * u}, 0, D2D1_SWEEP_DIRECTION_CLOCKWISE, D2D1_ARC_SIZE_SMALL}); k->EndFigure(D2D1_FIGURE_END_OPEN); check_hresult(k->Close());
        check_hresult(f2->CreateStrokeStyle(D2D1::StrokeStyleProperties(D2D1_CAP_STYLE_ROUND, D2D1_CAP_STYLE_ROUND), nullptr, 0, round.put()));
    }
    void draw(double dt) {
        dc->SetTarget(page.get()); dc->BeginDraw(); dc->Clear(D2D1::ColorF(0, 0, 0, 0)); dc->SetTextAntialiasMode(D2D1_TEXT_ANTIALIAS_MODE_GRAYSCALE); bool busy = false;
        for (int i = 0; i < 2; i++) {
            float goal = i == 0 && sound.mute ? 0 : want[i]; shown[i] += (goal - shown[i]) * (float)(1 - std::exp(-dt * 24)); if (std::abs(goal - shown[i]) > .002f) busy = true; else shown[i] = goal;
            float x = PX[i] * u, top = PY * u, w = PW * u, h = PH * u, line = top + h * (1 - shown[i]);
            auto rim = [&](float in, float r, float g, float a, float wide) { ink->SetColor({g, g, g, a}); dc->DrawRoundedRectangle({{x + in * u, top + in * u, x + w - in * u, top + h - in * u}, r * u, r * u}, ink.get(), wide * u); };
            auto& q = liquid[i]; q.step(shown[i], (float)dt); if (q.stir > .02f || held >= 0) busy = true;
            if (shown[i] > .004f) {
                dc->PushLayer(D2D1::LayerParameters1({x, top, x + w, top + h}, glass[i].get()), nullptr); for (int back = 1; back >= 0; back--) { Ptr<ID2D1PathGeometry> g; Ptr<ID2D1GeometrySink> s; check_hresult(f2->CreatePathGeometry(g.put())); check_hresult(g->Open(s.put())); s->BeginFigure({x, top + h}, D2D1_FIGURE_BEGIN_FILLED); for (int j = 0; j <= 28; j++) s->AddLine({x + w * j / 28, line - q.at(j / 28.f, back) * u}); s->AddLine({x + w, top + h}); s->EndFigure(D2D1_FIGURE_END_CLOSED); check_hresult(s->Close()); fill[i]->SetOpacity(back ? .45f : 1); dc->FillGeometry(g.get(), fill[i].get()); }
                for (auto& b : q.bub) if (b.y < shown[i] * PH - 5) { ink->SetColor({.45f, .42f, .60f, .17f}); dc->DrawEllipse({{x + (b.x + 1.5f * std::sin(q.t * 2 + b.r * 9)) * u, top + h - b.y * u}, b.r * u, b.r * u}, ink.get(), .8f * u); } dc->PopLayer();
            }
            std::wstring n = i == 1 && ::light < 0 ? L"–" : std::to_wstring(std::lround(shown[i] * 100)), glyph = i ? L"\xE706" : sound.mute || !want[0] ? L"\xE74F" : want[0] < .34f ? L"\xE993" : want[0] < .67f ? L"\xE994" : L"\xE995";
            float edge = line / u, to = std::abs(edge - 26) < 10.5f ? edge + 10.5f : 26;      // the number keeps clear of the edge
            high[i] += (to - high[i]) * (float)(1 - std::exp(-dt * 20)); if (std::abs(to - high[i]) > .05f) busy = true; else high[i] = to;
            for (int dark = 0; dark < 2; dark++) {                 // light on the glass, dark on the filling
                dc->PushAxisAlignedClip(dark ? D2D1::RectF(x, line, x + w, top + h) : D2D1::RectF(x, top, x + w, line), D2D1_ANTIALIAS_MODE_PER_PRIMITIVE); ink->SetColor(dark ? D2D1_COLOR_F{.15f, .14f, .11f, 1} : light ? D2D1_COLOR_F{.07f, .067f, .086f, 1} : D2D1_COLOR_F{1, 1, 1, 1});
                dc->DrawText(n.c_str(), (UINT32)n.size(), digits.get(), {x, (high[i] - 10) * u, x + w, (high[i] + 10) * u}, ink.get()); { float z = 1 + .16f * q.bump.x; dc->SetTransform((i ? D2D1::Matrix3x2F::Rotation(q.turn.x * 270, {x + w / 2, 120 * u}) : D2D1::Matrix3x2F::Identity()) * D2D1::Matrix3x2F::Scale(z, z, {x + w / 2, 120 * u})); } dc->DrawText(glyph.c_str(), 1, icons.get(), {x, 106 * u, x + w, 134 * u}, ink.get()); dc->SetTransform(D2D1::Matrix3x2F::Identity()); dc->PopAxisAlignedClip();
            }
            rim(.6f, 28.4f, 1, .30f, 1.1f); rim(2.2f, 26.8f, 0, light ? .07f : .16f, 1.8f);
            dc->SetTransform(D2D1::Matrix3x2F::Translation(x, 0)); ink->SetColor({1, 1, 1, .18f}); dc->DrawGeometry(gloss.get(), ink.get(), 2 * u, round.get()); dc->SetTransform(D2D1::Matrix3x2F::Identity());
        }
        check_hresult(dc->EndDraw()); dc->SetTarget(nullptr); Ptr<ID3D11DeviceContext> c; d3->GetImmediateContext(c.put()); c->Flush(); beat(busy ? 72 : saving ? 24 : 36); check_hresult(sc->Present(0, 0));
    }
};

void pills() {
    winrt::init_apartment(winrt::apartment_type::multi_threaded); std::thread(lamp).detach(); std::thread(keys).detach();
    WNDCLASSW c{}; c.lpfnWndProc = proc; c.hInstance = GetModuleHandleW(nullptr); c.lpszClassName = L"MacUIPills"; RegisterClassW(&c);
    HWND wnd = nullptr, panel = nullptr; std::unique_ptr<Pills> art; bool shown = false, rest = false, muted = false; int lit = -2; ULONGLONG checked = 0;
    LARGE_INTEGER hz, last, qpc; QueryPerformanceFrequency(&hz); QueryPerformanceCounter(&last);
    for (;;) {
        MSG m; while (PeekMessageW(&m, nullptr, 0, 0, PM_REMOVE)) DispatchMessageW(&m);
        try {
            if (GetTickCount64() - checked > 150) {
                checked = GetTickCount64(); panel = panelWindow();
                if (wnd && (!IsWindow(wnd) || !panel || GetWindow(wnd, GW_OWNER) != panel)) { art.reset(); held = -1; if (IsWindow(wnd)) DestroyWindow(wnd); wnd = nullptr; shown = false; }
                int sh = GetSystemMetrics(SM_CYSCREEN); u = sh / 950.f; RECT r{}; if (panel) GetWindowRect(panel, &r);
                int x = r.left + (int)std::lround(LEFT * u), y = r.top + (int)std::lround(TOP * u), w = (int)std::lround(WIDE * u), h = (int)std::lround(HIGH * u);
                if (panel && !wnd) wnd = CreateWindowExW(WS_EX_NOREDIRECTIONBITMAP | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE, L"MacUIPills", L"", WS_POPUP, x, y, w, h, panel, nullptr, GetModuleHandleW(nullptr), nullptr);
                if (art && (art->w != (UINT)w || art->h != (UINT)h || art->light != pale())) art.reset();
                if (wnd && !art) art = std::make_unique<Pills>(wnd, (UINT)w, (UINT)h);
                bool on = wnd && art && IsWindowVisible(panel);
                if (on != shown && wnd) { ShowWindow(wnd, on ? SW_SHOWNOACTIVATE : SW_HIDE); shown = on; }
                if (shown) { layOver(wnd, panel, x, y, w, h); rest = covered() || locked() || !panelSeen(panel, u); }
                seen = shown && !rest;
                if (seen && held < 0) {
                    sound.read(); float v = std::round(sound.level * 100) / 100; if (v != want[0] || sound.mute != muted) want[0] = v;
                    if (int b = light; b != lit) { lit = b; want[1] = std::max(b, 0) / 100.f; }
                }
                muted = sound.mute;
            }
            if (!shown || rest) { MsgWaitForMultipleObjects(0, nullptr, FALSE, 150, QS_ALLINPUT); QueryPerformanceCounter(&last); continue; }
            QueryPerformanceCounter(&qpc); double dt = std::clamp((qpc.QuadPart - last.QuadPart) / (double)hz.QuadPart, .004, .05); last = qpc; art->draw(dt);
        } catch (...) { art.reset(); Sleep(1000); }
    }
}
