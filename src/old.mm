// DiscScope for 32-bit iPhones and iPads (iOS 6 to 10). The player itself is in core.h.
// Only the oldest parts of iOS are used here: OpenGL ES 1, Audio Queues and the Music app's own song picker.
#define APP_MENU
#define PHONE_APP
#define TOUCH_BARS
#import <UIKit/UIKit.h>
#import <QuartzCore/QuartzCore.h>
#import <OpenGLES/EAGL.h>
#import <OpenGLES/ES1/gl.h>
#import <OpenGLES/ES1/glext.h>
#import <AudioToolbox/AudioToolbox.h>
#import <AVFoundation/AVFoundation.h>
#import <CoreMedia/CoreMedia.h>
#import <MediaPlayer/MediaPlayer.h>
#define wide wideText      // Apple already has something called "wide"
#include "core.h"

static void post(int msg, intptr_t a, void *p);
static void setTitle(const wstring &);
static void closeApp() { player.pause(true); [[UIApplication sharedApplication] performSelector:NSSelectorFromString(@"suspend")]; }
static void leaveFullscreen() {}
static void openPage(const wchar_t *url) { [[UIApplication sharedApplication] openURL:[NSURL URLWithString:@(toUtf8(url).c_str())]]; }
static void visualChanged(bool) { menuOpen = false; touchUntil = 0; }
bool appleFetch(const char *url, string &out); bool appleLetters(const char *text, int h, vector<uint8_t> &mask, int &w);
static bool fetchUpdate(string &out) { return appleFetch(toUtf8(wstring(L"https://") + UPDATE_HOST + UPDATE_PATH).c_str(), out); }
static bool foreignText(const wstring &s, int h, vector<uint8_t> &mask, int &w) { return appleLetters(toUtf8(s).c_str(), h, mask, w); }
#include "files.h"
static void post(int msg, intptr_t a, void *p) { dispatch_async(dispatch_get_main_queue(), ^{ arrived(msg, a, p); }); }
static NSString *ns(const wstring &s) { NSString *r = @(toUtf8(s).c_str()); return r ? r : @""; }
static wstring ws(NSString *s) { return s ? fromUtf8(s.UTF8String) : L""; }
static void setTitle(const wstring &) {       // the lock screen shows the song
    int c = current(); if (!player.loaded || c < 0) { [MPNowPlayingInfoCenter defaultCenter].nowPlayingInfo = nil; return; }
    const Track &t = list()[c]; [MPNowPlayingInfoCenter defaultCenter].nowPlayingInfo = @{ MPMediaItemPropertyTitle : ns(t.title), MPMediaItemPropertyArtist : ns(t.artist), MPMediaItemPropertyAlbumTitle : ns(t.album) };
}

// ------------------------------------------------------------- files
FileIn::FileIn(const wstring &p) { FILE *s = fopen(toUtf8(p).c_str(), "rb"); f = s; if (s) { fseeko(s, 0, SEEK_END); size = std::max<int64_t>(0, ftello(s)); } }
FileIn::~FileIn() { if (f) fclose((FILE *)f); }
string FileIn::at(int64_t o, int64_t n) { if (!f || o < 0 || n <= 0 || o >= size) return ""; string s(size_t(std::min(n, size - o)), 0); if (fseeko((FILE *)f, o, SEEK_SET)) return ""; s.resize(fread(&s[0], 1, s.size(), (FILE *)f)); return s; }
void *FileSource::ioOpen(const string &p) { return fopen(p.c_str(), "rb"); }
void FileSource::ioClose(void *io) { fclose((FILE *)io); }
ma_result FileSource::ioRead(ma_decoder *d, void *o, size_t n, size_t *got) { size_t g = fread(o, 1, n, (FILE *)d->pUserData); if (got) *got = g; return g || !n ? MA_SUCCESS : MA_AT_END; }
ma_result FileSource::ioSeek(ma_decoder *d, ma_int64 to, ma_seek_origin from) { return fseeko((FILE *)d->pUserData, to, from == ma_seek_origin_start ? SEEK_SET : from == ma_seek_origin_end ? SEEK_END : SEEK_CUR) ? MA_BAD_SEEK : MA_SUCCESS; }

