// Animates the light waves of the GitHub wallpaper, behind the desktop icons.
//   wave.exe                    run (one copy), using back.png, front.png and wave.hlsl beside it
//   wave.exe --shot T out.png   save the frame at T seconds, for the still wallpaper
//   wave.exe --still out.png    the same in the colours chosen, as the wallpaper under the waves
//   wave.exe --steps T n        check that drawing piece by piece gives the same picture as drawing it whole
//   wave.exe --quit             end the running copy
//   wave.exe --menu             open the widgets' menu at the mouse
//   wave.exe --seek P           move the playing track to P percent
// It also feeds the music widget (media.cpp) and draws its moving parts (overlay.cpp); sound and brightness sliders (pills.cpp), and the user's own widgets with their menu (desk.cpp).
// It rests (keeping the last frame) while apps cover the desktop, the PC is locked or saving
// energy, the screen is off, or animations are off in Windows, and hides while another wallpaper is set.
#define UNICODE
#define NOMINMAX
#include <windows.h>
#include <d3d11.h>
#include <d3dcompiler.h>
#include <dcomp.h>
#include <dwmapi.h>
#include <dxgi1_3.h>
#include <powrprof.h>
#include <wincodec.h>
#include <algorithm>
#include <atomic>
#include <cmath>
#include <string>
#include <thread>
#include <mutex>
#include <vector>
#include "now.h"

void media(); int seek(double percent);          // media.cpp
void overlay(); void pills(); void rings(); void live(); void liveShot(const wchar_t* file, const wchar_t* pictures, float size, float seconds, float x, float y, int code, int mode); void ringsShot(const wchar_t* file, float size, float seconds, float cpu, float kick);                    // overlay.cpp, pills.cpp
void keepDrawing(); void mirrorLeave(); void startBack(); void desk();                                     // desk.cpp, kinds.cpp

template <class T> struct Com {
    T* p = nullptr;
    Com() = default; Com(const Com&) = delete; Com& operator=(const Com&) = delete;
    ~Com() { reset(); }
    void reset() { if (p) { p->Release(); p = nullptr; } }
    T* operator->() const { return p; } operator T*() const { return p; }
    T** operator&() { reset(); return &p; }
};
struct Failed { HRESULT hr; };
static void ok(HRESULT hr) { if (FAILED(hr)) throw Failed{hr}; }

std::wstring folder;
static const wchar_t WALL[] = L"hinh-nen-github-3d";
static const float START = 0.f;
std::atomic<bool> saving{false};
static std::atomic<bool> resting{false}, stop{false};

// Waits for the next refresh of the screen that is a multiple of 144 / 36 (or whatever the screen and
// the wish make it). All parts wait for the same ones and then show what they have drawn before, so the
// screen is put together once for all of them.
void beat(double fps) {
    static std::mutex one; static LONGLONG at = 0; static ULONGLONG count = 0;          // a refresh in the past, and its number
    thread_local HANDLE bell = CreateWaitableTimerExW(nullptr, nullptr, 2 /* high resolution */, TIMER_ALL_ACCESS); thread_local ULONGLONG was = 0;
    static const LONGLONG hz = [] { LARGE_INTEGER f; QueryPerformanceFrequency(&f); return f.QuadPart; }();
    DWM_TIMING_INFO i{}; i.cbSize = sizeof i;
    if (!bell || FAILED(DwmGetCompositionTimingInfo(nullptr, &i)) || !i.qpcRefreshPeriod) { Sleep((DWORD)(1000 / fps)); return; }
    LONGLONG period = (LONGLONG)i.qpcRefreshPeriod, left; LARGE_INTEGER now; QueryPerformanceCounter(&now);
    {
        std::lock_guard g(one);
        if (LONGLONG v = (LONGLONG)i.qpcVBlank; v > at) { count += at ? (ULONGLONG)std::llround((double)(v - at) / period) : 0; at = v; }
        ULONGLONG every = (ULONGLONG)std::clamp(std::round((double)hz / period / fps), 1., 8.), here = count + (ULONGLONG)std::max(0ll, (now.QuadPart - at) / period), next = (here / every + 1) * every;
        if (next == was) next += every;                  // woken a little early
        was = next; left = at + (LONGLONG)(next - count) * period - now.QuadPart;
    }
    LARGE_INTEGER due; due.QuadPart = -std::clamp(left * 10'000'000 / hz + 3000, 1000ll, 2'000'000ll);
    if (SetWaitableTimer(bell, &due, 0, nullptr, nullptr, FALSE)) WaitForSingleObject(bell, 300); else Sleep(10);
}

struct Renderer {
    Com<ID3D11Device> dev; Com<ID3D11DeviceContext> ctx; Com<ID3D11VertexShader> vs; Com<ID3D11PixelShader> ps, light;
    Com<ID3D11Buffer> cb, spots, hues; bool moving = false; static const UINT MOST = 512; Com<ID3D11SamplerState> smp; Com<ID3D11ShaderResourceView> tex[2], glow; Com<ID3D11RenderTargetView> glowTo; UINT gw = 0, gh = 0;
    Com<IWICImagingFactory> wic;

