# Packaging mdrioli (Debian, Ubuntu, and a PPA)

**Author:** Carlos Andrioli <1162055+jandrioli@users.noreply.github.com>
Licence: LGPL-3.0-or-later. Copyright (C) 2026.

How to turn mdrioli into a `.deb` and publish it in a Launchpad PPA, so people
on Ubuntu can run `sudo apt install mdrioli`. The `debian/` folder in this
repository builds: `debuild` produces a binary package on Ubuntu 24.04 (noble)
and 22.04 (jammy, tested in a Docker container), `make check` passes inside
the build, and `lintian --pedantic` reports one optional note. The signed
upload to the PPA is done by a GitHub workflow (see "Automatic upload from
GitHub"). Plain `make`, `make check` and `make install DESTDIR=... PREFIX=/usr`
also pass.

Building from source without packaging is in [`BUILDING.md`](BUILDING.md).

## What is in `debian/`

| File | What it does |
|------|--------------|
| `control` | Package name, build dependencies (`debhelper-compat (= 13)`, `python3` for `make check`), description, `Architecture: any` |
| `rules` | Three useful lines: `dh $@`, hardening flags on, and `PREFIX=/usr` for the install (the Makefile defaults to `/usr/local`) |
| `changelog` | Version `5.7.2-1~noble1`. The `-1` is the packaging revision; `~noble1` makes it sort below the same version built for a later series |
| `copyright` | LGPL-3.0-or-later for mdrioli; MIT (Expat) for the vendored `src/md4c/` and the glamour theme files |
| `mdrioli.postinst`, `mdrioli.prerm` | Register and remove mdrioli as a candidate for the generic command `markdown-viewer` (see "Alternatives" below) |
| `watch` | Lets `uscan` find new releases from the GitHub tags |
| `source/format` | `3.0 (quilt)`: a pristine upstream tarball plus a `debian/` tarball |
| `source/options` | Leaves the built `mdrioli` binary, `build/` and `md-bulk/` out of the source package |

Done: `Homepage:` in `control`, the source URL in `copyright`, a `watch` file
for the GitHub tags, and the changelog author. The email in `debian/changelog`
and `control` is public: it appears in every source package on Launchpad and
inside the `.deb`. This project uses the GitHub noreply address there. It does
not have to match the signing key's address.

The one lintian note left is `package-does-not-install-examples`.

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
6. Create the PPA: your profile → "Create a new PPA", named `mdrioli`:
   `ppa:andrioli/mdrioli`.

## Step 2: tools on your machine

```sh
sudo apt install devscripts debhelper dh-make dput lintian build-essential \
  python3 gnupg
```

For a clean test build, also `sbuild` or `pbuilder` (a chroot that has only the
declared build dependencies; this catches a missing `Build-Depends`).

## Step 3: make the upstream tarball

The source package needs a tarball named `mdrioli_5.7.2.orig.tar.gz` that
unpacks to `mdrioli-5.7.2/`, without the `debian/` folder, the binary or the
test corpora. `make dist` builds it from the version in `src/VERSION.h`:

```sh
make dist                       # writes dist/mdrioli_5.7.2.orig.tar.gz
```

In a git checkout `make dist` packs only the files git tracks, so untracked
local files (patches, notes) never end up in a tarball you upload. Without git
it packs the whole folder.

With GNU tar (Linux) the tarball is reproducible (sorted names, fixed owner and
mtime), so running it again gives the same bytes. `make dist` also works with
BSD and macOS `tar` (libarchive; tested with bsdtar 3.7.2): same layout and
contents, but it cannot fix the file dates, so the bytes change whenever a
file is touched or the repository is checked out again, and the script prints
a warning. Make the tarball you upload on Linux and keep that file. `dpkg-buildpackage` looks for the tarball one
folder above the source tree, so build in a scratch folder:

```sh
mkdir -p ../pkg && cp dist/mdrioli_5.7.2.orig.tar.gz ../pkg/
cd ../pkg && tar xzf mdrioli_5.7.2.orig.tar.gz
cp -a ../mdrioli/debian mdrioli-5.7.2/
cd mdrioli-5.7.2
```

Use the **same** `.orig.tar.gz` for every upload of the same upstream version.
Launchpad refuses a changed tarball under an existing name. Bump the version
with `make bump-patch` (and friends) for a new upstream release.

## Step 4: build and test locally

```sh
debuild -us -uc                 # binary build, unsigned; runs make and make check
lintian ../mdrioli_5.7.2-1~noble1_*.deb
dpkg -c ../mdrioli_5.7.2-1~noble1_*.deb     # list the files
sudo apt install ../mdrioli_5.7.2-1~noble1_*.deb && mdrioli --version
```

Expected files: `/usr/bin/mdrioli`, the man page, and the bash, zsh and fish
completions.

## Step 5: build the signed source package and upload

```sh
debuild -S -sa                  # source package, signed with your key
dput ppa:andrioli/mdrioli ../mdrioli_5.7.2-1~noble1_source.changes
```

Launchpad emails you when the upload is accepted or rejected. You upload the
**source**; Launchpad builds the binaries on its own servers, for amd64,
arm64, armhf (32-bit ARM), ppc64el, s390x and riscv64 where the series
supports them. The build has **no network access**, which mdrioli does not
need.

One upload per Ubuntu series. Change the version suffix and the series name in
`debian/changelog` each time, and use the same `.orig.tar.gz`:

```sh
dch -v 5.7.2-1~noble1 -D noble  "Build for noble."
dch -v 5.7.2-1~resolute1 -D resolute "Build for 26.04."
```

Series Launchpad accepts for new uploads, checked on 2026-12-27 with the
Launchpad API (`https://api.launchpad.net/devel/ubuntu/series`):

| Version | Series | Status |
|---------|--------|--------|
| 22.04 | `jammy` | supported |
| 24.04 | `noble` | supported |
| 26.04 | `resolute` | supported |
| 26.10 | `stonking` | current release |
| 27.04 | `tenacious` | in development (not used) |

The interim releases 24.10, 25.04 and 25.10 are obsolete and refuse uploads.
Check the list again before a release: series come and go. A version
cannot be uploaded twice: fixing a packaging mistake means `-2~noble1`, and a
new upstream release means a new `.orig.tar.gz`.

## Automatic upload from GitHub

`.github/workflows/ppa.yml` does steps 3 and 5 for every series when you push a
version tag. A PPA cannot be linked to a GitHub repository directly (it only
takes signed source uploads), so the workflow builds and uploads them.

```sh
make bump-patch                    # or bump-minor / bump-major; edits src/VERSION.h
git commit -am "Release 5.7.3"
git tag v5.7.3 && git push origin main v5.7.3
```

What it does, per series in `SERIES` (`jammy noble resolute stonking`):
checks that the tag equals the version in `src/VERSION.h`, runs `make dist`,
unpacks the tarball, copies `debian/` in, retargets the top changelog entry
(or adds one) to `<version>-1~<series>1`, runs `debuild -d -S -sa` with the
signing key, then `dput ppa:andrioli/mdrioli` for all of them. The source
packages are also kept as a workflow artifact.

One-time setup:

1. **A dedicated signing key** with only the noreply UID. A public key lists
   every user ID on it, so do not reuse a personal key. It needs an
   encryption subkey: Launchpad encrypts its confirmation mail to the key.
   `gpg --quick-generate-key "Name <1234+user@users.noreply.github.com>" rsa4096 default 2y`
2. Send it to `keyserver.ubuntu.com` and register the fingerprint on your
   Launchpad profile (step 1), then sign the Code of Conduct with it.
3. Repository secrets (Settings → Secrets and variables → Actions):
   `GPG_PRIVATE_KEY` and `GPG_PASSPHRASE`. Create the first from a file, never
   by copying out of a terminal (wrapping breaks the key and the import fails
   with "no valid OpenPGP data found"):
   ```sh
   gpg --armor --export-secret-keys <KEYID> > key.asc
   gpg --show-keys key.asc          # must list "sec" and your UID
   gh secret set GPG_PRIVATE_KEY -R jandrioli/mdrioli < key.asc
   shred -u key.asc
   ```
4. Keep a revocation certificate somewhere outside the repository:
   `gpg --output revoke.asc --gen-revoke <KEYID>`.

Test without uploading: Actions → ppa → **Run workflow** with `upload` off. Use
"Run workflow", not "Re-run jobs": a re-run uses the old commit and the old
workflow file. The run is green when the artifact holds a signed `.changes` and
`.dsc` per series.

Problems met on the first runs:

| Message | Cause and fix |
|---------|---------------|
| `gpg: no valid OpenPGP data found` | `GPG_PRIVATE_KEY` is not a clean armored key block; set it from a file as above |
| `Unmet build dependencies: build-essential:native` | A source-only build compiles nothing; the workflow passes `-d` to skip the check |

A rejected upload comes back as an email from Launchpad. Usual causes: the Code
of Conduct is not signed, the key is not confirmed, that version was already
uploaded, or the series name is unknown or obsolete.

## Prebuilt binaries and packages (GitHub releases)

`.github/workflows/release.yml` runs on the same `v*` tag and attaches prebuilt
files to a GitHub release:

| File | What it is |
|------|------------|
| `mdrioli-<version>-linux-x86_64.tar.gz`, `...-aarch64.tar.gz` | Static musl binary with the man page, completions and licences, laid out as `usr/...` |
| `mdrioli_<version>_amd64.deb`, `..._arm64.deb` | For Debian and derivatives that are not on the PPA |
| `mdrioli-<version>-1.x86_64.rpm`, `...aarch64.rpm` | For Fedora, RHEL and SUSE. **Unsigned**: `rpm -i --nosignature` or `dnf install --nogpgcheck` |
| `SHA256SUMS` | Checksums of all of the above |

How it works: `tools/release-build.sh` runs inside an Alpine container
(`make STATIC=1`, `make STATIC=1 check`, strip, install into `dist/stage/`).
It fails the release if the binary has a program interpreter or shared-library
entries (checked with `readelf`; musl's `ldd` prints a line even for a static-pie
binary, so it cannot be used). `packaging/nfpm.yaml` then builds the `.deb` and
`.rpm` from the staged tree with nfpm (pinned image in the workflow). The
`publish` job runs only on a tag and calls `gh release create`; a manual run
builds and keeps the files as an artifact.

Tested locally in Docker, x86-64 only: the static build and tests, the binary on
a bare `busybox` container, the `.deb` on Debian 12 and the `.rpm` on Fedora.
**Not tested:** the arm64 job and the release step; both run for real the first
time a tag is pushed.

Differences from the PPA package: no `markdown-viewer` alternative (that is in
the Debian `postinst`), no `Depends`, and the nfpm `.deb` is not what Ubuntu
users should install (they use the PPA). The build date in `--version` is the
build time, because the release build does not set `SOURCE_DATE_EPOCH`.

## Arch Linux (AUR)

`packaging/arch/PKGBUILD` builds the `mdrioli` package from the tagged GitHub
source (`.../archive/refs/tags/v<version>.tar.gz`). It runs `make`, `make check`
and `make install PREFIX=/usr`, and installs the md4c licence under
`/usr/share/licenses/mdrioli/`. `depends` is `glibc`; `curl` and `less` are
optional; `python`, `zsh` and `fish` are `checkdepends` so the whole suite
runs. The Makefile uses Arch's `CFLAGS`, `CPPFLAGS` and `LDFLAGS` and keeps
the `_FORTIFY_SOURCE=3` that `makepkg.conf` sets.

Tested in a clean `archlinux` Docker container as a non-root user:
`makepkg --syncdeps` builds the package, `check()` passes (zsh and fish tests
included), `namcap` has nothing to say about the `mdrioli` package, the package
installs, and `mdrioli --version` runs. It was then rebuilt from the real
`v5.7.2` tag tarball with its real checksum (`sha256sums` is filled in for 5.7.2). The only `namcap` error is on the automatic
`mdrioli-debug` package (a symlink into the main package), not on `mdrioli`.

Test it yourself:

```sh
docker run --rm -it -v "$PWD/packaging/arch:/in:ro" archlinux bash
# inside: pacman -Syu --noconfirm base-devel sudo; useradd -m b;
#   echo 'b ALL=(ALL) NOPASSWD: ALL' >/etc/sudoers.d/b; cp -r /in /home/b/p;
#   chown -R b: /home/b/p; su b -c 'cd ~/p && makepkg -si'
```

To publish it (needs an AUR account and an SSH key, which only you can set up):

1. Push the `v<version>` tag first: the PKGBUILD downloads it. For a new
   version `sha256sums` is wrong until you run `updpkgsums`.
2. `cd packaging/arch && updpkgsums` (from `pacman-contrib`), then
   `makepkg --printsrcinfo > .SRCINFO`.
3. `git clone ssh://aur@aur.archlinux.org/mdrioli.git`, copy in `PKGBUILD` and
   `.SRCINFO`, commit and push. Each release after that: bump `pkgver`, reset
   `pkgrel=1`, run `updpkgsums`, regenerate `.SRCINFO`.
4. Check the name `mdrioli` is free on the AUR first. A `mdrioli-bin` package
   that unpacks the release tarball is possible later.

## Step 6: what users do

```sh
sudo add-apt-repository ppa:andrioli/mdrioli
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
| Fedora COPR | Closest to a PPA: a `.spec` file, and COPR builds RPMs on its servers, directly from the GitHub repository. Not written yet; the release workflow's unsigned `.rpm` is the stopgap |
| Arch AUR | `packaging/arch/PKGBUILD` is written and tested (see "Arch Linux"). The AUR hosts recipes, not binaries: users build with `makepkg` or an AUR helper. Not published yet |
| Alpine `APKBUILD`, Homebrew tap | Each is a small recipe that runs `make` and `make install PREFIX=/usr DESTDIR=...`. Not written yet |
| openSUSE Build Service | One service that builds `.deb`, `.rpm` and Arch packages for many distros from one source; more setup |
| FreeBSD, OpenBSD, macOS (ports, Homebrew) | Not prepared. These are recipes that download a tagged release tarball (`make dist`) and run `make` and `make install PREFIX=...`; write one when someone asks. Before saying "builds on macOS/FreeBSD" in the README, run `make && make check` once on that system. The Makefile has macOS and BSD feature macros, but only Linux (x86-64, 32-bit ARM) has been tested |
| A static binary on a release page | Done: see "Prebuilt binaries and packages". `make STATIC=1` on Alpine gives about 200 KB with no dependencies |

## Order that works

1. Publish the repository.
2. Test `debuild` locally (done for noble and jammy); clean up `lintian`.
3. Accounts and keys (step 1), then the repository secrets.
4. Run the `ppa` workflow by hand with `upload` off; fix what it reports.
5. Tag `v<version>`: the `ppa` workflow uploads every series, the `release`
   workflow publishes the binaries. Read the Launchpad build logs for every
   architecture and series.
6. Then the other recipes: Arch (done, not published), Fedora COPR, Alpine,
   Homebrew.
