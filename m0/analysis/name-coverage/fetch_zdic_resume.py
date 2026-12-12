#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""断点续抓：只抓 zdic/cache 中尚未缓存的字，短超时+并发，避免原脚本 25s*3 重试的拖沓。

策略：
  - 目标 = extI_noreading.txt 523 字 + 已缓存页面里解析出的源字线索
  - 已缓存则跳过；未缓存则并发抓取(默认 6  workers)，8s 超时、单次重试
  - 只写缓存 HTML，不解析；解析统一交给 parse_zdic_cache.py（单一事实源）

为何独立脚本：原 fetch_zdic_pinyin.py 串行 + 25s*3 超时，523 字跑了 28 分钟才 351。
"""
from __future__ import annotations

import re
import sys
import time
import urllib.parse
import urllib.request
from concurrent.futures import ThreadPoolExecutor, as_completed
from pathlib import Path

HERE = Path(__file__).resolve().parent
CACHE = HERE / 'zdic' / 'cache'
CACHE.mkdir(parents=True, exist_ok=True)
UA = ('Mozilla/5.0 (Windows NT 10.0; Win64; x64) AppleWebKit/537.36 '
      '(KHTML, like Gecko) Chrome/126.0 Safari/537.36')
TIMEOUT = 8
WORKERS = 6


def cached(ch: str) -> bool:
    return (CACHE / ('U%05X.html' % ord(ch))).exists()


def fetch_one(ch: str) -> tuple[str, bool]:
    key = CACHE / ('U%05X.html' % ord(ch))
    if key.exists():
        return ch, True
    url = 'https://www.zdic.net/hans/' + urllib.parse.quote(ch)
    for attempt in range(2):
        try:
            req = urllib.request.Request(
                url, headers={'User-Agent': UA, 'Accept-Language': 'zh-CN,zh;q=0.9'})
            with urllib.request.urlopen(req, timeout=TIMEOUT) as r:
                h = r.read().decode('utf-8', 'replace')
            key.write_text(h, encoding='utf-8')
            return ch, True
        except Exception:
            if attempt == 0:
                time.sleep(0.5)
    return ch, False


def clues_of(h: str) -> list[str]:
    body = re.sub(r'<script.*?</script>', '', h, flags=re.S)
    body = re.sub(r'<style.*?</style>', '', body, flags=re.S)
    txt = re.sub(r'<[^>]+>', ' ', body)
    c = re.findall(r'[“"]([^”"]{1,3})[”"]的类推简化字', txt)
    c += re.findall(r'同[“"]([^”"]{1,3})[”"]', txt)
    return [x.strip() for x in c if x.strip()]


def main() -> int:
    targets = [c for c in (HERE / 'extI_noreading.txt').read_text(encoding='utf-8').strip()]
    # 收集源字线索（从已缓存页面），一并纳入待抓
    sources = set()
    for p in CACHE.glob('U*.html'):
        try:
            for s in clues_of(p.read_text(encoding='utf-8')):
                if len(s) == 1:          # 源字须为单字；双字串跳过
                    sources.add(s)
        except Exception:
            pass
    todo = [c for c in targets if not cached(c)]
    todo_src = [c for c in sources if not cached(c)]
    alltodo = list(dict.fromkeys(todo + todo_src))
    print('目标主字 %d，已缓存 %d，待抓主字 %d；源字线索 %d（待抓 %d）'
          % (len(targets), len(targets) - len(todo), len(todo), len(sources), len(todo_src)))
    print('本次并发抓取 %d 字，workers=%d，timeout=%ds' % (len(alltodo), WORKERS, TIMEOUT))
    if not alltodo:
        print('缓存已完整，无需抓取')
        return 0
    ok = fail = 0
    t0 = time.time()
    with ThreadPoolExecutor(max_workers=WORKERS) as ex:
        futs = {ex.submit(fetch_one, ch): ch for ch in alltodo}
        for i, fut in enumerate(as_completed(futs), 1):
            ch, success = fut.result()
            if success:
                ok += 1
            else:
                fail += 1
            if i % 25 == 0:
                print('  ...%d/%d  ok=%d fail=%d  %.0fs'
                      % (i, len(alltodo), ok, fail, time.time() - t0))
                sys.stdout.flush()
    print('完成：成功 %d，失败 %d，用时 %.0fs' % (ok, fail, time.time() - t0))
    print('缓存总数：%d' % len(list(CACHE.glob('U*.html'))))
    return 0


if __name__ == '__main__':
    raise SystemExit(main())
