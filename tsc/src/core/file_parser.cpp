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

#include <vector>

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
    fs::ifstream ifs(filename, ios::in);

    if (!ifs) {
        cerr << "Could not load data file : " << path_to_utf8(filename) << endl;
        return false;
    }

    data_file = filename;

    std::string line;
    unsigned int line_num = 0;

    while (std::getline(ifs, line)) {
        line_num++;
        // Some editors prefix UTF-8 files with a byte order mark.
        if (line_num == 1 && line.compare(0, 3, "\xEF\xBB\xBF") == 0)
            line.erase(0, 3);
        if (!Parse_Line(line, line_num) && strict) {
            cerr << path_to_utf8(filename) << " : line " << line_num << " : Invalid data" << endl;
            return false;
        }
    }

    return !strict || (ifs.eof() && !ifs.bad());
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
