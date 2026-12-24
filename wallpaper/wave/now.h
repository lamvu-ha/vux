// Shared between the parts of wave.exe
#pragma once
#include <windows.h>
#include <atomic>
#include <memory>
#include <mutex>
#include <string>
#include <vector>
struct Now { std::mutex lock; std::wstring title, artist; bool on = false, playing = false; int version = 0, cover = 0; };
extern Now now;                                   // what is playing: media.cpp
bool covered(); bool covered(const RECT& screen); bool locked();     // by windows: every screen, or this one: wave.cpp
std::vector<RECT> screens(); RECT screenAt(POINT p); RECT screenOf(HWND h); RECT mouseScreen();       // the main one first: screens.cpp
void twins(); bool twinPoint(HWND src, POINT& p); const WPARAM FROM_TWIN = 0x10000;       // the widgets on the other screens, and the mark on what their mouse does: twin.cpp
bool pale();                                      // light glass, as on the menu bar: overlay.cpp
HWND panelWindow();                               // the Panel skin: overlay.cpp
void layOver(HWND wnd, HWND panel, int x, int y, int w, int h);      // keeps a window of ours just over it
int lightNow(); void setLight(int percent);       // screen brightness, below 0 if unknown: pills.cpp
void askMenu(int x, int y);                       // the widgets' menu: desk.cpp
// The colours of the waves (hue.cpp). No colours: the picture's own red. way: 0 still, 1 flowing, 2 one after the other, 3 breathing; speed 0 to 1.
struct Tint { int way = 0; float speed = .5f; std::vector<unsigned> c; }; const size_t MOST_COLOURS = 8;
extern std::atomic<int> tintVersion; Tint tint(); void tintLoad(); double tintPeriod(const Tint& t); void tintLight(const Tint& t, struct _D3DCOLORVALUE* out);
bool saveStill(const std::wstring& path);         // the waves as they are coloured now, as a wallpaper: wave.cpp
void beat(double fps);                            // waits for the screen refresh all parts draw at: wave.cpp
