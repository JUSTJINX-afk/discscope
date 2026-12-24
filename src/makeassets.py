"""Bakes the DiscScope font (from makefont.py) and the program icon."""
import os
from fontTools.ttLib import TTFont
from PIL import Image, ImageDraw, ImageFont
import makefont
out = open("font.h", "w")
out.write("struct Glyph{int off;unsigned char w,h;signed char x,y;unsigned char adv;};\n")
data, tables = bytearray(), []


def shrink(im, sx, sy):
    """Scale down so that the glyph origin (200, 550) lands on pixel (16, 40)."""
    pad = Image.new("L", (3000, 3000)); ox, oy = round(16 / sx), round(40 / sy)
    w, h = 64 / sx, 64 / sy
    pad.paste(im, (1000 + ox - 200, 500 + oy - 550))
    return pad.crop((1000, 500, 1000 + round(w), 500 + round(h))).resize((64, 64), Image.BOX)


if not os.path.exists("DiscScope.ttf"):
    makefont.main()
FONT = "DiscScope.ttf"
have = TTFont(FONT).getBestCmap()
# (cap height in pixels, sample word, its width in pixels), measured from a real console screenshot
styles = [(10, "MIN", 27), (11.5, "CONTINUE", 75), (16, "2345", 50), (16, "CD PLAYER", 117), (17, "EXIT", 57)]
caps = []
for cap, word, width in styles:
    big = ImageFont.truetype(FONT, 400)
    box = big.getbbox("H", anchor="ls"); sy = cap / -box[1]; sx = width / big.getlength(word)
    caps.append(round(cap)); row = []
    for c in range(32, 256):
        ch = chr(c) if c in have else ""      # width 0 means "not in this font"
        im = Image.new("L", (1000, 800)); ImageDraw.Draw(im).text((200, 550), ch, 255, font=big, anchor="ls")
        # shrink so that the origin (200, 550) lands on pixel (16, 40)
        im = shrink(im, sx, sy)
        b = im.getbbox() or (16, 40, 16, 40)
        row.append("{%d,%d,%d,%d,%d,%d}" % (len(data), b[2]-b[0], b[3]-b[1], b[0]-16, b[1]-40, round(big.getlength(ch) * sx)))
        # seven steps of see-through, like a small console font texture
        data += bytes(round(v / 255 * 7) * 36 for v in im.crop(b).tobytes()) if b[2] > b[0] else b""
    tables.append("{" + ",".join(row) + "}")
sizes = styles
out.write("static const int fontCap[]={%s};\n" % ",".join(map(str, caps)))
out.write("static const Glyph glyphs[%d][224]={%s};\n" % (len(sizes), ",\n".join(tables)))
out.write("static const unsigned char fontBits[]={%s};\n" % ",".join(map(str, data)))
n = 256; im = Image.new("RGBA", (n, n))
for y in range(n):
    for x in range(n):
        dx, dy = (x-127.5)/122, (y-127.5)/122; r = (dx*dx+dy*dy)**.5
        if r < 1:
            l = max(0, 1-((dx+.3)**2+(dy+.3)**2)**.5/1.35)**1.3
            im.putpixel((x, y), (int(20+130*l), int(20+130*l), int(60+195*l), 255))
ImageDraw.Draw(im).polygon([(96, 70), (96, 186), (194, 128)], fill=(255, 255, 255, 255))
im.save("app.ico", sizes=[(16,16),(32,32),(48,48),(256,256)])
