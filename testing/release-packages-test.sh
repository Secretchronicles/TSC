#!/bin/bash
# Exercise package selection without installing packages or contacting a release.
set -euo pipefail
root="$(cd "$(dirname "$0")/.." && pwd)"
scratch="$(mktemp -d "${TMPDIR:-.}/tsc-packages.XXXXXX")"
scratch="$(cd "$scratch" && pwd)"
trap 'rm -rf "$scratch"' EXIT
cd "$scratch"

# The archived database must be installed with its matching detached signature.
win="$root/.github/scripts/install-win32-dependencies.sh"
grep -qF 'download mingw32.db.sig ' "$win"
grep -qF 'install -m 644 mingw32.db mingw32.db.sig /var/lib/pacman/sync/' "$win"
if grep -qF 'rm -f /var/lib/pacman/sync/mingw32.db.sig' "$win"; then exit 1; fi

grep -qF -- '-e TSC_ARCH_ONLY=1' "$root/.github/workflows/Deb.yml"
grep -qF -- '-e TSC_DATA_ONLY=1' "$root/.github/workflows/Deb.yml"
mkdir -p .github/scripts stage/usr/share/tsc stage/usr/bin bin
cp "$root/.github/scripts/build-deb.sh" .github/scripts/
touch CHANGELOG stage/usr/share/tsc/level stage/usr/bin/tsc
export PATH="$scratch/bin:$PATH" TSC_VERSION=1 TSC_DISTRO=forky TSC_ARCH=amd64
# Keep git configuration isolated and inspect the actual package trees.
cat > bin/git <<'SH'
#!/bin/bash
if [[ "$1" == -C ]]; then echo abc123; fi
SH
cat > bin/dpkg-deb <<'SH'
#!/bin/bash
set -eu
case "$4" in
    *-data-all.deb) test -f "$3/usr/share/tsc/level" && test ! -f "$3/usr/bin/tsc" || exit 1 ;;
    *-forky-amd64.deb) test -f "$3/usr/bin/tsc" && test ! -d "$3/usr/share/tsc" || exit 1
        grep -qF 'Depends: tsc-data (= 1)' "$3/DEBIAN/control" ;;
    *) exit 1 ;;
esac
cp "$3/DEBIAN/control" "$4"
SH
chmod +x bin/*
build() {
    TSC_OUT="$scratch/$1" TSC_ARCH_ONLY="$2" TSC_DATA_ONLY="$3" bash .github/scripts/build-deb.sh
}
build arch 1 0
build data 0 1
build both 0 0
if build conflict 1 1; then exit 1; fi
for suffix in '' .md5sum .sha256sum; do
    binary="TSC-1-forky-amd64.deb$suffix"
    shared="TSC-1-data-all.deb$suffix"
    test -s "arch/$binary" && test ! -e "arch/$shared" || exit 1
    test -s "data/$shared" && test ! -e "data/$binary" || exit 1
    test -s "both/$binary" && test -s "both/$shared" || exit 1
done

# Run the macOS host-tool selection without invoking Homebrew or packaging.
# A usable Ruby avoids a source build on Intel. A missing Rake needs the fallback.
sed -n '/^    tools=(cmake /,/^    tool_brew_bin=/p' "$root/build-mac.sh" > choose-tools.sh
cat > bin/ruby <<'SH'
#!/bin/bash
[[ "$1" == -rrubygems && "$2" == -e && "$3" == *"Gem.bin_path('rake', 'rake')"* ]] || exit 64
exit "$RAKE_STATUS"
SH
chmod +x bin/ruby
brew_bin=unused
export RAKE_STATUS=0
source ./choose-tools.sh
[[ "$ruby_exe" == "$scratch/bin/ruby" && " ${tools[*]} " != *" ruby "* ]]
export RAKE_STATUS=1
source ./choose-tools.sh
[[ -z "$ruby_exe" && " ${tools[*]} " == *" ruby "* ]]

# Only Python on the hosted Intel runner may overwrite existing links.
sed -n '/^    if (( \${#missing\[@\]} )); then/,/^    fi$/p' "$root/build-mac.sh" > install-tools.sh
cat > bin/brew <<'SH'
#!/bin/bash
echo "$*" >> brew.log
SH
chmod +x bin/brew
brew_bin="$scratch/bin/brew"
missing=(libxml++@2 gettext)
check_install() {
    : > brew.log
    arch_target="$1" RUNNER_ENVIRONMENT="$2" source ./install-tools.sh
    diff -u expected.log brew.log
}
echo 'install --formula libxml++@2 gettext' > expected.log
check_install x86_64 ''
check_install x86_64 self-hosted
check_install arm64 github-hosted
printf '%s\n' 'install --formula --overwrite python' 'install --formula libxml++@2 gettext' > expected.log
check_install x86_64 github-hosted

# macOS 15 can offer image creation without the --volumeName option.
mkdir -p image/TSC.app/Contents
cat > bin/diskutil <<'SH'
#!/bin/bash
[[ "$*" == 'image create from --help' ]] || exit 64
echo 'Usage: image create from --format'
SH
cat > bin/hdiutil <<'SH'
#!/bin/bash
set -eu
if [[ "$1" == verify ]]; then test -s "$2"; exit; fi
[[ "$*" == "create -volname TSC test -srcfolder image -format UDZO ./test.dmg" ]]
echo fixture > ./test.dmg
SH
printf '#!/bin/bash\nexit 0\n' > bin/codesign
printf '#!/bin/bash\nmd5sum "$2" | cut -d" " -f1\n' > bin/md5
chmod +x bin/*
TSC_MAC_SIGN_IDENTITY=- bash "$root/.github/scripts/make-macos-dmg.sh" image/TSC.app ./test.dmg 'TSC test'
md5sum -c test.dmg.md5sum
sha256sum -c test.dmg.sha256sum

# Homebrew sanitizes DEVELOPER_DIR. Only automatic architecture selection
# may fall back to arm64 when the system tools cannot run under Rosetta.
sed -n '/^arch_target=/,/^esac/p' "$root/build-mac.sh" > choose-arch.sh
check_arch() {
    local host_arch=arm64 apple_silicon=1 TSC_MAC_ARCH="$1" arch_target
    source ./choose-arch.sh
    [[ "$arch_target" == "$2" ]]
}
intel_brew_compiler() { return 1; }
check_arch '' arm64
check_arch both both
check_arch amd64 x86_64
intel_brew_compiler() { return 0; }
check_arch '' both
