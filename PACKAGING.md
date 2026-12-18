# Packaging mdrioli (Debian, Ubuntu, and a PPA)

**Author:** Carlos Andrioli <1162055+jandrioli@users.noreply.github.com>
Licence: LGPL-3.0-or-later. Copyright (C) 2026.

How to turn mdrioli into a `.deb` and publish it in a Launchpad PPA, so people
on Ubuntu can run `sudo apt install mdrioli`. The `debian/` folder in this
repository is a **starting point**: the source package builds with
`dpkg-source`, but a full binary build with `debuild` and an upload have **not
been tried yet**. Plain `make`, `make check` and
`make install DESTDIR=... PREFIX=/usr` were run and pass.

Building from source without packaging is in [`BUILDING.md`](BUILDING.md).

## What is in `debian/`

| File | What it does |
|------|--------------|
| `control` | Package name, build dependencies (`debhelper-compat (= 13)`, `python3` for `make check`), description, `Architecture: any` |
| `rules` | Three useful lines: `dh $@`, hardening flags on, and `PREFIX=/usr` for the install (the Makefile defaults to `/usr/local`) |
| `changelog` | Version `5.6.6-1~noble1`. The `-1` is the packaging revision; `~noble1` makes it sort below the same version built for a later series |
| `copyright` | LGPL-3.0-or-later for mdrioli; MIT (Expat) for the vendored `src/md4c/` and the glamour theme files |
| `mdrioli.postinst`, `mdrioli.prerm` | Register and remove mdrioli as a candidate for the generic command `markdown-viewer` (see "Alternatives" below) |
| `source/format` | `3.0 (quilt)`: a pristine upstream tarball plus a `debian/` tarball |
| `source/options` | Leaves the built `mdrioli` binary, `build/` and `md-bulk/` out of the source package |

Things to fix before the first real upload:

- Put the real author name, email and **date** in `debian/changelog`. The
  email must match your GPG key. `dch` (from `devscripts`) writes the date
  correctly.
- Add `Homepage:` to `debian/control` and replace `<repository URL>` in
  `debian/copyright` once the repository is public.
- Run `lintian` on the result and fix what it reports.

## Step 1: accounts and keys (once)

Only you can do these.

