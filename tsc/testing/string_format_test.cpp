// Reproduce the include order in the console and savegame code on MSVC.
#include <cstdio>
#include <string>
#define snprintf _snprintf
#include "../src/core/string_format.hpp"

#ifndef snprintf
#error The formatter must preserve the calling header's macro
#endif
#undef snprintf

#include <cassert>

int main()
{
    assert(TSC::string_format("%02d>>", 7) == "07>>");
    assert(TSC::string_format("%u. Free Save", 3u) == "3. Free Save");
    assert(TSC::string_format("%s", "").empty());
    const std::string text(4096, 'x');
    assert(TSC::string_format("[%s]", text.c_str()) == "[" + text + "]");
}
