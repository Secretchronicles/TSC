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
    <property name="overworld_active_id" value="campaign.tscworld"/>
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
  <Level>
    <Property Name="level_name" Value="external legacy level"/>
    <Property Name="player_posx" Value="40"/>
    <Property Name="player_posy" Value="-100"/>
  </Level>
</Savegame>
XML

"$tsc" --check-savegame "$scratch/current save.tscsav" "$scratch/legacy.save" > "$scratch/valid.log" 2>&1 ||
    { cat "$scratch/valid.log"; exit 1; }
grep -Fq 'current save.tscsav: savegame version 12' "$scratch/valid.log"
grep -Fq 'legacy.save: savegame version 7' "$scratch/valid.log"

sed '/Name="level_name"/d' "$scratch/legacy.save" > "$scratch/unnamed-level.save"
sed '/^<\/Savegame>$/i\
  <Level><Property Name="level_name" Value="external legacy level"/></Level>' \
    "$scratch/legacy.save" > "$scratch/duplicate-legacy-level.save"
if "$tsc" --check-savegame "$scratch/unnamed-level.save" "$scratch/duplicate-legacy-level.save" \
        > "$scratch/legacy-levels.log" 2>&1; then
    cat "$scratch/legacy-levels.log"
    exit 1
fi
grep -Fq 'unnamed-level.save: Missing name for saved level without embedded source' "$scratch/legacy-levels.log"
grep -Fq "duplicate-legacy-level.save: Duplicate saved level name 'external legacy level'" "$scratch/legacy-levels.log"

sed '/name="overworld_active_id"/d' "$scratch/current save.tscsav" > "$scratch/no-active-scene.tscsav"
if "$tsc" --check-savegame "$scratch/no-active-scene.tscsav" > "$scratch/no-active-scene.log" 2>&1; then
    cat "$scratch/no-active-scene.log"
    exit 1
fi
grep -Fq 'no-active-scene.tscsav: Savegame has no active level or overworld' "$scratch/no-active-scene.log"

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

sed 's/name="overworld_current_waypoint" value="0"/name="overworld_current_waypoint" value="2extra"/' \
    "$scratch/current save.tscsav" > "$scratch/invalid-waypoint.tscsav"
sed 's/Name="current_waypoint" Value="0"/Name="current_waypoint" Value="2147483648"/' \
    "$scratch/legacy.save" > "$scratch/overflow-waypoint.save"
if "$tsc" --check-savegame "$scratch/invalid-waypoint.tscsav" "$scratch/overflow-waypoint.save" > "$scratch/waypoints.log" 2>&1; then
    cat "$scratch/waypoints.log"
    exit 1
fi
grep -Fq 'invalid-waypoint.tscsav: Invalid overworld waypoint index' "$scratch/waypoints.log"
grep -Fq 'overflow-waypoint.save: Invalid overworld waypoint index' "$scratch/waypoints.log"

sed '/^<\/Savegame>$/i\
  <Overworld_Data><Property Name="current_waypoint" Value="1"/></Overworld_Data>' \
    "$scratch/legacy.save" > "$scratch/duplicate-legacy-overworld.save"
if "$tsc" --check-savegame "$scratch/duplicate-legacy-overworld.save" > "$scratch/legacy-overworld.log" 2>&1; then
    cat "$scratch/legacy-overworld.log"
    exit 1
fi
grep -Fq 'duplicate-legacy-overworld.save: Duplicate legacy overworld section' "$scratch/legacy-overworld.log"




for access in 0 1 broken; do
    sed "/^<\/savegame>$/i\\
  <overworld><property name=\"world_id\" value=\"campaign.xml\"/><waypoint><property name=\"destination\" value=\"demo\"/><property name=\"access\" value=\"$access\"/></waypoint></overworld>" \
        "$scratch/current save.tscsav" > "$scratch/waypoint-access-$access.tscsav"
done
"$tsc" --check-savegame "$scratch/waypoint-access-0.tscsav" "$scratch/waypoint-access-1.tscsav"
if "$tsc" --check-savegame "$scratch/waypoint-access-broken.tscsav" > "$scratch/waypoint-access.log" 2>&1; then
    cat "$scratch/waypoint-access.log"
    exit 1
