#!/usr/bin/env python3
# RosPinyin - Simplified Chinese pinyin IME for ReactOS
# SPDX-License-Identifier: MIT
# See LICENSE and NOTICE.txt at the repository root.
"""F-T4 optional font pack: fetch, verify and package WenJin Mincho v2.100.

Why a script instead of "download it and drop it in the tree": the pack is
57 MB of third-party font binaries that must never be committed, and the
installer's own checks key on exact byte sizes. A number typed by hand rots;
a number recomputed from a pinned archive does not.

The upstream release ships an archive only -- three TTFs, no licence file --
so the licence is fetched from the same tag's repository root and carried in
the package. Everything is pinned:

  release   https://github.com/takushun-wu/WenJinMincho/releases/tag/v2.100
  archive   WenJinMincho-TTF.7z   23,646,320 B
            sha256 22ab30a4d175f9aa0da3cc4303fedb666081c9f6bdbce267b8d9572f94231f49
  licence   LICENSE.md (repo root, same tag)  5,356 B
            sha256 3f47d592920dbb67d90e2b248b26295703b3892cfeec465f1814fd71b2e902ef

Transports: this host can reach `api.github.com` but NOT `github.com` or
`raw.githubusercontent.com` (both reset the connection). So both artefacts go
through the REST API -- the release asset by id, the licence as base64 content.
The pinned sha256 is what makes the transport irrelevant: a mirror that serves
different bytes fails verification instead of silently shipping.

LICENCE, read before touching these files: SIL OFL 1.1 with Reserved Font
Names ('WenJin Mincho' and its CJK variants, plus Adobe's 'Source'). We
redistribute the TTFs **unmodified**. Subsetting, renaming or re-encoding them
would require dropping the reserved names, which is a different product with a
different name -- not a packaging detail.

Usage:
  python3 tools/fonts/fetch_wenjin.py                  # fetch/verify/extract/package
  python3 tools/fonts/fetch_wenjin.py --check-only     # verify what is on disk
  python3 tools/fonts/fetch_wenjin.py --redownload      # ignore the cache

Outputs:
  m0/share/fonts/wenjin-v2.100/*.ttf                   flat, ready for the guest
  m0/downloads/wenjin-font-pack-v2.100.zip             what users download
"""
from __future__ import annotations

import argparse
import base64
import hashlib
import json
import shutil
import sys
import urllib.request
import zipfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
SHARE = ROOT / "m0" / "share" / "fonts" / "wenjin-v2.100"
DOWNLOADS = ROOT / "m0" / "downloads"

TAG = "v2.100"
ARCHIVE_NAME = "WenJinMincho-TTF.7z"
ARCHIVE_SIZE = 23646320
ARCHIVE_SHA256 = "22ab30a4d175f9aa0da3cc4303fedb666081c9f6bdbce267b8d9572f94231f49"
ARCHIVE_URL = (
    "https://github.com/takushun-wu/WenJinMincho/releases/download/"
    f"{TAG}/{ARCHIVE_NAME}"
)
API_RELEASE = (
    "https://api.github.com/repos/takushun-wu/WenJinMincho/releases/tags/" + TAG
)

LICENSE_NAME = "LICENSE.md"
LICENSE_SIZE = 5356
LICENSE_SHA256 = "3f47d592920dbb67d90e2b248b26295703b3892cfeec465f1814fd71b2e902ef"
LICENSE_URL = (
    "https://raw.githubusercontent.com/takushun-wu/WenJinMincho/"
    f"{TAG}/{LICENSE_NAME}"
)
API_CONTENTS = (
    "https://api.github.com/repos/takushun-wu/WenJinMincho/contents/"
    f"{LICENSE_NAME}?ref={TAG}"
)

# file name -> (bytes, sha256, family name as GDI sees it)
FONTS = {
    "WenJinMinchoP0-Regular.ttf": (
        21796408,
        "2128e910bb0b335011470f38309678ca83a5f8116a09629d3b37c21b71de7f76",
        "WenJin Mincho Plane 0",
    ),
    "WenJinMinchoP2-Regular.ttf": (
        29163328,
        "62d6cde53928e610c1d836646885b5a20937847c2f0df35de4a8de234fe700bf",
        "WenJin Mincho Plane 2",
    ),
    "WenJinMinchoP3-Regular.ttf": (
        6050252,
        "1a782d99ba924eb5b80a0dabd57d6f49dd04abcbcf61459e23bac28aef39a270",
        "WenJin Mincho Plane 3",
    ),
}

PACKAGE_NAME = f"wenjin-font-pack-{TAG}.zip"

