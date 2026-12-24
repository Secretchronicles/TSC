#!/usr/bin/env bash
set -euo pipefail
packages=(ruby gettext-tools ninja pkgconf)
if [[ $1 == msys2 ]]; then
    packages+=(toolchain cmake sfml libxml++ libxml2 glibmm boost glew glm
               freetype expat libpng openssl gettext-runtime)
fi
pacman -S --needed --noconfirm git patch bison gperf "${packages[@]/#/mingw-w64-ucrt-x86_64-}"
if [[ $1 == msys2 ]]; then
    # Vibration is optional on installations with an older package mirror.
    pacman -S --needed --noconfirm mingw-w64-ucrt-x86_64-sdl3 ||
        echo 'SDL3 unavailable. Continuing without controller vibration.' >&2
fi
git submodule update --init --recursive -- cegui mruby/mruby pod-parser
ruby -rrubygems -e "Gem.bin_path('rake', 'rake')" || gem install rake --no-document