fi
grep -Fq 'waypoint-access-broken.tscsav: Invalid saved waypoint access flag' "$scratch/waypoint-access.log"

sed 's|<property name="access" value="1"/>|<property name="access" value="1"/><property name="waypoint_uid" value="12extra"/>|' \
    "$scratch/waypoint-access-1.tscsav" > "$scratch/invalid-progress-uid.tscsav"
sed '/name="overworld_current_waypoint"/a\
    <property name="overworld_waypoint_destination" value="demo"/>\
    <property name="overworld_waypoint_uid" value="2147483648"/>' \
    "$scratch/current save.tscsav" > "$scratch/invalid-active-uid.tscsav"
if "$tsc" --check-savegame "$scratch/invalid-progress-uid.tscsav" "$scratch/invalid-active-uid.tscsav" \
        > "$scratch/waypoint-uids.log" 2>&1; then
    cat "$scratch/waypoint-uids.log"
    exit 1
fi
grep -Fq 'invalid-progress-uid.tscsav: Invalid saved waypoint UID' "$scratch/waypoint-uids.log"
grep -Fq 'invalid-active-uid.tscsav: Invalid saved waypoint UID' "$scratch/waypoint-uids.log"
sed 's/value="2147483648"/value="-1"/' "$scratch/invalid-active-uid.tscsav" > "$scratch/unspecified-active-uid.tscsav"
"$tsc" --check-savegame "$scratch/unspecified-active-uid.tscsav"

for lock in 0 1 broken; do
    sed "s|</waypoint>|<property name=\"waypoint_exit_0_locked\" value=\"$lock\"/></waypoint>|" \
        "$scratch/waypoint-access-1.tscsav" > "$scratch/exit-lock-$lock.tscsav"
done
"$tsc" --check-savegame "$scratch/exit-lock-0.tscsav" "$scratch/exit-lock-1.tscsav"
if "$tsc" --check-savegame "$scratch/exit-lock-broken.tscsav" > "$scratch/exit-lock.log" 2>&1; then
    cat "$scratch/exit-lock.log"
    exit 1
fi
grep -Fq 'exit-lock-broken.tscsav: Invalid saved waypoint exit lock' "$scratch/exit-lock.log"

sed 's/name="state" value="0"/name="state" value="999"/' "$scratch/current save.tscsav" > "$scratch/invalid.tscsav"
sed 's/name="version" value="12"/name="version" value="13"/' "$scratch/current save.tscsav" > "$scratch/future.tscsav"
sed 's|</information>|<Property Name="version" Value="12"/></information>|' "$scratch/future.tscsav" > "$scratch/duplicate-version.tscsav"
printf '%s\n' '<savegame><player>' > "$scratch/truncated.tscsav"

if "$tsc" --check-savegame "$scratch/invalid.tscsav" "$scratch/missing.tscsav" \
        "$scratch/truncated.tscsav" "$scratch/future.tscsav" "$scratch/duplicate-version.tscsav" \
        "$scratch/current save.tscsav" > "$scratch/mixed.log" 2>&1; then
    cat "$scratch/mixed.log"
    exit 1
fi
grep -Fq 'invalid.tscsav: Invalid player form or movement state' "$scratch/mixed.log"
grep -Fq 'missing.tscsav: Cannot read savegame' "$scratch/mixed.log"
grep -Fq 'truncated.tscsav:' "$scratch/mixed.log"
grep -Fq 'future.tscsav: Unsupported savegame version 13 (supported through 12)' "$scratch/mixed.log"
grep -Fq 'duplicate-version.tscsav: Duplicate savegame version' "$scratch/mixed.log"
grep -Fq 'current save.tscsav: savegame version 12' "$scratch/mixed.log"

sed 's|</information>|<property name="level_engine_version" value="999"/></information>|' \
    "$scratch/current save.tscsav" > "$scratch/future-level-engine.tscsav"
