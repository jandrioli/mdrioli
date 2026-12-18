# SPDX-License-Identifier: LGPL-3.0-or-later
# Copyright (C) 2026 Carlos Andrioli <1162055+jandrioli@users.noreply.github.com>
"""Reads mdrioli output on stdin; fails if anything but our own colour codes
(ESC [ ... m) and hyperlinks (ESC ] 8 ; ; URL ESC \\) reaches the terminal."""
import re
import sys

data = sys.stdin.buffer.read().decode("utf-8", "replace")
allowed = re.compile(r"\x1b\[[0-9;]*m|\x1b\]8;;[^\x00-\x1f\x7f-\x9f]*\x1b\\")
rest = allowed.sub("", data)
bad = sorted({hex(ord(c)) for c in rest
              if (ord(c) < 0x20 and c != "\n") or 0x7F <= ord(c) <= 0x9F})
for url in re.findall(r"\x1b\]8;;([^\x1b]*)\x1b\\", data):
    bad += [hex(ord(c)) for c in url if ord(c) < 0x20 or 0x7F <= ord(c) <= 0x9F]
if bad:
    print("FAIL: control characters reach the terminal:", bad)
    sys.exit(1)
print("ok: only colour codes and hyperlinks in the output")
