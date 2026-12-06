#ifndef TSC_STRING_FORMAT_HPP
#define TSC_STRING_FORMAT_HPP

#include <cstdio>
#include <string>

namespace TSC {

    // Keep printf-compatible placeholders for gettext, including positional arguments.
    template <typename... Args>
    std::string string_format(const char* format, Args... args)
    {
        const int length = std::snprintf(nullptr, 0, format, args...);
        if (length <= 0) {
            return {};
        }

        std::string result(static_cast<std::size_t>(length) + 1, '\0');
        if (std::snprintf(result.data(), result.size(), format, args...) != length) {
            return {};
        }

        result.resize(static_cast<std::size_t>(length));
        return result;
    }

}

#endif
