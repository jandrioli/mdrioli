![Project Demo](examples/showcase.gif)

# mdrioli

*The name is a pun: **md** (Markdown) + **Andrioli**, the author's last name.*
<br/>
**Author:** Carlos Andrioli.

**Copyright:** (C) 2026 Carlos Andrioli.
<br/>
Licence: LGPL (GNU Lesser General
Public Licence, version 3 or later; `SPDX-License-Identifier:
LGPL-3.0-or-later`).

The author information above stays in the README and at the top of every
source file. Third-party code keeps its own notices (see "Third-party code").

## What it is

A safe mark-down file-viewer. Small. Fast. Portable. 
No more worrying about opening a potentially hostile file.

An implementation of [glow](https://github.com/charmbracelet/glow), but in
pure C. It takes the same commands and flags as `glow` 3.0, uses glow's own
colours and style files, and needs no Go and no apt repository: one binary,
no libraries.

Some navigation/search as implemented in less/more/tail: see --help.

## Why

- **The main reason: to view files safely**, with some level of
  protection against vulnerabilities. Nobody wants a file viewer to be
  exploitable. A viewer reads untrusted text and writes to your terminal, so
  it is a natural attack surface; mdrioli keeps that surface small and checks it
  (see below).

- **glow is made in Go. mdrioli is made in C.**
- **Small.** glow needs 18 MB on disk; mdrioli needs 200 KB. (Measured today:
  glow 3.0.0 is 18,817,186 bytes, mdrioli is 162,840 bytes.) The difference:
  glow is a Go program that carries the Go runtime and its whole terminal
  toolkit, while mdrioli links only the system C library, which is already on
  the machine. Less code to trust and to audit.

- **mdrioli is checked, and the checks found real bugs.** The full report is in
  [`SECURITY-AUDIT.md`](SECURITY-AUDIT.md); the short version:

| Kind | Check | Result |
|------|-------|--------|
| Security audit | Review with Semgrep (Trail of Bits and Semgrep rulesets, plus 10 custom C rules), a misuse/footgun review, an attack-surface review, and verification of each finding | 8 real findings (3 medium, 5 low), all fixed, each with a regression test; 16 false positives rejected with reasons |
| Fuzzing | AFL++ with ASan + UBSan, 4 targets (Markdown, Markdown with colour, style file, config file), 2 short rounds and four long runs | 610.9 million executions (the longest run 48 h on 7 instances), 0 crashes; found 3 causes of hangs (a style file with a huge number; a table cell that wraps into hundreds of thousands of lines, which took quadratic time; slow padding of a table to one very long cell with `-w 0`), all fixed |
| Memory safety | valgrind memcheck with leak check, 28 runs; AddressSanitizer + UBSan, 350 + 213 runs over 70 files | 0 errors, 0 leaks |
| Hostile input | `tests/hostile.md`: raw ESC, C1 controls, OSC titles, NUL, entities, hostile links, tables and code; style file with absurd numbers; huge width; endless input | only our own colour codes and hyperlinks leave the program; limits hold |
| Binary hardening | `checksec`, `readelf`, `nm` | Full RELRO, stack canary, NX, PIE, BIND_NOW, CET; no writable+executable memory; none of the classic unsafe C functions imported |
| Compiler | `gcc -std=c11 -Wall -Wextra -Wpedantic -Wconversion -Wshadow`, hardened build flags in the Makefile | 0 warnings |
| Static analysis | `clang-tidy` (bugprone, cert, clang-analyzer, performance, readability), `cppcheck` (warning, performance, portability), `clang-format` | 0 warnings; 2 `clang-tidy` checks turned off and 2 `NOLINT`s, each explained in "Coding standard" |
| Coding standard | Self-review against `CODING.md` sections 2 and 3 | applied; deviations recorded below |
| Behaviour vs glow | `tests/run.sh`: golden output, and every character's colour and attributes against glow for 5 styles; 21 commands and error cases against glow 3.0.0 | 0 differences; same exit codes and messages |
| Real documents | 46 real-world Markdown documents (design notes, specifications, tables, diagrams) | all render; text matches glow except the differences listed below |
| Platforms | Built and `make check` run on Ubuntu, Debian, Fedora, Arch, Alpine (dynamic and static) and on a 32-bit ARM board (Tinker Board S); sanitizer build run on the board 858 times (see "Platforms") | 0 warnings, all tests pass; 1 bug found by the 32-bit run (`--width` read with a 32-bit `strtoul`), fixed. macOS and arm64 are not tested; for the BSDs see "Platforms" |
| Interactive | `--live` driven in a pseudo-terminal | 44 frames in 3 s, scrolling, clean exit, screen restored |

**Not done, so do not read more into the table than it says:** the fuzzing
is still modest for a fuzzing campaign (610.9 million executions in total; the
longest run was 48 h on 7 instances); the `--live`, curl and pager paths were not
fuzzed, and only x86-64 was fuzzed; no human has reviewed the code; no
sandbox (seccomp, Landlock) is applied while rendering (see "TODO"). The vendored md4c
parser is third-party code, unchanged, and not covered by our linters (the
fuzzers do exercise it). Tools find bugs; they do not prove there are none.
Details and next steps are in `SECURITY-AUDIT.md`.

### What protects you when the file is hostile

- **No terminal injection.** Every control character is removed from the text
  before it is printed: C0 controls (including ESC), DEL, and the C1 controls
  U+0080 to U+009F (which some terminals obey as escape-sequence starters).
  This also covers entities (`&#27;`, `&#155;`), link targets, code, tables
  and the tokens read from a style file. `tests/no_injection.py` fails if
  anything but our own colour codes and hyperlinks reaches the output.
  (Until the audit, the C1 controls were not removed and this section claimed
  more than was true: see finding F1.)
- **Raw HTML is never interpreted.** Tags and comments are dropped (as glow
  does) and only the text between them is shown, after the same sanitising as
  all other text; `<script>` is just text.
- **Limits everywhere.** Input over 64 MiB is refused, unless
  `--allow-large-input` is given at your own risk; every buffer is capped;
  style-file numbers are clamped; style-file size and nesting are capped;
  list and quote nesting are capped; tables never grow past 500 columns; buffer
  growth checks for overflow.
- **Slow case: many links in one paragraph.** The bundled md4c parser takes
  quadratic time on a single paragraph (no blank lines) with very many links:
  about 1 s for 64,000 links, 4 s for 128,000 and 18 s for 256,000 (a 4.9 MB
  file). This happens below 64 MiB too, but `--allow-large-input` permits much
  larger files, where such a paragraph can keep the program busy for hours.
  Text split into paragraphs is not affected.
- **No shell for URLs.** `curl` is started directly with the URL as a single
  argument, only for `http`/`https` (also when redirected), with time and size
  limits. A local file is only read; nothing touches the network unless you
  give a URL.
- **No plugins and no config that runs commands.** The only programs mdrioli
  starts are `curl` (for a URL you typed), your `$PAGER` (with `-p`) and your
  `$EDITOR` (with `mdrioli config`), like glow.
- **A hardened binary,** with the compiler and linker flags set explicitly in
  the Makefile instead of relying on distribution defaults.
- **A link can still mislead:** `[safe text](http://evil.example)` shows the
  first and opens the second. The address is printed after the text (a numbered
  footnote inside tables) so you can see it.

### Fuzzing results

The longest run so far, from 2026-12-04 to 2026-12-06: **48 h, 7 fuzzer
instances, 324.3 million executions, 0 crashes, 0 hangs.** Same laptop and
AFL++ 4.09c with AddressSanitizer and UBSan, after `sudo afl-system-config`,
in one session started from the seed files. It fuzzed version 5.7.2
(commit `d993c6f`: the F7 and F8 fixes and the new `--live`, search and view
code); the SHA-256 of every source file in its log matches that commit, except
`src/VERSION.h`, whose version string still said 5.6.7 in the fuzzed copy.

| Target | Instances | Executions | Corpus | Edges found (of 9,381) | Crashes | Hangs |
|--------|-----------|------------|--------|------------------------|---------|-------|
| Markdown, plain output | 2 | 49,965,388 | 5,716 | 3,038 (32%) | 0 | 0 |
| Markdown, colour + gradient, no wrapping | 2 | 32,277,826 | 5,609 | 3,028 (32%) | 0 | 0 |
| Style file (`-s FILE`) | 2 | 179,663,756 | 1,505 | 1,870 (20%) | 0 | 0 |
| Config file (`--config FILE`) | 1 | 62,442,265 | 234 | 1,503 (16%) | 0 | 0 |

**What it found.** Nothing. The percentages are lower than in the earlier
runs only because this build has more instrumented code (the `--live`, search
and view code, which no target reaches); the number of edges found is a little
higher in every target. The run was 3 to 5 times faster per instance than the
39.7 h run. The 14 F8 files from that run finish in 0.43 to 2.32 s on this
run's sanitizer build, under the 3 s hang limit.

The run before it, from 2026-12-02 to 2026-12-04: **39.7 h, 7 fuzzer
instances, 88.2 million executions, 0 crashes**, on an 8-thread laptop CPU
(Intel i5-1135G7), AFL++ 4.09c with AddressSanitizer and UBSan, in five
sessions resumed on the same output folders. It fuzzed a copy of the source
taken on 2026-11-26: after the F7 fix but before the F8 fix, and without the
newer `--live`, search and view code (the rendering code matches 5.6.7).

| Target | Instances | Executions | Corpus | Edge coverage | Crashes | Hangs |
|--------|-----------|------------|--------|---------------|---------|-------|
| Markdown, plain output | 2 | 10,368,691 | 5,342 | 34% | 0 | 0 |
| Markdown, colour + gradient, no wrapping | 2 | 11,349,070 | 5,626 | 34% | 0 | 14 |
| Style file (`-s FILE`) | 2 | 50,345,422 | 1,448 | 21% | 0 | 0 |
| Config file (`--config FILE`) | 1 | 16,141,766 | 255 | 17% | 0 | 0 |

**What it found.** Nothing new. The 14 hangs are all F8 (below), found again
because the fuzzed copy did not have its fix. Replayed with 5.6.7, every file
finishes: about 200 KB of input gives 62 to 357 MB of output in 0.2 to 2.0 s,
in proportion to the output, and one file stops at the 512 MiB output cap
with "out of memory", as designed.

The run before it, on 2026-11-27: **7 h 40 min, 23 fuzzer instances,
168.5 million executions, 0 crashes.** It used AFL++ 4.09c with
AddressSanitizer and UBSan, dictionaries for Markdown and style-file tokens,
and a 24-core machine. It fuzzed version 5.6.0 (with the F7 fix) and started
from the seed files, not from the corpus of the earlier run.

| Target | Instances | Executions | Corpus | Edge coverage | Crashes | Hangs |
|--------|-----------|------------|--------|---------------|---------|-------|
| Markdown, plain output | 10 | 47,778,848 | 5,588 | 34% | 0 | 0 |
| Markdown, colour + gradient, no wrapping | 6 | 29,564,237 | 5,517 | 34% | 0 | 3 |
| Style file (`-s FILE`) | 6 | 81,861,412 | 1,375 | 21% | 0 | 0 |
| Config file (`--config FILE`) | 1 | 9,339,561 | 241 | 17% | 0 | 0 |

**What it found.** The 3 hangs were one slow path, not an endless loop: with
`-w 0` every table row is padded to the widest cell, and the padding was added
one space at a time, so a file of about 220 KB took 1.6 s and was saved at the
3 s limit under the sanitizers. It is fixed, has a regression test, and the
three files now render in 0.15 s or less (finding F8 in
[SECURITY-AUDIT.md](SECURITY-AUDIT.md)).

The first long run, on 2026-11-24: **4 h 47 min, 7 fuzzer instances,
27.7 million executions, 0 crashes**, on an 8-thread laptop CPU.

| Target | Instances | Executions | Corpus | Edge coverage | Crashes | Hangs |
|--------|-----------|------------|--------|---------------|---------|-------|
| Markdown, plain output | 2 | 3,795,056 | 4,752 | 34% | 0 | 28 |
| Markdown, colour + gradient, no wrapping | 2 | 3,464,184 | 4,728 | 34% | 0 | 6 |
| Style file (`-s FILE`) | 2 | 15,326,232 | 1,381 | 21% | 0 | 0 |
| Config file (`--config FILE`) | 1 | 5,135,174 | 259 | 17% | 0 | 0 |

Its 34 hangs were one bug: a table cell that wraps into hundreds of thousands
of lines took quadratic time (a 1 MB file took 11 s). It is fixed, has a
regression test, and every saved hang file now renders in 0.23 s or less
(finding F7). An earlier, shorter round had found one other hang (F2, a style
file with a huge number), also fixed. Together with those rounds, about
610.9 million executions found no crash and no memory error.

**What it does not show.**
- 48 h on 7 instances is still a modest campaign. The first two long runs
  each found a bug that the runs before them missed; the 39.7 h and 48 h runs
  found nothing new, but the Markdown instances were still finding new paths
  in the last hour and a half of the 48 h run, so other slow paths may
  remain.
- Edge coverage is a share of all instrumented code, including parts a target
  cannot reach (the animated view, the command line), so 34% does not mean
  66% of the parser is untested. The style and config targets had passed their
  whole queue many times (214 and 869 cycles in the 7 h 40 min run; 508 and
  2,049 in the 39.7 h run; 1,237 and 7,818 in the 48 h run, the config target
  with nothing new in its last 7,004), so they are close to exhausted; the
  Markdown instances had made only 3 to 80 passes and were still exploring.
- Each run fuzzed the code as it was when it started: the 4 h 47 min run
  before the F7 fix, the 7 h 40 min run before the F8 fix, and the 39.7 h run
  also before the F8 fix (a stale copy of the source). The 48 h run is the
  first long run on the source with the F8 fix.
- Not fuzzed: the `--live` view and its search (compiled in, not reached by any target), the `curl` path and the pager path; no
  grammar-aware fuzzing; only x86-64 builds were fuzzed (the 32-bit ARM build was
  run with sanitizers over the test files, not fuzzed). The author wrote the code and ran the fuzzer.
- Zero crashes is a result of these runs, not a proof that there are none.

Reproduce or extend it with `tools/fuzz/long-run.sh` (it contains its own copy
instructions), or run five minutes with `make fuzz`.

## Build and use

Full instructions for building from source (packages to install per system,
options, packaging, troubleshooting) are in [`BUILDING.md`](BUILDING.md).

```bash
make            # builds ./mdrioli. Needs a C11 compiler and GNU make.
make check      # golden output, hostile-file and limits tests, and a colour
                # comparison with glow if it is installed (needs python3)
make STATIC=1   # one self-contained binary (best with musl, e.g. Alpine)
make install    # program, man page and bash/zsh/fish completions, under
                # /usr/local; PREFIX=~/.local or DESTDIR=... also work
make uninstall
make completions  # regenerate completions/ after changing a flag
make themes     # only after editing themes/*.json (needs python3)
make semgrep    # custom Semgrep rules (tested) and a scan of src/
make fuzz       # 5 minutes of AFL++ on 4 targets (needs afl++ and clang)
```

A build needs no Python and no network. The Makefile probes each hardening
flag with the compiler in use and skips the ones it does not support, so the
same Makefile works on x86-64 and 32-bit ARM (tested), and is expected to on arm64, with gcc and clang. `CC`, `CFLAGS`,
`CPPFLAGS`, `LDFLAGS` and `DESTDIR` are honoured for packagers. The compile time shown by `--version` follows `SOURCE_DATE_EPOCH` with gcc (and clang 16 or newer, not tested here), so a reproducible build stays reproducible. On the BSDs
run `gmake`, not `make`. If the feature-test macro is wrong for a system, set
`FEATURE=...` (see the top of the Makefile).

### Platforms

| Platform | Status |
|----------|--------|
| Linux glibc: Ubuntu 24.04 (gcc and clang), Debian 12, Fedora 40 | **Built and `make check` passed** (2026-11) |
| Linux glibc: Arch (Docker `archlinux:latest`, gcc 16.2.1) | **Built and `make check` passed** (2026-11-25), 0 warnings. `STATIC=1` builds and runs (static-pie, 1.1 MB unstripped). Skipped in that container: zsh, fish, glow |
| Linux musl: Alpine 3.20, dynamic and `STATIC=1` | **Built and `make check` passed**; stripped static binary 199 KB (199,064 bytes, close to the 200 KB line); glibc dynamic 158 KB |
| Linux musl: Alpine (Docker `alpine:latest`, gcc 15.2.0) | **Built and `make check` passed** again (2026-11-25), 0 warnings. `STATIC=1` builds and runs (static-pie, 602 KB unstripped; not re-measured stripped). Skipped in that container: bash, zsh, fish, mandoc/groff, glow |
| Linux armv7 (32-bit ARM): Tinker Board S, Armbian (Ubuntu-based), gcc 15.2 | **Built and `make check` passed**, 0 warnings; 149 KB dynamic binary. Not run there: the colour comparison against glow (glow is not installed). Also built with ASan + UBSan and run 858 times over the 143 Markdown files plus every style file: 0 errors. Running it found one 32-bit bug, fixed: `--width` was read with `strtoul`, so glow's 64-bit values such as `18446744073709551615` were rejected |
| Linux arm64 | Not tested. The Makefile skips x86-only flags; CI has a job |
| macOS (arm64, x86-64) | Not tested. CI job written; feature macro `_DARWIN_C_SOURCE` is a guess |
| FreeBSD 15.2 (amd64, virtual machine) | **Built and `gmake check` passed** (2026-12-30) with clang 21.1.8 and gcc 14.2.0, 0 warnings; also with ASan + UBSan. Not run there: the colour comparison against glow (the packaged glow is 2.1.2) |
| OpenBSD 8.0 (amd64, virtual machine) | **Built and `gmake check` passed** (2026-12-30), 0 warnings; also with UBSan in trap mode, without its `function` check (that check reads program code, which OpenBSD makes execute-only, and segfaults). Not run there: the colour comparison against glow (glow is not installed) |
| NetBSD 11.1 (amd64, virtual machine) | **Built and `gmake check` passed** (2026-12-30) with gcc 12.5.0, 0 warnings; also with ASan + UBSan, after turning ASLR off for the binary (`paxctl +a`), which ASan there requires. Not run there: the colour comparison against glow and ShellCheck (neither is installed). The CI job (NetBSD 10.0) passed on commit `389ad11` |
| Windows | Not supported (uses `fork`, `exec`, termios). WSL runs the Linux build; a native port is only a plan, see `WINDOWS.md` |

CI is in `.github/workflows/ci.yml`. It has never run on GitHub: treat every
untested row above as "expected to need a small fix" until it is green.

### Man page and shell completion

```bash
man mdrioli                      # after make install (or: man -l man/mdrioli.1)
mdrioli completion bash          # also zsh, fish, powershell: print the script
```

`make install` puts the man page in `$(PREFIX)/share/man/man1` and the
completions where each shell looks for them
(`share/bash-completion/completions/mdrioli`, `share/zsh/site-functions/_mdrioli`,
`share/fish/vendor_completions.d/mdrioli.fish`). The PowerShell script,
`completions/mdrioli.ps1`, has no standard place: load it from your profile
with `. /path/to/mdrioli.ps1`.

The completions offer every flag, the style names and `.json` files after
`-s`, files after `--config`, the shell names after `completion` and the
command names after `help`. They are printed by the program from one table
(`src/completion.c`), and the copies in `completions/` are made by
`make completions`. `tests/completion.sh` fails if `--help`, the completions,
`themes/` and the man page stop agreeing, and `tools/bump-version.sh` keeps the
version in the man page in step with `src/VERSION.h`.

How each was checked (2026-11-24): bash (5.x, and 3.2.57, the macOS default),
fish, zsh (a real Tab simulation in a terminal) and PowerShell
(`TabExpansion2`) were each asked what they offer for the same cases, in
containers, and answered correctly. The man page passes `groff -ww` and
`mandoc -Tlint`. Not tested: other versions of zsh, fish and PowerShell than
the ones in those containers, and the `man` programs of macOS and the BSDs.
The bash script uses `compopt` (bash 4) only with a fallback, which is why 3.2
works.

The fish script was parsed again with fish 3.7.0 (`fish --no-execute`, run by
`make check`) on 2026-12-30, after `--allow-large-input` was added. That checks
its syntax only, not what Tab offers.

## Version

The version (currently 5.7.2) lives in `src/VERSION.h` as three numbers
(`MDRIOLI_VERSION_MAJOR`, `_MINOR`, `_PATCH`), plus the string `MDRIOLI_VERSION`
and the integer `MDRIOLI_VERSION_NUMBER` (50702) built from them. It is printed
by `mdrioli --version`. Do not edit the numbers by hand:

```bash
make version         # show the current version
make bump-patch      # 5.6.0 -> 5.6.1
make bump-minor      # 5.6.3 -> 5.7.0
make bump-major      # 5.6.3 -> 6.0.0
tools/bump-version.sh set 5.6.0   # any X.Y.Z
```

## Commands (checked against glow 3.0.0)

| glow | mdrioli | Notes |
|------|--------|-------|
| `glow FILE` / `-` / URL | same | stdin, files, `http(s)://` URLs, `github.com/o/r` and `gitlab.com/o/r` (README). Fetching runs `curl` without a shell |
| `-s, --style` | same | `auto dark light dracula tokyo-night pink notty ascii` or a path to a glamour JSON file. Same error text as glow for an unknown style |
| `-w, --width` | same | `0` turns wrapping off. Default: terminal width (max 120), else 80. The width counts the margins, as in glow |
| `-p, --pager` | same | `$PAGER`, default `less -r` |
| `-n, --preserve-new-lines` | accepted | glow 3.0.0 prints the same with and without it; mdrioli keeps source line breaks always |
| `--config FILE` | same | flat YAML with `style`, `width`, `pager`. Default `~/.config/mdrioli/mdrioli.yml` (glow's own file is not read) |
| `glow config` | `mdrioli config` | creates the file from a template, opens `$EDITOR` |
| `glow completion bash\|zsh\|fish\|powershell` | same | |
| `glow help [cmd]`, `-h`, `-v` | same | `--version` prints `mdrioli version X.Y.Z (compiled DATE TIME)` on one line, where glow prints its version and commit; the author and licence are in this README, the man page and the source files, not in the command output |
| `-t`, `-a`, `-l`, `glow DIR`, `glow` alone | **not implemented** | the TUI file browser. mdrioli exits 1 with a message, as glow does when it has no terminal |
| unknown flag, bad `-w`, two sources | same errors, exit 1 | e.g. `Error: unknown flag: --bogus` |

Extra flags that glow does not have: `--gradient`, `--live`, `--no-haze`,
`--no-links`, `--allow-large-input`.

## Colours

Colours are glow's. The dark style was measured from glow's real output, and
the other styles are glamour's own JSON files, embedded in the binary
(`themes/*.json`, MIT, from charmbracelet/glamour). `tests/run.sh` compares
every character's colour and attributes with glow for five styles: 0
differences on `tests/sample.md`.

**Configurable: yes, in two ways.** Pick a style with `-s` or `style:` in the
config file, or write your own: copy `themes/dark.json`, edit it, and use
`mdrioli -s ./mine.json`. The keys read are `document`, `heading`, `h1`-`h6`,
`strong`, `emph`, `strikethrough`, `hr`, `link`, `link_text`, `image`,
`image_text`, `code`, `code_block` (including `chroma.text`), `item`,
`enumeration`, `task`, `block_quote`, `list`, `table`. Colours are ANSI
numbers (`"252"`) or hex (`"#8be9fd"`; 24-bit on a truecolor terminal, rounded
to the 256-colour palette otherwise). Syntax-highlighting rules are ignored.

## Effects

| Effect | Possible? | In mdrioli |
|--------|-----------|-----------|
| Colour gradient on text | Yes, on a truecolor terminal (`COLORTERM=truecolor`); rounded to 256 colours elsewhere | `--gradient`: headings and rules |
| Animated colour shifting | Yes, by redrawing the screen about 15 times a second. It cannot run through a pager, so it needs its own full-screen view | `--live`: the gradient hue rotates (10 s per turn) |
| Haze / fade | Only as dimming: faint text and grey levels. Real blur or transparency is not an escape-code feature (it is a terminal setting) | `--live`: the first and last 3 rows fade when there is more to scroll; `--no-haze` turns it off |

`--live` keys follow `less`; a number typed first is a count:

| Keys | Action |
|------|--------|
| `j`/`k`, arrows, Enter, `^E`/`^Y` | One line (`5j` moves five) |
| space/`b`, PgDn/PgUp, `f`, `^F`/`^B` | One screen |
| `d`/`u`, `^D`/`^U` | Half a screen |
| `g`/`G`, Home/End, `<`/`>` | Top or bottom; `50g` goes to line 50 |
| `p` / `%` | `30p` goes 30 percent into the document |
| `/text`, `?text` | Search forwards or backwards, with matches highlighted |
| `n` / `N` | Next or previous match |
| Esc | Remove the highlight |
| `F` | Jump to the end and reload the file whenever it changes, like `tail -f`; any key stops it |
| `h` | Help screen listing all keys |
| `q`, `^C` | Quit |

Search is plain text, not a regular expression; case is ignored unless the
text has a capital letter. `F` reloads only a local file; with standard input
or a URL it just jumps to the end.

`--pager` needs none of this: it hands the output to `less` (or `$PAGER`),
which has its own search (`/`) and navigation.

`--live` re-renders the document for each frame, which is instant for normal documents
and noticeable (about 15 fps) for a 400 KB one. Tested in a pseudo-terminal:
44 frames in 3 s, 43 different gradient colours, clean exit, screen restored.

## How it works

```
 file ──► md4c (parser) ──► render.c ──► render_state.c ──► terminal
          events only       events to     prefixes, blank    wrap.c and
                            calls         lines, lists       table.c draw
```

| File | Job |
|------|-----|
| `src/md4c/` | The parser, by Martin Mitáš (2016-2024), MIT, vendored unchanged (0.5.2) |
| `src/render.c` | Parser events to calls; the only file that knows md4c |
| `src/render_state.c` | Margin, quote bars, bullets, numbering, links, code blocks |
| `src/wrap.c` | Word wrap that keeps styles and clickable links across lines |
| `src/table.c` | Cells, column sizes (same growth rule as glow), grid |
| `src/theme.c`, `theme_json.c`, `themes_data.c` | Styles, glamour JSON reader, embedded styles |
| `src/fx.c`, `live.c` | Gradient, haze, animated view |
| `src/view.c`, `search.c` | `--live` keys and search (no terminal code; `live.c` draws) |
| `src/cli.c`, `source.c`, `main.c` | glow-compatible commands, input sources, glue |
| `src/completion.c` | bash, zsh, fish and PowerShell completion scripts, from one table |
| `man/mdrioli.1`, `completions/` | The man page; the generated completion scripts (`make completions`) |
| `src/textutil.c`, `strbuf.c`, `links.c` | UTF-8 widths, input sanitising, capped buffers, link table |
| `tests/` | Golden output, hostile-file and limits checks (`run.sh`, `no_injection.py`, `hostile.md`, `huge-numbers.json`), completion and man page checks (`completion.sh`), colour comparison with glow (`style_compare.py`) |
| `tools/semgrep/` | Custom Semgrep rules for C and their tests (`make semgrep`) |
| `tools/fuzz/` | AFL++ dictionaries, a seed, `run-afl.sh` (`make fuzz`, 5 minutes) and `long-run.sh` (hours or days, own folder) |
| `tools/embed_themes.py` | Generates `src/themes_data.c` from `themes/*.json` |
| `BUILDING.md`, `CODING.md` | How to build and install from source, step by step; the coding rules |
| `PACKAGING.md`, `debian/` | How to build a Debian or Ubuntu package and host a PPA; the starting `debian/` folder (not yet built with `debuild`) |
| `examples/effects-demo.md` | A document that uses every Markdown element, to look at with `--gradient` and `--live` |
| `WINDOWS.md` | Plan for a native Windows port (not started) |
| `TOOLS.md` | Every tool the project uses (compilers, AFL++, sanitizers, Semgrep and so on), one sentence each on what it does and what it brings |

Links are real terminal hyperlinks (OSC 8) when colour is on. Inside a table a
link shows as `text[1]` and the address is listed under the table, like glow.

## Known differences from glow (on purpose or not done)

- **Wrapped lines in lists and quotes:** glow puts the second line of a long
  list item back at the left margin, and drops the quote bar on wrapped quote
  lines. mdrioli keeps the hanging indent and the bar: easier to read.
- **Hyperlinks without colour:** glow prints OSC 8 codes even when piped;
  mdrioli prints none unless colour is on.
- **Emphasis next to emphasis:** glow's plain style shows `**~****10 s ...`
  for `**~10 s ...**`; mdrioli shows `**~10 s ...**`.
- **Tables** fill the text width like glow; the exact column split can differ
  by a column.
- **No TUI** (see the table above). No syntax highlighting in code blocks
  (glow highlights only labelled blocks).
- `GLAMOUR_STYLE` is not read; glow 3.0.0 does not read it either (checked).

## TODO

- [ ] **TODO: sandbox the render step (Landlock, then seccomp).** Not started,
  no budget at the moment. The plan, so it can be picked up later:
  - [ ] Read everything that needs privileges first (arguments, config, style,
        the whole input, any URL via the separate `curl` helper); then call
        `prctl(PR_SET_NO_NEW_PRIVS)` and sandbox the rendering only.
  - [ ] **Landlock** (kernel 5.13 or newer; this machine has ABI 4): allow no
        file access at all during rendering and, with ABI 4, no TCP connect or
        bind. Best effort: warn and continue on a kernel without it.
  - [ ] **seccomp** allowlist for the render step, kill on any violation. A
        trace of rendering a local file shows about 22 system calls (`read`,
        `write` on fds 1 and 2 only, `close`, `fstat`, `mmap`, `mprotect`,
        `munmap`, `brk`, `ioctl` for the terminal width, `getrandom`, ...).
        Decide: `libseccomp` (handles per-architecture numbers, adds a
        dependency) or a hand-written filter (no dependency, one syscall table
        per CPU architecture).
  - [ ] Run the renderer as a sandboxed child writing to a pipe, so `-p` (pager)
        and `mdrioli config` (editor) stay outside the sandbox.
  - [ ] A larger second allowlist for `--live` (`select`, terminal settings,
        `clock_gettime`).
  - [ ] Test on a second distribution (newer glibc uses other system calls);
        provide `--no-sandbox` or an environment variable for debugging.
  - [ ] Compile the sandbox out of the AFL++ and ASan builds.
  - [ ] A self-test that tries `open("/etc/passwd")` and `connect()` after the
        sandbox is on and checks that the process is killed.
  - Effort estimate: Landlock a few hours (about 80 lines); seccomp about a day
    with testing; about 150 to 250 lines of C in a new `src/sandbox.c`.
  - Value: if a memory bug is ever found in the parser, code running in the
    renderer could not start programs, open other files or send a sensitive
    file's contents anywhere.

## Safety

See "What protects you when the file is hostile" at the top, and
[`SECURITY-AUDIT.md`](SECURITY-AUDIT.md) for the findings, what was run, the
attack surface, the accepted risks and what the audit did not cover.

## Licence files

| File | What |
|------|------|
| `COPYING.LESSER` | GNU Lesser General Public License, version 3 |
| `COPYING` | GNU General Public License, version 3 (the LGPL-3.0 is written as additional permissions on top of it, so both files are needed) |
| `src/md4c/LICENSE.md` | md4c's MIT licence |

Both GNU texts are the unmodified originals from gnu.org
(`gpl-3.0.txt`, `lgpl-3.0.txt`).

## Third-party code

| Part | Author and licence | Where |
|------|--------------------|-------|
| md4c Markdown parser 0.5.2 | Martin Mitáš (2016-2024), MIT | `src/md4c/`, unchanged, with its own notice and `LICENSE.md` |
| glamour style files | Charmbracelet, Inc (2019-2023), MIT | `themes/*.json`, embedded in `src/themes_data.c` |

The MIT licences are compatible with LGPL. Their notices must stay with the
files.

## Coding standard

Follows `CODING.md` (sections 2 and 3, BARR-C base), with these
recorded deviations:

| Rule | Deviation | Why |
|------|-----------|-----|
| 3 Errors: enum result, always checked | `strbuf_t` records failure in `is_failed`, checked once in `render_markdown` | Keeps appends short; the error is reported at the end |
| 3 Layout: `.clang-format` | None | `clang-format --dry-run --Werror` is clean on every file except the vendored `src/md4c/` and the generated `src/themes_data.c` |
| `.clang-tidy` | Two checks turned off: `bugprone-easily-swappable-parameters` (noise on ordinary `(size_t, size_t)` helpers) and the analyzer's Annex K `insecureAPI` rule (`memcpy_s` does not exist on glibc) | `clang-tidy` reports 0 warnings otherwise. Two `NOLINT`s carry a reason (`popen` of `$PAGER`, a zero-initialised buffer) |
| Semgrep custom rules | Five reviewed findings carry `// nosemgrep` with a one-line reason above them | Each is explained in `SECURITY-AUDIT.md` (false positives table); the 8 INFO notes about `getenv` are left visible on purpose |
| cppcheck style notes `variableScope` / `unreadVariable` | Not acted on | They ask for the opposite of CODING.md section 3 (declare at the top, initialise at the declaration). `cppcheck` warnings, performance and portability: 0 |
| `src/md4c/`, `src/themes_data.c` | Not formatted or linted | Third-party and generated |

Checks run: everything in the table at the top (compiler warnings, `clang-format`,
`clang-tidy`, `cppcheck`, Semgrep with registry and custom rules, AFL++,
valgrind, AddressSanitizer + UBSan, `checksec`, `make check`, the comparison
with glow). The numbers and the findings are in `SECURITY-AUDIT.md`.
