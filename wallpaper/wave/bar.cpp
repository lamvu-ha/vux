// The cards that drop from the icons of the menu bar, as on macOS. Muelle asks for them (cards.rs
// there): battery, sound, Wi-Fi, Bluetooth, the control centre, the calendar, the keyboard.
#include "desk.h"
#include <initguid.h>
#include <dwmapi.h>
#include <windowsx.h>
#include <endpointvolume.h>
#include <mmdeviceapi.h>
#include <functiondiscoverykeys_devpkey.h>
#include <powrprof.h>
#include <shlobj.h>
#include <shlwapi.h>
#include <tlhelp32.h>
#include <wincodec.h>
#include <wlanapi.h>
#include <winrt/Windows.Devices.Bluetooth.h>
#include <winrt/Windows.Devices.Enumeration.h>
#include <winrt/Windows.Devices.Radios.h>
#include <winrt/Windows.Foundation.Collections.h>
#include <algorithm>
#include <mutex>
#include <set>
#include <thread>
#include "now.h"
#include "tray.h"
enum { NONE, BATTERY, SOUND, WIFI, TOOTH, CENTRE, CALENDAR, KEYS, HIDDEN };
static void work(std::function<void()> f) { std::thread([f] { winrt::init_apartment(winrt::apartment_type::multi_threaded); try { f(); } catch (...) {} winrt::uninit_apartment(); }).detach(); }
static Str num(int n) { return std::to_wstring(n); }
static const Col BLUE = rgb(0x0a84ff);

// ---- what the cards show; touched by the drawing thread only ----
struct Net { Str name, profile; int bars = 0; bool safe = false, on = false; };
struct Gear { Str name; wchar_t sign = L'\xE702'; bool on = false; };
struct Speaker { Str id, name; bool on = false; wchar_t sign = L'\xE7F5'; };
struct Icon { Str id, name; Pic pic; };
struct Hog { Str name; float cpu = 0; Pic pic; };
static struct Facts { std::vector<Net> nets; bool air = false, airKnown = false, tooth = false, toothKnown = false; std::vector<Gear> gears; std::vector<Speaker> speakers; std::vector<Hog> hogs; std::vector<Icon> icons; bool hogsKnown = false; float volume = 0; bool mute = false, sound = false; int mode = -1; bool dark = true; Str joining; } facts;
static void again(); static std::atomic<bool> netBusy{false}, gearBusy{false}, hogBusy{false}, iconBusy{false}; static ULONGLONG radioSet = 0;

static winrt::Windows::Devices::Radios::Radio radio(winrt::Windows::Devices::Radios::RadioKind k) { for (auto r : winrt::Windows::Devices::Radios::Radio::GetRadiosAsync().get()) if (r.Kind() == k) return r; return nullptr; }
static void setRadio(bool wifi, bool on) {
    (wifi ? facts.air : facts.tooth) = on; radioSet = GetTickCount64(); again();
    work([=] { using namespace winrt::Windows::Devices::Radios; if (auto r = radio(wifi ? RadioKind::WiFi : RadioKind::Bluetooth)) r.SetStateAsync(on ? RadioState::On : RadioState::Off).get(); });
}
struct Wlan { HANDLE h = nullptr; GUID id{}; bool ok = false; Wlan() { DWORD v; WLAN_INTERFACE_INFO_LIST* l = nullptr; if (WlanOpenHandle(2, nullptr, &v, &h) || WlanEnumInterfaces(h, nullptr, &l)) return; if (l->dwNumberOfItems) { id = l->InterfaceInfo[0].InterfaceGuid; ok = true; } WlanFreeMemory(l); } ~Wlan() { if (h) WlanCloseHandle(h, nullptr); } };
static void readNets(bool scan) {
    if (netBusy.exchange(true)) return;
    work([scan] {
        std::vector<Net> v; bool on = false, known = false;
        try { using namespace winrt::Windows::Devices::Radios; if (auto r = radio(RadioKind::WiFi)) { known = true; on = r.State() == RadioState::On; } } catch (...) {}
        { Wlan w; if (w.ok) { if (scan) WlanScan(w.h, &w.id, nullptr, nullptr, nullptr); WLAN_AVAILABLE_NETWORK_LIST* l = nullptr;
            if (!WlanGetAvailableNetworkList(w.h, &w.id, 0, nullptr, &l)) { for (DWORD i = 0; i < l->dwNumberOfItems; i++) { auto& n = l->Network[i]; if (!n.dot11Ssid.uSSIDLength) continue; wchar_t s[64]{}; MultiByteToWideChar(CP_UTF8, 0, (char*)n.dot11Ssid.ucSSID, n.dot11Ssid.uSSIDLength, s, 63); Net x{s, n.strProfileName, (int)n.wlanSignalQuality, n.bSecurityEnabled != FALSE, (n.dwFlags & WLAN_AVAILABLE_NETWORK_CONNECTED) != 0};
                auto o = std::find_if(v.begin(), v.end(), [&](Net& y) { return y.name == x.name; }); if (o == v.end()) v.push_back(x); else { o->on |= x.on; o->bars = std::max(o->bars, x.bars); if (o->profile.empty()) o->profile = x.profile; } } WlanFreeMemory(l); } } }
        std::sort(v.begin(), v.end(), [](const Net& a, const Net& b) { return std::tuple(!a.on, a.profile.empty(), -a.bars) < std::tuple(!b.on, b.profile.empty(), -b.bars); });
        netBusy = false; later([=] { facts.nets = v; if (GetTickCount64() - radioSet > 2500) facts.air = on; facts.airKnown = known; for (auto& n : v) if (n.on && n.name == facts.joining) facts.joining.clear(); again(); });
    });
}
static void join(const Net& n) {
    if (n.on) return;
    if (n.profile.empty()) { launch(L"ms-availablenetworks:"); card(NONE, 0, 0); return; }         // a new network: Windows asks for its password
    facts.joining = n.name; again(); work([n] { Wlan w; WLAN_CONNECTION_PARAMETERS p{}; p.wlanConnectionMode = wlan_connection_mode_profile; p.strProfile = n.profile.c_str(); p.dot11BssType = dot11_BSS_type_any; DWORD e = w.ok ? WlanConnect(w.h, &w.id, &p, nullptr) : 1; Sleep(e ? 0 : 9000); later([n] { if (facts.joining == n.name) { facts.joining.clear(); again(); } }); });
}
static void readGears() {
    if (gearBusy.exchange(true)) return;
    work([] {
        using namespace winrt::Windows::Devices; std::vector<Gear> v; bool on = false, known = false;
        try { if (auto r = radio(Radios::RadioKind::Bluetooth)) { known = true; on = r.State() == Radios::RadioState::On; } } catch (...) {}
        auto put = [&](Str name, bool c, wchar_t s) { if (name.empty()) return; for (auto& g : v) if (g.name == name) { g.on |= c; return; } v.push_back({name, s, c}); };
        try { for (auto d : Enumeration::DeviceInformation::FindAllAsync(Bluetooth::BluetoothDevice::GetDeviceSelectorFromPairingState(true)).get()) if (auto b = Bluetooth::BluetoothDevice::FromIdAsync(d.Id()).get()) { auto m = b.ClassOfDevice().MajorClass(); using M = Bluetooth::BluetoothMajorClass; put(Str(d.Name()), b.ConnectionStatus() == Bluetooth::BluetoothConnectionStatus::Connected, m == M::AudioVideo ? L'\xE7F6' : m == M::Phone ? L'\xE8EA' : m == M::Computer ? L'\xE7F8' : m == M::Peripheral ? L'\xE962' : L'\xE702'); } } catch (...) {}
        try { for (auto d : Enumeration::DeviceInformation::FindAllAsync(Bluetooth::BluetoothLEDevice::GetDeviceSelectorFromPairingState(true)).get()) if (auto b = Bluetooth::BluetoothLEDevice::FromIdAsync(d.Id()).get()) { int a = b.Appearance().Category(), k = b.Appearance().SubCategory(); put(Str(d.Name()), b.ConnectionStatus() == Bluetooth::BluetoothConnectionStatus::Connected, a == 15 ? (k == 1 ? L'\xE92E' : k == 2 ? L'\xE962' : L'\xE7FC') : L'\xE702'); } } catch (...) {}
        std::stable_sort(v.begin(), v.end(), [](const Gear& a, const Gear& b) { return a.on > b.on; }); gearBusy = false; later([=] { facts.gears = v; if (GetTickCount64() - radioSet > 2500) facts.tooth = on; facts.toothKnown = known; again(); });
    });
}
MIDL_INTERFACE("f8679f50-850a-41cf-9c72-430f290290c8") IPolicyConfig : public IUnknown {          // how Windows' own sound page picks a device
    virtual HRESULT STDMETHODCALLTYPE a0() = 0; virtual HRESULT STDMETHODCALLTYPE a1() = 0; virtual HRESULT STDMETHODCALLTYPE a2() = 0; virtual HRESULT STDMETHODCALLTYPE a3() = 0; virtual HRESULT STDMETHODCALLTYPE a4() = 0;
    virtual HRESULT STDMETHODCALLTYPE a5() = 0; virtual HRESULT STDMETHODCALLTYPE a6() = 0; virtual HRESULT STDMETHODCALLTYPE a7() = 0; virtual HRESULT STDMETHODCALLTYPE a8() = 0; virtual HRESULT STDMETHODCALLTYPE a9() = 0;
    virtual HRESULT STDMETHODCALLTYPE SetDefaultEndpoint(PCWSTR id, ERole role) = 0;
};
__CRT_UUID_DECL(IPolicyConfig, 0xf8679f50, 0x850a, 0x41cf, 0x9c, 0x72, 0x43, 0x0f, 0x29, 0x02, 0x90, 0xc8)
static const CLSID POLICY{0x870af99c, 0x171d, 0x4f9e, {0xaf, 0x0d, 0xe6, 0x3d, 0xf4, 0x0c, 0x2b, 0xc9}};
static Ptr<IAudioEndpointVolume> knob;
static void readSound() {
    facts.speakers.clear(); knob = nullptr; facts.sound = false; Ptr<IMMDeviceEnumerator> e; Ptr<IMMDevice> d; Ptr<IMMDeviceCollection> c; UINT n = 0; Str now;
    if (FAILED(CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL, IID_PPV_ARGS(e.put())))) return;
    if (SUCCEEDED(e->GetDefaultAudioEndpoint(eRender, eMultimedia, d.put()))) { PWSTR s = nullptr; if (SUCCEEDED(d->GetId(&s))) now = s; CoTaskMemFree(s); BOOL m = FALSE; facts.sound = SUCCEEDED(d->Activate(__uuidof(IAudioEndpointVolume), CLSCTX_ALL, nullptr, knob.put_void())) && SUCCEEDED(knob->GetMasterVolumeLevelScalar(&facts.volume)) && SUCCEEDED(knob->GetMute(&m)); facts.mute = m; }
    if (SUCCEEDED(e->EnumAudioEndpoints(eRender, DEVICE_STATE_ACTIVE, c.put()))) c->GetCount(&n);
    for (UINT i = 0; i < n; i++) { Ptr<IMMDevice> x; PWSTR s = nullptr; Ptr<IPropertyStore> p; if (FAILED(c->Item(i, x.put())) || FAILED(x->GetId(&s))) continue; Speaker k; k.id = s; CoTaskMemFree(s); PROPVARIANT v; PropVariantInit(&v); if (SUCCEEDED(x->OpenPropertyStore(STGM_READ, p.put())) && SUCCEEDED(p->GetValue(PKEY_Device_FriendlyName, &v)) && v.vt == VT_LPWSTR) k.name = v.pwszVal; PropVariantClear(&v); PropVariantInit(&v);
        if (p && SUCCEEDED(p->GetValue(PKEY_AudioEndpoint_FormFactor, &v)) && v.vt == VT_UI4) k.sign = v.ulVal == Headphones || v.ulVal == Headset ? L'\xE7F6' : v.ulVal == 9 ? L'\xE7F4' : L'\xE7F5'; PropVariantClear(&v); k.on = k.id == now; facts.speakers.push_back(k); }
}
static void setVolume(float x) { facts.volume = x; if (!knob) return; knob->SetMasterVolumeLevelScalar(x, nullptr); if (facts.mute && x > 0) { facts.mute = false; knob->SetMute(FALSE, nullptr); } }
static void toggleMute() { facts.mute = !facts.mute; if (knob) knob->SetMute(facts.mute, nullptr); again(); }
static void useSpeaker(Str id) { Ptr<IPolicyConfig> p; if (SUCCEEDED(CoCreateInstance(POLICY, nullptr, CLSCTX_ALL, __uuidof(IPolicyConfig), p.put_void()))) for (auto r : {eConsole, eMultimedia, eCommunications}) p->SetDefaultEndpoint(id.c_str(), r); readSound(); again(); }

