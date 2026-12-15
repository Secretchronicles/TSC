#ifndef TSC_COLLECTION_RECORDS_HPP
#define TSC_COLLECTION_RECORDS_HPP

#include "game_values.hpp"

#include <algorithm>
#include <limits>

namespace TSC::Collection {

inline constexpr const char* run_red_jewels = "collection:run:red_jewels";
inline constexpr const char* run_keys = "collection:run:keys";
inline constexpr const char* partner_keys = "collection:run:partner_keys";

inline std::string Key_Name(const std::string& value)
{
    std::string key;
    for (char character : value) {
        if (character == ':')
            key += "%3A";
        else if (character == '%')
            key += "%25";
        else
            key += character;
    }
    return key;
}

inline std::string Level_Prefix(const std::string& name, bool user_level)
{
    return std::string("collection:level:") + (user_level ? "user:" : "game:") + Key_Name(name) + ':';
}

inline std::string World_Prefix(const std::string& name)
{
    return "collection:world:" + Key_Name(name) + ':';
}

inline std::int64_t Read(const LevelValues& values, const std::string& key)
{
    const auto found = values.find(key);
    return found == values.end() ? 0 : std::max<std::int64_t>(0, found->second);
}

inline void Add(LevelValues& values, const std::string& key, std::int64_t amount)
{
    const auto old = Read(values, key);
    values[key] = old + std::min(amount, std::numeric_limits<std::int64_t>::max() - old);
}

inline void Record_Level(LevelValues& records, const std::string& prefix, std::int64_t score,
                         std::int64_t red_jewels, const std::string& exit_name)
{
    Add(records, prefix + "completions", 1);
    auto& best = records[prefix + "best_score"];
    best = std::max(best, score);
    auto& best_jewels = records[prefix + "best_red_jewels"];
    best_jewels = std::max(best_jewels, red_jewels);

    // Empty names denote the default exit. A named "default" is still distinct.
    const std::string exit = exit_name.empty() ? prefix + "default_exit" : prefix + "exit:" + Key_Name(exit_name);
    if (records.insert_or_assign(exit, 1).second)
        Add(records, prefix + "exits_found", 1);
}

inline bool Record_World(LevelValues& records, const std::string& prefix, const std::string& level,
                         std::int64_t score)
{
    const auto key = prefix + "level:" + level + ":best_score";
    const auto insertion = records.try_emplace(key, 0);
    auto& best = insertion.first->second;
    if (score > best) {
        Add(records, prefix + "best_score_total", score - std::max<std::int64_t>(0, best));
        best = score;
    }

    if (!insertion.second)
        return false;

    const auto clears = prefix + "levels_cleared";
    Add(records, clears, 1);
    return Read(records, clears) % 5 == 0;
}

} // namespace TSC::Collection

#endif
