#!/bin/bash
# Install the Developer ID private key in a temporary GitHub runner keychain.
set -euo pipefail

if [[ -z "${TSC_MAC_SIGN_IDENTITY:-}" || "$TSC_MAC_SIGN_IDENTITY" == "-" ]]; then
    if [[ "${TSC_MAC_PUBLISH:-false}" == "true" ]]; then
        echo "::error::Set the TSC_MAC_SIGN_IDENTITY Actions secret to publish signed macOS releases."
        exit 1
    fi
    exit 0
fi

: "${TSC_MAC_SIGN_CERTIFICATE:?Set TSC_MAC_SIGN_CERTIFICATE to the base64-encoded Developer ID PKCS#12 file}"
: "${TSC_MAC_SIGN_CERTIFICATE_PASSWORD?Set TSC_MAC_SIGN_CERTIFICATE_PASSWORD to the PKCS#12 password}"
umask 077
certificate="$(mktemp "$RUNNER_TEMP/tsc-certificate.XXXXXX")"
trap 'rm -f "$certificate"' EXIT
printf '%s' "$TSC_MAC_SIGN_CERTIFICATE" | base64 -D > "$certificate"
keychain="$RUNNER_TEMP/tsc-signing.keychain-db"
password="$(openssl rand -hex 32)"
security create-keychain -p "$password" "$keychain"
security set-keychain-settings -lut 21600 "$keychain"
security unlock-keychain -p "$password" "$keychain"
security import "$certificate" -k "$keychain" -f pkcs12 \
    -P "$TSC_MAC_SIGN_CERTIFICATE_PASSWORD" -T /usr/bin/codesign
security set-key-partition-list -S apple-tool:,apple: -s -k "$password" "$keychain" >/dev/null
security list-keychains -d user -s "$keychain"
