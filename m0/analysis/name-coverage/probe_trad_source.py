#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""双向变体链探源：对 298 个无读音扩展 I 字，同时查 Unihan 正向/反向变体，
并输出源字的辞书索引（kHanyuPinyin 页.序、康熙部首笔画）与读音。

用法：python probe_trad_source.py
产物：trad_source_probe.csv / trad_source_summary.json
"""
from __future__ import annotations

import csv
import json
import re
from collections import defaultdict
from pathlib import Path

HERE = Path(__file__).resolve().parent
VARIANTS = HERE / "Unihan_Variants.txt"
READINGS = HERE / "Unihan_Readings.txt"
IRG = HERE / "Unihan_IRGSources.txt"
TARGETS = HERE / "zdic_unresolved.txt"

# 需要采集的字段
READ_FIELDS = ("kMandarin", "kHanyuPinyin", "kXHC1983", "kHanyuPinlu", "kCantonese", "kDefinition")
VAR_FIELDS = (
    "kTraditionalVariant",
    "kSimplifiedVariant",
    "kSemanticVariant",
    "kZVariant",
    "kSpecializedSemanticVariant",
    "kCompatibilityVariant",
)


def parse_unihan(path: Path, wanted: tuple[str, ...]) -> dict[int, dict[str, str]]:
    data: dict[int, dict[str, str]] = defaultdict(dict)
    with path.open(encoding="utf-8") as fh:
        for line in fh:
            if line.startswith("#") or "\t" not in line:
                continue
            cp, field, value = line.rstrip("\n").split("\t", 2)
            if field not in wanted:
                continue
            data[int(cp[2:], 16)][field] = value
    return data


def split_refs(value: str) -> list[int]:
    """kTraditionalVariant 等的值形如 U+9FAD 或 'U+4E00<kMatthews'，取码点。"""
    return [int(m, 16) for m in re.findall(r"U\+([0-9A-Fa-f]{4,6})", value)]


def block_of(cp: int) -> str:
    if cp <= 0x9FFF:
        return "基本区"
    if 0x3400 <= cp <= 0x4DBF:
        return "扩展A"
    for lo, hi, name in (
        (0x20000, 0x2A6DF, "扩展B"),
        (0x2A700, 0x2B73F, "扩展C"),
        (0x2B740, 0x2B81F, "扩展D"),
        (0x2B820, 0x2CEAF, "扩展E"),
        (0x2CEB0, 0x2EBEF, "扩展F"),
        (0x30000, 0x3134F, "扩展G"),
        (0x31350, 0x323AF, "扩展H"),
        (0x2EBF0, 0x2EE5D, "扩展I"),
    ):
        if lo <= cp <= hi:
            return name
    return "其他"


def main() -> None:
    raw = TARGETS.read_text(encoding="utf-8")
    targets = sorted({ord(c) for c in raw if ord(c) > 0x2E00})
    print(f"目标字：{len(targets)}")
    variants = parse_unihan(VARIANTS, VAR_FIELDS)
    readings = parse_unihan(READINGS, READ_FIELDS)
    irg = parse_unihan(IRG, ("kRSUnicode", "kTotalStrokes"))

    # 反向索引：某个字被谁的变体字段引用
    reverse: dict[int, list[tuple[int, str]]] = defaultdict(list)
    for src, fields in variants.items():
        for field, value in fields.items():
            for dst in split_refs(value):
                reverse[dst].append((src, field))

    def read_of(cp: int) -> tuple[str, str, str]:
        r = readings.get(cp, {})
        mando = r.get("kMandarin", "")
        hanyu = r.get("kHanyuPinyin", "")
        extra = r.get("kXHC1983", "") or r.get("kCantonese", "")
        return mando, hanyu, extra

    rows = []
    for cp in targets:
        ch = chr(cp)
        fwd = []
        for field, value in variants.get(cp, {}).items():
            for dst in split_refs(value):
                mando, hanyu, _ = read_of(dst)
                fwd.append({"cp": dst, "field": field, "mando": mando, "hanyu": hanyu})
        rev = []
        for src, field in reverse.get(cp, []):
            mando, hanyu, _ = read_of(src)
            rev.append({"cp": src, "field": field, "mando": mando, "hanyu": hanyu})

        # 能提供读音的源字（正向或反向），优先普通话
        usable = [x for x in fwd + rev if x["mando"]]
        usable_hanyu = [x for x in fwd + rev if x["hanyu"]]
        best = usable[0] if usable else (usable_hanyu[0] if usable_hanyu else None)
        rs = irg.get(cp, {}).get("kRSUnicode", "")
        rows.append(
            {
                "cp": f"U+{cp:04X}",
                "char": ch,
                "radical": rs.split(".")[0] if rs else "",
                "strokes": irg.get(cp, {}).get("kTotalStrokes", ""),
                "fwd": fwd,
                "rev": rev,
                "usable": best,
                "n_rel": len(fwd) + len(rev),
            }
        )

    rows.sort(key=lambda r: (r["usable"] is None, -r["n_rel"], r["cp"]))

    with (HERE / "trad_source_probe.csv").open("w", newline="", encoding="utf-8-sig") as fh:
        w = csv.writer(fh)
        w.writerow(
            ["character", "codepoint", "radical_strokes", "total_strokes", "relation",
             "source_char", "source_cp", "source_block", "source_mandarin",
             "source_hanyu_pinyin", "source_definition"]
        )
        for r in rows:
            rels = r["fwd"] + r["rev"]
            if not rels:
                w.writerow([r["char"], r["cp"], r["radical"], r["strokes"], "", "", "", "", "", "", ""])
                continue
            for rel in rels:
                scp = rel["cp"]
                w.writerow(
                    [
                        r["char"], r["cp"], r["radical"], r["strokes"],
                        ("正向:" if rel in r["fwd"] else "反向:") + rel["field"],
                        chr(scp), f"U+{scp:04X}", block_of(scp),
                        rel["mando"], rel["hanyu"],
                        readings.get(scp, {}).get("kDefinition", "")[:60],
                    ]
                )

    summary = {
        "targets": len(rows),
        "with_any_relation": sum(1 for r in rows if r["n_rel"]),
        "with_usable_mandarin": sum(1 for r in rows if r["usable"] and r["usable"]["mando"]),
        "with_hanyu_index": sum(1 for r in rows if r["usable"] and r["usable"]["hanyu"]),
        "samples": [
            {
                "char": r["char"],
                "cp": r["cp"],
                "source": f"{chr(r['usable']['cp'])} U+{r['usable']['cp']:04X}",
                "block": block_of(r["usable"]["cp"]),
                "field": r["usable"]["field"],
                "mandarin": r["usable"]["mando"],
                "hanyu": r["usable"]["hanyu"],
                "definition": readings.get(r["usable"]["cp"], {}).get("kDefinition", ""),
            }
            for r in rows
            if r["usable"]
        ],
    }
    (HERE / "trad_source_summary.json").write_text(
        json.dumps(summary, ensure_ascii=False, indent=2), encoding="utf-8"
    )
    print(json.dumps({k: v for k, v in summary.items() if k != "samples"}, ensure_ascii=False, indent=2))
    print(f"可用源字数：{len(summary['samples'])}")
    for s in summary["samples"][:40]:
        print(f"  {s['char']} {s['cp']} ← {s['source']} [{s['block']}] {s['field']} "
              f"音={s['mandarin']} 汉大={s['hanyu']} 义={s['definition'][:30]}")


if __name__ == "__main__":
    main()
