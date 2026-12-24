"""Draws the DiscScope typeface from scratch and saves it as DiscScope.ttf.

Every letter is built here from rectangles, polygons, rings and strokes.
Capitals are 700 units tall. Lowercase letters use the capital shapes.
"""
import math
import unicodedata
from fontTools.fontBuilder import FontBuilder
from fontTools.pens.ttGlyphPen import TTGlyphPen
from shapely.affinity import rotate, scale, translate
from shapely.geometry import LineString, Point, Polygon, box
from shapely.geometry.polygon import orient
from shapely.ops import unary_union

H, S, B = 700, 172, 124          # height, upright thickness, crossbar thickness


def poly(*p): return Polygon(p)
def join(*g): return unary_union(g)
def oval(cx, cy, rx, ry): return scale(Point(0, 0).buffer(1, 24), rx, ry, origin=(0, 0)).__class__(
    [(x + cx, y + cy) for x, y in scale(Point(0, 0).buffer(1, 24), rx, ry, origin=(0, 0)).exterior.coords])
def ring(cx, cy, rx, ry, s=S, b=B): return oval(cx, cy, rx, ry) - oval(cx, cy, rx - s, ry - b)


def stem(x, y0=0, y1=H, w=S):
    """An upright, very slightly thinner in the middle."""
    m, d = (y0 + y1) / 2, 7
    return poly((x, y0), (x + d, m), (x, y1), (x + w, y1), (x + w - d, m), (x + w, y0))


def bar(x0, x1, y, b=B, cut=10):
    """A crossbar with a slightly slanted end."""
    return poly((x0, y), (x1 + cut, y), (x1, y + b), (x0, y + b))


def stroke(points, w0, w1=None):
    """A smooth line through the points; w0 is thickness across, w1 up and down."""
    w1 = w1 or w0
    p = [points[0]] + list(points) + [points[-1]]
    line = []
    for i in range(1, len(p) - 2):
        a, b, c, d = p[i - 1:i + 3]
        for k in range(12):
            t = k / 12
            line.append(tuple(.5 * (2 * b[j] + (c[j] - a[j]) * t + (2 * a[j] - 5 * b[j] + 4 * c[j] - d[j]) * t * t
                                    + (3 * b[j] - a[j] - 3 * c[j] + d[j]) * t ** 3) for j in (0, 1)))
    line.append(points[-1])
    k = w0 / w1
    s = LineString([(x / k, y) for x, y in line]).buffer(w1 / 2, cap_style=2, join_style=1)
    return scale(s, k, 1, origin=(0, 0))


def bowl(x, y0, y1, right, s=S, b=B):
    """The round half of D, P, R and B."""
    m, ry = (y0 + y1) / 2, (y1 - y0) / 2
    k = min(right - x, ry * 1.12)
    out = (oval(right - k, m, k, ry) & box(right - k, y0, right, y1)) | box(x, y0, right - k + 1, y1)
    inn = (oval(right - k, m, k - s, ry - b) & box(right - k, y0, right, y1)) | box(x, y0 + b, right - k + 1, y1 - b)
    return out - inn


