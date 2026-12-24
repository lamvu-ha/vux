// Windows' own switcher (three fingers swiped sideways, Ctrl+Alt+Tab, Alt+Tab over a window with
// administrator's rights, whose keys nobody else hears) looking like ours: Windows' stays in charge but is
// made clear, and what it lists and has chosen is read from it and shown as the row of apps.
#include <windows.h>
#include <uiautomation.h>
#include <atomic>
#include <thread>
#include "desk.h"
#include "now.h"

std::atomic<HWND> mirrored{nullptr};                // the window made clear
static std::atomic<HWND> refused{nullptr}; static std::atomic<ULONGLONG> refusedAt{0};
// Clear to the eye, and once its list is found also to the pointer: before, it could not be found.
static void clear(HWND h, bool through) { LONG_PTR x = GetWindowLongPtrW(h, GWL_EXSTYLE) | WS_EX_LAYERED; SetWindowLongPtrW(h, GWL_EXSTYLE, through ? x | WS_EX_TRANSPARENT : x & ~(LONG_PTR)WS_EX_TRANSPARENT); SetLayeredWindowAttributes(h, 0, 0, LWA_ALPHA); }
static void solid(HWND h) { if (!IsWindow(h)) return; SetLayeredWindowAttributes(h, 0, 255, LWA_ALPHA); SetWindowLongPtrW(h, GWL_EXSTYLE, GetWindowLongPtrW(h, GWL_EXSTYLE) & ~(LONG_PTR)(WS_EX_LAYERED | WS_EX_TRANSPARENT)); }

// The switcher's list. It only shows itself to whoever asks what lies at a point of it.
static Ptr<IUIAutomationElement> find(IUIAutomation* a, HWND h) {
    RECT r; if (!GetWindowRect(h, &r)) return nullptr; Ptr<IUIAutomationTreeWalker> up; if (FAILED(a->get_RawViewWalker(up.put()))) return nullptr;
    for (float y : {.5f, .3f, .75f}) for (float x : {.5f, .2f, .8f}) {
        Ptr<IUIAutomationElement> e, p; a->ElementFromPoint({r.left + (LONG)((r.right - r.left) * x), r.top + (LONG)((r.bottom - r.top) * y)}, e.put());
        for (int i = 0; i < 6 && e; i++) { BSTR id = nullptr; e->get_CurrentAutomationId(&id); bool it = id && !wcscmp(id, L"TaskSwitchingWindow"); SysFreeString(id); if (it) return e; p = nullptr; up->GetParentElement(e.get(), p.put()); e = p; }
    }
    return nullptr;
}
static bool read(IUIAutomationElement* top, IUIAutomationCondition* item, IUIAutomationCacheRequest* want, std::vector<Str>& names, int& at) {
    Ptr<IUIAutomationElementArray> l; int n = 0; if (FAILED(top->FindAllBuildCache(TreeScope_Descendants, item, want, l.put())) || !l || FAILED(l->get_Length(&n))) return false; names.clear(); at = -1;
    for (int i = 0; i < n; i++) { Ptr<IUIAutomationElement> e; if (FAILED(l->GetElement(i, e.put()))) return false; BSTR s = nullptr; BOOL on = FALSE; e->get_CachedName(&s); e->get_CachedHasKeyboardFocus(&on); names.push_back(s ? s : L""); SysFreeString(s); if (on) at = i; }
    return n > 0;
}
static void follow(HWND h) {
    Ptr<IUIAutomation> a; Ptr<IUIAutomationElement> top; Ptr<IUIAutomationCondition> item; Ptr<IUIAutomationCacheRequest> want; VARIANT v; v.vt = VT_I4; v.lVal = UIA_ListItemControlTypeId;
    bool ok = SUCCEEDED(CoCreateInstance(__uuidof(CUIAutomation), nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(a.put()))) && SUCCEEDED(a->CreatePropertyCondition(UIA_ControlTypePropertyId, v, item.put())) && SUCCEEDED(a->CreateCacheRequest(want.put()));
    if (ok) { want->AddProperty(UIA_NamePropertyId); want->AddProperty(UIA_HasKeyboardFocusPropertyId); }
    ULONGLONG since = GetTickCount64(), gone = 0; std::vector<Str> names, was; int at = -1, old = -2, bad = 0; bool shown = false, asked = false;
    while (ok) {
        ULONGLONG t = GetTickCount64(); if (!IsWindow(h)) break;
        // It fades out, and may be back at once. After Escape Windows leaves the keys with it, unseen: they go back to the window before.
        if (!IsWindowVisible(h)) { if (shown) { shown = false; later([] { rowMirrorEnd(); }); } if (!gone) { gone = t; asked = false; } if (!asked && t - gone > 120 && GetForegroundWindow() == h) { asked = true; later([h] { rowBack(h); }); } if (t - gone > 350) break; Sleep(8); continue; }
        if (gone) { gone = 0; since = t; top = nullptr; was.clear(); old = -2; bad = 0; }
        if (!top) { clear(h, false); top = find(a.get(), h); if (!top) { if (t - since > 400) { ok = false; break; } Sleep(10); continue; } clear(h, true); }
        if (!read(top.get(), item.get(), want.get(), names, at)) { if (++bad > 25) { ok = false; break; } if (bad > 8) top = nullptr; Sleep(10); continue; }
        bad = 0; if (names != was || (at != old && at >= 0)) { was = names; old = at; shown = true; later([names, at] { rowMirror(names, at); }); }
        Sleep(16);
    }
    if (shown) later([] { rowMirrorEnd(); }); if (!ok) { refused = h; refusedAt = GetTickCount64(); }
    solid(h); mirrored = nullptr;
}
bool mirrorStart(HWND h) {                           // false: not a window for this
    if (mirrored == h) return true; RECT r; if (!IsWindowVisible(h) || !GetWindowRect(h, &r) || [&] { RECT s = screenOf(h); return r.right - r.left < (s.right - s.left) * 9 / 10 || r.bottom - r.top < (s.bottom - s.top) * 8 / 10; }()) return false;
    if (refused == h && GetTickCount64() - refusedAt < 1500) return false; HWND none = nullptr; if (!mirrored.compare_exchange_strong(none, h)) return false;
    clear(h, false); std::thread([h] { (void)CoInitializeEx(nullptr, COINIT_MULTITHREADED); follow(h); CoUninitialize(); }).detach(); return true;
}
void mirrorLeave() { if (HWND h = mirrored) solid(h); }
