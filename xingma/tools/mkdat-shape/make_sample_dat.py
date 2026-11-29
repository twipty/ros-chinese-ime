#!/usr/bin/env python3
"""Build a deterministic, self-invented shape.dat v2 sample for tests.

No real code table data is embedded: codes are fake ("a", "ab", ...), texts
are ASCII placeholders ("T1", "T2", ...). This complies with the repository
rule that xingma test fixtures must be self-invented, never real table slices.

The output is byte-identical across runs: no timestamps, no random ordering,
no hash seeds. It can also emit negative variants (bad magic/version) so the
C++ loader's rejection paths are exercised without hand-crafting hex dumps.

Layout (all little-endian, 32-bit fields):
    Header 80B | Entry*N 24B | Code*M 16B
    | LexEntry*W 24B | LexCode*V 16B | NUL-terminated UTF-8 pool
"""

import argparse
import struct
from pathlib import Path

MAGIC = b"ROSSHDAT"
VERSION = 2
HEADER_SIZE = 80
ENTRY_SIZE = 24
CODE_SIZE = 16
UNKNOWN_RANK = 0xFFFFFFFF

FLAG_TIER = 0x2
FLAG_COMPOSITION_ONLY = 0x1

# Self-invented fixture: three single-char codes, one word code.
# (code, text, rank, flags, entry_type)
SINGLE_ENTRIES = [
    ("a", "T1", 1, 0, 0),             # visible, ranked
    ("ab", "T2", 2, FLAG_TIER, 0),    # needs extra font
    ("abc", "T3", 3, 0, 0),           # visible, ranked
]
# Word entry: two codepoints worth of text, word code "abcd".
WORD_ENTRIES = [
    ("abcd", "T1T2", 1, 0),
]
ALPHABET = "abcd"
NAME = "SampleShape"
MAX_CODE_LEN = 4
AUTO_COMMIT = 0


def _utf8(s: str) -> bytes:
    return s.encode("utf-8")


def build(flip_magic: bool = False, bad_version: bool = False) -> bytes:
    pool = bytearray()
    pool_offsets = {}

    def pool_add(raw: bytes) -> int:
        off = len(pool)
        pool.extend(raw)
        pool.append(0)
        return off

    name_off = pool_add(_utf8(NAME))
    alphabet_off = pool_add(_utf8(ALPHABET))

    # Single-char table: entries in code order, each code owns one entry.
    entry_records = []
    code_records = []
    first_entry = 0
    for code, text, rank, flags, etype in SINGLE_ENTRIES:
        text_bytes = _utf8(text)
        text_off = pool_add(text_bytes)
        entry_records.append(
            struct.pack("<IIIIII", text_off, rank, len(text_bytes), etype, 0, flags)
        )
        code_off = pool_add(_utf8(code))
        code_records.append((code, struct.pack("<IIII", code_off, first_entry, 1, 0)))
        first_entry += 1
    entry_count = len(entry_records)
    code_count = len(code_records)

    # Word table (shape first release does not use it, but the loader must
    # validate a declared one, so the fixture declares it).
    lex_entry_records = []
    lex_code_records = []
    lex_first = 0
    for code, text, rank, flags in WORD_ENTRIES:
        text_bytes = _utf8(text)
        text_off = pool_add(text_bytes)
        lex_entry_records.append(
            struct.pack("<IIIIII", text_off, rank, len(text_bytes), 0, 0, flags)
        )
        key_off = pool_add(_utf8(code))
        lex_code_records.append(
            struct.pack("<IIII", key_off, lex_first, 1, 0)
        )
        lex_first += 1
    lex_entry_count = len(lex_entry_records)
    lex_code_count = len(lex_code_records)

    entry_table_off = HEADER_SIZE
    code_table_off = entry_table_off + entry_count * ENTRY_SIZE
    lex_entry_table_off = code_table_off + code_count * CODE_SIZE
    lex_code_table_off = lex_entry_table_off + lex_entry_count * ENTRY_SIZE
    pool_off = lex_code_table_off + lex_code_count * CODE_SIZE

    magic = b"ROSPYDAT" if flip_magic else MAGIC
    version = 1 if bad_version else VERSION
    header = struct.pack(
        "<8s" + "I" * 17 + "BB2s",
        magic,
        version,
        0,                     # flags
        entry_count,
        code_count,
        lex_entry_count,
        lex_code_count,
        entry_table_off,
        code_table_off,
        lex_entry_table_off,
        lex_code_table_off,
        pool_off,
        len(pool),
        name_off,
        alphabet_off,
        0,                     # source_off
        ENTRY_SIZE,
        CODE_SIZE,
        MAX_CODE_LEN,
        AUTO_COMMIT,
        b"\x00\x00",           # reserved
    )
    assert len(header) == HEADER_SIZE, f"header is {len(header)}B, expected 80B"

    blob = bytearray(header)
    for rec in entry_records:
        blob.extend(rec)
    for _, rec in sorted(code_records, key=lambda item: item[0]):
        blob.extend(rec)
    for rec in lex_entry_records:
        blob.extend(rec)
    for rec in lex_code_records:
        blob.extend(rec)
    blob.extend(pool)
    return bytes(blob)


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--out", type=Path, required=True, help="output .dat path")
    parser.add_argument("--flip-magic", action="store_true",
                        help="emit pinyin magic (negative fixture)")
    parser.add_argument("--bad-version", action="store_true",
                        help="emit version 1 (negative fixture)")
    args = parser.parse_args()

    data = build(flip_magic=args.flip_magic, bad_version=args.bad_version)
    args.out.parent.mkdir(parents=True, exist_ok=True)
    args.out.write_bytes(data)
    print(f"wrote {args.out} ({len(data)} bytes)")


if __name__ == "__main__":
    main()
