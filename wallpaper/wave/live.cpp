// What moves in the other tiles of the Panel skin: the clock, the weather, the four icons, the month, the music
// and a light that follows the pointer. One window lies over the skin and lets every click through to it; each
// tile is a picture of its own in there, drawn only while something in it moves. Rings and pills have their own.
#include "desk.h"
#include <winrt/Windows.Data.Json.h>
#include <dwmapi.h>
#include <fstream>
#include <mutex>
#include <random>
#include "now.h"
extern std::atomic<bool> saving; using M = D2D1::Matrix3x2F; static const float PI = 3.14159265f;
static const R TILES[]{{14, 14, 172, 172}, {202, 14, 172, 172}, {14, 220, 70, 70}, {116, 220, 70, 70}, {14, 322, 70, 70}, {116, 322, 70, 70}, {202, 220, 172, 172}, {14, 424, 360, 166}, {14, 626, 172, 150}, {202, 626, 172, 150}, {14, 424, 172, 352}, {202, 424, 172, 166}};      // the last two: while music plays, instead of 7 and 8
enum { CLOCK, SKY, ICONS, TODAY, CELLS, MUSIC, LIGHT, LAYERS };
static const R PLACE[LAYERS]{{14, 14, 172, 172}, {202, 14, 172, 172}, {4, 208, 194, 198}, {0, 0, 0, 0}, {14, 556, 360, 34}, {14, 626, 172, 92}, {0, 0, 388, 820}};
enum Cast { CLEAR, PARTLY, CLOUDY, FOG, RAIN, STORM, SNOW };
static std::atomic<int> weather{-1};               // the code of Open-Meteo, plus 100 by night

