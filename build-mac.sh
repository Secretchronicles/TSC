#!/bin/bash

# Build and install TSC on macOS, then package the release in tsc/build.
# Set TSC_MAC_ARCH to bypass the architecture menu.
# TSC_MAC_BUILD_TYPE overrides Release, for example with Debug.
# TSC_MAC_SIGN_IDENTITY selects a codesign identity from the macOS keychain.
set -euo pipefail

repo_dir="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
source_dir="$repo_dir/tsc"
if [[ "$(uname -s)" != Darwin ]]; then
    echo "This script requires macOS." >&2
    exit 1
fi

intel_brew_compiler() {
    /usr/bin/env -u DEVELOPER_DIR /usr/bin/arch -x86_64 /usr/bin/xcrun --find clang++ >/dev/null 2>&1
}

source "$repo_dir/mac-architecture.sh"
choose_mac_architecture Build
host_arch="$(uname -m)"
apple_silicon="$(/usr/sbin/sysctl -n hw.optional.arm64 2>/dev/null || true)"
arch_target="${TSC_MAC_ARCH:-$host_arch}"
if [[ -z "${TSC_MAC_ARCH:-}" && "$apple_silicon" == 1 ]]; then
    arch_target=both
fi
case "$arch_target" in
    amd64) arch_target=x86_64 ;;
    x86_64|arm64|both) ;;
    *) echo "Unsupported macOS architecture: $arch_target (use arm64, amd64 or both)." >&2; exit 1 ;;
esac
rosetta_available=true
if [[ "$apple_silicon" == 1 && ( "$arch_target" == both || "$arch_target" == x86_64 ) ]]; then
    if ! /usr/bin/arch -x86_64 /usr/bin/true 2>/dev/null; then
        echo "Installing Rosetta 2 for the Intel build."
        /usr/sbin/softwareupdate --install-rosetta || echo "Rosetta 2 installation failed." >&2
    fi
    if ! /usr/bin/arch -x86_64 /usr/bin/true 2>/dev/null; then
        echo "Rosetta 2 did not enable x86_64 programs." >&2
        if [[ "$arch_target" == x86_64 ]]; then
            exit 1
        fi
        rosetta_available=false
    fi
    # Homebrew clears DEVELOPER_DIR when building dependencies. Verify
    # full Xcode under Rosetta before changing the system selection.
    if [[ "$rosetta_available" == true ]] && ! intel_brew_compiler; then
        xcode_dir=/Applications/Xcode.app/Contents/Developer
        if [[ -z "${GITHUB_ACTIONS:-}" ]] &&
           DEVELOPER_DIR="$xcode_dir" /usr/bin/arch -x86_64 /usr/bin/xcrun --find clang++ >/dev/null 2>&1; then
            echo "Selecting full Xcode system-wide for Intel Homebrew (sudo may ask for your password)."
            if /usr/bin/sudo /usr/bin/xcode-select --switch "$xcode_dir" && intel_brew_compiler; then
                unset DEVELOPER_DIR
                echo "Verified Intel clang++ under Rosetta."
            else
                echo "Could not activate Intel-compatible Xcode tools." >&2
                exit 1
            fi
        elif [[ -z "${TSC_MAC_ARCH:-}" ]]; then
            echo "Intel tools unavailable. Building arm64 only." >&2
            arch_target=arm64
        fi
    fi
fi
if [[ "$arch_target" == both ]]; then
    if [[ "$apple_silicon" != 1 ]]; then
        echo "Building both macOS architectures on one host requires Apple Silicon." >&2
        exit 1
    fi
    # Attempt each independent release and report any failure after both builds.
    failed=0
    for target in arm64 x86_64; do
        if [[ "$target" == x86_64 && "$rosetta_available" == false ]]; then
            echo "Skipping the Intel build because Rosetta 2 is unavailable." >&2
            failed=1
            continue
        fi
        if ! TSC_MAC_ARCH="$target" \
            TSC_MAC_RELEASE_NAME="${TSC_MAC_RELEASE_NAME:+$TSC_MAC_RELEASE_NAME-$target}" \
            /usr/bin/arch "-$target" /bin/bash "$repo_dir/build-mac.sh" "$@"; then
            echo "TSC build failed for $target." >&2
            failed=1
        fi
    done
    exit "$failed"
