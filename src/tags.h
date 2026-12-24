// Reads the title, artist and album stored inside a song: MP3, FLAC, OGG, M4A and WAV.
#pragma once
#include "system.h"
#include <algorithm>
#ifdef _WIN32
struct FileIn {
    FILE *f; int64_t size = 0; FileIn(const std::wstring &p) { f = _wfopen(p.c_str(), L"rb"); if (f) { _fseeki64(f, 0, SEEK_END); size = _ftelli64(f); } } ~FileIn() { if (f) fclose(f); }
    std::string at(int64_t o, int64_t n) { if (!f || o < 0 || n <= 0 || o >= size) return ""; std::string s(size_t(std::min(n, size - o)), 0); _fseeki64(f, o, SEEK_SET); s.resize(fread(&s[0], 1, s.size(), f)); return s; }
};
#else
struct FileIn { void *f; int64_t size = 0; FileIn(const std::wstring &p); ~FileIn(); std::string at(int64_t o, int64_t n); };     // in sdl.cpp
#endif
struct Tags { std::wstring title, artist, album; };

static unsigned be(const std::string &s, size_t o, int n) { unsigned v = 0; for (int i = 0; i < n; i++) v = v << 8 | (o + i < s.size() ? (unsigned char)s[o + i] : 0); return v; }
static unsigned le32(const std::string &s, size_t o) { unsigned v = 0; for (int i = 3; i >= 0; i--) v = v << 8 | (o + i < s.size() ? (unsigned char)s[o + i] : 0); return v; }
static std::wstring tidy(std::wstring s) {
    s = s.substr(0, s.find(L'\0')); for (auto &c : s) if (c < 32) c = L' ';
    while (!s.empty() && s.back() == L' ') s.pop_back(); s.erase(0, s.find_first_not_of(L' ')); if (s.size() > 300) s.resize(300); return s;
}
static std::wstring latin(const std::string &s) { std::wstring o; for (unsigned char c : s) o += wchar_t(c); return tidy(o); }
static std::wstring id3Text(const std::string &s) {
    if (s.empty()) return L""; int e = s[0]; std::string b = s.substr(1); if (e == 0) return latin(b); if (e == 3) return tidy(fromUtf8(b));
    bool little = false; size_t i = 0; if (e == 1 && b.size() > 1) { little = (unsigned char)b[0] == 0xFF; i = 2; } std::wstring o;
    for (; i + 1 < b.size(); i += 2) {
        auto unit = [&](size_t k) { unsigned x = (unsigned char)b[k], y = (unsigned char)b[k + 1]; return little ? y << 8 | x : x << 8 | y; }; unsigned v = unit(i); if (!v) break;
        if (sizeof(wchar_t) == 4 && v >= 0xD800 && v < 0xDC00 && i + 3 < b.size()) { unsigned w = unit(i + 2); if (w >= 0xDC00 && w < 0xE000) { v = 0x10000 + ((v - 0xD800) << 10) + (w - 0xDC00); i += 2; } }
        o += wchar_t(v);
    }
    return tidy(o);
}
static void id3(FileIn &f, Tags &t) {
    std::string h = f.at(0, 10); auto safe = [](const std::string &s, size_t o) { unsigned v = 0; for (int i = 0; i < 4; i++) v = v << 7 | (o + i < s.size() ? s[o + i] & 127 : 0); return v; };
    if (h.size() == 10 && !h.compare(0, 3, "ID3")) {
        int ver = h[3], flags = h[5]; int64_t at = 10, end = std::min<int64_t>(f.size, 10 + int64_t(safe(h, 6))); int hl = ver == 2 ? 6 : 10;
        if ((flags & 64) && ver > 2) { std::string x = f.at(10, 4); at += ver == 4 ? safe(x, 0) : be(x, 0, 4) + 4; }
        for (int i = 0; i < 400 && at + hl <= end; i++) {
            std::string k = f.at(at, hl); if (int(k.size()) < hl || k[0] < 'A') break; int64_t n = ver == 2 ? be(k, 3, 3) : ver == 4 ? safe(k, 4) : be(k, 4, 4); if (n <= 0 || at + hl + n > end) break;
            std::string id = k.substr(0, ver == 2 ? 3 : 4); std::wstring *w = id == "TIT2" || id == "TT2" ? &t.title : id == "TPE1" || id == "TP1" ? &t.artist : id == "TALB" || id == "TAL" ? &t.album : 0;
            if (w && n < 65536) {
                std::string d = f.at(at + hl, n); int skip = ver == 4 && (k[9] & 1) ? 4 : 0; bool stuffed = ver == 4 ? (k[9] & 2) || (flags & 128) : (flags & 128) != 0; bool packed = ver == 4 ? (k[9] & 12) != 0 : ver == 3 && (k[9] & 0xC0);
                if (skip && int(d.size()) > skip) d.erase(0, skip);
                if (stuffed) { std::string u; for (size_t j = 0; j < d.size(); j++) { u += d[j]; if ((unsigned char)d[j] == 0xFF && j + 1 < d.size() && !d[j + 1]) j++; } d = u; }
                if (!packed) *w = id3Text(d);
            }
            at += hl + n;
        }
    }
    std::string v = f.at(f.size - 128, 128); if (v.size() == 128 && !v.compare(0, 3, "TAG")) { if (t.title.empty()) t.title = latin(v.substr(3, 30)); if (t.artist.empty()) t.artist = latin(v.substr(33, 30)); if (t.album.empty()) t.album = latin(v.substr(63, 30)); }
}
static void comments(const std::string &s, Tags &t) {      // "TITLE=..." lines, used by FLAC and OGG
    size_t at = 4 + size_t(le32(s, 0)); unsigned n = le32(s, at); at += 4;
    for (unsigned i = 0; i < n && i < 2000 && at + 4 <= s.size(); i++) {
        size_t l = le32(s, at); at += 4; if (l > s.size() - at) break; std::string c = s.substr(at, l); at += l; size_t q = c.find('='); if (q == std::string::npos) continue;
        std::string k = c.substr(0, q); for (auto &x : k) x = char(toupper((unsigned char)x)); std::wstring *w = k == "TITLE" ? &t.title : k == "ARTIST" ? &t.artist : k == "ALBUM" ? &t.album : 0; if (w && w->empty()) *w = tidy(fromUtf8(c.substr(q + 1)));
    }
}
static void m4a(FileIn &f, int64_t at, int64_t end, int depth, Tags &t, std::wstring *into = 0) {
    for (int i = 0; i < 500 && at + 8 <= end; i++) {
        std::string h = f.at(at, 16); if (h.size() < 8) return; int64_t n = be(h, 0, 4), hl = 8; std::string id = h.substr(4, 4); if (n == 1) { n = int64_t(be(h, 8, 4)) << 32 | be(h, 12, 4); hl = 16; } if (!n) n = end - at; if (n < hl || n > end - at) return;
        if (into) { if (id == "data" && n - hl > 8 && n < 65536) *into = tidy(fromUtf8(f.at(at + hl + 8, n - hl - 8))); }
        else if (depth < 6) { if (id == "moov" || id == "udta" || id == "ilst") m4a(f, at + hl, at + n, depth + 1, t); else if (id == "meta") m4a(f, at + hl + 4, at + n, depth + 1, t);
            else { std::wstring *w = id == "\xA9nam" ? &t.title : id == "\xA9" "ART" ? &t.artist : id == "\xA9" "alb" ? &t.album : 0; if (w) m4a(f, at + hl, at + n, 6, t, w); } }
        at += n;
    }
}
static Tags readTags(const std::wstring &path) {
    Tags t; FileIn f(path); std::string h = f.at(0, 12); if (h.size() < 12) return t; int64_t base = 0;
    if (!h.compare(0, 3, "ID3")) { unsigned n = 0; for (int i = 6; i < 10; i++) n = n << 7 | (h[i] & 127); if (f.at(10 + int64_t(n), 4) == "fLaC") base = 10 + int64_t(n); }
    if (base || !h.compare(0, 4, "fLaC")) { int64_t at = base + 4; for (int i = 0; i < 200; i++) { std::string b = f.at(at, 4); if (b.size() < 4) break; int64_t n = be(b, 1, 3); if ((b[0] & 127) == 4) { comments(f.at(at + 4, std::min<int64_t>(n, 1 << 20)), t); break; } if (b[0] & 128) break; at += 4 + n; } }
    else if (!h.compare(0, 4, "OggS")) {        // the comments are the second packet
        std::string s = f.at(0, 1 << 18), p; int packet = 0; size_t at = 0;
        while (packet < 2 && at + 27 <= s.size() && !s.compare(at, 4, "OggS")) { int n = (unsigned char)s[at + 26]; size_t d = at + 27 + n; for (int i = 0; i < n && packet < 2 && at + 27 + i < s.size(); i++) { size_t l = (unsigned char)s[at + 27 + i]; if (packet == 1 && d < s.size()) p += s.substr(d, l); d += l; if (l < 255) packet++; } if (packet < 2) at = d; }
        if (p.size() > 7 && !p.compare(1, 6, "vorbis")) comments(p.substr(7), t); else if (!p.compare(0, 8, "OpusTags")) comments(p.substr(8), t);
    }
    else if (!h.compare(4, 4, "ftyp")) m4a(f, 0, f.size, 0, t);
    else if (!h.compare(0, 4, "RIFF")) {
        int64_t at = 12; for (int i = 0; i < 200; i++) { std::string c = f.at(at, 12); if (c.size() < 8) break; int64_t n = le32(c, 4);
            if (!c.compare(0, 4, "LIST") && c.size() == 12 && !c.compare(8, 4, "INFO")) { std::string s = f.at(at + 12, std::min<int64_t>(n - 4, 65536)); for (size_t k = 0; k + 8 <= s.size();) { size_t l = le32(s, k + 4); std::string id = s.substr(k, 4); std::wstring *w = id == "INAM" ? &t.title : id == "IART" ? &t.artist : id == "IPRD" ? &t.album : 0; if (l > s.size() - k - 8) break; if (w) { std::string v = s.substr(k + 8, l); std::wstring u = fromUtf8(v); bool good = true; for (wchar_t x : u) if (x >= 0xDC00 && x < 0xE000) good = false; *w = good ? tidy(u) : latin(v); } k += 8 + l + (l & 1); } }
            at += 8 + n + (n & 1); }
    }
    else id3(f, t);
    return t;
}
