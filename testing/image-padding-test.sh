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
#include <memory>
#include <iostream>
using namespace std;
struct Video {
    std::unique_ptr<sf::Image> Convert_To_Final_Software_Image(std::unique_ptr<sf::Image>) const;
};
CPP
    sed -n '/inline unsigned int Get_Power_of_2(/,/^    };/p' tsc/src/core/math/utilities.hpp
    sed -n '/^std::unique_ptr<sf::Image> Video::Convert_To_Final_Software_Image(/,/^}/p' tsc/src/video/video.cpp
    cat <<'CPP'
int main() {
    Video video;
    auto image = std::make_unique<sf::Image>(sf::Vector2u{3, 2}, sf::Color::Red);
    auto padded = video.Convert_To_Final_Software_Image(std::move(image));
    assert(padded && padded->getSize() == sf::Vector2u(4, 2));
    assert(padded->getPixel({2, 1}) == sf::Color::Red);
    assert(padded->getPixel({3, 1}) == sf::Color::Transparent);
    auto* original = padded.get();
    padded = video.Convert_To_Final_Software_Image(std::move(padded));
    assert(padded.get() == original);
    assert(video.Convert_To_Final_Software_Image(std::make_unique<sf::Image>()) == nullptr);
}
CPP
} > "$scratch/test.cpp"
"${CXX:-c++}" -std=c++17 "$scratch/test.cpp" $(pkg-config --cflags --libs sfml-graphics) -o "$scratch/test"
"$scratch/test"
