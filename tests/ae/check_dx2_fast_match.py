# DupliX 2 against DupliX's Fast (2D), case by case (tests/ae/dx2_fast_match.jsx): v1_<i>.png and v2_<i>.png must be
# the same picture. Prints per case the pixels that differ and the largest channel difference.
import sys
from pathlib import Path

from PIL import Image, ImageChops


def main(out: Path, gpu: bool) -> int:
    ok = True
    for i in range(7):
        a, b = out / f"v1_{i}.png", out / f"v2_{i}.png"
        if not a.exists() or not b.exists():
            print(f"case {i}: missing {a.name if not a.exists() else b.name}")
            ok = False
            continue
        ia, ib = Image.open(a).convert("RGBA"), Image.open(b).convert("RGBA")
        diff = ImageChops.difference(ia, ib)
        px = diff.getdata()
        n = sum(1 for p in px if max(p) > 0)
        worst = max(max(p) for p in px)
        # the copy is there at all (not a blank picture on both sides)
        bg = ia.getpixel((2, 2))
        drawn = sum(1 for p in ia.getdata() if max(abs(p[k] - bg[k]) for k in range(3)) > 30)
        # on the GPU the homography is held in floats: DupliX's and DupliX 2's, built in another order, round some
        # pixels the other way (+-1 in 8 bpc, as DupliX's GPU against its CPU); on the CPU the same pixels
        same = n == 0 or (gpu and worst <= 1)
        print(f"case {i}: {n} pixel(s) differ, largest difference {worst}, copy pixels {drawn}: {'ok' if same and drawn > 500 else 'WRONG'}")
        ok &= same and drawn > 500
    print("DX2 FAST MATCH PASS" if ok else "DX2 FAST MATCH FAIL")
    return 0 if ok else 1


if __name__ == "__main__":
    sys.exit(main(Path(sys.argv[1]), len(sys.argv) > 2 and sys.argv[2] == "gpu"))
