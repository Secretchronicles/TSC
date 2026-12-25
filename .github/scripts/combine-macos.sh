#!/bin/bash
# Both native builds and recovery stage writable app bundles here.
set -euo pipefail
VERSION="${1:?version required}"
mkdir -p dist
app=universal/TSC.app
intel_app=intel/TSC.app

shopt -s nullglob
combine_slices() {
  local arm_file="$1" intel_file="$2"
  lipo -create "$arm_file" "$intel_file" -output "$arm_file.fat"
  chmod +x "$arm_file.fat"
  mv "$arm_file.fat" "$arm_file"
  lipo "$arm_file" -verify_arch arm64
  lipo "$arm_file" -verify_arch x86_64
}

combine_slices "$app/Contents/MacOS/tsc" "$intel_app/Contents/MacOS/tsc"
# Both executables already use bundle-relative paths. Only libraries
# with the same filename need to be merged into a universal binary.
for library in "$intel_app"/Contents/Frameworks/*.dylib; do
  arm_library="$app/Contents/Frameworks/${library##*/}"
  if [[ -f "$arm_library" ]]; then
    combine_slices "$arm_library" "$library"
  else
    cp "$library" "$arm_library"
  fi
done

plist="$app/Contents/Info.plist"
arm_minimum="$(plutil -extract LSMinimumSystemVersion raw "$plist")"
intel_minimum="$(plutil -extract LSMinimumSystemVersion raw "$intel_app/Contents/Info.plist")"
# The global minimum is the earliest supported release. Launch Services
# applies the individual version requirements when choosing a slice.
minimum="$(printf '%s\n' "$arm_minimum" "$intel_minimum" |
  sort -t . -k1,1n -k2,2n -k3,3n | sed -n '1p')"
plutil -replace LSMinimumSystemVersion -string "$minimum" "$plist"
plutil -insert LSMinimumSystemVersionByArchitecture -xml '<dict/>' "$plist"
plutil -insert LSMinimumSystemVersionByArchitecture.arm64 -string "$arm_minimum" "$plist"
plutil -insert LSMinimumSystemVersionByArchitecture.x86_64 -string "$intel_minimum" "$plist"
bash .github/scripts/make-macos-dmg.sh "$app" \
  "dist/TSC-$VERSION-macos-universal.dmg" "TSC $VERSION"
