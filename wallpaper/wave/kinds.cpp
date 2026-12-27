// What each widget shows and does.
#include "desk.h"
#include <shlobj.h>
#include <winhttp.h>
#include <winrt/Windows.Data.Json.h>
#include <winrt/Windows.Foundation.Collections.h>
#include <algorithm>
#include <fstream>
#include <mutex>
#include <sstream>
static const float PI = 3.14159265f;
static SYSTEMTIME local() { SYSTEMTIME t; GetLocalTime(&t); return t; }
static Str num(long long n) { return std::to_wstring(n); }
static int days(int y, int m, int d) { SYSTEMTIME s{(WORD)y, (WORD)m, 0, (WORD)d, 0, 0, 0, 0}; FILETIME f; SystemTimeToFileTime(&s, &f); return (int)(((ULONGLONG)f.dwHighDateTime << 32 | f.dwLowDateTime) / 864000000000ull); }
static const wchar_t* DOW[]{L"CN", L"T2", L"T3", L"T4", L"T5", L"T6", L"T7"};

// ---- clocks ----
static void hands(Ink& g, float x, float y, float r, const SYSTEMTIME& t, Col c, float wide, bool seconds) {
    auto hand = [&](float turn, float len, float w, Col c, float tail = 0) { float a = turn * 2 * PI, s = std::sin(a), k = -std::cos(a); g.line(x - s * tail, y - k * tail, x + s * len, y + k * len, w, c); };
    float m = (t.wMinute + t.wSecond / 60.f) / 60, h = (t.wHour % 12 + m) / 12;
    hand(h, r * .52f, wide, c); hand(m, r * .80f, wide * .85f, c);
    if (seconds) { hand(t.wSecond / 60.f, r * .88f, wide * .32f, rgb(0xff9f2e), r * .16f); g.dot(x, y, wide * .75f, rgb(0xff9f2e)); g.dot(x, y, wide * .32f, rgb(0x2a2533)); } else g.dot(x, y, wide * .7f, c);
}
static void clock(Ink& g, Widget& w, R b) {
    auto t = local(); if (w.sample) t.wHour = 10, t.wMinute = 9, t.wSecond = 36; float x = b.w / 2, y = b.h / 2, r = 77;
    g.dot(x, y, r, pale() ? white(.34f) : Col{0, 0, 0, .34f});
    for (int i = 0; i < 60; i++) { float a = i * PI / 30, s = std::sin(a), k = -std::cos(a); bool big = i % 5 == 0; g.line(x + s * (r - 4), y + k * (r - 4), x + s * (r - (big ? 9.5f : 8)), y + k * (r - (big ? 9.5f : 8)), big ? 1.9f : 1.1f, pen(big ? .95f : .35f)); }
    for (int i = 1; i <= 12; i++) { float a = i * PI / 6, s = std::sin(a), k = -std::cos(a); g.text(num(i), {x + s * 57 - 15, y + k * 57 - 10, 30, 20}, 15.5f, 600, pen(), "c"); }
    g.text(DOW[t.wDayOfWeek] + (L" " + num(t.wDay)), {x - 30, y + 17, 60, 18}, 11.5f, 600, rgb(pale() ? 0x9a1020 : 0xff9f2e), "c"); hands(g, x, y, r, t, pen(), 5, true);
}
struct Place { const wchar_t *name, *zone; };
static const Place PLACES[]{{L"New York", L"Eastern Standard Time"}, {L"Paris", L"Romance Standard Time"}, {L"Tokyo", L"Tokyo Standard Time"}, {L"Sydney", L"AUS Eastern Standard Time"}};
static void world(Ink& g, Widget&, R b) {
    static std::map<Str, DYNAMIC_TIME_ZONE_INFORMATION> zones;
    if (zones.empty()) for (DWORD i = 0;; i++) { DYNAMIC_TIME_ZONE_INFORMATION z; if (EnumDynamicTimeZoneInformation(i, &z)) break; zones[z.TimeZoneKeyName] = z; }
    SYSTEMTIME utc, here = local(); GetSystemTime(&utc);
    auto mins = [](const SYSTEMTIME& t) { return days(t.wYear, t.wMonth, t.wDay) * 1440LL + t.wHour * 60 + t.wMinute; };
    for (int i = 0; i < 4; i++) {
        float x = 48 + i * 88.f, y = 62; auto z = zones.find(PLACES[i].zone); if (z == zones.end()) continue; SYSTEMTIME t; if (!SystemTimeToTzSpecificLocalTimeEx(&z->second, &utc, &t)) continue;
        bool day = t.wHour >= 6 && t.wHour < 18; Col face = day ? white(.95f) : rgb(0x17131f, .92f), ink = day ? rgb(0x1c1a22) : white();
        g.dot(x, y, 37, face); for (int k = 1; k <= 12; k++) { float a = k * PI / 6; g.text(num(k), {x + std::sin(a) * 29.5f - 9, y - std::cos(a) * 29.5f - 7, 18, 14}, 8, 600, ink, "c"); }
        hands(g, x, y, 34, t, ink, 2.6f, true); long long d = mins(t) - mins(here); wchar_t s[40]; swprintf(s, 40, L"%02d:%02d", t.wHour, t.wMinute);
        g.text(PLACES[i].name, {x - 44, 106, 88, 18}, 12.5f, 600, pen(), "c"); g.text(s, {x - 44, 122, 88, 18}, 12.5f, 400, pen(.85f), "c");
        int half = (int)std::lround(d / 30.); Str diff = half == 0 ? L"cùng giờ" : (half > 0 ? L"+" : L"−") + num(std::abs(half) / 2) + (half % 2 ? L",5" : L"") + L" giờ"; g.text(diff, {x - 44, 137, 88, 16}, 10.5f, 400, pen(.62f), "c");
    }
}

