// Test build only (-DFAKE_DISC): a pretend drive with 6 audio tracks and 1 data track.
// The disc is "in" while C:\disc.in exists.
static std::wstring cdDrives() { return L"D"; }
static HANDLE cdOpen(wchar_t) { return CreateFileW(L"C:\\disc.in", GENERIC_READ, 7, 0, OPEN_EXISTING, 0, 0); }
static int discReads = 0;
static BOOL cdControl(HANDLE, DWORD code, void *in, DWORD inLen, void *out, DWORD outLen, DWORD *got) {
    if (GetFileAttributesW(L"C:\\disc.in") == INVALID_FILE_ATTRIBUTES) { SetLastError(ERROR_NOT_READY); return 0; }
    static const int st[8] = { 0, 900, 1800, 2700, 3600, 4500, 5400 + 11400, 30000 };
    if (code == 0x24000) {
        BYTE *t = (BYTE *)out; t[2] = 1; t[3] = 7;
        for (int i = 0; i < 8; i++) { int l = st[i] + 150; BYTE *e = t + 4 + i * 8; e[1] = i == 6 ? 0x14 : 0x10; e[2] = i == 7 ? 0xAA : i + 1; e[5] = l / 4500; e[6] = l / 75 % 60; e[7] = l % 75; }
        *got = 4 + 8 * 8; return 1;
    }
    int64_t off = *(int64_t *)in; DWORD n = ((DWORD *)in)[2], mode = ((DWORD *)in)[3];
    if (code != 0x2403E || inLen != 16 || mode != 2 || off % 2048 || n > 27 || outLen < n * 2352 || off / 2048 + n > 5400) { SetLastError(ERROR_INVALID_PARAMETER); return 0; }
    int16_t *o = (int16_t *)out; int64_t f = off / 2048 * 588;
    for (DWORD i = 0; i < n * 588; i++, f++) {
        double s = f / 44100.0, b = fmod(s, .5), a = fmod(s, .125); int note = int(s * 8) % 8; static const double N[8] = { 220,330,440,550,660,880,550,440 };
        double v = .5 * sin(6.2832 * 55 * b) * exp(-b * 9) + .25 * sin(6.2832 * N[note] * a) * exp(-a * 12) + .1 * sin(6.2832 * 3000 * a) * exp(-a * 60); o[i * 2] = o[i * 2 + 1] = int16_t(v * 28000);
    }
    *got = n * 2352; discReads++; return 1;
}