// Songs from the Music app have no file, so AVAssetReader hands over their sound.
struct MusicSong { AVURLAsset *asset; AVAssetReader *reader; AVAssetReaderTrackOutput *out; vector<int16_t> buf; size_t used; };
static bool musicStart(MusicSong *m, double from) {
    [m->reader cancelReading]; m->reader = nil; m->out = nil; m->buf.clear(); m->used = 0;
    NSArray *t = [m->asset tracksWithMediaType:AVMediaTypeAudio]; if (!t.count) return false;
    m->reader = [AVAssetReader assetReaderWithAsset:m->asset error:nil]; if (!m->reader) return false;
    NSDictionary *kind = @{ AVFormatIDKey : @(kAudioFormatLinearPCM), AVSampleRateKey : @44100.0, AVNumberOfChannelsKey : @2, AVLinearPCMBitDepthKey : @16, AVLinearPCMIsFloatKey : @NO, AVLinearPCMIsBigEndianKey : @NO, AVLinearPCMIsNonInterleaved : @NO };
    m->out = [AVAssetReaderTrackOutput assetReaderTrackOutputWithTrack:t[0] outputSettings:kind]; if (![m->reader canAddOutput:m->out]) return false;
    [m->reader addOutput:m->out]; m->reader.timeRange = CMTimeRangeMake(CMTimeMakeWithSeconds(from, 44100), kCMTimePositiveInfinity); return [m->reader startReading];
}
void *musicOpen(const char *url, int64_t *length) {
    @autoreleasepool {
        MusicSong *m = new MusicSong(); m->asset = [AVURLAsset URLAssetWithURL:[NSURL URLWithString:@(url)] options:nil]; m->used = 0;
        *length = int64_t(CMTimeGetSeconds(m->asset.duration) * 44100); if (*length < 0) *length = 0; if (musicStart(m, 0)) return m; delete m; return 0;
    }
}
int musicRead(void *p, int16_t *o, int frames) {
    @autoreleasepool {
        MusicSong *m = (MusicSong *)p;
        while (m->used >= m->buf.size()) {
            CMSampleBufferRef b = m->out ? [m->out copyNextSampleBuffer] : 0; if (!b) return m->reader.status == AVAssetReaderStatusFailed ? -1 : 0;
            CMBlockBufferRef d = CMSampleBufferGetDataBuffer(b); size_t n = d ? CMBlockBufferGetDataLength(d) / 4 * 4 : 0; m->buf.resize(n / 2); m->used = 0;
            if (n && CMBlockBufferCopyDataBytes(d, 0, n, m->buf.data())) m->buf.clear(); CFRelease(b);
        }
        int n = std::min(frames, int((m->buf.size() - m->used) / 2)); memcpy(o, &m->buf[m->used], n * 4); m->used += n * 2; return n;
    }
}
void musicSeek(void *p, int64_t to) { @autoreleasepool { musicStart((MusicSong *)p, to / 44100.0); } }
void musicClose(void *p) { @autoreleasepool { MusicSong *m = (MusicSong *)p; [m->reader cancelReading]; delete m; } }

// ------------------------------------------------------------- sound
static AudioQueueRef queue;
static void moreSound(void *, AudioQueueRef q, AudioQueueBufferRef b) { b->mAudioDataByteSize = b->mAudioDataBytesCapacity; player.pull((int16_t *)b->mAudioData, int(b->mAudioDataByteSize / 4)); AudioQueueEnqueueBuffer(q, b, 0, 0); }
static bool oldSoundStart() {
    AVAudioSession *s = [AVAudioSession sharedInstance]; [s setCategory:AVAudioSessionCategoryPlayback error:nil]; [s setActive:YES error:nil];
    AudioStreamBasicDescription f = {}; f.mSampleRate = 44100; f.mFormatID = kAudioFormatLinearPCM; f.mFormatFlags = kAudioFormatFlagIsSignedInteger | kAudioFormatFlagIsPacked; f.mBitsPerChannel = 16; f.mChannelsPerFrame = 2; f.mFramesPerPacket = 1; f.mBytesPerFrame = f.mBytesPerPacket = 4;
    if (AudioQueueNewOutput(&f, moreSound, 0, 0, 0, 0, &queue)) return false;
    for (int i = 0; i < 4; i++) { AudioQueueBufferRef b; if (AudioQueueAllocateBuffer(queue, 1470 * 4, &b)) return false; moreSound(0, queue, b); }
    return !AudioQueueStart(queue, 0);
}
static void soundAgain() { [[AVAudioSession sharedInstance] setActive:YES error:nil]; if (queue) AudioQueueStart(queue, 0); }     // after a phone call