// ---- battery, disks, countdown, year ----
static void battery(Ink& g, Widget&, R b) {
    SYSTEM_POWER_STATUS p{}; GetSystemPowerStatus(&p); bool none = p.BatteryFlag & 128 || p.BatteryLifePercent > 100, plug = p.ACLineStatus == 1; int n = none ? 100 : p.BatteryLifePercent;
    Col c = plug || n > 20 ? rgb(pale() ? 0x0f7a35 : 0x5fe27a) : rgb(pale() ? 0xb01220 : 0xff5a52); g.ring(b.w / 2, 74, 47, 10, 0, 1, pen(.13f)); g.ring(b.w / 2, 74, 47, 10, 0, n / 100.f, c);
    g.icon(plug ? L'\xE945' : L'\xE850', b.w / 2, plug ? 46 : 47, 13, c); g.text(none ? L"AC" : num(n) + L"%", {b.w / 2 - 45, 58, 90, 36}, 27, 600, pen(), "c");
    Str s = none ? L"Dùng điện trực tiếp" : plug ? (n >= 100 ? L"Đã sạc đầy" : p.BatteryFlag & 8 ? L"Đang sạc" : L"Đang cắm điện") : L"Đang dùng pin";
    if (!plug && !none && p.BatteryLifeTime != (DWORD)-1) s = L"Còn " + num(p.BatteryLifeTime / 3600) + L" giờ " + num(p.BatteryLifeTime / 60 % 60) + L" phút";
    g.text(s, {6, 134, b.w - 12, 20}, 12.5f, 600, pen(.85f), "c");
}
static Str size(double v) { const wchar_t* u[]{L"GB", L"TB"}; v /= 1 << 30; int i = v >= 1000; if (i) v /= 1024; wchar_t s[40]; swprintf(s, 40, i ? L"%.1f %ls" : L"%.0f %ls", v, u[i]); for (auto& c : Str(s)) (void)c; Str r = s; std::replace(r.begin(), r.end(), L'.', L','); return r; }
static void disks(Ink& g, Widget&, R b) {
    g.icon(L'\xEDA2', 27, 27, 17, pen(.9f)); g.text(L"Ổ đĩa", {42, 16, 110, 22}, 14, 600, pen()); wchar_t all[300]{}; GetLogicalDriveStringsW(299, all); int i = 0; float y = 48;
    for (wchar_t* d = all; *d && i < 3; d += wcslen(d) + 1) {
        ULARGE_INTEGER f, t; if (GetDriveTypeW(d) != DRIVE_FIXED || !GetDiskFreeSpaceExW(d, nullptr, &t, &f) || !t.QuadPart) continue;
        float used = (float)(1 - (double)f.QuadPart / t.QuadPart); Col c = used > .9f ? rgb(0xff5a52) : i == 0 ? rgb(0x4fd0e6) : i == 1 ? rgb(0xf0e344) : rgb(0xc58bff);
        g.text(Str(d, 2) + L"  còn " + size((double)f.QuadPart), {16, y, 140, 17}, 12, 600, pen(.92f)); g.rect({16, y + 20, b.w - 32, 7}, 3.5f, pen(.14f)); g.rect({16, y + 20, std::max(7.f, (b.w - 32) * used), 7}, 3.5f, c); y += 38; i++;
    }
}
struct Event { const wchar_t* name; int y, m, d; unsigned a, b; const wchar_t* sign; };
static const Event TET[]{{L"Tết Đinh Mùi", 2027, 2, 6, 0xff5a4d, 0xc01f3c, L"🌸"}, {L"Tết Mậu Thân", 2028, 1, 26, 0xff5a4d, 0xc01f3c, L"🌸"}, {L"Tết Kỷ Dậu", 2029, 2, 13, 0xff5a4d, 0xc01f3c, L"🌸"}};
static std::vector<Event> events() {
    auto t = local(); int now = days(t.wYear, t.wMonth, t.wDay); std::vector<Event> v; for (auto& e : TET) if (days(e.y, e.m, e.d) >= now) { v.push_back(e); break; }
    auto add = [&](Event e) { if (days(e.y, e.m, e.d) < now) e.y++; v.push_back(e); };
    add({L"Giáng sinh", t.wYear, 12, 25, 0x35b36b, 0x0f6a4a, L"🎄"}); add({L"Năm mới", t.wYear, 1, 1, 0x7a6bff, 0x4a2bc0, L"🎆"}); add({L"Valentine", t.wYear, 2, 14, 0xff6fa5, 0xc9347a, L"💝"}); add({L"Lễ 30/4", t.wYear, 4, 30, 0xffa63d, 0xd9541e, L"🎉"}); add({L"Quốc khánh", t.wYear, 9, 2, 0xff5147, 0xb3171f, L"⭐"}); return v;
}
static void countdown(Ink& g, Widget& w, R b) {
    auto v = events(); auto& e = v[(w.data.empty() ? 0 : _wtoi(w.data.c_str())) % v.size()]; auto t = local(); int n = days(e.y, e.m, e.d) - days(t.wYear, t.wMonth, t.wDay);
    g.dc->FillGeometry(g.shape(b, 26).get(), g.fade(rgb(e.a, .95f), rgb(e.b, .95f), 0, 0, b.w * .5f, b.h).get()); g.text(e.sign, {b.w - 50, 12, 38, 38}, 27, 400, white(), "c");
    g.text(n ? L"CÒN" : L"HÔM NAY", {18, 20, 90, 18}, 12, 700, white(.8f)); g.text(n ? num(n) : L"🎊", {17, 36, 140, 66}, 56, 600, white()); g.text(n ? L"ngày" : L"", {18, 98, 100, 20}, 14, 600, white(.85f));
    g.text(e.name, {18, 119, 146, 22}, 16, 700, white()); wchar_t s[60]; swprintf(s, 60, L"%d tháng %d, %d", e.d, e.m, e.y); g.text(s, {18, 139, 146, 18}, 11.5f, 400, white(.8f));
}
static void nextEvent(Widget& w, float, float) { w.data = num(((w.data.empty() ? 0 : _wtoi(w.data.c_str())) + 1) % events().size()); changed(&w, true); }
static void year(Ink& g, Widget&, R b) {
    auto t = local(); int first = days(t.wYear, 1, 1), all = days(t.wYear + 1, 1, 1) - first, n = days(t.wYear, t.wMonth, t.wDay) - first;       // whole days gone
    g.text(L"Năm " + num(t.wYear), {18, 12, 150, 24}, 16, 700, pen()); g.text(num(n * 100 / all) + L"%  ·  còn " + num(all - n) + L" ngày", {150, 12, b.w - 168, 24}, 12.5f, 600, pen(.72f), "r");
    for (int i = 0; i < all; i++) { float x = 21.5f + i % 37 * 8.8f, y = 47 + i / 37 * 11.8f; g.dot(x, y, i == n ? 3.9f : 2.9f, i < n ? rgb(pale() ? 0xc01830 : 0xff7a8c, .92f) : i == n ? pen() : pen(.17f)); }
}

