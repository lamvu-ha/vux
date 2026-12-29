// "TOEIC mỗi ngày": six new words, something to say and something to write for each day, as a widget and a panel of its own.
// There are whole mock tests too, in the order and with the times of the real one.
// The lessons are in bai-hoc.txt, the tests in de-thi.txt, their photos in Tranh; what has been learnt in hoc.txt; the user's own answers in Documents\TOEIC.
#include "desk.h"
#include "now.h"
#include <mmsystem.h>
#include <shlobj.h>
#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.Foundation.Collections.h>
#include <winrt/Windows.Media.SpeechSynthesis.h>
#include <winrt/Windows.Storage.Streams.h>
#include <fstream>
#include <mutex>
#include <set>
#include <sstream>
#include <thread>

namespace {
Str num(long long n) { return std::to_wstring(n); }
Str wide(const std::string& s) { int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), nullptr, 0); Str r(n, 0); MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), r.data(), n); return r; }
std::string bytes(const Str& s) { int n = WideCharToMultiByte(CP_UTF8, 0, s.data(), (int)s.size(), nullptr, 0, nullptr, nullptr); std::string r(n, 0); WideCharToMultiByte(CP_UTF8, 0, s.data(), (int)s.size(), r.data(), n, nullptr, nullptr); return r; }
std::string readAll(const Str& p) { std::ifstream f(p.c_str(), std::ios::binary); std::stringstream o; o << f.rdbuf(); std::string s = o.str(); return s.rfind("\xEF\xBB\xBF", 0) == 0 ? s.substr(3) : s; }
bool writeAll(const Str& p, const std::string& b) { { std::ofstream f((p + L".tmp").c_str(), std::ios::binary); f << b; f.flush(); if (!f.good()) return false; } return MoveFileExW((p + L".tmp").c_str(), p.c_str(), MOVEFILE_REPLACE_EXISTING); }
Str trim(Str s) { size_t a = s.find_first_not_of(L" \t\r\n"), b = s.find_last_not_of(L" \t\r\n"); return a == Str::npos ? L"" : s.substr(a, b - a + 1); }
std::vector<Str> split(const Str& s, const Str& by) { std::vector<Str> v; size_t i = 0; for (size_t j; (j = s.find(by, i)) != Str::npos; i = j + by.size()) v.push_back(trim(s.substr(i, j - i))); v.push_back(trim(s.substr(i))); return v; }
Str breaks(Str s) { for (size_t i; (i = s.find(L"\\n")) != Str::npos;) s.replace(i, 2, L"\n"); return s; }
int today() { SYSTEMTIME t; GetLocalTime(&t); t.wHour = t.wMinute = t.wSecond = t.wMilliseconds = 0; FILETIME f; SystemTimeToFileTime(&t, &f); return (int)(((ULONGLONG)f.dwHighDateTime << 32 | f.dwLowDateTime) / 864000000000ull); }

// ---- the lessons ----
struct Word { Str word, kind, ipa, vi, example, exampleVi; };
struct Board { Str title, sub; std::vector<std::vector<Str>> rows; };          // a schedule or a price list to answer from
struct Step { Str kind, note, ask, words, model, pic; int prep = 0, speak = 0; std::shared_ptr<Board> board; };
struct Lesson { Str topic; std::vector<Word> words; std::vector<Step> say, put; };       // for a test: eleven to say, eight to write
std::vector<Lesson> book, tests;
void questions(std::vector<Step>& to, const std::vector<Str>& p, size_t from, Step like) { for (size_t i = from; i < p.size(); i++) if (auto q = split(p[i], L"~"); q.size() == 2) { Step s = like; s.ask = q[0]; s.model = q[1]; s.prep = 3; s.speak = i + 1 == p.size() ? 30 : 15; to.push_back(s); } }
// One thing to say or to write; p: its fields without the letter and the kind.
void sayable(std::vector<Step>& to, const Str& kind, const std::vector<Str>& p) {
    size_t n = p.size(); Step s; s.kind = kind;
    if (kind == L"doc" && n > 0) { s.ask = s.model = p[0]; s.note = n > 1 ? p[1] : L""; s.prep = s.speak = 45; to.push_back(s); }
    if (kind == L"tranh" && n > 1) { s.pic = p[0]; s.model = p[1]; s.prep = 45; s.speak = 30; to.push_back(s); }
    if (kind == L"ykien" && n > 1) { s.ask = p[0]; s.model = p[1]; s.prep = 45; s.speak = 60; to.push_back(s); }
    if (kind == L"hoi" && n > 1) { s.note = p[0]; questions(to, p, 1, s); }
    if (kind == L"bang" && n > 3) { s.note = p[0]; s.board = std::make_shared<Board>(); auto head = split(p[1], L"^"); s.board->title = head[0]; if (head.size() > 1) s.board->sub = head[1]; for (auto& r : split(p[2], L"^")) s.board->rows.push_back(split(r, L";")); questions(to, p, 3, s); }
}
void writable(std::vector<Step>& to, const Str& kind, const std::vector<Str>& p) {
    size_t n = p.size(); Step s; s.kind = kind;
    if (kind == L"cau") for (auto& x : p) if (auto q = split(x, L"~"); q.size() == 3) { s.pic = q[0]; s.words = q[1]; s.model = q[2]; to.push_back(s); }
    if (kind == L"thu" && n > 2) { s.ask = breaks(p[0]); s.note = p[1]; s.model = breaks(p[2]); to.push_back(s); }
    if (kind == L"luan" && n > 1) { s.ask = p[0]; s.note = n > 2 ? p[1] : L""; s.model = breaks(p[n - 1]); to.push_back(s); }
}
std::vector<Str> rest(const std::vector<Str>& p, size_t from) { return p.size() > from ? std::vector<Str>(p.begin() + from, p.end()) : std::vector<Str>(); }
void readBook() {
    std::vector<Lesson> v; auto each = [&](const wchar_t* file, auto f) { v.clear(); for (auto& l : split(wide(readAll(folder + file)), L"\n")) { if (l.empty() || l[0] == L'#') continue; auto p = split(l, L"|"); if (l[0] == L'=') { v.push_back({}); v.back().topic = p.size() > 1 ? p[1] : L""; } else if (!v.empty()) f(v.back(), p); } };
    each(L"bai-hoc.txt", [](Lesson& d, const std::vector<Str>& p) {
        if (p[0] == L"w" && p.size() >= 7) d.words.push_back({p[1], p[2], p[3], p[4], p[5], p[6]});
        if (p[0] == L"n" && p.size() > 2) d.say.clear(), sayable(d.say, p[1], rest(p, 2)); if (p[0] == L"v" && p.size() > 2) d.put.clear(), writable(d.put, p[1], rest(p, 2));
    });
    book.clear(); for (auto& d : v) if (!d.words.empty() && !d.say.empty() && !d.put.empty()) book.push_back(d);        // a line spoilt while editing costs its lesson, not the rest
    each(L"de-thi.txt", [](Lesson& d, const std::vector<Str>& p) { static const std::map<Str, Str> S{{L"d", L"doc"}, {L"t", L"tranh"}, {L"h", L"hoi"}, {L"b", L"bang"}, {L"y", L"ykien"}}, W{{L"c", L"cau"}, {L"m", L"thu"}, {L"l", L"luan"}}; if (auto i = S.find(p[0]); i != S.end()) sayable(d.say, i->second, rest(p, 1)); if (auto i = W.find(p[0]); i != W.end()) writable(d.put, i->second, rest(p, 1)); });
    tests.clear(); for (auto& d : v) if (d.say.size() == 11 && d.put.size() == 8) tests.push_back(d);
}

// ---- what has been learnt ----
struct Mark { int box = 0, due = 0; }; struct Day { int lesson = 1; bool active = false; };
std::map<Str, Mark> marks; std::map<int, int> did; std::map<int, Day> diary; bool loaded = false; const int REST[]{0, 1, 2, 4, 7, 15, 30, 60};
void load() {
    if (loaded) return;
    loaded = true; readBook();
    for (auto& l : split(wide(readAll(folder + L"hoc.txt")), L"\n")) { auto p = split(l, L"\t"); if (p.size() < 3) continue; int a = _wtoi(p[1].c_str()), b = _wtoi(p[2].c_str());
        if (p[0] == L"ngay" && a > 0 && b > 0) diary[a] = {b, true}; if (p[0] == L"xong" && a > 0) did[a] = b & 7; if (p[0] == L"tu" && p.size() > 3) marks[p[1]] = {std::clamp(b, 0, 7), _wtoi(p[3].c_str())}; }
}
void save() { Str s; for (auto& [d, v] : diary) if (v.active) s += L"ngay\t" + num(d) + L"\t" + num(v.lesson) + L"\r\n"; for (auto& [n, m] : did) if (m) s += L"xong\t" + num(n) + L"\t" + num(m) + L"\r\n"; for (auto& [w, m] : marks) s += L"tu\t" + w + L"\t" + num(m.box) + L"\t" + num(m.due) + L"\r\n"; writeAll(folder + L"hoc.txt", bytes(s)); }
int lessonNow() { int d = today(); if (auto i = diary.find(d); i != diary.end()) return i->second.lesson; int n = 1; if (auto i = diary.lower_bound(d); i != diary.begin()) { --i; n = i->second.lesson + (i->second.active ? 1 : 0); } diary[d] = {n, false}; return n; }
void active() { lessonNow(); diary[today()].active = true; }
int streak() { int d = today(), n = 0; auto on = [](int d) { auto i = diary.find(d); return i != diary.end() && i->second.active; }; if (!on(d)) d--; while (on(d)) n++, d--; return n; }
const Lesson& lesson(int n) { return book[(n - 1) % book.size()]; }
void finish(int n, int part) { did[n] |= 1 << part; active(); save(); changed(nullptr); }
Str kindVi(const Str& k) { Str r; for (auto& p : split(k, L",")) { r += r.empty() ? L"" : L", "; r += p == L"n" ? L"danh từ" : p == L"v" ? L"động từ" : p == L"adj" ? L"tính từ" : p == L"adv" ? L"trạng từ" : p == L"prep" ? L"giới từ" : p; } return r; }
const Str& base() { static Str b = [] { PWSTR p = nullptr; SHGetKnownFolderPath(FOLDERID_Documents, 0, nullptr, &p); Str s = Str(p ? p : L".") + L"\\TOEIC"; CoTaskMemFree(p); return s; }(); return b; }
Str home(int n) { wchar_t b[30]; swprintf(b, 30, L"\\Ngày %02d", n); return base() + b; }       // where this lesson's answers are kept
Str answer(const Str& dir, bool said, int step) { return dir + (said ? L"\\noi-" : L"\\viet-") + num(step + 1) + (said ? L".wav" : L".txt"); }
Str sat(int test, bool said) { return L"Đề " + num(test + 1) + (said ? L" Nói " : L" Viết "); }                 // the folders of a test are called this and the time
Str lastSat(int test, bool said) { Str best; WIN32_FIND_DATAW d; if (HANDLE h = FindFirstFileW((base() + L"\\" + sat(test, said) + L"*").c_str(), &d); h != INVALID_HANDLE_VALUE) { do if (d.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY && best < d.cFileName) best = d.cFileName; while (FindNextFileW(h, &d)); FindClose(h); } return best; }
bool exists(const Str& p) { return GetFileAttributesW(p.c_str()) != INVALID_FILE_ATTRIBUTES; }

