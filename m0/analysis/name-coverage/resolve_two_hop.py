#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""两跳源字回读：目标字 → 源字（Unihan 变体 / 汉典「同X」「IDS类推简化」）→ 源字的汉典读音。

一跳源字多为扩展 B 冷字，自己也没有音；但再跳一次往往落到基本区/扩展 A 的老字
（如 𮷖→䡄→轨、𮲛→㬢→曦），这些字汉典有音，读音可沿链回传。

用法：python resolve_two_hop.py [--fetch]
  --fetch 允许联网补抓缺失页面（默认只读缓存）
产物：two_hop_result.csv / two_hop_result.json
"""
from __future__ import annotations

import csv
import html
import json
import re
import sys
import urllib.parse
import urllib.request
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

HERE = Path(__file__).resolve().parent
CACHE = HERE / "zdic" / "cache"
UA = ("Mozilla/5.0 (Windows NT 10.0; Win64; x64) AppleWebKit/537.36 "
      "(KHTML, like Gecko) Chrome/126.0 Safari/537.36")
TONE = "āáǎàēéěèīíǐìōóǒòūúǔùǖǘǚǜü"

READ_KEYS = ("kMandarin", "kHanyuPinyin", "kXHC1983")


def load_unihan() -> dict[int, dict[str, str]]:
    out: dict[int, dict[str, str]] = {}
    with (HERE / "Unihan_Readings.txt").open(encoding="utf-8") as fh:
        for line in fh:
            if not line.startswith("U+") or "\t" not in line:
                continue
            cp, field, value = line.rstrip("\n").split("\t", 2)
            if field in READ_KEYS:
                out.setdefault(int(cp[2:], 16), {})[field] = value
    return out


def load_variants() -> dict[int, list[int]]:
    out: dict[int, list[int]] = {}
    with (HERE / "Unihan_Variants.txt").open(encoding="utf-8") as fh:
        for line in fh:
            if not line.startswith("U+") or "\t" not in line:
                continue
            cp, field, value = line.rstrip("\n").split("\t", 2)
            if field.startswith("kTraditional") or field == "kSemanticVariant":
                out.setdefault(int(cp[2:], 16), []).extend(
                    int(m, 16) for m in re.findall(r"U\+([0-9A-Fa-f]{4,6})", value))
    return out


def fetch(ch: str, allow: bool) -> str:
    p = CACHE / ("U%05X.html" % ord(ch))
    if p.exists():
        return p.read_text(encoding="utf-8")
    if not allow or ord(ch) < 0x3400:
        return ""
    try:
        req = urllib.request.Request("https://www.zdic.net/hans/" + urllib.parse.quote(ch),
                                     headers={"User-Agent": UA, "Accept-Language": "zh-CN"})
        h = urllib.request.urlopen(req, timeout=12).read().decode("utf-8", "replace")
        p.write_text(h, encoding="utf-8")
        return h
    except Exception:
        return ""


def page(ch: str, allow: bool) -> dict[str, object]:
    h = fetch(ch, allow)
    if not h:
        return {}
    body = re.sub(r"<script.*?</script>", "", h, flags=re.S)
    body = re.sub(r"<style.*?</style>", "", body, flags=re.S)
    txt = re.sub(r"\s+", "", html.unescape(re.sub(r"<[^>]+>", "", body)))

    title = re.search(r"<title>([^<]+)</title>", h)
    tpy = ""
    if title:
        m = re.match(r"^.([%s]+)" % TONE, html.unescape(title.group(1)))
        if m:
            tpy = m.group(1)
    meta = re.search(r'class="meta-pinyin"[^>]*>\s*([^<]+)', h)
    mpy = html.unescape(meta.group(1)).strip().split("、")[0].split()[0] if meta else ""
    same = re.findall(r"(?:疑)?同[“\"「]([^”\"」]{1,3})[”\"」]", txt)
    ids = re.findall(r"([\u2FF0-\u2FFF][^。；，]{1,6}?)的类推简化字", txt)
    return {"py": mpy or tpy, "same": [s for s in same if len(s) == 1], "ids": ids}


def main() -> None:
    allow = "--fetch" in sys.argv
    unihan = load_unihan()
    variants = load_variants()
    raw = (HERE / "zdic_unresolved.txt").read_text(encoding="utf-8")
    targets = sorted({c for c in raw if ord(c) > 0x2E00})

    def sound(cp: int) -> str:
        r = unihan.get(cp, {})
        if r.get("kMandarin"):
            return r["kMandarin"].split()[0]
        return ""

    rows = []
    for ch in targets:
        hop1: list[str] = []
        own = page(ch, allow)
        hop1 += [chr(c) for c in variants.get(ord(ch), [])]
        hop1 += list(own.get("same", [])) + [s for s in own.get("ids", []) if len(s) == 1]
        hop1 = list(dict.fromkeys(x for x in hop1 if len(x) == 1 and x != ch))

        found = None
        trail = ""
        for s in hop1:
            py = sound(ord(s))
            if py:
                found, trail = py, f"{ch}→{s}(Unihan)"
                break
            sp = page(s, allow)
            if sp.get("py"):
                found, trail = sp["py"], f"{ch}→{s}(汉典)"
                break
            for t in sp.get("same", []):
                py2 = sound(ord(t)) or page(t, allow).get("py", "")
                if py2:
                    found, trail = py2, f"{ch}→{s}→{t}"
                    break
            if found:
                break
        rows.append({"char": ch, "cp": f"U+{ord(ch):05X}",
                     "hop1": " ".join(hop1), "pinyin": found or "", "trail": trail})

    hit = [r for r in rows if r["pinyin"]]
    with (HERE / "two_hop_result.csv").open("w", newline="", encoding="utf-8-sig") as fh:
        w = csv.DictWriter(fh, fieldnames=["char", "cp", "pinyin", "trail", "hop1"])
        w.writeheader()
        w.writerows(rows)
    (HERE / "two_hop_result.json").write_text(
        json.dumps({"total": len(rows), "resolved": len(hit), "rows": rows},
                   ensure_ascii=False, indent=2), encoding="utf-8")
    print(f"目标 {len(rows)} | 两跳可回读 {len(hit)}")
    for r in hit:
        print(f"  {r['char']} {r['cp']} = {r['pinyin']}   ← {r['trail']}")


if __name__ == "__main__":
    main()
