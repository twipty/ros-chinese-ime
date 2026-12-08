#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""guestctl.py - ReactOS guest 统一键鼠注入控制器（6080 / 6081 / 6082）。

背景
----
项目原有 vnc_key.py（仅键盘、硬编码 5901、Shift 丢字）与 vm-doubleclick.py
（仅鼠标、硬编码 monitor.sock、屏幕尺寸写死 800x600）各自为战，且只覆盖 6080。
本工具统一三台 profile，并逐条修复三个历史坑：

  坑 1「只支持 6080」：PROFILES 按 profile 自动选 VNC 端口与 HMP socket。
  坑 2「Shift 丢字」：凡需上档的字符（含大写字母）一律「显式按住 Shift +
      敲基键」，绝不依赖 QEMU 自行施加 Shift；基键映射见 SHIFT_BASE。
  坑 3「坐标不准」：鼠标屏幕尺寸从 VNC ServerInit 的 width/height 读取，
      按比例换算到 usb-tablet 的 0..0x7fff，不再写死 800x600。

抓帧一律走 HMP screendump（只读），不读 VNC framebuffer，绕开 ServerInit
bpp=0 的老坑；因此 VNC 连接只发 KeyEvent，不协商像素格式、不 SetEncodings。

用法
----
  python3 guestctl.py --profile 6080 status
  python3 guestctl.py --profile 6080 key ctrl+c
  python3 guestctl.py --profile 6081 text "nihao"          # 输入后回车
  python3 guestctl.py --profile 6081 text "nihao" --no-enter
  python3 guestctl.py --profile 6082 dblclick 100 200
  python3 guestctl.py --profile 6080 drag 100 200 300 400
  python3 guestctl.py --profile 6080 shot /tmp/shot.ppm
  python3 guestctl.py --profile 6080 script steps.json
  python3 guestctl.py selftest                              # mock 协议层自测

全局选项
--------
  --profile  6080|6081|6082   默认 6080
  --human    用真人节奏的按键延时（默认 fast 节奏，尽快跑完）
  --verify-shot PATH         每步操作后自动 screendump 到 PATH，便于前后对比
