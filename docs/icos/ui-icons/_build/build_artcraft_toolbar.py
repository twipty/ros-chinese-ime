#!/usr/bin/env python3
# RosPinyin - Simplified Chinese pinyin IME for ReactOS
# SPDX-License-Identifier: MIT
# See LICENSE and NOTICE.txt at the repository root.
"""用 ArtCraft VectorCraft 重新绘制工具栏图标（矢量母版 → 多分辨率位图）。

流程（2026-12-15）：
  1. 每个产品（RosePinyin / RoseXingma）建一份原生 `.vectorcraft` 文档：
     13 个 18×18 画板（arena），每个画板放一枚状态图标，图标对象按
     `toolbar-<icon>-<state>` 命名并分组；
  2. 用 VectorCraft 无头 CLI（stdin 下发命令、stdout 收 JSON/base64）完成
     全部矢量绘制、布尔运算（齿轮/键盘外框/中心孔）、保存原生文档；
  3. 直接从矢量文档按画板导出 SVG 以及 18/36/54/72/144/288 px 六档透明
     PNG —— 任何档位都是矢量直出，没有任何低清位图放大；
  4. 18 px（运行时图标盒尺寸）同时复制回 `pinyin/`、`xingma/`，供
     `tools/mk_ui_icon_raster.py` 编进 `ui_icon_raster.hpp`；
  5. 用各档位原尺寸 PNG 拼出 `ui-icon-sheet.png` 总览图（不做缩放）。

几何要点（18×18 图标盒，y 向下）：
  - Open 开态：从 `ico/*-512.png` 掩膜 4× 超采样 + potrace 追踪的白色负形
    矢量路径（不再是 16 px 栅格）；
  - Open 关态：Noto Sans Bold 「A」轮廓路径（墨色 #383838）；
  - Width：满月/新月同一圆（圆心 9,9，r=6.75），新月=满月减去右上切圆；
  - Punctuation：中文为空心圆环 + 弯尾逗号（主题色），英文为小逗号 + 圆点
    （#989898）；
  - Glyph：Noto Sans CJK SC Medium「快/全」字形轮廓（15.7 盒，主题色）；
  - Sentence：三条圆头横线（第三条较短，两态同长，仅颜色区分）；
  - Settings：8 齿圆角齿轮 + 中心圆孔（VectorCraft 图元 + pathfinder）；
  - Keyboard：三列键位 + 空格键；常态=主题色镂空外框+按键，按下=主题色
    圆角底 + 白底板 + 主题色按键。

依赖（构建机，不入运行时）：
  - flatpak 应用 `ai.storyteller.vectorcraft`（VectorCraft 0.25.3，带
    `vectorcraft-cli`）；命令经 stdin/stdout 传递，不需要放宽沙箱目录权限；
  - 宿主机字体 `/usr/share/fonts/noto-cjk/NotoSansCJK-{Bold,Medium}.ttc`
    （index 2 = SC）、`/usr/share/fonts/noto/NotoSans-Bold.ttf`；
  - `potrace` 命令行；Python 包 Pillow、numpy、fonttools。

用法（本机隔离 venv 已带 Pillow/numpy/fonttools）：
  /home/twipty/.workbuddy/binaries/python/envs/default/bin/python \
      docs/icos/ui-icons/_build/build_artcraft_toolbar.py
"""
from __future__ import annotations

import base64
import json
import math
import os
import re
import subprocess
import tempfile
import time
from pathlib import Path

import numpy as np
from PIL import Image, ImageFilter
from fontTools.pens.basePen import BasePen
from fontTools.ttLib import TTFont

# ------------------------------------------------------------------ 路径与常量

HERE = Path(__file__).resolve().parent            # docs/icos/ui-icons/_build
BRAND = HERE.parent                               # docs/icos/ui-icons
REPO = BRAND.parents[2]                           # ros-pinyin
ART = BRAND / "artcraft"
SVG_DIR = ART / "svg"
PNG_DIR = ART / "png"

PRODUCTS = {
    "pinyin": dict(accent="#B80259", cn="RosePinyin", vectorcraft="rosepinyin-toolbar"),
    "xingma": dict(accent="#7C17DF", cn="RoseXingma", vectorcraft="rosexingma-toolbar"),
}
STATES = [
    ("open", "on"), ("open", "off"),
    ("width", "half"), ("width", "full"),
    ("punctuation", "zh"), ("punctuation", "en"),
    ("glyph", "quick"), ("glyph", "full"),
    ("sentence", "on"), ("sentence", "off"),
    ("settings", "single"),
    ("keyboard", "on"), ("keyboard", "off"),
]
SIZES = [18, 36, 54, 72, 144, 288]                # px；18 = 运行时图标盒
ART_PITCH = 28.0                                  # 画板水平间距（pt）
CONTENT = 15.3                                    # 主徽标负形的内容盒（pt）

