// The Applications panel of macOS 26, for the Windows key and the dock's Start button: a sheet of glass
// with a search field and kinds of apps. Below, as in Windows' Start: the pinned ones, what was used or put in lately, and all of them.
#include "desk.h"
#include <windowsx.h>
#include <propkey.h>
#include <shlobj.h>
#include <shobjidl.h>
#include <powrprof.h>
#include <sddl.h>
#define SECURITY_WIN32
#include <security.h>
#include <fstream>
#include "now.h"

struct Entry { Str id, name, key, target; int kind = 0; bool minor = false; double weight = 0; ULONGLONG used = 0, added = 0; Pic pic; };        // minor: found by searching only
enum What { ICON, LIST, PAST, PASTROW, SHOWALL, SHOWAS, BACK, TILE };        // PAST: one of the few on the first page, PASTROW: across the whole width
struct Cell { R r; int app; What what = ICON; int n = 0; }; struct Act { Str name; std::function<void()> run; bool on = false; };
static std::vector<Entry> all; static bool asked = false, loaded = false; static int round_ = 0; static double read_ = 0;
static const wchar_t* KINDS[]{L"Tiện ích", L"Công việc", L"Sáng tạo", L"Mạng xã hội", L"Trình duyệt", L"Giải trí", L"Lập trình", L"Hệ thống"};
enum { UTILITY, WORK, CREATE, SOCIAL, WEB, FUN, CODE, SYSTEM, COUNT };
static const float W = 676, H = 664, FOOT = 48, SIDE = 40, TOP = 100, PAD = 22, ROWH = 112, LINE = 40, VIEW = H - TOP - FOOT;
static struct Panel { HWND wnd = nullptr, front = nullptr; RECT scr{}; std::unique_ptr<Surface> on; Pic back; float x = 0, y = 0, scroll = 0, aim = 0, tall = 0, slide = 0, slideTo = 0, slideMax = 0; Str find; int kind = -1, pick = -1, hover = -1, chip = -1, over = -1, foot = -1; bool more = false, dirty = true, ended = false; std::vector<Cell> cells; std::vector<std::pair<Str, float>> heads; bool past = false; double still = 0; int told = -1; std::vector<R> chips; std::vector<Act> menu; R power[4], me{}; R menuAt{}; double since = 0, closing = 0, moved = 0, typed = 0; POINT at{-1, -1}; int blink = 0; } p;
static double shutAt = -9, leftAt = -9; static int view = -1;    // 0 grid, 1 list, 2 by kind
bool panelOpen() { return p.wnd; }
static float wide(const Str& s, float size, int weight) { Ptr<IDWriteTextFormat> f; Ptr<IDWriteTextLayout> l; DWRITE_TEXT_METRICS t{}; if (FAILED(g.dw->CreateTextFormat(L"Segoe UI", nullptr, (DWRITE_FONT_WEIGHT)weight, DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL, size, L"vi", f.put())) || FAILED(g.dw->CreateTextLayout(s.c_str(), (UINT32)s.size(), f.get(), 4000, 60, l.put())) || FAILED(l->GetMetrics(&t))) return 60; return t.widthIncludingTrailingWhitespace; }

