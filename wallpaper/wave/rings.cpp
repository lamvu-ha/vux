// The system tile of the Panel skin as a small machine: wheels with a mass of their own (processor,
// memory, disk, and the graphics and neural processors of a PC that has them) that its work drives, a dial that leans like a gyroscope, a steel ball in the hub and
// sparks. The wheels can be flicked with the mouse. A window that lies on the skin, as pills.cpp does.
#define WIN32_LEAN_AND_MEAN
#include <winsock2.h>
#include <ws2tcpip.h>
#undef WIN32_LEAN_AND_MEAN
#include "desk.h"
#include <d2d1_2.h>
#include <iphlpapi.h>
#include <windowsx.h>
#include <winioctl.h>
#include <deque>
#include <random>
#include "now.h"
extern std::atomic<bool> saving;
static const float LEFT = 208, TOP = 630, WIDE = 160, HIGH = 146, HUBX = 48, HUBY = 73, PI = 3.14159265f;     // in the units of Panel.ini; the hub, in the window
static float scale = 1;

// ---- what the PC is doing ----
// The graphics and neural processors, from where Task Manager has its figures: how long each part of them has run.
// The calls belong to Windows' driver kit, which is not at hand; a Windows without them shows neither.
struct Chips {
    struct Info { UINT h; LUID id; ULONG sources; BOOL precise; }; struct Enum3 { ULONGLONG filter; ULONG n; Info* p; }; struct Enum2 { ULONG n; Info* p; }; struct Ask { UINT h; int type; void* p; UINT size; };
    struct Stat { int type; LUID id; HANDLE process; union { BYTE raw[776]; ULONG n[4]; LONGLONG ran; } r; ULONG which, more; }; static_assert(sizeof(Stat) == 808);
    struct Chip { LUID id; bool neural; std::vector<LONGLONG> ran; }; std::vector<Chip> all; bool gpu = false, npu = false, lost = true; int wait = 0; double last = 0;
    static void* call(const char* n) { return (void*)GetProcAddress(GetModuleHandleW(L"gdi32.dll"), n); }
    void find() {
        static auto e3 = (LONG(WINAPI*)(Enum3*))call("D3DKMTEnumAdapters3"); static auto e2 = (LONG(WINAPI*)(Enum2*))call("D3DKMTEnumAdapters2"); static auto ask = (LONG(WINAPI*)(Ask*))call("D3DKMTQueryAdapterInfo"); static auto shut = (LONG(WINAPI*)(UINT*))call("D3DKMTCloseAdapter"); static auto stat = (LONG(WINAPI*)(Stat*))call("D3DKMTQueryStatistics");
        all.clear(); lost = false; Info a[34]{}; ULONG n = 0; if (Enum3 e{1, 34, a}; e3 && e3(&e) >= 0) n = e.n; else if (Enum2 f{34, a}; e2 && e2(&f) >= 0) n = f.n;
        for (ULONG i = 0; i < n && i < 34; i++) { UINT is = 0; Ask k{a[i].h, 15, &is, sizeof is}; Stat s{}; s.id = a[i].id; const UINT draws = 1, made = 4, indirect = 64, neural = 0x800; if (ask && ask(&k) >= 0 && is & draws && !(is & (made | indirect)) && stat && stat(&s) >= 0) all.push_back({a[i].id, (is & neural) != 0, std::vector<LONGLONG>(std::min(s.r.n[1], 64ul), -1)}); if (shut && a[i].h) shut(&a[i].h); }
        gpu = npu = false; for (auto& c : all) (c.neural ? npu : gpu) = true;
    }
    void read(float& g, float& n) {
        static auto stat = (LONG(WINAPI*)(Stat*))call("D3DKMTQueryStatistics"); if (lost && wait-- <= 0) { find(); wait = 15; } double t = clockNow(), dt = (t - last) * 1e7; last = t; float best[2]{};
        for (auto& c : all) for (size_t i = 0; i < c.ran.size(); i++) { Stat s{}; s.type = 5; s.id = c.id; s.which = (ULONG)i; if (stat(&s) < 0) { lost = true; continue; } if (c.ran[i] >= 0 && dt > 1e6) best[c.neural] = std::max(best[c.neural], std::clamp((float)((s.r.ran - c.ran[i]) / dt), 0.f, 1.f)); c.ran[i] = s.r.ran; }
        g += (best[0] - g) * .6f; n += (best[1] - n) * .6f;
    }
};
struct Load {
    Chips chips; float gpu = 0, npu = 0; Str link; wchar_t sign = 0; float cpu = 0, ram = 0, disk = 0, busy = 0; double in = 0, out = 0; ULONGLONG idle = 0, all = 0, got = 0, sent = 0; LONGLONG rest = 0, clock = 0; double last = 0; int turn = 0; bool first = true; NET_IFINDEX net = 0;
    void read() {
        double t = clockNow(), dt = t - last; last = t; auto n = [](FILETIME f) { return (ULONGLONG)f.dwHighDateTime << 32 | f.dwLowDateTime; };
        FILETIME a, b, c; if (GetSystemTimes(&a, &b, &c)) { ULONGLONG i = n(a), s = n(b) + n(c); if (!first && s > all) { float v = std::clamp(1 - (float)(i - idle) / (float)(s - all), 0.f, 1.f); cpu += (v - cpu) * .6f; } idle = i; all = s; }
        MEMORYSTATUSEX m{}; m.dwLength = sizeof m; if (GlobalMemoryStatusEx(&m)) ram = 1 - (float)((double)m.ullAvailPhys / (double)m.ullTotalPhys);
        if (turn % 60 == 0) { ULARGE_INTEGER left, size; if (GetDiskFreeSpaceExW(L"C:\\", nullptr, &size, &left) && size.QuadPart) disk = 1 - (float)((double)left.QuadPart / (double)size.QuadPart); }
        if (HANDLE h = CreateFileW(L"\\\\.\\C:", 0, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, 0, nullptr); h != INVALID_HANDLE_VALUE) { DISK_PERFORMANCE p{}; DWORD k; if (DeviceIoControl(h, IOCTL_DISK_PERFORMANCE, nullptr, 0, &p, sizeof p, &k, nullptr)) { LONGLONG q = p.QueryTime.QuadPart, r = p.IdleTime.QuadPart; if (!first && q > clock) busy = std::clamp(1 - (float)(r - rest) / (float)(q - clock), 0.f, 1.f); rest = r; clock = q; } CloseHandle(h); }
        if (turn % 10 == 0) { sockaddr_in far1{}; far1.sin_family = AF_INET; far1.sin_addr.s_addr = 0x08080808; DWORD i = 0; NET_IFINDEX was = net; net = GetBestInterfaceEx((sockaddr*)&far1, &i) == NO_ERROR ? i : 0; if (net != was) got = sent = 0; }
        MIB_IF_ROW2 r{}; r.InterfaceIndex = net; if (net && GetIfEntry2(&r) == NO_ERROR) { if (got && dt > .1) { in = r.InOctets >= got ? (r.InOctets - got) / dt : 0; out = r.OutOctets >= sent ? (r.OutOctets - sent) / dt : 0; } got = r.InOctets; sent = r.OutOctets; bool air = r.Type == IF_TYPE_IEEE80211, sim = r.Type == IF_TYPE_WWANPP || r.Type == IF_TYPE_WWANPP2; link = air ? L"Wi-Fi" : sim ? L"Di động" : r.Type == IF_TYPE_ETHERNET_CSMACD ? L"Mạng dây" : L"Mạng"; sign = air ? L'\xE701' : sim ? L'\xEC3B' : L'\xE839'; } else { in = out = 0; link = L"Mất mạng"; sign = L'\xEB5E'; }
        chips.read(gpu, npu);
        turn++; first = false;
    }
};

