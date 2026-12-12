#!/usr/bin/env python3
"""make_tools_iso.py - Build the guest tools CD from m0/share/.

The ISO is a one-shot bootstrap for fresh ReactOS test guests: it carries
the MinGW-w64 i686 download tools (wget/curl/rhash), the RosPinyin installers
and IME, plus CMD batch files for HTTP download and FTP upload. The file list
is the curated CD manifest below (pass --all to pack the whole staging dir);
SHA256SUMS.TXT and README.TXT are generated.

All file names on the ISO are ASCII 8.3 uppercase for ReactOS compatibility.

Usage:
    python m0/vm/make_tools_iso.py [--out m0/vm/tools.iso]
"""
from __future__ import annotations

import argparse
import hashlib
import io
from pathlib import Path

import pycdlib

HERE = Path(__file__).resolve().parent
ROOT = HERE.parent                 # m0/
SHARE = ROOT / "share"

# Deterministic 8.3 ISO-level names (Joliet keeps the readable long name).
SHORT = {
    "WGET.EXE": "WGET.EXE",
    "CURL.EXE": "CURL.EXE",
    "RHASH.EXE": "RHASH.EXE",
    "ROSPINYIN.IME": "ROSIME.EXE",
    "ROSPINYIN.DAT": "ROSCODE.DAT",
    "ROSPINYIN-LEXICON.DAT": "ROSLEX.DAT",
    "INSTALL-ROSPINYIN.EXE": "INSCLI.EXE",
    "INSTALL-ROSPINYIN-GUI.EXE": "INSGUI.EXE",
    "GET-TEST.CMD": "GETTEST.CMD",
    "PUT-RESULT.CMD": "PUTRES.CMD",
    "SHA256SUMS.TXT": "SHASUM.TXT",
    "README.TXT": "README.TXT",
}


def short_name(name: str, used: set[str]) -> str:
    """Return a unique 8.3 ISO name for a file."""
    if name in SHORT:
        base = SHORT[name]
    else:
        stem = Path(name).stem.upper().replace("-", "_")[:8]
        ext = Path(name).suffix.upper().lstrip(".")[:3]
        base = f"{stem}.{ext}" if ext else stem
    if base not in used:
        used.add(base)
        return base
    i = 1
    while True:
        stem0 = base.split(".")[0][:6]
        ext = base.split(".")[-1] if "." in base else ""
        cand = f"{stem0}~{i}.{ext}" if ext else f"{stem0}~{i}"
        if cand not in used:
            used.add(cand)
            return cand
        i += 1


def sha256(data: bytes) -> str:
    return hashlib.sha256(data).hexdigest()


