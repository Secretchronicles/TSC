#!/usr/bin/env python3
"""Exercise replay recording, playback, and export with a built TSC and a display."""

from concurrent.futures import ThreadPoolExecutor
import os
import shutil
from pathlib import Path
import subprocess
import sys
import tempfile
from xml.sax.saxutils import quoteattr


LEVEL_START = """<level>
  <information><property name="engine_version" value="48"/></information>
  <settings>
    <property name="cam_limit_x" value="0"/>
    <property name="cam_limit_y" value="0"/>
    <property name="cam_limit_w" value="1800"/>
    <property name="cam_limit_h" value="-1200"/>
  </settings>
  <player>
    <property name="posx" value="240"/>
    <property name="posy" value="-100"/>
  </player>
"""

CLOCK_SCRIPT = """  <script>
    raise "player is not attached at script startup" unless UIDS[0].equal?(Player)
    $start = Time.now
    raise "clock is not UTC" unless $start.gmt?
    raise "Time.new does not share the clock" unless Time.new == $start
    raise "explicit constructor changed" unless Time.new(2001, 2, 3).year == 2001
    $samples = 0
    Timer.every(31) do
      raise "wrong simulation time" unless Time.now.to_f - $start.to_f == $samples / 32.0
      raise "wrong Time.new value" unless Time.new == Time.now
      $samples += 1
      Level.finish(false) if $samples == 4
    end
  </script>
"""


def source_hash(source):
    checksum = 14695981039346656037
    for byte in source:
        checksum = ((checksum ^ byte) * 1099511628211) & ((1 << 64) - 1)
    return checksum


def level_hash(path):
    return source_hash(path.read_bytes())


def check_video(path, expected_size=None, expected_frames=4):
    with path.open("rb") as stream:
        header = stream.readline().split()
        assert header[0] == b"YUV4MPEG2" and b"F32:1" in header and b"C444" in header, header
        width = int(next(token[1:] for token in header if token.startswith(b"W")))
        height = int(next(token[1:] for token in header if token.startswith(b"H")))
        if expected_size is not None:
            assert (width, height) == expected_size, (width, height)
        size = width * height * 3
        assert size > 0
        for _ in range(expected_frames):
            assert stream.readline() == b"FRAME\n"
            assert len(stream.read(size)) == size
        assert not stream.read(1), "Unexpected extra video data"


def test_level_runtime_state(run, directory):
    level = directory / "level-runtime-state.tsclvl"
    level.write_text(LEVEL_START + """
      <script>
        scopes = [:scene, :level, :persistent, :global]
        key = "runtime-example"
        scopes.each_with_index do |scope, index|
          raise "new scope already contains value" unless Level.data(scope, key).nil?
          Level.set_data(scope, key, -index)
        end
        scopes.each_with_index do |scope, index|
          raise "scope value changed" unless Level.data(scope, key) == -index
        end
        Level.set_data(:scene, key, nil)
        raise "scene value did not clear" unless Level.data(:scene, key).nil?
        raise "clearing scene reset level data" unless Level.data(:level, key) == -1

        begin
          Level.set_data(:invalid, key, 9)
          raise "unknown scope accepted"
        rescue ArgumentError
        end
        raise "unused drawing slot was present" if Level.remove_drawing(127)
        Level.draw_rectangle(127, 10, 20, 40, 30, "FFFF0000")
        Level.draw_line(127, 10, 20, 40, 30, "FF00FF00", true)
        begin
          Level.remove_drawing(128)
          raise "invalid drawing slot accepted"
        rescue ArgumentError
        end
        Timer.after(31) do
          raise "drawing slot did not survive update" unless Level.remove_drawing(127)
          raise "drawing survived removal" if Level.remove_drawing(127)
          Level.finish(false)
        end
      </script>
    </level>
    """, encoding="utf-8")
    replay = directory / "level-runtime-state.replay"
    run("UTC", "--record-replay", replay, level, summary="Recorded 1 frames (0:00.031)")
    run("UTC", "--play-replay", replay, summary="Played 1 frames (0:00.031)")


def test_collectible_keys(run, directory):
    level = directory / "collectible-keys.tsclvl"
    keys = "".join(f"""
      <item>
        <property name="uid" value="{uid}"/>
        <property name="type" value="key"/>
        <property name="posx" value="{x}"/>
        <property name="posy" value="-100"/>
      </item>
    """ for uid, x in ((91, 250), (92, 580), (93, 900)))
    level.write_text(LEVEL_START + keys + """
      <script>
        Level.gravity_scale = 0
        count = "collection:run:keys"
        raise "new run starts with keys" unless Level.data(:level, count).nil?
        actor = Level.spawn_player(240, -100, {left: 'j', right: 'k'})
        move_onto = ->(player, item) do
          x, y, w, h = item.collision_rect
          px, py, pw, ph = player.collision_rect
          player.x += x + (w - pw) / 2 - px
          player.y += y + (h - ph) / 2 - py
        end
        move_onto.call(Player, UIDS[91])
        move_onto.call(actor, UIDS[91])
        tick = 0
        Timer.every(31) do
          tick += 1
          if tick == 2
            raise "shared contact must collect exactly one key" unless Level.data(:level, count) == 1
            raise "collected key still active" if UIDS[91].active?
            raise "distant key collected early" unless UIDS[92].active?
            move_onto.call(actor, UIDS[92])
          elsif tick == 4
            raise "second player could not collect key" unless Level.data(:level, count) == 2
            raise "distant key was collected" unless UIDS[93].active?
            Level.finish(false)
          end
        end
      </script>
    </level>
    """, encoding="utf-8")
    replay = directory / "collectible-keys.replay"
    run("UTC", "--record-replay", replay, level, summary="Recorded 4 frames (0:00.125)")
    run("UTC", "--play-replay", replay, summary="Played 4 frames (0:00.125)")


