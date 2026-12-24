// CD drives on Linux and Mac, behind the same three calls the Windows version uses.
#pragma once
typedef unsigned DWORD; typedef unsigned char BYTE; typedef intptr_t HANDLE;
#ifndef __OBJC__
typedef int BOOL;
#endif
const HANDLE INVALID_HANDLE_VALUE = -1;
static void CloseHandle(HANDLE h) { close(int(h)); }
#if defined(__linux__) && !defined(__ANDROID__)
#include <linux/cdrom.h>
#include <sys/ioctl.h>
static std::string cdPath(wchar_t d) { return "/dev/sr" + std::to_string(int(d) - 'A'); }
static std::wstring cdDrives() { std::wstring r; struct stat s; for (wchar_t d = 'A'; d < 'I'; d++) if (!stat(cdPath(d).c_str(), &s) && S_ISBLK(s.st_mode)) r += d; return r; }
static HANDLE cdOpen(wchar_t d) { return open(cdPath(d).c_str(), O_RDONLY | O_NONBLOCK | O_CLOEXEC); }
static bool cdGone() { return errno == ENOMEDIUM || errno == ENXIO || errno == ENODEV || errno == EBADF; }
static BOOL cdControl(HANDLE h, DWORD code, void *in, DWORD, void *out, DWORD, DWORD *got) {
    if (code == 0x24000) {          // table of contents, laid out the way Windows does it
        cdrom_tochdr th; if (ioctl(int(h), CDROMREADTOCHDR, &th)) return 0; BYTE *t = (BYTE *)out; t[2] = th.cdth_trk0; t[3] = th.cdth_trk1; int n = t[3] - t[2] + 1; if (n < 1 || n > 99) return 0;
        for (int i = 0; i <= n; i++) { cdrom_tocentry e = {}; e.cdte_track = i == n ? CDROM_LEADOUT : t[2] + i; e.cdte_format = CDROM_MSF; if (ioctl(int(h), CDROMREADTOCENTRY, &e)) return 0; BYTE *q = t + 4 + i * 8; q[1] = BYTE(e.cdte_adr << 4 | e.cdte_ctrl); q[2] = e.cdte_track; q[5] = e.cdte_addr.msf.minute; q[6] = e.cdte_addr.msf.second; q[7] = e.cdte_addr.msf.frame; }
        *got = 4 + (n + 1) * 8; return 1;
    }
    cdrom_read_audio r = {}; r.addr.lba = int(*(int64_t *)in / 2048); r.addr_format = CDROM_LBA; r.nframes = int(((DWORD *)in)[2]); r.buf = (BYTE *)out;
    if (ioctl(int(h), CDROMREADAUDIO, &r)) return 0; *got = r.nframes * 2352; return 1;
}
#else
#ifdef MAC_DISC
static std::string macDisc();        // where the CD is mounted, in sdl.cpp
static std::wstring cdDrives() { return macDisc().empty() ? L"" : L"m"; }
#else
static std::wstring cdDrives() { return L""; }
#endif
static HANDLE cdOpen(wchar_t) { return INVALID_HANDLE_VALUE; }
static bool cdGone() { return true; }
static BOOL cdControl(HANDLE, DWORD, void *, DWORD, void *, DWORD, DWORD *) { return 0; }
#endif
