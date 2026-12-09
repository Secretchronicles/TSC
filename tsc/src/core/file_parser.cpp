/***************************************************************************
 * file_parser.cpp  -  text file parser
 *
 * Copyright © 2005 - 2011 Florian Richter
 * Copyright © 2012-2020 The TSC Contributors
 ***************************************************************************/
/*
   This program is free software; you can redistribute it and/or modify
   it under the terms of the GNU General Public License as published by
   the Free Software Foundation; either version 3 of the License, or
   (at your option) any later version.

   You should have received a copy of the GNU General Public License
   along with this program.  If not, see <http://www.gnu.org/licenses/>.
*/

#include <iterator>
#include <memory>
#include <sstream>
#include <string_view>
#include <vector>

#include <glib.h>

#include <boost/filesystem.hpp>
#include <boost/filesystem/fstream.hpp>

#include "../core/global_basic.hpp"
#include "../core/file_parser.hpp"
#include "../core/property_helper.hpp"

using namespace std;

namespace TSC {

/* *** *** *** *** *** *** *** *** Fileparser *** *** *** *** *** *** *** *** *** */

Fileparser::Fileparser(void)
{
    //
}

Fileparser::~Fileparser(void)
{
    //
}

bool Fileparser::Parse(const fs::path& filename, bool strict)
{
    // Metadata needs a seekable file. Opening a named pipe can block the editor.
    boost::system::error_code status_error;
    if (!fs::is_regular_file(filename, status_error)) {
        cerr << "Could not load data file : " << path_to_utf8(filename) << endl;
        return false;
    }

    fs::ifstream ifs(filename, ios::binary);
    if (!ifs) {
        cerr << "Could not load data file : " << path_to_utf8(filename) << endl;
        return false;
    }

    data_file = filename;
    const auto parse_lines = [this, strict, &filename](std::istream& source) {
        std::string line;
        unsigned int line_num = 0;
        while (std::getline(source, line)) {
            ++line_num;
            // Validate before passing names and paths to the platform APIs.
            // An explicit length also makes GLib reject embedded NUL bytes.
            if (!g_utf8_validate(line.data(), line.size(), nullptr)) {
                cerr << path_to_utf8(filename) << " : line " << line_num << " : Invalid UTF-8 data" << endl;
                if (strict)
                    return false;
                continue;
            }
            if (!Parse_Line(line, line_num) && strict) {
                cerr << path_to_utf8(filename) << " : line " << line_num << " : Invalid data" << endl;
                return false;
            }
        }
        return !strict || (source.eof() && !source.bad());
    };

    // Detect editor-supplied byte order marks before splitting into lines.
    char prefix[4]{};
    ifs.read(prefix, sizeof(prefix));
    const std::string_view bom(prefix, static_cast<std::size_t>(ifs.gcount()));
    ifs.clear();
    const char* encoding = nullptr;
    std::streamoff bom_size = 0;
    // UTF-32LE begins with the same two bytes as UTF-16LE.
    if (bom == std::string_view("\xFF\xFE\x00\x00", 4)) {
        encoding = "UTF-32LE";
        bom_size = 4;
    }
    else if (bom == std::string_view("\x00\x00\xFE\xFF", 4)) {
        encoding = "UTF-32BE";
        bom_size = 4;
    }
    else if (bom.substr(0, 2) == "\xFF\xFE") {
        encoding = "UTF-16LE";
        bom_size = 2;
    }
    else if (bom.substr(0, 2) == "\xFE\xFF") {
        encoding = "UTF-16BE";
        bom_size = 2;
    }
    else if (bom.substr(0, 3) == "\xEF\xBB\xBF") {
        bom_size = 3;
    }

    ifs.seekg(bom_size);
    if (!encoding)
        return parse_lines(ifs);

    const std::string encoded((std::istreambuf_iterator<char>(ifs)), std::istreambuf_iterator<char>());
    gsize consumed = 0;
    gsize written = 0;
    const std::unique_ptr<gchar, decltype(&g_free)> utf8(
        g_convert(encoded.data(), encoded.size(), "UTF-8", encoding, &consumed, &written, nullptr), &g_free);
    if (!utf8 || consumed != encoded.size()) {
        cerr << path_to_utf8(filename) << " : Invalid " << encoding << " data" << endl;
        return false;
    }
    std::istringstream converted(std::string(utf8.get(), written));
    return parse_lines(converted);
}

bool Fileparser::Parse_Line(std::string str_line, int line_num)
{
    constexpr auto whitespace = " \t\r\n\v\f";
    std::vector<std::string> parts;
    auto start = str_line.find_first_not_of(whitespace);
    while (start != std::string::npos && str_line[start] != '#') {
        if (str_line[start] == '"') {
            // Quotes delimit paths containing spaces. Backslashes remain path characters.
            const auto close = str_line.find('"', start + 1);
            if (close == std::string::npos || close == start + 1 ||
                (close + 1 < str_line.size() && str_line.find_first_of(whitespace, close + 1) != close + 1))
                return false;
            parts.emplace_back(str_line.substr(start + 1, close - start - 1));
            start = str_line.find_first_not_of(whitespace, close + 1);
        }
        else {
            const auto end = str_line.find_first_of(whitespace, start);
            parts.emplace_back(str_line.substr(start, end - start));
            if (end == std::string::npos)
                break;
            start = str_line.find_first_not_of(whitespace, end);
        }
    }

    return parts.empty() || HandleMessage(parts.data(), parts.size(), line_num);
}

bool Fileparser::HandleMessage(const std::string* parts, unsigned int count, unsigned int line)
{
    // virtual
    return true;
}

/* *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** */

} // namespace TSC
