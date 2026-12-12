#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""姓名生僻字处理平台 (name.vurls.cn) 公开清单 —— 两款输入法覆盖复核。

数据源（只读，2026-12-11 抓取）：
  vulros-page1.html  /ui/names/name/list/ 首页 HTML（含 10 条真实登记个案、
                      meta keywords 中 1043 个单字符条目：691 个正式 CJK + 352 个 PUA）。
  站点共 474 条 / 48 页，但翻页需精确匹配脱敏手机号，机器无法遍历；
  故以站点首页 meta keywords 作为「站点公开登记用字」的可复现代理清单。

复用 evaluate.py 的三表载入与覆盖判定；新增：
  - PUA 字符单列（U+E000–U+F8FF 私有区，身份证/人口库用字，正常输入法不可能收录）
  - 10 条实例个案的逐字码点（站长回复中给出的正式码）
  - 「正式码 vs 站点 PUA 码」双码对照

输出：stdout 摘要 + results_vurls.json。
"""

from __future__ import annotations

import html
import json
import re
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
from evaluate import (  # noqa: E402
    ROOT, block_of, coverage, in_gb2312, load_pipa, load_rubus,
)

# ---------------------------------------------------------------- 站点清单解析

PAGE = (HERE / "vulros-page1.html").read_text(encoding="utf-8")
KW_RAW = html.unescape(re.search(r'<meta name="keywords" content="([^"]*)"', PAGE).group(1))
KW_PARTS = [p.strip() for p in KW_RAW.split(",")]
KW_SINGLE = [p for p in KW_PARTS if len(p) == 1]

# 站点 meta keywords 里的单字符条目，按 Unicode 区分为 PUA 与正式 CJK
PUA_CHARS = [c for c in KW_SINGLE if 0xE000 <= ord(c) <= 0xF8FF]
SITE_CHARS = [c for c in KW_SINGLE if c not in PUA_CHARS]
# 首屏可见的 10 条真实登记个案（站长回复中的正式码点）
CASE_CHARS = {
    "𲋎": ("U+322CE", "扩展H", "hong", "浙江·厷", "PUA U+F4F0"),
    "𮷶": ("U+2EDF6", "扩展I", "chai", "福建·蔡", "PUA U+E3F8"),
    "𠦄": ("U+20984", "扩展B", "hui", "中国台湾·陈", "同卉"),
    "𧶘": ("U+27D98", "扩展B", "lai", "中国香港·赵", "台胞证全角问号"),
    "𬎆": ("U+2C386", "扩展F", "ying", "云南·张", "PUA U+E362"),
    "𤳉": ("U+24CC9", "扩展B", "han", "中国香港·余", "台胞证全角问号"),
    "𰞔": ("U+30794", "扩展G", "ming", "广东·陈", "PUA U+F4FF"),
    "𨤍": ("U+2890D", "扩展B", "ling", "中国香港·王", "PUA U+EEFA"),
}


def pua_rows(pipa, r86, r98):
    """PUA 字符对三表的覆盖（预期全 0，作为对照说明）。"""
    rows = []
    for ch in sorted(set(PUA_CHARS), key=ord):
        cp = ord(ch)
        rows.append({
            "char": ch, "cp": f"U+{cp:04X}", "block": "PUA私有区",
            "pipa": cp in pipa["entries"],
            "r86": cp in r86["singles"],
            "r98": cp in r98["singles"],
        })
    return rows


def main() -> int:
    pipa = load_pipa()
    r86 = load_rubus("RosXingMa-Pack-Shape86-v1.0.0")
    r98 = load_rubus("RosXingMa-Pack-Shape98-v1.0.0")

    sets = {
        "VURLS_站点公开登记用字_正式CJK": set(SITE_CHARS),
        "VURLS_首页10条实例个案": set(CASE_CHARS),
        "VURLS_站点公开登记用字_仅PUA": set(PUA_CHARS),
        "VURLS_非GB2312真冷僻": {c for c in SITE_CHARS if not in_gb2312(c)},
    }

    out = {
        "source": {
            "url": "https://name.vurls.cn/ui/names/name/list/",
            "page_html": str((HERE / "vulros-page1.html").relative_to(ROOT)),
            "site_total_records": 474,
            "site_total_pages": 48,
            "crawl_note": "翻页需精确匹配脱敏手机号，机器不可遍历；以首页 meta keywords 作代理清单",
            "kw_segments": len(KW_PARTS),
            "kw_single_chars": len(KW_SINGLE),
            "kw_pua_chars": len(PUA_CHARS),
            "kw_formal_cjk_chars": len(SITE_CHARS),
        },
        "case_details": {
            ch: {"cp": v[0], "block": v[1], "pinyin": v[2],
                 "person": v[3], "dual_code": v[4],
                 "pipa": ch in pipa["entries"],
                 "r86": ord(ch) in r86["singles"],
                 "r98": ord(ch) in r98["singles"]}
            for ch, v in CASE_CHARS.items()
        },
        "sets": {name: coverage(chars, pipa, r86, r98) for name, chars in sets.items()},
    }
    out["pua_summary"] = {
        "n": len(PUA_CHARS),
        "pipa": sum(r["pipa"] for r in pua_rows(pipa, r86, r98)),
        "r86": sum(r["r86"] for r in pua_rows(pipa, r86, r98)),
        "r98": sum(r["r98"] for r in pua_rows(pipa, r86, r98)),
    }
    (HERE / "results_vurls.json").write_text(
        json.dumps(out, ensure_ascii=False, indent=2), encoding="utf-8")

    print("=== name.vurls.cn 公开清单覆盖复核 ===")
    print(f"清单：{len(KW_PARTS)} 关键词段 / {len(KW_SINGLE)} 单字符 "
          f"= {len(SITE_CHARS)} 正式 CJK + {len(PUA_CHARS)} PUA；实例个案 {len(CASE_CHARS)} 字\n")
    for name, res in out["sets"].items():
        s, p = res["summary"], res["summary"]["pct"]
        print(f"【{name}】n={s['n']} 分块={s['blocks']}")
        print(f"  枇杷 [全] {s['pipa_in_table']:4d}({p['pipa_in_table']:5.1f}%) | "
              f"[快]可见 {s['pipa_tier0']:4d}({p['pipa_tier0']:5.1f}%) | "
              f"[快]首屏 {s['pipa_fp_kuai']:4d}({p['pipa_fp_kuai']:5.1f}%) | "
              f"悬钩子86 {s['r86']:4d}({p['r86']:5.1f}%) | "
              f"悬钩子98 {s['r98']:4d}({p['r98']:5.1f}%) | 三表皆无 {s['none']:4d}")
    ps = out["pua_summary"]
    print(f"\nPUA 私有区对照：{ps['n']} 字，枇杷 {ps['pipa']} / 86 {ps['r86']} / 98 {ps['r98']}（预期全 0）")

    print("\n首页 10 条实例个案逐字：")
    for ch, d in out["case_details"].items():
        marks = ("拼" if d["pipa"] else "--") + ("|" if d["r86"] else "-") + ("|" if d["r98"] else "-")
        print(f"  {ch} {d['cp']:>8s} {d['block']:>5s} 拼={d['pinyin']:<6s} "
              f"{marks} {d['person']:<12s} {d['dual_code']}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
