#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""haiku_input.py - Haiku 6083 键鼠注入适配器（复用 guestctl.py 协议层）。

背景
----
guestctl.py 的三台 profile（6080/6081/6082）都是 ReactOS，HMP monitor 走
AF_UNIX socket。Haiku 验证机（6083）是 qemu-system-x86_64，monitor 走 TCP
127.0.0.1:6604，VNC 端口 5904。本适配器：

  1. 给 guestctl.PROFILES 注册 6083，复用它的 VNC 握手 / KeyEvent / 字符映射 /
     坐标换算 / HMP 鼠标命令 / screendump 全部协议函数（行为与三台一致）。
  2. 只覆盖 hmp_connect / do_status 两处：monitor 从 AF_UNIX 改为 TCP。
  3. 不修改 guestctl.py 本体，owner 的三台 ReactOS 工具零改动。

用法（与 guestctl.py 完全同构）
----
  python3 haiku_input.py status
  python3 haiku_input.py key ctrl+c
  python3 haiku_input.py text "nihao" --no-enter
  python3 haiku_input.py click 100 200
  python3 haiku_input.py shot /tmp/shot.ppm
  python3 haiku_input.py script steps.json

注入纪律：owner 2026-12-19 授权 Haiku 验证机可用模拟键鼠，与手打等效，
注入结果计入实机验收，须留痕注入方式（fast/human）与 profile=6083。
"""
import argparse
import os
import socket
import struct
import sys
import time

import guestctl as g

PROFILE = "6083"
VNC_PORT = 5904
MONITOR_PORT = 6604

# 注册 Haiku profile，供 guestctl 的 vnc_connect / 坐标换算复用。
# monitor 字段填 TCP 端口标记，实际连接由本文件的 tcp_hmp_connect 完成。
g.PROFILES[PROFILE] = {
    "vnc_port": VNC_PORT,
    "monitor": "tcp:%d" % MONITOR_PORT,
    "disk": "haiku.qcow2",
}


def tcp_hmp_connect():
    """Haiku monitor 走 TCP（不是 AF_UNIX）。"""
    s = socket.create_connection(("127.0.0.1", MONITOR_PORT), timeout=5)
    s.settimeout(5)
    g.drain(s, wait=0.3)
    return s


# ---- VNC 原生鼠标通道（HMP usb-tablet 在 Haiku 上不生效时的备选）----
# PointerEvent 报文：msg type=5, button-mask(1), x(2), y(2)，坐标是屏幕像素。
def vnc_pointer(s, x, y, button_mask):
    s.sendall(struct.pack(">BBHH", 5, button_mask & 0xFF, x & 0xFFFF, y & 0xFFFF))


def vnc_click(s, x, y, button=1, double=False):
    """VNC 原生点击；button: 1=左 2=中 4=右。"""
    vnc_pointer(s, x, y, 0)            # 先移动（松开状态）
    time.sleep(0.08)
    for _ in range(2 if double else 1):
        vnc_pointer(s, x, y, button)   # 按下
        time.sleep(0.08)
        vnc_pointer(s, x, y, 0)        # 松开
        time.sleep(0.08)


def do_status(profile):
    sock = socket.socket()
    sock.settimeout(0.5)
    try:
        vnc_ok = sock.connect_ex(("127.0.0.1", VNC_PORT)) == 0
    finally:
        sock.close()
    sock = socket.socket()
    sock.settimeout(0.5)
    try:
        hmp_ok = sock.connect_ex(("127.0.0.1", MONITOR_PORT)) == 0
    finally:
        sock.close()
    print("profile=%s disk=haiku.qcow2 vnc=127.0.0.1:%d hmp=tcp:%d" %
          (profile, VNC_PORT, MONITOR_PORT))
    print("  VNC: %s   HMP: %s" %
          ("OK" if vnc_ok else "DOWN", "OK" if hmp_ok else "DOWN"))
    return 0 if vnc_ok and hmp_ok else 1


def main(argv=None):
    ap = argparse.ArgumentParser(description="Haiku 6083 键鼠注入（复用 guestctl 协议层）")
    ap.add_argument("--profile", choices=[PROFILE], default=PROFILE)
    ap.add_argument("--human", action="store_true", help="用真人节奏的按键延时")
    ap.add_argument("--vnc-mouse", action="store_true", help="鼠标走 VNC PointerEvent（HMP 不生效时用）")
    ap.add_argument("--verify-shot", metavar="PATH", help="每步后自动 screendump")
    sub = ap.add_subparsers(dest="op", required=True)

    sub.add_parser("status", help="查看 VNC/HMP 连接状态")
    p = sub.add_parser("key", help="组合键/单键，如 ctrl+c / enter")
    p.add_argument("combo")
    p = sub.add_parser("text", help="输入文本（ASCII；中文用拼音字母）")
    p.add_argument("text")
    p.add_argument("--no-enter", action="store_true")
    for op in ("move", "click", "dblclick", "rclick"):
        p = sub.add_parser(op)
        p.add_argument("x", type=int)
        p.add_argument("y", type=int)
    p = sub.add_parser("drag")
    p.add_argument("x1", type=int); p.add_argument("y1", type=int)
    p.add_argument("x2", type=int); p.add_argument("y2", type=int)
    p = sub.add_parser("shot")
    p.add_argument("path")
    p = sub.add_parser("script")
    p.add_argument("path")
    sub.add_parser("selftest", help="mock 协议层自测（不依赖真机）")

    args = ap.parse_args(argv)
    if args.op == "selftest":
        return g.selftest()
    if args.op == "status":
        return do_status(args.profile)

    timing = g.TIMING["human" if args.human else "fast"]
    vsock = hsock = None
    try:
        vsock, width, height = g.vnc_connect(PROFILE)
        hsock = tcp_hmp_connect()

        def verify():
            if args.verify_shot:
                g.screendump(hsock, args.verify_shot)

        if args.op == "key":
            g.emit_combo(vsock, args.combo, timing)
            print("key %s -> %s (screen %dx%d)" % (args.combo, PROFILE, width, height))
        elif args.op == "text":
            g.emit_text(vsock, args.text, not args.no_enter, timing)
            print("text %r -> %s (screen %dx%d)" % (args.text, PROFILE, width, height))
        elif args.op == "move":
            if args.vnc_mouse:
                vnc_pointer(vsock, args.x, args.y, 0)
                print("vnc move (%d,%d) screen %dx%d" % (args.x, args.y, width, height))
            else:
                ax, ay = g.act_mouse_move(hsock, args.x, args.y, width, height)
                print("move (%d,%d) -> abs(%d,%d) screen %dx%d" %
                      (args.x, args.y, ax, ay, width, height))
        elif args.op in ("click", "dblclick", "rclick"):
            if args.vnc_mouse:
                vbutton = 4 if args.op == "rclick" else 1
                vnc_click(vsock, args.x, args.y, vbutton, double=(args.op == "dblclick"))
                print("vnc %s (%d,%d) screen %dx%d" %
                      (args.op, args.x, args.y, width, height))
            else:
                button = "btn-right" if args.op == "rclick" else "btn-left"
                ax, ay = g.act_click(hsock, args.x, args.y, width, height,
                                     button, double=(args.op == "dblclick"))
                print("%s (%d,%d) -> abs(%d,%d) screen %dx%d" %
                      (args.op, args.x, args.y, ax, ay, width, height))
        elif args.op == "drag":
            ax1, ay1, ax2, ay2 = g.act_drag(
                hsock, args.x1, args.y1, args.x2, args.y2, width, height)
            print("drag (%d,%d)->(%d,%d) -> abs(%d,%d)->(%d,%d) screen %dx%d" %
                  (args.x1, args.y1, args.x2, args.y2,
                   ax1, ay1, ax2, ay2, width, height))
        elif args.op == "shot":
            path = g.screendump(hsock, args.path)
            print("screendump -> %s" % path)
        elif args.op == "script":
            g.run_script(args.path, vsock, hsock, width, height, timing, verify)
            return 0
        verify()
        return 0
    except Exception as exc:
        print("ERROR: %s: %s" % (type(exc).__name__, exc), file=sys.stderr)
        return 2
    finally:
        for s in (vsock, hsock):
            if s is not None:
                try:
                    s.close()
                except Exception:
                    pass


if __name__ == "__main__":
    sys.exit(main())
