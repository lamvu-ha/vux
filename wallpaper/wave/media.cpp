// Feeds the music widget: whatever player is in use, its track, cover, progress and state.
#define UNICODE
#define NOMINMAX
#include <windows.h>
#include <wincodec.h>
#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.Foundation.Collections.h>
#include <winrt/Windows.Media.Control.h>
#include <winrt/Windows.Storage.Streams.h>
#include <algorithm>
#include <cmath>
#include <string>
#include <vector>
#include "now.h"
Now now;
using namespace winrt::Windows::Media::Control;
using namespace winrt::Windows::Storage::Streams;
using Manager = GlobalSystemMediaTransportControlsSessionManager;
using Session = GlobalSystemMediaTransportControlsSession;
using Status = GlobalSystemMediaTransportControlsSessionPlaybackStatus;
extern std::wstring folder;

static bool bang(const std::wstring& text) {
    // Of several Rainmeters, the one that shows the panel.
    DWORD ours = 0, pid = 0; HWND h = nullptr; GetWindowThreadProcessId(panelWindow(), &ours); if (!ours) return false;
    for (auto name : {L"DummyRainWClass", L"RainmeterTrayClass"}) { while ((h = FindWindowExW(nullptr, h, name, nullptr))) { GetWindowThreadProcessId(h, &pid); if (pid == ours) break; } if (h) break; }
    COPYDATASTRUCT d{1, (DWORD)((text.size() + 1) * sizeof(wchar_t)), (void*)text.c_str()}; DWORD_PTR r;
    return h && SendMessageTimeoutW(h, WM_COPYDATA, 0, (LPARAM)&d, SMTO_ABORTIFHUNG, 500, &r);
}

// Rainmeter draws a skin no more while windows cover it. With several screens that stops the copies on the others too (twin.cpp):
// their clock stood still. So there it is told to go on; that holds until the skin is loaded anew, and saying it again costs nothing.
void keepDrawing() {
    for (;; Sleep(4000)) if (screens().size() > 1) bang(L"[!ForceEnableVisibleMode \"MacWidgets\\Clock\"][!ForceEnableVisibleMode \"MacWidgets\\Panel\"]");
}

// Any web page can name the "track" it plays, so nothing in a name may mean anything to
// Rainmeter: characters of its command syntax are replaced by their full-width look-alikes.
static std::wstring plain(std::wstring_view s) {
    std::wstring o;
    for (wchar_t c : s.substr(0, 160)) {
        if (c < 32 || c == 127 || c == 0x2028 || c == 0x2029) o += L' ';
        else if (c == L'"') o += L'\x201D';
        else if (wcschr(L"[]#%$\\&|", c)) o += (wchar_t)(c + 0xFEE0);
        else o += c;
    }
    return o;
}
static std::wstring clock(double seconds) {
    int s = (int)std::max(0., seconds); wchar_t b[32];
    if (s >= 3600) swprintf(b, 32, L"%d:%02d:%02d", s / 3600, s / 60 % 60, s % 60); else swprintf(b, 32, L"%d:%02d", s / 60, s % 60);
    return b;
}

static std::vector<BYTE> bytes(const IRandomAccessStreamReference& ref) {
    std::vector<BYTE> v; if (!ref) return v;
    auto in = ref.OpenReadAsync().get(); uint64_t n = in.Size(); if (!n || n > 20'000'000) return v;
    DataReader r(in.GetInputStreamAt(0)); r.LoadAsync((uint32_t)n).get(); v.resize(r.UnconsumedBufferLength()); r.ReadBytes(v); return v;
}

