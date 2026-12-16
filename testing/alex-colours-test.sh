#!/usr/bin/env bash
# Compile the game's actual shaders and render the original Alex images offscreen.
set -euo pipefail
cd "$(dirname "$0")/.."
scratch="$(mktemp -d "${TMPDIR:?}/tsc-colours.XXXXXX")"
trap 'rm -rf "$scratch"' EXIT
python3 - "$scratch/test.cpp" <<'PY'
from pathlib import Path
import sys
source = Path('tsc/src/video/renderer.cpp').read_text()
palette = source[source.index('constexpr float alex_colours'):source.index('static_assert(std::size(alex_colours)')]
shader = source.split('sf::Shader* Sun_Shader()', 1)[1].split('result->loadFromMemory(', 1)[1].split('))\n', 1)[0]
Path(sys.argv[1]).write_text('#include <SFML/Graphics.hpp>\n' + palette +
    'void load(sf::Shader& s) { if (!s.loadFromMemory(' + shader + ')) std::abort(); }\n')
PY
cat >> "$scratch/test.cpp" <<'CPP'
#include <cassert>
#include <iostream>
#include <set>
int main() {
    sf::Shader shader;
    load(shader);
    shader.setUniform("image", sf::Shader::CurrentTexture);
    shader.setUniform("sun_strength", 0.f);
    shader.setUniform("sun_direction", sf::Glsl::Vec2(1,0));
    shader.setUniform("additive", sf::Glsl::Vec3(0,0,0));
    sf::RenderStates states(sf::BlendNone);
    states.shader = &shader;
    for (std::string form : {"small","big","fire","ice","flying","ghost"}) {
        const sf::Texture texture("tsc/data/pixmaps/alex/" + form +
                                  (form == "flying" ? "/jump_right.png" : "/stand_right.png"));
        sf::RenderTexture surface(texture.getSize());
        // TSC supplies normalized UVs directly to the vertex shader.
        states.texture = &texture;
        sf::VertexArray quad(sf::PrimitiveType::TriangleStrip,4);
        for (unsigned i=0;i<4;i++) {
            const sf::Vector2f uv(float(i%2),float(i/2));
            quad[i].texCoords = uv;
            quad[i].position = {uv.x*texture.getSize().x, uv.y*texture.getSize().y};
        }
        auto draw = [&](sf::Glsl::Vec4 colour) {
            shader.setUniform("alex_colour", colour);
            surface.draw(quad, states);
            surface.display();
            return surface.getTexture().copyToImage();
        };
        auto original = draw({0,0,0,0});
        const auto source = texture.copyToImage();
        const auto& partner = alex_colours[0];
        auto yellow = draw({partner[0],partner[1],partner[2],form == "ghost" ? 2.f : 1.f});
        unsigned changed = 0;
        sf::Vector2u sample;
        for (unsigned y=0;y<texture.getSize().y;y++) {
            for (unsigned x=0;x<texture.getSize().x;x++) {
                auto a=original.getPixel({x,y}), b=yellow.getPixel({x,y});
                assert(a==source.getPixel({x,y}));
                assert(a.a==b.a);
                if (a.a!=255 || a==b) continue;
                if (form!="ghost") {
                    assert(a.r>a.g && a.r>a.b && b.g>=a.g);
                    assert(a.g<190);
                }
                if (b.r>200 && b.g>170 && b.b<50) sample={x,y};
                ++changed;
            }
        }
        std::cout << form << " changed pixels " << changed << std::endl;
        assert(changed>100);
        if (form=="small") {
            std::set<unsigned> colours{original.getPixel(sample).toInteger()};
            for (const auto& rgb : alex_colours)
                assert(colours.insert(draw({rgb[0],rgb[1],rgb[2],1}).getPixel(sample).toInteger()).second);
            assert(colours.size()==18);
        }
    }
}
CPP
"${CXX:-c++}" -std=c++17 "$scratch/test.cpp" $(pkg-config --cflags --libs sfml-graphics) -o "$scratch/test"
"$scratch/test"
