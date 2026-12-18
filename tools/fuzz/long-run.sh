#!/bin/bash
# SPDX-License-Identifier: LGPL-3.0-or-later
# Copyright (C) 2026 Carlos Andrioli <1162055+jandrioli@users.noreply.github.com>
#
# =============================================================================
# long-run.sh - a long AFL++ fuzzing run of mdrioli, in its own folder.
#
# Everything is printed to the terminal (nothing is hidden or sent to
# /dev/null). The same output is also saved to logs/run-DATE.log with tee, so
# you can paste it later. Sections are separated by ======================== so
# the log is easy to read.
#
# 1) MAKE A FOLDER JUST FOR THIS TEST AND COPY THE FILES (copy-paste this):
#
#      REPO=/path/to/your/checkout/of/this/project    # <- edit this line
#      mkdir -p ~/mdrioli-fuzz && cd ~/mdrioli-fuzz
#      cp "$REPO"/tools/fuzz/long-run.sh .
#      cp -r "$REPO"/src ./src
#      mkdir -p dict seeds/themes
#      cp "$REPO"/tools/fuzz/*.dict dict/
#      cp "$REPO"/tests/sample.md "$REPO"/tests/hostile.md \
#         "$REPO"/tools/fuzz/seed-small.md seeds/
#      cp "$REPO"/themes/*.json seeds/themes/
#      chmod +x long-run.sh
#
#    Optional but recommended: put more small .md files into seeds/ (real
#    documents make the fuzzer smarter). Do not put private files there.
#
#    The folder must contain exactly: long-run.sh, src/, dict/, seeds/.
#    Everything the run creates goes into work/ and logs/ inside it.
#
# 2) ONCE: let AFL++ tune the machine (optional, needs your password):
#      sudo afl-system-config
#
# 3) RUN IT (the number is the duration in seconds; default 86400 = 24 hours):
#      ./long-run.sh 3600        # 1 hour sanity run
#      ./long-run.sh 86400       # 24 hours
#    Use tmux or screen if you want to close the terminal.
#    Number of fuzzers: JOBS=6 ./long-run.sh 86400   (default: cores - 1,
#    at least 4).
#
# 4) STOP EARLY with Ctrl-C: the fuzzers are stopped and the summary is
#    printed. Send me logs/run-*.log when it is done.
# =============================================================================
set -u -o pipefail

duration=${1:-86400}
progress_every=${PROGRESS_EVERY:-120}
here=$(cd "$(dirname "$0")" && pwd)

sep() {
  echo ========================
}

section() {
  echo
  sep
  echo "== $*"
  sep
}

die() {
  sep
  echo "ERROR: $*"
  sep
  exit 1
}

cd "${here}" || die "cannot enter ${here}"

# --- 0. Safety: only run in the dedicated folder ----------------------------
if [[ -f Makefile && -d src/md4c && -d tests ]]; then
  die "this is the project folder. Copy long-run.sh to a new, empty folder (see the instructions at the top of this script)."
fi
if [[ ${here} == "${HOME}" ]]; then
  die "do not run this in your home folder. Use a dedicated folder."
fi

mkdir -p logs work || die "cannot create logs/ and work/"
log=logs/run-$(date +%Y-%m-%d_%H%M%S).log
# From here on everything goes to the terminal AND to the log file.
exec > >(tee -a "${log}") 2>&1

section "START $(date '+%Y-%m-%d %H:%M:%S') duration=${duration}s"
echo "folder:   ${here}"
echo "log file: ${here}/${log}"

# --- 1. Required files --------------------------------------------------------
section "1. CHECK THE COPIED FILES"
missing=0
for f in src/main.c src/md4c/md4c.c src/themes_data.c dict/markdown.dict \
  dict/style-json.dict seeds/sample.md seeds/hostile.md; do
  if [[ -e ${f} ]]; then
    echo "ok       ${f}"
  else
    echo "MISSING  ${f}"
    missing=1
  fi
done
if [[ -z $(find seeds/themes -name "*.json" 2>/dev/null | head -1) ]]; then
  echo "MISSING  seeds/themes/*.json"
  missing=1
else
  echo "ok       seeds/themes/*.json ($(find seeds/themes -name "*.json" | wc -l) files)"
fi
[[ ${missing} -eq 0 ]] || die "files are missing: redo step 1 of the instructions at the top of this script."
echo "extra seeds in seeds/: $(find seeds -maxdepth 1 -name '*.md' | wc -l) markdown files"

# --- 2. Tools and machine -----------------------------------------------------
section "2. TOOLS AND MACHINE"
for t in afl-fuzz afl-clang-fast afl-whatsup; do
  if command -v "${t}" >/dev/null 2>&1; then
    echo "ok       ${t} -> $(command -v "${t}")"
  else
    die "${t} is not installed (sudo apt install afl++ clang)."
  fi
