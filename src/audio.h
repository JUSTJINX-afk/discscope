// CD reading, song decoding and playback.
#pragma once
#include "system.h"
#ifdef _WIN32
#include <mfapi.h>
#include <mfidl.h>
#include <mfreadwrite.h>
#endif
#define STB_VORBIS_HEADER_ONLY
#include "stb_vorbis.c"
#define MA_NO_ENCODING
#define MA_NO_GENERATION
#ifdef _WIN32
#define MINIAUDIO_IMPLEMENTATION      // elsewhere sound.c holds it
#endif
#include "miniaudio.h"

struct Track { std::wstring title, path, artist, album; bool read = false; wchar_t drive = 0; int num = 0; unsigned start = 0, sectors = 0; bool bad = false; };
static Lock driveLock, ringLock;

// ------------------------------------------------------------ CD drive
const int SECTOR = 2352, FPS = 588, BLOCK = 20;   // bytes and audio frames in a sector; sectors per read
#if defined(FAKE_DISC)
#include "fakedisc.h"
#elif !defined(_WIN32)
#include "cdposix.h"
#else
static std::wstring cdDrives() {
    std::wstring r; DWORD m = GetLogicalDrives();
    for (int i = 0; i < 26; i++) if (m >> i & 1) { wchar_t p[] = { wchar_t('A' + i), ':', '\\', 0 }; if (GetDriveTypeW(p) == DRIVE_CDROM) r += wchar_t('A' + i); }
    return r;
}
static HANDLE cdOpen(wchar_t d) {
    wchar_t p[] = { '\\', '\\', '.', '\\', d, ':', 0 };
    return CreateFileW(p, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, 0, OPEN_EXISTING, 0, 0);
}
static BOOL cdControl(HANDLE h, DWORD code, void *in, DWORD inLen, void *out, DWORD outLen, DWORD *got) {
    return DeviceIoControl(h, code, in, inLen, out, outLen, got, 0);
}
#endif
#ifdef _WIN32
static bool cdGone() { DWORD e = GetLastError(); return e == ERROR_NOT_READY || e == ERROR_MEDIA_CHANGED || e == ERROR_NO_MEDIA_IN_DRIVE || e == ERROR_INVALID_HANDLE; }
#endif

#ifdef MAC_DISC
static bool macToc(std::vector<Track> &out);     // in sdl.cpp
#endif
static bool readToc(wchar_t d, std::vector<Track> &out) {
#ifdef MAC_DISC
    if (d == L'm') return macToc(out);
#endif
    HANDLE h = cdOpen(d); if (h == INVALID_HANDLE_VALUE) return false;
    BYTE t[804] = {}; DWORD got = 0; BOOL ok;
    { Hold k(driveLock); ok = cdControl(h, 0x24000, 0, 0, t, sizeof t, &got); }   // IOCTL_CDROM_READ_TOC
    CloseHandle(h);
    int n = t[3] - t[2] + 1;
    if (!ok || n < 1 || n > 99 || got < DWORD(4 + (n + 1) * 8)) return false;
    auto at = [&](int i) { BYTE *e = t + 4 + i * 8; return (e[5] * 60 + e[6]) * 75 + e[7] - 150; };
    auto data = [&](int i) { return i < n && (t[4 + i * 8 + 1] & 4); };
    for (int i = 0; i < n; i++) {
        if (data(i)) continue;
        int s = at(i), e = at(i + 1);
        if (data(i + 1) && e - 11400 > s) e -= 11400;       // gap before the data part of an enhanced CD
        if (e <= s) continue;
        Track k; k.drive = d; k.num = t[4 + i * 8 + 2]; k.start = s; k.sectors = e - s;
        k.title = L"Track " + std::to_wstring(k.num); out.push_back(k);
    }
    return !out.empty();
}

// ------------------------------------------------------------- sources
struct Source { virtual ~Source() {} virtual int read(int16_t *o, int frames) = 0; virtual void seek(int64_t f) = 0; int64_t length = 0; };

