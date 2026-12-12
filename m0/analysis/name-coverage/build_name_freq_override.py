#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""姓名生僻字「中间字频权重」方案 —— 目标字集 + 覆盖表 + 验证口径。

背景（现行引擎与构建链，均已核对源码）：
  mkdat.cpp:50        kLowPriorityRank = 1,000,000（无字频但字体可绘的低权重）
  mkdat.cpp:505       tier0 无字频字 → rank=1,000,000；tier1 无字频字 → 0xFFFFFFFF
  hanziDB.csv         真实字频 rank ≤ 9,900（mkdat.cpp:48 注释）
  pinyin_session.cpp  score = 1,000,000 - rank（越大越靠前；rank=1,000,000 → 0）
  排序                 同音节内 rank 升序（mkdat.cpp:541-550）

用户要求的中间权重：低于已有字频字、高于无字频字默认权重。
  => rank ∈ (9,900, 1,000,000)。本方案取 NAME_RANK = 500,000（score=500,000），
     严格位于真实字频字（score≥990,100）之后、无字频字（score=0）之前。

目标字集（"姓名生僻字但缺字频"）：
  A. vurls 站点公开登记用字中，当前 dat 入表但无真实字频的字（rank≥1,000,000 或 0xFFFFFFFF）
  B. GB 18030-2022 扩展 I 622 人口汉字中，当前 dat 入表但无真实字频的字
  排除：真实字频字（rank≤9,900，保持原权重）、未入表字（需先补字，另见待办）、
        PUA 私有码（不应进输入法码表）。

输出：
  name_freq_override.csv   可喂给 mkdat 新参数 --name-freq 的覆盖表（character,pinyin,name_rank）
  name_freq_plan.json      方案全文：字集、规则、逐字明细、验证向量