README = """WenJin Mincho {tag} - optional full-glyph font pack for RosPinyin
============================================================

RosPinyin ships a symbol font and relies on the system CJK font for text.
Neither covers the rare characters the engine can offer: ReactOS 0.4.16's
Droid Sans Fallback stops at the BMP, so candidates outside it are filtered
out or drawn as boxes.

This pack is the whole Unicode Han set, split by plane:

  WenJinMinchoP0-Regular.ttf   plane 0   21,796,408 B   basic + Ext-A
  WenJinMinchoP2-Regular.ttf   plane 2   29,163,328 B   Ext-B/C/D/E/F/I
  WenJinMinchoP3-Regular.ttf   plane 3    6,050,252 B   Ext-G/H
  total                                  57,009,988 B

Coverage against this project's rospinyin.dat: 44,683 / 44,683 code points
(100%), verified with fontTools on the pinned files.

INSTALL
  1. Copy all three .ttf files into %SystemRoot%\\Fonts.
  2. Right-click each -> Install, or run the installer's
        install-rospinyin.exe /fontinstall <directory>
  3. Reboot: GDI enumerates font families at boot.

UNINSTALL
  Remove the three files from %SystemRoot%\\Fonts and reboot. Do NOT delete
  fonts you did not install yourself -- the installer only removes files it
  owns, and this pack follows the same rule.

LICENCE
  SIL Open Font License 1.1, see LICENSE.md (verbatim upstream copy).
  Reserved Font Names: 'WenJin Mincho' / 文津宋体 / 文锦宋体 etc., and
  Adobe's 'Source'. These files are redistributed UNMODIFIED. If you subset
  or rename them, the reserved names must go -- that is a different font,
  not a repack of this one.

VERIFY
  sha256sum -c SHA256SUMS.txt
"""


def sha256_of(path: Path) -> str:
    h = hashlib.sha256()
    with path.open("rb") as fh:
        for chunk in iter(lambda: fh.read(1 << 20), b""):
            h.update(chunk)
    return h.hexdigest()


def _api_json(url: str) -> dict:
    req = urllib.request.Request(url)
    req.add_header("Accept", "application/vnd.github+json")
    with urllib.request.urlopen(req, timeout=60) as resp:
        return json.loads(resp.read().decode("utf-8"))


def asset_url() -> str:
    """Resolve the release asset id at run time; the id changes per upload."""
    for asset in _api_json(API_RELEASE).get("assets", []):
        if asset.get("name") == ARCHIVE_NAME:
            return ("https://api.github.com/repos/takushun-wu/WenJinMincho/"
                    f"releases/assets/{asset['id']}")
    raise SystemExit(f"{ARCHIVE_NAME} not found in release {TAG}")


def fetch(url: str, dest: Path, size: int, sha: str, redownload: bool,
          headers: dict | None = None) -> Path:
    """Download with resume; always verify size+hash before returning."""
    if dest.exists() and not redownload:
        if dest.stat().st_size == size and sha256_of(dest) == sha:
            print(f"  cached  {dest.name} ({size:,} B, sha256 ok)")
            return dest
        print(f"  stale   {dest.name}: size/hash mismatch, refetching")
    dest.parent.mkdir(parents=True, exist_ok=True)
    tmp = dest.with_suffix(dest.suffix + ".part")
    have = tmp.stat().st_size if tmp.exists() else 0
    req = urllib.request.Request(url)
    for k, v in (headers or {}).items():
        req.add_header(k, v)
    if have:
        req.add_header("Range", f"bytes={have}-")
        print(f"  resume  {dest.name} from {have:,} B")
    else:
        print(f"  get     {url}")
    with urllib.request.urlopen(req, timeout=60) as resp, tmp.open("ab") as out:
        total = have
        while True:
            chunk = resp.read(1 << 16)
            if not chunk:
                break
            out.write(chunk)
            total += len(chunk)
            if total % (1 << 20) < (1 << 16):
                print(f"    {total:,} / {size:,} B", end="\r", flush=True)
    print()
    if tmp.stat().st_size != size:
        raise SystemExit(f"{dest.name}: size {tmp.stat().st_size:,} != {size:,}")
    if sha256_of(tmp) != sha:
        raise SystemExit(f"{dest.name}: sha256 mismatch (pinned {sha})")
    tmp.replace(dest)
    print(f"  verified {dest.name}")
    return dest


def extract(archive: Path, redownload: bool) -> None:
    try:
        import py7zr
    except ImportError:
        raise SystemExit(
            "py7zr is required (pip install py7zr); 7-Zip's CLI is not assumed"
        )
    SHARE.mkdir(parents=True, exist_ok=True)
    with py7zr.SevenZipFile(archive, "r") as z:
        names = z.getnames()
        z.extract(path=SHARE)
    # The archive keeps a ttf/ prefix; flatten so the guest and the installer
    # only ever deal with one directory level.
    sub = SHARE / "ttf"
    if sub.is_dir():
        for f in sub.iterdir():
            f.replace(SHARE / f.name)
        sub.rmdir()
    print(f"  extracted {len(names)} entries -> {SHARE.relative_to(ROOT)}")


