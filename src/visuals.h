// A tiny software renderer with the original PlayStation's limits: 320x240, 15-bit
// color with its 4x4 dither, whole-pixel vertices and additive or half blending.
// The 24 patterns are original code, modeled on watching the console's music visualizer.
#pragma once
#include <cmath>
#include <algorithm>
#include <vector>
#include <cstdint>
#include <cstring>
const int VW = 320, VH = 240; const float PI = 3.14159265f;
static const int DITHER[4][4] = { {-4,0,-3,1},{2,-2,3,-1},{-3,1,-4,0},{3,-1,2,-2} };
struct Col { float r, g, b; Col operator*(float k) const { return { r * k, g * k, b * k }; } };
static Col mix(Col a, Col b, float t) { return { a.r + (b.r - a.r) * t, a.g + (b.g - a.g) * t, a.b + (b.b - a.b) * t }; }
struct P { int x, y; float u, v; Col c; };
struct V3 { float x, y, z; };
enum Blend { SOLID, ADD, HALF, LIGHTEN, QUARTER };
struct Tex { const uint16_t *p; int w, h; bool wrap; };

struct Visuals {
    uint16_t fb[VW * VH] = {};
    static const int SCENES = 24, WAVE = 512, SPEC = 64, BANDS = 6, DELAY = 23;
    float live[WAVE] = {}, liveSpec[SPEC] = {}, liveBand[BANDS] = {}, peak = .1f;       // what the music is doing
    float w[WAVE] = {}, spec[SPEC] = {}, band[BANDS] = {}, loud = 0;                    // what the pattern draws
    int scene = 0, effect = 0, speed = 5, wait = 0, clock = 0; float hue = 0, turn = 0; Blend solid = SOLID; unsigned seed = 9;
    const char *sceneName() { static const char *n[] = { "GLOW","BURST","DISCS","RADAR","WAVE","STRIPES","RIBBON","MOUNTAIN","RAYS","DASHES","FLOWER","LINE","MIRROR","SCRIBBLE","BLOCKS","COLUMN","PETALS","PIPES","BLUR","SIDES","TANGLE","SPIKES","RINGS","SNAKE" }; return n[scene]; }
    const char *effectName() { static const char *n[] = { "NO TRAILS","SHORT TRAILS","LONG TRAILS","BURN" }; return n[effect]; }
    int rnd(int n) { seed = seed * 1103515245 + 12345; return int((seed >> 16) % unsigned(n)); }

