// DiscScope: an audio CD and music player with a 1990s console look.
#define _WIN32_WINNT 0x0601
#define NOMINMAX
#include "audio.h"
#include <commdlg.h>
#include <shellapi.h>
#include <shlobj.h>
#include <shlwapi.h>
#include <mmsystem.h>
#include <random>
#include "visuals.h"
#include "font.h"
#include "version.h"      // written by build.sh from version.txt
#include "update.h"
using std::wstring; using std::string; using std::vector;

const int W = 640, H = 480;
static HWND wnd; static HMENU menu; static Player player; static Visuals vis;
static uint32_t screen[W * H], back[W * H];
static vector<Track> cd, songs; static bool useCd = true, showVis = false, full = false, noDrive = false, scanned = false;
enum Mode { CONTINUE, SHUFFLE, PROGRAM }; static Mode mode = CONTINUE;
static int repeatMode = 0; static bool remaining = false;
static vector<int> order, program; static int orderAt = -1, page = 0, fails = 0;
static int mx = 90, my = 388, pressed = 0, hot = 0; static unsigned tick = 0, noteUntil = 0; static wstring note;
static std::mt19937 rng(GetTickCount());

enum { IDM_SONGS = 100, IDM_FOLDER, IDM_CLEAR, IDM_CD, IDM_LIST, IDM_EXIT, IDM_PLAYER, IDM_VIS, IDM_FULL, IDM_UP, IDM_DOWN, IDM_HELP, IDM_SCENE, IDM_COLOR, IDM_EFFECT, IDM_FASTER, IDM_SLOWER, IDM_UPDATE };
enum { B_NEXT = 1, B_FWD, B_PLAY, B_STOP, B_PAUSE, B_REW, B_PREV, B_CONT, B_SHUF, B_PROG, B_REPEAT, B_TIME, B_EXIT, B_PAGE, B_UPDATE, B_LATER, B_TRACK = 100 };

static vector<Track> &list() { return useCd ? cd : songs; }
static bool updateOpen = false; static wstring updateTitle; static vector<wstring> updateLines;
static int current() { return orderAt >= 0 && orderAt < int(order.size()) ? order[orderAt] : -1; }
static void say(const wstring &s) { note = s; noteUntil = tick + 240; }

// ------------------------------------------------------------- playback
static void rebuild(int keep) {
    order.clear(); int n = int(list().size());
    if (mode == PROGRAM) { for (int i : program) if (i < n) order.push_back(i); }
    else { for (int i = 0; i < n; i++) order.push_back(i); if (mode == SHUFFLE) std::shuffle(order.begin(), order.end(), rng); }
    orderAt = -1; auto f = std::find(order.begin(), order.end(), keep);
    if (keep >= 0 && f != order.end()) { if (mode == SHUFFLE) { std::swap(*order.begin(), *f); orderAt = 0; } else orderAt = int(f - order.begin()); }
}
static void title() {
    int c = current(); wstring s = L"DiscScope"; if (player.loaded && c >= 0) s = list()[c].title + L" - DiscScope"; SetWindowTextW(wnd, s.c_str());
}
static void stop() { player.stop(); orderAt = -1; title(); }
static void playAt(int i) {
    if (order.empty()) return;
    orderAt = i; page = order[i] / 20; player.open(list()[order[i]]); title();
}
static void playTrack(int t) {
    auto f = std::find(order.begin(), order.end(), t); if (f == order.end()) return; fails = 0; playAt(int(f - order.begin()));
}
static void step(int d, bool automatic) {
    int n = int(order.size()); if (!n) return;
    if (orderAt < 0) { if (!automatic) playAt(d > 0 ? 0 : n - 1); return; }
    int i = orderAt + d;
    if (i >= n) {
        if (automatic && !repeatMode) return stop();
        if (mode == SHUFFLE) { int last = order.back(); std::shuffle(order.begin(), order.end(), rng); if (n > 1 && order[0] == last) std::swap(order[0], order[1]); }
        i = 0;
    }
    playAt(i < 0 ? n - 1 : i);
}
static void setMode(Mode m) { int c = current(); mode = m; if (m == PROGRAM) { program.clear(); stop(); } rebuild(c); }
static void useList(bool toCd) { if (useCd == toCd) return; stop(); useCd = toCd; program.clear(); if (mode == PROGRAM) mode = CONTINUE; page = 0; rebuild(-1); }

