// ---- the menus of the app in front, as macOS shows them beside its name: what they choose reaches the app as its own shortcut ----
struct Row { Str name, keys; std::function<void()> act; bool tick = false, off = false; };
static std::vector<Row> rows; static HWND target = nullptr; enum { APP = 16, FILE_, EDIT, VIEW, HISTORY, MARKS, GO, SELECT, WINDOW, HELP, RUN, TERM, LAST = TERM };
static WORD keyOf(const Str& k) {
    static const std::pair<const wchar_t*, WORD> names[]{{L"←", VK_LEFT}, {L"→", VK_RIGHT}, {L"↑", VK_UP}, {L"↓", VK_DOWN}, {L"Home", VK_HOME}, {L"Delete", VK_DELETE}, {L"Enter", VK_RETURN}, {L"Tab", VK_TAB}, {L"+", VK_OEM_PLUS}, {L"-", VK_OEM_MINUS}, {L".", VK_OEM_PERIOD}, {L",", VK_OEM_COMMA}, {L"`", VK_OEM_3}};
    for (auto& n : names) if (k == n.first) return n.second; if (k.size() > 1 && k[0] == L'F') return (WORD)(VK_F1 + _wtoi(k.c_str() + 1) - 1); return (WORD)k[0];
}
static void strike(const Str& keys) {             // "Ctrl+Shift+N"
    std::vector<WORD> v; for (size_t i = 0; i < keys.size();) { size_t e = keys.find(L'+', i + 1); if (e == Str::npos) e = keys.size(); Str k = keys.substr(i, e - i); v.push_back(k == L"Ctrl" ? VK_CONTROL : k == L"Shift" ? VK_SHIFT : k == L"Alt" ? VK_MENU : k == L"Win" ? VK_LWIN : keyOf(k)); i = e + 1; }
    std::vector<INPUT> in; auto put = [&](WORD k, DWORD f) { INPUT i{}; i.type = INPUT_KEYBOARD; i.ki.wVk = k; i.ki.wScan = (WORD)MapVirtualKeyW(k, MAPVK_VK_TO_VSC); i.ki.dwFlags = f | ((k >= VK_PRIOR && k <= VK_DOWN) || k == VK_DELETE || k == VK_LWIN ? KEYEVENTF_EXTENDEDKEY : 0); in.push_back(i); }; for (WORD k : v) put(k, 0); for (size_t i = v.size(); i--;) put(v[i], KEYEVENTF_KEYUP); SendInput((UINT)in.size(), in.data(), sizeof(INPUT));
}
static void send(const Str& keys) {               // to the app the menu belongs to, once it is in front again
    HWND f = target; if (f) SetForegroundWindow(f); leave(); work([=] { for (int i = 0; i < 60 && f && GetForegroundWindow() != f; i++) Sleep(10); if (f && GetForegroundWindow() != f) return; Sleep(60); strike(keys); });
}
static void put(const wchar_t* name, const wchar_t* keys) { Str k = keys; rows.push_back({name, k, [k] { send(k); }}); }
static void run(const wchar_t* name, std::function<void()> f, bool tick = false, bool off = false) { rows.push_back({name, L"", [f] { leave(); f(); }, tick, off}); }
static void open(const wchar_t* name, const wchar_t* what) { Str w = what; run(name, [w] { launch(w); }); }
static void gap() { if (!rows.empty() && !rows.back().name.empty()) rows.push_back({}); }
static Str program(HWND h) { DWORD pid = 0, n = 1024; wchar_t s[1024]{}; GetWindowThreadProcessId(h, &pid); if (HANDLE p = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid)) { if (!QueryFullProcessImageNameW(p, 0, s, &n)) s[0] = 0; CloseHandle(p); } CharLowerBuffW(s, lstrlenW(s)); return s; }
static bool windowed(HWND h) { if (!IsWindowVisible(h) || GetWindow(h, GW_OWNER) || GetWindowLongW(h, GWL_EXSTYLE) & WS_EX_TOOLWINDOW || !GetWindowTextLengthW(h)) return false; DWORD cloak = 0; DwmGetWindowAttribute(h, DWMWA_CLOAKED, &cloak, sizeof cloak); wchar_t k[64]; GetClassNameW(h, k, 64); return !cloak && wcscmp(k, L"Progman"); }
static std::vector<HWND> windowsOf(const Str& path, bool others = false) { struct A { Str p; bool o; std::vector<HWND> v; } a{path, others, {}}; EnumWindows([](HWND h, LPARAM l) -> BOOL { auto& a = *(A*)l; if (windowed(h) && (program(h) == a.p) != a.o) a.v.push_back(h); return TRUE; }, (LPARAM)&a); return a.v; }
static void menuOf(int kind) {
    rows.clear(); target = c.front ? GetAncestor(c.front, GA_ROOTOWNER) : nullptr; wchar_t cls[80]{}; if (target) GetClassNameW(target, cls, 80); Str path = target ? program(target) : L"", exe = path.substr(path.find_last_of(L'\\') + 1); bool finder = !wcscmp(cls, L"CabinetWClass"), frame = exe == L"applicationframehost.exe", desk = !finder && (!target || !windowed(target)); if (desk) target = nullptr;
    bool web = false; for (auto e : {L"chrome.exe", L"msedge.exe", L"firefox.exe", L"brave.exe", L"opera.exe", L"vivaldi.exe"}) web |= exe == e; bool code = exe == L"code.exe" || exe == L"cursor.exe"; wchar_t title[200]{}; if (target) GetWindowTextW(target, title, 200);
    Str name = desk || finder ? L"Finder" : exe == L"chrome.exe" ? L"Chrome" : code ? (exe == L"code.exe" ? L"Code" : L"Cursor") : frame ? Str(title) : describe(path); if (name.size() > 28) name = name.substr(0, 27) + L"…"; HWND t = target; auto own = [=] { return frame ? std::vector<HWND>{t} : windowsOf(path); };
    switch (kind) {
    case APP:
        if (desk || finder) { open(L"Giới thiệu về máy này", L"ms-settings:about"); gap(); open(L"Cài đặt…", L"ms-settings:"); gap(); run(L"Dọn sạch Thùng rác…", [] { work([] { SHEmptyRecycleBinW(nullptr, nullptr, 0); }); }); if (finder) { gap(); run(L"Ẩn Finder", [=] { for (HWND h : windowsOf(path)) ShowWindowAsync(h, SW_MINIMIZE); }); } break; }
        if (code) { put(L"Cài đặt…", L"Ctrl+,"); gap(); } run((L"Ẩn " + name).c_str(), [=] { for (HWND h : own()) ShowWindowAsync(h, SW_MINIMIZE); });
        run(L"Ẩn các ứng dụng khác", [=] { for (HWND h : windowsOf(path, true)) if (h != t) ShowWindowAsync(h, SW_MINIMIZE); }); gap(); run((L"Thoát " + name).c_str(), [=] { for (HWND h : own()) PostMessageW(h, WM_CLOSE, 0, 0); }); break;
    case FILE_:
        if (web) { put(L"Thẻ mới", L"Ctrl+T"); put(L"Cửa sổ mới", L"Ctrl+N"); put(L"Cửa sổ ẩn danh mới", exe == L"firefox.exe" ? L"Ctrl+Shift+P" : L"Ctrl+Shift+N"); put(L"Mở lại thẻ đã đóng", L"Ctrl+Shift+T"); put(L"Mở tệp…", L"Ctrl+O"); gap(); put(L"Đóng thẻ", L"Ctrl+W"); put(L"Lưu trang…", L"Ctrl+S"); gap(); put(L"In…", L"Ctrl+P"); }
        else if (code) { put(L"Tệp mới", L"Ctrl+N"); put(L"Cửa sổ mới", L"Ctrl+Shift+N"); gap(); put(L"Mở tệp…", L"Ctrl+O"); put(L"Mở nhanh…", L"Ctrl+P"); gap(); put(L"Lưu", L"Ctrl+S"); put(L"Lưu thành…", L"Ctrl+Shift+S"); gap(); put(L"Đóng thẻ", L"Ctrl+F4"); }
        else if (finder) { put(L"Cửa sổ Finder mới", L"Ctrl+N"); put(L"Thẻ mới", L"Ctrl+T"); put(L"Thư mục mới", L"Ctrl+Shift+N"); gap(); put(L"Mở", L"Enter"); put(L"Xem thông tin", L"Alt+Enter"); put(L"Đổi tên", L"F2"); gap(); put(L"Đóng thẻ", L"Ctrl+W"); }
        else if (desk) open(L"Cửa sổ Finder mới", L"shell:MyComputerFolder"); else { put(L"Mới", L"Ctrl+N"); put(L"Mở…", L"Ctrl+O"); gap(); put(L"Lưu", L"Ctrl+S"); put(L"In…", L"Ctrl+P"); }
        if (!desk) { gap(); run(L"Đóng cửa sổ", [t] { PostMessageW(t, WM_SYSCOMMAND, SC_CLOSE, 0); }); } break;
    case EDIT: { auto e = [&](const wchar_t* n, const wchar_t* k) { put(n, k); rows.back().off = desk; }; e(L"Hoàn tác", L"Ctrl+Z"); e(L"Làm lại", L"Ctrl+Y"); gap(); e(L"Cắt", L"Ctrl+X"); e(L"Sao chép", L"Ctrl+C"); e(L"Dán", L"Ctrl+V"); e(L"Chọn tất cả", L"Ctrl+A"); gap(); e(L"Tìm…", L"Ctrl+F"); gap(); e(L"Biểu tượng cảm xúc", L"Win+."); break; }
    case VIEW:
        if (web) { put(L"Tải lại trang", L"Ctrl+R"); gap(); } if (code) { put(L"Bảng lệnh…", L"Ctrl+Shift+P"); gap(); put(L"Trình khám phá", L"Ctrl+Shift+E"); put(L"Tìm kiếm", L"Ctrl+Shift+F"); put(L"Tiện ích mở rộng", L"Ctrl+Shift+X"); gap(); put(L"Ẩn/hiện thanh bên", L"Ctrl+B"); put(L"Ẩn/hiện bảng dưới", L"Ctrl+J"); gap(); }
        if (finder) { put(L"Biểu tượng lớn", L"Ctrl+Shift+2"); put(L"Danh sách", L"Ctrl+Shift+5"); put(L"Chi tiết", L"Ctrl+Shift+6"); gap(); put(L"Khung xem trước", L"Alt+P"); put(L"Làm mới", L"F5"); gap(); } else if (!desk) { put(L"Phóng to", L"Ctrl++"); put(L"Thu nhỏ", L"Ctrl+-"); put(L"Cỡ thật", L"Ctrl+0"); gap(); }
        if (desk) { run(L"Sắp xếp tiện ích, đổi hình nền…", [] { askMenu((int)(60 * u), (int)(44 * u)); }); open(L"Màn hình…", L"ms-settings:display"); } else put(L"Vào toàn màn hình", L"F11"); if (web) { gap(); put(L"Công cụ nhà phát triển", L"F12"); } break;
    case HISTORY: put(L"Quay lại", L"Alt+←"); put(L"Tiến tới", L"Alt+→"); put(L"Trang chủ", L"Alt+Home"); gap(); put(L"Mở lại thẻ đã đóng", L"Ctrl+Shift+T"); put(L"Hiện toàn bộ lịch sử", L"Ctrl+H"); gap(); put(L"Xóa dữ liệu duyệt web…", L"Ctrl+Shift+Delete"); break;
    case MARKS: put(L"Đánh dấu trang này…", L"Ctrl+D"); put(L"Đánh dấu mọi thẻ…", L"Ctrl+Shift+D"); gap(); put(L"Ẩn/hiện thanh dấu trang", L"Ctrl+Shift+B"); put(L"Trình quản lý dấu trang", L"Ctrl+Shift+O"); break;
    case GO:
        if (code) { put(L"Quay lại", L"Alt+←"); put(L"Tiến tới", L"Alt+→"); gap(); put(L"Đi tới tệp…", L"Ctrl+P"); put(L"Đi tới ký hiệu…", L"Ctrl+Shift+O"); put(L"Đi tới dòng…", L"Ctrl+G"); put(L"Đi tới định nghĩa", L"F12"); gap(); put(L"Lỗi tiếp theo", L"F8"); break; }
        if (finder) { put(L"Quay lại", L"Alt+←"); put(L"Tiến tới", L"Alt+→"); put(L"Thư mục bao ngoài", L"Alt+↑"); gap(); }
        open(L"Máy tính", L"shell:MyComputerFolder"); open(L"Màn hình nền", L"shell:Desktop"); open(L"Tài liệu", L"shell:Personal"); open(L"Tải về", L"shell:Downloads"); open(L"Hình ảnh", L"shell:My Pictures"); open(L"Nhạc", L"shell:My Music"); gap(); open(L"Ứng dụng", L"shell:AppsFolder"); open(L"Thùng rác", L"shell:RecycleBinFolder"); break;
    case SELECT: put(L"Chọn tất cả", L"Ctrl+A"); put(L"Mở rộng vùng chọn", L"Shift+Alt+→"); put(L"Thu hẹp vùng chọn", L"Shift+Alt+←"); gap(); put(L"Sao chép dòng lên trên", L"Shift+Alt+↑"); put(L"Sao chép dòng xuống dưới", L"Shift+Alt+↓"); put(L"Chuyển dòng lên", L"Alt+↑"); put(L"Chuyển dòng xuống", L"Alt+↓"); gap(); put(L"Thêm con trỏ phía trên", L"Ctrl+Alt+↑"); put(L"Thêm con trỏ phía dưới", L"Ctrl+Alt+↓"); put(L"Chọn mọi chỗ giống nhau", L"Ctrl+Shift+L"); break;
    case WINDOW: {
        run(L"Thu nhỏ", [t] { ShowWindowAsync(t, SW_MINIMIZE); }, false, desk); run(target && IsZoomed(target) ? L"Khôi phục cỡ cửa sổ" : L"Thu phóng", [t] { ShowWindowAsync(t, IsZoomed(t) ? SW_RESTORE : SW_MAXIMIZE); }, false, desk); gap(); put(L"Nửa trái màn hình", L"Win+←"); rows.back().off = desk; put(L"Nửa phải màn hình", L"Win+→"); rows.back().off = desk; gap();
        run(L"Xem mọi cửa sổ", [] { work([] { Sleep(200); strike(L"Win+Tab"); }); }); run(L"Hiện màn hình nền", [] { work([] { Sleep(200); strike(L"Win+D"); }); }); auto v = desk ? windowsOf(L"", true) : own(); if (!v.empty()) gap(); int n = 0;
        for (HWND h : v) if (n++ < 9) { wchar_t s[200]; GetWindowTextW(h, s, 200); Str w = s; if (w.size() > 44) w = w.substr(0, 43) + L"…"; run(w.c_str(), [h] { if (IsIconic(h)) ShowWindowAsync(h, SW_RESTORE); SetForegroundWindow(h); }, h == target); } break; }
    case HELP: run(L"Tìm kiếm…", [] { work([] { Sleep(200); strike(L"Win+S"); }); }); if (!desk) { gap(); put((L"Trợ giúp " + name).c_str(), L"F1"); } gap(); open(L"Trợ giúp Windows", L"https://support.microsoft.com/vi-vn/windows"); break;
    case RUN: put(L"Bắt đầu gỡ lỗi", L"F5"); put(L"Chạy không gỡ lỗi", L"Ctrl+F5"); put(L"Dừng", L"Shift+F5"); gap(); put(L"Bước qua", L"F10"); put(L"Bước vào", L"F11"); gap(); put(L"Đặt/bỏ điểm dừng", L"F9"); break;
    case TERM: put(L"Terminal mới", L"Ctrl+Shift+`"); put(L"Ẩn/hiện Terminal", L"Ctrl+`"); gap(); put(L"Chạy tác vụ dựng…", L"Ctrl+Shift+B"); break;
    }
    while (!rows.empty() && rows.back().name.empty()) rows.pop_back(); float w = 200; for (auto& r : rows) w = std::max(w, 62 + r.name.size() * 7.5f + (r.keys.empty() ? 0 : 26 + r.keys.size() * 7.4f)); c.w = std::min(w, 440.f);
}
static void menu() {
    bool ticks = false; for (auto& r : rows) ticks |= r.tick; float in = ticks ? 30 : 16; Y = 6;
    for (auto& r : rows) { if (r.name.empty()) { g.dc->FillRectangle({16, Y + 5, c.w - 16, Y + 5.7f}, g.ink(fore(.17f))); Y += 11; continue; }
        R b{6, Y, c.w - 12, 27}; bool over = !r.off && !dry && c.closing == 0 && b.has(c.mx, c.my); if (over) g.rect(b, 7, BLUE); if (!r.off && !dry) c.hits.push_back({b, r.act, nullptr, 7}); Col ink = over ? white() : fore(r.off ? .32f : 1); if (r.tick) g.icon(L'\xE73E', 20, Y + 13.5f, 11, ink); g.text(r.name, {in, Y, c.w - in - 14 - (r.keys.empty() ? 0 : r.keys.size() * 7.4f + 6), 27}, 14, 400, ink); if (!r.keys.empty()) g.text(r.keys, {c.w - 176, Y, 160, 27}, 13, 400, over ? white(.9f) : fore(r.off ? .26f : .5f), "r"); Y += 27; }
    Y -= 4;
}