struct CdSource : Source {      // read() returns -1 when the disc is gone
    HANDLE h; unsigned start, count, at = 0; int bad = 0;
    CdSource(const Track &t) : start(t.start), count(t.sectors) { h = cdOpen(t.drive); length = int64_t(count) * FPS; }
    ~CdSource() { if (h != INVALID_HANDLE_VALUE) CloseHandle(h); }
    void seek(int64_t f) override { at = unsigned(f / FPS); }
    int read(int16_t *o, int frames) override {
        int n = frames / FPS; if (n > BLOCK) n = BLOCK; if (n > int(count - at)) n = count - at;
        if (n <= 0) return 0;
#pragma pack(push, 1)
        struct { int64_t offset; DWORD sectors, mode; } q = { int64_t(start + at) * 2048, DWORD(n), 2 };   // 2 = CD audio
#pragma pack(pop)
        DWORD got = 0; bool ok = false;
        for (int i = 0; i < 3 && !ok; i++) {
            Hold k(driveLock);
            ok = cdControl(h, 0x2403E, &q, sizeof q, o, n * SECTOR, &got) && got == DWORD(n * SECTOR);     // IOCTL_CDROM_RAW_READ
            if (!ok && cdGone()) return -1;
        }
        if (ok) bad = 0;
        else { if (++bad > 25) return -1; memset(o, 0, n * SECTOR); }     // scratch: short silence
        at += n; return n * FPS;
    }
};

