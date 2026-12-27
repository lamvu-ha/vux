// The menu of the widgets (right click or a long press), the gallery to pick more from, and the
// widgets the user has added. Each is a window of its own that belongs to the Panel skin.
#include "desk.h"
#include <windowsx.h>
#include <dwmapi.h>
#include <propkey.h>
#include <shlobj.h>
#include <shobjidl.h>
#include <wincodec.h>
#include <algorithm>
#include <fstream>
#include <mutex>
#include <thread>
#include "now.h"

// ---- helpers ----
static std::mutex jobs; static std::vector<std::function<void()>> back; static HANDLE bell = CreateEventW(nullptr, FALSE, FALSE, nullptr);
double clockNow() { static LARGE_INTEGER f = [] { LARGE_INTEGER x; QueryPerformanceFrequency(&x); return x; }(); LARGE_INTEGER n; QueryPerformanceCounter(&n); return n.QuadPart / (double)f.QuadPart; }
void job(std::function<void()> f) { std::thread([f] { (void)CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED); try { f(); } catch (...) {} CoUninitialize(); }).detach(); }
void later(std::function<void()> f) { { std::lock_guard g(jobs); back.push_back(std::move(f)); } SetEvent(bell); }
void launch(Str what, Str with) { AllowSetForegroundWindow(ASFW_ANY); job([=] { ShellExecuteW(nullptr, nullptr, what.c_str(), with.empty() ? nullptr : with.c_str(), nullptr, SW_SHOWNORMAL); Sleep(3000); }); }
Str fold(const Str& s) {                  // no accents, small letters: "Đồng hồ" is found by "dong ho"
    if (s.empty()) return s;
    Str d(s.size() * 4 + 16, 0), r; int n = NormalizeString(NormalizationD, s.c_str(), (int)s.size(), d.data(), (int)d.size()); d.resize(std::max(n, 0));
    for (wchar_t c : d) { if (c >= 0x300 && c < 0x370) continue; if (c == L'đ' || c == L'Đ') c = L'd'; r += (wchar_t)(ULONG_PTR)CharLowerW((LPWSTR)(ULONG_PTR)c); } return r;
}
static Ptr<IWICImagingFactory> wic() { return winrt::create_instance<IWICImagingFactory>(CLSID_WICImagingFactory); }
Pixels picture(const Str& path, UINT w, UINT h) {
    auto f = wic(); Ptr<IWICBitmapDecoder> d; check_hresult(f->CreateDecoderFromFilename(path.c_str(), nullptr, GENERIC_READ, WICDecodeMetadataCacheOnDemand, d.put())); Ptr<IWICBitmapFrameDecode> fr; check_hresult(d->GetFrame(0, fr.put())); Pixels r{w, h};
    int turn = 1; Ptr<IWICMetadataQueryReader> q; if (SUCCEEDED(fr->GetMetadataQueryReader(q.put()))) {
        PROPVARIANT v; PropVariantInit(&v); if (SUCCEEDED(q->GetMetadataByName(L"/app1/ifd/{ushort=274}", &v)) && v.vt == VT_UI2) turn = v.uiVal; PropVariantClear(&v);
        if (SUCCEEDED(q->GetMetadataByName(L"/app1/ifd/exif/{ushort=36867}", &v)) && v.vt == VT_LPSTR) { int y, m, n; if (sscanf(v.pszVal, "%d:%d:%d", &y, &m, &n) == 3 && y > 1900 && m > 0 && n > 0) { wchar_t s[40]; swprintf(s, 40, L"%d THG %d, %d", n, m, y); r.note = s; } } PropVariantClear(&v);
    }
    Ptr<IWICFormatConverter> c; check_hresult(f->CreateFormatConverter(c.put())); check_hresult(c->Initialize(fr.get(), GUID_WICPixelFormat32bppPBGRA, WICBitmapDitherTypeNone, nullptr, 0, WICBitmapPaletteTypeCustom));
    UINT a, b; check_hresult(c->GetSize(&a, &b)); if (!a || !b) throw 0; bool side = turn >= 5; UINT tw = side ? h : w, th = side ? w : h; double k = std::max((double)tw / a, (double)th / b); UINT sw = std::max(tw, (UINT)std::lround(a * k)), sh = std::max(th, (UINT)std::lround(b * k));
    Ptr<IWICBitmapScaler> s; check_hresult(f->CreateBitmapScaler(s.put())); check_hresult(s->Initialize(c.get(), sw, sh, k > 1 ? (WICBitmapInterpolationMode)4 : WICBitmapInterpolationModeFant));
    WICRect cut{(int)(sw - tw) / 2, (int)(sh - th) / (side ? 2 : 3), (int)tw, (int)th}; std::vector<BYTE> p((size_t)tw * th * 4); check_hresult(s->CopyPixels(&cut, tw * 4, (UINT)p.size(), p.data())); r.p.resize(p.size()); auto *in = (UINT32*)p.data(), *out = (UINT32*)r.p.data();
    for (UINT y = 0; y < h; y++) for (UINT x = 0; x < w; x++) { UINT X = x, Y = y; switch (turn) { case 2: X = w - 1 - x; break; case 3: X = w - 1 - x; Y = h - 1 - y; break; case 4: Y = h - 1 - y; break; case 5: X = y; Y = x; break; case 6: X = y; Y = w - 1 - x; break; case 7: X = h - 1 - y; Y = w - 1 - x; break; case 8: X = h - 1 - y; Y = x; break; } out[y * w + x] = in[Y * tw + X]; }
    return r;
}
std::vector<Str> askPictures(bool many) {
    std::vector<Str> r; auto d = winrt::create_instance<IFileOpenDialog>(CLSID_FileOpenDialog); DWORD o = 0; d->GetOptions(&o); d->SetOptions(o | FOS_FORCEFILESYSTEM | (many ? FOS_ALLOWMULTISELECT : 0)); COMDLG_FILTERSPEC t[]{{L"Ảnh", L"*.jpg;*.jpeg;*.png;*.bmp;*.gif;*.webp;*.heic;*.tif;*.tiff"}}; d->SetFileTypes(1, t); d->SetTitle(many ? L"Chọn ảnh cho tiện ích (có thể chọn nhiều ảnh)" : L"Chọn hình nền");
    if (Ptr<IShellItem> f; SUCCEEDED(SHGetKnownFolderItem(FOLDERID_Pictures, KF_FLAG_DEFAULT, nullptr, IID_PPV_ARGS(f.put())))) d->SetDefaultFolder(f.get());
    // Its owner is a hidden window in the middle of the screen: that puts it there, and keeps it out of the dock.
    HWND own = CreateWindowExW(WS_EX_TOOLWINDOW, L"STATIC", L"", WS_POPUP, GetSystemMetrics(SM_CXSCREEN) / 5, GetSystemMetrics(SM_CYSCREEN) / 6, 0, 0, nullptr, nullptr, GetModuleHandleW(nullptr), nullptr); SetForegroundWindow(own);
    HRESULT shown = d->Show(own); DestroyWindow(own);
    Ptr<IShellItemArray> a; DWORD n = 0; if (FAILED(shown) || FAILED(d->GetResults(a.put())) || FAILED(a->GetCount(&n))) return r;
    for (DWORD i = 0; i < n && i < 200; i++) { Ptr<IShellItem> s; PWSTR p = nullptr; if (SUCCEEDED(a->GetItemAt(i, s.put())) && SUCCEEDED(s->GetDisplayName(SIGDN_FILESYSPATH, &p))) r.push_back(p); CoTaskMemFree(p); } return r;
}
static Pixels icon(IShellItem* s, UINT side) {
    Pixels r; Ptr<IShellItemImageFactory> f; HBITMAP b = nullptr; if (FAILED(s->QueryInterface(IID_PPV_ARGS(f.put())))) return r;
    for (int i = 0; FAILED(f->GetImage({(LONG)side, (LONG)side}, SIIGBF_ICONONLY | SIIGBF_RESIZETOFIT, &b)); i++) { if (i == 6) return r; Sleep(60 << i); }        // asked for many at once, the shell now and then fails one; always called off the main thread
    BITMAP m; GetObjectW(b, sizeof m, &m); r.w = m.bmWidth; r.h = m.bmHeight; r.p.resize((size_t)r.w * r.h * 4); BITMAPINFO i{}; i.bmiHeader = {sizeof(BITMAPINFOHEADER), (LONG)r.w, -(LONG)r.h, 1, 32, BI_RGB, 0, 0, 0, 0, 0};
    HDC dc = GetDC(nullptr); GetDIBits(dc, b, 0, r.h, r.p.data(), &i, DIB_RGB_COLORS); ReleaseDC(nullptr, dc); DeleteObject(b); bool any = false, straight = false; auto& p = r.p;
    for (size_t k = 0; k < p.size(); k += 4) { any |= p[k + 3] != 0; straight |= std::max({p[k], p[k + 1], p[k + 2]}) > p[k + 3]; }
    for (size_t k = 0; k < p.size(); k += 4) { if (!any) p[k + 3] = 255; else if (straight) for (int c = 0; c < 3; c++) p[k + c] = (BYTE)(p[k + c] * p[k + 3] / 255); } return r;
}
Pixels fileIcon(const Str& path, UINT side) { Ptr<IShellItem> s; check_hresult(SHCreateItemFromParsingName(path.c_str(), nullptr, IID_PPV_ARGS(s.put()))); return icon(s.get(), side); }
Pixels appIcon(const Str& id, UINT side) { Ptr<IShellItem> s; check_hresult(SHCreateItemInKnownFolder(FOLDERID_AppsFolder, 0, id.c_str(), IID_PPV_ARGS(s.put()))); return icon(s.get(), side); }
static void blur(std::vector<BYTE>& p, int w, int h, int r, int times) {
    std::vector<BYTE> t(p.size()); for (int n = 0; n < times * 2; n++) {
        bool down = n & 1; int len = down ? h : w, rows = down ? w : h, step = down ? w * 4 : 4, jump = down ? 4 : w * 4;
        for (int y = 0; y < rows; y++) for (int c = 0; c < 3; c++) { const BYTE* s = p.data() + (size_t)y * jump + c; BYTE* d = t.data() + (size_t)y * jump + c; int sum = 0; auto at = [&](int i) { return (int)s[(size_t)std::clamp(i, 0, len - 1) * step]; }; for (int i = -r; i <= r; i++) sum += at(i); for (int i = 0; i < len; i++) { d[(size_t)i * step] = (BYTE)(sum / (2 * r + 1)); sum += at(i + r + 1) - at(i - r); } }
        p.swap(t);
    }
    for (size_t i = 3; i < p.size(); i += 4) p[i] = 255;
}

