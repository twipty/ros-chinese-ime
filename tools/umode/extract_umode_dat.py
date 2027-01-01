#!/usr/bin/env python3
# RosPinyin - Simplified Chinese pinyin IME for ReactOS
# SPDX-License-Identifier: MIT
# See LICENSE and NOTICE.txt at the repository root.
"""Restore the embedded U-mode component index from the generated header.

rospinyin-umode.dat is a build product (tools/umode/build_umode_dat.py reads
upstream decomposition data that is NOT committed), so CI has no source .dat
to publish in the release zips. This script reconstructs it byte-for-byte from
tools/install-rospinyin/payload_base64.hpp and pins the result against
pinyin/include/rospinyin/umode_guard.hpp -- the single source shared with the
IME loader and the CLI installer. Nothing is written when the pin disagrees.
"""

from __future__ import annotations

import argparse
import hashlib
import re
import zlib
from pathlib import Path


def guard_pin(guard: Path) -> tuple[int, str]:
    text = guard.read_text(encoding="utf-8")
    size = re.search(r"kUmodeSize\s*=\s*(\d+)\s*;", text)
    sha = re.search(r'kUmodeSha256\s*=\s*"([0-9a-f]{64})"\s*;', text)
    if not size or not sha:
        raise SystemExit(
            "umode_guard.hpp has no kUmodeSize/kUmodeSha256 pin — "
            "regenerate it with tools/umode/build_umode_dat.py"
        )
    return int(size.group(1)), sha.group(1)


def extract(header: Path, guard: Path, output: Path) -> None:
    expected_size, expected_sha = guard_pin(guard)
    text = header.read_text(encoding="utf-8")
    match = re.search(
        r"#define\s+ROSPINYIN_UMODE_PAYLOAD_BYTES\s+"
        r"(.*?)(?=\n\s*(?:#define|#if|#endif|\Z))",
        text,
        re.S,
    )
    if not match:
        raise SystemExit(
            "UMODE payload macro not found — regenerate the header with "
            "tools/install-rospinyin/pack_payload.py"
        )
    body = match.group(1)
    byte_text = "".join(re.findall(r"0x([0-9A-Fa-f]{2})", body))
    if len(byte_text) % 2:
        raise SystemExit("UMODE payload hex has an odd number of digits")
    compressed = bytes.fromhex(byte_text)
    try:
        raw = zlib.decompress(compressed)
    except zlib.error as exc:
        raise SystemExit(f"UMODE payload is not a valid zlib stream: {exc}")

    if len(raw) != expected_size:
        raise SystemExit(
            f"UMODE size mismatch: got {len(raw)}, expected {expected_size}")
    sha = hashlib.sha256(raw).hexdigest()
    if sha != expected_sha:
        raise SystemExit(
            f"UMODE SHA-256 mismatch: got {sha}, expected {expected_sha}")

    output.parent.mkdir(parents=True, exist_ok=True)
    output.write_bytes(raw)
    print(f"restored {output} ({len(raw)} bytes, sha256={sha})")


def main() -> None:
    root = Path(__file__).resolve().parents[2]
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument(
        "--header",
        type=Path,
        default=root / "tools/install-rospinyin/payload_base64.hpp",
    )
    parser.add_argument(
        "--guard",
        type=Path,
        default=root / "pinyin/include/rospinyin/umode_guard.hpp",
    )
    parser.add_argument(
        "--output",
        type=Path,
        default=root / "out/rospinyin-umode.dat",
    )
    args = parser.parse_args()
    extract(args.header, args.guard, args.output)


if __name__ == "__main__":
    main()
