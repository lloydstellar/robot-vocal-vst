#pragma once

#include <string>
#include <string_view>
#include <vector>

namespace rv
{
    std::string toLowerAscii (std::string_view text);
    std::string toUpperAscii (std::string_view text);

    inline bool isAsciiLetter (char32_t c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z'); }
    inline bool isAsciiDigit (char32_t c) { return c >= '0' && c <= '9'; }
    inline bool isAsciiUpper (char32_t c) { return c >= 'A' && c <= 'Z'; }
    inline bool isAsciiLower (char32_t c) { return c >= 'a' && c <= 'z'; }

    /** UTF-8 to code points; invalid bytes become U+FFFD. */
    std::u32string utf8ToUtf32 (std::string_view text);
    std::string utf32ToUtf8 (std::u32string_view text);

    /** The lines of a text, split at \n, with a trailing \r taken off each. */
    std::vector<std::string> splitLines (std::string_view text);

    bool isBlank (std::string_view text);

    std::vector<std::string> splitWords (std::string_view text, char separator = ' ');
}