IDLE = "#989898"
INK = "#383838"
WHITE = "#FFFFFF"

CJK_BOLD = "/usr/share/fonts/noto-cjk/NotoSansCJK-Bold.ttc"
CJK_MEDIUM = "/usr/share/fonts/noto-cjk/NotoSansCJK-Medium.ttc"
SANS_BOLD = "/usr/share/fonts/noto/NotoSans-Bold.ttf"
TTC_SC = 2                                        # NotoSansCJK-*.ttc 的 SC 索引

VECTORCRAFT_CMD = ["flatpak", "run", "--command=vectorcraft-cli",
                   "ai.storyteller.vectorcraft", "run", "--commands", "-"]


# ------------------------------------------------------------------ 几何工具

def f(v: float) -> str:
    s = f"{v:.3f}".rstrip("0").rstrip(".")
    return "0" if s in ("-0", "") else s


def pt(x: float, y: float) -> str:
    return f"{f(x)} {f(y)}"


def circle_path(cx, cy, r, ccw=False):
    """完整圆（两段半圆弧）；ccw=True 反向绕行，用于挖孔。"""
    if not ccw:
        return (f"M {pt(cx - r, cy)} A {f(r)} {f(r)} 0 1 0 {pt(cx + r, cy)} "
                f"A {f(r)} {f(r)} 0 1 0 {pt(cx - r, cy)} Z")
    return (f"M {pt(cx - r, cy)} A {f(r)} {f(r)} 0 1 1 {pt(cx + r, cy)} "
            f"A {f(r)} {f(r)} 0 1 1 {pt(cx - r, cy)} Z")


def donut_path(cx, cy, r_out, r_in):
    """圆环（外圈顺时针 + 内圈逆时针）。"""
    return circle_path(cx, cy, r_out, False) + " " + circle_path(cx, cy, r_in, True)


def rrect_path(x, y, w, h, r, ccw=False):
    r = min(r, w / 2, h / 2)
    if not ccw:
        return (
            f"M {pt(x + r, y)} L {pt(x + w - r, y)} "
            f"A {f(r)} {f(r)} 0 0 1 {pt(x + w, y + r)} L {pt(x + w, y + h - r)} "
            f"A {f(r)} {f(r)} 0 0 1 {pt(x + w - r, y + h)} L {pt(x + r, y + h)} "
            f"A {f(r)} {f(r)} 0 0 1 {pt(x, y + h - r)} L {pt(x, y + r)} "
            f"A {f(r)} {f(r)} 0 0 1 {pt(x + r, y)} Z"
        )
    return (
        f"M {pt(x + r, y)} L {pt(x, y + r)} "
        f"A {f(r)} {f(r)} 0 0 0 {pt(x + r, y + h)} L {pt(x + w - r, y + h)} "
        f"A {f(r)} {f(r)} 0 0 0 {pt(x + w, y + h - r)} L {pt(x + w, y + r)} "
        f"A {f(r)} {f(r)} 0 0 0 {pt(x + w - r, y)} Z"
    )


def capsule_path(x0, x1, yc, h):
    """圆头横线（胶囊形）。"""
    r = h / 2.0
    return (
        f"M {pt(x0, yc - r)} L {pt(x1, yc - r)} "
        f"A {f(r)} {f(r)} 0 0 1 {pt(x1, yc + r)} L {pt(x0, yc + r)} "
        f"A {f(r)} {f(r)} 0 0 1 {pt(x0, yc - r)} Z"
    )


def comma_path(cx, cy, r):
    """弯尾逗号（圆头 + 左下尖尾），按头部半径 r 缩放。"""
    a1, a2 = math.radians(35), math.radians(160)
    pr = (cx + r * math.cos(a1), cy + r * math.sin(a1))
    pl = (cx + r * math.cos(a2), cy + r * math.sin(a2))
    tip = (cx - 0.941 * r, cy + 2.98 * r)
    c1 = (cx + 0.941 * r, cy + 1.49 * r)
    c2 = (cx + 0.078 * r, cy + 2.51 * r)
    c3 = (cx - 1.098 * r, cy + 2.43 * r)
    c4 = (cx - 1.216 * r, cy + 1.255 * r)
    return (f"M {pt(*pr)} C {pt(*c1)} {pt(*c2)} {pt(*tip)} "
            f"C {pt(*c3)} {pt(*c4)} {pt(*pl)} "
            f"A {f(r)} {f(r)} 0 1 1 {pt(*pr)} Z")