done
afl-fuzz -h 2>&1 | head -1
clang --version | head -1
uname -srm
cores=$(nproc)
echo "cores: ${cores}"
echo "core_pattern: $(cat /proc/sys/kernel/core_pattern)"
if [[ $(cat /proc/sys/kernel/core_pattern) == \|* ]]; then
  echo "NOTE: core_pattern pipes to a program. Either run 'sudo afl-system-config'"
  echo "      once, or accept that AFL_I_DONT_CARE_ABOUT_MISSING_CRASHES=1 is set"
  echo "      below (AFL++ still saves every crash it detects itself)."
fi
echo "governor: $(cat /sys/devices/system/cpu/cpu0/cpufreq/scaling_governor 2>/dev/null || echo unknown)"
echo "free disk here: $(df -h --output=avail . | tail -1)"

# --- 3. What exactly is being fuzzed ---------------------------------------
section "3. SOURCE FINGERPRINT (ties this log to the exact code)"
(cd src && find . -name '*.c' -o -name '*.h' | sort | xargs sha256sum)

# --- 4. Build -------------------------------------------------------------------
section "4. BUILD (AFL++ + AddressSanitizer + UBSan)"
rm -rf work/build
mkdir -p work/build
sources=(
  src/main.c src/cli.c src/completion.c src/source.c src/live.c src/render.c
  src/render_state.c src/table.c src/wrap.c src/textutil.c src/strbuf.c
  src/links.c src/theme.c src/theme_json.c src/themes_data.c src/fx.c
  src/search.c src/view.c
  src/md4c/md4c.c
)
echo "--- main binary"
AFL_USE_ASAN=1 AFL_USE_UBSAN=1 afl-clang-fast -g -O1 -std=c11 \
  -D_XOPEN_SOURCE=700 -Isrc -o work/build/mdrioli_afl "${sources[@]}" ||
  die "the build failed (see the compiler output above)."
echo "built work/build/mdrioli_afl ($(stat -c %s work/build/mdrioli_afl) bytes)"
echo "--- CMPLOG binary (helps with exact keywords; optional)"
cmplog_args=()
if AFL_LLVM_CMPLOG=1 AFL_USE_ASAN=1 afl-clang-fast -g -O1 -std=c11 \
  -D_XOPEN_SOURCE=700 -Isrc -o work/build/mdrioli_cmplog "${sources[@]}"; then
  echo "built work/build/mdrioli_cmplog"
  cmplog_args=(-c "${here}/work/build/mdrioli_cmplog")
else
  echo "CMPLOG build failed: continuing without it."
fi
echo "--- sanity check of the binary"
work/build/mdrioli_afl -v || die "the fuzz binary does not run."

