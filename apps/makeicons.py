"""Makes the DiscScope icon files for every system from makelogo.py. Run it from this folder."""
import os
from PIL import Image, ImageDraw
import makelogo
N = 1024
flat = makelogo.icon().resize((N, N), Image.NEAREST).convert("RGBA")
tile = flat.copy()
mask = Image.new("L", (N, N)); ImageDraw.Draw(mask).rounded_rectangle((60, 60, N - 60, N - 60), 200, fill=255); tile.putalpha(mask)
s = lambda im, n: im.resize((n, n), Image.LANCZOS)
for name, n in {"Icon-60@2x": 120, "Icon-60@3x": 180, "Icon-76~ipad": 76, "Icon-76@2x~ipad": 152, "Icon-83.5@2x~ipad": 167}.items():
    s(flat, n).convert("RGB").save(f"icons/apple/{name}.png")
for name, n in {"Icon": 57, "Icon@2x": 114, "Icon-72": 72, "Icon-72@2x": 144, "Icon-60@2x": 120, "Icon-76": 76, "Icon-76@2x": 152}.items():
    s(flat, n).convert("RGB").save(f"oldphone/icons/{name}.png", optimize=True)
for name, z in {"Default": (320, 480), "Default@2x": (640, 960), "Default-568h@2x": (640, 1136)}.items():      # the last one lets the iPhone 5 use its whole screen
    Image.new("L", z).save(f"oldphone/icons/{name}.png", optimize=True)
tile.save("icons/apple/DiscScope.icns")
s(tile, 256).save("linux/discscope.png")
for d, n in {"mdpi": 48, "hdpi": 72, "xhdpi": 96, "xxhdpi": 144, "xxxhdpi": 192}.items():
    os.makedirs(f"android/app/src/main/res/mipmap-{d}", exist_ok=True); s(tile, n).save(f"android/app/src/main/res/mipmap-{d}/ic_launcher.png")
s(tile, 256).save("../src/app.ico", sizes=[(16, 16), (32, 32), (48, 48), (256, 256)])
makelogo.picture().resize((1280, 960), Image.NEAREST).save("logo.png")
# The pictures in the Windows installer: a blue side with the logo, and the small one at the top
side = Image.new("RGB", (164, 314))
for y in range(314):
    for x in range(164):
        d = min(1, (((x - 82) / 150) ** 2 + ((y - 120) / 230) ** 2) ** .5); side.putpixel((x, y), (int(100 * (1 - d)), int(100 * (1 - d)), int(30 + 200 * (1 - d))))
side.paste(s(flat, 120).convert("RGB"), (22, 60)); side.save("windows/side.bmp"); s(flat, 57).convert("RGB").save("windows/top.bmp")
