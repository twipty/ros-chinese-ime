#!/usr/bin/env python3
# RosPinyin - Simplified Chinese pinyin IME for ReactOS
# SPDX-License-Identifier: MIT
# See LICENSE and NOTICE.txt at the repository root.
"""Build the standalone U-mode component-pinyin index (rospinyin-umode.dat).

Sources (upstream raw files are NOT committed to this repository):
  * kfcd/chaizi  chaizi-jt.txt        CC BY 3.0 (unlocalized)
  * yi-bai/ids   ids_lv0.txt          MIT
  * rospinyin.dat (shipped table)     readings, rank, glyph tier
  * radical_readings.txt              self-authored mnemonic readings

Output is a deterministic, little-endian, mmap-friendly binary with its own
magic "RPU1" (NOT DAT-FORMAT-V2, which stays frozen):

  [Header 32B][SeqEntry * seq_count (16B)][RecEntry * rec_count (12B)][pool]

  Header: magic(4) version(4)=1 flags(4)=0 seq_count(4) rec_count(4)
          pool_size(4) seq_table_off(4)=32 rec_table_off(4)=32+seq_count*16
  SeqEntry: key_off(4) key_len(4) rec_off(4) rec_count(4)
            key is a UTF-8 NUL-terminated sequence of lowercase component
            pinyin syllables separated by single spaces, e.g. "ri yue".
  RecEntry: codepoint(4) rank(4) tier(1) pad(3)
  SeqEntry rows are sorted lexicographically by key bytes, so all keys
  starting with a query prefix form one contiguous range (binary search).
"""

from __future__ import annotations

import argparse
import hashlib
import struct
from pathlib import Path

MAGIC = b"RPU1"
VERSION = 1
HEADER_SIZE = 32
SEQ_SIZE = 16
REC_SIZE = 12
K_UNKNOWN_RANK = 0xFFFFFFFF
IDS_OPS = set("⿰⿱⿲⿳⿴⿵⿶⿷⿸⿹⿺⿻")
MAX_COMPONENTS = 4
MAX_KEY_BYTES = 24


def read_pinyin_dat(path: Path) -> dict[int, tuple[int, str, int]]:
    """Return codepoint -> (rank, reading_with_tone_digits, tier)."""
    raw = path.read_bytes()
    if len(raw) < 80 or raw[:8] != b"ROSPYDAT":
        raise ValueError(f"invalid rospinyin.dat: {path}")
    (version, flags, entry_count, code_count, lex_entry_count, _lex_code_count,
     entry_off, code_off, lex_entry_off, lex_code_off, pool_off, pool_size,
     _name_off, _alpha_off, _src_off, entry_size, code_size) = struct.unpack_from(
        "<17I", raw, 8)
    if version != 2 or flags != 0 or entry_size != 24 or code_size != 16:
        raise ValueError("unsupported rospinyin.dat header")
    if entry_off != 80 or code_off != entry_off + entry_count * entry_size:
        raise ValueError("inconsistent rospinyin.dat offsets")
    if pool_off + pool_size > len(raw):
        raise ValueError("truncated rospinyin.dat pool")
    pool = raw[pool_off:pool_off + pool_size]

    def cstr(off: int) -> str:
        if off >= len(pool):
            return ""
        end = pool.find(b"\x00", off)
        return pool[off:end if end >= 0 else len(pool)].decode("utf-8", "replace")

    out: dict[int, tuple[int, str, int]] = {}
    for i in range(entry_count):
        cp, rank, _syl_id, reading_off, _alt_off, entry_flags = struct.unpack_from(
            "<6I", raw, entry_off + i * entry_size)
        if entry_flags & ~0x2:
            raise ValueError(f"unexpected pinyin dat flags at entry {i}")
        out[cp] = (rank, cstr(reading_off), (entry_flags >> 1) & 1)
    return out


def load_radicals(path: Path) -> dict[str, str]:
    table: dict[str, str] = {}
    for line in path.read_text(encoding="utf-8").splitlines():
        line = line.strip()
        if not line or line.startswith("#") or "\t" not in line:
            continue
        part, reading = line.split("\t", 1)
        part = part.strip()
        reading = reading.strip().lower()
        if len(part) == 1 and reading.isascii() and reading.isalpha():
            table[part] = reading
    return table


def is_hanzi(cp: int) -> bool:
    return (0x3400 <= cp <= 0x4DBF or 0x4E00 <= cp <= 0x9FFF or
            0xF900 <= cp <= 0xFAFF or 0x20000 <= cp <= 0x323AF)


def strip_tones(reading: str) -> str:
    return "".join(ch for ch in reading.lower() if not ("1" <= ch <= "5"))


def component_key(part: str, cp_info: dict, radicals: dict[str, str]) -> str | None:
    if len(part) != 1:
        return None
    cp = ord(part)
    if cp in cp_info:
        key = strip_tones(cp_info[cp][1])
        if key and key.isascii() and key.isalpha():
            return key
    return radicals.get(part)


def parse_chaizi(path: Path) -> list[tuple[int, list[str]]]:
    """Yield (codepoint, [decomposition token lists]) from chaizi-jt.txt."""
    out = []
    for line in path.read_text(encoding="utf-8").splitlines():
        if not line.strip():
            continue
        fields = line.split("\t")
        if len(fields) < 2 or len(fields[0]) != 1:
            continue
        out.append((ord(fields[0]), [f.split() for f in fields[1:] if f.strip()]))
    return out