G = {}
G["A"] = poly((0, 0), (226, 700), (416, 700), (642, 0), (456, 0), (416, 142), (216, 142), (176, 0)) - poly((250, 262), (318, 520), (384, 262))
G["B"] = join(stem(0), bowl(80, 330, 700, 480), bowl(80, 0, 400, 515))
C = ring(345, 350, 345, 362, 178, 128)
G["C"] = (C & box(0, -20, 505, 720)) - poly((345, 180), (600, 118), (600, 582), (345, 520)) - box(330, 190, 600, 510)
G["D"] = join(stem(0), bowl(80, 0, 700, 625, 180))
G["E"] = join(stem(0), bar(80, 400, 0), bar(80, 365, 296, 116), bar(80, 392, 576, cut=-8))
G["F"] = join(stem(0), bar(80, 365, 280, 116), bar(80, 392, 576, cut=-8))
G["G"] = join((C & box(0, -20, 590, 720)) - poly((345, 330), (640, 330), (640, 590), (345, 520)) - box(345, 190, 440, 510), stem(424, 40, 372, 168)) & box(0, -20, 592, 720)
G["H"] = join(stem(0), stem(436), box(80, 292, 500, 412))
G["I"] = stem(0)
G["J"] = join(stem(130, 120, 700), stroke([(216, 200), (200, 70), (110, -10), (0, -20)], 172, 124) & box(-40, -120, 302, 220))
G["K"] = join(stem(0), poly((165, 372), (400, 700), (600, 700), (330, 375), (620, 0), (404, 0), (165, 330)))
G["L"] = join(stem(0), bar(80, 392, 0, 128))
G["M"] = poly((0, 0), (52, 700), (268, 700), (398, 330), (528, 700), (744, 700), (796, 0), (628, 0), (596, 470), (452, 40), (344, 40), (200, 470), (162, 0))
G["N"] = poly((0, 0), (0, 700), (178, 700), (446, 262), (446, 700), (606, 700), (606, 0), (440, 0), (160, 452), (160, 0))
G["O"] = ring(345, 350, 345, 362, 180, 128)
G["P"] = join(stem(0), bowl(80, 262, 700, 500))
G["Q"] = join(G["O"], poly((330, 160), (470, 160), (720, -110), (510, -110)))
G["R"] = join(stem(0), bowl(80, 286, 700, 492), poly((190, 330), (372, 330), (600, 0), (390, 0)))
G["S"] = stroke([(425, 566), (340, 634), (215, 634), (112, 575), (100, 470), (190, 385), (300, 335), (374, 240), (352, 120), (240, 62), (125, 66), (10, 130)], 160, 132)
G["T"] = join(stem(176), poly((0, 572), (-10, 700), (534, 700), (524, 572)))
G["U"] = join(stem(0, 260, 700), stem(418, 260, 700), ring(295, 262, 295, 274, S, 130) & box(-10, -20, 600, 264))
G["V"] = poly((0, 700), (190, 700), (322, 220), (454, 700), (636, 700), (408, 0), (226, 0))
G["W"] = poly((0, 700), (184, 700), (270, 250), (376, 700), (556, 700), (662, 250), (748, 700), (926, 700), (764, 0), (580, 0), (466, 450), (350, 0), (166, 0))
G["X"] = poly((0, 700), (210, 700), (320, 490), (430, 700), (628, 700), (424, 362), (642, 0), (430, 0), (314, 226), (196, 0), (-6, 0), (208, 356))
G["Y"] = poly((0, 700), (196, 700), (302, 448), (408, 700), (592, 700), (384, 288), (384, 0), (212, 0), (212, 288))
G["Z"] = poly((20, 700), (520, 700), (520, 590), (212, 128), (530, 128), (520, 0), (0, 0), (0, 104), (306, 572), (20, 572))
G["0"] = ring(275, 350, 275, 362, 186, 108)
G["1"] = poly((206, 0), (206, 520), (40, 455), (0, 562), (262, 700), (392, 700), (392, 0))
G["2"] = join(stroke([(28, 560), (120, 628), (250, 636), (352, 580), (352, 460), (262, 320), (118, 110)], 172, 142) & box(-30, 60, 520, 720), poly((0, 0), (0, 120), (110, 190), (300, 136), (500, 136), (488, 0)))
G["3"] = join(stroke([(30, 604), (140, 638), (260, 622), (322, 540), (276, 432), (150, 388)], 172, 128), stroke([(120, 382), (270, 356), (352, 250), (322, 122), (200, 58), (0, 78)], 180, 130))
G["4"] = poly((290, 0), (290, 142), (0, 142), (0, 262), (258, 700), (458, 700), (458, 272), (540, 272), (540, 142), (458, 142), (458, 0)) - poly((162, 272), (290, 500), (290, 272))
G["5"] = join(poly((52, 700), (440, 700), (426, 566), (192, 566), (184, 440), (40, 372)), stroke([(80, 398), (220, 412), (334, 344), (352, 220), (286, 108), (160, 60), (0, 78)], 180, 134))
G["6"] = join(ring(275, 226, 275, 240, 180, 104), stroke([(88, 240), (112, 420), (210, 572), (400, 648)], 176, 118))
G["7"] = poly((0, 700), (506, 700), (506, 590), (250, 0), (52, 0), (308, 560), (0, 560))
G["8"] = join(ring(268, 524, 236, 188, 158, 92), ring(268, 196, 268, 208, 172, 98))
G["9"] = rotate(G["6"], 180, origin=(275, 350))
dot = box(0, 0, 170, 165)
G["."] = dot
G[","] = poly((20, 165), (190, 165), (110, -130), (0, -130))
G[":"] = join(dot, translate(dot, 0, 330))
G[";"] = join(G[","], translate(dot, 20, 330))
G["!"] = join(dot, poly((-6, 700), (176, 700), (138, 225), (32, 225)))
G["?"] = join(translate(dot, 120, 0), stroke([(10, 590), (130, 638), (260, 610), (310, 520), (250, 420), (205, 330), (205, 215)], 165, 128))
G["'"] = poly((0, 700), (150, 700), (118, 450), (32, 450))
G["\u2019"] = translate(G[","], 0, 535)
G['"'] = join(G["'"], translate(G["'"], 210))
G["-"] = box(0, 240, 290, 365)
G["\u2013"] = box(0, 240, 440, 365)
G["_"] = box(0, -110, 480, -20)
G["+"] = join(box(0, 252, 480, 372), box(180, 72, 300, 552))
G["="] = join(box(0, 150, 460, 262), box(0, 362, 460, 474))
G["<"] = poly((440, 560), (0, 360), (0, 264), (440, 64), (440, 200), (180, 312), (440, 424))
G[">"] = scale(G["<"], -1, 1)
G["/"] = poly((0, -60), (250, 740), (380, 740), (130, -60))
G["("] = stroke([(230, 780), (110, 580), (82, 330), (110, 90), (230, -110)], 150, 120)
G[")"] = scale(G["("], -1, 1)
G["["] = join(box(0, -100, 145, 760), box(0, -100, 260, 0), box(0, 660, 260, 760))
G["]"] = scale(G["["], -1, 1)
G["#"] = join(box(0, 160, 560, 260), box(0, 430, 560, 530), poly((90, 0), (190, 700), (300, 700), (200, 0)), poly((310, 0), (410, 700), (520, 700), (420, 0)))
G["*"] = translate(join(*[rotate(box(-48, 0, 48, 200), a, origin=(0, 0)) for a in range(0, 360, 72)]), 190, 510)
G["&"] = join(ring(250, 540, 180, 172, 128, 100), ring(240, 196, 240, 208, 160, 116) - poly((330, 250), (520, 420), (520, 180)), poly((130, 480), (296, 500), (690, 0), (480, 0)), poly((430, 190), (560, 380), (690, 380), (520, 90)))
G["%"] = join(ring(150, 530, 150, 180, 100, 80), ring(640, 170, 150, 180, 100, 80), poly((160, 0), (510, 700), (630, 700), (280, 0)))
G["$"] = join(G["S"], box(175, -100, 285, 800))
G["@"] = join(ring(380, 310, 380, 400, 90, 80) - poly((420, 200), (800, 200), (800, 40), (420, 40)), ring(370, 310, 180, 200, 100, 90), box(450, 130, 550, 500))

