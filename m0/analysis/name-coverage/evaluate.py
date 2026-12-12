#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""中国人姓名冷僻字 —— 两款输入法覆盖评估。

三层参考字表（可复现、有出处）：
  L1/L2/L3  《通用规范汉字表》(2013) 一/二/三级字表，1605 字的三级表是官方
            定义的「姓氏人名…未进入一二级字表的较通用字」，即规范性姓名冷僻层。
            数据源：github.com/BobXU0719/han-list（gov.cn PDF 的转录版）。
  MEDIA     权威媒体报道中真实出现的姓名/姓氏生僻字，逐字标注出处。
  CORE      MEDIA 中超出 GB2312 的字（真正的"一般系统打不出"层）。

三套随包数据（非源码，只读取不修改）：
  pipa       m0/share/rospinyin.dat            枇杷全拼，v2 格式
  rubus-86   xingma/dist/RosXingMa-Pack-Shape86-v1.0.0/table.csv
  rubus-98   xingma/dist/RosXingMa-Pack-Shape98-v1.0.0/table.csv

判定口径（现行引擎：pinyin_session.cpp:236-250 + host_key.cpp:90-106）：
  所有 dat 条目都进候选列表；rank 只排序，不是准入开关。
  [快] 默认按 tier 位过滤（tier0 = 随包字体可绘），[全] 不过滤。
  pipa: in_table([全]可输入) / tier0([快]可见) / ranked(有字频、排在前面) /
        first_page(音节内前 9 位，无需翻页) / oob(默认设置下开箱可用 = tier0 且首屏)
  rubus: single(有单字编码)

