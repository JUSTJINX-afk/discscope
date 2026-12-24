// DiscScope for Linux, Mac, iPhone, iPad and Android. The player itself is in core.h.
#define APP_MENU
#ifdef __APPLE__
#include <TargetConditionals.h>
#if TARGET_OS_IOS
#define PHONE_APP
#else
#define MAC_DISC
#include <sys/mount.h>
#include <sys/param.h>
#endif
#endif
#if defined(PHONE_APP) || defined(__ANDROID__)
#define TOUCH_BARS
#endif
#define SDL_MAIN_USE_CALLBACKS
#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>
#include "core.h"
#ifdef __ANDROID__
#include <jni.h>
#endif
#if defined(__linux__) && !defined(__ANDROID__)
#include <dlfcn.h>
#endif

static SDL_Window *window; static SDL_Renderer *renderer; static SDL_Texture *picture; static SDL_Gamepad *pad;
static Uint32 userEvent; static bool quitting = false; enum { MSG_FILES = 0x8100, MSG_LIBRARY };

static void post(int msg, intptr_t a, void *p) { SDL_Event e; SDL_zero(e); e.type = userEvent; e.user.code = msg; e.user.data1 = p; e.user.data2 = (void *)a; SDL_PushEvent(&e); }
static void setTitle(const wstring &s) { SDL_SetWindowTitle(window, toUtf8(HAS_CD && s == L"DiscScope" ? L"DiscScope - press M for the menu" : s).c_str()); }
static void closeApp() { quitting = true; }
static void openPage(const wchar_t *url) { SDL_OpenURL(toUtf8(url).c_str()); }
static void visualChanged(bool) { menuOpen = false; touchUntil = 0; }
static void fullscreen() { if (HAS_CD) { full = !full; SDL_SetWindowFullscreen(window, full); } }
static void leaveFullscreen() { if (full) fullscreen(); }
static bool earlier(const wstring &a, const wstring &b) {
    size_t i = 0, j = 0;
    while (i < a.size() && j < b.size()) {
        if (iswdigit(a[i]) && iswdigit(b[j])) {
            while (i < a.size() && a[i] == '0') i++; while (j < b.size() && b[j] == '0') j++;
            size_t p = i, q = j; while (p < a.size() && iswdigit(a[p])) p++; while (q < b.size() && iswdigit(b[q])) q++;
            if (p - i != q - j) return p - i < q - j; int c = a.compare(i, p - i, b, j, q - j); if (c) return c < 0; i = p; j = q; continue;
        }
        wint_t x = towlower(a[i]), y = towlower(b[j]); if (x != y) return x < y; i++; j++;
    }
    if (a.size() - i != b.size() - j) return a.size() - i < b.size() - j; return a < b;
}

// ------------------------------------------------------------- files
FileIn::FileIn(const wstring &p) { SDL_IOStream *s = SDL_IOFromFile(toUtf8(p).c_str(), "rb"); f = s; if (s) size = std::max<int64_t>(0, SDL_GetIOSize(s)); }
FileIn::~FileIn() { if (f) SDL_CloseIO((SDL_IOStream *)f); }
string FileIn::at(int64_t o, int64_t n) { if (!f || o < 0 || n <= 0 || o >= size) return ""; string s(size_t(std::min(n, size - o)), 0); SDL_IOStream *i = (SDL_IOStream *)f; if (SDL_SeekIO(i, o, SDL_IO_SEEK_SET) < 0) return ""; size_t g = 0; while (g < s.size()) { size_t k = SDL_ReadIO(i, &s[g], s.size() - g); if (!k) break; g += k; } s.resize(g); return s; }
void *FileSource::ioOpen(const string &p) { return SDL_IOFromFile(p.c_str(), "rb"); }
void FileSource::ioClose(void *io) { SDL_CloseIO((SDL_IOStream *)io); }
ma_result FileSource::ioRead(ma_decoder *d, void *o, size_t n, size_t *got) { size_t g = 0; while (g < n) { size_t k = SDL_ReadIO((SDL_IOStream *)d->pUserData, (char *)o + g, n - g); if (!k) break; g += k; } if (got) *got = g; return g || !n ? MA_SUCCESS : MA_AT_END; }
ma_result FileSource::ioSeek(ma_decoder *d, ma_int64 to, ma_seek_origin from) { return SDL_SeekIO((SDL_IOStream *)d->pUserData, to, from == ma_seek_origin_start ? SDL_IO_SEEK_SET : from == ma_seek_origin_end ? SDL_IO_SEEK_END : SDL_IO_SEEK_CUR) < 0 ? MA_BAD_SEEK : MA_SUCCESS; }