    void init() {
        ok(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_IWICImagingFactory, (void**)&wic));
        ok(D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, D3D11_CREATE_DEVICE_BGRA_SUPPORT | D3D11_CREATE_DEVICE_PREVENT_INTERNAL_THREADING_OPTIMIZATIONS, nullptr, 0, D3D11_SDK_VERSION, &dev, nullptr, &ctx));
        Com<ID3DBlob> v, p, l;
        ok(compile("vs", "vs_5_0", &v)); ok(compile("ps", "ps_5_0", &p)); ok(compile("light", "ps_5_0", &l));
        ok(dev->CreateVertexShader(v->GetBufferPointer(), v->GetBufferSize(), nullptr, &vs));
        ok(dev->CreatePixelShader(p->GetBufferPointer(), p->GetBufferSize(), nullptr, &ps));
        ok(dev->CreatePixelShader(l->GetBufferPointer(), l->GetBufferSize(), nullptr, &light));
        D3D11_BUFFER_DESC b{16, D3D11_USAGE_DEFAULT, D3D11_BIND_CONSTANT_BUFFER, 0, 0, 0}; ok(dev->CreateBuffer(&b, nullptr, &cb));
        b.ByteWidth = 34 * 16; ok(dev->CreateBuffer(&b, nullptr, &hues)); dye({}, 0); b.ByteWidth = MOST * 16; b.Usage = D3D11_USAGE_DYNAMIC; b.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE; ok(dev->CreateBuffer(&b, nullptr, &spots));
        D3D11_SAMPLER_DESC s{}; s.Filter = D3D11_FILTER_MIN_MAG_MIP_LINEAR; s.AddressU = s.AddressV = s.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP; s.MaxLOD = D3D11_FLOAT32_MAX;
        ok(dev->CreateSamplerState(&s, &smp));
        load(L"back.png", &tex[0]); load(L"front.png", &tex[1]);
    }
    HRESULT compile(const char* entry, const char* target, ID3DBlob** out) {
        Com<ID3DBlob> err;
        HRESULT hr = D3DCompileFromFile((folder + L"wave.hlsl").c_str(), nullptr, nullptr, entry, target, D3DCOMPILE_OPTIMIZATION_LEVEL3, 0, out, &err);
        if (err.p) fputs((char*)err->GetBufferPointer(), stderr);
        return hr;
    }
    void load(const wchar_t* name, ID3D11ShaderResourceView** view) {
        Com<IWICBitmapDecoder> d; Com<IWICBitmapFrameDecode> f; Com<IWICFormatConverter> c; UINT w, h;
        ok(wic->CreateDecoderFromFilename((folder + name).c_str(), nullptr, GENERIC_READ, WICDecodeMetadataCacheOnDemand, &d));
        ok(d->GetFrame(0, &f)); ok(wic->CreateFormatConverter(&c));
        ok(c->Initialize(f, GUID_WICPixelFormat32bppPBGRA, WICBitmapDitherTypeNone, nullptr, 0, WICBitmapPaletteTypeCustom)); ok(c->GetSize(&w, &h));
        std::vector<BYTE> px((size_t)w * h * 4); ok(c->CopyPixels(nullptr, w * 4, (UINT)px.size(), px.data()));
        D3D11_TEXTURE2D_DESC t{w, h, 1, 1, DXGI_FORMAT_B8G8R8A8_UNORM, {1, 0}, D3D11_USAGE_IMMUTABLE, D3D11_BIND_SHADER_RESOURCE, 0, 0};
        D3D11_SUBRESOURCE_DATA data{px.data(), w * 4, 0}; Com<ID3D11Texture2D> tx;
        ok(dev->CreateTexture2D(&t, &data, &tx)); ok(dev->CreateShaderResourceView(tx, nullptr, view));
    }
    using Rects = std::vector<RECT>;
    void dye(const Tint& t, double phase) {               // phase: how many times all the colours have passed
        struct { D3DCOLORVALUE c[33]; float how[4]; } b{}; moving = !t.c.empty() && t.way; double at = phase - std::floor(phase); if (!t.c.empty()) tintLight(t, b.c);
        b.how[0] = !t.c.empty(); b.how[1] = t.way == 1 || t.way == 2 ? (float)(t.way == 2 ? 1 - at : at) : 0; b.how[2] = t.way == 1 ? .9f : t.way == 2 ? 0 : -1; b.how[3] = t.way == 3 ? (float)(.72 + .48 * std::cos(at * 6.283185307)) : 1.2f; ctx->UpdateSubresource(hues, 0, nullptr, &b, 0, 0);
    }
    void lamp(UINT w, UINT h) {                          // the ribbons' own picture, half the size of the screen
        if (gw == w / 2 && gh == h / 2) return;
        gw = w / 2; gh = h / 2; Com<ID3D11Texture2D> tx;
        D3D11_TEXTURE2D_DESC d{gw, gh, 1, 1, DXGI_FORMAT_R11G11B10_FLOAT, {1, 0}, D3D11_USAGE_DEFAULT, D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE, 0, 0};
        ok(dev->CreateTexture2D(&d, nullptr, &tx)); ok(dev->CreateRenderTargetView(tx, nullptr, &glowTo)); ok(dev->CreateShaderResourceView(tx, nullptr, &glow));
    }
    void draw(ID3D11RenderTargetView* to, UINT w, UINT h, float t, const Rects& only = {}) {
        lamp(w, h); pass(glowTo, light, gw, gh, t, nullptr, 0, only, w, h); pass(to, ps, w, h, t, glow, 0, only, w, h);
    }
    // only: the pieces to draw, in pixels of a w0 x h0 picture; everything if empty. sweep: 1 without the light over the slabs, 2 with it everywhere.
    void pass(ID3D11RenderTargetView* to, ID3D11PixelShader* ps, UINT w, UINT h, float t, ID3D11ShaderResourceView* extra, float sweep, const Rects& only, UINT w0, UINT h0) {
        float c[4] = {(float)w, (float)h, t, sweep}; ctx->UpdateSubresource(cb, 0, nullptr, c, 0, 0);
        bool all = only.empty() || only.size() > MOST; D3D11_MAPPED_SUBRESOURCE m; ok(ctx->Map(spots, 0, D3D11_MAP_WRITE_DISCARD, 0, &m)); float* o = (float*)m.pData;
        if (all) { o[0] = o[1] = 0; o[2] = o[3] = 1; }
        else { float e = extra ? 0.f : 4.f; for (auto& r : only) { *o++ = (r.left - e) / w0; *o++ = (r.top - e) / h0; *o++ = (r.right + e) / w0; *o++ = (r.bottom + e) / h0; } }      // the ribbons a little further, as they are sampled smoothly
        ctx->Unmap(spots, 0);
        D3D11_VIEWPORT vp{0, 0, (float)w, (float)h, 0, 1}; ctx->RSSetViewports(1, &vp);
        ctx->OMSetRenderTargets(1, &to, nullptr); ctx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLESTRIP);
        ctx->VSSetShader(vs, nullptr, 0); ctx->PSSetShader(ps, nullptr, 0);
        ID3D11Buffer *bufs[]{cb.p}, *places[]{spots.p}, *colours[]{hues.p}; ID3D11ShaderResourceView* v[]{tex[0].p, tex[1].p, extra}; ID3D11SamplerState* sm[]{smp.p};
        ctx->VSSetConstantBuffers(1, 1, places); ctx->PSSetConstantBuffers(0, 1, bufs); ctx->PSSetConstantBuffers(2, 1, colours); ctx->PSSetShaderResources(0, 3, v); ctx->PSSetSamplers(0, 1, sm); ctx->DrawInstanced(4, all ? 1 : (UINT)only.size(), 0, 0);
        v[2] = nullptr; ctx->PSSetShaderResources(2, 1, v + 2);
    }

    // ---- only what changes ----
    // Much of the picture stands still or changes too slowly to see from one frame to the next. Found
    // out once, at the start, by drawing it at a few moments: how often each tile needs drawing.
    static const int TILE = 32; int cols = 0, rows = 0; std::vector<BYTE> often, mask, before; std::vector<float> shine; float kx = 1, ky = 1;
    void plan(UINT w, UINT h) {
        cols = (w + TILE - 1) / TILE; rows = (h + TILE - 1) / TILE; size_t N = (size_t)cols * rows; UINT W = w / 2, H = h / 2; lamp(w, h);
        float z = std::max(w / 1280.f, h / 800.f); kx = w / z / 1280; ky = h / z / 800;
        D3D11_TEXTURE2D_DESC d{W, H, 1, 1, DXGI_FORMAT_B8G8R8A8_UNORM, {1, 0}, D3D11_USAGE_DEFAULT, D3D11_BIND_RENDER_TARGET, 0, 0}; Com<ID3D11Texture2D> tx, cpu; Com<ID3D11RenderTargetView> rt;
        ok(dev->CreateTexture2D(&d, nullptr, &tx)); ok(dev->CreateRenderTargetView(tx, nullptr, &rt)); d.Usage = D3D11_USAGE_STAGING; d.BindFlags = 0; d.CPUAccessFlags = D3D11_CPU_ACCESS_READ; ok(dev->CreateTexture2D(&d, nullptr, &cpu));
        using Pic = std::vector<BYTE>; size_t line = (size_t)W * 4; Pic a(line * H), b(line * H), low, high; const int T = TILE / 2;
        auto take = [&](float t, float sweep, Pic& to) {
            pass(glowTo, light, gw, gh, t, nullptr, 0, {}, w, h); pass(rt, ps, W, H, t, glow, sweep, {}, w, h); ctx->CopyResource(cpu, tx);
            D3D11_MAPPED_SUBRESOURCE m; ok(ctx->Map(cpu, 0, D3D11_MAP_READ, 0, &m)); for (UINT y = 0; y < H; y++) memcpy(&to[y * line], (BYTE*)m.pData + (size_t)y * m.RowPitch, line); ctx->Unmap(cpu, 0);
        };
        auto differ = [&](const Pic& p, const Pic& q, std::vector<BYTE>& worst) {
            for (UINT y = 0; y < H; y++) for (int x = 0; x < cols; x++) { const BYTE *i = &p[y * line] + x * T * 4, *j = &q[y * line] + x * T * 4; int n = (int)std::min<size_t>(T * 4, line - std::min(line, (size_t)x * T * 4)); BYTE v = worst[y / T * cols + x]; for (int k = 0; k < n; k++) v = std::max<BYTE>(v, i[k] > j[k] ? i[k] - j[k] : j[k] - i[k]); worst[y / T * cols + x] = v; }
        };
        std::vector<BYTE> two(N), four(N), ever(N), sweep(N); 
        for (int i = 0; i < 40; i++) { float t = 5 + i * 37.7f + i * i * 4.13f;
            take(t, 1, a); if (low.empty()) { low = high = a; take(t, 2, b); differ(a, b, sweep); }
            for (int k : {2, 4}) { take(t + k / 48.f, 1, b); differ(a, b, k == 2 ? two : four); }
            for (size_t i = 0; i < a.size(); i++) { low[i] = std::min(low[i], a[i]); high[i] = std::max(high[i], a[i]); }
        }
        differ(low, high, ever); std::vector<BYTE> own(N); for (size_t i = 0; i < N; i++) own[i] = ever[i] <= 2 ? 0 : four[i] <= 2 ? 4 : two[i] <= 2 ? 2 : 1;
        often = own; auto rank = [](BYTE v) { return v ? 5 - v : 0; };        // 0 still, 1 every 4th, 3 every 2nd, 4 always
        for (int y = 0; y < rows; y++) for (int x = 0; x < cols; x++) for (int j = -1; j < 2; j++) for (int i = -1; i < 2; i++) if (x + i >= 0 && x + i < cols && y + j >= 0 && y + j < rows) {      // the light may come a little further than it did at those moments
            BYTE n = own[(y + j) * cols + x + i], soft = n == 1 ? 2 : n ? 4 : 0; BYTE& me = often[y * cols + x]; if (rank(soft) > rank(me)) me = soft; }
        shine.assign(sweep.begin(), sweep.end()); mask.assign(N, 0); before.assign(N, 0);
    }
    Rects join(const std::vector<BYTE>& m, UINT w, UINT h) const {            // the marked tiles, as few rectangles
        Rects out; std::vector<int> open, next;
        for (int y = 0; y < rows; y++) { next.clear();
            for (int x = 0; x < cols;) { if (!m[y * cols + x]) { x++; continue; } int e = x; while (e < cols && m[y * cols + e]) e++;
                LONG l = x * TILE, r = std::min<LONG>(e * TILE, w), b = std::min<LONG>((y + 1) * TILE, h); int found = -1; for (int i : open) if (out[i].left == l && out[i].right == r) found = i;
                if (found < 0) { found = (int)out.size(); out.push_back({l, y * TILE, r, b}); } out[found].bottom = b; next.push_back(found); x = e; }
            open = next; }
        return out;
    }
    void mark(UINT n, double t) {
        float at = (float)std::fmod(t / 9, 1.) * 2300 - 350, half = TILE * .5f * 1280 * kx / (cols * TILE) * 1.55f;       // where the light over the slabs is, as in wave.hlsl
        for (int y = 0; y < rows; y++) for (int x = 0; x < cols; x++) {
            size_t i = (size_t)y * cols + x; int c = often[i];
            if (float s = shine[i]; s > 1 && c != 1) {
                float px = (.5f + ((x + .5f) / cols - .5f) * kx) * 1280, py = (.5f + ((y + .5f) / rows - .5f) * ky) * 800, off = std::max(0.f, std::abs(px + py * .55f - at) - half) / 95;
                if (s * std::exp(-off * off) > .5f) { int k = s <= 10 ? 4 : s <= 20 ? 2 : 1; c = c ? std::min(c, k) : k; }
            }
            mask[i] = c == 1 || (c == 2 && n % 2) || (c == 4 && n % 4 == 0);
        }
    }
    // Brings the older of two buffers up to date: takes what the newer one has, and draws what changes now, which it returns.
    Rects frame(ID3D11Texture2D* old, ID3D11RenderTargetView* to, ID3D11Texture2D* newer, UINT w, UINT h, UINT n, double t) {
        before.swap(mask); if (n < 2) { mask.assign(mask.size(), 1); draw(to, w, h, (float)t); return {}; }
        if (moving) { mark(n, t); auto some = join(mask, w, h); pass(glowTo, light, gw, gh, (float)t, nullptr, 0, some, w, h); pass(to, ps, w, h, (float)t, glow, 0, {}, w, h); mask.assign(mask.size(), 1); return {{0, 0, (LONG)w, (LONG)h}}; }       // every pixel changes, but not the costly ribbons
        mark(n, t); std::vector<BYTE> missed(mask.size()); for (size_t i = 0; i < missed.size(); i++) missed[i] = before[i] && !mask[i];
        for (auto& r : join(missed, w, h)) { D3D11_BOX b{(UINT)r.left, (UINT)r.top, 0, (UINT)r.right, (UINT)r.bottom, 1}; ctx->CopySubresourceRegion(old, 0, r.left, r.top, 0, newer, 0, &b); }
        Rects now = join(mask, w, h); if (now.size() > MOST || now.empty()) { mask.assign(mask.size(), 1); now = {{0, 0, (LONG)w, (LONG)h}}; } draw(to, w, h, (float)t, now); return now;
    }
};