# --- 5. Seeds ----------------------------------------------------------------
section "5. SEEDS"
rm -rf work/in-md work/in-json work/in-cfg work/xdg
mkdir -p work/in-md work/in-json work/in-cfg work/xdg
cp seeds/*.md work/in-md/
cp seeds/themes/*.json work/in-json/
printf 'style: "dark"\nwidth: 40\npager: false\n' >work/in-cfg/a.yml
printf '# comment\nstyle: notty\nwidth: 0\n' >work/in-cfg/b.yml
for d in in-md in-json in-cfg; do
  echo "${d}: $(find "work/${d}" -type f | wc -l) files, $(du -sh "work/${d}" | cut -f1)"
done

# --- 6. Launch ------------------------------------------------------------------
section "6. LAUNCH"
jobs_wanted=${JOBS:-$((cores > 4 ? cores - 1 : 4))}
echo "fuzzers to start: ${jobs_wanted} (cores: ${cores})"

export XDG_CONFIG_HOME=${here}/work/xdg HOME=${here}/work/xdg
export COLORTERM=truecolor
export AFL_I_DONT_CARE_ABOUT_MISSING_CRASHES=1 AFL_SKIP_CPUFREQ=1
export AFL_NO_UI=1 AFL_NO_AFFINITY=1

sample=${here}/seeds/sample.md
bin=${here}/work/build/mdrioli_afl
names=()
pids=()

# start NAME TARGET [extra env words are set by the caller]
start() {
  local name=$1 target=$2 role=$3
  shift 3
  local input="" dictionary="" extra=()
  case ${target} in
    md)
      input=work/in-md
      dictionary=dict/markdown.dict
      cmd=("${bin}" -s notty -w 80 @@)
      ;;
    md-color)
      input=work/in-md
      dictionary=dict/markdown.dict
      cmd=("${bin}" -s dark -w 0 --gradient @@)
      ;;
    json)
      input=work/in-json
      dictionary=dict/style-json.dict
      cmd=("${bin}" -s @@ "${sample}")
      ;;
    cfg)
      input=work/in-cfg
      dictionary=""
      cmd=("${bin}" --config @@ -s notty "${sample}")
      ;;
    *) die "unknown target ${target}" ;;
  esac
  [[ -n ${dictionary} ]] && extra+=(-x "${dictionary}")
  echo "start ${name} (${target}, ${role})"
  if [[ ${target} == md-color ]]; then export CLICOLOR_FORCE=1; fi
  afl-fuzz -V "${duration}" -m none -t 3000 -i "${input}" \
    -o "work/out-${target}" "${extra[@]}" "$@" "-${role:0:1}" "${name}" \
    -- "${cmd[@]}" > >(sed -u -E "s/\x1b\[[0-9;?]*[a-zA-Z]//g; s/^/[${name}] /") 2>&1 &
  pids+=("$!")
  names+=("${name}:${target}")
  unset CLICOLOR_FORCE
}

# One master per target, then secondaries cycling over the big targets.
start md-m md M
start md-color-m md-color M
start json-m json M
start cfg-m cfg M
cycle=(md json md-color md)
extra_started=0
while [[ ${#pids[@]} -lt ${jobs_wanted} ]]; do
  target=${cycle[$((extra_started % ${#cycle[@]}))]}
  extra_started=$((extra_started + 1))
  if [[ ${extra_started} -le 2 && ${#cmplog_args[@]} -gt 0 ]]; then
    start "${target}-s${extra_started}" "${target}" S "${cmplog_args[@]}"
  else
    start "${target}-s${extra_started}" "${target}" S
  fi
done
echo "started ${#pids[@]} fuzzers"

# --- 7. Stop handling and summary -----------------------------------------------
summary() {
  section "SUMMARY $(date '+%Y-%m-%d %H:%M:%S')"
  local d f total_crashes=0 total_hangs=0 n_crash n_hang
  for d in work/out-*/*; do
    [[ -f ${d}/fuzzer_stats ]] || continue
    awk -F' *: *' -v name="${d}" '
      $1=="run_time"{rt=$2} $1=="execs_done"{ex=$2}
      $1=="execs_per_sec"{sp=$2} $1=="corpus_count"{co=$2}
      $1=="edges_found"{ed=$2} $1=="total_edges"{te=$2}
      $1=="saved_crashes"{cr=$2} $1=="saved_hangs"{hg=$2}
      END{printf "%-26s run=%ss execs=%s speed=%.0f/s corpus=%s edges=%s/%s crashes=%s hangs=%s\n",
        name,rt,ex,sp,co,ed,te,cr,hg}' "${d}/fuzzer_stats"
    n_crash=$(find "${d}/crashes" -type f ! -name README.txt 2>/dev/null | wc -l)
    n_hang=$(find "${d}/hangs" -type f 2>/dev/null | wc -l)
    total_crashes=$((total_crashes + n_crash))
    total_hangs=$((total_hangs + n_hang))
  done
  sep
  echo "TOTAL crashes=${total_crashes} hangs=${total_hangs}"
  if [[ ${total_crashes} -gt 0 || ${total_hangs} -gt 0 ]]; then
    sep
    echo "FILES TO LOOK AT:"
    find work/out-*/*/crashes work/out-*/*/hangs -type f ! -name README.txt \
      -printf '%p (%s bytes)\n' 2>/dev/null
    sep
    echo "HOW TO REPRODUCE (examples, use the target of the folder name):"
    echo "  work/build/mdrioli_afl -s notty -w 80 <file in work/out-md/*/crashes>"
    echo "  work/build/mdrioli_afl -s <file in work/out-json/*/crashes> seeds/sample.md"
    echo "  work/build/mdrioli_afl --config <file in work/out-cfg/*/crashes> seeds/sample.md"
    echo "  afl-tmin -i <file> -o minimal -- work/build/mdrioli_afl -s notty -w 80 @@"
    echo "Send me this log and the (minimised) files."
  fi
  sep
  echo "log file: ${here}/${log}"
  return $((total_crashes + total_hangs > 0 ? 1 : 0))
}

stopping=0
# shellcheck disable=SC2329 # called through the trap below
on_interrupt() {
  stopping=1
  section "INTERRUPTED: stopping the fuzzers"
  kill "${pids[@]}" 2>/dev/null
}
trap on_interrupt INT TERM

# --- 8. Progress -------------------------------------------------------------------
section "7. RUNNING (progress every ${progress_every}s; Ctrl-C stops early)"
started=$(date +%s)
alive() {
  local p n=0
  for p in "${pids[@]}"; do
    kill -0 "${p}" 2>/dev/null && n=$((n + 1))
  done
  echo "${n}"
}
while [[ $(alive) -gt 0 && ${stopping} -eq 0 ]]; do
  sleep "${progress_every}" &
  wait $! 2>/dev/null
  [[ ${stopping} -eq 0 && $(alive) -gt 0 ]] || break
  sep
  echo "progress $(date '+%H:%M:%S') elapsed=$(($(date +%s) - started))s of ${duration}s alive=$(alive)/${#pids[@]}"
  for d in work/out-*; do
    afl-whatsup -s "${d}" 2>&1 | grep -E "Fuzzers alive|Total run time|Total execs|Cumulative speed|Pending|Crashes saved|Hangs saved|Cycles without finds" || true
    echo "---"
  done
done
wait "${pids[@]}" 2>/dev/null

# --- 9. Done ---------------------------------------------------------------------------
section "8. FINISHED $(date '+%Y-%m-%d %H:%M:%S')"
summary
status=$?
sep
echo "exit status ${status} (0 = no crashes and no hangs)"
sep
sleep 1 # let tee flush the last lines into the log
exit "${status}"
