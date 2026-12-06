#!/usr/bin/env python3
# RosPinyin - Simplified Chinese pinyin IME for ReactOS
# SPDX-License-Identifier: MIT
# See LICENSE and NOTICE.txt at the repository root.
"""Icon asset consistency gate (no third-party dependencies).

The 2026-11-29 icon switch produced two silent drifts that no existing gate
caught: the CI b64 truth and the ime/ copy agreed while ico/rospinyin.ico was
still the old rose, and the shape-code .rc had no OBJECT_DEPENDS on its ico so
swapping the badge would not trigger a rebuild. Both only surface on the VM
(blank/badge mismatch) or after a full rebuild. This gate makes them fail on
the build host instead.

Checks, all off checked-in files (no compiler, no Windows toolchain):

  1. the pinyin b64 truth decodes byte-for-byte to ime/rospinyin.ico
  2. ime/rospinyin.ico == ico/rospinyin.ico (the displayed copy cannot drift)
  3. xingma/ime/rosxingma.ico == ico/rosxingma.ico (shape-code has no b64)
  4. both ICOs are single-frame 16x16 32bpp DIB/BMP frames, NOT PNG-compressed
     frames (ReactOS 0.4.16 shows a blank tray badge for PNG frames)
  5. the ten PNGs exist and their IHDR size matches the number in the name
  6. both .rc files point at the .ico beside them
  7. both .rc files list that .ico in the CMake OBJECT_DEPENDS (otherwise
     swapping it silently keeps the old badge until a full rebuild)

Run directly or in CI (`Icon assets consistency gate` in engine-smoke).
"""

from __future__ import annotations

import argparse
import base64
import hashlib
import re
import struct
import sys
from pathlib import Path

# ico/ names carry a usage prefix for the legacy slots (button/toolbar/tray);
# 512 and the newer 32 slot are bare. See docs/icos/README.md §1.
PNG_FILES = {
    512: "{prefix}-512.png",
    48: "{prefix}-button-48.png",
    32: "{prefix}-32.png",
    24: "{prefix}-toolbar-24.png",
    16: "{prefix}-tray-16.png",
}
ICO_SIZE = 1150          # 6 ICONDIR + 16 entry + 40 BITMAPINFOHEADER + 1024 XOR + 64 AND
DIB_PAYLOAD = 1128       # ICO_SIZE - 22; what windres stores as the RT_ICON payload
PNG_SIG = b"\x89PNG\r\n\x1a\n"


class Checker:
    def __init__(self) -> None:
        self.total = 0
        self.failures: list[str] = []

    def check(self, label: str, ok: bool, detail: str = "") -> None:
        self.total += 1
        if ok:
            print(f"[PASS] {label}")
        else:
            suffix = f" -- {detail}" if detail else ""
            print(f"[FAIL] {label}{suffix}")
            self.failures.append(label)

    def summary(self) -> int:
        print(f"\n{self.total - len(self.failures)}/{self.total} checks passed")
        if self.failures:
            for name in self.failures:
                print(f"  failed: {name}")
            return 1
        return 0


def read(root: Path, rel: str) -> bytes:
    return (root / rel).read_bytes()


def parse_dib(data: bytes) -> tuple[str, dict[str, int]] | tuple[None, str]:
    """Return (reason, fields) with reason None when `data` is a valid tray ICO.

    The failure reason is returned instead of raising so a bad frame is one
    red gate with a useful message, not a traceback.
    """
    if len(data) != ICO_SIZE:
        return f"expected {ICO_SIZE} bytes, got {len(data)}", {}
    reserved, itype, count = struct.unpack("<HHH", data[:6])
    if (reserved, itype, count) != (0, 1, 1):
        return f"ICONDIR must be (0,1,1), got {(reserved, itype, count)}", {}
    w, h, colors, res, planes, bpp, size, offset = struct.unpack(
        "<BBBBHHII", data[6:22])
    if (w, h, planes, bpp, size, offset) != (16, 16, 1, 32, DIB_PAYLOAD, 22):
        return (f"entry must be 16x16/1/32bpp/{DIB_PAYLOAD}@22, "
                f"got {(w, h, planes, bpp, size, offset)}"), {}
    payload = data[offset:offset + size]
    if len(payload) != DIB_PAYLOAD:
        return f"payload truncated: {len(payload)} != {DIB_PAYLOAD}", {}
    if payload[:4] == PNG_SIG:
        # Vista PNG-compressed frames are the exact regression this project
        # hit: ReactOS 0.4.16 leaves the tray badge empty.
        return "payload is a PNG-compressed frame; a DIB/BMP frame is required", {}
    bi = struct.unpack("<IiiHHIIiiII", payload[:40])
    # struct "<IiiHHIIiiII" = biSize, biWidth, biHeight, biPlanes, biBitCount,
    # biCompression(5), biSizeImage(6), xppm, yppm, clrUsed, clrImportant.
    if bi[0] != 40 or bi[1] != 16 or bi[2] != 32 or bi[3] != 1 or bi[4] != 32:
        return f"unexpected BITMAPINFOHEADER: {bi}", {}
    if bi[5] != 0 or bi[6] != 1088:
        return f"BI_RGB/1088 expected, got compression={bi[5]} sizeImage={bi[6]}", {}
    and_mask = payload[40 + 1024:]
    if len(and_mask) != 64 or set(and_mask) != {0}:
        return "AND mask must be 64 zero bytes", {}
    return None, {"size": size, "offset": offset, "bpp": bpp}


