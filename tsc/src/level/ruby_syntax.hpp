#ifndef TSC_RUBY_SYNTAX_HPP
#define TSC_RUBY_SYNTAX_HPP

#include <cstddef>
#include <string_view>
#include <vector>

namespace TSC {

enum class RubySyntax { Keyword, Comment, String };

struct RubySyntaxSpan {
    std::size_t start;
    std::size_t length;
    RubySyntax kind;
};

// Find spans in plain source text. Offsets count Unicode code points so that
// they refer to the same positions as the CEGUI editor's caret and selection.
inline std::vector<RubySyntaxSpan> Highlight_Ruby(std::u32string_view source)
{
    constexpr std::u32string_view keywords =
        U" BEGIN END alias and begin break case class def defined do else elsif end ensure "
        U"false for if in module next nil not or redo rescue retry return self super then "
        U"true undef unless until when while yield ";
    const auto identifier = [](char32_t c) {
        return (c >= U'a' && c <= U'z') || (c >= U'A' && c <= U'Z') ||
               (c >= U'0' && c <= U'9') || c == U'_' || c >= 128;
    };
    std::vector<RubySyntaxSpan> spans;
    for (std::size_t i = 0; i < source.size();) {
        const auto start = i;
        const auto ch = source[i++];
        if (ch == U'#') {
            while (i < source.size() && source[i] != U'\n')
                ++i;
            spans.push_back({start, i - start, RubySyntax::Comment});
        }
        else if (ch == U'\'' || ch == U'"' || ch == U'`') {
            while (i < source.size()) {
                const auto next = source[i++];
                if (next == ch)
                    break;
                if (next == U'\\' && i < source.size())
                    ++i;
            }
            spans.push_back({start, i - start, RubySyntax::String});
        }
        else if (identifier(ch)) {
            while (i < source.size() && identifier(source[i]))
                ++i;
            const auto word = source.substr(start, i - start);
            auto keyword = keywords.find(word);
            while (keyword != keywords.npos &&
                   (keywords[keyword - 1] != U' ' || keywords[keyword + word.size()] != U' '))
                keyword = keywords.find(word, keyword + 1);
            const bool bare = start == 0 || (source[start - 1] != U':' && source[start - 1] != U'.' &&
                source[start - 1] != U'@' && source[start - 1] != U'$');
            if (bare && keyword != keywords.npos &&
                (i == source.size() || (source[i] != U':' && source[i] != U'?' && source[i] != U'!')))
                spans.push_back({start, i - start, RubySyntax::Keyword});
        }
    }
    return spans;
}

} // namespace TSC

#endif