"""

from __future__ import annotations

import csv
import json
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
from evaluate import ROOT, K_UNKNOWN_RANK, load_pipa  # noqa: E402

NAME_RANK = 500_000
REAL_RANK_MAX = 9_900
LOW_PRIORITY_RANK = 1_000_000


def is_no_freq(rank: int) -> bool:
    """无字频 = 真实 rank 不存在（低优先级哨兵或未知哨兵）。"""
    return rank >= LOW_PRIORITY_RANK or rank == K_UNKNOWN_RANK


def load_chars_from_results(fname: str, setname: str) -> dict[str, dict]:
    d = json.loads((HERE / fname).read_text(encoding="utf-8"))
    return {r["char"]: r for r in d["sets"][setname]["rows"]}


def main() -> int:
    pipa = load_pipa()
    entries = pipa["entries"]

    vurls = load_chars_from_results("results_vurls.json", "VURLS_站点公开登记用字_正式CJK")
    exti = load_chars_from_results("results_alipay_gb18030.json", "GB18030_2022_人口汉字扩展I")
    zdata = load_chars_from_results("results_alipay_gb18030.json", "ALIPAY_Z字库正式码")

    # 补字表里的字虽然还没进 rospinyin.dat，但构建期会被 --extra-reading 注入，
    # 入表后同样「无字频」——必须一并纳入中间权重，否则补进去的字会沉到最低档。
    fill = {}
    fill_path = HERE / "fill_chars.csv"
    if fill_path.exists():
        for row in csv.DictReader(fill_path.open(encoding="utf-8")):
            fill[row["character"]] = row

    # 目标字集：三份真实姓名清单的并集，且当前入表、且无真实字频
    sources = {}
    for label, chars in (("vurls", vurls), ("gb18030-extI", exti), ("alipay-Z", zdata)):
        for ch in chars:
            sources.setdefault(ch, []).append(label)

    targets = {}
    skipped_in_table = skipped_has_freq = 0
    filled_targets = 0
    for ch, srcs in sources.items():
        cp = ord(ch)
        e = entries.get(cp)
        if e is None:
            f = fill.get(ch)
            if f is None:
                skipped_in_table += 1      # 仍未入表：无读音可补，不属本方案范围
                continue
            targets[ch] = {
                "char": ch,
                "cp": f"U+{cp:04X}",
                "pinyin": f["pinyin"].lower(),
                "old_rank": "newly_filled",
                "new_rank": NAME_RANK,
                "tier0": False,            # 扩展 I 不在随包字体 cmap 内
                "sources": srcs,
                "block": next((v["block"] for v in (vurls.get(ch), exti.get(ch), zdata.get(ch)) if v), ""),
            }
            filled_targets += 1
            continue
        if not is_no_freq(e["rank"]):
            skipped_has_freq += 1          # 已有字频：保持原权重
            continue
        targets[ch] = {
            "char": ch,
            "cp": f"U+{cp:04X}",
            "pinyin": e["pinyin"],
            "old_rank": e["rank"],
            "new_rank": NAME_RANK,
            "tier0": e["tier0"],
            "sources": srcs,
            "block": next((v["block"] for v in (vurls.get(ch), exti.get(ch), zdata.get(ch)) if v), ""),
        }

    # 覆盖表 CSV（character,pinyin,name_rank）——mkdat 新参数 --name-freq 的输入
    out_csv = HERE / "name_freq_override.csv"
    with out_csv.open("w", encoding="utf-8", newline="") as f:
        w = csv.writer(f)
        w.writerow(["character", "pinyin", "name_rank"])
        for ch in sorted(targets, key=ord):
            t = targets[ch]
            w.writerow([ch, t["pinyin"], NAME_RANK])

    # 验证向量：取三个档位各一个代表字
    def pick(pred):
        return next((t for t in targets.values() if pred(t)), None)
    verify = {
        "name_rank": NAME_RANK,
        "score_math": {
            "real_freq_best": 1_000_000 - 1,
            "real_freq_worst": 1_000_000 - REAL_RANK_MAX,
            "name_freq": 1_000_000 - NAME_RANK,
            "no_freq": 0,
        },
        "expected_order": "真实字频字(score 990100..999999) > 姓名生僻字(500000) > 无字频字(0)",
        "sample_targets": sorted(targets.values(), key=lambda t: t["cp"])[:12],
    }

    out = {
        "rule": {
            "real_rank_max": REAL_RANK_MAX,
            "low_priority_rank": LOW_PRIORITY_RANK,
            "name_rank": NAME_RANK,
            "score_formula": "score = 1000000 - rank (higher wins)",
            "invariant": "9900 < NAME_RANK < 1000000 => 990100 > 500000 > 0",
        },
        "scope": {
            "vurls_chars": len(vurls),
            "gb18030_extI_chars": len(exti),
            "alipay_z_chars": len(zdata),
            "union_chars": len(sources),
            "target_count": len(targets),
            "newly_filled_targets": filled_targets,
            "skipped_not_in_table": skipped_in_table,
            "skipped_already_ranked": skipped_has_freq,
        },
        "verify": verify,
        "targets": targets,
    }
    (HERE / "name_freq_plan.json").write_text(
        json.dumps(out, ensure_ascii=False, indent=2), encoding="utf-8")

    print("=== 姓名生僻字中间权重方案 ===")
    print(f"目标字集：vurls {len(vurls)} + GB18030-ExtI {len(exti)} + 支付宝Z {len(zdata)} "
          f"= 并集 {len(sources)} 字")
    print(f"  入表且无字频 → 目标 {len(targets)} 字")
    print(f"  未入表（先补字，另办）{skipped_in_table} 字；已有字频（保持原权重）{skipped_has_freq} 字")
    print(f"中间权重 rank={NAME_RANK} → score={1_000_000 - NAME_RANK}")
    print(f"排序不变式：{out['rule']['invariant']}")
    print(f"覆盖表：{out_csv.relative_to(ROOT)}（{len(targets)} 行）")
    from collections import Counter
    print("来源标签：", dict(Counter(s for t in targets.values() for s in t["sources"])))
    print("分块：", dict(Counter(t["block"] for t in targets.values())))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
