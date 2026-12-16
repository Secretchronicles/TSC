The Secret Chronicles of Dr. M.
===============================

“The Secret Chronicles of Dr. M.” is a 2D sidecrolling platform game,
with a rich set of graphics, music, and an advanced level editor that
allows you to create your own levels. The level editor allows for
in-game scripting so there are no borders apart from your imagination.

The project is a fork of [SMC](http://www.secretmaryo.org), which is
not developed actively anymore. Note this is not merely a continuation
of SMC, but we have our own goals and design principles we are slowly
integrating into both the codebase and the artwork.

How to install?
---------------

See the [download page](https://secretchronicles.org/en/download/) and
[GitHub releases](https://github.com/Secretchronicles/TSC/releases) for
available packages. For macOS, use the disk image for your Mac’s
architecture when one is available, or follow the
[macOS build instructions](INSTALL.md#vii-building-on-macos).

Recording and watching replays
------------------------------

To record a custom level, run the first command and play the level. Finish the
level to complete the recording. The replay embeds the level, so you can play
it back or export a silent video without passing the original level file.

    tsc --record-replay run.replay level.tsclvl
    tsc --play-replay run.replay
    tsc --play-replay run.replay --video run.y4m

The optional recording flag `--seed UINT32` sets the random seed for the run.

TSC reads replay formats 1 through 11. Formats 1 through 5 require the level
file used to record the replay. Later formats embed the starting level. The
current format also embeds visited sublevels and the script library.
Playback applies the recorded inputs using the running TSC engine. Changes to
game logic or assets can affect the result.

Choose **Open replay** from the title menu and enter the path to a replay
that contains its level. Playback starts paused. **Space** pauses or resumes
and **Home** restarts playback at frame zero. While paused, the **Right arrow**
advances one frame, **Left arrow** goes back one frame by replaying from the
start. **Page Up** goes back one second and **Page Down** advances one
second of game time. **V**
exports the remaining frames as a silent `.y4m` video beside the replay, adding
a number if the video already exists.
In windowed mode, the title displays the current frame and elapsed replay
time. Press **I** to show the main player’s held controls and the presses (+)
and releases (-) recorded for the current frame. With input details visible,
**Tab** cycles through the main player and any additional held inputs recorded
for that frame. Run `tsc --help` for recording
and playback from the command line using the same playback keys. **Esc**
returns to the title menu when the replay was opened there. The title menu
shows the total frames and game time after a replay finishes. The command line
prints the total frames and game time after recording or playing a replay.
Use `tsc --play-replay FILE --pause-at FRAME` to pause after a particular
frame. Frame zero pauses before playback begins.

Converting older levels
-----------------------

Run `tsc --upgrade-level LEVEL` to write the converted XML to standard output.
Use `tsc --upgrade-levels DIRECTORY LEVEL...` to convert several levels. The
destination directory must already exist. Output files use the original base
names with a `.tsclvl` extension. Existing outputs are skipped with an error,
and the converter continues processing the other files.

Checking savegame files
-----------------------

Run `tsc --check-savegame FILE...` to check save files with the same parser
used by the Load menu. It reports each readable save's format version and
returns a failure status when any file is rejected. It also checks embedded
level snapshots without starting a game or checking installed level files.

Links
-----

* The TSC website: https://secretchronicles.org
* The mailing list: https://lists.secretchronicles.org/postorius/lists/tsc-devel.lists.secretchronicles.org/
* The forum: https://lists.secretchronicles.org/hyperkitty/list/tsc-devel@lists.secretchronicles.org/
* The wiki: https://wiki.secretchronicles.org
* The bugtracker: https://github.com/Secretchronicles/TSC/issues

Contributing
------------

Any contributions to the code, the graphics, the music, etc. are
greatly appreciated. However, before starting your work on the game,
please consider the following:

* You have to be familiar with at least the basics of using the Git
  version control system. This can be achieved by reading the first
  two chapters of [this great online Git
  book](http://git-scm.com/book). Also reading chapter 3 is highly
  recommended as we use branches all the time.
* If you want to contribute code, please read the coding
  conventions document in tsc/docs/pages/conventions.md.
* If you want to contribute artistic work, please read [the styleguide](https://wiki.secretchronicles.org/StyleGuide)
* If you specifically target issues from the issue tracker, please
  use “fixes #43” for bug tickets you fix and “closes #43” for other
  tickets you resolve as part of the message in your commits. This
  causes GitHub to automatically close the corresponding ticket if
  we merge your changes.

### Previewing website translations

The website source lives in [Secretchronicles/secretchronicles.github.io](https://github.com/Secretchronicles/secretchronicles.github.io).
With Git and Python 3 installed, run the preview server from the website
checkout so that links to shared images and styles resolve.

~~~sh
git clone https://github.com/Secretchronicles/secretchronicles.github.io.git
cd secretchronicles.github.io
python3 -m http.server 8000 --bind 127.0.0.1
~~~

Open [the Spanish home page](http://127.0.0.1:8000/es/) or
[the Spanish download page](http://127.0.0.1:8000/es/download/) in your
browser. Some pages under the Spanish path still contain English text.

Historical artwork sources are preserved in the
[last TSC revision containing the drafts](https://github.com/Secretchronicles/TSC/tree/cf2e2d99aebd6bd788348425e2f6e478a4e4a028/drafts).
The archive contains editable artwork and other reference files. Keep those
sources in the [Drafts repository](https://github.com/Secretchronicles/Drafts)
and place the exported assets under `tsc/data/`.

Custom local configurations are provided for Emacs and ViM. In order for local
ViM configurations to work, you will need the localvimrc plugin, which can be
installed with the following command on most Bourne-compatible shells:

~~~sh
mkdir -p ~/.vim/plugin
cd ~/.vim/plugin
wget https://raw.githubusercontent.com/embear/vim-localvimrc/master/plugin/localvimrc.vim
~~~

Local co-op
-----------

Choose **Two players** on the title screen, then select a campaign, world
or level. In levels the keyboard controls the left view and the gamepad
controls the right view. The game uses the selected gamepad or the first
connected one. The world map is shared.

The second player starts with the first player unless the level already
has a **Local co-op player**. Place one in the level editor to set a
separate starting point and enable co-op even from **Start**. An authored
`coop_player` can set the zero-based `gamepad` property to use another slot.

Each player collects their own keys and has their own reserve item. To hand
over one key, stand next to the other player, hold **Down**, and press
**Action**. Each player's **Item** control uses their own reserve. Score,
jewels, lives, and level progress are shared. Player one activates level exits.
If player two dies, their slot stays inactive until the scene restarts or a
save with a living partner is loaded.

The regular Save and Load menus also save the partner's position, movement,
form, active state, reserve, and key count.

Network multiplayer
-------------------

Open **Multiplayer** from the title or pause menu and select **Enable / Disable**
to enable it for this run. To accept connections, enter a local TCP port and
select **Listen**. On the other computer, enter the listener's IPv4 or IPv6
address and port, then select **Connect**. Outside a local network, the person
listening may need to allow the port in their firewall or forward it on their
router. The game never changes firewall or router settings.

Compare the displayed SHA-256 fingerprints with each other over a trusted
channel. Each player then enters the other player's peer ID and selects
**Approve**. Approved peers exchange their connected-player lists, including
addresses, fingerprints, and any advertised listening ports. For a group,
connect to and approve each peer you want to play or chat with. Select
**Disconnect** to remove a peer or disable multiplayer to close all connections.

TSC generates a private key and self-signed certificate the first time you
enable multiplayer. The identity is kept in `multiplayer-identity.pem` in your
TSC user data directory. Each connection exchanges certificates and uses TLS 1.3.
Keep the identity file private.

Open **Chat** or press **F8**. Drag the translucent window by its title bar,
resize it from its edges, or double-click the title bar to collapse or expand
it. Leave the IDs field blank to send to every approved peer, or enter one or
more peer IDs separated by spaces. Press **Enter** or select **Send**.

Remote players appear in the same version of a level in both solo and local
split-screen play. Remote avatars show player positions. Level objects,
physics, inventories, and progress run independently on each computer.

License
-------

TSC is a two-dimensional jump’n’run platform game.

Copyright © 2003-2011 Florian Richter

Copyright © 2012-2019 The TSC Contributors

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or (at
your option) any later version.

This program is distributed in the hope that it will be useful,
but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
GNU General Public License for more details.

You should have received a copy of the GNU General Public License
along with this program.  If not, see <http://www.gnu.org/licenses/>.

* _See COPYING for the full license text._
* _See tsc/docs/authors.txt for the full list of authors._

Graphics, music, and any other artistic content in the game is _not_
licensed under the GPL. These assets undergo different terms as
outlined as follows: they are normally licensed under some kind of CC
license, as specified by an accompanying `.txt` or `.settings` file
to an asset that gives both the author(s) and the license of the asset
in question. Those assets whose accompanying `.txt` or `.settings`
file does not specify a license are licensed under the old SMC
Contribution license, which is included as the file
`tsc/docs/pages/old_smc_contribution_license.md`. Those assets were
inherited from SMC when TSC was forked off it, and we are looking for
a graphics artist to replace them with original art.