// ---- the apps ----
static int kindOf(const Str& k) {                   // k: name, identifier and program in small letters
    auto any = [&](std::initializer_list<const wchar_t*> w) { for (auto s : w) if (k.find(s) != Str::npos) return true; return false; };
    if (any({L"zalo", L"teams", L"telegram", L"messenger", L"whatsapp", L"discord", L"skype", L"viber", L"facebook", L"zoom", L"yourphone", L"instagram", L"signal"})) return SOCIAL;
    if (any({L"visualstudio", L"vs code", L"python", L"node.js", L"nodejs", L"\\git\\", L"git bash", L"git cmd", L"git gui", L"terminal", L"powershell", L"cloud sdk", L"docker", L"android studio", L"jetbrains", L"antigravity", L"cursor.", L"claude", L"command prompt", L"postman", L"github"})) return CODE;
    if (any({L"chrome.exe|", L"msedge", L"coccoc", L"firefox", L"opera", L"brave", L"safari"})) return WEB;
    if (any({L"capcut", L"paint", L"photos", L"clipchamp", L"camera", L"photoshop", L"illustrator", L"canva", L"figma", L"premiere", L"blender", L"obs-studio", L"obs studio", L"lightroom", L"screensketch", L"soundrecorder"})) return CREATE;
    if (any({L"zunemusic", L"mediaplayer", L"media player", L"mpc-hc", L"spotify", L"vlc", L"xbox", L"gamingapp", L"solitaire", L"steam", L"epic games", L"netflix", L"tiktok", L"dolby", L"k-lite", L"madvr", L"itunes"})) return FUN;
    if (any({L"microsoft.office", L"word", L"excel", L"outlook", L"onenote", L"officehub", L"todos", L"stickynotes", L"notepad", L"expertmeet", L" erp", L"calendar", L"onedrive", L"powerautomate", L"acrobat", L"foxit", L"notion", L"stellarhub"})) return WORK;
    if (any({L"windows\\system32", L"windows\\syswow64", L"1ac14e77", L"d65231b0", L"f38bf404", L"administrativetools", L"controlpanel", L"immersivecontrolpanel", L"sechealth", L"intel", L"realtek", L"asus", L"windowsstore", L"windowsbackup", L"feedbackhub", L"gethelp", L"driverstore", L"windows.explorer"})) return SYSTEM;
    return UTILITY;
}
static ULONGLONG nowFile() { FILETIME f; GetSystemTimeAsFileTime(&f); return (ULONGLONG)f.dwHighDateTime << 32 | f.dwLowDateTime; }
static std::map<Str, std::pair<double, ULONGLONG>> habits() {        // how much each app is used and when it last was, from what Windows counts for Start
    std::map<Str, std::pair<double, ULONGLONG>> r; HKEY h; if (RegOpenKeyExW(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\CurrentVersion\\Explorer\\UserAssist\\{CEBFF5CD-ACE2-4F4F-9178-9926F41749EA}\\Count", 0, KEY_READ, &h)) return r; FILETIME f; GetSystemTimeAsFileTime(&f); ULONGLONG now = (ULONGLONG)f.dwHighDateTime << 32 | f.dwLowDateTime;
    for (DWORD i = 0;; i++) { wchar_t n[1024]; BYTE d[256]; DWORD c = 1024, s = sizeof d, t; LONG e = RegEnumValueW(h, i, n, &c, nullptr, &t, d, &s); if (e == ERROR_MORE_DATA) continue; if (e) break; if (t != REG_BINARY || s < 72) continue; for (DWORD k = 0; k < c; k++) { wchar_t& x = n[k]; if ((x >= 'a' && x <= 'z') || (x >= 'A' && x <= 'Z')) { wchar_t b = x < 'a' ? 'A' : 'a'; x = b + (x - b + 13) % 26; } } DWORD runs, focus; ULONGLONG last; memcpy(&runs, d + 4, 4); memcpy(&focus, d + 12, 4); memcpy(&last, d + 60, 8); if (!last || last > now) continue; CharLowerBuffW(n, c); r[Str(n, c)] = {(runs + focus / 1200000.) / (1 + (now - last) / 6048e9), last}; }
    RegCloseKey(h); return r;
}
static bool framed(const Pixels& q) {                // an old program with small pictures only: Windows puts a frame around them
    if (q.w < 100 || q.h < 100) return false; int ring = 0, in = 0; auto a = [&](int x, int y) { return (int)q.p[(y * (size_t)q.w + x) * 4 + 3]; }; for (int i = 20; i < (int)q.w - 20; i += 4) { ring += a(i, 0) > 8 || a(i, 1) > 8; ring += a(0, i) > 8 || a(1, i) > 8; in += a(i, 5) > 8; in += a(5, i) > 8; } int n = ((int)q.w - 40 + 3) / 4 * 2; return ring > n * .9 && in < n * .1;
}
// ---- what was used, opened or put in lately ----
struct Past { What what; int app = -1; Str path, name, dir; ULONGLONG when = 0; bool added = false; };        // an app, or a file by its path
static std::vector<Past> files, mixed; static std::map<Str, Pic> looks;        // looks: the files' icons
static std::map<Str, ULONGLONG> opened, gone;       // when each program was last in front, and what is no longer to be shown, until it is used again
static std::vector<Str> pins; static bool pinned = false, told_ = false; static Str front_; static ULONGLONG frontAt = 0, keptAt = 0;
static Str low(Str s) { CharLowerBuffW(s.data(), (DWORD)s.size()); return s; }
static std::string bytes(const Str& s) { int n = WideCharToMultiByte(CP_UTF8, 0, s.c_str(), (int)s.size(), nullptr, 0, nullptr, nullptr); std::string r(n, 0); WideCharToMultiByte(CP_UTF8, 0, s.c_str(), (int)s.size(), r.data(), n, nullptr, nullptr); return r; }
static Str words(const std::string& s) { int n = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), (int)s.size(), nullptr, 0); Str r(n, 0); MultiByteToWideChar(CP_UTF8, 0, s.c_str(), (int)s.size(), r.data(), n); return r; }
static void trim(std::map<Str, ULONGLONG>& m) { while (m.size() > 80) m.erase(std::min_element(m.begin(), m.end(), [](auto& a, auto& b) { return a.second < b.second; })); }
static void recall() {                              // from last time
    if (told_) return; told_ = true; std::ifstream f((folder + L"gan-day.txt").c_str(), std::ios::binary); for (std::string l; std::getline(f, l);) { if (l.size() < 4 || l[1] != '\t') continue; size_t t = l.find('\t', 2); if (t == std::string::npos) continue; ULONGLONG w = strtoull(l.c_str() + 2, nullptr, 10); auto k = words(l.substr(t + 1)); auto& m = l[0] == '-' ? gone : opened; m[k] = std::max(m[k], w); }
    std::ifstream g((folder + L"ghim-ung-dung.txt").c_str(), std::ios::binary); if (g) { pinned = true; for (std::string l; std::getline(g, l) && pins.size() < 15;) if (!l.empty()) pins.push_back(words(l)); }
}
static void keepPast() { keptAt = GetTickCount64(); trim(opened); trim(gone); std::ofstream f((folder + L"gan-day.txt").c_str(), std::ios::binary); for (auto& x : opened) f << "+\t" << x.second << '\t' << bytes(x.first) << '\n'; for (auto& x : gone) f << "-\t" << x.second << '\t' << bytes(x.first) << '\n'; }
static void keepPins() { std::ofstream f((folder + L"ghim-ung-dung.txt").c_str(), std::ios::binary); for (auto& x : pins) f << bytes(x) << '\n'; }
static void settle() { if (!front_.empty() && GetTickCount64() - frontAt > 3000) opened[front_] = nowFile(); }        // passing by does not count
void appUsed(const Str& key) { recall(); settle(); Str k = low(key); size_t b = k.rfind(L'\\'); front_ = b != Str::npos && k.substr(b + 1) == L"explorer.exe" ? L"microsoft.windows.explorer" : k; frontAt = GetTickCount64(); if (frontAt - keptAt > 60000) keepPast(); }
static ULONGLONG madeAt(const WIN32_FIND_DATAW& d) { return (ULONGLONG)d.ftCreationTime.dwHighDateTime << 32 | d.ftCreationTime.dwLowDateTime; }
static std::map<Str, ULONGLONG> births() {          // when apps were put in: their shortcut in Start, or the folder Windows gives them
    std::map<Str, ULONGLONG> r; ULONGLONG first = 0; auto root = [](REFKNOWNFOLDERID id) { PWSTR p = nullptr; Str s; if (SUCCEEDED(SHGetKnownFolderPath(id, KF_FLAG_DONT_VERIFY, nullptr, &p))) s = p; CoTaskMemFree(p); return s; }; WIN32_FIND_DATAW d;
    std::function<void(const Str&, int)> walk = [&](const Str& at, int deep) { WIN32_FIND_DATAW d; HANDLE h = FindFirstFileW((at + L"\\*").c_str(), &d); if (h == INVALID_HANDLE_VALUE) return; do { Str n = d.cFileName; if (n[0] == L'.') continue; if (d.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) { if (deep < 4) walk(at + L"\\" + n, deep + 1); } else if (n.size() > 4 && low(n).ends_with(L".lnk")) { auto& t = r[fold(n.substr(0, n.size() - 4))]; t = std::max(t, madeAt(d)); } } while (FindNextFileW(h, &d)); FindClose(h); };
    walk(root(FOLDERID_Programs), 0); walk(root(FOLDERID_CommonPrograms), 0); Str packs = root(FOLDERID_LocalAppData) + L"\\Packages"; if (HANDLE h = FindFirstFileW(packs.c_str(), &d); h != INVALID_HANDLE_VALUE) { first = madeAt(d); FindClose(h); }
    if (HANDLE h = FindFirstFileW((packs + L"\\*").c_str(), &d); h != INVALID_HANDLE_VALUE) { do if (madeAt(d) > first + 2 * 864000000000ull) r[low(d.cFileName) + L"!"] = madeAt(d); while (FindNextFileW(h, &d)); FindClose(h); } return r;        // not what came with Windows itself
}
static ULONGLONG since(const Entry& a, const std::map<Str, ULONGLONG>& born) { size_t b = a.id.find(L'!'); auto i = born.find(b == Str::npos ? a.key : low(a.id.substr(0, b + 1))); return i == born.end() ? 0 : i->second; }
static void place(); static Str who; static Pic face;                   // who is signed in
static void readMe() { job([] {
    wchar_t n[256]; ULONG c = 256; Str name; if (GetUserNameExW(NameDisplay, n, &c) && *n) name = n; else if (DWORD d = 256; GetUserNameW(n, &d)) name = n; auto px = std::make_shared<Pixels>(); HANDLE t; BYTE b[256]; DWORD z; PWSTR sid = nullptr;
    if (OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &t)) { if (GetTokenInformation(t, TokenUser, b, sizeof b, &z)) ConvertSidToStringSidW(((TOKEN_USER*)b)->User.Sid, &sid); CloseHandle(t); }
    if (sid) { wchar_t f[MAX_PATH]; for (auto v : {L"Image240", L"Image96", L"Image64"}) { z = sizeof f; if (RegGetValueW(HKEY_LOCAL_MACHINE, (L"SOFTWARE\\Microsoft\\Windows\\CurrentVersion\\AccountPicture\\Users\\" + Str(sid)).c_str(), v, RRF_RT_REG_SZ, nullptr, f, &z)) continue; try { *px = picture(f, 96, 96); break; } catch (...) {} } LocalFree(sid); }
    later([name, px] { who = name; if (px->w) face = g.pic(*px); if (p.wnd) place(); }); }); }
