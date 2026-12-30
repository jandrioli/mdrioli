#!/bin/sh
# SPDX-License-Identifier: LGPL-3.0-or-later
# Copyright (C) 2026 Carlos Andrioli <1162055+jandrioli@users.noreply.github.com>
# 1. Golden test: plain-text output of tests/sample.md must not change.
#    Update tests/sample.expected only after reading the new output:
#      ./mdrioli -s notty -w 60 tests/sample.md > tests/sample.expected
# 2. If glow is installed, every colour style must paint each character the
#    same colour as glow does (tests/style_compare.py).
set -eu
cd "$(dirname "$0")/.."
# Python 3: $PYTHON if set, else python3, else the newest python3.N on PATH.
# OpenBSD and NetBSD packages install python3.11, python3.12... and do not
# always add a plain python3.
if [ -z "${PYTHON:-}" ]; then
  for candidate in python3 python3.14 python3.13 python3.12 python3.11 \
    python3.10 python3.9; do
    if command -v "$candidate" >/dev/null 2>&1; then
      PYTHON=$candidate
      break
    fi
  done
fi
if [ -z "${PYTHON:-}" ] || ! command -v "$PYTHON" >/dev/null 2>&1; then
  echo "FAIL: Python 3 is needed by the hostile-file test (tests/no_injection.py);"
  echo "      install it, or set PYTHON to its name or path"
  exit 1
fi
# limit SECONDS COMMAND...: GNU timeout, or coreutils' gtimeout on macOS.
# With neither, the command runs unlimited (a hang then shows as a stuck test).
if command -v timeout >/dev/null 2>&1; then
  time_limit=timeout
elif command -v gtimeout >/dev/null 2>&1; then
  time_limit=gtimeout
else
  time_limit=
  echo "warn: no timeout or gtimeout, hang tests run without a time limit"
fi
limit() {
  seconds=$1
  shift
  if [ -n "${time_limit}" ]; then
    "${time_limit}" "${seconds}" "$@"
  else
    "$@"
  fi
}
./mdrioli -s notty -w 60 tests/sample.md | diff -u tests/sample.expected - &&
  echo "ok: sample.md renders as expected"
# 3b. The version printed by --version is the one in src/VERSION.h.
expected=$(tools/bump-version.sh show)
./mdrioli --version | grep -q "^mdrioli version ${expected} (compiled " ||
  {
    echo "FAIL: --version does not match src/VERSION.h (${expected})"
    exit 1
  }
echo "ok: --version is ${expected}"
# 3a. --version is one line, like glow's: no author or licence text.
if [ "$(./mdrioli --version | wc -l)" -ne 1 ]; then
  echo "FAIL: --version is not a single line"
  exit 1
fi
echo "ok: --version is a single line"
# 3a2. The compile time is a real date and time, e.g. "Nov 25 2026 22:10:03".
./mdrioli --version | grep -q -E \
  '\(compiled [A-Z][a-z]{2} [ 0-9][0-9] [0-9]{4} [0-9]{2}:[0-9]{2}:[0-9]{2}\)$' ||
  {
    echo "FAIL: --version does not show a compile date and time"
    exit 1
  }
echo "ok: --version shows the compile date and time"
# 3. A hostile file must not get any escape or control character through.
for style in dark notty; do
  CLICOLOR_FORCE=1 ./mdrioli -s "$style" -w 60 tests/hostile.md |
    "$PYTHON" -I tests/no_injection.py
done
# 3c. Shell completions and the man page agree with the program.
sh tests/completion.sh
# 3d. --live keys in a pseudo-terminal: scrolling, counts, search, help, F.
limit 60 "$PYTHON" -I tests/live_keys.py ./mdrioli
# 3e. A bad width: in the config file must not erase style:, and -w takes
# plain digits only, as glow does.
work=$(mktemp -d)
printf 'style: ascii\nwidth: abc\n' >"$work/c.yml"
echo '**bold**' | ./mdrioli --config "$work/c.yml" - | grep -q -F '**bold**' ||
  {
    echo "FAIL: a bad width in the config file changed the style"
    exit 1
  }
rm -rf "$work"
echo "ok: a bad width in the config file keeps the style"
# 3e2. -w takes plain digits only, as glow does.
for width in +5 ' 5'; do
  if echo x | ./mdrioli -w "$width" - >/dev/null 2>&1; then
    echo "FAIL: -w '$width' was accepted"
    exit 1
  fi
