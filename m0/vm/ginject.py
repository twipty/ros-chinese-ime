#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""ginject.py - host controller for the guest-side key/mouse injection service.

The guest runs tools/ginject/ginject.exe. This script speaks its line protocol:

    guest -> HELLO|ginject/1.0|<arch>|<pid>
    host  -> KEY n\\n
    guest -> OK|key\\n

Two modes:

  send   connect to a listening guest (QEMU hostfwd 127.0.0.1:6623 -> guest).
  serve  listen on the host and wait for the guest to dial back to 10.0.2.2:6623.
         This is the zero-reconfiguration path: QEMU user networking already
         lets the guest reach the host at 10.0.2.2, so no VM restart or
         hostfwd change is needed.

Commands are passed verbatim, one per CLI argument or one per line in a script
file. Keeping the wire syntax visible is deliberate: the protocol is the
contract between two processes on different machines, and hiding it behind
sugar made earlier tools hard to debug.

    python3 ginject.py send --command "PING" --command "KEY n"
    python3 ginject.py serve --port 6623 --script steps.txt --out result.txt
    python3 ginject.py selftest
"""

from __future__ import annotations

import argparse
import os
import socket
import sys
import time

DEFAULT_PORT = 6623
HELLO_PREFIX = "HELLO|"


class ProtocolError(RuntimeError):
    pass


# ----------------------------------------------------------------- protocol layer
# These two functions only need a socket-like object (recv/sendall/settimeout),
# so selftest can drive them with a fake socket - no guest, no threads, no port.

def send_command(sock, command: str) -> None:
    """Send exactly one line. Reject embedded newlines so one CLI argument
    cannot silently become two commands (which would break reply alignment)."""
    if "\n" in command or "\r" in command:
        raise ProtocolError("command contains a newline")
    sock.sendall((command + "\n").encode("utf-8"))


def read_reply(sock) -> str:
    """Read one newline-terminated reply without over-reading the next one."""
    data = bytearray()
    while True:
        chunk = sock.recv(1)
        if not chunk:
            raise ProtocolError("guest closed the connection")
        if chunk == b"\n":
            line = data.decode("utf-8", errors="replace")
            if line.endswith("\r"):
                line = line[:-1]
            return line
        data.append(chunk[0])
        if len(data) > 8192:
            raise ProtocolError("reply exceeds 8192 bytes")


def load_script(path: str) -> list[str]:
    """One command per line; # comments and blank lines are ignored."""
    commands = []
    with open(path, "r", encoding="utf-8") as f:
        for raw in f:
            line = raw.strip()
            if line and not line.startswith("#"):
                commands.append(line)
    return commands


def run_commands(sock, commands: list[str], gap: float = 0.0,
                 out=sys.stdout) -> list[tuple[str, str]]:
    """Send commands in order, return [(command, reply), ...].

    HELLO is consumed first when present, because the guest greets on connect
    and would otherwise be mistaken for the reply to the first command.
    """
    greeting = read_reply(sock)
    if not greeting.startswith(HELLO_PREFIX):
        raise ProtocolError("expected HELLO, got: %r" % greeting)
    print(greeting, file=out, flush=True)

    results = []
    for i, command in enumerate(commands):
        if i and gap:
            time.sleep(gap)
        send_command(sock, command)
        reply = read_reply(sock)
        print(reply, file=out, flush=True)
        results.append((command, reply))
    return results


# -------------------------------------------------------------------------- modes

def do_send(args) -> int:
    commands = list(args.command)
    if args.script:
        commands = load_script(args.script) + commands
    if not commands:
        raise ProtocolError("no commands: pass --command or --script")

    with socket.create_connection((args.host, args.port), timeout=args.timeout) as s:
        s.settimeout(args.timeout)
        results = run_commands(s, commands, args.gap)
    return 1 if any(r.startswith("ERR|") for _, r in results) else 0


def do_serve(args) -> int:
    commands = list(args.command)
    if args.script:
        commands = load_script(args.script) + commands
    if not commands:
        raise ProtocolError("no commands: pass --command or --script")

    # 0.0.0.0 is required: QEMU SLIRP presents the guest as 10.0.2.15 and
    # connects to this listener as if it were the host's loopback port.
    srv = socket.socket(socket.AF_INET, socket.SOCK_STREAM)
    srv.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
    srv.bind((args.bind, args.port))
    srv.listen(1)
    srv.settimeout(args.timeout)
    print("waiting for guest on %s:%d ..." % (args.bind, args.port), flush=True)

    out = sys.stdout
    handle = None
    if args.out:
        os.makedirs(os.path.dirname(os.path.abspath(args.out)), exist_ok=True)
        handle = open(args.out, "w", encoding="utf-8")
        out = handle
    try:
        conn, peer = srv.accept()
        # Only the SLIRP guest network is trusted; a lab LAN must not be able
        # to drive this control channel.
        if not (peer[0].startswith("127.") or peer[0].startswith("10.0.2.")):
            conn.close()
            raise ProtocolError("peer %s rejected (expected 127/8 or 10.0.2/24)" % peer[0])
        print("guest connected from %s:%d" % peer, file=out, flush=True)
        with conn:
            conn.settimeout(args.timeout)
            results = run_commands(conn, commands, args.gap, out=out)
        return 1 if any(r.startswith("ERR|") for _, r in results) else 0
    finally:
        srv.close()
        if handle:
            handle.close()


