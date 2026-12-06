#!/usr/bin/env python3
"""Generate the Android launcher icon set from a single square master image."""
import os, sys
from PIL import Image, ImageOps, ImageDraw, ImageFilter

SRC = sys.argv[1] if len(sys.argv) > 1 else "/home/cua/workspace/icons/icon-source-fixed.webp"
RES = "app/src/main/res"
SS = 4  # supersample factor for smooth masks

art = Image.open(SRC).convert("RGBA")
side = min(art.size)
art = ImageOps.fit(art, (side, side), Image.LANCZOS)

DN = {"mdpi": 1.0, "hdpi": 1.5, "xhdpi": 2.0, "xxhdpi": 3.0, "xxxhdpi": 4.0}
LEGACY, ADAPTIVE = 48, 108

def save(img, bucket, name):
    d = os.path.join(RES, bucket)
    os.makedirs(d, exist_ok=True)
    img.save(os.path.join(d, name + ".png"), optimize=True)

def rounded(img, radius_ratio):
    """Rounded-square mask, antialiased by supersampling."""
    s = img.size[0]
    big = Image.new("L", (s * SS, s * SS), 0)
    ImageDraw.Draw(big).rounded_rectangle(
        (0, 0, s * SS - 1, s * SS - 1), radius=int(s * SS * radius_ratio), fill=255)
    mask = big.resize((s, s), Image.LANCZOS)
    out = img.copy()
    out.putalpha(mask)
    return out

def circled(img):
    s = img.size[0]
    big = Image.new("L", (s * SS, s * SS), 0)
    ImageDraw.Draw(big).ellipse((0, 0, s * SS - 1, s * SS - 1), fill=255)
    mask = big.resize((s, s), Image.LANCZOS)
    out = img.copy()
    out.putalpha(mask)
    return out

for dpi, k in DN.items():
    # ---- legacy square / round ----
    s = int(LEGACY * k)
    leg = art.resize((s, s), Image.LANCZOS)
    save(rounded(leg, 0.20), f"mipmap-{dpi}", "ic_launcher")
    save(circled(leg), f"mipmap-{dpi}", "ic_launcher_round")

    # ---- adaptive: 108dp canvas ----
    a = int(ADAPTIVE * k)
    inner = int(a * 0.66)                      # 66% safe zone
    off = (a - inner) // 2

    # background: full-bleed art, blurred so the edge bleed is not distracting
    bg = ImageOps.fit(art, (a, a), Image.LANCZOS).filter(
        ImageFilter.GaussianBlur(max(2, a // 28)))
    save(bg, f"mipmap-{dpi}", "ic_launcher_bg")

    # foreground: sharp art inside the safe zone
    fg = Image.new("RGBA", (a, a), (0, 0, 0, 0))
    fg.paste(art.resize((inner, inner), Image.LANCZOS), (off, off))
    save(fg, f"mipmap-{dpi}", "ic_launcher_fg")

    # monochrome: white silhouette from luminance
    mono = Image.new("RGBA", (a, a), (0, 0, 0, 0))
    lum = ImageOps.grayscale(art.resize((inner, inner), Image.LANCZOS))
    white = Image.new("RGBA", (inner, inner), (255, 255, 255, 255))
    white.putalpha(lum)
    mono.paste(white, (off, off))
    save(mono, f"mipmap-{dpi}", "ic_launcher_mono")

# ---- welcome-screen logo (full-bleed art, rounded) ----
d = os.path.join(RES, "drawable-nodpi")
os.makedirs(d, exist_ok=True)
rounded(art.resize((432, 432), Image.LANCZOS), 0.22).save(
    os.path.join(d, "logo_badge.png"), optimize=True)

# ---- adaptive-icon manifests ----
anydpi = os.path.join(RES, "mipmap-anydpi-v26")
os.makedirs(anydpi, exist_ok=True)
XML = ('<?xml version="1.0" encoding="utf-8"?>\n'
       '<adaptive-icon xmlns:android="http://schemas.android.com/apk/res/android">\n'
       '    <background android:drawable="@mipmap/ic_launcher_bg" />\n'
       '    <foreground android:drawable="@mipmap/ic_launcher_fg" />\n'
       '    <!-- Android 13+ themed icons -->\n'
       '    <monochrome android:drawable="@mipmap/ic_launcher_mono" />\n'
       '</adaptive-icon>\n')
for n in ("ic_launcher", "ic_launcher_round"):
    with open(os.path.join(anydpi, n + ".xml"), "w") as f:
        f.write(XML)

print("generated")