static const GUID MODES[]{{0x961cc777, 0x2547, 0x4f9d, {0x81, 0x74, 0x7d, 0x86, 0x18, 0x1b, 0x8a, 0x7a}}, {}, {0xded574b5, 0x45a0, 0x4f42, {0x87, 0x37, 0x46, 0x34, 0x5c, 0x09, 0xc2, 0x38}}};
template <class F> static F power(const char* n) { static HMODULE m = LoadLibraryW(L"powrprof.dll"); return (F)(void*)GetProcAddress(m, n); }
static void readMode() { GUID a{}; facts.mode = -1; if (auto f = power<DWORD(WINAPI*)(GUID*)>("PowerGetEffectiveOverlayScheme"); f && !f(&a)) for (int i = 0; i < 3; i++) if (a == MODES[i]) facts.mode = i; }
static void setMode(int i) { if (auto f = power<DWORD(WINAPI*)(GUID)>("PowerSetActiveOverlayScheme")) f(MODES[i]); readMode(); again(); }
static Str describe(const Str& path) {
    DWORD z, n = GetFileVersionInfoSizeW(path.c_str(), &z); std::vector<BYTE> b(n); struct L { WORD a, b; }* t; UINT k; if (n && GetFileVersionInfoW(path.c_str(), 0, n, b.data()) && VerQueryValueW(b.data(), L"\\VarFileInfo\\Translation", (void**)&t, &k) && k >= 4) { wchar_t q[80]; swprintf(q, 80, L"\\StringFileInfo\\%04x%04x\\FileDescription", t->a, t->b); wchar_t* s; if (VerQueryValueW(b.data(), q, (void**)&s, &k) && k > 1 && *s) return s; }
    Str f = path.substr(path.find_last_of(L'\\') + 1); return f.substr(0, f.find_last_of(L'.'));
}
static Pixels own(const Str& p) { Pixels px; Ptr<IShellItemImageFactory> f; HBITMAP bm = nullptr; if (SUCCEEDED(SHCreateItemFromParsingName(p.c_str(), nullptr, IID_PPV_ARGS(f.put()))) && SUCCEEDED(f->GetImage({64, 64}, SIIGBF_ICONONLY, &bm))) { BITMAPINFO i{}; i.bmiHeader = {sizeof(BITMAPINFOHEADER), 64, -64, 1, 32, BI_RGB, 0, 0, 0, 0, 0}; px.w = px.h = 64; px.p.resize(64 * 64 * 4); HDC dc = GetDC(nullptr); GetDIBits(dc, bm, 0, 64, px.p.data(), &i, DIB_RGB_COLORS); ReleaseDC(nullptr, dc); DeleteObject(bm); for (size_t k = 0; k < px.p.size(); k += 4) for (int q = 0; q < 3; q++) px.p[k + q] = std::min(px.p[k + q], px.p[k + 3]); } return px; }              // the icon of a program itself
static void readHogs() {
    if (hogBusy.exchange(true)) return;
    work([] {
        struct P { Str path; ULONGLONG t = 0; }; auto all = [] { std::map<DWORD, P> m; HANDLE s = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0); PROCESSENTRY32W e{sizeof e}; if (Process32FirstW(s, &e)) do { if (e.th32ProcessID == GetCurrentProcessId()) continue; HANDLE h = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, e.th32ProcessID); if (!h) continue; FILETIME a, b, k, u; wchar_t p[MAX_PATH]; DWORD n = MAX_PATH; if (GetProcessTimes(h, &a, &b, &k, &u) && QueryFullProcessImageNameW(h, 0, p, &n)) m[e.th32ProcessID] = {p, ((ULONGLONG)k.dwHighDateTime << 32 | k.dwLowDateTime) + ((ULONGLONG)u.dwHighDateTime << 32 | u.dwLowDateTime)}; CloseHandle(h); } while (Process32NextW(s, &e)); CloseHandle(s); return m; };
        auto a = all(); double t = clockNow(); Sleep(1200); auto b = all(); t = clockNow() - t; std::map<Str, double> sum; for (auto& [id, p] : b) if (auto o = a.find(id); o != a.end() && o->second.path == p.path && p.t > o->second.t) sum[p.path] += (p.t - o->second.t) / 1e7 / t * 100; SYSTEM_INFO si; GetSystemInfo(&si);
        std::vector<std::pair<double, Str>> v; for (auto& [p, c] : sum) if (c > 6) v.push_back({c, p}); std::sort(v.rbegin(), v.rend()); if (v.size() > 3) v.resize(3); auto out = std::make_shared<std::vector<std::pair<Hog, Pixels>>>();
        for (auto& [c, p] : v) { Hog h; h.cpu = (float)(c / si.dwNumberOfProcessors); h.name = describe(p); out->push_back({h, own(p)}); }
        hogBusy = false; later([out] { facts.hogs.clear(); for (auto& [h, px] : *out) { if (px.w) h.pic = g.pic(px); facts.hogs.push_back(h); } facts.hogsKnown = true; again(); });
    });
}
static Pixels unpack(const std::vector<BYTE>& png) {
    Pixels p; if (png.empty()) return p; Ptr<IWICImagingFactory> f; Ptr<IWICStream> s; Ptr<IWICBitmapDecoder> d; Ptr<IWICBitmapFrameDecode> b; Ptr<IWICFormatConverter> c; UINT w = 0, h = 0;
    if (FAILED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_ALL, IID_PPV_ARGS(f.put()))) || FAILED(f->CreateStream(s.put())) || FAILED(s->InitializeFromMemory((BYTE*)png.data(), (DWORD)png.size())) || FAILED(f->CreateDecoderFromStream(s.get(), nullptr, WICDecodeMetadataCacheOnDemand, d.put())) || FAILED(d->GetFrame(0, b.put())) || FAILED(f->CreateFormatConverter(c.put())) || FAILED(c->Initialize(b.get(), GUID_WICPixelFormat32bppPBGRA, WICBitmapDitherTypeNone, nullptr, 0, WICBitmapPaletteTypeCustom)) || FAILED(c->GetSize(&w, &h)) || !w || w > 512 || h > 512) return p;
    p.p.resize(w * h * 4); if (SUCCEEDED(c->CopyPixels(nullptr, w * 4, (UINT)p.p.size(), p.p.data()))) p.w = w, p.h = h;
    double sum = 0, light = 0, hue = 0; for (size_t i = 0; i < p.p.size(); i += 4) { auto* q = &p.p[i]; sum += q[3]; light += (q[0] + q[1] + q[2]) / 3.; hue += std::max({q[0], q[1], q[2]}) - std::min({q[0], q[1], q[2]}); }
    if (sum > 0 && hue / sum < .1 && (facts.dark ? light / sum < .28 : light / sum > .8)) for (size_t i = 0; i < p.p.size(); i += 4) for (int k = 0; k < 3; k++) p.p[i + k] = p.p[i + 3] - std::min(p.p[i + k], p.p[i + 3]);      // drawn for a flyout of the other tone
    return p;
}
static void readIcons() {
    if (iconBusy.exchange(true)) return;
    work([] { auto out = std::make_shared<std::vector<std::pair<Icon, Pixels>>>(); for (auto& t : trayIcons()) { Icon i{t.id, describe(t.path), nullptr}; if (!t.tip.empty() && i.name.find(L'.') != Str::npos) i.name = t.tip.substr(0, t.tip.find(L'\n')); if (t.path.size() > 12 && !_wcsicmp(t.path.c_str() + t.path.size() - 12, L"explorer.exe")) i.name = L"Rút thiết bị"; bool typing = StrStrIW(t.path.c_str(), L"unikey");      // its icon tells the mode, and what Windows remembers of it is old
        out->push_back({i, typing ? own(t.path) : unpack(t.png)}); }
        std::sort(out->begin(), out->end(), [](auto& a, auto& b) { return CompareStringEx(LOCALE_NAME_USER_DEFAULT, NORM_IGNORECASE, a.first.name.c_str(), -1, b.first.name.c_str(), -1, nullptr, nullptr, 0) == CSTR_LESS_THAN; }); iconBusy = false; later([out] { if (!cardOpen()) return; facts.icons.clear(); for (auto& [i, p] : *out) { if (p.w) i.pic = g.pic(p); facts.icons.push_back(i); } again(); }); });
}
static const wchar_t THEME[] = L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize";
static void readDark() { DWORD v = 1, n = 4; RegGetValueW(HKEY_CURRENT_USER, THEME, L"AppsUseLightTheme", RRF_RT_REG_DWORD, nullptr, &v, &n); facts.dark = !v; }
// The ink of what lies on a card, in the tone Windows is in; faint fills need less of black than of white.
static Col fore(float a = 1) { return facts.dark ? white(a) : Col{.05f, .04f, .07f, a < .25f ? a * .62f : a == 1 ? .90f : std::min(a * 1.05f, .9f)}; }
static void setDark(bool on) { facts.dark = on; again(); DWORD v = !on; for (auto n : {L"AppsUseLightTheme", L"SystemUsesLightTheme"}) RegSetKeyValueW(HKEY_CURRENT_USER, THEME, n, REG_DWORD, &v, 4); work([] { DWORD_PTR r; SendMessageTimeoutW(HWND_BROADCAST, WM_SETTINGCHANGE, 0, (LPARAM)L"ImmersiveColorSet", SMTO_ABORTIFHUNG, 300, &r); }); }
static void press(std::initializer_list<BYTE> k) { for (auto c : k) keybd_event(c, 0, 0, 0); for (auto i = k.end(); i != k.begin();) keybd_event(*--i, 0, KEYEVENTF_KEYUP, 0); }