// ---- sound: a voice of Windows, and the user's own ----
std::mutex soundLock; std::string soundNow; std::atomic<int> soundTurn{0}; Str soundKey; double soundEnd = 0; Str toast; double toastEnd = 0;
void tell(const Str& s, double secs = 4) { toast = s; toastEnd = clockNow() + secs; }
bool sounding(const Str& key) { return soundKey == key; }
void hush() { int me = ++soundTurn; soundKey.clear(); soundEnd = 0; std::thread([me] { std::lock_guard l(soundLock); if (me == soundTurn) PlaySoundW(nullptr, nullptr, 0); }).detach(); }
double seconds(const std::string& w) { if (w.size() < 44) return 0; DWORD rate = *(const DWORD*)&w[28]; return rate ? (w.size() - 44) / (double)rate : 0; }
void play(int me, std::string w) {                 // on a thread of its own
    double s = seconds(w); { std::lock_guard l(soundLock); if (me != soundTurn) return; PlaySoundW(nullptr, nullptr, 0); soundNow = std::move(w); PlaySoundW((LPCWSTR)soundNow.data(), nullptr, SND_MEMORY | SND_ASYNC | SND_NODEFAULT); }
    later([me, s] { if (me == soundTurn) soundEnd = clockNow() + s; });      // the voice ends a little before its sound does
}
bool mute = false;                                 // no English voice here: what should be heard is shown instead
void speak(const Str& text, float rate, const Str& key) {
    if (sounding(key)) { hush(); return; } int me = ++soundTurn; soundKey = key; soundEnd = clockNow() + 20;
    std::thread([=] {
        const wchar_t* wrong = nullptr;
        try {
            winrt::init_apartment(winrt::apartment_type::multi_threaded); using namespace winrt::Windows::Media::SpeechSynthesis; SpeechSynthesizer s; VoiceInformation best{nullptr};
            for (auto v : SpeechSynthesizer::AllVoices()) { Str l(v.Language()), n(v.DisplayName()); if (l.rfind(L"en", 0)) continue; auto worth = [](const Str& l, const Str& n) { return (l == L"en-US" ? 2 : 0) + (n.find(L"Zira") != Str::npos ? 1 : 0); }; if (!best || worth(l, n) > worth(Str(best.Language()), Str(best.DisplayName()))) best = v; }
            if (!best) wrong = L"Máy chưa có giọng đọc tiếng Anh. Thêm trong Cài đặt > Thời gian và ngôn ngữ > Giọng nói."; else {
                s.Voice(best); s.Options().SpeakingRate(rate); auto r = s.SynthesizeTextToStreamAsync(text).get(); uint32_t n = (uint32_t)r.Size(); winrt::Windows::Storage::Streams::DataReader d(r.GetInputStreamAt(0)); d.LoadAsync(n).get(); std::string w(n, 0); d.ReadBytes({(uint8_t*)w.data(), n}); play(me, std::move(w)); }
        } catch (...) { wrong = L"Không đọc được lúc này, bạn thử lại nhé."; }
        if (wrong) later([=] { mute = true; if (me == soundTurn) { soundKey.clear(); soundEnd = 0; tell(wrong, 6); } });
    }).detach();
}
void replay(const Str& path, const Str& key) { if (sounding(key)) { hush(); return; } int me = ++soundTurn; soundKey = key; soundEnd = clockNow() + 20; std::thread([=] { auto w = readAll(path); if (w.size() > 44) play(me, std::move(w)); else later([=] { if (me == soundTurn) soundKey.clear(); }); }).detach(); }

void beep() {
    int me = ++soundTurn; soundKey.clear(); std::thread([me] { const DWORD n = 16000 * 38 / 100, b = n * 2, x = b + 36, s16 = 16; WAVEFORMATEX f{WAVE_FORMAT_PCM, 1, 16000, 32000, 2, 16, 0}; std::string w(44 + b, 0); memcpy(&w[0], "RIFF", 4); memcpy(&w[4], &x, 4); memcpy(&w[8], "WAVEfmt ", 8); memcpy(&w[16], &s16, 4); memcpy(&w[20], &f, 16); memcpy(&w[36], "data", 4); memcpy(&w[40], &b, 4);
        for (DWORD i = 0; i < n; i++) { float e = std::min({1.f, i / 200.f, (n - i) / 200.f}); short v = (short)(std::sin(i * 6.2831853 * 880 / 16000) * 7000 * e); memcpy(&w[44 + i * 2], &v, 2); } play(me, std::move(w)); }).detach();
}

#ifndef HOC_FAST
#define HOC_FAST 1                                 // a build for testing runs a whole test this many times faster and leaves the microphone alone
#endif
double pace(double secs) { return secs / HOC_FAST; }
std::atomic<int> micTurn{0}; std::atomic<float> micLevel{0};
// Records until the time is up or micTurn moves on; what was said by then is kept.
void record(const Str& path, int secs, std::function<void(int state)> after) {        // 0 good, 1 no microphone, 2 nothing heard, 3 not kept, 4 too short to count
    int me = ++micTurn; micLevel = 0;
    std::thread([=] {
#if HOC_FAST > 1
        { ULONGLONG t0 = GetTickCount64(); while (me == micTurn && GetTickCount64() - t0 < secs * 1000 / HOC_FAST) Sleep(20); SHCreateDirectoryExW(nullptr, path.substr(0, path.find_last_of(L'\\')).c_str(), nullptr); int s = writeAll(path, "thu") ? 0 : 3; later([=] { after(s); }); return; }
#endif
        WAVEFORMATEX f{WAVE_FORMAT_PCM, 1, 16000, 32000, 2, 16, 0}; HANDLE bell = CreateEventW(nullptr, FALSE, FALSE, nullptr); HWAVEIN h = nullptr;
        if (waveInOpen(&h, WAVE_MAPPER, &f, (DWORD_PTR)bell, 0, CALLBACK_EVENT)) { CloseHandle(bell); later([=] { after(1); }); return; }
        const int N = 6, SIZE = 1280; std::vector<short> mem(N * SIZE), all; WAVEHDR head[N]{}; for (int i = 0; i < N; i++) { head[i].lpData = (char*)&mem[i * SIZE]; head[i].dwBufferLength = SIZE * 2; waveInPrepareHeader(h, &head[i], sizeof(WAVEHDR)); waveInAddBuffer(h, &head[i], sizeof(WAVEHDR)); }
        waveInStart(h); int at = 0; short top = 0; size_t most = (size_t)secs * 16000; ULONGLONG t0 = GetTickCount64();
        auto take = [&](bool more) { while (head[at].dwFlags & WHDR_DONE) { auto* p = (short*)head[at].lpData; int n = head[at].dwBytesRecorded / 2, loud = 0; for (int i = 0; i < n; i++) loud = std::max(loud, std::abs((int)p[i])); all.insert(all.end(), p, p + n); top = (short)std::max((int)top, std::min(loud, 32767)); micLevel = loud / 32768.f; head[at].dwFlags &= ~WHDR_DONE; head[at].dwBytesRecorded = 0; if (more) waveInAddBuffer(h, &head[at], sizeof(WAVEHDR)); at = (at + 1) % N; if (!more && !n) break; } };
        while (me == micTurn && all.size() < most && GetTickCount64() - t0 < (ULONGLONG)secs * 1000 + 3000) { WaitForSingleObject(bell, 200); take(true); }
        waveInReset(h); take(false); for (auto& b : head) waveInUnprepareHeader(h, &b, sizeof b); waveInClose(h); CloseHandle(bell); micLevel = 0; if (all.size() > most) all.resize(most);
        int state = all.size() < 3200 || top < 260 ? 2 : all.size() < most / 3 ? 4 : 0;
        if (all.size() >= 3200) { DWORD n = (DWORD)all.size() * 2; std::string w(44, 0); auto put = [&](int at, const void* p, int n) { memcpy(&w[at], p, n); }; DWORD x = n + 36, s16 = 16; put(0, "RIFF", 4); put(4, &x, 4); put(8, "WAVEfmt ", 8); put(16, &s16, 4); put(20, &f, 16); put(36, "data", 4); put(40, &n, 4); w.append((char*)all.data(), n); SHCreateDirectoryExW(nullptr, path.substr(0, path.find_last_of(L'\\')).c_str(), nullptr); if (!writeAll(path, w)) state = 3; }
        later([=] { after(state); });
    }).detach();
}

// ---- writing ----
Ptr<IDWriteTextLayout> lay(const Str& s, float w, float size, int weight) {
    auto& f = g.fonts[L"hoc" + num((int)(size * 10)) + L"|" + num(weight)]; if (!f) check_hresult(g.dw->CreateTextFormat(L"Segoe UI", nullptr, (DWRITE_FONT_WEIGHT)weight, DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL, size, L"en-us", f.put()));
    Ptr<IDWriteTextLayout> l; check_hresult(g.dw->CreateTextLayout(s.c_str(), (UINT32)s.size(), f.get(), w, 100000, l.put())); l->SetLineSpacing(DWRITE_LINE_SPACING_METHOD_UNIFORM, size * 1.45f, size * 1.12f); return l;
}
float high(IDWriteTextLayout* l) { DWRITE_TEXT_METRICS m{}; l->GetMetrics(&m); return m.height; }
float para(const Str& s, float x, float y, float w, float size, int weight, Col c) { if (s.empty()) return 0; auto l = lay(s, w, size, weight); g.dc->DrawTextLayout({x, y}, l.get(), g.ink(c)); return high(l.get()); }        // how tall it is
float across(const Str& s, float size, int weight) { auto l = lay(s, 10000, size, weight); DWRITE_TEXT_METRICS m{}; l->GetMetrics(&m); return m.widthIncludingTrailingWhitespace; }

