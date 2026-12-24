// DiscScope for Windows: an audio CD and music player with a 1990s console look.
#define _WIN32_WINNT 0x0601
#define NOMINMAX
#include "core.h"
#include <commdlg.h>
#include <shellapi.h>
#include <shlobj.h>
#include <shlwapi.h>
#include <mmsystem.h>

static HWND wnd; static HMENU menu;
enum { IDM_SONGS = 100, IDM_FOLDER, IDM_CLEAR, IDM_CD, IDM_LIST, IDM_EXIT, IDM_PLAYER, IDM_VIS, IDM_FULL, IDM_UP, IDM_DOWN, IDM_HELP, IDM_SCENE, IDM_COLOR, IDM_EFFECT, IDM_FASTER, IDM_SLOWER, IDM_UPDATE };

static void post(int msg, intptr_t a, void *p) { PostMessageW(wnd, UINT(msg), WPARAM(a), LPARAM(p)); }
static void setTitle(const wstring &s) { SetWindowTextW(wnd, s.c_str()); }
static void closeApp() { DestroyWindow(wnd); }
static void openPage(const wchar_t *url) { ShellExecuteW(wnd, L"open", url, 0, 0, SW_SHOWNORMAL); }
static void visualChanged(bool on) { CheckMenuRadioItem(menu, IDM_PLAYER, IDM_VIS, on ? IDM_VIS : IDM_PLAYER, MF_BYCOMMAND); }
static bool earlier(const wstring &a, const wstring &b) { return StrCmpLogicalW(a.c_str(), b.c_str()) < 0; }
static bool foreignText(const wstring &s, int h, vector<uint8_t> &mask, int &w) {
    HDC dc = CreateCompatibleDC(0); HFONT f = CreateFontW(-18, 0, 0, 0, FW_BOLD, 0, 0, 0, DEFAULT_CHARSET, 0, 0, ANTIALIASED_QUALITY, 0, L"Segoe UI"); HGDIOBJ of = SelectObject(dc, f); SIZE z; GetTextExtentPoint32W(dc, s.c_str(), int(s.size()), &z); w = std::max(1, std::min(4000, int(z.cx)));
    BITMAPINFO b = {}; b.bmiHeader = { sizeof(BITMAPINFOHEADER), w, -h, 1, 32, BI_RGB }; uint32_t *bits; HBITMAP bm = CreateDIBSection(dc, &b, 0, (void **)&bits, 0, 0); HGDIOBJ ob = SelectObject(dc, bm);
    SetTextColor(dc, 0xffffff); SetBkColor(dc, 0); TextOutW(dc, 0, 0, s.c_str(), int(s.size())); GdiFlush(); mask.resize(w * h); for (int i = 0; i < w * h; i++) mask[i] = bits[i] >> 8 & 255;
    SelectObject(dc, ob); SelectObject(dc, of); DeleteObject(bm); DeleteObject(f); DeleteDC(dc); return true;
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
static RECT view() { RECT c; GetClientRect(wnd, &c); int w = c.right, h = c.bottom; int vw = std::min(w, h * 4 / 3), vh = vw * 3 / 4; return { (w - vw) / 2, (h - vh) / 2, (w - vw) / 2 + vw, (h - vh) / 2 + vh }; }
static void paint(HDC dc) {
    RECT v = view(), c; GetClientRect(wnd, &c); if (v.right <= v.left) return; HBRUSH k = (HBRUSH)GetStockObject(BLACK_BRUSH);
    RECT e[4] = { { 0,0,c.right,v.top },{ 0,v.bottom,c.right,c.bottom },{ 0,v.top,v.left,v.bottom },{ v.right,v.top,c.right,v.bottom } }; for (auto &r : e) if (r.right > r.left && r.bottom > r.top) FillRect(dc, &r, k);
    BITMAPINFO b = {}; b.bmiHeader = { sizeof(BITMAPINFOHEADER), W, -H, 1, 32, BI_RGB }; SetStretchBltMode(dc, COLORONCOLOR); StretchDIBits(dc, v.left, v.top, v.right - v.left, v.bottom - v.top, 0, 0, W, H, screen, &b, DIB_RGB_COLORS, SRCCOPY);
}

static void fullscreen() {
    static WINDOWPLACEMENT was = { sizeof was }; full = !full; DWORD st = GetWindowLongW(wnd, GWL_STYLE);
    if (full) { GetWindowPlacement(wnd, &was); MONITORINFO m = { sizeof m }; GetMonitorInfoW(MonitorFromWindow(wnd, MONITOR_DEFAULTTONEAREST), &m); SetMenu(wnd, 0); SetWindowLongW(wnd, GWL_STYLE, st & ~WS_OVERLAPPEDWINDOW); SetWindowPos(wnd, HWND_TOP, m.rcMonitor.left, m.rcMonitor.top, m.rcMonitor.right - m.rcMonitor.left, m.rcMonitor.bottom - m.rcMonitor.top, SWP_FRAMECHANGED); }
    else { SetWindowLongW(wnd, GWL_STYLE, st | WS_OVERLAPPEDWINDOW); SetMenu(wnd, menu); SetWindowPlacement(wnd, &was); SetWindowPos(wnd, 0, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_FRAMECHANGED); }
}
static void leaveFullscreen() { if (full) fullscreen(); }
static void command(int id) {
    switch (id) {
    case IDM_SONGS: pickSongs(); break; case IDM_FOLDER: pickFolder(); break;
    case IDM_CLEAR: if (!useCd) { stop(); program.clear(); } songs.clear(); if (!useCd) { page = 0; rebuild(-1); } break;
    case IDM_CD: useList(true); if (!player.loaded && !order.empty()) { fails = 0; playAt(0); } break;
    case IDM_LIST: useList(false); if (!player.loaded && !order.empty()) { fails = 0; playAt(0); } break;
    case IDM_EXIT: DestroyWindow(wnd); break; case IDM_PLAYER: visual(false); break; case IDM_VIS: visual(!showVis); break; case IDM_FULL: fullscreen(); break;
    case IDM_UP: volume(.1f); break; case IDM_DOWN: volume(-.1f); break; case IDM_SCENE: scene(1); break; case IDM_COLOR: color(4); break; case IDM_EFFECT: effect(); break; case IDM_FASTER: speed(1); break; case IDM_SLOWER: speed(-1); break;
    case IDM_UPDATE: askForUpdate(); break;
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
        case VK_RETURN: if (updateOpen && !showVis) click(updateNew ? B_UPDATE : B_LATER); return 0;
        case VK_ESCAPE: if (updateOpen && !showVis) click(B_LATER); else if (showVis) visual(false); else if (full) fullscreen(); return 0;
        case VK_RIGHT: if (showVis) scene(1); return 0; case VK_LEFT: if (showVis) scene(-1); return 0; case VK_UP: if (showVis) speed(1); return 0; case VK_DOWN: if (showVis) speed(-1); return 0;
        case 'C': if (showVis) color(1); return 0; case 'E': if (showVis) effect(); return 0; } break;
    case WM_SYSCOMMAND: if ((w & 0xfff0) == SC_KEYMENU && !l) return 0; break;      // letting go of Alt after Alt+3 must not grab the menu
    case WM_COMMAND: command(LOWORD(w)); return 0;
    case WM_DROPFILES: { HDROP d = (HDROP)w; vector<wstring> f; UINT n = DragQueryFileW(d, ~0u, 0, 0); for (UINT i = 0; i < n; i++) { wstring p(DragQueryFileW(d, i, 0, 0), 0); DragQueryFileW(d, i, &p[0], UINT(p.size() + 1)); walk(p, f); } DragFinish(d); addSongs(f); return 0; }
    case MSG_DISC: case MSG_ENDED: case MSG_FAILED: case MSG_UPDATE: arrived(int(m), intptr_t(w), (void *)l); return 0;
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
    visual(false); render(); ShowWindow(wnd, show); player.start(); if (!player.devOk) say(L"No speakers or headphones found.");
    background(watchDrives, 0); checkForUpdate(false); timeBeginPeriod(1); SetTimer(wnd, 1, 16, 0);
    int argc; wchar_t **argv = CommandLineToArgvW(GetCommandLineW(), &argc); vector<wstring> files; for (int i = 1; i < argc; i++) walk(argv[i], files); if (argc > 1) addSongs(files);
    ACCEL keys[] = { { FALT | FVIRTKEY, '3', IDM_VIS }, { FALT | FVIRTKEY, VK_NUMPAD3, IDM_VIS }, { FCONTROL | FVIRTKEY, 'O', IDM_SONGS }, { FCONTROL | FVIRTKEY, 'F', IDM_FOLDER }, { FVIRTKEY, VK_F11, IDM_FULL }, { FVIRTKEY, VK_F1, IDM_HELP }, { FCONTROL | FVIRTKEY, 'X', IDM_COLOR } };
    HACCEL acc = CreateAcceleratorTableW(keys, 7); MSG m; while (GetMessageW(&m, 0, 0, 0) > 0) if (!TranslateAcceleratorW(wnd, acc, &m)) { TranslateMessage(&m); DispatchMessageW(&m); }
    ExitProcess(0);
}