// ---- the Vietnamese lunar calendar, after Ho Ngoc Duc's method, for UTC+7 ----
static long day(int d, int m, int y) { int a = (14 - m) / 12, yy = y + 4800 - a, mm = m + 12 * a - 3; return d + (153 * mm + 2) / 5 + 365 * yy + yy / 4 - yy / 100 + yy / 400 - 32045; }
static double rad(double x) { return x * 3.14159265358979 / 180; }
static long moonDay(long k) {
    double T = k / 1236.85, T2 = T * T, T3 = T2 * T, j = 2415020.75933 + 29.53058868 * k + .0001178 * T2 - .000000155 * T3 + .00033 * std::sin(rad(166.56 + 132.87 * T - .009173 * T2)), M = 359.2242 + 29.10535608 * k - .0000333 * T2 - .00000347 * T3, P = 306.0253 + 385.81691806 * k + .0107306 * T2 + .00001236 * T3, F = 21.2964 + 390.67050646 * k - .0016528 * T2 - .00000239 * T3;
    double c = (.1734 - .000393 * T) * std::sin(rad(M)) + .0021 * std::sin(rad(2 * M)) - .4068 * std::sin(rad(P)) + .0161 * std::sin(rad(2 * P)) - .0004 * std::sin(rad(3 * P)) + .0104 * std::sin(rad(2 * F)) - .0051 * std::sin(rad(M + P)) - .0074 * std::sin(rad(M - P)) + .0004 * std::sin(rad(2 * F + M)) - .0004 * std::sin(rad(2 * F - M)) - .0006 * std::sin(rad(2 * F + P)) + .0010 * std::sin(rad(2 * F - P)) + .0005 * std::sin(rad(2 * P + M));
    double dt = T < -11 ? .001 + .000839 * T + .0002261 * T2 - .00000845 * T3 - .000000081 * T * T3 : -.000278 + .000265 * T + .000262 * T2; return (long)std::floor(j + c - dt + .5 + 7 / 24.);
}
static int sun(long jd) { double T = (jd - 2451545.5 - 7 / 24.) / 36525, T2 = T * T, M = 357.52910 + 35999.05030 * T - .0001559 * T2 - .00000048 * T * T2, L = 280.46645 + 36000.76983 * T + .0003032 * T2 + (1.914600 - .004817 * T - .000014 * T2) * std::sin(rad(M)) + (.019993 - .000101 * T) * std::sin(rad(2 * M)) + .000290 * std::sin(rad(3 * M)); L = rad(L); L -= 6.283185307179586 * std::floor(L / 6.283185307179586); return (int)std::floor(L / 3.14159265358979 * 6); }
static long month11(int y) { long off = day(31, 12, y) - 2415021, k = (long)std::floor(off / 29.530588853), n = moonDay(k); if (sun(n) >= 9) n = moonDay(k - 1); return n; }
struct Lunar { int d, m; bool leap; };
static Lunar lunar(int d, int m, int y) {
    long n = day(d, m, y), k = (long)std::floor((n - 2415021.076998695) / 29.530588853), start = moonDay(k + 1); if (start > n) start = moonDay(k); long a = month11(y), b = a; if (a >= start) a = month11(y - 1); else b = month11(y + 1);
    int diff = (int)std::floor((start - a) / 29.), lm = diff + 11; bool leap = false; if (b - a > 365) { long kk = (long)std::floor((a - 2415021.076998695) / 29.530588853 + .5); int i = 1, last, arc = sun(moonDay(kk + 1)); do { last = arc; i++; arc = sun(moonDay(kk + i)); } while (arc != last && i < 14); int off = i - 1; if (diff >= off) { lm = diff + 10; leap = diff == off; } } if (lm > 12) lm -= 12; return {(int)(n - start + 1), lm, leap};
}