static void addSongs(vector<wstring> &files) {
    const wchar_t *kinds = L".mp3.wav.flac.ogg.oga.m4a.aac.wma.mp4."; bool cda = false; vector<Track> fresh;
    std::sort(files.begin(), files.end(), [](const wstring &a, const wstring &b) { return StrCmpLogicalW(a.c_str(), b.c_str()) < 0; });
    for (auto &f : files) {
        if (hasExt(f, L".cda.")) cda = true;
        if (!hasExt(f, kinds)) continue;
        Track t; t.path = f; size_t s = f.find_last_of(L"\\/") + 1; t.title = f.substr(s, f.rfind(L'.') - s); fresh.push_back(t);
    }
    if (fresh.empty()) { say(cda ? L"Leave the CD in. It loads by itself." : L"No songs found there."); return; }
    useList(false); int first = int(songs.size());
    for (auto &t : fresh) { t.num = int(songs.size()) + 1; songs.push_back(t); if (mode != PROGRAM) order.push_back(t.num - 1); }
    if (mode == SHUFFLE) std::shuffle(order.begin() + (orderAt + 1), order.end(), rng);
    say(L"Added " + std::to_wstring(fresh.size()) + (fresh.size() == 1 ? L" song" : L" songs"));
    if (!player.loaded && mode != PROGRAM) { fails = 0; if (mode == SHUFFLE) playAt(orderAt + 1); else playTrack(first); }
}
static void walk(const wstring &p, vector<wstring> &out, int depth = 0) {
    DWORD a = GetFileAttributesW(p.c_str()); if (a == INVALID_FILE_ATTRIBUTES) return;
    if (!(a & FILE_ATTRIBUTE_DIRECTORY)) { out.push_back(p); return; }
    if (depth > 12 || (a & FILE_ATTRIBUTE_REPARSE_POINT)) return;
    WIN32_FIND_DATAW f; HANDLE h = FindFirstFileW((p + L"\\*").c_str(), &f); if (h == INVALID_HANDLE_VALUE) return;
    do if (wcscmp(f.cFileName, L".") && wcscmp(f.cFileName, L"..")) walk(p + (p.back() == L'\\' ? L"" : L"\\") + f.cFileName, out, depth + 1); while (FindNextFileW(h, &f));
    FindClose(h);
}
static void pickSongs() {
    static wchar_t buf[65536]; buf[0] = 0; OPENFILENAMEW o = { sizeof o }; o.hwndOwner = wnd; o.lpstrFile = buf; o.nMaxFile = 65536;
    o.lpstrFilter = L"Songs\0*.mp3;*.wav;*.flac;*.ogg;*.oga;*.m4a;*.aac;*.wma;*.mp4\0All files\0*.*\0"; o.lpstrTitle = L"Add songs";
    o.Flags = OFN_EXPLORER | OFN_ALLOWMULTISELECT | OFN_FILEMUSTEXIST | OFN_NOCHANGEDIR;
    if (!GetOpenFileNameW(&o)) { if (CommDlgExtendedError() == FNERR_BUFFERTOOSMALL) say(L"Too many at once. Use Add Folder."); return; }
    vector<wstring> f; wstring dir = buf; wchar_t *p = buf + dir.size() + 1;
    if (!*p) f.push_back(dir); else for (; *p; p += wcslen(p) + 1) f.push_back(dir + (dir.back() == L'\\' ? L"" : L"\\") + p);
    addSongs(f);
}
static void pickFolder() {
    BROWSEINFOW b = {}; b.hwndOwner = wnd; b.lpszTitle = L"Pick a folder of songs"; b.ulFlags = BIF_RETURNONLYFSDIRS | BIF_NEWDIALOGSTYLE;
    LPITEMIDLIST id = SHBrowseForFolderW(&b); if (!id) return;
    wchar_t p[MAX_PATH]; if (SHGetPathFromIDListW(id, p)) { vector<wstring> f; walk(p, f); addSongs(f); } CoTaskMemFree(id);
}
struct DiscNews { vector<Track> tracks; bool noDrive; };
static DWORD WINAPI watchDrives(void *) {
    wstring last = L"?";
    for (;; Sleep(2000)) {
        wstring drives = cdDrives(), key; auto n = new DiscNews; n->noDrive = drives.empty();
        for (wchar_t d : drives) if (readToc(d, n->tracks)) break;
        key = n->noDrive ? L"none" : L""; for (auto &t : n->tracks) key += wstring(1, t.drive) + std::to_wstring(t.start) + L"." + std::to_wstring(t.sectors) + L" ";
        if (key == last) { delete n; continue; }
        last = key; PostMessageW(wnd, MSG_DISC, 0, (LPARAM)n);
    }
}
static void newDisc(DiscNews *n) {
    if (useCd) stop();
    cd = n->tracks; noDrive = n->noDrive; scanned = true; delete n;
    if (!useCd && !player.loaded && !cd.empty()) useList(true);
    if (useCd) { program.clear(); if (mode == PROGRAM) mode = CONTINUE; page = 0; rebuild(-1); if (!cd.empty()) { fails = 0; playAt(0); } }
    else if (!cd.empty()) say(L"CD ready. File > Play the CD");
}

