#!/usr/bin/env python3
"""Decode and validate a shape.dat v2 file (ROSSHDAT).

Mirror of roxingma::ShapeTable::load_dat()'s validation checklist
(UNIFIED-DAT-FORMAT.md §5), implemented with Python's unbounded ints so a
malicious 32-bit offset chain cannot wrap past the buffer.

Usage:
    python3 check_shape_dat.py <file.dat>
    python3 check_shape_dat.py --self-test

Exit 0 on success (prints a layout summary), non-zero with the first failing
check on corruption.
"""

import argparse
import struct
import sys
from pathlib import Path

MAGIC = b"ROSSHDAT"
VERSION = 2
HEADER_SIZE = 80
ENTRY_SIZE = 24
CODE_SIZE = 16
UNKNOWN_RANK = 0xFFFFFFFF
SHAPE_FLAGS_MASK = 0x3

HEADER_FMT = "<8s" + "I" * 17 + "BB2s"


def fail(msg: str) -> None:
    raise ValueError(msg)


def pool_string(blob: bytes, pool_off: int, pool_size: int, offset: int) -> bytes:
    if pool_off > len(blob) or pool_size > len(blob) - pool_off:
        fail("pool out of bounds")
    if offset >= pool_size:
        fail(f"pool offset {offset} >= pool_size {pool_size}")
    begin = pool_off + offset
    limit = pool_off + pool_size
    end = blob.find(b"\0", begin, limit)
    if end < 0:
        fail(f"unterminated pool string at {offset}")
    return blob[begin:end]


def valid_utf8(raw: bytes) -> bool:
    try:
        raw.decode("utf-8")
        return True
    except UnicodeDecodeError:
        return False