struct Pad {                                       // a page to write on
    Str s; size_t at = 0, mark = 0; float top = 0, goal = -1; R box{}; std::vector<std::pair<Str, size_t>> past; bool follow = true, dragging = false; double touched = 0; bool unsaved = false;
    static constexpr float SIZE = 16, EDGE = 14;
    Ptr<IDWriteTextLayout> page() const { return lay(s, box.w - 2 * EDGE, SIZE, 400); }
    size_t a() const { return std::min(at, mark); } size_t b() const { return std::max(at, mark); }
    void open(Str t) { s = std::move(t); s.erase(std::remove(s.begin(), s.end(), L'\r'), s.end()); at = mark = s.size(); top = 0; past.clear(); follow = true; unsaved = false; dragging = false; }
    void insert(const Str& t) { if (t.empty() && a() == b()) return; if (past.empty() || t.size() != 1 || a() != b() || t[0] == L' ' || t[0] == L'\n') { past.push_back({s, at}); if (past.size() > 300) past.erase(past.begin()); } size_t i = a(); if (s.size() - (b() - i) + t.size() > 8000) return; s.replace(i, b() - i, t); at = mark = i + t.size(); after(); }
    void after() { unsaved = true; touched = clockNow(); follow = true; goal = -1; }
    void go(size_t to, bool keep) { at = std::min(to, s.size()); if (!keep) mark = at; follow = true; touched = clockNow(); }
    D2D1_POINT_2F spot(IDWriteTextLayout* l) const { float x = 0, y = 0; DWRITE_HIT_TEST_METRICS m{}; l->HitTestTextPosition((UINT32)at, FALSE, &x, &y, &m); return {x, y}; }
    size_t hit(float x, float y) const { auto l = page(); BOOL after = FALSE, in = FALSE; DWRITE_HIT_TEST_METRICS m{}; l->HitTestPoint(x, y, &after, &in, &m); return std::min<size_t>(m.textPosition + (after ? m.length : 0), s.size()); }
    size_t word(int d) const { size_t i = at; auto gap = [&](size_t k) { return iswspace(s[k]) != 0; }; if (d < 0) { while (i && gap(i - 1)) i--; while (i && !gap(i - 1)) i--; } else { while (i < s.size() && !gap(i)) i++; while (i < s.size() && gap(i)) i++; } return i; }
    void copy() const { if (a() == b() || !OpenClipboard(nullptr)) return; Str t; for (wchar_t c : s.substr(a(), b() - a())) { if (c == L'\n') t += L'\r'; t += c; } toClip(t); CloseClipboard(); }
    static void toClip(const Str& t) { EmptyClipboard(); if (HGLOBAL h = GlobalAlloc(GMEM_MOVEABLE, (t.size() + 1) * 2)) { memcpy(GlobalLock(h), t.c_str(), (t.size() + 1) * 2); GlobalUnlock(h); if (!SetClipboardData(CF_UNICODETEXT, h)) GlobalFree(h); } }
    void type(wchar_t c) {
        if (c == 1) { mark = 0; at = s.size(); return; } if (c == 3) { copy(); return; } if (c == 24) { copy(); if (a() != b()) insert(L""); return; } if (c == 26) { if (!past.empty()) { s = past.back().first; at = mark = std::min(past.back().second, s.size()); past.pop_back(); after(); } return; }
        if (c == 22) { Str t; if (OpenClipboard(nullptr)) { if (HANDLE h = GetClipboardData(CF_UNICODETEXT)) if (auto* p = (const wchar_t*)GlobalLock(h)) { t.assign(p, wcsnlen(p, 8000)); GlobalUnlock(h); } CloseClipboard(); } t.erase(std::remove(t.begin(), t.end(), L'\r'), t.end()); if (!t.empty()) insert(t); return; }
        if (c == 8 || c == 127) { if (a() == b()) { if (!at) return; mark = c == 8 ? at - 1 : word(-1); if (c == 8 && mark && IS_LOW_SURROGATE(s[mark])) mark--; } insert(L""); return; }
        if (c == 13) c = L'\n'; if (c < 32 && c != L'\n') return; insert(Str(1, c));
    }
    bool key(WPARAM k) {
        bool shift = GetKeyState(VK_SHIFT) < 0, ctrl = GetKeyState(VK_CONTROL) < 0; float line = SIZE * 1.45f;
        switch (k) {
        case VK_LEFT: goal = -1; go(!shift && a() != b() ? a() : ctrl ? word(-1) : at ? at - 1 : 0, shift); return true;
        case VK_RIGHT: goal = -1; go(!shift && a() != b() ? b() : ctrl ? word(1) : at + 1, shift); return true;
        case VK_UP: case VK_DOWN: { auto p = spot(page().get()); if (goal < 0) goal = p.x; float y = p.y + (k == VK_UP ? -line : line) + line / 2; go(y < 0 ? 0 : hit(goal, y), shift); return true; }
        case VK_HOME: case VK_END: { goal = -1; auto p = spot(page().get()); go(ctrl ? (k == VK_HOME ? 0 : s.size()) : hit(k == VK_HOME ? 0 : 1e5f, p.y + line / 2), shift); return true; }
        case VK_DELETE: if (a() == b()) { if (at >= s.size()) return true; mark = ctrl ? word(1) : at + 1; } insert(L""); return true;
        }
        return false;
    }
    void draw(bool caret) {
        auto l = page(); float tall = high(l.get()), room = box.h - 2 * EDGE, line = SIZE * 1.45f; auto p = spot(l.get()); if (follow) { if (p.y < top) top = p.y; if (p.y + line > top + room) top = p.y + line - room; follow = false; } top = std::clamp(top, 0.f, std::max(0.f, tall + line - room));
        g.rect(box, 16, pale() ? white(.62f) : Col{0, 0, 0, .22f}); g.dc->DrawRoundedRectangle({box.d(), 16, 16}, g.ink(pen(.14f)), 1); g.dc->PushAxisAlignedClip({box.x + 4, box.y + 6, box.x + box.w - 4, box.y + box.h - 6}, D2D1_ANTIALIAS_MODE_ALIASED); float x = box.x + EDGE, y = box.y + EDGE - top;
        if (a() != b()) { UINT32 n = 0; l->HitTestTextRange((UINT32)a(), (UINT32)(b() - a()), x, y, nullptr, 0, &n); std::vector<DWRITE_HIT_TEST_METRICS> m(n); if (n && SUCCEEDED(l->HitTestTextRange((UINT32)a(), (UINT32)(b() - a()), x, y, m.data(), n, &n))) for (auto& r : m) g.dc->FillRectangle({r.left, r.top, r.left + std::max(r.width, 4.f), r.top + r.height}, g.ink(rgb(0x2f86ff, .30f))); }
        if (s.empty()) para(L"Viết bằng tiếng Anh ở đây…", x, y, box.w - 2 * EDGE, SIZE, 400, pen(.38f)); else g.dc->DrawTextLayout({x, y}, l.get(), g.ink(pen())); if (caret) g.line(x + p.x + .5f, y + p.y + 3, x + p.x + .5f, y + p.y + line - 3, 1.7f, rgb(0x1f7bff)); g.dc->PopAxisAlignedClip();
        if (tall + line > room + line * 1.5f) { float k = room / (tall + line), h = std::max(24.f, room * k); g.rect({box.x + box.w - 8, box.y + EDGE + (room - h) * top / std::max(1.f, tall + line - room), 3.5f, h}, 1.75f, pen(.28f)); }
    }
};
int count(const Str& s) { int n = 0; bool in = false; for (wchar_t c : s) { bool k = iswalnum(c) || c == L'\'' || c == L'’'; if (k && !in) n++; in = k; } return n; }
bool uses(const Str& text, const Str& words) {     // each of these words, in any form: type, typing; take, took
    static const std::map<Str, const wchar_t*> ODD{{L"write", L"wrote"}, {L"take", L"took"}, {L"choose", L"chose"}, {L"sleep", L"slept"}, {L"drive", L"drove"}, {L"hold", L"held"}, {L"wear", L"wore"}, {L"sit", L"sat"}, {L"shelf", L"shelves"}, {L"man", L"men"}, {L"woman", L"women"}, {L"hang", L"hung"}, {L"people", L"person"}};
    Str t = fold(text); auto has = [&](const Str& w) { for (size_t i = t.find(w); i != Str::npos; i = t.find(w, i + 1)) if (!i || !iswalnum(t[i - 1])) return true; return false; };
    for (auto& k : split(words, L" ")) { Str w = fold(k); auto o = ODD.find(w); if (o != ODD.end() && has(o->second)) continue; if (w.size() > 4 || (w.size() == 4 && w.back() == L'e')) w.pop_back(); if (!has(w)) return false; } return !words.empty();
}

// ---- the panel ----
enum { WORDS, SAY, WRITE, TEST };                                    // the tabs
enum { IDLE, PREPARE, TALK, HEAR, SIGNAL, DIRECTIONS, STUDY, TYPING };        // what is going on; all but the first two of a test too
struct Hit { R r; std::function<void()> act; };
struct Panel {
    int n = 1, tab = 0, step = 0, hover = -1, press = -1; float mx = -1, my = -1; std::vector<Hit> hits; bool open = false;
    std::vector<Word> cards; std::set<Str> missed; bool shown = false;               // words still to go
    int phase = 0; double until = 0; bool model = false, dirty = false; int second = -1;
    Pad pad; Str padFile; double writeEnd = 0; bool late = false, blink = false; float side = 0, sideMost = 0;
    int test = -1; bool said = true, running = false; Str dir; double left = 0; int turn = 0;       // a test: running, or done and looked through again; left: seconds kept while paused
    Str last[8][2]; bool mark = false, sum = false, fetching = false; double asked = 0;      // marks: shown for this answer, for the whole test; the kit being fetched; when marking was asked for
} v;
double marksSeen = 0; std::string marksRaw;
const Col BLUE = rgb(0x0a7aff), GREEN = rgb(0x28a745), RED = rgb(0xff3b30); const float W = LEARN_W, H = LEARN_H;
bool over(R r) { return r.has(v.mx, v.my); }
void hit(R r, std::function<void()> f) { v.hits.push_back({r, std::move(f)}); }
void button(R r, const Str& t, wchar_t sign, int look, std::function<void()> f) {       // look: 0 quiet, 1 blue, 2 green
    bool h = over(r); Col c = look == 1 ? BLUE : GREEN; g.rect(r, r.h / 2, look ? thin(c, h ? .86f : 1) : pen(h ? .15f : .08f)); Col ink = look ? white() : pen(.92f);
    float w = t.empty() ? 0 : across(t, 14, 600), all = w + (sign ? (t.empty() ? 0 : 22) : 0), x = r.x + (r.w - all) / 2; if (sign) g.icon(sign, t.empty() ? r.x + r.w / 2 : x + 7, r.y + r.h / 2, 14.5f, ink); g.text(t, {x + all - w - 1, r.y - 1, w + 8, r.h}, 14, 600, ink); hit(r, std::move(f));
}
void ear(float x, float y, float r, const Str& text, float rate, const Str& key) { R b{x - r, y - r, 2 * r, 2 * r}; bool on = sounding(key); g.dot(x, y, r, on ? BLUE : pen(over(b) ? .17f : .09f)); g.icon(on ? L'\xE71A' : L'\xE767', x, y, r * .92f, on ? white() : pen(.9f)); hit(b, [=] { speak(text, rate, key); }); }
std::map<Str, Pic> photos;                         // of this visit
ID2D1Bitmap1* photo(const Str& name) { auto i = photos.find(name); if (i == photos.end()) { Pic p; try { p = g.pic(picture(folder + L"Tranh\\" + name, 960, 640)); } catch (...) {} i = photos.emplace(name, p).first; } return i->second.get(); }
void picture(const Str& name, R r) { if (auto* p = photo(name)) { g.cover(p, r, 14); g.dc->DrawGeometry(g.shape(r, 14).get(), g.ink(pen(.12f)), 1); } else { g.rect(r, 14, pen(.08f)); g.text(L"Thiếu ảnh " + name, r, 14, 600, pen(.6f), "c"); } }

// ---- which answers are on the page ----
bool testing() { return v.tab == TEST && v.test >= 0 && v.test < (int)tests.size(); } bool sitting() { return testing() && v.running; }
bool saying() { return v.tab == SAY || (testing() && v.said); } bool writing() { return v.tab == WRITE || (testing() && !v.said); }
const std::vector<Step>& steps() { const Lesson& l = testing() ? tests[v.test] : lesson(v.n); return saying() ? l.say : l.put; }
const Step& asked() { auto& s = steps(); return s[std::clamp(v.step, 0, (int)s.size() - 1)]; }
Str place(int step) { return answer(testing() ? v.dir : home(v.n), saying(), step); }

void deal() {                                      // the words of this lesson not yet known, then old ones whose day has come
    v.cards.clear(); v.missed.clear(); v.shown = false; int d = today(); std::set<Str> in; auto due = [&](const Word& w) { auto i = marks.find(w.word); return i == marks.end() || i->second.due <= d; };
    for (auto& w : lesson(v.n).words) { in.insert(w.word); if (due(w)) v.cards.push_back(w); } if (v.n != lessonNow()) return;
    int more = 0; for (auto& l : book) for (auto& w : l.words) if (more < 12 && !in.count(w.word) && marks.count(w.word) && due(w)) v.cards.push_back(w), more++;
}
void grade(bool knew) {
    if (v.cards.empty()) return; Word w = v.cards[0]; v.cards.erase(v.cards.begin()); auto& m = marks[w.word]; v.shown = false; hush();
    if (knew) { m.box = std::min(m.box + 1, 7); if (v.missed.count(w.word)) m.box = 1; m.due = today() + REST[m.box]; } else { m.box = 0; m.due = today(); v.missed.insert(w.word); v.cards.insert(v.cards.begin() + std::min<size_t>(3, v.cards.size()), w); }
    active(); if (v.cards.empty()) finish(v.n, 0); else { save(); changed(nullptr); }
}
void keepText() { if (!v.pad.unsaved || v.padFile.empty()) return; Str t; SHCreateDirectoryExW(nullptr, v.padFile.substr(0, v.padFile.find_last_of(L'\\')).c_str(), nullptr); for (wchar_t c : v.pad.s) { if (c == L'\n') t += L'\r'; t += c; } if (writeAll(v.padFile, bytes(t))) v.pad.unsaved = false; else tell(L"Chưa lưu được bài viết vào Documents\\TOEIC."), v.pad.touched = clockNow() + 5; }
void quiet() { v.turn++; if (v.phase == TALK) ++micTurn; v.phase = IDLE; hush(); }        // whatever was going on stops here
void turn(int step) { keepText(); v.step = step; v.model = v.mark = false; v.side = 0; if (writing()) { v.padFile = place(step); v.pad.open(wide(readAll(v.padFile))); } else { quiet(); v.padFile.clear(); } }
void lookBack() { for (size_t i = 0; i < tests.size() && i < 8; i++) for (int k = 0; k < 2; k++) v.last[i][k] = lastSat((int)i, !k); }
void show(int tab) { quiet(); keepText(); v.tab = tab; v.writeEnd = 0; v.late = false; v.sum = v.mark = false; marksSeen = 0; toastEnd = 0; if (tab == TEST) { if (!v.running) v.test = -1; lookBack(); if (sitting() && writing()) turn(v.step); return; } turn(0); if (!tab) deal(); }
void browse(int d) { int n = v.n + d; if (n < 1 || n > lessonNow()) return; v.n = n; show(v.tab); }

