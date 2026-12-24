"""Makes sure a test screenshot really shows the DiscScope player and not a blank or unrelated screen."""
import sys
from PIL import Image
bad = False
for name in sys.argv[1:]:
    im = Image.open(name).convert("RGB"); px = im.resize((400, max(1, 400 * im.height // im.width)), Image.NEAREST).tobytes(); px = list(zip(px[::3], px[1::3], px[2::3])); n = len(px)
    share = lambda f: 100 * sum(map(f, px)) / n
    got = {"blue background": (share(lambda p: p[2] > p[0] + 25 and p[2] > p[1] + 25), 8), "red": (share(lambda p: p[0] > 150 and p[1] < 60 and p[2] < 60), .02), "green": (share(lambda p: p[1] > p[0] + 40 and p[1] > p[2] + 15), .02),
           "yellow": (share(lambda p: p[0] > 130 and p[1] > 110 and p[2] < 70), .02), "pink": (share(lambda p: p[0] > 200 and p[1] < 90 and p[2] > 120), .05)}
    ok = all(v >= need for v, need in got.values()); bad |= not ok
    print("OK " if ok else "BAD", name, im.size, ", ".join(f"{k} {v:.2f}%" for k, (v, _) in got.items()))
sys.exit(bad)
