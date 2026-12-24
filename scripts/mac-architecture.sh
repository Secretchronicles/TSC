# The build, package and run scripts shift the architecture option before forwarding arguments.
choose_mac_architecture() {
    local action="$1" choice
    shift
    arch_args=0
    if (( $# )); then
        case "$1" in
            --arch) TSC_MAC_ARCH="${2:-}"; arch_args=2 ;;
            --arch=*) TSC_MAC_ARCH="${1#*=}"; arch_args=1 ;;
            --amd64|--arm64|--both) TSC_MAC_ARCH="${1#--}"; arch_args=1 ;;
            *)
                if [[ "$action" == Run ]]; then
                    TSC_MAC_ARCH="$(uname -m)"
                    return
                fi
                echo "Unknown $action option: $1" >&2
                exit 2 ;;
        esac
        case "$TSC_MAC_ARCH" in
            amd64|x86_64|arm64) return ;;
            both) if [[ "$action" == Build ]]; then return; fi ;;
        esac
        echo "Invalid $action architecture: $TSC_MAC_ARCH" >&2
        exit 2
    fi
    while true; do
        printf '\n%s TSC for macOS\n' "$action"
        if [[ "$action" == Run ]]; then
            echo 'If you see "trace trap" at startup, try closing some apps to free up RAM,'
            echo 'then start TSC again. If that does not help, reboot and start TSC.'
        fi
        printf '  1) amd64 (Intel)\n  2) arm64 (Apple Silicon)\n'
        if [[ "$action" == Build ]]; then
            echo '  3) Both'
        fi
        printf '  q) Quit\nChoose an option: '
        IFS= read -r choice || exit 1
        case "$choice" in
            1|amd64|x86_64) TSC_MAC_ARCH=amd64; return ;;
            2|arm64) TSC_MAC_ARCH=arm64; return ;;
            3|both) if [[ "$action" == Build ]]; then TSC_MAC_ARCH=both; return; fi ;;
            q|Q|quit|0) exit 0 ;;
        esac
        echo 'Please choose one of the listed options.' >&2
    done
}

select_mac_build() {
    arch="$TSC_MAC_ARCH"
    [[ "$arch" != amd64 ]] || arch=x86_64
    output="$root/tsc/build"
    build="$output"
    if [[ "$arch" == x86_64 && -d "$output/x86_64" ]]; then
        build="$output/x86_64"
    fi
    if [[ ! -x "$build/tsc" || ! -f "$build/cmake_install.cmake" ]]; then
        echo "Build TSC first with ./build.sh build-mac --arch $arch" >&2
        exit 1
    fi
    lipo "$build/tsc" -verify_arch "$arch"
    cmake_bin="$(sed -n 's/^CMAKE_COMMAND:INTERNAL=//p' "$build/CMakeCache.txt")"
}
