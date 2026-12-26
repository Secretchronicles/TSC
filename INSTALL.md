Installation instructions for TSC
=================================

Time-stamp: <2026-04-22 19:51:00 quintus>

TSC uses [CMake][1] as the build system, so the first thing you have to
ensure is that you have CMake installed.

TSC builds on Linux, Windows, and macOS.
On Windows, testing is done on Windows 7.
**Windows XP is unsupported**.

TSC can be installed either from Git, meaning that you clone the
repository, or from a release tarball, where for the purpose of this
document a beta release is considered a release. Finally, you have the
possibility to cross-compile to Windows from Linux either from Git or
from a release tarball. Each of these possibilities will be covered
after we have had a look on the dependencies. Note that if you want
to crosscompile, you should probably read this entire file and not
just the section on crosscompilation to get a better understanding.

Installation instructions tailored specifically towards compiling TSC
from Git on Lubuntu 16.10 can be found in the separate file
tsc/docs/pages/compile_on_lubuntu_16_10.md.


Contents
--------

I. Dependencies
  1. Common dependencies
  2. Optional Windows dependencies

II. Configuration options

III. Installing from a released tarball

IV. Installing from Git

V. Upgrade notices

VI. Compiling on Windows with MSYS2
  1. Prepare MSYS2
  2. Install the build dependencies
  3. Build and run TSC

VII. Building on macOS

Build and release menu
----------------------

**Every local game build deletes and recreates `tsc/build`.** Save packages
and logs you want to keep before starting another build. Building both Mac
architectures cleans once and keeps Intel output under `tsc/build/x86_64`.
Run launches the executable directly from the build tree with data from
`tsc/data`. Install optionally creates a copy under `stage` inside the build
directory. Packaging reuses the compiled game without requiring that copy.

On Windows 11 x64, run `build.bat` from the repository root. Use an
Administrator command prompt for first-time system tool installation.
Close the game and other MSYS2 shells before building. The build updates
MSYS2 using pacman and installs missing tools with Chocolatey or WinGet.
The launcher checks `C:\msys64`, Chocolatey's configured tools directory
and `C:\tools\msys64`. Set `MSYS2_ROOT` to override detection.

1. `build.bat msys2` builds with UCRT64 and Ninja.
2. `build.bat vs2022` builds with Visual Studio 2022 and the x64 C++
   workload. MSYS2 supplies build utilities. The script uses vcpkg under
   `%LOCALAPPDATA%\TSC` for MSVC libraries and builds compatible versions
   of libsigc++, glibmm and libxml++ from verified GNOME archives.
   The build stops after producing `tsc\build\Release\tsc.exe`.
3. `build.bat play` runs the Visual Studio executable directly with data
   from `tsc\data`. For MSYS2 it runs `tsc\build\tsc.exe`.
4. Run standalone tests with a C++ compiler on PATH.
5. Choose a hosted package build.
6. List or cancel workflows.
7. Choose a release workflow.
8. `build.bat package-nsis` makes the NSIS installer from the last build.
9. `build.bat package-7z` makes and checks a portable archive from that build.

Choose **I** or run `build.bat install` to install the last build into
`tsc\build\stage`. Both Windows builds can run or package before this step.

Windows options 8 and 9 write to `tsc/build` without rebuilding the game.
For Visual Studio failures, check `tsc/build/build.log`. It includes vcpkg
output even if dependency installation fails before CMake starts. The
vcpkg checkout and dependency cache stay outside the clean build.

On macOS and Linux, run `./build.sh` and choose a topic, then an action.
Releases includes hosted packages, workflow management and release actions.
Enter 0 to go back or exit. Use `./build.sh --list` for direct commands.
The launchers call helpers under `scripts/`. Bash commands are also available
through `build.bat --list` and `build.bat <command>` with Git Bash or MSYS2.