// ---- the machine ----
enum { CPU, GPU, RAM, NPU, DISK };
struct Wheel { int what; float r, wide, mass, deep; Col head, tail; float at = 0, speed = 0; Spring size; };             // at: where the bright end is, in turns
struct Spark { float x, y, vx, vy, life, full; Col c; };
struct Machine {
    std::vector<Wheel> w; int n = 0; Str link; wchar_t sign = 0; std::deque<float> gpu;
    Machine(bool gpu, bool npu) {
        std::vector<int> has{CPU}; if (gpu) has.push_back(GPU); has.push_back(RAM); if (npu) has.push_back(NPU); has.push_back(DISK); n = (int)has.size(); const float out = n == 3 ? 34 : n == 4 ? 35 : 36, in = n == 3 ? 14 : n == 4 ? 13 : 12, wide = n == 3 ? 1 : n == 4 ? .80f : .65f;
        const Col head[]{rgb(0xff5038), rgb(0xe08bff), rgb(0xfff04d), rgb(0xffc046), rgb(0x2ff3ff)}, tail[]{rgb(0xf0169a), rgb(0x6a2cff), rgb(0x17d36b), rgb(0xff5a1c), rgb(0x3a5bff)}; for (int i = 0; i < n; i++) { float k = i / (n - 1.f); w.push_back({has[i], out + (in - out) * k, wide, 1 - .55f * k, 3.2f - 6.4f * k, head[has[i]], tail[has[i]]}); }
    }
    Spring leanX, leanY; float ballX = 3, ballY = 0, ballVX = 0, ballVY = 0, ballTurn = 0, heat = 0, tick[60]{}, shown[2]{}, topCpu = .2f, topNet = 1e4f; std::vector<Spark> sparks; std::deque<float> cpu, net; double t = 0, sampled = 0; float owed = 0;
    int held = -1; float mouse[2]{}, reach = 0; bool hover = false; std::mt19937 dice{7}; float any() { return std::uniform_real_distribution<float>(0, 1)(dice); }
    D2D1_POINT_2F spot(const Wheel& q, float turn, float r) const { return {std::sin(turn * 2 * PI) * r, -std::cos(turn * 2 * PI) * r}; }
    void spark(int i, float at, float push) { if (sparks.size() > 70) return; auto p = spot(w[i], at, w[i].r); float a = at * 2 * PI, along = push * (.6f + .8f * any()), out = 4 + 10 * any(), life = .45f + .6f * any(); sparks.push_back({p.x, p.y, std::cos(a) * along + std::sin(a) * out, std::sin(a) * along - std::cos(a) * out, life, life, mix(w[i].tail, w[i].head, .35f + .65f * any())}); }
    void sample(const Load& l) { link = l.link; sign = l.sign; gpu.push_back(l.gpu); while (gpu.size() > 76) gpu.pop_front(); cpu.push_back(l.cpu); net.push_back((float)l.in); while (cpu.size() > 76) cpu.pop_front(); while (net.size() > 42) net.pop_front(); sampled = t; }
    void kick(int i, float v) { w[i].speed += v; leanX.v += (any() - .5f) * std::min(6.f, std::abs(v) * 2); leanY.v += (any() - .5f) * std::min(6.f, std::abs(v) * 2); for (int k = 0; k < 14; k++) spark(i, w[i].at - w[i].size.x * any(), (v > 0 ? 26.f : -26.f)); }
    bool calm() const { float v = std::abs(leanX.v) + std::abs(leanY.v); for (auto& q : w) v = std::max(v, std::abs(q.speed) * 2); return !hover && held < 0 && v < 2.4f; }        // slow enough for fewer pictures a second
    void step(const Load& l, float dt) {
        t += dt; float goal[]{l.cpu, l.gpu, l.ram, l.npu, l.disk}, own[]{.09f + 1.3f * l.cpu, -(.08f + 1.3f * l.gpu), .05f + .10f * l.ram, -(.06f + 1.4f * l.npu), .07f + 1.5f * l.busy};      // what drives each wheel
        for (int i = 0; i < n; i++) { auto& q = w[i]; if (held != i) { float pull = (own[q.what] - q.speed) * .75f; for (int j : {i - 1, i + 1}) if (j >= 0 && j < n && std::abs(w[j].speed) > 1.6f) pull += (w[j].speed - q.speed) * .10f; q.speed += pull / q.mass * dt; q.speed = std::clamp(q.speed, -7.f, 7.f); q.at += q.speed * dt; } q.at -= std::floor(q.at); q.size.step(goal[q.what], 2 * PI * .85f, .34f, dt); q.size.x = std::clamp(q.size.x, .004f, 1.f); }
        float px = hover ? std::clamp(mouse[0] / 44, -1.f, 1.f) * .55f : .13f * std::cos((float)t * .62f), py = hover ? std::clamp(mouse[1] / 44, -1.f, 1.f) * .55f : .13f * std::sin((float)t * .62f); leanX.step(px, 2 * PI * .8f, .26f, dt); leanY.step(py, 2 * PI * .8f, .26f, dt);
        // the ball: rolls to the low side, dragged along by the wheel around it, bouncing on the wall
        ballVX += std::sin(leanX.x) * 210 * dt; ballVY += std::sin(leanY.x) * 210 * dt; float wall = 6.6f, d = std::hypot(ballX, ballY); float drag = std::exp(-.55f * dt); ballVX *= drag; ballVY *= drag; ballX += ballVX * dt; ballY += ballVY * dt; d = std::hypot(ballX, ballY);
        if (d > wall) { float nx = ballX / d, ny = ballY / d, out = ballVX * nx + ballVY * ny, side = -ballVX * ny + ballVY * nx, rim = w[n - 1].speed * 2 * PI * 9; if (out > 0) out *= -.45f; side += (rim - side) * std::min(1.f, 3.2f * dt); ballVX = nx * out - ny * side; ballVY = ny * out + nx * side; ballX = nx * wall; ballY = ny * wall; } ballTurn += std::hypot(ballVX, ballVY) * dt;
        for (int k = 0; k < 60; k++) { tick[k] *= std::exp(-1.5f * dt); float a = std::abs(k / 60.f - w[0].at); a = std::min(a, 1 - a) * 60; if (a < 1.6f) tick[k] = std::max(tick[k], 1 - a / 1.6f); }
        owed += (1.2f + 26 * l.cpu * l.cpu + 7 * std::max(0.f, std::abs(w[0].speed) - 1.2f)) * dt; while (owed > 1) { owed -= 1; spark(0, w[0].at, w[0].speed * 2 * PI * w[0].r * .35f); } if (l.busy > .25f && any() < l.busy * 10 * dt) spark(n - 1, w[n - 1].at, w[n - 1].speed * 40); for (int i = 0; i < n; i++) if (std::abs(w[i].speed) > 2 && any() < 18 * dt) spark(i, w[i].at, w[i].speed * 2 * PI * w[i].r * .3f);
        for (auto& s : sparks) { s.vy += 26 * dt; float a = std::exp(-1.1f * dt); s.vx *= a; s.vy *= a; s.x += s.vx * dt; s.y += s.vy * dt; s.life -= dt; } std::erase_if(sparks, [](auto& s) { return s.life <= 0; });
        heat += (l.cpu - heat) * (1 - std::exp(-2 * dt)); float a = 1 - std::exp(-3 * dt); shown[0] += ((float)l.in - shown[0]) * a; shown[1] += ((float)l.out - shown[1]) * a;
        float c = .12f, n = 2e4f; for (float v : cpu) c = std::max(c, v * 1.08f); for (float v : gpu) c = std::max(c, v * 1.08f); for (float v : net) n = std::max(n, v * 1.08f); a = 1 - std::exp(-2.5f * dt); topCpu += (c - topCpu) * a; topNet += (n - topNet) * a;
    }
};