const wchar_t* KIND(const Str& k) { return k == L"doc" ? L"Đọc to đoạn văn" : k == L"tranh" ? L"Tả tranh" : k == L"hoi" ? L"Trả lời câu hỏi" : k == L"bang" ? L"Trả lời theo bảng thông tin" : k == L"ykien" ? L"Nêu ý kiến" : k == L"cau" ? L"Viết câu theo tranh" : k == L"thu" ? L"Trả lời thư" : L"Viết bài luận"; }
// ---- one answer aloud: the question is heard if it is an interview, then the time to prepare, a tone, and the recording ----
void next();
void talk() {
    const Step& s = asked(); v.phase = TALK; v.until = clockNow() + pace(s.speak); int me = v.turn, n = v.n; bool exam = sitting();
    record(place(v.step), s.speak, [=](int state) {
        bool here = me == v.turn; if (here) v.phase = IDLE; v.dirty = true;
        if (state == 1) { tell(L"Không mở được micro. Kiểm tra Cài đặt > Quyền riêng tư > Micrô.", 7); return; }
        if (exam) { if (here) next(); return; } if (state == 2) { tell(L"Không nghe thấy gì, bạn kiểm tra micro rồi nói to hơn nhé.", 6); return; } if (state == 3) { tell(L"Chưa lưu được bản thu vào Documents\\TOEIC."); return; }
        active(); save(); if (state == 4) { tell(L"Bản thu hơi ngắn nên chưa tính là xong. Bạn thử nói dài hơn nhé.", 5); return; }
        bool all = true; for (size_t i = 0; i < lesson(n).say.size(); i++) all &= exists(answer(home(n), true, (int)i)); if (all) finish(n, 1);
    });
}
void signal() { v.phase = SIGNAL; v.until = clockNow() + .75; beep(); }
void ask() {                                       // the last question on a schedule is heard twice, as in the test
    const Step& s = asked(); v.model = false; if (s.kind != L"hoi" && s.kind != L"bang") { v.phase = PREPARE; v.until = clockNow() + pace(s.prep); return; }
    v.phase = HEAR; v.until = clockNow() + 40; soundKey.clear(); speak(s.kind == L"bang" && s.speak == 30 ? s.ask + L" Now, listen again. " + s.ask : s.ask, 1, L"hoi");
}
void begin() { if (sitting()) return; if (v.phase == PREPARE) { signal(); return; } if (v.phase == TALK) { ++micTurn; return; } if (v.phase) return; quiet(); ask(); }

// ---- a whole test ----
struct Part { int from, to; const wchar_t *name, *how; double secs; };
const Part SAID[]{{0, 1, L"Questions 1-2: Read a text aloud", L"You will read aloud the text on the screen. You have 45 seconds to prepare. Then you have 45 seconds to read the text aloud.", 0},
    {2, 3, L"Questions 3-4: Describe a picture", L"You will describe the picture on the screen in as much detail as you can. You have 45 seconds to prepare your response. Then you have 30 seconds to speak about the picture.", 0},
    {4, 6, L"Questions 5-7: Respond to questions", L"You will answer three questions. After you hear each question, you have 3 seconds to prepare. You have 15 seconds to respond to Questions 5 and 6, and 30 seconds to respond to Question 7.", 0},
    {7, 9, L"Questions 8-10: Respond to questions using information provided", L"You will answer three questions based on the information on the screen. You have 45 seconds to read it before the questions begin. The questions are only heard, not shown. You have 3 seconds to prepare, 15 seconds to respond to Questions 8 and 9, and 30 seconds to respond to Question 10. You will hear Question 10 two times.", 0},
    {10, 10, L"Question 11: Express an opinion", L"You will give your opinion about a topic. Say as much as you can in the time allowed. You have 45 seconds to prepare. Then you have 60 seconds to speak.", 0}};
const Part WROTE[]{{0, 4, L"Questions 1-5: Write a sentence based on a picture", L"You will write ONE sentence about each picture. You must use the two words or phrases given with it. You can change the forms of the words, and you can use them in any order. You can move between the five questions. You have 8 minutes for this part.", 480},
    {5, 5, L"Question 6: Respond to a written request", L"You will read an e-mail and write a response to it. Do everything that is asked below the e-mail. You have 10 minutes.", 600}, {6, 6, L"Question 7: Respond to a written request", L"You will read another e-mail and write a response to it. Do everything that is asked below the e-mail. You have 10 minutes.", 600},
    {7, 7, L"Question 8: Write an opinion essay", L"You will write an essay that states, explains and supports your opinion on an issue. An effective essay usually has at least 300 words. You have 30 minutes to plan, write and revise it.", 1800}};
const Part& part() { if (v.said) { for (auto& p : SAID) if (v.step <= p.to) return p; return SAID[4]; } for (auto& p : WROTE) if (v.step <= p.to) return p; return WROTE[3]; }
void judge(); bool kitReady(); bool judging();
void go() {                                        // the question itself, after the directions
    if (!v.said) { v.phase = TYPING; v.until = clockNow() + (v.left > 0 ? v.left : pace(part().secs)); v.left = 0; turn(v.step); return; }
    if (asked().kind == L"bang" && v.step == 7) { v.phase = STUDY; v.until = clockNow() + pace(45); } else ask();
}
void enter(int step) { keepText(); v.step = step; v.turn++; v.left = 0; if (step == part().from) { v.phase = DIRECTIONS; v.until = clockNow() + pace(25); v.model = false; } else go(); }
void over() { v.running = false; v.phase = IDLE; keepText(); active(); save(); lookBack(); changed(nullptr); turn(0); if (kitReady() && !judging()) { judge(); tell(L"Xong bài thi! Máy đang chấm, mỗi câu mất chừng một phút.", 7); return; } tell(v.said ? L"Xong bài thi Nói! Nghe lại từng câu và so với bài mẫu." : L"Xong bài thi Viết! So với bài mẫu, hoặc chép cả bài nhờ AI chấm.", 7); }
void next() { int s = v.said ? v.step + 1 : v.phase == TYPING && clockNow() >= v.until ? part().to + 1 : v.step + 1; if (s >= (int)steps().size()) over(); else if (!v.said && s <= part().to) turn(s); else enter(s); }
void sit(int test, bool said) { quiet(); SYSTEMTIME t; GetLocalTime(&t); wchar_t b[40]; swprintf(b, 40, L"%04d-%02d-%02d %02dh%02d", t.wYear, t.wMonth, t.wDay, t.wHour, t.wMinute); v.dir = base() + L"\\" + sat(test, said) + b; v.test = test; v.said = said; v.running = true; v.padFile.clear(); enter(0); }
void review(int test, bool said) { quiet(); v.dir = base() + L"\\" + v.last[test][!said]; v.test = test; v.said = said; v.running = false; turn(0); }
void pause() { if (!sitting() || !v.phase) return; keepText(); if (v.phase == TYPING) v.left = std::max(1., v.until - clockNow()); quiet(); }
void resume() { if (v.left > 0 || v.step != part().from) go(); else enter(v.step); }
void leaveTest() { pause(); v.running = false; v.test = -1; v.padFile.clear(); lookBack(); }

