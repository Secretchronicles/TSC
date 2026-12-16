# Shared by build-mac.sh and run-mac-tsc.sh. Keep explicit and automated
# invocations non-interactive, including the two child builds for "both".
choose_mac_architecture() {
    local action="$1" choice
    if [[ -n "${TSC_MAC_ARCH:-}" || -n "${GITHUB_ACTIONS:-}" || ! -t 0 ]]; then
        return 0
    fi
    while true; do
        printf '\n%s TSC for macOS\n  1) amd64 (Intel)\n  2) arm64 (Apple Silicon)\n' "$action"
        if [[ "$action" == Build ]]; then
            echo '  3) Both'
        fi
        printf '  q) Quit\nChoose an option: '
        IFS= read -r choice || exit 0
        case "$choice" in
            1|amd64|x86_64) TSC_MAC_ARCH=amd64; return ;;
            2|arm64) TSC_MAC_ARCH=arm64; return ;;
            3|both) if [[ "$action" == Build ]]; then TSC_MAC_ARCH=both; return; fi ;;
            q|Q|quit|0) exit 0 ;;
        esac
        echo 'Please choose one of the listed options.' >&2
    done
}
