# Image settings files

A `.settings` file describes a sprite image. Put it next to the image and use
the same stem, such as `1.png` and `1.settings`. Write one directive per line
with a single space between values. Blank lines and lines beginning with `#`
are ignored. Use underscores in names that contain several words. Save settings
as UTF-8. UTF-16 and UTF-32 files are also accepted with a byte order mark.

For example, `pixmaps/enemy/eato/brown/1.settings` contains:

```text
width 36
height 36
col_rect 4 14 28 22
author Helios
name brown
```

## Source image and dimensions

- `base IMAGE INHERIT` loads a different image. TSC looks beside the
  `.settings` file first, then in the game's `pixmaps` directory. With
  `INHERIT` set to `1`, TSC also reads the base image's `.settings` file.
  Use double quotes around paths containing spaces, for example
  `base "forest tiles/green.png" 1`.
  Write overrides after the `base` line because inheritance is applied when
  that line is read. Use `0` to reuse only the image.
- `width W` and `height H` set the sprite's logical dimensions in game
  pixels. Positive values override the corresponding image dimensions.
- `int_x X` and `int_y Y` offset where the image is drawn relative to the
  sprite's position. Positive values move the image right and down.
- `rotation X [Y [Z]]` sets the image rotations in degrees. Use `180 0 0`
  for a vertical mirror, `0 180 0` for a horizontal mirror, and `0 0 90`
  for a quarter turn in the screen plane. Omitted axes retain their
  default or inherited values.
- `mipmap 1` enables lower-resolution copies of the texture to reduce
  aliasing when the image is drawn smaller. Mipmaps are off by default.
  Use `mipmap 0` after a `base` line to disable inherited mipmaps.

For example, a horizontal variant of a small blue pipe inherits the image
and settings from `ver.png` with these lines:

```text
base ver.png 1
rotation 0 0 90
name Blue_Small_Horizontal
```

## Collision and ground behavior

- `col_rect X Y W H` sets the collision rectangle relative to the image.
  `X` and `Y` are measured from its left and top edges. Both dimensions
  must be positive for the override to take effect.
- `massivity TYPE` sets the default collision behavior. Older files may
  use `type`, which still works and reports a deprecation warning.

  | Value | Behavior |
  | --- | --- |
  | `passive` | Nonblocking background sprite. This is the default. |
  | `front_passive` | Nonblocking foreground sprite. |
  | `massive` | Solid sprite. |
  | `halfmassive` | Platform that blocks a character landing on it from above. |
  | `climbable` | Sprite the player can climb. |

- `ground_type TYPE` selects effects for walking on the surface. The
  supported values are `normal`, `earth`, `ice`, `sand`, `stone`, and
  `plastic`. Ground types can change movement and particles. For example,
  the player slides on ice and kicks up dirt on earth.

## Editor and asset metadata

- `name NAME` is the image label shown in the editor. Its gettext message
  uses the `image name` context and replaces underscores with spaces. When no
  translation is available, the editor shows the original label with spaces.
- `editor_tags TAGS` assigns a semicolon-separated list of tags. Include
  `level` for the level editor or `world` for the world editor, plus the
  tags required by the menu category. For example, `level;small_pipe`
  puts an image in the level editor's **Small Pipes** category. The category
  tags are listed in [level_menu.xml](../../data/editor/level_menu.xml)
  and [world_menu.xml](../../data/editor/world_menu.xml).
- `obsolete 1` marks the image as obsolete. Existing sprites still load,
  and the editor overlays their collision rectangles in red. Use
  `obsolete 0` after a base directive to clear an inherited flag.
- `author NAME` and `license LICENSE` record the asset's attribution.
  The parser accepts `license` as a note for readers.