#ifdef _WIN32
struct FileSource : Source {
    ma_decoder d; bool ok;
    FileSource(const std::wstring &p) {
        ma_decoder_config c = ma_decoder_config_init(ma_format_s16, 2, 44100); ok = ma_decoder_init_file_w(p.c_str(), &c, &d) == MA_SUCCESS;
#else
struct FileSource : Source {        // sdl.cpp opens the file, because phones hand out songs that aren't plain files
    ma_decoder d; bool ok; void *io;
    static void *ioOpen(const std::string &p); static void ioClose(void *io);
    static ma_result ioRead(ma_decoder *d, void *o, size_t n, size_t *got); static ma_result ioSeek(ma_decoder *d, ma_int64 to, ma_seek_origin from);
    FileSource(const std::wstring &p) {
        ma_decoder_config c = ma_decoder_config_init(ma_format_s16, 2, 44100); io = ioOpen(toUtf8(p)); ok = io && ma_decoder_init(ioRead, ioSeek, io, &c, &d) == MA_SUCCESS;
#endif
        ma_uint64 n = 0; if (ok) { ma_decoder_get_length_in_pcm_frames(&d, &n); length = n; }
    }
#ifdef _WIN32
    ~FileSource() { if (ok) ma_decoder_uninit(&d); }
#else
    ~FileSource() { if (ok) ma_decoder_uninit(&d); if (io) ioClose(io); }
#endif
    void seek(int64_t f) override { ma_decoder_seek_to_pcm_frame(&d, f); }
    int read(int16_t *o, int n) override { ma_uint64 g = 0; ma_decoder_read_pcm_frames(&d, o, n, &g); return int(g); }
};

#ifdef _WIN32
struct WinSource : Source {     // M4A, AAC and WMA through the decoders built into Windows
    IMFSourceReader *r = 0; std::vector<int16_t> buf; size_t used = 0; bool end = false;
    WinSource(const std::wstring &p) {
        static HMODULE a = LoadLibraryW(L"mfplat.dll"), b = LoadLibraryW(L"mfreadwrite.dll");
        if (!a || !b) return;
        auto startup = (HRESULT(WINAPI *)(ULONG, DWORD))(void *)GetProcAddress(a, "MFStartup");
        auto mkType = (HRESULT(WINAPI *)(IMFMediaType **))(void *)GetProcAddress(a, "MFCreateMediaType");
        auto mkReader = (HRESULT(WINAPI *)(LPCWSTR, IMFAttributes *, IMFSourceReader **))(void *)GetProcAddress(b, "MFCreateSourceReaderFromURL");
        if (!startup || !mkType || !mkReader) return;
        static HRESULT up = startup(MF_VERSION, 0);
        IMFMediaType *t = 0;
        if (FAILED(up) || FAILED(mkReader(p.c_str(), 0, &r))) { r = 0; return; }
        mkType(&t); t->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Audio); t->SetGUID(MF_MT_SUBTYPE, MFAudioFormat_PCM);
        t->SetUINT32(MF_MT_AUDIO_BITS_PER_SAMPLE, 16); t->SetUINT32(MF_MT_AUDIO_NUM_CHANNELS, 2); t->SetUINT32(MF_MT_AUDIO_SAMPLES_PER_SECOND, 44100);
        t->SetUINT32(MF_MT_AUDIO_BLOCK_ALIGNMENT, 4); t->SetUINT32(MF_MT_AUDIO_AVG_BYTES_PER_SECOND, 176400);
        r->SetStreamSelection(MF_SOURCE_READER_ALL_STREAMS, FALSE); r->SetStreamSelection(MF_SOURCE_READER_FIRST_AUDIO_STREAM, TRUE);
        HRESULT hr = r->SetCurrentMediaType(MF_SOURCE_READER_FIRST_AUDIO_STREAM, 0, t); t->Release();
        if (FAILED(hr)) { r->Release(); r = 0; return; }
        PROPVARIANT v; PropVariantInit(&v);
        if (SUCCEEDED(r->GetPresentationAttribute(MF_SOURCE_READER_MEDIASOURCE, MF_PD_DURATION, &v))) length = int64_t(v.uhVal.QuadPart / 1e7 * 44100);
    }
    ~WinSource() { if (r) r->Release(); }
    void seek(int64_t f) override { PROPVARIANT v; PropVariantInit(&v); v.vt = VT_I8; v.hVal.QuadPart = int64_t(f / 44100.0 * 1e7); GUID z = {}; r->SetCurrentPosition(z, v); buf.clear(); used = 0; end = false; }
    int read(int16_t *o, int n) override {
        while (used == buf.size() && !end) {
            DWORD fl = 0; IMFSample *s = 0; buf.clear(); used = 0;
            if (FAILED(r->ReadSample(MF_SOURCE_READER_FIRST_AUDIO_STREAM, 0, 0, &fl, 0, &s)) || (fl & MF_SOURCE_READERF_ENDOFSTREAM)) end = true;
            if (!s) continue;
            IMFMediaBuffer *b = 0; BYTE *p; DWORD l;
            if (SUCCEEDED(s->ConvertToContiguousBuffer(&b)) && SUCCEEDED(b->Lock(&p, 0, &l))) { buf.assign((int16_t *)p, (int16_t *)p + l / 4 * 2); b->Unlock(); }
            if (b) b->Release();
            s->Release();
        }
        int k = int((buf.size() - used) / 2); if (k > n) k = n;
        if (k) memcpy(o, &buf[used], k * 4);
        used += k * 2; return k;
    }
};

#endif
#ifdef OLD_PHONE
void *musicOpen(const char *url, int64_t *length); int musicRead(void *f, int16_t *o, int frames); void musicSeek(void *f, int64_t to); void musicClose(void *f);     // old.mm
struct MusicSource : Source {       // songs in the Music app
    void *r; MusicSource(const std::wstring &p) { r = musicOpen(toUtf8(p).c_str(), &length); }
    ~MusicSource() { if (r) musicClose(r); }
    void seek(int64_t f) override { musicSeek(r, f); }
    int read(int16_t *o, int n) override { return musicRead(r, o, n); }
};
#endif
#ifdef __APPLE__
void *appleOpen(const char *path, int64_t *length); int appleRead(void *f, int16_t *o, int frames); void appleSeek(void *f, int64_t to); void appleClose(void *f);     // apple.mm
struct AppleSource : Source {       // M4A and AAC through the decoders built into Apple devices
    void *r; AppleSource(const std::wstring &p) { r = appleOpen(toUtf8(p).c_str(), &length); }
    ~AppleSource() { if (r) appleClose(r); }
    void seek(int64_t f) override { appleSeek(r, f); }
    int read(int16_t *o, int n) override { return appleRead(r, o, n); }
};
#endif

static bool hasExt(const std::wstring &p, const wchar_t *list) {
    size_t d = p.rfind(L'.'); if (d == std::wstring::npos) return false;
    std::wstring e = p.substr(d) + L"."; for (auto &c : e) c = towlower(c);
    return wcsstr(list, e.c_str()) != 0;
}
static Source *openTrack(const Track &t) {
    if (t.drive && t.path.empty()) { auto s = new CdSource(t); if (s->h != INVALID_HANDLE_VALUE) return s; delete s; return 0; }
#ifdef OLD_PHONE
    if (t.path.compare(0, 13, L"ipod-library:") == 0) { auto s = new MusicSource(t.path); if (s->r) return s; delete s; return 0; }
#endif
    if (!hasExt(t.path, L".m4a.aac.wma.mp4.")) { auto s = new FileSource(t.path); if (s->ok) return s; delete s; }
#ifdef _WIN32
    auto s = new WinSource(t.path); if (s->r) return s; delete s;
#elif defined(__APPLE__)
    auto s = new AppleSource(t.path); if (s->r) return s; delete s;
#endif
    return 0;
}

// -------------------------------------------------------------- player
#ifdef OLD_PHONE
static bool oldSoundStart();      // in old.mm
#endif
struct Player {
    enum { RING = 44100 * 3, VIEW = 2048 };
#ifndef OLD_PHONE
    ma_device dev;
#endif
    bool devOk = false;
    int16_t ring[RING * 2]; int head = 0, fill = 0;
    Track want; int seq = 0, seekSeq = 0; int64_t seekTo = 0, pos = 0, length = 0;
    bool playing = false, eof = false, told = false, loaded = false; float volume = .9f;
    float view[VIEW] = {}; int viewAt = 0;

#ifndef OLD_PHONE
    static void callback(ma_device *d, void *o, const void *, ma_uint32 n) { ((Player *)d->pUserData)->pull((int16_t *)o, n); }
#endif
    void pull(int16_t *o, int n) {
        Hold k(ringLock); int got = 0;
        if (playing) for (; got < n && fill; got++, fill--) {
            int16_t *s = ring + head * 2; head = (head + 1) % RING; pos++;
            view[viewAt] = (s[0] + s[1]) / 65536.f; viewAt = (viewAt + 1) % VIEW;
            o[got * 2] = int16_t(s[0] * volume); o[got * 2 + 1] = int16_t(s[1] * volume);
        }
        if (playing && eof && !fill && !told) { told = true; post(MSG_ENDED, seq, 0); }
        for (; got < n; got++) { o[got * 2] = o[got * 2 + 1] = 0; view[viewAt] = 0; viewAt = (viewAt + 1) % VIEW; }
    }
    void start() {
        background([](void *p) { ((Player *)p)->work(); }, this);
#ifdef OLD_PHONE
        devOk = oldSoundStart();
#else
        ma_device_config c = ma_device_config_init(ma_device_type_playback);
        c.playback.format = ma_format_s16; c.playback.channels = 2; c.sampleRate = 44100; c.dataCallback = callback; c.pUserData = this;
        ma_context_config x = ma_context_config_init(); x.coreaudio.sessionCategory = ma_ios_session_category_playback;      // iPhone: no microphone, and play even when muted
        devOk = ma_device_init_ex(0, 0, &x, &c, &dev) == MA_SUCCESS && ma_device_start(&dev) == MA_SUCCESS;
#endif
    }
    void clear() { head = fill = 0; eof = told = false; }
    void open(const Track &t) { Hold k(ringLock); want = t; seq++; clear(); pos = length = 0; loaded = playing = true; }
    void stop() { Hold k(ringLock); seq++; clear(); pos = length = 0; loaded = playing = false; }
    void pause(bool p) { Hold k(ringLock); playing = loaded && !p; }
    void seek(int64_t f) { Hold k(ringLock); if (!loaded) return; if (length && f > length - 44100) f = length - 44100; if (f < 0) f = 0; seekTo = pos = f / FPS * FPS; seekSeq++; clear(); }
    void work() {
#ifdef _WIN32
        CoInitializeEx(0, COINIT_MULTITHREADED);
#endif
        Source *src = 0; int mySeq = 0, mySeek = 0; static int16_t buf[BLOCK * FPS * 2];
        for (;;) {
            Track t; int64_t to = -1; bool fresh = false, go = false;
            { Hold k(ringLock);
              if (seq != mySeq) { mySeq = seq; mySeek = seekSeq; fresh = true; t = want; go = loaded; if (pos) to = pos; }
              else if (seekSeq != mySeek) { mySeek = seekSeq; to = seekTo; } }
            if (fresh) {
                delete src; src = go ? openTrack(t) : 0;
                if (go && !src) post(MSG_FAILED, mySeq, 0);
                if (src) { Hold k(ringLock); if (seq == mySeq) length = src->length; }
            }
            if (src && to >= 0) src->seek(to);
            bool room; { Hold k(ringLock); room = !eof && RING - fill >= BLOCK * FPS; }
            if (!src || !room) { nap(8); continue; }
            int n = src->read(buf, BLOCK * FPS);
            Hold k(ringLock);
            if (seq != mySeq || seekSeq != mySeek) continue;        // skipped or seeked meanwhile
            if (n < 0) { eof = told = true; post(MSG_FAILED, mySeq, 0); }
            else if (!n) eof = true;
            for (int i = 0; i < n; i++) { int w = (head + fill) % RING; ring[w * 2] = buf[i * 2]; ring[w * 2 + 1] = buf[i * 2 + 1]; fill++; }
        }
    }
    void latest(float *o, int n) { Hold k(ringLock); for (int i = 0; i < n; i++) o[i] = view[(viewAt - n + i + VIEW) % VIEW]; }
};
