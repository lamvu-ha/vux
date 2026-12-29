// MacUI.exe: puts the whole look on this PC in one silent run, without administrator rights.
// The copy inside the package has no payload: that one takes everything off again.
#define NOMINMAX
#include <windows.h>
#include <compressapi.h>
#include <shellapi.h>
#include <shlobj.h>
#include <tlhelp32.h>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <functional>
#include <string>
#include <vector>
namespace fs = std::filesystem; using Str = std::wstring;
static const wchar_t *TITLE = L"MacUI", *KEY = L"Software\\MacUI", *RUN = L"Software\\Microsoft\\Windows\\CurrentVersion\\Run", *THEME = L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize",
    *DESK = L"Control Panel\\Desktop", *GONE = L"Software\\Microsoft\\Windows\\CurrentVersion\\Uninstall\\MacUI";
struct Stop { Str why; };
static Str env(const wchar_t* n) { wchar_t b[MAX_PATH]{}; if (!GetEnvironmentVariableW(n, b, MAX_PATH)) throw Stop{Str(L"Không tìm thấy thư mục ") + n}; return b; }
static fs::path root, dock, roaming;

static Str text(const wchar_t* key, const wchar_t* name, bool* has = nullptr) { wchar_t b[1000]{}; DWORD n = sizeof b; bool ok = !RegGetValueW(HKEY_CURRENT_USER, key, name, RRF_RT_REG_SZ, nullptr, b, &n); if (has) *has = ok; return b; }
static DWORD number(const wchar_t* key, const wchar_t* name, DWORD none) { DWORD v = 0, n = 4; return RegGetValueW(HKEY_CURRENT_USER, key, name, RRF_RT_REG_DWORD, nullptr, &v, &n) ? none : v; }
static void put(const wchar_t* key, const wchar_t* name, const Str& v) { RegSetKeyValueW(HKEY_CURRENT_USER, key, name, REG_SZ, v.c_str(), (DWORD)(v.size() + 1) * 2); }
static void put(const wchar_t* key, const wchar_t* name, DWORD v) { RegSetKeyValueW(HKEY_CURRENT_USER, key, name, REG_DWORD, &v, 4); }

static HANDLE run(const Str& exe, const wchar_t* args = L"") {
    Str line = L"\"" + exe + L"\" " + args; STARTUPINFOW s{sizeof s}; PROCESS_INFORMATION p{};
    if (!CreateProcessW(exe.c_str(), line.data(), nullptr, nullptr, FALSE, CREATE_NO_WINDOW, nullptr, fs::path(exe).parent_path().c_str(), &s, &p)) return nullptr;
    CloseHandle(p.hThread); return p.hProcess;
}
static void runWait(const Str& exe, const wchar_t* args, DWORD ms) { if (HANDLE h = run(exe, args)) { WaitForSingleObject(h, ms); CloseHandle(h); } }
// Programs started from `dir`; ends them if asked. Never touches one from anywhere else.
static int from(const fs::path& dir, bool end) {
    Str d = dir.wstring() + L"\\"; int n = 0; HANDLE s = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0); PROCESSENTRY32W e{sizeof e};
    for (BOOL ok = Process32FirstW(s, &e); ok; ok = Process32NextW(s, &e)) {
        HANDLE p = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION | PROCESS_TERMINATE | SYNCHRONIZE, FALSE, e.th32ProcessID); if (!p || e.th32ProcessID == GetCurrentProcessId()) { if (p) CloseHandle(p); continue; }
        wchar_t b[1000]; DWORD l = 1000;
        if (QueryFullProcessImageNameW(p, 0, b, &l) && l > d.size() && !_wcsnicmp(b, d.c_str(), d.size())) { n++; if (end) { TerminateProcess(p, 0); WaitForSingleObject(p, 3000); } }
        CloseHandle(p);
    }
    CloseHandle(s); return n;
}
static void stopAll() {
    if (from(root, false)) if (fs::path w = root / L"Rainmeter\\Skins\\MacWidgets\\@Resources\\Wave\\wave.exe"; fs::exists(w)) { runWait(w, L"--quit", 3000); Sleep(400); }
    from(root, true);
    if (from(dock, false)) { runWait(dock / L"muelle.exe", L"--quit", 5000); for (int i = 0; i < 50 && from(dock, false); i++) Sleep(200); from(dock, true); }   // it gives the taskbar back first
}