// ---- marks: worked out by cham.py on this PC, read from the file it writes beside the answers ----
struct Slip { Str wrong, right, why; };
struct Scored { float score = 0; int top = 3, pron = 0, tone = 0; Str comment, better, said; std::vector<Slip> slips; };
struct Marks { Str state, note; int at = 0, of = 0, total = -1, level = 0; std::map<int, Scored> of1; } marked;
Str kit() { static Str s = [] { PWSTR p = nullptr; SHGetKnownFolderPath(FOLDERID_LocalAppData, 0, nullptr, &p); Str s = Str(p ? p : L".") + L"\\MacUI-cham\\"; CoTaskMemFree(p); return s; }(); return s; }
bool kitReady() { return exists(kit() + L"xong.txt"); }
bool judging() { HANDLE m = OpenMutexW(SYNCHRONIZE, FALSE, L"MacUI-cham"); if (m) CloseHandle(m); return m; }
Str python() {                                     // the one the widgets run on
    Str near_ = folder + L"..\\Python\\pythonw.exe"; if (exists(near_)) return near_;
    std::string b = readAll(folder + L"..\\..\\Panel\\Panel.ini"); Str t = b.size() > 1 && (unsigned char)b[0] == 0xff ? Str((const wchar_t*)(b.data() + 2), (b.size() - 2) / 2) : wide(b); size_t i = t.find(L"Program=\""), j = i == Str::npos ? i : t.find(L'"', i + 9); return j == Str::npos ? L"" : t.substr(i + 9, j - i - 9);
}
bool cham(const Str& args) {
    Str p = python(); if (p.empty() || !exists(folder + L"cham.py")) { tell(L"Không thấy phần chấm điểm trong bộ giao diện."); return false; }
    Str c = L"\"" + p + L"\" \"" + folder + L"cham.py\" " + args; STARTUPINFOW s{sizeof s}; PROCESS_INFORMATION i{}; if (!CreateProcessW(nullptr, c.data(), nullptr, nullptr, FALSE, CREATE_NO_WINDOW | BELOW_NORMAL_PRIORITY_CLASS, nullptr, nullptr, &s, &i)) { tell(L"Không chạy được phần chấm điểm."); return false; } CloseHandle(i.hThread); CloseHandle(i.hProcess); return true;
}
Str marksFile() { return (testing() ? v.dir : home(v.n)) + (saying() ? L"\\diem-noi.txt" : L"\\diem-viet.txt"); }
bool readMarks() {                                 // whether they are new
    std::string raw = (saying() || writing()) ? readAll(marksFile()) : ""; marksSeen = clockNow(); if (raw == marksRaw) return false; marksRaw = raw; marked = {};
    for (auto& l : split(wide(raw), L"\n")) {
        std::vector<Str> p; for (size_t a = 0, b;; a = b + 1) { b = l.find(L'\t', a); p.push_back(l.substr(a, b == Str::npos ? b : b - a)); if (b == Str::npos) break; } auto n = [&](size_t i) { return i < p.size() ? _wtoi(p[i].c_str()) : 0; }; auto s = [&](size_t i) { return i < p.size() ? p[i] : Str(); };
        if (p[0] == L"chay" || p[0] == L"xong") marked.state = p[0], marked.at = n(1), marked.of = n(2); if (p[0] == L"hong") marked.state = p[0], marked.note = s(1); if (p[0] == L"tong") marked.total = n(1), marked.level = n(2);
        if (p[0] == L"cau") { auto& m = marked.of1[n(1) - 1]; m.score = (float)_wtof(s(2).c_str()); m.top = std::max(1, n(3)); m.comment = s(4); m.better = s(5); m.said = s(6); if (auto t = split(s(7), L","); t.size() == 2) m.pron = _wtoi(t[0].c_str()), m.tone = _wtoi(t[1].c_str()); }
        if (p[0] == L"loi" && p.size() > 4) marked.of1[n(1) - 1].slips.push_back({p[2], p[3], p[4]});
    }
    return true;
}
bool answered() { for (size_t i = 0; i < steps().size(); i++) if (exists(place((int)i))) return true; return false; }
void judge() {
    if (judging()) { tell(L"Máy đang chấm một bài khác, bạn chờ chút nhé."); return; } keepText(); if (!answered()) { tell(L"Bạn làm bài trước đã nhé."); return; }
    Str f = marksFile(); DeleteFileW(f.c_str()); v.mark = v.sum = false; if (cham(L"\"" + f.substr(0, f.find_last_of(L'\\')) + L"\" " + (saying() ? L"noi" : L"viet"))) { v.asked = clockNow(); readMarks(); }
}
const wchar_t* SAYS[]{L"Bỏ trống nhiều câu, hoặc chưa hiểu đề.", L"Chưa nêu được ý kiến. Trả lời câu hỏi đơn giản còn khó hiểu.", L"Nêu được ý kiến nhưng chưa có lý do. Vốn từ và ngữ pháp còn thiếu.", L"Trả lời được ít, câu ngắn, ngập ngừng nhiều.", L"Trả lời được câu hỏi thông thường, nêu ý kiến còn hạn chế.", L"Trả lời đúng ý, nhưng lý do và giải thích đôi lúc chưa rõ.", L"Nói liền mạch, nêu ý kiến tốt, còn vài lỗi nhỏ.", L"Nói mạch lạc, rất dễ hiểu, ngữ pháp và từ vựng chính xác."};
const wchar_t* PUTS[]{L"Bỏ trống nhiều phần, hoặc chưa hiểu đề.", L"Viết được rất ít, câu còn sai nhiều.", L"Viết được vài câu đúng, ý còn rời rạc.", L"Truyền đạt được một phần, thiếu thông tin và nhiều lỗi.", L"Viết thông tin đơn giản tạm ổn, bài luận chưa thuyết phục.", L"Đạt một phần yêu cầu, thiếu chi tiết và liên kết.", L"Thư từ tốt, bài luận có ý nhưng chưa phát triển đủ.", L"Viết tốt, có tổ chức, còn vài lỗi nhỏ.", L"Viết tự nhiên, chính xác, lập luận chặt chẽ."};
Str points(float s) { wchar_t b[20]; swprintf(b, 20, s == std::floor(s) ? L"%.0f" : L"%.1f", s); return b; }
Col grade(float part) { return part >= .8f ? GREEN : part >= .5f ? rgb(0xe08600) : RED; }
void markButton() {                                // at the top right of what can be marked
    R r{W - 282, 17, 212, 32}; bool busy = marked.state == L"chay" && (judging() || clockNow() - v.asked < 6);
    if (v.fetching) { Str s = wide(readAll(kit() + L"cai.txt")); button(r, s.empty() ? L"Đang chuẩn bị tải…" : trim(s), 0, 0, [] {}); }
    else if (!answered()) { int run = streak(); if (run) g.text(L"🔥 " + num(run) + L" ngày liền", {W - 260, 16, 190, 34}, 14, 600, pen(.85f), "r"); }
    else if (!kitReady()) button(r, L"Cài bộ chấm điểm", L'\xE896', 1, [] { if (cham(L"--cai")) v.fetching = true, tell(L"Đang tải bộ chấm, khoảng 6 GB. Bạn cứ dùng máy bình thường.", 7); });
    else if (busy || (v.asked && clockNow() - v.asked < 6 && marked.state.empty())) button(r, marked.of ? L"Đang chấm câu " + num(std::min(marked.at + 1, marked.of)) + L"/" + num(marked.of) : Str(L"Đang chấm…"), L'\xE916', 0, [] {});
    else if (marked.total >= 0) button(r, v.sum ? L"Xem từng câu" : L"Khoảng " + num(marked.total) + L"/200 điểm", v.sum ? 0 : L'\xE734', 1, [] { v.sum = !v.sum; v.mark = false; v.side = 0; });
    else button(r, marked.state == L"xong" ? L"Chấm lại" : L"Chấm điểm", L'\xE73E', marked.state == L"xong" ? 0 : 1, judge);
}
void markView(R r) {                               // how one answer was marked
    auto i = marked.of1.find(v.step); if (i == marked.of1.end()) return; const Scored& m = i->second; g.dc->PushAxisAlignedClip(r.d(), D2D1_ANTIALIAS_MODE_ALIASED); float y = r.y - v.side, top = y, w = r.w - 16;
    Str s = points(m.score) + L"/" + num(m.top); Col c = grade(m.score / m.top); float k = across(s, 26, 700); g.rect({r.x, y, k + 28, 42}, 14, c); g.text(s, {r.x, y - 1, k + 28, 42}, 26, 700, white(), "c"); if (m.pron) { g.text(L"Phát âm " + num(m.pron) + L"/3", {r.x + k + 42, y, 260, 21}, 14.5f, 600, pen(.9f)); g.text(L"Ngữ điệu và trọng âm " + num(m.tone) + L"/3", {r.x + k + 42, y + 21, 260, 21}, 14.5f, 600, pen(.9f)); } y += 52;
    y += para(m.comment, r.x, y, w, 15.5f, 500, pen(.95f)) + 14; auto head = [&](const wchar_t* t) { g.text(t, {r.x, y, w, 20}, 13.5f, 700, BLUE); y += 23; };
    if (!m.slips.empty()) { head(m.pron ? L"Từ cần đọc rõ" : m.score >= m.top ? L"Có thể hay hơn" : L"Lỗi cần sửa"); for (auto& e : m.slips) { y += para(L"✕ " + e.wrong, r.x, y, w, 15, 400, RED) + 1; y += para(L"✓ " + e.right, r.x, y, w, 15, 600, GREEN) + 1; y += para(e.why, r.x + 17, y, w - 17, 13.5f, 400, pen(.7f)) + 9; } y += 4; }
    if (!m.said.empty()) { head(L"Máy nghe bạn nói"); y += para(m.said, r.x, y, w, 14.5f, 400, pen(.8f)) + 14; } if (!m.better.empty()) { head(L"Câu của bạn, viết lại cho hay hơn"); y += para(m.better, r.x, y, w, 15, 400, pen(.95f)) + 8; }
    v.sideMost = std::max(0.f, y - top - r.h); g.dc->PopAxisAlignedClip(); if (v.sideMost > 0) { float k = r.h / (r.h + v.sideMost), b = r.h * k; g.rect({r.x + r.w - 4, r.y + (r.h - b) * (v.side / v.sideMost), 3.5f, b}, 1.75f, pen(.28f)); }
}
void sumPage() {                                   // the whole test at a glance
    bool say = v.said; int most = say ? 8 : 9; R c{28, 116, 250, 460}; g.rect(c, 22, pale() ? white(.55f) : white(.07f)); g.text(say ? L"TOEIC Speaking" : L"TOEIC Writing", {c.x, c.y + 22, c.w, 24}, 15, 600, pen(.7f), "c"); float cx = c.x + c.w / 2, cy = c.y + 150; Col k = grade(marked.total / 200.f); g.ring(cx, cy, 78, 11, 0, 1, pen(.10f)); g.ring(cx, cy, 78, 11, 0, std::max(.004f, marked.total / 200.f), k); g.text(num(marked.total), {c.x, cy - 40, c.w, 56}, 46, 700, pen(), "c"); g.text(L"trên 200", {c.x, cy + 18, c.w, 22}, 14, 400, pen(.6f), "c");
    g.text(L"Cấp " + num(marked.level) + L" trên " + num(most), {c.x, c.y + 252, c.w, 28}, 19, 700, pen(), "c"); auto l = lay((say ? SAYS : PUTS)[std::clamp(marked.level, 1, most) - 1], c.w - 40, 14.5f, 400); l->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_CENTER); g.dc->DrawTextLayout({c.x + 20, c.y + 284}, l.get(), g.ink(pen(.85f))); auto e = lay(L"Điểm ước lượng theo thang chấm ETS công bố, có thể lệch so với điểm thi thật.", c.w - 40, 12.5f, 400); e->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_CENTER); g.dc->DrawTextLayout({c.x + 20, c.y + c.h - 62}, e.get(), g.ink(pen(.55f)));
    size_t n = steps().size(); float x = c.x + c.w + 16, w = W - 28 - x, h = 460.f / n; for (size_t i = 0; i < n; i++) { R r{x, 116 + i * h, w, h - 5}; auto m = marked.of1.find((int)i); g.rect(r, 11, pen(over(r) ? .11f : .055f)); g.text(L"Câu " + num(i + 1), {r.x + 14, r.y, 62, r.h}, 14, 700, pen()); g.text(KIND(steps()[i].kind), {r.x + 74, r.y, 190, r.h}, 13.5f, 400, pen(.75f)); if (m != marked.of1.end()) { float part = m->second.score / m->second.top; R b{r.x + 268, r.y + r.h / 2 - 4, r.w - 268 - 62, 8}; g.rect(b, 4, pen(.10f)); if (part > 0) g.rect({b.x, b.y, std::max(8.f, b.w * part), 8}, 4, grade(part)); g.text(points(m->second.score) + L"/" + num(m->second.top), {r.x + r.w - 56, r.y, 44, r.h}, 14.5f, 700, pen(), "r"); } hit(r, [i] { v.sum = false; turn((int)i); v.mark = true; }); }
    button({28, 588, 150, 38}, L"Chấm lại", L'\xE72C', 0, judge); g.text(L"Bấm vào một câu để xem nhận xét và chỗ cần sửa", {200, 588, W - 228, 38}, 13.5f, 400, pen(.6f), "r");
}