    void tri(const P &a, const P &b, const P &c, const Tex *x, Blend mode, bool dith = true) {
        if (mode == SOLID) mode = solid;
        int area = (b.x - a.x) * (c.y - a.y) - (b.y - a.y) * (c.x - a.x); if (!area) return;
        int x0 = std::max(0, std::min({ a.x, b.x, c.x })), x1 = std::min(VW - 1, std::max({ a.x, b.x, c.x }));
        int y0 = std::max(0, std::min({ a.y, b.y, c.y })), y1 = std::min(VH - 1, std::max({ a.y, b.y, c.y }));
        float inv = 1.f / area;
        // Shared edges belong to one triangle only, so see-through shapes show no seams.
        auto own = [&](const P &p, const P &q) { int dx = q.x - p.x, dy = q.y - p.y; if (area < 0) dx = -dx, dy = -dy; return dy < 0 || (dy == 0 && dx > 0); };
        bool oa = own(b, c), ob = own(c, a), oc = own(a, b);
        // Whole-number edge tests find the pixels inside; only those get the slower colour math.
        int f = area < 0 ? -1 : 1, ax = f * (b.y - c.y), ay = f * (c.x - b.x), bx = f * (c.y - a.y), by = f * (a.x - c.x), cx = f * (a.y - b.y), cy = f * (b.x - a.x);
        int ea = f * ((b.x - x0) * (c.y - y0) - (b.y - y0) * (c.x - x0)), eb = f * ((c.x - x0) * (a.y - y0) - (c.y - y0) * (a.x - x0)), ec = f * ((a.x - x0) * (b.y - y0) - (a.y - y0) * (b.x - x0)); inv *= f;
        for (int y = y0; y <= y1; y++, ea += ay, eb += by, ec += cy) for (int px = x0, sa = ea, sb = eb, sc = ec, was = 0; px <= x1; px++, sa += ax, sb += bx, sc += cx) {
            if (sa < !oa || sb < !ob || sc < !oc) { if (was) break; continue; } was = 1;
            float wa = sa * inv, wb = sb * inv, wc = sc * inv;
            float r = a.c.r * wa + b.c.r * wb + c.c.r * wc, g = a.c.g * wa + b.c.g * wb + c.c.g * wc, l = a.c.b * wa + b.c.b * wb + c.c.b * wc;
            if (x) {
                int u = int(floorf(a.u * wa + b.u * wb + c.u * wc)), v = int(floorf(a.v * wa + b.v * wb + c.v * wc));
                if (x->wrap) { u &= 63; v &= 63; } else if (u < 0 || v < 0 || u >= x->w || v >= x->h) continue;
                int q = x->p[v * x->w + u]; r *= (q >> 10) / 16.f; g *= (q >> 5 & 31) / 16.f; l *= (q & 31) / 16.f;
            }
            int d = dith ? DITHER[y & 3][px & 3] : 0;
            int R = std::max(0, std::min(255, int(r) + d)) >> 3, G = std::max(0, std::min(255, int(g) + d)) >> 3, B = std::max(0, std::min(255, int(l) + d)) >> 3;
            uint16_t &o = fb[y * VW + px];
            if (mode == LIGHTEN) { R = std::max(R, o >> 10); G = std::max(G, o >> 5 & 31); B = std::max(B, o & 31); }
            else if (mode == QUARTER) { R = std::min(31, (o >> 10) + (R + 3) / 4); G = std::min(31, (o >> 5 & 31) + (G + 3) / 4); B = std::min(31, (o & 31) + (B + 3) / 4); }
            else if (mode) {
                int s = mode == HALF ? 1 : 0;
                R = std::min(31, ((o >> 10) >> s) + (R >> s)); G = std::min(31, ((o >> 5 & 31) >> s) + (G >> s)); B = std::min(31, ((o & 31) >> s) + (B >> s));
            }
            o = R << 10 | G << 5 | B;
        }
    }
    void quad(const P &a, const P &b, const P &c, const P &d, const Tex *x, Blend m, bool dith = true) { tri(a, b, c, x, m, dith); tri(a, c, d, x, m, dith); }

    // Position on the color wheel (0 red, .17 yellow, .33 green, .67 blue), brightness, and how washed out.
    Col col(float h, float v = 1, float white = 0) {
        h += hue + drift; h = (h - floorf(h)) * 6; int i = int(h); float f = h - i, r = 0, g = 0, b = 0;
        switch (i) { case 0: r = 1; g = f; break; case 1: r = 1 - f; g = 1; break; case 2: g = 1; b = f; break; case 3: g = 1 - f; b = 1; break; case 4: r = f; b = 1; break; default: r = 1; b = 1 - f; }
        auto k = [&](float c) { return 255 * v * (c + (1 - c) * white); }; return { k(r), k(g), k(b) };
    }
    P p(float x, float y, Col c) { return { int(roundf(x + ox)), int(roundf(y + oy)), 0, 0, c }; }
    P polar(float r, float a, Col c, float cx = 158, float cy = 119) { return p(cx + cosf(a) * r, cy + sinf(a) * r, c); }
    void four(const P &a, const P &b, const P &c, const P &d, Blend m = SOLID) { quad(a, b, c, d, 0, m); }
    void rect(float x, float y, float wd, float ht, Col l, Col r, Blend m = SOLID) { four(p(x, y, l), p(x + wd, y, r), p(x + wd, y + ht, r), p(x, y + ht, l), m); }
    void square(float x, float y, float s, Col c, Blend m = SOLID) { rect(x - s / 2, y - s / 2, s, s, c, c, m); }
    void line(P a, P b) {
        int n = std::max(std::abs(b.x - a.x), std::abs(b.y - a.y)); if (n > 900) return;
        for (int i = 0; i <= n; i++) {
            float t = n ? float(i) / n : 0; int x = int(roundf(a.x + (b.x - a.x) * t)), y = int(roundf(a.y + (b.y - a.y) * t)); if (x < 0 || y < 0 || x >= VW || y >= VH) continue;
            Col c = mix(a.c, b.c, t); int d = DITHER[y & 3][x & 3]; auto q = [&](float v) { return std::max(0, std::min(255, int(v) + d)) >> 3; };
            uint16_t &o = fb[y * VW + x]; int R = std::min(31, q(c.r) + (o >> 10)), G = std::min(31, q(c.g) + (o >> 5 & 31)), B = std::min(31, q(c.b) + (o & 31)); o = R << 10 | G << 5 | B;
        }
    }
    float at(float i) { int a = int(floorf(i)); float f = i - a; a &= WAVE - 1; return w[a] * (1 - f) + w[(a + 1) & (WAVE - 1)] * f; }
    float smooth(int i, int n) { float s = 0; for (int k = -n; k <= n; k++) s += w[std::max(0, std::min(WAVE - 1, i + k))]; return s / (2 * n + 1); }

