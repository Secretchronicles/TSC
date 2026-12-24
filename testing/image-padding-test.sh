#!/usr/bin/env bash
# Exercise the game's image padding without an OpenGL context.
set -euo pipefail
cd "$(dirname "$0")/.."
scratch="$(mktemp -d "${TMPDIR:?}/tsc-padding.XXXXXX")"
trap 'rm -rf "$scratch"' EXIT
{
    cat <<'CPP'
#include <SFML/Graphics/Image.hpp>
#include <cassert>
#include <iostream>
using namespace std;
struct Video {
    sf::Image* Convert_To_Final_Software_Image(sf::Image*) const;
};
CPP
    sed -n '/inline unsigned int Get_Power_of_2(/,/^    };/p' tsc/src/core/math/utilities.hpp
    sed -n '/^sf::Image\* Video::Convert_To_Final_Software_Image(/,/^}/p' tsc/src/video/video.cpp
    cat <<'CPP'
int main() {
    Video video;
    auto* image = new sf::Image({3, 2}, sf::Color::Red);
    auto* padded = video.Convert_To_Final_Software_Image(image);
    assert(padded && padded->getSize() == sf::Vector2u(4, 2));
    assert(padded->getPixel({2, 1}) == sf::Color::Red);
    assert(padded->getPixel({3, 1}) == sf::Color::Transparent);
    assert(video.Convert_To_Final_Software_Image(padded) == padded);
    delete padded;
    assert(video.Convert_To_Final_Software_Image(new sf::Image()) == nullptr);
}
CPP
} > "$scratch/test.cpp"
"${CXX:-c++}" -std=c++17 "$scratch/test.cpp" $(pkg-config --cflags --libs sfml-graphics) -o "$scratch/test"
"$scratch/test"