In the Linux menu, option 1 installs Debian or Ubuntu build dependencies.
Options 2 and 3 build and run TSC. Option 4 (`./build.sh install-tsc`)
installs the game under `tsc/build/stage`.
To package that build, choose Linux, then Package TSC to
AppImage or Package TSC to Debian packages. The direct commands are
`./build.sh package-appimage` and `./build.sh package-deb`. Both write
to `dist/`. AppImage packaging uses wget, patchelf and squashfs-tools.
Debian packaging uses dpkg and dpkg-dev. The existing `build-appimage`
and `build-deb` commands still select hosted builds.

For Flatpak, option 7 installs the build dependencies. Option 8
(`build-flatpak`) creates the app and repository. Option 9 (`run-flatpak`)
launches the app directly. Option 10 (`package-flatpak`) creates
`tsc/build/TSC.flatpak`. Option 11 (`install-flatpak`) installs the bundle
for the current user.

The hosted commands require an authenticated GitHub CLI. Builds use the
TSC repository's `devel` branch as it exists on GitHub:

```sh
./build.sh release-all
./build.sh release-all-missing
./build.sh build-windows win64
./build.sh build-macos 26-arm64
./build.sh build-status
./build.sh stop-builds
```

Release All uses the version in the changelog. Release All Missing checks
the newest published release, including prereleases. Either command accepts
an explicit release tag. The tag sets the version in the binaries and package
names on all platforms, even if the changelog has no entry for it. To rebuild
an existing release, pass its tag to either command. Release All replaces each package and both
checksums as soon as the build finishes. It reports a failure if an old file
remains in place of an expected replacement. Release All Missing
checks packages and both checksum files before selecting builds. A new release run replaces earlier runs for the
same tag. Other active builds continue running.

Hosted package commands upload each package and both checksums to the
release named by CHANGELOG as soon as the package is ready. They also
save Actions artifacts. For an artifact-only run, use for example
`./build.sh build-windows --artifacts-only win64`. Scheduled builds
remain artifact-only. Combined packages wait for their own inputs.
Stop Builds requests cancellation of active TSC build and release workflows.

When both macOS 15 images and checksums are present, Release All Missing
can assemble the universal image from them while macOS 26 builds separately.
Recovery tries an Intel Mac first and retries a cancelled job once on
Apple silicon. A cancelled macOS 26 job gets one more attempt on macOS 26.
Build errors and workflow cancellations do not trigger these retries.

To use alternative runners, set the repository variables below to trusted
runner labels with the required tools and access to signing secrets.

| Job | Variable | Default |
| --- | --- | --- |
| macOS 15 arm64 | `TSC_MACOS_15_ARM_RUNNER` | `macos-15` |
| macOS 15 Intel | `TSC_MACOS_15_INTEL_RUNNER` | `macos-15-intel` |
| macOS 26 arm64 | `TSC_MACOS_26_RUNNER` | `macos-26` |
| macOS 26 retry | `TSC_MACOS_26_RETRY_RUNNER` | Same as first attempt |
| Universal image | `TSC_MACOS_UNIVERSAL_RUNNER` | `macos-15-intel` |
| Universal recovery retry | `TSC_MACOS_UNIVERSAL_RETRY_RUNNER` | `macos-15` |

Rerunning recovery also refreshes the download tables when
all packages are present, even with repository rebuilding disabled.

I. Dependencies
----------------

In any case, you will have to install a number of dependencies before
you can try installing TSC itself. The following sections list the
dependencies for each supported system.




### 1. Common dependencies ###

The following dependencies are required regardless of the system you
install to.

* A Ruby installation.
  * This is not required if you have a precompiled mruby available
    that you want to use instead of TSC's included static mruby.
    Ruby is only used to build mruby.
* The `pkg-config` program (optional for CMake dependency discovery).
* The `bison` program.
* OpenGL.
* GLEW OpenGL wrangler extension library.
* GNU Gettext.
* The LibPNG library.
* The DevIL library.
* The Expat library.
* The libxml++ library with ABI 2.6 (default) or ABI 3.0
  (configure with `-DUSE_LIBXMLPP3=ON`).
