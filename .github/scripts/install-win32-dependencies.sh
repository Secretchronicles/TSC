#!/bin/bash
# Keep the Win32 compiler and libraries on a single official MinGW32 snapshot.
set -euo pipefail

if [[ "${MSYSTEM:-}" != MINGW32 || "${MINGW_PREFIX:-}" != /mingw32 ]]; then
    echo "Run the Win32 dependency setup in the MSYS2 MINGW32 shell." >&2
    exit 1
fi

scratch="$(mktemp -d)"
trap 'rm -rf "$scratch"' EXIT
cd "$scratch"

download() {
    curl --fail --location --retry 3 --silent --show-error --output "$1" "$2"
    printf '%s  %s\n' "$3" "$1" | sha256sum --check
}

download mingw32.db \
    https://github.com/msys2/msys2-archive/releases/download/2025-06-22/mingw32.db \
    5c00558ad995bf120b36c4864f97af01f72bb5068b577c6e898a4eb6bff6cf62
download mingw32.db.sig \
    https://github.com/msys2/msys2-archive/releases/download/2025-06-22/mingw32.db.sig \
    cd44180b7a6fb5de41af211fc7248921f7f14265d022e44993d3dc3597db0266
# Keep the official MSYS2 package URLs and signature checks. Installing without
# -y uses this pinned database while the native MSYS tools keep their live DB.
install -m 644 mingw32.db mingw32.db.sig /var/lib/pacman/sync/
packages=(gcc cmake ninja pkgconf ruby libxml++ libxml2 glibmm boost glew
          freetype flac libvorbis expat libpng openssl gettext-runtime gettext-tools nsis)
pacman -S --needed --noconfirm "${packages[@]/#/mingw-w64-i686-}"
test "$(gcc -dumpmachine)" = i686-w64-mingw32

# GLM is header-only. The snapshot's SFML is 2.x, so build 3.x against the
# snapshot libraries to keep the runtime DLLs and import libraries compatible.
download glm.tar.gz https://codeload.github.com/g-truc/glm/tar.gz/refs/tags/0.9.9.8 \
    7d508ab72cb5d43227a3711420f06ff99b0a0cb63ee2f93631b162bfe1fe9592
tar -xzf glm.tar.gz glm-0.9.9.8/glm
cp -R glm-0.9.9.8/glm "$MINGW_PREFIX/include/"

download sfml.tar.gz https://codeload.github.com/SFML/SFML/tar.gz/refs/tags/3.0.2 \
    0034e05f95509e5d3fb81b1625713e06da7b068f210288ce3fd67106f8f46995
tar -xzf sfml.tar.gz
cmake -S SFML-3.0.2 -B sfml-build -G Ninja \
    -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX="$(cygpath -am "$MINGW_PREFIX")" \
    -DBUILD_SHARED_LIBS=ON -DSFML_USE_SYSTEM_DEPS=ON -DSFML_BUILD_NETWORK=OFF
cmake --build sfml-build --parallel "$(nproc)"
cmake --install sfml-build