static void walk(const string &p, vector<wstring> &out, int depth = 0) {
    struct stat s; if ((depth ? lstat(p.c_str(), &s) : stat(p.c_str(), &s))) return;
    if (S_ISREG(s.st_mode) || (depth && S_ISLNK(s.st_mode) && !stat(p.c_str(), &s) && S_ISREG(s.st_mode))) { out.push_back(fromUtf8(p)); return; }
    if (!S_ISDIR(s.st_mode) || depth > 12) return; DIR *d = opendir(p.c_str()); if (!d) return;
    while (dirent *e = readdir(d)) if (e->d_name[0] != '.') walk(p + (p.back() == '/' ? "" : "/") + e->d_name, out, depth + 1);
    closedir(d);
}
#ifdef MAC_DISC
static string macDisc() { struct statfs *m; int n = getmntinfo_r_np(&m, MNT_NOWAIT); string r; for (int i = 0; i < n; i++) if (!strcmp(m[i].f_fstypename, "cddafs")) r = m[i].f_mntonname; if (n > 0) free(m); return r; }
static bool macToc(vector<Track> &out) {       // macOS shows each CD track as a sound file
    string at = macDisc(); vector<wstring> f; if (at.empty()) return false; walk(at, f); std::sort(f.begin(), f.end(), earlier);
    for (auto &p : f) if (hasExt(p, L".aiff.aif.")) { Track t; struct stat s = {}; stat(toUtf8(p).c_str(), &s); t.drive = 'm'; t.path = p; size_t b = p.rfind(L'/') + 1; t.num = int(wcstol(p.c_str() + b, 0, 10)); if (t.num < 1) t.num = int(out.size()) + 1; t.start = unsigned(out.size()); t.sectors = unsigned(s.st_size / SECTOR); t.title = L"Track " + std::to_wstring(t.num); out.push_back(t); }
    return !out.empty();
}
#endif

// Lets apple.mm and MainActivity.java hand over songs from any thread.
extern "C" void discscopeFiles(const char *const *list, int n, bool library) { auto v = new vector<wstring>; for (int i = 0; i < n; i++) v->push_back(fromUtf8(list[i])); post(library ? MSG_LIBRARY : MSG_FILES, 0, v); }

