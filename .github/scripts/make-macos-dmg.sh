#!/bin/bash
# Sign a prepared TSC.app, and create its disk image and checksums.
set -euo pipefail
shopt -s nullglob

app="$1"
output="$2"
volume="$3"
image_dir="$(dirname "$app")"
stage="$(dirname "$output")"
dmg="$(basename "$output")"
frameworks="$app/Contents/Frameworks"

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
ln -s /Applications "$image_dir/Applications"
# Some macOS 15 versions have the subcommand but lack the volume-name option.
diskutil_help=$(diskutil image create from --help 2>&1 || true)
if [[ "$diskutil_help" == *--volumeName* ]]; then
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
    # Match the checksum manifest format of the other release assets.
    digest="$(md5 -q "$dmg")"
    printf '%s  %s\n' "$digest" "$dmg" > "$dmg.md5sum"
    shasum -a 256 "$dmg" > "$dmg.sha256sum"
)
