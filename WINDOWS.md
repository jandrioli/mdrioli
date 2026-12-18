# Porting mdrioli to Windows

**Author:** Carlos Andrioli <1162055+jandrioli@users.noreply.github.com>
Licence: LGPL-3.0-or-later. Copyright (C) 2026.

**Status: not ported, not tested.** This is a plan. Windows is not supported
today (see [`BUILDING.md`](BUILDING.md)). Nothing here has been built or run on
Windows; where a Windows behaviour is stated, it comes from general knowledge
of the Windows API and should be checked on a real machine.

## Options, from least to most work

| Option | Work | Result |
|--------|------|--------|
| **WSL 2** | none | The Linux build runs unchanged inside Windows. Works today |
| **MSYS2 / Cygwin** | small | A POSIX layer (`fork`, `termios`, `select`) on top of Windows. Build with `make` in the MSYS2 shell. Probably builds with few or no changes; produces a binary that needs the MSYS2 DLL. Untested |
| **Native Windows binary** (MinGW-w64 or MSVC) | medium, about 5 small areas | A normal `.exe` for `cmd.exe`, PowerShell and Windows Terminal. The rest of this file |

The native port is realistic: the Markdown engine, the renderer, the themes and
the config parser are plain C11 and do not touch the operating system. Only the
~6 500 lines of `src/` that call POSIX need work, in four files
(`main.c`, `source.c`, `live.c`, `cli.c`).

## What has to change

From the POSIX calls the source uses today:

| Area | Where | POSIX now | Windows replacement |
|------|-------|-----------|---------------------|
| Terminal width and height | `main.c`, `live.c` | `ioctl(TIOCGWINSZ)` | `GetConsoleScreenBufferInfo` (use the window size, `srWindow`, not the buffer size) |
| Is it a terminal? | `main.c`, `live.c` | `isatty` | `_isatty` (`<io.h>`) or `GetConsoleMode` |
| **Colour escape codes** | the whole renderer | ANSI sequences written to stdout | Windows 10 and later understand them **only after** `SetConsoleMode(ENABLE_VIRTUAL_TERMINAL_PROCESSING)` on the output handle. The program must switch it on at start and restore it at exit. Old consoles (before Windows 10 1511) cannot do it: print without colour there |
| **Output encoding** | all text | UTF-8 bytes | Call `SetConsoleOutputCP(CP_UTF8)` at start (and restore). Without it, accents and box-drawing characters come out as garbage in `cmd.exe` |
| Live mode keys | `live.c` | `termios` raw mode, `select` with timeout, `SIGINT`/`SIGTERM` | `GetConsoleMode`/`SetConsoleMode` (clear line and echo input, add `ENABLE_VIRTUAL_TERMINAL_INPUT`), `WaitForSingleObject` on the input handle or `ReadConsoleInput`, and `SetConsoleCtrlHandler` for Ctrl-C |
| Fetching a URL | `source.c` | `pipe` + `fork` + `execlp("curl")` + `waitpid` | `CreateProcessW` with an anonymous pipe as the child's stdout, `WaitForSingleObject`. Windows 10 and later ship `curl.exe` in `System32`, so the program can still call curl. Pass the command line as an argument array, never through `cmd.exe` (see the security notes) |
| `$PAGER` | `main.c` | `popen(pager)`, `SIGPIPE` ignored | `CreateProcessW` for the pager with a pipe on its stdin. Default pager `less` is not installed on Windows: use `more` or skip the pager. There is no `SIGPIPE`; a write to a closed pipe returns an error that must be checked |
| `mdrioli config` | `cli.c` | `execlp($EDITOR)` | `CreateProcessW`, default `notepad.exe` |
| Paths | `cli.c`, `source.c` | `$XDG_CONFIG_HOME`, `$HOME`, `/` separators, `stat`, `S_ISDIR` | `%APPDATA%\mdrioli\` for the config, both `\` and `/` accepted, `_stat` or `GetFileAttributesW` |
| Command line and file names | `main.c` | `argv` in the current code page | Build with a `wmain` entry point (or use `CommandLineToArgvW`), convert to UTF-8 internally, and open files with `_wfopen`. Otherwise a file name with an accent fails |
| Binary vs text mode | file reads | `fopen("rb")` already | Standard output must be set to binary mode (`_setmode(_fileno(stdout), _O_BINARY)`) so `\n` is not turned into `\r\n` inside escape sequences, and the input reader should accept `\r\n` |
| `unsigned long` | already fixed | 32-bit on armv7 | 32-bit on 64-bit Windows too (LLP64): the `unsigned long long` fix covers it. Windows is the strongest reason for the rule in `CODING.md` |

## Which shell and which terminal

| Environment | Notes |
|-------------|-------|
| **Windows Terminal** (Windows 11 default) | Best case: ANSI colours, UTF-8, truecolor work. Target this first |
| **PowerShell 7 and Windows PowerShell 5.1** | Run inside a console host, so the points above apply. PowerShell 5.1 pipes text through the current code page: a pipe such as `mdrioli README.md \| more` may need `[Console]::OutputEncoding = [Text.UTF8Encoding]::new()`. The completion script `completions/mdrioli.ps1` already exists |
| **`cmd.exe`** | Works with virtual terminal processing on. No completion support |
| **Legacy conhost on old Windows** | No ANSI at all. Detect it and print without colour (`--style notty` behaviour) |
| **Git Bash, MSYS2, Cygwin** | These are POSIX layers; use the MSYS2 route above |

Colour detection must also change: `COLORTERM`, `NO_COLOR` and `CLICOLOR_FORCE`
still work as environment variables. The terminal-size and "is a terminal"
questions are answered by the console API instead.

## Build

| Compiler | Notes |
|----------|-------|
| **MinGW-w64 (gcc)** via MSYS2 `mingw-w64-ucrt-x86_64-gcc` | Closest to the current Makefile. The Makefile needs a `Windows_NT`/`MINGW` branch: no `-fPIE`, `-pie`, `-z relro`; instead `-Wl,--dynamicbase,--nxcompat,--high-entropy-va`. Output name `mdrioli.exe` |
| **MSVC** | `/std:c11`, `/GS`, `/guard:cf`, `/DYNAMICBASE`, `/NXCOMPAT`, `/sdl`. The `-Wconversion` style checks have no exact equivalent (`/W4`). A CMake file would be easier than extending the Makefile |
| **clang-cl / LLVM-MinGW** | Works with either style; useful because the project already builds with clang |

The code that is not standard C (`__attribute__`, `#pragma GCC`, `__DATE__`
use) needs the existing `#ifdef __GNUC__` guards, which `CODING.md` already
requires. `src/md4c/` is portable and compiles with MSVC.