README = """ROSPINYIN GUEST TOOLS CD - ReactOS 0.4.16 / 0.4.17-dev
========================================================

This CD bootstraps a fresh ReactOS guest with download tools and the
RosPinyin test payload. All files are also served over HTTP by the host.

CONTENTS (CD root)
  WGET.EXE                   minimal HTTP downloader (wget-style -O)
  CURL.EXE                   same binary, curl-style -o/-L/-s
  RHASH.EXE                  SHA256 utility (NOTE: 'rhash FILE', no --sha256)
  ROSPINYIN.IME              the IME module (code table is embedded in the installers)
  INSTALL-ROSPINYIN.EXE      CLI installer (/step1 .. /step4)
  INSTALL-ROSPINYIN-GUI.EXE  GUI installer (recommended)
  GET-TEST.CMD               batch: download all payloads from the HTTP share
  PUT-RESULT.CMD             batch: upload a result file back via FTP
  SHA256SUMS.TXT             SHA256 of every binary on this CD
  README.TXT                 this file

NOTE ON THE TOOLS: WGET/CURL/RHASH are built from this project with
MinGW-w64 i686 -static, importing only KERNEL32/msvcrt/WS2_32 - the DLLs a
bare ReactOS 0.4.16 has. Unlike GNU wget / stock curl they need no libcurl,
OpenSSL, libintl, etc. They support plain http:// only (no TLS).

STEP 1 - get the tools onto the guest
  a) Open My Computer -> CD drive (usually D:).
  b) Copy WGET.EXE, CURL.EXE, RHASH.EXE, GET-TEST.CMD, PUT-RESULT.CMD
     to C:\\ (or a work folder such as C:\\ROSPIN).
  c) Open a Command Prompt, cd to that folder.

STEP 2 - download the payload over HTTP
  Run:  GET-TEST.CMD
  It downloads into C:\\ROSPIN: WGET/CURL/RHASH, ROSPINYIN.IME, both
  installers, and prints their SHA256 via rhash. Compare with
  SHA256SUMS.TXT. Host HTTP share: http://10.0.2.2:8000/
  (QEMU SLIRP NAT maps the host to 10.0.2.2 inside the guest.)

STEP 3 - install
  Double-click INSTALL-ROSPINYIN-GUI.EXE and follow the wizard.
  The code table is embedded in the installer; no separate .dat is needed.

STEP 4 - send results back over FTP
  Write your result file (e.g. C:\\RESULT.TXT), then run:
     PUT-RESULT.CMD
  or:  PUT-RESULT.CMD C:\\other\\file.txt
  It uses the ReactOS built-in ftp.exe with passive mode to upload to
  ftp://10.0.2.2:2121/ . The host saves uploads in m0\\vm\\uploads\\.

Guest keyboard/mouse steps are performed by the project owner; the host
only provides tools, shares and read-only screenshots.
"""


def main() -> None:
    ap = argparse.ArgumentParser()
    ap.add_argument("--out", default=str(HERE / "tools.iso"))
    ap.add_argument("--all", action="store_true",
                    help="pack every file in m0/share, including snapshots")
    args = ap.parse_args()
    out = Path(args.out)

    # Curated by default: m0/share has grown into a release staging dir that
    # also keeps dated snapshots (ROSPINYIN-M6U1..U6.IME, INSTALL-*-FONTTEST),
    # and packing "everything" turned a 13 MB bootstrap CD into a 45 MB dump.
    # SHORT is the CD manifest, so its keys double as the default file list.
    sources = sorted(
        f for f in SHARE.iterdir()
        if f.is_file() and f.name not in ("SHA256SUMS.TXT", "README.TXT")
        and (args.all or f.name in SHORT)
    )
    if not sources:
        raise SystemExit(f"no files found in {SHARE}")

    blobs: list[tuple[str, bytes, str]] = []
    used: set[str] = set()
    for src in sources:
        blobs.append((f"/{src.name}", src.read_bytes(), src.name))

    sums = "".join(f"{sha256(data)}  {path.lstrip('/')}\n"
                   for path, data, _ in blobs)
    (SHARE / "SHA256SUMS.TXT").write_text(sums, encoding="utf-8")
    (SHARE / "README.TXT").write_text(README, encoding="utf-8")

    extra = [
        ("/SHA256SUMS.TXT", (SHARE / "SHA256SUMS.TXT").read_bytes(), "checksums"),
        ("/README.TXT", (SHARE / "README.TXT").read_bytes(), "usage notes"),
    ]

    iso = pycdlib.PyCdlib()
    iso.new(interchange_level=1, joliet=2, vol_ident="ROSPINYIN_TOOLS")
    for iso_path, data, _ in blobs + extra:
        name = iso_path.lstrip("/")
        iso.add_fp(io.BytesIO(data), len(data),
                   joliet_path=iso_path,
                   iso_path="/" + short_name(name, used))
    iso.write(str(out))
    iso.close()

    print(f"wrote {out} ({out.stat().st_size:,} bytes)")
    for iso_path, data, desc in blobs + extra:
        print(f"  {iso_path.lstrip('/'):28} {len(data):>10,}  {sha256(data)[:12]}  {desc}")


if __name__ == "__main__":
    main()
