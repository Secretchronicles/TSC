#!/usr/bin/env bash
# Verify the headless level upgrade tool against the shipped artwork migrations.
set -euo pipefail

if [[ $# != 1 ]]; then
    echo "Usage: $0 /path/to/tsc" >&2
    exit 2
fi
tsc=$1
scratch=$(mktemp -d "${TMPDIR:-/tmp}/tsc-level-upgrade.XXXXXX")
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

case "$(uname -s)" in
    Darwin|Linux|*BSD)
        if failure=$( (
            trap '' XFSZ
            ulimit -f 0
            "$tsc" --upgrade-level "$scratch/old.smclvl" 2>&1 > "$scratch/unwritable.tsclvl"
        )); then
            echo "Expected conversion to fail when standard output cannot be written" >&2
            exit 1
        fi
        [[ "$failure" == *'Cannot write upgraded level to standard output.'* ]]
        test ! -s "$scratch/unwritable.tsclvl"

        mkfifo "$scratch/pipe.tsclvl"
        ln -s "pipe.tsclvl" "$scratch/pipe-link.tsclvl"
        ln -s "new.tsclvl" "$scratch/level-link.tsclvl"
        if "$tsc" --check-level "$scratch/pipe.tsclvl" "$scratch/pipe-link.tsclvl" \
                "$scratch/level-link.tsclvl" > "$scratch/checked-special.log" 2>&1; then
            echo "Expected the level checker to reject named pipes" >&2
            exit 1
        fi
        test "$(grep -c 'Cannot read level:' "$scratch/checked-special.log")" -eq 2
        grep -q 'level-link.tsclvl: engine version 48' "$scratch/checked-special.log"
        ;;
esac
grep -q 'pipes/grey/ver_1.png' "$scratch/new.tsclvl"
grep -q 'ground/underground/switch/blue_active.png' "$scratch/new.tsclvl"
grep -q 'name="posy" value="-230"' "$scratch/new.tsclvl"
grep -Fq '<![CDATA[$left = 1 < 2]]>' "$scratch/new.tsclvl"
grep -q '<custom property="retained"/>' "$scratch/new.tsclvl"
grep -q 'Keep authored comments' "$scratch/new.tsclvl"

cat > "$scratch/nested.smclvl" <<'XML'
<Level>
  <information><Property name="engine_version" value="21"/></information>
  <player>
    <property name="posx" value="144"/>
    <notes><property name="posy" value="999"/></notes>
    <property name="posy" value="400"/>
  </player>
  <notes>
    <information><property name="engine_version" value="1000"/></information>
    <script><![CDATA[raise "these notes are not a level script"]]></script>
  </notes>
  <script><![CDATA[$left = 1 < 2]]></script>
</Level>
XML
"$tsc" --check-level "$scratch/nested.smclvl" | grep -q 'engine version 21'
"$tsc" --upgrade-level "$scratch/nested.smclvl" > "$scratch/nested.tsclvl"
"$tsc" --check-level "$scratch/nested.tsclvl" | grep -q 'engine version 48'
grep -q 'name="engine_version" value="1000"' "$scratch/nested.tsclvl"
grep -q 'name="posy" value="-200"' "$scratch/nested.tsclvl"
grep -Fq '<![CDATA[$left = 1 < 2]]>' "$scratch/nested.tsclvl"

cat > "$scratch/stray-properties.smclvl" <<'XML'
<level>
  <property><property name="engine_version" value="999"/></property>
  <information><property name="engine_version" value="21"/></information>
  <Property><property name="posx" value="999"/></Property>
  <player><property name="posy" value="400"/></player>
</level>
XML
"$tsc" --check-level "$scratch/stray-properties.smclvl" | grep -q 'engine version 21'
"$tsc" --upgrade-level "$scratch/stray-properties.smclvl" > "$scratch/stray-properties.tsclvl"
"$tsc" --check-level "$scratch/stray-properties.tsclvl" | grep -q 'engine version 48'
grep -q '<property name="engine_version" value="999"' "$scratch/stray-properties.tsclvl"
grep -q 'name="posy" value="-200"' "$scratch/stray-properties.tsclvl"

artwork="$scratch/Custom Gold.png"
if command -v cygpath >/dev/null 2>&1; then
    artwork="$(cygpath -m "$artwork")"
fi
artwork="$(printf '%s' "$artwork" | sed 's/&/\&amp;/g; s/"/\&quot;/g; s/</\&lt;/g')"
cat > "$scratch/absolute-artwork.smclvl" <<XML
<level>
  <information><property name="engine_version" value="21"/></information>
  <sprite><property name="image" value="$artwork"/><property name="posy" value="400"/></sprite>
  <moving_platform><property name="image_top_left" value="$artwork"/></moving_platform>
  <particle_emitter><property name="file" value="$artwork"/></particle_emitter>
  <global_effect><property name="image" value="$artwork"/></global_effect>
</level>
XML
"$tsc" --upgrade-level "$scratch/absolute-artwork.smclvl" > "$scratch/absolute-artwork.tsclvl"
"$tsc" --check-level "$scratch/absolute-artwork.tsclvl" | grep -q 'engine version 48'
test "$(grep -o 'Custom Gold.png' "$scratch/absolute-artwork.tsclvl" | wc -l)" -eq 4
grep -q 'name="posy" value="-206"' "$scratch/absolute-artwork.tsclvl"
"$tsc" --upgrade-level "$scratch/absolute-artwork.tsclvl" > "$scratch/absolute-again.tsclvl"
cmp "$scratch/absolute-artwork.tsclvl" "$scratch/absolute-again.tsclvl"

case "$(uname -s)" in
    Darwin|Linux|*BSD)
        bundled_data="$scratch/bundled-data"
        mkdir -p "$bundled_data/pixmaps"
        pixmaps="$(printf '%s' "$bundled_data/pixmaps" | sed 's/&/\&amp;/g; s/"/\&quot;/g; s/</\&lt;/g')"
        cat > "$scratch/absolute-bundled.smclvl" <<XML