sed 's|</information>|<Property Name="level_engine_version" Value="48"/></information>|' \
    "$scratch/future-level-engine.tscsav" > "$scratch/duplicate-level-engine.tscsav"
if "$tsc" --check-savegame "$scratch/future-level-engine.tscsav" "$scratch/duplicate-level-engine.tscsav" \
        > "$scratch/level-engines.log" 2>&1; then
    cat "$scratch/level-engines.log"
    exit 1
fi
grep -Fq 'future-level-engine.tscsav: Unsupported savegame level engine version 999' "$scratch/level-engines.log"
grep -Fq 'duplicate-level-engine.tscsav: Duplicate savegame level engine version' "$scratch/level-engines.log"

sed 's/name="lives" value="3"/name="lives" value="3extra"/' "$scratch/current save.tscsav" > "$scratch/bad-lives.tscsav"
sed 's/name="goldpieces" value="0"/name="goldpieces" value="99999999999999"/' "$scratch/current save.tscsav" > "$scratch/bad-jewels.tscsav"
sed '/name="lives"/a\
    <property name="points" value="1200extra"/>' "$scratch/current save.tscsav" > "$scratch/bad-points.tscsav"
sed 's/name="lives" value="3"/name="lives" value="-2147483649"/' "$scratch/current save.tscsav" > "$scratch/underflow-lives.tscsav"
sed 's/name="lives" value="3"/name="lives" value=" -1 "/' "$scratch/current save.tscsav" > "$scratch/signed-lives.tscsav"
sed 's/name="lives" value="3"/name="lives" value="4294967295"/' "$scratch/current save.tscsav" > "$scratch/wrapped-lives.tscsav"
if "$tsc" --check-savegame "$scratch/bad-lives.tscsav" "$scratch/bad-jewels.tscsav" \
        "$scratch/bad-points.tscsav" "$scratch/underflow-lives.tscsav" "$scratch/signed-lives.tscsav" "$scratch/wrapped-lives.tscsav" > "$scratch/counters.log" 2>&1; then
    cat "$scratch/counters.log"
    exit 1
fi
grep -Fq "bad-lives.tscsav: Invalid player counter 'lives'" "$scratch/counters.log"
grep -Fq "bad-jewels.tscsav: Invalid player counter 'goldpieces'" "$scratch/counters.log"
grep -Fq "bad-points.tscsav: Invalid player counter 'points'" "$scratch/counters.log"
grep -Fq "underflow-lives.tscsav: Invalid player counter 'lives'" "$scratch/counters.log"
grep -Fq 'signed-lives.tscsav: savegame version 12' "$scratch/counters.log"
grep -Fq 'wrapped-lives.tscsav: savegame version 12' "$scratch/counters.log"

for time in 4294967295 4294967296 -1 42extra; do
    sed "/name=\"lives\"/a\\
    <property name=\"level_time\" value=\"$time\"/>" "$scratch/current save.tscsav" > "$scratch/level-time-$time.tscsav"
done
"$tsc" --check-savegame "$scratch/level-time-4294967295.tscsav"
if "$tsc" --check-savegame "$scratch/level-time-4294967296.tscsav" "$scratch/level-time--1.tscsav" \
        "$scratch/level-time-42extra.tscsav" > "$scratch/level-time.log" 2>&1; then
    cat "$scratch/level-time.log"
    exit 1
fi
for time in 4294967296 -1 42extra; do
    grep -Fq "level-time-$time.tscsav: Invalid level time" "$scratch/level-time.log"
done

for timestamp in 1700000000 -1 1700000000extra 9223372036854775807 18446744073709551616; do
    sed "s|</information>|<property name=\"save_time\" value=\"$timestamp\"/></information>|" \
        "$scratch/current save.tscsav" > "$scratch/save-time-$timestamp.tscsav"
done
"$tsc" --check-savegame "$scratch/save-time-1700000000.tscsav"
if "$tsc" --check-savegame "$scratch/save-time--1.tscsav" "$scratch/save-time-1700000000extra.tscsav" \
        "$scratch/save-time-9223372036854775807.tscsav" "$scratch/save-time-18446744073709551616.tscsav" > "$scratch/save-time.log" 2>&1; then
    cat "$scratch/save-time.log"
    exit 1