// ---- notes and tasks: plain text files in Documents, so that any editor will do ----
static Str documents() { PWSTR p = nullptr; Str s; if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_Documents, 0, nullptr, &p))) s = p; CoTaskMemFree(p); s += L"\\Ghi chú màn hình"; CreateDirectoryW(s.c_str(), nullptr); return s; }
static std::string bytes(const Str& path) {
    std::string s; HANDLE h = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, 0, nullptr); if (h == INVALID_HANDLE_VALUE) return s;
    s.resize(200000); DWORD n = 0; ReadFile(h, s.data(), (DWORD)s.size(), &n, nullptr); s.resize(n); CloseHandle(h); return s;
}
static bool put(const Str& path, const Str& text) {
    int n = WideCharToMultiByte(CP_UTF8, 0, text.c_str(), (int)text.size(), nullptr, 0, nullptr, nullptr); std::string s(n, 0); WideCharToMultiByte(CP_UTF8, 0, text.c_str(), (int)text.size(), s.data(), n, nullptr, nullptr);
    HANDLE h = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, 0, nullptr); if (h == INVALID_HANDLE_VALUE) return false; DWORD d = 0; bool ok = WriteFile(h, s.data(), (DWORD)s.size(), &d, nullptr) && d == s.size(); CloseHandle(h); return ok;
}
static Str read(const Str& path) {
    auto s = bytes(path); if (s.size() > 1 && s[0] == '\xff' && s[1] == '\xfe') return Str((const wchar_t*)(s.data() + 2), s.size() / 2 - 1);
    size_t skip = s.rfind("\xef\xbb\xbf", 0) == 0 ? 3 : 0; int n = MultiByteToWideChar(CP_UTF8, 0, s.data() + skip, (int)(s.size() - skip), nullptr, 0); Str r(n, 0); MultiByteToWideChar(CP_UTF8, 0, s.data() + skip, (int)(s.size() - skip), r.data(), n); return r;
}
static std::vector<Str> split(const Str& s, bool blanks) { std::vector<Str> v; std::wstringstream in(s); for (Str l; std::getline(in, l);) { while (!l.empty() && (l.back() == L'\r' || l.back() == L' ')) l.pop_back(); if (blanks || !l.empty()) v.push_back(l); } return v; }
static void newFile(Widget& w, const wchar_t* name, const wchar_t* text) { auto d = documents(); for (int i = 1; i < 200; i++) { w.data = d + L"\\" + name + (i > 1 ? L" " + num(i) : Str()) + L".txt"; if (GetFileAttributesW(w.data.c_str()) == INVALID_FILE_ATTRIBUTES) { put(w.data, text); return; } } }
static const wchar_t *NOTE = L"Ghi chú\r\nBấm vào đây để viết. Lưu lại là chữ hiện ngay trên màn hình.", *TODO = L"Uống nước\r\nTrả lời tin nhắn\r\nTập thể dục 15 phút\r\n[x] Trang trí máy tính";
static void noteFile(Widget& w) { newFile(w, L"Ghi chú", NOTE); } static void todoFile(Widget& w) { newFile(w, L"Việc cần làm", TODO); }
static void editFile(Widget& w) { launch(L"notepad.exe", L"\"" + w.data + L"\""); }
static void note(Ink& g, Widget& w, R b) {
    auto v = split(w.sample ? L"Ý tưởng\r\nChụp ảnh hoàng hôn, mua quà cho mẹ, gọi cho Nam…" : read(w.data), true); Str head = v.empty() ? L"Ghi chú trống" : v[0], body; for (size_t i = 1; i < v.size(); i++) body += v[i] + L"\n";
    auto s = g.shape(b, 26); g.dc->FillGeometry(s.get(), g.ink(rgb(0xfffdf6))); g.dc->PushLayer(D2D1::LayerParameters1({0, 0, b.w, 34}, s.get()), nullptr); g.dc->FillRectangle({0, 0, b.w, 34}, g.fade(rgb(0xffd84a), rgb(0xf7bd1c), 0, 0, 0, 34).get()); g.dc->PopLayer();
    g.icon(L'\xE70F', b.w - 24, 17, 13, rgb(0x5a4300)); g.text(L"Ghi chú", {16, 6, 100, 22}, 13, 700, rgb(0x5a4300)); g.text(head, {16, 42, b.w - 30, 21}, 14.5f, 700, rgb(0x1d1b20)); g.text(body, {16, 63, b.w - 30, b.h - 74}, 12.5f, 400, rgb(0x55525c), "lw");
}
static void openNote(Widget& w, float, float) { if (GetFileAttributesW(w.data.c_str()) == INVALID_FILE_ATTRIBUTES) put(w.data, L""); editFile(w); }
static bool ticked(const Str& l) { return l.size() > 2 && l[0] == L'[' && (l[1] == L'x' || l[1] == L'X') && l[2] == L']'; }
static void todo(Ink& g, Widget& w, R b) {
    w.lines = split(w.sample ? TODO : read(w.data), false); int left = 0; for (auto& l : w.lines) left += !ticked(l);
    g.text(L"Việc cần làm", {16, 12, 120, 22}, 14, 700, rgb(pale() ? 0x6e3a00 : 0xffb340)); g.text(num(left), {b.w - 56, 10, 40, 26}, 20, 700, pen(), "r");
    for (size_t i = 0; i < w.lines.size() && i < 5; i++) {
        float y = 42 + i * 24.f; bool d = ticked(w.lines[i]); Str t = w.lines[i]; if (t.size() > 2 && t[0] == L'[' && t[2] == L']') t = t.substr(3); while (!t.empty() && t[0] == L' ') t.erase(0, 1);
        if (d) { g.dot(24, y + 10, 7.5f, rgb(0xffb340)); g.icon(L'\xE73E', 24, y + 10, 8.5f, rgb(0x2a2230)); } else g.dc->DrawEllipse({{24, y + 10}, 6.9f, 6.9f}, g.ink(pen(.55f)), 1.3f);
        g.text(t, {38, y, b.w - 50, 20}, 12.5f, 600, pen(d ? .42f : .95f));
    }
    if (w.lines.empty()) g.text(L"Bấm để thêm việc", {16, 70, b.w - 32, 20}, 13, 400, pen(.6f), "c");
}
static void tick(Widget& w, float, float y) {
    int i = (int)std::floor((y - 40) / 24); auto now = split(read(w.data), false);
    if (y < 40 || i >= (int)now.size() || i > 4 || now != w.lines) { if (now == w.lines) openNote(w, 0, 0); else changed(&w); return; }       // the file was changed meanwhile: show it first
    auto& l = now[i]; if (ticked(l)) { l = l.substr(3); while (!l.empty() && l[0] == L' ') l.erase(0, 1); } else l = L"[x] " + (l.rfind(L"[ ]", 0) == 0 ? l.substr(l.size() > 3 && l[3] == L' ' ? 4 : 3) : l);
    Str all; for (auto& s : now) all += s + L"\r\n"; put(w.data, all); changed(&w);
}

