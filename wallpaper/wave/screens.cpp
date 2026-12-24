// The screens of the PC. Rainmeter and the widgets live on the main one; the others show the same (twin.cpp).
#include "now.h"
#include <algorithm>
#include <cstdio>

// MACUI_MAN="x,y,w,h;..." adds screens that are not there, for trying things out on one.
static std::vector<RECT> extra() {
    std::vector<RECT> v; wchar_t s[400]{}; if (!GetEnvironmentVariableW(L"MACUI_MAN", s, 400)) return v;
    for (wchar_t* p = s; p && *p; p = wcschr(p, L';')) { if (*p == L';') p++; int x, y, w, h; if (swscanf(p, L"%d,%d,%d,%d", &x, &y, &w, &h) == 4 && w > 100 && h > 100) v.push_back({x, y, x + w, y + h}); }
    return v;
}
std::vector<RECT> screens() {
    static std::mutex one; static ULONGLONG at = 0; static std::vector<RECT> was; static const std::vector<RECT> more = extra(); std::lock_guard g(one);
    ULONGLONG t = GetTickCount64(); if (!was.empty() && t - at < 100) return was; at = t; was.clear();
    EnumDisplayMonitors(nullptr, nullptr, [](HMONITOR m, HDC, LPRECT, LPARAM p) -> BOOL { MONITORINFO i{}; i.cbSize = sizeof i; if (GetMonitorInfoW(m, &i) && i.rcMonitor.right > i.rcMonitor.left) { auto& v = *(std::vector<RECT>*)p; v.insert(i.dwFlags & MONITORINFOF_PRIMARY ? v.begin() : v.end(), i.rcMonitor); } return TRUE; }, (LPARAM)&was);
    if (was.empty()) was.push_back({0, 0, GetSystemMetrics(SM_CXSCREEN), GetSystemMetrics(SM_CYSCREEN)});
    was.insert(was.end(), more.begin(), more.end()); return was;
}
RECT screenAt(POINT p) {
    auto v = screens(); for (size_t i = v.size(); i--;) if (PtInRect(&v[i], p)) return v[i];
    auto far1 = [&](const RECT& r) { double x = std::max({r.left - p.x, p.x - r.right, 0l}), y = std::max({r.top - p.y, p.y - r.bottom, 0l}); return x * x + y * y; };
    return *std::min_element(v.begin(), v.end(), [&](auto& a, auto& b) { return far1(a) < far1(b); });
}
RECT screenOf(HWND h) { RECT r{}; GetWindowRect(h, &r); return screenAt({(r.left + r.right) / 2, (r.top + r.bottom) / 2}); }
RECT mouseScreen() { POINT p{}; GetCursorPos(&p); return screenAt(p); }