def crescent_path(c1, r1, c2, r2):
    """圆 1 内、圆 2 外（新月）：外弧走远侧长弧，内弧走圆 2 在圆 1 内的一侧。"""
    x1, y1 = c1
    x2, y2 = c2
    dx, dy = x2 - x1, y2 - y1
    d = math.hypot(dx, dy)
    a = (r1 * r1 - r2 * r2 + d * d) / (2 * d)
    h = math.sqrt(max(0.0, r1 * r1 - a * a))
    px, py = x1 + a * dx / d, y1 + a * dy / d
    ix1, iy1 = px + h * (-dy / d), py + h * (dx / d)
    ix2, iy2 = px - h * (-dy / d), py - h * (dx / d)

    def arc(ccx, ccy, r, sx, sy, ex, ey, prefer):
        a_s = math.atan2(sy - ccy, sx - ccx)
        a_e = math.atan2(ey - ccy, ex - ccx)
        best = None
        for direction in (1, -1):
            delta = a_e - a_s
            if direction > 0:
                while delta <= 0:
                    delta += 2 * math.pi
            else:
                while delta >= 0:
                    delta -= 2 * math.pi
            mid = a_s + delta / 2.0
            mx, my = ccx + r * math.cos(mid), ccy + r * math.sin(mid)
            score = prefer(mx, my)
            if best is None or score > best[0]:
                best = (score, abs(delta) > math.pi, 1 if direction > 0 else 0)
        _, large, sweep = best
        return f"A {f(r)} {f(r)} 0 {1 if large else 0} {sweep} {pt(ex, ey)}"

    outer = arc(x1, y1, r1, ix1, iy1, ix2, iy2,
                lambda mx, my: math.hypot(mx - x2, my - y2))
    inner = arc(x2, y2, r2, ix2, iy2, ix1, iy1,
                lambda mx, my: -math.hypot(mx - x1, my - y1))
    return f"M {pt(ix1, iy1)} {outer} {inner} Z"


# ------------------------------------------------------------------ 路径解析与溯源

_TOKENS = re.compile(r"[MmLlHhVvCcAaZz]|-?\d*\.?\d+(?:[eE][-+]?\d+)?")


def parse_simple_path(d: str):
    """解析 M/L/H/V/C/A/Z（含相对命令）为绝对坐标子路径。"""
    tokens = _TOKENS.findall(d)
    i = 0
    subs, cur, cmd = [], None, None
    cx = cy = sx = sy = 0.0

    def num():
        nonlocal i
        v = float(tokens[i]); i += 1
        return v

    while i < len(tokens):
        t = tokens[i]
        if t.isalpha():
            cmd = t; i += 1
            if cmd in "Zz":
                if cur is not None:
                    cur.append(("Z",)); cx, cy = sx, sy
                continue
        if cmd in "Mm":
            x, y = num(), num()
            if cmd == "m":
                x += cx; y += cy
            cx, cy = x, y; sx, sy = x, y
            cur = [("M", x, y)]
            subs.append(cur)
            cmd = "l" if cmd == "m" else "L"
        elif cmd in "Ll":
            x, y = num(), num()
            if cmd == "l":
                x += cx; y += cy
            cur.append(("L", x, y)); cx, cy = x, y
        elif cmd in "Hh":
            x = num() + (cx if cmd == "h" else 0.0)
            cur.append(("L", x, cy)); cx = x
        elif cmd in "Vv":
            y = num() + (cy if cmd == "v" else 0.0)
            cur.append(("L", cx, y)); cy = y
        elif cmd in "Cc":
            v = [num() for _ in range(6)]
            if cmd == "c":
                v = [v[0] + cx, v[1] + cy, v[2] + cx, v[3] + cy, v[4] + cx, v[5] + cy]
            cur.append(("C", *v)); cx, cy = v[4], v[5]
        elif cmd in "Aa":
            rx, ry, rot, large, sweep, x, y = [num() for _ in range(7)]
            if cmd == "a":
                x += cx; y += cy
            cur.append(("A", rx, ry, rot, large, sweep, x, y)); cx, cy = x, y
        else:
            raise ValueError("unsupported path command: %r" % (cmd,))
    return subs


def subpaths_bbox(subs):
    xs, ys = [], []
    for sp in subs:
        for seg in sp:
            k = seg[0]
            if k == "Z":
                continue
            if k == "A":
                xs.append(seg[6]); ys.append(seg[7])
            else:
                vals = seg[1:]
                xs += list(vals[0::2]); ys += list(vals[1::2])
    return min(xs), min(ys), max(xs), max(ys)


