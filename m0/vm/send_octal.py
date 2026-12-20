"""Helper: type an octal-escaped command into the Haiku guest terminal via VNC.

Uses ONE VNC connection for ctrl+u (clear line) + text, then a separate HMP
connection only for the Return key. Avoids multi-connection key races.
"""
import sys
import time
import guestctl as g
import haiku_input as h


def octal_str(s):
    q = chr(39)
    return chr(36) + q + ''.join(chr(92) + format(ord(c), '03o') for c in s) + q


def octal_cmd(line):
    """Encode each whitespace-separated token as its own $'...' so the shell
    keeps them as separate argv elements (a single quoted 'echo OKTEST' would
    be looked up as one command name)."""
    return ' '.join(octal_str(tok) for tok in line.split())


def send(text, enter=True, clear=True):
    cmd = text if text.startswith("$'") else octal_cmd(text)
    # Clear the line using the proven emit_combo path (RFB ctrl+u typed by hand
    # leaks a stray 'U'). Separate connection, but only for the clear keystroke.
    # On some runs the injected ctrl+u itself leaks a lowercase 'u' into the
    # shell input (observed as "bash: uecho: command not found"), so callers
    # with an already-empty prompt can pass clear=False.
    if clear:
        import subprocess
        subprocess.run([sys.executable, 'haiku_input.py', 'key', 'ctrl+u'],
                       cwd='D:/roseim/m0/vm', capture_output=True)
    s, _, _ = g.vnc_connect(h.PROFILE)
    g.emit_text(s, cmd, False, {'down': 0.005, 'up': 0.01,
                                'mod': 0.005, 'inter': 0.0})
    s.close()
    if enter:
        hmp = h.tcp_hmp_connect()
        g.hmp_cmd(hmp, 'sendkey ret', wait=0.1)
        hmp.close()
    print('sent:', cmd[:90])


if __name__ == '__main__':
    send(sys.argv[1], clear='--no-clear' not in sys.argv[2:])