def flatten_ids(expr: str) -> list[str] | None:
    """Flatten a plain IDS expression into components; None when tagged."""
    if any(ch in expr for ch in "#{}.()abcdefghijklmnopqrstuvwxyz"):
        return None
    if not expr:
        return None
    if expr[0] not in IDS_OPS:
        return list(expr) if len(expr) == 1 else None
    parts: list[str] = []
    for ch in expr[1:]:
        if ch in IDS_OPS:
            return None  # complex nested IDS: skip for first version
        parts.append(ch)
    return parts if 2 <= len(parts) <= MAX_COMPONENTS else None


def parse_ids(path: Path, known: set[int]) -> list[tuple[int, list[str]]]:
    out = []
    for line in path.read_text(encoding="utf-8").splitlines():
        if "\t" not in line:
            continue
        char, expr = line.split("\t", 1)
        if len(char) != 1 or ord(char) in known:
            continue
        parts = flatten_ids(expr.strip())
        if parts is not None:
            out.append((ord(char), [parts]))
    return out


def build(args: argparse.Namespace) -> None:
    cp_info = read_pinyin_dat(args.pinyin_dat)
    radicals = load_radicals(args.radicals)
    chaizi = parse_chaizi(args.chaizi)
    ids = parse_ids(args.ids, {cp for cp, _ in chaizi})

    # sequence bytes -> set of codepoints (dedupe across decompositions/sources)
    sequences: dict[bytes, set[int]] = {}
    for cp, decomps in chaizi + ids:
        if not is_hanzi(cp):
            continue
        for parts in decomps:
            if not (2 <= len(parts) <= MAX_COMPONENTS):
                continue
            keys = [component_key(p, cp_info, radicals) for p in parts]
            if any(k is None for k in keys):
                continue
            key = " ".join(keys).encode("ascii")
            if len(key) <= MAX_KEY_BYTES:
                sequences.setdefault(key, set()).add(cp)

    # Deterministic records: sequence sorted by key bytes; candidates by rank, cp
    seq_rows: list[tuple[bytes, list[int]]] = []
    for key in sorted(sequences):
        cps = sorted(sequences[key],
                     key=lambda cp: (cp_info.get(cp, (K_UNKNOWN_RANK, "", 0))[0], cp))
        seq_rows.append((key, cps))

    pool = bytearray()
    seq_table = bytearray()
    rec_table = bytearray()
    for key, cps in seq_rows:
        key_off = len(pool)
        pool += key + b"\x00"
        rec_off = len(rec_table) // REC_SIZE
        for cp in cps:
            rank, _reading, tier = cp_info.get(cp, (K_UNKNOWN_RANK, "", 1))
            rec_table += struct.pack("<IIB3x", cp, rank, tier)
        seq_table += struct.pack("<IIII", key_off, len(key), rec_off, len(cps))

    rec_table_off = HEADER_SIZE + len(seq_table)
    header = struct.pack(
        "<4s7I", MAGIC, VERSION, 0, len(seq_rows), len(rec_table) // REC_SIZE,
        len(pool), HEADER_SIZE, rec_table_off)
    blob = header + bytes(seq_table) + bytes(rec_table) + bytes(pool)
    args.out.parent.mkdir(parents=True, exist_ok=True)
    args.out.write_bytes(blob)

    digest = hashlib.sha256(blob).hexdigest()
    guard = (
        "// RosPinyin - Simplified Chinese pinyin IME for ReactOS\n"
        "// SPDX-License-Identifier: MIT\n"
        "// See LICENSE and NOTICE.txt at the repository root.\n"
        "//\n"
        "// Generated by tools/umode/build_umode_dat.py -- do not edit by hand.\n"
        "// U-mode data pin: size + SHA-256 + segmenter caps (never modify\n"
        "// DAT-FORMAT-V2).\n"
        "#pragma once\n"
        "#include <cstddef>\n"
        "#include <cstdint>\n"
        "namespace rospinyin::umode {\n"
        f"constexpr std::uint32_t kUmodeSize = {len(blob)};\n"
        f"constexpr std::uint32_t kUmodeSeqCount = {len(seq_rows)};\n"
        f"constexpr std::uint32_t kUmodeRecCount = {len(rec_table) // REC_SIZE};\n"
        f"constexpr const char* kUmodeSha256 = \"{digest}\";\n"
        "// Caps the generator enforced above; pinyin_session.cpp segment_u_keys()\n"
        "// reads these instead of repeating the numbers (O4 single source).\n"
        f"constexpr std::uint32_t kUmodeMaxComponents = {MAX_COMPONENTS};\n"
        f"constexpr std::uint32_t kUmodeMaxKeyBytes = {MAX_KEY_BYTES};\n"
        "}\n"
    )
    args.guard_out.write_text(guard, encoding="utf-8")
    print(f"umode: {len(blob)} B, {len(seq_rows)} sequences, "
          f"{len(rec_table) // REC_SIZE} records, sha256={digest}")
    for probe in ("ri yue", "mu mu", "che qian", "shui shui shui", "ren mu", "shou mu"):
        print(f"  probe[{probe}] = {sorted(sequences.get(probe.encode('ascii'), set()))}")


def main() -> None:
    ap = argparse.ArgumentParser()
    ap.add_argument("--chaizi", type=Path, required=True)
    ap.add_argument("--ids", type=Path, required=True)
    ap.add_argument("--pinyin-dat", type=Path, required=True)
    ap.add_argument("--radicals", type=Path, required=True)
    ap.add_argument("--out", type=Path, required=True)
    ap.add_argument(
        "--guard-out",
        type=Path,
        default=Path(__file__).resolve().parents[2] / "pinyin/include/rospinyin/umode_guard.hpp",
        help="generated pin header (O3: lives beside the other pinyin contracts)",
    )
    build(ap.parse_args())


if __name__ == "__main__":
    main()