fi
if [[ "$host_arch" != "$arch_target" ]]; then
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
if [[ "$arch_target" == x86_64 && "$apple_silicon" == 1 ]]; then
    build_dir="$release_dir/x86_64"
    install_dir="$build_dir/install"
fi
log_dir="$build_dir/log/$(date '+%Y-%m-%d_%H-%M-%S')"
mkdir -p "$build_dir/log"
mkdir "$log_dir"

(
    echo "Build log: $log_dir/build.log"
    # On Apple Silicon the standalone tools can be ARM-only. Use full Xcode
    # for the translated build when its xcrun is the one that supports Intel.
    if [[ "$arch_target" == x86_64 && "$apple_silicon" == 1 && -z "${DEVELOPER_DIR:-}" ]] &&
       ! xcrun --find clang++ >/dev/null 2>&1 &&
       [[ -d /Applications/Xcode.app/Contents/Developer ]]; then
        export DEVELOPER_DIR=/Applications/Xcode.app/Contents/Developer
    fi
    if ! xcrun --find clang++ >/dev/null; then
        echo "Install Xcode or Command Line Tools that support $arch_target, and set DEVELOPER_DIR if needed." >&2
        exit 1
    fi

    if [[ "$arch_target" == x86_64 ]]; then
        brew_bin=/usr/local/bin/brew
        ignored_prefixes="/opt/homebrew;/opt/local"
    else
        brew_bin=/opt/homebrew/bin/brew
        ignored_prefixes="/usr/local;/opt/local"
    fi
    if [[ ! -x "$brew_bin" ]]; then
        echo "Installing Homebrew for $arch_target at $brew_bin."
        (
            installer="$(mktemp "$TMPDIR/tsc-homebrew.XXXXXX")"
            trap 'rm -f "$installer"' EXIT
            installer_ref=HEAD
            if [[ "$arch_target" == x86_64 ]]; then
                # Last revision before Homebrew/install removed Intel macOS.
                installer_ref=df3c2556141c012eaba0453ede7a1bd4f05b824c
            fi
            curl -fsSL "https://raw.githubusercontent.com/Homebrew/install/$installer_ref/install.sh" -o "$installer"
            /bin/bash "$installer"
        )
        test -x "$brew_bin"
    fi

    # CEGUI and mruby are built from the submodules. libxml++@2 supplies
    # the libxml++-2.6 API used by TSC, while unversioned libxml++ is 5.x.
    formulas=(sfml libxml++@2 boost glew glm freetype expat libpng gettext openssl)
    # mruby needs only a host interpreter with Rake. On Intel runners,
    # building Homebrew Ruby also builds LLVM and Rust from source.
    tools=(cmake pkgconf bison gperf)
    ruby_exe="$(command -v ruby || true)"
    if [[ ! -x "$ruby_exe" ]] || ! "$ruby_exe" -rrubygems -e \
        "exit File.file?(Gem.bin_path('rake', 'rake'))" >/dev/null 2>&1; then
        ruby_exe=""
        tools+=(ruby)
    fi
    tool_brew_bin="$brew_bin"
    # These tools run on the build host and are never linked into the game.
    # Reuse an existing native toolchain for translated Intel builds.
    if [[ "$arch_target" == x86_64 && "$apple_silicon" == 1 ]]; then
        native_brew=/opt/homebrew/bin/brew
        native_tools=true
        for tool in "${tools[@]}"; do
            if [[ ! -x "/opt/homebrew/opt/$tool/bin/$tool" ]]; then
                native_tools=false
                break
            fi
        done
        if [[ "$native_tools" == true && -x "$native_brew" ]]; then
            tool_brew_bin="$native_brew"
            echo "Using native arm64 build tools; game libraries will still be x86_64."
        fi
    fi

    missing=()
    if [[ "$tool_brew_bin" == "$brew_bin" ]]; then
        formulas+=("${tools[@]}")
    fi
    for formula in "${formulas[@]}"; do
        if ! "$brew_bin" list --formula "$formula" >/dev/null 2>&1; then
            missing+=("$formula")
        fi
    done
    if (( ${#missing[@]} )) && [[ "$arch_target" == x86_64 && "$apple_silicon" == 1 ]] &&
       ! intel_brew_compiler; then
        echo "Intel Homebrew needs x86_64 developer tools selected system-wide with xcode-select." >&2
        echo "DEVELOPER_DIR alone does not apply to Homebrew dependency builds." >&2
        exit 1
    fi
    if (( ${#missing[@]} )); then
        # Intel hosted images have python.org links in /usr/local/bin.
        # Install Python directly so only it can replace conflicting links
        # before libxml++@2 pulls it in through Meson.
        if [[ "$arch_target" == x86_64 && "${RUNNER_ENVIRONMENT:-}" == github-hosted ]]; then
            "$brew_bin" install --formula --overwrite python
        fi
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
    # pkgconf must not search a caller-supplied path for the other CPU.
    export PKG_CONFIG_PATH="$pkg_config_path"
    export PKG_CONFIG_LIBDIR="$pkg_config_path:$brew_prefix/lib/pkgconfig:$brew_prefix/share/pkgconfig"
    cmake_bin="$("$tool_brew_bin" --prefix cmake)/bin/cmake"
    export PKG_CONFIG="$("$tool_brew_bin" --prefix pkgconf)/bin/pkgconf"
    bison_bin="$("$tool_brew_bin" --prefix bison)/bin"
    gperf_bin="$("$tool_brew_bin" --prefix gperf)/bin"
    if [[ -z "$ruby_exe" ]]; then
        ruby_exe="$("$tool_brew_bin" --prefix ruby)/bin/ruby"
    fi
    export PATH="$bison_bin:$gperf_bin:$(dirname "$ruby_exe"):$PATH"

    echo "Building TSC for macOS $(sw_vers -productVersion) ($(uname -m))"
    git -C "$repo_dir" submodule update --init --recursive -- cegui mruby/mruby pod-parser

    # Match build-tsc.sh's generator for this shared build directory.
    "$cmake_bin" --fresh -S "$source_dir" -B "$build_dir" -G 'Unix Makefiles' \
        -DCMAKE_BUILD_TYPE="${TSC_MAC_BUILD_TYPE:-Release}" \
        -DTSC_RELEASE_VERSION="${TSC_MAC_RELEASE_VERSION:-}" \
        -DCMAKE_OSX_ARCHITECTURES="$arch_target" \
        -DBISON_EXECUTABLE="$bison_bin/bison" \
        -DGPERF="$gperf_bin/gperf" \
        -DRuby_EXECUTABLE="$ruby_exe" \
        -DPKG_CONFIG_EXECUTABLE="$PKG_CONFIG" \
        -DCMAKE_PREFIX_PATH="$prefixes" \
        -DCMAKE_IGNORE_PREFIX_PATH="$ignored_prefixes" \
        -DCMAKE_INSTALL_PREFIX="$install_dir"
    "$cmake_bin" --build "$build_dir" --parallel "$(sysctl -n hw.logicalcpu)"
    # Stage a clean install so files left by earlier builds cannot ship.
    package_install_dir="$(mktemp -d "$TMPDIR/tsc-mac-install.XXXXXX")"
    trap 'rm -rf -- "$package_install_dir"' EXIT
    "$cmake_bin" --install "$build_dir" --prefix "$package_install_dir"

    # Keep the normal local install and its CMake install manifest.
    "$cmake_bin" --install "$build_dir"
    "$install_dir/bin/tsc" --print-paths
    lipo "$package_install_dir/bin/tsc" -verify_arch "$arch_target"
    bash "$repo_dir/.github/scripts/package-macos.sh" "$package_install_dir" "$build_dir" "$release_dir"
    printf 'Run TSC with: %q\n' "$install_dir/bin/tsc"
) 2>&1 | tee "$log_dir/build.log"
