// The notification icons Windows keeps hidden (tray.cpp).
#pragma once
#include <windows.h>
#include <string>
#include <vector>
struct TrayIcon { std::wstring id, path, tip; GUID guid{}; DWORD uid = 0; RECT at{}; bool sealed = false; std::vector<BYTE> png; };
std::vector<TrayIcon> trayIcons(); bool pressTray(const std::wstring& id, bool menu, std::wstring* log = nullptr);