// ---- drawing ----
void Ink::open() {
    *this = {}; check_hresult(D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, D3D11_CREATE_DEVICE_BGRA_SUPPORT | D3D11_CREATE_DEVICE_PREVENT_INTERNAL_THREADING_OPTIMIZATIONS, nullptr, 0, D3D11_SDK_VERSION, d3.put(), nullptr, nullptr));
    auto dx = d3.as<IDXGIDevice1>(); dx->SetMaximumFrameLatency(1); check_hresult(D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED, __uuidof(ID2D1Factory1), nullptr, f2.put_void())); check_hresult(f2->CreateDevice(dx.get(), dev.put())); check_hresult(dev->CreateDeviceContext(D2D1_DEVICE_CONTEXT_OPTIONS_NONE, dc.put()));
    Ptr<IDXGIAdapter> ad; check_hresult(dx->GetAdapter(ad.put())); check_hresult(ad->GetParent(__uuidof(IDXGIFactory2), dxgi.put_void())); check_hresult(DCompositionCreateDevice(dx.get(), __uuidof(IDCompositionDevice), comp.put_void()));
    check_hresult(DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED, __uuidof(IDWriteFactory), (IUnknown**)dw.put_void())); check_hresult(dc->CreateSolidColorBrush(white(), one.put())); check_hresult(f2->CreateStrokeStyle(D2D1::StrokeStyleProperties(D2D1_CAP_STYLE_ROUND, D2D1_CAP_STYLE_ROUND, D2D1_CAP_STYLE_ROUND, D2D1_LINE_JOIN_ROUND), nullptr, 0, round.put()));
}
Ptr<ID2D1LinearGradientBrush> Ink::fade(Col a, Col b, float x0, float y0, float x1, float y1) { D2D1_GRADIENT_STOP s[]{{0, a}, {1, b}}; Ptr<ID2D1GradientStopCollection> g; Ptr<ID2D1LinearGradientBrush> r; check_hresult(dc->CreateGradientStopCollection(s, 2, g.put())); check_hresult(dc->CreateLinearGradientBrush(D2D1::LinearGradientBrushProperties({x0, y0}, {x1, y1}), g.get(), r.put())); return r; }
Ptr<ID2D1PathGeometry> Ink::shape(R b, float r) {
    Ptr<ID2D1PathGeometry> g; Ptr<ID2D1GeometrySink> k; check_hresult(f2->CreatePathGeometry(g.put())); check_hresult(g->Open(k.put())); float e = r * 2 >= std::min(b.w, b.h) - .5f ? 1 : 2 / 2.35f; bool first = true;
    for (int q = 0; q < 4; q++) for (int i = 0; i <= 14; i++) { float a = i / 14.f * 1.5707963f, c = std::pow(std::max(std::cos(a), 0.f), e) * r, s = std::pow(std::sin(a), e) * r; float x = q == 0 ? b.x + r - c : q == 1 ? b.x + b.w - r + s : q == 2 ? b.x + b.w - r + c : b.x + r - s, y = q == 0 ? b.y + r - s : q == 1 ? b.y + r - c : q == 2 ? b.y + b.h - r + s : b.y + b.h - r + c;
        if (first) { k->BeginFigure({x, y}, D2D1_FIGURE_BEGIN_FILLED); first = false; } else k->AddLine({x, y}); }
    k->EndFigure(D2D1_FIGURE_END_CLOSED); check_hresult(k->Close()); return g;
}
Ptr<ID2D1PathGeometry> Ink::poly(std::initializer_list<D2D1_POINT_2F> p, bool closed) { Ptr<ID2D1PathGeometry> g; Ptr<ID2D1GeometrySink> k; check_hresult(f2->CreatePathGeometry(g.put())); check_hresult(g->Open(k.put())); k->BeginFigure(*p.begin(), D2D1_FIGURE_BEGIN_FILLED); for (auto i = p.begin() + 1; i != p.end(); i++) k->AddLine(*i); k->EndFigure(closed ? D2D1_FIGURE_END_CLOSED : D2D1_FIGURE_END_OPEN); check_hresult(k->Close()); return g; }
void Ink::ring(float x, float y, float r, float wide, float from, float to, Col c) {
    if (to - from <= .001f) return;
    if (to - from >= .999f) { dc->DrawEllipse({{x, y}, r, r}, ink(c), wide); return; }
    auto at = [&](float t) { return D2D1_POINT_2F{x + std::sin(t * 6.2831853f) * r, y - std::cos(t * 6.2831853f) * r}; }; Ptr<ID2D1PathGeometry> g; Ptr<ID2D1GeometrySink> k; check_hresult(f2->CreatePathGeometry(g.put())); check_hresult(g->Open(k.put())); k->BeginFigure(at(from), D2D1_FIGURE_BEGIN_HOLLOW);
    k->AddArc({at(to), {r, r}, 0, D2D1_SWEEP_DIRECTION_CLOCKWISE, to - from > .5f ? D2D1_ARC_SIZE_LARGE : D2D1_ARC_SIZE_SMALL}); k->EndFigure(D2D1_FIGURE_END_OPEN); check_hresult(k->Close()); dc->DrawGeometry(g.get(), ink(c), wide, wide > 6.5f ? round.get() : nullptr);
}
void Ink::text(const Str& s, R r, float size, int weight, Col c, const char* how) {
    if (s.empty()) return;
    auto& f = fonts[std::to_wstring((int)(size * 10)) + L"|" + std::to_wstring(weight) + Str(how, how + strlen(how))];
    if (!f) {
        bool i = strchr(how, 'i'), wrap = strchr(how, 'w'); check_hresult(dw->CreateTextFormat(i ? L"Segoe Fluent Icons" : L"Segoe UI", nullptr, (DWRITE_FONT_WEIGHT)weight, DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL, size, L"vi", f.put()));
        f->SetTextAlignment(strchr(how, 'c') ? DWRITE_TEXT_ALIGNMENT_CENTER : strchr(how, 'r') ? DWRITE_TEXT_ALIGNMENT_TRAILING : DWRITE_TEXT_ALIGNMENT_LEADING); f->SetParagraphAlignment(wrap ? DWRITE_PARAGRAPH_ALIGNMENT_NEAR : DWRITE_PARAGRAPH_ALIGNMENT_CENTER); if (!wrap) f->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);
        if (!i) { DWRITE_TRIMMING t{DWRITE_TRIMMING_GRANULARITY_CHARACTER, 0, 0}; Ptr<IDWriteInlineObject> dots; if (SUCCEEDED(dw->CreateEllipsisTrimmingSign(f.get(), dots.put()))) f->SetTrimming(&t, dots.get()); }
    }
    dc->DrawText(s.c_str(), (UINT32)s.size(), f.get(), r.d(), ink(c), (D2D1_DRAW_TEXT_OPTIONS)((strchr(how, 'w') ? D2D1_DRAW_TEXT_OPTIONS_CLIP : 0) | D2D1_DRAW_TEXT_OPTIONS_ENABLE_COLOR_FONT));
}
Pic Ink::pic(const Pixels& p) { Pic b; if (p.w) check_hresult(dc->CreateBitmap({p.w, p.h}, p.p.data(), p.w * 4, D2D1::BitmapProperties1(D2D1_BITMAP_OPTIONS_NONE, D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED)), b.put())); return b; }
Pic Ink::file(const Str& path) { auto i = files.find(path); if (i != files.end()) return i->second; Pic b; try { b = pic(picture(path, 200, 200)); } catch (...) {} return files[path] = b; }
void Ink::cover(ID2D1Bitmap1* b, R r, float corner, float alpha) {
    auto s = b->GetSize(); float k = std::max(r.w / s.width, r.h / s.height); Ptr<ID2D1BitmapBrush1> q; check_hresult(dc->CreateBitmapBrush(b, D2D1::BitmapBrushProperties1(D2D1_EXTEND_MODE_CLAMP, D2D1_EXTEND_MODE_CLAMP, D2D1_INTERPOLATION_MODE_HIGH_QUALITY_CUBIC), D2D1::BrushProperties(alpha), q.put()));
    q->SetTransform(D2D1::Matrix3x2F::Scale(k, k) * D2D1::Matrix3x2F::Translation(r.x + (r.w - s.width * k) / 2, r.y + (r.h - s.height * k) / 2)); dc->FillGeometry(shape(r, corner).get(), q.get());
}

