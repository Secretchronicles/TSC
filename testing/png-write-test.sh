#!/usr/bin/env bash
# Exercise the game's PNG writer without a window or OpenGL context.
set -euo pipefail
cd "$(dirname "$0")/.."
scratch="$(mktemp -d "${TMPDIR:?}/tsc-png-write.XXXXXX")"
trap 'rm -rf "$scratch"' EXIT
{
cat <<'CPP'
#include <png.h>
#include <cassert>
#include <climits>
#include <filesystem>
#include <iostream>
using namespace std;
namespace fs = std::filesystem;
string path_to_utf8(const fs::path& path) { return path.u8string(); }
struct Video {
    bool Save_Surface(const fs::path&, const unsigned char*, unsigned, unsigned, unsigned, bool) const;
};
CPP
sed -n '/^static bool Write_PNG_Rows(/,/^}/p; /^bool Video::Save_Surface(/,/^}/p' tsc/src/video/video.cpp
cat <<'CPP'
int main() {
    Video video;
    const unsigned char pixels[] = {1, 2, 3, 4, 5, 6, 7, 8};
    assert(!video.Save_Surface("missing/out.png", pixels, 1, 2, 3, true));
    assert(!video.Save_Surface("invalid.png", pixels, 0, 2, 3, true));
    // Exceed PNG's 31-bit width limit to exercise libpng's longjmp path.
    assert(!video.Save_Surface("wide.png", pixels, UINT_MAX, 1, 3, false));
    for (unsigned channels : {3u, 4u}) {
        const bool flip = channels == 3;
        assert(video.Save_Surface("image.png", pixels, 1, 2, channels, flip));
        png_image image{};
        image.version = PNG_IMAGE_VERSION;
        assert(png_image_begin_read_from_file(&image, "image.png"));
        assert(image.width == 1 && image.height == 2);
        image.format = flip ? PNG_FORMAT_RGB : PNG_FORMAT_RGBA;
        unsigned char output[8]{};
        assert(png_image_finish_read(&image, nullptr, output, 0, nullptr));
        for (unsigned i = 0; i < channels * 2; ++i)
            assert(output[i] == pixels[flip ? (i + channels) % 6 : i]);
        png_image_free(&image);
    }
}
CPP
} > "$scratch/test.cpp"
cd "$scratch"
"${CXX:-c++}" -std=c++17 -Wall -Wextra -Werror test.cpp $(pkg-config --cflags --libs libpng) -o test
./test
