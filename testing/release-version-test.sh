#!/usr/bin/env bash
# Exercise the release planner without contacting GitHub or publishing anything.
set -euo pipefail
root="$(cd "$(dirname "$0")/.." && pwd)"
scratch="$(mktemp -d "${TMPDIR:?}/tsc-versions.XXXXXX")"
trap 'rm -rf "$scratch"' EXIT
cd "$scratch"
mkdir -p .github bin
ln -s "$root/.github/scripts" .github/scripts
export PATH="$scratch/bin:$PATH" GITHUB_OUTPUT="$scratch/output" GITHUB_STEP_SUMMARY="$scratch/summary"
cat > bin/gh <<'SH'
#!/bin/bash
case "$1 $2" in
    'release list') echo v9.8.7-beta6 ;;
    'release view') test "$3" = v9.8.7-beta6 || exit 1; cat assets ;;
    'release upload')
        test "$3 $4 $5" = "--clobber -- v9.8.7-beta6" || exit 98
        shift 5
        cp "$@" release/
        ;;
    *) exit 99 ;;
esac
SH
chmod +x bin/gh
# Two independent jobs can both observe a missing release before creation.
# A failed create is recoverable only when the release now exists.
(
    mkdir -p mock/scripts
    cp .github/scripts/ensure-release.sh mock/scripts/
    printf '#!/bin/bash\nexit 1\n' > mock/scripts/changelog-notes.sh
    cat > bin/gh-race <<'SH'
#!/bin/bash
case "$1 $2" in
    'release view') test -e created ;;
    'release create')
        if [[ "$RACE" == yes ]]; then touch created; fi
        exit 1 ;;
    *) exit 99 ;;
esac
SH
    mkdir race-bin
    chmod +x bin/gh-race
    mv bin/gh-race race-bin/gh
    export PATH="$scratch/race-bin:$PATH" RUNNER_TEMP="$scratch"
    if RACE=no bash mock/scripts/ensure-release.sh v1.0.0; then exit 1; fi
    RACE=yes bash mock/scripts/ensure-release.sh v1.0.0
)
printf '* Version 1.0.0.\n' > CHANGELOG
test "$(bash .github/scripts/release-version.sh)" = 1.0.0
test "$(bash .github/scripts/release-version.sh v9.8.7-beta6)" = 9.8.7-beta6
if bash .github/scripts/release-version.sh 'v1.0.0;exit'; then exit 1; fi
cat > check.cmake <<'CMAKE'
set(TSC_VERSION_POSTFIX "dev")
include("${ROOT}/tsc/cmake/ReleaseVersion.cmake")
if(NOT "${TSC_VERSION_MAJOR}.${TSC_VERSION_MINOR}.${TSC_VERSION_PATCH}" STREQUAL "9.8.7"
   OR NOT "${TSC_VERSION_POSTFIX}" STREQUAL "${EXPECTED}")
  message(FATAL_ERROR "Wrong compiled release version")
endif()
CMAKE
cmake -DROOT="$root" -DTSC_RELEASE_VERSION=9.8.7-beta6 -DEXPECTED=beta6 -P check.cmake
cmake -DROOT="$root" -DTSC_RELEASE_VERSION=9.8.7 -DEXPECTED= -P check.cmake
for kind in Deb AppImage Flatpak Mac Windows; do
    file="$root/.github/workflows/$kind.yml"
    grep -Fq 'release-version.sh "$IN_TAG"' "$file"
    grep -Fq "uses: ./.github/workflows/$kind.yml" "$root/.github/workflows/release-all.yml"
done
sed -n '/^      - id: plan$/,/^      - name: Prepare the release/p' "$root/.github/workflows/release-all-missing.yml" |
    sed '1,/^        run: |$/d;$d;s/^          //' > plan.sh
bash .github/scripts/expected-assets.sh 9.8.7-beta6 |
    awk '{print $3; if ($4=="sums") {print $3 ".md5sum"; print $3 ".sha256sum"}}' > full
plan() {
    : > output
    IN_TAG="${1:-}" bash plan.sh >/dev/null
    grep -Fxq 'tag=v9.8.7-beta6' output
}
cp full assets
plan
grep -Fxq 'total=0' output
grep -Fxq 'reuse_pair=false' output
grep -vF 'macos26-arm64.dmg.sha256sum' full > assets
plan 9.8.7-beta6
grep -Fxq 'total=1' output
grep -Fxq 'mac=["26-arm64"]' output
grep -vE 'macos-universal.dmg$|win32.7z.md5sum$' full > assets
plan v9.8.7-beta6
grep -Fxq 'total=2' output
grep -Fxq 'mac=[]' output
grep -Fxq 'reuse_pair=true' output
grep -Fxq 'windows=["win32"]' output
grep -Fxq 'deb=[]' output
# beta6 lacks both macOS 26 and universal, with a complete published pair.
grep -Ev 'macos-universal|macos26' full > assets
plan
grep -Fxq 'mac=["26-arm64"]' output
grep -Fxq 'reuse_pair=true' output
# An incomplete native pair still needs the two build artifacts.
grep -Ev 'macos-universal|macos15-arm64.dmg.sha256sum' full > assets
plan
grep -Fxq 'mac=["15-arm64","15-x86_64"]' output
grep -Fxq 'reuse_pair=false' output

# Reject corrupted inputs before attempting a mount.
dmg=TSC-2.2.0-beta6-macos15-arm64.dmg
touch "$dmg"
echo wrong > "$dmg.sha256sum"
if bash .github/scripts/extract-macos-pair.sh 2.2.0-beta6 2> error; then exit 1; fi
grep -q 'SHA256 verification failed' error

mkdir dist release
for ext in deb AppImage flatpak exe 7z; do
    package="TSC-9.8.7-beta6-test.$ext"
    for suffix in '' .md5sum .sha256sum; do
        echo old > "release/$package$suffix"
        echo replacement > "dist/$package$suffix"
    done
    RELEASE_TAG=v9.8.7-beta6 bash .github/scripts/upload-release-packages.sh "dist/$package"
done
diff -r dist release

# A previous release may have identical filenames, including checksum files.
awk '{print $0 "\t" NR}' full > current
check=.github/scripts/check-release-replacements.sh
bash "$check" 9.8.7-beta6 1001,1002 < current
if bash "$check" 9.8.7-beta6 1,2 < current > failure; then exit 1; fi
grep -Fq 'did not replace TSC-9.8.7-beta6-resolute-amd64.deb.md5sum' failure
if grep -v 'macos-universal.dmg.sha256sum' current | bash "$check" 9.8.7-beta6 > failure; then exit 1; fi
echo 'Release version and package recovery checks passed.'