// ------------------------------------------------------------- songs
@class Screen; static UIViewController *top;
static NSString *folder() { NSArray *a = NSSearchPathForDirectoriesInDomains(NSDocumentDirectory, NSUserDomainMask, YES); return a[0]; }
static void addFolder(bool play) {
    vector<wstring> f; walk(folder().fileSystemRepresentation, f); vector<wstring> fresh;
    for (auto &p : f) { bool have = false; for (auto &t : songs) have |= t.path == p; if (!have) fresh.push_back(p); }
    if (!fresh.empty()) addSongs(fresh, play); else if (play) say(L"Copy songs here with iTunes first");
}
@interface Picker : NSObject <MPMediaPickerControllerDelegate>
@end
@implementation Picker
- (void)mediaPicker:(MPMediaPickerController *)c didPickMediaItems:(MPMediaItemCollection *)got {
    [top dismissViewControllerAnimated:YES completion:nil]; vector<wstring> f; int locked = 0; std::vector<Track> names;
    for (MPMediaItem *i in got.items) {
        NSURL *u = [i valueForProperty:MPMediaItemPropertyAssetURL]; if (!u) { locked++; continue; }      // copy-protected, or only in iCloud
        Track t; t.path = ws(u.absoluteString); t.title = ws([i valueForProperty:MPMediaItemPropertyTitle]); t.artist = ws([i valueForProperty:MPMediaItemPropertyArtist]); t.album = ws([i valueForProperty:MPMediaItemPropertyAlbumTitle]); names.push_back(t);
        wchar_t n[16]; swprintf(n, 16, L"%05d ", int(names.size())); f.push_back(t.path + L'\x01' + n + L"x.m4a");      // the number keeps the order you picked them in
    }
    if (f.empty()) { if (locked) say(L"Those songs are copy-protected"); return; }
    size_t first = songs.size(); addSongs(f, false);
    for (size_t k = 0; k < names.size() && first + k < songs.size(); k++) { Track &t = songs[first + k]; t.title = names[k].title.empty() ? L"Song" : names[k].title; t.artist = names[k].artist; t.album = names[k].album; t.read = true; }
    say(L"Added " + std::to_wstring(names.size()) + (names.size() == 1 ? L" song" : L" songs")); if (!player.loaded && mode != PROGRAM) { fails = 0; if (mode == SHUFFLE) playAt(orderAt + 1); else playTrack(int(first)); }
}
- (void)mediaPickerDidCancel:(MPMediaPickerController *)c { [top dismissViewControllerAnimated:YES completion:nil]; }
@end
static void addSongsPressed() {
    static Picker *me = [Picker new]; MPMediaPickerController *p = [[MPMediaPickerController alloc] initWithMediaTypes:MPMediaTypeMusic]; if (!p) { addFolder(true); return; }
    p.allowsPickingMultipleItems = YES; p.showsCloudItems = NO; p.delegate = me; p.prompt = @"Pick songs, then tap Done"; [top presentViewController:p animated:YES completion:nil];
}
enum { DO_SONGS, DO_FOLDER, DO_QUIET, DO_LOUD, DO_CLEAR, DO_UPDATE };
static void menuPick(int i) {
    if (i < 0) { menuTitle = L"DISCSCOPE " + fromUtf8(VERSION); menuRows = { L"MUSIC APP", L"ITUNES FILES", L"VOLUME -", L"VOLUME +", L"CLEAR SONGS", L"CHECK FOR UPDATES" }; menuOpen = true; return; }
    if (i == DO_LOUD || i == DO_QUIET) { volume(i == DO_LOUD ? .1f : -.1f); return; } menuOpen = false;
    if (i == DO_SONGS) addSongsPressed(); if (i == DO_FOLDER) addFolder(true); if (i == DO_UPDATE) askForUpdate();
    if (i == DO_CLEAR) { stop(); program.clear(); songs.clear(); page = 0; rebuild(-1); }
}

