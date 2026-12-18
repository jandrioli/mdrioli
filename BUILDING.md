# Building mdrioli from source

**Author:** Carlos Andrioli <1162055+jandrioli@users.noreply.github.com>
Licence: LGPL-3.0-or-later. Copyright (C) 2026.

mdrioli is one C program with no libraries beyond the C library. You need a C
compiler and `make`; there is nothing to download while building.

## The short version

```sh
git clone <repository URL> mdrioli      # or unpack a source tarball
cd mdrioli
make                                    # builds ./mdrioli
./mdrioli --version                     # check it runs
./mdrioli README.md                     # try it
sudo make install                       # optional: /usr/local
```

## What you need

| You need | For | Notes |
|----------|-----|-------|
| A C11 compiler: **gcc** or **clang** | building | Both are tested |
| **GNU make** | building | On the BSDs it is called `gmake` |
| **python3** | `make check` only | Not needed to build or install |
| zsh, fish, groff or mandoc | extra checks in `make check` | Optional: the checks are skipped when they are missing |
| **curl** | running, for web and GitHub sources | Only used when you give an `http(s)://` or `github.com/...` source |
| **glow** | extra comparison in `make check` | Optional: the colour comparison is skipped when it is missing |

Install the basics, by system:

| System | Command |
|--------|---------|
| Debian, Ubuntu, Raspberry Pi OS, Armbian | `sudo apt install build-essential python3` |
| Fedora | `sudo dnf install gcc make python3` |
| Arch | `sudo pacman -S base-devel python` |
| Alpine | `sudo apk add build-base python3` |
| macOS | `xcode-select --install` |
| FreeBSD | `sudo pkg install gmake` (the compiler is in the base system) |

Tested systems are listed in the README under "Platforms". macOS and the BSDs
are **not tested yet**; if the build fails there, see "Troubleshooting".

## Build options

Set them on the `make` command line, for example `make CC=clang`.

| Option | Effect |
|--------|--------|
| `CC=clang` | Use another compiler (default `cc`) |
| `CFLAGS=...` | Replace the optimisation flags (default `-O2`). Hardening flags are added anyway |
| `CPPFLAGS=...`, `LDFLAGS=...` | Extra preprocessor and linker flags |
| `STATIC=1` | One self-contained binary. About 199 KB stripped with musl (Alpine); about 1 MB with glibc |
| `PREFIX=...` | Where `make install` puts things (default `/usr/local`; for your user only, use `PREFIX=~/.local`) |
| `DESTDIR=...` | Staging folder for packagers: files go under it, as in `make install DESTDIR=/tmp/stage PREFIX=/usr` |
| `FEATURE=...` | The feature-test macro for the C library. Set automatically for Linux and macOS; change it only if a system hides POSIX functions |
| `SOURCE_DATE_EPOCH=...` | The compile time printed by `--version` uses this instant (gcc; clang 16 and newer should too, untested), so builds can be reproduced |

The Makefile tests each hardening flag (stack protector, `-fPIE`, full RELRO
and so on) with your compiler and skips the ones it does not support, so the
same file works on x86-64 and 32-bit ARM. The result is a position-independent
binary with a stack protector, full RELRO, `BIND_NOW` and a non-executable
stack.

## Test it

```sh
make check
```

This runs the project's own tests: expected output, hostile-file and limit
checks, shell completions, the man page and `--version`. It needs `python3`.
Each passing step prints a line starting `ok:`; a `FAIL:` line stops it with an
error. Steps that need a missing optional tool
print `skip:` and carry on.

## Install and remove

```sh
sudo make install          # /usr/local/bin/mdrioli, the man page, completions
make install PREFIX=~/.local          # for your user, no sudo
sudo make uninstall                   # same PREFIX as the install
```

`make install` installs, under `$(PREFIX)`:

| File | Place |
|------|-------|
| Program | `bin/mdrioli` |
| Man page | `share/man/man1/mdrioli.1` |
| bash completion | `share/bash-completion/completions/mdrioli` |
| zsh completion | `share/zsh/site-functions/_mdrioli` |
| fish completion | `share/fish/vendor_completions.d/mdrioli.fish` |

For a user install, `~/.local/bin` must be in your `PATH`, and your shell must
look for completions and man pages under `~/.local/share`. The PowerShell
completion (`completions/mdrioli.ps1`) has no standard place: add
`. /path/to/mdrioli.ps1` to your profile.

## For packagers

- `make DESTDIR=$pkgdir PREFIX=/usr CFLAGS="$CFLAGS" LDFLAGS="$LDFLAGS"` and
  `make install DESTDIR=$pkgdir PREFIX=/usr` follow the usual conventions.
- No network access and no Python are needed to build.
- The vendored parser is in `src/md4c/` (MIT, upstream md4c 0.5.2). Licences
  are in `COPYING` and `COPYING.LESSER`; the third-party notices are in the
  README under "Third-party code".
- Set `SOURCE_DATE_EPOCH` for a reproducible `--version` line.

## For developers

```sh
make CFLAGS="-O1 -g -fsanitize=address,undefined"    # build with sanitizers
make semgrep               # custom Semgrep rules (needs semgrep)
make fuzz                  # 5 minutes of AFL++ on 4 targets (needs afl++ and clang)
make completions           # regenerate completions/ after changing a flag
make themes                # after editing themes/*.json (needs python3)
make bump-patch            # also bump-minor, bump-major: version, man page
make clean
```

The coding rules are in [`CODING.md`](CODING.md), the tools in
[`TOOLS.md`](TOOLS.md), and the security audit in
[`SECURITY-AUDIT.md`](SECURITY-AUDIT.md).

## Troubleshooting

| Problem | What to do |
|---------|------------|
| `make: *** No rule to make target` or odd syntax errors on FreeBSD, OpenBSD or NetBSD | Use `gmake`, not the system `make` |
| Errors about unknown functions or types (`ioctl`, `termios`, `strdup`, `popen`) | The C library hides them for this standard. Try `FEATURE=` (empty) on a BSD, or `FEATURE=-D_DARWIN_C_SOURCE` on macOS, or `FEATURE=-D_XOPEN_SOURCE=700` on Linux. Please report it |
| `python3: not found` during `make check` | Install Python 3. A plain `make` does not need it |
| `make check` prints `skip:` lines | Normal: an optional tool (glow, zsh, fish, groff) is not installed |
| `STATIC=1` fails to link | Static linking needs the static C library (on Fedora `glibc-static`); musl on Alpine works out of the box |
| `mdrioli: command not found` after `make install PREFIX=~/.local` | Add `~/.local/bin` to your `PATH` |
| Cross-compiling | Set `CC` to your cross compiler. This is untested, and `make check` must then be run on the target |

## Not supported

Windows is not supported: the program uses `fork`, `exec` and `termios`. Use
WSL, which runs the Linux build. A native port is sketched in
[`WINDOWS.md`](WINDOWS.md); packaging for Debian and Ubuntu (PPA) is in
[`PACKAGING.md`](PACKAGING.md).
