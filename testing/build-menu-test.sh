#!/usr/bin/env bash
# Exercise the launcher without starting or cancelling a live build.
set -euo pipefail

root="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
scratch_root="${TMPDIR:-$root/tsc/testing/build-tests}"
mkdir -p "$scratch_root"
scratch="$(mktemp -d "$scratch_root/tsc-build-menu.XXXXXX")"
trap 'rm -rf "$scratch"' EXIT
mkdir "$scratch/bin"
export PATH="$scratch/bin:$PATH" GH_CALLS="$scratch/calls"

cat > "$scratch/bin/gh" <<'STUB'
#!/usr/bin/env bash
set -eu
printf '%s\n' "$*" >> "$GH_CALLS"
case "$1 $2" in
    'release list')
        [ "${SCENARIO:-}" = no-release ] || echo v2.9.0-beta1
        ;;
    'workflow run'|'run list') ;;
    'api --hostname')
        case "$*" in
            *'--method GET --paginate repos/Secretchronicles/TSC/actions/runs -f status=queued '*)
                [ "${SCENARIO:-}" != lookup-error ] || exit 3
                if [ "${SCENARIO:-}" != empty ]; then
                    printf '11\t.github/workflows/release-all-missing.yml\n60\t.github/workflows/codeql.yml\n'
                fi
                ;;
            *'--method GET --paginate repos/Secretchronicles/TSC/actions/runs -f status=in_progress '*)
                if [ "${SCENARIO:-}" != empty ]; then
                    printf '11\t.github/workflows/release-all-missing.yml\n22\t.github/workflows/Windows.yml\n'
                fi
                ;;
            *'--method GET --paginate repos/Secretchronicles/TSC/actions/runs -f status='*) ;;
            *'--method POST repos/Secretchronicles/TSC/actions/runs/11/cancel')
                [ "${SCENARIO:-}" != cancel-error ]
                ;;
            *'--method POST repos/Secretchronicles/TSC/actions/runs/22/cancel') ;;
            *'--method GET repos/Secretchronicles/TSC/actions/runs/'*' --jq .status')
                if [ "${SCENARIO:-}" = cancel-error ] && [ "$6" = repos/Secretchronicles/TSC/actions/runs/11 ]; then
                    echo in_progress
                elif [ "${SCENARIO:-}" = delayed ] && [ ! -e "$GH_CALLS.waited" ]; then
                    echo in_progress
                else
                    echo completed
                fi
                ;;
            *) exit 99 ;;
        esac
        ;;
    *) exit 99 ;;
esac
STUB
chmod +x "$scratch/bin/gh"

launcher="$root/build.sh"
cd "$scratch"
bash "$launcher" --list > list
grep -q 'build-tsc' list
grep -q 'release-all-missing' list
grep -q 'stop-builds' list
grep -Fq '"%TSC_BASH%" "%~dp0build.sh" %*' "$root/build.bat"

for file in "$root"/*.sh "$root"/*.bat; do
    case "${file##*/}" in build.sh|build.bat) ;; *) exit 1 ;; esac
done
printf '2\n0\n1\n0\n3\n0\n0\n' | bash "$launcher" > menu
grep -q 'Run TSC for macOS' menu
grep -q 'Run the standalone tests' menu
printf '0\n' | bash "$launcher" > main-menu
grep '^  [1-9])' main-menu > topics
printf '  1) Linux\n  2) macOS\n  3) Tests\n  4) Releases\n' | diff - topics
printf '4\n0\n0\n' | bash "$launcher" > releases
grep -q 'Build Windows installers' releases
grep -q 'List recent workflow runs' releases
grep -q 'Release All Missing' releases
grep -q 'Install Flatpak build dependencies' menu
printf '2\n2\nq\n' | bash "$launcher" | grep 'Run TSC for macOS' >/dev/null
printf '0\n' | bash "$launcher" --menu "Hosted packages" > menu
grep -q 'Build Windows installers' menu
if grep -q 'Release All' menu; then exit 1; fi
if printf '5\n99\n' | bash "$launcher" >/dev/null; then exit 1; fi

