// Animates the light waves of the GitHub wallpaper, behind the desktop icons.
//   wave.exe                    run (one copy), using back.png, front.png and wave.hlsl beside it
//   wave.exe --shot T out.png   save the frame at T seconds, for the still wallpaper
//   wave.exe --quit             end the running copy
//   wave.exe --menu             open the widgets' menu at the mouse
//   wave.exe --seek P           move the playing track to P percent
// It also feeds the music widget (media.cpp) and draws its moving parts (overlay.cpp); sound and brightness sliders (pills.cpp), and the user's own widgets with their menu (desk.cpp).
// It rests (keeping the last frame) while apps cover the desktop, the PC is locked or saving
// energy, or animations are off in Windows, and hides while another wallpaper is set.
#define UNICODE
#define NOMINMAX
#include <windows.h>
#include <d3d11.h>
#include <d3dcompiler.h>
#include <dcomp.h>
#include <dwmapi.h>
#include <dxgi1_3.h>
#include <wincodec.h>
#include <atomic>
#include <cmath>
#include <string>
#include <thread>
#include <vector>

void media(); int seek(double percent);          // media.cpp
void overlay(); void pills();                    // overlay.cpp, pills.cpp
void desk();                                     // desk.cpp, kinds.cpp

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

struct Renderer {
    Com<ID3D11Device> dev; Com<ID3D11DeviceContext> ctx; Com<ID3D11VertexShader> vs; Com<ID3D11PixelShader> ps, light;
    Com<ID3D11Buffer> cb; Com<ID3D11SamplerState> smp; Com<ID3D11ShaderResourceView> tex[2], glow; Com<ID3D11RenderTargetView> glowTo; UINT gw = 0, gh = 0;
    Com<IWICImagingFactory> wic;

    void init() {
        ok(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_IWICImagingFactory, (void**)&wic));
        ok(D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, D3D11_CREATE_DEVICE_BGRA_SUPPORT, nullptr, 0, D3D11_SDK_VERSION, &dev, nullptr, &ctx));
        Com<ID3DBlob> v, p, l;
        ok(compile("vs", "vs_5_0", &v)); ok(compile("ps", "ps_5_0", &p)); ok(compile("light", "ps_5_0", &l));
        ok(dev->CreateVertexShader(v->GetBufferPointer(), v->GetBufferSize(), nullptr, &vs));
        ok(dev->CreatePixelShader(p->GetBufferPointer(), p->GetBufferSize(), nullptr, &ps));
        ok(dev->CreatePixelShader(l->GetBufferPointer(), l->GetBufferSize(), nullptr, &light));
        D3D11_BUFFER_DESC b{16, D3D11_USAGE_DEFAULT, D3D11_BIND_CONSTANT_BUFFER, 0, 0, 0}; ok(dev->CreateBuffer(&b, nullptr, &cb));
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
    void draw(ID3D11RenderTargetView* to, UINT w, UINT h, float t) {
        if (gw != w / 2 || gh != h / 2) {
            gw = w / 2; gh = h / 2; Com<ID3D11Texture2D> tx;
            D3D11_TEXTURE2D_DESC d{gw, gh, 1, 1, DXGI_FORMAT_R11G11B10_FLOAT, {1, 0}, D3D11_USAGE_DEFAULT, D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE, 0, 0};
            ok(dev->CreateTexture2D(&d, nullptr, &tx)); ok(dev->CreateRenderTargetView(tx, nullptr, &glowTo)); ok(dev->CreateShaderResourceView(tx, nullptr, &glow));
        }
        pass(glowTo, light, gw, gh, t, nullptr); pass(to, ps, w, h, t, glow);
    }
    void pass(ID3D11RenderTargetView* to, ID3D11PixelShader* ps, UINT w, UINT h, float t, ID3D11ShaderResourceView* extra) {
        float c[4] = {(float)w, (float)h, t, 0}; ctx->UpdateSubresource(cb, 0, nullptr, c, 0, 0);
        D3D11_VIEWPORT vp{0, 0, (float)w, (float)h, 0, 1}; ctx->RSSetViewports(1, &vp);
        ctx->OMSetRenderTargets(1, &to, nullptr); ctx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        ctx->VSSetShader(vs, nullptr, 0); ctx->PSSetShader(ps, nullptr, 0);
        ID3D11Buffer* bufs[]{cb.p}; ID3D11ShaderResourceView* v[]{tex[0].p, tex[1].p, extra}; ID3D11SamplerState* sm[]{smp.p};
        ctx->PSSetConstantBuffers(0, 1, bufs); ctx->PSSetShaderResources(0, 3, v); ctx->PSSetSamplers(0, 1, sm); ctx->Draw(3, 0);
        v[2] = nullptr; ctx->PSSetShaderResources(2, 1, v + 2);
    }
};

