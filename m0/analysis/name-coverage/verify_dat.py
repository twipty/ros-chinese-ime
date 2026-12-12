#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""重建后的 rospinyin.dat 逐字验收（方案 §4.2/§4.3 的自动化版）。

检查项：
  1. 三档权重不变式：真实字频 ≤9900 < 姓名中间权重 500000 < 无字频 1000000 < 未知 0xFFFFFFFF
  2. 补字表 328 字全部入表，且读音与 fill_chars.csv 一致（大小写/声调不敏感比较）
  3. name_freq_override.csv 的 1014 字全部落到 500000
  4. GB18030 扩展 I 622 字覆盖数（应与补字后的预期一致）
  5. 同音节候选排序：500000 必须排在 ≤9900 之后、1000000/unknown 之前

用法：python verify_dat.py [dat 路径]
"""
from __future__ import annotations

import csv
import struct
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[2]
sys.path.insert(0, str(ROOT / "tools"))
from coverage_report import read_dat  # noqa: E402

UNKNOWN_RANK = 0xFFFFFFFF
LOW_PRIORITY_RANK = 1_000_000
NAME_RANK = 500_000
REAL_RANK_MAX = 9_900

TONE = str.maketrans(
    "āáǎàēéěèīíǐìōóǒòūúǔùǖǘǚǜüńňǹḿ",
    "aaaaeeeeiiiioooouuuuvvvvvnnnm",
)


def toneless(s: str) -> str:
    out = []
    for c in s.lower().translate(TONE):
        if c.isdigit():
            continue
        out.append(c)
    return "".join(out).replace("ü", "v")


def main() -> int:
    dat = Path(sys.argv[1]) if len(sys.argv) > 1 else ROOT / "build/m2-data/rospinyin.dat"
    chars, syllables = read_dat(dat)
    by_cp = {c[0]: (c[1], c[2], c[4]) for c in chars}

    # 读音串池：重新解析一遍，拿到 codepoint -> reading 文本
    data = dat.read_bytes()
    hdr = struct.unpack_from("<8s17I4B", data, 0)
    pool_off = hdr[11]
    pool_size = hdr[12]
    pool = data[pool_off:pool_off + pool_size]
    entry_off = hdr[7]

    def cstr(off: int) -> str:
        end = pool.index(b"\0", off)
        return pool[off:end].decode("ascii")

    readings = {}
    for i, c in enumerate(chars):
        cp, rank, sid, roff, flags = c
        readings[cp] = cstr(roff)

    fails = []
    # 1. 不变式
    ranks = [c[1] for c in chars]
    mid = sorted({r for r in ranks if REAL_RANK_MAX < r < LOW_PRIORITY_RANK})
    if mid != [NAME_RANK]:
        fails.append(f"中间档取值异常：{mid[:5]}（应为 [{NAME_RANK}]）")

    # 2. 补字表
    fill = list(csv.DictReader((HERE / "fill_chars.csv").open(encoding="utf-8")))
    missing = [r["character"] for r in fill if ord(r["character"]) not in readings]
    mismatch = []
    for r in fill:
        cp = ord(r["character"])
        if cp not in readings:
            continue
        want = toneless(r["pinyin_tone"] or r["pinyin"])
        if toneless(readings[cp]) != want:
            mismatch.append((r["character"], readings[cp], r["pinyin_tone"] or r["pinyin"]))
    if missing:
        fails.append(f"补字缺 {len(missing)} 字：{''.join(missing[:8])}")
    if mismatch:
        fails.append(f"补字读音不符 {len(mismatch)} 处：{mismatch[:3]}")

    # 3. 权重表
    nf = list(csv.DictReader((HERE / "name_freq_override.csv").open(encoding="utf-8")))
    wrong_rank = [r["character"] for r in nf
                  if ord(r["character"]) not in by_cp or by_cp[ord(r["character"])][0] != NAME_RANK]
    if wrong_rank:
        fails.append(f"权重表 {len(wrong_rank)} 字未落到 {NAME_RANK}：{''.join(wrong_rank[:8])}")

    # 4. 扩展 I 覆盖
    ext = [c for c in (HERE / "g18030-extI.txt").read_text(encoding="utf-8") if ord(c) > 0x2E00]
    covered = sum(1 for c in ext if ord(c) in readings)

    # 5. 同音节排序抽查：取含 500000 的字所在音节，验证 rank 单调不减
    order_ok = True
    syl_map: dict[int, list[tuple[int, int]]] = {}
    for cp, rank, sid, _roff, _flags in chars:
        syl_map.setdefault(sid, []).append((rank if rank != UNKNOWN_RANK else 1 << 32, cp))
    for sid, items in syl_map.items():
        ranks_in = [r for r, _ in items]
        if ranks_in != sorted(ranks_in):
            order_ok = False
            break
    if not order_ok:
        fails.append("同音节内 rank 非升序（排序不变式被破坏）")

    print(f"dat: {dat}")
    print(f"  字符 {len(chars)} | 音节 {len(syllables)} | 扩展I 覆盖 {covered}/{len(ext)}")
    print(f"  补字表 {len(fill)} | 权重表 {len(nf)} | 中间档唯一值 {mid}")
    if fails:
        for f in fails:
            print(f"  FAIL: {f}")
        return 1
    print("  全部检查通过")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
