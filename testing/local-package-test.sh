#!/usr/bin/env bash
# Run local menu actions against a fake compiled tree, with no packaging tools.
set -euo pipefail
root="$(cd "$(dirname "$0")/.." && pwd)"
work="$(mktemp -d "${TMPDIR:?}/tsc-package.XXXXXX")"
trap 'rm -rf "$work"' EXIT
cd "$work"
mkdir -p scripts .github/scripts tsc/build bin
cp "$root/build.sh" .
cp "$root"/scripts/{package-linux,package-mac,mac-architecture}.sh scripts/
export PATH="$work/bin:$PATH" TSC_DISTRO=test TMPDIR="$work"
printf '#!/bin/sh\necho Linux\n' > bin/uname
printf '#!/bin/sh\nexit 0\n' > bin/lipo
cat > bin/cmake <<'SH'
#!/bin/sh
[ "$1" = --install ] && [ "$3" = --prefix ] || exit 1
mkdir -p "$4/bin"
cp "$2/tsc" "$4/bin/tsc"
SH
chmod +x bin/*
for format in appimage deb; do
    cat > ".github/scripts/build-$format.sh" <<'SH'
set -eu
test "$TSC_VERSION" = 2.2.0-beta4
test -x "$TSC_STAGE/usr/bin/tsc"
echo "$0" >> calls
SH
done
cat > .github/scripts/package-macos.sh <<'SH'
set -eu
test -x "$1/bin/tsc"
echo "$0" >> calls
SH
for format in appimage deb; do
    if bash build.sh package-$format 2>/dev/null; then exit 1; fi
done
if bash build.sh package-mac --arch arm64 2>/dev/null; then exit 1; fi
test ! -e calls
touch tsc/build/{cmake_install.cmake,CMakeCache.txt,tsc}
chmod +x tsc/build/tsc
cat > tsc/build/config.hpp <<'H'
#define TSC_VERSION_MAJOR 2
#define TSC_VERSION_MINOR 2
#define TSC_VERSION_PATCH 0
#define TSC_VERSION_POSTFIX "beta4"
H
printf '1\n5\n' | bash build.sh >/dev/null
bash build.sh package-deb
printf '2\n4\n2\n' | bash build.sh >/dev/null
test ! -e tsc/build/stage
test "$(wc -l < calls)" -eq 3
grep -q build-appimage.sh calls
grep -q build-deb.sh calls
grep -q package-macos.sh calls
if grep -q 'package-macos.sh' "$root/scripts/build-mac.sh"; then exit 1; fi
echo 'Local package dispatch and missing-build checks passed'
