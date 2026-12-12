#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""支付宝 Z-RareCharacterSolution 字表 + GB 18030-2022 人口汉字 —— 增量覆盖分析。

数据源：
  alipay z_data.csv    demo/server/src/main/resources/static/z_data.csv（gh-proxy 下载）
                       195 个 char_id，含 PUA / UNICODE / PINYIN / SPLIT / TRADITIONAL 五类行
  GB 18030-2022        《第1号修改单》622 个「公安人口信息专用字库补充汉字」
                        = CJK 扩展 I (U+2EBF0..U+2EE5D)，用 Python unicodedata 15.1 提取
                        （unidata_version=15.1.0 已验证）

复用 evaluate.py 的覆盖判定。输出 stdout + results_alipay_gb18030.json。
"""

from __future__ import annotations

import csv
import json
import re
import sys
import unicodedata as ud
from collections import Counter, defaultdict
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
from evaluate import ROOT, block_of, coverage, in_gb2312, load_pipa, load_rubus  # noqa: E402

ZCSV = HERE / "demo_server_src_main_resources_static_z_data.csv"

# ---------------------------------------------------------------- 解析 z_data

def load_z():
    rows = list(csv.DictReader(ZCSV.open(encoding="utf-8-sig")))
    by_id = defaultdict(dict)
    for r in rows:
        cid = r["char_id"].strip()
        if not cid:
            continue
        by_id[cid][r["encode_type"]] = r
    chars = {}  # formal char -> record
    pua_map = {}  # PUA codepoint -> formal
    for cid, types in by_id.items():
        u = types.get("UNICODE")
        if not u or not u["code"]:
            continue
        formal = u["code"]
        if len(formal) != 1:
            continue
        py = types.get("PINYIN", {}).get("code", "").strip()
        split = types.get("SPLIT", {}).get("code", "").strip()
        trad = types.get("TRADITIONAL", {}).get("code", "").strip()
        pua = types.get("PUA", {}).get("code", "").strip()
        chars[formal] = {
            "char_id": cid, "cp": f"U+{ord(formal):04X}", "block": block_of(ord(formal)),
            "pinyin_z": py, "split": split, "traditional": trad,
            "pua_raw": pua, "ncr": u.get("ncr_code", ""),
        }
        if pua and len(pua) == 1:
            pua_map[ord(pua)] = formal
    return chars, pua_map, by_id


# ---------------------------------------------------------------- GB 18030 扩展 I

def load_ext_i():
    out = []
    for cp in range(0x2EBF0, 0x2EE60):
        ch = chr(cp)
        if ud.name(ch, "?") != "?":
            out.append(ch)
    return out


def main() -> int:
    pipa = load_pipa()
    r86 = load_rubus("RosXingMa-Pack-Shape86-v1.0.0")
    r98 = load_rubus("RosXingMa-Pack-Shape98-v1.0.0")

    zchars, pua_map, _ = load_z()
    ext_i = load_ext_i()

    # 与既有清单交叉
    vurls = json.loads((HERE / "results_vurls.json").read_text(encoding="utf-8"))
    vurls_set = set(r["char"] for r in
                    vurls["sets"]["VURLS_站点公开登记用字_正式CJK"]["rows"])
    media = set()
    eval_res = json.loads((HERE / "results.json").read_text(encoding="utf-8"))
    for name in ("MEDIA_媒体实证姓名冷僻字", "CORE_媒体实证真冷僻非GB2312"):
        media |= set(r["char"] for r in eval_res["sets"][name]["rows"])
    l3 = set(eval_res["sets"]["L3_通用规范三级字"]["rows"][i]["char"]
             for i in range(len(eval_res["sets"]["L3_通用规范三级字"]["rows"])))

    zset = set(zchars)
    iset = set(ext_i)

    sets = {
        "ALIPAY_Z字库正式码": zset,
        "GB18030_2022_人口汉字扩展I": iset,
        "ALIPAY_Z_不在vurls清单的增量": zset - vurls_set,
        "GB18030_扩展I_不在vurls清单的增量": iset - vurls_set,
        "Z与GB18030交集": zset & iset,
    }
    out = {
        "source": {
            "alipay_repo": "https://github.com/alipay/Z-RareCharacterSolution",
            "alipay_z_data": "demo/server/src/main/resources/static/z_data.csv",
            "z_char_ids": len(set(r["char_id"] for r in csv.DictReader(ZCSV.open(encoding="utf-8-sig")) if r["char_id"].strip())),
            "z_formal_chars": len(zset),
            "z_pua_mappings": len(pua_map),
            "gb18030_amd1": "GB 18030-2022 第1号修改单，622 公安人口信息补充汉字 = CJK 扩展I",
            "gb18030_ext_i_chars": len(iset),
            "unicodedata_version": ud.unidata_version,
        },
        "pua_to_formal": {f"U+{k:04X}": {"formal": v, "cp": f"U+{ord(v):04X}"}
                          for k, v in sorted(pua_map.items())},
        "z_details": zchars,
        "cross": {
            "z_in_vurls": len(zset & vurls_set),
            "z_in_media": len(zset & media),
            "z_in_l3": len(zset & l3),
            "extI_in_media": len(iset & media),
            "extI_in_l3": len(iset & l3),
        },
        "sets": {name: coverage(chars, pipa, r86, r98) for name, chars in sets.items()},
    }
    (HERE / "results_alipay_gb18030.json").write_text(
        json.dumps(out, ensure_ascii=False, indent=2), encoding="utf-8")

    print("=== 支付宝 Z 字库 + GB 18030-2022 人口汉字 ===")
    s = out["source"]
    print(f"Z字库: {s['z_char_ids']} char_id / {s['z_formal_chars']} 正式码 / {s['z_pua_mappings']} PUA映射")
    print(f"GB18030 扩展I: {s['gb18030_ext_i_chars']} 字 (Unicode {s['unicodedata_version']})\n")
    print("交叉：" + str(out["cross"]))
    print("\n各集合覆盖：")
    for name, res in out["sets"].items():
        q = res["summary"]
        p = q["pct"]
        print(f"  {name:<36s} n={q['n']:4d} 枇杷全 {p['pipa_in_table']:5.1f}% "
              f"枇杷快 {p['pipa_tier0']:5.1f}% 86 {p['r86']:5.1f}% 98 {p['r98']:5.1f}% "
              f"三表无 {q['none']:3d}")
    # 三表皆无的具体字（最需要补的）
    for name in ("ALIPAY_Z字库正式码", "GB18030_2022_人口汉字扩展I",
                 "ALIPAY_Z_不在vurls清单的增量"):
        rows = out["sets"][name]["rows"]
        miss = [r for r in rows if not (r["pipa"] or r["r86"] or r["r98"])]
        print(f"\n{name} 三表皆无 {len(miss)} 字: {''.join(r['char'] for r in miss[:60])}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
