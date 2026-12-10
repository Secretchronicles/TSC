#!/bin/bash
# Package the local macOS install as a relocatable app, ZIP and release disk image.
set -euo pipefail
shopt -s nullglob

install_dir="$1"
build_dir="$2"
output_dir="${3:-$build_dir}"
repo_dir="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
binary="$install_dir/bin/tsc"
config="$build_dir/config.hpp"
version="$(awk '/^#define TSC_VERSION_MAJOR / {major=$3}
               /^#define TSC_VERSION_MINOR / {minor=$3}
               /^#define TSC_VERSION_PATCH / {patch=$3}
               END {print major "." minor "." patch}' "$config")"
postfix="$(awk -F '"' '/^#define TSC_VERSION_POSTFIX / {print $2}' "$config")"
release_version="${version}${postfix:+-$postfix}"
expected_version="${TSC_MAC_RELEASE_VERSION:-}"
if [[ -n "$expected_version" && "$release_version" != "$expected_version" ]]; then
    printf 'Built TSC version %s does not match release version %s.\n' "$release_version" "$expected_version" >&2
    exit 1
fi
mkdir -p -- "$output_dir"
arch="$(lipo -archs "$binary")"
case "$arch" in
    arm64|x86_64) ;;
    *) printf 'Expected a single macOS architecture, got %s\n' "$arch" >&2; exit 1 ;;
esac

# The local build script sets TMPDIR to the workspace scratch directory.
stage="$(mktemp -d "${TMPDIR%/}/tsc-mac-package.XXXXXX")"
trap 'rm -rf "$stage"' EXIT
image_dir="$stage/image"
app="$image_dir/TSC.app"
contents="$app/Contents"
frameworks="$contents/Frameworks"
mkdir -p "$contents/MacOS" "$contents/Resources/share" "$frameworks" "$stage/sources"
ditto "$install_dir/share/tsc" "$contents/Resources/share/tsc"
cp "$repo_dir/COPYING" "$contents/Resources/COPYING"
cp "$binary" "$contents/MacOS/tsc"

# The 128px PNG is the largest TSC app icon in the repository. Retain the
# hand-drawn small sizes and scale the larger Finder sizes from that source.
icons="$repo_dir/tsc/extras/icons"
iconset="$stage/TSC.iconset"
mkdir "$iconset"
for points in 16 32 128 256 512; do
    for scale in 1 2; do
        pixels=$((points * scale))
        suffix=""
        if [[ "$scale" == 2 ]]; then suffix="@2x"; fi
        original="$icons/tsc_icon_$pixels.png"
        target="$iconset/icon_${points}x${points}$suffix.png"
        if [[ -f "$original" ]]; then
            cp "$original" "$target"
        else
            sips -z "$pixels" "$pixels" "$icons/tsc_icon_128.png" --out "$target" >/dev/null
        fi
    done
done
iconutil -c icns -o "$contents/Resources/TSC.icns" "$iconset"

library_paths() {
    otool -arch "$arch" -l "$1" | awk '$1 == "cmd" {rpath = ($2 == "LC_RPATH")}
        rpath && $1 == "path" {sub(/^[[:space:]]*path /, ""); sub(/ \(offset [0-9]+\)$/, ""); print}'
}

minimum_os() {
    # Read every line so the tool does not fail on a closed pipe with many load commands.
    otool -arch "$arch" -l "$1" | awk '
        $1 == "cmd" {legacy = ($2 == "LC_VERSION_MIN_MACOSX")}
        !minimum && ($1 == "minos" || (legacy && $1 == "version")) {minimum = $2}
        END {if (!minimum) exit 1; print minimum}'
}