struct Bit { float x, y, vx, vy, life, full, a = 0, w = 0; int kind = 0; };
struct Live {
    Ink k; float s = 1, t = 0, dt = 0; bool light = pale(), playing = false, over = false, had = false; float mx = -999, my = -999, stir = 0; int code = 3; std::mt19937 dice{11}; float any() { return std::uniform_real_distribution<float>(0, 1)(dice); } float any(float a, float b) { return a + (b - a) * any(); }
    Pic sheet, dial, page; Str dialOf; int pageOf = -1; Ptr<ID2D1RadialGradientBrush> halo, moonlight, beam, glint; Ptr<ID2D1LinearGradientBrush> barL, barR, sweep, night, dusk; Ptr<ID2D1PathGeometry> tiles[12]; bool stale[LAYERS]{}; std::vector<int> grid;
    Ptr<ID2D1GradientStopCollection> stops(std::initializer_list<D2D1_GRADIENT_STOP> v) { Ptr<ID2D1GradientStopCollection> g; check_hresult(k.dc->CreateGradientStopCollection(v.begin(), (UINT)v.size(), g.put())); return g; }
    Ptr<ID2D1RadialGradientBrush> round(std::initializer_list<D2D1_GRADIENT_STOP> v, float r) { Ptr<ID2D1RadialGradientBrush> b; check_hresult(k.dc->CreateRadialGradientBrush(D2D1::RadialGradientBrushProperties({0, 0}, {0, 0}, r, r), stops(v).get(), b.put())); return b; }
    void open(const Str& pictures, float size) {
        s = size; k.open(); try { sheet = k.pic(picture(pictures + L"hinh.png", 800, 600)); } catch (...) {} std::ifstream f((pictures + L"luoi.txt").c_str()); std::string g; f >> g; grid.clear(); for (char c : g) if (c >= '0' && c <= '4') grid.push_back(c - '0'); while (grid.size() < 96) grid.insert(grid.begin(), 0); while (grid.size() > 96) grid.erase(grid.begin());
        halo = round({{0, rgb(0xffd35c, .75f)}, {.42f, rgb(0xffc83c, .42f)}, {.75f, rgb(0xffb52e, .12f)}, {1, rgb(0xffb52e, 0)}}, 1); moonlight = round({{0, rgb(0xdfe6ff, .60f)}, {.5f, rgb(0xb9c6ff, .20f)}, {1, rgb(0xb9c6ff, 0)}}, 1); beam = round({{0, white(light ? .55f : .20f)}, {.35f, white(light ? .28f : .09f)}, {1, white(0)}}, 105); glint = round({{0, white(.95f)}, {.4f, white(.45f)}, {1, white(0)}}, 95);
        night = k.fade(rgb(0x20246b, .95f), rgb(0x8a5fd6, .95f), 130, 322, 172, 398); dusk = k.fade(white(.85f), white(.25f), 116, 322, 186, 392);
        barL = k.fade(light ? rgb(0x4b2bb0, .5f) : rgb(0x7c5fd0, .4f), light ? rgb(0x6a2be8) : rgb(0xc09cff), 20, 0, 66, 0); barR = k.fade(light ? rgb(0x3a45e0) : rgb(0x8f9cff), light ? rgb(0x0f7ad8, .5f) : rgb(0x4fb0f0, .4f), 133, 0, 180, 0); Ptr<ID2D1GradientStopCollection> c = stops({{0, white(0)}, {.5f, white(light ? .50f : .15f)}, {1, white(0)}}); check_hresult(k.dc->CreateLinearGradientBrush(D2D1::LinearGradientBrushProperties({-46, 0}, {46, 0}), c.get(), sweep.put()));
        for (int i = 0; i < 12; i++) tiles[i] = k.shape(TILES[i], i >= 2 && i < 6 ? 18.f : i == 10 ? 28.f : 26.f); for (auto& b : stale) b = true; start();
    }
    void cell(int i, M at, float alpha = 1) { if (!sheet) return; M was; k.dc->GetTransform(&was); k.dc->SetTransform(at * was); D2D1_RECT_F to{0, 0, 100, 100}, from{i % 4 * 200.f, i / 4 * 200.f, i % 4 * 200 + 200.f, i / 4 * 200 + 200.f}; k.dc->DrawBitmap(sheet.get(), &to, alpha, D2D1_INTERPOLATION_MODE_HIGH_QUALITY_CUBIC, &from); k.dc->SetTransform(was); }
    struct With { Ink& k; M was; With(Ink& k, M m) : k(k) { k.dc->GetTransform(&was); k.dc->SetTransform(m * was); } ~With() { k.dc->SetTransform(was); } };
    Pic baked(float w, float h, std::function<void()> f) {     // drawn once: f draws w x h units; called between pictures only
        UINT x = (UINT)std::ceil(w * s * 1.4f), y = (UINT)std::ceil(h * s * 1.4f); Pic b; check_hresult(k.dc->CreateBitmap({x, y}, nullptr, 0, D2D1::BitmapProperties1(D2D1_BITMAP_OPTIONS_TARGET, D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED)), b.put()));
        k.dc->SetTarget(b.get()); k.dc->BeginDraw(); k.dc->SetTransform(M::Identity()); k.dc->Clear(D2D1::ColorF(0, 0, 0, 0)); k.dc->SetTextAntialiasMode(D2D1_TEXT_ANTIALIAS_MODE_GRAYSCALE); k.dc->SetTransform(M::Scale(x / w, y / h)); f(); check_hresult(k.dc->EndDraw()); k.dc->SetTarget(nullptr); return b;
    }
    bool on(R r) { return over && r.has(mx, my); }
    static M leaning(float x, float y, float cx, float cy) { float l = std::min(.7f, std::hypot(x, y)), d = std::atan2(y, x) * 180 / PI; return M::Rotation(-d, {cx, cy}) * M::Scale(std::cos(l), 1, {cx, cy}) * M::Rotation(d, {cx, cy}); }
    void start() { hand[0].x = -.8f; hand[1].x = -.6f; hand[2].x = -.4f; }

    // ---- the clock: the hands hang on springs from the right time, so that a click can send them round ----
    Spring hand[3], lean[2]; float mark[60]{}, angle[3]{}; SYSTEMTIME now1{};
    void clockStep() {
        for (int i = 0; i < 3; i++) hand[i].step(0, 2 * PI * (i == 2 ? 1.1f : .75f), i == 2 ? .30f : .27f, dt); bool h = on(TILES[0]); lean[0].step(h ? (mx - 100) / 86 * .42f : 0, 2 * PI * .9f, .28f, dt); lean[1].step(h ? (my - 100) / 86 * .42f : 0, 2 * PI * .9f, .28f, dt);
        float sec = (now1.wSecond + now1.wMilliseconds / 1000.f) / 60, min = (now1.wMinute + sec) / 60, hour = (now1.wHour % 12 + min) / 12; angle[0] = hour + hand[0].x; angle[1] = min + hand[1].x; angle[2] = sec + hand[2].x; float at = angle[2] - std::floor(angle[2]);
        for (int i = 0; i < 60; i++) { mark[i] *= std::exp(-.42f * dt); float d = std::abs(i / 60.f - at); d = std::min(d, 1 - d) * 60; if (d < .55f) mark[i] = 1; }
    }
    void clockBake() {
        SYSTEMTIME z; GetSystemTime(&z); wchar_t c[20]; swprintf(c, 20, L"UTC %02d:%02d", z.wHour, z.wMinute); if (dial && dialOf == c) return; dialOf = c;
        dial = baked(172, 172, [&] { With o(k, M::Translation(-14, -14)); k.dot(100, 100, 78, white(light ? .13f : .055f)); k.dc->DrawEllipse({{100, 100}, 78, 78}, k.ink(light ? rgb(0x141218, .20f) : white(.13f)), 1);
            for (int i = 0; i < 60; i++) { With r(k, M::Rotation(i * 6.f, {100, 100})); bool b = i % 5 == 0; k.dc->DrawLine({100, b ? 23.f : 24.f}, {100, b ? 29.f : 27.f}, k.ink(light ? rgb(0x141218, b ? .95f : .55f) : white(b ? .95f : .45f)), b ? 1.7f : .8f); }
            const float at[12][2]{{100, 40}, {130, 48}, {152, 70}, {160, 100}, {152, 130}, {130, 152}, {100, 160}, {70, 152}, {48, 130}, {40, 100}, {48, 70}, {70, 48}}; for (int i = 0; i < 12; i++) k.text(std::to_wstring(i ? i : 12), {at[i][0] - 20, at[i][1] - 11, 40, 22}, 14.7f, 500, pen(), "c"); k.text(c, {50, 63, 100, 16}, 10.9f, 400, pen(.70f), "c"); k.text(L"Local", {50, 122, 100, 16}, 11.5f, 400, pen(.70f), "c"); });
    }
    void clock() {
        With tilt(k, leaning(lean[0].x, lean[1].x, 100, 100) * M::Translation(-lean[0].x * 5, -lean[1].x * 5)); D2D1_RECT_F r = TILES[0].d(); k.dc->DrawBitmap(dial.get(), &r, 1, D2D1_INTERPOLATION_MODE_LINEAR); Col red = light ? rgb(0xe0142a) : rgb(0xff5854);
        for (int i = 0; i < 60; i++) if (mark[i] > .03f) { float a = i / 60.f * 2 * PI, x = std::sin(a), y = -std::cos(a), in = i % 5 ? 72.5f : 70.5f; k.dc->DrawLine({100 + x * in, 100 + y * in}, {100 + x * 77, 100 + y * 77}, k.ink(thin(red, mark[i] * .22f)), 4, k.round.get()); k.dc->DrawLine({100 + x * in, 100 + y * in}, {100 + x * 76.5f, 100 + y * 76.5f}, k.ink(thin(red, mark[i])), 1.3f); }
        auto arm = [&](int i, float from, float to, float wide, Col c, float high) { float a = angle[i] * 2 * PI, x = std::sin(a), y = -std::cos(a), ox = high * .5f + lean[0].x * high * 2, oy = high + lean[1].x * high * 2; k.line(100 + x * from + ox, 100 + y * from + oy, 100 + x * to + ox, 100 + y * to + oy, wide + 1.2f, rgb(0, .10f)); k.line(100 + x * from + ox, 100 + y * from + oy, 100 + x * to + ox, 100 + y * to + oy, wide, rgb(0, .16f)); k.line(100 + x * from, 100 + y * from, 100 + x * to, 100 + y * to, wide, c); };
        arm(0, 0, 12, 2.4f, pen(), 1.3f); arm(0, 12, 37, 5, pen(), 1.3f); arm(1, 0, 12, 2.4f, pen(), 1.8f); arm(1, 12, 58, 4.4f, pen(), 1.8f); arm(2, -13, 67, 1.3f, red, 2.6f); k.dot(100, 100, 4.3f, red); k.dot(100, 100, 2.6f, rgb(0xfaf0f0));
    }

    // ---- the weather ----
    std::vector<Bit> fall, stars; Spring cloud[2][2]; float rainOwed = 0, flash = 0, nextFlash = 3, sunTurn = 0, sunSpeed = .02f, wind = 0;
    Cast cast() const { int c = code % 100; return c == 0 ? CLEAR : c <= 2 ? PARTLY : c == 3 ? CLOUDY : c <= 48 ? FOG : c >= 95 ? STORM : (c >= 71 && c <= 77) || c == 85 || c == 86 ? SNOW : RAIN; }
    void skyStep() {
        Cast w = cast(); bool h = on(TILES[1]); sunSpeed += ((h ? .16f : .022f) - sunSpeed) * std::min(1.f, 1.6f * dt); sunTurn += sunSpeed * dt; wind += ((float)std::sin(t * .23f) * 9 - wind) * std::min(1.f, dt);
        for (int i = 0; i < 2; i++) { float rx = i ? 352.f : 330.f, ry = i ? 72.f : 98.f, ax = 0, ay = 0; if (h) { float dx = rx + cloud[i][0].x - mx, dy = ry + cloud[i][1].x - my, d = std::hypot(dx, dy) + 1; float push = std::max(0.f, 1 - d / 62) * 20; ax = dx / d * push; ay = dy / d * push * .6f; } cloud[i][0].step(ax + (i ? -4.5f : 3.4f) * std::sin(t * (i ? .31f : .37f)), 2 * PI * .55f, .30f, dt); cloud[i][1].step(ay + (i ? 1.1f : 1.5f) * std::sin(t * .61f + i), 2 * PI * .55f, .30f, dt); }
        float rate = w == RAIN ? 34.f : w == STORM ? 46.f : w == SNOW ? 9.f : 0; rainOwed += rate * dt; while (rainOwed > 1) { rainOwed -= 1; bool sn = w == SNOW; fall.push_back({330 + cloud[0][0].x + any(-32, 30), 110 + cloud[0][1].x, sn ? any(-6, 6) : wind, sn ? any(16, 26) : any(95, 130), 9, 9, any(0, 6), any(1.1f, 2.1f), sn ? 1 : 0}); }
        if (w == STORM && (nextFlash -= dt) < 0) { nextFlash = any(3.5f, 8); flash = 1; } flash *= std::exp(-4.5f * dt); std::vector<Bit> more;
        for (auto& b : fall) { if (b.kind == 1) { b.a += dt; b.x += (b.vx + wind * .7f + 7 * std::sin(b.a * 2.2f)) * dt; b.y += b.vy * dt; if (b.y > 183) b.life = 0; } else { b.vy += (b.kind == 2 ? 260 : 240) * dt; b.x += b.vx * dt; b.y += b.vy * dt; if (b.kind == 0 && b.y > 182) { b.life = 0; for (int i = 0; i < 2; i++) more.push_back({b.x, 182, any(-26, 26), any(-46, -20), .30f, .30f, 0, .8f, 2}); } if (b.kind == 2) b.life -= dt; } } std::erase_if(fall, [](auto& b) { return b.life <= 0; }); fall.insert(fall.end(), more.begin(), more.end());
    }
    void sky() {
        Cast w = cast(); bool night = code >= 100; k.dc->PushLayer(D2D1::LayerParameters1(TILES[1].d(), tiles[1].get()), nullptr);
        if (w <= CLOUDY) {
            float x = w == CLEAR ? 333.f : 338.f, y = w == CLEAR ? 88.f : 77.f, r = w == CLEAR ? 21.f : 17.5f, beat = 1 + .05f * std::sin(t * 1.3f);
            if (night) { moonlight->SetTransform(M::Scale(40 * beat, 40 * beat) * M::Translation(x, y)); k.dc->FillEllipse({{x, y}, 42, 42}, moonlight.get()); for (int i = 0; i < 9; i++) { float sx = 268 + std::fmod(i * 47.3f, 98.f), sy = 24 + std::fmod(i * 31.7f, 100.f); float a = .35f + .65f * std::pow(.5f + .5f * std::sin(t * (1 + i * .21f) + i * 1.9f), 2.f); k.dot(sx, sy, .55f + .5f * a, light ? rgb(0x5a55c0, a) : white(a)); } cell(9, M::Translation(-50, -50) * M::Scale(.78f, .78f) * M::Rotation(5 * std::sin(t * .5f)) * M::Translation(x, y)); }
            else {
                halo->SetTransform(M::Scale(r * 2.15f * beat, r * 2.15f * beat) * M::Translation(x, y)); k.dc->FillEllipse({{x, y}, r * 2.2f, r * 2.2f}, halo.get());
                for (int i = 0; i < 12; i++) { float a = (sunTurn + i / 12.f) * 2 * PI, out = r * (1.52f + .16f * std::sin(t * 2.1f + i * 2.4f)) + (i % 2 ? 0 : r * .16f), in = r * 1.18f; k.line(x + std::sin(a) * in, y - std::cos(a) * in, x + std::sin(a) * out, y - std::cos(a) * out, i % 2 ? 1.7f : 2.3f, rgb(0xffb41f, .85f)); }
                cell(6, M::Translation(-50, -50) * M::Scale(r / 30, r / 30) * M::Translation(x, y)); }
        }
        bool dark = w >= FOG && w <= STORM; auto puff = [&](int i, float x, float y, float z, float a) { cell(dark ? 8 : 7, M::Translation(-50, -46) * M::Scale(z, z) * M::Translation(x + cloud[i][0].x, y + cloud[i][1].x), a); };
        if (w >= CLOUDY) puff(1, w == CLOUDY ? 318.f : 348.f, w == CLOUDY ? 80.f : 76.f, .52f, .88f);
        for (auto& b : fall) if (b.kind == 1) { k.dot(b.x, b.y, b.w + 1, light ? rgb(0x5f8fd8, .28f) : white(.18f)); k.dot(b.x, b.y, b.w, light ? rgb(0xf4f9ff) : white(.92f)); } else if (b.kind == 0) k.line(b.x - b.vx * .045f, b.y - b.vy * .045f, b.x, b.y, 1.35f, light ? rgb(0x1668d8, .80f) : rgb(0x7ccbff, .85f)); else k.dot(b.x, b.y, .8f, light ? rgb(0x1668d8, .8f * b.life / b.full) : rgb(0xa8dcff, b.life / b.full));
        if (flash > .02f) { cell(10, M::Translation(-50, -50) * M::Scale(.62f, .62f) * M::Translation(332, 126), std::min(1.f, flash * 1.6f)); k.dc->FillGeometry(tiles[1].get(), k.ink(white(.32f * flash))); }
        if (w != CLEAR) puff(0, 330, w == CLOUDY || w == PARTLY ? 101.f : 92.f, w == PARTLY ? .72f : .84f, 1);
        if (w == FOG) for (int i = 0; i < 4; i++) { float x = 296 + 13 * std::sin(t * (.33f + i * .08f) + i * 1.7f), len = 56 - i * 5.f; k.line(x + i * 3, 118 + i * 9.f, x + i * 3 + len, 118 + i * 9.f, 3.6f, light ? rgb(0x8296b4, .60f) : rgb(0xd6e4f5, .55f)); }
        k.dc->PopLayer();
    }

    // ---- calendar, folder, settings, appearance ----
    Spring pop[4], tip[4][2], lid, paper[3], sway; float gearAt = 0, gearSpeed = .04f, peek = 6, shot = 5, shotX = 0, shotLife = 0; bool was[4]{}; std::vector<Bit> sheets; float tear = 0;
    void iconsStep() {
        for (int i = 0; i < 4; i++) { R r = TILES[2 + i]; bool h = on(r); pop[i].step(h ? 1.f : 0, 2 * PI * 2.1f, .26f, dt); float cx = r.x + 35, cy = r.y + 35; tip[i][0].step(h ? (mx - cx) / 35 * .45f : 0, 2 * PI * 1.5f, .30f, dt); tip[i][1].step(h ? (my - cy) / 35 * .45f : 0, 2 * PI * 1.5f, .30f, dt);
            if (h && !was[i]) { if (i == 0 && t > tear) { sheets.push_back({49, 255, any(26, 48), any(-78, -58), 1.15f, 1.15f, 0, any(110, 190)}); tear = t + .5f; } if (i == 3) { sway.v += 2.6f; shot = std::min(shot, .15f); } } was[i] = h; }
        for (auto& b : sheets) { b.vy += 330 * dt; b.vx *= std::exp(-.6f * dt); b.x += b.vx * dt; b.y += b.vy * dt; b.a += b.w * dt; b.life -= dt; } std::erase_if(sheets, [](auto& b) { return b.life <= 0; });
        if ((peek -= dt) < -1.1f) peek = any(8, 13); lid.step(on(TILES[3]) ? 1 : peek < 0 ? .38f : 0, 2 * PI * 1.5f, .30f, dt); for (int i = 0; i < 3; i++) paper[i].step(std::max(0.f, lid.x), 2 * PI * (1.7f - i * .28f), .30f, dt);
        gearSpeed += ((on(TILES[4]) ? .55f : .04f) - gearSpeed) * std::min(1.f, 1.3f * dt); gearAt += gearSpeed * dt; sway.step(.07f * std::sin(t * .8f), 2 * PI * .7f, .10f, dt); if ((shot -= dt) < 0) { shot = any(7, 12); shotLife = 1; shotX = any(150, 178); } shotLife = std::max(0.f, shotLife - dt * 1.7f);
    }
    void iconsBake() {
        SYSTEMTIME n; GetLocalTime(&n); if (page && pageOf == n.wDay) return; pageOf = n.wDay; const wchar_t* D[]{L"Chủ nhật", L"Thứ hai", L"Thứ ba", L"Thứ tư", L"Thứ năm", L"Thứ sáu", L"Thứ bảy"};
        page = baked(70, 70, [&] { cell(11, M::Translation(-15, -15)); k.text(D[n.wDayOfWeek], {0, 2, 70, 20}, 10, 700, white(), "c"); k.text(std::to_wstring(n.wDay), {0, 22, 70, 46}, 36, 350, rgb(0x201e26), "c"); });
    }
    M held(int i, float grow = .07f) { R r = TILES[2 + i]; float cx = r.x + 35, cy = r.y + 35, z = 1 + grow * pop[i].x; return leaning(tip[i][0].x, tip[i][1].x, cx, cy) * M::Scale(z, z, {cx, cy}); }
    void icons() {
        { With a(k, held(0)); for (int i = 3; i > 0; i--) k.rect({14 - i * .5f, 221.5f - i * .3f, 70 + i * 1.f, 70 + i * 1.f}, 18.f + i * .5f, rgb(0, .05f)); D2D1_RECT_F r = TILES[2].d(); k.dc->DrawBitmap(page.get(), &r, 1, D2D1_INTERPOLATION_MODE_LINEAR); k.rect({30, 224.5f, 2.6f, 5}, 1.3f, rgb(0, .25f)); k.rect({65.4f, 224.5f, 2.6f, 5}, 1.3f, rgb(0, .25f)); }
        { With a(k, held(1, .05f)); float o = std::clamp(lid.x, -.2f, 1.4f); cell(3, M::Translation(101, 205)); for (int i = 0; i < 3; i++) { float up = std::max(0.f, paper[i].x) * (17 - i * 5.f), x = 131 + i * 2.f; With q(k, M::Rotation((i - 1) * 4 * paper[i].x, {151, 270}) * M::Translation(0, -up)); if (up < .4f) continue; k.rect({x + .6f, 243.4f, 40 - i * 2.f, 26}, 2.4f, rgb(0, .14f)); k.rect({x, 242, 40 - i * 2.f, 26}, 2.4f, i ? rgb(0xf4f7ff) : rgb(0xffffff)); for (int j = 0; j < 3; j++) k.rect({x + 4, 246 + j * 3.6f, j == 2 ? 16.f : 26.f, 1.2f}, .6f, rgb(i == 0 ? 0x5aa9f0 : i == 1 ? 0xff8f7a : 0x7fd08a, .75f)); }
          cell(4, M::Translation(101, 205) * M::Scale(1 + .05f * o, 1 - .24f * o, {151, 277}) * M::Skew(-7 * o, 0, {151, 277})); }
        { With a(k, held(2, .08f)); auto wheel = [&](float x, float y, float z, float turn) { cell(1, M::Translation(-50, -50) * M::Rotation(turn, {0, 0}) * M::Scale(z, z) * M::Translation(x + 1, y + 2.4f)); cell(0, M::Translation(-50, -50) * M::Rotation(turn, {0, 0}) * M::Scale(z, z) * M::Translation(x, y)); }; wheel(68.6f, 376.6f, .47f, -gearAt * 360 / .47f + 6); wheel(44.4f, 352.4f, .92f, gearAt * 360); }
        { k.dc->PushLayer(D2D1::LayerParameters1(TILES[5].d(), tiles[5].get()), nullptr); k.dc->FillGeometry(tiles[5].get(), k.ink(rgb(0x1b1a4a, light ? .93f : .55f))); night->SetOpacity(light ? 1 : .7f); k.dc->FillGeometry(tiles[5].get(), night.get()); k.dc->DrawGeometry(tiles[5].get(), dusk.get(), 1.8f); With a(k, held(3, .06f)); moonlight->SetTransform(M::Scale(34, 34) * M::Translation(150, 357)); moonlight->SetOpacity(.55f + .2f * std::sin(t * 1.1f) + .25f * pop[3].x); k.dc->FillEllipse({{150, 357}, 34, 34}, moonlight.get()); moonlight->SetOpacity(1); const float st[7][3]{{165, 338, 1.5f}, {173, 349, 1}, {158, 332, .8f}, {168, 360, 1.1f}, {128, 334, .9f}, {176, 374, .8f}, {126, 381, 1}};
          for (int i = 0; i < 7; i++) { float a = .25f + .75f * std::pow(.5f + .5f * std::sin(t * (1.1f + i * .23f) + i * 2.1f), 2.f), r = st[i][2] * (.7f + .5f * a); float x = st[i][0], y = st[i][1]; k.dot(x, y, r * 1.9f, white(.16f * a)); k.line(x - r * 1.9f, y, x + r * 1.9f, y, .45f, white(a * .9f)); k.line(x, y - r * 1.9f, x, y + r * 1.9f, .45f, white(a * .9f)); k.dot(x, y, r * .6f, white(a)); }
          if (shotLife > 0) { float f = 1 - shotLife, x = shotX - 46 * f, y = 326 + 34 * f; for (int i = 0; i < 8; i++) k.line(x + i * 2.3f, y - i * 1.7f, x + i * 2.3f + 2.3f, y - i * 1.7f - 1.7f, 1.5f - i * .15f, white(shotLife * (1 - i / 8.f))); }
          cell(2, M::Translation(-50, -50) * M::Rotation(sway.x * 180 / PI * 1.3f, {0, -34}) * M::Translation(151, 357)); k.dc->PopLayer(); }
        for (auto& b : sheets) { float a = std::clamp(b.life / .5f, 0.f, 1.f); With o(k, M::Scale(1, std::cos((1.15f - b.life) * 3.2f) * .5f + .5f, {b.x, b.y}) * M::Rotation(b.a, {b.x, b.y})); D2D1_RECT_F r{b.x - 33, b.y - 33, b.x + 33, b.y + 33}; k.dc->DrawBitmap(page.get(), &r, a, D2D1_INTERPOLATION_MODE_LINEAR); }
    }

    // ---- the month: today sends out rings, the squares hop as a wave runs along and shy away from the pointer ----
    D2D1_POINT_2F today{}; float todayR = 10; Spring hop[96][2]; float glow[96]{}, waveAt = -40, waveRest = 2; bool cellsMove = true;
    void where() {                                          // as Calendar.lua lays it out
        SYSTEMTIME n; GetLocalTime(&n); int first = ((n.wDayOfWeek - (n.wDay - 1)) % 7 + 7 + 6) % 7, days = n.wMonth == 2 ? (n.wYear % 4 == 0 && (n.wYear % 100 || n.wYear % 400 == 0) ? 29 : 28) : n.wMonth == 4 || n.wMonth == 6 || n.wMonth == 9 || n.wMonth == 11 ? 30 : 31; bool six = first + days > 35; int i = first + n.wDay - 1;
        today = playing ? D2D1_POINT_2F{221 + 22.3f * (i % 7), 478 + (six ? 15.5f : 18.5f) * (i / 7)} : D2D1_POINT_2F{172 + 30.f * (i % 7), 466 + (six ? 17.f : 20.f) * (i / 7)}; todayR = playing ? 8.3f : 10;
    }
    void todayDraw() {
        Col c = rgb(0xff3b47); for (int i = 0; i < 2; i++) { float f = std::fmod(t / 2.6f + i * .5f, 1.f), r = todayR + 11 * (1 - (1 - f) * (1 - f)); k.dc->DrawEllipse({today, r, r}, k.ink(thin(c, .75f * (1 - f) * (1 - f))), 1.8f * (1 - f) + .3f); }
        float a = t * 1.7f; for (int i = 0; i < 9; i++) { float b = a - i * .13f; k.dot(today.x + std::cos(b) * (todayR + 2.6f), today.y + std::sin(b) * (todayR + 2.6f), 1.35f - i * .12f, thin(i ? c : rgb(0xffb0a8), 1 - i / 9.f)); }
    }
    D2D1_POINT_2F square(int i) const { return playing ? D2D1_POINT_2F{214.6f + (i - 54) / 2 * 7, 566 + (i % 2) * 7.6f} : D2D1_POINT_2F{26.5f + i / 2 * 7, 565.5f + i % 2 * 7.6f}; }
    void cellsStep() {
        if ((waveRest -= dt) < 0) { float a = waveAt; waveAt += 235 * dt; for (int i = playing ? 54 : 0; i < 96; i++) { float x = square(i).x; if (x >= a && x < waveAt) { hop[i][1].v -= grid[i] ? 74 : 40; glow[i] = 1; } } if (waveAt > 420) { waveAt = -20; waveRest = 5.5f; } }
        bool h = over && my > 545 && my < 600; cellsMove = h; for (int i = 0; i < 96; i++) { auto p = square(i); float ax = 0, ay = 0; if (h) { float dx = p.x + 3 - mx, dy = p.y + 3 - my, d = std::hypot(dx, dy) + .5f, f = std::max(0.f, 1 - d / 24); ax = dx / d * f * 9; ay = dy / d * f * 9; } hop[i][0].step(ax, 2 * PI * 2.3f, .24f, dt); hop[i][1].step(ay, 2 * PI * 2.3f, .24f, dt); glow[i] *= std::exp(-3.2f * dt); if (std::abs(hop[i][1].x) + std::abs(hop[i][0].x) > .03f || glow[i] > .03f) cellsMove = true; }
    }
    void cells() {
        static const unsigned L[]{0x141218, 0x1f8a49, 0x17763d, 0x0f6030, 0x084a22}, D[]{0x6fd99a, 0x1f7a45, 0x2fa95c, 0x4fd67c, 0x8bf7a8};
        for (int i = playing ? 54 : 0; i < 96; i++) { auto p = square(i); int v = grid[i]; Col c = rgb((light ? L : D)[v], v ? 1 : light ? .13f : .17f); c = mix(c, v ? rgb(0x5dffa0) : light ? white(.55f) : rgb(0x9dffc8, .5f), glow[i] * (v ? .75f : .6f)); k.rect({p.x + hop[i][0].x, p.y + hop[i][1].x, 5.8f, 6.2f}, 1.1f, c); }
    }

    // ---- the music tile while nothing plays ----
    Spring disc[2], beat; std::vector<Bit> notes; float nextNote = 1;
    void musicStep() {
        bool h = on({14, 626, 172, 92}); disc[0].step(h ? std::clamp((mx - 100) / 60, -1.f, 1.f) * .5f : .10f * std::sin(t * .9f), 2 * PI * 1.1f, .26f, dt); disc[1].step(h ? std::clamp((my - 671) / 45, -1.f, 1.f) * .5f : .08f * std::cos(t * .7f), 2 * PI * 1.1f, .26f, dt); beat.step(on({71, 642, 58, 58}) ? 1 : 0, 2 * PI * 2, .24f, dt);
        if ((nextNote -= dt) < 0) { nextNote = h ? .35f : any(1.6f, 2.8f); bool r = any() > .5f; notes.push_back({100 + (r ? any(24, 34) : any(-34, -24)), 664, r ? any(3, 11) : any(-11, -3), any(-19, -13), 2, 2, any(0, 6), any(9, 13), any() > .5f}); } for (auto& b : notes) { b.a += dt; b.x += (b.vx + 9 * std::sin(b.a * 3)) * dt; b.y += b.vy * dt; b.life -= dt; } std::erase_if(notes, [](auto& b) { return b.life <= 0; });
    }
    void music() {
        for (int side = 0; side < 2; side++) for (int i = 0; i < 18; i++) { float q = side ? i / 17.f : 1 - i / 17.f, env = std::exp(-std::pow((q - .55f) / .33f, 2.f)) * (.40f + .60f * std::abs(std::sin(q * 23 + side))), h = 1.6f + 17 * env * (.62f + .38f * std::sin(t * 2.6f - q * 7)) , x = (side ? 133.f : 20.f) + i * 2.7f; if (on({14, 626, 172, 92})) h += 9 * std::exp(-std::pow((x - mx) / 9, 2.f)); h = std::min(h, 22.f); k.dc->FillRoundedRectangle({{x, 671 - h, x + 1.5f, 671 + h}, .7f, .7f}, side ? barR.get() : barL.get()); }
        for (auto& b : notes) { float a = std::min(1.f, std::min(b.life, b.full - b.life) * 2.2f); With o(k, M::Rotation(14 * std::sin(b.a * 3), {b.x, b.y})); k.text(b.kind ? L"♪" : L"♫", {b.x - 12, b.y - 10, 24, 20}, b.w > 11 ? 13.f : 11.f, 600, light ? rgb(0xc8123c, a * .9f) : rgb(0xff7f95, a * .9f), "c"); }
        float z = 1 + .09f * beat.x + .012f * std::sin(t * 2.6f); With a(k, leaning(disc[0].x, disc[1].x, 100, 671) * M::Scale(z, z, {100, 671}) * M::Translation(-disc[0].x * 4, 1.3f * std::sin(t * 1.3f) - disc[1].x * 4)); cell(5, M::Translation(50, 621)); float gx = 100 + disc[0].x * 46, gy = 655 + disc[1].x * 40; M w = M::Scale(.28f, .28f) * M::Translation(gx, gy); beam->SetTransform(w); k.dc->FillRoundedRectangle({{71, 642, 129, 700}, 14, 14}, beam.get()); beam->SetTransform(M::Identity());
    }

    // ---- light on the glass: round the pointer, and a sheen that passes now and then ----
    float bright = 0, lx = 194, ly = 400, sheen = -1, sheenRest = 4; bool lightMoves = false;
    void lightStep() {
        bright += ((over ? 1.f : 0) - bright) * std::min(1.f, 7 * dt); if (over) { if (!had) { lx = mx; ly = my; } float f = 1 - std::exp(-13 * dt); lx += (mx - lx) * f; ly += (my - ly) * f; } had = over;
        if (sheen < 0) { if ((sheenRest -= dt) < 0) sheen = 0; } else if ((sheen += dt / 2.4f) > 1) { sheen = -1; sheenRest = 13; } bool m = sheen >= 0 || (bright > .01f && (stir > 0 || bright < .99f || std::abs(lx - mx) + std::abs(ly - my) > .3f)); if (lightMoves && !m) stale[LIGHT] = true; lightMoves = m;
    }
    void lights() {
        for (int i = 0; i < 12; i++) { if (playing ? i == 7 || i == 8 : i > 9) continue; R r = TILES[i]; float dx = std::max({r.x - lx, 0.f, lx - r.x - r.w}), dy = std::max({r.y - ly, 0.f, ly - r.y - r.h}); bool near1 = bright > .01f && std::hypot(dx, dy) < 100; if (near1) { beam->SetTransform(M::Translation(lx, ly)); beam->SetOpacity(bright); k.dc->FillGeometry(tiles[i].get(), beam.get()); glint->SetTransform(M::Translation(lx, ly)); glint->SetOpacity(bright); k.dc->DrawGeometry(tiles[i].get(), glint.get(), 1.3f); beam->SetOpacity(1); beam->SetTransform(M::Identity()); }
            if (sheen >= 0) { float x = -330 + 1180 * sheen; sweep->SetTransform(M::Rotation(28) * M::Translation(x, 0)); if (r.y * .53f + r.x < x + 330 + 200) k.dc->FillGeometry(tiles[i].get(), sweep.get()); } }
    }
    void step(float d) { dt = d; t += d; GetLocalTime(&now1); clockStep(); skyStep(); iconsStep(); cellsStep(); musicStep(); lightStep(); stir = std::max(0.f, stir - d); }
    void bakeAll() { clockBake(); iconsBake(); where(); }
    void click() { if (on(TILES[0])) { hand[0].v -= 2.2f; hand[1].v += 4.6f; hand[2].v += 6; } if (on(TILES[1])) for (auto& c : cloud) { c[0].v += any(-90, 90); c[1].v -= any(20, 60); } for (int i = 0; i < 4; i++) if (on(TILES[2 + i])) { pop[i].v -= 9; if (i == 2) gearSpeed += 2.4f; if (i == 3) sway.v += 4; } if (on({71, 642, 58, 58})) { beat.v -= 9; nextNote = 0; } if (over && my > 424 && my < 590) { waveAt = -20; waveRest = 0; } }
    void draw(int i) { switch (i) { case CLOCK: clock(); break; case SKY: sky(); break; case ICONS: icons(); break; case TODAY: todayDraw(); break; case CELLS: cells(); break; case MUSIC: music(); break; case LIGHT: lights(); break; } }
    R at(int i) const { return i == TODAY ? R{today.x - 24, today.y - 24, 48, 48} : PLACE[i]; }
    bool wanted(int i) const { return !(i == MUSIC && playing); }
    bool moves(int i) const { return i == CELLS ? cellsMove : i == LIGHT ? lightMoves : true; }
};