// ------------------------------------------- what each system does itself
#ifdef __ANDROID__
static jobject activity(JNIEnv *&e, jclass &c) { e = (JNIEnv *)SDL_GetAndroidJNIEnv(); jobject a = (jobject)SDL_GetAndroidActivity(); c = e->GetObjectClass(a); return a; }
static void pick(bool folder) { JNIEnv *e; jclass c; jobject a = activity(e, c); e->CallVoidMethod(a, e->GetMethodID(c, "pick", "(Z)V"), jboolean(folder)); e->DeleteLocalRef(c); e->DeleteLocalRef(a); }
static string bytes(JNIEnv *e, jbyteArray b) { string s; if (e->ExceptionCheck()) { e->ExceptionClear(); return s; } if (b) { s.resize(e->GetArrayLength(b)); if (!s.empty()) e->GetByteArrayRegion(b, 0, jsize(s.size()), (jbyte *)&s[0]); e->DeleteLocalRef(b); } return s; }
static bool fetchUpdate(string &out) {
    JNIEnv *e; jclass c; jobject a = activity(e, c); jstring u = e->NewStringUTF(toUtf8(wstring(L"https://") + UPDATE_HOST + UPDATE_PATH).c_str());
    out = bytes(e, (jbyteArray)e->CallObjectMethod(a, e->GetMethodID(c, "fetch", "(Ljava/lang/String;)[B"), u)); e->DeleteLocalRef(u); e->DeleteLocalRef(c); e->DeleteLocalRef(a); return !out.empty();
}
static bool foreignText(const wstring &s, int h, vector<uint8_t> &mask, int &w) {
    JNIEnv *e; jclass c; jobject a = activity(e, c); string t = toUtf8(s); jbyteArray in = e->NewByteArray(jsize(t.size())); e->SetByteArrayRegion(in, 0, jsize(t.size()), (const jbyte *)t.data());
    string m = bytes(e, (jbyteArray)e->CallObjectMethod(a, e->GetMethodID(c, "letters", "([BI)[B"), in, h)); e->DeleteLocalRef(in); e->DeleteLocalRef(c); e->DeleteLocalRef(a);
    w = int(m.size() / h); mask.assign(m.begin(), m.end()); return w > 0;
}
extern "C" JNIEXPORT void JNICALL Java_io_github_justjinx_1afk_discscope_MainActivity_picked(JNIEnv *e, jclass, jobjectArray list) {
    vector<string> v; int n = e->GetArrayLength(list); for (int i = 0; i < n; i++) { v.push_back(bytes(e, (jbyteArray)e->GetObjectArrayElement(list, i))); }
    vector<const char *> p; for (auto &s : v) p.push_back(s.c_str()); discscopeFiles(p.data(), n, false);
}
#elif defined(__APPLE__)
void applePick(bool folder); void appleLibrary(); bool appleFetch(const char *url, string &out); bool appleLetters(const char *text, int h, vector<uint8_t> &mask, int &w);      // apple.mm
static bool fetchUpdate(string &out) { return appleFetch(toUtf8(wstring(L"https://") + UPDATE_HOST + UPDATE_PATH).c_str(), out); }
static bool foreignText(const wstring &s, int h, vector<uint8_t> &mask, int &w) { return appleLetters(toUtf8(s).c_str(), h, mask, w); }
#else
static size_t curlWrite(char *p, size_t s, size_t n, void *o) { string &b = *(string *)o; if (b.size() + s * n > 65536) return 0; b.append(p, s * n); return s * n; }
static bool fetchUpdate(string &out) {      // borrows the system's own libcurl, or wget if there is none
    string url = toUtf8(wstring(UPDATE_PORT == 443 ? L"https://" : L"http://") + UPDATE_HOST + (UPDATE_PORT == 443 ? L"" : L":" + std::to_wstring(UPDATE_PORT)) + UPDATE_PATH);
    for (const char *n : { "libcurl.so.4", "libcurl-gnutls.so.4", "libcurl-nss.so.4" }) if (void *l = dlopen(n, RTLD_NOW)) {
        auto init = (void *(*)())dlsym(l, "curl_easy_init"); auto set = (int (*)(void *, int, ...))dlsym(l, "curl_easy_setopt"); auto go = (int (*)(void *))dlsym(l, "curl_easy_perform"); auto done = (void (*)(void *))dlsym(l, "curl_easy_cleanup"); if (!init || !set || !go || !done) continue;
        void *c = init(); if (!c) continue; set(c, 10002, url.c_str()); set(c, 45, 1L); set(c, 52, 1L); set(c, 99, 1L); set(c, 13, 12L); set(c, 10018, "DiscScope"); set(c, 20011, curlWrite); set(c, 10001, &out);      // URL, fail on errors, follow, no signals, 12 s, name, writer
        int r = go(c); done(c); return !r;
    }
    if (FILE *p = popen(("wget -q -T 8 -t 1 -U DiscScope -O - '" + url + "' 2>/dev/null").c_str(), "r")) { char b[1024]; size_t n; while (out.size() < 65536 && (n = fread(b, 1, sizeof b, p)) > 0) out.append(b, n); return !pclose(p) && !out.empty(); }
    return false;
}
static bool foreignText(const wstring &, int, vector<uint8_t> &, int &) { return false; }
#endif
#ifndef __ANDROID__
#ifdef PHONE_APP
static void pick(bool folder) { applePick(folder); }
#else
static void SDLCALL chosen(void *, const char *const *list, int) { if (!list) { post(MSG_FILES, 1, new vector<wstring>); return; } int n = 0; while (list[n]) n++; if (n) discscopeFiles(list, n, false); }
static void pick(bool folder) {
    leaveFullscreen(); static const SDL_DialogFileFilter kinds[] = { { "Songs", "mp3;wav;flac;ogg;oga;m4a;aac" }, { "All files", "*" } };
    if (folder) SDL_ShowOpenFolderDialog(chosen, 0, window, 0, false); else SDL_ShowOpenFileDialog(chosen, 0, window, kinds, 2, 0, true);
}
#endif
#endif

