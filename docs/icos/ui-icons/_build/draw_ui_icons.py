"""rose-im 双输入法 UI 图标预览生成器（owner 2026-12-01 调整版）。

变化：
- 输入法开关：开＝产品主图标（枇杷 / 聚花果），关＝大写 A；
- 全/半角：满月＝全角，新月＝半角（默认，故用主题色）；
- 新增中/英标点：中文「。，」组合 / 英文「,.」组合；
- 全/快：2026-12-06 起用 photocraft 文字工具重渲染（16/17 pt）的 18×18 位图，16×16 墨迹与其他图标统一；
- 设置：改用 ⚙ 预栅格化为 18×18 位图；
- 软键盘：⌨ 预栅格化为 18×18 位图，按下态反色。

主图标「开」态：从 ico/*-512.png 原始文件追踪白色负形为反色 SVG，再用
rsvg-convert 栅格化为 16 px 并落入 18 px 图标盒，避免 512→18 直接缩放模糊。
"""
import os
import re
import subprocess
from PIL import Image, ImageDraw, ImageFont

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)
BRAND_ROOT = os.path.dirname(ROOT)


def find_repo_root():
    cur = HERE
    for _ in range(6):
        if os.path.isfile(os.path.join(cur, "ico", "pinyin-512.png")):
            return cur
        cur = os.path.dirname(cur)
    raise RuntimeError("cannot locate ros-pinyin repo root from " + HERE)


REPO = find_repo_root()
SVG_DIR = os.path.join(ROOT, "svg")
TRACE_DIR = os.path.join(os.path.expanduser("~"), ".workbuddy", "tmp", "ui-icons-trace")
INV_DIR = os.path.join(HERE, "inverted-bitmaps")
KBD_DIR = os.path.join(HERE, "keyboard-bitmaps")
GEAR_DIR = os.path.join(HERE, "gear-bitmaps")

MAGENTA = (184, 2, 89)     # #B80259 RosePinyin
VIOLET = (124, 23, 223)    # #7C17DF RoseXingma
INK = (56, 56, 56)         # #383838
CLOSE_INK = (70, 70, 70)   # #464646
IDLE = (152, 152, 152)     # #989898
WHITE = (255, 255, 255)
LTGRAY = (192, 192, 192)
TITLE_BG = (232, 232, 232)
LINE = (216, 216, 216)
TEXT = (37, 41, 48)
MUTED = (103, 109, 120)

FONT_REG = "/usr/share/fonts/noto-cjk/NotoSansCJK-Regular.ttc"
FONT_BOLD = "/usr/share/fonts/noto-cjk/NotoSansCJK-Bold.ttc"
FONT_KEYBOARD = "/usr/share/fonts/noto/NotoSansSymbols2-Regular.ttf"
FONT_GEAR = "/usr/share/fonts/noto/NotoSansSymbols-Regular.ttf"
TTC_INDEX = 2

PRODUCTS = {
    "pinyin": dict(name="RosePinyin", color=MAGENTA, hex="#B80259"),
    "xingma": dict(name="RoseXingma", color=VIOLET, hex="#7C17DF"),
}

# 七枚：Open / Width / Punctuation / Glyph / Sentence / Settings / Keyboard
STATES = [
    ("Open", "输入法开关", "on", "off"),
    ("Width", "全/半角", "half", "full"),
    ("Punctuation", "中/英标点", "zh", "en"),
    ("Glyph", "全/快", "quick", "full"),
    ("Sentence", "整句", "on", "off"),
    ("Settings", "设置", "single", "single"),
    ("Keyboard", "软键盘", "on", "off"),
]
KEYS = [s[0].lower() for s in STATES]
STRIP_WIDTH = 2 * 4 + len(KEYS) * 20  # 148 px


def font(size, bold=False):
    return ImageFont.truetype(FONT_BOLD if bold else FONT_REG, size, index=TTC_INDEX)


def label(d, xy, text, size=18, color=TEXT, bold=False):
    d.text((int(xy[0]), int(xy[1])), text, font=font(size, bold), fill=color)


def centered_text(d, x, y, text, size, color, bold=True, font_path=None):
    """以 18×18 图标盒中心对齐文字或符号。"""
    f = (ImageFont.truetype(font_path, size) if font_path
         else font(size, bold))
    bb = d.textbbox((0, 0), text, font=f)
    w, h = bb[2] - bb[0], bb[3] - bb[1]
    d.text((x + 9 - w / 2 - bb[0], y + 9 - h / 2 - bb[1]),
           text, font=f, fill=color)


