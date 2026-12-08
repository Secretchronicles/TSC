/***************************************************************************
 * filesystem.cpp  -  File System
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

#include <set>
#include <boost/algorithm/string/case_conv.hpp>

#include "../../core/filesystem/filesystem.hpp"
#include "../../core/game_core.hpp"
#include "../../core/global_basic.hpp"

using namespace std;

namespace TSC {

/* *** *** *** *** *** *** ResourceManager *** *** *** *** *** *** *** *** *** *** *** */

fs::path Trim_Filename(fs::path filename, bool keep_dir /* = true */, bool keep_end /* = true */)
{
    if (!keep_dir)
        filename = filename.filename();
    if (!keep_end)
        filename.replace_extension("");

    return filename;
}

std::FILE* Open_Exclusive(const boost::filesystem::path& path)
{
#ifdef _WIN32
    return _wfopen(path.c_str(), L"wbx");
#else
    return std::fopen(path.c_str(), "wbx");
#endif
}

bool File_Exists(const fs::path& filename)
{
    fs::file_type type = fs::status(filename).type();

    return type == fs::regular_file || type == fs::symlink_file;
}

bool Dir_Exists(const fs::path& dir)
{
    fs::file_type type = fs::status(dir).type();

    return type == fs::directory_file || type == fs::symlink_file;
}

bool Delete_Dir(const std::string& dir)
{
// fixme : boost should use a codecvt_facet but for now we convert to UCS-2
#ifdef _WIN32
    return RemoveDirectoryW(utf8_to_ucs2(dir).c_str()) != 0;
#else
    return rmdir(dir.c_str()) == 0;
#endif
}

size_t Get_File_Size(const std::string& filename)
{
    struct stat file_info;

    // if file exists
    if (stat(filename.c_str(), &file_info) == 0) {
        // if regular file
#ifdef _WIN32
        if ((file_info.st_mode & S_IFREG) > 0)
#else
        if (!S_ISDIR(file_info.st_mode))
#endif
        {
            // return size
            return file_info.st_size;
        }
    }

    return 0;
}

void Convert_Path_Separators(std::string& str)
{
    for (std::string::iterator itr = str.begin(); itr != str.end(); ++itr) {
        // convert it
        if (*itr == '\\' || *itr == '!') {
            *itr = '/';
        }
    }
}

void Convert_Path_Separators(fs::path& path)
{
    std::string str = path_to_utf8(path);
    Convert_Path_Separators(str);
    path = utf8_to_path(str);
}

std::string Lowercase_File_Extension(const fs::path& path)
{
    return boost::algorithm::to_lower_copy(path_to_utf8(path.extension()), std::locale::classic());
}

fs::path Find_File_With_Extension(fs::path path, const char* extension)
{
    if (Lowercase_File_Extension(path) != extension)
        path.replace_extension(extension);

    const auto is_regular = [](const fs::path& candidate) {
        boost::system::error_code error;
        return fs::is_regular_file(candidate, error);
    };
    if (is_regular(path))
        return path;

    auto conventional = path;
    conventional.replace_extension(extension);
    if (conventional != path && is_regular(conventional))
        return conventional;

    boost::system::error_code error;
    fs::path candidate;
    const auto stem = path.stem();
    const fs::directory_iterator end;
    for (fs::directory_iterator entry(path.parent_path(), error); !error && entry != end; entry.increment(error)) {
        const auto& sibling = entry->path();
        if (sibling.stem() == stem && Lowercase_File_Extension(sibling) == extension &&
            is_regular(sibling) && (candidate.empty() || sibling < candidate))
            candidate = sibling;
    }
    return candidate.empty() ? path : candidate;
}

vector<fs::path> Get_Directory_Files(const fs::path& dir, const std::string& file_type /* = "" */, bool with_directories /* = false */, bool search_in_sub_directories /* = true */)
{
    vector<fs::path> valid_files;
    const fs::path extension = utf8_to_path(file_type);
    std::set<fs::path> ancestors;

    const auto visit = [&](const auto& visit, const fs::path& directory) -> void {
        boost::system::error_code error;
        fs::directory_iterator entry(directory, error);
        const fs::directory_iterator end;
        if (error || entry == end)
            return;

        // Only track the active branch so independent aliases remain visible.
        const auto key = fs::canonical(directory, error);
        if (error || !ancestors.insert(key).second)
            return;

        // Load available objects, skipping hidden directories and cyclic links.
        for (; entry != end; entry.increment(error)) {
            const auto& path = entry->path();
            boost::system::error_code status_error;
            const auto status = entry->status(status_error);
            if (status_error)
                continue;

            if (fs::is_directory(status)) {
                if (path_to_utf8(path.filename()).find(".") == 0)
                    continue;

                if (with_directories)
                    valid_files.push_back(path);

                if (search_in_sub_directories)
                    visit(visit, path);
            }
            else if (extension.empty() || path.extension() == extension) {
                valid_files.push_back(path);
            }
        }

        ancestors.erase(key);
    };

    visit(visit, dir);

    return valid_files;
}

boost::filesystem::path Get_Temp_Directory(void)
{
    return boost::filesystem::temp_directory_path();
}

/* *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** */

} // namespace TSC
