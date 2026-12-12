#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""对汉典仍未解决的 298 字，查 Unihan 官方单字接口，提取变体(variant)字段，
再对源字用本地 Unihan_Readings 查 kMandarin。目标：走通"变体链 -> 源字读音"。

输出：unihan_variant_report.json + 控制台统计。
"""
from __future__ import annotations

import json
import re
import ssl
import time
import urllib.request
from concurrent.futures import ThreadPoolExecutor, as_completed
from pathlib import Path

HERE = Path(__file__).resolve().parent
CTX = ssl.create_default_context()
CTX.check_hostname = False
CTX.verify_mode = ssl.CERT_NONE
UA = ('Mozilla/5.0 (Windows NT 10.0; Win64; x64) AppleWebKit/537.36 '
      '(KHTML, like Gecko) Chrome/126.0 Safari/537.36')
VAR_FIELDS = ('kTraditionalVariant', 'kSimplifiedVariant',
              'kSemanticVariant', 'kZVariant')


def load_readings():
    km = {}
    for line in (HERE / 'Unihan_Readings_18.txt').open(encoding='utf-8'):
        if line.startswith('#') or '\t' not in line:
            continue
        cp, f, val = line.rstrip('\n').split('\t', 2)
        if f in ('kMandarin', 'kHanyuPinyin', 'kXHC1983', 'kCantonese'):
            km.setdefault(int(cp[2:], 16), {})[f] = val
    return km


def fetch_fields(cp):
    """返回 {field: value} 仅 variant 字段。"""
    url = 'https://www.unicode.org/cgi-bin/GetUnihanData.pl?codepoint=%X' % cp
    req = urllib.request.Request(url, headers={'User-Agent': UA})
    with urllib.request.urlopen(req, timeout=12, context=CTX) as r:
        h = r.read().decode('utf-8', 'replace')
    out = {}
    # 结构: <td><a ...>kField</a></td><td><code><a ...>U+XXXX</a></code></td>
    for m in re.finditer(r'>\s*(k[A-Za-z]+)\s*</a>\s*</td>\s*<td[^>]*>(.*?)</td>', h, re.S):
        f, val = m.group(1), re.sub(r'<[^>]+>', '', m.group(2))
        if f in VAR_FIELDS:
            out[f] = re.sub(r'\s+', ' ', val).strip()
    return out


def parse_variant_cps(val):
    return [int(x, 16) for x in re.findall(r'U\+([0-9A-Fa-f]{4,6})', val)]


def main():
    targets = [ord(c) for c in (HERE / 'zdic_unresolved.txt').read_text(encoding='utf-8').strip()]
    readings = load_readings()
    report = {}
    ok = err = 0
    t0 = time.time()
    with ThreadPoolExecutor(max_workers=5) as ex:
        futs = {ex.submit(fetch_fields, cp): cp for cp in targets}
        for i, fut in enumerate(as_completed(futs), 1):
            cp = futs[fut]
            try:
                vf = fut.result()
                ok += 1
            except Exception:
                vf = {}
                err += 1
            srcs = {}
            for f, val in vf.items():
                for scp in parse_variant_cps(val):
                    rd = readings.get(scp, {})
                    srcs.setdefault('U+%04X' % scp, {
                        'char': chr(scp), 'field': f,
                        'kMandarin': rd.get('kMandarin', ''),
                        'kHanyuPinyin': rd.get('kHanyuPinyin', ''),
                        'kXHC1983': rd.get('kXHC1983', '')})
            if srcs:
                report['U+%04X' % cp] = {'char': chr(cp), 'sources': srcs}
            if i % 30 == 0:
                print('  ...%d/%d ok=%d err=%d %.0fs' % (i, len(targets), ok, err, time.time() - t0), flush=True)
    # 统计：有变体 + 源字有普通话读音
    with_var = len(report)
    usable = 0
    for cp_hex, d in report.items():
        if any(s['kMandarin'] or s['kHanyuPinyin'] or s['kXHC1983'] for s in d['sources'].values()):
            usable += 1
    print('\n=== 结果 ===')
    print('查询 %d 字，成功 %d，失败 %d' % (len(targets), ok, err))
    print('有变体字段: %d' % with_var)
    print('变体链可导出普通话读音: %d' % usable)
    (HERE / 'unihan_variant_report.json').write_text(
        json.dumps({'total': len(targets), 'with_variant': with_var,
                    'usable': usable, 'detail': report}, ensure_ascii=False, indent=2),
        encoding='utf-8')
    print('已写出 unihan_variant_report.json')


if __name__ == '__main__':
    main()