# ------------------------------------------------------- 主图标：512 → 反色 SVG → 图标
def export_inverted_svgs():
    """从 ico/*-512.png 追踪白色负形，产出主题色的反色 SVG。"""
    os.makedirs(SVG_DIR, exist_ok=True)
    os.makedirs(TRACE_DIR, exist_ok=True)
    for kind, p in PRODUCTS.items():
        src = Image.open(os.path.join(REPO, "ico", f"{kind}-512.png")).convert("RGBA")
        w, h = src.size
        raw = bytearray()
        for r, g, b, a in src.get_flattened_data():
            whiteness = min(r, g, b) * a // 255
            raw.append(0 if whiteness >= 128 else 255)
        pgm = os.path.join(TRACE_DIR, f"{kind}.pgm")
        with open(pgm, "wb") as f:
            f.write(f"P5\n{w} {h}\n255\n".encode("ascii") + bytes(raw))

        svg_path = os.path.join(SVG_DIR, f"{kind}-inverted.svg")
        subprocess.run(["potrace", "-s", "-a", "1.0", "-O", "0.2",
                        "-o", svg_path, pgm], check=True)
        mask = Image.frombytes("L", (w, h), bytes(raw)).point(
            lambda v: 255 if v == 0 else 0)
        bb = mask.getbbox()
        s = open(svg_path, encoding="utf-8").read()
        s = re.sub(r'width="[^"]+"', 'width="16"', s, count=1)
        s = re.sub(r'height="[^"]+"', 'height="16"', s, count=1)
        s = re.sub(r'viewBox="[^"]+"',
                   f'viewBox="{bb[0]} {bb[1]} {bb[2] - bb[0]} {bb[3] - bb[1]}"',
                   s, count=1)
        hexc = "#%02X%02X%02X" % p["color"]
        s = s.replace('fill="#000000"', f'fill="{hexc}"')
        open(svg_path, "w", encoding="utf-8").write(s)


def export_inverted_bitmaps():
    """把反色 SVG 栅格化为 16 px 透明图，再落入 18 px 图标盒。"""
    os.makedirs(INV_DIR, exist_ok=True)
    for kind in PRODUCTS:
        subprocess.run(["rsvg-convert", "-w", "16", "-h", "16",
                        os.path.join(SVG_DIR, f"{kind}-inverted.svg"),
                        "-o", os.path.join(INV_DIR, f"{kind}.png")], check=True)


def badge_image(kind, c=None):
    img = Image.open(os.path.join(INV_DIR, f"{kind}.png")).convert("RGBA")
    out = Image.new("RGBA", (18, 18), WHITE + (255,))
    out.alpha_composite(img, (1, 1))
    return out


# ---------------------------------------------------------------- 图元


def draw_open_off(d, x, y, c=None):
    centered_text(d, x, y, "A", 14, INK, True)


def draw_width(d, x, y, half, c):
    # 满月＝全角；新月＝半角（默认，用主题色）
    d.ellipse((x + 3, y + 2, x + 15, y + 16), fill=c, outline=c, width=1)
    if half:
        d.ellipse((x + 6, y + 1, x + 18, y + 13), fill=WHITE, outline=WHITE, width=1)


def draw_comma(d, x, y, color, scale=1.0):
    """英文/中文逗号共用的水滴形，scale 控制大小。"""
    if scale > .9:
        d.ellipse((x + 1, y, x + 5, y + 4), fill=color, outline=color, width=1)
        d.polygon([(x + 3, y + 3), (x, y + 9), (x + 5, y + 7)], fill=color)
    else:
        d.ellipse((x + 1, y, x + 4, y + 3), fill=color, outline=color, width=1)
        d.polygon([(x + 2, y + 2), (x, y + 6), (x + 4, y + 5)], fill=color)


def draw_punct(d, x, y, zh, c):
    if zh:
        # 中文句号（空心圆圈）+ 中文逗号（水滴），主题色
        d.ellipse((x + 2, y + 8, x + 8, y + 14), fill=WHITE, outline=c, width=2)
        draw_comma(d, x + 10, y + 2, c)
    else:
        # 英文逗号 + 英文句号（实心小点），灰
        draw_comma(d, x + 2, y + 2, IDLE, .8)
        d.ellipse((x + 10, y + 10, x + 14, y + 14), fill=IDLE)


_GLYPH_CACHE = {}