static void ask(std::atomic<ULONGLONG>& next) {              // the weather now, from where the tile's figures come
    if (GetTickCount64() < next) return; next = GetTickCount64() + 1800000; job([&next] { try {
        Str lat = panelValue(L"Lat"), lon = panelValue(L"Lon"); for (auto* s : {&lat, &lon}) if (s->empty() || s->find_first_not_of(L"-.0123456789") != Str::npos) throw 0; auto s = fetchText(L"api.open-meteo.com", L"/v1/forecast?latitude=" + lat + L"&longitude=" + lon + L"&current=weather_code,is_day&timezone=auto");
        auto o = winrt::Windows::Data::Json::JsonObject::Parse(winrt::to_hstring(s)).GetNamedObject(L"current"); weather = (int)o.GetNamedNumber(L"weather_code") + (o.GetNamedNumber(L"is_day") < .5 ? 100 : 0); } catch (...) { next = GetTickCount64() + 60000; } });
}
// Whether any of the skin can be seen: something else lies over all of these places if not.
bool panelSeen(HWND panel, float u) {
    auto s = screens(); for (size_t i = 1; i < s.size(); i++) if (!covered(s[i])) return true;        // its twin is
    RECT r; if (!GetWindowRect(panel, &r)) return false; static const float P[][2]{{40, 40}, {100, 100}, {160, 160}, {230, 40}, {288, 100}, {350, 160}, {49, 255}, {151, 357}, {288, 236}, {288, 380}, {40, 440}, {194, 505}, {350, 570}, {40, 640}, {100, 690}, {250, 640}, {340, 760}};
    for (auto& p : P) { HWND h = GetAncestor(WindowFromPoint({r.left + (LONG)(p[0] * u), r.top + (LONG)(p[1] * u)}), GA_ROOT); wchar_t c[60]{}; if (h == panel || (h && GetClassNameW(h, c, 60) && !wcsncmp(c, L"MacUI", 5))) return true; } return false;
}
struct Pane { Ptr<IDXGISwapChain1> sc; Ptr<IDCompositionVisual> v; Pic page; int x = 0, y = 0, w = 0, h = 0; bool on = false; };
void live() {
    winrt::init_apartment(winrt::apartment_type::multi_threaded); WNDCLASSW c{}; c.lpfnWndProc = DefWindowProcW; c.hInstance = GetModuleHandleW(nullptr); c.lpszClassName = L"MacUILive"; RegisterClassW(&c);
    HWND wnd = nullptr, panel = nullptr; std::unique_ptr<Live> a; Ptr<IDCompositionTarget> target; Ptr<IDCompositionVisual> root; Pane pane[LAYERS]; bool shown = false, rest = false, held = false, inside = false; ULONGLONG checked = 0; std::atomic<ULONGLONG> next{0}; double last = clockNow(); RECT r{}; POINT was{}; float u = 1;
    auto drop = [&] { for (auto& p : pane) p = {}; root = nullptr; target = nullptr; a.reset(); };
    auto build = [&](int i) { auto& p = pane[i]; R b = a->at(i); int x = (int)std::floor(b.x * u), y = (int)std::floor(b.y * u), w = (int)std::ceil(b.w * u) + 1, h = (int)std::ceil(b.h * u) + 1; auto& k = a->k; if (!p.sc) {
            DXGI_SWAP_CHAIN_DESC1 d{}; d.Width = w; d.Height = h; d.Format = DXGI_FORMAT_B8G8R8A8_UNORM; d.SampleDesc.Count = 1; d.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT; d.BufferCount = 2; d.SwapEffect = DXGI_SWAP_EFFECT_FLIP_SEQUENTIAL; d.AlphaMode = DXGI_ALPHA_MODE_PREMULTIPLIED; d.Scaling = DXGI_SCALING_STRETCH; check_hresult(k.dxgi->CreateSwapChainForComposition(k.d3.get(), &d, nullptr, p.sc.put())); check_hresult(k.comp->CreateVisual(p.v.put())); check_hresult(p.v->SetContent(p.sc.get())); check_hresult(root->AddVisual(p.v.get(), FALSE, nullptr));
            Ptr<IDXGISurface> s; check_hresult(p.sc->GetBuffer(0, __uuidof(IDXGISurface), s.put_void())); auto q = D2D1::BitmapProperties1(D2D1_BITMAP_OPTIONS_TARGET | D2D1_BITMAP_OPTIONS_CANNOT_DRAW, D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED)); check_hresult(k.dc->CreateBitmapFromDxgiSurface(s.get(), &q, p.page.put())); p.x = p.y = -1; }
        if (p.x != x || p.y != y) { p.v->SetOffsetX((float)x); p.v->SetOffsetY((float)y); p.x = x; p.y = y; a->stale[i] = true; check_hresult(k.comp->Commit()); } };
    for (;;) {
        MSG q; while (PeekMessageW(&q, nullptr, 0, 0, PM_REMOVE)) DispatchMessageW(&q);
        try {
            ULONGLONG ms = GetTickCount64(); if (ms - checked > 150) {
                checked = ms; panel = panelWindow(); if (wnd && (!IsWindow(wnd) || !panel || GetWindow(wnd, GW_OWNER) != panel)) { drop(); if (IsWindow(wnd)) DestroyWindow(wnd); wnd = nullptr; shown = false; }
                int sh = GetSystemMetrics(SM_CYSCREEN); u = sh / 950.f; if (panel) GetWindowRect(panel, &r); int w = r.right - r.left, h = r.bottom - r.top;
                if (panel && !wnd && w > 50) { wnd = CreateWindowExW(WS_EX_NOREDIRECTIONBITMAP | WS_EX_LAYERED | WS_EX_TRANSPARENT | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE, L"MacUILive", L"", WS_POPUP, r.left, r.top, w, h, panel, nullptr, GetModuleHandleW(nullptr), nullptr); SetLayeredWindowAttributes(wnd, 0, 255, LWA_ALPHA); }
                if (a && (a->light != pale() || a->s != u)) drop(); if (wnd && !a) { a = std::make_unique<Live>(); a->open(folder + L"..\\Glass\\", u); check_hresult(a->k.comp->CreateTargetForHwnd(wnd, TRUE, target.put())); check_hresult(a->k.comp->CreateVisual(root.put())); check_hresult(target->SetRoot(root.get())); check_hresult(a->k.comp->Commit()); }
                bool on = wnd && a && IsWindowVisible(panel); if (on != shown && wnd) { ShowWindow(wnd, on ? SW_SHOWNOACTIVATE : SW_HIDE); shown = on; }
                if (shown) { layOver(wnd, panel, r.left, r.top, w, h); rest = covered() || locked() || !panelSeen(panel, u); if (!rest) { ask(next); if (weather >= 0) a->code = weather; bool on2; { std::lock_guard g(now.lock); on2 = now.on; } if (on2 != a->playing) { a->playing = on2; for (auto& b : a->stale) b = true; } } }
            }
            if (!shown || rest) { MsgWaitForMultipleObjects(0, nullptr, FALSE, 150, QS_ALLINPUT); last = clockNow(); continue; }
            POINT m; GetCursorPos(&m); bool twin = twinPoint(panel, m), moved = m.x != was.x || m.y != was.y; if (moved || ms - checked < 8) { was = m; inside = PtInRect(&r, m); if (inside && !twin) { HWND h = GetAncestor(WindowFromPoint(m), GA_ROOT); wchar_t n[60]{}; inside = h == panel || (h && GetClassNameW(h, n, 60) && !wcsncmp(n, L"MacUI", 5) && wcscmp(n, L"MacUIMission") && wcscmp(n, L"MacUIStage")); } } a->over = inside; a->mx = (m.x - r.left) / u; a->my = (m.y - r.top) / u; if (moved && inside) a->stir = .25f;
            bool down = GetAsyncKeyState(VK_LBUTTON) < 0; if (down && !held && inside) a->click(); held = down;
            double t = clockNow(), d = std::min(t - last, .1); last = t; for (double left = d; left > 1e-5; left -= 1 / 200.) a->step((float)std::min(left, 1 / 200.)); a->bakeAll();
            bool drawn[LAYERS]{}; for (int i = 0; i < LAYERS; i++) {
                bool want = a->wanted(i); if (!want && !pane[i].on) continue; if (want && !a->moves(i) && !a->stale[i] && pane[i].on) continue; build(i); auto& p = pane[i]; auto dc = a->k.dc.get(); a->stale[i] = false; p.on = want;
                dc->SetTarget(p.page.get()); dc->BeginDraw(); dc->SetTransform(M::Identity()); dc->Clear(D2D1::ColorF(0, 0, 0, 0)); dc->SetTextAntialiasMode(D2D1_TEXT_ANTIALIAS_MODE_GRAYSCALE); dc->SetTransform(M::Scale(u, u) * M::Translation((float)-p.x, (float)-p.y)); if (want) a->draw(i); check_hresult(dc->EndDraw()); dc->SetTarget(nullptr); drawn[i] = true;
            }
            a->k.flush(); beat(saving ? 24 : inside ? 72 : 36); for (int i = 0; i < LAYERS; i++) if (drawn[i]) check_hresult(pane[i].sc->Present(0, 0));
        } catch (...) { drop(); Sleep(1000); }
    }
}
// For looking at it without a screen: everything in one raw picture after so many seconds, the pointer at x, y.
void liveShot(const wchar_t* file, const wchar_t* pictures, float size, float seconds, float x, float y, int code, int mode) {
    Live a; a.open(pictures, size); a.code = code; a.playing = mode & 1; UINT W = (UINT)(388 * size), H = (UINT)(820 * size); for (int i = 0; i < seconds * 200; i++) { if (x > 0 && i > seconds * 200 - 80) { a.over = true; a.mx = x; a.my = y; a.stir = 1; if (mode & 2 && i == (int)(seconds * 200) - 40) a.click(); } a.step(1 / 200.f); } a.bakeAll(); auto& k = a.k; auto dc = k.dc.get(); Pic page, out;
    check_hresult(dc->CreateBitmap({W, H}, nullptr, 0, D2D1::BitmapProperties1(D2D1_BITMAP_OPTIONS_TARGET, D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED)), page.put())); dc->SetTarget(page.get());
    auto all = [&] { dc->BeginDraw(); dc->SetTransform(M::Identity()); dc->Clear(D2D1::ColorF(0, 0, 0, 0)); dc->SetTextAntialiasMode(D2D1_TEXT_ANTIALIAS_MODE_GRAYSCALE); dc->SetTransform(M::Scale(size, size)); for (int i = 0; i < LAYERS; i++) if (a.wanted(i)) a.draw(i); check_hresult(dc->EndDraw()); }; all();
    check_hresult(dc->CreateBitmap({W, H}, nullptr, 0, D2D1::BitmapProperties1(D2D1_BITMAP_OPTIONS_CPU_READ | D2D1_BITMAP_OPTIONS_CANNOT_DRAW, D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED)), out.put())); check_hresult(out->CopyFromBitmap(nullptr, page.get(), nullptr)); D2D1_MAPPED_RECT q; check_hresult(out->Map(D2D1_MAP_OPTIONS_READ, &q)); FILE* f = _wfopen(file, L"wb"); if (!f) return; for (UINT i = 0; i < H; i++) fwrite(q.bits + i * q.pitch, 4, W, f); fclose(f);
}