# Exercise actual menu choices against isolated settings and save files.
(
    export HOME="$scratch/player home"
    unset XDG_CONFIG_HOME
    printf '#!/bin/sh\necho "$TSC_TEST_OS"\n' > "$scratch/bin/uname"
    printf '#!/bin/sh\necho pager\ncat "$1"\n' > "$scratch/bin/more"
    chmod +x "$scratch/bin/uname" "$scratch/bin/more"
    check_config() {
        local file="$1" section="$2" number="$3"
        mkdir -p "${file%/*}"
        echo settings > "$file"
        echo game > "${file%/*}/keep.tscsav"
        printf '%s\n%s\n%s\nn\n' "$section" "$((number - 1))" "$number" | bash "$launcher" > config-menu
        test "$(grep -Fc "View TSC config file at $file" config-menu)" -eq 2
        grep -Fq 'pager' config-menu
        grep -Fxq settings config-menu
        grep -Fq 'Delete this file?' config-menu
        grep -Fq "Delete TSC config file at $file" config-menu
        grep -Fxq settings "$file"
        printf '%s\n%s\ny\n' "$section" "$number" | bash "$launcher" > config-menu
        test ! -e "$file"
        grep -Fxq game "${file%/*}/keep.tscsav"
    }
    export TSC_TEST_OS=Darwin
    check_config "$HOME/Library/Preferences/TSC/config.xml" 2 6
    export TSC_TEST_OS=Linux
    check_config "$HOME/.config/tsc/config.xml" 1 13
    for action in view-config delete-config; do
        if bash "$launcher" "$action" </dev/null 2> config-error; then exit 1; fi
        grep -Fq "TSC config file \"$HOME/.config/tsc/config.xml\" does not exist" config-error
    done
    export XDG_CONFIG_HOME="$HOME/custom & config"
    check_config "$XDG_CONFIG_HOME/tsc/config.xml" 1 13
    check_config "$HOME/.var/app/org.secretchronicles.TSC/config/tsc/config.xml" 1 15
    rm "$scratch/bin/uname" "$scratch/bin/more"
)

: > "$GH_CALLS"
printf '4\n9\n' | bash "$launcher" > menu
grep -q 'Release All Missing' menu
grep -Fxq "release list --repo github.com/Secretchronicles/TSC --exclude-drafts --limit 1 --json tagName --jq .[0].tagName // empty" "$GH_CALLS"
grep -Fxq 'workflow run release-all-missing.yml --repo github.com/Secretchronicles/TSC --ref devel -f release=v2.9.0-beta1' "$GH_CALLS"

: > "$GH_CALLS"
version="$(bash "$root/.github/scripts/changelog-version.sh" "$root/CHANGELOG")"
bash "$launcher" release-all
grep -Fxq "workflow run release-all.yml --repo github.com/Secretchronicles/TSC --ref devel -f release=v$version" "$GH_CALLS"
bash "$launcher" release-all-missing 2.2.0-beta3
grep -Fxq 'workflow run release-all-missing.yml --repo github.com/Secretchronicles/TSC --ref devel -f release=v2.2.0-beta3' "$GH_CALLS"

cat > "$scratch/bin/sleep" <<'STUB'
#!/usr/bin/env bash
printf '%s\n' sleep >> "$GH_CALLS"
touch "$GH_CALLS.waited"
STUB
chmod +x "$scratch/bin/sleep"

for choice in 8 9; do
    : > "$GH_CALLS"
    rm -f "$GH_CALLS.waited"
    printf '4\n%s\n' "$choice" | SCENARIO=delayed bash "$launcher" > menu
    grep -q '^sleep$' "$GH_CALLS"
    test "$(grep -c -- '--method POST' "$GH_CALLS")" -eq 2
    tail -1 "$GH_CALLS" | grep -q '^workflow run release-all'
    : > "$GH_CALLS"
    if printf '4\n%s\n' "$choice" | SCENARIO=cancel-error bash "$launcher" > menu; then
        exit 1
    fi
    if grep -q '^workflow run' "$GH_CALLS"; then exit 1; fi
done

bash "$launcher" build-windows 'win64,win32'
grep -Fxq 'workflow run Windows.yml --repo github.com/Secretchronicles/TSC --ref devel -F publish=false -f only=win64,win32' "$GH_CALLS"
bash "$launcher" build-status
grep -Fxq 'run list --repo github.com/Secretchronicles/TSC --limit 15' "$GH_CALLS"