def emit_subpaths(subs, mapper):
    """按 mapper(x, y) 变换坐标后重写为绝对 SVG 路径串。"""
    out = []
    for sp in subs:
        parts = []
        for seg in sp:
            k = seg[0]
            if k == "Z":
                parts.append("Z")
            elif k == "A":
                x, y = mapper(seg[6], seg[7])
                parts.append(f"A {f(seg[1])} {f(seg[2])} {f(seg[3])} "
                             f"{int(seg[4])} {int(seg[5])} {f(x)} {f(y)}")
            else:
                vals = seg[1:]
                mapped = [mapper(vals[j], vals[j + 1]) for j in range(0, len(vals), 2)]
                parts.append(k + " " + " ".join(f"{f(x)} {f(y)}" for x, y in mapped))
        out.append(" ".join(parts))
    return " ".join(out)


def translate_path(d: str, dx: float) -> str:
    return emit_subpaths(parse_simple_path(d), lambda x, y: (x + dx, y))


def badge_in_box(kind: str, box=18.0, content=CONTENT):
    """512 徽标白色负形 → 4× 超采样掩膜 → potrace 平滑矢量 → 收入 18 盒。"""
    src = REPO / "ico" / f"{kind}-512.png"
    im = Image.open(src).convert("RGBA")
    a = np.asarray(im).astype(float)
    white = (a[..., :3].min(axis=2) * (a[..., 3] / 255.0)).astype("uint8")
    big = (Image.fromarray(white, mode="L")
           .resize((2048, 2048), Image.Resampling.BICUBIC)
           .filter(ImageFilter.GaussianBlur(1.1)))
    mask = (np.asarray(big) < 128).astype("uint8") * 255
    with tempfile.TemporaryDirectory() as td:
        pgm = os.path.join(td, kind + ".pgm")
        with open(pgm, "wb") as fh:
            fh.write(b"P5\n2048 2048\n255\n")
            fh.write(mask.tobytes())
        svg = os.path.join(td, kind + ".svg")
        subprocess.run(["potrace", "-s", "-a", "1.0", "-O", "1.2", "-t", "10",
                        "-o", svg, pgm], check=True)
        txt = open(svg, encoding="utf-8").read()
    all_subs = []
    for d in re.findall(r'<path d="([^"]+)"', txt, re.S):
        all_subs += parse_simple_path(d)

    # potrace: scale(0.1) 且 y 翻转（2048 空间），再 /4 回到 512 坐标
    def to512(x, y):
        return (0.1 * x / 4.0, (2048.0 - 0.1 * y) / 4.0)

    def xf(seg):
        if seg[0] == "Z":
            return seg
        vals = seg[1:]
        return (seg[0],) + tuple(v for k in range(0, len(vals), 2)
                                 for v in to512(vals[k], vals[k + 1]))

    subs512 = [[xf(seg) for seg in sp] for sp in all_subs]
    x0, y0, x1, y1 = subpaths_bbox(subs512)
    w, h = x1 - x0, y1 - y0
    s = min(content / w, content / h)
    tx = (box - w * s) / 2.0 - x0 * s
    ty = (box - h * s) / 2.0 - y0 * s
    return emit_subpaths(subs512, lambda x, y: (x * s + tx, y * s + ty))


class CubicPen(BasePen):
    """把字形轮廓（含 TrueType 二次曲线）统一记录为三次贝塞尔子路径。"""

    def __init__(self, glyph_set):
        super().__init__(glyph_set)
        self.subs, self.cur = [], None

    def _moveTo(self, p):
        self.cur = [("M", p[0], p[1])]
        self.subs.append(self.cur)

    def _lineTo(self, p):
        self.cur.append(("L", p[0], p[1]))

    def _curveToOne(self, p1, p2, p3):
        self.cur.append(("C", p1[0], p1[1], p2[0], p2[1], p3[0], p3[1]))

    def _qCurveToOne(self, p1, p2):
        p0 = self._getCurrentPoint()
        c1 = (p0[0] + 2.0 / 3.0 * (p1[0] - p0[0]), p0[1] + 2.0 / 3.0 * (p1[1] - p0[1]))
        c2 = (p2[0] + 2.0 / 3.0 * (p1[0] - p2[0]), p2[1] + 2.0 / 3.0 * (p1[1] - p2[1]))
        self.cur.append(("C", c1[0], c1[1], c2[0], c2[1], p2[0], p2[1]))

    def _closePath(self):
        self.cur.append(("Z",))

    def _endPath(self):
        self.cur.append(("Z",))