fi
for timestamp in -1 1700000000extra 9223372036854775807 18446744073709551616; do
    grep -Fq "save-time-$timestamp.tscsav: Invalid save timestamp" "$scratch/save-time.log"
done

add_scoped_values() {
    sed "/^<\/savegame>$/i\\
  $2" "$scratch/current save.tscsav" > "$scratch/$1"
}
add_scoped_values 'scoped-value.tscsav' '<scoped_value scope="global" key="a2V5" value="-9223372036854775808"/>'
add_scoped_values 'bad-scoped-value.tscsav' '<scoped_value scope="global" key="a2V5" value="15extra"/>'
add_scoped_values 'bad-scoped-level.tscsav' '<scoped_value scope="persistent" key="a2V5" value="15" level="!"/>'
add_scoped_values 'duplicate-scoped-value.tscsav' '<scoped_value scope="scene" key="a2V5" value="1"/><scoped_value scope="scene" key="a2V5" value="2"/>'
"$tsc" --check-savegame "$scratch/scoped-value.tscsav"
if "$tsc" --check-savegame "$scratch/bad-scoped-value.tscsav" "$scratch/bad-scoped-level.tscsav" \
        "$scratch/duplicate-scoped-value.tscsav" > "$scratch/scoped-values.log" 2>&1; then
    cat "$scratch/scoped-values.log"
    exit 1
fi
grep -Fq 'bad-scoped-value.tscsav: Invalid saved scoped value' "$scratch/scoped-values.log"
grep -Fq 'bad-scoped-level.tscsav: Invalid level for saved persistent value' "$scratch/scoped-values.log"
grep -Fq 'duplicate-scoped-value.tscsav: Duplicate saved scoped value' "$scratch/scoped-values.log"

add_player_motion() {
    sed "s|</player>|$2</player>|" "$scratch/current save.tscsav" > "$scratch/$1"
}
add_player_motion 'player-motion.tscsav' '<property name="player_velx" value="-1.25"/><property name="player_vely" value="2"/><property name="player_on_ground" value="0"/><property name="blocked_warp_exits" value="20 21"/>'
add_player_motion 'partial-player-velocity.tscsav' '<property name="player_velx" value="3"/>'
add_player_motion 'bad-player-velocity.tscsav' '<property name="player_velx" value="nan"/><property name="player_vely" value="2"/>'
add_player_motion 'bad-player-ground.tscsav' '<property name="player_on_ground" value="2"/>'
add_player_motion 'bad-blocked-exits.tscsav' '<property name="blocked_warp_exits" value="20 21bad"/>'
add_player_motion 'player-gravity.tscsav' '<property name="player_gravity" value="2"/><property name="player_direction" value="0"/><property name="player_gravity_tuning" value="0.5 12.25 1"/>'
add_player_motion 'bad-player-gravity.tscsav' '<property name="player_gravity" value="4"/>'
add_player_motion 'bad-player-direction.tscsav' '<property name="player_direction" value="2"/>'
add_player_motion 'bad-gravity-tuning.tscsav' '<property name="player_gravity_tuning" value="1 5.51"/>'
"$tsc" --check-savegame "$scratch/player-gravity.tscsav"
if "$tsc" --check-savegame "$scratch/bad-player-gravity.tscsav" "$scratch/bad-player-direction.tscsav" \
        "$scratch/bad-gravity-tuning.tscsav" > "$scratch/player-gravity.log" 2>&1; then
    cat "$scratch/player-gravity.log"
    exit 1
fi
grep -Fq 'bad-player-gravity.tscsav: Invalid saved player gravity direction' "$scratch/player-gravity.log"
grep -Fq 'bad-player-direction.tscsav: Invalid saved player facing direction' "$scratch/player-gravity.log"
grep -Fq 'bad-gravity-tuning.tscsav: Invalid saved player gravity tuning' "$scratch/player-gravity.log"
"$tsc" --check-savegame "$scratch/player-motion.tscsav"
if "$tsc" --check-savegame "$scratch/partial-player-velocity.tscsav" "$scratch/bad-player-velocity.tscsav" \
        "$scratch/bad-player-ground.tscsav" "$scratch/bad-blocked-exits.tscsav" > "$scratch/player-motion.log" 2>&1; then
    cat "$scratch/player-motion.log"
    exit 1