<level>
  <information><property name="engine_version" value="21"/></information>
  <sprite><property name="image" value="$pixmaps/pipes/green/ver.png"/><property name="posx" value="20"/></sprite>
  <moving_platform><property name="image_top_left" value="$pixmaps/slider/grey_1/slider_left.png"/></moving_platform>
  <particle_emitter><property name="file" value="$pixmaps/animation/fire_1/4.png"/></particle_emitter>
  <global_effect><property name="image" value="$pixmaps/animation/fire_1/4.png"/></global_effect>
</level>
XML
        TSC_DATA_DIR="$bundled_data" "$tsc" --upgrade-level "$scratch/absolute-bundled.smclvl" \
            > "$scratch/absolute-bundled.tsclvl"
        grep -q 'name="image" value="pipes/grey/ver_1.png".*name="posx" value="14"' "$scratch/absolute-bundled.tsclvl"
        grep -q 'name="image_top_left" value="ground/green_1/slider/1/brown/left.png"' "$scratch/absolute-bundled.tsclvl"
        test "$(grep -c 'name="particle_image" value="animation/particles/fire_4.png"' "$scratch/absolute-bundled.tsclvl")" -eq 2
        ;;
esac

cat > "$scratch/old-effects.smclvl" <<'XML'
<level>
  <information><Property name="engine_version" value="35"/></information>
  <levelexit><property name="motion" value="1"/><property name="posy" value="-230"/></levelexit>
  <particle_emitter><property name="file" value="animation\fire_1\1.png"/></particle_emitter>
  <particle_emitter><property name="image" value="animation/particles/light.png"/></particle_emitter>
  <global_effect><property name="image" value="animation\fire_1\4.png"/><property name="type" value="0"/><property name="rect_y" value="100"/><property name="pos_y" value="5"/><property name="clip_h" value="3"/></global_effect>
</level>
XML
"$tsc" --upgrade-level "$scratch/old-effects.smclvl" > "$scratch/new-effects.tsclvl"
"$tsc" --check-level "$scratch/new-effects.tsclvl" | grep -q 'engine version 48'
grep -q 'name="camera_motion" value="2"' "$scratch/new-effects.tsclvl"
grep -q 'name="posy" value="-230"' "$scratch/new-effects.tsclvl"
grep -q 'name="particle_image" value="animation/particles/fire_1.png"' "$scratch/new-effects.tsclvl"
grep -q 'name="particle_image" value="animation/particles/fire_4.png"' "$scratch/new-effects.tsclvl"
test "$(grep -o '<particle_emitter>' "$scratch/new-effects.tsclvl" | wc -l)" -eq 3
if grep -Eq '<global_effect>|name="(rect_y|pos_y)"' "$scratch/new-effects.tsclvl"; then
    exit 1