def glyph_in_box(char: str, font_path: str, content: float, box=18.0,
                 ttc_index=None) -> str:
    """字形轮廓 → 等比缩放居中到 18 盒（墨迹盒边长为 content）。"""
    font = TTFont(font_path, fontNumber=ttc_index) if ttc_index is not None else TTFont(font_path)
    gs = font.getGlyphSet()
    pen = CubicPen(gs)
    gs[font.getBestCmap()[ord(char)]].draw(pen)
    # 字体坐标 y 向上 → 图标坐标 y 向下
    def flip(seg):
        if seg[0] == "Z":
            return seg
        vals = seg[1:]
        return (seg[0],) + tuple(v for k in range(0, len(vals), 2)
                                 for v in (vals[k], -vals[k + 1]))

    subs = [[flip(seg) for seg in sp] for sp in pen.subs]
    x0, y0, x1, y1 = subpaths_bbox(subs)
    w, h = x1 - x0, y1 - y0
    s = min(content / w, content / h)
    tx = (box - w * s) / 2.0 - x0 * s
    ty = (box - h * s) / 2.0 - y0 * s
    return emit_subpaths(subs, lambda x, y: (x * s + tx, y * s + ty))


# ------------------------------------------------------------------ VectorCraft 文档构建

class Doc:
    """命令流 + 对象 ID 预测校验（VectorCraft 的对象 id 从 2 起按序分配）。"""

    def __init__(self, name: str):
        self.cmds = []
        self.expected = []          # (cmd index, expected id, command)
        self.next_id = 2
        self.cmds.append({"command": "file.new", "params": {
            "width": 18, "height": 18, "units": "Pixels", "name": name}})

    def raw(self, cmd, params):
        self.cmds.append({"command": cmd, "params": params})

    def _alloc(self, cmd, params):
        oid = self.next_id
        self.next_id += 1
        self.cmds.append({"command": cmd, "params": params})
        self.expected.append((len(self.cmds) - 1, oid, cmd))
        return oid

    def create(self, cmd, params):
        return self._alloc(cmd, params)

    def boolean(self, cmd, params):
        oid = self._alloc(cmd, params)
        if cmd == "object.pathfinder.minusFront":
            self.next_id += 2   # 实测：Minus Front 在结果 id 之后还占用 2 个内部 id
        return oid

    def style(self, oid, fill, stroke_none=True):
        self.raw("paint.setFill", {"id": oid, "color": fill})
        if stroke_none:
            self.raw("paint.setStroke", {"id": oid, "none": True})

    def group(self, ids, name):
        self.raw("select.set", {"ids": ids})
        gid = self.create("object.newGroup", {})
        self.raw("object.setProps", {"id": gid, "name": name})
        return gid


