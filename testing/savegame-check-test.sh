#!/usr/bin/env bash
# Check the game’s save parser through its headless entry point.
set -euo pipefail

tsc="${1:?Usage: savegame-check-test.sh /path/to/tsc}"
scratch="$(mktemp -d "${TMPDIR:?Set TMPDIR to the workspace scratch directory}/tsc-savegame.XXXXXX")"
trap 'rm -rf "$scratch"' EXIT

cat > "$scratch/current save.tscsav" <<'XML'
<savegame>
  <information><property name="version" value="12"/></information>
  <player>
    <property name="lives" value="3"/>
    <property name="goldpieces" value="0"/>
    <property name="state" value="0"/>
    <property name="itembox_item" value="0"/>
    <property name="overworld_current_waypoint" value="0"/>
  </player>
</savegame>
XML

cat > "$scratch/legacy.save" <<'XML'
<Savegame>
  <Information><Property Name="version" Value="7"/></Information>
  <Player>
    <Property Name="lives" Value="3"/>
    <Property Name="goldpieces" Value="0"/>
    <Property Name="state" Value="1"/>
    <Property Name="itembox_item" Value="0"/>
  </Player>
  <Overworld_Data><Property Name="current_waypoint" Value="0"/></Overworld_Data>
</Savegame>
XML

"$tsc" --check-savegame "$scratch/current save.tscsav" "$scratch/legacy.save" > "$scratch/valid.log" 2>&1 ||
    { cat "$scratch/valid.log"; exit 1; }
grep -Fq 'current save.tscsav: savegame version 12' "$scratch/valid.log"
grep -Fq 'legacy.save: savegame version 7' "$scratch/valid.log"

cp "$scratch/current save.tscsav" "$scratch/Tallennus ä #1.SMCSAV"
"$tsc" --check-savegame "$scratch/Tallennus ä #1.SMCSAV" > "$scratch/filename.log" 2>&1 ||
    { cat "$scratch/filename.log"; exit 1; }
grep -Fq 'Tallennus ä #1.SMCSAV: savegame version 12' "$scratch/filename.log"

sed '/name="overworld_current_waypoint"/d' "$scratch/current save.tscsav" > "$scratch/no-waypoint.TSCSAV"
if "$tsc" --check-savegame "$scratch/no-waypoint.TSCSAV" > "$scratch/no-waypoint.log" 2>&1; then
    cat "$scratch/no-waypoint.log"
    exit 1
fi
grep -Fq "XML key 'overworld_current_waypoint' does not exist" "$scratch/no-waypoint.log"


sed 's/name="state" value="0"/name="state" value="999"/' "$scratch/current save.tscsav" > "$scratch/invalid.tscsav"
sed 's/name="version" value="12"/name="version" value="13"/' "$scratch/current save.tscsav" > "$scratch/future.tscsav"
printf '%s\n' '<savegame><player>' > "$scratch/truncated.tscsav"

if "$tsc" --check-savegame "$scratch/invalid.tscsav" "$scratch/missing.tscsav" \
        "$scratch/truncated.tscsav" "$scratch/future.tscsav" "$scratch/current save.tscsav" > "$scratch/mixed.log" 2>&1; then
    cat "$scratch/mixed.log"
    exit 1
fi
grep -Fq 'invalid.tscsav: Invalid player form or movement state' "$scratch/mixed.log"
grep -Fq 'missing.tscsav: Cannot read savegame' "$scratch/mixed.log"
grep -Fq 'truncated.tscsav:' "$scratch/mixed.log"
grep -Fq 'future.tscsav: Unsupported savegame version 13 (supported through 12)' "$scratch/mixed.log"
grep -Fq 'current save.tscsav: savegame version 12' "$scratch/mixed.log"

if "$tsc" --check-savegame > "$scratch/usage.log" 2>&1; then
    exit 1
fi
grep -Fq -- '--check-savegame requires at least one savegame file' "$scratch/usage.log"
echo "Savegame validation accepts current and legacy files and reports rejected files."