static void shot(float t, const wchar_t* path, UINT W, UINT H) {
    Renderer r; r.init();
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

// Draws until told to stop. Waiting here never holds up the window's own thread, which matters
// because Explorer shares input handling with that one.
static void paint(HWND wnd, UINT w, UINT h) {
    CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    LARGE_INTEGER hz, last, now; QueryPerformanceFrequency(&hz);
    static double t = START;                     // carries on after a restart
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
            ok(visual->SetContent(sc)); ok(target->SetRoot(visual)); ok(dc->Commit());
            DEVMODEW mode{}; mode.dmSize = sizeof mode; EnumDisplaySettingsW(nullptr, ENUM_CURRENT_SETTINGS, &mode);
            double rate = mode.dmDisplayFrequency > 1 ? mode.dmDisplayFrequency : 60;
            QueryPerformanceCounter(&last); bool first = true;
            while (!stop) {
                if (t > 30000 || (resting && t > 7200)) t = START;     // keeps the shader's sums exact; best done unseen
                if (resting && !first) { Sleep(120); QueryPerformanceCounter(&last); continue; }
                Com<ID3D11Texture2D> buf; ok(sc->GetBuffer(0, IID_ID3D11Texture2D, (void**)&buf));
                Com<ID3D11RenderTargetView> rt; ok(r.dev->CreateRenderTargetView(buf, nullptr, &rt));
                QueryPerformanceCounter(&now); double dt = (now.QuadPart - last.QuadPart) / (double)hz.QuadPart; last = now;
                t += std::min(dt, .1);
                r.draw(rt, w, h, (float)t);
                // An even share of the screen's refreshes: about 48 a second, or 30 on battery.
                HRESULT hr = sc->Present((UINT)std::min(4., std::max(1., std::round(rate / (saving ? 30 : 48)))), 0);
                ok(hr); if (hr == DXGI_STATUS_OCCLUDED) Sleep(200);
                first = false;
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
bool covered(int w, int h) {
    Seen s; EnumWindows(each, (LPARAM)&s); int hit = 0, all = 0;
    for (int y = 0; y < 12; y++) for (int x = 0; x < 20; x++) {
        POINT p{w * (2 * x + 1) / 40, h / 20 + h * 8 / 10 * (2 * y + 1) / 24}; all++;      // between the menu bar and the dock
        for (auto& r : s.r) if (PtInRect(&r, p)) { hit++; break; }
    }
    return hit >= all * 93 / 100;
}
static bool ourWallpaper() {
    wchar_t p[600]{}; DWORD n = sizeof p;
    return !RegGetValueW(HKEY_CURRENT_USER, L"Control Panel\\Desktop", L"WallPaper", RRF_RT_REG_SZ, nullptr, p, &n) && wcsstr(p, WALL);
}
bool locked() { HDESK d = OpenInputDesktop(0, FALSE, DESKTOP_READOBJECTS); if (!d) return true; CloseDesktop(d); return false; }

static HWND wnd, icons; static std::thread painter; static int W, H;
static void end() { stop = true; if (painter.joinable()) painter.join(); stop = false; if (wnd) { HWND x = wnd; wnd = nullptr; DestroyWindow(x); } }
static LRESULT CALLBACK proc(HWND h, UINT m, WPARAM w, LPARAM l) {
    if (m == WM_ERASEBKGND) return 1;
    if (m == WM_PAINT) { ValidateRect(h, nullptr); return 0; }
    return DefWindowProcW(h, m, w, l);
}
static void tend() {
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
    if (wnd && (r.right != W || r.bottom != H || view != icons)) end();
    if (!wnd) {
        W = r.right; H = r.bottom; icons = view; if (W < 200 || H < 200) return;
        wnd = CreateWindowExW(WS_EX_LAYERED | WS_EX_TRANSPARENT | WS_EX_NOACTIVATE, L"MacUIWave", L"", WS_CHILD | WS_DISABLED, 0, 0, W, H, desk, nullptr, GetModuleHandleW(nullptr), nullptr);
        if (!wnd) return;
        SetLayeredWindowAttributes(wnd, 0, 255, LWA_ALPHA);
        SetWindowPos(wnd, view, 0, 0, W, H, SWP_NOACTIVATE | SWP_SHOWWINDOW);
        resting = false; painter = std::thread(paint, wnd, (UINT)W, (UINT)H);
    }
    if (GetWindow(view, GW_HWNDNEXT) != wnd) SetWindowPos(wnd, view, 0, 0, 0, 0, SWP_NOACTIVATE | SWP_NOMOVE | SWP_NOSIZE);
    SYSTEM_POWER_STATUS p{}; GetSystemPowerStatus(&p); BOOL moves = TRUE; SystemParametersInfoW(SPI_GETCLIENTAREAANIMATION, 0, &moves, 0);
    saving = p.ACLineStatus == 0;
    resting = !moves || p.SystemStatusFlag || locked() || covered(W, H);
}

int main() {
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    wchar_t me[MAX_PATH]; GetModuleFileNameW(nullptr, me, MAX_PATH); folder = me; folder.resize(folder.find_last_of(L'\\') + 1);
    int n; wchar_t** a = CommandLineToArgvW(GetCommandLineW(), &n);
    (void)CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    if ((n == 4 || n == 6) && !wcscmp(a[1], L"--shot")) { try { shot((float)_wtof(a[2]), a[3], n == 6 ? _wtoi(a[4]) : 2560, n == 6 ? _wtoi(a[5]) : 1600); return 0; } catch (Failed f) { fprintf(stderr, "error %08lx\n", (unsigned long)f.hr); return 1; } }
    if (n == 3 && !wcscmp(a[1], L"--seek")) return seek(_wtof(a[2]));
    if (n == 2 && !wcscmp(a[1], L"--menu")) {
        HWND d = FindWindowExW(HWND_MESSAGE, nullptr, L"MacUIDesk", nullptr); DWORD pid = 0; if (!d) return 1;
        GetWindowThreadProcessId(d, &pid); AllowSetForegroundWindow(pid); return PostMessageW(d, WM_APP + 1, 1, 0) ? 0 : 1;
    }
    HANDLE quit = CreateEventW(nullptr, TRUE, FALSE, L"MacUIWaveQuit");
    if (n == 2 && !wcscmp(a[1], L"--quit")) { SetEvent(quit); return 0; }
    CreateMutexW(nullptr, FALSE, L"MacUIWave"); if (GetLastError() == ERROR_ALREADY_EXISTS) return 0;
    ResetEvent(quit);
    std::thread(media).detach(); std::thread(overlay).detach(); std::thread(pills).detach(); std::thread(desk).detach();
    WNDCLASSW c{}; c.lpfnWndProc = proc; c.hInstance = GetModuleHandleW(nullptr); c.lpszClassName = L"MacUIWave"; RegisterClassW(&c);
    for (;;) {
        tend();
        ULONGLONG next = GetTickCount64() + 300;
        for (;;) {
            ULONGLONG now = GetTickCount64(); if (now >= next) break;
            if (MsgWaitForMultipleObjects(1, &quit, FALSE, (DWORD)(next - now), QS_ALLINPUT) == WAIT_OBJECT_0) { end(); TerminateProcess(GetCurrentProcess(), 0); }
            MSG m; while (PeekMessageW(&m, nullptr, 0, 0, PM_REMOVE)) { TranslateMessage(&m); DispatchMessageW(&m); }
        }
    }
}