void wordsPage() {
    if (v.cards.empty()) {
        auto& l = lesson(v.n).words; g.text(L"Xong phần từ vựng hôm nay", {0, 122, W, 28}, 19, 700, pen(), "c"); g.text(L"Từ sẽ tự quay lại sau 1, 2, 4, 7, 15 rồi 30 ngày để bạn nhớ lâu.", {0, 150, W, 22}, 14, 400, pen(.62f), "c");
        for (size_t i = 0; i < l.size() && i < 8; i++) { R r{28 + (i % 2) * 366.f, 188 + (i / 2) * 104.f, 358, 94}; g.rect(r, 18, pen(.055f)); g.text(l[i].word, {r.x + 18, r.y + 10, 270, 28}, 19, 700, pen()); g.text(l[i].ipa, {r.x + 18, r.y + 37, 270, 20}, 13.5f, 400, pen(.6f)); g.text(l[i].vi, {r.x + 18, r.y + 60, 322, 22}, 14, 500, pen(.85f)); ear(r.x + r.w - 32, r.y + 30, 17, l[i].word, 1, L"w" + l[i].word); }
        button({W / 2 - 190, 570, 180, 42}, L"Ôn lại 6 từ này", L'\xE72C', 0, [] { v.cards = lesson(v.n).words; v.missed.clear(); v.shown = false; }); button({W / 2 + 10, 570, 180, 42}, L"Sang bài nói", L'\xE720', 1, [] { show(SAY); }); return;
    }
    const Word& w = v.cards[0]; bool old = true; for (auto& x : lesson(v.n).words) if (x.word == w.word) old = false;
    g.text(L"Còn " + num(v.cards.size()) + L" từ", {30, 118, 300, 24}, 14, 600, pen(.7f)); g.text(old ? L"Từ cũ, ôn lại" : L"Từ của bài này", {W - 330, 118, 300, 24}, 14, 400, pen(.6f), "r");
    R c{28, 150, W - 56, 384}; g.rect(c, 26, pale() ? white(.55f) : white(.07f)); g.dc->DrawRoundedRectangle({c.d(), 26, 26}, g.ink(pen(.10f)), 1); if (!v.shown) hit(c, [] { v.shown = true; });
    float y = v.shown ? 172 : 238; g.text(w.word, {c.x, y, c.w, 54}, 40, 700, pen(), "c"); g.text(w.ipa + L"   " + kindVi(w.kind), {c.x, y + 56, c.w, 26}, 16.5f, 400, pen(.62f), "c"); ear(W / 2 - 46, y + 112, 21, w.word, 1, L"w" + w.word); { Str key = L"s" + w.word, word = w.word; bool on = sounding(key); button({W / 2 - 14, y + 91, 86, 42}, on ? L"Dừng" : L"Chậm", 0, on ? 1 : 0, [=] { speak(word, .6f, key); }); }
    if (!v.shown) { g.text(L"Thử nhớ nghĩa trước, rồi bấm vào thẻ", {c.x, 480, c.w, 24}, 14, 400, pen(.5f), "c"); button({W / 2 - 100, 554, 200, 46}, L"Xem nghĩa", 0, 1, [] { v.shown = true; }); g.text(L"Phím cách: lật thẻ", {0, 603, W, 20}, 12, 400, pen(.45f), "c"); return; }
    g.text(w.vi, {c.x + 20, 326, c.w - 40, 34}, 23, 700, BLUE, "c"); g.line(c.x + 60, 374, c.x + c.w - 60, 374, 1, pen(.10f)); float t = para(w.example, c.x + 40, 392, c.w - 130, 18.5f, 600, pen()); para(w.exampleVi, c.x + 40, 392 + t + 8, c.w - 130, 15.5f, 400, pen(.66f)); ear(c.x + c.w - 52, 418, 20, w.example, .9f, L"e" + w.word);
    button({W / 2 - 210, 554, 200, 46}, L"Chưa nhớ", L'\xE72C', 0, [] { grade(false); }); button({W / 2 + 10, 554, 200, 46}, L"Nhớ rồi", L'\xE73E', 2, [] { grade(true); }); g.text(L"Phím 1: chưa nhớ    Phím 2: nhớ rồi", {0, 603, W, 20}, 12, 400, pen(.45f), "c");
}
// The questions of one part, or of a whole test, to go between.
void chips(float x, float y, float room) {
    size_t n = steps().size(); bool many = n > 5; float w = std::min(84.f, (room + 6) / n - 6);
    for (size_t i = 0; i < n; i++) { R r{x + i * (w + (many ? 6 : 8)), y, w, 32}; bool on = (int)i == v.step, ok = exists(place((int)i)); g.rect(r, 16, on ? BLUE : pen(over(r) ? .14f : .07f)); g.text(many ? num(i + 1) : L"Câu " + num(i + 1) + (ok ? L"  ✓" : L""), r, 13.5f, 600, on ? white() : pen(many && !ok ? .4f : .85f), "c"); hit(r, [i] { if ((int)i != v.step) turn((int)i); }); }
}
const wchar_t* TIMES(const Str& k) { return k == L"doc" ? L"Dạng câu 1-2 · chuẩn bị 45 giây, đọc 45 giây" : k == L"tranh" ? L"Dạng câu 3-4 · chuẩn bị 45 giây, nói 30 giây" : k == L"hoi" ? L"Dạng câu 5-7 · nói 15, 15 rồi 30 giây" : k == L"bang" ? L"Dạng câu 8-10 · nghe câu hỏi, nói 15, 15 rồi 30 giây" : k == L"ykien" ? L"Dạng câu 11 · chuẩn bị 45 giây, nói 60 giây" : k == L"cau" ? L"Dạng câu 1-5 · 5 câu trong 8 phút" : k == L"thu" ? L"Dạng câu 6-7 · 10 phút mỗi thư" : L"Dạng câu 8 · 30 phút, từ 300 từ"; }
float table(const Board& b, float x, float y, float w) {       // how tall it is
    size_t cols = 0; for (auto& r : b.rows) cols = std::max(cols, r.size()); std::vector<float> wide(cols, 0); for (auto& r : b.rows) for (size_t i = 0; i < r.size(); i++) wide[i] = std::max(wide[i], across(r[i], 14.5f, 400) + 26);
    float all = 0; for (float k : wide) all += k; if (cols) for (float& k : wide) k *= (w - 24) / all; float h = 62 + b.rows.size() * 27.f + 8; g.rect({x, y, w, h}, 16, pale() ? white(.72f) : white(.08f)); g.dc->DrawRoundedRectangle({{x, y, x + w, y + h}, 16, 16}, g.ink(pen(.12f)), 1);
    g.text(b.title, {x, y + 8, w, 26}, 17, 700, pen(), "c"); g.text(b.sub, {x, y + 32, w, 22}, 14, 400, pen(.7f), "c"); float t = y + 60;
    for (auto& r : b.rows) { g.line(x + 14, t, x + w - 14, t, .8f, pen(.12f)); float a = x + 14; for (size_t i = 0; i < r.size(); i++) { g.text(r[i], {a, t, wide[i] - 8, 27}, 14.5f, i ? 400 : 600, pen(.94f)); a += wide[i]; } t += 27; } return h;
}
Str stamp(double s) { int k = (int)std::ceil(std::max(0., s)); wchar_t b[20]; swprintf(b, 20, L"%d:%02d", k / 60, k % 60); return b; }
void sayPage() {
    const bool shown = v.mark && marked.of1.count(v.step); const Step& s = asked(); bool exam = sitting(), many = testing(), read = s.kind == L"doc", ask = s.kind == L"hoi", board = s.kind == L"bang", pic = s.kind == L"tranh"; double t = clockNow(); float y = 154;
    if (many) { if (exam) { g.text(L"Question " + num(v.step + 1) + L" of 11", {30, 116, 300, 28}, 18, 700, pen()); g.text(part().name + 0, {330, 116, W - 360, 28}, 13.5f, 400, pen(.6f), "r"); } else chips(28, 114, W - 56); }
    else { g.text(KIND(s.kind), {30, 116, 340, 28}, 18, 700, pen()); g.text(TIMES(s.kind), {330, 116, W - 360, 28}, 13.5f, 400, pen(.6f), "r"); }
    if (shown) { if ((ask || board) && !many) { chips(30, y, 400); y += 44; } markView({30, y, W - 60, 498 - y}); }
    else {
    if ((ask || board) && !v.model) y += para(s.note, 30, y, W - 60, 15, 400, pen(.75f)) + 10; if ((ask || board) && !many) { chips(30, y, 400); y += 44; }
    auto box = [&](const Str& what, float size, int weight) { auto l = lay(what, W - 100, size, weight); float h = high(l.get()) + 32; g.rect({28, y, W - 56, h}, 20, pale() ? white(.55f) : white(.07f)); g.dc->DrawTextLayout({50, y + 16}, l.get(), g.ink(pen())); y += h + 12; };
    if (pic) { picture(s.pic, v.model ? R{28, y, 420, 280} : R{(W - 498) / 2, y, 498, 332}); if (v.model) { g.text(L"Bài mẫu", {466, y - 2, 200, 22}, 13.5f, 700, BLUE); para(s.model, 466, y + 22, W - 466 - 30, 15, 400, pen(.9f)); } }
    else if (board) { if (!v.model) { table(*s.board, 28, y, W - 56); if (mute && v.phase && v.phase != STUDY) g.text(s.ask, {30, 452, W - 60, 40}, 14, 600, pen(), "c"); } else box(s.ask, 17, 600); }
    else box(s.ask, read ? 19.5f : 18, read ? 400 : 600);
    if (read && !many) para(L"Mẹo: " + s.note, 34, y, W - 68, 14, 400, pen(.68f)); else if (v.model && !pic && !read) { g.text(L"Bài mẫu", {34, y, 200, 22}, 13.5f, 700, BLUE); para(s.model, 34, y + 24, W - 68, 15.5f, 400, pen(.88f)); }
    }
    float cx = W / 2, cy = 540; int p = v.phase; bool prep = p == PREPARE || p == STUDY, live = p == TALK, hear = p == HEAR || p == SIGNAL; double left = std::max(0., v.until - t), all = pace(p == STUDY ? 45 : prep ? s.prep + (p == PREPARE && mute && (ask || board) ? 6 : 0) : s.speak); R b{cx - 36, cy - 36, 72, 72};
    if (live) g.dot(cx, cy, 38 + 26 * std::min(1.f, std::sqrt(micLevel.load()) * 1.2f), thin(RED, .16f));
    if (!many || exam) {
        g.dot(cx, cy, 31, prep || hear || (exam && !live) ? pen(.10f) : thin(RED, over(b) && !exam ? .85f : 1)); g.ring(cx, cy, 37, 4, 0, 1, pen(.12f)); if (prep || live) g.ring(cx, cy, 37, 4, 0, (float)(left / all), live ? RED : BLUE);
        if (prep) g.text(num((int)std::ceil(left)), {cx - 30, cy - 18, 60, 36}, 24, 700, pen(), "c"); else if (hear) g.icon(L'\xE767', cx, cy, 24, BLUE); else if (live) { if (exam) g.text(num((int)std::ceil(left)), {cx - 30, cy - 18, 60, 36}, 24, 700, white(), "c"); else g.rect({cx - 9, cy - 9, 18, 18}, 4, white()); } else g.icon(L'\xE720', cx, cy, 24, exam ? pen(.5f) : white());
        if (!exam) hit(b, begin); Str hint = p == STUDY ? L"Đọc bảng thông tin" : p == HEAR ? L"Nghe câu hỏi" : p == SIGNAL ? L"Nói sau tiếng bíp" : prep ? (exam ? L"Đang chuẩn bị" : L"Đang chuẩn bị, bấm để nói luôn") : live ? (exam ? Str(L"Đang thu, hãy nói") : L"Đang thu, còn " + num((int)std::ceil(left)) + L" giây · bấm để dừng") : exists(place(v.step)) ? L"Bấm để thu lại" : L"Bấm để bắt đầu"; g.text(hint, {cx - 170, 590, 340, 24}, 14, 600, pen(.8f), "c");
    }
    if (exam) { button({W - 178, 590, 150, 36}, L"Dừng bài thi", 0, 0, leaveTest); return; }
    if (p) return; bool mine = exists(place(v.step)); Str path = place(v.step), me = L"m" + path, sample = L"x" + path;
    button({30, cy - 21, 132, 42}, sounding(sample) ? L"Dừng" : L"Nghe mẫu", sounding(sample) ? L'\xE71A' : L'\xE767', 0, [=, m = s.model] { speak(m, .92f, sample); }); if (!read) button({170, cy - 21, 138, 42}, v.model ? L"Ẩn bài mẫu" : L"Xem bài mẫu", 0, 0, [] { v.model = !v.model; v.mark = false; });
    if (marked.of1.count(v.step)) button({W / 2 + 52, cy - 21, 112, 42}, shown ? L"Xem đề" : L"Xem điểm", 0, shown ? 0 : 2, [] { v.mark = !v.mark; v.model = false; v.side = 0; });
    if (mine) button({W - 220, cy - 21, 190, 42}, sounding(me) ? L"Dừng" : L"Nghe lại bài của bạn", sounding(me) ? L'\xE71A' : L'\xE768', many ? 1 : 0, [=] { replay(path, me); }); else if (many) g.text(L"Câu này chưa có bản thu", {W - 230, cy - 21, 200, 42}, 14, 400, pen(.55f), "r");
}
void done() {
    if (sitting()) { next(); return; } const Step& s = asked(); int need = s.kind == L"cau" ? 3 : s.kind == L"thu" ? 25 : 50, have = count(v.pad.s); if (have < need) { tell(L"Viết thêm chút nữa nhé, ít nhất " + num(need) + L" từ."); return; } v.pad.unsaved = true; keepText(); if (testing()) { tell(L"Đã lưu."); return; }
    for (size_t i = 0; i < steps().size(); i++) if (count(wide(readAll(place((int)i)))) < need) { active(); save(); turn((int)i); return; }
    v.writeEnd = 0; finish(v.n, 2); v.model = true; v.side = 0; tell(L"Xong bài viết! So với bài mẫu bên trái, hoặc chép nhờ AI chấm.", 6);
}
void forReview() {                                 // for the user to paste wherever they like; nothing is sent from here
    keepText(); auto one = [](const Step& s, const Str& mine) { return (s.pic.empty() ? L"\nĐề bài: " + s.ask : L"\nĐề bài: viết một câu theo tranh. Tranh có nội dung như câu: \"" + s.model + L"\"") + (s.words.empty() ? L"" : L"\nHai từ phải dùng: " + s.words) + (s.note.empty() ? L"" : L"\nYêu cầu: " + s.note) + L"\nBài làm của tôi:\n" + (mine.empty() ? Str(L"(bỏ trống)") : mine) + L"\n"; };
    Str t = L"Bạn là giáo viên chấm TOEIC Writing. Hãy chấm bài dưới đây theo thang của đề thật (câu 1-5: 0-3 điểm, câu 6-7: 0-4, câu 8: 0-5): cho điểm từng câu, nhận xét ngắn, sửa từng lỗi ngữ pháp và từ vựng (giải thích bằng tiếng Việt), gợi ý cách viết tự nhiên hơn.\n", r; int words = 0;
    if (testing()) for (size_t i = 0; i < steps().size(); i++) { Str a = trim(wide(readAll(place((int)i)))); words += count(a); t += L"\n--- Câu " + num(i + 1) + L" ---" + one(steps()[i], a); } else { words = count(v.pad.s); t += one(asked(), v.pad.s); }
    if (!words) { tell(L"Bạn viết bài trước đã nhé."); return; } for (wchar_t c : t) { if (c == L'\r') continue; if (c == L'\n') r += L'\r'; r += c; } if (OpenClipboard(nullptr)) { Pad::toClip(r); CloseClipboard(); tell(testing() ? L"Đã chép cả bài thi. Dán vào ChatGPT hoặc Claude để được chấm." : L"Đã chép đề và bài làm. Dán vào ChatGPT hoặc Claude để được chấm.", 6); }
}
void writePage() {
    const Step& s = asked(); bool exam = sitting(), many = testing(), cau = s.kind == L"cau", mail = s.kind == L"thu"; double t = clockNow(); const float x = 28, y0 = 154, w = cau ? 372 : 330, h = 392, px = x + w + 18;
    if (many) { if (exam) { g.text(L"Question " + num(v.step + 1) + L" of 8", {30, 116, 300, 28}, 18, 700, pen()); double left = v.until - t; g.text(stamp(left), {W - 130, 114, 100, 30}, 20, 700, left < 60 ? RED : pen(), "r"); } else chips(28, 114, 500); }
    else { g.text(KIND(s.kind), {30, 116, 340, 28}, 18, 700, pen()); g.text(TIMES(s.kind), {330, 116, W - 360, 28}, 13.5f, 400, pen(.6f), "r"); }
    float vy = y0; if (!exam) { const bool m3 = marked.of1.count(v.step); const int tabs = m3 ? 3 : 2, at = v.mark && m3 ? 2 : v.model ? 1 : 0; for (int i = 0; i < tabs; i++) { R r{x + i * w / tabs, y0, w / tabs, 32}; bool on = at == i; if (!i) g.rect({x, y0, w, 32}, 16, pen(.08f)); if (on) g.rect({r.x + 2, r.y + 2, r.w - 4, r.h - 4}, 14, pale() ? white(.95f) : white(.24f)); g.text(i == 2 ? L"Điểm" : i ? L"Bài mẫu" : L"Đề bài", r, 13.5f, on ? 700 : 400, pen(on ? 1 : .75f), "c"); hit(r, [i] { v.model = i == 1; v.mark = i == 2; v.side = 0; }); } vy += 44; }
    const bool shown = !exam && v.mark && marked.of1.count(v.step); if (shown) markView({x + 2, vy, w, y0 + h - vy}); else {
    if (cau) { picture(s.pic, {x, vy, w, w / 1.5f}); vy += w / 1.5f + 12; float a = x; if (!v.model) for (auto& k : split(s.words, L",")) { bool ok = !exam && uses(v.pad.s, k); float q = across(k, 15, 600) + (ok ? 48 : 30); g.rect({a, vy, q, 34}, 17, ok ? GREEN : pen(.10f)); g.text(k + (ok ? L"  ✓" : L""), {a, vy - 1, q, 34}, 15, 600, ok ? white() : pen(), "c"); a += q + 8; } }
    if (!cau || v.model) { R view{x, vy, w, y0 + h - vy}; g.dc->PushAxisAlignedClip(view.d(), D2D1_ANTIALIAS_MODE_ALIASED); float y = view.y - v.side; const float top = y; if (v.model) y += para(s.model, x + 4, y, w - 14, 15, 400, pen(.92f)); else { y += para(s.ask, x + 4, y, w - 14, mail ? 15 : 16, mail ? 400 : 600, pen()) + 12; if (!s.note.empty()) { y += para(mail ? L"Directions" : L"Gợi ý", x + 4, y, w - 14, 13.5f, 700, BLUE) + 2; y += para(s.note, x + 4, y, w - 14, 15, mail ? 600 : 400, pen(.9f)); } }
        v.sideMost = std::max(0.f, y - top - view.h); g.dc->PopAxisAlignedClip(); if (v.sideMost > 0) { float k = view.h / (view.h + v.sideMost), b = view.h * k; g.rect({x + w - 3, view.y + (view.h - b) * (v.side / v.sideMost), 3, b}, 1.5f, pen(.25f)); } } else v.sideMost = 0;
    }
    float top2 = y0; if (cau && !many) { chips(px, y0, W - px - 28); top2 += 44; } v.pad.box = {px, top2, W - px - 28, y0 + h - top2}; v.pad.draw(v.blink || t - v.pad.touched < .5);
    g.text(num(count(v.pad.s)) + L" từ", {px + 2, 552, 90, 26}, 14, 600, pen(.75f)); bool last = v.step + 1 == (int)steps().size();
    if (exam) { button({28, 588, 150, 40}, L"Dừng bài thi", 0, 0, leaveTest); if (v.step && v.step <= 4) button({W - 28 - 290, 588, 120, 40}, L"Câu trước", 0, 0, [] { turn(v.step - 1); }); button({W - 28 - 160, 588, 160, 40}, last ? L"Nộp bài" : L"Câu tiếp theo", last ? L'\xE73E' : L'\xE72A', last ? 2 : 1, done); return; }
    if (!many) { int limit = cau ? 300 : mail ? 600 : 1800; double left = v.writeEnd - t; button({W - 28 - 150, 552, 150, 28}, v.writeEnd ? (left > 0 ? stamp(left) : Str(L"Hết giờ")) : L"Bấm giờ " + num(limit / 60) + L" phút", L'\xE916', 0, [=] { v.writeEnd = v.writeEnd ? 0 : clockNow() + limit; }); }
    if (!kitReady()) button({28, 588, 220, 40}, many ? L"Chép cả bài nhờ AI chấm" : L"Chép nhờ AI chấm", L'\xE8C8', 0, forReview); bool end = many || !cau || last; button({W - 28 - 200, 588, 200, 40}, end ? (many || did[v.n] & 4 ? L"Lưu lại" : L"Hoàn thành") : L"Câu tiếp theo", end ? L'\xE73E' : L'\xE72A', end ? 2 : 1, done); g.text(L"Tự lưu trong Documents\\TOEIC", {256, 588, W - 28 - 200 - 264, 40}, 12, 400, pen(.45f), "c");
}
void testPage() {
    if (testing()) {
        if (v.running && v.phase == DIRECTIONS) { auto& p = part(); g.text(v.said ? L"Speaking Test" : L"Writing Test", {0, 150, W, 26}, 15, 600, BLUE, "c"); auto a = lay(p.name, W - 120, 24, 700); a->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_CENTER); g.dc->DrawTextLayout({60, 186}, a.get(), g.ink(pen())); para(p.how, 110, 200 + high(a.get()) + 12, W - 220, 17, 400, pen(.88f)); button({W / 2 - 110, 500, 220, 46}, L"Bắt đầu phần này", 0, 1, [] { go(); }); g.text(L"Tự bắt đầu sau " + num((int)std::ceil(std::max(0., v.until - clockNow()))) + L" giây", {0, 552, W, 24}, 13.5f, 400, pen(.55f), "c"); button({W - 178, 590, 150, 36}, L"Dừng bài thi", 0, 0, leaveTest); return; }
        if (v.running && !v.phase) { g.text(L"Bài thi đang tạm dừng", {0, 230, W, 34}, 24, 700, pen(), "c"); g.text(tests[v.test].topic + (v.said ? L" · Nói · câu " : L" · Viết · câu ") + num(v.step + 1) + (v.left > 0 ? L" · còn " + stamp(v.left) : L""), {0, 270, W, 26}, 16, 400, pen(.7f), "c"); button({W / 2 - 210, 340, 200, 46}, L"Dừng hẳn", 0, 0, leaveTest); button({W / 2 + 10, 340, 200, 46}, L"Làm tiếp", L'\xE768', 1, resume); return; }
        if (v.sum && marked.total >= 0) { sumPage(); return; } if (v.said) sayPage(); else writePage(); return;
    }
    g.text(L"Thi thử như thật", {30, 114, 400, 30}, 19, 700, pen()); g.text(L"Đúng thứ tự, đúng giờ, không gợi ý", {330, 114, W - 360, 30}, 13.5f, 400, pen(.6f), "r"); if (tests.empty()) { g.text(L"Không thấy đề thi", {0, 300, W, 30}, 16, 600, pen(.6f), "c"); return; }
    for (size_t i = 0; i < tests.size() && i < 4; i++) {
        R r{28, 152 + i * 104.f, W - 56, 94}; g.rect(r, 20, pale() ? white(.5f) : white(.07f)); g.text(tests[i].topic, {r.x + 22, r.y + 14, 170, 30}, 19, 700, pen()); bool any = !v.last[i][0].empty() || !v.last[i][1].empty(); g.text(any ? L"Đã làm" : L"Chưa làm", {r.x + 22, r.y + 46, 170, 24}, 14, 400, pen(.6f));
        for (int k = 0; k < 2; k++) { float x = r.x + 210 + k * 252.f; button({x, r.y + 12, 240, 40}, k ? L"Thi Viết · 60 phút" : L"Thi Nói · 20 phút", k ? L'\xE70F' : L'\xE720', 1, [=] { sit((int)i, !k); }); if (auto& d = v.last[i][k]; !d.empty()) { size_t q = d.find(k ? L" Viết " : L" Nói ") + (k ? 6 : 5); Str day = d.size() >= q + 16 ? d.substr(q + 8, 2) + L"/" + d.substr(q + 5, 2) + L" lúc " + d.substr(q + 11) : L""; R b{x, r.y + 60, 240, 26}; g.text(L"Xem lại bài " + day, b, 13.5f, 600, over(b) ? thin(BLUE, .7f) : BLUE, "c"); hit(b, [=] { review((int)i, !k); }); } }
    }
    g.text(L"Đề tự soạn theo cấu trúc đề thật. Thi xong, bài được chấm ngay trên máy này, không gửi đi đâu.", {0, 584, W, 24}, 13, 400, pen(.55f), "c");
}