// ---- weather for the coming days, from where the weather tile gets it ----
struct Day { int code = 3, hi = 0, lo = 0, dow = 0; }; static std::vector<Day> sky; static std::mutex skyLock; static std::atomic<ULONGLONG> skyAt{0}; static std::atomic<bool> skyBusy{false};
Str panelValue(const wchar_t* n) { wchar_t s[80]{}; GetPrivateProfileStringW(L"Variables", n, L"", s, 80, (folder + L"..\\..\\Panel\\Panel.ini").c_str()); return s; }
std::string fetchText(const wchar_t* host, const Str& path) {
    std::string r; HINTERNET s = WinHttpOpen(L"Mozilla/5.0", WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY, nullptr, nullptr, 0), c = s ? WinHttpConnect(s, host, INTERNET_DEFAULT_HTTPS_PORT, 0) : nullptr, q = c ? WinHttpOpenRequest(c, L"GET", path.c_str(), nullptr, nullptr, nullptr, WINHTTP_FLAG_SECURE) : nullptr;
    if (q) WinHttpSetTimeouts(q, 8000, 8000, 8000, 8000);
    if (q && WinHttpSendRequest(q, nullptr, 0, nullptr, 0, 0, 0) && WinHttpReceiveResponse(q, nullptr)) for (DWORD n = 0; r.size() < 200000;) { char b[4096]; if (!WinHttpReadData(q, b, sizeof b, &n) || !n) break; r.append(b, n); }
    for (auto h : {q, c, s}) if (h) WinHttpCloseHandle(h);
    return r;
}
static void fetchSky() {
    if (skyBusy || (skyAt && GetTickCount64() - skyAt < 1800000)) return;
    skyBusy = true; skyAt = GetTickCount64();
    job([] {
        bool ok = false;
        try {
            Str lat = panelValue(L"Lat"), lon = panelValue(L"Lon"); for (auto* s : {&lat, &lon}) if (s->empty() || s->find_first_not_of(L"-.0123456789") != Str::npos) throw 0;
            auto s = fetchText(L"api.open-meteo.com", L"/v1/forecast?latitude=" + lat + L"&longitude=" + lon + L"&daily=weather_code,temperature_2m_max,temperature_2m_min&timezone=auto&forecast_days=6");
            auto d = winrt::Windows::Data::Json::JsonObject::Parse(winrt::to_hstring(s)).GetNamedObject(L"daily"); auto t = d.GetNamedArray(L"time"), c = d.GetNamedArray(L"weather_code"), hi = d.GetNamedArray(L"temperature_2m_max"), lo = d.GetNamedArray(L"temperature_2m_min"); std::vector<Day> v;
            for (UINT i = 0; i < t.Size(); i++) { int y, m, n; Str x(t.GetStringAt(i)); if (swscanf(x.c_str(), L"%d-%d-%d", &y, &m, &n) != 3) throw 0; v.push_back({(int)c.GetNumberAt(i), (int)std::lround(hi.GetNumberAt(i)), (int)std::lround(lo.GetNumberAt(i)), (days(y, m, n) + 1) % 7}); }
            std::lock_guard g(skyLock); sky = v; ok = !v.empty();
        } catch (...) {}
        if (!ok) skyAt = GetTickCount64() - 1800000 + 60000;         // again in a minute
        skyBusy = false; later([] { changed(nullptr); });
    });
}
static void forecast(Ink& g, Widget&, R b) {
    fetchSky(); std::vector<Day> v; { std::lock_guard l(skyLock); v = sky; } Str city = panelValue(L"City"); g.text(city.empty() ? L"Thời tiết" : city, {18, 12, 200, 22}, 15, 700, pen()); g.text(L"Những ngày tới", {190, 12, b.w - 208, 22}, 12.5f, 400, pen(.6f), "r");
    if (v.empty()) { g.text(skyBusy ? L"Đang tải dự báo…" : L"Chưa có mạng", {0, 74, b.w, 24}, 14, 400, pen(.7f), "c"); return; }
    for (size_t i = 0; i < v.size() && i < 6; i++) {
        float x = 12 + i * 56.f; auto& d = v[i]; int c = d.code; const wchar_t* n = c == 0 ? L"clear" : c <= 2 ? L"partly" : c == 3 ? L"cloudy" : c <= 48 ? L"fog" : c >= 95 ? L"storm" : (c >= 71 && c <= 77) || c == 85 || c == 86 ? L"snow" : L"rain";
        g.text(i ? DOW[d.dow] : L"Nay", {x, 42, 56, 18}, 12.5f, 600, pen(i ? .75f : 1), "c"); if (auto p = g.file(folder + L"..\\Glass\\weather-" + n + L".png")) g.dc->DrawBitmap(p.get(), D2D1::RectF(x + 7, 60, x + 49, 102), 1.f, D2D1_INTERPOLATION_MODE_HIGH_QUALITY_CUBIC);
        g.text(num(d.hi) + L"°", {x, 106, 56, 22}, 15, 700, pen(), "c"); g.text(num(d.lo) + L"°", {x, 127, 56, 20}, 13, 400, pen(.55f), "c");
    }
}

