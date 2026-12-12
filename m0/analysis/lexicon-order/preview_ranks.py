#!/usr/bin/env python3
"""Preview the word-frequency re-ranking before any dat is rebuilt.

Reads the shipped rospinyin-lexicon.dat directly and computes wordfreq's zipf
values on the fly, so the script is self-contained: no intermediate dumps to
keep in git. Pure analysis — touches no shipped asset.

Requirements: a local copy of the lexicon dat (default
`m0/vm/repack/rospinyin-lexicon.dat`) plus `pip install wordfreq jieba`.

Usage:  python m0/analysis/lexicon-order/preview_ranks.py [--dat PATH]
"""
from __future__ import annotations

import argparse
import struct
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[2]
DEFAULT_DAT = ROOT / "m0/vm/repack/rospinyin-lexicon.dat"

# Three-tier scheme proposed in round 14 S1:
#   override (weights.txt) : 1..N                              -> always first
#   tier A  (zipf hit)     : 1000 + (8000 - round(zipf * 1000)) -> 2440..8990
#   tier B  (no frequency) : 100000 + file order                -> keeps today's
#                                                                 relative order
TOP_MILLI = 8000
TIER_A_BASE = 1000
TIER_B_BASE = 100_000

PROBES = [
    "fei1chang2", "fei2chang2", "gong1yuan2", "gong1yuan4",
    "shu1fu5", "shu1fu4", "yin1yue4", "yin3yue1e",
    "ci2zu2", "ci2zu3", "ji4suan4ji1", "ni3hao3",
    "zhong1guo2", "wo3men5", "peng2you5", "zao3shang4",
    "xian4zai4", "ke3yi3", "shi2jian1", "dian4hua4",
]
MERGED = ["feichang", "gongyuan", "shufu", "yinyue", "cizu",
          "zaoshang", "xianzai", "keyi", "shijian", "dianhua"]


def load_weights() -> dict[str, int]:
    table: dict[str, int] = {}
    path = ROOT / "tools/mklex/data/weights.txt"
    for line in path.read_text(encoding="utf-8").splitlines():
        line = line.strip()
        if not line or line.startswith("#"):
            continue
        word, rank = line.split("\t", 1)
        table[word] = int(rank)
    return table


def read_dat(path: Path) -> tuple[dict[str, list[tuple[str, int]]], int]:
    """Return key -> [(word, current rank)] in dat order, plus word count."""
    blob = path.read_bytes()
    if blob[:8] != b"ROSPYDAT":
        raise SystemExit(f"{path}: not a ROSPYDAT file")
    header = struct.unpack_from("<17I", blob, 8)
    count, key_count = header[4], header[5]
    entry_off, code_off = header[6], header[9]
    pool_off, entry_size, code_size = header[10], header[15], header[16]

    def pool(off: int) -> str:
        end = blob.index(b"\0", pool_off + off)
        return blob[pool_off + off:end].decode("utf-8")

    words: list[tuple[str, int]] = []
    for i in range(count):
        text_off, rank, _syl, _ro, _alt, _fl = struct.unpack_from(
            "<6I", blob, entry_off + i * entry_size)
        words.append((pool(text_off), rank))

    by_key: dict[str, list[tuple[str, int]]] = {}
    for i in range(key_count):
        key_off, first, cnt, _ = struct.unpack_from(
            "<4I", blob, code_off + i * code_size)
        by_key[pool(key_off)] = [words[first + j] for j in range(cnt)]
    return by_key, count


def main() -> None:
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("--dat", type=Path, default=DEFAULT_DAT)
    args = ap.parse_args()

    from wordfreq import zipf_frequency

    by_key, count = read_dat(args.dat)
    weights = load_weights()

    def milli(word: str) -> int:
        return int(round(zipf_frequency(word, "zh") * 1000))

    # Materialise (word, old_rank, new_rank) once per entry; walking the dat in
    # entry order reproduces the CC-CEDICT first-seen order that tier B uses.
    order = 0
    ranked: dict[str, list[tuple[str, int, int]]] = {}
    for key, items in by_key.items():
        bucket = []
        for word, old in items:
            if word in weights:
                new = weights[word]
            else:
                value = milli(word)
                new = (TIER_A_BASE + (TOP_MILLI - min(value, TOP_MILLI))
                       if value > 0 else TIER_B_BASE + order)
            bucket.append((word, old, new))
            order += 1
        ranked[key] = bucket

    print("=== 单键（同调同 key）===")
    for key in PROBES:
        items = ranked.get(key, [])
        if not items:
            print(f"{key:14} (词库无此键)")
            continue
        by_old = sorted(items, key=lambda e: (e[1], e[0]))
        by_new = sorted(items, key=lambda e: (e[2], e[0]))
        old3 = [f"{w}({o})" for w, o, _n in by_old[:3]]
        new3 = [f"{w}({n})" for w, _o, n in by_new[:3]]
        mark = "" if [w for w, _, _ in by_old[:3]] == [w for w, _, _ in by_new[:3]] else "  <-- 变"
        print(f"{key:14} 旧: {' / '.join(old3):40} 新: {' / '.join(new3)}{mark}")

    # The runtime merges every tone variant of one syllable key, so the
    # user-visible order is the cross-key rank merge, not the per-key order.
    stripped: dict[str, list[tuple[str, int, int]]] = {}
    for key, items in ranked.items():
        bare = "".join(ch for ch in key if not ch.isdigit())
        stripped.setdefault(bare, []).extend(items)

    print("\n=== 跨调合并（用户实际看到的候选序列）===")
    for bare in MERGED:
        items = stripped.get(bare, [])
        if not items:
            print(f"{bare:10} (词库无此键)")
            continue
        old3 = [w for w, _o, _n in sorted(items, key=lambda e: (e[1], e[0]))[:3]]
        new3 = [w for w, _o, _n in sorted(items, key=lambda e: (e[2], e[0]))[:3]]
        mark = "" if new3 == old3 else "  <-- 变"
        print(f"{bare:10} 旧: {' / '.join(old3):30} 新: {' / '.join(new3)}{mark}")

    tier_b = sum(1 for items in ranked.values()
                 for _w, _o, n in items if n >= TIER_B_BASE)
    print(f"\n词条 {count} | tier B（无词频）{tier_b} | tier A + 豁免 {count - tier_b}")


if __name__ == "__main__":
    main()