static std::vector<uint8_t> payload() {
    std::vector<uint8_t> out; HRSRC r = FindResourceW(nullptr, L"GOI", (const wchar_t*)RT_RCDATA); if (!r) return out;
    auto p = (const uint8_t*)LockResource(LoadResource(nullptr, r)); size_t n = SizeofResource(nullptr, r); uint64_t size, sum; memcpy(&size, p, 8); memcpy(&sum, p + 8, 8);
    DECOMPRESSOR_HANDLE d; SIZE_T got = 0; out.resize(size);
    if (!CreateDecompressor(COMPRESS_ALGORITHM_LZMS, nullptr, &d) || !Decompress(d, (void*)(p + 16), n - 16, out.data(), size, &got) || got != size) throw Stop{L"File tải về bị hỏng. Hãy tải lại."};
    CloseDecompressor(d); uint64_t h = 14695981039346656037ull; for (uint8_t b : out) h = (h ^ b) * 1099511628211ull;
    if (h != sum) throw Stop{L"File tải về bị hỏng. Hãy tải lại."};
    return out;
}
// A file another program still holds, as the dock's hook can be, may not be written or deleted, but it may be moved.
static bool aside(const fs::path& f) {
    static int turn = 0; Str name = L"MacUI-" + std::to_wstring(GetTickCount64()) + L"-" + std::to_wstring(turn++) + L".cu"; std::error_code e; fs::path tmp = fs::temp_directory_path(e);
    return (!e && MoveFileExW(f.c_str(), (tmp / name).c_str(), 0)) || MoveFileExW(f.c_str(), (f.parent_path() / name).c_str(), 0);
}
static void sweep(const fs::path& dir) {              // what was moved aside earlier, once nobody holds it
    std::error_code e; std::vector<fs::path> v; for (fs::directory_iterator i(dir, e), end; !e && i != end; i.increment(e)) { Str n = i->path().filename().wstring(); if (n.rfind(L"MacUI-", 0) == 0 && i->path().extension() == L".cu") v.push_back(i->path()); } for (auto& p : v) fs::remove(p, e);
}
static void write(const fs::path& to, const uint8_t* p, size_t n) {
    fs::create_directories(to.parent_path());
    for (int i = 0;; i++) {
        HANDLE f = CreateFileW(to.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr); DWORD w = 0;
        if (f != INVALID_HANDLE_VALUE) { bool ok = WriteFile(f, p, (DWORD)n, &w, nullptr) && w == n; CloseHandle(f); if (ok) return; }
        if (i == 8 && fs::exists(to)) aside(to);
        if (i == 25) throw Stop{L"Không ghi được file:\n" + to.wstring()};
        Sleep(200);
    }
}
static void unpack(const std::vector<uint8_t>& a, const std::function<fs::path(const Str&)>& where) {
    for (size_t i = 0; i < a.size();) {
        uint32_t l; uint64_t n; memcpy(&l, &a[i], 4); memcpy(&n, &a[i + 4], 8); i += 12; Str name(MultiByteToWideChar(CP_UTF8, 0, (char*)&a[i], l, nullptr, 0), 0);
        MultiByteToWideChar(CP_UTF8, 0, (char*)&a[i], l, name.data(), (int)name.size()); i += l; if (fs::path to = where(name); !to.empty()) write(to, a.data() + i, n); i += n;
    }
}
static void wall(const Str& p, const Str& style, const Str& tile) { put(DESK, L"WallpaperStyle", style); put(DESK, L"TileWallpaper", tile); SystemParametersInfoW(SPI_SETDESKWALLPAPER, 0, (void*)p.c_str(), SPIF_UPDATEINIFILE | SPIF_SENDCHANGE); }
static void theme(DWORD apps, DWORD system) {
    put(THEME, L"AppsUseLightTheme", apps); put(THEME, L"SystemUsesLightTheme", system);
    DWORD_PTR r; SendMessageTimeoutW(HWND_BROADCAST, WM_SETTINGCHANGE, 0, (LPARAM)L"ImmersiveColorSet", SMTO_ABORTIFHUNG, 1000, &r);
}