// ---- shortcuts ----
static const R SPOT[]{{13, 13, 68, 68}, {91, 13, 68, 68}, {13, 91, 68, 68}, {91, 91, 68, 68}}; static int spot(float x, float y) { for (int i = 0; i < 4; i++) if (SPOT[i].has(x, y)) return i; return -1; }
static void web(Ink& g, Widget&, R) {
    for (auto& r : SPOT) g.dot(r.x + 34, r.y + 34, 34, white(.95f));
    { float x = 47, y = 47; g.ring(x, y, 14.5f, 6, .06f - .16f + 1, 1.1f, rgb(0xea4335)); g.ring(x, y, 14.5f, 6, .68f, .90f, rgb(0xfbbc05)); g.ring(x, y, 14.5f, 6, .36f, .68f, rgb(0x34a853)); g.ring(x, y, 14.5f, 6, .245f, .37f, rgb(0x4285f4)); g.dc->FillRectangle({x, y - 3, x + 17, y + 3}, g.ink(rgb(0x4285f4))); }
    { g.rect({106, 34.5f, 38, 25}, 7, rgb(0xff0033)); g.dc->FillGeometry(g.poly({{120.5f, 41.2f}, {120.5f, 52.8f}, {130.5f, 47}}).get(), g.ink(white())); }
    { g.dot(47, 125, 20, rgb(0x1877f2)); g.text(L"f", {27, 104, 42, 42}, 32, 800, white(), "c"); }
    { g.dot(125, 125, 20, rgb(0x0b0b0f)); g.icon(L'\xEC4F', 124, 124, 21, rgb(0x25f4ee)); g.icon(L'\xEC4F', 126, 126, 21, rgb(0xfe2c55)); g.icon(L'\xEC4F', 125, 125, 21, white()); }
}
static void openWeb(Widget&, float x, float y) { const wchar_t* u[]{L"https://www.google.com/", L"https://www.youtube.com/", L"https://www.facebook.com/", L"https://www.tiktok.com/"}; int i = spot(x, y); if (i >= 0) launch(u[i]); }
static void quick(Ink& g, Widget&, R) {
    const unsigned c[]{0x3d8bff, 0x2f7bf6, 0xff9f2e, 0x8e6bff}; const wchar_t s[]{L'\xE701', L'\xE702', L'\xE722', L'\xE72E'}; const wchar_t* n[]{L"Wi-Fi", L"Bluetooth", L"Chụp hình", L"Khóa máy"};
    for (int i = 0; i < 4; i++) { auto& r = SPOT[i]; g.rect(r, 20, white(pale() ? .26f : .10f)); g.dot(r.x + 34, r.y + 26, 17, rgb(c[i])); g.icon(s[i], r.x + 34, r.y + 26, 17, white()); g.text(n[i], {r.x - 4, r.y + 46, 76, 16}, 10.5f, 600, pen(.9f), "c"); }
}
static void doQuick(Widget&, float x, float y) { switch (spot(x, y)) { case 0: launch(L"ms-settings:network-wifi"); break; case 1: launch(L"ms-settings:bluetooth"); break; case 2: launch(L"ms-screenclip:"); break; case 3: LockWorkStation(); } }

