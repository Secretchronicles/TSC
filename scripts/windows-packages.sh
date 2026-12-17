#!/usr/bin/env bash
set -euo pipefail
packages=(ruby nsis gettext-tools ninja pkgconf)
if [[ $1 == msys2 ]]; then
    packages+=(toolchain cmake sfml libxml++ libxml2 glibmm boost glew glm
               freetype expat libpng openssl gettext-runtime)
fi
pacman -S --needed --noconfirm git patch bison gperf "${packages[@]/#/mingw-w64-ucrt-x86_64-}"
git submodule update --init --recursive -- cegui mruby/mruby pod-parser
ruby -rrubygems -e "Gem.bin_path('rake', 'rake')" || gem install rake --no-document
