#!/usr/bin/env bash
# Read the post-build asset list as tab-separated names and numeric asset IDs.
# Reuploading a file gives it a new ID, even if its contents did not change.
set -euo pipefail
version="${1:?version required}"
before="${2:-}"
here="$(cd "$(dirname "$0")" && pwd)"
names="$(awk -F '\t' -v old=",$before," '$2 ~ /^[0-9]+$/ && !index(old, "," $2 ",") {print $1}')"
failed=0
while read -r kind selector file sums; do
    files=("$file")
    if [[ "$sums" == sums ]]; then
        files+=("$file.md5sum" "$file.sha256sum")
    fi
    for name in "${files[@]}"; do
        if ! grep -Fxq "$name" <<< "$names"; then
            echo "::error::$kind/$selector did not replace $name"
            failed=1
        fi
    done
done < <(bash "$here/expected-assets.sh" "$version")
exit "$failed"