// ---- a timer for working in peace ----
static void timer(Ink& g, Widget& w, R b) {
    double left = w.until ? std::max(0., w.until - clockNow()) : w.rest; if (w.until && left <= 0) { w.until = 0; w.rest = 1500; w.note = L"Xong! Nghỉ chút nhé"; MessageBeep(MB_ICONASTERISK); left = 1500; }
    int s = (int)std::ceil(left); wchar_t t[20]; swprintf(t, 20, L"%02d:%02d", s / 60, s % 60); g.ring(b.w / 2, 78, 54, 7, 0, 1, pen(.13f)); if (left > 0) g.ring(b.w / 2, 78, 54, 7, 0, (float)(left / 1500), rgb(pale() ? 0xc93a1c : 0xff7a5c));
    g.text(t, {b.w / 2 - 50, 56, 100, 34}, 27, 600, pen(), "c"); g.icon(w.until ? L'\xE769' : L'\xE768', b.w / 2, 103, 14, pen(.85f)); g.text(!w.note.empty() ? w.note : w.until ? L"Đang tập trung" : left < 1500 ? L"Tạm dừng" : L"Bấm để bắt đầu", {4, 142, b.w - 8, 18}, 11.5f, 600, pen(.75f), "c");
}
static void startStop(Widget& w, float, float) { w.note.clear(); if (w.until) { w.rest = std::max(1., w.until - clockNow()); w.until = 0; } else w.until = clockNow() + w.rest; changed(&w); }
static void resetTimer(Widget& w) { w.until = 0; w.rest = 1500; w.note.clear(); changed(&w); }