done
echo "ok: -w rejects a sign and leading spaces"
# 3f. An image inside a link: both addresses are shown.
echo '[![alt](http://i/x.png)](http://page)' | ./mdrioli -s notty -w 80 - |
  grep -q 'http://i/x.png.*http://page' ||
  {
    echo "FAIL: nested link: an address is lost"
    exit 1
  }
echo "ok: an image inside a link shows both addresses"
# 3f2. The outer hyperlink resumes after an image.
work=$(mktemp -d)
esc=$(printf '\033')
echo '[before ![alt](http://i/x.png) AFTER](http://page)' |
  CLICOLOR_FORCE=1 ./mdrioli -s dark -w 80 - |
  sed "s/${esc}\[[0-9;]*m//g" >"$work/out"
{ grep -q -F "${esc}]8;;http://page${esc}\\ AFTER" "$work/out" &&
  grep -q -F 'http://i/x.png' "$work/out"; } ||
  {
    echo "FAIL: nested link: the outer link does not resume after the image"
    exit 1
  }
rm -rf "$work"
echo "ok: the outer link resumes after an image"
# 3f3. Nesting beyond the limit becomes plain text, with a message.
work=$(mktemp -d)
open=
close=
i=0
while [ "$i" -lt 70 ]; do
  open="${open}!["
  close="${close}](u)"
  i=$((i + 1))
done
echo "${open}core${close}" | ./mdrioli -s notty -w 0 - >"$work/out" 2>"$work/err"
{ grep -q -F core "$work/out" &&
  grep -q -F 'nested deeper than 64' "$work/err" &&
  [ "$(grep -o 'Image:' "$work/out" | wc -l)" -eq 64 ]; } ||
  {
    echo "FAIL: 70 nested images are not flattened with a message"
    exit 1
  }
rm -rf "$work"
echo "ok: nesting beyond 64 is shown as plain text"
# 3g. A gradient rule must not split UTF-8 characters.
work=$(mktemp -d)
printf '{"hr":{"format":"\\n\342\224\200\342\224\200\\n"}}' >"$work/hr.json"
printf -- '---\n' |
  CLICOLOR_FORCE=1 ./mdrioli -s "$work/hr.json" --gradient - |
  grep -q -F "$(printf 'm\342\224\200\033')" ||
  {
    echo "FAIL: the gradient rule splits UTF-8 characters"
    exit 1
  }
rm -rf "$work"
echo "ok: the gradient rule keeps UTF-8 characters whole"
# 4. Limits: a style file with absurd numbers (found by AFL++, it used to hang),
#    a huge width, and endless input must all end quickly.
# shellcheck disable=SC2016 # the backticks are Markdown, not a command
printf -- '- a\n  - b\n\n```\ncode\n```\n' >"${TMPDIR:-/tmp}/mdrioli-limits.md"
# `cmd && echo ok` would not stop the script when cmd fails (set -e ignores
# the left side of &&), so every check below says FAIL and exits itself.
if limit 10 ./mdrioli -s tests/huge-numbers.json \
  "${TMPDIR:-/tmp}/mdrioli-limits.md" >/dev/null; then
  echo "ok: huge style numbers are clamped"
else
  echo "FAIL: huge style numbers hung or failed"
  exit 1
fi
if limit 10 ./mdrioli -w 18446744073709551615 -s notty tests/sample.md \
  >/dev/null; then
  echo "ok: huge width is safe"
else
  echo "FAIL: huge width hung or failed"
  exit 1
fi
# A table cell that wraps into ~700,000 lines. Looking each line up by its
# number made this cost the square of the line count (a 1 MB cell took 11 s,
# found by fuzzing, see SECURITY-AUDIT.md F7); it must be linear: ~0.3 s.
"$PYTHON" -I - >"${TMPDIR:-/tmp}/mdrioli-bigcell.md" <<'PY'
columns = 12
print("|" + "|".join(" h%d " % i for i in range(columns)) + "|")
print("|" + "|".join("---" for _ in range(columns)) + "|")
print("| " + "ab " * 700000 + "|" + "|".join(" y " for _ in range(columns - 1)) + "|")
PY
if limit 10 ./mdrioli -s notty -w 80 "${TMPDIR:-/tmp}/mdrioli-bigcell.md" \
  >/dev/null; then
  echo "ok: a huge table cell renders in linear time"