"""

import argparse
import json
import os
import socket
import struct
import sys
import time

VM_DIR = os.path.dirname(os.path.abspath(__file__))

# 坑 1 修复：三台 profile 的 VNC 端口 / HMP socket / 磁盘一一对应，与
# start-vm.sh 的 profile 表保持一致，避免 vnc_key.py 那种硬编码 5901。
PROFILES = {
    "6080": {"vnc_port": 5901, "monitor": "monitor.sock",      "disk": "reactos.qcow2"},
    "6081": {"vnc_port": 5902, "monitor": "monitor-6081.sock", "disk": "reactos-nightly.qcow2"},
    "6082": {"vnc_port": 5903, "monitor": "monitor-6082.sock", "disk": "reactos-stable.qcow2"},
}

# RFB keysym：控制键与功能键。名字用于 key/script，单字符走 map_char。
SPECIAL = {
    "enter": 0xFF0D, "ret": 0xFF0D, "return": 0xFF0D,
    "esc": 0xFF1B, "escape": 0xFF1B,
    "back": 0xFF08, "backspace": 0xFF08, "bs": 0xFF08,
    "tab": 0xFF09, "space": 0x20, "spc": 0x20,
    "ctrl": 0xFFE3, "control": 0xFFE3,
    "shift": 0xFFE1, "alt": 0xFFE9,
    "up": 0xFF52, "down": 0xFF54, "left": 0xFF51, "right": 0xFF53,
    "home": 0xFF50, "end": 0xFF57, "pgup": 0xFF55, "pgdn": 0xFF56,
    "del": 0xFFFF, "delete": 0xFFFF, "insert": 0xFF63,
}
for _i in range(1, 13):
    SPECIAL["f%d" % _i] = 0xFFBD + _i

SHIFT_KEYSYM = 0xFFE1

# 坑 2 修复：需要上档的字符 -> 其在美式 104 键上的「非上档基键」。
# 大写字母在 map_char 里单独处理（A -> shift + a）。
SHIFT_BASE = {
    "!": "1", "@": "2", "#": "3", "$": "4", "%": "5", "^": "6",
    "&": "7", "*": "8", "(": "9", ")": "0",
    "_": "-", "+": "=", "{": "[", "}": "]", "|": "\\",
    ":": ";", '"': "'", "<": ",", ">": ".", "?": "/", "~": "`",
}

# 无需 Shift 的可打印符号（含空格）。基键本身就是这些。
NO_SHIFT_SYMBOLS = set("`-=[]\\;',./ ")

MOD_ORDER = ("ctrl", "shift", "alt")

# fast 节奏尽快跑完；--human 用更接近真人的节奏，便于输入法按键节奏相关复现。
TIMING = {
    "fast":  {"down": 0.02, "up": 0.03, "mod": 0.02, "inter": 0.0},
    "human": {"down": 0.06, "up": 0.09, "mod": 0.05, "inter": 0.04},
}


# ---------------------------------------------------------------- 协议层
# 以下函数只依赖 socket-like 对象（recv/sendall/settimeout），便于 selftest
# 用 FakeSocket 做闭环断言，不需要真机、不需要开线程/端口。

def recv_exact(s, n):
    """精确读取 n 字节，避免原 handshake 用 recv(4096) 一次读导致的截断/粘包。"""
    buf = b""
    while len(buf) < n:
        chunk = s.recv(n - len(buf))
        if not chunk:
            raise RuntimeError("连接关闭：期望 %d 字节，实收 %d" % (n, len(buf)))
        buf += chunk
    return buf


def vnc_handshake_sock(s):
    """在已连接的 socket 上完成 RFB 握手，返回 (width, height)。

    只读 ServerInit 的 width/height（坑 3 的数据来源），不解析 pixelformat、
    不发 SetPixelFormat/SetEncodings，从而绕开 ServerInit bpp=0 老坑。
    """
    s.settimeout(5)
    banner = recv_exact(s, 12)
    if not banner.startswith(b"RFB "):
        raise RuntimeError("非法 VNC banner: %r" % banner)
    s.sendall(b"RFB 003.008\n")
    count = recv_exact(s, 1)[0]
    types = recv_exact(s, count)
    if 1 not in types:
        raise RuntimeError("VNC 无 'None' 安全类型: %r" % list(types))
    s.sendall(bytes([1]))
    result = struct.unpack(">I", recv_exact(s, 4))[0]
    if result != 0:
        raise RuntimeError("VNC 安全协商失败: code=%d" % result)
    s.sendall(bytes([1]))  # shared
    init = recv_exact(s, 24)  # width(2) height(2) pixelformat(16) name_len(4)
    width, height = struct.unpack(">HH", init[:4])
    name_len = struct.unpack(">I", init[20:24])[0]
    if name_len:
        recv_exact(s, name_len)
    return width, height


def key_event(s, sym, down):
    """发一个 RFB KeyEvent（msg type=4）。"""
    s.sendall(struct.pack(">BBHI", 4, 1 if down else 0, 0, sym))


def tap(s, sym, timing):
    key_event(s, sym, True)
    time.sleep(timing["down"])
    key_event(s, sym, False)
    time.sleep(timing["up"])


# ---------------------------------------------------------------- 字符映射
def map_char(ch):
    """单字符 -> (keysym, need_shift)。不可打印/非 ASCII 抛错。

    need_shift=True 时调用方必须显式按住 Shift 再敲 keysym（坑 2 核心）。
    """
    if ch in SPECIAL:
        return SPECIAL[ch], False
    if "a" <= ch <= "z":
        return ord(ch), False
    if "A" <= ch <= "Z":
        return ord(ch.lower()), True  # 大写 = Shift + 小写基键
    if ch.isdigit():
        return ord(ch), False
    if ch in SHIFT_BASE:
        return ord(SHIFT_BASE[ch]), True
    if ch in NO_SHIFT_SYMBOLS:
        return ord(ch), False
    raise ValueError("不支持的字符 %r (U+%04X)；中文请用拼音字母输入" % (ch, ord(ch)))


def emit_text(s, text, enter, timing):
    """逐字符输入文本；enter=True 时末尾补回车。"""
    for ch in text:
        if ch in ("\n", "\r"):
            continue
        sym, shifted = map_char(ch)
        if shifted:
            key_event(s, SHIFT_KEYSYM, True)
            time.sleep(timing["mod"])
            tap(s, sym, timing)
            key_event(s, SHIFT_KEYSYM, False)
            time.sleep(timing["mod"])
        else:
            tap(s, sym, timing)
        if timing["inter"]:
            time.sleep(timing["inter"])
    if enter:
        tap(s, SPECIAL["enter"], timing)


def emit_combo(s, combo, timing):
    """组合键，如 ctrl+c / shift+ctrl+s。修饰键按下->敲键->逆序松开。"""
    parts = [p for p in combo.lower().split("+") if p]
    mods = [p for p in parts if p in MOD_ORDER]
    mods.sort(key=MOD_ORDER.index)  # 固定 ctrl -> shift -> alt 顺序
    keys = [p for p in parts if p not in MOD_ORDER]
    if not keys:
        raise ValueError("组合键没有主键: %r" % combo)
    for m in mods:
        key_event(s, SPECIAL[m], True)
        time.sleep(timing["mod"])
    held_shift = "shift" in mods
    for k in keys:
        sym, shifted = map_char(k)
        if shifted and not held_shift:
            key_event(s, SHIFT_KEYSYM, True)
            time.sleep(timing["mod"])
            tap(s, sym, timing)
            key_event(s, SHIFT_KEYSYM, False)
            time.sleep(timing["mod"])
        else:
            tap(s, sym, timing)
    for m in reversed(mods):
        key_event(s, SPECIAL[m], False)
        time.sleep(timing["mod"])


# ---------------------------------------------------------------- HMP 命令
def hmp_mouse_move_cmd(ax, ay):
    return "mouse_move %d %d" % (ax, ay)


def hmp_mouse_button_cmd(button):
    return "mouse_button %s" % button


# 坑 3 修复：按比例换算；w/h 来自 VNC ServerInit，不再写死 800x600。
def abs_coord(x, y, width, height):
    ax = max(0, min(0x7FFF, int(x / float(width) * 0x7FFF)))
    ay = max(0, min(0x7FFF, int(y / float(height) * 0x7FFF)))
    return ax, ay


# ---------------------------------------------------------------- 连接层
def vnc_connect(profile):
    info = PROFILES[profile]
    s = socket.create_connection(("127.0.0.1", info["vnc_port"]), timeout=5)
    try:
        width, height = vnc_handshake_sock(s)
    except Exception:
        s.close()
        raise
    return s, width, height


def hmp_connect(profile):
    path = os.path.join(VM_DIR, PROFILES[profile]["monitor"])
    s = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM)
    s.settimeout(5)
    s.connect(path)
    drain(s, wait=0.2)
    return s


def drain(s, wait=0.15, max_bytes=65536):
    """读空 HMP 的异步输出（含 banner / 命令回显），短超时即返回。"""
    time.sleep(wait)
    s.settimeout(0.3)
    out = b""
    try:
        while len(out) < max_bytes:
            chunk = s.recv(4096)
            if not chunk:
                break
            out += chunk
    except socket.timeout:
        pass
    return out.decode(errors="replace")


def hmp_cmd(s, cmd, wait=0.15):
    s.sendall((cmd + "\n").encode())
    return drain(s, wait=wait)


def screendump(s, path):
    path = os.path.abspath(path)
    parent = os.path.dirname(path)
    if parent and not os.path.isdir(parent):
        raise RuntimeError("截图目录不存在: %s" % parent)
    hmp_cmd(s, "screendump %s" % path, wait=1.5)
    if not os.path.exists(path):
        raise RuntimeError("screendump 未生成文件: %s" % path)
    return path


# ---------------------------------------------------------------- 语义动作
def act_mouse_move(hsock, x, y, width, height):
    ax, ay = abs_coord(x, y, width, height)
    hmp_cmd(hsock, hmp_mouse_move_cmd(ax, ay))
    return ax, ay


def act_click(hsock, x, y, width, height, button="btn-left", double=False):
    ax, ay = abs_coord(x, y, width, height)
    hmp_cmd(hsock, hmp_mouse_move_cmd(ax, ay), wait=0.2)
    seq = [button, "release " + button]
    if double:
        seq = [button, "release " + button, button, "release " + button]
    for cmd in seq:
        hmp_cmd(hsock, hmp_mouse_button_cmd(cmd), wait=0.06 if not double else 0.06)
    return ax, ay


def act_drag(hsock, x1, y1, x2, y2, width, height, steps=10):
    ax1, ay1 = abs_coord(x1, y1, width, height)
    ax2, ay2 = abs_coord(x2, y2, width, height)
    hmp_cmd(hsock, hmp_mouse_move_cmd(ax1, ay1), wait=0.2)
    hmp_cmd(hsock, hmp_mouse_button_cmd("btn-left"), wait=0.1)
    for i in range(1, steps + 1):
        ax = ax1 + (ax2 - ax1) * i // steps
        ay = ay1 + (ay2 - ay1) * i // steps
        hmp_cmd(hsock, hmp_mouse_move_cmd(ax, ay), wait=0.02)
    hmp_cmd(hsock, hmp_mouse_button_cmd("release btn-left"), wait=0.1)
    return ax1, ay1, ax2, ay2


# ---------------------------------------------------------------- CLI
def do_status(profile):
    info = PROFILES[profile]
    results = {}
    sock = socket.socket()
    sock.settimeout(0.5)
    try:
        results["vnc"] = sock.connect_ex(("127.0.0.1", info["vnc_port"])) == 0
    finally:
        sock.close()
    path = os.path.join(VM_DIR, info["monitor"])
    results["hmp"] = os.path.exists(path)
    print("profile=%s disk=%s vnc=127.0.0.1:%d hmp=%s" %
          (profile, info["disk"], info["vnc_port"], path))
    print("  VNC: %s   HMP: %s" %
          ("OK" if results["vnc"] else "DOWN",
           "OK" if results["hmp"] else "DOWN"))
    return 0 if results["vnc"] and results["hmp"] else 1


def main(argv=None):
    ap = argparse.ArgumentParser(description="ReactOS guest 统一键鼠注入控制器")
    ap.add_argument("--profile", choices=sorted(PROFILES), default="6080")
    ap.add_argument("--human", action="store_true", help="用真人节奏的按键延时")
    ap.add_argument("--verify-shot", metavar="PATH", help="每步后自动 screendump 便于对比")
    sub = ap.add_subparsers(dest="op", required=True)

    sub.add_parser("status", help="查看该 profile 的 VNC/HMP 连接状态")
    p = sub.add_parser("key", help="组合键/单键，如 ctrl+c / enter")
    p.add_argument("combo")
    p = sub.add_parser("text", help="输入文本（ASCII；中文用拼音字母）")
    p.add_argument("text")
    p.add_argument("--no-enter", action="store_true", help="末尾不补回车")
    for op in ("move", "click", "dblclick", "rclick"):
        p = sub.add_parser(op, help="鼠标 %s（坐标为 VNC 屏幕像素）" % op)
        p.add_argument("x", type=int)
        p.add_argument("y", type=int)
    p = sub.add_parser("drag", help="鼠标拖动")
    p.add_argument("x1", type=int); p.add_argument("y1", type=int)
    p.add_argument("x2", type=int); p.add_argument("y2", type=int)
    p = sub.add_parser("shot", help="HMP screendump 抓帧")
    p.add_argument("path")
    p = sub.add_parser("script", help="按 JSON 步骤脚本批量执行")
    p.add_argument("path")
    sub.add_parser("selftest", help="mock 协议层自测（不依赖真机）")

    args = ap.parse_args(argv)
    if args.op == "selftest":
        return selftest()

    profile = args.profile
    timing = TIMING["human" if args.human else "fast"]
    if args.op == "status":
        return do_status(profile)

    vsock = hsock = None
    try:
        vsock, width, height = vnc_connect(profile)
        hsock = hmp_connect(profile)

        def verify():
            if args.verify_shot:
                screendump(hsock, args.verify_shot)

        if args.op == "key":
            emit_combo(vsock, args.combo, timing)
            print("key %s -> %s" % (args.combo, profile))
        elif args.op == "text":
            emit_text(vsock, args.text, not args.no_enter, timing)
            print("text %r -> %s" % (args.text, profile))
        elif args.op == "move":
            ax, ay = act_mouse_move(hsock, args.x, args.y, width, height)
            print("move (%d,%d) -> abs(%d,%d) screen %dx%d" %
                  (args.x, args.y, ax, ay, width, height))
        elif args.op in ("click", "dblclick", "rclick"):
            button = "btn-right" if args.op == "rclick" else "btn-left"
            ax, ay = act_click(hsock, args.x, args.y, width, height,
                               button, double=(args.op == "dblclick"))
            print("%s (%d,%d) -> abs(%d,%d) screen %dx%d" %
                  (args.op, args.x, args.y, ax, ay, width, height))
        elif args.op == "drag":
            ax1, ay1, ax2, ay2 = act_drag(
                hsock, args.x1, args.y1, args.x2, args.y2, width, height)
            print("drag (%d,%d)->(%d,%d) -> abs(%d,%d)->(%d,%d) screen %dx%d" %
                  (args.x1, args.y1, args.x2, args.y2,
                   ax1, ay1, ax2, ay2, width, height))
        elif args.op == "shot":
            path = screendump(hsock, args.path)
            print("screendump -> %s" % path)
        elif args.op == "script":
            # run_script 内部已对每步调用 verify，这里不再重复
            run_script(args.path, vsock, hsock, width, height, timing, verify)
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


def run_script(path, vsock, hsock, width, height, timing, verify):
    with open(path, "r", encoding="utf-8") as fh:
        spec = json.load(fh)
    steps = spec.get("steps", [])
    for i, step in enumerate(steps, 1):
        op = step.get("op")
        if op == "text":
            emit_text(vsock, step["value"], step.get("enter", True), timing)
        elif op == "key":
            emit_combo(vsock, step["value"], timing)
        elif op == "move":
            act_mouse_move(hsock, step["x"], step["y"], width, height)
        elif op in ("click", "dblclick", "rclick"):
            button = "btn-right" if op == "rclick" else "btn-left"
            act_click(hsock, step["x"], step["y"], width, height,
                      button, double=(op == "dblclick"))
        elif op == "drag":
            act_drag(hsock, step["x1"], step["y1"], step["x2"], step["y2"],
                     width, height, step.get("steps", 10))
        elif op == "shot":
            screendump(hsock, step["path"])
        elif op == "sleep":
            time.sleep(float(step.get("seconds", 0)))
        else:
            raise ValueError("步骤 %d 未知 op: %r" % (i, op))
        verify()
        print("[%d/%d] %s" % (i, len(steps), op))


# ---------------------------------------------------------------- selftest
class FakeSocket(object):
    """最小 socket-like，记录 sendall 字节，按预定流喂 recv。"""
    def __init__(self, stream=b""):
        self.stream = stream
        self.pos = 0
        self.sent = b""

    def recv(self, n):
        chunk = self.stream[self.pos:self.pos + n]
        self.pos += len(chunk)
        return chunk

    def sendall(self, data):
        self.sent += data

    def settimeout(self, t):
        pass

    def close(self):
        pass


def vnc_stream(width=800, height=600, name=b"mock"):
    """构造合法 RFB 握手字节流（None 安全类型 + ServerInit）。"""
    return (b"RFB 003.008\n" + bytes([1, 1]) + struct.pack(">I", 0) +
            struct.pack(">HH", width, height) + b"\x00" * 16 +
            struct.pack(">I", len(name)) + name)


def selftest():
    checks = []

    def ck(name, cond):
        checks.append((name, bool(cond)))
        print("  %s %s" % ("PASS" if cond else "FAIL", name))

    # 坑 1：三台 profile 映射
    ck("profile 6080 -> 5901/monitor.sock",
       PROFILES["6080"]["vnc_port"] == 5901 and PROFILES["6080"]["monitor"] == "monitor.sock")
    ck("profile 6081 -> 5902/monitor-6081.sock",
       PROFILES["6081"]["vnc_port"] == 5902 and PROFILES["6081"]["monitor"] == "monitor-6081.sock")
    ck("profile 6082 -> 5903/monitor-6082.sock",
       PROFILES["6082"]["vnc_port"] == 5903 and PROFILES["6082"]["monitor"] == "monitor-6082.sock")

    # 字符映射：全部 ASCII 可打印都能映射，且 shift 归属正确
    bad = []
    for code in range(0x20, 0x7F):
        ch = chr(code)
        try:
            sym, shifted = map_char(ch)
            if not (0 <= sym <= 0xFFFF):
                bad.append(ch)
        except ValueError:
            bad.append(ch)
    ck("ASCII 0x20-0x7E 全部可映射", not bad)

    for ch in "ABCDEFGHIJKLMNOPQRSTUVWXYZ":
        sym, shifted = map_char(ch)
        if not shifted or sym != ord(ch.lower()):
            bad.append(ch); break
    ck("大写字母 = Shift + 小写基键", not bad)

    for ch in SHIFT_BASE:
        sym, shifted = map_char(ch)
        base_sym, base_shifted = map_char(SHIFT_BASE[ch])
        if not shifted or base_shifted:
            bad.append(ch); break
    ck("SHIFT_BASE 基键自身不需 Shift（无递归）", not bad)

    # 坑 2 核心断言：':' = shift + ';'，'_' = shift + '-'
    ck("':' 映射为 Shift + ';'",
       map_char(":") == (ord(";"), True))
    ck("'_' 映射为 Shift + '-'",
       map_char("_") == (ord("-"), True))

    # 坑 3：坐标换算自适应
    ck("abs_coord 左上角 (0,0) -> (0,0)", abs_coord(0, 0, 800, 600) == (0, 0))
    ck("abs_coord 右下角 (800,600) -> (0x7fff,0x7fff)",
       abs_coord(800, 600, 800, 600) == (0x7FFF, 0x7FFF))
    ck("abs_coord 1024x768 中点 -> 中值",
       abs_coord(512, 384, 1024, 768) == (0x3FFF, 0x3FFF))
    ck("abs_coord 越界被夹紧",
       abs_coord(-5, 9999, 800, 600) == (0, 0x7FFF))

    # RFB 握手字节序列 + ServerInit 尺寸读取
    f = FakeSocket(vnc_stream(1024, 768))
    w, h = vnc_handshake_sock(f)
    ck("handshake 读出 ServerInit 1024x768", (w, h) == (1024, 768))
    ck("handshake 发送 RFB 版本/安全类型/shared 正确",
       f.sent == b"RFB 003.008\n" + bytes([1]) + bytes([1]))

    # KeyEvent 报文格式
    f = FakeSocket()
    key_event(f, 0xFFE3, True)
    ck("KeyEvent down 报文 = struct('>BBHI',4,1,0,sym)",
       f.sent == struct.pack(">BBHI", 4, 1, 0, 0xFFE3))
    key_event(f, 0xFFE3, False)
    ck("KeyEvent up 报文 down 位为 0",
       f.sent[-8:] == struct.pack(">BBHI", 4, 0, 0, 0xFFE3))

    # 端到端：大写字母 A 的注入序列 = shift down + a down + a up + shift up
    f = FakeSocket()
    fast = {"down": 0, "up": 0, "mod": 0, "inter": 0}
    emit_text(f, "A", False, fast)
    expect = (struct.pack(">BBHI", 4, 1, 0, SHIFT_KEYSYM) +
              struct.pack(">BBHI", 4, 1, 0, ord("a")) +
              struct.pack(">BBHI", 4, 0, 0, ord("a")) +
              struct.pack(">BBHI", 4, 0, 0, SHIFT_KEYSYM))
    ck("注入 'A' = Shift down + a down/up + Shift up", f.sent == expect)

    # 端到端：':' 的注入序列（历史丢字坑的回归断言）
    f = FakeSocket()
    emit_text(f, ":", False, fast)
    expect = (struct.pack(">BBHI", 4, 1, 0, SHIFT_KEYSYM) +
              struct.pack(">BBHI", 4, 1, 0, ord(";")) +
              struct.pack(">BBHI", 4, 0, 0, ord(";")) +
              struct.pack(">BBHI", 4, 0, 0, SHIFT_KEYSYM))
    ck("注入 ':' = Shift down + ';' down/up + Shift up（不再丢字）", f.sent == expect)

    # 组合键 ctrl+c 的修饰键包裹
    f = FakeSocket()
    emit_combo(f, "ctrl+c", fast)
    seq = [struct.unpack(">BBHI", f.sent[i:i + 8]) for i in range(0, len(f.sent), 8)]
    ck("组合键 ctrl+c = ctrl down, c down/up, ctrl up",
       seq == [(4, 1, 0, SPECIAL["ctrl"]), (4, 1, 0, ord("c")),
               (4, 0, 0, ord("c")), (4, 0, 0, SPECIAL["ctrl"])])

    # HMP 命令生成
    ck("mouse_move 命令格式", hmp_mouse_move_cmd(123, 456) == "mouse_move 123 456")
    ck("mouse_button 命令格式", hmp_mouse_button_cmd("btn-left") == "mouse_button btn-left")

    failed = [name for name, ok in checks if not ok]
    print("\nselftest: %d/%d passed" % (len(checks) - len(failed), len(checks)))
    if failed:
        print("FAILED: " + ", ".join(failed))
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
