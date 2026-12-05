#!/bin/bash

# Build and install TSC on macOS, then package the release in tsc/build.
# TSC_MAC_SIGN_IDENTITY selects a codesign identity from the macOS keychain.
set -euo pipefail

repo_dir="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
source_dir="$repo_dir/tsc"
# Keep build tools and packaging scratch files on the workspace filesystem.
if [[ -z "${TSC_MAC_TMPDIR:-}" && "$repo_dir" == */.tools/Secretchronicles/TSC ]]; then
    TSC_MAC_TMPDIR="$repo_dir/../../tmp"
fi
export TMPDIR="${TSC_MAC_TMPDIR:-$repo_dir/tsc/build/tmp}"
mkdir -p "$TMPDIR"
TMPDIR="$(cd "$TMPDIR" && pwd)"
build_dir="$source_dir/build"
install_dir="$source_dir/tsc"
log_dir="$build_dir/log/$(date '+%Y-%m-%d_%H-%M-%S')"
mkdir -p "$build_dir/log"
mkdir "$log_dir"

(
    echo "Build log: $log_dir/build.log"
    if [[ "$(uname -s)" != Darwin ]]; then
        echo "This script requires macOS." >&2
        exit 1
    fi
    if ! xcrun --find clang++ >/dev/null; then
        echo "Install the Xcode Command Line Tools with xcode-select --install." >&2
        exit 1
    fi

    brew_bin="$(command -v brew || true)"
    if [[ -z "$brew_bin" && -x /opt/homebrew/bin/brew ]]; then
        brew_bin=/opt/homebrew/bin/brew
    fi
    if [[ -z "$brew_bin" ]]; then
        echo "Install Homebrew from https://brew.sh/ first." >&2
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
    export PKG_CONFIG_PATH="$pkg_config_path${PKG_CONFIG_PATH:+:$PKG_CONFIG_PATH}"
    export PATH="$("$brew_bin" --prefix bison)/bin:$("$brew_bin" --prefix ruby)/bin:$PATH"

    echo "Building TSC for macOS $(sw_vers -productVersion) ($(uname -m))"
    git -C "$repo_dir" submodule update --init --recursive -- cegui mruby/mruby pod-parser

    # Match build-tsc.sh's generator for this shared build directory.
    cmake --fresh -S "$source_dir" -B "$build_dir" -G 'Unix Makefiles' \
        -DCMAKE_BUILD_TYPE="${TSC_MAC_BUILD_TYPE:-Debug}" \
        -DCMAKE_OSX_ARCHITECTURES="$(uname -m)" \
        -DCMAKE_PREFIX_PATH="$prefixes" \
        -DCMAKE_INSTALL_PREFIX="$install_dir"
    cmake --build "$build_dir" --parallel "$(sysctl -n hw.logicalcpu)"
    cmake --install "$build_dir"

    # Check that the installed executable resolves its resources before launch.
    "$install_dir/bin/tsc" --print-paths
    bash "$repo_dir/.github/scripts/package-macos.sh" "$install_dir" "$build_dir"
    printf 'Run TSC with: cd %q && ./run-mac-tsc.sh\n' "$repo_dir"
) 2>&1 | tee "$log_dir/build.log"
