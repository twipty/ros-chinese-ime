# -*- coding: utf-8 -*-
"""核查：评估发现的姓名生僻字里有哪些未入字库，现有补字/权重计划是否覆盖。"""
import sys, json, csv
from collections import Counter
sys.path.insert(0, 'm0/analysis/name-coverage')
from evaluate import load_pipa, load_rubus

ROOT = 'm0/analysis/name-coverage/'
pipa = load_pipa()
r86 = load_rubus('RosXingMa-Pack-Shape86-v1.0.0')
r98 = load_rubus('RosXingMa-Pack-Shape98-v1.0.0')
pipa_cp = set(pipa['entries'])
r86_cp = set(r86['singles'])
r98_cp = set(r98['singles'])
print('当前字库: 枇杷 %d / 形86 %d / 形98 %d' % (len(pipa_cp), len(r86_cp), len(r98_cp)))

# 汇总所有评估中出现的字（排除 PUA，PUA 是身份证私有码，不属于正规字库）
allchars = {}
for f in ['results.json', 'results_vurls.json', 'results_alipay_gb18030.json']:
    d = json.load(open(ROOT + f, encoding='utf-8'))
    for sname, res in d['sets'].items():
        for r in res['rows']:
            cp = int(r['cp'].replace('U+', ''), 16)
            if 0xE000 <= cp <= 0xF8FF:
                continue
            allchars.setdefault(cp, {'char': r['char'], 'cp': cp,
                                     'block': r['block'], 'sets': set()})
            tag = f.replace('.json', '').replace('results', '') + ':' + sname
            allchars[cp]['sets'].add(tag)

fill = {ord(row['character']): row
        for row in csv.DictReader(open(ROOT + 'fill_chars.csv', encoding='utf-8'))}

miss_p = {cp: v for cp, v in allchars.items() if cp not in pipa_cp}
miss86 = {cp: v for cp, v in allchars.items() if cp not in r86_cp}
miss98 = {cp: v for cp, v in allchars.items() if cp not in r98_cp}
none3 = {cp: v for cp, v in allchars.items()
         if cp not in pipa_cp and cp not in r86_cp and cp not in r98_cp}
print('评估涉及正式CJK字(去重,非PUA):', len(allchars))
print('  枇杷未入表:', len(miss_p))
print('  形86未入表:', len(miss86))
print('  形98未入表:', len(miss98))
print('  三表皆无 :', len(none3))

print('\n=== fill_chars.csv %d 字核验 ===' % len(fill))
fill_in = [cp for cp in fill if cp in pipa_cp]
fill_new = [cp for cp in fill if cp not in pipa_cp]
print('其中已在枇杷表(不该补):', len(fill_in), [hex(c) for c in fill_in])
print('确实未入表(真补字)   :', len(fill_new))
fill_in_eval = [cp for cp in fill_new if cp in miss_p]
fill_not_eval = [cp for cp in fill_new if cp not in miss_p]
print('  属于本次评估缺口      :', len(fill_in_eval))
print('  评估清单外(支付宝独有):', len(fill_not_eval))

cov = len(fill_in_eval)
print('\n枇杷未入表缺口 %d 字 → 补字表覆盖 %d 字 (%.1f%%)，仍未覆盖 %d 字'
      % (len(miss_p), cov, cov / len(miss_p) * 100, len(miss_p) - cov))

uncov = [cp for cp in miss_p if cp not in fill]
srcc = Counter()
for cp in uncov:
    for s in allchars[cp]['sets']:
        srcc[s.split(':')[0]] += 1
print('\n仍未覆盖字来源集合分布:', dict(srcc))
print('仍未覆盖字分块:', dict(Counter(allchars[cp]['block'] for cp in uncov)))

# 三表皆无的字明细
print('\n=== 三表皆无明细(前30) ===')
for cp, v in sorted(none3.items())[:30]:
    print(' ', v['char'], hex(cp), v['block'])
print('三表皆无共', len(none3), '字')

# 已有读音、但未入表、却不在补字表里的（可立即补的遗漏）
# 从 vurls 与 alipay 的 pinyin 字段看
ready = [cp for cp in miss_p if cp not in fill and allchars[cp].get('pinyin')]
print('\n未入表且评估里已带拼音信息、但补字表未收:', len(ready))

# 权重表 690 字是否全部已入表（即只调权、不加字）
import csv as _csv
wrows = list(_csv.DictReader(open(ROOT + 'name_freq_override.csv', encoding='utf-8')))
w_not_in = [r for r in wrows if ord(r['character']) not in pipa_cp]
print('\n权重表 %d 字中未入表的:' % len(wrows), len(w_not_in))

# 𠮷 个案核实
for ch in ['𠮷', '䶮']:
    cp = ord(ch)
    print('%s U+%05X 枇杷=%s 形86=%s 形98=%s' %
          (ch, cp, cp in pipa_cp, cp in r86_cp, cp in r98_cp))