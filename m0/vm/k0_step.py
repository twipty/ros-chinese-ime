#!/usr/bin/env python3
"""K0 (M4 deployment chain) 6082 stable re-check step driver.

QMP :6611, screen 800x600. Screenshots land in evidence/k0-6082/steps/.
Pointer is parked at (760,40) before every shot so a hover highlight is
never mistaken for a selection.

Usage:
  python k0_step.py shot NAME
  python k0_step.py click NAME X Y
  python k0_step.py dblclick NAME X Y
  python k0_step.py key NAME QCODE [QCODE ...]
  python k0_step.py type NAME TEXT
  python k0_step.py sleep SECONDS
  python k0_step.py cmd NAME TEXT      # click console, esc, type, enter, shot
"""
import os
import sys
import time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from qmp import QMP  # noqa: E402

OUT = os.path.join(os.path.dirname(os.path.abspath(__file__)),
                   "evidence", "k0-6082", "steps")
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
        snap(name, float(args[0]) if args else 0.5)
    elif action == "click":
        q.click(int(args[0]), int(args[1]), 800, 600, "left")
        snap(name, 0.6)
    elif action == "dblclick":
        x, y = int(args[0]), int(args[1])
        q.click(x, y, 800, 600, "left")
        time.sleep(0.12)
        q.click(x, y, 800, 600, "left")
        snap(name, 1.2)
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
        # name, x, y, text  -> focus console, clear line, run, snapshot
        x, y, text = int(args[0]), int(args[1]), args[2]
        q.click(x, y, 800, 600, "left")
        time.sleep(0.3)
        q.key(["esc"])
        time.sleep(0.2)
        q.type_text(text)
        time.sleep(0.3)
        q.key(["ret"])
        snap(name, 1.2)
    else:
        raise SystemExit(__doc__)


if __name__ == "__main__":
    main()