// ---- photos ----
static std::vector<Str> paths(const Str& s) { std::vector<Str> v; for (size_t i = 0; i < s.size();) { size_t j = std::min(s.find(L'?', i), s.size()); if (j > i) v.push_back(s.substr(i, j - i)); i = j + 1; } return v; }
static void loadPhoto(Widget& w, Ink* g) {
    auto v = paths(w.data); if (v.empty() || w.loading) return; Str p = v[w.at % v.size()]; if (w.seen == p) return; w.seen = p; w.loading = true; Widget* me = &w; UINT a = (UINT)(w.kind->w * GetSystemMetrics(SM_CYSCREEN) / 950), b = (UINT)(w.kind->h * GetSystemMetrics(SM_CYSCREEN) / 950);
    job([=] { auto px = std::make_shared<Pixels>(); try { *px = picture(p, a, b); } catch (...) {} later([=] { if (!alive(me)) return; me->loading = false; me->pics.clear(); me->note = px->note; if (px->w) me->pics.push_back(g->pic(*px)); changed(me); }); });
}
static void photo(Ink& g, Widget& w, R b) {
    if (!w.sample) loadPhoto(w, &g);
    if (!w.pics.empty()) {
        g.cover(w.pics[0].get(), b, 26); if (!w.note.empty()) { auto s = g.shape(b, 26); g.dc->PushLayer(D2D1::LayerParameters1({0, b.h - 56, b.w, b.h}, s.get()), nullptr); g.dc->FillRectangle({0, b.h - 56, b.w, b.h}, g.fade({0, 0, 0, 0}, {0, 0, 0, .5f}, 0, b.h - 56, 0, b.h).get()); g.dc->PopLayer(); g.text(w.note, {16, b.h - 32, b.w - 32, 20}, 12, 700, white()); }
        return;
    }
    auto s = g.shape(b, 26); g.dc->FillGeometry(s.get(), g.fade(rgb(0xff9a76), rgb(0x5b3f8f), 0, 0, 0, b.h).get()); g.dc->PushLayer(D2D1::LayerParameters1(b.d(), s.get()), nullptr); g.dot(b.w * .68f, 62, 23, rgb(0xfff0c2));
    g.dc->FillGeometry(g.poly({{-10, b.h}, {b.w * .30f, 78}, {b.w * .62f, b.h}}).get(), g.ink(rgb(0x4a3272))); g.dc->FillGeometry(g.poly({{b.w * .3f, b.h}, {b.w * .72f, 98}, {b.w + 24, b.h}}).get(), g.ink(rgb(0x35235a))); g.dc->PopLayer();
    g.text(w.sample ? L"Ảnh của bạn" : w.loading ? L"Đang mở ảnh…" : w.data.empty() ? L"Bấm để chọn ảnh" : L"Không mở được ảnh", {8, b.h - 34, b.w - 16, 20}, 13, 700, white(), "c");
}
static void choosePhotos(Widget& w) { Widget* me = &w; job([me] { auto v = askPictures(true); Str s; for (auto& p : v) s += (s.empty() ? L"" : L"?") + p; if (!s.empty()) later([me, s] { if (alive(me)) { me->data = s; me->at = 0; me->seen.clear(); changed(me, true); } }); }); }
static void nextPhoto(Widget& w, float, float) { auto v = paths(w.data); if (v.empty()) choosePhotos(w); else if (v.size() > 1) { w.at = (w.at + 1) % (int)v.size(); changed(&w); } }