fi
grep -Fq 'partial-player-velocity.tscsav: Invalid saved player velocity' "$scratch/player-motion.log"
grep -Fq 'bad-player-velocity.tscsav: Invalid saved player velocity' "$scratch/player-motion.log"
grep -Fq 'bad-player-ground.tscsav: Invalid saved player ground contact' "$scratch/player-motion.log"
grep -Fq 'bad-blocked-exits.tscsav: Invalid saved blocked warp exit' "$scratch/player-motion.log"

make_snapshot() {
    local save="$1" level="$2" xml="$3"
    local encoded
    encoded="$(printf '%s' "$xml" | base64 | tr -d '\n')"
    sed '$d' "$scratch/current save.tscsav" > "$save"
    cat >> "$save" <<XML
  <level>
    <property name="level_name" value="snapshot"/>
    <property name="source_filename" value="$level"/>
    <property name="level_source" value="$encoded"/>
  </level>
</savegame>
XML
}

make_snapshot "$scratch/snapshot.tscsav" 'snapshot.tsclvl' '<level/>'
sed '/name="overworld_active_id"/d
/name="level_name" value="snapshot"/a\
    <property name="player_posx" value="40"/>\
    <property name="player_posy" value="-100"/>' "$scratch/snapshot.tscsav" > "$scratch/active-snapshot.tscsav"
"$tsc" --check-savegame "$scratch/active-snapshot.tscsav"

make_snapshot "$scratch/malformed-snapshot.tscsav" 'snapshot.tsclvl' '<level>'
make_snapshot "$scratch/nested-snapshot.tscsav" 'nested/snapshot.tsclvl' '<level/>'
make_snapshot "$scratch/future-snapshot.tscsav" 'snapshot.tsclvl' '<level><information><property name="engine_version" value="999"/></information></level>'
for type in 0 1extra; do
    sed "/^  <\/level>$/i\\
    <objects_data><object><property name=\"type\" value=\"$type\"/></object></objects_data>" \
        "$scratch/snapshot.tscsav" > "$scratch/object-type-$type.tscsav"
done
"$tsc" --check-savegame "$scratch/object-type-0.tscsav"
if "$tsc" --check-savegame "$scratch/object-type-1extra.tscsav" > "$scratch/object-type.log" 2>&1; then
    cat "$scratch/object-type.log"
    exit 1
fi
grep -Fq 'object-type-1extra.tscsav: Invalid saved level object type' "$scratch/object-type.log"

sed '/^  <\/level>$/i\
    <spawned_objects><crate><object><property name="type" value="0"/></object><object><property name="type" value="1"/></object></crate></spawned_objects>' \
    "$scratch/snapshot.tscsav" > "$scratch/duplicate-spawned-state.tscsav"
if "$tsc" --check-savegame "$scratch/duplicate-spawned-state.tscsav" > "$scratch/spawned-state.log" 2>&1; then
    cat "$scratch/spawned-state.log"
    exit 1
fi
grep -Fq 'duplicate-spawned-state.tscsav: Duplicate runtime state for spawned object' "$scratch/spawned-state.log"

