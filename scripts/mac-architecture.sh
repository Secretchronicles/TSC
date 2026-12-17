# Both scripts shift the architecture option before forwarding arguments.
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
                echo "Usage: ./build.sh build-mac --arch amd64|arm64|both" >&2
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
        printf '\n%s TSC for macOS\n  1) amd64 (Intel)\n  2) arm64 (Apple Silicon)\n' "$action"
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