Ink g; RECT scr{0, 0, 2560, 1600}; float u = 1.684f, SW = 1520;                 // screen width in units; its height is 950
D2D1::Matrix3x2F move(float x, float y) { return D2D1::Matrix3x2F::Translation(x, y); }
void rim(R b, float r, float a) { if (pale()) a *= 1.6f; auto s = g.shape({b.x + .6f, b.y + .6f, b.w - 1.2f, b.h - 1.2f}, r - .6f); g.dc->DrawGeometry(s.get(), g.fade(white(.58f * a), white(.20f * a), b.x, b.y, b.x + b.w * .6f, b.y + b.h).get(), 1.1f); }
void shadow(R b, float r, float a) { for (int i = 0; i < 18; i++) { float d = i + .5f; g.dc->DrawRoundedRectangle({{b.x - d, b.y - d + 5, b.x + b.w + d, b.y + b.h + d + 5}, r + d, r + d}, g.ink({0, 0, 0, a * .34f * std::exp(-d * d / 110)}), 1.05f); } // between the glass and its shadow, which lies 5 lower, corners included
    Ptr<ID2D1Factory> f; g.dc->GetFactory(f.put()); Ptr<ID2D1PathGeometry> p; Ptr<ID2D1GeometrySink> k; check_hresult(f->CreatePathGeometry(p.put())); check_hresult(p->Open(k.put())); auto top = g.shape(b, r), low = g.shape({b.x, b.y + 5, b.w, b.h}, r); check_hresult(low->CombineWithGeometry(top.get(), D2D1_COMBINE_MODE_EXCLUDE, nullptr, .1f, k.get())); check_hresult(k->Close()); g.dc->FillGeometry(p.get(), g.ink({0, 0, 0, a * .32f})); }
// The reflections of a mirror, slanting across the glass.
static void mirror(ID2D1Geometry* s, R b, float a) {
    float k = pale() ? a : a * .3f, d = std::min(b.w + b.h, 900.f); D2D1_GRADIENT_STOP t[]{{0, white(.10f * k)}, {.14f, white(.10f * k)}, {.27f, white(.40f * k)}, {.40f, white(.06f * k)}, {.47f, white(.22f * k)}, {.54f, white(0)}, {1, white(0)}};
    Ptr<ID2D1GradientStopCollection> c; Ptr<ID2D1LinearGradientBrush> q; check_hresult(g.dc->CreateGradientStopCollection(t, 7, c.put())); check_hresult(g.dc->CreateLinearGradientBrush(D2D1::LinearGradientBrushProperties({b.x, b.y}, {b.x + d * .62f, b.y + d * .55f}), c.get(), q.put())); g.dc->FillGeometry(s, q.get());
}
// The glass of the skin, that of the menu bar; sx, sy: where b's corner is on the screen, or below 0 for a sample.
static void glass(R b, float r, float sx, float sy) {
    auto s = g.shape(b, r);
    if (g.frost && sx > -900) { Ptr<ID2D1BitmapBrush1> q; check_hresult(g.dc->CreateBitmapBrush(g.frost.get(), D2D1::BitmapBrushProperties1(D2D1_EXTEND_MODE_CLAMP, D2D1_EXTEND_MODE_CLAMP, D2D1_INTERPOLATION_MODE_LINEAR), q.put())); q->SetTransform(D2D1::Matrix3x2F::Scale(4 / u, 4 / u) * move(b.x - sx, b.y - sy)); g.dc->FillGeometry(s.get(), q.get()); }
    else g.dc->FillGeometry(s.get(), g.fade(rgb(pale() ? 0xe4dcdf : 0x3c3d44), rgb(pale() ? 0xcdc6ca : 0x2e2f35), b.x, b.y, b.x, b.y + b.h).get());
    g.dc->FillGeometry(s.get(), g.fade({0, 0, 0, 0}, {0, 0, 0, pale() ? .05f : .24f}, b.x, b.y, b.x + b.w * .25f, b.y + b.h).get()); mirror(s.get(), b, 1); rim(b, r, 1);
}

// ---- the widgets ----
static std::vector<std::unique_ptr<Widget>> list; static HWND panel; static POINT origin{1908, 110}; static bool editing = false; static const int SIDE = 24, FOOT = 34;
static const Kind* find(const Str& id) { if (id == appKind.id) return &appKind; for (auto& k : kinds) if (id == k.id) return &k; return nullptr; }
bool alive(Widget* w) { for (auto& p : list) if (p.get() == w) return true; return false; }
static void keep() { Str s; for (auto& w : list) if (!w->leaving) s += Str(w->kind->id) + L"\t" + std::to_wstring(w->c) + L"\t" + std::to_wstring(w->k) + L"\t" + w->data + L"\r\n"; int n = WideCharToMultiByte(CP_UTF8, 0, s.c_str(), (int)s.size(), nullptr, 0, nullptr, nullptr); std::string b(n, 0); WideCharToMultiByte(CP_UTF8, 0, s.c_str(), (int)s.size(), b.data(), n, nullptr, nullptr); Str p = folder + L"tien-ich.txt"; { std::ofstream f((p + L".tmp").c_str(), std::ios::binary); f << b; if (!f.good()) return; } MoveFileExW((p + L".tmp").c_str(), p.c_str(), MOVEFILE_REPLACE_EXISTING); }
static void resample();
void changed(Widget* w, bool k) { if (!w) resample(); for (auto& p : list) if (!w || p.get() == w) p->dirty = true; if (k) keep(); }
static void settle(Widget& w) { w.x = origin.x / u + 14 + 94.f * w.c + (w.kind == &appKind && w.c & 1 ? 8 : 0); w.y = origin.y / u + 14 + 51.5f * w.k; }
static void load() {
    std::ifstream f((folder + L"tien-ich.txt").c_str(), std::ios::binary); for (std::string l; std::getline(f, l) && list.size() < 60;) {
        while (!l.empty() && l.back() == '\r') l.pop_back(); int n = MultiByteToWideChar(CP_UTF8, 0, l.data(), (int)l.size(), nullptr, 0); Str s(n, 0); MultiByteToWideChar(CP_UTF8, 0, l.data(), (int)l.size(), s.data(), n);
        size_t a = s.find(L'\t'), b = a == Str::npos ? a : s.find(L'\t', a + 1), c = b == Str::npos ? b : s.find(L'\t', b + 1); if (c == Str::npos) continue; auto* k = find(s.substr(0, a)); if (!k) continue;
        auto w = std::make_unique<Widget>(); w->kind = k; w->c = _wtoi(s.c_str() + a + 1); w->k = _wtoi(s.c_str() + b + 1); w->data = s.substr(c + 1); list.push_back(std::move(w)); }
}
static bool fits(const Widget& w, const std::vector<R>& taken) {
    float ww = w.kind->w, h = w.kind->h; if (w.x < 6 || w.x + ww > SW - 6 || w.y < 40 || w.y + h + 22 > 868) return false;
    auto hit = [&](R r) { return w.x < r.x + r.w && w.x + ww > r.x && w.y < r.y + r.h && w.y + h + 18 > r.y; }; for (auto& r : taken) if (hit(r)) return false;
    for (auto& o : list) if (o.get() != &w && !o->leaving && hit({o->x - 6, o->y - 2, o->kind->w + 12, o->kind->h + 20})) return false; return true;
}
static BOOL CALLBACK skins(HWND h, LPARAM out) { wchar_t c[40]{}, t[400]{}; GetClassNameW(h, c, 40); if (wcscmp(c, L"RainmeterMeterWindow") || !IsWindowVisible(h)) return TRUE; GetWindowTextW(h, t, 400); if (!wcsstr(t, L"\\MacWidgets\\")) return TRUE; RECT r; GetWindowRect(h, &r); ((std::vector<R>*)out)->push_back({r.left / u, r.top / u, (r.right - r.left) / u, (r.bottom - r.top) / u}); return TRUE; }
// The free place nearest to (x, y).
static bool place(Widget& w, float x, float y, bool fresh) {
    std::vector<R> t; EnumWindows(skins, (LPARAM)&t); if (fresh) t.push_back({0, 0, 272, 950}); float best = 1e9f; int bc = 0, bk = 0, c0 = w.c, k0 = w.k;      // a new one also keeps off the desktop's icons
    for (int k = -1; k < 17; k++) for (int c = -16; c < 5; c++) { w.c = c; w.k = k; settle(w); float d = std::abs(w.x - x) + std::abs(w.y - y); if (d < best && fits(w, t)) { best = d; bc = c; bk = k; } }
    bool ok = best < 1e9f; w.c = ok ? bc : c0; w.k = ok ? bk : k0; settle(w); return ok || (fresh && place(w, x, y, false));
}
static void add(const Kind* k, const Str& data) {
    On on(screens()[0]);
    auto w = std::make_unique<Widget>(); w->kind = k; w->data = data; w->c = -2; settle(*w); if (!place(*w, w->x, 900, true)) { MessageBeep(MB_ICONWARNING); return; }
    w->born = clockNow() + .18; Widget* p = w.get(); list.push_back(std::move(w)); if (k->start) k->start(*p); editing = true; keep();
}
static LRESULT CALLBACK widgetProc(HWND h, UINT m, WPARAM w, LPARAM l);
static void closeWidget(Widget& w) { w.on.reset(); if (w.wnd && IsWindow(w.wnd)) DestroyWindow(w.wnd); w.wnd = nullptr; }
static void draw(Widget& w) {
    auto& s = *w.on; R b{0, 0, w.kind->w, w.kind->h}; float r = b.w < 100 ? 18 : 26; s.begin(); { At a(D2D1::Matrix3x2F::Scale(u, u)); At o(move(SIDE, SIDE)); shadow(b, r, 1); glass(b, r, w.x + w.dx, w.y + w.dy); try { w.kind->draw(g, w, b); } catch (const std::exception&) {}
        bool full = w.kind->id[0] == L'p' || !wcscmp(w.kind->id, L"note") || !wcscmp(w.kind->id, L"count"); if (full) rim(b, r, .8f);
        Str n = w.kind == &appKind ? w.data.substr(std::min(w.data.find(L'?'), w.data.size() - 1) + 1) : w.kind->name; float wide = std::max(b.w, 96.f); R t{(b.w - wide) / 2, b.h + 7, wide, 20}; if (b.w < 100) t = {-SIDE + 0.f, b.h + 6, b.w + 2 * SIDE, 18};
        g.text(n, {t.x, t.y + 1, t.w, t.h}, 13, 600, {0, 0, 0, .55f}, "c"); g.text(n, t, 13, 600, white(), "c");
        if (editing) { g.dot(5, 6, 13, {0, 0, 0, .25f}); g.dot(5, 5, 12, rgb(0xd9d5e0)); g.line(0, 5, 10, 5, 2.2f, rgb(0x2a2533)); } }
    s.end(); w.dirty = false; w.next = w.kind->every ? GetTickCount64() + w.kind->every * 1000 - (w.kind->every == 1 ? GetTickCount64() % 1000 : 0) : ~0ull;
}