// ---- drawing ----
struct Dial {
    Ink k; Ptr<IDXGISwapChain1> sc; Ptr<IDCompositionTarget> target; Ptr<IDCompositionVisual> visual; Pic page, tint[5], shine; Ptr<ID2D1BitmapBrush1> dye[5], gloss; using Mesh = Ptr<ID2D1GeometryRealization>; Ptr<ID2D1DeviceContext1> dc1; float fine = .1f;      // shapes kept on the graphics card, and only turned from picture to picture
    struct Arm { Mesh glow[3], body, low, high; float len = -1; } arm[5]; struct Curve { Mesh area, soft, line; double of = -1; float top = 0; std::vector<D2D1_POINT_2F> p; } curve[3]; Pic plate, groove[5]; Ptr<ID2D1RadialGradientBrush> face, ball, hub, shade; Ptr<ID2D1LinearGradientBrush> edge, underCpu, underNet; UINT w, h; bool light = pale();
    static const int N = 224;
    Pic turned(std::function<Col(float)> f) {              // a picture whose colour depends only on the direction, in turns from the top
        Pixels p; p.w = p.h = N; p.p.resize(N * N * 4); for (int y = 0; y < N; y++) for (int x = 0; x < N; x++) { float a = std::atan2(x + .5f - N / 2, N / 2 - y - .5f) / (2 * PI); a -= std::floor(a); Col c = f(a); BYTE* o = &p.p[(y * N + x) * 4]; o[0] = (BYTE)(c.b * c.a * 255 + .5f); o[1] = (BYTE)(c.g * c.a * 255 + .5f); o[2] = (BYTE)(c.r * c.a * 255 + .5f); o[3] = (BYTE)(c.a * 255 + .5f); } return k.pic(p);
    }
    Ptr<ID2D1BitmapBrush1> dyed(Pic& p) { Ptr<ID2D1BitmapBrush1> b; check_hresult(k.dc->CreateBitmapBrush(p.get(), D2D1::BitmapBrushProperties1(D2D1_EXTEND_MODE_CLAMP, D2D1_EXTEND_MODE_CLAMP, D2D1_INTERPOLATION_MODE_LINEAR), b.put())); return b; }
    Ptr<ID2D1RadialGradientBrush> round(std::initializer_list<D2D1_GRADIENT_STOP> s, float r, float ox = 0, float oy = 0) { Ptr<ID2D1GradientStopCollection> g; Ptr<ID2D1RadialGradientBrush> b; check_hresult(k.dc->CreateGradientStopCollection(s.begin(), (UINT)s.size(), g.put())); check_hresult(k.dc->CreateRadialGradientBrush(D2D1::RadialGradientBrushProperties({0, 0}, {ox, oy}, r, r), g.get(), b.put())); return b; }
    void ready(const Machine& m) {
        for (int i = 0; i < m.n; i++) { Col a = m.w[i].head, b = m.w[i].tail; tint[i] = turned([=](float t) { float back = 1 - t; if (back > .94f) back = 0; Col bright = mix(a, white(), .28f); return back < .05f ? mix(bright, a, back / .05f) : back < .62f ? mix(a, b, std::pow((back - .05f) / .57f, .85f)) : mix(b, rgb(0x2a1840), std::min(.35f, (back - .62f) * 1.1f)); }); dye[i] = dyed(tint[i]); }
        shine = turned([](float t) { auto near1 = [&](float c, float w) { float d = std::abs(t - c); d = std::min(d, 1 - d); return std::exp(-d * d / (w * w)); }; return white(std::min(1.f, .10f + .75f * near1(.875f, .085f) + .38f * near1(.40f, .07f))); }); gloss = dyed(shine);
        face = round({{0, rgb(0x2b2733)}, {.55f, rgb(0x17141d)}, {.93f, rgb(0x0c0a11)}, {1, rgb(0x1d1a24)}}, 43.5f, -9, -12); ball = round({{0, white()}, {.25f, rgb(0xe9ecf6)}, {.62f, rgb(0x8d93a8)}, {1, rgb(0x2f3240)}}, 2.5f, -.8f, -.9f); hub = round({{0, rgb(0x08070b)}, {.8f, rgb(0x14111a)}, {1, rgb(0x2c2836)}}, 9);
        shade = round({{0, rgb(0, .5f)}, {.84f, rgb(0, .42f)}, {.90f, rgb(0, .20f)}, {.95f, rgb(0, .07f)}, {1, rgb(0, 0)}}, 49); shade->SetCenter({0, 1.4f});
        edge = k.fade(white(.55f), white(.06f), -30, -32, 30, 32); underCpu = k.fade(rgb(light ? 0xd4104f : 0xff3d7f, .55f), rgb(0xff7a1f, .03f), 0, 5, 0, 28); underNet = k.fade(rgb(light ? 0x0a55d8 : 0x35c8ff, .50f), rgb(0x5a4bff, .03f), 0, 118, 0, 138);
    }
    Dial(HWND wnd, UINT w, UINT h, const Machine& m) : w(w), h(h) {
        k.open(); if (wnd) {
            DXGI_SWAP_CHAIN_DESC1 d{}; d.Width = w; d.Height = h; d.Format = DXGI_FORMAT_B8G8R8A8_UNORM; d.SampleDesc.Count = 1; d.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT; d.BufferCount = 2; d.SwapEffect = DXGI_SWAP_EFFECT_FLIP_SEQUENTIAL; d.AlphaMode = DXGI_ALPHA_MODE_PREMULTIPLIED; d.Scaling = DXGI_SCALING_STRETCH;
            check_hresult(k.dxgi->CreateSwapChainForComposition(k.d3.get(), &d, nullptr, sc.put())); check_hresult(k.comp->CreateTargetForHwnd(wnd, TRUE, target.put())); check_hresult(k.comp->CreateVisual(visual.put())); check_hresult(visual->SetContent(sc.get())); check_hresult(target->SetRoot(visual.get())); check_hresult(k.comp->Commit());
            Ptr<IDXGISurface> s; check_hresult(sc->GetBuffer(0, __uuidof(IDXGISurface), s.put_void())); auto p = D2D1::BitmapProperties1(D2D1_BITMAP_OPTIONS_TARGET | D2D1_BITMAP_OPTIONS_CANNOT_DRAW, D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED)); check_hresult(k.dc->CreateBitmapFromDxgiSurface(s.get(), &p, page.put()));
        } else check_hresult(k.dc->CreateBitmap({w, h}, nullptr, 0, D2D1::BitmapProperties1(D2D1_BITMAP_OPTIONS_TARGET, D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED)), page.put()));
        ready(m);
    }
    using M = D2D1::Matrix3x2F;
    void aim(ID2D1BitmapBrush1* b, float r, float turn) { float s = 2 * (r + 8) / N; b->SetTransform(M::Translation(-N / 2.f, -N / 2.f) * M::Scale(s, s) * M::Rotation(turn * 360)); }
    Ptr<ID2D1PathGeometry> arc(float r, float from, float to) {
        Ptr<ID2D1PathGeometry> g; Ptr<ID2D1GeometrySink> s; check_hresult(k.f2->CreatePathGeometry(g.put())); check_hresult(g->Open(s.put())); auto at = [&](float t) { return D2D1_POINT_2F{std::sin(t * 2 * PI) * r, -std::cos(t * 2 * PI) * r}; }; float mid = (from + to) / 2; s->BeginFigure(at(from), D2D1_FIGURE_BEGIN_HOLLOW); for (float e : {mid, to}) s->AddArc({at(e), {r, r}, 0, D2D1_SWEEP_DIRECTION_CLOCKWISE, D2D1_ARC_SIZE_SMALL}); s->EndFigure(D2D1_FIGURE_END_OPEN); check_hresult(s->Close()); return g;
    }
    Pic baked(float half, std::function<void()> f) {       // drawn once, a little finer than the screen
        float z = scale * 1.5f; UINT n = (UINT)std::ceil(half * 2 * z); Pic b; check_hresult(k.dc->CreateBitmap({n, n}, nullptr, 0, D2D1::BitmapProperties1(D2D1_BITMAP_OPTIONS_TARGET, D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED)), b.put()));
        k.dc->SetTarget(b.get()); k.dc->BeginDraw(); k.dc->Clear(D2D1::ColorF(0, 0, 0, 0)); k.dc->SetTransform(M::Scale(n / (half * 2), n / (half * 2)) * M::Translation(n / 2.f, n / 2.f)); f(); check_hresult(k.dc->EndDraw()); k.dc->SetTarget(nullptr); return b;
    }
    void lay(Pic& b, float half) { D2D1_RECT_F r{-half, -half, half, half}; k.dc->DrawBitmap(b.get(), &r, 1, D2D1_INTERPOLATION_MODE_LINEAR); }
    void bake(const Machine& m) {
        dc1 = k.dc.as<ID2D1DeviceContext1>(); fine = D2D1::ComputeFlatteningTolerance(M::Scale(scale, scale)); auto dc = k.dc.get();
        plate = baked(51, [&] { dc->FillEllipse({{0, 0}, 50, 50}, shade.get()); dc->FillEllipse({{0, 0}, 43.5f, 43.5f}, face.get()); dc->DrawEllipse({{0, 0}, 43, 43}, edge.get(), .9f); for (int i = 0; i < 60; i++) { float a = i / 60.f * 2 * PI, s = std::sin(a), c = -std::cos(a), in = i % 5 ? 40.4f : 39.6f; dc->DrawLine({s * in, c * in}, {s * 41.7f, c * 41.7f}, k.ink(white(i % 5 ? .20f : .38f)), .75f); } });
        for (auto& q : m.w) groove[&q - &m.w[0]] = baked(q.r + 6, [&] { dc->DrawEllipse({{0, 0}, q.r, q.r}, k.ink(rgb(0, .45f)), 8.6f * q.wide); dc->DrawEllipse({{0, 0}, q.r, q.r}, k.ink(thin(mix(q.tail, q.head, .4f), .17f)), 7.6f * q.wide); dc->DrawEllipse({{0, 0}, q.r + 3.6f * q.wide, q.r + 3.6f * q.wide}, k.ink(white(.07f)), .5f); });
    }
    Mesh stroke(ID2D1Geometry* g, float wide) { Mesh o; check_hresult(dc1->CreateStrokedGeometryRealization(g, fine, wide, k.round.get(), o.put())); return o; }
    void graph(Curve& o, const std::deque<float>& v, double of, float top, float x, float y, float wide, float high, float step, float slide, Col c, ID2D1Brush* under) {
        int n = (int)v.size(); if (n < 3) return;
        if (o.of != of || std::abs(o.top - top) > top * .004f) {
            o.of = of; o.top = top; auto& p = o.p; p.clear(); for (int i = 0; i < n; i++) p.push_back({x + wide - (n - 2 - i) * step, y + high - std::min(1.f, v[i] / top) * high}); Ptr<ID2D1PathGeometry> line, area;
            for (int fill = 0; fill < 2; fill++) { auto& g = fill ? area : line; Ptr<ID2D1GeometrySink> s; check_hresult(k.f2->CreatePathGeometry(g.put())); check_hresult(g->Open(s.put())); if (fill) { s->BeginFigure({p[0].x, y + high + 1}, D2D1_FIGURE_BEGIN_FILLED); s->AddLine(p[0]); } else s->BeginFigure(p[0], D2D1_FIGURE_BEGIN_HOLLOW);
                for (int i = 0; i + 1 < n; i++) { auto a = p[std::max(i - 1, 0)], b = p[i], c = p[i + 1], d = p[std::min(i + 2, n - 1)]; float low = y + high; s->AddBezier({{b.x + (c.x - a.x) / 6, std::clamp(b.y + (c.y - a.y) / 6, y, low)}, {c.x - (d.x - b.x) / 6, std::clamp(c.y - (d.y - b.y) / 6, y, low)}, c}); } if (fill) s->AddLine({p[n - 1].x, y + high + 1}); s->EndFigure(fill ? D2D1_FIGURE_END_CLOSED : D2D1_FIGURE_END_OPEN); check_hresult(s->Close()); }
            o.area = nullptr; check_hresult(dc1->CreateFilledGeometryRealization(area.get(), fine, o.area.put())); o.soft = stroke(line.get(), 3.4f); o.line = stroke(line.get(), 1.3f);
        }
        M big = M::Scale(scale, scale); k.dc->PushAxisAlignedClip({x, y - 4, x + wide, y + high + 1}, D2D1_ANTIALIAS_MODE_PER_PRIMITIVE); k.dc->SetTransform(M::Translation(-slide * step, 0) * big); if (under) dc1->DrawGeometryRealization(o.area.get(), under); dc1->DrawGeometryRealization(o.soft.get(), k.ink(thin(c, .22f))); dc1->DrawGeometryRealization(o.line.get(), k.ink(c)); k.dc->SetTransform(big); k.dc->PopAxisAlignedClip();
        float e = slide * slide * (3 - 2 * slide), hy = o.p[n - 2].y + (o.p[n - 1].y - o.p[n - 2].y) * e; k.dot(x + wide, hy, 3.4f, thin(c, .28f)); k.dot(x + wide, hy, 1.7f, c); k.dot(x + wide, hy, .7f, white(.95f));
    }
    Pic words; Str said;                                   // the figures, written again only when one of them changes
    void write(const Machine& m) {
        auto speed = [](float v) { const wchar_t* n[]{L"B/s", L"kB/s", L"MB/s", L"GB/s"}; int i = 0; while (v >= 1000 && i < 3) { v /= 1024; i++; } wchar_t s[40]; swprintf(s, 40, i ? L"%.1f %ls" : L"%.0f %ls", v, n[i]); return Str(s); };
        Str up = speed(m.shown[1]), down = speed(m.shown[0]), all = up + down + m.link; for (auto& q : m.w) all += L"|" + std::to_wstring((int)std::lround(std::clamp(q.size.x, 0.f, 1.f) * 100)); if (words && all == said) return; said = all;
        UINT x = (UINT)std::lround(92 * scale), y = (UINT)std::lround(30 * scale); if (!words) check_hresult(k.dc->CreateBitmap({w - x, h - y}, nullptr, 0, D2D1::BitmapProperties1(D2D1_BITMAP_OPTIONS_TARGET, D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED)), words.put()));
        auto dc = k.dc.get(); dc->SetTarget(words.get()); dc->BeginDraw(); dc->Clear(D2D1::ColorF(0, 0, 0, 0)); dc->SetTextAntialiasMode(D2D1_TEXT_ANTIALIAS_MODE_GRAYSCALE); dc->SetTransform(M::Scale(scale, scale) * M::Translation(-(float)x, -(float)y));
        const wchar_t* name[]{L"CPU", L"GPU", L"RAM", L"NPU", L"Ổ C"}; const unsigned day[]{0x9c0036, 0x5a1cb4, 0x0a5a26, 0x8a3c00, 0x10309c}, night[]{0xff6a92, 0xc9a4ff, 0xc9f24a, 0xffb866, 0x62dcff}; float row = m.n == 3 ? 21.5f : m.n == 4 ? 17.2f : 13.9f, size = m.n == 3 ? 12.8f : m.n == 4 ? 12.2f : 11.4f, at = m.n == 3 ? 46 : m.n == 4 ? 41.5f : 38.5f;
        for (auto& q : m.w) { Col c = rgb(light ? day[q.what] : night[q.what]); k.text(name[q.what], {95, at - 9, 34, 18}, size, 600, c); k.text(std::to_wstring((int)std::lround(std::clamp(q.size.x, 0.f, 1.f) * 100)) + L"%", {118, at - 9, 36, 18}, size, 600, c, "r"); at += row; }
        if (m.sign) k.icon(m.sign, 99, 109, 8.6f, pen(.85f)); k.text(m.link, {106.5f, 102, 52, 14}, 9.2f, 600, pen(.9f));
        k.text(L"↑", {95, 114, 10, 14}, 9.2f, 700, rgb(light ? day[CPU] : night[CPU])); k.text(up, {104, 114, 55, 14}, 9.2f, 500, pen(.82f)); k.text(L"↓", {95, 126, 10, 14}, 9.2f, 700, light ? rgb(0x0a4cc4) : rgb(0x4fd2ff)); k.text(down, {104, 126, 55, 14}, 9.2f, 500, pen(.82f));
        check_hresult(dc->EndDraw()); dc->SetTarget(nullptr);
    }
    void paint(const Machine& m) {
        if (!plate) bake(m); write(m); auto dc = k.dc.get(); dc->SetTarget(page.get()); dc->BeginDraw(); M big = M::Scale(scale, scale); dc->SetTransform(big); dc->Clear(D2D1::ColorF(0, 0, 0, 0)); dc->SetTextAntialiasMode(D2D1_TEXT_ANTIALIAS_MODE_GRAYSCALE);
        float slide = (float)std::clamp(m.t - m.sampled, 0., 1.); if (m.w[1].what == GPU) graph(curve[2], m.gpu, m.sampled, m.topCpu, 8, 7, 143, 20, 2, slide, light ? rgb(0x6d2fd8, .85f) : rgb(0xb98aff, .9f), nullptr); graph(curve[0], m.cpu, m.sampled, m.topCpu, 8, 7, 143, 20, 2, slide, light ? rgb(0xc40a45) : rgb(0xff5c93), underCpu.get()); graph(curve[1], m.net, m.sampled, m.topNet, 8, 121, 74, 16, 2, slide, light ? rgb(0x0a4cc4) : rgb(0x4fd2ff), underNet.get());
        // the dial leans: everything is squeezed along the direction of the lean, and what lies higher moves further
        float lean = std::min(.8f, std::hypot(m.leanX.x, m.leanY.x)), dir = std::atan2(m.leanY.x, m.leanX.x) * 180 / PI; M tilt = M::Rotation(-dir) * M::Scale(std::cos(lean), 1) * M::Rotation(dir); auto up = [&](float deep) { return tilt * M::Scale(.95f, .95f) * M::Translation(HUBX - std::sin(m.leanX.x) * deep, HUBY - std::sin(m.leanY.x) * deep) * big; };
        dc->SetTransform(up(0)); lay(plate, 51); for (int i = 0; i < 60; i++) if (float e = m.tick[i], a = i / 60.f * 2 * PI, s = std::sin(a), c = -std::cos(a), in = (i % 5 ? 40.4f : 39.6f) - e * .5f; e > .04f) dc->DrawLine({s * in, c * in}, {s * 41.7f, c * 41.7f}, k.ink(rgb(0xff8f7a, e)), .75f + .35f * e);
        for (auto& q : m.w) {
            int i = (int)(&q - &m.w[0]); float wd = q.wide; auto& o = arm[i]; M at = up(q.deep); dc->SetTransform(at); lay(groove[i], q.r + 6); float len = std::min(q.size.x, .985f), from = q.at - len, trail = std::min(.10f, std::abs(q.speed) * .035f);
            if (std::abs(o.len - len) > .0008f) { o.len = len; auto g = arc(q.r, -len, 0), low = arc(q.r - 2.3f * wd, -len, 0), high = arc(q.r + 1.9f * wd, -len, 0); for (int z = 0; z < 3; z++) o.glow[z] = stroke(g.get(), (14.1f - z * 2.3f) * wd); o.body = stroke(g.get(), 7.2f * wd); o.low = stroke(low.get(), 1.9f * wd); o.high = stroke(high.get(), 1.5f * wd); }
            if (trail > .01f && len < .9f) { auto b = q.speed > 0 ? arc(q.r, from - trail, from) : arc(q.r, q.at, q.at + trail); dc->DrawGeometry(b.get(), k.ink(thin(q.speed > 0 ? q.tail : q.head, .25f)), 6 * wd, k.round.get()); }
            dc->SetTransform(M::Rotation(q.at * 360) * at); aim(dye[i].get(), q.r, 0); dye[i]->SetOpacity(.10f + .02f * std::min(3.f, std::abs(q.speed))); for (auto& z : o.glow) dc1->DrawGeometryRealization(z.get(), dye[i].get()); dye[i]->SetOpacity(1); dc1->DrawGeometryRealization(o.body.get(), dye[i].get());
            dc1->DrawGeometryRealization(o.low.get(), k.ink(rgb(0, .17f))); aim(gloss.get(), q.r, -q.at); gloss->SetOpacity(.80f); dc1->DrawGeometryRealization(o.high.get(), gloss.get()); dc->SetTransform(at);        // the light stays where it is while the wheel turns
            auto p = m.spot(q, q.at, q.r); for (int z = 3; z > 0; z--) k.dot(p.x, p.y, (1.5f + z * 1.5f) * wd, thin(mix(q.head, white(), .4f), .16f)); k.dot(p.x, p.y, 1.6f * std::sqrt(wd), white(.95f));
        }
        dc->SetTransform(up(-5)); dc->FillEllipse({{0, 0}, 9, 9}, hub.get()); { Col c = mix(rgb(0x2ff3ff), rgb(0xff3d3d), std::clamp(m.heat * 1.6f, 0.f, 1.f)); float beat = .5f + .5f * std::sin((float)m.t * (2.2f + 6 * m.heat)); for (int z = 4; z > 0; z--) k.dot(0, 0, z * 1.9f, thin(c, .06f + .05f * beat)); }
        k.dot(m.ballX + .7f, m.ballY + 1.1f, 2.5f, rgb(0, .45f)); dc->SetTransform(M::Translation(m.ballX, m.ballY) * up(-4)); dc->FillEllipse({{0, 0}, 2.4f, 2.4f}, ball.get());
        dc->SetTransform(up(5)); for (auto& s : m.sparks) { float a = std::clamp(s.life / s.full, 0.f, 1.f); k.dot(s.x, s.y, 1.7f * a + .4f, thin(s.c, .30f * a)); k.line(s.x - s.vx * .022f, s.y - s.vy * .022f, s.x, s.y, .55f + .5f * a, thin(mix(s.c, white(), .45f), a)); }
        dc->SetTransform(M::Identity()); dc->DrawBitmap(words.get(), D2D1::RectF((float)std::lround(92 * scale), (float)std::lround(30 * scale), (float)w, (float)h), 1, D2D1_INTERPOLATION_MODE_NEAREST_NEIGHBOR);
        check_hresult(dc->EndDraw()); dc->SetTarget(nullptr);
    }
};
// For looking at it without a screen: a raw picture after so many seconds, with made-up loads.
void ringsShot(const wchar_t* file, float size, float seconds, float cpu, float kick) {
    int less = (int)cpu / 10; cpu -= less * 10; scale = size; Machine m(less < 2, less < 1); Load l; l.gpu = .37f; l.npu = .12f; l.link = L"Wi-Fi"; l.sign = L'\xE701'; l.cpu = cpu;        // cpu + 10: without a neural processor, + 20: nor graphics
    l.ram = .52f; l.disk = .26f; l.busy = .1f; l.in = 40849; l.out = 11878; for (int i = 0; i < 76; i++) { Load s = l; s.cpu = std::max(.02f, cpu * (.6f + .5f * std::sin(i * .5f) * std::sin(i * .17f))); s.gpu = std::max(.01f, .3f + .2f * std::sin(i * .21f + 1)); s.in = 3e4 + 3e4 * std::sin(i * .4) * std::sin(i * .23); m.sample(s); } UINT W = (UINT)(WIDE * size), H = (UINT)(HIGH * size); Dial d(nullptr, W, H, m);
    for (int i = 0; i < seconds * 240; i++) { if (kick && i == (int)(seconds * 240) - 60) m.kick(1, kick); m.step(l, 1 / 240.f); } m.sampled = m.t - .5; d.paint(m);
    Pic out; check_hresult(d.k.dc->CreateBitmap({W, H}, nullptr, 0, D2D1::BitmapProperties1(D2D1_BITMAP_OPTIONS_CPU_READ | D2D1_BITMAP_OPTIONS_CANNOT_DRAW, D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED)), out.put())); check_hresult(out->CopyFromBitmap(nullptr, d.page.get(), nullptr)); D2D1_MAPPED_RECT r; check_hresult(out->Map(D2D1_MAP_OPTIONS_READ, &r)); FILE* f = _wfopen(file, L"wb"); if (!f) return; for (UINT y = 0; y < H; y++) fwrite(r.bits + y * r.pitch, 4, W, f); fclose(f);
}