// --------------------------------------------------------- the menu box
static void addSongsPressed() { pick(false); }
static vector<int> rowDoes; enum { DO_SONGS, DO_FOLDER, DO_CLEAR, DO_CD, DO_LIST, DO_LOUD, DO_QUIET, DO_FULL, DO_KEYS, DO_UPDATE };
static void row(int does, const wchar_t *s) { rowDoes.push_back(does); menuRows.push_back(s); }
static void menuPick(int i) {
    if (i < 0) {
        menuTitle = L"DISCSCOPE " + fromUtf8(VERSION); menuRows.clear(); rowDoes.clear(); row(DO_SONGS, L"ADD SONGS"); row(DO_FOLDER, L"ADD FOLDER"); row(DO_QUIET, L"VOLUME -"); row(DO_LOUD, L"VOLUME +"); row(DO_CLEAR, L"CLEAR SONGS"); row(DO_UPDATE, L"CHECK FOR UPDATES");
        if (HAS_CD) { row(DO_CD, L"PLAY THE CD"); row(DO_LIST, L"PLAY MY SONGS"); row(DO_FULL, L"FULL SCREEN"); row(DO_KEYS, L"CONTROLS"); }
        menuOpen = true; return;
    }
    if (i >= int(rowDoes.size())) return; int d = rowDoes[i]; if (d == DO_LOUD || d == DO_QUIET) { volume(d == DO_LOUD ? .1f : -.1f); return; } menuOpen = false;
    switch (d) {
    case DO_SONGS: pick(false); break; case DO_FOLDER: pick(true); break; case DO_FULL: fullscreen(); break; case DO_UPDATE: askForUpdate(); break;
    case DO_CLEAR: if (!useCd) { stop(); program.clear(); } songs.clear(); if (!useCd) { page = 0; rebuild(-1); } break;
    case DO_CD: useList(true); if (!player.loaded && !order.empty()) { fails = 0; playAt(0); } break;
    case DO_LIST: useList(false); if (!player.loaded && !order.empty()) { fails = 0; playAt(0); } break;
    case DO_KEYS: SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_INFORMATION, "DiscScope controls", "M or right click: menu\nAlt+3: visuals on or off\nSpace: play or pause\nN / B: next or previous track\n+ / -: volume\nF11: full screen\nEsc: back\nCtrl+O: add songs\nCtrl+F: add a folder\n\nIn the visuals\nLeft / Right: change the pattern\nCtrl+X: change the color (hold to keep going)\nE: trails\nUp / Down: faster or slower\n\nWarning: the visuals flash. Don't use them if flashing lights can give you seizures.", window); break;
    }
}

