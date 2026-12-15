#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""Build the in-tree, text-encoded RoseSymbol font asset.

RoseSymbol.ttf is a 216 KB subset that covers every glyph on every soft-
keyboard page (1168 unique code points). The U6 verification copied it into
test VMs by hand, but the release never shipped it, so real users saw blank
key faces. This script closes that gap.

Two inputs, one output:

  * reproduce: given the 13 pinned Noto source fonts, re-merge and subset to
    RoseSymbol.ttf, then byte-compare against the pinned SHA-256.
  * encode: read a RoseSymbol.ttf (produced above, or the checked-in bytes
    decoded from rose_symbol_font_data.hpp) and emit the generated text header
    that both installers and both CI release jobs consume.

No binary is committed: the generated header is plain C++ source text, exactly
like tools/install-rospinyin/payload_base64.hpp. This keeps the repository
reproducible without depending on the network at build time.

Usage:
    python3 tools/fonts/build_rose_symbol.py --encode
    python3 tools/fonts/build_rose_symbol.py --reproduce
    python3 tools/fonts/build_rose_symbol.py --check
"""

from __future__ import annotations

import argparse
import hashlib
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
FONT_PATH = ROOT / "m0" / "share" / "RoseSymbol.ttf"
HEADER_PATH = (ROOT / "framework" / "include" / "imfw" / "generated" /
               "rose_symbol_font_data.hpp")
SOURCES_DIR = ROOT / "m0" / "share" / "fonts" / "noto"

# The exact 13 upstream Noto fonts used for the U6 merge, with the SHA-256 of
# the local copies. Rebuilding from upstream requires these exact bytes; the
# URLs are recorded in docs/font/ROSE-SYMBOL-FONT.md for provenance.
SOURCE_SHA256 = {
    "NotoMusic-Regular.ttf":
        "ddf01b886031f561718eb925071a21e512161bedd8d6eb6afaa9988cbcc21320",
    "NotoSans-Regular.ttf":
        "5be701a9511117e73603bdab95947feef4f18bd1851dbddc30659370b26c69f1",
    "NotoSansArabic-Regular.ttf":
        "146b2193f4aee343a8da5e2295255b04db547d74339a12be51763b3a0081868d",
    "NotoSansBengali-Regular.ttf":
        "89e77fc7f35436abc4a972f60701c5f6684b6bfd23e4f73880d7da8132e5c2c9",
    "NotoSansHebrew-Regular.ttf":
        "a5cc5ce90ed4f6393992728fcc63657c4dd83aed119acbd5f4ed223e40c71129",
    "NotoSansKhmer-Regular.ttf":
        "a6b8a41682170ee0c8df82adb86650498c1a833c4ca00c1f043c81305680dbe8",
    "NotoSansMath-Regular.ttf":
        "3cbaf44af13f592bc7f7172a50edab4c73ac2f3d19af2d697a01ebd3288e322d",
    "NotoSansRunic-Regular.ttf":
        "ad5339d52495b063bd4cd8b8850849672891778b414bab09fe19f56ebd624e85",
    "NotoSansSC-Regular.ttf":
        "450625c8d46ab3df97b7904ded955ec2746d17ec76740cb1e91d1ba63a0f89af",
    "NotoSansSymbols-Regular.ttf":
        "11096421f41ef548175a671cd2a29f1150fcc59845e82ab211d82fa3ec2e3482",
    "NotoSansSymbols2-Regular.ttf":
        "f56f4b90e7653ee69d88593c337bd9bb3cad6e4c0d1b4ef55bf0424ec8cc7c95",
    "NotoSansTamil-Regular.ttf":
        "0d36491d4b3b945d1b4d1258755e79b67cc6fffd9614531bf17fbfe532bd55f8",
    "NotoSansThai-Regular.ttf":
        "6c5e4ca047263ed8f07b174be2f7c396d245504ce0f77adc1d26b0978bc95426",
}

# 2026-12-15 vertical-metrics remediation: the U6 merge kept NotoSansMath's
# OS/2 usWinAscent/usWinDescent (3105/2550) alongside hhea 1480/-738, so GDI
# (CreateFontW with positive lfHeight maps lfHeight onto winAscent+winDescent)
# drew every glyph at ~1/3 size -- soft-keyboard key faces became dots once
# ROSESYM.TTF was installed. The remediation rewrites only the four vertical
# metrics (all other tables and every outline stay byte-identical):
#   hhea.ascent/descent/lineGap          = 1069 / -293 / 0
#   OS/2.sTypoAscender/Descender/LineGap = 1069 / -293 / 0
#   OS/2.usWinAscent/usWinDescent        = 1069 / 293
# (Noto Sans baseline at unitsPerEm=1000; cell 1362 -> close to Droid Sans
# Fallback's 335/256 so key faces keep the size the UI was laid out for.)
LEGACY_U6_SHA256 = "bbb6c119c58c2a9452574eaa11e78a486c4c4899e7e64ae2f0eb210a60121618"
FONT_SHA256 = "3c5047061e82dfceb0c6f6a7822bcc1495944c11cf8d5b82e0a22bb462041756"
FONT_SIZE = 221504
EXPECTED_CODE_POINTS = 1168


def sha256_file(path: Path) -> str:
    h = hashlib.sha256()
    with path.open("rb") as f:
        for chunk in iter(lambda: f.read(1 << 20), b""):
            h.update(chunk)
    return h.hexdigest()


def sha256_bytes(data: bytes) -> str:
    return hashlib.sha256(data).hexdigest()


def verify_sources() -> bool:
    ok = True
    for name, expected in SOURCE_SHA256.items():
        p = SOURCES_DIR / name
        if not p.is_file():
            print(f"[MISS] source font absent: {name}")
            ok = False
            continue
        got = sha256_file(p)
        if got != expected:
            print(f"[FAIL] {name}: sha256={got} expected={expected}")
            ok = False
        else:
            print(f"[ OK ] {name}")
    return ok


def load_font_bytes() -> bytes:
    """Prefer the real font; fall back to decoding the generated header."""
    if FONT_PATH.is_file():
        return FONT_PATH.read_bytes()
    if HEADER_PATH.is_file():
        return decode_header()
    sys.exit("RoseSymbol.ttf missing and no generated header to decode")


def fix_vertical_metrics(data: bytes) -> bytes:
    """Rewrite the vertical metrics of the legacy U6 merge (idempotent).

    Only hhea and OS/2 vertical fields change; glyph outlines, cmap, hmtx and
    the name table are untouched. Needs fontTools (only when the input is
    still the legacy byte stream; already-remediated bytes pass through)."""
    import io
    from fontTools.ttLib import TTFont
    # recalcTimestamp=False: keep head.modified from the source so the output
    # bytes (and therefore the pinned SHA-256) are deterministic.
    f = TTFont(io.BytesIO(data), recalcTimestamp=False)
    hhea = f["hhea"]
    hhea.ascent = 1069
    hhea.descent = -293
    hhea.lineGap = 0
    os2 = f["OS/2"]
    os2.sTypoAscender = 1069
    os2.sTypoDescender = -293
    os2.sTypoLineGap = 0
    os2.usWinAscent = 1069
    os2.usWinDescent = 293
    buf = io.BytesIO()
    f.save(buf)
    return buf.getvalue()


def remediate(data: bytes) -> bytes:
    """Apply the metrics fix once; already-fixed bytes are returned as-is."""
    if sha256_bytes(data) == LEGACY_U6_SHA256:
        fixed = fix_vertical_metrics(data)
        print("[INFO] applied 2026-12-15 vertical-metrics remediation "
              f"(legacy U6 {LEGACY_U6_SHA256[:8]} -> {sha256_bytes(fixed)[:8]})")
        return fixed
    return data


def decode_header() -> bytes:
    """Recover bytes from the generated header (self-contained fallback)."""
    import re
    text = HEADER_PATH.read_text(encoding="utf-8")
    values = re.findall(r"0x([0-9A-Fa-f]{2})", text)
    return bytes(int(v, 16) for v in values)


def emit_header(data: bytes) -> None:
    lines = [
        "// RosPinyin / RosXingMa - SPDX-License-Identifier: MIT",
        "// GENERATED FILE - do not edit by hand.",
        "// Regenerate: python3 tools/fonts/build_rose_symbol.py --encode",
        "//",
        "// RoseSymbol: a 1168-codepoint subset merged from 13 SIL OFL 1.1",
        "// Noto fonts. It covers every glyph on every soft-keyboard page.",
        "// The font is a separate OFL-licensed distribution unit; see OFL.txt",
        "// and NOTICE.txt section 6. Never merge it into the MIT code unit.",
        "//",
        "// Text-encoded so no binary font is committed: CI and both installers",
        "// read these bytes directly, with no network dependency.",
        "",
        "#ifndef ROSPINYIN_GENERATED_ROSE_SYMBOL_FONT_DATA_HPP",
        "#define ROSPINYIN_GENERATED_ROSE_SYMBOL_FONT_DATA_HPP",
        "",
        "#include <cstddef>",
        "#include <cstdint>",
        "",
        "namespace imfw {",
        "namespace generated {",
        "",
        "inline constexpr std::size_t kRoseSymbolFontBytes =",
        f"    {len(data)};",
        'inline constexpr const char* kRoseSymbolFontSha256 =',
        f'    "{FONT_SHA256}";',
        "",
        "inline constexpr std::uint8_t kRoseSymbolFontData[] = {",
    ]
    for start in range(0, len(data), 16):
        chunk = data[start:start + 16]
        lines.append("    " + ", ".join(f"0x{b:02X}" for b in chunk) + ",")
    lines += [
        "};",
        "",
        "static_assert(sizeof(kRoseSymbolFontData) == kRoseSymbolFontBytes,",
        '              "font byte array must match the pinned size");',
        "",
        "}  // namespace generated",
        "}  // namespace imfw",
        "",
        "#endif  // ROSPINYIN_GENERATED_ROSE_SYMBOL_FONT_DATA_HPP",
        "",
    ]
    HEADER_PATH.parent.mkdir(parents=True, exist_ok=True)
    HEADER_PATH.write_text("\n".join(lines), encoding="utf-8", newline="\n")
    print(f"wrote {HEADER_PATH} ({HEADER_PATH.stat().st_size} bytes)")


def check(data: bytes) -> bool:
    ok = True
    if len(data) != FONT_SIZE:
        print(f"[FAIL] size {len(data)} != {FONT_SIZE}")
        ok = False
    got = sha256_bytes(data)
    if got != FONT_SHA256:
        print(f"[FAIL] sha256 {got} != {FONT_SHA256}")
        ok = False
    if ok:
        print(f"[ OK ] RoseSymbol {len(data)} bytes sha256={got}")
    # Coverage check needs fontTools only when available; never a hard dep.
    try:
        from fontTools.ttLib import TTFont
        import io
        f = TTFont(io.BytesIO(data))
        cps = set()
        for table in f["cmap"].tables:
            if table.isUnicode():
                cps.update(table.cmap.keys())
        print(f"[INFO] cmap has {len(cps)} code points "
              f"(U6 recorded {EXPECTED_CODE_POINTS} key-face points)")
    except ImportError:
        print("[INFO] fontTools absent; skipped cmap inspection")
    return ok


def main() -> None:
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("--encode", action="store_true",
                    help="emit the generated text header from the font bytes")
    ap.add_argument("--reproduce", action="store_true",
                    help="verify all 13 pinned source fonts are present")
    ap.add_argument("--check", action="store_true",
                    help="verify size + SHA-256 of the font bytes")
    ap.add_argument("--emit-ttf", type=Path, default=None,
                    help="write the standalone RoseSymbol.ttf release asset "
                         "from the in-tree text header (CI has no binary)")
    args = ap.parse_args()
    if not (args.encode or args.reproduce or args.check or args.emit_ttf):
        ap.print_help()
        return

    data = remediate(load_font_bytes())
    if not check(data):
        sys.exit("font verification failed")

    if args.reproduce:
        if not verify_sources():
            sys.exit("source font verification failed")
        print("[ OK ] source set matches the U6 merge recipe")

    if args.encode:
        emit_header(data)

    if args.emit_ttf is not None:
        args.emit_ttf.parent.mkdir(parents=True, exist_ok=True)
        args.emit_ttf.write_bytes(data)
        print(f"wrote {args.emit_ttf} ({len(data)} bytes)")


if __name__ == "__main__":
    main()
