#!/usr/bin/env bash
# Runs every .md under md-bulk/ through mdview and reports crashes, hangs,
# sanitizer errors, slow files and escape/control-character injection.
#
# Usage: md-bulk/run-corpus.sh [--asan] [--timeout SECS] [--mem-mb MB]
#   --asan   also build an ASan+UBSan copy (in a temp dir, repo untouched) and
#            run the corpus through it too.
# Exit status: 0 = no problem found, 1 = at least one crash/hang/sanitizer/
# injection failure.
set -u
HERE="$(cd "$(dirname "$0")" && pwd)"
ROOT="$(dirname "$HERE")"
TMO=10
MEM_MB=1024
ASAN=0
while [ $# -gt 0 ]; do
  case "$1" in
    --asan) ASAN=1 ;;
    --timeout) shift; TMO="$1" ;;
    --mem-mb) shift; MEM_MB="$1" ;;
    *) echo "unknown option: $1" >&2; exit 2 ;;
  esac
  shift
done

WORK="$(mktemp -d "${TMPDIR:-/tmp}/mdcorpus.XXXXXX")"
trap 'rm -rf "$WORK"' EXIT

BINS=("$ROOT/mdview")
[ -x "$ROOT/mdview" ] || { echo "build first: make -C $ROOT mdview" >&2; exit 2; }

if [ "$ASAN" -eq 1 ]; then
  echo "== building ASan+UBSan copy"
  # shellcheck disable=SC2046
  clang -std=c11 -D_XOPEN_SOURCE=700 -O1 -g -fno-omit-frame-pointer \
    -fsanitize=address,undefined -fno-sanitize-recover=undefined \
    -I"$ROOT/src" -o "$WORK/mdview-asan" \
    $(ls "$ROOT"/src/*.c) "$ROOT/src/md4c/md4c.c" || { echo "asan build failed" >&2; exit 2; }
  BINS+=("$WORK/mdview-asan")
fi

export ASAN_OPTIONS="exitcode=99:detect_leaks=1:abort_on_error=0"
export UBSAN_OPTIONS="exitcode=99:print_stacktrace=1"

fail=0; total=0; slow=0; errexit=0
report="$WORK/report.txt"; : >"$report"

while IFS= read -r -d '' f; do
  for bin in "${BINS[@]}"; do
    label="$(basename "$bin")"
    for style in dark notty; do
      total=$((total + 1))
      out="$WORK/out.bin"; err="$WORK/err.txt"
      start=$(date +%s.%N)
      (
        # ASan reserves terabytes of shadow address space, so ulimit -v makes
        # it abort on every run; it gets its own RSS cap instead.
        if [ "$label" = mdview-asan ]; then
          export ASAN_OPTIONS="$ASAN_OPTIONS:hard_rss_limit_mb=$MEM_MB"
        else
          ulimit -v $((MEM_MB * 1024))
        fi
        CLICOLOR_FORCE=1 timeout "$TMO" "$bin" -s "$style" -w 80 "$f" >"$out" 2>"$err"
      )
      rc=$?
      secs=$(awk -v a="$start" -v b="$(date +%s.%N)" 'BEGIN{printf "%.2f", b-a}')
      rel="${f#"$ROOT"/}"
      if [ "$rc" -eq 124 ]; then
        echo "HANG      [$label/$style] $rel (> ${TMO}s)" >>"$report"; fail=1
      elif [ "$rc" -eq 99 ]; then
        echo "SANITIZER [$label/$style] $rel: $(grep -m1 -E 'ERROR|runtime error' "$err")" >>"$report"; fail=1
      elif [ "$rc" -ge 128 ]; then
        echo "CRASH     [$label/$style] $rel (signal $((rc - 128)))" >>"$report"; fail=1
      else
        [ "$rc" -ne 0 ] && { errexit=$((errexit + 1)); echo "ERROR-EXIT [$label/$style] $rel (rc=$rc): $(head -c 100 "$err" | tr '\n' ' ')" >>"$report"; }
        if [ "$style" = dark ] && ! python3 -I "$ROOT/tests/no_injection.py" <"$out" >/dev/null; then
          echo "INJECTION [$label/$style] $rel: $(python3 -I "$ROOT/tests/no_injection.py" <"$out")" >>"$report"; fail=1
        fi
        if awk -v s="$secs" 'BEGIN{exit !(s > 3)}'; then
          slow=$((slow + 1)); echo "SLOW      [$label/$style] $rel (${secs}s)" >>"$report"
        fi
      fi
    done
  done
done < <(find "$HERE" -type f -name '*.md' -print0 | sort -z)

echo "== ran $total renders over $(find "$HERE" -type f -name '*.md' | wc -l) files, binaries: ${#BINS[@]}"
echo "== slow(>3s): $slow, non-zero exits (informational): $errexit"
if [ -s "$report" ]; then sort "$report" | uniq; else echo "(no findings)"; fi
if [ "$fail" -eq 0 ]; then echo "RESULT: PASS"; else echo "RESULT: FAIL"; fi
exit "$fail"
