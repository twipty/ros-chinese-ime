#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""guestctl_e2e_test.py - guestctl 端到端闭环测试（mock VNC + mock HMP）。

不依赖真机：在本机临时端口起一个最小 RFB 服务端、在临时路径起一个最小
HMP unix socket 服务端，把 guestctl.PROFILES['6080'] 临时改指向它们，然后
真实走 vnc_connect / hmp_connect / CLI main()，验证：

  1. 键盘注入：text/key 的 KeyEvent 字节流正确（含 Shift 丢字修复）
  2. 鼠标注入：click/drag 的 HMP 命令正确、坐标按比例换算
  3. 抓帧：shot 走 HMP screendump 且校验文件生成
  4. 脚本编排：script 多步骤按序执行

运行: python3 guestctl_e2e_test.py
退出码 0 全过，1 有失败。
"""
import os
import socket
import socketserver
import struct
import sys
import tempfile
import threading

import guestctl

TMP_DIR = os.environ.get("TMPDIR") or os.path.join(
    os.path.expanduser("~"), ".workbuddy", "tmp")
os.makedirs(TMP_DIR, exist_ok=True)


class VncHandler(socketserver.StreamRequestHandler):
    """最小 RFB 3.8 服务端：握手 + 收集 KeyEvent。"""
    def handle(self):
        self.server.events = []
        try:
            self.wfile.write(b"RFB 003.008\n"); self.wfile.flush()
        except (BrokenPipeError, ConnectionResetError):
            return  # status 探测：连上即断，非真实握手
        ver = self.rfile.read(12)
        if not ver:
            return  # 同上，客户端未完成版本协商
        self.wfile.write(bytes([1, 1])); self.wfile.flush()      # 1 种安全类型: None
        sec = self.rfile.read(1)
        self.wfile.write(struct.pack(">I", 0)); self.wfile.flush()  # 安全结果 OK
        shared = self.rfile.read(1)
        self.wfile.write(struct.pack(">HH", 1024, 768) + b"\x00" * 16 +
                         struct.pack(">I", 4) + b"mock"); self.wfile.flush()
        while True:
            hdr = self.rfile.read(1)
            if not hdr:
                break
            if hdr[0] != 4:  # 只处理 KeyEvent
                break
            body = self.rfile.read(7)
            if len(body) < 7:
                break
            down, sym = struct.unpack(">BxxI", body)
            self.server.events.append((down, sym))


class HmpHandler(socketserver.StreamRequestHandler):
    """最小 HMP 服务端：收集命令，screendump 时落地假 ppm。"""
    def handle(self):
        self.server.commands = []
        self.wfile.write(b"QEMU 9.0.0 monitor - type 'help'\n"); self.wfile.flush()
        while True:
            line = self.rfile.readline()
            if not line:
                break
            cmd = line.decode(errors="replace").strip()
            if not cmd:
                continue
            self.server.commands.append(cmd)
            if cmd.startswith("screendump "):
                path = cmd[len("screendump "):].strip()
                with open(path, "wb") as fh:
                    fh.write(b"P6\n1 1\n255\n\x00\x00\x00")


class ReuseTCP(socketserver.TCPServer):
    allow_reuse_address = True


def check(name, cond, checks):
    checks.append((name, bool(cond)))
    print("  %s %s" % ("PASS" if cond else "FAIL", name))


def main():
    checks = []
    workdir = tempfile.mkdtemp(prefix="guestctl-e2e-", dir=TMP_DIR)
    ppm = os.path.join(workdir, "shot.ppm")

    vnc = ReuseTCP(("127.0.0.1", 0), VncHandler)
    vnc_port = vnc.server_address[1]
    hmp_path = os.path.join(workdir, "monitor.sock")
    hmp = socketserver.UnixStreamServer(hmp_path, HmpHandler)

    tv = threading.Thread(target=vnc.serve_forever, daemon=True)
    th = threading.Thread(target=hmp.serve_forever, daemon=True)
    tv.start(); th.start()

    orig = dict(guestctl.PROFILES["6080"])
    guestctl.PROFILES["6080"] = {
        "vnc_port": vnc_port, "monitor": hmp_path, "disk": "mock.qcow2"}

    try:
        # 1) status 应认出 mock 端点
        rc = guestctl.main(["--profile", "6080", "status"])
        check("status 识别 mock VNC/HMP 均 OK", rc == 0, checks)

        # 2) text 注入：':A' = [shift, ';', ';', unshift, shift, 'a', 'a', unshift] + enter
        vnc.events = []
        rc = guestctl.main(["--profile", "6080", "text", ":A"])
        ev = vnc.events
        S = guestctl.SHIFT_KEYSYM
        expect = [(1, S), (1, ord(";")), (0, ord(";")), (0, S),
                  (1, S), (1, ord("a")), (0, ord("a")), (0, S),
                  (1, 0xFF0D), (0, 0xFF0D)]
        check("text ':A' 端到端 KeyEvent 正确（含 Shift 修复+回车）",
              rc == 0 and ev == expect, checks)

        # 3) key 组合键
        vnc.events = []
        guestctl.main(["--profile", "6080", "key", "ctrl+c"])
        ev = vnc.events
        check("key ctrl+c 端到端正确",
              ev == [(1, 0xFFE3), (1, ord("c")), (0, ord("c")), (0, 0xFFE3)],
              checks)

        # 4) click 坐标自适应（1024x768 屏幕，点中心 -> 0x3fff,0x3fff）
        hmp.commands = []
        guestctl.main(["--profile", "6080", "click", "512", "384"])
        cmds = hmp.commands
        check("click 坐标换算为 1024x768 中点",
              cmds[0] == "mouse_move 16383 16383" and
              "mouse_button btn-left" in cmds and
              "mouse_button release btn-left" in cmds, checks)

        # 5) dblclick 两次按下
        hmp.commands = []
        guestctl.main(["--profile", "6080", "dblclick", "100", "200"])
        check("dblclick 含两次 btn-left 按下",
              hmp.commands.count("mouse_button btn-left") == 2, checks)

        # 6) drag 有中间移动步与按下/松开
        hmp.commands = []
        guestctl.main(["--profile", "6080", "drag", "0", "0", "1024", "768"])
        moves = [c for c in hmp.commands if c.startswith("mouse_move")]
        check("drag 含起点+中间步+终点移动且首尾按键成对",
              len(moves) >= 3 and moves[0] == "mouse_move 0 0" and
              moves[-1] == "mouse_move 32767 32767" and
              hmp.commands.count("mouse_button btn-left") == 1 and
              "mouse_button release btn-left" in hmp.commands, checks)

        # 7) shot 走 screendump 且校验文件
        if os.path.exists(ppm):
            os.remove(ppm)
        hmp.commands = []
        rc = guestctl.main(["--profile", "6080", "shot", ppm])
        check("shot 经 HMP screendump 且落地文件",
              rc == 0 and os.path.exists(ppm) and
              any(c == "screendump %s" % ppm for c in hmp.commands), checks)

        # 8) script 多步骤编排
        spec = {"steps": [
            {"op": "text", "value": "hi", "enter": False},
            {"op": "key", "value": "enter"},
            {"op": "click", "x": 10, "y": 20},
            {"op": "sleep", "seconds": 0},
        ]}
        spath = os.path.join(workdir, "steps.json")
        with open(spath, "w", encoding="utf-8") as fh:
            import json
            json.dump(spec, fh)
        vnc.events = []
        hmp.commands = []
        rc = guestctl.main(["--profile", "6080", "script", spath])
        check("script 按序执行 text+key+click（4 步）",
              rc == 0 and
              [d for d, _ in vnc.events] != [] and
              hmp.commands[0].startswith("mouse_move"), checks)
        check("script text+key 共产生 6 个 KeyEvent（hi 4 + enter 2）",
              len(vnc.events) == 6, checks)
    finally:
        guestctl.PROFILES["6080"] = orig
        vnc.shutdown(); vnc.server_close()
        hmp.shutdown(); hmp.server_close()

    failed = [n for n, ok in checks if not ok]
    print("\ne2e: %d/%d passed" % (len(checks) - len(failed), len(checks)))
    if failed:
        print("FAILED: " + ", ".join(failed))
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
