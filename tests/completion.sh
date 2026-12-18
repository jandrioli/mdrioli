#!/bin/sh
# SPDX-License-Identifier: LGPL-3.0-or-later
# Copyright (C) 2026 Carlos Andrioli <1162055+jandrioli@users.noreply.github.com>
#
# Checks the shell completions (src/completion.c, completions/) and the man
# page (man/mdrioli.1) against the program itself, so none of them can drift:
#   1. the flags in `--help` are exactly the flags the completions know;
#   2. the commands match, and every style loads and has a themes/ file;
#   3. the committed completions/ files are what the program prints now;
#   4. bash completion gives the right answers (when bash is installed);
#   5. zsh, fish syntax and the man page lint (when those tools are installed);
#   6. the man page has the current version and names every flag.
# Run by tests/run.sh, or alone from the project folder.
set -eu
cd "$(dirname "$0")/.."

fail() {
  echo "FAIL: $*"
  exit 1
}

# 1. Flags: `--help` against the fish script (one `complete` line per flag).
help_flags=$(./mdrioli --help | awk '/^ +-/ {
  for (i = 1; i <= NF; i++) {
    if ($i ~ /^--?[a-z][a-z-]*,?$/) { gsub(",", "", $i); print $i } else break
  }
}' | sort)
# awk, not grep -o: BusyBox grep -o drops matches when given several patterns.
completion_flags=$(./mdrioli completion fish | awk '
  /^complete -c mdrioli / && / -l / {
    for (i = 1; i <= NF; i++) {
      if ($i == "-d") break
      if ($i == "-s") print "-" $(i + 1)
      if ($i == "-l") print "--" $(i + 1)
    }
  }' | sort)
[ -n "${help_flags}" ] || fail "no flags found in --help"
[ "${help_flags}" = "${completion_flags}" ] ||
  fail "flags differ between --help and the completions:
--help:      $(echo "${help_flags}" | tr '\n' ' ')
completions: $(echo "${completion_flags}" | tr '\n' ' ')"
echo "ok: completions know exactly the flags of --help"

# 2. Commands and styles.
help_commands=$(./mdrioli --help | awk '/^Available Commands:/ {on = 1; next}
  /^$/ {on = 0} on {print $1}' | sort)
completion_commands=$(./mdrioli completion fish |
  sed -n 's/^complete -c mdrioli -n __fish_use_subcommand -a \([a-z]*\) .*/\1/p' |
  sort)
[ "${help_commands}" = "${completion_commands}" ] ||
  fail "commands differ between --help and the completions"
echo "ok: completions know exactly the commands of --help"
styles=$(./mdrioli completion fish | sed -n "s/^complete .* -l style .*-a '\([^']*\)'.*/\1/p")
[ -n "${styles}" ] || fail "no styles in the fish completion"
for style in ${styles}; do
  ./mdrioli -s "${style}" tests/sample.md >/dev/null 2>&1 ||
    fail "completion offers style '${style}', which does not load"
done
for file in themes/*.json; do
  name=$(basename "${file}" .json)
  case " ${styles} " in
    *" ${name} "*) ;;
    *) fail "themes/${file##*/} is not offered by the completions" ;;
  esac
done
echo "ok: every offered style loads and every theme is offered"

# 3. The committed copies are current.
for pair in bash:mdrioli.bash zsh:_mdrioli fish:mdrioli.fish \
  powershell:mdrioli.ps1; do
  shell=${pair%%:*}
  file=completions/${pair#*:}
  ./mdrioli completion "${shell}" | cmp -s - "${file}" ||
    fail "${file} is out of date: run 'make completions'"
done
echo "ok: completions/ matches what the program prints"

# 4. bash: ask the completion function what it would offer.
if command -v bash >/dev/null 2>&1; then
  workdir=$(mktemp -d)
  ./mdrioli completion bash >"${workdir}/mdrioli.bash"
  bash_offer() { # WORDS...: the last word is the one being completed
    (cd "${workdir}" && bash -c '
      . ./mdrioli.bash
      compopt() { :; }
      COMP_WORDS=("$@")
      COMP_CWORD=$(($# - 1))
      _mdrioli
      printf "%s " "${COMPREPLY[@]}"' _ "$@")
  }
  expect_bash() { # EXPECTED WORDS...
    expected=$1
    shift
    got=$(bash_offer "$@" | sed 's/ *$//')
    [ "${got}" = "${expected}" ] ||
      {
        rm -rf "${workdir}"
        fail "bash: '$*' gave '${got}', expected '${expected}'"
      }
  }
  expect_bash "--style" mdrioli --st
  expect_bash "dark dracula" mdrioli -s d
  expect_bash "bash fish powershell zsh" mdrioli completion ""
  expect_bash "zsh" mdrioli completion z
  expect_bash "completion config help" mdrioli help ""
  expect_bash "completion config" mdrioli c
  expect_bash "bash" mdrioli -s dark completion b
  expect_bash "" mdrioli -w ""
  rm -rf "${workdir}"
  echo "ok: bash completion answers correctly"
else
  echo "skip: bash not installed, bash completion not exercised"
fi

# 5. Syntax of the other shells, and the man page lint.
if command -v zsh >/dev/null 2>&1; then
  zsh -n completions/_mdrioli || fail "zsh syntax error in completions/_mdrioli"
  echo "ok: zsh completion parses"
else
  echo "skip: zsh not installed"
fi
if command -v fish >/dev/null 2>&1; then
  fish --no-execute completions/mdrioli.fish ||
    fail "fish syntax error in completions/mdrioli.fish"
  echo "ok: fish completion parses"
else
  echo "skip: fish not installed"
fi
if command -v mandoc >/dev/null 2>&1; then
  mandoc -Tlint man/mdrioli.1 || fail "mandoc found problems in man/mdrioli.1"
  echo "ok: man page passes mandoc -Tlint"
elif command -v groff >/dev/null 2>&1; then
  warnings=$(groff -man -Tutf8 -ww -z man/mdrioli.1 2>&1 || true)
  [ -z "${warnings}" ] || fail "groff warnings in man/mdrioli.1: ${warnings}"
  echo "ok: man page passes groff -ww"
else
  echo "skip: neither mandoc nor groff installed, man page not linted"
fi

# 6. The man page has the current version and names every flag.
expected=$(tools/bump-version.sh show)
grep -q "^\.TH MDRIOLI 1 \"[0-9-]*\" \"mdrioli ${expected}\" " man/mdrioli.1 ||
  fail "man/mdrioli.1 .TH line does not say version ${expected}"
for flag in $(echo "${help_flags}" | grep '^--'); do
  escaped=$(printf '%s' "${flag}" | sed 's/-/\\-/g')
  grep -q -F -- "${escaped}" man/mdrioli.1 ||
    fail "man/mdrioli.1 does not mention ${flag}"
done
echo "ok: man page is version ${expected} and mentions every flag"