def test_local_coop(run, directory):
    level = directory / "local-coop.tsclvl"
    level.write_text(LEVEL_START + """
      <coop_player>
        <property name="uid" value="94"/>
        <property name="posx" value="1300"/>
        <property name="posy" value="-100"/>
      </coop_player>
      <item>
        <property name="uid" value="95"/>
        <property name="type" value="key"/>
        <property name="posx" value="1300"/>
        <property name="posy" value="-100"/>
      </item>
      <script>
        Level.gravity_scale = 0
        partner = UIDS[94]
        key = UIDS[95]
        x, y, w, h = key.collision_rect
        px, py, pw, ph = partner.collision_rect
        partner.x += x + (w - pw) / 2 - px
        partner.y += y + (h - ph) / 2 - py
        Level.draw_rectangle(0, 0, -1200, 900, 1200, "FFFF0000", true)
        Level.draw_rectangle(1, 900, -1200, 900, 1200, "FF0000FF", true)
        primary_keys = "collection:run:keys"
        partner_keys = "collection:run:partner_keys"
        tick = 0
        Timer.every(31) do
          tick += 1
          if tick == 2
            raise "partner did not collect its own key" unless Level.data(:level, partner_keys) == 1
            raise "partner collection credited the keyboard player" unless Level.data(:level, primary_keys).nil?
          elsif tick == 3
            raise "key transferred from far away" unless Level.data(:level, partner_keys) == 1
            x, y, w, h = Player.collision_rect
            px, py, pw, ph = partner.collision_rect
            partner.x += x + w + 10 - px
            partner.y += y + h - ph - py
          elsif tick == 5
            color = if Level.data(:level, primary_keys) == 1 &amp;&amp; Level.data(:level, partner_keys) == 0
                      "FFFF0000"
                    else
                      "FF0000FF"
                    end
            Level.draw_rectangle(127, 0, 0, 1800, 1200, color)
            Level.finish(false)
          end
        end
      </script>
    </level>
    """, encoding="utf-8")
    recording = directory / "local-coop-recording.replay"
    run("UTC", "--record-replay", recording, level, summary="Recorded 5 frames (0:00.156)")
    replay = directory / "local-coop.replay"
    data = recording.read_bytes()
    frames = b"0 0 1 94 0\n" * 5
    assert b"\n" + frames in data, data[-150:]
    # Down and action are pressed while far away, released, then pressed nearby.
    down_and_action = (1 << 2) | (1 << 7)
    inputs = (0, down_and_action, 0, down_and_action, 0)
    controlled_frames = "".join(f"0 0 1 94 {held}\n" for held in inputs).encode()
    replay.write_bytes(data.replace(b"\n" + frames, b"\n" + controlled_frames, 1))
    video = directory / "local-coop.y4m"
    run("UTC", "--play-replay", replay, "--video", video,
        summary="Played 5 frames (0:00.156)")
    check_video(video, expected_frames=5)
    with video.open("rb") as stream:
        header = stream.readline().split()
        width = int(next(token[1:] for token in header if token.startswith(b"W")))
        height = int(next(token[1:] for token in header if token.startswith(b"H")))
        size = width * height
        frames = []
        for _ in range(5):
            stream.readline()
            frames.append(stream.read(size * 3))
        left = (height // 2) * width + width // 4
        right = (height // 2) * width + 3 * width // 4

        def is_red(frame, offset):
            return frame[size * 2 + offset] > frame[size + offset]

        assert is_red(frames[0], left) and not is_red(frames[0], right), "Views use the same camera"
        assert all(is_red(frames[-1], point) for point in (left, right)), "Key transfer failed"


def test_furballs(run, directory):
    level = directory / "furballs.tsclvl"
    enemies = "".join(f"""
      <enemy>
        <property name="uid" value="{uid}"/>
        <property name="type" value="furball"/>
        <property name="color" value="{color}"/>
        <property name="posx" value="{x}"/>
        <property name="posy" value="-200"/>
        <property name="max_downgrade_count" value="3"/>
        <property name="level_ends_if_killed" value="0"/>
      </enemy>
    """ for uid, color, x in ((91, "brown", 600), (92, "blue", 800), (93, "black", 1000)))
    level.write_text(LEVEL_START + enemies + """
      <script>
        raise "authored brown Furball changed" unless UIDS[91].color == :brown
        raise "authored ice Furball changed" unless UIDS[92].color == :blue
        boss = UIDS[93]
        raise "authored boss changed" unless boss.boss? &amp;&amp; boss.max_downgrade_count == 3
        raise "scripted boss changed" unless FurballBoss.new.boss?

        # Compare the old and new spawn used in sauer2_15.
        old = Furball.new
        old.start_at(4200, -200)
        old.show
        old.color = :blue
        old.start_direction = :left
        ice = IceFurball.new
        ice.start_at(4200, -200)
        ice.show
        ice.start_direction = :left
        raise "ice spawn changed" unless ice.color == :blue &amp;&amp;
          ice.collision_rect == old.collision_rect &amp;&amp; ice.start_direction == old.start_direction

        begin
          ice.color = :black
          raise "ordinary Furball turned into a boss"
        rescue ArgumentError
        end

        hits = []
        boss.on_downgrade { |count, limit| hits &lt;&lt; [count, limit] }
        boss.downgrade
        boss.downgrade
        raise "boss hit or recovery changed" unless hits == [[1, 3]]
        Timer.every(31) { Level.finish(false) }
      </script>
    </level>
    """, encoding="utf-8")
    replay = directory / "furballs.replay"
    output = run("UTC", "--record-replay", replay, level, summary="Recorded 1 frames (0:00.031)")
    assert "Furball#color= is deprecated" in output, output
    run("UTC", "--play-replay", replay, summary="Played 1 frames (0:00.031)")


def test_replays(tsc, directory):
    environment = dict(os.environ)
    environment.setdefault("TSC_DATA_DIR", str(Path(__file__).resolve().parents[1] / "tsc/data"))

    def invoke(zone, *args, **options):
        return subprocess.run(
            [tsc, *args], cwd=directory, env={**environment, "TZ": zone},
            stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True, timeout=30, **options,
        )

    def run(zone, *args, error=None, summary=None):
        result = invoke(zone, *args)
        if error is None:
            assert result.returncode == 0, result.stdout
            if summary is not None:
                assert summary in result.stdout.splitlines(), result.stdout
        else:
            assert result.returncode != 0 and error in result.stdout, result.stdout
        return result.stdout

    def run_concurrently(*args, expected_error):
        with ThreadPoolExecutor(max_workers=2) as exports:
            first, second = [exports.submit(invoke, "UTC", *args) for _ in range(2)]
            results = sorted((first.result(), second.result()), key=lambda result: result.returncode)
        assert [result.returncode for result in results] == [0, 1], [result.stdout for result in results]
        assert expected_error in results[1].stdout, results[1].stdout

    test_level_runtime_state(run, directory)
    test_collectible_keys(run, directory)
    test_local_coop(run, directory)
    test_furballs(run, directory)

    bad_level = directory / "bad.tsclvl"
    bad_level.write_text("<level><settings></level>\n", encoding="utf-8")
    retry = directory / "retry.replay"
    run("UTC", "--record-replay", retry, bad_level, error="Malformed level XML")
    assert not retry.exists()

    if os.name == "posix":
        invalid_name = directory / "with\\\\backslash.tsclvl"
        invalid_name.write_text(LEVEL_START + CLOCK_SCRIPT + "</level>\n", encoding="utf-8")
        run("UTC", "--record-replay", retry, invalid_name, error="Cannot embed this filename in a replay")
        assert not retry.exists()

    level = directory / "clock.tsclvl"
    replay = directory / "clock.replay"
    video = directory / "clock.y4m"
    level.write_text(LEVEL_START + CLOCK_SCRIPT + "</level>\n", encoding="utf-8")
    recording_output = run("Pacific/Honolulu", "--record-replay", replay, level,
                           summary="Recorded 4 frames (0:00.125)")
    assert not any(line.startswith("Played ") for line in recording_output.splitlines()), recording_output
    sprite_level = directory / "custom-sprites.tsclvl"
    artwork = directory / "custom sprite.png"
    shipped_art = Path(environment["TSC_DATA_DIR"]) / "pixmaps/signs/default_1/1_ending.png"
    shutil.copyfile(shipped_art, artwork)
    sidecar = artwork.with_suffix(".settings")
    sidecar.write_text("base missing\\artwork.png 1\n", encoding="utf-8")
    missing = directory / "missing sprite.settings"
    missing.write_text("base missing\\artwork.png 1\n", encoding="utf-8")
    sprite_level.write_text(LEVEL_START + f"""
      <sprite>
        <property name="uid" value="81"/>
        <property name="image" value={quoteattr(sidecar.as_posix())}/>
        <property name="type" value="massive"/>
      </sprite>
      <sprite>
        <property name="uid" value="82"/>
        <property name="image" value={quoteattr(missing.as_posix())}/>
        <property name="type" value="massive"/>
      </sprite>
    """ + CLOCK_SCRIPT.replace("<script>", """<script>
        raise "valid fallback artwork lost collision" unless UIDS[81].active? &amp;&amp; UIDS[81].massive_type == :massive
        raise "missing artwork still blocks collision" unless !UIDS[82].active? &amp;&amp; UIDS[82].massive_type == :passive
    """) + "</level>\n", encoding="utf-8")
    sprite_output = run("UTC", "--record-replay", directory / "custom-sprites.replay", sprite_level,
                        summary="Recorded 4 frames (0:00.125)")
    assert "valid fallback artwork lost collision" not in sprite_output, sprite_output
    assert "missing artwork still blocks collision" not in sprite_output, sprite_output

    downgrade_level = directory / "jump-downgrade.tsclvl"
    downgrade_level.write_text(LEVEL_START + """
      <slope>
        <property name="uid" value="83"/>
        <property name="rise" value="right"/>
      </slope>
      <script>
        slope = UIDS[83]
        [4, -4].each do |velocity|
          Player.type = :big
          x, y, width, height = Player.collision_rect
          slope_x, slope_y, slope_width, _ = slope.collision_rect
          slope.x += x + width - slope_x - slope_width - 1
          slope.y += y + height - slope_y

          Player.velocity_y = velocity
          Player.type = :small
          expected = velocity &lt; 0 ? velocity : 0
          raise "unexpected downgrade velocity: #{Player.velocity_y}" unless Player.velocity_y == expected
        end
        Timer.every(31) { Level.finish(false) }
      </script>
    </level>
    """, encoding="utf-8")
    run("UTC", "--record-replay", directory / "jump-downgrade.replay", downgrade_level,
        summary="Recorded 1 frames (0:00.031)")

    for label, velocity in (("rising", -4), ("falling", 4)):
        army_level = directory / f"army-downgrade-{label}.tsclvl"
        army_level.write_text(LEVEL_START + f"""
          <enemy>
            <property name="uid" value="98"/>
            <property name="type" value="army"/>
            <property name="posx" value="330"/>
            <property name="posy" value="-100"/>
            <property name="direction" value="left"/>
          </enemy>
          <script>
            Level.gravity_scale = 0
            Player.type = :big
            army = UIDS[98]
            x, y, _, _ = army.collision_rect
            px, py, pw, ph = Player.collision_rect
            Player.x += x - px - pw - 2
            Player.y += y + 10 - py - ph

            downgrade_y = nil
            Player.on_downgrade do
              raise "Army did not shrink Alex" unless Player.type == :small
              raise "Army contact cancelled vertical motion" unless Player.velocity_y * {velocity} &gt; 0
              downgrade_y = Player.y
            end
            Player.velocity_x = 8
            Player.velocity_y = {velocity}
            frames = 0
            Timer.every(31) do
              frames += 1
              if frames == 8
                raise "Alex never took damage from the Army" unless downgrade_y
                raise "Alex stopped moving after Army contact" unless (Player.y - downgrade_y) * {velocity} &gt; 0
                Level.finish(false)
              end
              Level.finish(false) if frames == 12
            end
          </script>
        </level>
        """, encoding="utf-8")
        replay_path = directory / f"army-downgrade-{label}.replay"
        run("UTC", "--record-replay", replay_path, army_level, summary="Recorded 8 frames (0:00.250)")
        run("UTC", "--play-replay", replay_path, summary="Played 8 frames (0:00.250)")

    for terrain, blocked in (("wall", False), ("wall", True), ("slope", False), ("slope", True)):
        name = f"bat-visible-target-{terrain}-{blocked}"
        if terrain == "slope":
            obstacle = """
              <slope>
                <property name="uid" value="82"/>
                <property name="rise" value="left"/>
              </slope>"""
            near, far, obstacle_offset = -115, 165, -100
            # The nearer player is over the low end, within the slope's
            # bounding rectangle. Move the surface into or out of sight.
            obstacle_height = -10 if blocked else 14
        else:
            obstacle = f"""
              <sprite>
                <property name="uid" value="82"/>
                <property name="image" value="ground/castle_1/ground/top/1.png"/>
                <property name="type" value="{"massive" if blocked else "passive"}"/>
              </sprite>"""
            near, far, obstacle_offset = -120, 155, -65
            obstacle_height = 0

        bat_level = directory / f"{name}.tsclvl"
        bat_level.write_text(LEVEL_START + f"""
          <enemy>
            <property name="uid" value="81"/>
            <property name="type" value="bat"/>
            <property name="posx" value="500"/>
            <property name="posy" value="-160"/>
          </enemy>
          {obstacle}
          <script>
            Level.gravity_scale = 0
            bat, obstacle = UIDS[81], UIDS[82]
            actor = Level.spawn_player(660, -160, {{left: 'j', right: 'k'}})
            bx, by, bw, bh = bat.collision_rect
            [[Player, {near}], [actor, {far}], [obstacle, {obstacle_offset}]].each do |target, offset|
              x, y, w, h = target.collision_rect
              target.x += bx + bw / 2 + offset - x - w / 2
              target.y += by + bh / 2 - y - h / 2
            end
            obstacle.y += {obstacle_height}
            frames = 0
            Timer.every(31) do
              frames += 1
              if frames == 4
                if bat.velocity_x * {1 if blocked else -1} &gt; 0
                  Level.finish(false)
                end
              end
              Level.finish(false) if frames == 12
            end
          </script>
        </level>""", encoding="utf-8")
        bat_replay = directory / f"{name}.replay"
        run("UTC", "--record-replay", bat_replay, bat_level, summary="Recorded 4 frames (0:00.125)")
        run("UTC", "--play-replay", bat_replay, summary="Played 4 frames (0:00.125)")

    for blocked in (False, True):
        name = f"flying-book-dive-{blocked}"
        book_level = directory / f"{name}.tsclvl"
        book_level.write_text(LEVEL_START + f"""
          <enemy>
            <property name="uid" value="81"/>
            <property name="type" value="flying_book"/>
            <property name="posx" value="395"/>
            <property name="posy" value="-270"/>
          </enemy>
          <slope>
            <property name="uid" value="82"/>
            <property name="rise" value="right"/>
          </slope>
          <script>
            Level.gravity_scale = 0
            book, slope = UIDS[81], UIDS[82]
            x, y, width, height = book.collision_rect
            cx = x + width / 2
            cy = y + height / 2
            px, py, pw, ph = Player.collision_rect
            Player.x += cx + 145 - px - pw / 2
            Player.y += cy + 120 - py - ph / 2
            sx, sy, sw, sh = slope.collision_rect
            slope.x += cx + 78 - sx - sw / 2
            slope.y += cy + {70 if blocked else 200} - sy - sh / 2

            frames = 0
            dove = false
            Timer.every(31) do
              frames += 1
              dove ||= book.velocity_x &gt; 1 &amp;&amp; book.velocity_y &gt; 1
              if frames == 36 &amp;&amp; dove == {"false" if blocked else "true"}
                Level.finish(false)
              end
              Level.finish(false) if frames == 44
            end
          </script>
        </level>""", encoding="utf-8")
        book_replay = directory / f"{name}.replay"
        run("UTC", "--record-replay", book_replay, book_level, summary="Recorded 36 frames (0:01.125)")
        run("UTC", "--play-replay", book_replay, summary="Played 36 frames (0:01.125)")

    boss_wall = directory / "army-boss-wall.tsclvl"
    boss_wall.write_text(LEVEL_START + """
      <enemy>
        <property name="uid" value="81"/>
        <property name="type" value="armyboss"/>
        <property name="posx" value="420"/>
        <property name="posy" value="-220"/>
      </enemy>
      <sprite>
        <property name="uid" value="82"/>
        <property name="image" value="ground/castle_1/ground/top/1.png"/>
        <property name="posx" value="620"/>
        <property name="posy" value="-220"/>
        <property name="type" value="massive"/>
      </sprite>
      <script>
        Level.gravity_scale = 0
        boss, wall = UIDS[81], UIDS[82]
        boss.max_hits = 1
        boss.downgrade
        attempted = false
        Timer.every(31) do
          if !attempted &amp;&amp; boss.shell_moving?
            x, y, _, h = wall.collision_rect
            bx, by, bw, bh = boss.collision_rect
            boss.x += x - bx - bw - 2
            boss.y += y + h / 2 - by - bh / 2
            boss.direction = :right
            boss.velocity_x = 12
            boss.velocity_y = -1
            attempted = true
          elsif attempted &amp;&amp; boss.direction == :left
            raise "Army Boss left shell mode before the rebound" unless boss.shell_moving?
            Level.finish(false)
          end
        end
        Timer.every(4000) { Level.finish(false) }
      </script>
    </level>""", encoding="utf-8")
    boss_replay = directory / "army-boss-wall.replay"
    run("UTC", "--record-replay", boss_replay, boss_wall, summary="Recorded 62 frames (0:01.937)")
    run("UTC", "--play-replay", boss_replay, summary="Played 62 frames (0:01.937)")

    lemon_contact = directory / "lemon-contact.tsclvl"
    lemon_contact.write_text(LEVEL_START + """
      <enemy>
        <property name="uid" value="84"/>
        <property name="type" value="furball"/>
        <property name="direction" value="left"/>
        <property name="posx" value="330"/>
        <property name="posy" value="-100"/>
      </enemy>
      <script>
        Level.gravity_scale = 0
        Lemon.new.activate!
        raise "lemon inactive" unless Player.invincible?
        player_x = Player.x

        UIDS[84].on_die do
          raise "player moved before contact" unless Player.x == player_x
          Timer.every(31) { Level.finish(false) }
        end
        frames = 0
        Timer.every(31) do
          frames += 1
          Level.finish(false) if frames == 120
        end
      </script>
    </level>
    """, encoding="utf-8")
    lemon_replay = directory / "lemon-contact.replay"
    lemon_output = run("UTC", "--record-replay", lemon_replay, lemon_contact)
    frames = next(int(line.split()[1]) for line in lemon_output.splitlines()
                  if line.startswith("Recorded "))
    assert 1 < frames < 120, lemon_output
    run("UTC", "--play-replay", lemon_replay)

    for enemy in ("pip", "larry"):
        crate_level = directory / f"crate-{enemy}.tsclvl"
        crate_level.write_text(LEVEL_START + f"""
          <crate>
            <property name="uid" value="81"/>
            <property name="posx" value="520"/>
            <property name="posy" value="-340"/>
          </crate>
          <enemy>
            <property name="type" value="{enemy}"/>
            <property name="uid" value="82"/>
            <property name="posx" value="520"/>
            <property name="posy" value="-160"/>
          </enemy>
          <sprite>
            <property name="image" value="ground/castle_1/ground/top/1.png"/>
            <property name="posx" value="510"/>
            <property name="posy" value="-96"/>
            <property name="type" value="massive"/>
          </sprite>
          <sprite>
            <property name="image" value="ground/castle_1/ground/top/1.png"/>
            <property name="posx" value="230"/>
            <property name="posy" value="-40"/>
            <property name="type" value="massive"/>
          </sprite>
          <script>
            crate, target = UIDS[81], UIDS[82]
            died = false
            target.on_die {{ died = true }}
            frames = 0
            Timer.every(31) do
              frames += 1
              # Keep the moving enemy in the falling crate's path.
              target.x = crate.x unless died
              if frames == 80
                raise "{enemy} did not die" unless died
                raise "crate stayed above the {enemy}" unless crate.y > -170
                Level.finish(false)
              end
            end
          </script>
        </level>""", encoding="utf-8")
        crate_replay = directory / f"crate-{enemy}.replay"
        output = run("UTC", "--record-replay", crate_replay, crate_level)
        frame_count = next(int(line.split()[1]) for line in output.splitlines() if line.startswith("Recorded "))
        assert frame_count >= 80, output
        run("UTC", "--play-replay", crate_replay)

    platform_level = directory / "one-way-edge.tsclvl"
    platform_level.write_text(LEVEL_START + """
      <sprite>
        <property name="uid" value="88"/>
        <property name="image" value="ground/castle_1/ground/top/1.png"/>
        <property name="posx" value="240"/>
        <property name="type" value="halfmassive"/>
      </sprite>
      <script>
        Level.gravity_scale = 0
        Player.x = 260
        platform = UIDS[88]
        _, y, _, height = Player.collision_rect
        platform.y += y + height - platform.collision_rect[1]
        top = platform.collision_rect[1]
        Player.velocity_y = 4

        frames = 0
        tested_landing = false
        Timer.every(31) do
          frames += 1
          if frames == 4
            _, y, _, height = Player.collision_rect
            raise "player fell through the platform edge" if y + height &gt; top
            tested_landing = true
            Player.reset_on_ground
            Player.y += 8
            Player.velocity_y = -4
          elsif frames == 8 &amp;&amp; tested_landing
            _, y, _, height = Player.collision_rect
            raise "platform blocked the player from below" unless y + height &lt; top
            Level.finish(false)
          end
          Level.finish(false) if frames == 10
        end
      </script>
    </level>
    """, encoding="utf-8")
    run("UTC", "--record-replay", directory / "one-way-edge.replay", platform_level,
        summary="Recorded 8 frames (0:00.250)")

    jewel_level = directory / "actor-jewel-threshold.tsclvl"
    jewel_level.write_text(LEVEL_START + """
      <item>
        <property name="uid" value="96"/>
        <property name="type" value="jewel"/>
        <property name="posx" value="400"/>
        <property name="posy" value="-100"/>
      </item>
      <script>
        Level.gravity_scale = 0
        actor = Level.spawn_player(350, -100, {left: 'j', right: 'k'})
        actor_events = 0
        primary_events = 0
        actor.on_jewel_100 { actor_events += 1 }
        Player.on_jewel_100 { primary_events += 1 }
        starting_lives = Player.lives
        Player.jewels = 99
        actor.add_jewels(1)
        actor.jewels = 100
        Player.jewels = 99

        x, y, _, h = UIDS[96].collision_rect
        px, py, pw, ph = actor.collision_rect
        actor.x += x - px - pw - 1
        actor.y += y + h / 2 - py - ph / 2
        actor.velocity_x = 12
        frames = 0
        Timer.every(31) do
          frames += 1
          if frames == 8
            raise "jewel rewards did not reach the shared HUD" unless Player.lives == starting_lives + 3 &amp;&amp; Player.jewels == 0
            raise "wrong jewel event recipient" unless actor_events == 3 &amp;&amp; primary_events == 0
            Player.jewels = 99
            Jewel.new.activate
            raise "scripted jewel did not notify the scene player" unless primary_events == 1 &amp;&amp; actor_events == 3
            raise "scripted jewel did not reach the shared HUD" unless Player.lives == starting_lives + 4 &amp;&amp; Player.jewels == 0
            Level.finish(false)
          end
          Level.finish(false) if frames == 12
        end
      </script>
    </level>
    """, encoding="utf-8")
    run("UTC", "--record-replay", directory / "actor-jewel-threshold.replay", jewel_level,
        summary="Recorded 8 frames (0:00.250)")

    box_jewel_level = directory / "box-jewel-threshold.tsclvl"
    box_jewel_level.write_text(LEVEL_START + """
      <box>
        <property name="uid" value="97"/>
        <property name="type" value="bonus"/>
        <property name="item" value="8"/>
        <property name="posx" value="400"/>
        <property name="posy" value="-100"/>
      </box>
      <script>
        Level.gravity_scale = 0
        actor = Level.spawn_player(400, -55, {left: 'j', right: 'k'})
        actor_events = 0
        primary_events = 0
        actor.on_jewel_100 { actor_events += 1 }
        Player.on_jewel_100 { primary_events += 1 }
        starting_lives = Player.lives
        Player.jewels = 99

        bx, by, bw, bh = UIDS[97].collision_rect
        px, py, pw, _ = actor.collision_rect
        actor.x += bx + bw / 2 - px - pw / 2
        actor.y += by + bh + 2 - py
        actor.velocity_y = -8
        frames = 0
        Timer.every(31) do
          frames += 1
          if frames == 28
            raise "box jewel did not award a life" unless Player.lives == starting_lives + 1 &amp;&amp; Player.jewels == 0
            raise "box jewel credited the wrong player" unless actor_events == 1 &amp;&amp; primary_events == 0
            Level.finish(false)
          end
          Level.finish(false) if frames == 32
        end
      </script>
    </level>
    """, encoding="utf-8")
    run("UTC", "--record-replay", directory / "box-jewel-threshold.replay", box_jewel_level,
        summary="Recorded 28 frames (0:00.875)")

    departed_opener = directory / "box-jewel-departed-opener.tsclvl"
    departed_source = box_jewel_level.read_text(encoding="utf-8").replace(
        '          if frames == 28',
        '          actor.kill! if frames == 5\n          if frames == 28',
    ).replace('actor_events == 1 &amp;&amp; primary_events == 0',
              'actor_events == 0 &amp;&amp; primary_events == 0')
    departed_opener.write_text(departed_source, encoding="utf-8")
    run("UTC", "--record-replay", directory / "box-jewel-departed-opener.replay", departed_opener,
        summary="Recorded 28 frames (0:00.875)")

    combo_level = directory / "actor-combo.tsclvl"
    enemies = "".join(f"""
      <enemy>
        <property name="uid" value="{uid}"/>
        <property name="type" value="furball"/>
        <property name="posx" value="{x}"/>
        <property name="posy" value="-60"/>
      </enemy>
    """ for uid, x in ((91, 350), (92, 520), (93, 650)))
    combo_level.write_text(LEVEL_START + enemies + """
      <script>
        Level.gravity_scale = 0
        actor = Level.spawn_player(350, -125, {left: 'j', right: 'k'})
        start_points = Player.points
        first = 0
        second = 0
        step = 0
        stomp = ->(player, enemy) do
          x, y, width, _ = enemy.collision_rect
          px, py, pw, ph = player.collision_rect
          player.x += x + width / 2 - px - pw / 2
          player.y += y - 2 - py - ph
          player.velocity_y = 8
        end
        stomp.call(actor, UIDS[91])
        Timer.every(31) do
          points = Player.points - start_points
          if step == 0 &amp;&amp; points &gt; 0
            first = points
            step = 1
            stomp.call(actor, UIDS[92])
          elsif step == 1 &amp;&amp; points &gt; first
            second = points - first
            step = 2
            stomp.call(Player, UIDS[93])
          elsif step == 2 &amp;&amp; points &gt; first + second
            third = points - first - second
            raise "wrong actor combo scores #{first}, #{second}, #{third}" unless second &gt; first &amp;&amp; third == first
            Level.finish(false)
          end
        end
        Timer.every(2000) { Level.finish(false) }
      </script>
    </level>
    """, encoding="utf-8")
    combo_output = run("UTC", "--record-replay", directory / "actor-combo.replay", combo_level)
    frames = next(int(line.split()[1]) for line in combo_output.splitlines()
                  if line.startswith("Recorded "))
    assert 1 < frames < 64, combo_output

    shell_combo = directory / "shell-combo.tsclvl"
    shell_combo.write_text(combo_level.read_text(encoding="utf-8").replace("<script>", """
      <enemy>
        <property name="uid" value="94"/>
        <property name="type" value="army"/>
        <property name="posx" value="460"/>
        <property name="posy" value="-84"/>
      </enemy>
      <script>
    """, 1).replace("stomp.call(actor, UIDS[92])", """
            shell = UIDS[94]
            shell.downgrade
            x, y, _, h = shell.collision_rect
            px, py, pw, ph = actor.collision_rect
            actor.x += x - 2 - px - pw
            actor.y += y + h / 2 - py - ph / 2
            actor.velocity_y = 0
            actor.velocity_x = 8
    """), encoding="utf-8")
    shell_output = run("UTC", "--record-replay", directory / "shell-combo.replay", shell_combo)
    frames = next(int(line.split()[1]) for line in shell_output.splitlines()
                  if line.startswith("Recorded "))
    assert 1 < frames < 64, shell_output

    fireball_combo = directory / "fireball-combo.tsclvl"
    fireball_source = combo_level.read_text(encoding="utf-8").replace("stomp.call(actor, UIDS[92])", """
            actor.type = :fire
            actor.x = 420
            actor.y = -95
            actor.velocity_y = 0
            target = UIDS[92]
            target.x = 540
            target.y = -100
    """).replace("            second = points - first", """
            # Exit codes distinguish the score assertion from the no-shot recording.
            TSC.exit(points - first &gt; first ? 42 : 43)
    """)
    fireball_combo.write_text(fireball_source, encoding="utf-8")
    fireball_recording = directory / "fireball-combo.replay"
    run("UTC", "--record-replay", fireball_recording, fireball_combo,
        summary="Recorded 64 frames (0:02.000)")
    intro, *input_frames, footer, trailing = fireball_recording.read_bytes().rsplit(b"\n", 66)
    assert len(input_frames) == 64 and footer == b"E 64" and trailing == b""
    fire_input = input_frames[10].split()
    assert fire_input[-3] == b"1" and fire_input[-1] == b"0", fire_input
    # The last field is the secondary player’s held mask. Bit 6 is Shoot.
    fire_input[-1] = b"64"
    input_frames[10] = b" ".join(fire_input)
    fireball_playback = directory / "fireball-combo-with-shot.replay"
    fireball_playback.write_bytes(b"\n".join([intro, *input_frames, footer, trailing]))
    scored = invoke("UTC", "--play-replay", fireball_playback)
    assert scored.returncode == 42, (scored.returncode, scored.stdout)

    box_combo = directory / "box-combo.tsclvl"
    box_combo.write_text(combo_level.read_text(encoding="utf-8").replace("<script>", """
      <box>
        <property name="uid" value="95"/>
        <property name="type" value="bonus"/>
        <property name="item" value="0"/>
        <property name="posx" value="520"/>
        <property name="posy" value="-60"/>
      </box>
      <script>
    """, 1).replace("stomp.call(actor, UIDS[92])", """
            bx, by, bw, bh = UIDS[95].collision_rect
            target = UIDS[92]
            ex, ey, ew, eh = target.collision_rect
            target.x += bx + bw / 2 - ex - ew / 2
            target.y += by - ey - eh
            px, py, pw, _ = actor.collision_rect
            actor.x += bx + bw / 2 - px - pw / 2
            actor.y += by + bh + 2 - py
            actor.velocity_y = -8
    """), encoding="utf-8")
    box_output = run("UTC", "--record-replay", directory / "box-combo.replay", box_combo)
    frames = next(int(line.split()[1]) for line in box_output.splitlines()
                  if line.startswith("Recorded "))
    assert 1 < frames < 64, box_output

    if os.name == "posix":
        import resource
        import signal

        def limit_recording_size(size):
            signal.signal(signal.SIGXFSZ, signal.SIG_IGN)
            resource.setrlimit(resource.RLIMIT_FSIZE, (size, size))

        limited = directory / "limited.replay"
        failure = invoke("UTC", "--record-replay", limited, level, "--seed", "42",
                         preexec_fn=lambda: limit_recording_size(4096))
        assert failure.returncode != 0 and "Cannot write the replay" in failure.stdout, failure.stdout
        assert not limited.exists()
        run("UTC", "--record-replay", limited, level, "--seed", "42")
        run("UTC", "--play-replay", limited)

        unfinished = directory / "missing-recording-footer.replay"
        footer_limit = limited.stat().st_size - 1
        failure = invoke("UTC", "--record-replay", unfinished, level, "--seed", "42",
                         preexec_fn=lambda: limit_recording_size(footer_limit))
        assert failure.returncode != 0 and "Cannot finish writing the replay" in failure.stdout, failure.stdout
        assert not any(line.startswith(("Played ", "Recorded ")) for line in failure.stdout.splitlines()), failure.stdout
        assert not unfinished.exists()

    if hasattr(os, "mkfifo"):
        pipe = directory / "replay-pipe"
        os.mkfifo(pipe)
        run("UTC", "--play-replay", pipe, error="Cannot read the replay header")
        run("UTC", "--play-replay", replay, pipe, error="Cannot read the replay's level file")
        pipe_output = directory / "pipe-output.replay"
        run("UTC", "--record-replay", pipe_output, pipe, error="Cannot read the replay's level file")
        assert not pipe_output.exists()

    run("UTC", "--record-replay", retry, level)
    original = retry.read_bytes()
    run("UTC", "--record-replay", retry, level, error="The replay output file already exists")
    assert retry.read_bytes() == original
    shared_replay = directory / "concurrent.replay"
    run_concurrently("--record-replay", shared_replay, level,
                     expected_error="The replay output file already exists")
    run("UTC", "--play-replay", shared_replay)

    header, attachment, payload = replay.read_bytes().split(b"\n", 2)
    marker, _, length = attachment.split()
    assert marker == b"S"
    length = int(length)
    assert payload[:length] == level.read_bytes()
    assert payload[length:length + 1] == b"\n"
    snapshot = attachment + b"\n" + payload[:length + 1]
    after_level = payload[length + 1:]
    library_header, remaining = after_level.split(b"\n", 1)
    library_type, script_count = library_header.split()
    assert library_type == b"R" and int(script_count) > 0
    for _ in range(int(script_count)):
        script_checksum, script_header, script_payload = remaining.split(b"\n", 2)
        assert script_checksum.startswith(b"H ") and script_header.startswith(b"S ")
        script_size = int(script_header.split()[2])
        assert script_payload[script_size:script_size + 1] == b"\n"
        remaining = script_payload[script_size + 1:]
    library = after_level[:len(after_level) - len(remaining)]
    records = [header.decode(), *remaining.decode().splitlines()]
    assert records[0].startswith("TSC-LEVEL-REPLAY-11 "), records[0]
    assert records[-1] == "E 4", records

    def write_records(path, lines, include_library=True):
        scripts = library if include_library else b""
        path.write_bytes(lines[0].encode() + b"\n" + snapshot + scripts + ("\n".join(lines[1:]) + "\n").encode())

    run("Europe/Helsinki", "--play-replay", replay, level, "--video", video,
        summary="Played 4 frames (0:00.125)")
    check_video(video)
    past_end = invoke("UTC", "--play-replay", replay, "--pause-at", "99")
    assert past_end.returncode == 0, past_end.stdout
    assert "Replay ended before requested pause at frame 99" in past_end.stdout.splitlines(), past_end.stdout
    assert "Played 4 frames (0:00.125)" in past_end.stdout.splitlines(), past_end.stdout
    run("UTC", "--play-replay", replay, level, "--pause-at", "-1",
        error="Replay pause frame must be an unsigned 64-bit decimal integer")
    original_level = level.read_bytes()
    level.write_text("<level/>", encoding="utf-8")
    run("UTC", "--play-replay", replay, level, error="The replay was recorded with a different level file")
    level.unlink()
    portable_video = directory / "portable.y4m"
    run("UTC", "--play-replay", replay, "--video", portable_video)
    assert portable_video.read_bytes() == video.read_bytes()
    level.write_bytes(original_level)

    for version in (6, 7, 8, 9, 10):
        older = directory / f"version-{version}.replay"
        legacy_header = records[0].replace("REPLAY-11", f"REPLAY-{version}")
        if version < 9:
            legacy_header = legacy_header.rsplit(" ", 1)[0]
        legacy_frames = records[2:-1] if version == 10 else [frame.rsplit(" ", 1)[0] for frame in records[2:-1]]
        write_records(older, [legacy_header, records[1], *legacy_frames, records[-1]], include_library=version >= 8)
        run("UTC", "--play-replay", older)

    actor_level = directory / "actor-controls.tsclvl"
    actor_level.write_text(LEVEL_START + """
      <script>
        Level.spawn_player(325, -81, {left: 'j', right: 'k'})
        $steps = 0
        Timer.every(31) do
          $steps += 1
          Level.finish(false) if $steps == 4
        end
      </script></level>
    """, encoding="utf-8")
    actor_replay = directory / "actor-controls.replay"
    run("UTC", "--record-replay", actor_replay, actor_level)
    run("UTC", "--play-replay", actor_replay)
    intro, first, *rest = actor_replay.read_bytes().rsplit(b"\n", 6)
    fields = first.split()
    controls = 2 + int(fields[1])
    assert len(fields) == controls + 3 and fields[controls] == b"1", fields
    assert int(fields[controls + 1]) > 0, fields
    bad_actor_replay = directory / "wrong-actor-identity.replay"
    wrong_actor = b" ".join([*fields[:controls + 1], str(int(fields[controls + 1]) + 1).encode(), fields[-1]])
    bad_actor_replay.write_bytes(b"\n".join([intro, wrong_actor, *rest]))
    run("UTC", "--play-replay", bad_actor_replay, error="Additional player identity does not match")

    legacy_actor_replay = directory / "legacy-actor-controls.replay"
    intro_v10 = intro.replace(b"TSC-LEVEL-REPLAY-11 ", b"TSC-LEVEL-REPLAY-10 ", 1)
    legacy_actors = []
    for frame in [first, *rest[:-2]]:
        fields_v10 = frame.split()
        uid = 3 + int(fields_v10[1])
        legacy_actors.append(b" ".join(fields_v10[:uid] + fields_v10[uid + 1:]))
    legacy_actor_replay.write_bytes(b"\n".join([intro_v10, *legacy_actors, *rest[-2:]]))
    run("UTC", "--play-replay", legacy_actor_replay)
    missing_actor_replay = directory / "missing-actor-controls.replay"
    missing = b" ".join([*fields[:controls], b"0"])
    missing_actor_replay.write_bytes(b"\n".join([intro, missing, *rest]))
    run("UTC", "--play-replay", missing_actor_replay, error="Missing additional player controls")

    if os.name != "nt":
        # Give the recorder a library the playback installation does not have.
        installed_data = Path(environment["TSC_DATA_DIR"]).resolve()
        recording_data = directory / "recording-data"
        recording_data.mkdir()
        for asset in installed_data.iterdir():
            if asset.name != "scripting":
                (recording_data / asset.name).symlink_to(asset, target_is_directory=asset.is_dir())
        shutil.copytree(installed_data / "scripting", recording_data / "scripting")
        script = recording_data / "scripting" / "zz_replay_library_test.rb"
        script.write_text("def replay_library_test; 42; end\n", encoding="utf-8")
        library_level = directory / "script-library.tsclvl"
        library_level.write_text(
            LEVEL_START
            + "<script>Timer.every(31) { Level.finish(false) if replay_library_test == 42 }</script></level>",
            encoding="utf-8",
        )
        custom_replay = directory / "script-library.replay"
        environment["TSC_DATA_DIR"] = str(recording_data)
        run("UTC", "--record-replay", custom_replay, library_level)
        environment["TSC_DATA_DIR"] = str(installed_data)
        script.unlink()
        library_level.unlink()
        run("UTC", "--play-replay", custom_replay)
        broken_library = directory / "broken-library.replay"
        original_script = b"def replay_library_test; 42; end"
        captured = custom_replay.read_bytes()
        assert captured.count(original_script) == 1
        broken_library.write_bytes(captured.replace(original_script, b"def replay_library_test; 43; end"))
        run("UTC", "--play-replay", broken_library, error="Embedded replay script checksum mismatch")

    parent = directory / "replay-parent.tsclvl"
    child = directory / "replay-child.tsclvl"
    parent.write_text(
        LEVEL_START + f"""<levelexit>
          <property name="uid" value="77"/>
          <property name="type" value="2"/>
          <property name="level_name" value="{child.as_posix()}"/>
          <property name="entry" value="scripted-entry"/>
          <property name="return_level_name" value="{parent.as_posix()}"/>
        </levelexit>
        <script>
          Level.set_data(:scene, "parent-only", 3)
          Level.set_data(:level, "run-state", 7)
          Timer.every(31) do
            if $went
              raise "departed scene values survived return" unless Level.data(:scene, "parent-only").nil?
              raise "run state was lost" unless Level.data(:level, "run-state") == 7
              Level.finish(false)
            else
              $went = true
              UIDS[77].activate
            end
          end
        </script></level>""",
        encoding="utf-8",
    )
    child.write_text(
        LEVEL_START + """<levelexit>
          <property name="uid" value="78"/>
          <property name="type" value="2"/>
        </levelexit>
        <script>
          entry = LevelEntry.new
          entry.name = "scripted-entry"
          entry.on_enter do
            raise "child inherited parent scene values" unless Level.data(:scene, "parent-only").nil?
            raise "sublevel lost run state" unless Level.data(:level, "run-state") == 7
            Level.set_data(:scene, "parent-only", 9)
            Timer.every(31) { UIDS[78].activate }
          end
        </script></level>""",
        encoding="utf-8",
    )
    transitions = directory / "transitions.replay"
    run("UTC", "--record-replay", transitions, parent)
    # Enter the child once, then return to the cached parent.
    data = transitions.read_bytes()
    original_parent = parent.read_bytes()
    assert data.count(original_parent) == 1 and data.count(child.read_bytes()) == 1
    run("UTC", "--play-replay", transitions, parent)
    parent.unlink()
    child.unlink()
    portable_directory = directory / "portable"
    portable_directory.mkdir()
    portable_transitions = portable_directory / transitions.name
    transitions.rename(portable_transitions)
    run("Europe/Helsinki", "--play-replay", portable_transitions)

    # Simulate absolute Windows paths for both the destination and the cached return.
    foreign_parent = (
        original_parent.replace(child.as_posix().encode(), b"C:\\recordings\\replay-child.tsclvl")
        .replace(parent.as_posix().encode(), b"C:\\recordings\\replay-parent.tsclvl")
    )
    assert foreign_parent != original_parent
    transition_header, source_metadata, transition_payload = data.split(b"\n", 2)
    checksum = str(source_hash(original_parent)).encode()
    foreign_checksum = str(source_hash(foreign_parent)).encode()
    tail = transition_payload[len(original_parent) + 1:]
    assert tail.count(b"L " + checksum + b"\n") == 1
    foreign_replay = portable_directory / "windows-path.replay"
    path_hash = str(source_hash(b"C:/recordings/replay-parent.tsclvl")).encode()
    foreign_header = transition_header.rsplit(b" ", 1)[0].replace(
        b" " + checksum + b" ", b" " + foreign_checksum + b" ", 1
    )
    foreign_replay.write_bytes(
        foreign_header + b" " + path_hash
        + b"\n" + source_metadata.rsplit(b" ", 1)[0] + b" " + str(len(foreign_parent)).encode()
        + b"\n" + foreign_parent + b"\n"
        + tail.replace(b"L " + checksum + b"\n", b"L " + foreign_checksum + b"\n", 1)
    )
    run("Europe/Helsinki", "--play-replay", foreign_replay)



    invalid_metadata = directory / "invalid-metadata.replay"
    fields = header.split()
    fused_header = b" ".join([fields[0], fields[1] + b"+" + fields[2], *fields[3:]])
    negative_seed = b" ".join([*fields[:2], b"-1", *fields[3:]])
    signed_path = b" ".join([*fields[:4], b"+" + fields[4]])
    for altered, error in (
        (fused_header, "Invalid or unsupported replay header"),
        (negative_seed, "Invalid or unsupported replay header"),
        (signed_path, "Invalid replay level path identifier"),
    ):
        invalid_metadata.write_bytes(altered + b"\n" + attachment + b"\n" + payload)
        run("UTC", "--play-replay", invalid_metadata, error=error)

    signed_size = b" ".join([*attachment.split()[:2], b"+" + attachment.split()[2]])
    invalid_metadata.write_bytes(header + b"\n" + signed_size + b"\n" + payload)
    run("UTC", "--play-replay", invalid_metadata, error="Missing or invalid embedded replay level")

    invalid_metadata.write_bytes(header + b"\n" + snapshot +
                                 after_level.replace(b"R ", b"R +", 1))
    run("UTC", "--play-replay", invalid_metadata, error="Missing or invalid replay script library")

    corrupted_level = directory / "corrupted-level.replay"
    changed = bytes([payload[0] ^ 1]) + payload[1:]
    corrupted_level.write_bytes(header + b"\n" + attachment + b"\n" + changed)
    run("UTC", "--play-replay", corrupted_level, error="Embedded replay level checksum mismatch")

    for seed in ("0", "4294967295"):
        seeded = directory / f"seed-{seed}.replay"
        duplicate = directory / f"seed-{seed}-again.replay"
        run("UTC", "--record-replay", seeded, level, "--seed", seed)
        run("Pacific/Honolulu", "--record-replay", duplicate, level, "--seed", seed)
        # Live controls can differ. The seed and the scripted finish frame
        # must agree regardless of the recorded keyboard or controller input.
        for path in (seeded, duplicate):
            lines = path.read_text(encoding="utf-8").splitlines()
            assert lines[0].split()[2] == seed and lines[-1] == "E 4", lines
            run("Europe/Helsinki", "--play-replay", path, level)

    rejected_replay = directory / "invalid-seed.replay"
    for seed in ("-1", "4294967296", "4x", ""):
        run("UTC", "--record-replay", rejected_replay, level, "--seed", seed,
            error="Replay seed must be an unsigned 32-bit decimal integer")
        assert not rejected_replay.exists()

    dialog_level = directory / "dialog.tsclvl"
    dialog_source = """  <script>
      Timer.every(31) do
        box = TextBox.new
        box.start_at(660, -200)
        box.text = "Playback reaches this dialog without waiting for input"
        box.activate
        Level.finish(false)
      end
    </script>
    """
    dialog_level.write_text(LEVEL_START + dialog_source + "</level>\n", encoding="utf-8")
    dialog_hash = level_hash(dialog_level)
    dialog_replay = directory / "dialog.replay"
    dialog_replay.write_text(
        f"TSC-LEVEL-REPLAY-5 {dialog_hash} 12345 0\nL {dialog_hash}\n0 0\nE 1\n",
        encoding="utf-8",
    )
    run("UTC", "--play-replay", dialog_replay, dialog_level)

    timed_dialog_level = directory / "timed-dialog.tsclvl"
    timed_dialog_level.write_text(
        LEVEL_START + dialog_source.replace("box.activate", "box.activate(0.05)") + "</level>\n",
        encoding="utf-8",
    )
    timed_dialog_replay = directory / "timed-dialog.replay"
    run("UTC", "--record-replay", timed_dialog_replay, timed_dialog_level, "--seed", "12345")
    assert timed_dialog_replay.read_text(encoding="utf-8").splitlines()[-1] == "E 1"
    run("UTC", "--play-replay", timed_dialog_replay, timed_dialog_level)

    incompatible = directory / "incompatible.replay"
    bad_checksum = int(records[1].split()[1]) ^ 1
    write_records(incompatible, [records[0], f"L {bad_checksum}", *records[2:]])
    retry_video = directory / "retry.y4m"
    run("UTC", "--play-replay", incompatible, level, "--video", retry_video,
        error="Level changed since the replay was recorded")
    assert not retry_video.exists()
    run("UTC", "--play-replay", replay, level, "--video", retry_video)
    check_video(retry_video)
    run("UTC", "--play-replay", replay, level, "--video", retry_video,
        error="The video output file already exists")
    check_video(retry_video)

    missing_directory_video = directory / "missing-output-dir" / "clock.y4m"
    run("UTC", "--play-replay", replay, "--video", missing_directory_video,
        error="The replay video output directory does not exist")
    assert not missing_directory_video.parent.exists()

    shared_video = directory / "concurrent.y4m"

    run_concurrently("--play-replay", replay, "--video", shared_video,
                     expected_error="The video output file already exists")
    check_video(shared_video)

    sized_video = directory / "clock-801x601.y4m"
    run("UTC", "--play-replay", replay, level, "--video", sized_video, "--video-size", "801x601")
    check_video(sized_video, (801, 601))

    rejected_video = directory / "invalid.y4m"
    run("UTC", "--play-replay", replay, level, "--video", rejected_video, "--video-size", "8192x0",
        error="Video size must be WIDTHxHEIGHT")
    assert not rejected_video.exists()

    for label, payload in (
        ("missing", replay.read_bytes().rsplit(b"\n", 2)[0] + b"\n"),
        ("incomplete", replay.read_bytes()[:-1]),
    ):
        truncated = directory / f"{label}-footer.replay"
        truncated.write_bytes(payload)
        partial_video = directory / f"{label}-footer.y4m"
        run("UTC", "--play-replay", truncated, "--video", partial_video, error="missing its end record")
        assert not partial_video.exists()

    # A valid footer passes the preflight even when a later frame is corrupt.
    broken_frame = directory / "broken-frame.replay"
    partial_video = directory / "partial-frame.y4m"
    lines = records.copy()
    lines[3] = "bad"
    write_records(broken_frame, lines)
    run("UTC", "--play-replay", broken_frame, "--video", partial_video, error="Invalid replay frame")
    assert not partial_video.exists()
    run("UTC", "--play-replay", replay, "--video", partial_video)
    check_video(partial_video)

    empty_replay = directory / "empty.replay"
    empty_video = directory / "empty.y4m"
    write_records(empty_replay, [*records[:2], "E 0"])
    run("UTC", "--play-replay", empty_replay, summary="Played 0 frames (0:00.000)")
    run("UTC", "--play-replay", empty_replay, "--video", empty_video, error="The replay has no frames to export")
    assert not empty_video.exists()

    corrupt = directory / "corrupt.replay"
    write_records(corrupt, [*records[:-1], "E 5"])
    run("UTC", "--play-replay", corrupt, level, error="Invalid replay end record")

    for index, error in (
        (0, "Invalid replay level path identifier"),
        (1, "Unexpected level load during replay"),
        (2, "Invalid additional player count"),
        (-1, "Invalid replay end record"),
    ):
        malformed = directory / "embedded-null.replay"
        lines = records.copy()
        lines[index] += "\0x"
        write_records(malformed, lines)
        run("UTC", "--play-replay", malformed, level, error=error)

    for frame, error in (
        ("0+0 0", "Invalid replay frame"),
        ("-0 0 0", "Invalid replay frame"),
        ("0 0 1 7+0", "Invalid additional player identity"),
    ):
        malformed = directory / "invalid-numeric-fields.replay"
        lines = records.copy()
        lines[2] = frame
        write_records(malformed, lines)
        run("UTC", "--play-replay", malformed, level, error=error)

    legacy_level = directory / "legacy.tsclvl"
    legacy_level.write_text(LEVEL_START + "</level>\n", encoding="utf-8")
    checksum = level_hash(legacy_level)
    for version in (1, 2, 3, 4):
        legacy = directory / f"legacy-{version}.replay"
        lines = [f"TSC-LEVEL-REPLAY-{version} {checksum} 12345 0"]
        if version >= 2:
            lines.append(f"L {checksum}")
        lines.append("0 0")
        if version >= 3:
            lines.append("E 1")
        legacy.write_text("\n".join(lines) + "\n", encoding="utf-8")
        run("UTC", "--play-replay", legacy, legacy_level)
        run("UTC", "--play-replay", legacy, error="This replay requires a level file")
        if version <= 2:
            legacy.write_text("\n".join(lines), encoding="utf-8")
            run("UTC", "--play-replay", legacy, legacy_level, summary="Played 1 frames (0:00.031)")
            legacy.write_text("\n".join([*lines[:-1], "0"]), encoding="utf-8")
            run("UTC", "--play-replay", legacy, legacy_level, error="Invalid replay frame")


if __name__ == "__main__":
    if len(sys.argv) != 2:
        sys.exit(f"Usage: {sys.argv[0]} /path/to/tsc")
    with tempfile.TemporaryDirectory(prefix="tsc-replay-") as scratch:
        test_replays(Path(sys.argv[1]).resolve(), Path(scratch))
    print("Replay recording, embedded levels and scripts, video export, and v1–v10 compatibility passed.")