// Saves the cover as a square with round corners, at the exact size [Cover] has on screen.
static bool save(std::vector<BYTE>& img, const std::wstring& path) {
    double k = GetDpiForSystem() / 96., s = GetSystemMetrics(SM_CYSCREEN) / k / 950;
    UINT side = (UINT)std::lround((std::lround(174 * s) - std::lround(26 * s)) * k), w, h;
    winrt::com_ptr<IWICImagingFactory> f; winrt::com_ptr<IWICStream> st, os; winrt::com_ptr<IWICBitmapDecoder> d; winrt::com_ptr<IWICBitmapFrameDecode> fr;
    winrt::com_ptr<IWICFormatConverter> c; winrt::com_ptr<IWICBitmapEncoder> e; winrt::com_ptr<IWICBitmapFrameEncode> fe;
    auto no = [](HRESULT r) { return FAILED(r); };
    if (no(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_IWICImagingFactory, f.put_void())) || no(f->CreateStream(st.put())) ||
        no(st->InitializeFromMemory(img.data(), (DWORD)img.size())) || no(f->CreateDecoderFromStream(st.get(), nullptr, WICDecodeMetadataCacheOnDemand, d.put())) ||
        no(d->GetFrame(0, fr.put())) || no(fr->GetSize(&w, &h)) || w < 2 || h < 2 || w > 8000 || h > 8000) return false;
    if (no(f->CreateFormatConverter(c.put())) || no(c->Initialize(fr.get(), GUID_WICPixelFormat32bppBGRA, WICBitmapDitherTypeNone, nullptr, 0, WICBitmapPaletteTypeCustom))) return false;
    auto scaled = [&](IWICBitmapSource* from, WICRect b, UINT tw, UINT th, std::vector<BYTE>& to) {
        winrt::com_ptr<IWICBitmapClipper> cut; winrt::com_ptr<IWICBitmapScaler> sc; to.resize((size_t)tw * th * 4);
        return !no(f->CreateBitmapClipper(cut.put())) && !no(cut->Initialize(from, &b)) && !no(f->CreateBitmapScaler(sc.put())) &&
               !no(sc->Initialize(cut.get(), tw, th, (UINT)b.Width < tw ? (WICBitmapInterpolationMode)4 /* high quality cubic */ : WICBitmapInterpolationModeFant)) && !no(sc->CopyPixels(nullptr, tw * 4, (UINT)to.size(), to.data()));
    };
    int m = (int)std::min(w, h); std::vector<BYTE> px, pic; WICRect mid{(int)(w - m) / 2, (int)(h - m) / 2, m, m}; UINT ph = side, py = 0;
    if ((UINT)m < side * 3 / 4 && w * 4 > h * 5) {
        // A small wide picture (browsers hand over 150 pixels): cut to a square it would be blown up
        // three times. It is shown whole instead, on a soft enlargement of itself.
        std::vector<BYTE> tiny; winrt::com_ptr<IWICBitmap> t;
        if (!scaled(c.get(), mid, 7, 7, tiny) || no(f->CreateBitmapFromMemory(7, 7, GUID_WICPixelFormat32bppBGRA, 28, (UINT)tiny.size(), tiny.data(), t.put())) || !scaled(t.get(), {0, 0, 7, 7}, side, side, px)) return false;
        for (size_t i = 0; i < px.size(); i++) px[i] = i % 4 == 3 ? 255 : (BYTE)(px[i] * .62);
        ph = side * h / w; py = (side - ph) / 2; if (!scaled(c.get(), {0, 0, (int)w, (int)h}, side, ph, pic)) return false;
    } else { if (!scaled(c.get(), mid, side, side, pic)) return false; px = pic; }
    double grow = (double)side / (ph == side ? m : w), amount = std::clamp((grow - 1) * 1.1, 0., 1.1);      // give back some of the edge that enlarging takes
    for (UINT y = 0; y < ph; y++) for (UINT x = 0; x < side; x++) for (int ch = 0; ch < 3; ch++) {
        int sum = 0; for (int dy = -2; dy <= 2; dy += 2) for (int dx = -2; dx <= 2; dx += 2) sum += pic[(std::clamp((int)y + dy, 0, (int)ph - 1) * side + std::clamp((int)x + dx, 0, (int)side - 1)) * 4 + ch];
        double v = pic[(y * side + x) * 4 + ch]; px[((y + py) * side + x) * 4 + ch] = (BYTE)std::clamp(v + (v - sum / 9.) * amount, 0., 255.);
    }
    double r = 9 * s * k, half = side / 2.;
    for (UINT y = 0; y < side; y++) for (UINT x = 0; x < side; x++) {
        double qx = std::max(std::abs(x + .5 - half) - half + r, 0.), qy = std::max(std::abs(y + .5 - half) - half + r, 0.);
        BYTE& a = px[(y * side + x) * 4 + 3]; a = (BYTE)(a * std::clamp(r - std::hypot(qx, qy) + .5, 0., 1.));
    }
    GUID fmt = GUID_WICPixelFormat32bppBGRA; std::wstring tmp = path + L".tmp";
    if (no(f->CreateStream(os.put())) || no(os->InitializeFromFilename(tmp.c_str(), GENERIC_WRITE)) || no(f->CreateEncoder(GUID_ContainerFormatPng, nullptr, e.put())) ||
        no(e->Initialize(os.get(), WICBitmapEncoderNoCache)) || no(e->CreateNewFrame(fe.put(), nullptr)) || no(fe->Initialize(nullptr)) || no(fe->SetSize(side, side)) || no(fe->SetPixelFormat(&fmt)) ||
        no(fe->WritePixels(side, side * 4, (UINT)px.size(), px.data())) || no(fe->Commit()) || no(e->Commit())) return false;
    fe = nullptr; e = nullptr; os = nullptr;
    return MoveFileExW(tmp.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING);
}

