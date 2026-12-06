#!/usr/bin/env python3
"""qmp.py - QEMU Machine Protocol client over TCP (Windows-friendly).

Talks to a QEMU -qmp tcp:127.0.0.1:PORT,server,nowait socket. No third-party
dependencies. This is the structured companion to hmp.py (which speaks the
human monitor). QMP gives us: absolute pointer events, screendump with PNG,
and typed key events with explicit modifier ordering.

PROJECT DISCIPLINE (hard rule):
    All guest keyboard/mouse actions are performed MANUALLY by the owner.
    This tool is READ-ONLY by default. Injection subcommands require an
    explicit --inject flag, so a casual `qmp.py key ...` cannot inject input.
    Any injection is for controlled equivalence experiments only, and must
    be approved before use on milestone profiles 6081/6082.

Usage:
    # read-only (safe, no guest state change)
    python qmp.py --port 6611 greeting
    python qmp.py --port 6611 mice                 # is usb-tablet absolute?
    python qmp.py --port 6611 status
    python qmp.py --port 6611 shot out.png         # PNG, PPM fallback
    python qmp.py --port 6611 raw query-vnc

    # injection (requires --inject, owner approval first)
    python qmp.py --port 6611 --inject key ret
    python qmp.py --port 6611 --inject type "nihao"
    python qmp.py --port 6611 --inject move 100 200 800 600
    python qmp.py --port 6611 --inject click 100 200 800 600 left
    python qmp.py --port 6611 --inject raw-input '{"events":[...]}'
"""
import argparse
import json
import os
import socket
import sys
import time

DEFAULT_HOST = "127.0.0.1"
ABS_MAX = 32767
# QEMU qcode quirk: left modifiers are bare words, NOT *_l. Windows key is meta_l.
MODIFIERS = {"shift", "ctrl", "alt", "meta_l"}
CHAR_TO_QCODE = {}
for _c in "abcdefghijklmnopqrstuvwxyz0123456789":
    CHAR_TO_QCODE[_c] = _c
CHAR_TO_QCODE.update({
    " ": "spc", ".": "dot", ",": "comma", "-": "minus", "/": "slash",
    "\\": "backslash", ";": "semicolon", "'": "apostrophe", "[": "bracket_left",
    "]": "bracket_right", "=": "equal", "`": "grave_accent", "\n": "ret", "\r": "ret",
})
SHIFTED = {
    "!": "1", "@": "2", "#": "3", "$": "4", "%": "5", "^": "6", "&": "7",
    "*": "8", "(": "9", ")": "0", "_": "minus", "+": "equal", ":": "semicolon",
    '"': "apostrophe", "<": "comma", ">": "dot", "?": "slash", "|": "backslash",
    "{": "bracket_left", "}": "bracket_right", "~": "grave_accent",
}
KEY_ALIASES = {"enter": "ret", "return": "ret", "escape": "esc", "bs": "backspace"}


class QMP:
    def __init__(self, host, port, timeout=10.0):
        self.sock = socket.create_connection((host, port), timeout=timeout)
        self.sock.settimeout(timeout)
        self.buf = b""
        self.greeting = self._read_json()
        self.cmd("qmp_capabilities")

    def _read_json(self):
        while b"\n" not in self.buf:
            chunk = self.sock.recv(65536)
            if not chunk:
                raise EOFError("QMP connection closed")
            self.buf += chunk
        line, self.buf = self.buf.split(b"\n", 1)
        return json.loads(line.decode("utf-8", "replace"))

    def cmd(self, execute, arguments=None):
        msg = {"execute": execute}
        if arguments:
            msg["arguments"] = arguments
        self.sock.sendall((json.dumps(msg) + "\n").encode())
        while True:
            reply = self._read_json()
            if "event" in reply:
                continue  # async events are not responses
            if "error" in reply:
                raise RuntimeError(f"{execute}: {reply['error']}")
            return reply.get("return", {})

    def close(self):
        self.sock.close()

    # ---- read-only ----
    def shot(self, path, want_png=True):
        path = os.path.abspath(path)
        # QEMU on Windows accepts forward slashes in monitor paths.
        winpath = path.replace("\\", "/")
        fmt_error = None
        if want_png:
            try:
                self.cmd("screendump", {"filename": winpath, "format": "png"})
                return ("png", path)
            except RuntimeError as e:
                fmt_error = str(e)
        self.cmd("screendump", {"filename": winpath})
        return ("ppm" + (f" (png unavailable: {fmt_error})" if fmt_error else ""), path)

    # ---- injection (explicit opt-in only) ----
    def key(self, codes, hold_ms=1, stagger_ms=150):
        """Press codes in order, release in REVERSE order (modifiers last).

        IMPORTANT (ReactOS 0.4.16): modifier + base key must NOT be sent in a
        single input-send-event batch with zero delay. The guest has been
        observed to drop the shifted character ('_' -> nothing) when shift
        and minus arrive too close together. Empirically (2026-12-06, 6080):
          0ms  -> '_' dropped
          12ms -> '_' still dropped
          150ms -> '_' printed correctly
        Stagger key-down by 150ms so the guest establishes Shift state first.
        """
        for i, c in enumerate(codes):
            self.cmd("input-send-event", {"events": [
                {"type": "key", "data": {"down": True,
                 "key": {"type": "qcode", "data": c}}}
            ]})
            if i < len(codes) - 1 and stagger_ms:
                time.sleep(stagger_ms / 1000.0)
        if hold_ms:
            time.sleep(hold_ms / 1000.0)
        for c in reversed(codes):
            self.cmd("input-send-event", {"events": [
                {"type": "key", "data": {"down": False,
                 "key": {"type": "qcode", "data": c}}}
            ]})

    def type_text(self, text, delay_ms=30):
        for ch in text:
            if ch in SHIFTED:
                self.key(["shift", SHIFTED[ch]])
            elif ch in CHAR_TO_QCODE:
                self.key([CHAR_TO_QCODE[ch]])
            elif ch.isupper():
                self.key(["shift", ch.lower()])
            else:
                print(f"skip unsupported char: {ch!r}", file=sys.stderr)
            time.sleep(delay_ms / 1000.0)

    def move(self, x, y, w, h):
        ax = max(0, min(ABS_MAX, round(x / max(1, w) * ABS_MAX)))
        ay = max(0, min(ABS_MAX, round(y / max(1, h) * ABS_MAX)))
        self.cmd("input-send-event", {"events": [
            {"type": "abs", "data": {"axis": "x", "value": ax}},
            {"type": "abs", "data": {"axis": "y", "value": ay}},
        ]})
        return ax, ay

    def button(self, which, down):
        self.cmd("input-send-event", {"events": [
            {"type": "btn", "data": {"button": which, "down": down}},
        ]})

    def click(self, x, y, w, h, which="left"):
        ax, ay = self.move(x, y, w, h)
        time.sleep(0.05)
        self.button(which, True)
        time.sleep(0.06)
        self.button(which, False)
        return ax, ay