// ---- the stage: one window over the screen for the menu and the gallery, only while they are open ----
struct Item { Str name; wchar_t sign; bool red; std::function<void()> act; };
struct Choice { R r; int what, i; };               // what: 0 widget, 1 app, 2 wallpaper, 3 another picture
struct App { Str id, name, key; Pic pic; }; struct Wall { Str path, name; Pic pic; };
static struct Stage {
    HWND wnd = nullptr; RECT scr{}; std::unique_ptr<Surface> on; Pic back; int mode = 0, hover = -1, tab = 0, session = 0; double since = 0, closing = 0; bool dirty = false; R menu{}; std::vector<Item> items;     // mode 1 menu, 2 gallery
    Str find; float scroll = 0, aim = 0, tall = 0; std::vector<Choice> cards; std::vector<App> apps; std::vector<Wall> walls; bool appsAsked = false; std::map<int, Pic> samples; std::function<void()> after; bool deep = false;
} st;
static void resample() { if (st.wnd) { st.samples.clear(); st.dirty = true; } }
static const float SHEET_W = 816, SHEET_Y = 92, VIEW = 132; static float sheetX() { return (SW - SHEET_W) / 2; }
static R tabAt(int i) { return {sheetX() + SHEET_W / 2 - 195 + i * 130, SHEET_Y + 84, 130, 32}; }
static void dismiss(std::function<void()> then = nullptr) { if (!st.wnd || st.closing) return; st.closing = clockNow(); st.after = then; st.dirty = true; }
static void arrange() {
    st.cards.clear(); Str f = fold(st.find); float x0 = sheetX() + 40, y = 0, x = 0, row = 0; auto put = [&](float w, float h, float gap, int what, int i) { if (x + w > 737) { x = 0; y += row; row = 0; } st.cards.push_back({{x0 + x, y, w, h}, what, i}); x += w + gap; row = std::max(row, h + (what == 1 ? 40 : what == 0 ? 62 : 44)); };
    if (st.tab == 0) for (size_t i = 0; i < kinds.size(); i++) { auto& k = kinds[i]; if (f.empty() || fold(Str(k.name) + L" " + k.about + L" " + k.words).find(f) != Str::npos) put(k.w, k.h, 16, 0, (int)i); }
    if (st.tab == 1) for (size_t i = 0; i < st.apps.size(); i++) if (f.empty() || st.apps[i].key.find(f) != Str::npos) put(70, 70, 25, 1, (int)i);
    if (st.tab == 2) { if (f.empty()) put(235, 147, 15, 3, 0); for (size_t i = 0; i < st.walls.size(); i++) if (f.empty() || fold(st.walls[i].name).find(f) != Str::npos) put(235, 147, 15, 2, (int)i); }
    st.tall = y + row + 30; float most = std::max(0.f, st.tall - (950 - SHEET_Y - VIEW)); st.aim = std::clamp(st.aim, 0.f, most); st.hover = -1; st.dirty = true;
}
static void listApps() {
    if (st.appsAsked) return;
    st.appsAsked = true; int session = st.session;
    job([session] {
        Ptr<IShellItem> f; check_hresult(SHGetKnownFolderItem(FOLDERID_AppsFolder, KF_FLAG_DEFAULT, nullptr, IID_PPV_ARGS(f.put()))); Ptr<IEnumShellItems> e; check_hresult(f->BindToHandler(nullptr, BHID_EnumItems, IID_PPV_ARGS(e.put()))); std::vector<std::pair<App, Ptr<IShellItem>>> v;
        for (;;) { Ptr<IShellItem> s; if (e->Next(1, s.put(), nullptr) != S_OK) break; PWSTR a = nullptr, b = nullptr; if (SUCCEEDED(s->GetDisplayName(SIGDN_NORMALDISPLAY, &a)) && SUCCEEDED(s->GetDisplayName(SIGDN_PARENTRELATIVEPARSING, &b))) { App p; p.id = b; p.name = a; p.key = fold(p.name); bool junk = p.key.rfind(L"uninstall", 0) == 0 || p.key.find(L"readme") != Str::npos || p.id.rfind(L"http", 0) == 0 || p.id.find_first_of(L"\t?\r\n") != Str::npos; if (!junk) v.push_back({p, s}); } CoTaskMemFree(a); CoTaskMemFree(b); }
        std::sort(v.begin(), v.end(), [](auto& a, auto& b) { return CompareStringEx(L"vi-VN", 0, a.first.name.c_str(), -1, b.first.name.c_str(), -1, nullptr, nullptr, 0) == CSTR_LESS_THAN; }); std::vector<App> names; for (auto& p : v) names.push_back(p.first);
        later([session, names] { if (st.session == session && st.wnd) { st.apps = names; arrange(); } });
        for (size_t i = 0; i < v.size(); i++) { if (st.session != session) return; auto px = std::make_shared<Pixels>(icon(v[i].second.get(), 96)); later([session, i, px] { if (st.session == session && st.wnd && i < st.apps.size() && px->w) { st.apps[i].pic = g.pic(*px); st.dirty = true; } }); }
    });
}
static Str wallpaper() { wchar_t p[600]{}; DWORD n = sizeof p; RegGetValueW(HKEY_CURRENT_USER, L"Control Panel\\Desktop", L"WallPaper", RRF_RT_REG_SZ, nullptr, p, &n); return p; }
static void listWalls() {
    int session = st.session; job([session] {
        wchar_t pack[MAX_PATH]{}; ExpandEnvironmentStringsW(L"%LOCALAPPDATA%\\Programs\\MacUI\\Hinh nen", pack, MAX_PATH); std::vector<Str> dirs{L"E:\\MacUI\\wallpaper", pack}; Str now = wallpaper(); if (size_t i = now.find_last_of(L'\\'); i != Str::npos && lstrcmpiW(now.substr(0, i + 1).c_str(), folder.c_str()) && lstrcmpiW(now.substr(0, i).c_str(), dirs[0].c_str()) && lstrcmpiW(now.substr(0, i).c_str(), pack)) dirs.push_back(now.substr(0, i)); wchar_t win[MAX_PATH]; GetWindowsDirectoryW(win, MAX_PATH); Str web = Str(win) + L"\\Web\\Wallpaper"; WIN32_FIND_DATAW d;
        if (HANDLE h = FindFirstFileW((web + L"\\*").c_str(), &d); h != INVALID_HANDLE_VALUE) { do if (d.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY && d.cFileName[0] != L'.') dirs.push_back(web + L"\\" + d.cFileName); while (FindNextFileW(h, &d)); FindClose(h); }
        std::vector<Wall> v; static const std::pair<const wchar_t*, const wchar_t*> NAMES[]{{L"hinh-nen-github-3d", L"GitHub 3D, sóng sáng"}, {L"hinh-nen-github", L"GitHub"}, {L"hinh-nen-chieu-sau", L"GitHub, chiều sâu"}, {L"hinh-nen-code", L"Trang code phát sáng"}};
        for (auto& dir : dirs) if (HANDLE h = FindFirstFileW((dir + L"\\*").c_str(), &d); h != INVALID_HANDLE_VALUE) { int n = 0; do { Str f = d.cFileName; size_t dot = f.find_last_of(L'.'); if (d.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY || dot == Str::npos) continue; Str e = fold(f.substr(dot)); if (e != L".png" && e != L".jpg" && e != L".jpeg") continue; Str nice = f.substr(0, dot); bool known = false; for (auto& p : NAMES) if (nice == p.first) nice = p.second, known = true; if (!known) { size_t s = dir.find_last_of(L'\\'); nice = (dir.rfind(web, 0) == 0 ? dir.substr(s + 1) + L" " : Str()) + nice; } v.push_back({dir + L"\\" + f, nice, nullptr}); } while (FindNextFileW(h, &d) && ++n < 60); FindClose(h); }
        later([session, v] { if (st.session == session && st.wnd) { st.walls = v; arrange(); } });
        for (size_t i = 0; i < v.size(); i++) { if (st.session != session) return; auto px = std::make_shared<Pixels>(); try { *px = picture(v[i].path, 400, 250); } catch (...) { continue; } later([session, i, px] { if (st.session == session && st.wnd && i < st.walls.size()) { st.walls[i].pic = g.pic(*px); st.dirty = true; } }); }
    });
}
static void setWall(Str p) { job([p] { SystemParametersInfoW(SPI_SETDESKWALLPAPER, 0, (void*)p.c_str(), SPIF_UPDATEINIFILE | SPIF_SENDCHANGE); }); }
// The picture of the waves in the chosen colours, for all that takes its own from the wallpaper: the glass of the widgets, the bars, the lock screen's way back.
static const wchar_t OURS[] = L"hinh-nen-github-3d"; static bool ours(const Str& p) { return p.find(OURS) != Str::npos; }
void stillSoon(int ms) {
    static std::atomic<int> asked{0}; static std::mutex one; int me = ++asked;
    job([me, ms] {
        Sleep(ms); if (asked != me) return; std::lock_guard l(one); if (asked != me) return; Str was = wallpaper(), to;
        if (tint().c.empty()) { wchar_t pack[MAX_PATH]{}; ExpandEnvironmentStringsW(L"%LOCALAPPDATA%\\Programs\\MacUI\\Hinh nen\\", pack, MAX_PATH); for (Str d : {Str(L"E:\\MacUI\\wallpaper\\"), Str(pack)}) if (Str f = d + OURS + L".png"; to.empty() && GetFileAttributesW(f.c_str()) != INVALID_FILE_ATTRIBUTES) to = f; }
        if (to.empty()) { Str a = folder + OURS + L"-mau-1.png", b = folder + OURS + L"-mau-2.png"; to = lstrcmpiW(was.c_str(), a.c_str()) ? a : b; if (!saveStill(to)) return; }      // under another name, or nobody would notice
        if (lstrcmpiW(was.c_str(), to.c_str())) SystemParametersInfoW(SPI_SETDESKWALLPAPER, 0, (void*)to.c_str(), SPIF_UPDATEINIFILE | SPIF_SENDCHANGE);
    });
}
Pic freeze() {                             // what is on the screen now, blurred, for the glass of the menu
    int w = scr.right - scr.left, h = scr.bottom - scr.top; Pixels p{(UINT)w / 4, (UINT)h / 4}; p.p.resize((size_t)p.w * p.h * 4); BITMAPINFO i{}; i.bmiHeader = {sizeof(BITMAPINFOHEADER), (LONG)p.w, -(LONG)p.h, 1, 32, BI_RGB, 0, 0, 0, 0, 0}; void* bits = nullptr;
    HDC s = GetDC(nullptr), m = CreateCompatibleDC(s); HBITMAP b = CreateDIBSection(s, &i, DIB_RGB_COLORS, &bits, nullptr, 0); HGDIOBJ was = SelectObject(m, b); SetStretchBltMode(m, HALFTONE); StretchBlt(m, 0, 0, p.w, p.h, s, scr.left, scr.top, w, h, SRCCOPY); GdiFlush(); memcpy(p.p.data(), bits, p.p.size()); SelectObject(m, was); DeleteObject(b); DeleteDC(m); ReleaseDC(nullptr, s);
    blur(p.p, p.w, p.h, 5, 3); return g.pic(p);
}
static LRESULT CALLBACK stageProc(HWND h, UINT m, WPARAM w, LPARAM l);
static bool stage(int mode) {
    if (!st.wnd) {
        st.scr = scr; st.back = freeze(); int w = scr.right - scr.left, h = scr.bottom - scr.top - 1;           // a line short of full screen, which would hide the dock
        st.wnd = CreateWindowExW(WS_EX_NOREDIRECTIONBITMAP | WS_EX_TOOLWINDOW | WS_EX_TOPMOST, L"MacUIStage", L"", WS_POPUP, scr.left, scr.top, w, h, nullptr, nullptr, GetModuleHandleW(nullptr), nullptr); if (!st.wnd) return false;
        st.on = std::make_unique<Surface>(st.wnd, w, h);
    }
    st.mode = mode; st.since = clockNow(); st.closing = 0; st.after = nullptr; st.hover = -1; st.dirty = true; ShowWindow(st.wnd, SW_SHOW); SetForegroundWindow(st.wnd); SetFocus(st.wnd); return true;
}
static void unstage() { if (st.mode == 4) learnClose(); auto f = st.after; HWND h = st.wnd; int s = st.session + 1; st = {}; st.session = s; if (h) DestroyWindow(h); if (f) f(); if (!st.wnd && g.d3) { g.dev->ClearResources(); if (auto t = g.d3.try_as<IDXGIDevice3>()) t->Trim(); } }
static void gallery(int tab) { if (!stage(2)) return; st.tab = tab; st.find.clear(); st.scroll = st.aim = 0; listApps(); listWalls(); arrange(); }
static R hueBox; static void colours(int px, int py) { hueOpen(); float x = px / u, y = py / u; hueBox = {std::clamp(x, 12.f, SW - HUE_W - 12), std::clamp(y - 60, 40.f, 950 - HUE_H - 90), HUE_W, HUE_H}; stage(3); }
void learnOpen(int tab) { if (st.wnd) return; On on(mouseScreen()); if (!learnStart(tab)) return; hueBox = {(SW - LEARN_W) / 2, (950 - LEARN_H) / 2 - 8, LEARN_W, LEARN_H}; if (!stage(4)) learnClose(); }
void learnLeave() { if (st.mode == 4) dismiss(); }
static void remove(Widget* w) { if (!alive(w)) return; w->leaving = true; w->left = clockNow(); keep(); }
static void openMenu(int px, int py, Widget* w) {
    if (st.wnd) return;
    On on(screenAt({px, py})); px -= scr.left; py -= scr.top; auto show = [at = scr](int tab) { return [=] { On on(at); gallery(tab); }; };
    if (w && w->kind->choose) st.items.push_back({w->kind->choose, w->kind->start && w->data.find(L'\\') != Str::npos && w->kind->id[0] != L'p' ? L'\xE70F' : w->kind->id[0] == L'p' ? L'\xE8B9' : L'\xE72C', false, [w] { if (alive(w)) w->kind->chosen(*w); }});
    st.items.push_back({L"Thêm tiện ích", L'\xE710', false, show(0)}); if (editing) st.items.push_back({L"Xong", L'\xE73E', false, [] { editing = false; changed(nullptr); }}); else if (!list.empty()) st.items.push_back({L"Sắp xếp tiện ích", L'\xE7C2', false, [] { editing = true; changed(nullptr); }});
    st.items.push_back({L"Đổi hình nền", L'\xE771', false, show(2)}); if (static const bool waves = GetFileAttributesW((folder + L"back.png").c_str()) != INVALID_FILE_ATTRIBUTES; waves) st.items.push_back({L"Đổi màu nền", L'\xE790', false, [at = scr, px, py] { On on(at); colours(px, py); }}); if (dockThere()) st.items.push_back({dockOff() ? L"Dùng lại Dock macOS" : L"Dùng thanh Windows", dockOff() ? L'\xE75B' : L'\xE90E', false, [] { dockSwitch(); }}); st.items.push_back({L"Cài đặt Windows", L'\xE713', false, [] { launch(L"ms-settings:personalization"); }}); if (w) st.items.push_back({L"Xóa tiện ích", L'\xE74D', true, [w] { remove(w); }});
    auto items = st.items; float x = px / u, y = py / u, h = 16 + 46.f * items.size(), ww = 242; st.menu = {x + ww > SW - 10 ? std::max(10.f, x - ww) : x, y + h > 940 ? std::max(40.f, y - h) : y, ww, h}; if (!stage(1)) st.items.clear();
}
void glassOver(R b, float r, Col tint, float a, ID2D1Bitmap1* back) {
    auto s = g.shape(b, r); Ptr<ID2D1BitmapBrush1> q; if (back) { check_hresult(g.dc->CreateBitmapBrush(back, D2D1::BitmapBrushProperties1(D2D1_EXTEND_MODE_CLAMP, D2D1_EXTEND_MODE_CLAMP, D2D1_INTERPOLATION_MODE_LINEAR), D2D1::BrushProperties(a), q.put())); q->SetTransform(D2D1::Matrix3x2F::Scale(4 / u, 4 / u)); g.dc->FillGeometry(s.get(), q.get()); }
    tint.a *= a; g.dc->FillGeometry(s.get(), g.ink(tint)); mirror(s.get(), b, a); rim(b, r, 1.1f * a);
}
float ease(double t) { t = std::clamp(t, 0., 1.); return (float)(1 - std::pow(1 - t, 3.6)); }
static void sample(int i) {                       // a widget drawn once into a picture of its own
    auto& k = kinds[i]; Ptr<ID2D1Bitmap1> b; Ptr<ID2D1Image> was; g.dc->GetTarget(was.put()); check_hresult(g.dc->CreateBitmap({(UINT)std::ceil(k.w * u), (UINT)std::ceil(k.h * u)}, nullptr, 0, D2D1::BitmapProperties1(D2D1_BITMAP_OPTIONS_TARGET, D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED)), b.put()));
    D2D1_MATRIX_3X2_F t; g.dc->GetTransform(&t); g.dc->SetTarget(b.get()); g.dc->SetTransform(D2D1::Matrix3x2F::Scale(u, u)); g.dc->Clear(D2D1::ColorF(0, 0, 0, 0)); Widget w; w.kind = &k; w.sample = true; R r{0, 0, k.w, k.h}; glass(r, 26, -1000, 0); k.draw(g, w, r); g.dc->SetTarget(was.get()); g.dc->SetTransform(t); st.samples[i] = b;
}
static bool drawStage() {
    On on(st.scr);
    double now = clockNow(); bool busy = false, small = st.mode != 2; float in = ease((now - st.since) / (small ? .22 : .42)), out = st.closing ? (float)std::clamp((now - st.closing) / (small ? .12 : .20), 0., 1.) : 0; if (now - st.since < .45 || st.closing) busy = true;
    if (st.closing && out >= 1) { unstage(); return false; }
    if (st.mode == 2) for (auto& c : st.cards) if (c.what == 0 && !st.samples[c.i]) { g.dc->BeginDraw(); sample(c.i); check_hresult(g.dc->EndDraw()); }
    st.on->begin(); { At a(D2D1::Matrix3x2F::Scale(u, u));
        if (st.mode == 4) {
            float k = (.92f + .08f * in) * (1 - .04f * out), a = in * (1 - out); R b = hueBox; g.dc->FillRectangle({0, 0, SW, 951}, g.ink({0, 0, 0, .22f * a})); At z(D2D1::Matrix3x2F::Scale(k, k, {b.x + b.w / 2, b.y + b.h / 2})); shadow(b, 32, 1.1f * a); glassOver(b, 32, pale() ? rgb(0xffffff, .82f) : rgb(0x211d27, .80f), a, st.back.get());
            At o(move(b.x, b.y)); if (a < 1) g.dc->PushLayer(D2D1::LayerParameters1({0, 0, b.w, b.h}, nullptr, D2D1_ANTIALIAS_MODE_PER_PRIMITIVE, D2D1::IdentityMatrix(), a), nullptr); learnDraw(); if (a < 1) g.dc->PopLayer();
        } else if (st.mode == 3) {
            float k = (.8f + .2f * in) * (1 - .06f * out), a = in * (1 - out); R b = hueBox; At z(D2D1::Matrix3x2F::Scale(k, k, {b.x + 20, b.y + 60})); shadow(b, 28, 1.1f * a); glassOver(b, 28, pale() ? rgb(0xffffff, .84f) : rgb(0x211d27, .72f), a, st.back.get()); At o(move(b.x, b.y)); hueDraw(a);
        } else if (st.mode == 1) {
            float k = (.7f + .3f * in) * (1 - .06f * out), a = in * (1 - out); R b = st.menu; At z(D2D1::Matrix3x2F::Scale(k, k, {b.x + 20, b.y + 10})); shadow(b, 26, 1.1f * a); glassOver(b, 26, pale() ? rgb(0xffffff, .72f) : rgb(0x2a1f30, .46f), a, st.back.get());
            for (size_t i = 0; i < st.items.size(); i++) { auto& t = st.items[i]; float y = b.y + 8 + i * 46.f; Col c = t.red ? rgb(pale() ? 0xc4121f : 0xff6b63, a) : pen(a); if ((int)i == st.hover) g.rect({b.x + 8, y + 1, b.w - 16, 44}, 18, pale() ? pen(.10f * a) : white(.15f * a)); g.icon(t.sign, b.x + 35, y + 23, 19, c); g.text(t.name, {b.x + 62, y, b.w - 74, 46}, 16.5f, 400, c); }
        } else {
            st.scroll += (st.aim - st.scroll) * .28f; if (std::abs(st.aim - st.scroll) > .3f) busy = true; else st.scroll = st.aim;
            float x = sheetX(), dy = (950 - SHEET_Y) * (1 - in + out * out); g.dc->FillRectangle({0, 0, SW, 951}, g.ink({0, 0, 0, .34f * in * (1 - out)})); At slide(move(0, dy)); R b{x, SHEET_Y, SHEET_W, 920}; shadow(b, 38, 1);
            { auto s = g.shape(b, 38); g.dc->FillGeometry(s.get(), g.ink(rgb(0x2b2438))); g.dc->PushLayer(D2D1::LayerParameters1(b.d(), s.get()), nullptr); if (st.back) { At still(move(0, -dy)); g.dc->DrawBitmap(st.back.get(), D2D1::RectF(0, 0, SW, 950), .42f, D2D1_INTERPOLATION_MODE_LINEAR); } g.dc->FillRectangle(b.d(), g.ink(rgb(0x2e2640, .62f))); g.dc->PopLayer(); rim(b, 38, .8f); }
            g.rect({x + SHEET_W / 2 - 32, SHEET_Y + 11, 64, 5}, 2.5f, white(.35f)); R f{x + 40, SHEET_Y + 28, SHEET_W - 80, 42}; g.rect(f, 21, white(.13f)); const wchar_t* hint[]{L"Tìm tiện ích", L"Tìm ứng dụng", L"Tìm hình nền"}; bool none = st.find.empty();
            g.icon(L'\xE721', none ? x + SHEET_W / 2 - 62 : f.x + 24, f.y + 21, 16, white(.7f)); g.text(none ? hint[st.tab] : st.find + L"|", none ? R{x + SHEET_W / 2 - 44, f.y, 300, 42} : R{f.x + 44, f.y, f.w - 60, 42}, 17, 400, white(none ? .6f : 1));
            const wchar_t* names[]{L"Tiện ích", L"Ứng dụng", L"Hình nền"}; R all = tabAt(0); all.w = 390; g.rect(all, 16, white(.10f)); for (int i = 0; i < 3; i++) { R t = tabAt(i); if (i == st.tab) g.rect({t.x + 2, t.y + 2, t.w - 4, t.h - 4}, 14, white(.24f)); g.text(names[i], t, 14, i == st.tab ? 700 : 400, white(i == st.tab ? 1 : .75f), "c"); }
            float top = SHEET_Y + VIEW; g.dc->PushAxisAlignedClip({x, top, x + SHEET_W, 951}, D2D1_ANTIALIAS_MODE_ALIASED); if (st.cards.empty()) g.text(st.tab == 1 && st.apps.empty() ? L"Đang tìm ứng dụng…" : L"Không tìm thấy", {x, top + 60, SHEET_W, 30}, 16, 400, white(.6f), "c"); Str current = wallpaper();
            for (size_t i = 0; i < st.cards.size(); i++) {
                auto& c = st.cards[i]; R r = c.r; r.y += top + 8 - st.scroll; if (r.y > 950 || r.y + r.h + 50 < top) continue; bool h = (int)i == st.hover; float k = h ? 1.035f : 1; At z(D2D1::Matrix3x2F::Scale(k, k, {r.x + r.w / 2, r.y + r.h / 2}));
                if (c.what == 0) { shadow(r, 26, .6f); g.dc->DrawBitmap(st.samples[c.i].get(), r.d(), 1.f, D2D1_INTERPOLATION_MODE_LINEAR); g.text(kinds[c.i].name, {r.x, r.y + r.h + 7, r.w, 20}, 14.5f, 700, white(), "c"); g.text(kinds[c.i].about, {r.x - 6, r.y + r.h + 26, r.w + 12, 18}, 12, 400, white(.55f), "c"); }
                if (c.what == 1) { auto& a = st.apps[c.i]; if (h) g.rect({r.x - 8, r.y - 4, r.w + 16, r.h + 32}, 16, white(.12f)); if (a.pic) g.dc->DrawBitmap(a.pic.get(), D2D1::RectF(r.x + 8, r.y + 6, r.x + 62, r.y + 60), 1.f, D2D1_INTERPOLATION_MODE_HIGH_QUALITY_CUBIC); else g.rect({r.x + 10, r.y + 8, 50, 50}, 13, white(.1f)); g.text(a.name, {r.x - 9, r.y + 66, r.w + 18, 18}, 11.5f, 400, white(.92f), "c"); }
                if (c.what == 2) { auto& a = st.walls[c.i]; bool cur = !lstrcmpiW(a.path.c_str(), current.c_str()) || (ours(a.path) && ours(current)); shadow(r, 16, .5f); if (a.pic) g.cover(a.pic.get(), r, 16); else g.dc->FillGeometry(g.shape(r, 16).get(), g.ink(white(.08f))); g.dc->DrawGeometry(g.shape(r, 16).get(), g.ink(cur ? rgb(0x4da3ff) : white(.22f)), cur ? 3.f : 1.f); g.text(a.name + (cur ? L"  ✓" : L""), {r.x, r.y + r.h + 7, r.w, 20}, 13, 600, white(.92f), "c"); }
                if (c.what == 3) { g.dc->FillGeometry(g.shape(r, 16).get(), g.ink(white(.10f))); g.dc->DrawGeometry(g.shape(r, 16).get(), g.ink(white(.25f)), 1.f); g.icon(L'\xE8B9', r.x + r.w / 2, r.y + r.h / 2, 34, white(.85f)); g.text(L"Chọn ảnh từ máy…", {r.x, r.y + r.h + 7, r.w, 20}, 13, 600, white(.92f), "c"); }
                if (h && c.what < 2) { float e = c.what ? 12 : 0; g.dot(r.x + 4 + e, r.y + 4 + e / 2, 12, rgb(0x34c759)); g.line(r.x - 1.5f + e, r.y + 4 + e / 2, r.x + 9.5f + e, r.y + 4 + e / 2, 2.2f, white()); g.line(r.x + 4 + e, r.y - 1.5f + e / 2, r.x + 4 + e, r.y + 9.5f + e / 2, 2.2f, white()); }
            }
            g.dc->PopAxisAlignedClip();
        } }
    st.on->end(); st.dirty = false; return busy;
}
static int under(float x, float y) { if (st.mode >= 3) return -1; if (st.mode == 1) { if (!st.menu.has(x, y)) return -1; int i = (int)std::floor((y - st.menu.y - 8) / 46); return i >= 0 && i < (int)st.items.size() ? i : -1; } float top = SHEET_Y + VIEW; if (y < top) return -1; for (size_t i = 0; i < st.cards.size(); i++) { R r = st.cards[i].r; r.y += top + 8 - st.scroll; r.h += 22; if (r.has(x, y)) return (int)i; } return -1; }
static LRESULT CALLBACK stageProc(HWND h, UINT m, WPARAM w, LPARAM l) {
    On on(st.scr); float x = GET_X_LPARAM(l) / u, y = GET_Y_LPARAM(l) / u; if (h != st.wnd) return DefWindowProcW(h, m, w, l);
    if (st.mode == 3 && !st.closing) {
        float a = x - hueBox.x, b = y - hueBox.y; bool in = hueBox.has(x, y);
        if (m == WM_LBUTTONDOWN) { if (!in) { dismiss(); return 0; } SetCapture(h); } if (m == WM_LBUTTONUP) { ReleaseCapture(); st.deep = false; } if (m == WM_RBUTTONUP && !in) { dismiss(); return 0; }
        if (m == WM_MOUSEMOVE || m == WM_LBUTTONDOWN || m == WM_LBUTTONUP || m == WM_RBUTTONUP) { if (hueMouse(m, a, b)) st.dirty = true; st.hover = hueHover(); return 0; } if (m == WM_CHAR && w != 27) { hueKey((wchar_t)w); st.dirty = true; return 0; }
    }
    if (st.mode == 4 && !st.closing) {
        float a = x - hueBox.x, b = y - hueBox.y; bool in = hueBox.has(x, y);
        switch (m) {
        case WM_LBUTTONDOWN: if (!in) { if (!learnHeld()) dismiss(); return 0; } SetCapture(h); [[fallthrough]]; case WM_MOUSEMOVE: if (learnMouse(m, a, b)) st.dirty = true; st.hover = learnHover(); return 0;
        case WM_LBUTTONUP: ReleaseCapture(); st.deep = false; if (learnMouse(m, a, b)) st.dirty = true; return 0; case WM_RBUTTONUP: if (!in && !learnHeld()) dismiss(); return 0;
        case WM_MOUSEWHEEL: { POINT p{GET_X_LPARAM(l), GET_Y_LPARAM(l)}; ScreenToClient(h, &p); if (learnWheel(p.x / u - hueBox.x, p.y / u - hueBox.y, GET_WHEEL_DELTA_WPARAM(w) * .5f)) st.dirty = true; return 0; }
        case WM_KEYDOWN: if (w != VK_ESCAPE) { if (learnKey(w)) st.dirty = true; return 0; } break; case WM_CHAR: if (w != 27 && learnChar((wchar_t)w)) st.dirty = true; return 0;
        }
    }
    switch (m) {
    case WM_SETCURSOR: SetCursor(LoadCursorW(nullptr, (LPCWSTR)(st.hover >= 0 ? IDC_HAND : st.mode == 4 && st.hover == -2 ? IDC_IBEAM : IDC_ARROW))); return TRUE;
    case WM_MOUSEMOVE: { int i = under(x, y); if (i != st.hover) { st.hover = i; st.dirty = true; } return 0; }
    case WM_LBUTTONDOWN: st.deep = true; return 0;
    case WM_RBUTTONUP: case WM_LBUTTONUP: {
        if (!st.deep && m == WM_LBUTTONUP) return 0;          // the end of the long press that opened it
        st.deep = false; if (st.closing || clockNow() - st.since < .1) return 0;
        int i = under(x, y); if (st.mode == 1) { if (i >= 0 && m == WM_LBUTTONUP) { auto f = st.items[i].act; dismiss(f); } else if (!st.menu.has(x, y)) dismiss(); return 0; }
        if (y < SHEET_Y || x < sheetX() || x > sheetX() + SHEET_W) { dismiss(); return 0; } if (m == WM_RBUTTONUP) return 0;
        for (int t = 0; t < 3; t++) if (tabAt(t).has(x, y) && t != st.tab) { st.tab = t; st.scroll = st.aim = 0; st.find.clear(); arrange(); return 0; }
        if (i >= 0) { auto c = st.cards[i]; if (c.what == 0) { auto* k = &kinds[c.i]; dismiss([k] { add(k, L""); }); } else if (c.what == 1) { Str d = st.apps[c.i].id + L"?" + st.apps[c.i].name; dismiss([d] { add(&appKind, d); }); } else if (c.what == 2) { if (ours(st.walls[c.i].path)) stillSoon(0); else setWall(st.walls[c.i].path); st.dirty = true; job([] { Sleep(700); later([] { st.dirty = st.wnd != nullptr; }); }); } else dismiss([] { job([] { auto v = askPictures(false); if (!v.empty()) setWall(v[0]); }); }); } return 0; }
    case WM_MOUSEWHEEL: if (st.mode == 2) { st.aim = std::clamp(st.aim - GET_WHEEL_DELTA_WPARAM(w) * .9f, 0.f, std::max(0.f, st.tall - (950 - SHEET_Y - VIEW))); st.dirty = true; } return 0;
    case WM_KEYDOWN: if (w == VK_ESCAPE) { if (st.mode == 2 && !st.find.empty()) { st.find.clear(); arrange(); } else dismiss(); } return 0;
    case WM_CHAR: if (st.mode == 2 && !st.closing) { if (w == 8) { if (!st.find.empty()) st.find.pop_back(); } else if (w >= 32 && w != 127 && st.find.size() < 40) st.find += (wchar_t)w; else return 0; st.scroll = st.aim = 0; arrange(); } return 0;
    case WM_ACTIVATE: if (LOWORD(w) == WA_INACTIVE && clockNow() - st.since > .3) dismiss(); return 0;
    case WM_CLOSE: dismiss(); return 0;
    }
    return DefWindowProcW(h, m, w, l);
}

