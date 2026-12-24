// The parts only Apple devices have: M4A decoding, the internet check, other alphabets, and the iPhone song picker.
#include <TargetConditionals.h>
#import <Foundation/Foundation.h>
#import <AudioToolbox/AudioToolbox.h>
#import <CoreText/CoreText.h>
#import <CoreGraphics/CoreGraphics.h>
#include <string>
#include <vector>
#if TARGET_OS_IOS && !defined(OLD_PHONE)
#import <UIKit/UIKit.h>
#import <UniformTypeIdentifiers/UniformTypeIdentifiers.h>
#endif
extern "C" void discscopeFiles(const char *const *list, int n, bool library);

void *appleOpen(const char *path, int64_t *length) {
    ExtAudioFileRef f = 0; NSString *p = [[NSFileManager defaultManager] stringWithFileSystemRepresentation:path length:strlen(path)]; if (!p || ExtAudioFileOpenURL((__bridge CFURLRef)[NSURL fileURLWithPath:p], &f)) return 0;
    AudioStreamBasicDescription in = {}, out = {}; UInt32 z = sizeof in; ExtAudioFileGetProperty(f, kExtAudioFileProperty_FileDataFormat, &z, &in);
    out.mSampleRate = 44100; out.mFormatID = kAudioFormatLinearPCM; out.mFormatFlags = kAudioFormatFlagIsSignedInteger | kAudioFormatFlagIsPacked; out.mBitsPerChannel = 16; out.mChannelsPerFrame = 2; out.mFramesPerPacket = 1; out.mBytesPerFrame = out.mBytesPerPacket = 4;
    if (!in.mSampleRate || ExtAudioFileSetProperty(f, kExtAudioFileProperty_ClientDataFormat, sizeof out, &out)) { ExtAudioFileDispose(f); return 0; }
    SInt64 n = 0; z = sizeof n; ExtAudioFileGetProperty(f, kExtAudioFileProperty_FileLengthFrames, &z, &n); *length = int64_t(n * 44100.0 / in.mSampleRate); return f;
}
int appleRead(void *f, int16_t *o, int frames) { AudioBufferList b; b.mNumberBuffers = 1; b.mBuffers[0].mNumberChannels = 2; b.mBuffers[0].mDataByteSize = UInt32(frames * 4); b.mBuffers[0].mData = o; UInt32 n = UInt32(frames); return ExtAudioFileRead((ExtAudioFileRef)f, &n, &b) ? 0 : int(n); }
void appleSeek(void *f, int64_t to) { AudioStreamBasicDescription in = {}; UInt32 z = sizeof in; ExtAudioFileGetProperty((ExtAudioFileRef)f, kExtAudioFileProperty_FileDataFormat, &z, &in); ExtAudioFileSeek((ExtAudioFileRef)f, SInt64(to * in.mSampleRate / 44100.0)); }
void appleClose(void *f) { ExtAudioFileDispose((ExtAudioFileRef)f); }

