#!/usr/bin/env python3
"""Font-install acceptance step driver (QMP :6611, owner-authorized injection).

Mirrors m6_step.py but writes to evidence/font-install/steps/. Each step moves
the pointer to a neutral spot before the screenshot so hover highlight is not
mistaken for a selection. Screen is 800x600.

Usage:
  python font_step.py shot NAME
  python font_step.py click NAME X Y
  python font_step.py dblclick NAME X Y
  python font_step.py key NAME QCODE [QCODE ...]
  python font_step.py type NAME TEXT
  python font_step.py rclick NAME X Y
"""
import os
import sys
import time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from qmp import QMP  # noqa: E402

OUT = os.path.join(os.path.dirname(os.path.abspath(__file__)),
                   "evidence", "font-install", "steps")
os.makedirs(OUT, exist_ok=True)
q = QMP("127.0.0.1", 6611)


def snap(name, settle=0.5):
    q.move(760, 40, 800, 600)
    time.sleep(settle)
    path = os.path.join(OUT, name + ".png")
    q.shot(path)
    print("SHOT", path)


def main():
    action, name = sys.argv[1], sys.argv[2]
    args = sys.argv[3:]
    if action == "shot":
        snap(name)
    elif action == "click":
        x, y = map(int, args[:2])
        q.click(x, y, 800, 600)
        time.sleep(0.4)
        snap(name)
    elif action == "dblclick":
        x, y = map(int, args[:2])
        q.click(x, y, 800, 600)
        time.sleep(0.12)
        q.click(x, y, 800, 600)
        time.sleep(0.5)
        snap(name)
    elif action == "rclick":
        x, y = map(int, args[:2])
        q.click(x, y, 800, 600, "right")
        time.sleep(0.4)
        snap(name)
    elif action == "key":
        q.key(args)
        time.sleep(0.4)
        snap(name)
    elif action == "type":
        q.type_text(args[0])
        time.sleep(0.4)
        snap(name)
    elif action == "raw":
        # raw key code sequence, e.g. "ctrl c"
        q.key(args[0].split())
        time.sleep(0.4)
        snap(name)
    else:
        sys.exit("unknown action: " + action)
    q.close()


if __name__ == "__main__":
    main()
