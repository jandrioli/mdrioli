<!--
SPDX-License-Identifier: LGPL-3.0-or-later
Copyright (C) 2026 Carlos Andrioli <1162055+jandrioli@users.noreply.github.com>
-->

# Security audit of mdrioli

> The program was called `mdview` when this audit was done (2026-11-24) and was
> renamed `mdrioli` afterwards. Tool output and file names in the audit refer to
> the new name; the findings and numbers are unchanged.

Date: 2026-11-24. Scope: everything in this folder except `src/md4c/` (third party, unchanged). 
Version audited: the source as of 2026-11-24 (it reported itself as 1.0.0 then).

mdrioli exists to view **sensitive and untrusted files safely**, so this audit
looked at one question: *can a hostile Markdown file, style file, config file or
URL make mdrioli do something the user did not ask for?* 
It was done by an AI driven by Carlos, with the tools below. 
Read "What this audit did not do" before relying on it.

## Summary

| | |
|---|---|
| Real findings | **8** (3 medium, 5 low), all fixed and covered by a regression test |
| Hardening items | 3, done |
| False positives (verified) | 16 tool findings in 8 groups, listed below |
| Crashes found by 610.9 million fuzz executions (ASan + UBSan): 2.1 M in two short rounds, 27.7 M in a 4 h 47 min run, 168.5 M in a 7 h 40 min run, 88.2 M in a 39.7 h run, 324.3 M in a 48 h run | 0 |
| Hangs found by fuzzing | 53 in three root causes: 2 from a style number (F2), 34 from a huge table cell (F7) and 17 from padding a table to one very long cell (F8: slow, not endless, saved at the 3 s limit; 14 of them by the 39.7 h run, which fuzzed source from before the F8 fix). All fixed; the 48 h run on the fixed source saved no hang at all. The F2 and F7 files render in 0.23 s or less; an F8 file takes time in proportion to its output (0.2 to 2.0 s for up to 357 MB with 5.6.7 on an 8-core machine) |
| Memory errors or leaks found by valgrind (28 runs) | 0 |
| Binary | Full RELRO, stack canary, NX, PIE, BIND_NOW, CET (IBT + SHSTK), no W+X, no banned libc imports |

The most important result: **the README used to say "no escape sequence reaches
the terminal", and that was false** (F1). It is fixed, and the claim is now
backed by a test that fails on the old code.

## Findings

Severity is for the stated use (viewing an untrusted file in a terminal).