`make check` runs `tests/run.sh` (POSIX shell) and Python helpers. On Windows:
run it in MSYS2, or write the same checks as a Python script, because
`tests/run.sh` needs `sh`, `grep` and friends. Expected output files must be
compared with line endings normalised.

## Security notes for the port

mdrioli is written for hostile files, and the port must keep the same rules:

- **Never start a child through `cmd.exe`.** Same rule as "no shell" today.
  Use `CreateProcessW` with `lpApplicationName` set and a command line that is
  built and quoted correctly. Windows quoting rules for a command line are
  subtle: arguments with spaces, quotes or backslashes before a quote are a
  classic source of injection. Keep the `is_safe_url` check, and reject `"` and
  control characters in the argument before building the line.
- **Where curl is found.** `CreateProcess` and `CreateProcessW` search the
  current directory first on some configurations. Give the full path
  (`%SystemRoot%\System32\curl.exe`), so a file called `curl.exe` next to the
  Markdown file cannot be run instead. This is the Windows version of a PATH
  attack and has no equivalent in the current code.
- **Same for the pager and editor**: resolve them to a full path, and do not
  look in the current directory.
- **Escape sequences from the document** are removed today before printing.
  This matters more on Windows because some older consoles interpret fewer
  sequences, so unknown ones may print as visible junk; keep the filter and
  test with `tests/hostile.md`.
- **Files and paths**: Windows names are case-insensitive, can carry trailing
  dots and spaces, have device names (`CON`, `NUL`, `COM1`) and alternate data
  streams (`file.md:stream`). Opening `CON` for reading blocks. Reject or
  special-case device names, and never write to a path built from document
  text.
- **Config file**: `mdrioli config` creates the file with `"wx"` so it never
  follows or overwrites; the Windows equivalent is `CREATE_NEW`. A link or
  junction in `%APPDATA%\mdrioli` should be checked before use.
- **Sandbox**: the Landlock/seccomp TODO has no Windows counterpart. The
  equivalents are job objects with restricted tokens or AppContainer; more
  work, not part of a first port.
- **Fuzzing**: AFL++ does not run natively on Windows. Fuzz the shared code on
  Linux (as today) and test only the new Windows layer by hand or with
  WinAFL.

## Suggested way to do it

1. Add one small file `src/platform.h` and two implementations,
   `platform_posix.c` and `platform_win32.c`, that offer exactly what the code
   uses now: `platform_columns()`, `platform_rows()`, `platform_is_tty()`,
   `platform_enable_ansi()`, `platform_raw_mode_on/off()`, `platform_wait_key()`,
   `platform_run_to_pipe()`, `platform_config_dir()`. The rest of the program
   stops including `unistd.h`, `termios.h` and `sys/ioctl.h`. This also helps
   the macOS and BSD builds and keeps `-Wpedantic` clean.
2. Do **Linux first**: move the calls behind the interface and run `make check`,
   the sanitizers and the fuzzer again. Behaviour must not change.
3. Write `platform_win32.c`, build it with MinGW-w64 on MSYS2, run the golden
   output tests on Windows Terminal.
4. Add a Windows job to the CI file (`windows-latest`, MSYS2 shell) and a Windows
   release zip.
5. Only then look at MSVC, an installer, and a package manager entry
   (winget, Scoop, Chocolatey), which need a signed `.exe` to avoid SmartScreen
   warnings.

## Open questions

- Is Windows Terminal (or any ANSI-capable console) enough as a target, with a
  clean no-colour fallback elsewhere? It reduces the work a lot.
- Is a pager needed, or is the shell's own `| more` enough on Windows?
- Is `curl.exe` from `System32` acceptable as a dependency (Windows 10 1803 and
  later)? The alternative is WinHTTP in the program, which adds code and attack
  surface.