static void shot(float t, const wchar_t* path, UINT W, UINT H, const Tint& hue = {}, double phase = 0) {
    Renderer r; r.init(); r.dye(hue, phase);
    D3D11_TEXTURE2D_DESC d{W, H, 1, 1, DXGI_FORMAT_B8G8R8A8_UNORM, {1, 0}, D3D11_USAGE_DEFAULT, D3D11_BIND_RENDER_TARGET, 0, 0};
    Com<ID3D11Texture2D> tx, cpu; ok(r.dev->CreateTexture2D(&d, nullptr, &tx)); Com<ID3D11RenderTargetView> rt; ok(r.dev->CreateRenderTargetView(tx, nullptr, &rt));
    r.draw(rt, W, H, t);
    d.Usage = D3D11_USAGE_STAGING; d.BindFlags = 0; d.CPUAccessFlags = D3D11_CPU_ACCESS_READ; ok(r.dev->CreateTexture2D(&d, nullptr, &cpu));
    r.ctx->CopyResource(cpu, tx); D3D11_MAPPED_SUBRESOURCE m; ok(r.ctx->Map(cpu, 0, D3D11_MAP_READ, 0, &m));
    Com<IWICBitmap> bmp; ok(r.wic->CreateBitmapFromMemory(W, H, GUID_WICPixelFormat32bppBGR, m.RowPitch, m.RowPitch * H, (BYTE*)m.pData, &bmp));
    Com<IWICStream> st; ok(r.wic->CreateStream(&st)); ok(st->InitializeFromFilename(path, GENERIC_WRITE));
    Com<IWICBitmapEncoder> e; ok(r.wic->CreateEncoder(GUID_ContainerFormatPng, nullptr, &e)); ok(e->Initialize(st, WICBitmapEncoderNoCache));
    Com<IWICBitmapFrameEncode> f; ok(e->CreateNewFrame(&f, nullptr)); ok(f->Initialize(nullptr)); ok(f->WriteSource(bmp, nullptr)); ok(f->Commit()); ok(e->Commit());
}

