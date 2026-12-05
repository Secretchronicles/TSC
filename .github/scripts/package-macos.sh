#!/bin/bash
# Package the local macOS install as a relocatable app, ZIP and release disk image.
set -euo pipefail

install_dir="$1"
build_dir="$2"
repo_dir="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
binary="$install_dir/bin/tsc"
config="$build_dir/config.hpp"
version="$(awk '/^#define TSC_VERSION_MAJOR / {major=$3}
               /^#define TSC_VERSION_MINOR / {minor=$3}
               /^#define TSC_VERSION_PATCH / {patch=$3}
               END {print major "." minor "." patch}' "$config")"
postfix="$(awk -F '"' '/^#define TSC_VERSION_POSTFIX / {print $2}' "$config")"
arch="$(lipo -archs "$binary")"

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

library_paths() {
    otool -l "$1" | awk '$1 == "cmd" {rpath = ($2 == "LC_RPATH")}
        rpath && $1 == "path" {sub(/^[[:space:]]*path /, ""); sub(/ \(offset [0-9]+\)$/, ""); print}'
}

minimum_os() {
    otool -l "$1" | awk '$1 == "minos" {print $2; exit}
       $1 == "cmd" && $2 == "LC_VERSION_MIN_MACOSX" {legacy=1}
       legacy && $1 == "version" {print $2; exit}'
}

resolve_dependency() {
    local dependency="$1" source="$2" directory candidate
    case "$dependency" in
        /*) candidate="$dependency" ;;
        @loader_path/*) candidate="$(dirname "$source")/${dependency#@loader_path/}" ;;
        @executable_path/*) candidate="$(dirname "$binary")/${dependency#@executable_path/}" ;;
        @rpath/*)
            # Homebrew's SFML install names are relative to its own lib directory.
            candidate="$(dirname "$source")/${dependency#@rpath/}"
            if [[ ! -f "$candidate" ]]; then
                while IFS= read -r directory; do
                    directory="${directory/#@loader_path/$(dirname "$source")}"
                    directory="${directory/#@executable_path/$(dirname "$binary")}"
                    candidate="$directory/${dependency#@rpath/}"
                    [[ ! -f "$candidate" ]] || break
                done < <(library_paths "$source")
            fi ;;
        *) candidate="" ;;
    esac
    if [[ ! -f "$candidate" ]]; then
        printf 'Cannot resolve %s required by %s\n' "$dependency" "$source" >&2
        return 1
    fi
    realpath "$candidate"
}

bundle_dependencies() {
    local source="$1" target="$2" location="$3"
    local dependency resolved name existing paths
    local install_id
    install_id="$(otool -D "$source" | sed -n '2p')"
    chmod u+w "$target"

    # Read the original load commands. The first entry in otool -L for a
    # dylib is its own ID, not a dependency.
    paths="$(otool -L "$source" | sed -n '2,$s/^[[:space:]]*\(.*\) (compatibility version .*$/\1/p')"
    while IFS= read -r dependency; do
        [[ -n "$dependency" && "$dependency" != "$install_id" ]] || continue
        case "$dependency" in /usr/lib/*|/System/Library/*) continue ;; esac
        resolved="$(resolve_dependency "$dependency" "$source")"
        name="${resolved##*/}"
        if [[ -f "$stage/sources/$name" ]]; then
            existing="$(cat "$stage/sources/$name")"
            if [[ "$existing" != "$resolved" ]]; then
                printf 'Conflicting dylib paths for %s: %s and %s\n' "$name" "$existing" "$resolved" >&2
                return 1
            fi
        else
            printf '%s\n' "$resolved" > "$stage/sources/$name"
            cp "$resolved" "$frameworks/$name"
            bundle_dependencies "$resolved" "$frameworks/$name" '@loader_path'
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
    for object in "$contents/MacOS/tsc" "$frameworks/"*.dylib; do minimum_os "$object"; done |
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
  <key>CFBundleExecutable</key><string>tsc</string>
  <key>CFBundlePackageType</key><string>APPL</string>
  <key>LSMinimumSystemVersion</key><string>$min_os</string>
  <key>NSHighResolutionCapable</key><true/>
</dict>
</plist>
PLIST
plutil -lint "$contents/Info.plist"

identity="${TSC_MAC_SIGN_IDENTITY:--}"
sign_options=()
if [[ "$identity" != '-' ]]; then
    sign_options=(--timestamp --options runtime)
fi
for library in "$frameworks/"*.dylib; do
    codesign --force --sign "$identity" ${sign_options[@]+"${sign_options[@]}"} "$library"
done
codesign --force --sign "$identity" ${sign_options[@]+"${sign_options[@]}"} "$app"
codesign --verify --deep --strict "$app"
(
    unset TSC_DATA_DIR APPDIR DYLD_LIBRARY_PATH DYLD_FALLBACK_LIBRARY_PATH
    cd "$stage"
    "$contents/MacOS/tsc" --print-paths
)

name="TSC-${version}${postfix:+-$postfix}-macos${min_os%%.*}-$arch"
zip="TSC-${version}${postfix:+-$postfix}-macos${min_os}-$arch.zip"
dmg="$name.dmg"
ditto -c -k --keepParent "$app" "$stage/$zip"

ln -s /Applications "$image_dir/Applications"
volume="TSC ${version}${postfix:+-$postfix}"
if diskutil image create from --help >/dev/null 2>&1; then
    diskutil image create from --volumeName "$volume" --format UDZO \
        "$image_dir" "$stage/$dmg"
else
    hdiutil create -volname "$volume" -srcfolder "$image_dir" \
        -format UDZO "$stage/$dmg"
fi
if [[ "$identity" != '-' ]]; then
    codesign --force --sign "$identity" --timestamp "$stage/$dmg"
    codesign --verify "$stage/$dmg"
fi
hdiutil verify "$stage/$dmg"
(
    cd "$stage"
    md5 -r "$dmg" > "$dmg.md5sum"
    shasum -a 256 "$dmg" > "$dmg.sha256sum"
)

mv -f "$stage/$zip" "$stage/$dmg" "$stage/$dmg.md5sum" \
    "$stage/$dmg.sha256sum" "$build_dir/"
echo "macOS release disk image: $build_dir/$dmg"
echo "macOS release archive: $build_dir/$zip"