fi
grep -q 'name="posy" value="-500"' "$scratch/new-effects.tsclvl"
grep -q 'name="quota" value="0"' "$scratch/new-effects.tsclvl"
grep -q 'name="emitter_based_on_camera_pos" value="1"' "$scratch/new-effects.tsclvl"
grep -q 'name="clip_w" value="800"' "$scratch/new-effects.tsclvl"
grep -q 'name="clip_h" value="500"' "$scratch/new-effects.tsclvl"
"$tsc" --upgrade-level "$scratch/new-effects.tsclvl" > "$scratch/effects-again.tsclvl"
cmp "$scratch/new-effects.tsclvl" "$scratch/effects-again.tsclvl"
grep -q 'name="particle_image" value="animation/particles/light.png"' "$scratch/new-effects.tsclvl"
if grep -Eq 'name="(motion|file)"' "$scratch/new-effects.tsclvl"; then
    echo "Legacy properties were retained in the converted file" >&2
    exit 1
fi

cat > "$scratch/old-exit-motion.smclvl" <<'XML'
<level>
  <information><property name="engine_version" value="35"/></information>
  <levelexit><property name="uid" value="1"/><property name="motion" value="2147483647"/><property name="camera_motion" value="2"/></levelexit>
  <levelexit><property name="uid" value="2"/><property name="motion" value="1px"/></levelexit>
  <levelexit><property name="uid" value="3"/><property name="motion" value="-1"/></levelexit>
  <levelexit><property name="uid" value="4"/><property name="motion" value="3"/></levelexit>
</level>
XML
"$tsc" --upgrade-level "$scratch/old-exit-motion.smclvl" > "$scratch/new-exit-motion.tsclvl"
grep -q '<levelexit>.*name="uid" value="1".*name="camera_motion" value="2"' "$scratch/new-exit-motion.tsclvl"
grep -q '<levelexit><property name="uid" value="2"/></levelexit>' "$scratch/new-exit-motion.tsclvl"
grep -q '<levelexit>.*name="uid" value="3".*name="camera_motion" value="0"' "$scratch/new-exit-motion.tsclvl"
grep -q '<levelexit>.*name="uid" value="4".*name="camera_motion" value="4"' "$scratch/new-exit-motion.tsclvl"
if grep -q 'name="motion"' "$scratch/new-exit-motion.tsclvl"; then
    echo "Legacy exit motion was retained in the converted file" >&2
    exit 1
fi

cat > "$scratch/old-origin.smclvl" <<'XML'
<level>
  <information><property name="engine_version" value="32"/></information>
  <settings><property name="cam_limit_h" value="1020"/></settings>
  <player><property name="posx" value="50"/></player>
  <sprite><property name="image" value="ground/green_1/ground/up.png"/><property name="posy" value="170"/></sprite>
  <particle_emitter><property name="pos_x" value="90"/><property name="pos_y" value="110"/><property name="posy" value="130"/><property name="size_x" value="25"/><property name="size_y" value="35"/></particle_emitter>
  <global_effect><property name="posy" value="150"/></global_effect>
  <path><property name="posy" value="190"/><property name="segment_0_y1" value="20"/></path>
  <moving_platform><property name="posy" value="210"/></moving_platform>
  <sound><property name="posy" value="220"/></sound>
  <sound><property name="posy" value="600.00006103515625"/></sound>
</level>
XML
"$tsc" --upgrade-level "$scratch/old-origin.smclvl" > "$scratch/new-origin.tsclvl"
"$tsc" --check-level "$scratch/new-origin.tsclvl" | grep -q 'engine version 48'
grep -q 'name="cam_limit_h" value="420' "$scratch/new-origin.tsclvl"
grep -q 'name="posy" value="-900' "$scratch/new-origin.tsclvl"
grep -q 'ground/green_3/ground/top/1.png' "$scratch/new-origin.tsclvl"
grep -q 'name="posy" value="-430' "$scratch/new-origin.tsclvl"
grep -q 'name="posy" value="-490' "$scratch/new-origin.tsclvl"
grep -q 'name="posx" value="90"' "$scratch/new-origin.tsclvl"
grep -q 'name="sizex" value="25"' "$scratch/new-origin.tsclvl"
grep -q 'name="sizey" value="35"' "$scratch/new-origin.tsclvl"
if grep -Eq 'name="(pos_[xy]|size_[xy])"' "$scratch/new-origin.tsclvl"; then
    exit 1
