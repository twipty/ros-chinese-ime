#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""繁体源字回读：从汉典缓存页提取「源字」线索（类推简化 / 同「X」/ IDS），
再用 Unihan 给源字查音，评估「走繁体源字能不能补回读音」。

与 probe_unihan_variants.py 的区别：
  - 后者只读 Unihan 自带的 kTraditionalVariant 字段（户政字多为空）；
  - 本脚本读汉典正文的「⿰金𧯜 的类推简化字」「同『瑒』」这类人工线索，
    再用 Unihan 给源字配读音——源字常是基本区/扩展 A 的老字，Unihan 有音。

用法：python probe_source_readings.py
产物：source_readings.csv / source_readings.json
"""
from __future__ import annotations

import html
import json
import re
from pathlib import Path

HERE = Path(__file__).resolve().parent
CACHE = HERE / "zdic" / "cache"
TARGET = HERE / "zdic_unresolved.txt"
READINGS = HERE / "Unihan_Readings.txt"

READ_KEYS = ("kMandarin", "kHanyuPinyin", "kXHC1983", "kCantonese", "kDefinition")


def load_readings() -> dict[int, dict[str, str]]:
    out: dict[int, dict[str, str]] = {}
    with READINGS.open(encoding="utf-8") as fh:
        for line in fh:
            if not line.startswith("U+") or "\t" not in line:
                continue
            cp, field, value = line.rstrip("\n").split("\t", 2)
            if field in READ_KEYS:
                out.setdefault(int(cp[2:], 16), {})[field] = value
    return out


def page_text(ch: str) -> str:
    p = CACHE / ("U%05X.html" % ord(ch))
    if not p.exists():
        return ""
    h = p.read_text(encoding="utf-8")
    body = re.sub(r"<script.*?</script>", "", h, flags=re.S)
    body = re.sub(r"<style.*?</style>", "", body, flags=re.S)
    t = html.unescape(re.sub(r"<[^>]+>", "", body))
    return re.sub(r"\s+", "", t)


def extract_clues(txt: str) -> dict[str, list[str]]:
    """返回 {'ids': [...], 'same': [...]}。"""
    ids = re.findall(r"([\u2FF0-\u2FFF][^。；，]{1,6}?)的类推简化字", txt)
    same = re.findall(r"(?:疑)?同[“\"「]([^”\"」]{1,3})[”\"」]", txt)
    # 纯 IDS 段落（如「⿰金𧯜」）里挑出全部汉字部件，供逐件核音
    return {
        "ids": [s for s in ids if s],
        "same": [s for s in same if s and not re.search(r"[。，、]", s)],
    }


def reading_of(cp: int, unihan: dict[int, dict[str, str]]) -> tuple[str, str, str]:
    r = unihan.get(cp, {})
    mando = r.get("kMandarin", "").split()[0] if r.get("kMandarin") else ""
    hanyu = r.get("kHanyuPinyin", "")
    extra = r.get("kCantonese", "") or r.get("kXHC1983", "")
    return mando, hanyu, extra


def main() -> None:
    unihan = load_readings()
    raw = TARGET.read_text(encoding="utf-8")
    targets = sorted({c for c in raw if ord(c) > 0x2E00})

    rows = []
    for ch in targets:
        txt = page_text(ch)
        if not txt:
            continue
        clues = extract_clues(txt)
        best = None
        for src in clues["same"] + [s for s in clues["ids"] if len(s) == 1]:
            if len(src) != 1:
                continue
            mando, hanyu, extra = reading_of(ord(src), unihan)
            if mando or hanyu:
                best = (src, mando, hanyu, extra)
                break
        rows.append(
            {
                "char": ch,
                "cp": f"U+{ord(ch):05X}",
                "ids": " | ".join(clues["ids"]),
                "same": " ".join(clues["same"]),
                "src": best[0] if best else "",
                "src_cp": f"U+{ord(best[0]):04X}" if best else "",
                "src_mandarin": best[1] if best else "",
                "src_hanyu": best[2] if best else "",
                "src_extra": best[3] if best else "",
            }
        )

    import csv

    with (HERE / "source_readings.csv").open("w", newline="", encoding="utf-8-sig") as fh:
        w = csv.DictWriter(fh, fieldnames=list(rows[0].keys()))
        w.writeheader()
        w.writerows(rows)

    hit = [r for r in rows if r["src_mandarin"] or r["src_hanyu"]]
    both = [r for r in rows if r["src_mandarin"]]
    (HERE / "source_readings.json").write_text(
        json.dumps({"total": len(rows), "with_clue": sum(1 for r in rows if r["ids"] or r["same"]),
                    "resolved": len(hit), "resolved_mandarin": len(both), "rows": rows},
                   ensure_ascii=False, indent=2),
        encoding="utf-8",
    )
    print(f"扫描 {len(rows)} 字 | 有源字线索 {sum(1 for r in rows if r['ids'] or r['same'])} | "
          f"源字可给音 {len(hit)}（其中普通话 {len(both)}）")
    for r in hit:
        print(f"  {r['char']} {r['cp']} ← {r['src']} {r['src_cp']} 音={r['src_mandarin']} "
              f"汉大={r['src_hanyu']} 其他={r['src_extra']} 线索={r['ids'] or r['same']}")


if __name__ == "__main__":
    main()
