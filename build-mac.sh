#!/bin/bash

# Build and install TSC on macOS, then package the release in tsc/build.
# TSC_MAC_SIGN_IDENTITY selects a codesign identity from the macOS keychain.
set -euo pipefail

repo_dir="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
source_dir="$repo_dir/tsc"
arch_target="${TSC_MAC_ARCH:-$(uname -m)}"
case "$arch_target" in
    amd64) arch_target=x86_64 ;;
    x86_64|arm64) ;;
    *) echo "Unsupported macOS architecture: $arch_target (use arm64 or amd64)." >&2; exit 1 ;;
esac
if [[ "$(uname -s)" != Darwin ]]; then
    echo "This script requires macOS." >&2
    exit 1
fi
if [[ "$(uname -m)" != "$arch_target" ]]; then
    if ! /usr/bin/arch "-$arch_target" /usr/bin/true 2>/dev/null; then
        echo "This Mac cannot run $arch_target tools. An Apple Silicon Mac needs Rosetta to build for Intel." >&2
        exit 1
    fi
    exec /usr/bin/arch "-$arch_target" /bin/bash "$repo_dir/build-mac.sh" "$@"
fi
# Keep build tools and packaging scratch files on the workspace filesystem.
if [[ -z "${TSC_MAC_TMPDIR:-}" && "$repo_dir" == */.tools/Secretchronicles/TSC ]]; then
    TSC_MAC_TMPDIR="$repo_dir/../../tmp"
fi
export TMPDIR="${TSC_MAC_TMPDIR:-$repo_dir/tsc/build/tmp}"
mkdir -p "$TMPDIR"
TMPDIR="$(cd "$TMPDIR" && pwd)"
release_dir="$source_dir/build"
build_dir="$release_dir"
install_dir="$source_dir/tsc"
if [[ "$arch_target" == x86_64 && "$(sysctl -n hw.optional.arm64 2>/dev/null || true)" == 1 ]]; then
    build_dir="$release_dir/x86_64"
    install_dir="$build_dir/install"
fi
log_dir="$build_dir/log/$(date '+%Y-%m-%d_%H-%M-%S')"
mkdir -p "$build_dir/log"
mkdir "$log_dir"

(
    echo "Build log: $log_dir/build.log"
    if ! xcrun --find clang++ >/dev/null; then
        echo "Install the Xcode Command Line Tools with xcode-select --install." >&2
        exit 1
    fi

    if [[ "$arch_target" == x86_64 ]]; then
        brew_bin=/usr/local/bin/brew
    else
        brew_bin=/opt/homebrew/bin/brew
    fi
    if [[ ! -x "$brew_bin" ]]; then
        echo "Install Homebrew for $arch_target at $brew_bin (https://brew.sh/)." >&2
        exit 1
    fi

    # CEGUI and mruby are built from the submodules. libxml++@2 supplies
    # the libxml++-2.6 API used by TSC, while unversioned libxml++ is 5.x.
    formulas=(cmake pkgconf bison gperf ruby sfml libxml++@2 boost
              glew glm freetype expat libpng gettext)
    missing=()
    for formula in "${formulas[@]}"; do
        if ! "$brew_bin" list --formula "$formula" >/dev/null 2>&1; then
            missing+=("$formula")
        fi
    done
    if (( ${#missing[@]} )); then
        "$brew_bin" install --formula "${missing[@]}"
    fi

    brew_prefix="$("$brew_bin" --prefix)"
    export PATH="$brew_prefix/bin:$PATH"
    # Include keg-only dependencies such as gettext alongside the main prefix.
    prefixes="$brew_prefix"
    pkg_config_path=""
    for formula in "${formulas[@]}" glibmm@2.66; do
        prefix="$("$brew_bin" --prefix "$formula")"
        prefixes="$prefixes;$prefix"
        pkg_config_path="${pkg_config_path:+$pkg_config_path:}$prefix/lib/pkgconfig:$prefix/share/pkgconfig"
    done
    export PKG_CONFIG_PATH="$pkg_config_path"
    export PATH="$("$brew_bin" --prefix bison)/bin:$("$brew_bin" --prefix ruby)/bin:$PATH"

    echo "Building TSC for macOS $(sw_vers -productVersion) ($(uname -m))"
    git -C "$repo_dir" submodule update --init --recursive -- cegui mruby/mruby pod-parser

    # Match build-tsc.sh's generator for this shared build directory.
    cmake --fresh -S "$source_dir" -B "$build_dir" -G 'Unix Makefiles' \
        -DCMAKE_BUILD_TYPE="${TSC_MAC_BUILD_TYPE:-Debug}" \
        -DCMAKE_OSX_ARCHITECTURES="$arch_target" \
        -DCMAKE_PREFIX_PATH="$prefixes" \
        -DCMAKE_INSTALL_PREFIX="$install_dir"
    cmake --build "$build_dir" --parallel "$(sysctl -n hw.logicalcpu)"
    cmake --install "$build_dir"

    # Check that the installed executable resolves its resources before launch.
    "$install_dir/bin/tsc" --print-paths
    lipo -verify_arch "$arch_target" "$install_dir/bin/tsc"
    bash "$repo_dir/.github/scripts/package-macos.sh" "$install_dir" "$build_dir" "$release_dir"
    printf 'Run TSC with: %q\n' "$install_dir/bin/tsc"
) 2>&1 | tee "$log_dir/build.log"
