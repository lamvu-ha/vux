// The colours of the waves, as on a keyboard with lights: which ones, how they move, and the panel to choose them.
#include "desk.h"
#include "now.h"
#include <fstream>
#include <mutex>
#include <sstream>

// ---- what is chosen, kept in mau.txt: "way speed", then the colours ----
static std::mutex lock; static Tint chosen; std::atomic<int> tintVersion{1};
Tint tint() { std::lock_guard l(lock); return chosen; }
static void choose(const Tint& t) { { std::lock_guard l(lock); chosen = t; } tintVersion++; }
void tintLoad() {
    std::ifstream f((folder + L"mau.txt").c_str()); Tint t; if (!(f >> t.way >> t.speed)) return;
    for (std::string s; t.c.size() < MOST_COLOURS && f >> s;) if (s.size() == 6 && s.find_first_not_of("0123456789abcdefABCDEF") == std::string::npos) t.c.push_back((unsigned)std::stoul(s, nullptr, 16));
    t.way = t.c.empty() ? 0 : std::clamp(t.way, 0, 3); t.speed = t.speed >= 0 && t.speed <= 1 ? t.speed : .5f; choose(t);
}
static void save() {
    Tint t = tint(); std::ostringstream o; o << t.way << ' ' << t.speed << '\n'; char b[8]; for (unsigned c : t.c) { snprintf(b, 8, "%06x", c); o << b << '\n'; }
    Str p = folder + L"mau.txt"; { std::ofstream f((p + L".tmp").c_str(), std::ios::binary); f << o.str(); if (!f.good()) return; } MoveFileExW((p + L".tmp").c_str(), p.c_str(), MOVEFILE_REPLACE_EXISTING);
}

// ---- from one colour to the next, as the eye sees it (Oklab), without the grey that lies between opposite ones ----
struct Lab { float l, a, b; };
static float straight(float v) { return v <= .04045f ? v / 12.92f : std::pow((v + .055f) / 1.055f, 2.4f); }
static float curved(float v) { v = std::clamp(v, 0.f, 1.f); return v <= .0031308f ? v * 12.92f : 1.055f * std::pow(v, 1 / 2.4f) - .055f; }
static Lab lab(Col c) {
    float r = straight(c.r), g = straight(c.g), b = straight(c.b), l = std::cbrt(.4122215f * r + .5363325f * g + .0514460f * b), m = std::cbrt(.2119035f * r + .6806995f * g + .1073970f * b), s = std::cbrt(.0883025f * r + .2817188f * g + .6299787f * b);
    return {.2104543f * l + .7936178f * m - .0040720f * s, 1.9779985f * l - 2.4285922f * m + .4505937f * s, .0259040f * l + .7827718f * m - .8086758f * s};
}
static Col back(Lab c) {
    float l = c.l + .3963378f * c.a + .2158038f * c.b, m = c.l - .1055613f * c.a - .0638542f * c.b, s = c.l - .0894842f * c.a - 1.2914855f * c.b; l *= l * l; m *= m * m; s *= s * s;
    return {curved(4.0767417f * l - 3.3077116f * m + .2309699f * s), curved(-1.2684380f * l + 2.6097574f * m - .3413194f * s), curved(-.0041961f * l - .7034186f * m + 1.7076147f * s), 1};
}
static Col between(Col a, Col b, float t) {
    Lab p = lab(a), q = lab(b), m{p.l + (q.l - p.l) * t, p.a + (q.a - p.a) * t, p.b + (q.b - p.b) * t}; float have = std::hypot(m.a, m.b), want = std::hypot(p.a, p.b) * (1 - t) + std::hypot(q.a, q.b) * t;
    if (have > .001f) { float k = std::min(want / have, 1.8f); m.a *= k; m.b *= k; } return back(m);
}
void tintStrip(const std::vector<unsigned>& c, bool ring, Col out[33]) {
    std::vector<Col> v; for (unsigned i : c) v.push_back(rgb(i)); if (v.empty()) v.push_back(rgb(0xff2a2a)); if (ring && v.size() == 1) v.push_back({v[0].r * .30f, v[0].g * .30f, v[0].b * .30f, 1});       // one colour moves as light and dark of itself
    int n = (int)v.size(); for (int i = 0; i < 33; i++) { float x = i / 32.f * (ring ? n : n - 1); int k = std::min((int)x, ring ? n - 1 : std::max(0, n - 2)); out[i] = n == 1 ? v[0] : between(v[k], v[(k + 1) % n], x - k); }
}
// The same for the picture, whose light was made for red: blue is lifted and yellow held back, so that all are about as bright.
void tintLight(const Tint& t, Col* out) {
    tintStrip(t.c, t.way == 1 || t.way == 2, out);
    for (int i = 0; i < 33; i++) { Col& c = out[i]; float l = .299f * c.r + .587f * c.g + .114f * c.b, top = std::max({c.r, c.g, c.b}), up = std::max(0.f, .30f * top - l) / std::max(.01f, top - l), down = 1 - .24f * std::clamp((l - .35f) / .65f, 0.f, 1.f); for (float* v : {&c.r, &c.g, &c.b}) *v = (*v + (top - *v) * up) * down; }
}
double tintPeriod(const Tint& t) { return 30 * std::pow(.1, (double)t.speed) * (t.way == 3 ? .5 : 1); }       // seconds for all the colours to pass

