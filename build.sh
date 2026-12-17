#!/usr/bin/env bash
# TSC's local tools and hosted build commands. build.bat uses this menu too.
set -euo pipefail

root="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
cd "$root"
repo=Secretchronicles/TSC
remote_repo="github.com/$repo"
release_branch=devel

topics=('Linux' 'macOS' 'Tests' 'Releases')
# Topic number, command, label and optional Windows submenu.
entries=(
    '1|install-build-dependencies|Install Debian or Ubuntu build dependencies'
    '1|build-tsc|Build TSC'
    '1|run-tsc|Run TSC'
    '1|install-tsc|Install TSC to the local stage directory'
    '1|package-appimage|Package TSC to AppImage'
    '1|package-deb|Package TSC to Debian packages'
    '1|install-flatpak-dependencies|Install Flatpak build dependencies'
    '1|build-flatpak|Build Flatpak'
    '1|run-flatpak|Run Flatpak from the build directory'
    '1|package-flatpak|Package TSC to a Flatpak bundle'
    '1|install-flatpak|Install Flatpak'
    '2|build-mac|Build TSC for macOS'
    '2|run-mac-tsc|Run TSC for macOS'
    '2|install-mac|Install TSC to the local stage directory'
    '2|package-mac|Package TSC to DMG and ZIP'
    '3|test|Run the standalone tests'
    '4|build-windows|Build Windows installers|Hosted packages'
    '4|build-macos|Build macOS disk images|Hosted packages'
    '4|build-deb|Build Debian packages|Hosted packages'
    '4|build-appimage|Build AppImages|Hosted packages'
    '4|build-flatpak-ci|Build Flatpaks|Hosted packages'
    '4|build-status|List recent workflow runs|Workflow management'
    '4|stop-builds|Cancel all active TSC build and release workflows|Workflow management'
    '4|release-all|Release All for the version in CHANGELOG|Releases'
    '4|release-all-missing|Release All Missing for the newest published release|Releases'
)

show_entries() {
    local filter="$1" entry group previous='' key label submenu
    commands=()
    for entry in "${entries[@]}"; do
        IFS='|' read -r group key label submenu <<< "$entry"
        [[ -z "$filter" || "$group" == "$filter" || "$submenu" == "$filter" ]] || continue
        if [[ "$group" != "$previous" ]]; then
            local title="${topics[group - 1]}"
            if [[ -n "$filter" && "$filter" == "$submenu" ]]; then title="$submenu"; fi
            printf '\n== %s ==\n' "$title"
            previous="$group"
        fi
        if [[ -n "$filter" ]]; then
            commands+=("$key")
            printf '  %d) %s\n' "${#commands[@]}" "$label"
        else
            printf '  %-29s %s\n' "$key" "$label"
        fi
    done
}

select_number() {
    printf '  0) %s\nSelect: ' "$2"
    read -r choice || exit 0
    case "$choice" in 0|q|Q) choice=0; return ;; esac
    if [[ ! "$choice" =~ ^[1-9][0-9]?$ ]] || (( choice > $1 )); then
        echo 'Invalid selection.' >&2
        exit 2
    fi
}

if [[ $# == 0 || "$1" == --menu ]]; then
    # The Windows launcher enters shared sections directly.
    section="${2:-}"
    while true; do
        if [[ -z "$section" ]]; then
            printf '\n== TSC ==\nLocal builds replace tsc/build, including previous packages.\n'
            for i in "${!topics[@]}"; do
                printf '  %d) %s\n' "$((i + 1))" "${topics[i]}"
            done
            select_number "${#topics[@]}" Exit
            (( choice )) || exit 0
            section="$choice"
        fi
        show_entries "$section"
        [[ -n "${commands[0]:-}" ]] || exit 2
        select_number "${#commands[@]}" Back
        if (( choice )); then
            command="${commands[choice - 1]}"
            set --
            break
        fi
        [[ $# == 0 ]] || exit 0
        section=''
    done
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
build-mac, install-mac, package-mac and run-mac-tsc accept --arch amd64 or --arch arm64. build-mac also accepts --arch both.
run-tsc forwards arguments to the game.
HELP
        ;;
    --list|-l) show_entries '' ;;
    build-tsc)
        require_no_args "$@"
        case "$(uname -s)" in
            Darwin) exec bash ./scripts/build-mac.sh ;;
            MINGW*|MSYS*|CYGWIN*)
                if [[ "${MSYSTEM:-}" != UCRT64 ]]; then
                    echo 'Run ./build.sh build-tsc in the MSYS2 UCRT64 shell after installing the dependencies in INSTALL.md.' >&2
                    exit 1
                fi
                bash scripts/clean-build.sh
                exec bash scripts/windows-msys2.sh Debug
                ;;
            *) exec bash ./scripts/build-tsc.sh ;;
        esac
        ;;
    package-appimage|package-deb)
        require_no_args "$@"
        exec bash ./scripts/package-linux.sh "${command#package-}"
        ;;
    install-tsc)
        require_no_args "$@"
        exec cmake --install tsc/build --prefix "$PWD/tsc/build/stage"
        ;;
    run-tsc|build-mac|run-mac-tsc|install-mac|package-mac)
        exec bash "./scripts/$command.sh" "$@"
        ;;
    test)
        require_no_args "$@"
        exec bash ./tsc/testing/run-tests.sh
        ;;
    run-flatpak)
        require_no_args "$@"
        exec flatpak-builder --run tsc/build/app org.secretchronicles.TSC.json tsc
        ;;
    package-flatpak)
        require_no_args "$@"
        exec flatpak build-bundle tsc/build/repo tsc/build/TSC.flatpak org.secretchronicles.TSC
        ;;
    build-flatpak|install-flatpak|install-build-dependencies|install-flatpak-dependencies)
        require_no_args "$@"
        exec bash "./scripts/$command.sh"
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