// ------------------------------------------------------------- the screen
@interface Screen : UIView { @public EAGLContext *gl; GLuint frame, paint, tex[2]; CADisplayLink *link; CGRect at; float downX, downY; bool shown; }
@end
@implementation Screen
+ (Class)layerClass { return [CAEAGLLayer class]; }
- (id)initWithFrame:(CGRect)r {
    if (!(self = [super initWithFrame:r])) return nil;
    CAEAGLLayer *l = (CAEAGLLayer *)self.layer; l.opaque = YES; l.drawableProperties = @{ kEAGLDrawablePropertyRetainedBacking : @NO, kEAGLDrawablePropertyColorFormat : kEAGLColorFormatRGBA8 }; self.contentScaleFactor = [UIScreen mainScreen].scale;
    gl = [[EAGLContext alloc] initWithAPI:kEAGLRenderingAPIOpenGLES1]; [EAGLContext setCurrentContext:gl];
    glGenFramebuffersOES(1, &frame); glGenRenderbuffersOES(1, &paint); glBindFramebufferOES(GL_FRAMEBUFFER_OES, frame); glBindRenderbufferOES(GL_RENDERBUFFER_OES, paint); glFramebufferRenderbufferOES(GL_FRAMEBUFFER_OES, GL_COLOR_ATTACHMENT0_OES, GL_RENDERBUFFER_OES, paint);
    glGenTextures(2, tex); glEnable(GL_TEXTURE_2D); glEnableClientState(GL_VERTEX_ARRAY); glEnableClientState(GL_TEXTURE_COORD_ARRAY); glDisable(GL_DITHER);
    for (int i = 0; i < 2; i++) {       // 0: the whole screen, 1: the small picture of a visual
        glBindTexture(GL_TEXTURE_2D, tex[i]); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, i ? GL_NEAREST : GL_LINEAR); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, i ? GL_NEAREST : GL_LINEAR); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        if (i) glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, 512, 256, 0, GL_RGBA, GL_UNSIGNED_SHORT_5_5_5_1, 0); else glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, 1024, 512, 0, GL_BGRA_EXT, GL_UNSIGNED_BYTE, 0);
    }
    return self;
}
- (void)layoutSubviews {
    [EAGLContext setCurrentContext:gl]; glBindRenderbufferOES(GL_RENDERBUFFER_OES, paint); [gl renderbufferStorage:GL_RENDERBUFFER_OES fromDrawable:(CAEAGLLayer *)self.layer]; GLint w = 0, h = 0; glGetRenderbufferParameterivOES(GL_RENDERBUFFER_OES, GL_RENDERBUFFER_WIDTH_OES, &w); glGetRenderbufferParameterivOES(GL_RENDERBUFFER_OES, GL_RENDERBUFFER_HEIGHT_OES, &h);
    float k = std::min(w / float(W), h / float(H)); at = CGRectMake(roundf((w - W * k) / 2), roundf((h - H * k) / 2), roundf(W * k), roundf(H * k)); glViewport(at.origin.x, h - at.origin.y - at.size.height, at.size.width, at.size.height); shown = false;
}
- (void)run:(BOOL)on { if (on == (link != nil)) return; if (on) { link = [CADisplayLink displayLinkWithTarget:self selector:@selector(draw)]; link.frameInterval = 2; [link addToRunLoop:[NSRunLoop mainRunLoop] forMode:NSRunLoopCommonModes]; } else { [link invalidate]; link = nil; } }
- (void)draw {
    static unsigned hold = 0; if (pressed == B_FWD || pressed == B_REW) { if (hold++ % 6 == 0) nudge(pressed == B_FWD ? 3 : -3); } else hold = 0;
    bool whole = render(); if (!whole && !showVis && shown) return; [EAGLContext setCurrentContext:gl]; float u, v;
    if (whole || !showVis) { glBindTexture(GL_TEXTURE_2D, tex[0]); if (whole) glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, W, H, GL_BGRA_EXT, GL_UNSIGNED_BYTE, screen); u = W / 1024.f; v = H / 512.f; }
    else { static uint16_t small[VW * VH]; for (int i = 0; i < VW * VH; i++) small[i] = uint16_t(vis.fb[i] << 1 | 1); glBindTexture(GL_TEXTURE_2D, tex[1]); glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, VW, VH, GL_RGBA, GL_UNSIGNED_SHORT_5_5_5_1, small); u = VW / 512.f; v = VH / 256.f; }
    const GLfloat p[] = { -1, 1, 1, 1, -1, -1, 1, -1 }, t[] = { 0, 0, u, 0, 0, v, u, v }; glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_REPLACE); glClearColor(0, 0, 0, 1); glClear(GL_COLOR_BUFFER_BIT);
    glVertexPointer(2, GL_FLOAT, 0, p); glTexCoordPointer(2, GL_FLOAT, 0, t); glDrawArrays(GL_TRIANGLE_STRIP, 0, 4); [gl presentRenderbuffer:GL_RENDERBUFFER_OES]; shown = true;
}
- (void)point:(NSSet *)s { CGPoint p = [[s anyObject] locationInView:self]; float k = self.contentScaleFactor; float x = (p.x * k - at.origin.x) * W / at.size.width, y = (p.y * k - at.origin.y) * H / at.size.height; mx = std::max(0, std::min(W - 1, int(x))); my = std::max(0, std::min(H - 1, int(y))); }
- (void)touchesBegan:(NSSet *)s withEvent:(UIEvent *)e { pointer = false; [self point:s]; downX = mx; downY = my; if (!showVis) pressed = hit(mx, my); }
- (void)touchesMoved:(NSSet *)s withEvent:(UIEvent *)e { [self point:s]; }
- (void)touchesCancelled:(NSSet *)s withEvent:(UIEvent *)e { pressed = 0; mx = my = 0; }
- (void)touchesEnded:(NSSet *)s withEvent:(UIEvent *)e {
    [self point:s]; int b = pressed; pressed = 0;
    if (!showVis) { if (b && b == hit(mx, my)) click(b); mx = my = 0; return; }
    float dx = mx - downX; if (fabsf(dx) > 60 && fabsf(dx) > fabsf(my - downY)) { scene(dx < 0 ? 1 : -1); return; }
    if (tick < touchUntil) for (auto &t : touchBars) if (inBar(t, mx, my)) { touchUntil = tick + 240; switch (t.id) { case 0: visual(false); mx = my = 0; break; case 1: scene(-1); break; case 2: scene(1); break; case 3: color(4); break; case 4: effect(); break; case 5: vis.speed = vis.speed % 5; speed(1); break; } return; }
    touchUntil = tick < touchUntil ? 0 : tick + 240;
}
@end