def glyph_bitmap(kind, quick):
    """2026-12-06: photocraft 文字工具重生成的 18x18 位图（16x16 墨迹）。"""
    key = (kind, quick)
    if key not in _GLYPH_CACHE:
        state = "quick" if quick else "full"
        path = os.path.join(ROOT, kind, f"toolbar-glyph-{state}.png")
        _GLYPH_CACHE[key] = Image.open(path).convert("RGBA")
    return _GLYPH_CACHE[key]


def draw_glyph(d, x, y, quick, c, kind=None):
    # 快 / 全：photocraft 文字工具预栅格化，主题色，16x16 墨迹居中。
    # 仅靠 d（ImageDraw）无法合成位图；调用方 icon_image 直接走 alpha_composite。
    del c
    if kind:
        img = Image.new("RGBA", (18, 18), WHITE + (255,))
        img.alpha_composite(glyph_bitmap(kind, quick), (x, y))
        return img
    centered_text(d, x, y, "快" if quick else "全", 16, INK, True)


def draw_sentence(d, x, y, on, c):
    # 横线略缩短；第三条线两态等长，只靠颜色区分开关
    pen = c if on else IDLE
    d.line((x + 4, y + 4, x + 14, y + 4), fill=pen, width=1)
    d.line((x + 4, y + 8, x + 14, y + 8), fill=pen, width=1)
    d.line((x + 4, y + 12, x + 10, y + 12), fill=pen, width=1)


_GEAR_CACHE = {}


def render_gear_bitmap(c):
    """设计期用字体栅格化 ⚙ 为 18×18 位图；运行时不再依赖字体。"""
    img = Image.new("RGBA", (18, 18), WHITE + (255,))
    d = ImageDraw.Draw(img)
    centered_text(d, 0, 0, "⚙", 17, c, False, FONT_GEAR)
    return img


def export_gear_bitmaps():
    os.makedirs(GEAR_DIR, exist_ok=True)
    for kind, p in PRODUCTS.items():
        render_gear_bitmap(p["color"]).save(
            os.path.join(GEAR_DIR, f"{kind}.png"))
    _GEAR_CACHE.clear()


def gear_bitmap(kind):
    if kind not in _GEAR_CACHE:
        path = os.path.join(GEAR_DIR, f"{kind}.png")
        if not os.path.exists(path):
            export_gear_bitmaps()
        _GEAR_CACHE[kind] = Image.open(path).convert("RGBA")
    return _GEAR_CACHE[kind]


_KEYBOARD_CACHE = {}


def render_keyboard_bitmap(state, c):
    """设计期用字体栅格化 ⌨ 为 18×18 位图；运行时不再依赖字体。"""
    img = Image.new("RGBA", (18, 18), WHITE + (255,))
    d = ImageDraw.Draw(img)
    if state == "on":
        d.rectangle((0, 0, 17, 17), fill=c)
        ink = WHITE
    else:
        ink = c
    centered_text(d, 0, 0, "⌨", 17, ink, False, FONT_KEYBOARD)
    return img


def export_keyboard_bitmaps():
    os.makedirs(KBD_DIR, exist_ok=True)
    for kind, p in PRODUCTS.items():
        for state in ("on", "off"):
            render_keyboard_bitmap(state, p["color"]).save(
                os.path.join(KBD_DIR, f"{kind}-{state}.png"))
    _KEYBOARD_CACHE.clear()


def keyboard_bitmap(kind, state):
    key = (kind, state)
    if key not in _KEYBOARD_CACHE:
        path = os.path.join(KBD_DIR, f"{kind}-{state}.png")
        if not os.path.exists(path):
            export_keyboard_bitmaps()
        _KEYBOARD_CACHE[key] = Image.open(path).convert("RGBA")
    return _KEYBOARD_CACHE[key]


DRAWERS = {
    "punctuation": draw_punct, "glyph": draw_glyph,
    "sentence": draw_sentence,
}


# ---------------------------------------------------------------- 标题栏
def draw_title_keyboard(d, x, y, on, c):
    pen = c if on else CLOSE_INK
    d.rectangle((x + 1, y + 4, x + 19, y + 15), fill=WHITE, outline=pen, width=1)
    for row in range(2):
        for col in range(4):
            kx, ky = x + 4 + col * 3, y + 7 + row * 3
            d.ellipse((kx - 1, ky - 1, kx + 1, ky + 1), fill=pen)


def draw_title_close(d, x, y, on, c):
    pen = c if on else CLOSE_INK
    d.line((x + 3, y + 3, x + 13, y + 15), fill=pen, width=1)
    d.line((x + 13, y + 3, x + 3, y + 15), fill=pen, width=1)