static void place();
static void readFiles() { job([] {                  // what Windows remembers of the files opened, newest first
    auto v = std::make_shared<std::vector<Past>>(); DWORD on = 1, z = sizeof on; RegGetValueW(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\CurrentVersion\\Explorer\\Advanced", L"Start_TrackDocs", RRF_RT_REG_DWORD, nullptr, &on, &z); PWSTR q = nullptr; Str at; if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_Recent, 0, nullptr, &q))) at = q; CoTaskMemFree(q);
    std::vector<std::pair<ULONGLONG, Str>> l; WIN32_FIND_DATAW d; if (on && !at.empty()) if (HANDLE h = FindFirstFileW((at + L"\\*.lnk").c_str(), &d); h != INVALID_HANDLE_VALUE) { do l.push_back({(ULONGLONG)d.ftLastWriteTime.dwHighDateTime << 32 | d.ftLastWriteTime.dwLowDateTime, d.cFileName}); while (FindNextFileW(h, &d)); FindClose(h); }
    std::sort(l.rbegin(), l.rend()); if (l.size() > 90) l.resize(90); std::map<Str, bool> had;
    for (auto& x : l) {
        if (v->size() >= 40) break; Ptr<IShellLinkW> k; Ptr<IPersistFile> f; wchar_t t[1024]{}; if (FAILED(CoCreateInstance(CLSID_ShellLink, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(k.put()))) || !(f = k.try_as<IPersistFile>()) || FAILED(f->Load((at + L"\\" + x.second).c_str(), STGM_READ))) continue; WIN32_FIND_DATAW w{}; if (k->GetPath(t, 1024, &w, 0) != S_OK || !*t || w.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) continue;
        Str path = t; bool here = path.size() > 3 && path[1] == L':' && GetDriveTypeW(path.substr(0, 3).c_str()) == DRIVE_FIXED; if (here) if (DWORD a = GetFileAttributesW(t); a == INVALID_FILE_ATTRIBUTES || a & FILE_ATTRIBUTE_DIRECTORY) continue; if (!had.insert({low(path), true}).second) continue;        // one on another PC is not looked for: that may take long
        size_t b = path.rfind(L'\\'); Past n{PAST}; n.path = path; n.name = path.substr(b + 1); n.dir = b == Str::npos ? L"" : path.substr(0, b); n.when = x.first; v->push_back(n);
    }
    later([v] { files = *v; std::map<Str, Pic> had; std::vector<Str> need; for (auto& f : files) if (auto i = looks.find(f.path); i != looks.end() && i->second) had[f.path] = i->second; else need.push_back(f.path); looks = had; if (p.wnd) place();
        job([need] { for (auto& f : need) { auto px = std::make_shared<Pixels>(); try { bool far_ = f.size() < 2 || f[1] != L':'; if (!far_) *px = fileIcon(f, 64); } catch (...) {} if (px->w) later([f, px] { looks[f] = g.pic(*px); p.dirty = true; }); } }); }); }); }
static Str keyOf(const Past& x) { return x.app >= 0 ? low(all[x.app].id) : low(x.path); }
static void blend() {                               // apps and files together, newest first
    mixed.clear(); if (!loaded) return; ULONGLONG now = nowFile(); const ULONGLONG DAY = 864000000000ull; settle(); std::map<Str, int> at; for (size_t i = 0; i < all.size(); i++) { auto& a = all[i]; if (a.minor) continue; at[low(a.id)] = (int)i; if (!a.target.empty()) { auto [t, fresh] = at.insert({low(a.target), (int)i}); if (!fresh && all[t->second].weight < a.weight) t->second = (int)i; } }
    std::map<int, ULONGLONG> last; for (size_t i = 0; i < all.size(); i++) if (!all[i].minor && all[i].used) last[(int)i] = all[i].used; for (auto& o : opened) if (auto i = at.find(o.first); i != at.end()) last[i->second] = std::max(last[i->second], o.second);
    auto put = [&](Past x) { if (x.when + 45 * DAY < now) return; if (auto i = gone.find(keyOf(x)); i != gone.end() && i->second >= x.when) return; mixed.push_back(std::move(x)); };
    for (auto& l : last) put({PAST, l.first, {}, all[l.first].name, {}, l.second}); for (size_t i = 0; i < all.size(); i++) if (auto& a = all[i]; !a.minor && a.added && a.added + 14 * DAY > now && !last.count((int)i)) put({PAST, (int)i, {}, a.name, {}, a.added, true}); for (auto& f : files) put(f);
    std::stable_sort(mixed.begin(), mixed.end(), [](auto& a, auto& b) { return a.when > b.when; }); if (mixed.size() > 60) mixed.resize(60);
}
static std::vector<int> few() {                     // for the first page: some of everything, so that the apps of today do not push the files out
    std::vector<int> v; int n[3]{}; const int most[]{3, 1, 3}; auto kind = [](const Past& x) { return x.app < 0 ? 2 : x.added ? 1 : 0; }; for (size_t i = 0; i < mixed.size() && v.size() < 6; i++) if (int k = kind(mixed[i]); n[k] < most[k]) { n[k]++; v.push_back((int)i); }
    for (size_t i = 0; i < mixed.size() && v.size() < 6; i++) if (std::find(v.begin(), v.end(), (int)i) == v.end()) v.push_back((int)i); std::sort(v.begin(), v.end()); return v;
}
static long long dayOf(ULONGLONG t, SYSTEMTIME* s = nullptr) { FILETIME f{(DWORD)t, (DWORD)(t >> 32)}, l; SYSTEMTIME a, b; FileTimeToSystemTime(&f, &a); SystemTimeToTzSpecificLocalTime(nullptr, &a, &b); if (s) *s = b; SystemTimeToFileTime(&b, &l); return (long long)(((ULONGLONG)l.dwHighDateTime << 32 | l.dwLowDateTime) / 864000000000ull); }
static Str when(ULONGLONG t, bool whole = false) {
    static const wchar_t* DAYS[]{L"Chủ nhật", L"Thứ hai", L"Thứ ba", L"Thứ tư", L"Thứ năm", L"Thứ sáu", L"Thứ bảy"}; ULONGLONG now = nowFile(); long long m = now > t ? (long long)((now - t) / 600000000ull) : 0, d = 0; SYSTEMTIME s; d = dayOf(now) - dayOf(t, &s); wchar_t b[80];
    if (whole) { swprintf(b, 80, L"%ls, %d/%d/%d lúc %02d:%02d", DAYS[s.wDayOfWeek], s.wDay, s.wMonth, s.wYear, s.wHour, s.wMinute); return b; } if (m < 1) return L"Vừa xong"; if (m < 60) return std::to_wstring(m) + L" phút trước"; if (d <= 0) return std::to_wstring(m / 60) + L" giờ trước";
    if (d == 1) swprintf(b, 80, L"Hôm qua lúc %02d:%02d", s.wHour, s.wMinute); else if (d < 7) swprintf(b, 80, L"%ls lúc %02d:%02d", DAYS[s.wDayOfWeek], s.wHour, s.wMinute); else swprintf(b, 80, L"%d tháng %d", s.wDay, s.wMonth); return b;
}
static std::vector<int> tops() {                    // the pinned ones; before anything is pinned, those used most
    std::vector<int> v; if (pinned) { for (auto& k : pins) for (size_t i = 0; i < all.size(); i++) if (all[i].id == k) { v.push_back((int)i); break; } return v; }
    for (size_t i = 0; i < all.size(); i++) if (!all[i].minor && all[i].weight > 0) v.push_back((int)i); std::stable_sort(v.begin(), v.end(), [](int a, int b) { return all[a].weight > all[b].weight; }); if (v.size() > 5) v.resize(5); return v;
}
static void pin(Str id, int how) {                  // 1 pins, 0 takes it off, 2 puts it first
    if (!pinned) { pins.clear(); for (int i : tops()) pins.push_back(all[i].id); pinned = true; } std::erase(pins, id); if (how == 1) { if (pins.size() > 14) pins.pop_back(); pins.push_back(id); } if (how == 2) pins.insert(pins.begin(), id); keepPins(); place();
}
static std::vector<int> ofKind(int k) { std::vector<int> v; for (size_t i = 0; i < all.size(); i++) if (!all[i].minor && all[i].kind == k) v.push_back((int)i); std::stable_sort(v.begin(), v.end(), [](int a, int b) { return all[a].weight > all[b].weight; }); return v; }
static R tileIcon(R r, int i) { float b = r.w - 24; return {r.x + 12 + 12 + (i % 2) * (b - 24 - 46), r.y + 12 + (i / 2) * 54.f, 46, 46}; }        // the four in the box of a kind
static void readApps() {
    if (asked) return; asked = true; recall(); readFiles(); readMe(); read_ = clockNow(); int turn = ++round_; job([turn] {
        auto v = std::make_shared<std::vector<Entry>>(); Ptr<IShellItem> f; Ptr<IEnumShellItems> e; if (FAILED(SHGetKnownFolderItem(FOLDERID_AppsFolder, KF_FLAG_DEFAULT, nullptr, IID_PPV_ARGS(f.put()))) || FAILED(f->BindToHandler(nullptr, BHID_EnumItems, IID_PPV_ARGS(e.put())))) { later([] { asked = false; }); return; } auto used = habits(); auto born = births();
        for (;;) {
            Ptr<IShellItem> s; if (e->Next(1, s.put(), nullptr) != S_OK) break; PWSTR a = nullptr, b = nullptr, t = nullptr; if (FAILED(s->GetDisplayName(SIGDN_NORMALDISPLAY, &a)) || FAILED(s->GetDisplayName(SIGDN_PARENTRELATIVEPARSING, &b))) { CoTaskMemFree(a); continue; } if (auto s2 = s.try_as<IShellItem2>()) s2->GetString(PKEY_Link_TargetParsingPath, &t);
            Entry x; x.name = a; x.id = b; x.target = t ? t : L""; CoTaskMemFree(a); CoTaskMemFree(b); CoTaskMemFree(t); x.key = fold(x.name); Str low = x.name + L"|" + x.id + L"|" + x.target + L"|"; CharLowerBuffW(low.data(), (DWORD)low.size()); Str file = x.target.empty() ? x.id : x.target; CharLowerBuffW(file.data(), (DWORD)file.size());
            if (x.key.rfind(L"uninstall", 0) == 0 || file.rfind(L"http", 0) == 0 || x.id.rfind(L"http", 0) == 0) continue; for (auto w : {L".html", L".htm", L".txt", L".chm", L".pdf", L".url", L"\\rundll32.exe", L"\\msiexec.exe", L"\\cleanmgr.exe", L"\\mdsched.exe"}) x.minor |= file.ends_with(w);
            for (auto w : {L"(x86)", L"(32bit)", L"(32-bit)", L"mpc-hc internal", L"setlang", L"msoev", L"spreadsheetcompare", L"odbcad", L"iscsicpl", L"comexp", L"troubleshooter"}) x.minor |= low.find(w) != Str::npos && low.find(w) < low.rfind(L'|') && (w[0] != L'(' || x.key.find(w) != Str::npos);
            x.kind = kindOf(low); Str id = x.id; CharLowerBuffW(id.data(), (DWORD)id.size()); if (auto i = used.find(id); i != used.end()) x.weight = i->second.first, x.used = i->second.second; x.added = since(x, born); v->push_back(std::move(x));
        }
        std::sort(v->begin(), v->end(), [](auto& a, auto& b) { return CompareStringEx(L"vi-VN", LINGUISTIC_IGNORECASE, a.name.c_str(), -1, b.name.c_str(), -1, nullptr, nullptr, 0) == CSTR_LESS_THAN; });
        later([turn, v] {
            if (turn != round_) return; std::map<Str, Pic> had; for (auto& a : all) had[a.id] = a.pic; all = *v; std::vector<Str> need; for (auto& a : all) if (auto i = had.find(a.id); i != had.end() && i->second) a.pic = i->second; else need.push_back(a.id); { std::map<Str, double> first; for (auto& a : all) first[a.id] = a.weight + (a.used ? 1 : 0) + (std::find(pins.begin(), pins.end(), a.id) != pins.end() ? 1e6 : 0) - (a.minor ? 9 : 0); std::stable_sort(need.begin(), need.end(), [&](auto& a, auto& b) { return first[a] > first[b]; }); } loaded = true; asked = false; if (p.wnd) { p.dirty = true; place(); }
            job([need, turn] { for (auto& id : need) { if (turn != round_) return; auto px = std::make_shared<Pixels>(); try { *px = appIcon(id, 128); if (framed(*px)) { auto small = appIcon(id, 48); if (small.w) *px = small; } } catch (...) {} if (px->w) later([id, px] { for (auto& a : all) if (a.id == id) { a.pic = g.pic(*px); p.dirty = true; } }); } });
        });
    });
}
enum { LOCK, SLEEP, OFF, AGAIN }; static const struct { wchar_t sign; const wchar_t* name; } POWER[]{{L'\xE72E', L"Khóa"}, {L'\xE708', L"Ngủ"}, {L'\xE7E8', L"Tắt máy"}, {L'\xE777', L"Khởi động lại"}};
static std::vector<int> found() {                   // what is to be seen, in order
    std::vector<int> v; if (p.find.empty()) { for (size_t i = 0; i < all.size(); i++) if (!all[i].minor && (p.kind < 0 || all[i].kind == p.kind)) v.push_back((int)i); return v; }
    Str f = fold(p.find); while (!f.empty() && f.back() == L' ') f.pop_back(); std::vector<std::pair<double, int>> r; for (size_t i = 0; i < all.size(); i++) { auto& a = all[i]; if (p.kind >= 0 && a.kind != p.kind) continue; size_t at = a.key.find(f); if (at == Str::npos) continue; double s = at == 0 ? 0 : a.key[at - 1] == L' ' ? 1 : 2; r.push_back({s + (a.minor ? 3 : 0) - std::min(.9, a.weight / 100), (int)i}); }
    std::stable_sort(r.begin(), r.end(), [](auto& a, auto& b) { return a.first < b.first; }); for (auto& x : r) v.push_back(x.second); return v;
}
static void place() {
    p.cells.clear(); p.heads.clear(); p.hover = p.told = -1; float y = 4, col = (W - 2 * PAD) / 5; blend(); bool home = p.find.empty() && p.kind < 0;
    auto head = [&](const Str& t, const wchar_t* link = nullptr, What w = SHOWALL) { y += p.heads.empty() ? 0 : 8; p.heads.push_back({t, y}); if (link) { float n = wide(link, 13, 600) + 22; p.cells.push_back({{W - PAD - 6 - n, y + 2, n, 26}, -1, w}); } y += 32; };
    auto grid = [&](const std::vector<int>& v) { for (size_t i = 0; i < v.size(); i++) { p.cells.push_back({{PAD + (i % 5) * col, y, col, ROWH - 6}, v[i]}); if (i % 5 == 4 || i + 1 == v.size()) y += ROWH; } }; auto rows = [&](const std::vector<int>& v) { for (int i : v) { p.cells.push_back({{PAD, y, W - 2 * PAD, LINE}, i, LIST}); y += LINE; } };
    auto past = [&](int i) { p.cells.push_back({{PAD, y, W - 2 * PAD, 46}, mixed[i].app, PASTROW, i}); y += 46; };
    if (home && p.past) {
        p.cells.push_back({{PAD, y, wide(L"Quay lại", 13, 600) + 40, 28}, -1, BACK}); y += 34; const wchar_t* had = nullptr; long long today = dayOf(nowFile()); for (size_t i = 0; i < mixed.size(); i++) { long long d = today - dayOf(mixed[i].when); auto n = d <= 0 ? L"Hôm nay" : d == 1 ? L"Hôm qua" : d < 7 ? L"Tuần này" : L"Trước đó"; if (n != had) head(had = n); past((int)i); }
    } else if (home) {
        if (auto v = tops(); !v.empty()) { head(L"Đã ghim"); grid(v); }
        if (auto v = few(); !v.empty()) { head(L"Gần đây", mixed.size() > v.size() ? L"Xem tất cả  ›" : nullptr); float w = (W - 2 * PAD) / 2; for (size_t i = 0; i < v.size(); i++) { p.cells.push_back({{PAD + (i % 2) * w, y, w, 52}, mixed[v[i]].app, PAST, v[i]}); if (i % 2 || i + 1 == v.size()) y += 52; } }
        if (loaded) head(L"Tất cả", view == 1 ? L"Xem: Danh sách  ⌄" : view == 2 ? L"Xem: Danh mục  ⌄" : L"Xem: Lưới  ⌄", SHOWAS);
        if (view == 2) { float w = (W - 2 * PAD) / 4; int n = 0; for (int k = 0; k < COUNT; k++) if (!ofKind(k).empty()) { p.cells.push_back({{PAD + (n % 4) * w, y, w, 160}, -1, TILE, k}); if (++n % 4 == 0) y += 164; } if (n % 4) y += 164; } else if (view == 1) rows(found()); else grid(found());
    } else {
        auto v = found(); if (view == 1) rows(v); else grid(v);
        if (!p.find.empty() && p.kind < 0) { Str f = fold(p.find); while (!f.empty() && f.back() == L' ') f.pop_back(); int n = 0; for (size_t i = 0; i < mixed.size() && n < 8; i++) if (mixed[i].app < 0 && fold(mixed[i].name).find(f) != Str::npos) { if (!n++) head(L"Tệp gần đây"); past((int)i); } }
    }
    p.tall = y + 10; p.pick = p.find.empty() ? -1 : p.cells.empty() ? -1 : 0; p.aim = std::clamp(p.aim, 0.f, std::max(0.f, p.tall - VIEW)); p.dirty = true;
    p.chips.clear(); float x = PAD; for (auto n : KINDS) { float w = wide(n, 13.5f, 600) + 22; p.chips.push_back({x, 64, w, 26}); x += w + 9; } p.slideMax = std::max(0.f, x - 9 + PAD - W);
    x = W - 14; for (int i = 4; i--;) { float w = wide(POWER[i].name, 13, 600) + 42; x -= w; p.power[i] = {x, H - FOOT + 8, w, FOOT - 16}; x -= 4; } p.me = {14, H - FOOT + 6, std::min(x - 26, wide(who, 13.5f, 600) + 52), FOOT - 12};
}

// ---- opening and leaving ----
static void leave(bool back = true) { if (!p.wnd || p.closing) return; p.closing = leftAt = clockNow(); p.dirty = true; if (back && GetForegroundWindow() == p.wnd && p.front && IsWindow(p.front) && !IsIconic(p.front)) SetForegroundWindow(p.front); }
static void close() { p.on.reset(); HWND h = p.wnd; p = {}; if (h) DestroyWindow(h); }
void panelLost() { close(); all.clear(); face = nullptr; looks.clear(); loaded = asked = false; round_++; }
static void keepView() { std::ofstream f((folder + L"ung-dung.txt").c_str()); f << view; }
static void openApp(int i) { if (i < 0 || i >= (int)all.size()) return; Str id = all[i].id; leave(false); launch(L"shell:AppsFolder\\" + id); }
static void openFile(const Str& f) { leave(false); launch(f); }
static LRESULT CALLBACK proc(HWND h, UINT m, WPARAM w, LPARAM l);
void panelToggle(bool instead) {                    // instead: Windows' own Start has come up, unseen, and has the keys
    On on(p.wnd && !p.closing ? p.scr : mouseScreen()); HWND under = instead ? beforeStart() : nullptr;
    if (instead) { double t = clockNow(); if (p.wnd && !p.closing) { if (t - p.since < .5) { takeKeys(p.wnd); return; } leave(false); } if (t - leftAt < .7) { shutAt = -9; if (under && IsWindow(under)) takeKeys(under); return; } shutAt = -9; }        // the key was to close ours
    if (p.wnd && !p.closing) { leave(); return; } if (clockNow() - shutAt < .45) { shutAt = -9; return; }        // the press on the dock's button has closed it
    static bool known = false; if (!known) { WNDCLASSW k{}; k.lpfnWndProc = proc; k.hInstance = GetModuleHandleW(nullptr); k.lpszClassName = L"MacUIApps"; RegisterClassW(&k); known = true; } if (view < 0) { view = 2; std::ifstream f((folder + L"ung-dung.txt").c_str()); int v; if (f >> v && v >= 0 && v < 3) view = v; }
    HWND front = instead ? under : GetForegroundWindow(); if (p.wnd) { front = p.front; close(); } p.front = front; p.scr = scr; p.back = freeze(); p.x = (SW - W) / 2; p.y = 158; int w = (int)((W + 2 * SIDE) * u), h = (int)((H + 2 * SIDE) * u);
    p.wnd = CreateWindowExW(WS_EX_NOREDIRECTIONBITMAP | WS_EX_TOOLWINDOW | WS_EX_TOPMOST, L"MacUIApps", L"", WS_POPUP, scr.left + (int)std::lround((p.x - SIDE) * u), scr.top + (int)std::lround((p.y - SIDE) * u), w, h, nullptr, nullptr, GetModuleHandleW(nullptr), nullptr); if (!p.wnd) { p = {}; return; }
    p.on = std::make_unique<Surface>(p.wnd, w, h); place(); readApps(); for (int k : {VK_LBUTTON, VK_RBUTTON, VK_MBUTTON}) GetAsyncKeyState(k); p.since = p.typed = clockNow(); panelFrame(); g.comp->Commit(); ShowWindow(p.wnd, SW_SHOW); takeKeys(p.wnd);
}

// ---- lock, sleep, shut down ----
static void allow() { HANDLE t; TOKEN_PRIVILEGES v{1, {{{}, SE_PRIVILEGE_ENABLED}}}; if (!OpenProcessToken(GetCurrentProcess(), TOKEN_ADJUST_PRIVILEGES | TOKEN_QUERY, &t)) return; if (LookupPrivilegeValueW(nullptr, L"SeShutdownPrivilege", &v.Privileges[0].Luid)) AdjustTokenPrivileges(t, FALSE, &v, 0, nullptr, nullptr); CloseHandle(t); }
static void end(UINT how) { leave(false); job([how] {        // programs with something unsaved may still stop it, as from Start
#ifdef THU
    std::ofstream("C:/Users/Public/nguon.txt", std::ios::app) << "end " << how << "\n"; return;
#endif
    allow(); const DWORD why = SHTDN_REASON_MAJOR_OTHER | SHTDN_REASON_FLAG_PLANNED; if (!ExitWindowsEx(how, why) && how & EWX_HYBRID_SHUTDOWN) ExitWindowsEx(how & ~EWX_HYBRID_SHUTDOWN, why); }); }
static void doze() { leave(false); job([] {
    Sleep(900);                                      // the hand is off the mouse by then, which would wake it
    SYSTEM_POWER_CAPABILITIES c{}; GetPwrCapabilities(&c); bool old = c.SystemS1 || c.SystemS2 || c.SystemS3;
#ifdef THU
    std::ofstream("C:/Users/Public/nguon.txt", std::ios::app) << "ngu kieu " << (old ? "cu" : "moi") << "\n"; return;
#endif
    allow(); if (old && SetSuspendState(FALSE, FALSE, FALSE)) return;
    // Modern standby knows no such call: the PC sleeps when its screen goes off
    if (HWND w = CreateWindowExW(0, L"STATIC", L"", WS_POPUP, 0, 0, 0, 0, nullptr, nullptr, nullptr, nullptr)) { DefWindowProcW(w, WM_SYSCOMMAND, SC_MONITORPOWER, 2); DestroyWindow(w); } }); }
static void lock() { leave(false);
#ifdef THU
    std::ofstream("C:/Users/Public/nguon.txt", std::ios::app) << "khoa\n"; return;
#endif
    LockWorkStation(); }

// ---- pointer and keys ----
static R menuRow(size_t i) { return {p.menuAt.x + 6, p.menuAt.y + 6 + i * 32.f, p.menuAt.w - 12, 32}; }
static void ask(std::vector<Act> v, float x, float y) { float w = 0; for (auto& a : v) w = std::max(w, wide(a.name, 14, 500)); w += 58; float h = v.size() * 32.f + 12; p.menu = std::move(v); p.menuAt = {std::clamp(x, 8.f, W - 8 - w), std::clamp(y, 8.f, H - 8 - h), w, h}; p.over = -1; p.dirty = true; }
static const R MORE{W - 50, 16, 30, 30};
static int cellAt(float x, float y) { if (y < TOP || y > TOP + VIEW || x < 0 || x > W) return -1; for (size_t i = 0; i < p.cells.size(); i++) { R r = p.cells[i].r; r.y += TOP - p.scroll; if (r.has(x, y)) return (int)i; } return -1; }
static int footAt(float x, float y) { for (int i = 0; i < 4; i++) if (p.power[i].has(x, y)) return i; return p.me.has(x, y) ? 4 : -1; }
static void views(float x, float y) { auto set = [](int v) { return [v] { view = v; keepView(); place(); }; }; ask({{L"Lưới", set(0), view < 1}, {L"Danh sách", set(1), view == 1}, {L"Danh mục", set(2), view == 2}}, x, y); }
static void openCell(int i, float x = -1, float y = -1) {
    if (i < 0 || i >= (int)p.cells.size()) return; Cell c = p.cells[i]; auto top = [] { p.scroll = p.aim = 0; place(); }; switch (c.what) {
    case ICON: case LIST: openApp(c.app); break;
    case PAST: case PASTROW: if (c.app >= 0) openApp(c.app); else openFile(mixed[c.n].path); break;
    case SHOWALL: p.past = true; top(); break; case BACK: p.past = false; top(); break;
    case SHOWAS: views(c.r.x + c.r.w - 130, c.r.y + TOP - p.scroll + 30); break;
    case TILE: { auto v = ofKind(c.n); R r = c.r; r.y += TOP - p.scroll; for (int k = 0; k < 4 && k < (int)v.size(); k++) if ((k < 3 || v.size() == 4) && tileIcon(r, k).has(x, y)) { openApp(v[k]); return; } p.kind = c.n; p.slideTo = std::clamp(p.chips[c.n].x + p.chips[c.n].w / 2 - W / 2, 0.f, p.slideMax); top(); break; }
    }
}
static void press(int i) {
    R r = i == 4 ? p.me : p.power[i]; if (i == LOCK) lock(); if (i == SLEEP) doze(); auto over = [&](std::vector<Act> v) { float h = v.size() * 32.f + 12; ask(std::move(v), r.x, H - FOOT - h - 2); };
    if (i == OFF) over({{L"Tắt máy ngay", [] { end(EWX_SHUTDOWN | EWX_POWEROFF | EWX_HYBRID_SHUTDOWN); }}, {L"Hủy", [] {}}}); if (i == AGAIN) over({{L"Khởi động lại ngay", [] { end(EWX_REBOOT); }}, {L"Hủy", [] {}}});
    if (i == 4) over({{L"Cài đặt tài khoản", [] { leave(false); launch(L"ms-settings:yourinfo"); }}, {L"Đăng xuất", [] { end(EWX_LOGOFF); }}});
}
static int chipAt(float x, float y) { if (x < 0 || x > W) return -1; for (size_t i = 0; i < p.chips.size(); i++) { R r = p.chips[i]; r.x -= p.slide; if (r.has(x, y)) return (int)i; } return -1; }
static void see(int i) { if (i < 0 || i >= (int)p.cells.size()) return; R r = p.cells[i].r; float v = VIEW; if (r.y < p.aim + 6) p.aim = std::max(0.f, r.y - 8); if (r.y + r.h > p.aim + v - 8) p.aim = r.y + r.h - v + 12; }
static void go(int dx, int dy) {
    if (p.cells.empty()) return; if (p.pick < 0) { p.pick = 0; see(0); p.dirty = true; return; } R a = p.cells[p.pick].r; int best = -1; float near1 = 1e9f;
    if (dx) best = std::clamp(p.pick + dx, 0, (int)p.cells.size() - 1); else for (size_t i = 0; i < p.cells.size(); i++) { R b = p.cells[i].r; float d = (b.y - a.y) * dy; if (d < 10) continue; float s = d * 4 + std::abs(b.x - a.x); if (s < near1) { near1 = s; best = (int)i; } } if (best >= 0) { p.pick = best; see(best); p.dirty = true; }
}
static LRESULT CALLBACK proc(HWND h, UINT m, WPARAM w, LPARAM l) {
    if (h != p.wnd) return DefWindowProcW(h, m, w, l); On on(p.scr); float x = GET_X_LPARAM(l) / u - SIDE, y = GET_Y_LPARAM(l) / u - SIDE; switch (m) {
    case WM_SETCURSOR: SetCursor(LoadCursorW(nullptr, (LPCWSTR)(p.menu.empty() && p.at.y >= 0 && p.at.y / u - SIDE < 56 && !p.more ? IDC_IBEAM : IDC_ARROW))); return TRUE;
    case WM_ERASEBKGND: return 1;
    case WM_MOUSEMOVE: {
        POINT q{GET_X_LPARAM(l), GET_Y_LPARAM(l)}; if (q.x == p.at.x && q.y == p.at.y) return 0; p.at = q; if (!p.menu.empty()) { int o = -1; for (size_t i = 0; i < p.menu.size(); i++) if (menuRow(i).has(x, y)) o = (int)i; if (o != p.over) { p.over = o; p.dirty = true; } return 0; }
        int c = cellAt(x, y), k = chipAt(x, y), f = footAt(x, y); bool o = MORE.has(x, y); if (f != p.foot) { p.foot = f; p.dirty = true; } if (c != p.hover) p.still = clockNow(), p.told = -1; if (c != p.hover || k != p.chip || o != p.more) { p.hover = c; p.chip = k; p.more = o; p.dirty = true; } return 0; }
    case WM_LBUTTONUP: {
        if (p.closing) return 0; if (!p.menu.empty()) { std::function<void()> f; for (size_t i = 0; i < p.menu.size(); i++) if (menuRow(i).has(x, y)) f = p.menu[i].run; p.menu.clear(); p.dirty = true; if (f) f(); return 0; }
        if (MORE.has(x, y)) { auto set = [](int v) { return [v] { view = v; p.scroll = p.aim = 0; keepView(); place(); }; }; ask({{L"Xem dạng lưới", set(0), view < 1}, {L"Xem dạng danh sách", set(1), view == 1}, {L"Xem theo danh mục", set(2), view == 2}, {L"Gỡ ứng dụng…", [] { leave(false); launch(L"ms-settings:appsfeatures"); }}, {L"Cài đặt Windows", [] { leave(false); launch(L"ms-settings:"); }}}, W - 12, 50); return 0; }
        if (int i = footAt(x, y); i >= 0) { press(i); return 0; }
        if (int k = chipAt(x, y); k >= 0) { p.past = false; p.kind = p.kind == k ? -1 : k; p.scroll = p.aim = 0; R r = p.chips[k]; p.slideTo = std::clamp(r.x + r.w / 2 - W / 2, 0.f, p.slideMax); place(); return 0; } if (int c = cellAt(x, y); c >= 0) openCell(c, x, y); return 0; }
    case WM_RBUTTONUP: if (!p.closing) { p.menu.clear(); p.dirty = true; if (int c = cellAt(x, y); c >= 0) {
        Cell q = p.cells[c]; int i = q.app; bool past = q.what == PAST || q.what == PASTROW; Str key = past ? keyOf(mixed[q.n]) : L""; auto drop = [key] { gone[key] = nowFile(); keepPast(); place(); };
        if (i < 0 && !past) return 0; if (i < 0) { Str f = mixed[q.n].path; ask({{L"Mở", [f] { openFile(f); }}, {L"Hiện trong thư mục", [f] { leave(false); launch(L"explorer.exe", L"/select,\"" + f + L"\""); }}, {L"Xóa khỏi danh sách", drop}}, x, y); return 0; }
        Str t = all[i].target, id = all[i].id; bool file = t.size() > 4 && t[1] == L':', up = false; auto now = tops(); up = std::find(now.begin(), now.end(), i) != now.end(); std::vector<Act> v{{L"Mở", [i] { openApp(i); }}}; if (up) { if (now[0] != i) v.push_back({L"Đưa lên đầu", [id] { pin(id, 2); }}); v.push_back({L"Bỏ ghim", [id] { pin(id, 0); }}); } else v.push_back({L"Ghim lên đầu bảng", [id] { pin(id, 1); }}); if (file) { v.push_back({L"Mở bằng quyền quản trị", [t] { leave(false); job([t] { ShellExecuteW(nullptr, L"runas", t.c_str(), nullptr, nullptr, SW_SHOWNORMAL); }); }}); v.push_back({L"Hiện trong thư mục", [t] { leave(false); launch(L"explorer.exe", L"/select,\"" + t + L"\""); }}); }
        if (past) v.push_back({L"Xóa khỏi danh sách", drop}); v.push_back({L"Gỡ ứng dụng…", [] { leave(false); launch(L"ms-settings:appsfeatures"); }}); ask(std::move(v), x, y); } } return 0;
    case WM_MOUSEWHEEL: case WM_MOUSEHWHEEL: { POINT q{GET_X_LPARAM(l), GET_Y_LPARAM(l)}; ScreenToClient(h, &q); float d = GET_WHEEL_DELTA_WPARAM(w) * (m == WM_MOUSEWHEEL ? -.95f : .95f); p.menu.clear(); p.told = -1; p.still = clockNow(); if (m == WM_MOUSEHWHEEL || (q.y / u - SIDE > 58 && q.y / u - SIDE < 94)) p.slideTo = std::clamp(p.slideTo + d, 0.f, p.slideMax); else { p.aim = std::clamp(p.aim + d, 0.f, std::max(0.f, p.tall - VIEW)); p.moved = clockNow(); } p.dirty = true; return 0; }
    case WM_KEYDOWN: if (p.closing) return 0; switch (w) {
        case VK_ESCAPE: if (!p.menu.empty()) p.menu.clear(); else if (!p.find.empty() || p.kind >= 0 || p.past) { p.find.clear(); p.kind = -1; p.past = false; p.scroll = p.aim = 0; place(); } else leave(); p.dirty = true; break;
        case VK_LEFT: go(-1, 0); break; case VK_RIGHT: go(1, 0); break; case VK_UP: go(0, -1); break; case VK_DOWN: go(0, 1); break; case VK_RETURN: if (p.pick >= 0 && p.pick < (int)p.cells.size()) openCell(p.pick); break; } return 0;
    case WM_CHAR: if (p.closing) return 0; if (w == 8) { if (p.find.empty()) return 0; p.find.pop_back(); } else if (w == 127) p.find.clear(); else if (w >= 32 && p.find.size() < 60) p.find += (wchar_t)w; else return 0; p.menu.clear(); p.scroll = p.aim = 0; p.typed = clockNow(); place(); return 0;
    case WM_ACTIVATE: if (LOWORD(w) == WA_INACTIVE && !p.closing) { if (clockNow() - p.since < .35) PostMessageW(h, WM_APP, 0, 0); else leave(false); } return 0;
    case WM_APP: if (!p.closing) takeKeys(h); return 0;
    case WM_CLOSE: leave(); return 0;
    }
    return DefWindowProcW(h, m, w, l);
}

// ---- drawing ----
static void drawIcon(const Entry& a, R r) { if (a.pic) g.dc->DrawBitmap(a.pic.get(), r.d(), 1.f, D2D1_INTERPOLATION_MODE_HIGH_QUALITY_CUBIC); else { g.rect(r, r.w * .23f, pen(.10f)); g.text(a.name.substr(0, 1), r, r.w * .45f, 600, pen(.5f), "c"); } }
static void drawPast(const Past& x, R r) { if (x.app >= 0) { drawIcon(all[x.app], r); return; } auto i = looks.find(x.path); if (i != looks.end() && i->second) g.dc->DrawBitmap(i->second.get(), r.d(), 1.f, D2D1_INTERPOLATION_MODE_HIGH_QUALITY_CUBIC); else g.icon(L'\xE8A5', r.x + r.w / 2, r.y + r.h / 2, r.w * .72f, pen(.6f)); }
static void drawCell(const Cell& c, bool on, bool hot) {
    R r = c.r; float lit = on ? .17f : .09f; switch (c.what) {
    case LIST: { auto& a = all[c.app]; if (on || hot) g.rect({r.x, r.y + 1, r.w, r.h - 2}, 10, pen(lit)); drawIcon(a, {r.x + 10, r.y + 5, 30, 30}); g.text(a.name, {r.x + 52, r.y, r.w - 180, r.h}, 14.5f, 500, pen(.95f)); g.text(KINDS[a.kind], {r.x + r.w - 130, r.y, 118, r.h}, 12.5f, 400, pen(.5f), "r"); break; }
    case ICON: { auto& a = all[c.app]; if (on || hot) g.rect({r.x + 5, r.y, r.w - 10, r.h}, 16, pen(lit)); drawIcon(a, {r.x + r.w / 2 - 31, r.y + 9, 62, 62}); g.text(a.name, {r.x + 8, r.y + 76, r.w - 16, 22}, 13, 500, pen(.95f), "c"); break; }
    case PAST: { auto& x = mixed[c.n]; if (on || hot) g.rect({r.x + 3, r.y + 1, r.w - 6, r.h - 2}, 12, pen(lit)); drawPast(x, {r.x + 13, r.y + 9, 34, 34}); g.text(x.name, {r.x + 58, r.y + 7, r.w - 70, 20}, 13.5f, 600, pen(.95f)); g.text(x.added ? L"Mới cài · " + when(x.when) : when(x.when), {r.x + 58, r.y + 26, r.w - 70, 18}, 12, 400, pen(.55f)); break; }
    case PASTROW: { auto& x = mixed[c.n]; if (on || hot) g.rect({r.x, r.y + 1, r.w, r.h - 2}, 11, pen(lit)); drawPast(x, {r.x + 11, r.y + 8, 30, 30}); g.text(x.name, {r.x + 54, r.y + 4, r.w - 230, 20}, 13.5f, 600, pen(.95f)); g.text(x.app >= 0 ? (x.added ? L"Mới cài đặt" : L"Ứng dụng") : x.dir, {r.x + 54, r.y + 22, r.w - 230, 18}, 12, 400, pen(.5f)); g.text(when(x.when), {r.x + r.w - 170, r.y, 158, r.h}, 12.5f, 400, pen(.55f), "r"); break; }
    case SHOWALL: g.rect(r, 9, pen(on || hot ? .17f : .09f)); g.text(L"Xem tất cả  ›", r, 13, 600, pen(.82f), "c"); break;
    case SHOWAS: g.rect(r, 9, pen(on || hot ? .17f : .09f)); g.text(view == 1 ? L"Xem: Danh sách  ⌄" : view == 2 ? L"Xem: Danh mục  ⌄" : L"Xem: Lưới  ⌄", r, 13, 600, pen(.82f), "c"); break;
    case BACK: g.rect(r, 9, pen(on || hot ? .17f : .09f)); g.text(L"‹  Quay lại", r, 13, 600, pen(.82f), "c"); break;
    case TILE: { auto v = ofKind(c.n); g.rect({r.x + 5, r.y, r.w - 10, 124}, 20, pen(on || hot ? .15f : .08f)); int n = (int)v.size(); for (int i = 0; i < 4 && i < n; i++) { R q = tileIcon(r, i); if (i < 3 || n == 4) { drawIcon(all[v[i]], q); continue; } for (int j = 0; j < 4 && 3 + j < n; j++) drawIcon(all[v[3 + j]], {q.x + 2 + (j % 2) * 22.f, q.y + 2 + (j / 2) * 22.f, 19, 19}); } g.text(KINDS[c.n], {r.x + 8, r.y + 129, r.w - 16, 22}, 13, 600, pen(.9f), "c"); break; }
    }
}
static void drawTip() {                             // the whole name, the folder and the time of what the mouse rests on
    if (p.told < 0 || p.told >= (int)p.cells.size() || !p.menu.empty()) return; auto& c = p.cells[p.told]; if (c.what != PAST && c.what != PASTROW) return; auto& x = mixed[c.n]; Str l[3]{x.name, x.dir, (x.app < 0 ? L"Mở: " : x.added ? L"Cài đặt: " : L"Dùng lần cuối: ") + when(x.when, true)}; float w = 0; for (auto& t : l) w = std::max(w, wide(t, 12.5f, 600)); w = std::min(w + 28, W - 24); float h = x.dir.empty() ? 50 : 69;
    R r{std::clamp(p.at.x / u - SIDE + 10, 12.f, W - 12 - w), c.r.y + TOP - p.scroll + c.r.h + 5, w, h}; if (r.y + h > H - 6) r.y = c.r.y + TOP - p.scroll - h - 5; shadow(r, 11, .6f); g.rect(r, 11, pale() ? rgb(0xf6f3f8, .985f) : rgb(0x2c2833, .985f)); rim(r, 11, .5f); float y = r.y + 7; for (int i = 0; i < 3; i++) if (!l[i].empty()) { g.text(l[i], {r.x + 14, y, w - 26, 18}, 12.5f, i ? 400 : 600, pen(i ? .65f : .95f)); y += 19; }
}
static void draw(float in, bool caret) {
    p.on->begin(); { At s(D2D1::Matrix3x2F::Scale(u, u)); At o(move(SIDE, SIDE)); float k = .95f + .05f * in; At z(D2D1::Matrix3x2F::Scale(k, k, {W / 2, H / 2})); Ptr<ID2D1Layer> none; if (in < 1) g.dc->PushLayer(D2D1::LayerParameters1(D2D1::InfiniteRect(), nullptr, D2D1_ANTIALIAS_MODE_PER_PRIMITIVE, D2D1::IdentityMatrix(), in), none.get());
        R b{0, 0, W, H}; shadow(b, 28, 1.2f); { At still(move(-p.x, -p.y)); glassOver({p.x, p.y, W, H}, 28, pale() ? rgb(0xffffff, .80f) : rgb(0x211d27, .64f), 1, p.back.get()); }
        Ptr<ID2D1Layer> cut; auto edge = g.shape(b, 28); g.dc->PushLayer(D2D1::LayerParameters1(b.d(), edge.get()), cut.get());
        { float x = 26, y = 22; Col c = pen(.85f); g.line(x + 11, y, x + 2.5f, y + 15, 2.3f, c); g.line(x + 8, y, x + 16.5f, y + 15, 2.3f, c); g.line(x - 1, y + 12, x + 10, y + 12, 2.3f, c); g.line(x + 15, y + 12, x + 20, y + 12, 2.3f, c); }        // the A of the App Store
        R f{58, 12, W - 130, 38}; if (p.find.empty()) g.text(L"Ứng dụng", f, 22, 400, pen(.50f)); else g.text(p.find, f, 22, 400, pen(.95f)); if (caret) { float x = f.x + (p.find.empty() ? -1 : std::min(wide(p.find, 22, 400), f.w) + 1); g.dc->FillRectangle({x, 19, x + 1.6f, 43}, g.ink(pen(.9f))); }
        { float x = MORE.x + 15, y = MORE.y + 15; if (p.more) g.dot(x, y, 15, pen(.12f)); g.dc->DrawEllipse({{x, y}, 10.5f, 10.5f}, g.ink(pen(.75f)), 1.5f); for (int i = -1; i < 2; i++) g.dot(x + i * 4.6f, y, 1.35f, pen(.8f)); }
        for (size_t i = 0; i < p.chips.size(); i++) { R r = p.chips[i]; r.x -= p.slide; if (r.x > W || r.x + r.w < 0) continue; bool on = p.kind == (int)i; g.rect(r, 9, on ? pen(.80f) : pen((int)i == p.chip ? .16f : .09f)); Col c = pen(.78f); if (on) c = pale() ? white(.97f) : rgb(0x1d1a22); g.text(KINDS[i], r, 13.5f, 600, c, "c"); }
        g.dc->PushAxisAlignedClip({0, TOP - 2, W, TOP + VIEW}, D2D1_ANTIALIAS_MODE_PER_PRIMITIVE); { At roll(move(0, TOP - p.scroll));
            for (auto& h : p.heads) if (h.second > p.scroll - 34 && h.second < p.scroll + VIEW) g.text(h.first, {PAD + 11, h.second, 300, 30}, 15, 700, pen(.92f));
            for (size_t i = 0; i < p.cells.size(); i++) { auto& c = p.cells[i]; if (c.r.y + c.r.h >= p.scroll && c.r.y <= p.scroll + VIEW) drawCell(c, (int)i == p.pick, (int)i == p.hover); }
            if (p.cells.empty()) g.text(loaded ? L"Không tìm thấy ứng dụng" : L"Đang tìm ứng dụng…", {0, 150, W, 30}, 16, 400, pen(.6f), "c"); }
        if (float v = VIEW; p.tall > v) { float a = (float)std::clamp(1.4 - (clockNow() - p.moved), 0., .4), h = std::max(34.f, v * v / p.tall), y = TOP + 6 + (v - h - 24) * p.scroll / (p.tall - v); if (a > 0) g.rect({W - 9, y, 5, h}, 2.5f, pen(a)); }
        g.dc->PopAxisAlignedClip(); g.rect({0, H - FOOT, W, FOOT}, 0, pen(.045f)); g.rect({0, H - FOOT, W, 1}, 0, pen(.13f)); if (p.foot == 4) g.rect(p.me, 12, pen(.10f));
        { R i{p.me.x + 6, p.me.y + 4, 28, 28}; if (face) g.cover(face.get(), i, 14); else { g.dot(i.x + 14, i.y + 14, 14, pen(.16f)); g.icon(L'\xE77B', i.x + 14, i.y + 14, 14, pen(.7f)); } g.text(who, {i.x + 37, p.me.y, p.me.w - 48, p.me.h}, 13.5f, 600, pen(.9f)); }
        for (int i = 0; i < 4; i++) { R r = p.power[i]; if (p.foot == i) g.rect(r, 10, pen(.12f)); g.icon(POWER[i].sign, r.x + 19, r.y + r.h / 2, 14.5f, pen(.85f)); g.text(POWER[i].name, {r.x + 32, r.y, r.w - 34, r.h}, 13, 600, pen(.9f)); }
        g.dc->PopLayer();
        drawTip(); if (!p.menu.empty()) { shadow(p.menuAt, 13, .7f); g.rect(p.menuAt, 13, pale() ? rgb(0xf2eff4, .985f) : rgb(0x2c2833, .985f)); rim(p.menuAt, 13, .6f); for (size_t i = 0; i < p.menu.size(); i++) { R r = menuRow(i); bool h = (int)i == p.over; if (h) g.rect(r, 8, rgb(0x2f7cf6)); Col c = h ? white() : pen(.95f); if (p.menu[i].on) g.icon(L'\xE73E', r.x + 15, r.y + 16, 12, c); g.text(p.menu[i].name, {r.x + 30, r.y, r.w - 34, 32}, 14, 500, c); } }
        if (in < 1) g.dc->PopLayer(); }
    p.on->end();
}
bool panelFrame() {
    static double born = clockNow(); double t = clockNow(); if (!p.wnd) { if (!loaded && !asked && t - born > 6) readApps(); return false; }
    On on(p.scr);
    if (!p.closing) { bool down = false; for (int k : {VK_LBUTTON, VK_RBUTTON, VK_MBUTTON}) down |= GetAsyncKeyState(k) != 0; POINT q; GetCursorPos(&q); if (down && t - p.since > .15 && !R{p.x, p.y, W, H}.has((q.x - scr.left) / u, (q.y - scr.top) / u)) { shutAt = t; leave(); } }
    float in = ease((t - p.since) / .22); if (p.closing) { float o = (float)((t - p.closing) / .13); if (o >= 1) { close(); return false; } in = 1 - o; } bool busy = in < 1 || p.closing;
    if (int c = p.hover; c >= 0 && p.told != c && t - p.still > .65 && c < (int)p.cells.size() && (p.cells[c].what == PAST || p.cells[c].what == PASTROW)) { p.told = c; p.dirty = true; }
    if (p.scroll != p.aim) { p.scroll += (p.aim - p.scroll) * .26f; if (std::abs(p.aim - p.scroll) < .3f) p.scroll = p.aim; busy = true; } if (p.slide != p.slideTo) { p.slide += (p.slideTo - p.slide) * .26f; if (std::abs(p.slideTo - p.slide) < .3f) p.slide = p.slideTo; busy = true; }
    if (double a = t - p.moved; a < 1.45) { if (a > 1) p.dirty = true; p.ended = false; } else if (!p.ended) { p.ended = true; p.dirty = true; } int blink = (int)((t - p.typed) / .53) % 2; if (blink != p.blink) { p.blink = blink; p.dirty = true; }
    if (p.dirty || busy) { p.dirty = false; draw(in, !blink); } return busy;
}