fi
grep -q 'name="posy" value="-600"' "$scratch/new-origin.tsclvl"
grep -q 'name="posy" value="-410' "$scratch/new-origin.tsclvl"
grep -q 'name="segment_0_y1" value="20"' "$scratch/new-origin.tsclvl"
grep -q 'name="posy" value="-390' "$scratch/new-origin.tsclvl"
grep -q 'name="posy" value="-380' "$scratch/new-origin.tsclvl"
grep -q 'name="posy" value="6.10351562e-05"' "$scratch/new-origin.tsclvl"
"$tsc" --upgrade-level "$scratch/new-origin.tsclvl" > "$scratch/origin-again.tsclvl"
cmp "$scratch/new-origin.tsclvl" "$scratch/origin-again.tsclvl"

cat > "$scratch/old-slider.smclvl" <<'XML'
<level>
  <information><property name="engine_version" value="31"/></information>
  <sprite><property name="image" value="slider/grey_1/slider_left.png"/><property name="posx" value="100.03125"/><property name="uid" value="41"/></sprite>
  <sprite><property name="image" value="ground/green_1/slider/1/brown/right.png"/><property name="posx" value="180"/><property name="uid" value="52"/></sprite>
  <moving_platform><property name="image_top_left" value="slider\grey_1\slider_left.png"/></moving_platform>
  <falling_platform><property name="image_top_right" value="slider/grey_1/slider_right.png"/><property name="time_fall" value="0.75"/><property name="speed" value="3"/><property name="uid" value="53"/></falling_platform>
  <falling_platform><property name="touch_time" value="10"/><property name="shake_time" value="4"/><property name="uid" value="54"/></falling_platform>
  <falling_platform><property name="time_fall" value="typo"/><property name="uid" value="55"/></falling_platform>
  <falling_platform><property name="time_fall" value="0.5s"/><property name="uid" value="56"/></falling_platform>
  <falling_platform><property name="time_fall" value="1e38"/><property name="uid" value="57"/></falling_platform>
  <falling_platform><property name="time_fall" value="0"/><property name="uid" value="58"/></falling_platform>
</level>
XML
"$tsc" --upgrade-level "$scratch/old-slider.smclvl" > "$scratch/new-slider.tsclvl"
"$tsc" --check-level "$scratch/new-slider.tsclvl" | grep -q 'engine version 48'
test "$(grep -o '<sprite>' "$scratch/new-slider.tsclvl" | wc -l)" -eq 4
grep -q '<sprite><property name="image" value="ground/green_1/slider/1/brown/middle.png"/><property name="posx" value="118.03125"/><property name="uid" value="41"/></sprite><sprite>' "$scratch/new-slider.tsclvl"
grep -q '<sprite><property name="image" value="ground/green_1/slider/1/brown/middle.png"/><property name="posx" value="180"/><property name="uid" value="52"/></sprite><sprite>.*name="posx" value="198"' "$scratch/new-slider.tsclvl"
grep -q 'name="image_top_left" value="ground/green_1/slider/1/brown/left.png"' "$scratch/new-slider.tsclvl"
grep -q 'name="image_top_right" value="ground/green_1/slider/1/brown/right.png"' "$scratch/new-slider.tsclvl"
test "$(grep -o '<moving_platform>' "$scratch/new-slider.tsclvl" | wc -l)" -eq 7
grep -q '<moving_platform>.*name="image_top_left" value="ground/green_1/slider/1/brown/left.png".*name="middle_img_count" value="5"' "$scratch/new-slider.tsclvl"
if grep -Eq '<falling_platform>|name="time_fall"' "$scratch/new-slider.tsclvl"; then
    exit 1
