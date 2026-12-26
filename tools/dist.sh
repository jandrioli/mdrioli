#!/bin/sh
# SPDX-License-Identifier: LGPL-3.0-or-later
# Copyright (C) 2026 Carlos Andrioli <1162055+jandrioli@users.noreply.github.com>
# Builds dist/mdrioli_<version>.orig.tar.gz (see `make dist` and PACKAGING.md).
# Usage: tools/dist.sh <version> [mtime-epoch]
#
# GNU tar: byte-identical output on every run (sorted names, owner 0, fixed
# mtime). BSD and macOS tar (libarchive): same layout and sorted names, but
# the mtimes are the files' own: the bytes stay the same only while no file
# changes (a fresh checkout or a touch alters them). Build the tarball you
# upload on Linux and keep that file. The BSD branch was tested with bsdtar
# 3.7.2 (the macOS tar is libarchive too).
set -eu

version=${1:?usage: dist.sh <version> [mtime-epoch]}
name=mdrioli-$version
out=dist/mdrioli_$version.orig.tar.gz
mtime=${2:-}

cd "$(dirname "$0")/.."
mkdir -p dist
list=$(mktemp "${TMPDIR:-/tmp}/mdrioli-dist.XXXXXX")
trap 'rm -f "$list"' EXIT INT TERM

# Not part of the upstream source: packaging, build output, test corpora.
# In a git checkout only tracked files go in, so stray untracked files (local
# patches, notes) never leak into a tarball you upload. Without git, fall back
# to everything in the folder.
if git ls-files --error-unmatch Makefile >/dev/null 2>&1; then
	git ls-files | LC_ALL=C sort |
		grep -Ev '^(debian|build|md-bulk|dist|fuzz-work|mdrioli)/' |
		grep -Ev '^mdrioli$' | sed 's,^,./,' >"$list"
else
	find . \( -path ./debian -o -path ./build -o -path ./md-bulk -o -path ./dist \
		-o -path ./.git -o -path ./fuzz-work -o -path ./mdrioli \) -prune -o \
		! -type d ! -name '*.o' ! -name '*.swp' ! -name .DS_Store -print |
		LC_ALL=C sort >"$list"
fi

if tar --version 2>/dev/null | grep -q 'GNU tar'; then
	[ -n "$mtime" ] || mtime=$(stat -c %Y src/VERSION.h)
	tar --owner=0 --group=0 --numeric-owner --mtime="@$mtime" \
		--transform "s,^\./,$name/," -T "$list" -cf - | gzip -9n >"$out"
else
	echo "dist: not GNU tar; the tarball will not be byte-reproducible" >&2
	tar --uid 0 --gid 0 --numeric-owner -s ",^\./,$name/," \
		-T "$list" -cf - | gzip -9n >"$out"
fi
echo "$out"