# ---------------------------------------------------------------------- selftest
class FakeSocket:
    """Scripted duplex socket: replies are queued, sends are recorded."""

    def __init__(self, replies: list[str]):
        self.buffer = bytearray()
        for reply in replies:
            self.buffer.extend((reply + "\n").encode("utf-8"))
        self.sent: list[str] = []

    def sendall(self, data: bytes) -> None:
        self.sent.append(data.decode("utf-8"))

    def recv(self, n: int) -> bytes:
        if not self.buffer:
            return b""
        take = min(n, len(self.buffer))
        chunk = bytes(self.buffer[:take])
        del self.buffer[:take]
        return chunk


def selftest() -> int:
    checks = [0, 0]

    def check(label: str, ok: bool) -> None:
        checks[0] += 1
        checks[1] += 0 if ok else 1
        print(("PASS " if ok else "FAIL ") + label)

    # 1. one command -> one line, no over-read, UTF-8 payload intact.
    sock = FakeSocket(["OK|nihao"])
    send_command(sock, "TYPE nihao")
    check("send_command frame", sock.sent == ["TYPE nihao\n"])
    check("read_reply keeps payload", read_reply(sock) == "OK|nihao")

    # 2. full sequence including HELLO and a reply with '|' separators.
    sock = FakeSocket([
        "HELLO|ginject/1.0|amd64|123",
        "OK|pong", "OK|key", "ERR|unknown command: BOGUS",
    ])
    import io
    capture = io.StringIO()
    results = run_commands(sock, ["PING", "KEY n", "BOGUS"], out=capture)
    check("HELLO consumed separately", sock.sent[0] == "PING\n")
    check("three replies paired in order", [r for _, r in results] == [
        "OK|pong", "OK|key", "ERR|unknown command: BOGUS"])
    check("output has four lines", len(capture.getvalue().splitlines()) == 4)

    # 3. newline injection is rejected before it can desynchronise replies.
    sock = FakeSocket([])
    rejected = False
    try:
        send_command(sock, "PING\nQUIT")
    except ProtocolError:
        rejected = True
    check("embedded newline rejected", rejected and not sock.sent)

    # 4. script parsing: comments and blanks removed, order preserved.
    import tempfile
    with tempfile.NamedTemporaryFile("w", suffix=".txt", delete=False,
                                     encoding="utf-8") as f:
        f.write("# comment\n\nPING\n  KEY n  \n")
        name = f.name
    try:
        check("script parser", load_script(name) == ["PING", "KEY n"])
    finally:
        os.unlink(name)

    print("\n%d/%d checks passed" % (checks[0] - checks[1], checks[0]))
    return 1 if checks[1] else 0


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description=__doc__,
                                     formatter_class=argparse.RawDescriptionHelpFormatter)
    sub = parser.add_subparsers(dest="mode", required=True)

    def common(p):
        p.add_argument("--port", type=int, default=DEFAULT_PORT)
        p.add_argument("--command", action="append", default=[],
                       help="one protocol command (repeatable)")
        p.add_argument("--script", help="file with one command per line")
        p.add_argument("--timeout", type=float, default=30.0)
        p.add_argument("--gap", type=float, default=0.0,
                       help="seconds between commands")

    p_send = sub.add_parser("send", help="connect to a listening guest")
    common(p_send)
    p_send.add_argument("--host", default="127.0.0.1")
    p_send.set_defaults(func=do_send)

    p_serve = sub.add_parser("serve", help="wait for the guest to dial back")
    common(p_serve)
    p_serve.add_argument("--bind", default="0.0.0.0")
    p_serve.add_argument("--out", help="write the full exchange to this file")
    p_serve.set_defaults(func=do_serve)

    p_test = sub.add_parser("selftest", help="mock-socket protocol checks")
    p_test.set_defaults(func=lambda _a: selftest())

    args = parser.parse_args(argv)
    try:
        return args.func(args)
    except (OSError, ProtocolError) as exc:
        print("ginject: ERROR: %s" % exc, file=sys.stderr)
        return 1


if __name__ == "__main__":
    sys.exit(main())
