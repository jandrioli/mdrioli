#!/bin/sh
# SPDX-License-Identifier: LGPL-3.0-or-later
# Copyright (C) 2026 Carlos Andrioli <1162055+jandrioli@users.noreply.github.com>
#
# Changes the version in src/VERSION.h and in the .TH line of man/mdrioli.1.
#   tools/bump-version.sh patch        5.6.0 -> 5.6.1
#   tools/bump-version.sh minor        5.6.3 -> 5.7.0
#   tools/bump-version.sh major        5.6.3 -> 6.0.0
#   tools/bump-version.sh set 5.6.0    any version X.Y.Z
#   tools/bump-version.sh show         print the current version
# Also available as: make bump-patch | bump-minor | bump-major | version
# POSIX sh on purpose: the test suite runs this on minimal systems (Alpine,
# the BSDs) that have no bash.
set -u

root=$(cd "$(dirname "$0")/.." && pwd)
header=${root}/src/VERSION.h

die() {
  echo "bump-version: $*" >&2
  exit 1
}

read_part() { # MAJOR|MINOR|PATCH
  sed -n "s/^#define MDRIOLI_VERSION_$1 \([0-9][0-9]*\)\$/\1/p" "${header}"
}

[ -f "${header}" ] || die "cannot find ${header}"
major=$(read_part MAJOR)
minor=$(read_part MINOR)
patch=$(read_part PATCH)
[ -n "${major}" ] && [ -n "${minor}" ] && [ -n "${patch}" ] ||
  die "cannot read the three MDRIOLI_VERSION_* lines in ${header}"
old="${major}.${minor}.${patch}"

case ${1:-} in
  show)
    echo "${old}"
    exit 0
    ;;
  patch) patch=$((patch + 1)) ;;
  minor)
    minor=$((minor + 1))
    patch=0
    ;;
  major)
    major=$((major + 1))
    minor=0
    patch=0
    ;;
  set)
    case ${2:-} in
      *[!0-9.]* | "" | .* | *. | *..*) die "usage: set X.Y.Z (three numbers)" ;;
    esac
    major=$(echo "$2" | cut -d. -f1)
    minor=$(echo "$2" | cut -d. -f2)
    patch=$(echo "$2" | cut -d. -f3)
    [ -n "${patch}" ] && [ "$(echo "$2" | tr -cd . | wc -c)" -eq 2 ] ||
      die "usage: set X.Y.Z (three numbers)"
    ;;
  *) die "usage: $0 patch|minor|major|show|set X.Y.Z" ;;
esac

new="${major}.${minor}.${patch}"
tmp=$(mktemp "${header}.XXXXXX") || die "cannot create a temporary file"
sed -e "s/^#define MDRIOLI_VERSION_MAJOR .*/#define MDRIOLI_VERSION_MAJOR ${major}/" \
  -e "s/^#define MDRIOLI_VERSION_MINOR .*/#define MDRIOLI_VERSION_MINOR ${minor}/" \
  -e "s/^#define MDRIOLI_VERSION_PATCH .*/#define MDRIOLI_VERSION_PATCH ${patch}/" \
  "${header}" >"${tmp}" || {
  rm -f "${tmp}"
  die "rewrite failed"
}
mv "${tmp}" "${header}" || die "cannot replace ${header}"
manpage=${root}/man/mdrioli.1
if [ -f "${manpage}" ]; then
  tmp=$(mktemp "${manpage}.XXXXXX") || die "cannot create a temporary file"
  sed -e "s/^\\.TH MDRIOLI 1 .*/.TH MDRIOLI 1 \"$(date +%Y-%m-%d)\" \"mdrioli ${new}\" \"User Commands\"/" \
    "${manpage}" >"${tmp}" || {
    rm -f "${tmp}"
    die "man page rewrite failed"
  }
  mv "${tmp}" "${manpage}" || die "cannot replace ${manpage}"
else
  echo "bump-version: warning: ${manpage} not found, man page not updated" >&2
fi
echo "version ${old} -> ${new}  (${header})"
