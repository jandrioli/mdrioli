# Tools used by mdrioli

**Author:** Carlos Andrioli <1162055+jandrioli@users.noreply.github.com>
Licence: LGPL-3.0-or-later. Copyright (C) 2026.

Every tool the project uses, in one sentence each: what it does, and what it
brings here. Nothing in the first three groups is needed to *run* mdrioli; the
last group is. Results and numbers are in [`SECURITY-AUDIT.md`](SECURITY-AUDIT.md);
how to run things is in the README.

## To build

| Tool | What it does | What it brings here |
|------|--------------|---------------------|
| **gcc**, **clang** | C compilers | The program builds with both, with `-Wall -Wextra -Wpedantic -Wconversion -Wshadow` and 0 warnings; each catches things the other misses |
| **GNU make** (`gmake` on the BSDs) | Runs the build recipes | One Makefile: build, `check`, `install`, `completions`, `fuzz`, `semgrep`, version bumps. It probes each hardening flag with the compiler in use and skips the unsupported ones |
| **Python 3** | Scripting | Build step `tools/embed_themes.py` (turns `themes/*.json` into `src/themes_data.c`); the tests need it, a normal build does not |
| **musl** (Alpine) | A small C library | The `STATIC=1` build (about 199 KB stripped), and proof the code does not depend on glibc |
| **md4c** (vendored, MIT) | A CommonMark parser in C | Does the Markdown parsing, unchanged, so mdrioli only renders |

## To test behaviour

| Tool | What it does | What it brings here |
|------|--------------|---------------------|
| **`tests/run.sh`** (shell, with Python helpers) | The project's own test suite, run by `make check` | Golden output, hostile-file and limit checks, colour comparison, completions, man page, version |
| **glow 3.0** | The program mdrioli copies | The reference: colours and text are compared character by character, and 21 commands and error cases against it. Optional: those comparisons are skipped when glow is not installed |
| **Docker** | Throwaway containers | Build and test on Ubuntu, Debian, Fedora, Arch and Alpine without installing them |
| **A real board** (Tinker Board S, 32-bit ARM) | Real hardware | Found the one bug a 64-bit PC could not show (`--width` read with a 32-bit `strtoul`) |
| **bash, zsh, fish, PowerShell** | The shells we complete for | Each completion script is tested in its real shell, not just parsed |
| **groff**, **mandoc** | Man page formatters and linters | The man page passes `groff -ww` and `mandoc -Tlint`, checked by `tests/completion.sh` |
| **GitHub Actions** (`.github/workflows/ci.yml`) | Runs the tests on every push | Linux (x86-64 and arm64), sanitizers, Alpine static, macOS and the BSDs. **Written, never run yet** |

## To find bugs and security problems

| Tool | What it does | What it brings here |
|------|--------------|---------------------|
| **AFL++** 4.09c | A coverage-guided fuzzer: it mutates inputs and keeps the ones that reach new code | 610.9 million executions over four targets (Markdown, Markdown with colour, style file, config file), the longest run 48 h; found the style-number hang (F2), the quadratic table (F7) and the slow table padding (F8). `make fuzz` is 5 minutes, `tools/fuzz/long-run.sh` is hours |
| **AddressSanitizer + UBSan** | Compiler instrumentation that stops on memory errors and undefined behaviour | Every fuzz run, a 213-run and a 350-run sweep, and the 32-bit board sweep: 0 errors |
| **valgrind** (memcheck) | Watches memory use of a normal binary | Leak check on 28 runs: 0 errors, 0 leaks; an independent second opinion to ASan |
| **Semgrep** | Pattern-based static analysis | The Trail of Bits and Semgrep rulesets, plus 10 custom C rules in `tools/semgrep/` (`make semgrep`) for unbounded string functions, non-literal format strings, command execution, unchecked number parsing, unchecked allocation sizes, `realloc` overwriting its pointer, temporary files, environment input and `scanf` |
| **clang-tidy** | Compiler-based linter | bugprone, cert, clang-analyzer, performance and readability checks: 0 warnings |
| **cppcheck** | A second static analyser | Warning, performance and portability checks: 0 warnings |
| **clang-format** | Code formatter | One layout, checked with `--dry-run --Werror` (not applied to vendored md4c or the generated themes file) |
| **shellcheck** | Linter for shell scripts | The test and tool scripts (`tests/*.sh`, `tools/*.sh`, `tools/fuzz/*.sh`): clean |
| **gprof** (`cc -pg`) | A profiler | Showed 88% of the time of the slow table in one function, which led to the F7 fix |
| **checksec**, `readelf`, `nm` | Inspect a finished binary | Full RELRO, stack canary, NX, PIE, BIND_NOW, CET; no writable and executable memory; none of the banned libc functions imported |

### AI review skills

The audit also used these review "skills" (written procedures for an AI
assistant). They add method, not new analysis engines. See the tools table of
`SECURITY-AUDIT.md` for what each found.

| Skill | What it brings here |
|-------|---------------------|
| **semgrep** | Running the rulesets and writing the custom C rules |
| **sharp-edges** | A misuse and footgun review of the options, config file and style file |
| **fp-check** | Each tool finding was traced from source to sink and given a verdict: 7 true positives, 16 false positives with reasons |
| **fuzzing-dictionary** | Dictionaries for Markdown tokens and style-file keys (`tools/fuzz/*.dict`) |
| **fuzzing-obstacles** | Looked for checksums and time or random seeds that block a fuzzer: none found |
| **binary-analysis-patterns** | Guide for the review of the finished binary |

Considered and not applicable: **entry-point-analyzer** (made for smart
contracts) and **differential-review** (needs a git history to compare). A
paid AI penetration-testing tool (Strix) was removed by the project owner and
is not used.

## To run mdrioli

| Tool | What it does | What it brings here |
|------|--------------|---------------------|
| **curl** | Fetches web pages | Only for `http(s)://`, `github.com/` and `gitlab.com/` sources; started directly, never through a shell, with the protocols limited to http and https |
| **less** (or `$PAGER`) | A pager | Used by `--pager` |
| **`$EDITOR`** | Your editor | Used by `mdrioli config` |

Nothing else: no libraries beyond the C library, no network access except the
`curl` fetch you ask for.
