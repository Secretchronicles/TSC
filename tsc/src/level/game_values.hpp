#ifndef TSC_GAME_VALUES_HPP
#define TSC_GAME_VALUES_HPP

#include <cstdint>
#include <map>
#include <string>

namespace TSC {

using Level_Values = std::map<std::string, std::int64_t>;

struct Game_Values {
    Level_Values level;
    Level_Values global;
    std::map<std::string, Level_Values> persistent;
};

} // namespace TSC

#endif