fi
grep -q '<moving_platform>.*name="speed" value="0".*name="uid" value="53".*name="shake_time" value="12".*name="touch_time" value="24.000000"' "$scratch/new-slider.tsclvl"
grep -q '<moving_platform>.*name="touch_time" value="48".*name="shake_time" value="12".*name="uid" value="54".*name="speed" value="0"' "$scratch/new-slider.tsclvl"
for uid in 55 56 57; do
    grep -q "<moving_platform>.*name=\"uid\" value=\"$uid\".*name=\"touch_time\" value=\"48\"" "$scratch/new-slider.tsclvl"
done
grep -q '<moving_platform>.*name="uid" value="58".*name="touch_time" value="0.000000"' "$scratch/new-slider.tsclvl"

cat > "$scratch/old-slider-count.smclvl" <<'XML'
<level>
  <information><property name="engine_version" value="21"/></information>
  <moving_platform><property name="uid" value="1"/><property name="image_top_left" value="slider/grey_1/slider_left.png"/><property name="middle_img_count" value="-3"/></moving_platform>
  <moving_platform><property name="uid" value="2"/><property name="image_top_left" value="slider/grey_1/slider_left.png"/><property name="middle_img_count" value="128"/></moving_platform>
  <moving_platform><property name="uid" value="3"/><property name="image_top_left" value="slider/grey_1/slider_left.png"/><property name="middle_img_count" value="2px"/></moving_platform>
  <moving_platform><property name="uid" value="4"/><property name="image_top_left" value="slider/grey_1/slider_left.png"/><property name="middle_img_count" value="2147483648"/></moving_platform>
</level>
XML
"$tsc" --upgrade-level "$scratch/old-slider-count.smclvl" > "$scratch/new-slider-count.tsclvl"
grep -q '<moving_platform>.*name="uid" value="1".*name="middle_img_count" value="1"' "$scratch/new-slider-count.tsclvl"
grep -q '<moving_platform>.*name="uid" value="2".*name="middle_img_count" value="128"' "$scratch/new-slider-count.tsclvl"
grep -q '<moving_platform>.*name="uid" value="3".*name="middle_img_count" value="5"' "$scratch/new-slider-count.tsclvl"
grep -q '<moving_platform>.*name="uid" value="4".*name="middle_img_count" value="5"' "$scratch/new-slider-count.tsclvl"

cat > "$scratch/old-slope.smclvl" <<'XML'
<level>
  <information><property name="engine_version" value="29"/></information>
  <sprite><property name="editor_group" value="42"/><property name="image" value="ground/yoshi_1/hill_up_2.png"/><property name="posx" value="100.03125"/><property name="uid" value="41"/></sprite>
</level>
XML
"$tsc" --upgrade-level "$scratch/old-slope.smclvl" > "$scratch/new-slope.tsclvl"
"$tsc" --check-level "$scratch/new-slope.tsclvl" | grep -q 'engine version 48'
test "$(grep -o '<sprite>' "$scratch/new-slope.tsclvl" | wc -l)" -eq 6
test "$(grep -o 'name="editor_group" value="42"' "$scratch/new-slope.tsclvl" | wc -l)" -eq 6
test "$(grep -o '2_blue_middle.png' "$scratch/new-slope.tsclvl" | wc -l)" -eq 4
grep -q '<sprite><property name="editor_group" value="42"/><property name="image" value="ground/jungle_1/slider/2_blue_middle.png"/><property name="posx" value="122.03125"/><property name="uid" value="41"/></sprite>' "$scratch/new-slope.tsclvl"
grep -q '2_blue_right.png"/><property name="posx" value="210.03125"' "$scratch/new-slope.tsclvl"

cat > "$scratch/old-enemies.smclvl" <<'XML'
<level>
  <information><property name="engine_version" value="25"/></information>
  <enemy><property name="type" value="jpiranha"/><property name="image_dir" value="enemy/jpiranha/blue/"/></enemy>
  <enemy><property name="type" value="gumba"/><property name="color" value="red"/></enemy>
  <enemy><property name="type" value="rex"/></enemy>
  <enemy><property name="type" value="turtleboss"/><property name="max_downgrade_time" value="125.5"/></enemy>
  <sprite><property name="image" value="blocks/pipe/connection_left_down.png"/></sprite>
