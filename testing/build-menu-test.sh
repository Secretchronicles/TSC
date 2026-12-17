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
printf '2\n0\n3\n0\n0\n' | bash "$launcher" > menu
grep -q 'Run the Intel or Apple Silicon game' menu
grep -q 'Install Flatpak build dependencies' menu
printf '2\n2\nq\n' | bash "$launcher" | grep 'Run TSC for macOS' >/dev/null
printf '0\n' | bash "$launcher" --menu 5 > menu
grep -q 'Build Windows installers' menu
if grep -q 'Release All' menu; then exit 1; fi
if printf '5\n99\n' | bash "$launcher" >/dev/null; then exit 1; fi

: > "$GH_CALLS"
printf '7\n2\n' | bash "$launcher" > menu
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

for choice in 1 2; do
    : > "$GH_CALLS"
    rm -f "$GH_CALLS.waited"
    printf '7\n%s\n' "$choice" | SCENARIO=delayed bash "$launcher" > menu
    grep -q '^sleep$' "$GH_CALLS"
    test "$(grep -c -- '--method POST' "$GH_CALLS")" -eq 2
    tail -1 "$GH_CALLS" | grep -q '^workflow run release-all'
    : > "$GH_CALLS"
    if printf '7\n%s\n' "$choice" | SCENARIO=cancel-error bash "$launcher" > menu; then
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

cat > "$scratch/bin/uname" <<'STUB'
#!/usr/bin/env bash
echo MINGW64_NT-10.0
STUB
cat > "$scratch/bin/cmake" <<'STUB'
#!/usr/bin/env bash
printf '%s\n' "$*" >> "$CMAKE_CALLS"
STUB
chmod +x "$scratch/bin/uname" "$scratch/bin/cmake"
export CMAKE_CALLS="$scratch/cmake-calls"
if MSYSTEM=MINGW64 bash "$launcher" build-tsc; then exit 1; fi
test ! -e "$CMAKE_CALLS"
MSYSTEM=UCRT64 bash "$launcher" build-tsc
grep -Fxq -- '-S tsc -B build -G Ninja -DUSE_LIBXMLPP3=ON -DCMAKE_BUILD_TYPE=Debug' "$CMAKE_CALLS"
grep -Fxq -- '--build build --parallel' "$CMAKE_CALLS"
grep -Fxq -- "--install build --prefix $root/stage" "$CMAKE_CALLS"

for workflow in release-all release-all-missing; do
    grep -Fq 'group: tsc-release-all-${{ inputs.release || github.ref }}' "$root/.github/workflows/$workflow.yml"
    grep -Fq 'cancel-in-progress: true' "$root/.github/workflows/$workflow.yml"
done

echo 'build menu: dispatch, selectors, scoped cancellation, and failure handling passed'
