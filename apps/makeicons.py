"""Draws the DiscScope icon for each system. Run it from this folder."""
import math
from PIL import Image, ImageDraw
N = 1024
def art(opaque):
    im = Image.new("RGBA", (N, N)); px = im.load()
    for y in range(N):
        for x in range(N):
            l = max(0, 1 - math.hypot((x - 512) / 760, (y - 470) / 760)) ** 1.1; back = (int(4 + 108 * l), int(3 + 108 * l), int(30 + 208 * l), 255)
            dx, dy = (x - 512) / 372, (y - 512) / 372; d = math.hypot(dx, dy); a = max(0, min(1, (1 - d) * 372 + .5))
            k = max(0, 1 - math.hypot(dx + .18, dy + .16) / 1.2); c = [v * (.06 + 1.15 * k) for v in (130, 125, 245)]; c = [v + (255 - v) * k ** 3 * .35 for v in c]
            px[x, y] = tuple(int(back[i] * (1 - a) + min(255, c[i]) * a) for i in range(3)) + (255,)
    dr = ImageDraw.Draw(im); dr.polygon([(400, 320), (400, 704), (740, 512)], fill=(8, 10, 12, 255))
    if not opaque:
        m = Image.new("L", (N, N)); ImageDraw.Draw(m).rounded_rectangle((60, 60, N - 60, N - 60), 200, fill=255); im.putalpha(m)
    return im
flat, tile = art(True), art(False)
s = lambda im, n: im.resize((n, n), Image.LANCZOS)
for name, n in {"Icon-60@2x": 120, "Icon-60@3x": 180, "Icon-76~ipad": 76, "Icon-76@2x~ipad": 152, "Icon-83.5@2x~ipad": 167}.items():
    s(flat, n).convert("RGB").save(f"icons/apple/{name}.png")
tile.save("icons/apple/DiscScope.icns")
s(tile, 256).save("linux/discscope.png")
import os
for d, n in {"mdpi": 48, "hdpi": 72, "xhdpi": 96, "xxhdpi": 144, "xxxhdpi": 192}.items():
    os.makedirs(f"android/app/src/main/res/mipmap-{d}", exist_ok=True); s(tile, n).save(f"android/app/src/main/res/mipmap-{d}/ic_launcher.png")
