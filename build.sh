#!/usr/bin/env bash
# TSC's local tools and hosted build commands. build.bat uses this menu too.
set -euo pipefail

root="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
cd "$root"
repo=Secretchronicles/TSC
remote_repo="github.com/$repo"
release_branch=devel

entries=(
    'Local|build-tsc|Build and install TSC'
    'Local|run-tsc|Run the installed game'
    'Local|test|Run the standalone tests'
    'Local|build-mac|Build and package the macOS app'
    'Local|build-flatpak|Build and install the Flatpak'
    'Local|install-build-dependencies|Install Debian or Ubuntu build dependencies'
    'Local|install-flatpak-dependencies|Install Flatpak build dependencies'
    'GitHub Actions|release-all|Release All for the version in CHANGELOG'
    'GitHub Actions|release-all-missing|Release All Missing for the newest published release'
    'GitHub Actions|build-windows|Build Windows installers as workflow artifacts'
    'GitHub Actions|build-macos|Build macOS disk images as workflow artifacts'
    'GitHub Actions|build-deb|Build Debian packages as workflow artifacts'
    'GitHub Actions|build-appimage|Build AppImages as workflow artifacts'
    'GitHub Actions|build-flatpak-ci|Build Flatpaks as workflow artifacts'
    'GitHub Actions|build-status|List recent workflow runs'
    'GitHub Actions|stop-builds|Cancel all active TSC build and release workflows'
)

show_entries() {
    local numbered="$1" entry group previous='' key label index=0
    for entry in "${entries[@]}"; do
        IFS='|' read -r group key label <<< "$entry"
        if [[ "$group" != "$previous" ]]; then
            printf '\n%s\n' "$group"
            previous="$group"
        fi
        index=$((index + 1))
        if [[ "$numbered" == yes ]]; then
            printf '  %2d) %s\n' "$index" "$label"
        else
            printf '  %-29s %s\n' "$key" "$label"
        fi
    done
}

if [[ "$#" -eq 0 ]]; then
    show_entries yes
    printf '\n   0) Exit\nSelect: '
    read -r choice || exit 0
    [[ "$choice" != 0 ]] || exit 0
    if [[ ! "$choice" =~ ^[1-9][0-9]?$ ]] || (( choice > ${#entries[@]} )); then
        echo 'Invalid selection.' >&2
        exit 2
    fi
    IFS='|' read -r _ command _ <<< "${entries[choice - 1]}"
else
    command="$1"
    shift
fi

require_gh() {
    command -v gh >/dev/null || { echo 'Install the GitHub CLI (gh) first.' >&2; exit 1; }
}

require_no_args() {
    if [[ "$#" -ne 0 ]]; then
        printf '%s does not take arguments. See ./build.sh --help.\n' "$command" >&2
        exit 2
    fi
}

case "$command" in
    --help|-h|help)
        cat <<'HELP'
Usage: ./build.sh [command [arguments]]    (build.bat on Windows)
Run without arguments for the menu. Use --list to list the commands.
Release commands take an optional tag, e.g. release-all-missing v2.2.0-beta3.
Hosted package builds take an optional selector, e.g. build-windows win64.
run-tsc forwards arguments to the game.
HELP
        ;;
    --list|-l) show_entries no ;;
    build-tsc)
        require_no_args "$@"
        case "$(uname -s)" in
            Darwin) exec bash ./build-mac.sh ;;
            MINGW*|MSYS*|CYGWIN*)
                if [[ "${MSYSTEM:-}" != UCRT64 ]]; then
                    echo 'Run ./build.sh build-tsc in the MSYS2 UCRT64 shell after installing the dependencies in INSTALL.md.' >&2
                    exit 1
                fi
                cmake -S tsc -B build -G Ninja -DUSE_LIBXMLPP3=ON -DCMAKE_BUILD_TYPE=Debug
                cmake --build build --parallel
                exec cmake --install build --prefix "$root/stage"
                ;;
            *) exec bash ./build-tsc.sh ;;
        esac
        ;;
    run-tsc)
        case "$(uname -s)" in
            MINGW*|MSYS*|CYGWIN*) game_dir="$root/stage"; executable=tsc.exe ;;
            *) game_dir="$root/tsc/tsc"; executable=tsc ;;
        esac
        if [[ ! -x "$game_dir/bin/$executable" ]]; then
            echo 'Build the local game first with ./build.sh build-tsc.' >&2
            exit 1
        fi
        cd "$game_dir"
        exec "./bin/$executable" "$@"
        ;;
    test)
        require_no_args "$@"
        exec bash ./tsc/testing/run-tests.sh
        ;;
    build-mac|build-flatpak|install-build-dependencies|install-flatpak-dependencies)
        require_no_args "$@"
        exec bash "./$command.sh"
        ;;
    release-all|release-all-missing)
        if [[ "$#" -gt 1 ]]; then
            echo "Usage: ./build.sh $command [release-tag]" >&2
            exit 2
        fi
        require_gh
        tag="${1:-}"
        if [[ -z "$tag" ]]; then
            if [[ "$command" == release-all ]]; then
                tag="v$(bash .github/scripts/changelog-version.sh)"
            else
                tag="$(gh release list --repo "$remote_repo" --exclude-drafts --limit 1 \
                    --json tagName --jq '.[0].tagName // empty')"
                if [[ -z "$tag" ]]; then
                    echo "No published release found in $repo." >&2
                    exit 1
                fi
            fi
        fi
        tag="v${tag#v}"
        if [[ ! "$tag" =~ ^v[0-9]+\.[0-9]+\.[0-9]+(-[0-9A-Za-z.]+)?$ ]]; then
            printf 'Invalid TSC release tag: %s\n' "$tag" >&2
            exit 2
        fi
        bash .github/scripts/stop-builds.sh --wait
        exec gh workflow run "$command.yml" --repo "$remote_repo" --ref "$release_branch" -f "release=$tag"
        ;;
    build-windows|build-macos|build-deb|build-appimage|build-flatpak-ci)
        if [[ "$#" -gt 1 ]]; then
            echo "Usage: ./build.sh $command [only]" >&2
            exit 2
        fi
        require_gh
        case "$command" in
            build-windows) workflow=Windows ;;
            build-macos) workflow=Mac ;;
            build-deb) workflow=Deb ;;
            build-appimage) workflow=AppImage ;;
            build-flatpak-ci) workflow=Flatpak ;;
        esac
        fields=(-F publish=false)
        [[ -z "${1:-}" ]] || fields+=(-f "only=$1")
        exec gh workflow run "$workflow.yml" --repo "$remote_repo" --ref "$release_branch" "${fields[@]}"
        ;;
    build-status)
        require_no_args "$@"
        require_gh
        exec gh run list --repo "$remote_repo" --limit 15
        ;;
    stop-builds)
        require_no_args "$@"
        exec bash .github/scripts/stop-builds.sh
        ;;
    *)
        printf 'Unknown command: %s. See ./build.sh --list.\n' "$command" >&2
        exit 2
        ;;
esac
