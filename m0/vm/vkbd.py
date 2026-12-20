#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""vkbd.py - Windows 上的纯 VNC 键盘注入（绕开 guestctl 的 AF_UNIX HMP 依赖）。
复用 guestctl.py 的 RFB 协议层，只连 VNC 发键，抓图仍走 hmp.py TCP monitor。
用法: python vkbd.py key <combo> | text <string> [--no-enter]
"""
import sys
import os
import guestctl as g

TIMING = g.TIMING["fast"]
g.SPECIAL["win"] = 0xFFEB
g.SPECIAL["super"] = 0xFFEB
g.SPECIAL["lwin"] = 0xFFEB

def main():
    args = sys.argv[1:]
    if not args:
        print("usage: vkbd.py key <combo> | text <string> [--no-enter]", file=sys.stderr)
        return 2
    op = args[0]
    vsock, w, h = g.vnc_connect("6080")
    try:
        if op in ("click", "dblclick"):
            x, y = int(args[1]), int(args[2])
            mask = 1  # left button
            def ptr(m):
                # RFB PointerEvent: type=5, padding=0, button-mask, x, y
                vsock.sendall(g.struct.pack(">BBBHH", 5, 0, m, x, y))
            clicks = 2 if op == "dblclick" else 1
            for _ in range(clicks):
                ptr(mask); __import__("time").sleep(0.05); ptr(0); __import__("time").sleep(0.08)
            print("%s (%d,%d) -> 6080 (%dx%d)" % (op, x, y, w, h))
            return 0
        if op == "key":
            g.emit_combo(vsock, args[1], TIMING)
            print("key %s -> 6080 (%dx%d)" % (args[1], w, h))
        elif op == "text":
            no_enter = "--no-enter" in args
            text = args[1]
            g.emit_text(vsock, text, not no_enter, TIMING)
            print("text %r -> 6080 (enter=%s)" % (text, not no_enter))
        else:
            print("unknown op %r" % op, file=sys.stderr)
            return 2
    finally:
        vsock.close()
    return 0

if __name__ == "__main__":
    sys.exit(main())
