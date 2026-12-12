#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""从 zdic/cache 缓存页面离线解析读音，不联网。可反复运行，覆盖越多结果越全。"""
import csv
import html
import json
import re
from pathlib import Path

HERE = Path(__file__).resolve().parent
CACHE = HERE / 'zdic' / 'cache'
TONE_MAP = {
    'ā':'a','á':'a','ǎ':'a','à':'a','ē':'e','é':'e','ě':'e','è':'e',
    'ī':'i','í':'i','ǐ':'i','ì':'i','ō':'o','ó':'o','ǒ':'o','ò':'o',
    'ū':'u','ú':'u','ǔ':'u','ù':'u','ǖ':'v','ǘ':'v','ǚ':'v','ǜ':'v','ü':'v',
}
# 带调元音 -> (无调元音, 调号)。canonical 要求调号数字置于整个音节末尾。
TONE_DIGIT = {
    'ā':('a',1),'á':('a',2),'ǎ':('a',3),'à':('a',4),
    'ē':('e',1),'é':('e',2),'ě':('e',3),'è':('e',4),
    'ī':('i',1),'í':('i',2),'ǐ':('i',3),'ì':('i',4),
    'ō':('o',1),'ó':('o',2),'ǒ':('o',3),'ò':('o',4),
    'ū':('u',1),'ú':('u',2),'ǔ':('u',3),'ù':('u',4),
    'ǖ':('v',1),'ǘ':('v',2),'ǚ':('v',3),'ǜ':('v',4),'ü':('v',0),
}


def plain(s): return ''.join(TONE_MAP.get(c, c) for c in s.lower())


def numeric(s):
    """带调拼音 -> canonical 数字调(置于音节末尾)，如 dān->dan1、qiǎo->qiao3。"""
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


def cached(ch):
    p = CACHE / ('U%05X.html' % ord(ch))
    return p.read_text(encoding='utf-8') if p.exists() else None


def pinyin_of(h):
    m = re.search(r'class="meta-pinyin"[^>]*>\s*([^<]+)', h)
    if not m:
        return ''
    py = html.unescape(m.group(1)).strip()
    return py.split()[0].split('、')[0].strip() if py else ''


def clues_of(h):
    body = re.sub(r'<script.*?</script>', '', h, flags=re.S)
    body = re.sub(r'<style.*?</style>', '', body, flags=re.S)
    txt = html.unescape(re.sub(r'<[^>]+>', ' ', body))
    txt = re.sub(r'\s+', ' ', txt)
    c = re.findall(r'[“"]([^”"]{1,3})[”"]的类推简化字', txt)
    c += re.findall(r'同[“"]([^”"]{1,3})[”"]', txt)
    return [x.strip() for x in c if x.strip()]


def variant_recover(results, targets):
    """变体链兜底：读 unihan_variant_report.json，把能导出普通话读音的字补进 results。

    kMandarin 形如 'xǐ'；kHanyuPinyin 形如 '64267.010:xǐ'（取冒号后）。仅当该字
    目前仍非 ok 且变体源字确有读音时才采用，标注 method='unihan_variant:<源字码点>'。
    这类是变体关系推导，可靠性低于页面直接读音，需人工抽查。
    """
    p = HERE / 'unihan_variant_report.json'
    if not p.exists():
        return 0
    det = json.loads(p.read_text(encoding='utf-8')).get('detail', {})
    added = 0
    for cp_hex, info in det.items():
        ch = info['char']
        if ch not in targets or results.get(ch, {}).get('status') == 'ok':
            continue
        for scp, s in info.get('sources', {}).items():
            py = (s.get('kMandarin') or '').strip()
            py = py.split()[0] if py else ''
            if not py:
                hp = (s.get('kHanyuPinyin') or '').strip()
                py = hp.split(':')[-1].split()[0].strip() if ':' in hp and hp.split(':')[-1].strip() else ''
            if not py:
                xh = (s.get('kXHC1983') or '').strip()
                py = xh.split()[-1].split(':')[-1].strip() if xh else ''
            if py:
                results[ch] = {'cp': 'U+%05X' % ord(ch), 'pinyin_tone': py,
                               'pinyin_plain': plain(py), 'pinyin_numeric': numeric(py),
                               'method': 'unihan_variant:' + scp, 'status': 'ok'}
                added += 1
                break
    return added


def main():
    targets = [c for c in (HERE/'extI_noreading.txt').read_text(encoding='utf-8').strip()]
    results = {}
    for ch in targets:
        h = cached(ch)
        if h is None:
            results[ch] = {'cp':'U+%05X'%ord(ch), 'status':'pending'}
            continue
        clues = [s for s in clues_of(h) if len(s) == 1]   # 源字须为单字
        py = pinyin_of(h)
        if py:
            results[ch] = {'cp':'U+%05X'%ord(ch), 'pinyin_tone':py,
                           'pinyin_plain':plain(py), 'pinyin_numeric':numeric(py),
                           'method':'direct', 'status':'ok'}
        else:
            for src in clues:
                sh = cached(src)
                if sh:
                    spy = pinyin_of(sh)
                    if spy:
                        results[ch] = {'cp':'U+%05X'%ord(ch), 'pinyin_tone':spy,
                                       'pinyin_plain':plain(spy), 'pinyin_numeric':numeric(spy),
                                       'method':'source:'+src, 'status':'ok'}
                        break
            else:
                results[ch] = {'cp':'U+%05X'%ord(ch), 'status':'no_reading',
                               'clues':clues}

    # 变体链兜底（在汉典缓存解析之后、统计之前）
    v_added = variant_recover(results, set(targets))
    if v_added:
        print('  变体链兜底补入 %d 字' % v_added)

    ok=[c for c,d in results.items() if d['status']=='ok']
    direct=[c for c in ok if results[c]['method']=='direct']
    sourced=[c for c in ok if results[c]['method'].startswith('source:')]
    pending=[c for c,d in results.items() if d['status']=='pending']
    none=[c for c,d in results.items() if d['status']=='no_reading']

    with (HERE/'zdic_pinyin.csv').open('w',encoding='utf-8',newline='') as f:
        w=csv.writer(f)
        w.writerow(['character','cp','pinyin_tone','pinyin_plain','pinyin_numeric','method','status'])
        for ch in sorted(results,key=ord):
            d=results[ch]
            w.writerow([ch,d['cp'],d.get('pinyin_tone',''),d.get('pinyin_plain',''),
                        d.get('pinyin_numeric',''),d.get('method',''),d['status']])
    payload={'source':'https://www.zdic.net/hans/<char>',
             'total':len(targets),'ok':len(ok),'direct':len(direct),
             'source_resolved':len(sourced),'no_reading':len(none),'pending':len(pending),
             'note':'pinyin_tone带声调; pinyin_numeric为canonical数字调; 源字类比需人工抽查',
             'chars':results}
    (HERE/'zdic_pinyin.json').write_text(json.dumps(payload,ensure_ascii=False,indent=2),encoding='utf-8')
    print('目标 %d | 有读音 %d (直接 %d + 源字 %d) | 无读音 %d | 待抓 %d'
          %(len(targets),len(ok),len(direct),len(sourced),len(none),len(pending)))
    print('已写出 zdic_pinyin.csv / zdic_pinyin.json')


if __name__=='__main__':
    main()