// -------------------------------------------------------------- drawing
static uint32_t rgb(float r, float g, float b) { auto k = [](float v) { return uint32_t(std::max(0.f, std::min(255.f, v))); }; return k(r) << 16 | k(g) << 8 | k(b); }
static void blend(uint32_t *s, int x, int y, Col c, float a) {
    if (x < 0 || y < 0 || x >= W || y >= H || a <= 0) return;
    uint32_t &o = s[y * W + x]; Col q = { float(o >> 16 & 255), float(o >> 8 & 255), float(o & 255) }; q = mix(q, c, std::min(1.f, a)); o = rgb(q.r, q.g, q.b);
}
static void box(uint32_t *s, int x0, int y0, int x1, int y1, Col c, float a) { for (int y = y0; y < y1; y++) for (int x = x0; x < x1; x++) blend(s, x, y, c, a); }
static void frameBox(uint32_t *s, int x0, int y0, int x1, int y1, Col lt, Col dk) { box(s, x0, y0, x1, y0 + 2, lt, .8f); box(s, x0, y0, x0 + 2, y1, lt, .8f); box(s, x0, y1 - 2, x1, y1, dk, .8f); box(s, x1 - 2, y0, x1, y1, dk, .8f); }
static void sphere(uint32_t *s, float cx, float cy, float r, Col c) {
    for (int y = int(cy - r - 1); y <= cy + r + 1; y++) for (int x = int(cx - r - 1); x <= cx + r + 1; x++) {
        float dx = (x - cx) / r, dy = (y - cy) / r, d = sqrtf(dx * dx + dy * dy), a = std::min(1.f, (1 - d) * r + .5f); if (a <= 0) continue;
        float hx = dx + .18f, hy = dy + .16f, l = 1 - sqrtf(hx * hx + hy * hy) / 1.2f; l = std::max(0.f, l); blend(s, x, y, mix(c * (.06f + 1.15f * l), { 255,255,255 }, l * l * l * .10f), a);
    }
}
static void poly(uint32_t *s, const vector<std::pair<float, float>> &p, Col c, float a = 1) {
    float x0 = 1e9f, x1 = -1e9f, y0 = 1e9f, y1 = -1e9f; for (auto &q : p) { x0 = std::min(x0, q.first); x1 = std::max(x1, q.first); y0 = std::min(y0, q.second); y1 = std::max(y1, q.second); }
    for (int y = int(floorf(y0)); y <= y1; y++) for (int x = int(floorf(x0)); x <= x1; x++) {
        int hit = 0; for (int k = 0; k < 4; k++) { float px = x + .25f + (k & 1) * .5f, py = y + .25f + (k >> 1) * .5f; bool in = false; for (size_t i = 0, j = p.size() - 1; i < p.size(); j = i++) if ((p[i].second > py) != (p[j].second > py) && px < (p[j].first - p[i].first) * (py - p[i].second) / (p[j].second - p[i].second) + p[i].first) in = !in; hit += in; }
        blend(s, x, y, c, a * hit / 4);
    }
}
static int textWidth(int f, const wstring &s) { int w = 0; for (wchar_t c : s) w += glyphs[f][(c >= 32 && c < 256 ? c : '?') - 32].adv; return w; }
static void textRaw(int f, int x, int y, const wstring &s, Col c, int lo, int hi) {
    for (wchar_t ch : s) { const Glyph &g = glyphs[f][(ch >= 32 && ch < 256 ? ch : '?') - 32]; for (int j = 0; j < g.h; j++) for (int i = 0; i < g.w; i++) { int px = x + g.x + i; if (px >= lo && px < hi) blend(screen, px, y + g.y + j, c, fontBits[g.off + j * g.w + i] / 255.f); } x += g.adv; }
}
enum { SMALL, NORMAL, BIG, HEAD, EXIT_ }; enum { LEFT_, MID_ };
static void text(int f, int x, int cy, const wstring &s, int align = LEFT_, int lo = 0, int hi = W) {
    if (align == MID_) x -= textWidth(f, s) / 2; int y = cy + (fontCap[f] + 1) / 2;
    textRaw(f, x + 1, y + 2, s, { 14,14,50 }, lo, hi); textRaw(f, x, y, s, { 250,250,250 }, lo, hi);
}
static wstring wide(const char *s) { return wstring(s, s + strlen(s)); }
// Song names with letters the built-in font lacks (Japanese and so on) go through Windows.
static void songName(int x, int cy, const wstring &s, int lo, int hi) {
    bool plain = true; for (wchar_t c : s) if (c < 32 || c > 255 || !glyphs[NORMAL][c - 32].adv) plain = false;
    static wstring cached; static vector<BYTE> mask; static int mw = 0; const int mh = 26; int w = plain ? textWidth(NORMAL, s) : 0;
    if (!plain) {
        if (cached != s) {
            HDC dc = CreateCompatibleDC(0); HFONT f = CreateFontW(-18, 0, 0, 0, FW_BOLD, 0, 0, 0, DEFAULT_CHARSET, 0, 0, ANTIALIASED_QUALITY, 0, L"Segoe UI"); HGDIOBJ of = SelectObject(dc, f); SIZE z; GetTextExtentPoint32W(dc, s.c_str(), int(s.size()), &z); mw = std::max(1, std::min(4000, int(z.cx)));
            BITMAPINFO b = {}; b.bmiHeader = { sizeof(BITMAPINFOHEADER), mw, -mh, 1, 32, BI_RGB }; uint32_t *bits; HBITMAP bm = CreateDIBSection(dc, &b, 0, (void **)&bits, 0, 0); HGDIOBJ ob = SelectObject(dc, bm);
            SetTextColor(dc, 0xffffff); SetBkColor(dc, 0); TextOutW(dc, 0, 0, s.c_str(), int(s.size())); GdiFlush(); mask.resize(mw * mh); for (int i = 0; i < mw * mh; i++) mask[i] = bits[i] >> 8 & 255;
            SelectObject(dc, ob); SelectObject(dc, of); DeleteObject(bm); DeleteObject(f); DeleteDC(dc); cached = s;
        }
        w = mw;
    }
    int room = hi - lo, span = w + 50, off = w > room ? int(tick / 2 % (span + 60)) - 60 : 0; if (off < 0) off = 0;
    for (int k = 0; k < (w > room ? 2 : 1); k++) {
        int px = x - off + k * span; if (plain) text(NORMAL, px, cy, s, LEFT_, lo, hi);
        else for (int j = 0; j < mh; j++) for (int i = 0; i < mw; i++) if (px + i >= lo && px + i < hi) blend(screen, px + i, cy - 13 + j, { 250,250,250 }, mask[j * mw + i] / 255.f);
    }
}

struct Btn { int id, x, y, r; Col c; };
static const Btn balls[] = {
    { B_NEXT,85,82,20,{ 20,165,75 } }, { B_FWD,85,131,20,{ 20,165,75 } }, { B_PLAY,85,182,22,{ 105,105,215 } }, { B_STOP,85,233,20,{ 235,15,15 } },
    { B_PAUSE,85,284,20,{ 215,155,20 } }, { B_REW,85,334,20,{ 205,195,25 } }, { B_PREV,85,385,20,{ 205,195,25 } } };
struct Bar { int id, x0, y0, x1, y1; const wchar_t *s; };
static const Bar bars[] = { { B_CONT,131,316,213,338,L"CONTINUE" }, { B_SHUF,235,316,317,338,L"SHUFFLE" }, { B_PROG,339,316,421,338,L"PROGRAM" }, { B_REPEAT,131,369,213,391,L"REPEAT" }, { B_TIME,235,369,317,391,L"TIME" } };
static const int gx[5] = { 392,434,478,521,563 }, gy[4] = { 143,186,229,272 };
static const Col gridCol[20] = { { 225,80,20 },{ 225,140,20 },{ 205,190,30 },{ 215,200,25 },{ 20,175,95 }, { 225,150,60 },{ 215,190,50 },{ 190,205,40 },{ 40,180,110 },{ 40,190,70 },
    { 225,20,30 },{ 225,40,50 },{ 200,200,60 },{ 30,170,130 },{ 110,130,200 }, { 70,60,215 },{ 110,60,200 },{ 150,70,190 },{ 90,110,170 },{ 130,130,160 } };
const Col BLUE = { 105,105,215 };