// ------------------------------------------------------------- controls
static void openMenu() { if (menuOpen) menuOpen = false; else menuPick(-1); }
static float downX, downY; static bool downTouch = false;
static void mouse(const SDL_Event &e) {
    bool motion = e.type == SDL_EVENT_MOUSE_MOTION, dn = e.type == SDL_EVENT_MOUSE_BUTTON_DOWN, touch = (motion ? e.motion.which : e.button.which) == SDL_TOUCH_MOUSEID;
    if (!motion) { static Uint64 last[2][8]; Uint64 &l = last[dn][e.button.button & 7], was = l; l = e.button.timestamp; if (was && l - was < 10000000) return; }     // some systems report one click twice
    if (dn && e.button.button == SDL_BUTTON_RIGHT && !showVis && !updateOpen) { openMenu(); return; }
    if (!motion && e.button.button != SDL_BUTTON_LEFT) return; float x = motion ? e.motion.x : e.button.x, y = motion ? e.motion.y : e.button.y;
    mx = std::max(0, std::min(W - 1, int(x))); my = std::max(0, std::min(H - 1, int(y))); if (touch != !pointer) pointer = !touch;
    if (dn) { downX = x; downY = y; downTouch = touch; }
    if (showVis) {
        if (dn && !touch) scene(1);
        if (e.type == SDL_EVENT_MOUSE_BUTTON_UP && downTouch) {
            float dx = x - downX; if (fabsf(dx) > 60 && fabsf(dx) > fabsf(y - downY)) { scene(dx < 0 ? 1 : -1); return; }
            if (tick < touchUntil) for (auto &b : touchBars) if (inBar(b, mx, my)) { touchUntil = tick + 240; switch (b.id) { case 0: visual(false); mx = my = 0; break; case 1: scene(-1); break; case 2: scene(1); break; case 3: color(4); break; case 4: effect(); break; case 5: vis.speed = vis.speed % 5; speed(1); break; } return; }
            touchUntil = tick < touchUntil ? 0 : tick + 240;
        }
        return;
    }
    if (dn) pressed = hit(mx, my);
    if (e.type == SDL_EVENT_MOUSE_BUTTON_UP) { int b = pressed; pressed = 0; if (b && b == hit(mx, my)) click(b); if (touch) mx = my = 0; }
}
static void key(const SDL_KeyboardEvent &k) {
    bool cmd = (k.mod & (SDL_KMOD_CTRL | SDL_KMOD_GUI)) != 0; bool box = !showVis && (updateOpen || menuOpen);
    if (k.mod & SDL_KMOD_ALT) { if ((k.scancode == SDL_SCANCODE_3 || k.scancode == SDL_SCANCODE_KP_3) && !k.repeat) visual(!showVis); if (k.key == SDLK_RETURN && !k.repeat) fullscreen(); return; }
    if (cmd) { switch (k.key) { case SDLK_O: pick(false); break; case SDLK_F: pick(true); break; case SDLK_X: color(4); break; } return; }
    switch (k.key) {
    case SDLK_SPACE: playPause(); break; case SDLK_N: case SDLK_MEDIA_NEXT_TRACK: click(B_NEXT); break; case SDLK_B: case SDLK_MEDIA_PREVIOUS_TRACK: click(B_PREV); break; case SDLK_MEDIA_PLAY_PAUSE: playPause(); break;
    case SDLK_PLUS: case SDLK_EQUALS: case SDLK_KP_PLUS: volume(.1f); break; case SDLK_MINUS: case SDLK_KP_MINUS: volume(-.1f); break;
    case SDLK_M: if (!k.repeat && !showVis && !updateOpen) openMenu(); break;
    case SDLK_RETURN: if (updateOpen && !showVis) click(updateNew ? B_UPDATE : B_LATER); break;
    case SDLK_AC_BACK: case SDLK_ESCAPE: if (box) click(B_LATER); else if (showVis) visual(false); else if (full) fullscreen(); else if (k.key == SDLK_AC_BACK) SDL_MinimizeWindow(window); break;
    case SDLK_RIGHT: if (showVis) scene(1); break; case SDLK_LEFT: if (showVis) scene(-1); break; case SDLK_UP: if (showVis) speed(1); break; case SDLK_DOWN: if (showVis) speed(-1); break;
    case SDLK_C: if (showVis) color(1); break; case SDLK_E: if (showVis) effect(); break; case SDLK_F11: if (!k.repeat) fullscreen(); break; case SDLK_F1: if (HAS_CD) { menuPick(-1); menuPick(int(menuRows.size()) - 1); } break;
    }
}
static void padButton(int b) {
    if (b == SDL_GAMEPAD_BUTTON_BACK || b == SDL_GAMEPAD_BUTTON_START) { visual(!showVis); return; }
    if (showVis) switch (b) { case SDL_GAMEPAD_BUTTON_DPAD_RIGHT: scene(1); break; case SDL_GAMEPAD_BUTTON_DPAD_LEFT: scene(-1); break; case SDL_GAMEPAD_BUTTON_DPAD_UP: speed(1); break; case SDL_GAMEPAD_BUTTON_DPAD_DOWN: speed(-1); break; case SDL_GAMEPAD_BUTTON_EAST: effect(); break; case SDL_GAMEPAD_BUTTON_WEST: case SDL_GAMEPAD_BUTTON_NORTH: scene(1); break; }
    else if (b == SDL_GAMEPAD_BUTTON_SOUTH || b == SDL_GAMEPAD_BUTTON_EAST) { int i = hit(mx, my); if (i == B_FWD || i == B_REW) nudge(i == B_FWD ? 5 : -5); else if (i) click(i); }
}
static bool SDLCALL leaving(void *, SDL_Event *e) { if (e->type == SDL_EVENT_WILL_ENTER_BACKGROUND) player.pause(true); return true; }     // phones stop drawing in the background, so stop the song too