</level>
XML
"$tsc" --upgrade-level "$scratch/old-enemies.smclvl" > "$scratch/new-enemies.tsclvl"
"$tsc" --check-level "$scratch/new-enemies.tsclvl" | grep -q 'engine version 48'
grep -q 'name="type" value="flyon".*name="image_dir" value="enemy/flyon/blue/"' "$scratch/new-enemies.tsclvl"
grep -q 'name="type" value="furball".*name="color" value="blue"' "$scratch/new-enemies.tsclvl"
grep -q 'name="type" value="krush"' "$scratch/new-enemies.tsclvl"
grep -q 'name="shell_time" value="125.5"' "$scratch/new-enemies.tsclvl"
grep -q 'blocks/pipe/connection/plastic_1/orange/right_up.png' "$scratch/new-enemies.tsclvl"
if grep -q 'max_downgrade_time' "$scratch/new-enemies.tsclvl"; then
    echo "Legacy shell time key was retained in the converted file" >&2
    exit 1
fi

cat > "$scratch/old-thromps.smclvl" <<'XML'
<level>
  <information><property name="engine_version" value="23"/></information>
  <enemy><property name="type" value="thromp"/></enemy>
  <enemy><property name="type" value="thromp"/><property name="max_distance" value="-8"/></enemy>
  <enemy><property name="type" value="thromp"/><property name="max_distance" value="145"/></enemy>
  <sprite><property name="image" value="ground/jungle_1/tree_type_1.png"/></sprite>
  <sprite><property name="image" value="ground/yoshi_1/rope_1_leftright.png"/></sprite>
</level>
XML
"$tsc" --upgrade-level "$scratch/old-thromps.smclvl" > "$scratch/new-thromps.tsclvl"
"$tsc" --check-level "$scratch/new-thromps.tsclvl" | grep -q 'engine version 48'
grep -q 'name="max_distance" value="236"' "$scratch/new-thromps.tsclvl"
grep -q 'name="max_distance" value="36"' "$scratch/new-thromps.tsclvl"
grep -q 'name="max_distance" value="181"' "$scratch/new-thromps.tsclvl"
grep -q 'ground/jungle_1/tree/1.png' "$scratch/new-thromps.tsclvl"
grep -q 'ground/jungle_2/rope_1_hor.png' "$scratch/new-thromps.tsclvl"

cat > "$scratch/old-offset.smclvl" <<'XML'
<level>
  <information><property name="engine_version" value="21"/></information>
  <settings><property name="lvl_music" value="story\theme_1.ogg"/></settings>
  <sound><property name="file" value="player\jump_small.ogg"/><property name="posy" value="400"/></sound>
  <path><property name="segment_0_x1" value="0"/><property name="segment_0_y1" value="0"/>
    <property name="segment_0_x2" value="100"/><property name="segment_0_y2" value="20"/>
    <property name="segment_0_camera_sound" value="player\jump_small.ogg"/>
    <property name="segment_0_camera_sound_percent" value="37"/>
  </path>
  <background><property name="type" value="2"/><property name="image" value="game\background\blue_hills_1.png"/></background>
  <sprite><property name="image" value="pipes\green\ver.png"/><property name="posx" value="20"/><property name="posy" value="400"/></sprite>
  <sprite><property name="image" value="pipes/blue/hor.png"/><property name="posx" value="30"/><property name="posy" value="400"/></sprite>
  <sprite><property name="image" value="hills/green_1/head.settings"/><property name="posy" value="400"/></sprite>
  <global_effect><property name="creation_speed" value="0.5"/></global_effect>
</level>
XML
"$tsc" --upgrade-level "$scratch/old-offset.smclvl" > "$scratch/new-offset.tsclvl"
"$tsc" --check-level "$scratch/new-offset.tsclvl" | grep -q 'engine version 48'
grep -q 'pipes/grey/ver_1.png".*name="posx" value="14".*name="posy" value="-206"' "$scratch/new-offset.tsclvl"
grep -q 'name="image" value="game/background/blue_hills_1.png"' "$scratch/new-offset.tsclvl"
grep -q 'pipes/blue/hor_1.png".*name="posx" value="30".*name="posy" value="-212"' "$scratch/new-offset.tsclvl"
grep -q 'hills/green_1/head.settings".*name="posy" value="-200' "$scratch/new-offset.tsclvl"
grep -q 'name="lvl_music" value="story/theme_1.ogg"' "$scratch/new-offset.tsclvl"
grep -q 'name="file" value="player/jump_small.ogg".*name="posy" value="-200' "$scratch/new-offset.tsclvl"
grep -q 'name="segment_0_camera_sound" value="player/jump_small.ogg"' "$scratch/new-offset.tsclvl"
grep -q 'name="segment_0_camera_sound_percent" value="37"' "$scratch/new-offset.tsclvl"
grep -q 'name="emitter_interval" value="0.064' "$scratch/new-offset.tsclvl"

