#ifndef TSC_GAME_VALUES_HPP
#define TSC_GAME_VALUES_HPP

#include <cstdint>
#include <map>
#include <string>

namespace TSC {

using LevelValues = std::map<std::string, std::int64_t>;

struct GameValues {
    LevelValues level;
    LevelValues global;
    std::map<std::string, LevelValues> persistent;
};

} // namespace TSC

#endif
