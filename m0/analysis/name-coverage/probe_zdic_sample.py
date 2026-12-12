#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""抽样探测：汉典对扩展I无读音字能否给出读音（直接/源字类比/无）。"""
import urllib.request
import urllib.parse
import re
import html
import time
from pathlib import Path

UA = ('Mozilla/5.0 (Windows NT 10.0; Win64; x64) AppleWebKit/537.36 '
      '(KHTML, like Gecko) Chrome/126.0 Safari/537.36')
OUT = Path('m0/analysis/name-coverage/zdic')
OUT.mkdir(parents=True, exist_ok=True)


def fetch(ch, timeout=25):
    url = 'https://www.zdic.net/hans/' + urllib.parse.quote(ch)
    req = urllib.request.Request(
        url, headers={'User-Agent': UA, 'Accept-Language': 'zh-CN,zh;q=0.9'})
    with urllib.request.urlopen(req, timeout=timeout) as r:
        return r.read().decode('utf-8', 'replace')


def parse(h):
    # 直接拼音: <span class="meta-pinyin">yǎn <button...
    m = re.search(r'class="meta-pinyin"[^>]*>\s*([^<]+)', h)
    pinyin = m.group(1).strip() if m else ''
    # 基本解释正文：抓取“基本解释 ... ”段
    body = re.sub(r'<script.*?</script>', '', h, flags=re.S)
    body = re.sub(r'<style.*?</style>', '', body, flags=re.S)
    txt = re.sub(r'<[^>]+>', ' ', body)
    txt = html.unescape(txt)
    txt = re.sub(r'\s+', ' ', txt)
    # 源字线索: “X”的类推简化字 / 同“X” / 见“X”
    clues = re.findall(r'[“"]([^”"]{1,3})[”"]的类推简化字', txt)
    clues += re.findall(r'同[“"]([^”"]{1,3})[”"]', txt)
    return pinyin, clues, txt


def main():
    chars = [c for c in Path('m0/analysis/name-coverage/extI_noreading.txt')
             .read_text(encoding='utf-8').strip()]
    sample = chars[:30]
    stat = {'pinyin': [], 'clue': [], 'none': [], 'error': []}
    for i, ch in enumerate(sample):
        try:
            h = fetch(ch)
            (OUT / ('sample_%02d_%s.html' % (i, ord(ch)))).write_text(h, encoding='utf-8')
            py, clues, txt = parse(h)
            if py:
                stat['pinyin'].append((ch, py))
                print('%s U+%05X 直接拼音: %s' % (ch, ord(ch), py))
            elif clues:
                stat['clue'].append((ch, clues))
                print('%s U+%05X 源字线索: %s' % (ch, ord(ch), clues))
            else:
                stat['none'].append(ch)
                print('%s U+%05X 无读音信息' % (ch, ord(ch)))
        except Exception as e:
            stat['error'].append(ch)
            print('%s ERROR %s' % (ch, e))
        time.sleep(0.4)
    print('\n=== 抽样统计(前30字) ===')
    for k, v in stat.items():
        print('%s: %d' % (k, len(v)))


if __name__ == '__main__':
    main()