cat > "$scratch/old-spawn.smclvl" <<'XML'
<level>
  <information><property name="save_time" value="123"/></information>
  <player><property name="posy" value="601.25"/></player>
  <global_effect><property name="lifetime_mod" value="30"/></global_effect>
</level>
XML
"$tsc" --upgrade-level "$scratch/old-spawn.smclvl" > "$scratch/new-spawn.tsclvl"
"$tsc" --check-level "$scratch/new-spawn.tsclvl" | grep -q 'engine version 48'
grep -q '<information><property name="save_time" value="123"/><property name="engine_version" value="48"/></information>' "$scratch/new-spawn.tsclvl"
grep -q '<player><property name="posy" value="59.25"' "$scratch/new-spawn.tsclvl"
grep -q 'name="time_to_live" value="9.000000"' "$scratch/new-spawn.tsclvl"

sed 's/<property name="save_time" value="123"\/>/<property name="engine_version" value="1.1"\/>/' "$scratch/old-spawn.smclvl" > "$scratch/old-spawn-11.smclvl"
"$tsc" --upgrade-level "$scratch/old-spawn-11.smclvl" > "$scratch/new-spawn-11.tsclvl"
grep -q '<player><property name="posy" value="-46.75"' "$scratch/new-spawn-11.tsclvl"

sed 's/value="40"/value="-1"/' "$scratch/original" > "$scratch/invalid-version.smclvl"
if "$tsc" --upgrade-level "$scratch/invalid-version.smclvl" > "$scratch/refused" 2>"$scratch/error"; then
    echo "Unexpected conversion of an invalid engine version" >&2
    exit 1
fi
test ! -s "$scratch/refused"
grep -q 'Invalid level engine version' "$scratch/error"

# Legacy decimal versions are accepted, but modern version numbers are integers.
for version in 47.5 48.000001 48.0; do
    sed "s/value=\"40\"/value=\"$version\"/" "$scratch/original" > "$scratch/fractional-version.smclvl"
    for operation in --check-level --upgrade-level; do
        if "$tsc" "$operation" "$scratch/fractional-version.smclvl" > "$scratch/refused" 2> "$scratch/error"; then
            echo "Unexpected acceptance of a non-integer modern engine version: $version" >&2
            exit 1
        fi
        test ! -s "$scratch/refused"
        grep -q 'Invalid level engine version' "$scratch/error"
    done
done

# Only an omitted version denotes the oldest format.
sed 's/value="40"/value=""/' "$scratch/original" > "$scratch/empty-version.smclvl"
for operation in --check-level --upgrade-level; do
    if "$tsc" "$operation" "$scratch/empty-version.smclvl" > "$scratch/refused" 2> "$scratch/error"; then
        echo "Unexpected acceptance of an empty engine version" >&2
        exit 1
    fi
    test ! -s "$scratch/refused"
    grep -q 'Invalid level engine version' "$scratch/error"
done

cat > "$scratch/duplicate-version.smclvl" <<'XML'
<level><information>
  <Property name="engine_version" value="21"/>
  <property name="engine_version" value="48"/>
</information></level>
XML
for operation in --check-level --upgrade-level; do
    if "$tsc" "$operation" "$scratch/duplicate-version.smclvl" > "$scratch/refused" 2> "$scratch/error"; then
        echo "Unexpected acceptance of duplicate engine versions" >&2
        exit 1
    fi
    test ! -s "$scratch/refused"
    grep -q 'Duplicate engine version' "$scratch/error"
done


printf '%s\n' '<level><sprite>' > "$scratch/malformed.smclvl"
if "$tsc" --upgrade-level "$scratch/malformed.smclvl" > "$scratch/refused" 2>"$scratch/error"; then
    echo "Unexpected conversion of a malformed level" >&2
    exit 1