// ---- the widget ----
R pill(int i) { return {11 + i * 85.f, 124, 82, 36}; } const R SPEAKER{314, 44, 34, 34};
const Word& passing() { auto& w = lesson(lessonNow()).words; return w[GetTickCount64() / 30000 % w.size()]; }
void draw(Ink& g, Widget& me, R b) {
    load(); if (book.empty()) { g.text(L"Không thấy file bài học", {0, 74, b.w, 24}, 14, 600, pen(.8f), "c"); return; }
    int n = me.sample ? 1 : lessonNow(), run = me.sample ? 5 : streak(), have = me.sample ? 3 : did[n]; auto& l = lesson(n); const Word& w = me.sample ? l.words[2] : passing();
    g.icon(L'\xE82D', 26, 25, 16, BLUE); g.text(L"TOEIC · Ngày " + num(n), {42, 13, 200, 24}, 14, 700, pen()); if (run) g.text(L"🔥 " + num(run) + L" ngày", {b.w - 130, 13, 114, 24}, 13, 600, pen(.85f), "r");
    float k = across(w.word, 25, 700); g.text(w.word, {17, 41, 290, 36}, 25, 700, pen()); if (k < 185) g.text(w.ipa, {17 + k + 10, 46, 290 - k - 12, 30}, 13.5f, 400, pen(.62f)); g.text(w.vi, {17, 75, 300, 22}, 14.5f, 600, pen(.92f)); g.text(w.example, {17, 97, b.w - 34, 20}, 12, 400, pen(.62f));
    bool on = sounding(L"g" + w.word); g.dot(SPEAKER.x + 17, SPEAKER.y + 17, 17, on ? BLUE : pen(.10f)); g.icon(on ? L'\xE71A' : L'\xE767', SPEAKER.x + 17, SPEAKER.y + 17, 15.5f, on ? white() : pen(.9f));
    const wchar_t* names[]{L"Từ mới", L"Nói", L"Viết", L"Thi thử"}; const wchar_t signs[]{L'\xE8D2', L'\xE720', L'\xE70F', L'\xE916'}; for (int i = 0; i < 4; i++) { R r = pill(i); bool ok = i < 3 && have >> i & 1; g.rect(r, 18, ok ? thin(GREEN, .92f) : i == 3 ? thin(BLUE, .92f) : pale() ? white(.42f) : white(.12f)); Col c = ok || i == 3 ? white() : pen(.92f); float t = across(names[i], 12.5f, 600), a = r.x + (r.w - t - 19) / 2; g.icon(ok ? L'\xE73E' : signs[i], a + 6.5f, r.y + 18, 13, c); g.text(names[i], {a + 19, r.y - 1, t + 6, 36}, 12.5f, 600, c); }
}
void click(Widget& me, float x, float y) {
    if (book.empty()) return;
    if (SPEAKER.has(x, y)) { auto& w = passing(); speak(w.word, .95f, L"g" + w.word); changed(&me); Widget* p = &me; job([p] { for (int i = 0; i < 4; i++) { Sleep(900); later([p] { if (soundEnd && clockNow() > soundEnd && soundKey.rfind(L"g", 0) == 0) soundKey.clear(); if (alive(p)) changed(p); }); } }); return; }
    for (int i = 0; i < 4; i++) if (pill(i).has(x, y)) { learnOpen(i); return; } int m = did[lessonNow()]; learnOpen(!(m & 1) ? 0 : !(m & 2) ? 1 : !(m & 4) ? 2 : 0);
}
void openIt(Widget&) { learnOpen(0); }
}

