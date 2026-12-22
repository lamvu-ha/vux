// Shared between the parts of wave.exe
#pragma once
#include <windows.h>
#include <memory>
#include <mutex>
#include <string>
struct Now { std::mutex lock; std::wstring title, artist; bool on = false, playing = false; int version = 0, cover = 0; };
extern Now now;                                   // what is playing: media.cpp
bool covered(int w, int h); bool locked();        // wave.cpp
bool pale();                                      // light glass, as on the menu bar: overlay.cpp
HWND panelWindow();                               // the Panel skin: overlay.cpp
void layOver(HWND wnd, HWND panel, int x, int y, int w, int h);      // keeps a window of ours just over it
int lightNow(); void setLight(int percent);       // screen brightness, below 0 if unknown: pills.cpp
void askMenu(int x, int y);                       // the widgets' menu: desk.cpp