def main():
    p = argparse.ArgumentParser(description=__doc__,
                                formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument("--port", type=int, default=6611)
    p.add_argument("--host", default=DEFAULT_HOST)
    p.add_argument("--inject", action="store_true",
                   help="REQUIRED for any keyboard/mouse injection subcommand")
    sub = p.add_subparsers(dest="action", required=True)
    sub.add_parser("greeting")
    sub.add_parser("mice")
    sub.add_parser("status")
    sub.add_parser("raw").add_argument("command")
    shot_p = sub.add_parser("shot")
    shot_p.add_argument("path")
    shot_p.add_argument("--ppm", action="store_true")
    key_p = sub.add_parser("key", help="[--inject] qcode sequence, e.g. ret, shift s")
    key_p.add_argument("codes", nargs="+")
    type_p = sub.add_parser("type", help="[--inject] ASCII text")
    type_p.add_argument("text")
    move_p = sub.add_parser("move", help="[--inject] x y screen_w screen_h")
    move_p.add_argument("xywh", nargs=4, type=int)
    click_p = sub.add_parser("click", help="[--inject] x y screen_w screen_h [button]")
    click_p.add_argument("xywh", nargs=4, type=int)
    click_p.add_argument("button", nargs="?", default="left")
    rawin_p = sub.add_parser("raw-input", help="[--inject] raw input-send-event JSON body")
    rawin_p.add_argument("json_body")

    a = p.parse_args()
    inject_actions = {"key", "type", "move", "click", "raw-input"}
    if a.action in inject_actions and not a.inject:
        print("REFUSED: injection requires explicit --inject flag "
              "(owner approval + controlled experiment only).", file=sys.stderr)
        return 3

    q = QMP(a.host, a.port)
    try:
        if a.action == "greeting":
            print(json.dumps(q.greeting, ensure_ascii=False, indent=2))
        elif a.action == "mice":
            print(json.dumps(q.cmd("query-mice"), ensure_ascii=False, indent=2))
        elif a.action == "status":
            print(json.dumps(q.cmd("query-status"), ensure_ascii=False, indent=2))
        elif a.action == "raw":
            print(json.dumps(q.cmd(a.command), ensure_ascii=False, indent=2))
        elif a.action == "shot":
            fmt, path = q.shot(a.path, want_png=not a.ppm)
            size = os.path.getsize(path) if os.path.exists(path) else 0
            print(f"{fmt}: {path} ({size} bytes)")
        elif a.action == "key":
            codes = [KEY_ALIASES.get(c.lower(), c.lower()) for c in a.codes]
            print("injected keys:", codes)
            q.key(codes)
        elif a.action == "type":
            q.type_text(a.text)
            print("injected text:", repr(a.text))
        elif a.action == "move":
            x, y, w, h = a.xywh
            ax, ay = q.move(x, y, w, h)
            print(f"screen({x},{y}) -> abs({ax},{ay})")
        elif a.action == "click":
            x, y, w, h = a.xywh
            ax, ay = q.click(x, y, w, h, a.button)
            print(f"click screen({x},{y}) -> abs({ax},{ay}) button={a.button}")
        elif a.action == "raw-input":
            body = json.loads(a.json_body)
            q.cmd("input-send-event", body)
            print("raw input-send-event sent")
    finally:
        q.close()
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
