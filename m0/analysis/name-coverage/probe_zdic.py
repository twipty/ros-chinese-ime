#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""探测 zdic.net 对冷僻字的读音覆盖与页面结构。"""
import urllib.request
import urllib.parse
import re
from pathlib import Path

UA = ('Mozilla/5.0 (Windows NT 10.0; Win64; x64) AppleWebKit/537.36 '
      '(KHTML, like Gecko) Chrome/126.0 Safari/537.36')
OUT = Path('m0/analysis/name-coverage/zdic')
OUT.mkdir(parents=True, exist_ok=True)


def fetch(url, timeout=30):
    req = urllib.request.Request(
        url, headers={'User-Agent': UA, 'Accept-Language': 'zh-CN,zh;q=0.9'})
    with urllib.request.urlopen(req, timeout=timeout) as r:
        return r.status, r.read().decode('utf-8', 'replace')


def main():
    try:
        st, robots = fetch('https://www.zdic.net/robots.txt')
        print('ROBOTS status', st)
        print(robots[:600])
    except Exception as e:
        print('ROBOTS ERROR', type(e).__name__, e)

    tests = [
        ('𮷶', 'extI_chai'),
        ('𲋎', 'extH_hong'),
        ('䶮', 'extA_yan'),
        ('𠮷', 'extB_ji'),
        ('中', 'control_zhong'),
    ]
    for ch, tag in tests:
        url = 'https://www.zdic.net/hans/' + urllib.parse.quote(ch)
        try:
            st, html = fetch(url)
            (OUT / (tag + '.html')).write_text(html, encoding='utf-8')
            title = re.search(r'<title>(.*?)</title>', html, re.S)
            hints = re.findall(r'(?:拼音|读音|pinyin)[^<\n]{0,50}', html, re.I)[:6]
            print('\n%s [%s] status=%s len=%d' % (ch, tag, st, len(html)))
            print('  title:', (title.group(1).strip()[:70] if title else 'NONE'))
            print('  hints:', hints)
        except Exception as e:
            print('\n%s [%s] ERROR %s %s' % (ch, tag, type(e).__name__, e))


if __name__ == '__main__':
    main()