static void makeBack() {
    for (int y = 0; y < H; y++) for (int x = 0; x < W; x++) {
        float dx = (x - 320) / 350.f, dy = (y - 222) / 265.f, l = std::max(0.f, 1 - sqrtf(dx * dx + dy * dy)); l = powf(l, 1.1f);
back[y * W + x] = rgb(4 + 108 * l, 3 + 108 * l, 30 + 208 * l);
    }
    for (int y = 61; y < 104; y++) for (int x = 437; x < 591; x++) { float g = std::max(0.f, 1 - fabsf(x - 514) / 80.f); back[y * W + x] = rgb(4 + 30 * g, 4 + 42 * g, 40 + 130 * g); }
    frameBox(back, 437, 61, 591, 104, { 85,85,185 }, { 60,60,150 }); frameBox(back, 129, 163, 347, 280, { 50,50,130 }, { 38,38,110 });
    // EXIT: a ragged splash of paint
    auto noise = [](float x, float y) { auto h = [](int a, int b) { unsigned n = a * 374761393u + b * 668265263u; n = (n ^ n >> 13) * 1274126177u; return ((n ^ n >> 16) & 1023) / 1023.f; }; int a = int(floorf(x)), b = int(floorf(y)); float u = x - a, v = y - b; return (h(a, b) * (1 - u) + h(a + 1, b) * u) * (1 - v) + (h(a, b + 1) * (1 - u) + h(a + 1, b + 1) * u) * v; };
    struct Dab { float x, y; Col c; }; static const Dab dabs[] = { { 380,374,{ 215,120,215 } },{ 410,382,{ 245,130,190 } },{ 382,404,{ 255,225,30 } },{ 418,403,{ 255,200,20 } },{ 416,365,{ 60,195,215 } },{ 436,367,{ 90,170,235 } },{ 466,367,{ 30,205,130 } },{ 486,366,{ 120,200,90 } },
        { 445,386,{ 255,165,70 } },{ 478,386,{ 255,130,40 } },{ 505,374,{ 250,150,40 } },{ 535,371,{ 250,70,50 } },{ 500,402,{ 245,60,150 } },{ 545,384,{ 245,30,180 } },{ 535,402,{ 225,0,225 } },{ 460,408,{ 250,90,60 } } };
    for (int y = 354; y < 420; y++) for (int x = 360; x < 568; x++) {      // drawn in chunky 2-pixel steps
        float bx = float(x & ~1), by = float(y & ~1), n = noise(bx / 13.f, by / 8.f) * .62f + noise(bx / 4.f, by / 3.f) * .38f, dy = fabsf(by - 387) / 29, dx = fabsf(bx - 464) / 101.f, d = std::max(powf(dx, 7), dy * dy * dy);
        if (d + n * 1.05f > 1.06f) continue;
        Col c = { 0,0,0 }; float sum = 0; for (auto &q : dabs) { float g = (x - q.x) * (x - q.x) + (y - q.y) * (y - q.y) * 2 + 20, w = 1 / (g * g); c = { c.r + q.c.r * w, c.g + q.c.g * w, c.b + q.c.b * w }; sum += w; }
        back[y * W + x] = rgb(c.r / sum, c.g / sum, c.b / sum);
    }
}
static void icon(int id, float x, float y) {
    const Col k = { 8,10,12 }; float e = 5.5f; auto tri = [&](float a, float b) { poly(screen, { { a,y - e },{ a,y + e },{ b,y } }, k); };
    switch (id) {
    case B_NEXT: tri(x - 11, x - 1); tri(x - 1, x + 9); box(screen, int(x + 9), int(y - 5), int(x + 12), int(y + 6), k, 1); break;
    case B_FWD: tri(x - 12, x); tri(x, x + 13); break;
    case B_PLAY: e = 6; tri(x - 9, x + 11); break;
    case B_STOP: box(screen, int(x - 5), int(y - 5), int(x + 6), int(y + 6), k, 1); break;
    case B_PAUSE: box(screen, int(x - 6), int(y - 7), int(x - 1), int(y + 7), k, 1); box(screen, int(x + 2), int(y - 7), int(x + 7), int(y + 7), k, 1); break;
    case B_REW: tri(x + 12, x); tri(x, x - 13); break;
    case B_PREV: tri(x + 11, x + 1); tri(x + 1, x - 9); box(screen, int(x - 12), int(y - 5), int(x - 9), int(y + 6), k, 1); break;
    }
}
static const Bar updateBars[] = { { B_UPDATE,204,350,308,376,L"UPDATE" }, { B_LATER,332,350,436,376,L"LATER" } };
static int hit(int x, int y) {
    if (updateOpen) { for (auto &b : updateBars) if (x >= b.x0 && x < b.x1 && y >= b.y0 && y < b.y1) return b.id; return 0; }
    auto in = [&](int a, int b, int r) { return (x - a) * (x - a) + (y - b) * (y - b) <= r * r; };
    for (auto &b : balls) if (in(b.x, b.y, b.r + 2)) return b.id;
    for (auto &b : bars) if (x >= b.x0 && x < b.x1 && y >= b.y0 && y < b.y1) return b.id;
    if (x >= 368 && x < 560 && y >= 360 && y < 412) return B_EXIT;
    int n = int(list().size()); if (n > 20 && in(563, 316, 21)) return B_PAGE;
    for (int i = 0; i < 20; i++) if (page * 20 + i < n && in(gx[i % 5], gy[i / 5], 19)) return B_TRACK + page * 20 + i;
    return 0;
}
static void drawPlayer() {
    memcpy(screen, back, sizeof back); auto &l = list(); int cur = current(); bool on = player.loaded;
    int64_t pos, len; { Hold k(ringLock); pos = player.pos; len = player.length; }
    text(HEAD, 514, 83, L"DISCSCOPE", MID_);
    for (auto &b : balls) {
        bool lit = (b.id == B_PLAY && on && player.playing) || (b.id == B_PAUSE && on && !player.playing), dn = pressed == b.id && hot == b.id;
        sphere(screen, b.x, b.y, dn ? b.r - 2 : b.r, b.c * (lit ? 1.35f : hot == b.id ? 1.18f : 1)); icon(b.id, b.x, b.y);
    }
    sphere(screen, 148, 106, 22, BLUE); sphere(screen, 234, 106, 23, BLUE); sphere(screen, 208, 131, 16, BLUE * .5f);
    sphere(screen, 301, 106, 23, BLUE); sphere(screen, 326, 131, 16, BLUE * .5f); sphere(screen, 267, 126, 6, { 200,150,20 });
    text(SMALL, 208, 131, L"MIN", MID_); text(SMALL, 326, 131, L"SEC", MID_);
    if (on && cur >= 0) {
        text(cur < 99 ? BIG : NORMAL, 152, 106, std::to_wstring(l[cur].num), MID_); int64_t s = (remaining && len ? std::max<int64_t>(0, len - pos) : pos) / 44100; wchar_t b[16];
        if (player.playing || tick / 30 % 2) { swprintf(b, 16, L"%d", int(s / 60)); text(BIG, 234, 104, b, MID_); swprintf(b, 16, L"%02d", int(s % 60)); text(BIG, 301, 104, b, MID_); }
    }
    for (int i = 0; i < 20; i++) {
        int t = page * 20 + i, x = gx[i % 5], y = gy[i / 5]; if (t >= int(l.size())) { sphere(screen, x, y, 3.2f, gridCol[i]); continue; }
        auto f = std::find(order.begin(), order.end(), t); int at = f == order.end() ? -1 : int(f - order.begin()); bool gone = l[t].bad || (mode == PROGRAM ? at < 0 : on && at < orderAt);
        if (!gone || hot == B_TRACK + t) sphere(screen, x, y, on && t == cur ? 17 + 2 * sinf(tick * .12f) : 17, gridCol[i] * (hot == B_TRACK + t ? 1.25f : 1)); text(t < 99 ? BIG : NORMAL, x, y, std::to_wstring(l[t].num), MID_);
    }
    sphere(screen, 563, 316, 18, BLUE * (hot == B_PAGE ? 1.25f : 1)); if (l.size() > 20) text(NORMAL, 563, 316, std::to_wstring(page + 1), MID_);
    for (auto &b : bars) {
        bool sel = (b.id == B_CONT && mode == CONTINUE) || (b.id == B_SHUF && mode == SHUFFLE) || (b.id == B_PROG && mode == PROGRAM) || (b.id == B_REPEAT && repeatMode) || (b.id == B_TIME && remaining);
        box(screen, b.x0, b.y0, b.x1, b.y1, sel ? Col{ 110,110,225 } : Col{ 45,45,125 }, hot == b.id ? .9f : .55f); text(NORMAL, (b.x0 + b.x1) / 2, (b.y0 + b.y1) / 2, b.s, MID_);
    }
    text(EXIT_, 461, 386, L"EXIT", MID_);
    // The window in the middle
    static const wchar_t *modes[] = { L"CONTINUE", L"SHUFFLE", L"PROGRAM" }; text(NORMAL, 141, 267, modes[mode]);
    if (repeatMode) { const wchar_t *r = repeatMode == 1 ? L"REPEAT ALL" : L"REPEAT 1"; text(NORMAL, 337 - textWidth(NORMAL, r), 267, r); }
    wstring line; if (tick < noteUntil) line = note; else if (l.empty()) line = !useCd ? L"No songs yet. File > Add Songs" : !scanned ? L"Reading disc..." : noDrive ? L"No CD drive found" : L"Please insert a CD"; else if (!useCd && on && cur >= 0) line = l[cur].title;
    if (!line.empty()) songName(141, 182, line, 139, 339);
    if (mode == PROGRAM) {
        if (program.empty()) { text(SMALL, 141, 208, L"Click track numbers,"); text(SMALL, 141, 226, L"then press play."); }
        int first = std::max(0, int(program.size()) - 18); if (on) first = std::min(first, std::max(0, orderAt - 6) / 6 * 6);
        for (int i = first; i < int(program.size()) && i < first + 18; i++) { int k = i - first, x = 153 + k % 6 * 34, y = 206 + k / 6 * 19; if (on && i == orderAt) sphere(screen, x, y, 11, { 215,155,20 }); text(SMALL, x, y, std::to_wstring(l[program[i]].num), MID_); }
    }
}
// The box that says what a new version brings
static void showUpdate(const UpdateNews &n) {
    const size_t most = 8; updateTitle = L"NEW UPDATE " + wide(n.version.c_str()); updateLines.clear();
    for (auto &raw : n.notes) {
        wstring t(MultiByteToWideChar(CP_UTF8, 0, raw.data(), int(raw.size()), 0, 0), 0), ok; MultiByteToWideChar(CP_UTF8, 0, raw.data(), int(raw.size()), &t[0], int(t.size()));
        for (wchar_t c : t) if (c == 0x2019) ok += L'\''; else if (c == ' ' || (c > 32 && c < 256 && glyphs[NORMAL][c - 32].adv)) ok += c;
        wstring line, word; bool first = true; ok += L' ';
        for (wchar_t c : ok) {
            if (c != ' ') { word += c; continue; } if (word.empty()) continue;
            if (!line.empty() && textWidth(NORMAL, line + L" " + word) > 372) { updateLines.push_back((first ? L"-" : L" ") + line); first = false; line = word; } else line += (line.empty() ? L"" : L" ") + word;
            word.clear();
        }
        if (!line.empty()) updateLines.push_back((first ? L"-" : L" ") + line);
    }
    if (updateLines.size() > most) { updateLines.resize(most - 1); updateLines.push_back(L"-And more"); }
    updateOpen = true; pressed = 0;
}
static void drawUpdate() {
    box(screen, 0, 0, W, H, { 0,0,20 }, .5f);
    for (int y = 88; y < 396; y++) for (int x = 98; x < 542; x++) { float g = std::max(0.f, 1 - fabsf(x - 320) / 230.f); blend(screen, x, y, { 10 + 34 * g, 10 + 36 * g, 56 + 84 * g }, 1); }
    frameBox(screen, 98, 88, 542, 396, { 110,110,225 }, { 60,60,150 });
    text(HEAD, 320, 116, updateTitle, MID_); text(SMALL, 320, 142, L"You have version " + wide(VERSION), MID_);
    int y = 174; for (auto &l : updateLines) { if (l[0] == '-') sphere(screen, 124, y, 5, { 235,175,20 }); text(NORMAL, 140, y, l.substr(1)); y += 21; }
    for (auto &b : updateBars) { box(screen, b.x0, b.y0, b.x1, b.y1, b.id == B_UPDATE ? Col{ 110,110,225 } : Col{ 55,55,145 }, hot == b.id ? 1 : .75f); text(NORMAL, (b.x0 + b.x1) / 2, (b.y0 + b.y1) / 2, b.s, MID_); }
}
static void drawCursor() {
    float x = float(mx), y = float(my); poly(screen, { { x + 3,y + 4 },{ x + 32,y + 15 },{ x + 19,y + 27 } }, { 0,0,20 }, .45f);
    poly(screen, { { x,y },{ x + 30,y + 11 },{ x + 19,y + 15 } }, { 250,170,245 }); poly(screen, { { x,y },{ x + 19,y + 15 },{ x + 16,y + 24 } }, { 200,80,205 }); poly(screen, { { x + 30,y + 11 },{ x + 16,y + 24 },{ x + 19,y + 15 } }, { 130,40,150 });
}
static void render() {
    tick++;
    if (tick % 2 == 0 && showVis) { float s[1024]; player.latest(s, 1024); vis.listen(s); vis.frame(); }
    if (showVis) {
        for (int y = 0; y < H; y++) for (int x = 0; x < W; x++) { int c = vis.fb[y / 2 * VW + x / 2]; screen[y * W + x] = (c >> 10) << 19 | (c >> 5 & 31) << 11 | (c & 31) << 3; }
        if (tick < noteUntil) text(BIG, 28, 446, note);
    } else {
        hot = hit(mx, my); drawPlayer(); if (updateOpen) drawUpdate(); drawCursor();
        for (int y = 0; y < H; y++) for (int x = 0; x < W; x++) { uint32_t &o = screen[y * W + x]; int d = DITHER[y & 3][x & 3]; auto q = [&](int v) { return uint32_t(std::max(0, std::min(255, v + d)) & 0xf8); }; o = q(o >> 16 & 255) << 16 | q(o >> 8 & 255) << 8 | q(o & 255); }
    }
}
static RECT view() { RECT c; GetClientRect(wnd, &c); int w = c.right, h = c.bottom; int vw = std::min(w, h * 4 / 3), vh = vw * 3 / 4; return { (w - vw) / 2, (h - vh) / 2, (w - vw) / 2 + vw, (h - vh) / 2 + vh }; }
static void paint(HDC dc) {
    RECT v = view(), c; GetClientRect(wnd, &c); if (v.right <= v.left) return; HBRUSH k = (HBRUSH)GetStockObject(BLACK_BRUSH);
    RECT e[4] = { { 0,0,c.right,v.top },{ 0,v.bottom,c.right,c.bottom },{ 0,v.top,v.left,v.bottom },{ v.right,v.top,c.right,v.bottom } }; for (auto &r : e) if (r.right > r.left && r.bottom > r.top) FillRect(dc, &r, k);
    BITMAPINFO b = {}; b.bmiHeader = { sizeof(BITMAPINFOHEADER), W, -H, 1, 32, BI_RGB }; SetStretchBltMode(dc, COLORONCOLOR); StretchDIBits(dc, v.left, v.top, v.right - v.left, v.bottom - v.top, 0, 0, W, H, screen, &b, DIB_RGB_COLORS, SRCCOPY);
}

