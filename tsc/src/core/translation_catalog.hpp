// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>
#include <filesystem>
#include <fstream>
#include <string>
#include <string_view>
#include <vector>

namespace TSC {

// The gettext process cache has no per-language unload operation. Keep the
// sorted GNU MO tables in a single buffer and search them in place instead.
// Returned strings are borrowed until the next language change.
class TranslationCatalog {
public:
    bool Load(const std::filesystem::path& filename, const std::string& language)
    {
        Clear();
        std::ifstream input(filename, std::ios::binary | std::ios::ate);
        if (!input)
            return false;
        const std::streamoff size = input.tellg();
        if (size < 28 || size > 64 * 1024 * 1024)
            return false;
        std::vector<char> bytes(static_cast<std::size_t>(size));
        input.seekg(0);
        if (!input.read(bytes.data(), static_cast<std::streamsize>(size)))
            return false;

        m_bytes.swap(bytes);
        m_big_endian = false;
        if (Word(0) == 0xde120495)
            m_big_endian = true;
        m_count = Word(8);
        m_originals = Word(12);
        m_translations = Word(16);
        if (Word(0) != 0x950412de || Word(4) >> 16 || !Valid_Table(m_originals) || !Valid_Table(m_translations)) {
            Clear();
            return false;
        }
        m_language = language;
        return true;
    }

    void Clear()
    {
        m_count = 0;
        m_language.clear();
        std::vector<char>().swap(m_bytes);
    }

    const char* Lookup(std::string_view key, const char* fallback, unsigned form = 0) const
    {
        if (key.empty())
            return fallback;
        std::size_t low = 0, high = m_count;
        while (low < high) {
            const auto mid = low + (high - low) / 2;
            auto original = Entry(m_originals, mid);
            // Plural keys store the singular and plural separated by NUL.
            const int order = original.substr(0, original.find('\0')).compare(key);
            if (order < 0)
                low = mid + 1;
            else if (order > 0)
                high = mid;
            else {
                auto text = Entry(m_translations, mid);
                for (unsigned i = 0; i < form; ++i) {
                    const auto end = text.find('\0');
                    if (end == text.npos)
                        return fallback;
                    text.remove_prefix(end + 1);
                }
                return text.empty() || !text.front() ? fallback : text.data();
            }
        }
        return fallback;
    }

    const char* Plural(const char* one, const char* many, unsigned long n) const
    {
        // Plural-Forms used by the shipped catalogs.
        unsigned form = n != 1;
        if (m_language == "zh_TW")
            form = 0;
        else if (m_language == "fr" || m_language == "pt_BR")
            form = n > 1;
        else if (m_language == "ru" || m_language == "pl") {
            const bool singular = m_language == "pl" ? n == 1 : n % 10 == 1 && n % 100 != 11;
            const bool few = n % 10 >= 2 && n % 10 <= 4 && (n % 100 < 12 || n % 100 > 14);
            form = singular ? 0 : few ? 1 : 2;
        }
        return Lookup(one, n == 1 ? one : many, form);
    }

private:
    std::uint32_t Word(std::size_t offset) const
    {
        std::uint32_t value = 0;
        for (unsigned i = 0; i < 4; ++i)
            value = (value << 8) | static_cast<unsigned char>(m_bytes[offset + (m_big_endian ? i : 3 - i)]);
        return value;
    }

    bool Valid_Table(std::size_t table) const
    {
        if (table > m_bytes.size() || m_count > (m_bytes.size() - table) / 8)
            return false;
        for (std::size_t i = 0; i < m_count; ++i) {
            const auto length = Word(table + 8 * i);
            const auto offset = Word(table + 8 * i + 4);
            if (offset >= m_bytes.size() || length >= m_bytes.size() - offset || m_bytes[offset + length])
                return false;
        }
        return true;
    }

    std::string_view Entry(std::size_t table, std::size_t index) const
    {
        const auto record = table + 8 * index;
        return {m_bytes.data() + Word(record + 4), Word(record)};
    }

    std::vector<char> m_bytes;
    std::string m_language;
    bool m_big_endian = false;
    std::size_t m_count = 0, m_originals = 0, m_translations = 0;
};

inline TranslationCatalog& Active_Catalog()
{
    static TranslationCatalog catalog;
    return catalog;
}

inline const char* Translate(const char* text)
{
    return Active_Catalog().Lookup(text, text);
}

inline const char* Translate_Context(const char* context, const char* text)
{
    return Active_Catalog().Lookup(std::string(context) + '\004' + text, text);
}
} // namespace TSC