: > "$GH_CALLS"
if bash "$launcher" release-all 'invalid tag'; then exit 1; fi
if printf '1+1\n' | bash "$launcher" >/dev/null; then exit 1; fi
test ! -s "$GH_CALLS"
if SCENARIO=no-release bash "$launcher" release-all-missing; then exit 1; fi
! grep -q '^workflow run' "$GH_CALLS" || exit 1

for scenario in normal empty lookup-error cancel-error; do
    : > "$GH_CALLS"
    status=0
    SCENARIO="$scenario" bash "$launcher" stop-builds > stop.stdout 2> stop.stderr || status=$?
    case "$scenario" in
        empty|normal) test "$status" -eq 0 ;;
        lookup-error|cancel-error) test "$status" -ne 0 ;;
    esac
    case "$scenario" in
        normal|cancel-error)
            test "$(grep -c -- '--method POST' "$GH_CALLS")" -eq 2
            grep -q -- '--method POST repos/Secretchronicles/TSC/actions/runs/11/cancel$' "$GH_CALLS"
            grep -q -- '--method POST repos/Secretchronicles/TSC/actions/runs/22/cancel$' "$GH_CALLS"
            ;;
        *) ! grep -q -- '--method POST' "$GH_CALLS" || exit 1 ;;
    esac
done

