#!/usr/bin/env python3
"""Receive a Haiku guest crash report over HTTP POST/PUT from the QEMU guest.

The guest can reach the host at 10.0.2.2. This server listens on 9999 and
writes the uploaded body to a local file so the assistant can read the stack
trace without keyboard/mouse injection into the guest.
"""
from http.server import BaseHTTPRequestHandler, HTTPServer

OUT = "D:/roseim/m0/vm/logs/haiku-crash-report.txt"


class Handler(BaseHTTPRequestHandler):
    def _save(self):
        length = int(self.headers.get("Content-Length", 0))
        data = self.rfile.read(length)
        with open(OUT, "wb") as fh:
            fh.write(data)
        self.send_response(200)
        self.send_header("Content-Length", "2")
        self.end_headers()
        self.wfile.write(b"OK")
        print("saved %d bytes" % length, flush=True)

    do_POST = _save
    do_PUT = _save

    def log_message(self, fmt, *args):
        pass


HTTPServer(("0.0.0.0", 9999), Handler).serve_forever()
