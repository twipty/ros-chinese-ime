#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""从汉典网(zdic.net)补全无读音姓名生僻字的拼音（含声调）。

目标：Unihan 18.0 中无 kMandarin 的扩展 I 人口汉字（523 字）。
读音获取两条路径：
  1) 直接读音：字页面 <span class="meta-pinyin"> — 带声调，最可靠。
  2) 源字类比：页面写“X的类推简化字 / 同“X””，再查源字 X 的拼音。
robots.txt 允许 /hans/ 路径；限速 0.35s + 缓存到 zdic/cache/，失败重试 2 次。

输出：
  zdic_pinyin.csv     character,pinyin_tone,pinyin_plain,source,method
  zdic_pinyin.json    逐字明细 + 统计 + 未解决清单
"""
from __future__ import annotations

import csv
import html
import json
import re
import time
import urllib.error
import urllib.parse
import urllib.request
from pathlib import Path

HERE = Path(__file__).resolve().parent
CACHE = HERE / 'zdic' / 'cache'
CACHE.mkdir(parents=True, exist_ok=True)

UA = ('Mozilla/5.0 (Windows NT 10.0; Win64; x64) AppleWebKit/537.36 '
      '(KHTML, like Gecko) Chrome/126.0 Safari/537.36')
DELAY = 0.35
TONE_MAP = {
    'ā': 'a', 'á': 'a', 'ǎ': 'a', 'à': 'a',
    'ē': 'e', 'é': 'e', 'ě': 'e', 'è': 'e',
    'ī': 'i', 'í': 'i', 'ǐ': 'i', 'ì': 'i',
    'ō': 'o', 'ó': 'o', 'ǒ': 'o', 'ò': 'o',
    'ū': 'u', 'ú': 'u', 'ǔ': 'u', 'ù': 'u',
    'ǖ': 'v', 'ǘ': 'v', 'ǚ': 'v', 'ǜ': 'v',
    'ü': 'v',
}


# 带调元音 -> (无调元音, 调号)；canonical 要求数字置于音节末尾。
TONE_DIGIT = {
    'ā': ('a', 1), 'á': ('a', 2), 'ǎ': ('a', 3), 'à': ('a', 4),
    'ē': ('e', 1), 'é': ('e', 2), 'ě': ('e', 3), 'è': ('e', 4),
    'ī': ('i', 1), 'í': ('i', 2), 'ǐ': ('i', 3), 'ì': ('i', 4),
    'ō': ('o', 1), 'ó': ('o', 2), 'ǒ': ('o', 3), 'ò': ('o', 4),
    'ū': ('u', 1), 'ú': ('u', 2), 'ǔ': ('u', 3), 'ù': ('u', 4),
    'ǖ': ('v', 1), 'ǘ': ('v', 2), 'ǚ': ('v', 3), 'ǜ': ('v', 4),
    'ü': ('v', 0),
}


def strip_tone(s: str) -> str:
    return ''.join(TONE_MAP.get(c, c) for c in s.lower())


def to_numeric(s: str) -> str:
    """带调拼音 → canonical 数字调（置于音节末尾），如 yǎn→yan3、qiǎo→qiao3。"""
    base, tone = [], 0
    for c in s.lower():
        if c in TONE_DIGIT:
            v, t = TONE_DIGIT[c]
            base.append(v)
            if t:
                tone = t
        else:
            base.append(c)
    out = ''.join(base)
    return out + str(tone) if tone else out


def fetch(ch: str, retries: int = 2) -> str | None:
    key = CACHE / ('U%05X.html' % ord(ch))
    if key.exists():
        return key.read_text(encoding='utf-8')
    url = 'https://www.zdic.net/hans/' + urllib.parse.quote(ch)
    for attempt in range(retries + 1):
        try:
            req = urllib.request.Request(
                url, headers={'User-Agent': UA, 'Accept-Language': 'zh-CN,zh;q=0.9'})
            with urllib.request.urlopen(req, timeout=25) as r:
                h = r.read().decode('utf-8', 'replace')
            key.write_text(h, encoding='utf-8')
            time.sleep(DELAY)
            return h
        except Exception:
            if attempt < retries:
                time.sleep(1.0 * (attempt + 1))
    return None


def parse_pinyin(h: str) -> str:
    m = re.search(r'class="meta-pinyin"[^>]*>\s*([^<]+)', h)
    if not m:
        return ''
    py = html.unescape(m.group(1)).strip()
    # 只保留第一段有声调的拼音，形如 yǎn / jí、yuè
    py = py.split()[0] if py else ''
    return py.split('、')[0].strip()


def parse_clues(h: str) -> list[str]:
    body = re.sub(r'<script.*?</script>', '', h, flags=re.S)
    body = re.sub(r'<style.*?</style>', '', body, flags=re.S)
    txt = re.sub(r'<[^>]+>', ' ', body)
    txt = html.unescape(txt)
    txt = re.sub(r'\s+', ' ', txt)
    clues = re.findall(r'[“"]([^”"]{1,3})[”"]的类推简化字', txt)
    clues += re.findall(r'同[“"]([^”"]{1,3})[”"]', txt)
    return [c.strip() for c in clues if c.strip()]


def main() -> int:
    targets = [c for c in (HERE / 'extI_noreading.txt')
               .read_text(encoding='utf-8').strip()]
    print('目标无读音字:', len(targets))
    results = {}
    for i, ch in enumerate(targets, 1):
        cp = ord(ch)
        h = fetch(ch)
        if h is None:
            results[ch] = {'cp': 'U+%05X' % cp, 'status': 'error'}
            if i % 50 == 0:
                print('  ...%d/%d' % (i, len(targets)))
            continue
        py = parse_pinyin(h)
        if py:
            results[ch] = {'cp': 'U+%05X' % cp, 'pinyin_tone': py,
                           'pinyin_plain': strip_tone(py),
                           'pinyin_numeric': to_numeric(py),
                           'method': 'direct', 'status': 'ok'}
        else:
            clues = parse_clues(h)
            resolved = ''
            used = ''
            for src in clues:
                sh = fetch(src)
                if not sh:
                    continue
                spy = parse_pinyin(sh)
                if spy:
                    resolved, used = spy, src
                    break
            if resolved:
                results[ch] = {'cp': 'U+%05X' % cp, 'pinyin_tone': resolved,
                               'pinyin_plain': strip_tone(resolved),
                               'pinyin_numeric': to_numeric(resolved),
                               'method': 'source:' + used, 'status': 'ok'}
            else:
                results[ch] = {'cp': 'U+%05X' % cp, 'status': 'no_reading',
                               'clues': clues}
        if i % 50 == 0:
            print('  ...%d/%d' % (i, len(targets)))

    ok = [c for c, d in results.items() if d['status'] == 'ok']
    direct = [c for c in ok if results[c]['method'] == 'direct']
    sourced = [c for c in ok if results[c]['method'].startswith('source:')]
    no_reading = [c for c, d in results.items() if d['status'] == 'no_reading']
    errors = [c for c, d in results.items() if d['status'] == 'error']
    print('\n=== 结果 ===')
    print('总目标 %d | 有读音 %d (直接 %d + 源字 %d) | 无读音 %d | 抓取失败 %d'
          % (len(targets), len(ok), len(direct), len(sourced), len(no_reading), len(errors)))

    out_csv = HERE / 'zdic_pinyin.csv'
    with out_csv.open('w', encoding='utf-8', newline='') as f:
        w = csv.writer(f)
        w.writerow(['character', 'cp', 'pinyin_tone', 'pinyin_plain',
                    'pinyin_numeric', 'method', 'status'])
        for ch in sorted(results, key=ord):
            d = results[ch]
            w.writerow([ch, d['cp'], d.get('pinyin_tone', ''),
                        d.get('pinyin_plain', ''), d.get('pinyin_numeric', ''),
                        d.get('method', ''), d['status']])

    payload = {
        'source': 'https://www.zdic.net/hans/<char> (robots.txt allows /hans/)',
        'target': 'Unihan 18.0 Ext-I chars without kMandarin',
        'total': len(targets), 'ok': len(ok), 'direct': len(direct),
        'source_resolved': len(sourced), 'no_reading': len(no_reading),
        'errors': len(errors),
        'note': 'pinyin_tone 带声调；源字类比结果需人工抽查，读音冲突不自动合并',
        'chars': results,
    }
    (HERE / 'zdic_pinyin.json').write_text(
        json.dumps(payload, ensure_ascii=False, indent=2), encoding='utf-8')
    print('已写出', out_csv.name, '与 zdic_pinyin.json')
    return 0


if __name__ == '__main__':
    raise SystemExit(main())
