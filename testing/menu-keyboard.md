# Menu keyboard regression checks

Use a temporary player profile so changed settings do not affect your game.
Keep the pointer still while testing.

On Windows 11, launch in a 1024 × 768 window. Check that the Menu panel,
all eight buttons, the selection arrow, version and website stay visible
over the moving title scene. Repeat after switching to full screen and
back. The parchment logo alone is part of the scene and does not count
as a visible menu.

1. From Start, press Up to reach Quit, then Down to return to Start.
   Press Down to select Two players, Down again for Multiplayer, then
   Down and Enter to open Options.
2. Press Right to open Video and Left to return to Game. Press Left again
   to wrap to Editor and Right to return to Game.
3. Press Down to highlight Always Run. Press Enter to change the marker
   from `>` to `<>`. Right should change the value. Press Left to restore
   it and Enter to finish. Down should now select the horizontal camera speed.
4. Switch to Keyboard. Down selects the scroll speed slider, then Down
   selects the first shortcut. Down again selects the second shortcut.
   Press Enter and release it. The prompt should keep waiting for a key.
   Press Escape to cancel and check that the binding is unchanged.
5. On a freshly selected tab press Up to highlight Back and Enter to
   return to the main menu. Open Start. Right should select Worlds,
   Left should select Campaigns and another Left should select Levels.
   Use Up and Down to choose a level and Enter to start it.
6. Repeat with the keypad Enter key. Check that clicking tabs clears
   the previous marker and that mouse controls still work.

## Gamepad menu direction

1. Start with a fresh profile. Check that the arrow follows the highlighted
   main menu button when using a gamepad, mouse or keyboard.
2. Open Options → Joystick. Reverse menu up/down should be unchecked,
   including when upgrading an old Mac profile with `joy_reverse_menu` enabled.
   Verify startup prints no unknown-option warning for that key.
   Check that Up and Down
   on both the stick and D-pad move the selection in the same direction.
   Repeat on the world map and check crouching with each player's pad.
   On Mac in Two players, press keyboard Down to crouch the red player.
   Press D-pad Down to crouch the yellow player. Release to stand up,
   then verify D-pad Up does not crouch. Repeat with the analog stick.
3. Toggle it. Verify the vertical direction changes immediately in Options
   and the main menu. Left and right, keyboard arrows and gameplay controls
   should stay unchanged.
4. Restart and check that the choice persists. Reset joystick settings
   and verify the platform default is restored.

## Two players

1. Choose Two players, select Levels and open basic_cave. Check that the
   left camera follows the keyboard player and the right follows the pad.
   A black divider should stay centered when resizing the window.
2. Hold right on both devices, then release the keyboard key. Only the
   second player should keep moving. Pause and resume without adding a
   third player or moving either player back to the start.
3. Save and reload. Both views and the partner's position should return.
4. Choose Start on the title screen and open basic_cave again. Check that
   there is just one view. A level with its own co-op start should still
   use that start exactly once in either mode.

## Multiplayer input

1. Open Multiplayer. Click each port once and type 42476. Press Backspace
   twice and type 12. Verify that the result is 42412. Click inside the
   active field to place the caret and edit just one digit.
2. In the address field, type 127.0.0.2, press Backspace and type 1.
   Check that the result is 127.0.0.1. Repeat the last edit several times.
3. Enable multiplayer and open Chat. Type two player IDs separated by a
   space. In the message field try digits, spaces, accented letters and
   repeated Backspace. Check that the caret follows the visible text.
4. With no peers connected, click Send twice quickly. Both clicks should
   report a connection error. Type more text without clicking the message
   field again. The unsent message should still be editable.