def build_icon(doc: Doc, product: str, key: str, state: str, ox: float):
    accent = PRODUCTS[product]["accent"]
    cx = lambda x: x + ox
    dx = lambda d: translate_path(d, ox)

    if key == "open":
        if state == "on":
            oid = doc.create("path.create", {"d": dx(badge_in_box(product)), "closed": True})
            doc.style(oid, accent)
        else:
            oid = doc.create("path.create", {
                "d": dx(glyph_in_box("A", SANS_BOLD, 11.4)), "closed": True})
            doc.style(oid, INK)
        return [oid]

    if key == "width":
        if state == "full":
            d = circle_path(9, 9, 6.75)
        else:
            # 与满月同一圆（9,9,r6.75）；减去圆心 (11.97,6.03) r=6.36 的切圆
            d = crescent_path((9, 9), 6.75, (11.97, 6.03), 6.36)
        oid = doc.create("path.create", {"d": dx(d), "closed": True})
        doc.style(oid, accent)
        return [oid]

    if key == "punctuation":
        if state == "zh":
            ring = doc.create("path.create", {
                "d": dx(donut_path(6.0, 11.9, 3.45, 1.5)), "closed": True})
            doc.style(ring, accent)
            comma = doc.create("path.create", {
                "d": dx(comma_path(13.0, 5.0, 2.55)), "closed": True})
            doc.style(comma, accent)
            return [ring, comma]
        comma = doc.create("path.create", {
            "d": dx(comma_path(5.55, 4.95, 2.05)), "closed": True})
        doc.style(comma, IDLE)
        dot = doc.create("path.create", {
            "d": dx(circle_path(12.15, 12.75, 2.35)), "closed": True})
        doc.style(dot, IDLE)
        return [comma, dot]

    if key == "glyph":
        ch = "快" if state == "quick" else "全"
        d = glyph_in_box(ch, CJK_MEDIUM, 15.7, ttc_index=TTC_SC)
        oid = doc.create("path.create", {"d": dx(d), "closed": True})
        doc.style(oid, accent)
        return [oid]

    if key == "sentence":
        color = accent if state == "on" else IDLE
        parts = [
            capsule_path(cx(3.5), cx(14.5), 4.5, 1.9),
            capsule_path(cx(3.5), cx(14.5), 9.0, 1.9),
            capsule_path(cx(3.5), cx(10.4), 13.5, 1.9),
        ]
        oid = doc.create("path.create", {"d": " ".join(parts), "closed": True})
        doc.style(oid, color)
        return [oid]

    if key == "settings":
        # 8 齿圆角齿轮：根盘 + 8 枚圆角齿矩形 Unite，再减去中心圆孔
        disc = doc.create("shape.ellipse", {
            "x": cx(3.6), "y": 3.6, "width": 10.8, "height": 10.8})
        doc.style(disc, accent)
        teeth = [disc]
        for k in range(8):
            th = math.radians(k * 45)
            tcx = cx(9 + 6.15 * math.sin(th)) if abs(math.sin(th)) > 1e-9 else cx(9)
            tcy = 9 - 6.15 * math.cos(th) if abs(math.cos(th)) > 1e-9 else 9.0
            tid = doc.create("shape.rectangle", {
                "x": tcx - 1.175, "y": tcy - 1.2, "width": 2.35, "height": 2.4,
                "radius": 0.55, "rotation": k * 45})
            doc.style(tid, accent)
            teeth.append(tid)
        doc.raw("select.set", {"ids": teeth})
        body = doc.boolean("object.pathfinder.unite", {})
        doc.style(body, accent)
        hole = doc.create("shape.ellipse", {
            "x": cx(6.7), "y": 6.7, "width": 4.6, "height": 4.6})
        doc.style(hole, accent)
        ring = doc.boolean("object.pathfinder.minusFront", {"ids": [body, hole]})
        doc.style(ring, accent)
        return [ring]

    if key == "keyboard":
        if state == "on":
            # 按下：主题色圆角底 + 白色键盘底板 + 主题色按键
            tile = doc.create("shape.rectangle", {
                "x": cx(1.1), "y": 1.1, "width": 15.8, "height": 15.8, "radius": 3.0})
            doc.style(tile, accent)
            plate = doc.create("shape.rectangle", {
                "x": cx(2.7), "y": 4.5, "width": 12.6, "height": 9.0, "radius": 1.8})
            doc.style(plate, WHITE)
            ids = [tile, plate]
            rows_y, cols_x = [5.3, 8.05, 10.8], [5.6, 9.0, 12.4]
            kw, kh, kr = 2.4, 1.9, 0.6
            for r, ry in enumerate(rows_y):
                if r < 2:
                    for cxx in cols_x:
                        kid = doc.create("shape.rectangle", {
                            "x": cx(cxx - kw / 2), "y": ry, "width": kw,
                            "height": kh, "radius": kr})
                        doc.style(kid, accent)
                        ids.append(kid)
                else:
                    sp = doc.create("shape.rectangle", {
                        "x": cx(9.0 - 3.4), "y": ry, "width": 6.8,
                        "height": kh, "radius": kr})
                    doc.style(sp, accent)
                    ids.append(sp)
            return ids
        # 常态：主题色外框（外圆角矩形减内圆角矩形）+ 主题色按键/空格键
        outer = doc.create("shape.rectangle", {
            "x": cx(1.5), "y": 3.4, "width": 15.0, "height": 11.2, "radius": 2.2})
        doc.style(outer, accent)
        inner = doc.create("shape.rectangle", {
            "x": cx(3.0), "y": 4.9, "width": 12.0, "height": 8.2, "radius": 0.7})
        doc.style(inner, accent)
        doc.raw("select.set", {"ids": [outer, inner]})
        frame = doc.boolean("object.pathfinder.minusFront", {})
        doc.style(frame, accent)
        ids = [frame]
        rows_y, cols_x = [5.55, 8.15, 10.75], [5.7, 9.0, 12.3]
        kw, kh, kr = 2.4, 1.7, 0.55
        for r, ry in enumerate(rows_y):
            if r < 2:
                for cxx in cols_x:
                    kid = doc.create("shape.rectangle", {
                        "x": cx(cxx - kw / 2), "y": ry, "width": kw,
                        "height": kh, "radius": kr})
                    doc.style(kid, accent)
                    ids.append(kid)
            else:
                sp = doc.create("shape.rectangle", {
                    "x": cx(9.0 - 3.4), "y": ry, "width": 6.8,
                    "height": kh, "radius": kr})
                doc.style(sp, accent)
                ids.append(sp)
        return ids

    raise ValueError((key, state))