make_snapshot "$scratch/authored-object.tscsav" 'snapshot.tsclvl' '<level><crate/><settings/></level>'
state='<object><property name="type" value="71"/><property name="authored_tag" value="1"/><property name="authored_part" value="1"/></object>'
add_authored_state() {
    sed "/^  <\/level>$/i\\
    $2" "$scratch/authored-object.tscsav" > "$scratch/$1"
}
add_authored_state 'snapshot-object-state.tscsav' "<objects_data>$state</objects_data>"
add_authored_state 'partial-object-key.tscsav' '<objects_data><object><property name="type" value="71"/><property name="authored_tag" value="1"/></object></objects_data>'
add_authored_state 'duplicate-object-key.tscsav' "<objects_data>$state$state</objects_data>"
add_authored_state 'removed-object-state.tscsav' "<property name=\"removed_authored_objects\" value=\"1 1\"/><objects_data>$state</objects_data>"
"$tsc" --check-savegame "$scratch/snapshot-object-state.tscsav"
if "$tsc" --check-savegame "$scratch/partial-object-key.tscsav" "$scratch/duplicate-object-key.tscsav" \
        "$scratch/removed-object-state.tscsav" > "$scratch/authored-state.log" 2>&1; then
    cat "$scratch/authored-state.log"
    exit 1
fi
grep -Fq 'partial-object-key.tscsav: Invalid authored object identity' "$scratch/authored-state.log"
grep -Fq 'duplicate-object-key.tscsav: Conflicting authored object state' "$scratch/authored-state.log"
grep -Fq 'removed-object-state.tscsav: Conflicting authored object state' "$scratch/authored-state.log"

unmapped_state="${state/authored_tag\" value=\"1/authored_tag\" value=\"999}"
add_authored_state 'missing-object-tag.tscsav' "<objects_data>$unmapped_state</objects_data>"
non_object_state="${state/authored_tag\" value=\"1/authored_tag\" value=\"2}"
add_authored_state 'non-object-tag.tscsav' "<objects_data>$non_object_state</objects_data>"
add_authored_state 'missing-removed-tag.tscsav' '<property name="removed_authored_objects" value="999 1"/>'
if "$tsc" --check-savegame "$scratch/missing-object-tag.tscsav" "$scratch/missing-removed-tag.tscsav" "$scratch/non-object-tag.tscsav" \
        > "$scratch/unknown-object-tags.log" 2>&1; then
    cat "$scratch/unknown-object-tags.log"
    exit 1
fi
grep -Fq 'missing-object-tag.tscsav: Unknown authored object tag 999' "$scratch/unknown-object-tags.log"
grep -Fq 'missing-removed-tag.tscsav: Unknown authored object tag 999' "$scratch/unknown-object-tags.log"
grep -Fq 'non-object-tag.tscsav: Unknown authored object tag 2' "$scratch/unknown-object-tags.log"

# Legacy object IDs stay readable after runtime type tags are removed.
class_source='<level>
  <sprite/>
  <enemy><property name="type" value="furball"/></enemy>
  <enemy><property name="type" value="furball"/><property name="color" value="black"/></enemy>
  <item><property name="type" value="jumping_jewel"/></item>
  <item><property name="type" value="falling_jewel"/></item>
</level>'
make_snapshot "$scratch/class-ids.tscsav" 'snapshot.tsclvl' "$class_source"
sed '/^  <\/level>$/i\
    <objects_data>\
      <object><property name="type" value="0"/><property name="authored_tag" value="1"/><property name="authored_part" value="1"/></object>\
      <object><property name="type" value="10"/><property name="authored_tag" value="2"/><property name="authored_part" value="1"/></object>\
      <object><property name="type" value="62"/><property name="authored_tag" value="3"/><property name="authored_part" value="1"/></object>\
      <object><property name="type" value="22"/><property name="authored_tag" value="4"/><property name="authored_part" value="1"/></object>\
      <object><property name="type" value="48"/><property name="authored_tag" value="5"/><property name="authored_part" value="1"/></object>\
    </objects_data>' "$scratch/class-ids.tscsav" > "$scratch/legacy-class-ids.tscsav"
"$tsc" --check-savegame "$scratch/legacy-class-ids.tscsav"

sed '/^  <\/level>$/i\
    <mruby_data><script_data><script_data_entry type="string" name_base64="YQA=" value_base64="AGI="/></script_data></mruby_data>' \
    "$scratch/snapshot.tscsav" > "$scratch/encoded-script-state.tscsav"
"$tsc" --check-savegame "$scratch/encoded-script-state.tscsav"
for attribute in name_base64 value_base64; do
    sed "/^  <\/level>$/i\\
    <mruby_data><script_data><script_data_entry type=\"string\" $attribute=\"!\"/></script_data></mruby_data>" \
        "$scratch/snapshot.tscsav" > "$scratch/invalid-script-$attribute.tscsav"
