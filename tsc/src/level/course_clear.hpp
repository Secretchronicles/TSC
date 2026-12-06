#ifndef TSC_COURSE_CLEAR_HPP
#define TSC_COURSE_CLEAR_HPP

#include <array>
#include <cstdint>
#include <optional>
#include <string>

namespace TSC {

inline constexpr std::array<const char*, 7> course_clear_ranks = {
    "D", "E", "C", "B", "A", "AA", "AAA"
};

using Course_Clear_Thresholds = std::array<int, course_clear_ranks.size()>;

inline constexpr Course_Clear_Thresholds no_course_clear_thresholds = {
    -1, -1, -1, -1, -1, -1, -1
};

inline std::string Course_Clear_Threshold_Key(std::size_t rank)
{
    return std::string("course_clear_points_") + course_clear_ranks[rank];
}

struct Course_Clear_Run {
    std::optional<long> entry_points;
    Course_Clear_Thresholds thresholds = no_course_clear_thresholds;

    std::uint64_t Earned_Points(long total_points) const
    {
        return entry_points && total_points > *entry_points
            ? static_cast<std::uint64_t>(total_points) - static_cast<std::uint64_t>(*entry_points)
            : 0;
    }

    std::string Music(long total_points) const
    {
        const char* rank = "E";
        if (entry_points && thresholds != no_course_clear_thresholds) {
            const auto earned = Earned_Points(total_points);
            for (std::size_t i = 0; i < thresholds.size(); ++i) {
                if (thresholds[i] >= 0 && earned >= static_cast<std::uint64_t>(thresholds[i]))
                    rank = course_clear_ranks[i];
            }
        }
        return std::string("game/courseclear_") + rank + ".ogg";
    }
};

} // namespace TSC

#endif
