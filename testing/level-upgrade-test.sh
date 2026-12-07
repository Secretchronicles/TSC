#!/usr/bin/env bash
# Verify the headless level upgrade tool against the shipped artwork migrations.
set -euo pipefail

if [[ $# != 1 ]]; then
    echo "Usage: $0 /path/to/tsc" >&2
    exit 2
fi
tsc=$1
scratch=$(mktemp -d)
trap 'rm -rf -- "$scratch"' EXIT

cat > "$scratch/old.smclvl" <<'XML'
<level>
  <!-- Keep authored comments. -->
  <sprite><property name="image" value="pipes/green/ver.png"/><property name="posy" value="-230"/></sprite>
  <sprite><property name="image" value="ground/underground/pow/blue_active.png"/></sprite>
  <script><![CDATA[$left = 1 < 2]]></script>
  <custom property="retained"/>
  <information><property name="engine_version" value="40"/></information>
</level>
XML
cp "$scratch/old.smclvl" "$scratch/original"
"$tsc" --upgrade-level "$scratch/old.smclvl" > "$scratch/new.tsclvl"
cmp "$scratch/old.smclvl" "$scratch/original"
"$tsc" --check-level "$scratch/new.tsclvl" | grep -q 'engine version 48'
grep -q 'pipes/grey/ver_1.png' "$scratch/new.tsclvl"
grep -q 'ground/underground/switch/blue_active.png' "$scratch/new.tsclvl"
grep -q 'name="posy" value="-230"' "$scratch/new.tsclvl"
grep -Fq '<![CDATA[$left = 1 < 2]]>' "$scratch/new.tsclvl"
grep -q '<custom property="retained"/>' "$scratch/new.tsclvl"
grep -q 'Keep authored comments' "$scratch/new.tsclvl"

sed 's/value="40"/value="37"/' "$scratch/original" > "$scratch/too-old.smclvl"
if "$tsc" --upgrade-level "$scratch/too-old.smclvl" > "$scratch/refused" 2>"$scratch/error"; then
    echo "Unexpected conversion of an unsupported legacy format" >&2
    exit 1
fi
test ! -s "$scratch/refused"
grep -q 'requires engine version 38 or newer' "$scratch/error"