* The Freetype library.
* Boost >= 1.66 (Asio, Filesystem, Chrono, and Thread)
* OpenSSL >= 1.1.1 with TLS 1.3 support
* SFML >= 3.0.0
* X11 development headers, namely for libx11 and libxt
* gperf

Text box narration is available through the operating system on macOS and
Windows builds with SAPI. On Linux, to enable narration when building TSC,
install the Speech Dispatcher development package (such as
`libspeechd-dev` on Debian) before running CMake. A working Speech
Dispatcher service and voice are needed at runtime. Players can turn
narration on under **Options → Game → Read text boxes aloud**.

For optional controller vibration, install the SDL3 development package
(version 3.2 or newer) before running CMake. Players can enable vibration
under **Options → Joystick → Controller vibration**. Set
`-DENABLE_CONTROLLER_RUMBLE=OFF` to build without the vibration backend.

#### Example for Fedora ####
(Tested on Fedora 28)

~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~
sudo dnf install ruby rubygem-rake gperf pkgconf bison libGLEW \
freeglut-devel gettext openssl-devel libpng-devel libxml++-devel \
freetype-devel DevIL-devel boost SFML-devel gcc-c++ \
cegui-devel cmake @development-tools git libXt-devel
~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~

#### Example for Debian/Ubuntu ####

(specific instructions for Lubuntu 16.10 can be found in
tsc/docs/pages/compile_on_lubuntu_16_10.md).

Install core dependencies:

~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~
sudo apt install ruby-full rake gperf pkg-config bison libglew-dev \
  freeglut3-dev gettext libssl-dev libpng-dev libxml++2.6-dev \
  libfreetype6-dev libdevil-dev libboost1.58-all-dev libsfml-dev \
  libxt-dev libexpat1-dev cmake build-essential git git-core
~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~

### 2. Optional Windows dependencies ###
* The FreeImage library.
* For generating a setup installer:
  * The NSIS package.













II. Configuration options
-------------------------

This section describes possible configuration you may apply before
building. If you just want to build the game, you can skip it. If you
want custom configuration or want to package it for e.g. a Linux
distribution, read on. Each of the flags described in this section
needs to be passed when invoking cmake by use of a `-D` option,
e.g. `-DENABLE_SCRIPT_DOCS=OFF`. Default values are indicated in brackets.

The following options are available:

ENABLE_SCRIPT_DOCS [OFF]
: Build the scripting API documentation.

ENABLE_NLS [ON]
: Enables or disables use of translations. If disabled, TSC will use
  English only.

CEGUI_USE_EXPAT [OFF]
: This option is only used if USE_SYSTEM_CEGUI is set to ON.
  It tells TSC that you compiled CEGUI with Expat as the
  backend and will make the build system link to the Expat
  library. For the curious: To be precise, this option
  is forced to ON if USE_SYSTEM_CEGUI is set to OFF.

USE_SYSTEM_MRUBY [OFF]
: TSC embeds mruby for level scripting. If this option is turned
  off (default), then the mruby included in TSC's source tree is
  used for that. Turning this option on advises the build system
  to link against a system-provided mruby instead. This is useful
  for packaging and on odd systems on which TSC's included mruby does
  not build. However, keep in mind that TSC is developed only against
  the included mruby library. There's one major caveat you should
  make users aware of if enabling this option: if your mruby's
  version does not match the one included in TSC's sources, level
  scripts can fail due to version incompatibilities, especially
  if the version of mruby you provide is older than the one included
  in TSC's source tree. Check the version in the TSC source tree
  by executing $ git status in the mruby/mruby directory after
  updating the Git submodules.

