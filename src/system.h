// The few things that differ between Windows and everything else.
#pragma once
#include <string>
#include <vector>
#include <cstdint>
#include <cstring>
#include <cwctype>
#ifdef _WIN32
#include <windows.h>
struct Lock { CRITICAL_SECTION c; Lock() { InitializeCriticalSection(&c); } };
struct Hold { Lock &l; Hold(Lock &x) : l(x) { EnterCriticalSection(&l.c); } ~Hold() { LeaveCriticalSection(&l.c); } };
static void nap(int ms) { Sleep(ms); }
struct Job { void (*f)(void *); void *p; };
static void background(void (*f)(void *), void *p) { HANDLE t = CreateThread(0, 0, [](void *q) -> DWORD { Job j = *(Job *)q; delete (Job *)q; j.f(j.p); return 0; }, new Job { f, p }, 0, 0); if (t) CloseHandle(t); }
#else
#ifdef OLD_PHONE
#include <pthread.h>
#else
#include <mutex>
#include <thread>
#include <chrono>
#endif
#include <cerrno>
#include <dirent.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>
#ifdef OLD_PHONE
struct Lock { pthread_mutex_t m; Lock() { pthread_mutex_init(&m, 0); } };
struct Hold { Lock &l; Hold(Lock &x) : l(x) { pthread_mutex_lock(&l.m); } ~Hold() { pthread_mutex_unlock(&l.m); } };
static void nap(int ms) { usleep(ms * 1000); }
struct Job { void (*f)(void *); void *p; };
static void background(void (*f)(void *), void *p) { pthread_t t; if (!pthread_create(&t, 0, [](void *q) -> void * { Job j = *(Job *)q; delete (Job *)q; j.f(j.p); return 0; }, new Job { f, p })) pthread_detach(t); }
#else
struct Lock { std::mutex m; };
struct Hold { std::lock_guard<std::mutex> g; Hold(Lock &x) : g(x.m) {} };
static void nap(int ms) { std::this_thread::sleep_for(std::chrono::milliseconds(ms)); }
static void background(void (*f)(void *), void *p) { std::thread(f, p).detach(); }
#endif
#endif

// UTF-8 to wide text and back. Bytes that aren't valid UTF-8 survive the round trip,
// so a song with a strangely encoded file name can still be opened.
static std::wstring fromUtf8(const std::string &s) {
    std::wstring o;
    for (size_t i = 0; i < s.size();) {
        unsigned c = (unsigned char)s[i]; int n = c < 0x80 ? 0 : c >= 0xC2 && c < 0xE0 ? 1 : c >= 0xE0 && c < 0xF0 ? 2 : c >= 0xF0 && c < 0xF5 ? 3 : -1; unsigned v = n < 1 ? c : c & (0x3F >> n);
        bool ok = n >= 0 && i + n < s.size(); for (int k = 1; ok && k <= n; k++) { unsigned d = (unsigned char)s[i + k]; if ((d & 0xC0) != 0x80) ok = false; v = v << 6 | (d & 0x3F); }
        if (ok && ((n == 2 && (v < 0x800 || (v >= 0xD800 && v < 0xE000))) || (n == 3 && (v < 0x10000 || v > 0x10FFFF)))) ok = false;
        if (!ok) { o += wchar_t(0xDC00 + c); i++; continue; }
        if (sizeof(wchar_t) == 2 && v > 0xFFFF) { v -= 0x10000; o += wchar_t(0xD800 + (v >> 10)); o += wchar_t(0xDC00 + (v & 0x3FF)); } else o += wchar_t(v);
        i += n + 1;
    }
    return o;
}
#ifndef _WIN32
static std::string toUtf8(const std::wstring &s) {
    std::string o;
    for (wchar_t w : s) {
        unsigned v = unsigned(w); if (v >= 0xDC80 && v <= 0xDCFF) { o += char(v - 0xDC00); continue; }
        if (v < 0x80) o += char(v); else if (v < 0x800) { o += char(0xC0 | v >> 6); o += char(0x80 | (v & 63)); }
        else if (v < 0x10000) { o += char(0xE0 | v >> 12); o += char(0x80 | (v >> 6 & 63)); o += char(0x80 | (v & 63)); }
        else { o += char(0xF0 | v >> 18); o += char(0x80 | (v >> 12 & 63)); o += char(0x80 | (v >> 6 & 63)); o += char(0x80 | (v & 63)); }
    }
    return o;
}
#endif
// Messages from other threads to the main one. Each program (main.cpp, sdl.cpp) delivers them its own way.
enum { MSG_DISC = 0x8001, MSG_ENDED, MSG_FAILED, MSG_UPDATE = 0x8032 };
static void post(int msg, intptr_t a, void *p);