static void app(Ink& g, Widget& w, R b) {
    if (w.pics.empty() && !w.loading) { w.loading = true; Widget* me = &w; Ink* k = &g; Str id = w.data.substr(0, w.data.find(L'?')); job([=] { auto px = std::make_shared<Pixels>(); try { *px = appIcon(id, 128); } catch (...) {} later([=] { if (alive(me) && px->w) { me->pics.push_back(k->pic(*px)); changed(me); } }); }); }
    if (!w.pics.empty()) g.dc->DrawBitmap(w.pics[0].get(), D2D1::RectF(11, 11, b.w - 11, b.h - 11), 1.f, D2D1_INTERPOLATION_MODE_HIGH_QUALITY_CUBIC);
}
static void openApp(Widget& w, float, float) { launch(L"shell:AppsFolder\\" + w.data.substr(0, w.data.find(L'?'))); }
static void openDisks(Widget&, float, float) { launch(L"shell:MyComputerFolder"); }
static void openBattery(Widget&, float, float) { launch(L"ms-settings:batterysaver"); }
static void openClock(Widget&, float, float) { launch(L"ms-clock:"); }

const Kind appKind{L"app", L"Ứng dụng", L"", L"", 70, 70, 0, app, openApp, nullptr, nullptr, nullptr};
const std::vector<Kind> kinds{
    learnKind,
    {L"photo", L"Ảnh", L"Ảnh bạn chọn, bấm để đổi", L"hinh anh photo", 172, 172, 0, photo, nextPhoto, choosePhotos, L"Chọn ảnh", choosePhotos},
    {L"battery", L"Pin", L"Phần trăm và thời gian còn lại", L"battery sac dien", 172, 172, 20, battery, openBattery, nullptr, nullptr, nullptr},
    {L"forecast", L"Dự báo thời tiết", L"Sáu ngày tới", L"weather mua nang", 360, 172, 600, forecast, nullptr, nullptr, nullptr, nullptr},
    {L"clock", L"Đồng hồ", L"Kim giây và ngày", L"clock gio", 172, 172, 1, clock, openClock, nullptr, nullptr, nullptr},
    {L"count", L"Đếm ngược", L"Tết, Giáng sinh… bấm để đổi", L"tet noel ngay le countdown", 172, 172, 60, countdown, nextEvent, nullptr, nullptr, nullptr},
    {L"world", L"Giờ thế giới", L"Bốn thành phố", L"world clock mui gio", 360, 172, 1, world, openClock, nullptr, nullptr, nullptr},
    {L"note", L"Ghi chú", L"Bấm để viết", L"note giay nho", 172, 172, 1, note, openNote, noteFile, L"Viết ghi chú", editFile},
    {L"todo", L"Việc cần làm", L"Bấm để đánh dấu xong", L"todo nhac nho cong viec", 172, 172, 1, todo, tick, todoFile, L"Sửa danh sách", editFile},
    {L"year", L"Tiến độ năm", L"Mỗi chấm là một ngày", L"year nam lich", 360, 172, 60, year, nullptr, nullptr, nullptr, nullptr},
    {L"web", L"Web", L"Google, YouTube, Facebook, TikTok", L"google youtube facebook tiktok tim kiem mang", 172, 172, 0, web, openWeb, nullptr, nullptr, nullptr},
    {L"quick", L"Phím nhanh", L"Wi-Fi, Bluetooth, chụp hình, khóa", L"wifi bluetooth khoa chup man hinh he thong", 172, 172, 0, quick, doQuick, nullptr, nullptr, nullptr},
    {L"photowide", L"Ảnh ngang", L"Khung rộng gấp đôi", L"hinh anh photo", 360, 172, 0, photo, nextPhoto, choosePhotos, L"Chọn ảnh", choosePhotos},
    {L"timer", L"Tập trung", L"Đồng hồ 25 phút", L"pomodoro hen gio timer", 172, 172, 1, timer, startStop, nullptr, L"Đặt lại 25 phút", resetTimer},
    {L"disks", L"Ổ đĩa", L"Dung lượng còn trống", L"disk o cung bo nho he thong", 172, 172, 60, disks, openDisks, nullptr, nullptr, nullptr},
};
