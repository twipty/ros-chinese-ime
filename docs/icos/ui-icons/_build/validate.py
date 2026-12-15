"""校验 ArtCraft 工具栏图标资产（2026-12-15 矢量重绘版）。

覆盖：矢量母版 .vectorcraft、符号 SVG（18×18 viewBox）、6 档透明 PNG、
18 px 运行时副本（pinyin/、xingma/）、总览图尺寸与产品色。

用法（需 Pillow）：
  /home/twipty/.workbuddy/binaries/python/envs/default/bin/python \
      docs/icos/ui-icons/_build/validate.py
"""
import os
import sys
from PIL import Image

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)
ART = os.path.join(ROOT, "artcraft")
STATES = [
    "open-on", "open-off", "width-half", "width-full",
    "punctuation-zh", "punctuation-en", "glyph-quick", "glyph-full",
    "sentence-on", "sentence-off", "settings-single",
    "keyboard-on", "keyboard-off",
]
SIZES = [18, 36, 54, 72, 144, 288]
BRAND = {"pinyin": (184, 2, 89), "xingma": (124, 23, 223)}
THEMED = {"open-on", "width-half", "width-full", "punctuation-zh",
          "glyph-quick", "glyph-full", "sentence-on", "settings-single",
          "keyboard-on", "keyboard-off"}
NEUTRAL = {"open-off", "punctuation-en", "sentence-off"}
issues = []


def has_near(colors, rgb, tol=24):
    return any(sum(abs(a - b) for a, b in zip(c, rgb)) <= tol for c in colors)


def check(ok, message):
    if not ok:
        issues.append(message)


sheet = Image.open(os.path.join(ROOT, "ui-icon-sheet.png"))
print("sheet:", sheet.size, sheet.mode)
check(sheet.size == (1800, 1340), f"sheet size {sheet.size} != (1800, 1340)")

for kind, rgb in BRAND.items():
    # 矢量母版
    native = os.path.join(ART, f"rose{kind}-toolbar.vectorcraft")
    check(os.path.isfile(native) and os.path.getsize(native) > 100000,
          f"missing or tiny vector master: {native}")
    hexc = "#%02X%02X%02X" % rgb
    svg_dir = os.path.join(ART, "svg", kind)
    for state in STATES:
        name = f"toolbar-{state}"
        svg = os.path.join(svg_dir, name + ".svg")
        if not os.path.isfile(svg):
            issues.append(f"missing SVG master: {svg}")
            continue
        text = open(svg, encoding="utf-8").read()
        if 'viewBox="0 0 18 18"' not in text:
            issues.append(f"{svg}: viewBox is not 0 0 18 18")
        if state in THEMED and hexc.lower() not in text.lower():
            issues.append(f"{svg}: missing brand fill {hexc}")
        if state in NEUTRAL and hexc.lower() in text.lower():
            issues.append(f"{svg}: brand colour in neutral state")
    # 6 档 PNG
    for size in SIZES:
        for state in STATES:
            path = os.path.join(ART, "png", str(size), kind,
                                f"toolbar-{state}.png")
            if not os.path.isfile(path):
                issues.append(f"missing PNG: {path}")
                continue
            im = Image.open(path)
            if im.size != (size, size) or im.mode != "RGBA":
                issues.append(f"{path}: {im.size} {im.mode}, expected "
                              f"({size}, {size}) RGBA")
    # 运行时 18px 副本 + 传统软键盘标题栏图标
    folder = os.path.join(ROOT, kind)
    for state in STATES:
        name = f"toolbar-{state}.png"
        path = os.path.join(folder, name)
        ref = os.path.join(ART, "png", "18", kind, name)
        if not os.path.isfile(path):
            issues.append(f"missing runtime icon: {path}")
            continue
        if open(path, "rb").read() != open(ref, "rb").read():
            issues.append(f"{path}: differs from 18 px ArtCraft export")
        im = Image.open(path).convert("RGBA")
        if im.size != (18, 18):
            issues.append(f"{kind}/{name}: size {im.size} != (18, 18)")
        colors = {p[:3] for p in im.get_flattened_data() if p[3] > 0}
        if state in THEMED and not has_near(colors, rgb):
            issues.append(f"{kind}/{name}: missing brand color {rgb}")
        if state in NEUTRAL and has_near(colors, rgb):
            issues.append(f"{kind}/{name}: unexpected brand color in neutral state")
    for name, size in (("softkey-menu-on", (20, 18)),
                       ("softkey-menu-off", (20, 18)),
                       ("softkey-close", (16, 18))):
        path = os.path.join(folder, name + ".png")
        check(os.path.isfile(path) and Image.open(path).size == size,
              f"{path}: missing or size != {size}")

print("issues:", issues if issues else "none")
sys.exit(1 if issues else 0)