bool saveStill(const std::wstring& path) { try { shot(START, path.c_str(), 2560, 1600, tint()); return true; } catch (Failed) { return false; } }

// Draws n frames piece by piece, as on the screen, and compares each 10th with one drawn whole.
static void steps(double t, int n) {
    const UINT W = 2560, H = 1600; Renderer r; r.init(); r.dye(tint(), .3); LARGE_INTEGER hz, a, b; QueryPerformanceFrequency(&hz); QueryPerformanceCounter(&a); r.plan(W, H); QueryPerformanceCounter(&b); printf("plan %.0f ms\n", (b.QuadPart - a.QuadPart) * 1000. / hz.QuadPart);
    D3D11_TEXTURE2D_DESC d{W, H, 1, 1, DXGI_FORMAT_B8G8R8A8_UNORM, {1, 0}, D3D11_USAGE_DEFAULT, D3D11_BIND_RENDER_TARGET, 0, 0}; Com<ID3D11Texture2D> two[2], screen, whole, cpu[2]; Com<ID3D11RenderTargetView> rt[2], wt;
    for (int i = 0; i < 2; i++) { ok(r.dev->CreateTexture2D(&d, nullptr, &two[i])); ok(r.dev->CreateRenderTargetView(two[i], nullptr, &rt[i])); } ok(r.dev->CreateTexture2D(&d, nullptr, &screen)); ok(r.dev->CreateTexture2D(&d, nullptr, &whole)); ok(r.dev->CreateRenderTargetView(whole, nullptr, &wt));
    d.Usage = D3D11_USAGE_STAGING; d.BindFlags = 0; d.CPUAccessFlags = D3D11_CPU_ACCESS_READ; for (auto& c : cpu) ok(r.dev->CreateTexture2D(&d, nullptr, &c)); double area = 0, rects = 0; int worst = 0; double over = 0, seen = 0;
    for (int i = 0; i < n; i++, t += 1 / 48.) {
        auto o = r.frame(two[i % 2], rt[i % 2], two[1 - i % 2], W, H, i, t);
        if (o.empty()) r.ctx->CopyResource(screen, two[i % 2]); else { rects += o.size(); for (auto& q : o) { area += (double)(q.right - q.left) * (q.bottom - q.top); D3D11_BOX x{(UINT)q.left, (UINT)q.top, 0, (UINT)q.right, (UINT)q.bottom, 1}; r.ctx->CopySubresourceRegion(screen, 0, q.left, q.top, 0, two[i % 2], 0, &x); } }
        if (i % 10 != 7 && i % 10 != 4) continue;
        r.draw(wt, W, H, (float)t); r.ctx->CopyResource(cpu[0], i % 20 == 4 ? two[i % 2].p : screen.p); r.ctx->CopyResource(cpu[1], whole); D3D11_MAPPED_SUBRESOURCE m[2]; for (int k = 0; k < 2; k++) ok(r.ctx->Map(cpu[k], 0, D3D11_MAP_READ, 0, &m[k]));
        for (UINT y = 0; y < H; y++) { BYTE *p = (BYTE*)m[0].pData + y * m[0].RowPitch, *q = (BYTE*)m[1].pData + y * m[1].RowPitch; for (UINT x = 0; x < W * 4; x++) { int v = std::abs(p[x] - q[x]); worst = std::max(worst, v); over += v > 3; } } seen += W * 4. * H; for (int k = 0; k < 2; k++) r.ctx->Unmap(cpu[k], 0);
    }
    printf("drawn %.0f %% of the picture in %.0f pieces; largest difference %d of 255, above 3: %.4f %%\n", area / (n - 2) / W / H * 100, rects / (n - 2), worst, over / seen * 100);
}

