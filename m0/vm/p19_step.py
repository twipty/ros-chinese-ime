#!/usr/bin/env python3
"""P19 (DEF-012 soft-keyboard pressed state) 6081 nightly acceptance driver.

Same QMP setup as p18_step.py (QMP :6620, screen 800x600) with two changes this
round needs:

  * screendumps do NOT move the pointer first. P18 parked it at (760,40) before
    every shot to keep hover highlights out of the frame; the toolbar, however,
    is draggable by its whole client area (R18/R19) with a 4 px slop, so any
    pointer motion right after a toolbar click is read as a drag and the strip
    ends up wherever the pointer went (observed: parked at 760,40 -> strip at
    the top-right corner). The soft keyboard has no hover state, so parking
    buys nothing here and costs correctness.
  * `down` keeps the key held across the screendump: the whole defect is what
    the keyboard looks like WHILE a key is down, so a press-and-release with one
    frame afterwards can never show the fix.

Usage:
  python p19_step.py shot NAME [settle]
  python p19_step.py click NAME X Y [settle]
  python p19_step.py dblclick NAME X Y
  python p19_step.py key NAME QCODE [QCODE ...]
  python p19_step.py type NAME TEXT
  python p19_step.py down NAME QCODE          # key down, then shot (held)
  python p19_step.py up NAME QCODE            # key up, then shot (released)
  python p19_step.py move X Y                 # park the pointer, no shot
  python p19_step.py sleep SECONDS
"""
import os
import sys
import time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from qmp import QMP  # noqa: E402

OUT = os.path.join(os.path.dirname(os.path.abspath(__file__)),
                   "evidence", "p19-6081", "steps")
os.makedirs(OUT, exist_ok=True)
q = QMP("127.0.0.1", 6620)


def snap(name, settle=0.6):
    time.sleep(settle)
    path = os.path.join(OUT, name + ".png")
    q.shot(path)
    print("SHOT", path)


def key_event(code, down):
    q.cmd("input-send-event", {"events": [
        {"type": "key", "data": {"down": down,
         "key": {"type": "qcode", "data": code}}}
    ]})


def main():
    action, name = sys.argv[1], sys.argv[2]
    args = sys.argv[3:]
    if action == "shot":
        snap(name, float(args[0]) if args else 0.6)
    elif action == "click":
        q.click(int(args[0]), int(args[1]), 800, 600, "left")
        snap(name, float(args[2]) if len(args) > 2 else 0.9)
    elif action == "dblclick":
        x, y = int(args[0]), int(args[1])
        q.click(x, y, 800, 600, "left")
        time.sleep(0.12)
        q.click(x, y, 800, 600, "left")
        snap(name, 1.6)
    elif action == "key":
        q.key(list(args))
        snap(name, 0.7)
    elif action == "type":
        q.type_text(args[0])
        snap(name, 0.7)
    elif action == "down":
        key_event(args[0], True)
        # 250 ms: past the guest's first paint, inside the 500 ms freshness
        # window so the frame is taken while the explicit state is still fresh.
        snap(name, 0.25)
    elif action == "up":
        key_event(args[0], False)
        snap(name, 0.25)
    elif action == "move":
        q.move(int(args[0]), int(args[1]), 800, 600)
        time.sleep(0.3)
        print("MOVED", args[0], args[1])
    elif action == "sleep":
        time.sleep(float(args[0]))
        snap(name, 0.2)
    else:
        raise SystemExit("unknown action: " + action)


if __name__ == "__main__":
    main()