# ---------------------------------------------------------------- 单枚导出
def icon_image(kind, key, state, c):
    img = Image.new("RGBA", (18, 18), WHITE + (255,))
    d = ImageDraw.Draw(img)
    if key == "open":
        if state == "on":
            img.alpha_composite(badge_image(kind, c), (0, 0))
        else:
            draw_open_off(d, 0, 0, c)
    elif key == "width":
        draw_width(d, 0, 0, state == "half", c)
    elif key == "settings":
        img.alpha_composite(gear_bitmap(kind), (0, 0))
    elif key == "keyboard":
        img.alpha_composite(keyboard_bitmap(kind, state), (0, 0))
    elif key == "glyph":
        img.alpha_composite(glyph_bitmap(kind, state == "quick"), (0, 0))
    else:
        DRAWERS[key](d, 0, 0, state in ("on", "zh", "quick"), c)
    return img


def export_icons():
    for kind, p in PRODUCTS.items():
        folder = os.path.join(ROOT, kind)
        os.makedirs(folder, exist_ok=True)
        for key, _, s1, s2 in STATES:
            for state in (s1, s2):
                icon_image(kind, key.lower(), state, p["color"]).save(
                    os.path.join(folder, f"toolbar-{key.lower()}-{state}.png"))
        for name, size, painter in (
            ("softkey-menu-on", (20, 18), draw_title_keyboard),
            ("softkey-menu-off", (20, 18), draw_title_keyboard),
            ("softkey-close", (16, 18), draw_title_close),
        ):
            img = Image.new("RGBA", size, WHITE + (255,))
            painter(ImageDraw.Draw(img), 0, 0, name.endswith("-on"), p["color"])
            img.save(os.path.join(folder, name + ".png"))


# ---------------------------------------------------------------- 组合图
def paste_scaled(sheet, img, xy, scale):
    if scale != 1:
        img = img.resize((img.width * scale, img.height * scale),
                         Image.Resampling.NEAREST)
    sheet.paste(img.convert("RGB"), (int(xy[0]), int(xy[1])))


def toolbar_strip(kind, c):
    img = Image.new("RGBA", (STRIP_WIDTH, 26), LTGRAY + (255,))
    d = ImageDraw.Draw(img)
    states = {"open": "on", "width": "half", "punctuation": "zh",
              "glyph": "quick", "sentence": "on", "keyboard": "off"}
    for i, key in enumerate(KEYS):
        x, y = 4 + i * 20 + 1, 2
        d.rectangle((x, y, x + 17, y + 17), fill=WHITE)
        state = states.get(key, "single")
        if key == "open" and state == "on":
            img.alpha_composite(badge_image(kind, c), (x, y))
        elif key == "width":
            draw_width(d, x, y, True, c)
        elif key == "settings":
            img.alpha_composite(gear_bitmap(kind), (x, y))
        elif key == "keyboard":
            img.alpha_composite(keyboard_bitmap(kind, state), (x, y))
        elif key == "glyph":
            img.alpha_composite(glyph_bitmap(kind, state == "quick"), (x, y))
        else:
            DRAWERS[key](d, x, y, state in ("on", "zh", "quick"), c)
    return img


def softkey_title(c):
    img = Image.new("RGBA", (342, 26), TITLE_BG + (255,))
    d = ImageDraw.Draw(img)
    d.rectangle((6, 5, 21, 20), fill=c)
    label(d, (10, 6), "R", 13, WHITE, True)
    label(d, (28, 4), "Rose 软键盘", 14, (0, 0, 0), True)
    label(d, (112, 6), "标点符号", 12, (100, 100, 100))
    draw_title_keyboard(d, 294, 4, True, c)
    draw_title_close(d, 320, 4, False, c)
    return img


def icon_row(sheet, kind, c, y, states):
    xs = [70 + i * 230 for i in range(len(KEYS))]
    for x, key, state in zip(xs, KEYS, states):
        cell = icon_image(kind, key, state, c)
        d = ImageDraw.Draw(cell)
        d.rectangle((0, 0, 17, 17), outline=LINE, width=1)
        paste_scaled(sheet, cell, (x, y), 5)
    return xs


