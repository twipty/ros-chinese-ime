import os, sys
from PIL import Image

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)
SVG_DIR = os.path.join(ROOT, "svg")
INV_DIR = os.path.join(HERE, "inverted-bitmaps")
GEAR_DIR = os.path.join(HERE, "gear-bitmaps")
KBD_DIR = os.path.join(HERE, "keyboard-bitmaps")
BRAND = {"pinyin": (184, 2, 89), "xingma": (124, 23, 223)}
THEMED = {"open-on", "width-half", "width-full", "punctuation-zh",
          "glyph-quick", "glyph-full", "sentence-on", "settings-single",
          "keyboard-on", "keyboard-off"}
NEUTRAL = {"open-off", "punctuation-en", "sentence-off"}
issues = []


def has_near(colors, rgb, tol=24):
    return any(sum(abs(a - b) for a, b in zip(c, rgb)) <= tol for c in colors)


sheet = Image.open(os.path.join(ROOT, "ui-icon-sheet.png"))
print("sheet:", sheet.size, sheet.mode)
if sheet.size != (1800, 1600):
    issues.append(f"sheet size {sheet.size} != (1800, 1600)")

for kind, rgb in BRAND.items():
    svg = os.path.join(SVG_DIR, f"{kind}-inverted.svg")
    if not os.path.exists(svg):
        issues.append(f"missing inverted SVG: {svg}")
    else:
        text = open(svg, encoding="utf-8").read()
        hexc = "#%02X%02X%02X" % rgb
        if hexc not in text:
            issues.append(f"{kind}-inverted.svg: missing fill {hexc}")
    for folder, name, size in (
        (INV_DIR, f"{kind}.png", (16, 16)),
        (GEAR_DIR, f"{kind}.png", (18, 18)),
    ):
        path = os.path.join(folder, name)
        if not os.path.exists(path):
            issues.append(f"missing bitmap: {path}")
        elif Image.open(path).size != size:
            issues.append(f"bitmap size {Image.open(path).size} != {size}: {path}")
    for state in ("on", "off"):
        path = os.path.join(KBD_DIR, f"{kind}-{state}.png")
        if not os.path.exists(path):
            issues.append(f"missing keyboard bitmap: {path}")
        elif Image.open(path).size != (18, 18):
            issues.append(f"keyboard bitmap size != (18, 18): {path}")

for kind, rgb in BRAND.items():
    folder = os.path.join(ROOT, kind)
    files = sorted(os.listdir(folder))
    print(kind, "PNG count:", len(files))
    if len(files) != 16:
        issues.append(f"{kind}: expected 16 PNGs, got {len(files)}")
    for name in files:
        im = Image.open(os.path.join(folder, name)).convert("RGBA")
        exp = ((20, 18) if name.startswith("softkey-menu")
               else (16, 18) if name == "softkey-close.png" else (18, 18))
        if im.size != exp:
            issues.append(f"{kind}/{name}: size {im.size} != {exp}")
        colors = {p[:3] for p in im.get_flattened_data()}
        if name.startswith("toolbar-"):
            key_state = name[len("toolbar-"):-4]
            matched = has_near(colors, rgb) if key_state == "open-on" else rgb in colors
            if key_state in THEMED and not matched:
                issues.append(f"{kind}/{name}: missing brand color {rgb}")
            if key_state in NEUTRAL and rgb in colors:
                issues.append(f"{kind}/{name}: unexpected brand color in neutral state")

print("issues:", issues if issues else "none")
sys.exit(1 if issues else 0)