// ---- the panel ----
struct Mixture { const wchar_t* name; std::vector<unsigned> c; };
static const std::vector<Mixture> MIXES{{L"Màu gốc", {}}, {L"Cầu vồng", {0xff2d2d, 0xff9a1f, 0xffe81f, 0x2dff6a, 0x1fd0ff, 0x5a4bff, 0xff3be0}}, {L"Neon", {0xff2bd6, 0x22e6ff, 0x7a3cff}}, {L"Hoàng hôn", {0xff7a3a, 0xff2a88, 0x8a3cff}}, {L"Đại dương", {0x00e5ff, 0x1f7bff, 0x3a3cff}}, {L"Cực quang", {0x2dff9a, 0x12d6ff, 0x9a5bff}},
    {L"Dung nham", {0xffb01f, 0xff5a1f, 0xff1f3a}}, {L"Kẹo ngọt", {0xff8ad8, 0x8ac6ff, 0xb69aff}}, {L"Rừng xanh", {0xb8ff3a, 0x2fe37a, 0x0fb8a0}}, {L"Vàng kim", {0xffe08a, 0xffb52e, 0xff7a1f}}, {L"Cam", {0xff7a1f}}, {L"Vàng", {0xffd21f}},
    {L"Xanh lá", {0x2fe36a}}, {L"Xanh ngọc", {0x1fe0d0}}, {L"Xanh dương", {0x2f86ff}}, {L"Tím", {0x9a4bff}}, {L"Hồng", {0xff4fa8}}, {L"Trắng", {0xffffff}}};