constinit const Kind learnKind{L"toeic", L"TOEIC mỗi ngày", L"Từ mới, nói, viết, thi thử", L"hoc tieng anh toeic tu vung noi viet thi thu english vocabulary zenlish", 360, 172, 30, draw, click, nullptr, L"Mở bài hôm nay", openIt};
bool learnStart(int tab) { load(); if (book.empty()) return false; v.open = true; v.n = lessonNow(); v.hover = v.press = -1; v.mx = v.my = -1; toastEnd = 0; show(std::clamp(tab, 0, 3)); return true; }
void learnClose() { if (!v.open) return; pause(); keepText(); quiet(); v.open = false; v.padFile.clear(); photos.clear(); changed(nullptr); }
bool learnHeld() { return sitting() && v.phase; }     // in the middle of a test a click beside the panel does not close it
void learnDraw() {
    v.hits.clear(); bool exam = testing(); auto& l = lesson(v.n); int now = lessonNow();
    if (exam) { bool busy = v.running; if (!busy) { R r{24, 18, 30, 30}; g.dot(39, 33, 15, pen(over(r) ? .18f : .09f)); g.icon(L'\xE76B', 38, 33, 12, pen(.9f)); hit(r, leaveTest); } g.text(tests[v.test].topic + (v.said ? L" · Nói" : L" · Viết") + (busy ? L"" : L" · xem lại"), {busy ? 30.f : 66.f, 16, 420, 34}, 20, 700, pen()); }
    else { g.text(L"Ngày " + num(v.n) + L" · " + l.topic, {74, 16, 420, 34}, 20, 700, pen()); for (int d : {-1, 1}) { bool can = d < 0 ? v.n > 1 : v.n < now; R r{d < 0 ? 24.f : 47.f, 21, 23, 24}; if (can && over(r)) g.rect(r, 8, pen(.10f)); g.icon(d < 0 ? L'\xE76B' : L'\xE76C', r.x + 11.5f, r.y + 12, 12, pen(can ? .85f : .2f)); if (can) hit(r, [d] { browse(d); }); } }
    int run = streak(); if (!sitting() && (saying() || writing())) markButton(); else if (run) g.text(L"🔥 " + num(run) + L" ngày liền", {W - 260, 16, 190, 34}, 14, 600, pen(.85f), "r"); R x{W - 54, 18, 30, 30}; g.dot(x.x + 15, x.y + 15, 15, pen(over(x) ? .18f : .09f)); g.icon(L'\xE711', x.x + 15, x.y + 15, 11.5f, pen(.9f)); hit(x, learnLeave);
    const wchar_t* names[]{L"Từ vựng", L"Bài nói", L"Bài viết", L"Thi thử"}; bool lock = learnHeld(); g.rect({28, 62, W - 56, 40}, 20, pen(.08f)); for (int i = 0; i < 4; i++) { float w = (W - 56) / 4; R r{28 + i * w, 62, w, 40}; bool on = i == v.tab, ok = i < 3 && did[v.n] >> i & 1; if (on) g.rect({r.x + 3, r.y + 3, r.w - 6, r.h - 6}, 17, pale() ? white(.95f) : white(.24f)); else if (over(r) && !lock) g.rect({r.x + 3, r.y + 3, r.w - 6, r.h - 6}, 17, pen(.06f)); g.text(names[i], r, 15, on ? 700 : 500, pen(on ? 1 : lock ? .35f : .8f), "c"); if (ok) { float k = across(names[i], 15, 700) / 2 + 16; g.dot(r.x + w / 2 + k, r.y + 20, 8, GREEN); g.icon(L'\xE73E', r.x + w / 2 + k, r.y + 20, 9, white()); } if (!lock) hit(r, [i] { if (i != v.tab) show(i); }); }
    if (!v.tab) wordsPage(); else if (v.tab == SAY) sayPage(); else if (v.tab == WRITE) writePage(); else testPage();
    if (clockNow() < toastEnd) { float k = across(toast, 14, 600) + 44; R r{(W - k) / 2, testing() && saying() ? H - 60 : H - 116, k, 40}; g.rect(r, 20, rgb(0x1d1b22, .94f)); g.text(toast, {r.x, r.y - 1, r.w, 40}, 14, 600, white(), "c"); }
    v.dirty = false;
}
static bool typing() { return writing() && !v.padFile.empty() && !(sitting() && v.phase != TYPING); }
int learnHover() { return v.hover >= 0 ? 0 : typing() && v.press == -3 ? -2 : -1; }
bool learnMouse(UINT m, float x, float y) {
    v.mx = x; v.my = y;
    int i = -1; for (int k = (int)v.hits.size(); k-- > 0;) if (v.hits[k].r.has(x, y)) { i = k; break; }
    bool page = typing() && v.pad.box.has(x, y); auto spot = [&] { return v.pad.hit(x - v.pad.box.x - Pad::EDGE, y - v.pad.box.y - Pad::EDGE + v.pad.top); };
    if (m == WM_MOUSEMOVE) { if (v.pad.dragging && typing()) { v.pad.go(spot(), true); return true; } bool other = i != v.hover; v.hover = i; if (v.press < 0) v.press = page ? -3 : -1; return other; }
    if (m == WM_LBUTTONDOWN) { v.press = i >= 0 ? i : -1; if (page && i < 0) { v.pad.goal = -1; v.pad.go(spot(), GetKeyState(VK_SHIFT) < 0); v.pad.dragging = true; } return true; }
    if (m == WM_LBUTTONUP) { v.pad.dragging = false; int p = v.press; v.press = -1; if (p >= 0 && p == i) { auto f = v.hits[i].act; f(); } return true; } return false;
}
bool learnWheel(float x, float y, float d) { if (!typing() && !v.mark) return false; if (typing() && v.pad.box.has(x, y)) v.pad.top -= d; else v.side = std::clamp(v.side - d, 0.f, v.sideMost); return true; }
bool learnKey(WPARAM k) {
    if (typing() && !v.sum) return v.pad.key(k); if (v.tab == WORDS && !v.cards.empty()) { if (k == VK_SPACE || k == VK_RETURN) { v.shown = !v.shown; return true; } if (v.shown && (k == '1' || k == VK_NUMPAD1)) { grade(false); return true; } if (v.shown && (k == '2' || k == VK_NUMPAD2)) { grade(true); return true; } } if (v.tab == SAY && k == VK_SPACE) { begin(); return true; } return false;
}
bool learnChar(wchar_t c) { if (!typing()) return false; v.pad.type(c); return true; }
bool learnTick() {                                 // whether time alone has changed the picture
    double t = clockNow(); bool again = v.dirty; if (soundEnd && t > soundEnd) { soundKey.clear(); soundEnd = 0; again = true; } static Str heard; if (heard != soundKey) heard = soundKey, again = true; if (toastEnd && t > toastEnd) toastEnd = 0, again = true; static double told = 0; if (toastEnd != told) told = toastEnd, again = true;
    if (int p = v.phase) {
        if (p == HEAR && soundKey.empty()) { v.phase = PREPARE; v.until = t + pace(asked().prep + (mute ? 6 : 0)); again = true; } else if (t >= v.until) { again = true; if (p == PREPARE) signal(); else if (p == SIGNAL) talk(); else if (p == STUDY) ask(); else if (p == DIRECTIONS) go(); else if (p == TYPING) next(); else if (p == HEAR) hush(); }
        if (v.phase == TALK) again = true; int s = (int)((v.until - t) * (v.phase == TYPING || v.phase == DIRECTIONS ? 1 : 4)); if (s != v.second) v.second = s, again = true;
    }
    if (!sitting() && (saying() || writing()) && t - marksSeen > (marked.state == L"chay" || t - v.asked < 8 ? .7 : 4)) { bool before = marked.total >= 0, was = marked.state == L"chay"; if (readMarks()) { again = true; if (was && !before && marked.total >= 0) v.sum = true, v.mark = false; if (marked.state == L"hong") tell(L"Chấm chưa được: " + marked.note, 8); else if (was && marked.state == L"xong" && !testing()) v.mark = true, v.model = false, v.side = 0; } }
    if (v.fetching && t - v.asked > 1) { v.asked = t; again = true; Str s = wide(readAll(kit() + L"cai.txt")); if (kitReady()) v.fetching = false, v.asked = 0, tell(L"Đã cài xong bộ chấm điểm. Bấm Chấm điểm để bắt đầu.", 7); else if (s.rfind(L"Lỗi", 0) == 0) v.fetching = false, v.asked = 0, tell(s, 8); }
    if (typing()) { bool b = std::fmod(t, 1.06) < .53; if (b != v.blink) v.blink = b, again = true; if (v.pad.unsaved && t - v.pad.touched > 1.2) { keepText(); again = true; } if (v.writeEnd && t > v.writeEnd && !v.late) { v.late = true; tell(L"Hết giờ rồi. Bạn cứ viết nốt câu cuối nhé.", 5); again = true; } if (!v.writeEnd) v.late = false; else if ((int)(v.writeEnd - t) != v.second) v.second = (int)(v.writeEnd - t), again = true; }
    return again;
}
