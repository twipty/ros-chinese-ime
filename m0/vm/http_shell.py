#!/usr/bin/env python3
"""Tiny pull-based command bridge for the Haiku QEMU guest.

Guest runs one short bootstrap command; after that the assistant can send
shell commands by writing shell_cmd.txt and read output from shell_out.txt.
No keyboard/mouse injection into the guest - the guest pulls on its own.
"""
import os
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer

BASE = os.path.dirname(os.path.abspath(__file__))
CMD = os.path.join(BASE, "shell_cmd.txt")
OUT = os.path.join(BASE, "shell_out.txt")


class Handler(BaseHTTPRequestHandler):
    def _reply(self, data):
        self.send_response(200)
        self.send_header("Content-Type", "text/plain; charset=utf-8")
        self.send_header("Content-Length", str(len(data)))
        self.send_header("Cache-Control", "no-store")
        self.end_headers()
        self.wfile.write(data)

    def do_GET(self):
        if self.path.startswith("/c"):
            try:
                with open(CMD, "rb") as f:
                    data = f.read()
            except FileNotFoundError:
                data = b""
            if data:
                with open(CMD, "wb") as f:
                    f.write(b"")
            self._reply(data)
        elif self.path.startswith("/ping"):
            self._reply(b"PONG")
        else:
            self.send_response(404)
            self.end_headers()

    def do_POST(self):
        if self.path.startswith("/r"):
            length = int(self.headers.get("Content-Length", 0))
            data = self.rfile.read(length)
            with open(OUT, "wb") as f:
                f.write(data)
            self._reply(b"OK")
            print("got %d bytes" % length, flush=True)
        else:
            self.send_response(404)
            self.end_headers()

    def log_message(self, *args):
        pass


ThreadingHTTPServer(("0.0.0.0", 9998), Handler).serve_forever()