done
if "$tsc" --check-savegame "$scratch/invalid-script-name_base64.tscsav" "$scratch/invalid-script-value_base64.tscsav" \
        > "$scratch/script-state.log" 2>&1; then
    cat "$scratch/script-state.log"
    exit 1
fi
grep -Fq 'invalid-script-name_base64.tscsav: Invalid encoded key in saved script state' "$scratch/script-state.log"
grep -Fq 'invalid-script-value_base64.tscsav: Invalid encoded value in saved script state' "$scratch/script-state.log"

# Repeat the snapshot under a different saved name but the same source filename.
{
    sed '$d' "$scratch/snapshot.tscsav"
    sed -n '/^  <level>$/,/^  <\/level>$/p' "$scratch/snapshot.tscsav" |
        sed 's/name="level_name" value="snapshot"/name="level_name" value="another-name"/'
    printf '%s\n' '</savegame>'
} > "$scratch/duplicate-snapshot.tscsav"
sed '/name="level_name" value="another-name"/a\
    <property name="source_user_level" value="1"/>' "$scratch/duplicate-snapshot.tscsav" > "$scratch/distinct-snapshots.tscsav"
if "$tsc" --check-savegame "$scratch/duplicate-snapshot.tscsav" > "$scratch/duplicate.log" 2>&1; then
    cat "$scratch/duplicate.log"
    exit 1
fi
grep -Fq "Duplicate level snapshot filename 'snapshot.tsclvl'" "$scratch/duplicate.log"
"$tsc" --check-savegame "$scratch/distinct-snapshots.tscsav"

sed '/name="level_source"/d' "$scratch/snapshot.tscsav" > "$scratch/incomplete-snapshot.tscsav"
sed '/name="source_filename"/a\
    <property name="source_user_level" value="2"/>' "$scratch/snapshot.tscsav" > "$scratch/bad-snapshot-origin.tscsav"
sed '/name="source_filename"/a\
    <property name="removed_authored_objects" value="2 1 4"/>' "$scratch/snapshot.tscsav" > "$scratch/incomplete-removed-objects.tscsav"
if "$tsc" --check-savegame "$scratch/incomplete-snapshot.tscsav" "$scratch/bad-snapshot-origin.tscsav" \
        "$scratch/incomplete-removed-objects.tscsav" > "$scratch/snapshot-metadata.log" 2>&1; then
    cat "$scratch/snapshot-metadata.log"
    exit 1
fi
grep -Fq 'incomplete-snapshot.tscsav: Missing embedded source' "$scratch/snapshot-metadata.log"
grep -Fq 'bad-snapshot-origin.tscsav: Invalid level snapshot origin' "$scratch/snapshot-metadata.log"
grep -Fq 'incomplete-removed-objects.tscsav: Invalid removed object list' "$scratch/snapshot-metadata.log"

if "$tsc" --check-savegame "$scratch/malformed-snapshot.tscsav" "$scratch/nested-snapshot.tscsav" \
        "$scratch/future-snapshot.tscsav" "$scratch/snapshot.tscsav" > "$scratch/snapshots.log" 2>&1; then
    cat "$scratch/snapshots.log"
    exit 1
fi
grep -Fq 'malformed-snapshot.tscsav: Malformed level XML in snapshot.tsclvl' "$scratch/snapshots.log"
grep -Fq 'nested-snapshot.tscsav: Invalid level snapshot filename' "$scratch/snapshots.log"
grep -q 'future-snapshot.tscsav:.*999' "$scratch/snapshots.log"
grep -Fq 'snapshot.tscsav: savegame version 12' "$scratch/snapshots.log"

if "$tsc" --check-savegame > "$scratch/usage.log" 2>&1; then
    exit 1
fi
grep -Fq -- '--check-savegame requires at least one savegame file' "$scratch/usage.log"
echo "Savegame validation accepts current and legacy files and reports rejected files."
