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

cat > "$scratch/old-effects.smclvl" <<'XML'
<level>
  <information><Property name="engine_version" value="35"/></information>
  <levelexit><property name="motion" value="1"/><property name="posy" value="-230"/></levelexit>
  <particle_emitter><property name="file" value="animation/fire_1/1.png"/></particle_emitter>
  <particle_emitter><property name="image" value="animation/particles/light.png"/></particle_emitter>
  <global_effect><property name="image" value="animation/fire_1/4.png"/></global_effect>
</level>
XML
"$tsc" --upgrade-level "$scratch/old-effects.smclvl" > "$scratch/new-effects.tsclvl"
"$tsc" --check-level "$scratch/new-effects.tsclvl" | grep -q 'engine version 48'
grep -q 'name="camera_motion" value="2"' "$scratch/new-effects.tsclvl"
grep -q 'name="posy" value="-230"' "$scratch/new-effects.tsclvl"
grep -q 'name="particle_image" value="animation/particles/fire_1.png"' "$scratch/new-effects.tsclvl"
grep -q 'name="particle_image" value="animation/particles/fire_4.png"' "$scratch/new-effects.tsclvl"
grep -q 'name="particle_image" value="animation/particles/light.png"' "$scratch/new-effects.tsclvl"
if grep -Eq 'name="(motion|file)"' "$scratch/new-effects.tsclvl"; then
    echo "Legacy properties were retained in the converted file" >&2
    exit 1
fi

cat > "$scratch/old-origin.smclvl" <<'XML'
<level>
  <information><property name="engine_version" value="32"/></information>
  <settings><property name="cam_limit_h" value="1020"/></settings>
  <player><property name="posx" value="50"/></player>
  <sprite><property name="image" value="ground/green_1/ground/up.png"/><property name="posy" value="170"/></sprite>
  <particle_emitter><property name="pos_y" value="110"/><property name="posy" value="130"/></particle_emitter>
  <global_effect><property name="posy" value="150"/></global_effect>
  <path><property name="posy" value="190"/><property name="segment_0_y1" value="20"/></path>
  <moving_platform><property name="posy" value="210"/></moving_platform>
  <sound><property name="posy" value="220"/></sound>
</level>
XML
"$tsc" --upgrade-level "$scratch/old-origin.smclvl" > "$scratch/new-origin.tsclvl"
"$tsc" --check-level "$scratch/new-origin.tsclvl" | grep -q 'engine version 48'
grep -q 'name="cam_limit_h" value="420' "$scratch/new-origin.tsclvl"
grep -q 'name="posy" value="-900' "$scratch/new-origin.tsclvl"
grep -q 'ground/green_3/ground/top/1.png' "$scratch/new-origin.tsclvl"
grep -q 'name="posy" value="-430' "$scratch/new-origin.tsclvl"
grep -q 'name="pos_y" value="-490' "$scratch/new-origin.tsclvl"
grep -q 'name="posy" value="150"' "$scratch/new-origin.tsclvl"
grep -q 'name="posy" value="-410' "$scratch/new-origin.tsclvl"
grep -q 'name="segment_0_y1" value="20"' "$scratch/new-origin.tsclvl"
grep -q 'name="posy" value="-390' "$scratch/new-origin.tsclvl"
grep -q 'name="posy" value="-380' "$scratch/new-origin.tsclvl"

sed 's/value="40"/value="31"/' "$scratch/original" > "$scratch/too-old.smclvl"
if "$tsc" --upgrade-level "$scratch/too-old.smclvl" > "$scratch/refused" 2>"$scratch/error"; then
    echo "Unexpected conversion of an unsupported legacy format" >&2
    exit 1
fi
test ! -s "$scratch/refused"
grep -q 'requires engine version 32 or newer' "$scratch/error"