def check(blob: bytes) -> dict:
    if len(blob) < HEADER_SIZE:
        fail(f"file too short: {len(blob)}B < 80B")
    fields = struct.unpack_from(HEADER_FMT, blob, 0)
    (
        magic, version, flags, entry_count, code_count,
        lex_entry_count, lex_code_count, entry_table_off, code_table_off,
        lex_entry_table_off, lex_code_table_off, pool_off, pool_size,
        name_off, alphabet_off, source_off, entry_size, code_size,
        max_code_len, auto_commit, reserved,
    ) = fields

    if magic != MAGIC:
        fail(f"bad magic: {magic!r} (expected {MAGIC!r})")
    if version != VERSION:
        fail(f"bad version: {version}")
    if flags != 0:
        fail(f"header.flags must be 0, got {flags}")
    if entry_size != ENTRY_SIZE or code_size != CODE_SIZE:
        fail(f"bad record sizes: entry={entry_size}, code={code_size}")
    if not (1 <= max_code_len <= 8):
        fail(f"max_code_len out of range: {max_code_len}")
    if auto_commit > 2:
        fail(f"auto_commit out of range: {auto_commit}")
    if reserved != b"\0\0":
        fail(f"reserved bytes must be 0: {reserved!r}")

    entry_end = entry_table_off + entry_count * entry_size
    code_end = code_table_off + code_count * code_size
    lex_entry_end = lex_entry_table_off + lex_entry_count * entry_size
    lex_code_end = lex_code_table_off + lex_code_count * code_size
    pool_end = pool_off + pool_size

    if entry_table_off != HEADER_SIZE:
        fail(f"entry_table_off must be 80, got {entry_table_off}")
    if code_table_off != entry_end:
        fail("code_table_off != entry_end")
    if lex_entry_table_off != code_end:
        fail("lex_entry_table_off != code_end")
    if lex_code_table_off != lex_entry_end:
        fail("lex_code_table_off != lex_entry_end")
    if pool_off != lex_code_end:
        fail("pool_off != lex_code_end")
    if pool_end > len(blob):
        fail(f"pool_end {pool_end} > file size {len(blob)}")
    if pool_size == 0:
        fail("empty string pool")

    name = pool_string(blob, pool_off, pool_size, name_off)
    if not name or not valid_utf8(name):
        fail("invalid display name")
    alphabet = pool_string(blob, pool_off, pool_size, alphabet_off)
    if not alphabet:
        fail("empty alphabet")
    if any(c < ord("a") or c > ord("z") for c in alphabet):
        fail("alphabet contains non-lowercase-ASCII-letter")
    if source_off and not pool_string(blob, pool_off, pool_size, source_off):
        fail("invalid source_off string")

    # Single-char table.
    prev_rank = None
    for i in range(entry_count):
        off = entry_table_off + i * entry_size
        text_off, rank, text_len, entry_type, res, eflags = struct.unpack_from(
            "<IIIIII", blob, off
        )
        if rank < 1 and rank != UNKNOWN_RANK:
            fail(f"entry {i}: bad rank {rank}")
        if eflags & ~SHAPE_FLAGS_MASK:
            fail(f"entry {i}: reserved flag bit set")
        if res != 0:
            fail(f"entry {i}: slot4 reserved != 0")
        if entry_type > 1:
            fail(f"entry {i}: entry_type {entry_type}")
        if text_len == 0:
            fail(f"entry {i}: empty text")
        text = pool_string(blob, pool_off, pool_size, text_off)
        if len(text) != text_len or not valid_utf8(text):
            fail(f"entry {i}: text length/UTF-8 mismatch")

    # Code table: keys strictly ascending and running indexes tile entries.
    prev_key = None
    next_entry = 0
    for i in range(code_count):
        off = code_table_off + i * code_size
        code_off, first_entry, count, cflags = struct.unpack_from("<IIII", blob, off)
        if cflags & ~0x1F:
            fail(f"code {i}: reserved flag bit set")
        key = pool_string(blob, pool_off, pool_size, code_off)
        if not key or len(key) > max_code_len:
            fail(f"code {i}: invalid key length")
        if any(c not in alphabet for c in key):
            fail(f"code {i}: key has char outside alphabet")
        if prev_key is not None and prev_key >= key:
            fail(f"code {i}: keys not strictly ascending")
        if first_entry != next_entry:
            fail(f"code {i}: first_entry {first_entry} != {next_entry}")
        if count == 0 or first_entry + count > entry_count:
            fail(f"code {i}: invalid entry_count {count}")
        next_entry += count
        prev_key = key
    if next_entry != entry_count:
        fail("code runs do not tile the entry table")

    # Word table when declared.
    if lex_entry_count == 0:
        if lex_code_count != 0:
            fail("lex_code_count != 0 with no lex entries")
    else:
        if lex_code_count == 0:
            fail("lex entries declared but no lex codes")
        prev_key = None
        next_lex = 0
        for i in range(lex_code_count):
            off = lex_code_table_off + i * code_size
            key_off, first, count, lflags = struct.unpack_from("<IIII", blob, off)
            if lflags != 0:
                fail(f"lex code {i}: flags != 0")
            key = pool_string(blob, pool_off, pool_size, key_off)
            if not key or any(c not in alphabet for c in key):
                fail(f"lex code {i}: invalid key")
            if prev_key is not None and prev_key >= key:
                fail(f"lex code {i}: keys not ascending")
            if first != next_lex or count == 0 or first + count > lex_entry_count:
                fail(f"lex code {i}: bad run")
            next_lex += count
            prev_key = key
        if next_lex != lex_entry_count:
            fail("lex code runs do not tile the lex entry table")
        for i in range(lex_entry_count):
            off = lex_entry_table_off + i * entry_size
            text_off, rank, text_len, ra, rb, wflags = struct.unpack_from(
                "<IIIIII", blob, off
            )
            if rank < 1 and rank != UNKNOWN_RANK:
                fail(f"lex entry {i}: bad rank")
            if wflags & ~SHAPE_FLAGS_MASK or ra != 0 or rb != 0:
                fail(f"lex entry {i}: reserved field set")
            if text_len < 2:
                fail(f"lex entry {i}: text too short")
            text = pool_string(blob, pool_off, pool_size, text_off)
            if len(text) != text_len or not valid_utf8(text):
                fail(f"lex entry {i}: text length/UTF-8 mismatch")

    return {
        "magic": magic.decode("ascii"),
        "version": version,
        "name": name.decode("utf-8"),
        "alphabet": alphabet.decode("ascii"),
        "entries": entry_count,
        "codes": code_count,
        "lex_entries": lex_entry_count,
        "lex_codes": lex_code_count,
        "pool_size": pool_size,
        "total_bytes": len(blob),
    }


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("file", type=Path, nargs="?", help="shape.dat to validate")
    parser.add_argument("--self-test", action="store_true",
                        help="build the sample dat in memory and validate it")
    args = parser.parse_args()

    if args.self_test:
        sys.path.insert(0, str(Path(__file__).with_name("mkdat-shape")))
        from make_sample_dat import build  # local fixture generator

        blob = build()
        if build() != blob:
            print("FAIL: sample dat is not deterministic", file=sys.stderr)
            return 1
        target = "<in-memory sample>"
    elif args.file:
        blob = args.file.read_bytes()
        target = str(args.file)
    else:
        parser.print_help()
        return 2

    try:
        summary = check(blob)
    except (ValueError, struct.error) as exc:
        print(f"FAIL {target}: {exc}", file=sys.stderr)
        return 1

    print(f"OK {target}")
    for key, value in summary.items():
        print(f"  {key}: {value}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