def png_dimension(data: bytes) -> tuple[int, int] | None:
    if data[:8] != PNG_SIG or len(data) < 24:
        return None
    return struct.unpack(">II", data[16:24])


def object_depends_on(root: Path, cmake_rel: str, rc_name: str,
                      ico_name: str) -> bool:
    """True when the .rc's OBJECT_DEPENDS property names ico_name."""
    text = read(root, cmake_rel).decode("utf-8")
    # Match the property assignment belonging to this .rc, not any nearby one.
    # The rc may be named bare (rospinyin_res.rc) or path-qualified
    # (ime/rosxingma_res.rc), so allow an optional directory prefix.
    pattern = (r"set_source_files_properties\(\s*(?:[\w./-]+/)?"
               + re.escape(rc_name) + r"\s+PROPERTIES(.*?)\)")
    m = re.search(pattern, text, re.S)
    return m is not None and ico_name in m.group(1)


def run(root: Path) -> int:
    c = Checker()

    pinyin_ico = read(root, "ime/rospinyin.ico")
    b64 = read(root, "ime/rospinyin.ico.b64")
    # Project format is one long line + trailing LF; CI pipes it through
    # `tr -d '\r' | base64 -d`, so strip all CR/LF before strict decoding.
    b64_clean = b"".join(b64.split())
    try:
        decoded = base64.b64decode(b64_clean, validate=True)
    except Exception as exc:                      # noqa: BLE001 - gate message
        decoded = b""
        c.check("pinyin b64 truth is valid base64", False, str(exc))
    else:
        c.check("pinyin b64 truth is valid base64", True)
    c.check("pinyin b64 decodes to ime/rospinyin.ico", decoded == pinyin_ico)

    display_pinyin = read(root, "ico/rospinyin.ico")
    c.check("ime/rospinyin.ico == ico/rospinyin.ico",
            pinyin_ico == display_pinyin)

    shape_source = read(root, "xingma/ime/rosxingma.ico")
    shape_display = read(root, "ico/rosxingma.ico")
    c.check("xingma/ime/rosxingma.ico == ico/rosxingma.ico",
            shape_source == shape_display)

    for label, data in (("rospinyin.ico", pinyin_ico),
                        ("rosxingma.ico", shape_source)):
        reason, _ = parse_dib(data)
        c.check(f"{label} is a single-frame 16x16 32bpp DIB (not PNG)",
                reason is None, reason or "")

    for prefix in ("pinyin", "xingma"):
        for size, name_tpl in PNG_FILES.items():
            rel = "ico/" + name_tpl.format(prefix=prefix)
            path = root / rel
            if not path.is_file():
                c.check(f"{rel} exists with {size}x{size} IHDR", False, "missing")
                continue
            dims = png_dimension(path.read_bytes())
            c.check(f"{rel} exists with {size}x{size} IHDR",
                    dims == (size, size), f"IHDR={dims}")

    for rel, ico_name in (("ime/rospinyin_res.rc", "rospinyin.ico"),
                          ("xingma/ime/rosxingma_res.rc", "rosxingma.ico")):
        rc = read(root, rel).decode("utf-8")
        refs = re.findall(r"\bICON\s+\"([^\"]+\.ico)\"", rc)
        c.check(f"{rel} references {ico_name}", refs == [ico_name],
                f"references={refs}")

    for cmake_rel, rc_name, ico_name in (
        ("ime/CMakeLists.txt", "rospinyin_res.rc", "rospinyin.ico"),
        ("xingma/CMakeLists.txt", "rosxingma_res.rc", "rosxingma.ico"),
    ):
        ok = object_depends_on(root, cmake_rel, rc_name, ico_name)
        c.check(f"{cmake_rel}: {rc_name} OBJECT_DEPENDS includes {ico_name}", ok,
                "swapping the ico would keep the old tray badge until a full rebuild")

    # 2026-12-01 toolbar bitmaps: ui_icon_raster.hpp is a generated snapshot
    # of rose-im-brand/ui-icons. Pin every source PNG by SHA-256 so a brand
    # sheet change cannot silently leave the compiled toolbar on old art.
    raster = root / "framework/platform/win32/ui/ui_icon_raster.hpp"
    if not raster.is_file():
        c.check("generated UI icon raster header exists", False, str(raster))
    else:
        text = raster.read_text(encoding="utf-8")
        pins = re.findall(r"// sha256\(([^)]+)\) = ([0-9a-f]{64})", text)
        c.check("UI icon raster header pins all 12 source bitmaps", len(pins) == 12,
                f"pins={len(pins)}")
        brand = root / "docs" / "icos" / "ui-icons"
        for rel, digest in pins:
            src = brand / rel
            ok = src.is_file() and hashlib.sha256(
                src.read_bytes()).hexdigest() == digest
            c.check(f"UI icon raster source {rel} matches pin", ok)

    return c.summary()


def main() -> int:
    parser = argparse.ArgumentParser(description="icon asset consistency gate")
    parser.add_argument("--root", type=Path,
                        default=Path(__file__).resolve().parent.parent,
                        help="repository root (defaults to the parent of tools/)")
    args = parser.parse_args()
    return run(args.root.resolve())


if __name__ == "__main__":
    sys.exit(main())