// Settings kept from an earlier version had the dock on the main screen only.
static void everyScreen(const fs::path& config) {
    std::string t; { std::ifstream f(config, std::ios::binary); t.assign(std::istreambuf_iterator<char>(f), {}); } size_t open = t.find('{'); if (open == std::string::npos) return;
    for (std::string name : {"\"dockAllDisplays\"", "\"menuBarAllDisplays\""}) {
        size_t i = t.find(name); if (i == std::string::npos) { size_t first = t.find_first_not_of(" \t\r\n", open + 1); t.insert(open + 1, name + ": true" + (first != std::string::npos && t[first] != '}' ? "," : "")); continue; }
        i = t.find_first_not_of(" \t\r\n:", i + name.size()); if (i != std::string::npos && !t.compare(i, 5, "false")) t.replace(i, 5, "true");
    }
    std::ofstream(config, std::ios::binary | std::ios::trunc) << t;
}
static void install(const std::vector<uint8_t>& a, bool test) {
    typedef LONG(WINAPI * Version)(OSVERSIONINFOW*); OSVERSIONINFOW v{sizeof v}; ((Version)(void*)GetProcAddress(GetModuleHandleW(L"ntdll.dll"), "RtlGetVersion"))(&v);
    if (v.dwBuildNumber < 22000) throw Stop{L"Bộ giao diện này cần Windows 11. Máy này đang dùng Windows cũ hơn nên tôi chưa cài gì cả."};
    PWSTR docs = nullptr; SHGetKnownFolderPath(FOLDERID_Documents, 0, nullptr, &docs); fs::path old = fs::path(docs ? docs : L"") / L"Rainmeter\\Skins\\MacWidgets"; CoTaskMemFree(docs);
    if (!test && fs::exists(old)) throw Stop{L"Máy này đã có sẵn bộ giao diện rồi, không cần cài nữa. Hãy chép file này sang máy khác để dùng."};
    if (fs::space(root.root_path()).available < 400ull << 20) throw Stop{L"Ổ đĩa sắp đầy: cần trống khoảng 400 MB."};
    bool again = number(KEY, L"Installed", 0), hadDock = again ? number(KEY, L"HadDock", 0) : fs::exists(dock / L"muelle.exe"); fs::path config = roaming / L"Muelle\\config.json", ini = root / L"Rainmeter\\Rainmeter.ini"; bool keepIni = fs::exists(ini);
    stopAll(); { std::error_code e; sweep(fs::temp_directory_path(e)); sweep(dock); }
    if (!again) {                                  // what to put back when it is taken off
        put(KEY, L"HadDock", (DWORD)hadDock); put(KEY, L"Wallpaper", text(DESK, L"WallPaper")); put(KEY, L"WallpaperStyle", text(DESK, L"WallpaperStyle")); put(KEY, L"TileWallpaper", text(DESK, L"TileWallpaper"));
        put(KEY, L"Apps", number(THEME, L"AppsUseLightTheme", 1)); put(KEY, L"System", number(THEME, L"SystemUsesLightTheme", 1));
        std::error_code e; if (fs::exists(config)) fs::copy_file(config, roaming / L"Muelle\\config-truoc-macui.json", fs::copy_options::overwrite_existing, e);
        put(KEY, L"Installed", (DWORD)1);
    }
    if (std::error_code e; !again) fs::remove(roaming / L"Muelle\\dock-tat", e);        // a first install shows the dock; later ones keep the choice
    unpack(a, [&](const Str& n) -> fs::path {
        if (n == L"C/config.json") return again && fs::exists(config) ? fs::path() : config;        // the user's own settings stay
        fs::path to = n[0] == L'D' ? dock / n.substr(2) : root / n.substr(2); to.make_preferred(); return to == ini && keepIni ? fs::path() : to;
    });
    if (again && !number(KEY, L"MoiManHinh", 0)) everyScreen(config);        // once: whoever turns it off later keeps it off
    put(KEY, L"MoiManHinh", (DWORD)1);
    if (fs::path w = root / L"Hinh nen\\hinh-nen-github-3d.png"; !again && fs::exists(w)) wall(w, L"10", L"0");
    if (!again) theme(1, 1);
    Str rain = root / L"Rainmeter\\Rainmeter.exe", off = root / L"Go-MacUI.exe", m = dock / L"muelle.exe";
    if (!test) put(RUN, TITLE, L"\"" + rain + L"\"");
    put(GONE, L"DisplayName", Str(L"MacUI (giao diện macOS)")); put(GONE, L"UninstallString", L"\"" + off + L"\""); put(GONE, L"DisplayIcon", off); put(GONE, L"InstallLocation", root.wstring()); put(GONE, L"NoModify", (DWORD)1); put(GONE, L"NoRepair", (DWORD)1);
    if (!test) runWait(m, L"--autostart on", 15000);
    HANDLE r = run(rain), d = run(m); if (!r || !d) throw Stop{L"Đã chép xong nhưng chưa chạy được. Có thể phần mềm diệt virus đang chặn."};
    CloseHandle(r); CloseHandle(d);
}
static void takeOff(bool test) {
    if (!number(KEY, L"Installed", 0)) throw Stop{L"Không thấy MacUI trên máy này."};
    if (!test) runWait(dock / L"muelle.exe", L"--autostart off", 15000);
    stopAll(); if (!test) RegDeleteKeyValueW(HKEY_CURRENT_USER, RUN, TITLE);
    if (Str now = text(DESK, L"WallPaper"), mine = root.wstring(); !_wcsnicmp(now.c_str(), mine.c_str(), mine.size())) wall(text(KEY, L"Wallpaper"), text(KEY, L"WallpaperStyle"), text(KEY, L"TileWallpaper"));
    theme(number(KEY, L"Apps", 1), number(KEY, L"System", 1)); bool hadDock = number(KEY, L"HadDock", 0); std::error_code e;
    for (int i = 0; i < 20; i++) { fs::remove_all(root, e); if (!fs::exists(root)) break; Sleep(250); }
    if (fs::path kit = root.parent_path().parent_path() / L"MacUI-cham"; fs::exists(kit)) for (int i = 0; i < 20 && fs::exists(kit); i++) { fs::remove_all(kit, e); if (fs::exists(kit)) Sleep(250); }        // the marking kit, gigabytes the widget fetched; the answers in Documents stay
    fs::remove(roaming / L"Muelle\\dock-tat", e);
    if (!hadDock) { for (auto n : {L"muelle.exe", L"muelle-settings.exe", L"muelle_hook.dll"}) { fs::path f = dock / n; for (int i = 0; i < 8 && !fs::remove(f, e) && fs::exists(f); i++) Sleep(200); if (fs::exists(f)) aside(f); } sweep(dock); fs::remove(dock, e); fs::remove(roaming / L"Muelle\\config.json", e); }
    else if (fs::path b = roaming / L"Muelle\\config-truoc-macui.json"; fs::exists(b)) fs::copy_file(b, roaming / L"Muelle\\config.json", fs::copy_options::overwrite_existing, e);
    RegDeleteTreeW(HKEY_CURRENT_USER, GONE); RegDeleteTreeW(HKEY_CURRENT_USER, KEY);
}
int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR, int) {
    int n; wchar_t** a = CommandLineToArgvW(GetCommandLineW(), &n); auto has = [&](const wchar_t* w) { for (int i = 1; i < n; i++) if (!wcscmp(a[i], w)) return true; return false; }; bool test = has(L"--thu"), quiet = has(L"--im-lang");
    HANDLE one = CreateMutexW(nullptr, TRUE, L"MacUICaiDat"); (void)one;
    try {
        fs::path local = env(L"LOCALAPPDATA"); root = local / L"Programs\\MacUI"; dock = local / L"Programs\\Muelle"; roaming = env(L"APPDATA");
        bool holds = FindResourceW(nullptr, L"GOI", (const wchar_t*)RT_RCDATA);
        if (holds) { if (WaitForSingleObject(one, 0) != WAIT_OBJECT_0) return 0; install(payload(), test); return 0; }
        if (!has(L"--go")) {                       // from a copy outside the folder that goes away
            if (!quiet && MessageBoxW(nullptr, L"Gỡ giao diện MacUI và trả máy về như trước khi cài?\n\nGhi chú trong thư mục Tài liệu được giữ lại; các tiện ích bạn thêm trên màn hình sẽ mất.", TITLE, MB_YESNO | MB_ICONQUESTION | MB_SETFOREGROUND) != IDYES) return 0;
            wchar_t me[MAX_PATH], tmp[MAX_PATH]; GetModuleFileNameW(nullptr, me, MAX_PATH); GetTempPathW(MAX_PATH, tmp); Str copy = Str(tmp) + L"Go-MacUI.exe";
            if (!CopyFileW(me, copy.c_str(), FALSE)) throw Stop{L"Không chuẩn bị được để gỡ."};
            HANDLE h = run(copy, (Str(L"--go") + (test ? L" --thu" : L"") + (quiet ? L" --im-lang" : L"")).c_str()); if (h) CloseHandle(h); return 0;
        }
        WaitForSingleObject(one, 5000); takeOff(test);
        if (!quiet) MessageBoxW(nullptr, L"Đã gỡ xong MacUI.", TITLE, MB_OK | MB_ICONINFORMATION | MB_SETFOREGROUND);
        return 0;
    } catch (const Stop& s) { if (quiet) OutputDebugStringW(s.why.c_str()); else MessageBoxW(nullptr, s.why.c_str(), TITLE, MB_OK | MB_ICONWARNING | MB_SETFOREGROUND);
    } catch (const std::exception& e) { if (!quiet) MessageBoxA(nullptr, e.what(), "MacUI", MB_OK | MB_ICONWARNING | MB_SETFOREGROUND); }
    return 1;
}