USE_SYSTEM_CEGUI [OFF]
: The default build uses a bundled, patched CEGUI. It includes a
  `std::regex` validator for edit boxes and spinners. If opening Options
  fails with a missing `RegexMatcher` error, rebuild with this option
  set to OFF. To set it to ON, use a compatible system CEGUI build that
  provides a regex validator. If that build uses Expat, also set
  `CEGUI_USE_EXPAT=ON`.

USE_SYSTEM_PODPARSER [OFF]
: This option only has an effect if ENABLE_SCRIPT_DOCS is set to ON.
  If ON, it configures cmake to link the scripting API generator (scrdg)
  against the system-provided libpod-cpp. As scrdg is not installed
  in a normal setup (the programme is really only used for generating
  the scripting API HTML documents during the build process) there
  should rarely ever be a need to enable this option. If OFF,
  libpod-cpp is compiled from the Git submodule and linked into
  scrdg statically.

USE_LIBXMLPP3 [OFF]
: Selects the libxml++ 3.0 ABI. The Windows builds use this option.
  Leave it OFF when building against the libxml++ 2.6 ABI.

The native Windows release builds configure the entire game without pkg-config.
To check the same fallback library discovery, configure a fresh build directory
with `-DCMAKE_DISABLE_FIND_PACKAGE_PkgConfig=ON`. CMake then locates the
libxml++ headers and libraries directly and checks that they link.

The following path options are available:

CMAKE_INSTALL_PREFIX [/usr/local]
: Prefix value for all other CMAKE_INSTALL variables.

CMAKE_INSTALL_BINDIR [(prefix)/bin]
: Binary directory, i.e. where the `tsc` executable will be installed.
  Do not change this option when compiling for Windows (see below
  for further information).

CMAKE_INSTALL_DATADIR [(prefix)/share]
: Directory where the main data (levels, graphics, etc.) will be
  installed. Do not change this option when compiling for
  Windows (see below for further information).

CMAKE_INSTALL_DATAROOTDIR [(prefix)/share]
: Installation target of non-program-specific data, namely the
  `.desktop` starter file, icons, the scripting API docs,
  and the manpage by default. Only change this if you have
  good reasons.

CMAKE_INSTALL_MANDIR [(datarootdir)/man]
: Where TSC will install its manpage under. Note that the
  installer will create a subdirectory `man6`, i.e. the
  manpage is installed into (mandir)/man6/tsc.6.

**Do not change CMAKE_INSTALL_BINDIR or CMAKE_INSTALL_DATADIR when
compiling for Windows**! The `tsc` executable when run on Windows
searches for the data directory relative to its own path on the
filesystem, and it assumes the default layout. If you change this
option, the `tsc` executable will be unable to locate the data
directory and crash. On all other systems, the `tsc` executable will
take value of `CMAKE_INSTALL_DATADIR` as the data directory, hence you
can change it to your likening (handy for Linux distribution
packagers).

Especially if you are packaging, you will most likely also find it
useful to execute the install step like this:

~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~
make DESTDIR=/some/dir install
~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~

This will shift the file system root for installation to `/some/dir`
so that all pathes you gave to `cmake` will be below that path.













III. Installing from a released tarball
----------------------------------------

Extract the tarball, create a directory for the build and switch into
it:

~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~
$ tar -xvJf TSC-*.tar.xz
$ cd TSC-*/tsc
$ mkdir build
$ cd build
~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~

Execute `cmake` to configure and `make` to build and install TSC. Be
sure to replace `/opt/tsc` with the directory you want TSC to install
into.

~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~
$ cmake -DCMAKE_INSTALL_PREFIX=/opt/tsc ..
$ make -j$(nproc)
# make install
~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~

If you want or are asked to, add `-DCMAKE_BUILD_TYPE=Debug` as a
parameter to `cmake` in order to build a version with debugging
symbols. These are needed by the developers to track down bugs more
easily.

After the last command finishes, you will find a `bin/tsc` executable
file below your chosen install directory. Execute it in order to start
TSC.