bool appleFetch(const char *url, std::string &out) {
    @autoreleasepool {
        NSMutableURLRequest *r = [NSClassFromString(@"NSMutableURLRequest") requestWithURL:[NSURL URLWithString:@(url)] cachePolicy:NSURLRequestReloadIgnoringLocalCacheData timeoutInterval:12]; [r setValue:@"DiscScope" forHTTPHeaderField:@"User-Agent"];
#ifdef OLD_PHONE
        NSHTTPURLResponse *a = nil; NSData *d = [NSClassFromString(@"NSURLConnection") sendSynchronousRequest:r returningResponse:&a error:nil]; if (a.statusCode != 200) return false;
#else
        dispatch_semaphore_t done = dispatch_semaphore_create(0); __block NSData *got = nil; NSURLSession *s = [NSURLSession sessionWithConfiguration:[NSURLSessionConfiguration ephemeralSessionConfiguration]];
        [[s dataTaskWithRequest:r completionHandler:^(NSData *d, NSURLResponse *a, NSError *e) { if (!e && [(NSHTTPURLResponse *)a statusCode] == 200) got = d; dispatch_semaphore_signal(done); }] resume];
        dispatch_semaphore_wait(done, dispatch_time(DISPATCH_TIME_NOW, 20 * NSEC_PER_SEC)); [s finishTasksAndInvalidate];
        NSData *d = got;
#endif
        if (!d || d.length > 65536) return false; out.assign((const char *)d.bytes, d.length); return true;
    }
}
bool appleLetters(const char *text, int h, std::vector<uint8_t> &mask, int &w) {
    @autoreleasepool {
        NSString *t = @(text); if (!t) return false; CTFontRef font = CTFontCreateUIFontForLanguage(kCTFontUIFontEmphasizedSystem, 17, 0); CGColorSpaceRef gray = CGColorSpaceCreateDeviceGray(); CGFloat one[] = { 1, 1 }; CGColorRef white = CGColorCreate(gray, one);
        NSAttributedString *a = [[NSAttributedString alloc] initWithString:t attributes:@{ (id)kCTFontAttributeName : (__bridge id)font, (id)kCTForegroundColorAttributeName : (__bridge id)white }];
        CTLineRef line = CTLineCreateWithAttributedString((__bridge CFAttributedStringRef)a); w = std::max(1, std::min(4000, int(CTLineGetTypographicBounds(line, 0, 0, 0)) + 2)); mask.assign(w * h, 0);
        CGContextRef c = CGBitmapContextCreate(mask.data(), w, h, 8, w, gray, kCGImageAlphaNone); if (c) { CGContextSetTextPosition(c, 0, 7); CTLineDraw(line, c); CGContextRelease(c); }
        CFRelease(line); CGColorRelease(white); CGColorSpaceRelease(gray); CFRelease(font); return c != 0;
    }
}

#if TARGET_OS_IOS && !defined(OLD_PHONE)      // old.mm has its own
static NSString *library() { return NSSearchPathForDirectoriesInDomains(NSDocumentDirectory, NSUserDomainMask, YES).firstObject; }
static void hand(NSArray<NSString *> *paths, bool lib) { std::vector<const char *> p; for (NSString *s in paths) p.push_back(s.fileSystemRepresentation); discscopeFiles(p.data(), int(p.size()), lib); }
// Songs you pick are copied into DiscScope's own folder (you can see it in the Files app), so they're still there next time.
@interface SongPicker : NSObject <UIDocumentPickerDelegate>
@end
@implementation SongPicker
- (void)documentPicker:(UIDocumentPickerViewController *)c didPickDocumentsAtURLs:(NSArray<NSURL *> *)urls {
    dispatch_async(dispatch_get_global_queue(QOS_CLASS_USER_INITIATED, 0), ^{
        NSFileManager *m = [NSFileManager defaultManager]; NSMutableArray<NSString *> *got = [NSMutableArray array];
        for (NSURL *u in urls) {
            BOOL open = [u startAccessingSecurityScopedResource]; NSString *to = [library() stringByAppendingPathComponent:u.lastPathComponent];
            if ([u.path.stringByStandardizingPath isEqualToString:to.stringByStandardizingPath] || [m fileExistsAtPath:to] || [m copyItemAtURL:u toURL:[NSURL fileURLWithPath:to] error:nil]) [got addObject:to];
            if (open) [u stopAccessingSecurityScopedResource];
        }
        hand(got, false);
    });
}
@end
void applePick(bool folder) {
    static SongPicker *me = [SongPicker new]; UIDocumentPickerViewController *p = [[UIDocumentPickerViewController alloc] initForOpeningContentTypes:folder ? @[ UTTypeFolder ] : @[ UTTypeAudio, [UTType typeWithFilenameExtension:@"ogg"] ?: UTTypeAudio, [UTType typeWithFilenameExtension:@"flac"] ?: UTTypeAudio ]];
    p.allowsMultipleSelection = !folder; p.delegate = me; UIWindow *w = nil;
    for (UIScene *s in UIApplication.sharedApplication.connectedScenes) if ([s isKindOfClass:UIWindowScene.class]) for (UIWindow *x in ((UIWindowScene *)s).windows) if (!w || x.isKeyWindow) w = x;
    UIViewController *top = w.rootViewController; while (top.presentedViewController) top = top.presentedViewController; [top presentViewController:p animated:YES completion:nil];
}
void appleLibrary() { hand(@[ library() ], true); }
#endif