else
  rm -f "${TMPDIR:-/tmp}/mdrioli-bigcell.md"
  echo "FAIL: a 2 MB table cell took more than 10 s (quadratic wrapping?)"
  exit 1
fi
rm -f "${TMPDIR:-/tmp}/mdrioli-bigcell.md"
# -w 0 pads every table row to the widest cell, so one 10,000-column cell and
# 4,000 short rows give about 40 MB of output from a 50 KB file (glow does the
# same). Padding used to be added one space at a time (found by fuzzing, see
# SECURITY-AUDIT.md F8); the output must be complete and fast.
"$PYTHON" -I - >"${TMPDIR:-/tmp}/mdrioli-widecell.md" <<'PY'
print("| h | h |")
print("|---|---|")
print("| " + "a" * 10000 + " | b |")
for _ in range(4000):
    print("| x | y |")
PY
widecell_bytes=$(limit 10 ./mdrioli -s notty -w 0 \
  "${TMPDIR:-/tmp}/mdrioli-widecell.md" | wc -c)
rm -f "${TMPDIR:-/tmp}/mdrioli-widecell.md"
# 4,002 rows of at least 10,000 padded columns each.
if [ "${widecell_bytes}" -ge 40000000 ]; then
  echo "ok: -w 0 pads a table with one very wide cell completely"
else
  echo "FAIL: -w 0 wide-cell table gave ${widecell_bytes} bytes (cut short or too slow)"
  exit 1
fi
# 70,000,000 bytes with dd: OpenBSD's head has no -c (POSIX does not either),
# and an empty input would make this test pass for the wrong reason.
if dd if=/dev/zero bs=1000000 count=70 2>/dev/null |
  limit 20 ./mdrioli -s notty - 2>/dev/null; then
  echo "FAIL: input over 64 MiB was accepted"
  exit 1
else
  echo "ok: input over 64 MiB is refused"
fi
rm -f "${TMPDIR:-/tmp}/mdrioli-limits.md"
# 4b. --allow-large-input says that it does nothing for a URL.
# Port 1 on localhost refuses at once, so no network is needed.
./mdrioli --allow-large-input http://127.0.0.1:1/ 2>&1 |
  grep -q -F 'has no effect on a URL' ||
  {
    echo "FAIL: --allow-large-input does not say it is ignored for a URL"
    exit 1
  }
echo "ok: --allow-large-input is reported as ignored for a URL"
# --allow-large-input lifts the limit for files and pipes. 71 MB of short
# paragraphs: one endless line, as from /dev/zero, needs about 2 GB of memory.
awk 'BEGIN { for (i = 0; i < 4200000; i++) print "some words here\n" }' |
  limit 120 ./mdrioli --allow-large-input -s notty - >/dev/null 2>&1 ||
  {
    echo "FAIL: --allow-large-input did not accept 70 MB"
    exit 1
  }
echo "ok: --allow-large-input accepts more than 64 MiB"
glow_major=
if command -v glow >/dev/null 2>&1; then
  # "glow version 2.1.2 (d37e988)" gives 2; an unknown format gives nothing.
  glow_major=$(glow --version 2>/dev/null |
    sed -n 's/^glow version v*\([0-9][0-9]*\)\..*/\1/p')
fi
if [ -n "${glow_major}" ] && [ "${glow_major}" -lt 3 ]; then
  echo "skip: glow ${glow_major}.x is older than 3.0, colour comparison not run"
elif command -v glow >/dev/null 2>&1; then
  tmp=$(mktemp -d)
  for style in dark light dracula tokyo-night pink; do
    limit 20 env CLICOLOR_FORCE=1 COLORTERM=truecolor \
      glow -s "$style" -w 60 tests/sample.md </dev/null >"$tmp/g.raw"
    CLICOLOR_FORCE=1 COLORTERM=truecolor \
      ./mdrioli -s "$style" -w 60 tests/sample.md >"$tmp/m.raw"
    result=$("$PYTHON" -I tests/style_compare.py "$tmp/g.raw" "$tmp/m.raw" |
      tail -1)
    echo "style $style: $result"
    case "$result" in
      *"mismatches 0") ;;
      *)
        rm -rf "$tmp"
        exit 1
        ;;
    esac
  done
  rm -rf "$tmp"
else
  echo "skip: glow not installed, colour comparison not run"
fi