// ---- the window ----
static Machine* it; static double grabbed = 0; static float turnWas = 0, pull = 0;
static int nearest(float r) { int b = 0; for (int i = 1; i < it->n; i++) if (std::abs(it->w[i].r - r) < std::abs(it->w[b].r - r)) b = i; return b; }
static LRESULT CALLBACK proc(HWND h, UINT m, WPARAM w, LPARAM l) {
    if (!it) return DefWindowProcW(h, m, w, l); float x = GET_X_LPARAM(l) / scale - HUBX, y = GET_Y_LPARAM(l) / scale - HUBY, r = std::hypot(x, y), a = std::atan2(x, -y) / (2 * PI); int on = r > 44 ? -1 : nearest(r);
    switch (m) {
    case WM_MOUSEACTIVATE: return MA_NOACTIVATE;
    case WM_SETCURSOR: { POINT p; GetCursorPos(&p); ScreenToClient(h, &p); SetCursor(LoadCursorW(nullptr, (LPCWSTR)(it->held >= 0 || std::hypot(p.x / scale - HUBX, p.y / scale - HUBY) < 44 ? IDC_HAND : IDC_ARROW))); return TRUE; }
    case WM_LBUTTONDOWN: case WM_LBUTTONDBLCLK: if (on < 0) return 0; if (!(w & FROM_TWIN)) SetCapture(h); it->held = on; it->reach = 0; turnWas = a; pull = 0; grabbed = clockNow(); return 0;
    case WM_MOUSEMOVE: {
        if (!it->hover && !(w & FROM_TWIN)) { TRACKMOUSEEVENT t{sizeof t, TME_LEAVE, h, 0}; TrackMouseEvent(&t); } it->hover = it->held >= 0 || r < 50; it->mouse[0] = x; it->mouse[1] = y;
        if (it->held >= 0) { float d = a - turnWas; d -= std::round(d); double t = clockNow(), dt = std::max(.004, t - grabbed); it->w[it->held].at += d; it->reach += std::abs(d); pull += ((float)(d / dt) - pull) * (float)(1 - std::exp(-dt * 28)); turnWas = a; grabbed = t; } return 0; }
    case WM_MOUSELEAVE: it->hover = false; return 0;
    case WM_LBUTTONUP: if (it->held >= 0) { int i = it->held; it->held = -1; ReleaseCapture(); if (it->reach < .012f) it->kick(i, it->w[i].speed < 0 ? -2.6f : 2.6f); else { it->w[i].speed = 0; if (clockNow() - grabbed < .09) it->kick(i, std::clamp(pull, -6.5f, 6.5f)); } } return 0;      // a click sets it going, a flick throws it
    case WM_CAPTURECHANGED: it->held = -1; return 0;
    case WM_MOUSEWHEEL: { POINT p{GET_X_LPARAM(l), GET_Y_LPARAM(l)}; ScreenToClient(h, &p); float q = std::hypot(p.x / scale - HUBX, p.y / scale - HUBY); if (q < 44) it->w[nearest(q)].speed += GET_WHEEL_DELTA_WPARAM(w) / 120.f * .7f; return 0; }
    case WM_RBUTTONUP: { POINT p; GetCursorPos(&p); askMenu(p.x, p.y); return 0; }
    }
    return DefWindowProcW(h, m, w, l);
}
void rings() {
    winrt::init_apartment(winrt::apartment_type::multi_threaded); WNDCLASSW c{}; c.lpfnWndProc = proc; c.hInstance = GetModuleHandleW(nullptr); c.lpszClassName = L"MacUIRings"; RegisterClassW(&c);
    Load load; load.read(); load.cpu = .05f; Machine m(load.chips.gpu, load.chips.npu); it = &m; HWND wnd = nullptr, panel = nullptr; std::unique_ptr<Dial> art; bool shown = false, rest = false; ULONGLONG checked = 0, asked = 0; double last = clockNow();
    for (int i = 0; i < 76; i++) m.sample(load);
    for (;;) {
        MSG q; while (PeekMessageW(&q, nullptr, 0, 0, PM_REMOVE)) DispatchMessageW(&q);
        try {
            ULONGLONG now = GetTickCount64(); if (now - asked >= 1000) { asked = now - asked < 1200 ? asked + 1000 : now; bool g = load.chips.gpu, n = load.chips.npu; load.read(); if (g != load.chips.gpu || n != load.chips.npu) { ReleaseCapture(); m = Machine(load.chips.gpu, load.chips.npu); for (int i = 0; i < 76; i++) m.sample(load); art.reset(); } m.sample(load); }
            if (now - checked > 150) {
                checked = now; panel = panelWindow(); if (wnd && (!IsWindow(wnd) || !panel || GetWindow(wnd, GW_OWNER) != panel)) { art.reset(); m.held = -1; if (IsWindow(wnd)) DestroyWindow(wnd); wnd = nullptr; shown = false; }
                int sh = GetSystemMetrics(SM_CYSCREEN); scale = sh / 950.f; RECT r{}; if (panel) GetWindowRect(panel, &r); int x = r.left + (int)std::lround(LEFT * scale), y = r.top + (int)std::lround(TOP * scale), w = (int)std::lround(WIDE * scale), h = (int)std::lround(HIGH * scale);
                if (panel && !wnd) { wnd = CreateWindowExW(WS_EX_NOREDIRECTIONBITMAP | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE, L"MacUIRings", L"", WS_POPUP, x, y, w, h, panel, nullptr, GetModuleHandleW(nullptr), nullptr); }
                if (art && (art->w != (UINT)w || art->h != (UINT)h || art->light != pale())) art.reset(); if (wnd && !art) art = std::make_unique<Dial>(wnd, (UINT)w, (UINT)h, m);
                bool on = wnd && art && IsWindowVisible(panel); if (on != shown && wnd) { ShowWindow(wnd, on ? SW_SHOWNOACTIVATE : SW_HIDE); shown = on; } if (shown) { layOver(wnd, panel, x, y, w, h); rest = covered() || locked() || !panelSeen(panel, scale); }
            }
            if (!shown || rest) { MsgWaitForMultipleObjects(0, nullptr, FALSE, 150, QS_ALLINPUT); last = clockNow(); continue; }
            double t = clockNow(), dt = std::min(t - last, .1); last = t; for (double left = dt; left > 1e-5; left -= 1 / 240.) m.step(load, (float)std::min(left, 1 / 240.)); art->paint(m);
            art->k.flush(); beat(saving ? 24 : m.calm() ? 36 : 72); check_hresult(art->sc->Present(0, 0));
        } catch (...) { art.reset(); Sleep(1000); }
    }
}