// ---- the card ----
struct Hit { R r; std::function<void()> tap; std::function<void(float)> slide; float round; std::function<void()> menu = nullptr; };
static struct Card { HWND wnd = nullptr; RECT scr{}; std::unique_ptr<Surface> on; Pic back, art; int artOf = -1, kind = 0; float x = 0, y = 0, w = 0, h = 0; double since = 0, closing = 0; bool dirty = false; std::vector<Hit> hits; float mx = -1, my = -1; int held = -1; ULONGLONG polled = 0; int ticks = 0; int year = 0, month = 0; HWND front = nullptr; std::map<int, float> knobs; bool gliding = false, quick = false; } c;
static double shut = 0; static int shutKind = 0; static const float SIDE = 26, UP = 8;
static void again() { c.dirty = true; } bool cardOpen() { return c.wnd != nullptr; }
static bool dry; static float Y; static R inner() { return {10, Y, c.w - 20, 0}; }
static bool hit(R r, std::function<void()> tap, std::function<void(float)> slide = nullptr, float round = 9) { if (dry) return false; bool over = c.held < 0 ? r.has(c.mx, c.my) : c.held == (int)c.hits.size(); c.hits.push_back({r, tap, slide, round}); if (over && tap && !slide) g.rect(r, round, fore(.11f)); return over; }
// The dock can be turned off, for Windows' own taskbar; the file says so, and Muelle (dock_switch.rs) follows it when told.
static Str dockFile() { wchar_t p[MAX_PATH]; ExpandEnvironmentStringsW(L"%APPDATA%\\Muelle\\dock-tat", p, MAX_PATH); return p; }
bool dockThere() { return FindWindowW(L"MuelleWindow", nullptr) != nullptr; } bool dockOff() { return GetFileAttributesW(dockFile().c_str()) != INVALID_FILE_ATTRIBUTES; }
void dockSwitch() {
    if (Str f = dockFile(); dockOff()) DeleteFileW(f.c_str()); else if (HANDLE h = CreateFileW(f.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr); h != INVALID_HANDLE_VALUE) CloseHandle(h);
    if (HWND d = FindWindowW(L"MuelleWindow", nullptr)) PostMessageW(d, RegisterWindowMessageW(L"MacUI.DockSwitched"), 0, 0);
}
static void go(const wchar_t* what) { launch(what); card(NONE, 0, 0); }
static void rule() { g.dc->FillRectangle({18, Y + 5, c.w - 18, Y + 5.7f}, g.ink(fore(.16f))); Y += 11; }
static void toggle(int id, float x, float y, bool on, std::function<void()> f) {
    float& k = c.knobs.try_emplace(id, on ? 1.f : 0.f).first->second; if (!dry) { k += ((on ? 1.f : 0.f) - k) * .3f; if (std::abs(k - on) > .01f) c.gliding = true; else k = on; hit({x - 4, y - 4, 48, 32}, f, [](float) {}); }
    g.rect({x, y, 40, 24}, 12, fore(.20f)); if (k > 0) g.rect({x, y, 40, 24}, 12, {BLUE.r, BLUE.g, BLUE.b, k}); g.dot(x + 12 + 16 * k, y + 12.6f, 10.3f, {0, 0, 0, .22f}); g.dot(x + 12 + 16 * k, y + 12, 10, white());
}
static void title(const Str& s, int id = 0, bool on = false, std::function<void()> f = nullptr, const Str& side = L"") { g.text(s, {20, Y, 200, 26}, 15, 700, fore()); if (f) toggle(id, c.w - 60, Y + 1, on, f); if (!side.empty()) g.text(side, {c.w - 140, Y, 120, 26}, 14, 400, fore(.65f), "r"); Y += 32; }
static void label(const Str& s) { g.text(s, {20, Y, c.w - 40, 20}, 12, 600, fore(.55f)); Y += 23; }
static void row(wchar_t sign, const Str& name, const Str& side, bool on, std::function<void()> f, Pic pic = nullptr) {
    R r = inner(); r.h = 38; hit(r, f); if (pic) g.dc->DrawBitmap(pic.get(), D2D1::RectF(20, Y + 5, 48, Y + 33), 1.f, D2D1_INTERPOLATION_MODE_HIGH_QUALITY_CUBIC); else if (sign) { g.dot(34, Y + 19, 14, on ? BLUE : fore(.17f)); g.icon(sign, 34, Y + 19, 14.5f, on ? white() : fore()); }
    g.text(name, {sign || pic ? 58.f : 20.f, Y, c.w - 78 - (side.empty() ? 0 : side.size() * 7.f + 8) - (sign || pic ? 0 : -38), 38}, 14, 400, fore()); g.text(side, {c.w - 170, Y, 150, 38}, 12.5f, 400, fore(.6f), "r"); Y += 38;
}
static void foot(const Str& s, const wchar_t* what) { rule(); R r = inner(); r.h = 32; hit(r, [what] { go(what); }); g.text(s, {20, Y, c.w - 40, 32}, 14, 400, fore()); Y += 32; }
static void slider(R b, float v, wchar_t sign, std::function<void(float)> f, std::function<void()> tap = nullptr) {
    v = std::clamp(v, 0.f, 1.f); float r = b.h / 2; g.rect(b, r, fore(.18f)); float w = b.h + (b.w - b.h) * v; if (v > 0) g.rect({b.x, b.y, w, b.h}, r, white(.96f)); if (v > 0) { g.dot(b.x + w - r, b.y + r + .6f, r - .5f, {0, 0, 0, .18f}); g.dot(b.x + w - r, b.y + r, r - 1, white()); }
    if (v > .08f || !v) g.icon(sign, b.x + r + 1, b.y + r, 14, v > 0 ? rgb(0x55505f) : fore(.9f)); hit(b, tap, [=](float x) { f(std::clamp((x - b.x - r) / (b.w - b.h), 0.f, 1.f)); });
}
static wchar_t speaker() { return facts.mute || facts.volume <= 0 ? L'\xE74F' : facts.volume < .34f ? L'\xE993' : facts.volume < .67f ? L'\xE994' : L'\xE995'; }
static wchar_t bars(int q) { return q > 75 ? L'\xE701' : q > 50 ? L'\xE874' : q > 25 ? L'\xE873' : L'\xE872'; }