SDL_AppResult SDL_AppInit(void **, int argc, char **argv) {
    SDL_SetAppMetadata("DiscScope", VERSION, "io.github.justjinx_afk.discscope"); SDL_SetHint(SDL_HINT_ORIENTATIONS, "LandscapeLeft LandscapeRight Portrait PortraitUpsideDown"); SDL_SetHint(SDL_HINT_ANDROID_TRAP_BACK_BUTTON, "1"); SDL_SetHint(SDL_HINT_MAC_CTRL_CLICK_EMULATE_RIGHT_CLICK, "0");
#if defined(__linux__) && !defined(__ANDROID__)
    SDL_SetHint(SDL_HINT_VIDEO_DRIVER, "x11,wayland");      // X11 first, because some Wayland desktops give no title bar
#endif
    if (!SDL_Init(SDL_INIT_VIDEO)) { SDL_Log("%s", SDL_GetError()); return SDL_APP_FAILURE; } SDL_InitSubSystem(SDL_INIT_GAMEPAD); userEvent = SDL_RegisterEvents(1);
    int h = 960; SDL_Rect r; if (SDL_GetDisplayUsableBounds(SDL_GetPrimaryDisplay(), &r)) h = std::max(480, std::min(1440, (r.h - 60) / 240 * 240));
    if (!SDL_CreateWindowAndRenderer("DiscScope", h * 4 / 3, h, SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY | (HAS_CD ? 0 : SDL_WINDOW_FULLSCREEN), &window, &renderer)) { SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "DiscScope", SDL_GetError(), 0); return SDL_APP_FAILURE; }
    SDL_SetWindowMinimumSize(window, 360, 270); SDL_SetRenderVSync(renderer, 1); SDL_SetRenderLogicalPresentation(renderer, W, H, SDL_LOGICAL_PRESENTATION_LETTERBOX);
    if (HAS_CD) SDL_HideCursor(); else pointer = false, mx = my = 0; if (!HAS_CD) scanned = noDrive = true; SDL_AddEventWatch(leaving, 0);
    makeBack(); visual(false); setTitle(L"DiscScope"); player.start(); if (!player.devOk) say(L"No speakers or headphones found."); if (HAS_CD) background(watchDrives, 0); checkForUpdate(false);
#ifdef PHONE_APP
    appleLibrary();