def build_doc(product: str) -> Doc:
    doc = Doc(PRODUCTS[product]["vectorcraft"])
    for i in range(1, len(STATES)):
        doc.raw("artboard.new", {
            "x": i * ART_PITCH, "y": 0, "width": 18, "height": 18,
            "name": f"toolbar-{STATES[i][0]}-{STATES[i][1]}"})
    doc.raw("artboard.rename", {"index": 0, "name": "toolbar-open-on"})
    for i, (key, state) in enumerate(STATES):
        ids = build_icon(doc, product, key, state, i * ART_PITCH)
        doc.group(ids, f"toolbar-{key}-{state}")
        for size in SIZES:
            doc.raw("document.export", {
                "format": "png", "artboard": i, "scale": size / 18.0,
                "background": "transparent"})
        doc.raw("document.export", {"format": "svg", "artboard": i})
    doc.raw("document.save", {"format": "vectorcraft"})
    return doc


def run_doc(doc: Doc):
    t0 = time.time()
    p = subprocess.run(VECTORCRAFT_CMD, input=json.dumps(doc.cmds, ensure_ascii=False),
                       capture_output=True, text=True, timeout=600)
    results = [json.loads(line) for line in p.stdout.splitlines() if line.strip()]
    if p.returncode != 0:
        tail = json.dumps(results[-2:], ensure_ascii=False)[:600]
        raise RuntimeError(f"vectorcraft-cli failed (rc={p.returncode}): {p.stderr[:600]} {tail}")
    if len(results) != len(doc.cmds):
        raise RuntimeError(f"result lines {len(results)} != commands {len(doc.cmds)}")
    for idx, eid, cmd in doc.expected:
        r = results[idx].get("result") or {}
        got = r.get("ids", [None])[0] if cmd.startswith("object.pathfinder") else r.get("id")
        if got != eid:
            raise RuntimeError(f"id mismatch at step {idx} {cmd}: expected {eid}, got {got}")
    for r in results:
        if "error" in r:
            raise RuntimeError(f"step {r.get('step')} failed: {r['error']}")
    return results, time.time() - t0


def write_product(product: str, results) -> None:
    exports = [r["result"] for r in results if r.get("command") == "document.export"]
    saved = [r["result"] for r in results if r.get("command") == "document.save"][0]
    (ART / f"{PRODUCTS[product]['vectorcraft']}.vectorcraft").write_bytes(
        base64.b64decode(saved["dataBase64"]))
    (SVG_DIR / product).mkdir(parents=True, exist_ok=True)
    for size in SIZES:
        (PNG_DIR / str(size) / product).mkdir(parents=True, exist_ok=True)
    k = 0
    for key, state in STATES:
        name = f"toolbar-{key}-{state}"
        for size in SIZES:
            data = base64.b64decode(exports[k]["dataBase64"]); k += 1
            (PNG_DIR / str(size) / product / f"{name}.png").write_bytes(data)
        data = base64.b64decode(exports[k]["dataBase64"]); k += 1
        (SVG_DIR / product / f"{name}.svg").write_bytes(data)
    # 18 px（运行时图标盒）同步到 pinyin/、xingma/，沿用历史文件名
    for key, state in STATES:
        name = f"toolbar-{key}-{state}"
        src = PNG_DIR / "18" / product / f"{name}.png"
        (BRAND / product / f"{name}.png").write_bytes(src.read_bytes())