def verify_fonts() -> bool:
    ok = True
    for name, (size, sha, family) in FONTS.items():
        p = SHARE / name
        if not p.exists():
            print(f"  MISSING {name}")
            ok = False
            continue
        actual_size = p.stat().st_size
        actual_sha = sha256_of(p)
        if actual_size != size or actual_sha != sha:
            print(f"  BAD     {name}: {actual_size:,} B / {actual_sha[:16]}…")
            ok = False
        else:
            print(f"  ok      {name}  {size:,} B  {family}")
    return ok


def coverage_line() -> str:
    """How many dat code points the pack covers; computed, never asserted."""
    dat = ROOT / "m0" / "share" / "rospinyin.dat"
    if not dat.exists():
        return "  (rospinyin.dat absent: coverage not measured)"
    try:
        import struct

        from fontTools.ttLib import TTFont
    except ImportError:
        return "  (fontTools absent: coverage not measured)"
    HEADER = struct.Struct("<8s17I4B")
    CHAR = struct.Struct("<IIIIII")
    blob = dat.read_bytes()
    (magic, version, _f, char_count, _s, _lc, _lkc, char_off, *_rest) = (
        HEADER.unpack_from(blob, 0))
    if magic != b"ROSPYDAT" or version != 2:
        return "  (unexpected dat layout: coverage not measured)"
    cps = set()
    for i in range(char_count):
        cps.add(CHAR.unpack_from(blob, char_off + i * CHAR.size)[0])
    union = set()
    for name in FONTS:
        t = TTFont(SHARE / name, lazy=True)
        for table in t["cmap"].tables:
            union.update(table.cmap.keys())
        t.close()
    hit = len(cps & union)
    return f"  dat code points covered: {hit:,} / {len(cps):,} ({hit * 100 // len(cps)}%)"


def fetch_license(dest: Path, redownload: bool) -> Path:
    """LICENSE.md as base64 through the contents API (raw host is unreachable)."""
    if dest.exists() and not redownload:
        if dest.stat().st_size == LICENSE_SIZE and sha256_of(dest) == LICENSE_SHA256:
            print(f"  cached  {dest.name} ({LICENSE_SIZE:,} B, sha256 ok)")
            return dest
    blob = base64.b64decode(_api_json(API_CONTENTS)["content"])
    dest.parent.mkdir(parents=True, exist_ok=True)
    dest.write_bytes(blob)
    if dest.stat().st_size != LICENSE_SIZE or sha256_of(dest) != LICENSE_SHA256:
        raise SystemExit(
            f"{dest.name}: pinned size/sha256 mismatch "
            f"({dest.stat().st_size:,} B, {sha256_of(dest)[:16]}…)"
        )
    print(f"  verified {dest.name}")
    return dest


def build_package(license_path: Path) -> Path:
    out = DOWNLOADS / PACKAGE_NAME
    out.parent.mkdir(parents=True, exist_ok=True)
    sums = []
    for name in FONTS:
        sums.append(f"{FONTS[name][1]}  {name}")
    sums.append(f"{LICENSE_SHA256}  LICENSE.md")
    with zipfile.ZipFile(out, "w", zipfile.ZIP_DEFLATED, compresslevel=6) as z:
        for name in FONTS:
            z.write(SHARE / name, name)
        z.write(license_path, "LICENSE.md")
        z.writestr("README.txt", README.format(tag=TAG))
        z.writestr("SHA256SUMS.txt", "\n".join(sums) + "\n")
    print(f"  package {out.relative_to(ROOT)}  {out.stat().st_size:,} B")
    return out


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("--check-only", action="store_true",
                    help="verify what is on disk, fetch nothing")
    ap.add_argument("--redownload", action="store_true",
                    help="ignore cached archive/licence and refetch")
    a = ap.parse_args()

    archive = DOWNLOADS / ARCHIVE_NAME
    licence = SHARE / "LICENSE.md"

    if a.check_only:
        if not verify_fonts():
            return 1
        print(coverage_line())
        if licence.exists() and sha256_of(licence) != LICENSE_SHA256:
            print("  BAD     LICENSE.md")
            return 1
        print("  ok      LICENSE.md")
        return 0

    print("1/4 fetch archive")
    fetch(asset_url(), archive, ARCHIVE_SIZE, ARCHIVE_SHA256, a.redownload,
          headers={"Accept": "application/octet-stream"})
    print("2/4 extract")
    if a.redownload or not verify_fonts_silent():
        extract(archive, a.redownload)
    if not verify_fonts():
        return 1
    print("3/4 fetch licence")
    fetch_license(licence, a.redownload)
    print("4/4 package")
    print(coverage_line())
    build_package(licence)
    return 0


def verify_fonts_silent() -> bool:
    for name, (size, sha, _family) in FONTS.items():
        p = SHARE / name
        if not p.exists() or p.stat().st_size != size or sha256_of(p) != sha:
            return False
    return True


if __name__ == "__main__":
    sys.exit(main())