// ------------------------------------------------------------- controls
static void nudge(int seconds) { int64_t p; { Hold k(ringLock); p = player.pos; } player.seek(p + int64_t(seconds) * 44100); }
static void scene(int d) { vis.scene = (vis.scene + d + vis.SCENES) % vis.SCENES; vis.wait = 99; noteUntil = 0; }
static void color(int d) { vis.hue += d / 48.f; vis.hue -= floorf(vis.hue); }
static void effect() { vis.effect = (vis.effect + 1) % 4; say(wide(vis.effectName())); noteUntil = tick + 90; }
static void speed(int d) { vis.speed = std::max(1, std::min(5, vis.speed + d)); say(L"SPEED " + std::to_wstring(vis.speed)); noteUntil = tick + 90; }
static void visual(bool v) { showVis = v; pressed = 0; noteUntil = 0; CheckMenuRadioItem(menu, IDM_PLAYER, IDM_VIS, v ? IDM_VIS : IDM_PLAYER, MF_BYCOMMAND); }
static void playPause() { if (player.loaded) player.pause(player.playing); else { fails = 0; step(1, false); } }
static void fullscreen() {
    static WINDOWPLACEMENT was = { sizeof was }; full = !full; DWORD st = GetWindowLongW(wnd, GWL_STYLE);
    if (full) { GetWindowPlacement(wnd, &was); MONITORINFO m = { sizeof m }; GetMonitorInfoW(MonitorFromWindow(wnd, MONITOR_DEFAULTTONEAREST), &m); SetMenu(wnd, 0); SetWindowLongW(wnd, GWL_STYLE, st & ~WS_OVERLAPPEDWINDOW); SetWindowPos(wnd, HWND_TOP, m.rcMonitor.left, m.rcMonitor.top, m.rcMonitor.right - m.rcMonitor.left, m.rcMonitor.bottom - m.rcMonitor.top, SWP_FRAMECHANGED); }
    else { SetWindowLongW(wnd, GWL_STYLE, st | WS_OVERLAPPEDWINDOW); SetMenu(wnd, menu); SetWindowPlacement(wnd, &was); SetWindowPos(wnd, 0, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_FRAMECHANGED); }
}
static void click(int id) {
    if (id >= B_TRACK) { int t = id - B_TRACK; if (t >= int(list().size())) return; if (mode == PROGRAM) { if (program.size() < 99) { program.push_back(t); order.push_back(t); } } else playTrack(t); return; }
    switch (id) {
    case B_NEXT: fails = 0; step(1, false); break;
    case B_PREV: { fails = 0; int64_t p; { Hold k(ringLock); p = player.pos; } if (player.loaded && p > 3 * 44100) player.seek(0); else step(-1, false); break; }
    case B_PLAY: if (player.loaded) player.pause(false); else { fails = 0; step(1, false); } break;
    case B_PAUSE: if (player.loaded) player.pause(player.playing); break;
    case B_STOP: stop(); break;
    case B_CONT: setMode(CONTINUE); break; case B_SHUF: setMode(SHUFFLE); break; case B_PROG: setMode(PROGRAM); break;
    case B_REPEAT: repeatMode = (repeatMode + 1) % 3; break; case B_TIME: remaining = !remaining; break;
    case B_PAGE: page = (page + 1) % ((int(list().size()) + 19) / 20); break;
    case B_EXIT: DestroyWindow(wnd); break;
    case B_UPDATE: updateOpen = false; if (full) fullscreen(); ShellExecuteW(wnd, L"open", UPDATE_PAGE, 0, 0, SW_SHOWNORMAL); break;
    case B_LATER: updateOpen = false; break;
    }
}
static void volume(float d) { player.volume = std::max(0.f, std::min(1.f, player.volume + d)); say(L"Volume " + std::to_wstring(int(player.volume * 10 + .5f))); }
static void command(int id) {
    switch (id) {
    case IDM_SONGS: pickSongs(); break; case IDM_FOLDER: pickFolder(); break;
    case IDM_CLEAR: if (!useCd) { stop(); program.clear(); } songs.clear(); if (!useCd) { page = 0; rebuild(-1); } break;
    case IDM_CD: useList(true); if (!player.loaded && !order.empty()) { fails = 0; playAt(0); } break;
    case IDM_LIST: useList(false); if (!player.loaded && !order.empty()) { fails = 0; playAt(0); } break;
    case IDM_EXIT: DestroyWindow(wnd); break; case IDM_PLAYER: visual(false); break; case IDM_VIS: visual(!showVis); break; case IDM_FULL: fullscreen(); break;
    case IDM_UP: volume(.1f); break; case IDM_DOWN: volume(-.1f); break; case IDM_SCENE: scene(1); break; case IDM_COLOR: color(4); break; case IDM_EFFECT: effect(); break; case IDM_FASTER: speed(1); break; case IDM_SLOWER: speed(-1); break;
    case IDM_UPDATE: say(L"Checking for updates..."); checkForUpdate(wnd, true); break;
    case IDM_HELP: MessageBoxW(wnd, L"Alt+3\tVisualizer on or off\nSpace\tPlay or pause\nN / B\tNext or previous track\n+ / -\tVolume\nF11\tFull screen\nEsc\tBack\n\nIn the visualizer\nLeft / Right\tChange the pattern (24 of them)\nCtrl+X\tChange the color (hold to keep going)\nE\tTrails: none, short, long, burn\nUp / Down\tFaster or slower\n\nWarning: the visuals flash. Don't use them if\nflashing lights can give you seizures.\n\nYou can also drag songs or folders onto the window.", L"DiscScope " VERSION_W L" controls", MB_OK); break;
    }
}
static void gamepad() {     // any controller Windows knows: d-pad and the four main buttons
    static unsigned was = 0, wasPov = JOY_POVCENTERED, next = 0; static bool there = false; if (GetForegroundWindow() != wnd) return;
    if (!there && tick < next) return;
    JOYINFOEX j = { sizeof j, JOY_RETURNBUTTONS | JOY_RETURNPOV }; there = joyGetPosEx(JOYSTICKID1, &j) == JOYERR_NOERROR; if (!there) { next = tick + 300; return; }
    unsigned dn = j.dwButtons & ~was, pov = j.dwPOV; was = j.dwButtons; bool moved = pov != wasPov; wasPov = pov;
    if (showVis) { if (moved) { if (pov == 9000) scene(1); if (pov == 27000) scene(-1); if (pov == 0) speed(1); if (pov == 18000) speed(-1); } if ((j.dwButtons & 1) && tick % 4 == 0) color(1); if (dn & 2) effect(); if (dn & 12) scene(1); if (dn & 0x140) visual(false); return; }
    if (dn & 0x140) { visual(true); return; }
    if (pov != JOY_POVCENTERED) { float a = pov / 18000.f * PI; mx = std::max(0, std::min(W - 1, mx + int(roundf(sinf(a) * 5)))); my = std::max(0, std::min(H - 1, my - int(roundf(cosf(a) * 5)))); }
    if (dn & 15) { int b = hit(mx, my); if (b == B_FWD || b == B_REW) nudge(b == B_FWD ? 5 : -5); else if (b) click(b); }
}
static LRESULT CALLBACK proc(HWND h, UINT m, WPARAM w, LPARAM l) {
    switch (m) {
    case WM_TIMER: {
        static unsigned hold = 0; if (pressed == B_FWD || pressed == B_REW) { if (hold++ % 12 == 0) nudge(pressed == B_FWD ? 3 : -3); } else hold = 0;
        gamepad(); render(); HDC dc = GetDC(h); paint(dc); ReleaseDC(h, dc); return 0; }
    case WM_PAINT: { PAINTSTRUCT p; paint(BeginPaint(h, &p)); EndPaint(h, &p); return 0; }
    case WM_ERASEBKGND: return 1;
    case WM_SETCURSOR: if (LOWORD(l) == HTCLIENT) { SetCursor(0); return TRUE; } break;
    case WM_MOUSEMOVE: case WM_LBUTTONDOWN: case WM_LBUTTONDBLCLK: case WM_LBUTTONUP: {
        RECT v = view(); if (v.right > v.left) { mx = std::max(0, std::min(W - 1, int((short(LOWORD(l)) - v.left) * W / (v.right - v.left)))); my = std::max(0, std::min(H - 1, int((short(HIWORD(l)) - v.top) * H / (v.bottom - v.top)))); }
        if (showVis) { if (m == WM_LBUTTONDOWN) scene(1); return 0; }
        if (m == WM_LBUTTONDOWN || m == WM_LBUTTONDBLCLK) { pressed = hit(mx, my); SetCapture(h); }
        if (m == WM_LBUTTONUP) { int b = pressed; pressed = 0; ReleaseCapture(); if (b && b == hit(mx, my)) click(b); } return 0; }
    case WM_CAPTURECHANGED: pressed = 0; return 0;
    case WM_KEYDOWN: switch (w) {
        case VK_SPACE: playPause(); return 0; case 'N': case VK_MEDIA_NEXT_TRACK: click(B_NEXT); return 0; case 'B': case VK_MEDIA_PREV_TRACK: click(B_PREV); return 0;
        case VK_OEM_PLUS: case VK_ADD: volume(.1f); return 0; case VK_OEM_MINUS: case VK_SUBTRACT: volume(-.1f); return 0;
        case VK_RETURN: if (updateOpen && !showVis) click(B_UPDATE); return 0;
        case VK_ESCAPE: if (updateOpen && !showVis) click(B_LATER); else if (showVis) visual(false); else if (full) fullscreen(); return 0;
        case VK_RIGHT: if (showVis) scene(1); return 0; case VK_LEFT: if (showVis) scene(-1); return 0; case VK_UP: if (showVis) speed(1); return 0; case VK_DOWN: if (showVis) speed(-1); return 0;
        case 'C': if (showVis) color(1); return 0; case 'E': if (showVis) effect(); return 0; } break;
    case WM_SYSCOMMAND: if ((w & 0xfff0) == SC_KEYMENU && !l) return 0; break;      // letting go of Alt after Alt+3 must not grab the menu
    case WM_COMMAND: command(LOWORD(w)); return 0;
    case WM_DROPFILES: { HDROP d = (HDROP)w; vector<wstring> f; UINT n = DragQueryFileW(d, ~0u, 0, 0); for (UINT i = 0; i < n; i++) { wstring p(DragQueryFileW(d, i, 0, 0), 0); DragQueryFileW(d, i, &p[0], UINT(p.size() + 1)); walk(p, f); } DragFinish(d); addSongs(f); return 0; }
    case MSG_DISC: newDisc((DiscNews *)l); return 0;
    case MSG_ENDED: if (int(w) == player.seq) { fails = 0; if (repeatMode == 2) playAt(orderAt); else step(1, true); } return 0;
    case MSG_FAILED: if (int(w) == player.seq && current() >= 0) { Track &t = list()[current()]; t.bad = true; say(L"Can't play " + t.title); if (++fails < int(order.size())) step(1, true); else stop(); } return 0;
    case MSG_UPDATE: {       // the box waits behind the visualizer, so it never covers it
        UpdateNews *n = (UpdateNews *)l; if (n->newer) { noteUntil = 0; showUpdate(*n); if (w && showVis) visual(false); } else if (w) say(n->ok ? L"You have the newest version" : L"Can't check for updates"); delete n; return 0; }
    case WM_GETMINMAXINFO: ((MINMAXINFO *)l)->ptMinTrackSize = { 360, 330 }; return 0;
    case WM_DESTROY: PostQuitMessage(0); return 0;
    }
    return DefWindowProcW(h, m, w, l);
}
int WINAPI wWinMain(HINSTANCE inst, HINSTANCE, PWSTR, int show) {
    SetProcessDPIAware(); OleInitialize(0); makeBack();
    menu = CreateMenu(); HMENU f = CreatePopupMenu(), v = CreatePopupMenu(), p = CreatePopupMenu();
    AppendMenuW(f, 0, IDM_SONGS, L"Add &Songs...\tCtrl+O"); AppendMenuW(f, 0, IDM_FOLDER, L"Add &Folder...\tCtrl+F"); AppendMenuW(f, 0, IDM_CLEAR, L"C&lear Songs"); AppendMenuW(f, MF_SEPARATOR, 0, 0);
    AppendMenuW(f, 0, IDM_CD, L"Play the &CD"); AppendMenuW(f, 0, IDM_LIST, L"Play &My Songs"); AppendMenuW(f, MF_SEPARATOR, 0, 0); AppendMenuW(f, 0, IDM_EXIT, L"E&xit");
    AppendMenuW(v, 0, IDM_PLAYER, L"&Player"); AppendMenuW(v, 0, IDM_VIS, L"&Visualizer\tAlt+3"); AppendMenuW(v, MF_SEPARATOR, 0, 0); AppendMenuW(v, 0, IDM_SCENE, L"&Next Pattern\tRight"); AppendMenuW(v, 0, IDM_COLOR, L"Change &Color\tCtrl+X"); AppendMenuW(v, 0, IDM_EFFECT, L"&Trails\tE"); AppendMenuW(v, 0, IDM_FASTER, L"F&aster\tUp"); AppendMenuW(v, 0, IDM_SLOWER, L"&Slower\tDown"); AppendMenuW(v, MF_SEPARATOR, 0, 0); AppendMenuW(v, 0, IDM_FULL, L"&Full Screen\tF11");
    AppendMenuW(p, 0, IDM_UP, L"Volume &Up\t+"); AppendMenuW(p, 0, IDM_DOWN, L"Volume &Down\t-"); AppendMenuW(p, MF_SEPARATOR, 0, 0); AppendMenuW(p, 0, IDM_HELP, L"&Controls\tF1"); AppendMenuW(p, 0, IDM_UPDATE, L"Chec&k for Updates");
    AppendMenuW(menu, MF_POPUP, (UINT_PTR)f, L"&File"); AppendMenuW(menu, MF_POPUP, (UINT_PTR)v, L"&View"); AppendMenuW(menu, MF_POPUP, (UINT_PTR)p, L"&Options");
    WNDCLASSEXW c = { sizeof c }; c.lpfnWndProc = proc; c.hInstance = inst; c.lpszClassName = L"DiscScope"; c.hIcon = LoadIconW(inst, MAKEINTRESOURCEW(1)); RegisterClassExW(&c);
    RECT work; SystemParametersInfoW(SPI_GETWORKAREA, 0, &work, 0); int ch = std::max(480, std::min(1440, int((work.bottom - work.top - 120) / 240 * 240))); RECT r = { 0,0,ch * 4 / 3,ch }; AdjustWindowRect(&r, WS_OVERLAPPEDWINDOW, TRUE); int ww = r.right - r.left, wh = r.bottom - r.top;
    wnd = CreateWindowExW(WS_EX_ACCEPTFILES, L"DiscScope", L"DiscScope", WS_OVERLAPPEDWINDOW, work.left + std::max(0L, (work.right - work.left - ww) / 2), work.top + std::max(0L, (work.bottom - work.top - wh) / 2), ww, wh, 0, menu, inst, 0);
    visual(false); render(); ShowWindow(wnd, show); player.start(wnd); if (!player.devOk) say(L"No speakers or headphones found.");
    CreateThread(0, 0, watchDrives, 0, 0, 0); checkForUpdate(wnd, false); timeBeginPeriod(1); SetTimer(wnd, 1, 16, 0);
    int argc; wchar_t **argv = CommandLineToArgvW(GetCommandLineW(), &argc); vector<wstring> files; for (int i = 1; i < argc; i++) walk(argv[i], files); if (argc > 1) addSongs(files);
    ACCEL keys[] = { { FALT | FVIRTKEY, '3', IDM_VIS }, { FALT | FVIRTKEY, VK_NUMPAD3, IDM_VIS }, { FCONTROL | FVIRTKEY, 'O', IDM_SONGS }, { FCONTROL | FVIRTKEY, 'F', IDM_FOLDER }, { FVIRTKEY, VK_F11, IDM_FULL }, { FVIRTKEY, VK_F1, IDM_HELP }, { FCONTROL | FVIRTKEY, 'X', IDM_COLOR } };
    HACCEL acc = CreateAcceleratorTableW(keys, 7); MSG m; while (GetMessageW(&m, 0, 0, 0) > 0) if (!TranslateAcceleratorW(wnd, acc, &m)) { TranslateMessage(&m); DispatchMessageW(&m); }
    ExitProcess(0);
}
