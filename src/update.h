// Looks at version.txt on GitHub to see if there is a newer DiscScope.
// It only downloads that one text file. Nothing about the user or their music is sent.
#pragma once
#include <winhttp.h>
#include <string>
#include <vector>
#ifndef UPDATE_HOST
#define UPDATE_HOST L"raw.githubusercontent.com"
#define UPDATE_PATH L"/JUSTJINX-afk/discscope/main/version.txt"
#define UPDATE_PORT 443
#endif
#define UPDATE_PAGE L"https://justjinx-afk.github.io/discscope/"
const UINT MSG_UPDATE = WM_APP + 50;

struct UpdateNews { bool ok = false, newer = false; std::string version; std::vector<std::string> notes; };

// "2.10" is newer than "2.9", and "2.1" is the same as "2.1.0".
static std::vector<int> versionParts(const std::string &s) {
    std::vector<int> v(1, 0); if (s.empty() || s.size() > 20 || s[0] == '.' || s.back() == '.') return {};
    for (size_t i = 0; i < s.size(); i++) { if (s[i] == '.') { if (s[i - 1] == '.') return {}; v.push_back(0); } else if (s[i] >= '0' && s[i] <= '9' && v.back() < 100000) v.back() = v.back() * 10 + s[i] - '0'; else return {}; }
    while (v.size() > 1 && !v.back()) v.pop_back(); return v;
}
// The file lists versions, newest first, each followed by "- what's new" lines.
// Notes are collected for every version newer than this one, so skipping a version loses nothing.
static UpdateNews readUpdate(const std::string &file, const std::string &mine) {
    UpdateNews n; auto have = versionParts(mine); size_t at = 0;
    while (at < file.size()) {
        size_t e = std::min(file.find('\n', at), file.size()); std::string l = file.substr(at, e - at); at = e + 1;
        while (!l.empty() && (unsigned char)l.back() <= ' ') l.pop_back(); if (l.empty()) continue;
        if (n.ok && l[0] == '-') { l.erase(0, 1); while (!l.empty() && l[0] == ' ') l.erase(0, 1); if (n.newer && !l.empty()) n.notes.push_back(l); continue; }
        auto v = versionParts(l); if (v.empty()) { if (!n.ok) return n; continue; }
        if (v <= have) { n.ok = true; break; }
        if (!n.ok) n.version = l; n.ok = n.newer = true;
    }
    return n;
}
static bool fetchUpdate(std::string &out) {
    struct H { HINTERNET h; ~H() { if (h) WinHttpCloseHandle(h); } };
#ifdef UPDATE_PROXY
    H s { WinHttpOpen(L"DiscScope", WINHTTP_ACCESS_TYPE_NAMED_PROXY, UPDATE_PROXY, 0, 0) };
#else
    H s { WinHttpOpen(L"DiscScope", 4 /* automatic proxy, Windows 8.1 and later */, 0, 0, 0) }; if (!s.h) s.h = WinHttpOpen(L"DiscScope", WINHTTP_ACCESS_TYPE_DEFAULT_PROXY, 0, 0, 0);
#endif
    if (!s.h) return false; WinHttpSetTimeouts(s.h, 8000, 8000, 8000, 8000); DWORD tls = 0x800; WinHttpSetOption(s.h, WINHTTP_OPTION_SECURE_PROTOCOLS, &tls, sizeof tls);
    H c { WinHttpConnect(s.h, UPDATE_HOST, UPDATE_PORT, 0) }; if (!c.h) return false;
    H r { WinHttpOpenRequest(c.h, L"GET", UPDATE_PATH, 0, 0, 0, WINHTTP_FLAG_REFRESH | (UPDATE_PORT == 443 ? WINHTTP_FLAG_SECURE : 0)) }; if (!r.h) return false;
    if (!WinHttpSendRequest(r.h, 0, 0, 0, 0, 0, 0) || !WinHttpReceiveResponse(r.h, 0)) return false;
    DWORD code = 0, z = sizeof code; if (!WinHttpQueryHeaders(r.h, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, 0, &code, &z, 0) || code != 200) return false;
    char b[2048]; DWORD got; while (out.size() < 32768) { if (!WinHttpReadData(r.h, b, sizeof b, &got)) return false; if (!got) break; out.append(b, got); } return true;
}
struct UpdateAsk { HWND wnd; bool byHand; };
static DWORD WINAPI updateThread(void *p) {
    UpdateAsk a = *(UpdateAsk *)p; delete (UpdateAsk *)p; std::string f; UpdateNews *n = new UpdateNews; if (fetchUpdate(f)) *n = readUpdate(f, VERSION);
    if (!PostMessageW(a.wnd, MSG_UPDATE, a.byHand, (LPARAM)n)) delete n; return 0;
}
static void checkForUpdate(HWND wnd, bool byHand) { HANDLE t = CreateThread(0, 0, updateThread, new UpdateAsk { wnd, byHand }, 0, 0); if (t) CloseHandle(t); }