fi
test ! -s "$scratch/refused"
grep -q 'Malformed level XML in .*malformed.smclvl' "$scratch/error"

mkdir "$scratch/converted levels"
cp "$scratch/old-effects.smclvl" "$scratch/other level.smclvl"
"$tsc" --upgrade-levels "$scratch/converted levels" "$scratch/old.smclvl" "$scratch/other level.smclvl"
cmp "$scratch/new.tsclvl" "$scratch/converted levels/old.tsclvl"
cmp "$scratch/new-effects.tsclvl" "$scratch/converted levels/other level.tsclvl"

if "$tsc" --upgrade-levels "$scratch/converted levels" "$scratch/old.smclvl" "$scratch/malformed.smclvl" \
        "$scratch/old-spawn.smclvl" >"$scratch/batch-log" 2>"$scratch/batch-error"; then
    echo "Expected a failing status from a batch with rejected inputs" >&2
    exit 1
fi
grep -q 'Output already exists' "$scratch/batch-error"
grep -q 'Malformed level XML' "$scratch/batch-error"
cmp "$scratch/new.tsclvl" "$scratch/converted levels/old.tsclvl"
cmp "$scratch/new-spawn.tsclvl" "$scratch/converted levels/old-spawn.tsclvl"
test ! -e "$scratch/converted levels/malformed.tsclvl"
cmp "$scratch/old.smclvl" "$scratch/original"

cat > "$scratch/old-boxes.smclvl" <<'XML'
<level>
  <information><property name="engine_version" value="34"/></information>
  <box><property name="type" value="gold"/><Property name="color" value="blue"/><property name="color" value="red"/><property name="posy" value="820"/></box>
  <box><property name="type" value="empty"/></box>
  <box><property name="type" value="invisible"/></box>
</level>
XML
"$tsc" --upgrade-level "$scratch/old-boxes.smclvl" > "$scratch/new-boxes.tsclvl"
"$tsc" --check-level "$scratch/new-boxes.tsclvl" | grep -q 'engine version 48'
test "$(grep -o 'name="type" value="bonus"' "$scratch/new-boxes.tsclvl" | wc -l)" -eq 3
test "$(grep -o 'name="item" value="0"' "$scratch/new-boxes.tsclvl" | wc -l)" -eq 2
grep -q 'name="gold_color" value="red"' "$scratch/new-boxes.tsclvl"
if grep -q 'name="color"' "$scratch/new-boxes.tsclvl"; then
    echo "Legacy box color properties were not removed." >&2
    exit 1
fi
grep -q 'name="animation" value="Default"' "$scratch/new-boxes.tsclvl"
grep -q 'name="invisible" value="1"' "$scratch/new-boxes.tsclvl"
grep -q 'name="item" value="8"' "$scratch/new-boxes.tsclvl"
grep -q 'name="posy" value="220"' "$scratch/new-boxes.tsclvl"
"$tsc" --upgrade-level "$scratch/new-boxes.tsclvl" > "$scratch/boxes-again.tsclvl"
cmp "$scratch/new-boxes.tsclvl" "$scratch/boxes-again.tsclvl"

cat > "$scratch/old-object-names.smclvl" <<'XML'
<level>
  <information><property name="engine_version" value="43"/></information>
  <enemy><property name="type" value="turtle"/><property name="color" value="green"/><property name="uid" value="1276"/></enemy>
  <enemy><property name="type" value="turtleboss"/><property name="shell_time" value="90"/></enemy>
  <powerup><property name="type" value="berry"/><property name="uid" value="1278"/></powerup>
</level>
XML
"$tsc" --upgrade-level "$scratch/old-object-names.smclvl" > "$scratch/new-object-names.tsclvl"
"$tsc" --check-level "$scratch/new-object-names.tsclvl" | grep -q 'engine version 48'
grep -q '<enemy><property name="type" value="army"/><property name="color" value="green"/><property name="uid" value="1276"/></enemy>' "$scratch/new-object-names.tsclvl"
grep -q '<enemy><property name="type" value="armyboss"/><property name="shell_time" value="90"/></enemy>' "$scratch/new-object-names.tsclvl"
grep -q '<item><property name="type" value="berry"/><property name="uid" value="1278"/></item>' "$scratch/new-object-names.tsclvl"