static void battery() {
    SYSTEM_POWER_STATUS p{}; GetSystemPowerStatus(&p); bool none = p.BatteryFlag & 128 || p.BatteryLifePercent > 100, plug = p.ACLineStatus == 1; title(L"Pin", 0, false, nullptr, none ? L"" : num(p.BatteryLifePercent) + L"%"); g.text(plug ? L"Nguồn điện: Bộ sạc" : L"Nguồn điện: Pin", {20, Y - 6, 280, 20}, 13, 400, fore(.65f)); Y += 15;
    Str s = none ? L"" : plug ? (p.BatteryLifePercent >= 100 ? L"Đã sạc đầy" : p.BatteryFlag & 8 ? L"Đang sạc" : L"Đang cắm điện, không sạc") : p.BatteryLifeTime != (DWORD)-1 ? L"Còn khoảng " + num(p.BatteryLifeTime / 3600) + L" giờ " + num(p.BatteryLifeTime / 60 % 60) + L" phút" : L""; if (!s.empty()) { g.text(s, {20, Y - 2, 280, 20}, 13, 400, fore(.65f)); Y += 20; }
    if (facts.mode >= 0) { rule(); label(L"Chế độ năng lượng"); const wchar_t* n[]{L"Tiết kiệm pin", L"Cân bằng", L"Hiệu suất cao"}; const wchar_t g0[]{L'\xE8BE', L'\xE945', L'\xEC4A'}; for (int i = 0; i < 3; i++) row(g0[i], n[i], L"", facts.mode == i, [i] { setMode(i); }); }
    rule(); label(L"Ứng dụng đang dùng nhiều CPU"); if (facts.hogs.empty()) { g.text(facts.hogsKnown ? L"Không có ứng dụng nào" : L"Đang đo…", {20, Y - 2, 280, 24}, 13.5f, 400, fore(.8f)); Y += 26; }
    for (auto& h : facts.hogs) row(L'\xE7C4', h.name, num(std::max(1, (int)std::lround(h.cpu))) + L"%", false, [] { go(L"taskmgr.exe"); }, h.pic); foot(L"Cài đặt Pin…", L"ms-settings:powersleep");
}
static void sound() {
    title(L"Âm thanh"); slider({20, Y, c.w - 40, 26}, facts.mute ? 0 : facts.volume, speaker(), [](float x) { setVolume(x); }); Y += 38; rule(); label(L"Đầu ra"); if (facts.speakers.empty()) { g.text(L"Không có thiết bị âm thanh", {20, Y, 280, 24}, 13.5f, 400, fore(.8f)); Y += 28; }
    for (auto& s : facts.speakers) { Str id = s.id; row(s.sign, s.name, L"", s.on, [id] { useSpeaker(id); }); } row(facts.mute ? L'\xE74F' : L'\xE767', facts.mute ? L"Bật tiếng" : L"Tắt tiếng", L"", facts.mute, toggleMute); foot(L"Cài đặt Âm thanh…", L"ms-settings:sound");
}
static void wifi() {
    title(L"Wi-Fi", 1, facts.air, [] { setRadio(true, !facts.air); if (facts.air) readNets(true); }); if (facts.air) {
        rule(); int known = 0, other = 0; for (auto& n : facts.nets) (n.on || !n.profile.empty() ? known : other)++; auto one = [](const Net& n) { Net k = n; row(bars(n.bars), n.name, n.name == facts.joining ? L"Đang nối…" : n.on ? L"Đã kết nối" : n.safe ? L"🔒" : L"", n.on, [k] { join(k); }); };
        if (known) { label(L"Mạng đã biết"); int i = 0; for (auto& n : facts.nets) if ((n.on || !n.profile.empty()) && i++ < 5) one(n); } if (other) { if (known) Y += 4; label(L"Mạng khác"); int i = 0; for (auto& n : facts.nets) if (!n.on && n.profile.empty() && i++ < 6) one(n); } if (facts.nets.empty()) { g.text(L"Đang tìm mạng…", {20, Y, 280, 26}, 13.5f, 400, fore(.8f)); Y += 28; } }
    foot(L"Cài đặt Wi-Fi…", L"ms-settings:network-wifi");
}
static void tooth() {
    title(L"Bluetooth", 2, facts.tooth, [] { setRadio(false, !facts.tooth); if (facts.tooth) readGears(); }); if (facts.tooth) { rule(); label(L"Thiết bị"); if (facts.gears.empty()) { g.text(L"Chưa ghép thiết bị nào", {20, Y, 280, 26}, 13.5f, 400, fore(.8f)); Y += 28; } int i = 0; for (auto& d : facts.gears) if (i++ < 8) row(d.sign, d.name, d.on ? L"Đã kết nối" : L"", d.on, [] { go(L"ms-settings:bluetooth"); }); }
    foot(L"Cài đặt Bluetooth…", L"ms-settings:bluetooth");
}
static void tile(R r) { g.rect(r, 20, white(facts.dark ? .10f : .50f)); g.dc->DrawRoundedRectangle({r.d(), 20, 20}, g.ink(white(facts.dark ? .09f : .55f)), .8f); }
static void centre() {
    float w = (c.w - 34) / 2, x2 = 22 + w; tile({12, Y, w, 142}); struct { wchar_t s; Str n, d; bool on; std::function<void()> flip, open; } a[]{
        {L'\xE701', L"Wi-Fi", facts.air ? (facts.nets.empty() || !facts.nets[0].on ? L"Bật" : facts.nets[0].name) : L"Tắt", facts.air, [] { setRadio(true, !facts.air); }, [] { card(-WIFI, 0, 0); }},
        {L'\xE702', L"Bluetooth", facts.tooth ? (facts.gears.empty() || !facts.gears[0].on ? L"Bật" : facts.gears[0].name) : L"Tắt", facts.tooth, [] { setRadio(false, !facts.tooth); }, [] { card(-TOOTH, 0, 0); }},
        {L'\xE7F4', L"Chiếu màn hình", L"Không dây", false, [] { card(NONE, 0, 0); press({VK_LWIN, 'K'}); }, [] { card(NONE, 0, 0); press({VK_LWIN, 'K'}); }}};
    for (int i = 0; i < 3; i++) { float y = Y + 7 + i * 43; hit({16, y, w - 8, 42}, a[i].open, nullptr, 14); hit({18, y + 4, 36, 36}, a[i].flip, nullptr, 18); g.dot(37, y + 21, 16, a[i].on ? BLUE : fore(.18f)); g.icon(a[i].s, 37, y + 21, 16, a[i].on ? white() : fore()); g.text(a[i].n, {60, y + 4, w - 52, 18}, 13, 700, fore()); g.text(a[i].d, {60, y + 20, w - 54, 17}, 11.5f, 400, fore(.6f)); }
    { R r{x2, Y, w, 66}; tile(r); hit(r, [] { setDark(!facts.dark); }, nullptr, 20); g.dot(x2 + 29, Y + 33, 17, facts.dark ? fore() : fore(.18f)); g.icon(L'\xE708', x2 + 29, Y + 33, 17, facts.dark ? rgb(0x2a2533) : fore()); g.text(L"Giao diện tối", {x2 + 54, Y + 15, w - 58, 18}, 12.5f, 700, fore()); g.text(facts.dark ? L"Bật" : L"Tắt", {x2 + 54, Y + 32, w - 58, 17}, 11.5f, 400, fore(.6f)); }
    { float h = (w - 10) / 2; struct { wchar_t s; const wchar_t* n; const wchar_t* go; } b[]{{L'\xE722', L"Chụp hình", L"ms-screenclip:"}, {L'\xE708', L"Tập trung", L"ms-settings:quiethours"}}; for (int i = 0; i < 2; i++) { R r{x2 + i * (h + 10), Y + 76, h, 66}; tile(r); auto* q = b[i].go; hit(r, [q] { go(q); }, nullptr, 20); g.icon(i ? L'\xF0CE' : b[i].s, r.x + h / 2, r.y + 25, 19, fore()); g.text(b[i].n, {r.x - 2, r.y + 41, h + 4, 17}, 10.5f, 600, fore(.85f), "c"); } }
    Y += 152; int l = lightNow(); if (l >= 0) { tile({12, Y, c.w - 24, 62}); g.text(L"Độ sáng", {26, Y + 7, 200, 18}, 12.5f, 700, fore()); slider({24, Y + 28, c.w - 48, 24}, l / 100.f, L'\xE706', [](float x) { setLight((int)std::lround(x * 100)); again(); }); Y += 72; }
    tile({12, Y, c.w - 24, 62}); g.text(L"Âm thanh", {26, Y + 7, 200, 18}, 12.5f, 700, fore()); hit({c.w - 48, Y + 3, 28, 24}, [] { card(-SOUND, 0, 0); }, nullptr, 8); g.icon(L'\xE76C', c.w - 34, Y + 15, 11, fore(.7f)); slider({24, Y + 28, c.w - 48, 24}, facts.mute ? 0 : facts.volume, speaker(), [](float x) { setVolume(x); }); Y += 72;
    if (dockThere()) { bool on = !dockOff(); auto flip = [] { dockSwitch(); again(); }; R r{12, Y, c.w - 24, 54}; tile(r); hit(r, flip, nullptr, 20); g.dot(37, Y + 27, 16, on ? BLUE : fore(.18f)); g.icon(L'\xE90E', 37, Y + 27, 16, on ? white() : fore()); g.text(L"Dock macOS", {62, Y + 9, 180, 18}, 13, 700, fore()); g.text(on ? L"Đang bật" : L"Đang dùng taskbar của Windows", {62, Y + 26, 210, 17}, 11.5f, 400, fore(.6f)); toggle(3, c.w - 64, Y + 15, on, flip); Y += 64; }
    Str t, who; bool on, play; int cover, ver; { std::lock_guard k(now.lock); t = now.title; who = now.artist; on = now.on; play = now.playing; cover = now.cover; ver = now.version; } if (on && !t.empty()) {
        tile({12, Y, c.w - 24, 66}); int key = ver * 4 + cover; if (key != c.artOf) { c.artOf = key; c.art = nullptr; if (cover) try { c.art = g.pic(picture(folder + L"cover-" + num(cover) + L".png", 120, 120)); } catch (...) {} } if (c.art) g.dc->DrawBitmap(c.art.get(), D2D1::RectF(22, Y + 10, 68, Y + 56), 1.f, D2D1_INTERPOLATION_MODE_HIGH_QUALITY_CUBIC); else { g.rect({22, Y + 10, 46, 46}, 9, rgb(0xfa3c55)); g.icon(L'\xEC4F', 45, Y + 33, 20, white()); }
        g.text(t, {78, Y + 14, c.w - 190, 20}, 13.5f, 700, fore()); g.text(who, {78, Y + 33, c.w - 190, 18}, 12, 400, fore(.6f)); const wchar_t s[]{L'\xE892', play ? L'\xE769' : L'\xE768', L'\xE893'}; const BYTE v[]{VK_MEDIA_PREV_TRACK, VK_MEDIA_PLAY_PAUSE, VK_MEDIA_NEXT_TRACK}; for (int i = 0; i < 3; i++) { float x = c.w - 94 + i * 31; BYTE q = v[i]; hit({x - 14, Y + 18, 29, 30}, [q] { press({q}); }); g.icon(s[i], x, Y + 33, i == 1 ? 19 : 15, fore()); } Y += 76; }
    struct { wchar_t s; const wchar_t* n; const wchar_t* go; } b[]{{L'\xE8EF', L"Máy tính", L"calculator:"}, {L'\xE7F1', L"Camera", L"microsoft.windows.camera:"}, {L'\xE72E', L"Khóa máy", nullptr}, {L'\xE713', L"Cài đặt", L"ms-settings:"}}; float h = (c.w - 24 - 30) / 4; b[1].s = L'\xE714';
    for (int i = 0; i < 4; i++) { R r{12 + i * (h + 10), Y, h, 60}; tile(r); auto* q = b[i].go; hit(r, [q] { if (q) go(q); else { card(NONE, 0, 0); LockWorkStation(); } }, nullptr, 20); g.icon(b[i].s, r.x + h / 2, r.y + 23, 18, fore()); g.text(b[i].n, {r.x, r.y + 38, h, 16}, 10.5f, 600, fore(.85f), "c"); } Y += 62;
}
static void calendar() {
    SYSTEMTIME t; GetLocalTime(&t); if (!c.year) c.year = t.wYear, c.month = t.wMonth; static const wchar_t* W[]{L"Chủ nhật", L"Thứ hai", L"Thứ ba", L"Thứ tư", L"Thứ năm", L"Thứ sáu", L"Thứ bảy"}; auto l = lunar(t.wDay, t.wMonth, t.wYear); g.text(W[t.wDayOfWeek], {20, Y, 200, 20}, 14, 700, rgb(facts.dark ? 0xff6961 : 0xd92c26)); g.text(num(t.wDay), {18, Y + 15, 90, 62}, 50, 300, fore());
    wchar_t s[80]; swprintf(s, 80, L"%02d:%02d", t.wHour, t.wMinute); g.text(s, {c.w - 170, Y + 4, 150, 34}, 27, 300, fore(), "r"); g.text(L"Tháng " + num(t.wMonth) + L", " + num(t.wYear), {c.w - 200, Y + 36, 180, 20}, 13, 600, fore(.85f), "r"); g.text(L"Âm lịch: " + num(l.d) + L" tháng " + num(l.m) + (l.leap ? L" nhuận" : L""), {c.w - 200, Y + 54, 180, 20}, 12.5f, 400, fore(.6f), "r"); Y += 82; rule();
    g.text(L"Tháng " + num(c.month) + L", " + num(c.year), {20, Y, 170, 28}, 14, 700, fore()); auto step = [](int d) { c.month += d; if (c.month > 12) c.month = 1, c.year++; if (c.month < 1) c.month = 12, c.year--; again(); }; if (c.month != t.wMonth || c.year != t.wYear) { hit({c.w - 152, Y, 70, 28}, [] { c.year = 0; again(); }); g.text(L"Hôm nay", {c.w - 152, Y, 70, 28}, 12.5f, 600, BLUE, "c"); }
    hit({c.w - 78, Y, 28, 28}, [step] { step(-1); }); hit({c.w - 46, Y, 28, 28}, [step] { step(1); }); g.icon(L'\xE76B', c.w - 64, Y + 14, 11, fore(.85f)); g.icon(L'\xE76C', c.w - 32, Y + 14, 11, fore(.85f)); Y += 32; const wchar_t* D[]{L"T2", L"T3", L"T4", L"T5", L"T6", L"T7", L"CN"}; float w = (c.w - 28) / 7; for (int i = 0; i < 7; i++) g.text(D[i], {14 + i * w, Y, w, 18}, 11.5f, 700, fore(i > 4 ? .45f : .6f), "c"); Y += 21;
    long first = day(1, c.month, c.year); int lead = (int)(first % 7), n = (int)(day(1, c.month % 12 + 1, c.year + c.month / 12) - first); for (int i = 0; i < n; i++) { int k = lead + i; float x = 14 + k % 7 * w, y = Y + k / 7 * 35.f; bool today = c.year == t.wYear && c.month == t.wMonth && i + 1 == t.wDay; auto q = lunar(i + 1, c.month, c.year); if (today) g.dot(x + w / 2, y + 16, 16.5f, rgb(0xff453a)); g.text(num(i + 1), {x, y + 2, w, 18}, 14, today ? 700 : 400, today ? white() : fore(k % 7 > 4 ? .7f : 1), "c"); g.text(q.d == 1 ? L"1/" + num(q.m) : num(q.d), {x, y + 17, w, 13}, 9, q.d == 1 ? 700 : 400, today ? white(.85f) : q.d == 1 ? rgb(facts.dark ? 0xffb340 : 0xb45f00) : fore(facts.dark ? .42f : .5f), "c"); } Y += (lead + n + 6) / 7 * 35.f;
    rule(); R r = inner(); r.h = 32; hit(r, [] { card(NONE, 0, 0); press({VK_LWIN, 'N'}); }); g.text(L"Xem thông báo…", {20, Y, c.w - 40, 32}, 14, 400, fore()); Y += 32; r.y = Y; hit(r, [] { go(L"ms-settings:dateandtime"); }); g.text(L"Cài đặt Ngày giờ…", {20, Y, c.w - 40, 32}, 14, 400, fore()); Y += 32;
}
static HWND typing(HWND f) { GUITHREADINFO i{sizeof i}; return f && GetGUIThreadInfo(GetWindowThreadProcessId(f, nullptr), &i) && i.hwndFocus ? i.hwndFocus : f; }
static Str reg(const Str& key, const wchar_t* v) { wchar_t s[260]{}; DWORD n = sizeof s; if (RegGetValueW(HKEY_LOCAL_MACHINE, (L"SYSTEM\\CurrentControlSet\\Control\\Keyboard Layouts\\" + key).c_str(), v, RRF_RT_REG_SZ, nullptr, s, &n)) return L""; return s; }
static void keys() {
    title(L"Bàn phím"); HKL all[20]; int n = GetKeyboardLayoutList(20, all); HKL on = GetKeyboardLayout(GetWindowThreadProcessId(typing(c.front), nullptr));
    for (int i = 0; i < n; i++) { HKL k = all[i]; WORD lang = LOWORD(k), dev = HIWORD(k); wchar_t loc[90]{}, name[120]{}, id[20]; LCIDToLocaleName(lang, loc, 90, 0); GetLocaleInfoEx(loc, LOCALE_SNATIVELANGUAGENAME, name, 120); if (*name) CharUpperBuffW(name, 1); swprintf(id, 20, L"%08x", dev < 0xe000 ? dev : 0); Str board = reg(id, L"Layout Text"), code(loc, 2); for (auto& ch : code) ch = (wchar_t)towupper(ch);
        R r = inner(); r.h = 40; hit(r, [k] { HWND f = c.front; card(NONE, 0, 0); if (f) { SetForegroundWindow(f); PostMessageW(typing(f), WM_INPUTLANGCHANGEREQUEST, 0, (LPARAM)k); } }); g.rect({20, Y + 8, 32, 24}, 6, k == on ? BLUE : fore(.17f)); g.text(code, {20, Y + 8, 32, 24}, 12, 700, k == on ? white() : fore(), "c"); g.text(name, {62, Y, 150, 40}, 14, 400, fore()); g.text(board, {c.w - 150, Y, k == on ? 108.f : 130.f, 40}, 12.5f, 400, fore(.55f), "r"); if (k == on) g.icon(L'\xE73E', c.w - 29, Y + 20, 13, fore()); Y += 40; }
    foot(L"Cài đặt Bàn phím…", L"ms-settings:regionlanguage");
}
static void hidden() {
    title(L"Biểu tượng ẩn"); if (facts.icons.empty()) { g.text(iconBusy ? L"Đang tìm…" : L"Không có biểu tượng nào", {20, Y, 280, 26}, 13.5f, 400, fore(.8f)); Y += 30; return; } const int N = 5; float w = (c.w - 24) / N;
    for (size_t i = 0; i < facts.icons.size(); i++) { auto& k = facts.icons[i]; float x = 12 + i % N * w, y = Y + i / N * 64.f; Str id = k.id; auto use = [id](bool menu) { card(NONE, 0, 0); work([=] { Sleep(170); pressTray(id, menu); }); }; hit({x + 1, y, w - 2, 62}, [use] { use(false); }, nullptr, 12); if (!dry) c.hits.back().menu = [use] { use(true); };
        if (k.pic) { auto z = k.pic->GetSize(); float q = 26 / std::max(z.width, z.height), a = z.width * q / 2, b = z.height * q / 2; g.dc->DrawBitmap(k.pic.get(), D2D1::RectF(x + w / 2 - a, y + 22 - b, x + w / 2 + a, y + 22 + b), 1.f, D2D1_INTERPOLATION_MODE_HIGH_QUALITY_CUBIC); } else g.icon(L'\xE71D', x + w / 2, y + 22, 22, fore()); g.text(k.name, {x + 2, y + 41, w - 4, 16}, 10.5f, 400, fore(.8f), "c"); }
    Y += (facts.icons.size() + N - 1) / N * 64.f;
}
static void leave();
#include "menus.inc"
static void build() { if (c.kind >= APP) { menu(); Y += 10; return; } Y = 14; switch (c.kind) { case BATTERY: battery(); break; case SOUND: sound(); break; case WIFI: wifi(); break; case TOOTH: tooth(); break; case CENTRE: centre(); break; case CALENDAR: calendar(); break; case KEYS: keys(); break; case HIDDEN: hidden(); break; } Y += 10; }