~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~
$ /opt/tsc/bin/tsc
~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~

TSC finds its game data next to that executable — `bin/tsc` looks in
`../share/tsc` — so the whole install directory can be moved or copied
elsewhere and still work. If it ever looks in the wrong place, ask it
where it is looking:

~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~
$ /opt/tsc/bin/tsc --print-paths
~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~

which prints the game data directory, the user data directory and the
preferences file, and exits with a nonzero status if the game data is
not there. Setting `TSC_DATA_DIR` overrides the search entirely:

~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~
$ TSC_DATA_DIR=/somewhere/else/share/tsc /opt/tsc/bin/tsc
~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~












IV. Installing from Git
-----------------------

Installing from Git basically works the same way as the normal release
install, but with a few preparations needed. You have to clone the
repository, and initialize the Git submodules before you can continue
with the real build process. These preprations can be done as follows:

~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~
$ git clone --recursive git://github.com/Secretchronicles/TSC.git
$ cd TSC/tsc
$ mkdir build
$ cd build
$ cmake -DCMAKE_BUILD_TYPE=Debug -DCMAKE_INSTALL_PREFIX=/opt/tsc ..
$ make -j$(nproc)
~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~













V. Upgrade notices
------------------

Before upgrading TSC to a newer released version or new development
version from Git, you may want to make a backup of your locally
created levels and worlds. You can do this by copying the directory
`~/.local/share/tsc` to a safe place.

~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~
$ cp -r ~/.local/share/tsc ~/backup-tsc
~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~

To upgrade your Git copy of TSC:

~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~
$ git pull
$ git submodule update
$ cmake ..
$ make
$ make install
~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~

If you switch branches (maybe because you want to test a specific new
feature not merged into `devel` yet), it is recommended to clean the
build directory as well.

~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~
$ cd ..
$ git checkout feature-branch
$ rm -rf build
$ mkdir build
$ cd build
$ cmake [OPTIONS] ..
$ make
$ make install
~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~



VI. Compiling on Windows with MSYS2
-----------------------------------

### 1. Prepare MSYS2

Install [MSYS2][3], open **MSYS2 UCRT64**, and update it:

```sh
pacman -Syu
```

If the update asks you to close the terminal, reopen **MSYS2 UCRT64**
and repeat the command. Use this same shell for the remaining steps.
UCRT64 builds 64-bit Windows executables with the MinGW-w64 compiler.

### 2. Install the build dependencies

```sh
pacman -S --needed git patch bison gperf \
  mingw-w64-ucrt-x86_64-{toolchain,cmake,ninja,pkgconf,ruby,sfml,sdl3,libxml++,libxml2,glibmm,boost,glew,glm,freetype,expat,libpng,gettext-runtime,gettext-tools,nsis}

pkg-config --modversion sfml-graphics libxml++-3.0
```

TSC builds the included CEGUI, mruby and pod-parser sources. Use the
libxml++ 3.0 ABI from UCRT64 with `-DUSE_LIBXMLPP3=ON`. TSC requires SFML 3.

### 3. Build and run TSC

```sh
git clone --recurse-submodules --branch devel https://github.com/Secretchronicles/TSC.git
cd TSC
./build.sh build-tsc
./build.sh run-tsc --print-paths
./build.sh run-tsc
```

The Debug build runs from `tsc/build`. For a Release build, use
`build.bat msys2` from a Windows command prompt, then optionally run
`build.bat package-nsis` or `build.bat package-7z`.

The [Windows CI
workflow](.github/workflows/Windows.yml) also documents the separate
32-bit MinGW build, which requires a mirror for MSYS2's retired i686
library packages.

### Visual Studio 2022

Use the x64 Native Tools Command Prompt for Visual Studio 2022. Install
Ruby with the Rake gem, Bison, gperf, and patch. Build or install all
libraries with the same MSVC architecture and runtime as the game.
The required C++ dependencies are SFML 3, Boost, GLEW, GLM, and
libxml++ and its GLib dependencies. The build also needs OpenSSL, libxml2, libpng,
FreeType, Expat, gettext, and iconv.

