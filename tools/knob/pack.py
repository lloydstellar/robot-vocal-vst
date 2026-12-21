"""Lays the shadow under every step of the knob, fades it to the picture's edge and saves small PNGs."""
import subprocess, sys, pathlib
import numpy as np
from PIL import Image
src, dst = map(pathlib.Path, sys.argv[1:3]); dst.mkdir(parents=True, exist_ok=True)
sh = Image.open(src / "shadow.png").convert("RGBA"); n = sh.width
y, x = np.mgrid[:n, :n] - (n - 1) / 2; r = np.hypot(x, y) / (n / 2) * 1.2
a = np.array(sh); a[..., 3] = (a[..., 3] * np.clip((1.19 - r) / .15, 0, 1)).astype("uint8"); a[..., :3] = 0
sh = Image.fromarray(a)
for f in sorted(src.glob("knob_*.png")):
    out = sh.copy(); out.alpha_composite(Image.open(f).convert("RGBA")); p = dst / f.name; out.save(p)
    subprocess.run(["pngquant", "--force", "--strip", "--speed", "1", "--output", str(p), "256", str(p)], check=True)
