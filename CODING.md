# CODING.md: coding standards for mdrioli

**Author:** Carlos Andrioli <1162055+jandrioli@users.noreply.github.com>
Licence: LGPL-3.0-or-later. Copyright (C) 2026.

Applies to everything in this repository except the vendored parser
(`src/md4c/`) and the generated `src/themes_data.c`. Goal: code a person can
read cold, six months from now, without the author. mdrioli reads files that
may be hostile, so the rules lean towards plain, checkable C.

## 1. Decisions

| Area | Standard | Enforced by |
|------|----------|-------------|
| C (`src/`) | **C11**, with **BARR-C:2018** as the base. **SEI CERT C** rules for everything that touches untrusted input: parsing, integer arithmetic, buffers, `exec` | compiler warnings, `clang-format`, `clang-tidy`, `cppcheck`, the custom Semgrep rules |
| Shell (`tests/*.sh`, `tools/`) | **Google Shell Style Guide**, adapted: POSIX `sh` where a script must run on Alpine or the BSDs (section 4) | `shellcheck` |
| Python (`tests/`, `tools/embed_themes.py`) | PEP 8, 88 columns | by hand; no formatter is enforced |

The standards' documents are **not stored in this repository**, and this file
was not checked line by line against the BARR-C text. Where this file is more
specific than a standard, this file wins. When a rule is knowingly broken,
record it in section 7.

## 2. Readability rules (all languages)

**Names carry purpose and unit**
- Units go in the name when there is one: `timeout_s`, `size_bytes`, `columns`.
- Booleans read as questions: `is_truecolor`, `has_width`, `is_failed`. Never `flag` or `status`.
- Functions are a verb plus an object: `wrap_next_line()`, `table_render()`. A function that decides reads `is_...` or `should_...`.
- Do not abbreviate unless everybody knows it (`utf8`, `osc`, `sgr`, `json` are fine; `ctr` is not, write `counter`).
- Name length follows scope: `i` in a three-line loop is fine, a file-level name gets the full phrase.
- Banned as names on their own: `data`, `tmp`, `val`, `info`, `handle`, `manager`, `flag`. If a good name is hard to find, the code probably does two things.

**No magic numbers.** Every constant has a name and is defined in one place,
with a comment saying where the value comes from (`// glow 3.0 margin`,
`// CERT INT30-C`). `clang-tidy` checks this (`readability-magic-numbers`).

**Comments say why, not what.** Cite the specification or the reference
behaviour for a decision (`// glow 3.0 counts the margins in the width`). A
comment that no longer matches the code is fixed in the same change.

**Small functions.** About 40 lines or fewer, one level of abstraction each.
Return early on errors instead of nesting.

**States are explicit.** Enums for states, results and kinds, never bare
integers.

**Validate at the edges, trust inside.** Check sizes, counts and numbers where
data enters (the file, the command line, the style file, the config file);
inside, rely on the checked values. Error messages say what was wrong and with
which value.

**Be consistent.** One naming style per language, one formatter, no style
debates in review.

## 3. C rules (on top of BARR-C)