For a Release build with the libraries in an MSVC dependency prefix:

```bat
cmake -S tsc -B tsc/build -G "Visual Studio 17 2022" -A x64 ^
  -DCMAKE_PREFIX_PATH=C:/tsc-deps -DUSE_LIBXMLPP3=ON ^
  -DCMAKE_DISABLE_FIND_PACKAGE_PkgConfig=ON
cmake --build tsc/build --config Release --parallel
cmake --install tsc/build --config Release --prefix tsc/build/stage
tsc\build\stage\bin\tsc.exe --print-paths
```

Open `tsc/build/TSC.sln` to build or debug from Visual Studio.
Select the configuration that matches your dependency libraries. TSC
supports libxml++ 2.6 and 3.0. Omit `-DUSE_LIBXMLPP3=ON` for 2.6.
If your dependencies use a CMake toolchain, pass its
`CMAKE_TOOLCHAIN_FILE` when first configuring the solution. For shared
Boost libraries, also pass `-DBoost_USE_STATIC_LIBS=OFF`.

[1]: http://cmake.org
[2]: http://mxe.cc
[3]: https://www.msys2.org


VII. Building on macOS
----------------------

On a Mac with Xcode or the Command Line Tools installed, check out the
repository and run the build script from its root.

```sh
git clone --recurse-submodules https://github.com/Secretchronicles/TSC.git
cd TSC
./build.sh build-mac
```

Run `./build.sh build-mac` in a terminal and choose 1 for amd64, 2 for arm64,
3 for both on Apple Silicon, or q to quit. Run `./build.sh run-mac-tsc` and
choose 1 or 2 to launch the corresponding build, or q to quit.
For automation, pass the architecture explicitly. With no arguments
both scripts show their menus.

```sh
./build.sh build-mac --arch amd64
./build.sh build-mac --arch arm64
./build.sh build-mac --arch both
./build.sh run-mac-tsc --arch amd64
./build.sh run-mac-tsc --arch arm64 --version
./build.sh install-mac --arch arm64
./build.sh package-mac --arch arm64
```

The script uses Homebrew for dependencies. If Intel Homebrew cannot use the selected
tools, the script tests full Xcode under Rosetta. When that succeeds,
it runs `sudo xcode-select --switch /Applications/Xcode.app/Contents/Developer`
and verifies Intel clang++ again. This changes the system-wide selection
until you switch it back. Run the script as your normal user. Use
`./build.sh build-mac --arch arm64` to skip Intel setup entirely.
The Intel build on Apple Silicon requires Rosetta 2 and a working Intel Homebrew toolchain.

Packaging is optional. Run `./build.sh package-mac` and select a built
architecture to write the ZIP, DMG and disk image checksums to `tsc/build/`. Open the
disk image, drag the TSC app into Applications, then launch it from there.
To sign a build, set `TSC_MAC_SIGN_IDENTITY` to the name of a Developer ID
Application identity in your keychain.

### Refreshing the scripting reference on the website

With scripting documentation enabled, build the existing generator and
run the exporter from the TSC checkout. Supply the path to the sibling
website checkout if it is in a different location.

```sh
cmake -S tsc -B tsc/build -DENABLE_SCRIPT_DOCS=ON
cmake --build tsc/build --target scrdg
python3 scripts/export-scripting-docs.py ../secretchronicles.github.io
```

The exporter regenerates the Core and SSL pages under the website's
`en/documentation/reference/` directory and refreshes the API indexes on
the English, Finnish, Spanish, and German documentation pages. The
localized guides live in those pages outside the generated section. Add
`--check` to verify the website against this TSC checkout without updating
it. Pass `--generator` if you built `scrdg` in a different directory.
