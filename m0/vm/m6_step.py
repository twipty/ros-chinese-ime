#!/usr/bin/env python3
"""Small helper to drive one M6 verification step and capture evidence.

Usage examples:
  python m6_step.py shot NAME
  python m6_step.py click NAME X Y
  python m6_step.py key NAME QCODE [QCODE ...]
  python m6_step.py type NAME TEXT
  python m6_step.py rclick NAME X Y
  python m6_step.py drag NAME X1 Y1 X2 Y2

Every step first moves the pointer to (750,50) before the screenshot so the
hover highlight is not mistaken for the selected tab. Screenshots go to
m0/vm/evidence/m6-6080-precheck/steps/<NAME>.png
"""
import os
import sys
import time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from qmp import QMP  # noqa: E402

OUT = os.path.join(os.path.dirname(os.path.abspath(__file__)),
                   "evidence", "m6-6080-precheck", "steps")
os.makedirs(OUT, exist_ok=True)


def snap(q, name, settle=0.4):
    q.move(750, 50, 800, 600)
    time.sleep(settle)
    path = os.path.join(OUT, name + ".png")
    q.shot(path)
    print("SHOT", path)


def main():
    action, name = sys.argv[1], sys.argv[2]
    args = sys.argv[3:]
    q = QMP("127.0.0.1", 6611)
    try:
        if action == "shot":
            snap(q, name)
        elif action == "click":
            x, y = map(int, args[:2])
            q.click(x, y, 800, 600)
            time.sleep(0.3)
            snap(q, name)
        elif action == "rclick":
            x, y = map(int, args[:2])
            q.click(x, y, 800, 600, "right")
            time.sleep(0.3)
            snap(q, name)
        elif action == "dclick":
            x, y = map(int, args[:2])
            q.click(x, y, 800, 600)
            time.sleep(0.08)
            q.click(x, y, 800, 600)
            time.sleep(0.6)
            snap(q, name)
        elif action == "key":
            q.key(args)
            time.sleep(0.3)
            snap(q, name)
        elif action == "type":
            text = args[0]
            for ch in text:
                if ch == " ":
                    q.key(["spc"])
                elif ch.isupper():
                    q.key(["shift", ch.lower()])
                elif ch.isalnum():
                    q.key([ch])
                elif ch == ",":
                    q.key(["comma"])
                elif ch == ".":
                    q.key(["dot"])
                elif ch == "!":
                    q.key(["shift", "1"])
                elif ch == "`":
                    q.key(["grave_accent"])
                else:
                    print("skip", repr(ch), file=sys.stderr)
                time.sleep(0.05)
            time.sleep(0.3)
            snap(q, name)
        elif action == "drag":
            x1, y1, x2, y2 = map(int, args[:4])
            q.move(x1, y1, 800, 600)
            time.sleep(0.2)
            q.button("left", True)
            time.sleep(0.2)
            steps = 12
            for i in range(1, steps + 1):
                q.move(round(x1 + (x2 - x1) * i / steps),
                       round(y1 + (y2 - y1) * i / steps), 800, 600)
                time.sleep(0.05)
            if name.endswith("-mid"):
                snap(q, name)
                q.button("left", False)
            else:
                q.button("left", False)
                time.sleep(0.3)
                snap(q, name)
        else:
            raise SystemExit("unknown action " + action)
    finally:
        q.close()


if __name__ == "__main__":
    main()
