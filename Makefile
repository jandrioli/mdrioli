# SPDX-License-Identifier: LGPL-3.0-or-later
# Copyright (C) 2026 Carlos Andrioli <1162055+jandrioli@users.noreply.github.com>
# mdrioli build. See README.md.
CC ?= cc
CFLAGS ?= -O2
PYTHON ?= python3
UNAME_S := $(shell uname -s)

# Feature-test macro per OS: glibc and musl need _XOPEN_SOURCE for POSIX
# names under -std=c11. macOS hides ioctl/termios names without
# _DARWIN_C_SOURCE. The BSDs show POSIX names by default, and defining
# _XOPEN_SOURCE there would hide more than it shows. Override with
# FEATURE=... on other systems.
ifeq ($(UNAME_S),Linux)
FEATURE ?= -D_XOPEN_SOURCE=700
else ifeq ($(UNAME_S),Darwin)
FEATURE ?= -D_DARWIN_C_SOURCE
else
FEATURE ?=
endif

# Hardening is explicit, so it does not depend on the distro's compiler
# defaults. Each flag is probed: a compiler or CPU that lacks one (for
# example -fcf-protection on arm64, or GNU ld flags on macOS) skips it
# instead of failing the build.
comma := ,
try_flags = $(shell printf 'int main(void){return 0;}\n' | \
	$(CC) -O2 -Werror $(1) -x c - -o /dev/null >/dev/null 2>&1 && echo $(1))
HARDEN := $(foreach f,-fstack-protector-strong -fstack-clash-protection \
	-fcf-protection -fPIE,$(call try_flags,$(f)))
# -U first: some distros predefine _FORTIFY_SOURCE=3 and a bare -D warns.
# When the caller already sets a level (Debian and Ubuntu packaging put it in
# CPPFLAGS), leave it alone: forcing 2 here would weaken a distribution that
# asks for 3.
ifeq ($(findstring _FORTIFY_SOURCE,$(CPPFLAGS) $(CFLAGS)),)
HARDEN += -U_FORTIFY_SOURCE -D_FORTIFY_SOURCE=2
endif
LDHARDEN := $(foreach f,-pie -Wl$(comma)-z$(comma)relro -Wl$(comma)-z$(comma)now \
	-Wl$(comma)-z$(comma)noexecstack,$(call try_flags,$(f)))
# STATIC=1: one self-contained binary (best with musl, e.g. Alpine).
ifeq ($(STATIC),1)
LDHARDEN := $(filter-out -pie,$(LDHARDEN)) \
	$(or $(call try_flags,-static-pie),$(call try_flags,-static))
endif
WARN := -std=c11 $(FEATURE) -Wall -Wextra -Wpedantic -Wconversion -Wshadow
SRC := src/main.c src/cli.c src/source.c src/live.c src/render.c \
	src/completion.c src/render_state.c src/table.c src/wrap.c src/textutil.c src/strbuf.c \
	src/links.c src/theme.c src/theme_json.c src/themes_data.c src/fx.c \
	src/search.c src/view.c
HDR := $(wildcard src/*.h)
PREFIX ?= /usr/local
DESTDIR ?=

mdrioli: $(SRC) $(HDR) build/md4c.o
	$(CC) $(CPPFLAGS) $(CFLAGS) $(HARDEN) $(WARN) -Isrc -o $@ $(SRC) build/md4c.o \
	  $(LDFLAGS) $(LDHARDEN)

# Vendored third-party code is compiled without our warning set.
build/md4c.o: src/md4c/md4c.c src/md4c/md4c.h
	mkdir -p build
	$(CC) $(CPPFLAGS) $(CFLAGS) $(HARDEN) -c -o $@ src/md4c/md4c.c

# Explicit, not automatic: a build must not need Python. src/themes_data.c is
# committed; run `make themes` only after editing themes/*.json.
themes:
	$(PYTHON) -I tools/embed_themes.py

check: mdrioli
	sh tests/run.sh

# Security tooling (see SECURITY-AUDIT.md). Needs semgrep / afl++.
semgrep:
	semgrep --test --metrics=off tools/semgrep
	semgrep --config tools/semgrep/mdrioli-c.yaml --metrics=off --error --severity WARNING --severity ERROR \
	  --exclude md4c --exclude themes_data.c --exclude semgrep src

fuzz:
	tools/fuzz/run-afl.sh 300 fuzz-work

# Version: src/VERSION.h is rewritten by tools/bump-version.sh.
version:
	@tools/bump-version.sh show

bump-patch bump-minor bump-major:
	tools/bump-version.sh $(patsubst bump-%,%,$@)

# Upstream tarball for packaging: dist/mdrioli_<version>.orig.tar.gz, which
# unpacks to mdrioli-<version>/ and leaves out debian/, the binary, build/,
# md-bulk/ and VCS data. Byte-identical on every run with GNU tar (Launchpad
# refuses a changed tarball under an existing name); see tools/dist.sh.
# DIST_MTIME overrides the fixed file date (default: mtime of src/VERSION.h).
dist:
	@v=$$(tools/bump-version.sh show) && test -n "$$v" && \
	  tools/dist.sh "$$v" $(DIST_MTIME)

# Install locations (override any of them). No `install -D`: BSD and macOS
# install do not have it.
BINDIR ?= $(PREFIX)/bin
MANDIR ?= $(PREFIX)/share/man
BASHDIR ?= $(PREFIX)/share/bash-completion/completions
ZSHDIR ?= $(PREFIX)/share/zsh/site-functions
FISHDIR ?= $(PREFIX)/share/fish/vendor_completions.d

# Regenerates the committed completion scripts from the built program.
# tests/completion.sh fails if they are out of date. PowerShell has no
# standard directory, so completions/mdrioli.ps1 is not installed.
completions: mdrioli
	mkdir -p completions
	./mdrioli completion bash > completions/mdrioli.bash
	./mdrioli completion zsh > completions/_mdrioli
	./mdrioli completion fish > completions/mdrioli.fish
	./mdrioli completion powershell > completions/mdrioli.ps1

install: mdrioli
	mkdir -p $(DESTDIR)$(BINDIR) $(DESTDIR)$(MANDIR)/man1 \
	  $(DESTDIR)$(BASHDIR) $(DESTDIR)$(ZSHDIR) $(DESTDIR)$(FISHDIR)
	install -m 755 mdrioli $(DESTDIR)$(BINDIR)/mdrioli
	install -m 644 man/mdrioli.1 $(DESTDIR)$(MANDIR)/man1/mdrioli.1
	install -m 644 completions/mdrioli.bash $(DESTDIR)$(BASHDIR)/mdrioli
	install -m 644 completions/_mdrioli $(DESTDIR)$(ZSHDIR)/_mdrioli
	install -m 644 completions/mdrioli.fish $(DESTDIR)$(FISHDIR)/mdrioli.fish

uninstall:
	rm -f $(DESTDIR)$(BINDIR)/mdrioli $(DESTDIR)$(MANDIR)/man1/mdrioli.1 \
	  $(DESTDIR)$(BASHDIR)/mdrioli $(DESTDIR)$(ZSHDIR)/_mdrioli \
	  $(DESTDIR)$(FISHDIR)/mdrioli.fish

clean:
	rm -rf build mdrioli

.PHONY: dist check install uninstall completions themes clean semgrep fuzz version bump-patch bump-minor bump-major