def render_sheet() -> None:
    """用原尺寸 PNG 拼出 ui-icon-sheet.png（不缩放任何位图）。

    状态行取 72 px 档、条带落位取 54 px 档（18×3）、分辨率阶梯取各档 1:1，
    全部是 VectorCraft 对应尺寸的直出位图。
    """
    from PIL import ImageDraw, ImageFont

    W, H = 1800, 1340
    white, card, text = (255, 255, 255), (248, 248, 248), (37, 41, 48)
    muted, rule, ltgray = (103, 109, 120), (216, 216, 216), (192, 192, 192)

    def font(size: int, bold: bool = False):
        path = CJK_BOLD if bold else "/usr/share/fonts/noto-cjk/NotoSansCJK-Regular.ttc"
        return ImageFont.truetype(path, size, index=TTC_SC)

    sh = Image.new("RGB", (W, H), white)
    d = ImageDraw.Draw(sh)

    def put(x: int, y: int, s: str, size: int, color=text, bold: bool = False) -> None:
        d.text((x, y), s, font=font(size, bold), fill=color)

    put(72, 36, "rose-im · 双输入法工具栏图标（ArtCraft 矢量重绘）", 36, text, True)
    put(74, 92,
        "矢量母版 artcraft/*.vectorcraft（13 画板 · 18×18 pt）→ 符号 SVG → "
        "透明 PNG 直出 18/36/54/72/144/288 px（无缩放放大）", 19, muted)
    d.line((72, 136, W - 72, 136), fill=rule, width=2)

    legend = [((184, 2, 89), "RosePinyin #B80259"),
              ((124, 23, 223), "RoseXingma #7C17DF"),
              ((152, 152, 152), "空闲/英文态 #989898"),
              ((56, 56, 56), "墨色 #383838"),
              (ltgray, "条底 LTGRAY")]
    for i, (color, label) in enumerate(legend):
        x = 72 + i * 320
        d.rounded_rectangle((x, 158, x + 34, 192), radius=7, fill=color)
        put(x + 46, 163, label, 17, text)
    d.line((72, 212, W - 72, 212), fill=rule, width=2)

    pitch = 126
    strip_states = ["open-on", "width-half", "punctuation-zh", "glyph-quick",
                    "sentence-on", "settings-single", "keyboard-off"]
    for product, p, y0 in (("pinyin", PRODUCTS["pinyin"], 238),
                           ("xingma", PRODUCTS["xingma"], 566)):
        put(72, y0, f"{p['cn']} · {p['accent']} · 13 个状态（72 px 档原尺寸）",
            24, text, True)
        for i, (key, state) in enumerate(STATES):
            name = f"toolbar-{key}-{state}"
            icon = Image.open(PNG_DIR / "72" / product / f"{name}.png").convert("RGBA")
            x, y = 72 + i * pitch, y0 + 40
            d.rectangle((x - 1, y - 1, x + 72, y + 72), outline=rule)
            d.rectangle((x, y, x + 71, y + 71), fill=white)
            sh.paste(icon, (x, y), icon)
            put(x + 2, y + 76, f"{key}-{state}", 13, muted)
        # 148×26 条带落位（54 px 档 = 3×）
        sy = y0 + 134
        strip = Image.new("RGBA", (148 * 3, 26 * 3), ltgray + (255,))
        sd = ImageDraw.Draw(strip)
        for i, state in enumerate(strip_states):
            cell = Image.open(PNG_DIR / "54" / product / f"toolbar-{state}.png").convert("RGBA")
            cx, cy = (4 + i * 20 + 1) * 3, 2 * 3
            sd.rectangle((cx, cy, cx + 53, cy + 53), fill=white + (255,))
            strip.alpha_composite(cell, (cx, cy))
        sh.paste(strip.convert("RGB"), (72, sy))
        d.rectangle((71, sy - 1, 72 + 444, sy + 78), outline=rule)
        put(540, sy + 24, "148×26 条带落位（54 px 档，步距 20 · 7 按钮）", 16, muted)

    # 分辨率阶梯：每档都是矢量直出、1:1 摆放
    d.line((72, 846, W - 72, 846), fill=rule, width=2)
    put(72, 864, "分辨率阶梯 · pinyin/toolbar-open-on（各档原尺寸直出，未缩放）", 22, text, True)
    x = 72
    for size in SIZES:
        icon = Image.open(PNG_DIR / str(size) / "pinyin" / "toolbar-open-on.png").convert("RGBA")
        y = 900 + (288 - size) // 2
        d.rectangle((x - 1, 899, x + size, 900 + 288), outline=(232, 232, 232))
        sh.paste(icon, (x, y), icon)
        put(x, 1194, f"{size} px", 15, muted)
        x += size + 36
    put(72, 1240, "生成：build_artcraft_toolbar.py（vectorcraft-cli 无头批处理）；"
        "运行时取 18 px 档编入 ui_icon_raster.hpp（26 枚），见 UI-ICON-SPEC.md §4",
        16, muted)
    sh.save(BRAND / "ui-icon-sheet.png")


def main() -> int:
    PNG_DIR.mkdir(parents=True, exist_ok=True)
    SVG_DIR.mkdir(parents=True, exist_ok=True)
    for product in PRODUCTS:
        doc = build_doc(product)
        results, secs = run_doc(doc)
        write_product(product, results)
        print(f"[artcraft] {PRODUCTS[product]['vectorcraft']}: "
              f"{len(doc.cmds)} commands, {len(STATES)} artboards x {len(SIZES)} sizes, {secs:.1f}s")
    render_sheet()
    print(f"[artcraft] outputs: {ART}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