// ---- mouse on the widgets ----
static Widget* held; static POINT grip; static bool moved; static double pressed;
static LRESULT CALLBACK widgetProc(HWND h, UINT m, WPARAM wp, LPARAM l) {
    Widget* w = nullptr; for (auto& p : list) if (p->wnd == h) w = p.get();
    if (!w || w->leaving) return DefWindowProcW(h, m, wp, l);
    float x = GET_X_LPARAM(l) / u - SIDE, y = GET_Y_LPARAM(l) / u - SIDE; bool in = x >= 0 && y >= 0 && x < w->kind->w && y < w->kind->h, cross = editing && std::hypot(x - 5, y - 5) < 16;
    switch (m) {
    case WM_MOUSEACTIVATE: return MA_NOACTIVATE;
    case WM_SETCURSOR: { POINT p; GetCursorPos(&p); ScreenToClient(h, &p); bool on = p.x / u >= SIDE - 8 && p.y / u >= SIDE - 8 && p.x / u < SIDE + w->kind->w && p.y / u < SIDE + w->kind->h; SetCursor(LoadCursorW(nullptr, (LPCWSTR)(on && editing ? IDC_SIZEALL : on && w->kind->click ? IDC_HAND : IDC_ARROW))); return TRUE; }
    case WM_LBUTTONDOWN: case WM_LBUTTONDBLCLK: if (cross) { remove(w); return 0; } if (!in) return 0; held = w; moved = false; pressed = clockNow(); GetCursorPos(&grip); if (!(wp & FROM_TWIN)) SetCapture(h); return 0;
    case WM_MOUSEMOVE: if (held == w) { POINT p; GetCursorPos(&p); if (std::hypot(p.x - grip.x, p.y - grip.y) > 5 * u) moved = true; if (editing && moved) { w->dx = (p.x - grip.x) / u; w->dy = (p.y - grip.y) / u; SetWindowPos(h, nullptr, (int)std::lround((w->x + w->dx - SIDE) * u), (int)std::lround((w->y + w->dy - SIDE) * u), 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE); w->dirty = true; } } return 0;
    case WM_LBUTTONUP: if (held == w) { held = nullptr; ReleaseCapture(); if (editing && moved) { float a = w->x + w->dx, b = w->y + w->dy; place(*w, a, b, false); w->dx = a - w->x; w->dy = b - w->y; w->dirty = true; keep(); } else if (!moved && in && w->kind->click && !(editing && w->kind->id[0] != L'p')) w->kind->click(*w, x, y); } return 0;
    case WM_CAPTURECHANGED: if (held == w && (HWND)l != h) { held = nullptr; } return 0;
    case WM_RBUTTONUP: { POINT p; GetCursorPos(&p); openMenu(p.x, p.y, in ? w : nullptr); return 0; }
    }
    return DefWindowProcW(h, m, wp, l);
}
// "Kéo để sắp xếp ... Xong", at the top while the widgets can be moved
static HWND bar; static std::unique_ptr<Surface> barOn; static const float BW = 330, BH = 44;
static void barDraw() { barOn->begin(); { At a(D2D1::Matrix3x2F::Scale(u, u)); At o(move(SIDE, SIDE)); R b{0, 0, BW, BH}; shadow(b, 22, .9f); glass(b, 22, (SW - BW) / 2, 48); g.text(L"Kéo để di chuyển, bấm − để xóa", {20, 0, 230, BH}, 13, 600, pen(.9f)); g.rect({BW - 82, 6, 76, BH - 12}, 16, pen(.92f)); g.text(L"Xong", {BW - 82, 6, 76, BH - 12}, 14, 700, rgb(0x2a2533), "c"); } barOn->end(); }
static LRESULT CALLBACK barProc(HWND h, UINT m, WPARAM w, LPARAM l) { if (m == WM_MOUSEACTIVATE) return MA_NOACTIVATE; if (m == WM_SETCURSOR) { SetCursor(LoadCursorW(nullptr, (LPCWSTR)IDC_HAND)); return TRUE; } if (m == WM_LBUTTONUP) { editing = false; changed(nullptr); return 0; } return DefWindowProcW(h, m, w, l); }
void askMenu(int x, int y) { later([=] { openMenu(x, y, nullptr); }); }                        // from another thread of ours

