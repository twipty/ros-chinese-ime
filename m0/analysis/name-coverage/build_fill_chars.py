#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""姓名生僻字补字数据 —— 从三处可靠音源生成可注入的读音表。

问题：Unihan 18.0 中 CJK 扩展 I 622 字仅 99 个有 kMandarin，523 个无读音，
      mkdat.cpp 只收有 kMandarin 的字 → 枇杷对 GB18030 人口汉字覆盖仅 15.9%。
方案：四个读音源合并（优先级从高到低） ——
  1) 支付宝 Z-RareCharacterSolution z_data.csv 的 PINYIN（188 正式码字）；
  2) name.vurls.cn 首页真实个案中站长逐字回复的拼音（case_details）；
  3) 汉典网 zdic.net 查询（zdic_pinyin.csv，含声调）—— 专门补 Unihan 无 kMandarin 的字；
  4) 汉典「源字链」两跳回读（two_hop_result.json）—— 户政字多为类推简化字，
     其繁体源字（扩展 A/B 的老字）在汉典有音，读音沿链回传（如 𮷖→䡄→轨 guǐ）。
  合并后取未入表、非 PUA、有读音的字 → 生成补字读音表。

读音格式：pinyin=大写无声调（兼容既有 mkdat 约定）；追加 pinyin_tone（带调）
  与 pinyin_numeric（canonical 数字调，置于音节末尾）保留声调信息。

输出：
  fill_chars.csv   可喂给 mkdat 新参数 --extra-reading 的补字表
  fill_chars_plan.json  逐字明细 + 来源 + 验证口径
"""

from __future__ import annotations

import csv
import json
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
from evaluate import ROOT, load_pipa  # noqa: E402
from evaluate_alipay_gb18030 import load_z  # noqa: E402
from parse_zdic_cache import numeric, plain  # noqa: E402


def main() -> int:
    pipa = load_pipa()
    z, _pua, _ = load_z()
    # 读音源 1：支付宝 Z 字库 PINYIN
    # value = (pinyin大写无声调, source, pinyin_tone带调, pinyin_numeric数字调)
    readings = {c: (d["pinyin_z"].upper(), "alipay-z_data.csv PINYIN", "", "")
                for c, d in z.items() if d["pinyin_z"]}

    # 读音源 2：vurls 首页真实个案，站长逐字回复的拼音
    vurls = json.loads((HERE / "results_vurls.json").read_text(encoding="utf-8"))
    vurls_added = 0
    for ch, case in vurls.get("case_details", {}).items():
        py = case.get("pinyin", "").strip()
        if not py:
            continue
        if ch not in readings:            # 不覆盖支付宝读音（MI/ming 分歧另案复核）
            readings[ch] = (py.upper(), "vurls 站长回复 pinyin", "", "")

    # 读音源 3：汉典网查询（专补 Unihan 无 kMandarin 的扩展 I 字）
    zdic_added = 0
    zdic_path = HERE / "zdic_pinyin.csv"
    if zdic_path.exists():
        for row in csv.DictReader(zdic_path.open(encoding="utf-8")):
            if row["status"] != "ok":
                continue
            ch = row["character"]
            if ch in readings:            # 高优先级音源已覆盖，不覆盖
                continue
            py_plain = row["pinyin_plain"].upper()
            src = "zdic.net 汉典 (" + row["method"] + ")"
            readings[ch] = (py_plain, src, row["pinyin_tone"], row["pinyin_numeric"])

    # 读音源 4：汉典「源字链」两跳回读（专补源字线索能落地、但页面本身无音的字）
    hop_added = 0
    hop_path = HERE / "two_hop_result.json"
    if hop_path.exists():
        for row in json.loads(hop_path.read_text(encoding="utf-8"))["rows"]:
            ch = row["char"]
            py_tone = row["pinyin"].strip()
            if not py_tone or ch in readings:   # 高优先级音源已覆盖，不覆盖
                continue
            readings[ch] = (plain(py_tone).upper(),
                            "zdic.net 源字链 (" + row["trail"] + ")",
                            py_tone, numeric(py_tone))
            hop_added += 1

    fill = {}
    hop_filled = 0
    for ch, rec in readings.items():
        py, src, py_tone, py_num = rec
        cp = ord(ch)
        if 0xE000 <= cp <= 0xF8FF:
            continue                      # PUA 不入正规码表
        if cp in pipa["entries"]:
            continue                      # 已入表无需补
        entry = {
            "char": ch, "cp": f"U+{cp:04X}", "pinyin": py, "source": src,
            "pinyin_tone": py_tone, "pinyin_numeric": py_num,
        }
        if ch in z:
            entry["z_char_id"] = z[ch]["char_id"]
        fill[ch] = entry
        if src.startswith("vurls"):
            vurls_added += 1
        elif src.startswith("zdic.net 源字链"):
            hop_filled += 1
        elif src.startswith("zdic"):
            zdic_added += 1

    out_csv = HERE / "fill_chars.csv"
    with out_csv.open("w", encoding="utf-8", newline="") as f:
        w = csv.writer(f)
        w.writerow(["character", "pinyin", "pinyin_tone", "pinyin_numeric", "source"])
        for ch in sorted(fill, key=ord):
            t = fill[ch]
            w.writerow([ch, t["pinyin"], t["pinyin_tone"], t["pinyin_numeric"], t["source"]])

    plan = {
        "problem": "Unihan 18.0: Ext-I 622 chars, only 99 have kMandarin; mkdat drops the other 523",
        "sources": [
            "https://github.com/alipay/Z-RareCharacterSolution z_data.csv PINYIN",
            "https://name.vurls.cn/ 首页真实个案 case_details[].pinyin (站长回复)",
            "https://www.zdic.net/hans/<char> 汉典查询（robots允许/hans/；含声调）",
            "汉典「源字链」两跳回读：⿰金𧯜/同「X」线索 → 繁体源字 → 老字读音",
        ],
        "note": "PUA chars excluded; chars already in rospinyin.dat excluded; "
                "priority alipay > vurls > zdic直接 > zdic源字链 on conflict (MI/ming separately reviewed); "
                "zdic source-analogy readings need spot check",
        "count": len(fill),
        "vurls_sourced": vurls_added,
        "zdic_sourced": zdic_added,
        "zdic_source_chain_sourced": hop_filled,
        "chars": fill,
        "verify": {
            "before": "these chars absent from rospinyin.dat (lookup fails)",
            "after": "lookup succeeds with the given pinyin; rank=NAME_RANK(500000)",
        },
    }
    (HERE / "fill_chars_plan.json").write_text(
        json.dumps(plan, ensure_ascii=False, indent=2), encoding="utf-8")

    print(f"补字表：{len(fill)} 字（vurls 补充 {vurls_added}，汉典直接 {zdic_added}，"
          f"汉典源字链 {hop_filled}）→ {out_csv.relative_to(ROOT)}")
    for ch in sorted(fill, key=ord):
        t = fill[ch]
        tag = ("V" if t["source"].startswith("vurls")
               else "C" if "源字链" in t["source"]
               else "H" if t["source"].startswith("zdic") else "A")
        tone = ("/" + t["pinyin_tone"]) if t["pinyin_tone"] else ""
        print(f"  [{tag}]{ch} {t['cp']:>8s} {t['pinyin']}{tone}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