// Draws until told to stop. Waiting here never holds up the window's own thread, which matters
// because Explorer shares input handling with that one.
// at: the screens, from the window's corner. With several the picture is drawn once, large enough for the
// largest and with all that any of them shows, and each shows the middle of it as a screen of its own would.
static void paint(HWND wnd, std::vector<RECT> at) {
    float z = 0, kx = 0, ky = 0; auto fill = [](const RECT& r) { return std::max((r.right - r.left) / 1280.f, (r.bottom - r.top) / 800.f); };
    for (auto& r : at) { float f = fill(r); z = std::max(z, f); kx = std::max(kx, (r.right - r.left) / f); ky = std::max(ky, (r.bottom - r.top) / f); } const UINT w = (UINT)std::lround(kx * z), h = (UINT)std::lround(ky * z);
    CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    LARGE_INTEGER hz, last, now; QueryPerformanceFrequency(&hz);
    static double t = START, phase = 0;          // carries on after a restart
    while (!stop) {
        try {
            Renderer r; r.init();
            Com<IDXGIDevice1> dx; ok(r.dev->QueryInterface(IID_IDXGIDevice1, (void**)&dx)); ok(dx->SetMaximumFrameLatency(1));
            Com<IDXGIAdapter> ad; ok(dx->GetAdapter(&ad)); Com<IDXGIFactory2> fac; ok(ad->GetParent(IID_IDXGIFactory2, (void**)&fac));
            DXGI_SWAP_CHAIN_DESC1 d{}; d.Width = w; d.Height = h; d.Format = DXGI_FORMAT_B8G8R8A8_UNORM; d.SampleDesc.Count = 1;
            d.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT; d.BufferCount = 2; d.SwapEffect = DXGI_SWAP_EFFECT_FLIP_DISCARD; d.AlphaMode = DXGI_ALPHA_MODE_IGNORE;
            d.SwapEffect = DXGI_SWAP_EFFECT_FLIP_SEQUENTIAL; d.Scaling = DXGI_SCALING_STRETCH;
            // Shown through DirectComposition, inside a layered child of the desktop.
            Com<IDXGISwapChain1> sc; ok(fac->CreateSwapChainForComposition(r.dev, &d, nullptr, &sc));
            Com<IDCompositionDevice> dc; Com<IDCompositionTarget> target; Com<IDCompositionVisual> visual;
            ok(DCompositionCreateDevice(dx, IID_PPV_ARGS(&dc.p))); ok(dc->CreateTargetForHwnd(wnd, TRUE, &target)); ok(dc->CreateVisual(&visual));
            if (at.size() == 1) ok(visual->SetContent(sc));
            else for (auto& r : at) {
                Com<IDCompositionVisual> frame, page; ok(dc->CreateVisual(&frame)); ok(dc->CreateVisual(&page)); float W = (float)(r.right - r.left), H = (float)(r.bottom - r.top), k = fill(r) / z;
                ok(page->SetContent(sc)); ok(page->SetTransform(D2D_MATRIX_3X2_F{{{k, 0, 0, k, (W - w * k) / 2, (H - h * k) / 2}}})); if (k != 1) ok(page->SetBitmapInterpolationMode(DCOMPOSITION_BITMAP_INTERPOLATION_MODE_LINEAR));
                ok(frame->SetOffsetX((float)r.left)); ok(frame->SetOffsetY((float)r.top)); ok(frame->SetClip(D2D_RECT_F{0, 0, W, H})); ok(frame->AddVisual(page, FALSE, nullptr)); ok(visual->AddVisual(frame, FALSE, nullptr));
            }
            ok(target->SetRoot(visual)); ok(dc->Commit());
            Com<ID3D11Texture2D> buf[2]; for (int i = 0; i < 2; i++) ok(sc->GetBuffer(i, IID_ID3D11Texture2D, (void**)&buf[i]));       // the one to draw in and the one on the screen: they change places by themselves
            Com<ID3D11RenderTargetView> rt; ok(r.dev->CreateRenderTargetView(buf[0], nullptr, &rt)); r.plan(w, h);
            QueryPerformanceCounter(&last); UINT n = 0; Tint hue; int seen = 0;
            while (!stop) {
                if (t > 30000 || (resting && t > 7200)) { t = START; n = 0; }     // keeps the shader's sums exact; best done unseen
                if (int v = tintVersion; v != seen) { seen = v; hue = tint(); r.dye(hue, phase); n = 0; }      // all of it anew
                if (resting && n > 1) { Sleep(120); QueryPerformanceCounter(&last); continue; }
                QueryPerformanceCounter(&now); double dt = (now.QuadPart - last.QuadPart) / (double)hz.QuadPart; last = now;
                t += std::min(dt, .1); if (r.moving) { phase = std::fmod(phase + std::min(dt, .1) / tintPeriod(hue), 1.); r.dye(hue, phase); }
                auto only = r.frame(buf[0], rt, buf[1], w, h, n++, t); if (n > 4'000'000'000u) n = 4;
                r.ctx->Flush(); beat(saving ? 24 : 36);
                DXGI_PRESENT_PARAMETERS p{(UINT)only.size(), only.data(), nullptr, nullptr};
                HRESULT hr = sc->Present1(0, 0, &p);
                ok(hr); if (hr == DXGI_STATUS_OCCLUDED) Sleep(200);
            }
        } catch (Failed f) { fprintf(stderr, "graphics error %08lx\n", (unsigned long)f.hr); for (int i = 0; i < 20 && !stop; i++) Sleep(100); }
    }
    CoUninitialize();
}

struct Seen { std::vector<RECT> r; };
static BOOL CALLBACK each(HWND h, LPARAM lp) {
    if (!IsWindowVisible(h) || IsIconic(h)) return TRUE;
    wchar_t c[64]{}; GetClassNameW(h, c, 64);
    if (!wcscmp(c, L"Progman")) return FALSE;    // the rest is under the desktop
    LONG ex = GetWindowLongW(h, GWL_EXSTYLE);
    if (ex & (WS_EX_TRANSPARENT | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE) || !wcsncmp(c, L"Muelle", 6) || !wcsncmp(c, L"Rainmeter", 9) || !GetWindowTextLengthW(h)) return TRUE;
    DWORD cloaked = 0; DwmGetWindowAttribute(h, DWMWA_CLOAKED, &cloaked, sizeof cloaked); if (cloaked) return TRUE;
    BYTE a = 255; COLORREF k; DWORD fl = 0; if (ex & WS_EX_LAYERED && GetLayeredWindowAttributes(h, &k, &a, &fl) && fl & LWA_ALPHA && a < 250) return TRUE;
    RECT r; if (SUCCEEDED(DwmGetWindowAttribute(h, DWMWA_EXTENDED_FRAME_BOUNDS, &r, sizeof r))) ((Seen*)lp)->r.push_back(r);
    return TRUE;
}
// Which screens the windows cover, asked by every part several times a second.
static bool covers(const RECT* screen) {
    static const bool trying = GetEnvironmentVariableW(L"MACUI_MAN", nullptr, 0) > 0; if (trying) return false;        // with screens that are not there everything keeps moving
    static std::mutex one; static ULONGLONG at = 0; static std::vector<std::pair<RECT, bool>> was; std::lock_guard g(one); ULONGLONG t = GetTickCount64();
    if (t - at >= 100) {
        at = t; was.clear(); Seen s; EnumWindows(each, (LPARAM)&s);
        for (auto& m : screens()) {
            int hit = 0, all = 0, w = m.right - m.left, h = m.bottom - m.top;
            for (int y = 0; y < 12; y++) for (int x = 0; x < 20; x++) {
                POINT p{m.left + w * (2 * x + 1) / 40, m.top + h / 20 + h * 8 / 10 * (2 * y + 1) / 24}; all++;      // between the menu bar and the dock
                for (auto& r : s.r) if (PtInRect(&r, p)) { hit++; break; }
            }
            was.push_back({m, hit >= all * 93 / 100});
        }
    }
    for (auto& i : was) if (screen ? EqualRect(&i.first, screen) && i.second : !i.second) return screen != nullptr; return !screen;
}
bool covered() { return covers(nullptr); }
bool covered(const RECT& screen) { return covers(&screen); }
static bool ourWallpaper() {
    wchar_t p[600]{}; DWORD n = sizeof p;
    return !RegGetValueW(HKEY_CURRENT_USER, L"Control Panel\\Desktop", L"WallPaper", RRF_RT_REG_SZ, nullptr, p, &n) && wcsstr(p, WALL);
}
static std::atomic<bool> dark{false};          // the screen is off
static ULONG CALLBACK screen(PVOID, ULONG what, PVOID s) { if (what == PBT_POWERSETTINGCHANGE && s) dark = ((POWERBROADCAST_SETTING*)s)->Data[0] == 0; return 0; }
bool locked() { if (dark) return true; HDESK d = OpenInputDesktop(0, FALSE, DESKTOP_READOBJECTS); if (!d) return true; CloseDesktop(d); return false; }

static HWND wnd, icons; static std::thread painter; static int W, H; static std::vector<RECT> shownOn;
static void end() { stop = true; if (painter.joinable()) painter.join(); stop = false; if (wnd) { HWND x = wnd; wnd = nullptr; DestroyWindow(x); } }
static LRESULT CALLBACK proc(HWND h, UINT m, WPARAM w, LPARAM l) {
    if (m == WM_ERASEBKGND) return 1;
    if (m == WM_PAINT) { ValidateRect(h, nullptr); return 0; }
    return DefWindowProcW(h, m, w, l);
}
static void tend() {
    SYSTEM_POWER_STATUS p{}; GetSystemPowerStatus(&p);
    LASTINPUTINFO in{sizeof in, 0}; GetLastInputInfo(&in);
    saving = p.ACLineStatus == 0 || GetTickCount() - in.dwTime > 120000;      // on battery, or nobody is there to look closely
    if (wnd && !IsWindow(wnd)) { wnd = nullptr; end(); }                 // Explorer was restarted
    HWND desk = FindWindowW(L"Progman", nullptr), view = desk ? FindWindowExW(desk, nullptr, L"SHELLDLL_DefView", nullptr) : nullptr;
    // Ask the desktop to put its picture in a layer of its own (WorkerW), under the icons'
    // window; until then the icons' window paints the picture and would hide the waves.
    if (view && ourWallpaper() && !FindWindowExW(desk, nullptr, L"WorkerW", nullptr)) {
        DWORD_PTR x; SendMessageTimeoutW(desk, 0x052C, 0xD, 1, SMTO_NORMAL, 1000, &x);
        view = FindWindowExW(desk, nullptr, L"SHELLDLL_DefView", nullptr);
    }
    if (!view || !ourWallpaper()) { if (wnd) end(); return; }
    RECT r; GetClientRect(desk, &r);
    // The desktop is one window over all screens, and on each of them there is a picture of its own.
    std::vector<RECT> on = screens(); POINT o{}; ClientToScreen(desk, &o); for (auto& s : on) OffsetRect(&s, -o.x, -o.y);
    if (wnd && (r.right != W || r.bottom != H || view != icons || on.size() != shownOn.size() || memcmp(on.data(), shownOn.data(), on.size() * sizeof(RECT)))) end();
    if (!wnd) {
        W = r.right; H = r.bottom; shownOn = on; if (on.size() == 1) on[0] = {0, 0, W, H}; icons = view; if (W < 200 || H < 200) return;
        wnd = CreateWindowExW(WS_EX_LAYERED | WS_EX_TRANSPARENT | WS_EX_NOACTIVATE, L"MacUIWave", L"", WS_CHILD | WS_DISABLED, 0, 0, W, H, desk, nullptr, GetModuleHandleW(nullptr), nullptr);
        if (!wnd) return;
        SetLayeredWindowAttributes(wnd, 0, 255, LWA_ALPHA);
        SetWindowPos(wnd, view, 0, 0, W, H, SWP_NOACTIVATE | SWP_SHOWWINDOW);
        resting = false; painter = std::thread(paint, wnd, on);
    }
    if (GetWindow(view, GW_HWNDNEXT) != wnd) SetWindowPos(wnd, view, 0, 0, 0, 0, SWP_NOACTIVATE | SWP_NOMOVE | SWP_NOSIZE);
    BOOL moves = TRUE; SystemParametersInfoW(SPI_GETCLIENTAREAANIMATION, 0, &moves, 0);
    resting = !moves || p.SystemStatusFlag || locked() || covered();
}

int main() {
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    wchar_t me[MAX_PATH]; GetModuleFileNameW(nullptr, me, MAX_PATH); folder = me; folder.resize(folder.find_last_of(L'\\') + 1);
    tintLoad(); int n; wchar_t** a = CommandLineToArgvW(GetCommandLineW(), &n);
    (void)CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    if ((n == 4 || n == 6) && !wcscmp(a[1], L"--shot")) { try { shot((float)_wtof(a[2]), a[3], n == 6 ? _wtoi(a[4]) : 2560, n == 6 ? _wtoi(a[5]) : 1600); return 0; } catch (Failed f) { fprintf(stderr, "error %08lx\n", (unsigned long)f.hr); return 1; } }
    if ((n == 3 || n == 5) && !wcscmp(a[1], L"--still")) { try { shot(n == 5 ? (float)_wtof(a[3]) : START, a[2], 2560, 1600, tint(), n == 5 ? _wtof(a[4]) : 0); return 0; } catch (Failed f) { return 1; } }
    if (n == 3 && !wcscmp(a[1], L"--seek")) return seek(_wtof(a[2]));
    if (n == 10 && !wcscmp(a[1], L"--live")) { liveShot(a[2], a[3], (float)_wtof(a[4]), (float)_wtof(a[5]), (float)_wtof(a[6]), (float)_wtof(a[7]), _wtoi(a[8]), _wtoi(a[9])); return 0; }
    if (n == 7 && !wcscmp(a[1], L"--rings")) { ringsShot(a[2], (float)_wtof(a[3]), (float)_wtof(a[4]), (float)_wtof(a[5]), (float)_wtof(a[6])); return 0; }
    if (n == 2 && !wcscmp(a[1], L"--menu")) {
        HWND d = FindWindowExW(HWND_MESSAGE, nullptr, L"MacUIDesk", nullptr); DWORD pid = 0; if (!d) return 1;
        GetWindowThreadProcessId(d, &pid); AllowSetForegroundWindow(pid); return PostMessageW(d, WM_APP + 1, 1, 0) ? 0 : 1;
    }
    if (n == 4 && !wcscmp(a[1], L"--steps")) { try { steps(_wtof(a[2]), _wtoi(a[3])); return 0; } catch (Failed f) { fprintf(stderr, "error %08lx\n", (unsigned long)f.hr); return 1; } }
    HANDLE quit = CreateEventW(nullptr, TRUE, FALSE, L"MacUIWaveQuit");
    if (n == 2 && !wcscmp(a[1], L"--quit")) { SetEvent(quit); return 0; }
    CreateMutexW(nullptr, FALSE, L"MacUIWave"); if (GetLastError() == ERROR_ALREADY_EXISTS) return 0;
    ResetEvent(quit);
    std::thread(media).detach(); std::thread(keepDrawing).detach(); std::thread(overlay).detach(); std::thread(pills).detach(); std::thread(rings).detach(); std::thread(live).detach(); std::thread(desk).detach(); std::thread(twins).detach();
    static const GUID display{0x6fe69556, 0x704a, 0x47a0, {0x8f, 0x24, 0xc2, 0x8d, 0x93, 0x6f, 0xda, 0x47}}; struct { ULONG(CALLBACK* call)(PVOID, ULONG, PVOID); PVOID with; } tell{screen, nullptr}; HPOWERNOTIFY told = nullptr;
    PowerSettingRegisterNotification(&display, 2 /* by calling a function */, (HANDLE)&tell, &told);
    WNDCLASSW c{}; c.lpfnWndProc = proc; c.hInstance = GetModuleHandleW(nullptr); c.lpszClassName = L"MacUIWave"; RegisterClassW(&c);
    for (;;) {
        tend();
        ULONGLONG next = GetTickCount64() + 300;
        for (;;) {
            ULONGLONG now = GetTickCount64(); if (now >= next) break;
            if (MsgWaitForMultipleObjects(1, &quit, FALSE, (DWORD)(next - now), QS_ALLINPUT) == WAIT_OBJECT_0) { mirrorLeave(); startBack(); end(); TerminateProcess(GetCurrentProcess(), 0); }
            MSG m; while (PeekMessageW(&m, nullptr, 0, 0, PM_REMOVE)) { TranslateMessage(&m); DispatchMessageW(&m); }
        }
    }
}