# Exercise destructive build dispatch only inside the scratch checkout.
mkdir -p scripts tsc/build tsc/testing build
cp "$launcher" ./build.sh
cp "$root/scripts/"{clean-build,windows-msys2,build-tsc,build-flatpak,install-flatpak,run-tsc}.sh scripts/
touch tsc/CMakeLists.txt tsc/build/stale build/keep tsc/testing/run-tests.sh
cat > bin/uname <<'STUB'
#!/usr/bin/env bash
echo "${TEST_SYSTEM:-MINGW64_NT-10.0}"
STUB
cat > bin/cmake <<'STUB'
#!/usr/bin/env bash
printf '%s %s\n' "$PWD" "$*" >> "$CMAKE_CALLS"
STUB
cp bin/cmake bin/flatpak-builder
cat > bin/flatpak <<'STUB'
#!/usr/bin/env bash
echo "$*" >> "$CMAKE_CALLS"
if [[ $1 == build-bundle ]]; then echo bundle > "$3"; fi
STUB
printf '#!/bin/sh\necho 2\n' > bin/nproc
printf '#!/bin/sh\nexit 0\n' > bin/git
chmod +x bin/*
export CMAKE_CALLS="$scratch/cmake-calls"
if MSYSTEM=MINGW64 bash ./build.sh build-tsc; then exit 1; fi
test ! -e "$CMAKE_CALLS"
test -f tsc/build/stale
MSYSTEM=UCRT64 bash ./build.sh build-tsc > timing
grep -Exq 'Building TSC MSYS2 Windows version took [0-9]+min [0-9]+sec' timing
test ! -e tsc/build/stale
grep -Fq -- "$PWD/tsc/build -S .. -B . -G Ninja" "$CMAKE_CALLS"
grep -Fq -- "-DCMAKE_BUILD_TYPE=Debug -DCMAKE_INSTALL_PREFIX=$PWD/tsc/build/stage" "$CMAKE_CALLS"
if grep -q -- '--install' "$CMAKE_CALLS"; then exit 1; fi
cp bin/git tsc/build/tsc.exe
MSYSTEM=UCRT64 bash ./build.sh run-tsc
touch tsc/build/stale
TEST_SYSTEM=Linux bash ./build.sh build-tsc > timing
grep -Exq 'Building TSC Linux version took [0-9]+min [0-9]+sec' timing
test ! -e tsc/build/stale
grep -Fq -- "-S tsc -B tsc/build -DCMAKE_BUILD_TYPE=Debug -DCMAKE_INSTALL_PREFIX=$PWD/tsc/build/stage" "$CMAKE_CALLS"
if grep -q -- '--install' "$CMAKE_CALLS"; then exit 1; fi
printf '%s\n' '#!/bin/sh' 'test "$TSC_DATA_DIR" = "${PWD%/build}/data"' > tsc/build/tsc
chmod +x tsc/build/tsc
touch tsc/build/stale
TEST_SYSTEM=Linux bash ./build.sh run-tsc
test -f tsc/build/stale
bash ./build.sh install-tsc
grep -Fq -- "--install tsc/build --prefix $PWD/tsc/build/stage" "$CMAKE_CALLS"
if bash ./build.sh install-flatpak; then exit 1; fi
test -f tsc/build/stale
: > "$CMAKE_CALLS"
printf '1\n8\n' | bash ./build.sh > linux-menu
grep -Fxq '  1) Install Debian or Ubuntu build dependencies' linux-menu
grep -Fxq '  2) Build TSC' linux-menu
grep -Fxq '  8) Build Flatpak' linux-menu
grep -Fxq '  11) Install Flatpak' linux-menu
test ! -e tsc/build/stale
grep -Fq -- '--repo=tsc/build/repo' "$CMAKE_CALLS"
test ! -e tsc/build/TSC.flatpak
bash ./build.sh run-flatpak
grep -Fq -- '--run tsc/build/app' "$CMAKE_CALLS"
bash ./build.sh package-flatpak
test -s tsc/build/TSC.flatpak
if grep -q 'install' "$CMAKE_CALLS"; then exit 1; fi
: > "$CMAKE_CALLS"
printf '1\n11\n' | bash ./build.sh >/dev/null
test -s tsc/build/TSC.flatpak
test "$(cat "$CMAKE_CALLS")" = 'install --user --bundle tsc/build/TSC.flatpak'
# Simulate the Mac architecture handoff, stopping before Homebrew setup.
cp "$root/scripts/"{mac-architecture,install-mac}.sh scripts/
if grep -q -- '--install ' "$root/scripts/build-mac.sh"; then exit 1; fi
sed -e '/^log_dir=/,$d' -e 's|/usr/bin/arch |fake-arch |g' \
    -e 's/^apple_silicon=.*/apple_silicon=1/' \
    -e 's/^host_arch=.*/host_arch="${FAKE_ARCH:-arm64}"/' \
    -e '/^intel_brew_compiler() {/a\
    return 0
' "$root/scripts/build-mac.sh" > scripts/build-mac.sh
printf '%s\n' 'mkdir -p "$build_dir"' 'touch "$build_dir/$arch_target-marker"' >> scripts/build-mac.sh
cat > bin/fake-arch <<'STUB'
#!/usr/bin/env bash
export FAKE_ARCH="${1#-}"
shift
exec "$@"
STUB
chmod +x bin/fake-arch
touch tsc/build/stale
TEST_SYSTEM=Darwin bash ./build.sh build-mac --arch both > timing
grep -Exq 'Building TSC macOS arm64 and amd64 versions took [0-9]+min [0-9]+sec' timing
test ! -e tsc/build/stale
test -f tsc/build/arm64-marker
test -f tsc/build/x86_64/x86_64-marker
cp bin/git bin/lipo
cp bin/git tsc/build/x86_64/tsc
touch tsc/build/x86_64/{cmake_install.cmake,CMakeCache.txt}
bash ./build.sh install-mac --arch amd64
grep -Fq -- "--install $PWD/tsc/build/x86_64 --prefix $PWD/tsc/build/x86_64/stage" "$CMAKE_CALLS"
printf '2\n' | TEST_SYSTEM=Darwin bash ./build.sh build-tsc > timing
grep -Eq 'Building TSC macOS arm64 version took [0-9]+min [0-9]+sec' timing
TEST_SYSTEM=Darwin bash ./build.sh build-mac --arch amd64 > timing
grep -Exq 'Building TSC macOS amd64 version took [0-9]+min [0-9]+sec' timing
test -f tsc/build/x86_64-marker
test ! -e tsc/build/x86_64
test ! -e tsc/build/arm64-marker
bash scripts/clean-build.sh
rmdir tsc/build
ln -s ../build tsc/build
if bash scripts/clean-build.sh; then exit 1; fi
test -f build/keep

for workflow in release-all release-all-missing; do
    grep -Fq 'group: tsc-release-all-${{ inputs.release || github.ref }}' "$root/.github/workflows/$workflow.yml"
    grep -Fq 'cancel-in-progress: true' "$root/.github/workflows/$workflow.yml"
done

# Timing must not turn a failed build into a success.
echo 'exit 17' > scripts/build-mac.sh
status=0
TEST_SYSTEM=Darwin bash ./build.sh build-mac --arch arm64 > timing || status=$?
test "$status" = 17
grep -Exq 'Building TSC macOS arm64 version took [0-9]+min [0-9]+sec' timing

echo 'build menu: dispatch, selectors, scoped cancellation, and failure handling passed'
