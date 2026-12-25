# Hosted Intel macOS builds often need GNU sources instead of bottles.
# Retry once after a lock directory race or an unreachable GNU server.
install_intel_formulae() {
    local log="$log_dir/brew-install.log" cache url digest file
    if "$brew_bin" install --formula "$@" 2>&1 | tee "$log"; then
        return 0
    fi
    if ! grep -Eq 'Download failed: https://ftp\.gnu\.org/gnu/|Errno::EEXIST: .*var/homebrew/locks' "$log"; then
        return 1
    fi

    # Homebrew keys downloads by the original URL and checks the formula's
    # checksum on reuse. Keep partial downloads out of its cache lookup.
    cache="$("$brew_bin" --cache)/downloads"
    mkdir -p "$cache"
    while read -r url; do
        digest="$(printf %s "$url" | shasum -a 256 | cut -d' ' -f1)"
        file="$cache/$digest--${url##*/}"
        if [[ ! -e "$file" ]] && curl -fsSL --retry 2 --connect-timeout 15 \
            "https://mirrors.kernel.org/gnu/${url#https://ftp.gnu.org/gnu/}" -o "$file.incomplete"; then
            mv "$file.incomplete" "$file"
        fi
    done < <(sed -nE 's|^.*Download failed: (https://ftp\.gnu\.org/gnu/[a-zA-Z0-9_./+-]+).*$|\1|p' "$log" | sort -u)
    "$brew_bin" install --formula "$@"
}