static void refresh(bool first) {
    int k = c.kind; if (k == BATTERY) { readMode(); if (first) facts.hogs.clear(), facts.hogsKnown = false; if (first || c.ticks % 4 == 0) readHogs(); } if (k == SOUND || k == CENTRE) if (c.held < 0) readSound(); if ((k == WIFI || k == CENTRE) && (first || c.ticks % 3 == 0)) readNets(k == WIFI && (first || c.ticks % 15 == 0)); if ((k == TOOTH || k == CENTRE) && (first || c.ticks % 3 == 0)) readGears(); readDark(); if (k == HIDDEN && (first || c.ticks % 4 == 0)) readIcons(); c.ticks++; c.dirty = true;
}
static void tell(int code) { for (auto c : {L"MuelleMenuBar", L"MuelleMenuBarMirror"}) for (HWND h = nullptr; (h = FindWindowExW(nullptr, h, c, nullptr));) { RECT s = screenOf(h); if (!code || EqualRect(&s, &scr)) PostMessageW(h, WM_APP + 60, code, 0); } }        // Muelle keeps the icon lit
static void close() { HWND h = c.wnd; c = {}; facts.icons.clear(); facts.hogs.clear(); knob = nullptr; if (h) DestroyWindow(h); g.dev->ClearResources(); if (auto t = g.d3.try_as<IDXGIDevice3>()) t->Trim(); }
void cardLost() { HWND h = c.wnd; if (h) tell(0); c = {}; facts.icons.clear(); facts.hogs.clear(); knob = nullptr; if (h) DestroyWindow(h); }
static void leave() { if (c.wnd && !c.closing) { c.closing = clockNow(); shut = c.closing; shutKind = c.kind; tell(0); } }
static LRESULT CALLBACK proc(HWND h, UINT m, WPARAM w, LPARAM l) {
    if (h != c.wnd || c.closing) return m == WM_MOUSEACTIVATE ? MA_ACTIVATE : DefWindowProcW(h, m, w, l); On on(c.scr); float x = GET_X_LPARAM(l) / u - SIDE, y = GET_Y_LPARAM(l) / u - UP;
    auto at = [&] { for (int i = (int)c.hits.size(); i-- > 0;) if (c.hits[i].r.has(x, y)) return i; return -1; };
    switch (m) {
    case WM_MOUSEMOVE: { TRACKMOUSEEVENT t{sizeof t, TME_LEAVE, h, 0}; TrackMouseEvent(&t); c.mx = x; c.my = y; if (c.held >= 0 && c.held < (int)c.hits.size() && c.hits[c.held].slide) c.hits[c.held].slide(x); c.dirty = true; return 0; }
    case WM_MOUSELEAVE: if (c.held < 0) { c.mx = c.my = -1; c.dirty = true; } return 0;
    case WM_LBUTTONDOWN: case WM_LBUTTONDBLCLK: if (x < 0 || x > c.w || y > c.h) { leave(); return 0; } c.mx = x; c.my = y; c.held = at(); SetCapture(h); if (c.held >= 0 && c.hits[c.held].slide) c.hits[c.held].slide(x); c.dirty = true; return 0;
    case WM_LBUTTONUP: { int i = c.held; c.held = -1; ReleaseCapture(); c.mx = x; c.my = y; c.dirty = true; if (i >= 0 && i == at() && c.hits[i].tap) { auto f = c.hits[i].tap; f(); } return 0; }
    case WM_RBUTTONUP: { int i = at(); if (i >= 0 && c.hits[i].menu) { auto f = c.hits[i].menu; f(); } return 0; }
    case WM_CAPTURECHANGED: c.held = -1; return 0;
    case WM_MOUSEWHEEL: if (c.kind == SOUND) { setVolume(std::clamp(facts.volume + GET_WHEEL_DELTA_WPARAM(w) / 120.f * .04f, 0.f, 1.f)); again(); } else if (c.kind == CALENDAR) { int d = GET_WHEEL_DELTA_WPARAM(w) > 0 ? -1 : 1; if (!c.year) return 0; c.month += d; if (c.month > 12) c.month = 1, c.year++; if (c.month < 1) c.month = 12, c.year--; again(); } return 0;
    case WM_KEYDOWN: if (w == VK_ESCAPE) leave(); return 0;
    case WM_ACTIVATE: if (LOWORD(w) != WA_INACTIVE) return 0; if (clockNow() - c.since > 1) leave(); else PostMessageW(h, WM_APP, 0, 0); return 0;
    case WM_APP: SetForegroundWindow(h); return 0;          // an app that was still coming forward when the card opened
    case WM_CLOSE: leave(); return 0;
    }
    return DefWindowProcW(h, m, w, l);
}
// kind 0 closes; a negative one changes the open card into another. (x, y): the middle of the icon, at the foot of the bar.
void card(int kind, int x, int y) {
    if (!kind) { leave(); return; } bool follow = kind > 0 && kind & 256; if (follow) { kind &= 255; if (!c.wnd || c.closing || c.kind == kind) return; }
    if (kind < 0) { if (!c.wnd) return; c.kind = -kind; c.hits.clear(); c.held = -1; c.ticks = 0; refresh(true); return; }
    if ((kind > HIDDEN && kind < APP) || kind > LAST || (shutKind == kind && clockNow() - shut < .45)) return; On on(screenAt({x, y})); x -= scr.left; y -= scr.top;          // the press on its own icon has closed it
    HWND front = GetForegroundWindow(); if (front == c.wnd && c.wnd) front = c.front; if (c.wnd) { if (c.kind == kind && !c.closing) { leave(); return; } } HWND old = c.wnd; Pic was = c.closing ? nullptr : c.back; c = {}; knob = nullptr;
    static bool known = false; if (!known) { WNDCLASSW k{}; k.lpfnWndProc = proc; k.hInstance = GetModuleHandleW(nullptr); k.lpszClassName = L"MacUICard"; k.hCursor = LoadCursorW(nullptr, (LPCWSTR)IDC_ARROW); RegisterClassW(&k); known = true; }
    c.kind = kind; c.front = front; c.scr = scr; if (kind >= APP) menuOf(kind); else c.w = kind == CENTRE ? 344 : kind == CALENDAR ? 336 : 320; bool list = kind >= APP; c.back = follow && was ? was : freeze(); c.quick = follow; float a = x / u, top = y / u + (list ? 3 : 6); c.x = std::clamp(list ? a : a - 34, 8.f, SW - 8 - c.w); c.y = top; int W = (int)((c.w + 2 * SIDE) * u), H = (int)((950 - top - 4) * u);
    c.wnd = CreateWindowExW(WS_EX_NOREDIRECTIONBITMAP | WS_EX_TOOLWINDOW | WS_EX_TOPMOST, L"MacUICard", L"", WS_POPUP, scr.left + (int)std::lround((c.x - SIDE) * u), scr.top + (int)std::lround((c.y - UP) * u), W, H, nullptr, nullptr, GetModuleHandleW(nullptr), nullptr); if (!c.wnd) { c = {}; if (old) DestroyWindow(old); return; }
    c.on = std::make_unique<Surface>(c.wnd, W, H); refresh(true); tell(kind); GetAsyncKeyState(VK_LBUTTON); GetAsyncKeyState(VK_RBUTTON); c.since = clockNow(); c.polled = GetTickCount64(); cardFrame(c.since); ShowWindow(c.wnd, SW_SHOW); SetForegroundWindow(c.wnd); if (old) DestroyWindow(old);
}
bool cardFrame(double t) {
    if (!c.wnd) return false; On on(c.scr);
    if (!c.closing) { bool down = false; for (int k : {VK_LBUTTON, VK_RBUTTON, VK_MBUTTON}) down |= GetAsyncKeyState(k) != 0; POINT p; GetCursorPos(&p); if (down && c.held < 0 && t - c.since > .15 && !R{c.x, c.y, c.w, c.h}.has((p.x - scr.left) / u, (p.y - scr.top) / u)) leave(); if (GetTickCount64() - c.polled > 1000) { c.polled = GetTickCount64(); refresh(false); } }
    float in = c.quick ? 1 : ease((clockNow() - c.since) / .20), out = c.closing ? (float)std::clamp((clockNow() - c.closing) / .13, 0., 1.) : 0; if (out >= 1) { close(); return false; } bool busy = in < 1 || c.closing; if (!c.dirty && !busy) return false;
    c.dirty = false; c.gliding = false; c.hits.clear(); { Ptr<ID2D1CommandList> l; check_hresult(g.dc->CreateCommandList(l.put())); g.dc->SetTarget(l.get()); g.dc->BeginDraw(); g.dc->SetTransform(D2D1::Matrix3x2F::Identity()); dry = true; build(); dry = false; check_hresult(g.dc->EndDraw()); g.dc->SetTarget(nullptr); }
    if (c.h == 0) c.h = Y; float goal = Y; c.h += (goal - c.h) * .35f; if (std::abs(goal - c.h) > .5f) busy = true; else c.h = goal;
    c.on->begin(); { At a(D2D1::Matrix3x2F::Scale(u, u)); At o(move(SIDE, UP)); float k = .94f + .06f * in, al = in * (1 - out); At z(D2D1::Matrix3x2F::Scale(k, k, {c.w * .5f, 0})); Ptr<ID2D1Layer> none; if (al < 1) g.dc->PushLayer(D2D1::LayerParameters1(D2D1::InfiniteRect(), nullptr, D2D1_ANTIALIAS_MODE_PER_PRIMITIVE, D2D1::IdentityMatrix(), al), none.get());
        R b{0, 0, c.w, c.h}; float round = c.kind >= APP ? 13.f : 24.f; shadow(b, round, 1); { At still(move(-c.x, -c.y)); glassOver({c.x, c.y, c.w, c.h}, round, facts.dark ? rgb(0x211b29, .82f) : rgb(0xffffff, .76f), 1, c.back.get()); } g.dc->PushAxisAlignedClip(b.d(), D2D1_ANTIALIAS_MODE_ALIASED); build(); g.dc->PopAxisAlignedClip(); if (al < 1) g.dc->PopLayer(); }
    c.on->end(); busy |= c.gliding; if (busy) c.dirty = true; return busy;
}