| ID | Sev. | Finding | Found by | Status |
|----|------|---------|----------|--------|
| F1 | Medium | **C1 control characters passed through.** U+0080 to U+009F (for example U+009B = CSI, U+009D = OSC) were not removed from text, `&#155;` entities, link targets, code, tables or code blocks. A terminal that obeys 8-bit C1 controls could run escape sequences from a Markdown file (title change, cursor moves, and so on). ESC and the other C0 bytes were already removed. | Review of the sanitiser while reading `fx`/`textutil` for the escape-injection question; confirmed by a byte-level test | Fixed: `text_add_clean` and numeric entities drop C1; `tests/hostile.md` + `tests/no_injection.py` fail on the old binary and pass now |
| F2 | Medium | **Denial of service by a style file.** `"level_indent": 44444444444444444444444444444444` (or a huge `margin`) made mdrioli try to print about 1.8e19 spaces: endless CPU and memory. | **AFL++** (2 hangs, 6 minutes in) | Fixed three ways: numbers from style files are clamped to 32; `sb_add_repeat` stops as soon as the buffer fails; every buffer has a 512 MiB cap. `tests/huge-numbers.json` |
| F3 | Low | **Style-file tokens could carry control bytes.** Prefixes such as heading or bullet text were copied unfiltered, so a hostile style file could inject escape sequences. | Manual review (sharp-edges) | Fixed: tokens go through the same sanitiser |
| F4 | Low | **Unbounded input.** `mdrioli /dev/zero` or an endless pipe grew memory until the process was killed. | Manual review (sharp-edges) | Fixed: input over 64 MiB is refused with a message |
| F5 | Low | **curl could follow a redirect to another protocol**, and the `github.com/owner/repo` shorthand accepted characters that change the request (`?`, `#`, `%`, `..`). | Manual review (entry points) | Fixed: `--proto =http,https --proto-redir =http,https`; the repo part must be `[A-Za-z0-9._-]` with no `..` |
| F6 | Low | **Config file created with `fopen(path, "w")`**: follows a symlink and overwrites. | Manual review | Fixed: `"wx"` (exclusive create) |
| F7 | Medium | **Quadratic time in table rendering.** `wrap_line_at(lines, n)` searched the wrapped text from its start for every line number, and `render_row` called it once per line and column. A table cell that wraps into N lines therefore cost N squared: a 1 MB cell (about 181,000 lines) took 11 s, 600 KB took 3.6 s, and doubling the size quadrupled the time. The input cap is 64 MiB, so a hostile file could keep the program busy for hours. Availability only: no memory error, no output change. | **AFL++**, 4 h 47 min run (34 hangs, all about 1 MB with a table); `gprof` showed 88% of the time in `wrap_line_at` | Fixed: `wrap_next_line` walks the lines with a cursor per column (linear); the quadratic function was removed. `tests/run.sh` renders a 2 MB cell within 10 s (it fails on the old binary). Checked: 280 renderings of the `md-bulk` and `tests` files, with and without colour, are byte-identical before and after; ASan + UBSan clean on all 34 hang files |
| F8 | Low | **Slow padding with `-w 0`.** `-w 0` pads every table row to the widest cell, so one very long cell makes the output about 1,260 times the input (a 224 KB file gave 283 MB). `glow` 3.0.0 does the same: 283 MB, 55 s and 3.2 GB of memory on that file. `sb_add_repeat` added the padding one space at a time (282 million calls, each with `strlen` and a capacity check), so mdrioli took 1.6 s and 280 MB. Availability only; the output is capped by `strbuf_t` at 512 MiB. | **AFL++**, 7 h 40 min run (3 hangs saved at the 3 s limit, all about 220 KB in colour mode); `gprof` showed 82% of the time in `sb_add_repeat` | Fixed: `sb_add_repeat` reserves once and fills with `memset` or `memcpy` (0.15 s on the same file). Output unchanged: 620 renderings of the repository's Markdown files in four option sets are byte-identical before and after; ASan + UBSan clean on the three hang files. The output size and the memory use are glow's own behaviour and are kept for compatibility. The 39.7 h run saved 14 more files of the same kind (about 200 KB each, 62 to 357 MB of output); all finish with 5.6.7, the time is linear in the output size (profile: one `memset`, no per-space loop), and one of them stops at the 512 MiB cap with "out of memory" and exit status 1, which shows the cap works |

Hardening (not vulnerabilities): growth of the link table and the table-cell
array checks for `size_t` overflow; a table never grows wider than 500 columns,
so a huge `-w` cannot multiply output; the Makefile now asks explicitly for
`-fstack-protector-strong -D_FORTIFY_SOURCE=2 -fPIE -fstack-clash-protection
-fcf-protection` and `-pie -Wl,-z,relro,-z,now,-z,noexecstack`, so the
protections do not depend on the distribution's compiler defaults.

### Findings that were checked and rejected (false positives)

| Source | Finding | Why it is not a bug |
|--------|---------|---------------------|
| Custom Semgrep rule | `printf(HELP_TEXT, path)` is not a literal | `HELP_TEXT` is a macro for a string literal with one `%s`; `path` is only the argument |
| Custom Semgrep rule | `popen($PAGER)` | Intended and the same as glow; the environment is the user's own |
| Custom Semgrep rule | `execlp($EDITOR)` in `mdrioli config` | Same: intended |
| Custom Semgrep rule | `execlp("curl", ...)` | Fixed program name; the URL is one argument after `--`; no shell involved |
| Custom Semgrep rule | `realloc(n * size)` in two places | Overflow is checked before (and now by a separate variable in `links.c`) |
| Custom Semgrep rule | 8 `getenv` uses (INFO) | Reviewed one by one: `HOME`/`XDG_CONFIG_HOME` go into a bounded `snprintf`; `PAGER`/`EDITOR` run on purpose; `COLORTERM`, `COLORFGBG`, `CLICOLOR_FORCE`, `NO_COLOR` are only compared or parsed with `strtol` |
| cppcheck | Possible NULL `value` in `set_width` | Not reachable (options that need a value always get one), but a guard was added anyway |
| clang-tidy | `memcpy` "not null-terminated" in `set_image_format` | The destination is zero-initialised and the length is below its size |
| Semgrep registry | 0 findings | Not a finding; but see the coverage note below |