static LRESULT CALLBACK deskProc(HWND h, UINT m, WPARAM w, LPARAM l) { if (m == WM_APP + 1) { POINT p; GetCursorPos(&p); if (w == 1) openMenu(p.x, p.y, nullptr); if (w == 3) learnOpen((int)l); if (On on(mouseScreen()); w == 2) gallery((int)std::clamp<LPARAM>(l, 0, 2)); return 0; } if (m == WM_APP + 4) { if (!st.wnd && g.d3) later([w] { missionToggle(w == 1); }); return 0; } if (m == WM_APP + 5) { missionLeave(); return 0; } if (m == PANEL) { if (!st.wnd && g.d3) later([w] { panelToggle(w == 1); }); return 0; } if (m == ROW) { if (g.d3) later([w, l] { rowKey((int)w, (HWND)l); }); return 0; } if (m == WM_APP + 3) { if (!st.wnd && !missionOpen()) card((int)w, GET_X_LPARAM(l), GET_Y_LPARAM(l)); return 0; } return DefWindowProcW(h, m, w, l); }
static void readFrost(Str path) {
    job([path] {
        int w = GetSystemMetrics(SM_CXSCREEN) / 4, h = GetSystemMetrics(SM_CYSCREEN) / 4; Str p = path; if (p.empty() || GetFileAttributesW(p.c_str()) == INVALID_FILE_ATTRIBUTES) { wchar_t a[MAX_PATH]; ExpandEnvironmentStringsW(L"%APPDATA%\\Microsoft\\Windows\\Themes\\TranscodedWallpaper", a, MAX_PATH); p = a; }
        auto px = std::make_shared<Pixels>(picture(p, w, h)); blur(px->p, w, h, 4, 3); bool light = pale(); const float veil = light ? .79f : .09f, colour = 1.45f, gain = light ? 1.9f : 1.25f;
        for (size_t i = 0; i < px->p.size(); i += 4) { BYTE* q = &px->p[i]; float l = q[2] * .299f + q[1] * .587f + q[0] * .114f; for (int c = 0; c < 3; c++) { float w = std::clamp((l + (q[c] - l) * colour) * gain, 0.f, 255.f); q[c] = (BYTE)(255 - (255 - w) * (1 - veil)); } }
        later([px] { g.frost = g.pic(*px); changed(nullptr); });
    });
}
void desk() {
    winrt::init_apartment(winrt::apartment_type::multi_threaded); HINSTANCE me = GetModuleHandleW(nullptr); const std::pair<const wchar_t*, WNDPROC> all[]{{L"MacUIWidget", widgetProc}, {L"MacUIStage", stageProc}, {L"MacUIBar", barProc}, {L"MacUIDesk", deskProc}}; for (auto& c : all) { WNDCLASSW k{}; k.lpfnWndProc = c.second; k.hInstance = me; k.lpszClassName = c.first; RegisterClassW(&k); }
    CreateWindowExW(0, L"MacUIDesk", L"", WS_POPUP, 0, 0, 0, 0, HWND_MESSAGE, nullptr, me, nullptr); missionKeys(); load(); bool ready = false, rest = true, shown = false; ULONGLONG checked = 0; Str wall = L"?"; int height = 0; bool wasEditing = false; double down = 0; POINT at{};
    for (;;) {
        MSG m; while (PeekMessageW(&m, nullptr, 0, 0, PM_REMOVE)) { TranslateMessage(&m); DispatchMessageW(&m); }
        bool busy = false; try {
            if (!ready) { g.open(); ready = true; wall = L"?"; for (auto& w : list) { w->pics.clear(); w->seen.clear(); w->loading = false; } }
            std::vector<std::function<void()>> v; { std::lock_guard l(jobs); v.swap(back); } for (auto& f : v) f();
            double t = clockNow(); int sw = GetSystemMetrics(SM_CXSCREEN), sh = GetSystemMetrics(SM_CYSCREEN); scr = {0, 0, sw, sh}; SW = sw / u; if (GetTickCount64() - checked > 150) {
                checked = GetTickCount64(); panel = panelWindow(); if (sh != height) { height = sh; u = sh / 950.f; SW = sw / u; wall = L"?"; if (st.wnd) unstage(); for (auto& w : list) closeWidget(*w); }
                RECT r{}; if (panel && GetWindowRect(panel, &r) && (r.left != origin.x || r.top != origin.y)) origin = {r.left, r.top}; shown = panel && IsWindowVisible(panel); bool was = rest; rest = !shown || locked() || (!st.wnd && covered()); if (was && !rest) changed(nullptr);
                Str now = wallpaper(); now += pale() ? L"\1" : L"\2"; if (now != wall) { wall = now; now.pop_back(); readFrost(now); changed(nullptr); }
                for (auto& w : list) if (w->wnd && (!IsWindow(w->wnd) || GetWindow(w->wnd, GW_OWNER) != panel)) closeWidget(*w);
                for (auto& w : list) if (panel && !w->wnd) { settle(*w); int W = (int)std::lround((w->kind->w + 2 * SIDE) * u), H = (int)std::lround((w->kind->h + SIDE + FOOT) * u); w->wnd = CreateWindowExW(WS_EX_NOREDIRECTIONBITMAP | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE, L"MacUIWidget", L"", WS_POPUP, (int)std::lround((w->x - SIDE) * u), (int)std::lround((w->y - SIDE) * u), W, H, panel, nullptr, me, nullptr); if (w->wnd) { w->on = std::make_shared<Surface>(w->wnd, W, H); w->dirty = true; if (w->born > t - 1) w->on->visual->SetTransform(D2D1::Matrix3x2F::Scale(0, 0)); draw(*w); g.comp->Commit(); ShowWindow(w->wnd, SW_SHOWNOACTIVATE); } }
                for (auto& w : list) if (w->wnd && !(held == w.get()) && !w->dx && !w->dy) layOver(w->wnd, panel, (int)std::lround((w->x - SIDE) * u), (int)std::lround((w->y - SIDE) * u), w->on->w, w->on->h);
                if (editing && list.empty()) editing = false;
                bool want = editing && shown; if (bar && (!want || !IsWindow(bar) || GetWindow(bar, GW_OWNER) != panel)) { barOn.reset(); if (IsWindow(bar)) DestroyWindow(bar); bar = nullptr; }
                if (want) { int W = (int)((BW + 2 * SIDE) * u), H = (int)((BH + 2 * SIDE) * u), X = (sw - W) / 2, Y = (int)((48 - SIDE) * u); if (!bar) { bar = CreateWindowExW(WS_EX_NOREDIRECTIONBITMAP | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE, L"MacUIBar", L"", WS_POPUP, X, Y, W, H, panel, nullptr, me, nullptr); if (bar) { barOn = std::make_unique<Surface>(bar, W, H); barDraw(); ShowWindow(bar, SW_SHOWNOACTIVATE); } } if (bar) layOver(bar, panel, X, Y, W, H); }
            }
            // a long press on a widget opens the menu too
            if (!rest && !st.wnd && !editing && GetAsyncKeyState(GetSystemMetrics(SM_SWAPBUTTON) ? VK_RBUTTON : VK_LBUTTON) & 0x8000) {
                POINT p; GetCursorPos(&p); if (!down) { down = t; at = p; HWND h = WindowFromPoint(p); wchar_t c[40]{}, n[400]{}; if (h) GetClassNameW(h, c, 40), GetWindowTextW(h, n, 400); if (wcscmp(c, L"MacUIWidget") && wcscmp(c, L"MacUITwin") && !(!wcscmp(c, L"RainmeterMeterWindow") && wcsstr(n, L"\\MacWidgets\\"))) down = 1e18; }
                if (std::hypot(p.x - at.x, p.y - at.y) > 6 * u) down = 1e18; else if (t - down > .55) { down = 1e18; Widget* w = held; held = nullptr; ReleaseCapture(); openMenu(p.x, p.y, w); }
            } else down = 0;
            if (editing != wasEditing) { wasEditing = editing; changed(nullptr); }
            if (!rest) {
                for (size_t i = 0; i < list.size(); i++) {
                    auto& w = *list[i]; if (!w.on) continue; if (w.dirty || GetTickCount64() >= w.next) draw(w);
                    if ((w.dx || w.dy) && held != &w) { w.dx *= .72f; w.dy *= .72f; if (std::hypot(w.dx, w.dy) < .5f) w.dx = w.dy = 0; SetWindowPos(w.wnd, nullptr, (int)std::lround((w.x + w.dx - SIDE) * u), (int)std::lround((w.y + w.dy - SIDE) * u), 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE); w.dirty = busy = true; }
                    float k = 1, turn = 0; double age = t - w.born; if (age < .5) { k = age < 0 ? 0 : ease(age / .45) * (1 + .06f * std::sin((float)std::min(age / .45, 1.) * 3.14159f)); busy = true; } if (w.leaving) { k = 1 - (float)std::clamp((t - w.left) / .18, 0., 1.); busy = true; } if (editing) { turn = held == &w ? 0 : std::sin((float)t * 17 + i * 2.1f) * (w.kind->w > 200 ? .45f : .9f); if (held == &w) k *= 1.04f; busy = true; }
                    D2D1::Matrix3x2F q = k == 1 && !turn ? D2D1::Matrix3x2F::Identity() : D2D1::Matrix3x2F::Scale(k, k, {w.on->w / 2.f, w.on->h / 2.f}) * D2D1::Matrix3x2F::Rotation(turn, {w.on->w / 2.f, w.on->h / 2.f}); w.on->visual->SetTransform(q);
                }
                g.comp->Commit(); for (size_t i = 0; i < list.size();) if (list[i]->leaving && t - list[i]->left > .2) { closeWidget(*list[i]); list.erase(list.begin() + i); } else i++;
            }
            busy |= cardFrame(t); busy |= missionFrame(t); busy |= rowFrame(); busy |= panelFrame();
            if (st.wnd && st.mode == 4 && !st.closing && learnTick()) st.dirty = true;
            if (st.wnd && (st.dirty || st.closing || t - st.since < .5)) busy |= drawStage(); if (st.wnd && busy) st.dirty = true;
        } catch (...) { ready = false; cardLost(); missionLost(); rowLost(); panelLost(); if (st.wnd) unstage(); held = nullptr; for (auto& w : list) closeWidget(*w); barOn.reset(); if (bar) DestroyWindow(bar); bar = nullptr; Sleep(500); continue; }
        if (busy) DwmFlush(); else { ULONGLONG n = GetTickCount64() + (cardOpen() || missionOpen() || rowOpen() || panelOpen() ? 50 : rest ? 250 : 90); if (!rest) for (auto& w : list) n = std::min(n, w->next); ULONGLONG c = GetTickCount64(); MsgWaitForMultipleObjects(1, &bell, FALSE, n > c ? (DWORD)(n - c) : 1, QS_ALLINPUT); }
    }
}
