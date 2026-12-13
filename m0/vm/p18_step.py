#!/usr/bin/env python3
"""P18 (P10 WenJin font pack) 6081 nightly acceptance step driver.

QMP :6620, screen 800x600. Screenshots land in evidence/p18-6081/steps/.
Pointer is parked at (760,40) before every shot so a hover highlight is never
mistaken for a selection, and so the owner sees a stable frame.

Owner authorised agent-driven input for this round (2026-12-13); earlier rounds
required manual owner input, hence the separate script instead of editing
k0_step.py (which is committed evidence for the 6082 对照).

Usage:
  python p18_step.py shot NAME [settle]
  python p18_step.py click NAME X Y
  python p18_step.py dblclick NAME X Y
  python p18_step.py key NAME QCODE [QCODE ...]
  python p18_step.py type NAME TEXT
  python p18_step.py sleep SECONDS
  python p18_step.py cmd NAME X Y TEXT      # click, esc, type, enter, shot
"""
import os
import sys
import time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from qmp import QMP  # noqa: E402

OUT = os.path.join(os.path.dirname(os.path.abspath(__file__)),
                   "evidence", "p18-6081", "steps")
os.makedirs(OUT, exist_ok=True)
q = QMP("127.0.0.1", 6620)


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
        snap(name, float(args[0]) if args else 0.5)
    elif action == "click":
        q.click(int(args[0]), int(args[1]), 800, 600, "left")
        snap(name, 0.6)
    elif action == "dblclick":
        x, y = int(args[0]), int(args[1])
        q.click(x, y, 800, 600, "left")
        time.sleep(0.12)
        q.click(x, y, 800, 600, "left")
        snap(name, 1.4)
    elif action == "key":
        q.key(list(args))
        snap(name, 0.6)
    elif action == "type":
        q.type_text(args[0])
        snap(name, 0.6)
    elif action == "sleep":
        time.sleep(float(args[0]))
        snap(name, 0.2)
    elif action == "cmd":
        x, y, text = int(args[0]), int(args[1]), args[2]
        q.click(x, y, 800, 600, "left")
        time.sleep(0.3)
        q.key(["esc"])
        time.sleep(0.2)
        q.type_text(text)
        time.sleep(0.3)
        q.key(["ret"])
        snap(name, 1.4)
    else:
        raise SystemExit(__doc__)


if __name__ == "__main__":
    main()