## What was run

| Skill or tool | What it was used for | Result and honest notes |
|---------------|----------------------|-------------------------|
| **semgrep** (skill) | The skill covers both rule families. Trail of Bits: `p/trailofbits`. Semgrep's own: `p/security-audit`, `p/c`, `p/cwe-top-25`, `p/owasp-top-ten`. Then 10 custom C rules (`tools/semgrep/mdrioli-c.yaml`, tested 10/10) | Registry rulesets: 0 findings. **Coverage note:** they ran only 2 C rules each (`p/c` and `p/trailofbits`), which is why the custom rules were written. Custom rules: the findings above, all reviewed. Only one `semgrep` skill was available; the list had two names for it |
| **semgrep** (CLI 1.186.0) | Runs the above, `--metrics=off` (nothing was uploaded) | `make semgrep` repeats it: 0 findings after review |
| **sharp-edges** (skill) | Misuse and footgun review of the options, config and style APIs: zero/huge/negative values, dangerous defaults, silent failures, string-typed security values | F2, F3, F4, F6; defaults are safe (colour, links and haze can be turned off; no option disables sanitising) |
| **entry-point-analyzer** (skill) | The skill is for smart contracts and says not to use it elsewhere. Used only as a method to list the attack surface by hand (table below) | No tool output; manual |
| **differential-review** (skill) | Needs a git history to diff against; this folder is not a repository and the code is new. Its risk-first triage was applied to decide review order: `source.c`, `cli.c`, `theme*.c`, `textutil.c`, `render*.c` first | No diff-based findings possible. Not a substitute for a review of future changes |
| **fp-check** (skill) | Each tool finding above was restated, traced from source to sink, and given a verdict | 7 true positives (F1 to F7), 16 false positives in 8 groups (the table above) |
| **fuzzing-dictionary** (skill) | Dictionaries for Markdown tokens and for style-file keys (`tools/fuzz/*.dict`), including the control-character and entity cases | Helped reach the style parser; F2 was found with the JSON dictionary |
| **fuzzing-obstacles** (skill) | Looked for checksums, time seeds and other blockers | None needed patching: no checksums, no randomness, no time dependence. The only environmental inputs (user config, terminal) are neutralised by the harness (`XDG_CONFIG_HOME`, output is not a terminal) |
| **AFL++ 4.09c** | 2 rounds with ASan + UBSan: round 1 10 minutes, round 2 8 minutes (from round 1's corpus, on the fixed code), 4 targets each: Markdown plain, Markdown colour+gradient+unwrapped, style JSON (`-s FILE`), config file (`--config FILE`) | 2,101,721 executions, **0 crashes**; 2 hangs in round 1 (F2); 0 hangs in round 2. Edge coverage 1,500 to 2,900 of 8,763 instrumented edges per target. `tools/fuzz/run-afl.sh` reproduces it (`make fuzz`) |
| **AFL++ 4.09c, long run** | 7 fuzzer instances (Markdown plain 2, Markdown colour 2, style JSON 2, config 1) with ASan + UBSan, started 2026-11-24 12:39 and stopped by hand after 4 h 47 min (17,250 s). The script was killed before it printed its final summary; the results here come from the fuzzers' own `fuzzer_stats` files and the saved hang files | 27,720,646 executions, **0 crashes**, 34 hangs, all F7. None in the style-file or config targets |
| **AFL++ 4.09c, second long run** | 23 fuzzer instances on a 24-core machine (Markdown plain 10, Markdown colour 6, style JSON 6, config 1) with ASan + UBSan, on version 5.6.0 (after the F7 fix, before the F8 fix), started from the seed files (not from the first run's corpus) on 2026-11-27 07:36 and stopped by hand after 7 h 40 min (27,641 s). Again the script was killed before its final summary; the results come from `fuzzer_stats` and the saved hang files | 168,544,058 executions, **0 crashes**, 3 hangs, all F8, all in the Markdown colour target (`-w 0`), saved after 1.5 h, 4.3 h and 7.2 h. Edge coverage: Markdown 34%, style file 21%, config file 17%. The style and config masters passed their queue 214 and 869 times; the Markdown targets 1 to 20 times |
| **AFL++, third long run** | 7 fuzzer instances on an 8-core machine (Markdown plain 2, Markdown colour 2, style JSON 2, config 1) with ASan + UBSan (clang 18.1.3), 2026-12-02 10:02 to 2026-12-04 05:31 in five sessions resumed on the same output folders; 39.7 h of fuzzing per instance (142,847 s). The last session ended on its own time limit and printed the full summary. **Source:** a copy taken on 2026-11-26, after the F7 fix and before the F8 fix (`strbuf.c` differs from the release); the rendering files (`render.c`, `table.c`, `textutil.c`, `theme*.c`) match 5.6.7, but the newer `--live`, search and view code was not in it | 88,204,949 executions, **0 crashes**, 14 hangs, all F8, all in the Markdown colour target (`-w 0`); none in the style-file or config targets. Edge coverage of 8,910: Markdown 3,033 (34%), style file 1,864 (21%), config file 1,498 (17%). The config target found nothing new in its last 460 of 2,049 queue cycles; the Markdown targets were still finding new paths when the run ended |
| **AFL++, fourth long run** | 7 fuzzer instances on the same 8-core machine (Markdown plain 2, Markdown colour 2, style JSON 2, config 1) with ASan + UBSan (clang 18.1.3), after `afl-system-config` (CPU governor `performance`), 2026-12-04 21:33 to 2026-12-06 21:34 in one session of 48 h (172,800 s), started from the seed files; it ended on its own time limit and printed the full summary. **Source:** version 5.7.2 (commit `d993c6f`), with the F7 and F8 fixes and the new `--live`, search and view code; the SHA-256 of every source file in the log matches that commit, except `src/VERSION.h`, which still said 5.6.7 in the fuzzed copy (only the version string differs). The build has 9,381 instrumented edges (more than before because of that code, which no target reaches) | 324,349,235 executions, **0 crashes, 0 hangs**, stability 100%. Edges found: Markdown 3,038 (32%), Markdown colour 3,028 (32%), style file 1,870 (20%), config file 1,503 (16%); slightly more than the 39.7 h run in each target. The config target found nothing new in its last 7,004 of 7,818 queue cycles (last find 43 h before the end), the style target made 1,237 cycles; the Markdown targets made 3 to 80 cycles and were still finding new paths in the last 1.5 h. The 14 F8 files of the third run, replayed on this run's sanitizer build, finish in 0.43 to 2.32 s (under the 3 s limit; about 7.5 s on the old build), and one stops at the 512 MiB cap as designed |
| **ASan + UBSan on 32-bit ARM** | Tinker Board S (armv7l, Armbian, gcc 15.2): sanitizer build, 858 runs over the 143 Markdown files in the tree (plain and colour styles, widths 0, 40 and 100) plus every style file and the huge-width case; `make check` on the board | 0 errors. 32-bit `size_t` makes integer-overflow bugs likelier, so this was worth doing. Not fuzzed on the board. It found one non-security bug (see "Other bugs found while testing") |
| **valgrind** 3.22 | memcheck with full leak check, 28 runs (14 documents x 2 option sets) | 0 errors, 0 leaks |
| **checksec**, `readelf`, `nm` (binary-analysis-patterns skill) | Hardening and imports of the final binary | Full RELRO, canary, NX, PIE, BIND_NOW, CET; no W+X; imports only from libc; none of strcpy, sprintf, gets, system, atoi, tmpnam. 3 of 9 fortifiable calls fortified (the rest cannot be, size unknown at compile time). Review of `fork`, `execlp`, `popen`, `mkdir` use: see F5, F6 and the table above |
| **clang-tidy**, **cppcheck**, **clang-format**, **gcc -W...** | Earlier work, repeated on the final code | 0 warnings (tidy, cppcheck warning/performance/portability, gcc), format clean |
| **find-security-vulnerabilities-in-code** (Strix skill) | **Not used, by decision.** Strix needs Docker and an LLM API key and sends the source to a model provider; the project owner removed it and will not use it | Out of scope |

### Other bugs found while testing (not security findings)

| Bug | Found by | Fix |
|-----|----------|-----|
| `--width` was parsed with `strtoul`, which is 32 bits on armv7 and i386, so glow's 64-bit values (for example `18446744073709551615`) were rejected with an error there. No memory error and no security effect: the program refused the number instead of using it. | `tests/run.sh` ("huge width") on a Tinker Board S, 2026-11 | `strtoull`, and the value is clamped to the largest size the platform can address (`src/cli.c`, `src/main.c`). `make check` passes on the board and on x86-64 |

## Attack surface (entry points)

What a hostile party can control, and what stands between it and the terminal:

| Entry point | Source | Protection |
|-------------|--------|------------|
| Markdown text (file, `-`, URL) | The file | md4c parser; every text type goes through `text_add_clean` (C0, DEL, C1 removed); entities decoded then checked; HTML tags and comments dropped, only their text shown; nesting capped (64 prefixes, 32 lists); input capped at 64 MiB |
| Link and image targets | The file | Cleaned like text; shown as text and as OSC 8 hyperlinks (the link text can still mislead, see below) |
| Style file (`-s FILE`) | A file someone gives you | Small JSON reader: size 1 MiB, nesting 16; colours validated; numbers clamped; tokens sanitised; unknown keys ignored |
| Config file (`--config`, default under `~/.config/mdrioli`) | Your own file | Flat `key: value` reader; only `style`, `width`, `pager` (true/false) are used; created exclusively |
| URL / `github.com/o/r` | The network | `curl` without a shell, `http(s)` only (also on redirects), 20 s limit, 20 MB limit; owner/repo characters restricted |
| Command line | You | Same checks as glow; every number parsed with `strtoul` and checked |
| Environment | You | `PAGER` and `EDITOR` run on purpose (as glow); `HOME`, `XDG_CONFIG_HOME` build bounded paths |
| Keys in `--live` | You | Single bytes and a few arrow-key sequences; a search pattern is at most 127 bytes, only compared with the rendered text, and shown back only in the prompt; raw mode restored on exit and on SIGINT/SIGTERM |
| File re-read by `F` in `--live` | Your own file | Same reader and 64 MiB limit as the first load; checked every 0.5 s with `stat`, read only when it changed |
| Output to a pager | mdrioli | Only colour codes and hyperlinks leave the program (`tests/no_injection.py` checks this) |

## Known limits and accepted risks

- **Terminals differ.** F1 was verified at the byte level (no C1 byte is
  printed any more). Which terminals would have obeyed C1 controls was not
  tested.
- **A link can lie.** `[https://bank.example](http://evil.example)` shows the
  first text and opens the second. Markdown allows this by design; mdrioli shows
  the address after the text (outside tables, where it is a numbered footnote)
  but a user can still be misled.
- **Bidirectional text controls** (U+202A to U+202E, U+2066 to U+2069) are not
  removed. In a terminal that implements bidi they can reorder text visually
  ("Trojan Source"). Removing them would break right-to-left languages; a
  strict mode could be added.
- **The parser is third-party.** `src/md4c/` is unchanged and none of our
  linters ran on it, but the fuzzers exercise it through mdrioli, and it is
  instrumented.
- **No sandbox.** mdrioli does not drop privileges (seccomp, Landlock) while
  rendering a local file. This is the biggest missing protection and is
  recorded as a TODO, with a plan, below.

## What this audit did not do

- **Fuzzing is still modest:** 610.9 million executions in total; the longest
  run was 48 h on 7 instances. The first two long runs each found a bug that the
  shorter runs before them could not (F7 at 4 h 47 min, F8 at 7 h 40 min); the
  39.7 h run found only F8 again (on source from before its fix), and the 48 h
  run on the fixed source found nothing. Its Markdown targets were still finding
  new paths at the end, so other slow paths may remain. Coverage was 1,500 to
  3,038 edges (16% to 34%; the total, 8,763 to 9,381, changes with the build).
  The `--live`, search and view code was compiled in but no target reaches it. No persistent-mode or libFuzzer harness; no
  structure-aware (grammar) fuzzing; the `--live` loop, the curl path and the
  pager path were not fuzzed. Only x86-64 builds were fuzzed.
- **No formal proof**; the tools find bugs, they do not show there are none.
- **Platforms:** x86-64 Linux (glibc and musl) and one 32-bit ARM board were
  tested. macOS, the BSDs, arm64 and Windows were not (the CI jobs for the first
  three are written and have never run).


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

## Reproduce

```bash
make check      # golden output, glow colour comparison, hostile-file, limits
make semgrep    # custom rule tests + scan of src/
make fuzz       # 5 minutes of AFL++ on 4 targets (needs afl++ and clang)
valgrind -q --leak-check=full --error-exitcode=9 ./mdrioli -s dark tests/sample.md
checksec --file=./mdrioli
```
