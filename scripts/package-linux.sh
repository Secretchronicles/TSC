#!/usr/bin/env bash
# Reuse the local executable and CMake install rules for a clean /usr tree.
set -euo pipefail
root="$(cd "$(dirname "$0")/.." && pwd)"
build="$root/tsc/build"
if [[ $(uname -s) != Linux || ! -x "$build/tsc" || ! -f "$build/cmake_install.cmake" ]]; then
    echo 'Build TSC on Linux first with ./build.sh build-tsc.' >&2
    exit 1
fi
case "$1" in
    appimage) ;;
    deb)
        if [[ -z "${TSC_DISTRO:-}" ]]; then source /etc/os-release; fi
        export TSC_DISTRO="${TSC_DISTRO:-${VERSION_CODENAME:-$ID}}"
        ;;
    *) exit 2 ;;
esac
TSC_VERSION="$(awk '/^#define TSC_VERSION_MAJOR / {major=$3}
    /^#define TSC_VERSION_MINOR / {minor=$3}
    /^#define TSC_VERSION_PATCH / {patch=$3}
    /^#define TSC_VERSION_POSTFIX "/ {gsub(/"/,"",$3); if (length($3)) suffix="-" $3}
    END {print major "." minor "." patch suffix}' "$build/config.hpp")"
stage="$(mktemp -d "${TMPDIR:-$build}/tsc-linux-install.XXXXXX")"
trap 'rm -rf -- "$stage"' EXIT
export TSC_VERSION TSC_STAGE="$stage" TSC_PREFIX=/usr TSC_OUT="$root/dist"
cmake --install "$build" --prefix "$stage/usr"
bash "$root/.github/scripts/build-$1.sh"