@interface Room : UIViewController
@end
@implementation Room
- (void)loadView { self.view = [[Screen alloc] initWithFrame:[UIScreen mainScreen].bounds]; self.view.backgroundColor = [UIColor blackColor]; }
- (NSUInteger)supportedInterfaceOrientations { return UIInterfaceOrientationMaskAllButUpsideDown; }
- (BOOL)prefersStatusBarHidden { return YES; }
@end

@interface App : UIResponder <UIApplicationDelegate>
@property (nonatomic, strong) UIWindow *window;
@end
@implementation App
- (BOOL)application:(UIApplication *)a didFinishLaunchingWithOptions:(NSDictionary *)o {
    pointer = false; mx = my = 0; scanned = noDrive = true; makeBack(); visual(false);
    self.window = [[UIWindow alloc] initWithFrame:[UIScreen mainScreen].bounds]; top = [Room new]; self.window.rootViewController = top; [self.window makeKeyAndVisible]; a.idleTimerDisabled = YES;
    player.start(); if (!player.devOk) say(L"No sound on this device."); [[NSNotificationCenter defaultCenter] addObserver:self selector:@selector(interrupted:) name:AVAudioSessionInterruptionNotification object:nil];
    [a beginReceivingRemoteControlEvents]; [self becomeFirstResponder]; checkForUpdate(false); addFolder(false);
#ifdef TEST_RUN      // the check on GitHub: play the first song, open a visual, and write down how far the song got
    if (!songs.empty()) playTrack(0); if (TEST_RUN == 2) { visual(true); while (vis.scene != 3) scene(1); noteUntil = touchUntil = 0; }
    dispatch_after(dispatch_time(DISPATCH_TIME_NOW, 8 * NSEC_PER_SEC), dispatch_get_main_queue(), ^{ [[NSString stringWithFormat:@"songs %d sound %d seconds %.1f", int(songs.size()), player.devOk, player.pos / 44100.0] writeToFile:[folder() stringByAppendingPathComponent:@"test.txt"] atomically:YES encoding:NSUTF8StringEncoding error:nil]; });
#endif
    return YES;
}
- (void)interrupted:(NSNotification *)n { if ([n.userInfo[AVAudioSessionInterruptionTypeKey] intValue] == AVAudioSessionInterruptionTypeEnded) soundAgain(); }
- (void)applicationDidBecomeActive:(UIApplication *)a { [(Screen *)top.view run:YES]; soundAgain(); addFolder(false); }
- (void)applicationWillResignActive:(UIApplication *)a { [(Screen *)top.view run:NO]; glFinish(); }       // the music goes on, the drawing stops
- (BOOL)canBecomeFirstResponder { return YES; }
- (void)remoteControlReceivedWithEvent:(UIEvent *)e {       // the lock screen and headphone buttons
    switch (e.subtype) { case UIEventSubtypeRemoteControlTogglePlayPause: playPause(); break; case UIEventSubtypeRemoteControlPlay: click(B_PLAY); break; case UIEventSubtypeRemoteControlPause: player.pause(true); break; case UIEventSubtypeRemoteControlStop: stop(); break; case UIEventSubtypeRemoteControlNextTrack: click(B_NEXT); break; case UIEventSubtypeRemoteControlPreviousTrack: click(B_PREV); break; default: break; }
}
@end
int main(int argc, char **argv) { @autoreleasepool { return UIApplicationMain(argc, argv, nil, @"App"); } }
