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
    '1|view-config|View TSC config file'
    '1|delete-config|Delete TSC config file'
    '1|view-flatpak-config|View TSC config file'
    '1|delete-flatpak-config|Delete TSC config file'
    '2|build-mac|Build TSC for macOS'
    '2|run-mac-tsc|Run TSC for macOS'
    '2|install-mac|Install TSC to the local stage directory'
    '2|package-mac|Package TSC to DMG and ZIP'
    '2|view-config|View TSC config file'
    '2|delete-config|Delete TSC config file'
    '3|test|Run the standalone tests'
    '4|build-windows|Build Windows installers and upload to the release|Hosted packages'
    '4|build-macos|Build macOS disk images and upload to the release|Hosted packages'
    '4|build-deb|Build Debian packages and upload to the release|Hosted packages'
    '4|build-appimage|Build AppImages and upload to the release|Hosted packages'
    '4|build-flatpak-ci|Build Flatpaks and upload to the release|Hosted packages'
    '4|build-status|List recent workflow runs|Workflow management'
    '4|stop-builds|Cancel all active TSC build and release workflows|Workflow management'
    '4|release-all|Release All for the version in CHANGELOG|Releases'
    '4|release-all-missing|Release All Missing for the newest published release|Releases'
)

# Match ResourceManager::init_directories. The Windows launcher uses
# APPDATA directly, while MSYS and Cygwin need a shell path for rm.
config_file=''
config_topic=1
case "$(uname -s)" in
    Darwin)
        config_topic=2
        if [[ -n ${HOME:-} ]]; then config_file="$HOME/Library/Preferences/TSC/config.xml"; fi
        ;;
    MINGW*|MSYS*|CYGWIN*)
        if [[ -n ${APPDATA:-} ]]; then config_file="$(cygpath -u "$APPDATA")/tsc/config.xml"; fi
        ;;
    *)
        if [[ -n ${XDG_CONFIG_HOME:-} ]]; then
            config_file="$XDG_CONFIG_HOME/tsc/config.xml"
        elif [[ -n ${HOME:-} ]]; then
            config_file="$HOME/.config/tsc/config.xml"
        fi
        ;;
esac
flatpak_config="${HOME:-}/.var/app/org.secretchronicles.TSC/config/tsc/config.xml"

config_action() {
    local config_file="$config_file" answer
    if [[ "$1" == *-flatpak-config ]]; then
        [[ -n ${HOME:-} ]] || return 1
        config_file="$flatpak_config"
    fi
    if [[ "$config_file" != /* ]]; then
        echo 'Cannot determine the full TSC config path.' >&2
        return 1
    fi
    if [[ ! -f "$config_file" ]]; then
        if [[ -e "$config_file" ]]; then
            printf 'Error: %s is not a regular file.\n' "$config_file" >&2
        else
            printf 'Error: TSC config file "%s" does not exist.\n' "$config_file" >&2
        fi
        return 1
    fi
    if [[ "$1" == view-* ]]; then
        more "$config_file"
        return
    fi
    printf 'Close TSC first. This resets all settings in %s.\nDelete this file? [y/N] ' "$config_file"
    if read -r answer && [[ "$answer" == [Yy] ]]; then
        rm -- "$config_file"
        printf 'Deleted %s.\n' "$config_file"
    fi
}

show_entries() {
    local filter="$1" entry group previous='' key label submenu
    commands=()
    for entry in "${entries[@]}"; do
        IFS='|' read -r group key label submenu <<< "$entry"
        [[ -z "$filter" || "$group" == "$filter" || "$submenu" == "$filter" ]] || continue
        case "$key" in
            view-config|delete-config)
                [[ "$group" == "$config_topic" && "$config_file" == /* ]] || continue
                label+=" at $config_file"
                ;;
            view-flatpak-config|delete-flatpak-config)
                [[ -n ${HOME:-} && -f "$flatpak_config" ]] || continue
                label+=" at $flatpak_config (Flatpak)"
                ;;
        esac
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
            if [[ "$command" == view-* ]]; then
                config_action "$command" || true
                continue
            fi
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

start_build_timer() {
    build_label="$1"
    SECONDS=0
    trap 'elapsed=$SECONDS; printf "Building TSC %s took %dmin %dsec\n" "$build_label" "$((elapsed / 60))" "$((elapsed % 60))"' EXIT
}

build_mac() {
    if [[ "$(uname -s)" != Darwin ]]; then
        echo "This script requires macOS." >&2
        exit 1
    fi
    source ./scripts/mac-architecture.sh
    choose_mac_architecture Build "$@"
    shift "$arch_args"
    case "$TSC_MAC_ARCH" in
        both) start_build_timer "macOS arm64 and amd64 versions" ;;
        x86_64|amd64) start_build_timer "macOS amd64 version" ;;
        arm64) start_build_timer "macOS arm64 version" ;;
    esac
    bash ./scripts/build-mac.sh --arch "$TSC_MAC_ARCH" "$@"
}

case "$command" in
    --help|-h|help)
        cat <<'HELP'
Usage: ./build.sh [command [arguments]]    (build.bat on Windows)
Run without arguments for the menu. Use --list to list the commands.
Release commands take an optional tag, e.g. release-all-missing v2.2.0-beta3.
Hosted builds upload to the release, e.g. build-windows win64.
Use build-windows --artifacts-only win64 to keep packages in Actions only.
build-mac, install-mac, package-mac and run-mac-tsc accept --arch amd64 or --arch arm64. build-mac also accepts --arch both.
run-tsc forwards arguments to the game.
HELP
        ;;
    --list|-l) show_entries '' ;;
    view-config|delete-config|view-flatpak-config|delete-flatpak-config)
        require_no_args "$@"
        config_action "$command"
        ;;
    build-tsc)
        require_no_args "$@"
        system="$(uname -s)"
        case "$system" in
            Darwin) build_mac ;;
            MINGW*|MSYS*|CYGWIN*)
                if [[ "${MSYSTEM:-}" != UCRT64 ]]; then
                    echo 'Run ./build.sh build-tsc in the MSYS2 UCRT64 shell after installing the dependencies in INSTALL.md.' >&2
                    exit 1
                fi
                start_build_timer "MSYS2 Windows version"
                bash scripts/clean-build.sh
                bash scripts/windows-msys2.sh Debug
                ;;
            *) start_build_timer "$system version"; bash ./scripts/build-tsc.sh ;;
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
    build-mac)
        build_mac "$@"
        ;;
    run-tsc|run-mac-tsc|install-mac|package-mac)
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
        exec gh workflow run "$command.yml" --repo "$remote_repo" --ref "$release_branch" -f "release=$tag"
        ;;
    build-windows|build-macos|build-deb|build-appimage|build-flatpak-ci)
        publish=true
        if [[ "${1:-}" == --artifacts-only ]]; then
            publish=false
            shift
        fi
        if [[ "$#" -gt 1 ]]; then
            echo "Usage: ./build.sh $command [--artifacts-only] [only]" >&2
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
        fields=(-F "publish=$publish")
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
