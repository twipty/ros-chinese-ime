#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""快速探测：3 个代表字 x 多源在线字典，8s 超时，直接输出可达性与拼音命中。"""
import html
import re
import ssl
import urllib.parse
import urllib.request

CTX = ssl.create_default_context()
CTX.check_hostname = False
CTX.verify_mode = ssl.CERT_NONE
UA = ('Mozilla/5.0 (Windows NT 10.0; Win64; x64) AppleWebKit/537.36 '
      '(KHTML, like Gecko) Chrome/126.0 Safari/537.36')

SOURCES = [
    ('康熙字典网', 'https://kangxizidian.com/{q}'),
    ('维基词典', 'https://zh.wiktionary.org/wiki/{q}'),
    ('ctext字典', 'https://ctext.org/dictionary.pl?if=gb&char={q}'),
    ('汉字笔顺', 'https://www.hanyuchaizi.com/{hx}'),
    ('Unihan官方', 'https://www.unicode.org/cgi-bin/GetUnihanData.pl?codepoint={hx}'),
]
CHARS = ['𮯽', '𮰀', '𮯹']


def fetch(url):
    req = urllib.request.Request(url, headers={'User-Agent': UA,
                                               'Accept-Language': 'zh-CN,zh;q=0.9'})
    with urllib.request.urlopen(req, timeout=8, context=CTX) as r:
        return r.read().decode('utf-8', 'replace')


def visible(h):
    h = re.sub(r'<script.*?</script>', '', h, flags=re.S)
    h = re.sub(r'<style.*?</style>', '', h, flags=re.S)
    return re.sub(r'\s+', ' ', html.unescape(re.sub(r'<[^>]+>', ' ', h)))


def pinyin_hits(t):
    out = []
    for m in re.finditer(r'(?:[Pp]inyin|拼音|注音|读音)[：:\s]{0,4}'
                         r'([a-zA-Z\u00fc\u01d6\u01d8\u01da\u01dc'
                         r'\u0101-\u01ff\u3100-\u312f]{1,16})', t):
        out.append(m.group(1))
    for m in re.finditer(r'[（(]\s*([a-zA-Z\u00fc]{2,9}[1-4]?)\s*[）)]', t):
        out.append(m.group(1))
    return list(dict.fromkeys(out))


def main():
    for name, tpl in SOURCES:
        line = []
        for ch in CHARS:
            url = tpl.format(q=urllib.parse.quote(ch), hx='%X' % ord(ch))
            try:
                h = fetch(url)
                pys = pinyin_hits(visible(h))
                line.append('%s:%s' % (ch, ('/'.join(pys[:2]) if pys else '无')))
            except Exception as e:
                line.append('%s:ERR' % ch)
        print('%-10s %s' % (name, ' | '.join(line)), flush=True)


if __name__ == '__main__':
    main()
