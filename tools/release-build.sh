#!/bin/sh
# SPDX-License-Identifier: LGPL-3.0-or-later
# Copyright (C) 2026 Carlos Andrioli <1162055+jandrioli@users.noreply.github.com>
# Builds the static release binary and stages the install tree in
# dist/stage/. Meant to run inside an Alpine (musl) container; see
# .github/workflows/release.yml and PACKAGING.md.
# Usage: tools/release-build.sh <tarball-arch-name>   (x86_64 or aarch64)
set -eu

arch=${1:?usage: release-build.sh <x86_64|aarch64>}
cd "$(dirname "$0")/.."

# make check wants python3; git and bash are used by a few tests.
apk add --no-cache build-base python3 git bash tar >/dev/null

version=$(tools/bump-version.sh show)
make clean >/dev/null 2>&1 || true
make STATIC=1
make STATIC=1 check
strip -s mdrioli
# Fail the release if the binary is not static: a static (or static-pie)
# binary has no interpreter segment and no shared-library entries. (musl's
# ldd prints a line for static-pie, so it cannot be used for this.)
if readelf -lW mdrioli | grep -q INTERP ||
	[ "$(readelf -dW mdrioli | grep -c NEEDED)" -ne 0 ]; then
	echo "release-build: mdrioli is not static" >&2
	exit 1
fi

rm -rf dist/stage
make install DESTDIR="$PWD/dist/stage" PREFIX=/usr >/dev/null
gzip -9n dist/stage/usr/share/man/man1/mdrioli.1
mkdir -p dist/stage/usr/share/doc/mdrioli
cp COPYING COPYING.LESSER README.md dist/stage/usr/share/doc/mdrioli/

name=mdrioli-$version-linux-$arch
rm -rf "dist/$name" "dist/$name.tar.gz"
mkdir "dist/$name"
cp -a dist/stage/usr "dist/$name/"
cp COPYING COPYING.LESSER README.md "dist/$name/"
tar -C dist --owner=0 --group=0 --numeric-owner --sort=name \
	-cf - "$name" | gzip -9n >"dist/$name.tar.gz"
rm -rf "dist/$name"
# Running as root in a container: give the files back to the checkout owner.
chown -R "$(stat -c %u:%g Makefile)" dist mdrioli build 2>/dev/null || true
echo "built dist/$name.tar.gz ($(wc -c <mdrioli) bytes binary)"