def make_sheet():
    W, H = 1800, 1600
    sh = Image.new("RGB", (W, H), WHITE)
    d = ImageDraw.Draw(sh)
    label(d, (72, 40), "rose-im · 双输入法 UI 图标规格（调整版）", 38, TEXT, True)
    label(d, (74, 96), "开＝512 反色 SVG 重绘主图标 / 关＝A ｜ 满月·新月 ｜ 中英标点 ｜ 全·快均主题色 ｜ ⚙ 位图 ｜ ⌨ 位图",
          19, MUTED)
    d.line((72, 140, W - 72, 140), fill=LINE, width=2)

    legend = [(MAGENTA, "RosePinyin #B80259"), (VIOLET, "RoseXingma #7C17DF"),
              (IDLE, "空闲/英文态 #989898"), (INK, "墨色 #383838"),
              (LTGRAY, "条底 LTGRAY")]
    for i, (color, text) in enumerate(legend):
        x = 72 + i * 300
        d.rounded_rectangle((x, 164, x + 36, 200), radius=8, fill=color)
        label(d, (x + 48, 170), text, 18, TEXT)
    d.line((72, 226, W - 72, 226), fill=LINE, width=2)

    for section, kind, p, y0 in (
        ("A", "pinyin", PRODUCTS["pinyin"], 258),
        ("B", "xingma", PRODUCTS["xingma"], 620),
    ):
        label(d, (72, y0), f"{section}  工具条 · {p['name']}  激活色 {p['hex']}",
              24, p["color"], True)
        xs1 = icon_row(sh, kind, p["color"], y0 + 54,
                       ["on", "half", "zh", "quick", "on", "single", "on"])
        xs2 = icon_row(sh, kind, p["color"], y0 + 194,
                       ["off", "full", "en", "full", "off", "single", "off"])
        for i, (key, cn, _, _) in enumerate(STATES):
            label(d, (xs1[i], y0 + 158), f"{key} · {cn}", 15, TEXT, True)
            label(d, (xs2[i], y0 + 298), "另态", 14, MUTED)
        label(d, (1630, y0 + 74), "上排＝默认/中文态", 17, TEXT, True)
        label(d, (1630, y0 + 108), "下排＝关闭/英文态", 17, MUTED)
        label(d, (1630, y0 + 142), "主图标由 SVG 重绘", 15, MUTED)
        d.line((72, y0 + 336, W - 72, y0 + 336), fill=LINE, width=2)

    label(d, (72, 990), "C  软键盘标题栏两图标", 24, TEXT, True)
    label(d, (1420, 1014), "标题栏示意（1:1）", 16, MUTED)
    for row, (kind, p, y) in enumerate((
        ("pinyin", PRODUCTS["pinyin"], 1040),
        ("xingma", PRODUCTS["xingma"], 1170),
    )):
        label(d, (72, y + 2), p["name"], 18, p["color"], True)
        for i, (name, size, painter, active) in enumerate((
            ("页菜单 · 激活", (20, 18), draw_title_keyboard, True),
            ("页菜单 · 常态", (20, 18), draw_title_keyboard, False),
            ("关闭 · 常态", (16, 18), draw_title_close, False),
        )):
            img = Image.new("RGBA", size, WHITE + (255,))
            painter(ImageDraw.Draw(img), 0, 0, active, p["color"])
            paste_scaled(sh, img, (230 + i * 220, y), 4)
            label(d, (230 + i * 220, y + 80), name, 15, MUTED)
        paste_scaled(sh, softkey_title(p["color"]), (1420, y + 2), 1)
    d.line((72, 1290, W - 72, 1290), fill=LINE, width=2)

    label(d, (72, 1312), "D  工具条落位（1:1 放大 3 倍对照）", 24, TEXT, True)
    for i, (kind, p) in enumerate(PRODUCTS.items()):
        y = 1358 + i * 82
        paste_scaled(sh, toolbar_strip(kind, p["color"]), (80, y), 3)
        label(d, (600, y + 18),
              f"{p['name']}  {STRIP_WIDTH}×26 px（7 按钮，图标盒 18×18，步距 20）",
              18, TEXT)
    d.line((72, 1510, W - 72, 1510), fill=LINE, width=2)
    label(d, (72, 1526), "需求 §1.1「无位图/无文字」基线已被 owner 明确例外：反色 SVG 主图标、全/快文字、⚙ 与 ⌨ 预栅格位图。",
          15, MUTED)
    sh.save(os.path.join(ROOT, "ui-icon-sheet.png"))


if __name__ == "__main__":
    export_inverted_svgs()
    export_inverted_bitmaps()
    export_gear_bitmaps()
    export_keyboard_bitmaps()
    export_icons()
    make_sheet()
    print("exported adjusted UI icons to", ROOT)