// Where --seek last sent the track. Players can take seconds to report a jump; until then the
// bar trusts this.
struct Jump { double to; ULONGLONG at; };
static Jump* jump() {
    static Jump* j = [] { HANDLE h = CreateFileMappingW(INVALID_HANDLE_VALUE, nullptr, PAGE_READWRITE, 0, sizeof(Jump), L"MacUIWaveJump"); return h ? (Jump*)MapViewOfFile(h, FILE_MAP_ALL_ACCESS, 0, 0, sizeof(Jump)) : nullptr; }();
    return j;
}

// The session in use: Windows' own choice, unless only another one is playing.
static Session current(const Manager& m) {
    Session s = m.GetCurrentSession();
    if (s && s.GetPlaybackInfo().PlaybackStatus() == Status::Playing) return s;
    for (auto o : m.GetSessions()) if (o.GetPlaybackInfo().PlaybackStatus() == Status::Playing) return o;
    return s;
}

void media() {
    winrt::init_apartment(winrt::apartment_type::multi_threaded);
    Manager manager{nullptr}; std::wstring told, track, state, player; std::vector<BYTE> cover; int age = 0, look = 0, slot = 0; ULONGLONG played = 0;
    const std::wstring skin = L" \"MacWidgets\\Panel\"]";
    auto set = [&](const wchar_t* n, const std::wstring& v) { return std::wstring(L"[!SetVariable ") + n + L" \"" + v + L"\"" + skin; };
    for (;; Sleep(1000)) {
        double pos = 0, len = 0; bool playing = false, on = false; std::wstring title, artist, real, who;
        try {
            if (!manager) manager = Manager::RequestAsync().get();
            if (auto s = current(manager)) {
                auto info = s.GetPlaybackInfo(); auto st = info.PlaybackStatus(); playing = st == Status::Playing;
                std::wstring app(s.SourceAppUserModelId());
                if (playing) { played = GetTickCount64(); player = app; } else if (app != player) played = 0;
                on = playing || (played && (st == Status::Paused || st == Status::Changing) && GetTickCount64() - played < 600'000);   // stays ten minutes after a pause
                if (on) {
                    auto t = s.GetTimelineProperties(); len = (double)(t.EndTime() - t.StartTime()).count() / 1e7; pos = (double)(t.Position() - t.StartTime()).count() / 1e7;
                    // Players report the position now and then; it has moved on since.
                    double since = (double)(winrt::clock::now() - t.LastUpdatedTime()).count() / 1e7; auto rate = info.PlaybackRate();
                    if (playing && since > 0 && since < 86400) pos += since * (rate ? rate.Value() : 1.);
                    if (auto j = jump(); j && j->at) {
                        double gone = (GetTickCount64() - j->at) / 1000., want = j->to + (playing ? gone : 0);
                        if (gone > 8 || std::abs(pos - want) < 2) j->at = 0; else pos = want;
                    }
                    if (len > 0) pos = std::clamp(pos, 0., len);
                    auto p = s.TryGetMediaPropertiesAsync().get(); std::wstring name(p.Title()), by(p.Artist()); if (by.empty()) by = p.AlbumArtist(); title = plain(name); artist = plain(by);
                    if (title.empty()) name = title = L"Đang phát";
                    real = name.substr(0, 300); who = by.substr(0, 300);
                    if (title + L"\n" + artist != track) { if (auto j = jump()) j->at = 0; track = title + L"\n" + artist; look = 0; }
                    // The picture often arrives after the name, so look again for a while.
                    if (look < 16 && (look < 3 || look % 4 == 3)) {
                        auto b = bytes(p.Thumbnail());
                        if (b != cover && (!b.empty() || look >= 3)) { cover = b; int next = slot == 1 ? 2 : 1; slot = !b.empty() && save(cover, folder + L"cover-" + std::to_wstring(next) + L".png") ? next : 0; }
                    }
                    look = std::min(look + 1, 1000);
                }
            }
        } catch (...) { manager = nullptr; on = playing = false; Sleep(3000); }
        if (!on) { track.clear(); cover.clear(); }
        {
            std::lock_guard g(now.lock); now.on = on; now.playing = playing; now.cover = slot;          // drawn directly, so as the player wrote them
            for (auto* s : {&real, &who}) for (auto& c : *s) if (c < 32) c = L' ';
            if (on && (now.title != real || now.artist != who)) { now.title = real; now.artist = who; now.version++; }
        }
        wchar_t v[32]; swprintf(v, 32, L"%.4f", len > 0 ? pos / len : 0.);
        std::wstring say = set(L"MMode", on ? L"1" : L"0") + set(L"MPlay", playing ? L"1" : L"0") + set(L"MCover", std::to_wstring(on ? slot : 0)) + set(L"MTitle", title) + set(L"MArtist", artist);
        bool changed = say != state; state = say;
        say += set(L"MPos", v) + set(L"MElapsed", on && len > 0 ? clock(pos) : L"") + set(L"MLeft", on && len > 0 ? L"\x2212" + clock(len - pos) : L"");
        if (changed) say += L"[!UpdateMeasure mMusic" + skin + L"[!UpdateMeter *" + skin + L"[!Redraw" + skin;
        if (say != told || ++age >= 5) { if (bang(say)) told = say; else state.clear(); age = 0; }     // again now and then: a refreshed skin has forgotten
    }
}

// wave.exe --seek P: move the track to P percent
int seek(double percent) {
    winrt::init_apartment(winrt::apartment_type::multi_threaded);
    try {
        auto s = current(Manager::RequestAsync().get()); if (!s) return 1;
        auto t = s.GetTimelineProperties(); auto len = (t.EndTime() - t.StartTime()).count();
        double to = len * std::clamp(percent, 0., 100.) / 100 / 1e7;
        bool done = s.TryChangePlaybackPositionAsync(t.StartTime().count() + (int64_t)(len * std::clamp(percent, 0., 100.) / 100)).get();
        if (auto j = jump(); done && j) { j->to = to; j->at = GetTickCount64(); }
        return done ? 0 : 1;
    } catch (...) { return 1; }
}