static const wchar_t* WAYS[]{L"Đứng yên", L"Chảy", L"Đổi dần", L"Thở"};
enum { NONE = -1, MIX = 0, CHIP = 100, MORE = 200, LESS, FIELD, BAND, PACE, WAY = 300 };
static struct { Tint t; int at = 0, drag = NONE, hover = NONE, lastWay = 1; float h = 0, s = 1, v = 1; Str typed; } pk;
static const R field{20, 256, 340, 128}, band{20, 396, 340, 18}, pace{84, 510, 212, 24}; static R mixAt(int i) { return {20 + i % 6 * 58.f, 50 + i / 6 * 42.f, 50, 34}; } static R chipAt(int i) { return {20 + i * 43.f, 212, 32, 32}; } static R wayAt(int i) { return {20 + i * 85.f, 460, 85, 34}; } static const R less{210, 180, 30, 26}, code{250, 180, 110, 26};
static Col hsv(float h, float s, float v) { auto f = [&](float n) { float k = std::fmod(n + h * 6, 6.f); return v - v * s * std::clamp(std::min(k, 4 - k), 0.f, 1.f); }; return {f(5), f(3), f(1), 1}; }
static unsigned number(Col c) { auto b = [](float v) { return (unsigned)std::lround(std::clamp(v, 0.f, 1.f) * 255); }; return b(c.r) << 16 | b(c.g) << 8 | b(c.b); }
static unsigned present() { return pk.t.c.empty() ? 0xff2a2a : pk.t.c[pk.at]; }
static void read() {                               // where the chosen colour is in the field
    Col c = rgb(present()); float top = std::max({c.r, c.g, c.b}), low = std::min({c.r, c.g, c.b}), d = top - low; pk.v = top; pk.s = top > 0 ? d / top : 0; if (d > .001f) { float h = top == c.r ? (c.g - c.b) / d : top == c.g ? 2 + (c.b - c.r) / d : 4 + (c.r - c.g) / d; pk.h = (h < 0 ? h + 6 : h) / 6; }
}
static void done() { save(); stillSoon(900); }
static void put(unsigned c) { if (pk.t.c.empty()) { pk.t.c = {c}; pk.at = 0; } else pk.t.c[pk.at] = c; choose(pk.t); }
void hueOpen() { pk.t = tint(); pk.at = 0; pk.drag = pk.hover = NONE; pk.typed.clear(); if (!pk.t.c.empty()) pk.lastWay = pk.t.way; read(); }
static int hueAt(float x, float y) {
    auto in = [&](R r, float e) { return R{r.x - e, r.y - e, r.w + 2 * e, r.h + 2 * e}.has(x, y); }; int n = (int)pk.t.c.size();
    for (size_t i = 0; i < MIXES.size(); i++) if (in(mixAt((int)i), 3)) return MIX + (int)i;
    for (int i = 0; i < std::max(n, 1); i++) if (in(chipAt(i), 4)) return CHIP + i;
    if (n < (int)MOST_COLOURS && in(chipAt(std::max(n, 1)), 4)) return MORE; if (n > 1 && in(less, 2)) return LESS; if (in(field, 4)) return FIELD; if (in(band, 6)) return BAND;
    for (int i = 0; i < 4; i++) if (in(wayAt(i), 0)) return WAY + i; if (pk.t.way && in(pace, 8)) return PACE; return NONE;
}
static void slide(float x, float y) {
    float a = std::clamp((x - field.x) / field.w, 0.f, 1.f), b = std::clamp((y - field.y) / field.h, 0.f, 1.f); if (pk.drag == PACE) { pk.t.speed = std::clamp((x - pace.x) / pace.w, 0.f, 1.f); choose(pk.t); return; }
    if (pk.drag == FIELD) { pk.s = a; pk.v = 1 - b; } if (pk.drag == BAND) { pk.h = std::min(a, .9999f); if (pk.s < .05f) pk.s = 1; if (pk.v < .1f) pk.v = 1; } put(number(hsv(pk.h, pk.s, pk.v)));
}
static void drop(int i) { if (pk.t.c.size() < 2 || i >= (int)pk.t.c.size()) return; pk.t.c.erase(pk.t.c.begin() + i); if (pk.at >= i && pk.at) pk.at--; choose(pk.t); read(); done(); }
bool hueMouse(UINT m, float x, float y) {          // whether it has to be drawn again
    int i = hueAt(x, y);
    if (m == WM_MOUSEMOVE) { if (pk.drag != NONE) { slide(x, y); return true; } bool other = i != pk.hover; pk.hover = i; return other; }
    if (m == WM_LBUTTONUP) { if (pk.drag != NONE) { pk.drag = NONE; done(); } return true; }
    if (m == WM_RBUTTONUP) { if (i >= CHIP && i < MORE) drop(i - CHIP); return true; }
    if (m != WM_LBUTTONDOWN || i == NONE) return false;
    pk.typed.clear(); if (i == FIELD || i == BAND || i == PACE) { pk.drag = i; slide(x, y); return true; }
    if (i < CHIP) { bool first = pk.t.c.empty(); if (!first) pk.lastWay = pk.t.way; pk.t.c = MIXES[i].c; pk.at = 0; if (pk.t.c.empty()) pk.t.way = 0; else if (first) pk.t.way = pk.lastWay; choose(pk.t); read(); done(); }
    else if (i < MORE) { pk.at = pk.t.c.empty() ? 0 : i - CHIP; read(); }
    else if (i == MORE) { if (pk.t.c.empty()) pk.t.c = {0xff2a2a}; pk.t.c.push_back(number(hsv(std::fmod(pk.h + .28f, 1.f), std::max(pk.s, .7f), 1))); pk.at = (int)pk.t.c.size() - 1; choose(pk.t); read(); done(); }
    else if (i == LESS) drop(pk.at); else if (i >= WAY) { pk.t.way = i - WAY; pk.lastWay = pk.t.way; if (pk.t.way && pk.t.c.empty()) pk.t.c = {0xff2a2a}; choose(pk.t); done(); }
    return true;
}
void hueKey(wchar_t c) {                           // a colour's code, typed or pasted
    Str s(1, c); if (c == 22 && OpenClipboard(nullptr)) { s.clear(); if (HANDLE h = GetClipboardData(CF_UNICODETEXT)) if (auto* p = (const wchar_t*)GlobalLock(h)) { s.assign(p, wcsnlen(p, 40)); GlobalUnlock(h); } CloseClipboard(); pk.typed.clear(); }
    for (wchar_t k : s) { if (k == 8) { if (!pk.typed.empty()) pk.typed.pop_back(); } else if (k == L'#') pk.typed.clear(); else if (iswxdigit(k)) pk.typed += k; if (pk.typed.size() == 6) { put((unsigned)std::stoul(pk.typed, nullptr, 16)); pk.typed.clear(); read(); done(); return; } }
}
static Ptr<ID2D1LinearGradientBrush> run(const Col c[33], R r, float a) {
    D2D1_GRADIENT_STOP s[33]; for (int i = 0; i < 33; i++) s[i] = {i / 32.f, thin(c[i], a)}; Ptr<ID2D1GradientStopCollection> k; Ptr<ID2D1LinearGradientBrush> q; check_hresult(g.dc->CreateGradientStopCollection(s, 33, k.put())); check_hresult(g.dc->CreateLinearGradientBrush(D2D1::LinearGradientBrushProperties({r.x, r.y}, {r.x + r.w, r.y + r.h * .4f}), k.get(), q.put())); return q;
}
void hueDraw(float a) {
    bool own = !pk.t.c.empty(); Col c[33]; auto edge = [&](R r, float round, bool on, bool h) { g.dc->DrawRoundedRectangle({r.d(), round, round}, g.ink(pen((h ? .35f : .14f) * a)), 1); if (on) g.dc->DrawRoundedRectangle({{r.x - 3, r.y - 3, r.x + r.w + 3, r.y + r.h + 3}, round + 3, round + 3}, g.ink(pen(.85f * a)), 2); };
    g.text(L"Màu nền", {20, 14, 160, 26}, 17, 700, pen(a)); int named = pk.hover >= 0 && pk.hover < CHIP ? pk.hover : NONE; for (size_t i = 0; i < MIXES.size(); i++) if (named == NONE && MIXES[i].c == pk.t.c) named = (int)i; g.text(named == NONE ? L"Tự phối" : MIXES[named].name, {180, 14, 180, 26}, 13.5f, 500, pen(.65f * a), "r");
    for (size_t i = 0; i < MIXES.size(); i++) { R r = mixAt((int)i); if (i) tintStrip(MIXES[i].c, false, c); else for (int k = 0; k < 33; k++) c[k] = mix(rgb(0xff5a50), rgb(0x8c0f1c), k / 32.f); g.dc->FillRoundedRectangle({r.d(), 17, 17}, run(c, r, a).get()); edge(r, 17, MIXES[i].c == pk.t.c, pk.hover == (int)i); }
    g.text(L"Màu của bạn", {20, 180, 160, 26}, 13.5f, 600, pen(.8f * a)); if (pk.t.c.size() > 1) { if (pk.hover == LESS) g.rect(less, 13, pen(.12f * a)); g.icon(L'\xE74D', less.x + 15, less.y + 13, 14, pen(.75f * a)); }
    wchar_t hex[12]; swprintf(hex, 12, L"#%06X", present()); g.rect(code, 13, pen(.09f * a)); g.text(pk.typed.empty() ? Str(hex) : L"#" + pk.typed + L"|", code, 13, 600, pen(.9f * a), "c");
    int n = std::max(1, (int)pk.t.c.size()); for (int i = 0; i < n; i++) { R r = chipAt(i); g.rect(r, 16, thin(rgb(own ? pk.t.c[i] : 0xff2a2a), a)); edge(r, 16, i == pk.at, pk.hover == CHIP + i); }
    if (n < (int)MOST_COLOURS) { R r = chipAt(n); g.rect(r, 16, pen((pk.hover == MORE ? .20f : .10f) * a)); g.icon(L'\xE710', r.x + 16, r.y + 16, 13, pen(.8f * a)); }
    { auto s = g.shape(field, 14); g.dc->FillGeometry(s.get(), g.ink(thin(hsv(pk.h, 1, 1), a))); g.dc->FillGeometry(s.get(), g.fade(white(a), white(0), field.x, 0, field.x + field.w, 0).get()); g.dc->FillGeometry(s.get(), g.fade(rgb(0, 0), rgb(0, a), 0, field.y, 0, field.y + field.h).get()); g.dc->DrawGeometry(s.get(), g.ink(pen(.14f * a)), 1); }
    for (int i = 0; i < 33; i++) c[i] = hsv(std::min(i / 32.f, .9999f), 1, 1); { D2D1_GRADIENT_STOP s[33]; for (int i = 0; i < 33; i++) s[i] = {i / 32.f, thin(c[i], a)}; Ptr<ID2D1GradientStopCollection> k; Ptr<ID2D1LinearGradientBrush> q; check_hresult(g.dc->CreateGradientStopCollection(s, 33, k.put())); check_hresult(g.dc->CreateLinearGradientBrush(D2D1::LinearGradientBrushProperties({band.x, 0}, {band.x + band.w, 0}), k.get(), q.put())); g.dc->FillRoundedRectangle({band.d(), 9, 9}, q.get()); }
    auto knob = [&](float x, float y, float r, Col in) { g.dot(x, y + 1, r + 1.5f, rgb(0, .30f * a)); g.dot(x, y, r, white(a)); g.dot(x, y, r - 3, thin(in, a)); }; knob(field.x + pk.s * field.w, field.y + (1 - pk.v) * field.h, 10, hsv(pk.h, pk.s, pk.v)); knob(band.x + pk.h * band.w, band.y + 9, 11, hsv(pk.h, 1, 1));
    g.text(L"Hiệu ứng", {20, 428, 160, 26}, 13.5f, 600, pen(.8f * a)); R all = wayAt(0); all.w = 340; g.rect(all, 17, pen(.09f * a)); for (int i = 0; i < 4; i++) { R r = wayAt(i); bool on = i == pk.t.way; if (on) g.rect({r.x + 2, r.y + 2, r.w - 4, r.h - 4}, 15, pale() ? white(.95f * a) : white(.24f * a)); else if (pk.hover == WAY + i) g.rect({r.x + 2, r.y + 2, r.w - 4, r.h - 4}, 15, pen(.07f * a)); g.text(WAYS[i], r, 13.5f, on ? 700 : 400, pen((on ? 1 : .8f) * a), "c"); }
    float dim = pk.t.way ? a : .35f * a, y = pace.y + 12, x = pace.x + pk.t.speed * pace.w; g.text(L"Chậm", {20, pace.y, 56, 24}, 13, 400, pen(.75f * dim)); g.text(L"Nhanh", {304, pace.y, 56, 24}, 13, 400, pen(.75f * dim), "r"); g.rect({pace.x, y - 2.5f, pace.w, 5}, 2.5f, pen(.16f * dim)); g.rect({pace.x, y - 2.5f, x - pace.x, 5}, 2.5f, pen(.75f * dim)); g.dot(x, y + 1, 10, rgb(0, .22f * dim)); g.dot(x, y, 9, white(dim));
}
int hueHover() { return pk.hover; }