| Rule | Detail |
|------|--------|
| Layout | 4 spaces, no tabs, 80 columns, UTF-8, LF. `.clang-format` is the authority |
| Braces | Always, even for one statement; never `if (x) y();` on one line |
| Comparisons | The constant goes on the left (`NULL == p`, `0U == width`, `'\0' == *end`), so a typo of `==` cannot compile as an assignment |
| `if` / `else` | An `if` that decides between two paths has an explicit `else`, with `/* Nothing */` when it is empty. A guard clause that returns or exits at once is exempt. Common in this code, not applied to every line |
| Types | `size_t` for sizes, counts and indexes. Fixed-width types (`uint32_t` and friends) where the width matters. **`unsigned long` is 32 bits on armv7 and i386**: never use it for a value that must hold 64 bits (use `unsigned long long` or `uint64_t`). `bool` from `<stdbool.h>` |
| Names | functions and variables `lower_case`; constants, macros and enum values `UPPER_CASE`; types `lower_case_t`; public functions carry a module prefix (`cli_`, `wrap_`, `table_`) |
| Declarations | One variable per line, declared at the top of the function, initialised where it is declared |
| Memory | Every allocation is checked. Every size computation that can overflow is checked before the allocation (`a > SIZE_MAX / b`). Buffers that grow have a hard cap (`strbuf_t` stops at 512 MiB). Every path frees what it allocated |
| Bounds | Every buffer access is bounds-checked; every length from input is checked before use (CERT ARR30-C, INT30-C) |
| Banned functions | `strcpy`, `strcat`, `sprintf`, `vsprintf`, `gets`, `atoi` and family, `tmpnam`, `system`, unbounded `scanf`. Use `snprintf` with its return value checked, `memcpy` with a checked length, or the `sb_*` helpers. The custom Semgrep rules in `tools/semgrep/` enforce this |
| Process execution | Never through a shell, except the one documented `popen` of `$PAGER` (reviewed, see `SECURITY-AUDIT.md`). Arguments come from a fixed array |
| Untrusted text | Text from a document is sanitised (control characters removed) before it reaches the terminal. Only escape sequences the program writes itself may be printed |
| Numbers from files | Numbers read from a style file, config file or command line are checked for syntax and range, and clamped to a safe maximum before use |
| Errors | A function that can fail returns an enum result, and every caller checks it. Nothing is ignored silently; a deliberate discard is written `(void)call();` |
| `switch` | Every enum value has its own case, plus a `default` |
| Portability | C11 and POSIX only. No GNU extension without a guard (`#ifdef __GNUC__`) and a fallback. No `install -D`, no `bash` in anything `make check` runs. Anything that depends on the machine word size is tested on a 32-bit target |
| Headers | Every source file starts with the SPDX line, and the copyright line, as in the existing files |

## 4. Shell rules (Google Shell Style, adapted)

- A header comment: purpose, usage, files read or written.
- **Scripts that `make check` or the CI run are POSIX `sh`** (`#!/bin/sh`): no `[[ ]]`, no arrays, no `local`, no `pipefail`, no `grep -o` with several patterns (BusyBox drops matches). They must pass on Alpine (BusyBox) and the BSDs.
- Other tools (for example `tools/fuzz/long-run.sh`) may use `#!/bin/bash` (bash 4.4 or newer), `[[ ... ]]`, `$(...)`, `local` in functions.
- `set -u`, plus `-e` where a failure must stop the script. Remember that `set -e` ignores a failing command on the left of `&&`; write an explicit `if ... then ... else echo FAIL; exit 1`.
- Quote every expansion. Functions `lower_case_with_underscores`; constants and config values `UPPER_CASE`.
- 2-space indent, 80 columns. A script of more than about 100 lines gets a `main` function.
- `shellcheck` must pass. A suppression (`# shellcheck disable=SCxxxx`) needs a one-line reason.

## 5. Python rules

The Python in this repository is test and build helper code, not part of the
program. PEP 8 and PEP 257 (docstrings), 88 columns, standard library only, run
with `python3 -I` when it reads files you do not trust. No bare `except:`.

## 6. Tooling

```sh
make                      # build with -Wall -Wextra -Wpedantic -Wconversion -Wshadow: 0 warnings
make check                # tests, completions, man page, comparison with glow when installed
make semgrep              # custom Semgrep rules and their tests
```

Run the linters from the repository root (they skip `src/md4c/` and the
generated `src/themes_data.c`):

```sh
F=$(ls src/*.c | grep -v themes_data); H=$(ls src/*.h | grep -v themes_data)
clang-format -i $F $H                                   # format
clang-format --dry-run --Werror $F $H                   # check only
clang-tidy -quiet $F -- -std=c11 -D_XOPEN_SOURCE=700 -Isrc
cppcheck -q --enable=warning,performance,portability --std=c11 -Isrc $F
shellcheck -x tests/*.sh tools/*.sh tools/fuzz/*.sh
```

Configuration files (hidden, shown by `ls -a`): `.editorconfig`,
`.clang-format`, `.clang-tidy`. Before presenting any change, run these. A
failing check is fixed, or justified in a comment. `TOOLS.md` describes every
tool.

## 7. Recorded deviations

Each rule knowingly broken is listed, with the reason, in the "Coding standard"
section of `README.md`. Add new ones there, in the same change that breaks the
rule.

## 8. Checklist for reviewing your own diff

1. Does every name say its purpose and unit?
2. Any magic number or unexplained constant left?
3. Do the comments say why, and cite the source for a decision?
4. Are lengths and bounds checked before use, and every return value handled?
5. Does every `switch` list its cases and have a `default`?
6. Can any size computation overflow, on a 32-bit `size_t` too?
7. Can anything from the document reach the terminal, a shell or a file path unchecked?
8. Are the formatters, linters and `make check` clean?
