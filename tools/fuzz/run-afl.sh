#!/bin/bash
# SPDX-License-Identifier: LGPL-3.0-or-later
# Copyright (C) 2026 Carlos Andrioli <1162055+jandrioli@users.noreply.github.com>
#
# Builds mdrioli with AFL++ (ASan + UBSan) and fuzzes four targets in parallel:
#   md        Markdown file, plain output
#   md-color  Markdown file, colours + gradient, unwrapped
#   json      a glamour style file given with -s
#   cfg       a config file given with --config
# Usage: tools/fuzz/run-afl.sh [SECONDS] [WORKDIR]     (default 600, ./fuzz-work)
# Crashes and hangs end up in WORKDIR/out-*/*/crashes and .../hangs.
set -u -o pipefail

seconds=${1:-600}
work=${2:-fuzz-work}
root=$(cd "$(dirname "$0")/../.." && pwd)
src=${root}/src
dict=${root}/tools/fuzz
sample=${root}/tests/sample.md

mkdir -p "${work}/in-md" "${work}/in-json" "${work}/in-cfg" "${work}/xdg" || exit 1
cd "${work}" || exit 1

AFL_USE_ASAN=1 AFL_USE_UBSAN=1 AFL_QUIET=1 afl-clang-fast -g -O1 -std=c11 \
  -D_XOPEN_SOURCE=700 -I"${src}" -o mdrioli_afl \
  "${src}"/{main,cli,completion,source,live,render,render_state,table,wrap,textutil}.c \
  "${src}"/{strbuf,links,theme,theme_json,themes_data,fx}.c \
  "${src}"/md4c/md4c.c || exit 1

cp "${sample}" "${root}/tests/hostile.md" "${dict}/seed-small.md" in-md/
cp "${root}"/themes/*.json in-json/
printf 'style: "dark"\nwidth: 40\npager: false\n' >in-cfg/a.yml

# The fuzzed program must not read the real user's config or be slowed by it.
export XDG_CONFIG_HOME=${PWD}/xdg HOME=${PWD}/xdg COLORTERM=truecolor
export AFL_I_DONT_CARE_ABOUT_MISSING_CRASHES=1 AFL_SKIP_CPUFREQ=1
export AFL_NO_UI=1 AFL_NO_AFFINITY=1

run() { # name input dict-or-empty -- program args...
  local name=$1 input=$2 dictionary=$3
  shift 4
  local dict_args=()
  [[ -n ${dictionary} ]] && dict_args=(-x "${dictionary}")
  afl-fuzz -V "${seconds}" -m none -t 3000 -i "${input}" -o "out-${name}" \
    "${dict_args[@]}" -M "${name}" -- "$@" >"${name}.log" 2>&1 &
}

run md in-md "${dict}/markdown.dict" -- ./mdrioli_afl -s notty -w 80 @@
CLICOLOR_FORCE=1 run md-color in-md "${dict}/markdown.dict" -- \
  ./mdrioli_afl -s dark -w 0 --gradient @@
run json in-json "${dict}/style-json.dict" -- ./mdrioli_afl -s @@ "${sample}"
run cfg in-cfg "" -- ./mdrioli_afl --config @@ -s notty "${sample}"
wait
for d in out-*/*; do
  printf '%s: crashes=%s hangs=%s\n' "${d}" \
    "$(find "${d}/crashes" -type f ! -name README.txt | wc -l)" \
    "$(find "${d}/hangs" -type f | wc -l)"
done
