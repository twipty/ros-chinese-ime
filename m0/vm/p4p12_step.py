#!/usr/bin/env python3
"""P4 (X2 real-machine observations) + P12 (M2 evidence gap) step driver.

QMP :6611, screen 800x600. Screenshots land in evidence/p4p12/steps/.
The pointer is parked on a neutral spot before every shot so a hover
highlight is never mistaken for a selection.

Usage:
  python p4p12_step.py shot NAME
  python p4p12_step.py click NAME X Y
  python p4p12_step.py dblclick NAME X Y
  python p4p12_step.py key NAME QCODE [QCODE ...]
  python p4p12_step.py type NAME TEXT
  python p4p12_step.py sleep SECONDS
"""
import os
import sys
import time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from qmp import QMP  # noqa: E402

OUT = os.path.join(os.path.dirname(os.path.abspath(__file__)),
                   "evidence", "p4p12", "steps")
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
        time.sleep(0.6)
        snap(name)
    elif action == "key":
        q.key(args)
        time.sleep(0.4)
        snap(name)
    elif action == "type":
        q.type_text(args[0])
        time.sleep(0.45)
        snap(name)
    elif action == "sleep":
        time.sleep(float(name))
        print("slept", name)
    else:
        sys.exit("unknown action: " + action)
    q.close()


if __name__ == "__main__":
    main()