#endif
    vector<wstring> files; for (int i = 1; i < argc; i++) if (argv[i][0] != '-') walk(argv[i], files); if (!files.empty()) addSongs(files);
    return SDL_APP_CONTINUE;
}
SDL_AppResult SDL_AppEvent(void *, SDL_Event *e) {
    static vector<wstring> dropped;
    if (e->type == userEvent) {
        if (e->user.code == MSG_FILES || e->user.code == MSG_LIBRARY) {
            auto v = (vector<wstring> *)e->user.data1; vector<wstring> f; for (auto &p : *v) if (p.find(L"://") != wstring::npos) f.push_back(p); else walk(toUtf8(p), f);
            if (e->user.data2) say(L"Can't open the file picker"); else if (e->user.code == MSG_FILES || !f.empty()) addSongs(f, e->user.code == MSG_FILES); delete v;
        } else arrived(e->user.code, intptr_t(e->user.data2), e->user.data1);
        return SDL_APP_CONTINUE;
    }
    switch (e->type) {
    case SDL_EVENT_QUIT: return SDL_APP_SUCCESS;
    case SDL_EVENT_MOUSE_MOTION: case SDL_EVENT_MOUSE_BUTTON_DOWN: case SDL_EVENT_MOUSE_BUTTON_UP: SDL_ConvertEventToRenderCoordinates(renderer, e); mouse(*e); break;
    case SDL_EVENT_KEY_DOWN: key(e->key); break;
    case SDL_EVENT_DROP_FILE: if (e->drop.data) walk(e->drop.data, dropped); break; case SDL_EVENT_DROP_COMPLETE: if (!dropped.empty()) addSongs(dropped); dropped.clear(); break;
    case SDL_EVENT_GAMEPAD_ADDED: if (!pad) pad = SDL_OpenGamepad(e->gdevice.which); break;
    case SDL_EVENT_GAMEPAD_REMOVED: if (pad && SDL_GetGamepadID(pad) == e->gdevice.which) { SDL_CloseGamepad(pad); pad = 0; } break;
    case SDL_EVENT_GAMEPAD_BUTTON_DOWN: pointer = true; padButton(e->gbutton.button); break;
    case SDL_EVENT_WINDOW_ENTER_FULLSCREEN: full = HAS_CD; break; case SDL_EVENT_WINDOW_LEAVE_FULLSCREEN: full = false; break;
    case SDL_EVENT_DID_ENTER_FOREGROUND: if (player.devOk && !ma_device_is_started(&player.dev)) ma_device_start(&player.dev); break;
    case SDL_EVENT_RENDER_DEVICE_RESET: case SDL_EVENT_RENDER_TARGETS_RESET: if (picture) SDL_DestroyTexture(picture); picture = 0; break;
    }
    return SDL_APP_CONTINUE;
}
SDL_AppResult SDL_AppIterate(void *) {
    if (quitting) return SDL_APP_SUCCESS;
    static Uint64 next = 0; const Uint64 frame = 16666667; Uint64 now = SDL_GetTicksNS(); if (now + 2000000 < next) { SDL_DelayNS(std::min<Uint64>(next - now - 1000000, 8000000)); return SDL_APP_CONTINUE; } next = std::max(next + frame, now);
    static unsigned hold = 0; if (pressed == B_FWD || pressed == B_REW) { if (hold++ % 12 == 0) nudge(pressed == B_FWD ? 3 : -3); } else hold = 0;
    if (pad) {
        auto on = [](SDL_GamepadButton b) { return SDL_GetGamepadButton(pad, b); };
        if (showVis) { if (on(SDL_GAMEPAD_BUTTON_SOUTH) && tick % 4 == 0) color(1); }
        else { mx = std::max(0, std::min(W - 1, mx + 5 * (on(SDL_GAMEPAD_BUTTON_DPAD_RIGHT) - on(SDL_GAMEPAD_BUTTON_DPAD_LEFT)))); my = std::max(0, std::min(H - 1, my + 5 * (on(SDL_GAMEPAD_BUTTON_DPAD_DOWN) - on(SDL_GAMEPAD_BUTTON_DPAD_UP)))); }
    }
    render();
    if (!picture) { picture = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_XRGB8888, SDL_TEXTUREACCESS_STREAMING, W, H); if (!picture) return SDL_APP_CONTINUE; SDL_SetTextureScaleMode(picture, SDL_SCALEMODE_PIXELART); }
    SDL_UpdateTexture(picture, 0, screen, W * 4); SDL_SetRenderDrawColor(renderer, 0, 0, 0, 255); SDL_RenderClear(renderer); SDL_RenderTexture(renderer, picture, 0, 0); SDL_RenderPresent(renderer);
    return SDL_APP_CONTINUE;
}
void SDL_AppQuit(void *, SDL_AppResult) { if (player.devOk) ma_device_uninit(&player.dev); fflush(0); _exit(0); }