1. Create a [Launchpad](https://launchpad.net) account.
2. Create a GPG key with the same email as the Launchpad account:
   `gpg --full-generate-key`.
3. Send the public key to the Ubuntu keyserver:
   `gpg --keyserver keyserver.ubuntu.com --send-keys <KEYID>`.
4. On your Launchpad profile, "OpenPGP keys" → paste the fingerprint
   (`gpg --fingerprint <KEYID>`). Launchpad emails you an encrypted message;
   decrypt it and open the link to confirm.
5. Sign the Ubuntu Code of Conduct (a link on your profile).
6. Create the PPA: your profile → "Create a new PPA", for example
   `ppa:yourname/mdrioli`.

## Step 2: tools on your machine

```sh
sudo apt install devscripts debhelper dh-make dput lintian build-essential \
  python3 gnupg
```

For a clean test build, also `sbuild` or `pbuilder` (a chroot that has only the
declared build dependencies; this catches a missing `Build-Depends`).

## Step 3: make the upstream tarball

The source package needs a tarball named `mdrioli_5.6.6.orig.tar.gz` that
unpacks to `mdrioli-5.6.6/`, without the `debian/` folder, the binary or the
test corpora. `make dist` builds it from the version in `src/VERSION.h`:

```sh
make dist                       # writes dist/mdrioli_5.6.6.orig.tar.gz
```

With GNU tar (Linux) the tarball is reproducible (sorted names, fixed owner and
mtime), so running it again gives the same bytes. `make dist` also works with
BSD and macOS `tar` (libarchive; tested with bsdtar 3.7.2): same layout and
contents, but it cannot fix the file dates, so the bytes change whenever a
file is touched or the repository is checked out again, and the script prints
a warning. Make the tarball you upload on Linux and keep that file. `dpkg-buildpackage` looks for the tarball one
folder above the source tree, so build in a scratch folder:

```sh
mkdir -p ../pkg && cp dist/mdrioli_5.6.6.orig.tar.gz ../pkg/
cd ../pkg && tar xzf mdrioli_5.6.6.orig.tar.gz
cp -a ../mdrioli/debian mdrioli-5.6.6/
cd mdrioli-5.6.6
```

Use the **same** `.orig.tar.gz` for every upload of the same upstream version.
Launchpad refuses a changed tarball under an existing name. Bump the version
with `make bump-patch` (and friends) for a new upstream release.

## Step 4: build and test locally

```sh
debuild -us -uc                 # binary build, unsigned; runs make and make check
lintian ../mdrioli_5.6.6-1~noble1_*.deb
dpkg -c ../mdrioli_5.6.6-1~noble1_*.deb     # list the files
sudo apt install ../mdrioli_5.6.6-1~noble1_*.deb && mdrioli --version
```

Expected files: `/usr/bin/mdrioli`, the man page, and the bash, zsh and fish
completions.

## Step 5: build the signed source package and upload

```sh
debuild -S -sa                  # source package, signed with your key
dput ppa:yourname/mdrioli ../mdrioli_5.6.6-1~noble1_source.changes
```

Launchpad emails you when the upload is accepted or rejected. You upload the
**source**; Launchpad builds the binaries on its own servers, for amd64,
arm64, armhf (32-bit ARM), ppc64el, s390x and riscv64 where the series
supports them. The build has **no network access**, which mdrioli does not
need.

One upload per Ubuntu series. Change the version suffix and the series name in
`debian/changelog` each time, and use the same `.orig.tar.gz`:

```sh
dch -v 5.6.6-1~noble1 -D noble  "Build for noble."
dch -v 5.6.6-1~resolute1 -D resolute "Build for 26.04."
```

(Check the series code names on Launchpad; 24.04 is `noble`.) A version
cannot be uploaded twice: fixing a packaging mistake means `-2~noble1`, and a
new upstream release means a new `.orig.tar.gz`.

## Step 6: what users do

```sh
sudo add-apt-repository ppa:yourname/mdrioli
sudo apt update
sudo apt install mdrioli
```

## Alternatives: sharing a command name with other viewers

`update-alternatives` lets several packages provide the same generic command,
and lets the administrator pick one. The package ships its program under its
own name (`/usr/bin/mdrioli`) and **registers** it for a generic name:

```sh
# postinst, on "configure"
update-alternatives --install /usr/bin/markdown-viewer markdown-viewer \
  /usr/bin/mdrioli 50 \
  --slave /usr/share/man/man1/markdown-viewer.1.gz markdown-viewer.1.gz \
  /usr/share/man/man1/mdrioli.1.gz
# prerm, on "remove" and "deconfigure"
update-alternatives --remove markdown-viewer /usr/bin/mdrioli
```

Both scripts are in `debian/` (`mdrioli.postinst`, `mdrioli.prerm`; `dh` adds
its own steps at the `#DEBHELPER#` line). The administrator then uses:

```sh
update-alternatives --display markdown-viewer    # who provides it, and the priority
sudo update-alternatives --config markdown-viewer   # choose by hand
sudo update-alternatives --auto markdown-viewer     # back to the highest priority
```

Rules to keep:

- **The generic name is a decision.** `markdown-viewer` is a placeholder I
  chose; I did not check whether Debian or Ubuntu already uses a name for this.
  Another viewer (for example one called `mdview`) only takes part if its
  package registers the **same** generic name. Check the real names with
  `apt-file search` and `update-alternatives --get-selections` before you
  settle on one.
- **Never register a name that a real program owns.** `glow` is a real program:
  if mdrioli registered `/usr/bin/glow` as an alternative, it would clash with
  the glow package, which ships that file itself.
- **Only the package does this**, not `make install`. A `/usr/local` install
  must not change system alternatives. The Makefile stays as it is.
- **Priority.** 50 is a middle value. A higher number wins in auto mode, and a
  manual choice by the administrator is kept across upgrades.
- **Same command line.** An alternative is only useful if the programs accept
  the same options. mdrioli takes glow's flags, so it is a good fit for tools
  that call a "glow-like" viewer; a viewer with other flags is not a
  substitute. Say in the description what the generic command promises.
- **Man page.** The `--slave` line makes `man markdown-viewer` follow the chosen
  program. `dh_compress` gzips `mdrioli.1`, which is why the path ends in `.gz`.
- **Other systems.** Fedora and Red Hat use their own `alternatives` command in
  `%post` and `%preun` of the RPM spec. Arch, Alpine and Homebrew have no
  equivalent, so there you ship the plain `mdrioli` command only.
- **Tested** only with `update-alternatives --altdir/--admindir` in a scratch
  folder: automatic choice by priority, a manual `--set`, and `--remove`. The
  scripts pass `shellcheck`. They have not run inside a real package install.

## Things in this project that matter for packaging

| Point | State |
|-------|-------|
| `_FORTIFY_SOURCE` | The Makefile used to force level 2. It now leaves a level that the caller sets in `CPPFLAGS` or `CFLAGS` alone, so Ubuntu's default (3) is kept. Tested with `CPPFLAGS=-D_FORTIFY_SOURCE=3` |
| Compile date in `--version` | `__DATE__` and `__TIME__` make gcc print a `-Wdate-time` warning when the packaging flags are on. It is only a warning. `dpkg-buildpackage` sets `SOURCE_DATE_EPOCH`, so the date is the changelog date and the build is reproducible |
| `make check` in the build | `dh` runs it. It needs `python3` (in `Build-Depends`). `glow`, `zsh`, `fish`, `groff` are optional and their checks are skipped when missing |
| Vendored md4c | Allowed in a PPA. Debian itself would prefer the system `libmd4c`; the copy and its licence are listed in `debian/copyright` |
| Architectures | Only x86-64 and 32-bit ARM have been tested. Launchpad will also build on arm64, ppc64el, riscv64 and s390x (**big-endian**, never tested). A failure there is useful information; if one architecture cannot work, set `Architecture:` in `debian/control` to the list that does |
| Sandbox | Not implemented (see the TODO in the README), so it is not part of the package |
| Test failures | If `make check` fails on one architecture, the Launchpad build fails and shows the log |

## Other ways to distribute

| Way | Notes |
|-----|-------|
| Your own apt repository (`aptly`, `reprepro`) | Any web server; you build the packages yourself and sign the repository |
| Debian itself | Needs a Debian sponsor and mentors.debian.net; slower and the most trusted. `debian/` here is a base for it, but would need the system md4c and stricter `copyright` review |
| Fedora COPR, Arch AUR, Alpine `APKBUILD`, Homebrew tap | Each is a small recipe that runs `make` and `make install PREFIX=/usr DESTDIR=...` |
| FreeBSD, OpenBSD, macOS (ports, Homebrew) | Not prepared. These are recipes that download a tagged release tarball (`make dist`) and run `make` and `make install PREFIX=...`; write one when someone asks. Before saying "builds on macOS/FreeBSD" in the README, run `make && make check` once on that system. The Makefile has macOS and BSD feature macros, but only Linux (x86-64, 32-bit ARM) has been tested |
| A static binary on a release page | `make STATIC=1` on Alpine gives about 199 KB with no dependencies |

## Order that works

1. Publish the repository, tag `v5.6.6`.
2. Test `debuild` locally, then in an `sbuild` chroot; clean up `lintian`.
3. Accounts and keys (step 1).
4. Upload to the PPA for one series; read the build logs on every architecture.
5. Add the other series.
