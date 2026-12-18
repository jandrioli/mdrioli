# SPDX-License-Identifier: LGPL-3.0-or-later
# Copyright (C) 2026 Carlos Andrioli <1162055+jandrioli@users.noreply.github.com>
"""Drive ``mdrioli --live`` in a pseudo-terminal and check its keys.

Usage: python3 -I tests/live_keys.py [path/to/mdrioli]

Writes a temporary Markdown file, presses keys (scrolling, counts, search,
help, follow) and reads the status line and the screen after each one.
Prints "ok: ..." lines and exits 1 on the first failure.
"""

import fcntl
import os
import pty
import re
import select
import struct
import sys
import tempfile
import termios
import time

ROWS = 30
COLUMNS = 80
SETTLE_S = 0.4  # several frames (one every 50 ms) after a key
FOLLOW_SETTLE_S = 1.5  # F looks at the file every 0.5 s
ESCAPE = re.compile(r"\x1b\[[0-9;?]*[ -/]*[@-~]|\x1b\][^\x1b]*\x1b\\")
FRAME_START = "\x1b[H"


def make_document(path):
    """A code block of 200 numbered rows, with "needle" on rows 60 and 140."""
    rows = []
    for number in range(1, 201):
        word = "needle" if number in (60, 140) else "hay"
        rows.append("row %03d %s" % (number, word))
    with open(path, "w", encoding="utf-8") as handle:
        handle.write("# Live test\n\n```\n" + "\n".join(rows) + "\n```\n")


class Session:
    """One running ``mdrioli --live`` and everything it has written."""

    def __init__(self, program, path):
        self.pid, self.fd = pty.fork()
        if self.pid == 0:
            os.environ["TERM"] = "xterm-256color"
            os.environ.pop("NO_COLOR", None)
            os.execv(program, [program, "--live", "-s", "dark", path])
        size = struct.pack("HHHH", ROWS, COLUMNS, 0, 0)
        fcntl.ioctl(self.fd, termios.TIOCSWINSZ, size)
        self.output = ""

    def read_for(self, seconds):
        end = time.monotonic() + seconds
        while time.monotonic() < end:
            ready, _, _ = select.select([self.fd], [], [], 0.05)
            if ready:
                try:
                    chunk = os.read(self.fd, 65536)
                except OSError:
                    return
                if not chunk:
                    return
                self.output += chunk.decode("utf-8", "replace")

    def press(self, keys, settle=SETTLE_S):
        self.output = ""
        os.write(self.fd, keys.encode("utf-8"))
        self.read_for(settle)

    def screen(self):
        """Rows of the last complete frame, escape codes removed."""
        frames = self.output.split(FRAME_START)
        raw = frames[-2] if len(frames) > 2 else frames[-1]
        return [ESCAPE.sub("", row) for row in raw.split("\r\n")]

    def raw_screen(self):
        frames = self.output.split(FRAME_START)
        return frames[-2] if len(frames) > 2 else frames[-1]

    def finish(self):
        _, status = os.waitpid(self.pid, 0)
        return status


def check(condition, message, session):
    if condition:
        print("ok: --live " + message)
        return
    print("FAIL: --live " + message)
    for row in session.screen():
        print("  | " + row)
    sys.exit(1)


def first_row_with(screen, text):
    for index, row in enumerate(screen):
        if text in row:
            return index
    return -1


def test_moving(session):
    session.press("")
    check("lines 1-29/" in session.screen()[-1], "starts at line 1", session)
    session.press("50g")
    check("lines 50-" in session.screen()[-1], "50g goes to line 50", session)
    session.press("5j")
    check("lines 55-" in session.screen()[-1], "5j scrolls 5 lines", session)
    session.press("G")
    status = session.screen()[-1]
    total = re.search(r"/(\d+)", status).group(1)
    check(("-%s/%s" % (total, total)) in status, "G shows the end", session)
    session.press("g")
    check("lines 1-" in session.screen()[-1], "g goes to the top", session)
    session.press("\x04")
    check("lines 15-" in session.screen()[-1], "^D scrolls half", session)
    session.press("\x1b[5~")
    check("lines 1-" in session.screen()[-1], "PgUp goes back", session)


def test_search(session):
    session.press("/needle")
    check(session.screen()[-1].startswith("/needle"), "shows the prompt",
          session)
    session.press("\r")
    screen = session.screen()
    check("row 060 needle" in screen[0], "/needle jumps to row 60", session)
    check("\x1b[7mneedle" in session.raw_screen(), "highlights the match",
          session)
    session.press("n")
    check("row 140 needle" in session.screen()[0], "n finds row 140", session)
    session.press("n")
    check("Pattern not found" in session.screen()[-1],
          "n past the last match says so", session)
    session.press("N")
    check("row 060 needle" in session.screen()[0], "N goes back", session)
    session.press("G?NEEDLE\r")
    check("Pattern not found" in session.screen()[-1],
          "a capital makes the search match case", session)
    session.press("?needle\r")
    check(first_row_with(session.screen(), "row 140 needle") >= 0,
          "?needle finds row 140 from the end", session)
    session.press("\x1b")
    check("\x1b[7mneedle" not in session.raw_screen(),
          "Esc removes the highlight", session)


def test_help(session):
    session.press("h")
    check(first_row_with(session.screen(), "search forwards") >= 0,
          "h shows the help", session)
    session.press("x")
    check("lines " in session.screen()[-1], "a key closes the help", session)


def test_follow(session, path):
    session.press("gF")
    check("Following" in session.screen()[-1], "F follows the file", session)
    with open(path, "a", encoding="utf-8") as handle:
        handle.write("\nAdded tailmark paragraph.\n")
    session.output = ""
    session.read_for(FOLLOW_SETTLE_S)
    check(first_row_with(session.screen(), "tailmark") >= 0,
          "F shows text added to the file", session)
    session.press("k")
    check("Following" not in session.screen()[-1], "a key stops F", session)


def main():
    program = sys.argv[1] if len(sys.argv) > 1 else "./mdrioli"
    with tempfile.TemporaryDirectory() as folder:
        path = os.path.join(folder, "live.md")
        make_document(path)
        session = Session(os.path.abspath(program), path)
        session.read_for(SETTLE_S)
        test_moving(session)
        test_search(session)
        test_help(session)
        test_follow(session, path)
        session.press("q")
        status = session.finish()
        check(os.WIFEXITED(status) and os.WEXITSTATUS(status) == 0,
              "q quits with status 0", session)


if __name__ == "__main__":
    main()