    // With no sound for 3 seconds, a slow made-up wave takes over, the colours turn and the picture moves a few
    // pixels every 30 seconds, so a pattern left on the screen doesn't burn in. It fades away as soon as there is sound.
    float idle = 0, ox = 0, oy = 0, drift = 0; int quiet = 0, resting = 0;
    void rest(const float *s, float *out) {
        float big = 0; for (int i = 0; i < 1024; i++) big = std::max(big, fabsf(s[i]));
        quiet = big > .0004f ? 0 : std::min(quiet + 1, 1000); idle = std::max(0.f, std::min(1.f, idle + (quiet > 90 ? .012f : -.08f)));
        memcpy(out, s, 1024 * sizeof *s);
        if (idle > 0) {
            static const float F[7] = { 1.7f, 3.9f, 7.3f, 17, 47, 110, 150 }, A[7] = { .4f, .3f, .22f, .1f, .035f, .012f, .008f }, V[7] = { .031f, -.043f, .057f, .071f, -.083f, .11f, .13f }; float t = float(resting++);
            for (int k = 0; k < 7; k++) { float a = A[k] * peak * .5f * idle * (.55f + .45f * sinf(t * (.011f + k * .0037f) + k)), ph = fmodf(t * V[k], 2 * PI); for (int i = 0; i < 1024; i++) out[i] += a * sinf(2 * PI * F[k] * i / 1024 + ph); }
            drift += 1 / 1800.f; if (drift > .5f) drift -= 1;      // once around the colour wheel a minute
        }
        else resting = 0;
        if (quiet <= 90) drift *= .92f;
        bool tall = scene == 0 || scene == 15 || scene == 19;      // these reach the top and bottom, so they only go sideways
        int n = resting / 900 + 1; auto walk = [&](int by, int most) { int span = most * 2 / by, k = (n + span / 2) % (span * 2); return float((k < span ? k : span * 2 - k) * by - most); };      // back and forth
        ox = idle * walk(4, 20); oy = tall ? 0 : idle * walk(3, 18);
    }
    void listen(const float *now) {     // now: the newest 1024 samples
        static float re[1024], im[1024], s[1024]; float big = 0; rest(now, s);
        for (int i = 0; i < 1024; i++) { int r = 0; for (int b = 0; b < 10; b++) r |= (i >> b & 1) << (9 - b); re[r] = s[i] * (.5f - .5f * cosf(2 * PI * i / 1023)); im[r] = 0; big = std::max(big, fabsf(s[i])); }
        for (int n = 2; n <= 1024; n *= 2) for (int k = 0; k < n / 2; k++) {
            float c = cosf(-2 * PI * k / n), q = sinf(-2 * PI * k / n);
            for (int i = k; i < 1024; i += n) { int j = i + n / 2; float a = re[j] * c - im[j] * q, b = re[j] * q + im[j] * c; re[j] = re[i] - a; im[j] = im[i] - b; re[i] += a; im[i] += b; }
        }
        peak = std::max(.1f, std::max(big, peak * .997f));
        for (int i = 0; i < WAVE; i++) live[i] = s[512 + i] / peak * 1.9f;       // loud parts run off the screen, as on the console
        auto bins = [&](float lo, float hi) { float m = 0; for (int i = int(lo); i <= int(hi) && i < 512; i++) m = std::max(m, sqrtf(re[i] * re[i] + im[i] * im[i])); return m / 256 / peak; };
        for (int b = 0; b < SPEC; b++) { float f = 1 + 180 * powf(b / float(SPEC), 2.2f), g = 1 + 180 * powf((b + 1) / float(SPEC), 2.2f), v = std::min(1.f, powf(bins(f, g) * (1 + b * .09f), .6f)); liveSpec[b] += (v - liveSpec[b]) * (v > liveSpec[b] ? .7f : .3f); }
        static const float edge[7] = { 1, 3, 6, 13, 30, 80, 220 };
        for (int b = 0; b < BANDS; b++) { float v = std::min(1.f, powf(bins(edge[b], edge[b + 1]) * (.8f + b * .7f), .7f)); liveBand[b] += (v - liveBand[b]) * (v > liveBand[b] ? .8f : .35f); }
    }
    void fade() {
        clock++; if (!effect) { memset(fb, 0, sizeof fb); return; }
        if (effect == 3 && clock % 3) return;
        for (auto &o : fb) { int r = o >> 10, g = o >> 5 & 31, b = o & 31; if (effect == 1) { r = r * 3 / 4; g = g * 3 / 4; b = b * 3 / 4; } else { r -= r > 0; g -= g > 0; b -= b > 0; } o = r << 10 | g << 5 | b; }
    }
    void frame() {                      // 30 times a second
        static const int hold[6] = { 0, 12, 7, 4, 2, 1 }; bool fresh = ++wait >= hold[speed];
        if (!fresh && !effect) return;
        if (fresh) { wait = 0; memcpy(w, live, sizeof w); memcpy(spec, liveSpec, sizeof spec); memcpy(band, liveBand, sizeof band); loud = 0; for (float v : w) loud += v * v; loud = sqrtf(loud / WAVE); turn += .1f; }
        fade(); if (!fresh) return;
        solid = effect == 0 ? SOLID : effect == 3 && scene != 17 ? QUARTER : LIGHTEN;
        switch (scene) {
        case 0: glow(); break; case 1: burst(); break; case 2: discs(); break; case 3: radar(); break; case 4: bars(); break; case 5: stripes(); break; case 6: ribbon(); break; case 7: mountain(); break;
        case 8: rays(); break; case 9: dashes(); break; case 10: flower(); break; case 11: thin(); break; case 12: mirror(); break; case 13: scribble(); break; case 14: blocks(); break; case 15: column(158, 0, 1); break;
        case 16: petals(); break; case 17: pipes(); break; case 18: blur(); break; case 19: column(52, 0, 1); column(270, 200, -1); break; case 20: tangle(); break; case 21: spikes(); break; case 22: rings(); break; default: snake();
        }
    }