ACCENT = {"\u0301": poly((-10, 750), (60, 910), (210, 910), (90, 750)), "\u0302": poly((-140, 750), (-50, 910), (50, 910), (140, 750), (40, 750), (0, 820), (-40, 750)),
          "\u0303": stroke([(-140, 780), (-70, 850), (60, 790), (140, 860)], 80), "\u0308": join(box(-140, 760, -20, 880), box(30, 760, 150, 880)),
          "\u030a": ring(0, 835, 95, 85, 50, 42), "\u0327": poly((-40, 20), (50, 20), (90, -150), (-60, -150))}
ACCENT["\u0300"] = scale(ACCENT["\u0301"], -1, 1, origin=(0, 0))


def shapes():
    out = dict(G)
    for code in range(0xC0, 0x100):
        parts = unicodedata.normalize("NFD", chr(code).upper())
        if len(parts) == 2 and parts[0] in G and parts[1] in ACCENT:
            g = G[parts[0]]
            mid = (g.bounds[0] + g.bounds[2]) / 2
            out[chr(code)] = join(g, translate(ACCENT[parts[1]], mid))
    out["\u00d8"] = join(G["O"], poly((40, -50), (560, 750), (650, 750), (130, -50)))
    out["\u00c6"] = join(G["A"] & box(0, 0, 420, 700), translate(G["E"], 340))
    for lo in [chr(c) for c in range(97, 123)] + ["\u00f8", "\u00e6"]:
        out[lo] = out[lo.upper()]
    return out


ROUND, SLANT = set("CDGOQ0689"), set("AVWY47T")


def main():
    glyphs, metrics, cmap = {".notdef": TTGlyphPen(None).glyph(), "space": TTGlyphPen(None).glyph()}, {".notdef": (300, 0), "space": (215, 0)}, {32: "space", 160: "space"}
    for ch, g in shapes().items():
        g = g.buffer(9, join_style=1).buffer(-9, join_style=1).simplify(1.2)       # soften inside corners a touch
        side = 27 if ch.upper() in ROUND else 4 if ch.upper() in SLANT else 38
        g = translate(g, side - g.bounds[0])
        pen = TTGlyphPen(None)
        for p in getattr(g, "geoms", [g]):
            p = orient(p, -1)
            for r in [p.exterior, *p.interiors]:
                pts = [(round(x), round(y)) for x, y in r.coords[:-1]]
                pen.moveTo(pts[0]); [pen.lineTo(q) for q in pts[1:]]; pen.closePath()
        name = "u%04X" % ord(ch)
        glyphs[name], cmap[ord(ch)] = pen.glyph(), name
        metrics[name] = (round(g.bounds[2] + side), round(g.bounds[0]))
    fb = FontBuilder(1000, isTTF=True)
    fb.setupGlyphOrder(list(glyphs)); fb.setupCharacterMap(cmap); fb.setupGlyf(glyphs); fb.setupHorizontalMetrics(metrics)
    fb.setupHorizontalHeader(ascent=930, descent=-200)
    fb.setupNameTable({"familyName": "DiscScope", "styleName": "Bold", "fullName": "DiscScope Bold", "psName": "DiscScope-Bold"})
    fb.setupOS2(sTypoAscender=930, sTypoDescender=-200, usWinAscent=930, usWinDescent=200, sCapHeight=700, usWeightClass=700); fb.setupPost()
    fb.save("DiscScope.ttf")


if __name__ == "__main__":
    main()