resolve_dependency() {
    local dependency="$1" source="$2" rpaths="$3" directory candidate
    case "$dependency" in
        /*) candidate="$dependency" ;;
        @loader_path/*) candidate="$(dirname "$source")/${dependency#@loader_path/}" ;;
        @executable_path/*) candidate="$(dirname "$binary")/${dependency#@executable_path/}" ;;
        @rpath/*)
            while IFS= read -r directory; do
                [[ -n "$directory" ]] || continue
                candidate="$directory/${dependency#@rpath/}"
                if [[ -f "$candidate" ]] && lipo "$candidate" -verify_arch "$arch" 2>/dev/null; then
                    realpath "$candidate"
                    return
                fi
            done <<< "$rpaths"
            # Some Homebrew libraries refer to another library beside them.
            candidate="$(dirname "$source")/${dependency#@rpath/}" ;;
        *) candidate="" ;;
    esac
    if [[ ! -f "$candidate" ]] || ! lipo "$candidate" -verify_arch "$arch" 2>/dev/null; then
        printf 'Cannot resolve %s for %s required by %s\n' "$dependency" "$arch" "$source" >&2
        return 1
    fi
    realpath "$candidate"
}

bundle_dependencies() {
    local source="$1" target="$2" location="$3"
    local dependency resolved name existing paths
    local install_id directory rpaths=""
    # dyld searches the loading library's paths before the paths of its loaders.
    while IFS= read -r directory; do
        directory="${directory/#@loader_path/$(dirname "$source")}"
        directory="${directory/#@executable_path/$(dirname "$binary")}"
        rpaths="${rpaths:+$rpaths$'\n'}$directory"
    done < <(library_paths "$source")
    if [[ -n "${4:-}" ]]; then
        rpaths="${rpaths:+$rpaths$'\n'}$4"
    fi

    install_id="$(otool -arch "$arch" -D "$source" | sed -n '2p')"
    chmod u+w "$target"

    # Read the original load commands. The first entry in otool -L for a
    # dylib is its own ID, not a dependency.
    paths="$(otool -arch "$arch" -L "$source" | sed -n '2,$s/^[[:space:]]*\(.*\) (compatibility version .*$/\1/p')"
    while IFS= read -r dependency; do
        [[ -n "$dependency" && "$dependency" != "$install_id" ]] || continue
        case "$dependency" in /usr/lib/*|/System/Library/*) continue ;; esac
        resolved="$(resolve_dependency "$dependency" "$source" "$rpaths")"
        name="${resolved##*/}"
        if [[ -f "$stage/sources/$name" ]]; then
            existing="$(cat "$stage/sources/$name")"
            if [[ "$existing" != "$resolved" ]]; then
                printf 'Conflicting dylib paths for %s: %s and %s\n' "$name" "$existing" "$resolved" >&2
                return 1
            fi
        else
            printf '%s\n' "$resolved" > "$stage/sources/$name"
            # Keep only the executable's slice so load commands and deployment
            # targets from another architecture cannot affect this package.
            if [[ "$(lipo -archs "$resolved")" == "$arch" ]]; then
                cp "$resolved" "$frameworks/$name"
            else
                lipo -thin "$arch" "$resolved" -output "$frameworks/$name"
            fi
            bundle_dependencies "$resolved" "$frameworks/$name" '@loader_path' "$rpaths"
            install_name_tool -id "@rpath/$name" "$frameworks/$name"
        fi
        install_name_tool -change "$dependency" "$location/$name" "$target"
    done <<< "$paths"

    # All bundled references now address their loader directly.
    while IFS= read -r paths; do
        [[ -z "$paths" ]] || install_name_tool -delete_rpath "$paths" "$target"
    done < <(library_paths "$source")
}

echo "Bundling macOS libraries for $arch"
bundle_dependencies "$binary" "$contents/MacOS/tsc" '@loader_path/../Frameworks'

# Advertise the newest deployment target among the executable and its libraries.
min_os="$(
    for object in "$contents/MacOS/tsc" "$frameworks/"*.dylib; do
        if ! minimum_os "$object"; then
            printf 'Cannot determine minimum macOS version for %s\n' "$object" >&2
            exit 1
        fi
    done |
        sort -t . -k1,1n -k2,2n -k3,3n | tail -1
)"
cat > "$contents/Info.plist" <<PLIST
<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd">
<plist version="1.0">
<dict>
  <key>CFBundleName</key><string>TSC</string>
  <key>CFBundleDisplayName</key><string>The Secret Chronicles of Dr. M.</string>
  <key>CFBundleIdentifier</key><string>org.secretchronicles.TSC</string>
  <key>CFBundleVersion</key><string>$version</string>
  <key>CFBundleShortVersionString</key><string>$version</string>
  <key>CFBundleIconFile</key><string>TSC.icns</string>
  <key>CFBundleExecutable</key><string>tsc</string>
  <key>CFBundlePackageType</key><string>APPL</string>
  <key>LSMinimumSystemVersion</key><string>$min_os</string>
  <key>NSHighResolutionCapable</key><true/>
</dict>
</plist>
PLIST
plutil -lint "$contents/Info.plist"

name="${TSC_MAC_RELEASE_NAME:-TSC-$release_version-macos${min_os%%.*}-$arch}"
zip="${TSC_MAC_RELEASE_NAME:-TSC-$release_version-macos${min_os}-$arch}.zip"
dmg="$name.dmg"
bash "$repo_dir/.github/scripts/make-macos-dmg.sh" "$app" "$stage/$dmg" "TSC $release_version"
(
    unset TSC_DATA_DIR APPDIR DYLD_LIBRARY_PATH DYLD_FALLBACK_LIBRARY_PATH
    cd "$stage"
    "$contents/MacOS/tsc" --print-paths
)

ditto -c -k --keepParent "$app" "$stage/$zip"

mv -f "$stage/$zip" "$stage/$dmg" "$stage/$dmg.md5sum" \
    "$stage/$dmg.sha256sum" "$output_dir/"
echo "macOS release disk image: $output_dir/$dmg"
echo "macOS release archive: $output_dir/$zip"