    enum { X0 = 28, X1 = 287 };         // the wave patterns leave a margin at the sides
    void glow() {
        const int N = 24; float in[N + 1]; for (int i = 0; i <= N; i++) in[i] = 2 + std::min(110.f, fabsf(smooth(i * 21, 34)) * 62);
        auto pt = [&](int i, float x, float v) { return p(158 + x, i * 10.f, col(1 - i * .24f / N, v)); };
        for (int i = 0; i < N; i++) for (int s = -1; s <= 1; s += 2) {
            four(pt(i, 0, 1), pt(i, s * in[i], .97f), pt(i + 1, s * in[i + 1], .97f), pt(i + 1, 0, 1));
            four(pt(i, s * in[i], .97f), pt(i, s * (in[i] + 88), 0), pt(i + 1, s * (in[i + 1] + 88), 0), pt(i + 1, s * in[i + 1], .97f));
            P a = pt(i, s * in[i], 0), b = pt(i + 1, s * in[i + 1], 0); a.c = b.c = { 70, 110, 70 }; line(a, b);
        }
    }
    void burst() {
        const int N = 520; for (int i = 0; i < N; i++) {
            float r = i / float(N), k = 10 + r * 215; float x = 158 + at(i * .94f) * k, y = 119 + at(i * .94f + DELAY) * k * .9f, s = 1 + r * r * 13; float v = .2f + sqrtf(r) * .8f; rect(x - s / 2, y - s / 2, s, s, col(.02f + r * .05f, v), col(.12f + r * .035f, v));
        }
    }
    void discs() {
        static const float H[6] = { 0, .07f, .16f, .25f, .345f, .41f }; float r[6], x[6]; for (int i = 0; i < 6; i++) r[i] = 6 + band[i] * 50;
        x[3] = 0; for (int i = 4; i < 6; i++) x[i] = x[i - 1] - r[i - 1] - r[i]; for (int i = 2; i >= 0; i--) x[i] = x[i + 1] + r[i + 1] + r[i];
        float a = turn * .35f; for (int i = 0; i < 6; i++) {
            float cx = 153 + cosf(a) * x[i], cy = 117 + sinf(a) * x[i], ph = turn * (1.6f + i * .3f) + i * 1.7f; const int N = 36;
            for (int k = 0; k < N; k++) { float b = k * 2 * PI / N, c = b + 2 * PI / N, v = .5f + .5f * cosf(b - ph), u = .5f + .5f * cosf(c - ph); tri(p(cx, cy, col(H[i], (u + v) / 2)), polar(r[i], b, col(H[i], v), cx, cy), polar(r[i], c, col(H[i], u), cx, cy), 0, SOLID); }
        }
    }
    float seen[128] = {}; float sweep = 0;
    void radar() {
        const int N = 128; int from = int(sweep), steps = 18; for (int k = 0; k < steps; k++) { int i = (from + k) % N; seen[i] = 78 + smooth(k * 28, 2) * 44; } sweep = float((from + steps) % N); int head = int(sweep);
        for (int k = 0; k < N; k++) {
            int i = (head + k) % N; float age = 1 - k / float(N), v = (1 - age) * (1 - age), a = i * 2 * PI / N - PI / 2, b = a + 2 * PI / N; Col c = col(.985f, .03f + v * .22f); four(polar(12, a, c), polar(166, a, c), polar(166, b, c), polar(12, b, c));
        }
        for (int k = 0; k < N; k++) { int i = (head + k) % N, j = (i + 1) % N; float v = k / float(N), a = i * 2 * PI / N - PI / 2, b = a + 2 * PI / N; Col c = col(.975f, .12f + v * v * .88f, .12f * v); P q = polar(seen[i], a, c), z = polar(seen[j], b, c); square(q.x, q.y, 4, c); if (k > N / 3 && k < N - 1) { line(q, z); q.y++; z.y++; line(q, z); q.x++; z.x++; line(q, z); } }
    }
    void bars() {
        const float base = 119; const int N = 130; Col c0 = col(0);
        for (int i = 0; i < N; i++) { float a = at(i * 3.9f) * 118, b = at(i * 3.9f + 3.9f) * 118; auto top = [&](float v) { return col(std::min(.165f, fabsf(v) * .0033f), .95f); }; float x = X0 + i * 2; if (a * b < 0) b = 0; four(p(x, base, c0), p(x, base + a, top(a)), p(x + 2, base + b, top(b)), p(x + 2, base, c0)); }
        rect(X0, base - 1, X1 - X0, 2, c0, c0);
    }
    void stripes() {
        for (int i = 0; i < 130; i++) { float v = std::min(1.f, fabsf(smooth(i * 3, 3) + .15f) * 1.5f), x = X0 + i * 2.f; Col t = col(v * .15f, .7f + v * .3f), b = col(.30f - v * .20f, .42f + v * .5f); four(p(x, 98, t), p(x + 2, 98, t), p(x + 2, 139, b), p(x, 139, b)); }
    }
    void ribbon() {
        for (int i = 0; i < 130; i++) {
            auto lo = [&](int k) { return 119 + smooth(std::min(511, k * 4), 9) * 80; }; auto hi = [&](int k) { return 119 + at(std::min(510.f, k * 3.9f)) * 80; }; float x = X0 + i * 2.f;
            four(p(x, hi(i), col(.12f, .95f)), p(x + 2, hi(i + 1), col(.12f, .95f)), p(x + 2, lo(i + 1), col(0, .85f)), p(x, lo(i), col(0, .85f))); line(p(x, hi(i), col(.08f, .3f)), p(x + 2, hi(i + 1), col(.08f, .3f)));
        }
    }
    float height(float i) { int a = std::max(0, std::min(SPEC - 2, int(i))); float f = i - a, e = std::min(1.f, std::min(i / 7.f, (SPEC - 1 - i) / 9.f)); return (spec[a] * (1 - f) + spec[a + 1] * f) * std::max(0.f, e); }
    void mountain() {
        const float base = 149, dx = float(X1 - X0) / (SPEC - 1); auto top = [&](float h) { return col(std::min(.13f, h * .0019f), 1); };
        for (int i = 0; i < SPEC - 1; i++) { float a = height(i) * 118, b = height(i + 1) * 118, x = X0 + i * dx; four(p(x, base, col(0)), p(x, base - a, top(a)), p(x + dx, base - b, top(b)), p(x + dx, base, col(0))); }
        rect(X0, base - 1, X1 - X0, 2, col(0, .9f), col(0, .9f));
    }
    void rays() {
        const int N = 256; for (int i = 0; i < N; i++) { float a = i * 2 * PI / N, r = 18 + fabsf(w[i * 2] * .75f + smooth(i * 2, 8) * .55f) * 150; line(polar(3, a, col(.01f, .75f)), polar(r * .5f, a, col(.05f, .5f))); line(polar(r * .5f, a, col(.05f, .5f)), polar(r, a, col(.11f, .25f))); }
    }
    void dashes() {
        for (int i = 0; i < 128; i++) { float x = X0 + i * 2.03f, y = 119 + w[i * 4] * 108; for (int k = 0; k < 3; k++) line(p(x - k, y + k * 5 - 5, col(.04f, .62f - k * .14f, .15f)), p(x + 2 - k, y + k * 5 - 3, col(.04f, .3f, .1f))); }
    }
    void flower() {
        const int N = 160; auto r = [&](int i) { i %= N; float e = std::min(1.f, std::min(i, N - i) / 10.f); return 16 + fabsf(at(i * 1.6f) * e + at(0) * (1 - e)) * 92; };
        for (int i = 0; i < N; i++) { float a = i * 2 * PI / N, b = a + 2 * PI / N; auto t = [&](float q) { return col(std::min(.115f, q * .0021f), 1); }; tri(p(158, 119, col(0)), polar(r(i), a, t(r(i))), polar(r(i + 1), b, t(r(i + 1))), 0, SOLID); }
    }
    void thin() { for (int i = 0; i < 259; i++) line(p(X0 + float(i), 119 + at(i * 1.97f) * 118, col(.16f, .36f, .15f)), p(X0 + i + 1.f, 119 + at(i * 1.97f + 1.97f) * 118, col(.16f, .36f, .15f))); }
    void mirror() {
        const int N = 76; for (int i = 0; i < N; i++) for (int s = -1; s <= 1; s += 2) {
            float c = 26 + i * 3.55f, h = height(i * (SPEC - 1) / float(N)) * 160 + 2; for (int k = 0; k < 2; k++) { float ht = k ? h * .86f : h, wd = k ? 9 : 5.f; Blend m = k ? HALF : SOLID; tri(p(c - wd, 119, col(.145f, k ? .85f : 1)), p(c, 119 + s * ht, col(.045f, .62f)), p(c + wd, 119, col(.145f, k ? .85f : 1)), 0, m); }
        }
        line(p(26, 119, col(.15f, .5f)), p(294, 119, col(.15f, .5f)));
    }
    P loop(float i, float size, float hin, float hout, float v) { float a = at(i), b = at(i + DELAY), r = std::min(1.f, sqrtf(a * a + b * b) * .8f); return p(158 + a * size * .8f, 119 - b * size * .85f * .8f, col(hin + (hout - hin) * r, v * (1 - r * .3f))); }
    void scribble() { for (int i = 0; i < 480; i++) line(loop(float(i), 150, .14f, -.02f, .36f), loop(i + 1.f, 150, .14f, -.02f, .36f)); }
    void blocks() {
        for (int i = 0; i < 32; i++) square(X0 + 4 + i * 8.1f, 119 + smooth(i * 16, 12) * 95, 14, col(0, .8f));
        for (int i = 0; i < 330; i++) square(X0 + i * .786f, 119 + (at(i * 1.54f) * .5f + smooth(i * 1.54f, 5) * .5f) * 105, 7.6f, col(.163f, .96f, .1f));
    }
    void column(float cx, int from, int dir) {
        for (int y = 0; y < 120; y++) { float a = at(from + dir * y * 3.4f) * 78, b = at(from + dir * (y * 3.4f + 3.4f)) * 78, m = cx + (a + b) / 2, h = 34 + fabsf(b - a) * 1.1f; rect(m - h, y * 2.f, h, 2, col(.17f, 0), col(.17f, .85f), ADD); rect(m, y * 2.f, h, 2, col(.17f, .85f), col(.17f, 0), ADD); }
    }
    void petals() {
        const int N = 64; auto pt = [&](int i) { i = i % N * 8; return p(158 + smooth(i, 3) * 118, 119 + smooth((i + DELAY) % WAVE, 3) * 104, col(.15f, .82f)); };
        for (int i = 0; i < N; i++) tri(p(158, 119, col(0, 1)), pt(i), pt(i + 1), 0, HALF);
    }
    void pipes() {
        static const float H[6] = { 0, .07f, .15f, .25f, .34f, .39f }; float sum = 0, x = X0 + 4; for (float b : band) sum += .16f + b * b; float h = 160 + std::min(1.f, loud * 1.3f) * 100, y = 119 - h / 2;
        for (int i = 0; i < 6; i++) { float wd = (.16f + band[i] * band[i]) / sum * 252; rect(x, y, wd / 2, h, col(H[i], 0), col(H[i], .94f)); rect(x + wd / 2, y, wd / 2, h, col(H[i], .94f), col(H[i], 0)); x += wd; }
    }
    void blur() { for (int i = 0; i < 64; i++) { float x = X0 + i * 4.1f, y = 119 + (smooth(i * 8, 12) * .75f + smooth(i * 8, 2) * .35f) * 105; rect(x - 7, y - 9, 13, 18, col(0, .20f), col(0, .20f), ADD); rect(x - 9, y - 5, 18, 10, col(0, .12f), col(0, .12f), ADD); } }
    void tangle() {
        const int N = 170; auto pt = [&](int i) { i = std::min(WAVE - DELAY - 1, i * 2); return std::pair<float, float>{ 158 + smooth(i, 2) * 105, 119 - smooth(i + DELAY, 2) * 98 }; };
        for (int i = 0; i < N; i++) { auto a = pt(i), b = pt(i + 1); auto r = [](std::pair<float, float> q) { return std::min(1.f, hypotf(q.first - 158, q.second - 119) / 80); }; float u = 1 + r(a) * 4.5f, v = 1 + r(b) * 4.5f; Col c = col(.99f, .35f + r(a) * .62f, .07f), d = col(.99f, .35f + r(b) * .62f, .07f);
            four(p(a.first - u / 2, a.second - u, c), p(a.first + u / 2, a.second + u, c), p(b.first + v / 2, b.second + v, d), p(b.first - v / 2, b.second - v, d), LIGHTEN); four(p(a.first - u, a.second + u / 2, c), p(a.first + u, a.second - u / 2, c), p(b.first + v, b.second - v / 2, d), p(b.first - v, b.second + v / 2, d), LIGHTEN); }
    }
    void spikes() {
        static const int count[6] = { 2, 3, 6, 9, 12, 19 }; static const float H[6] = { .02f, .14f, .20f, .28f, .33f, .39f };
        for (int b = 0; b < 6; b++) { float step = 316.f / count[b], half = std::min(24.f, step * (b > 3 ? .24f : .36f)), h = std::min(116.f, 6 + band[b] * (75 + b * 24)); for (int i = 0; i < count[b]; i++) for (int s = -1; s <= 1; s += 2) { float x = step * (i + .32f + (s > 0 ? .25f : 0)) + b * 3, y = 119 + s * 3.f; tri(p(x - half, y, col(H[b], .10f)), p(x, y + s * h, col(H[b], .58f)), p(x + half, y, col(H[b], .10f)), 0, ADD); tri(p(x - half * .6f, y, col(H[b], .22f)), p(x, y + s * h * .8f, col(H[b], .22f)), p(x + half * .6f, y, col(H[b], .22f)), 0, ADD); } }
    }
    float ring[3][96] = {};
    void rings() {
        memmove(ring[0], ring[1], sizeof ring[0] * 2); const int N = 96; for (int i = 0; i < N; i++) { float e = std::min(1.f, i / 12.f); ring[2][i] = at(i * 2.6f) * e + at(i * 2.6f + N * 2.6f) * (1 - e); }
        static const float R[3] = { 22, 46, 74 }, A[3] = { 34, 34, 34 }, Z[3] = { 3, 5, 10 };
        for (int k = 0; k < 4; k++) for (int j = 0; j < N * 2; j++) {      // the outer ring is drawn twice: red rim, then pink
            int g = std::min(k, 2), a = j / 2, b = (a + 1) % N; float v = j & 1 ? (ring[g][a] + ring[g][b]) / 2 : ring[g][a]; P q = polar(std::max(3.f, R[g] + v * A[g]), j * PI / N, col(0));
            Col c = k == 3 ? col(.985f, 1, .36f) : k == 2 ? col(.99f, .85f, .05f) : k == 1 ? col(.135f, 1, .25f) : col(.12f, .9f, .1f); square(q.x, q.y, k == 2 ? Z[2] + 3 : Z[g], c); }
    }
    struct Leg { float dx, dy; }; std::vector<Leg> legs; float sx = 90, sy = 40; int snakeAt = 0;
    void snake() {
        auto grow = [&] {
            float x = sx, y = sy; for (auto &l : legs) { x += l.dx; y += l.dy; } bool across = legs.empty() || legs.back().dx == 0; float len = 45 + band[snakeAt % 6] * 100 + rnd(60), d = rnd(2) ? len : -len;
            if (across) { if (x + d < 0 || x + d > VW) d = -d; legs.push_back({ d, 0 }); } else { if (y + d < 0 || y + d > VH) d = -d; legs.push_back({ 0, d }); }
            if (legs.size() > 13) { sx += legs[0].dx; sy += legs[0].dy; legs.erase(legs.begin()); } snakeAt++;
        };
        while (legs.size() < 10) grow(); if (clock % 5 == 0 || band[0] > .75f) grow();
        float x = sx, y = sy; int n = 0; const Col c = col(.985f, .97f, .42f);
        for (auto &l : legs) {
            const int K = 12; auto wob = [&](int k) { float e = k == 0 || k == K ? 0 : 1; return at(float(n * 11 + k * 5)) * 5 * e; };
            for (int k = 0; k < K; k++) { float a = k / float(K), b = (k + 1) / float(K), u = wob(k), v = wob(k + 1); if (l.dy == 0) four(p(x + l.dx * a, y + u - 5, c), p(x + l.dx * b, y + v - 5, c), p(x + l.dx * b, y + v + 5, c), p(x + l.dx * a, y + u + 5, c), ADD); else four(p(x + u - 5, y + l.dy * a, c), p(x + v - 5, y + l.dy * b, c), p(x + v + 5, y + l.dy * b, c), p(x + u + 5, y + l.dy * a, c), ADD); }
            x += l.dx; y += l.dy; n++;
        }
    }
};