输出：stdout 摘要 + results.json（逐字明细，供报告与图表引用）。
"""

from __future__ import annotations

import csv
import json
import struct
import sys
from collections import Counter
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]
sys.path.insert(0, str(ROOT / "tools"))
from coverage_report import read_dat, HEADER, CHAR_ENTRY, K_UNKNOWN_RANK, K_TIER_BIT  # noqa: E402

HERE = Path(__file__).resolve().parent

# ---------------------------------------------------------------- 参考字表

# 媒体报道的真实姓名/姓氏生僻字。值 = 出处标签，多出处用 / 分隔。
MEDIA_SOURCES = {
    "光明网·2023 南国早报": "赟屾硍䶮彧勰琎圩韡",
    "澎湃新闻·2022 姓名大赏": "䶮臸骉鬯",
    "警方提醒·起名生僻字": "龘靁蘡㵘燚㠭㗊赑曌叕翳禤瓛翾焱晟訾惢淦騳焺麒",
    "北京日报·2025 姓名生僻字人": "䶮瓅",
    "中国台湾网·2015 大学新生": "龑肸厶薤譞禚仉宓堃翯繇垚鋆璠蓥",
    "人民日报·姓氏冷僻字": "爨彧鋆燊頔暐瓛翾㑇粲殳夔逄蒯禤翯沵峇肜濬",
    "央广网·罕见姓氏": "隗钭昝谯缑麴笪养危仝",
    "家谱网·稀有姓氏": "难死黑老毒",
    "项目测试 U+20BB7": "𠮷",
}

MEDIA: dict[str, str] = {}
for src, chars in MEDIA_SOURCES.items():
    for ch in chars:
        MEDIA[ch] = (MEDIA[ch] + "/" + src) if ch in MEDIA else src

# 《通用规范汉字表》分级
LEVELS = {}
for n in (1, 2, 3):
    LEVELS[n] = set((HERE / f"level-{n}.txt").read_text(encoding="utf-8").split())

# ---------------------------------------------------------------- Unicode 分块

BLOCKS = [
    ("基本区", 0x4E00, 0x9FFF),
    ("扩展A", 0x3400, 0x4DBF),
    ("扩展B", 0x20000, 0x2A6DF),
    ("扩展C", 0x2A700, 0x2B73F),
    ("扩展D", 0x2B740, 0x2B81F),
    ("扩展E", 0x2B820, 0x2CEAF),
    ("扩展F", 0x2CEB0, 0x2EBEF),
    ("扩展G", 0x30000, 0x3134F),
    ("扩展H", 0x31350, 0x323AF),
    ("扩展I", 0x2EBF0, 0x2EE5F),
    ("兼容/其他", 0xF900, 0xFAFF),
]

def block_of(cp: int) -> str:
    for name, lo, hi in BLOCKS:
        if lo <= cp <= hi:
            return name
    return "其他"

def in_gb2312(ch: str) -> bool:
    try:
        ch.encode("gb2312")
        return True
    except UnicodeEncodeError:
        return False

# ---------------------------------------------------------------- 载入输入法数据

def load_pipa() -> dict:
    path = ROOT / "m0" / "share" / "rospinyin.dat"
    blob = path.read_bytes()
    chars, syllables = read_dat(path)
    (magic, version, _flags, char_count, syl_count, _lc, _lkc,
     char_off, syl_off, _lo, _lko, pool_off, pool_size,
     _no, _ao, _so, entry_size, code_size,
     _mcl, _ac, _r0, _r1) = HEADER.unpack_from(blob, 0)
    # 音节内按引擎顺序（rank 升序 + 码点升序）的位置，对应候选窗第几页。
    pos_all: dict[int, int] = {}
    pos_kuai: dict[int, int] = {}
    for _name, first, count in syllables:
        a = k = 0
        for i in range(first, first + count):
            cp_i, _rank_i, _syl_i, _ro_i, flags_i = chars[i]
            a += 1
            pos_all[cp_i] = a
            if not (flags_i & K_TIER_BIT):
                k += 1
                pos_kuai[cp_i] = k
    info = {}
    for cp, rank, syl_id, reading_off, flags in chars:
        end = blob.index(b"\0", pool_off + reading_off)
        reading = blob[pool_off + reading_off:end].decode("utf-8", "replace")
        info[cp] = {
            "rank": rank,
            "ranked": rank != K_UNKNOWN_RANK,
            "tier0": not (flags & K_TIER_BIT),
            "pinyin": reading,
            "pos_all": pos_all.get(cp, 0),
            "pos_kuai": pos_kuai.get(cp, 0),
        }
    return {"path": str(path.relative_to(ROOT)), "sha256_tail": None, "entries": info}

def load_rubus(pack: str) -> dict:
    path = ROOT / "xingma" / "dist" / pack / "table.csv"
    singles: dict[int, dict] = {}
    words = 0
    with path.open(encoding="utf-8") as f:
        for row in csv.DictReader(f):
            if row["type"] == "single":
                for ch in row["text"]:
                    cp = ord(ch)
                    w = int(row["weight"])
                    if cp not in singles:
                        singles[cp] = {"code": row["code"], "weight": w}
                    else:
                        cur = singles[cp]
                        if w > cur["weight"]:
                            singles[cp] = {"code": row["code"], "weight": w}
            else:
                words += 1
    # 同一编码下的单字候选数（按 weight 降序，与 shape_table.cpp 排序一致）
    by_code: dict[str, list[tuple[str, int]]] = {}
    with path.open(encoding="utf-8") as f:
        for row in csv.DictReader(f):
            if row["type"] == "single":
                by_code.setdefault(row["code"], []).append(
                    (row["text"], int(row["weight"])))
    for code, items in by_code.items():
        items.sort(key=lambda x: -x[1])
        ranks = {ch: i + 1 for i, (ch, _w) in enumerate(items)}
        for ch, rank in ranks.items():
            cp = ord(ch)
            if cp in singles:
                singles[cp]["code_candidates"] = len(items)
                singles[cp]["code_rank"] = rank
    return {"path": str(path.relative_to(ROOT)), "singles": singles, "words": words}

# ---------------------------------------------------------------- 覆盖判定

def coverage(chars: set[str], pipa: dict, r86: dict, r98: dict) -> dict:
    rows = []
    for ch in sorted(chars, key=ord):
        cp = ord(ch)
        p = pipa["entries"].get(cp)
        a = r86["singles"].get(cp)
        b = r98["singles"].get(cp)
        rows.append({
            "char": ch,
            "cp": f"U+{cp:04X}",
            "block": block_of(cp),
            "gb2312": in_gb2312(ch),
            "pipa": bool(p),
            "pipa_ranked": bool(p and p["ranked"]),
            "pipa_tier0": bool(p and p["tier0"]),
            "pipa_fp_all": bool(p and p["pos_all"] <= 9),
            "pipa_fp_kuai": bool(p and p["tier0"] and p["pos_kuai"] <= 9),
            "pipa_oob": bool(p and p["tier0"] and p["pos_kuai"] <= 9),
            "pipa_pos_all": p["pos_all"] if p else 0,
            "pipa_pos_kuai": p["pos_kuai"] if p else 0,
            "pinyin": p["pinyin"] if p else "",
            "r86": bool(a),
            "r86_code": a["code"] if a else "",
            "r86_code_rank": a.get("code_rank", 0) if a else 0,
            "r86_code_candidates": a.get("code_candidates", 0) if a else 0,
            "r98": bool(b),
            "r98_code": b["code"] if b else "",
            "r98_code_rank": b.get("code_rank", 0) if b else 0,
            "r98_code_candidates": b.get("code_candidates", 0) if b else 0,
            "source": MEDIA.get(ch, ""),
            "level": next((f"L{n}" for n in (1, 2, 3) if ch in LEVELS[n]), ""),
        })
    n = len(rows)
    def pct(k): return round(100.0 * k / n, 1) if n else 0.0
    summary = {
        "n": n,
        "blocks": dict(Counter(r["block"] for r in rows)),
        "pipa_in_table": sum(r["pipa"] for r in rows),
        "pipa_ranked": sum(r["pipa_ranked"] for r in rows),
        "pipa_tier0": sum(r["pipa_tier0"] for r in rows),
        "pipa_fp_all": sum(r["pipa_fp_all"] for r in rows),
        "pipa_fp_kuai": sum(r["pipa_fp_kuai"] for r in rows),
        "pipa_oob": sum(r["pipa_oob"] for r in rows),
        "r86": sum(r["r86"] for r in rows),
        "r98": sum(r["r98"] for r in rows),
        "none": sum(not r["pipa"] and not r["r86"] and not r["r98"] for r in rows),
        "pct": {
            "pipa_in_table": pct(sum(r["pipa"] for r in rows)),
            "pipa_ranked": pct(sum(r["pipa_ranked"] for r in rows)),
            "pipa_tier0": pct(sum(r["pipa_tier0"] for r in rows)),
            "pipa_fp_all": pct(sum(r["pipa_fp_all"] for r in rows)),
            "pipa_fp_kuai": pct(sum(r["pipa_fp_kuai"] for r in rows)),
            "pipa_oob": pct(sum(r["pipa_oob"] for r in rows)),
            "r86": pct(sum(r["r86"] for r in rows)),
            "r98": pct(sum(r["r98"] for r in rows)),
        },
    }
    return {"summary": summary, "rows": rows}

def main() -> int:
    pipa = load_pipa()
    r86 = load_rubus("RosXingMa-Pack-Shape86-v1.0.0")
    r98 = load_rubus("RosXingMa-Pack-Shape98-v1.0.0")

    media_set = set(MEDIA)
    core_set = {ch for ch in media_set if not in_gb2312(ch)}
    l3 = LEVELS[3]
    l3_core = {ch for ch in l3 if not in_gb2312(ch)}

    sets = {
        "L3_通用规范三级字": l3,
        "L3_其中非GB2312": l3_core,
        "MEDIA_媒体实证姓名冷僻字": media_set,
        "CORE_媒体实证真冷僻非GB2312": core_set,
    }
    out = {
        "sources": {
            "pipa": pipa["path"],
            "r86": r86["path"],
            "r98": r98["path"],
            "r86_words": r86["words"],
            "r98_words": r98["words"],
        },
        "table_sizes": {
            "pipa_entries": len(pipa["entries"]),
            "r86_singles": len(r86["singles"]),
            "r98_singles": len(r98["singles"]),
        },
        "sets": {name: coverage(chars, pipa, r86, r98) for name, chars in sets.items()},
    }
    (HERE / "results.json").write_text(
        json.dumps(out, ensure_ascii=False, indent=2), encoding="utf-8")

    print(f"数据：pinyin {len(pipa['entries'])} 条 / shape86 {len(r86['singles'])} 单字 / "
          f"shape98 {len(r98['singles'])} 单字\n")
    for name, res in out["sets"].items():
        s = res["summary"]
        p = s["pct"]
        print(f"【{name}】n={s['n']}  分块={s['blocks']}")
        print(f"  枇杷   [全]入表 {s['pipa_in_table']:4d} ({p['pipa_in_table']:5.1f}%) | "
              f"[快]可见 {s['pipa_tier0']:4d} ({p['pipa_tier0']:5.1f}%) | "
              f"有字频 {s['pipa_ranked']:4d} ({p['pipa_ranked']:5.1f}%) | "
              f"[快]首屏 {s['pipa_fp_kuai']:4d} ({p['pipa_fp_kuai']:5.1f}%)")
        print(f"  悬钩子86 {s['r86']:4d} ({p['r86']:5.1f}%) | "
              f"悬钩子98 {s['r98']:4d} ({p['r98']:5.1f}%) | "
              f"三套皆无 {s['none']:4d}\n")

    core = out["sets"]["CORE_媒体实证真冷僻非GB2312"]
    print("媒体实证真冷僻字（非 GB2312）逐字：")
    for r in core["rows"]:
        marks = ("拼" if r["pipa"] else "--") + ("|" if r["r86"] else "-") + ("|" if r["r98"] else "-")
        print(f"  {r['char']} {r['cp']:>7s} {r['block']:>5s} "
              f"拼={r['pinyin'] or '?':<8s} 86={r['r86_code'] or '-':<4s} "
              f"98={r['r98_code'] or '-':<4s} {marks}  {r['source']}")
    return 0

if __name__ == "__main__":
    raise SystemExit(main())
