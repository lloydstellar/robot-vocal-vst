#include "text/TextUtil.h"

namespace rv
{
    std::string toLowerAscii (std::string_view text)
    {
        std::string out (text);
        for (auto& c : out)
            if (c >= 'A' && c <= 'Z')
                c = static_cast<char> (c - 'A' + 'a');
        return out;
    }

    std::string toUpperAscii (std::string_view text)
    {
        std::string out (text);
        for (auto& c : out)
            if (c >= 'a' && c <= 'z')
                c = static_cast<char> (c - 'a' + 'A');
        return out;
    }

    std::u32string utf8ToUtf32 (std::string_view text)
    {
        std::u32string out;
        out.reserve (text.size());
        std::size_t i = 0;
        while (i < text.size())
        {
            const auto b = static_cast<unsigned char> (text[i]);
            int extra = 0;
            char32_t c = 0;
            if (b < 0x80)
                c = b;
            else if ((b & 0xE0) == 0xC0)
            {
                c = b & 0x1F;
                extra = 1;
            }
            else if ((b & 0xF0) == 0xE0)
            {
                c = b & 0x0F;
                extra = 2;
            }
            else if ((b & 0xF8) == 0xF0)
            {
                c = b & 0x07;
                extra = 3;
            }
            else
            {
                out.push_back (U'�');
                ++i;
                continue;
            }
            if (i + static_cast<std::size_t> (extra) >= text.size())
            {
                /* a sequence cut off by the end of the text */
                out.push_back (U'�');
                break;
            }
            bool valid = true;
            for (int k = 1; k <= extra; ++k)
            {
                const auto next = static_cast<unsigned char> (text[i + static_cast<std::size_t> (k)]);
                if ((next & 0xC0) != 0x80)
                {
                    valid = false;
                    break;
                }
                c = (c << 6) | (next & 0x3F);
            }
            if (! valid)
            {
                out.push_back (U'�');
                ++i;
                continue;
            }
            out.push_back (c);
            i += static_cast<std::size_t> (extra) + 1;
        }
        return out;
    }

    std::string utf32ToUtf8 (std::u32string_view text)
    {
        std::string out;
        out.reserve (text.size());
        for (auto c : text)
        {
            if (c < 0x80)
                out.push_back (static_cast<char> (c));
            else if (c < 0x800)
            {
                out.push_back (static_cast<char> (0xC0 | (c >> 6)));
                out.push_back (static_cast<char> (0x80 | (c & 0x3F)));
            }
            else if (c < 0x10000)
            {
                out.push_back (static_cast<char> (0xE0 | (c >> 12)));
                out.push_back (static_cast<char> (0x80 | ((c >> 6) & 0x3F)));
                out.push_back (static_cast<char> (0x80 | (c & 0x3F)));
            }
            else
            {
                out.push_back (static_cast<char> (0xF0 | (c >> 18)));
                out.push_back (static_cast<char> (0x80 | ((c >> 12) & 0x3F)));
                out.push_back (static_cast<char> (0x80 | ((c >> 6) & 0x3F)));
                out.push_back (static_cast<char> (0x80 | (c & 0x3F)));
            }
        }
        return out;
    }

    std::vector<std::string> splitLines (std::string_view text)
    {
        std::vector<std::string> out;
        std::size_t start = 0;
        while (true)
        {
            const auto end = text.find ('\n', start);
            auto line = text.substr (start, end == std::string_view::npos ? std::string_view::npos : end - start);
            if (! line.empty() && line.back() == '\r')
                line.remove_suffix (1);
            out.emplace_back (line);
            if (end == std::string_view::npos)
                break;
            start = end + 1;
        }
        return out;
    }

    bool isBlank (std::string_view text)
    {
        for (auto c : text)
            if (c != ' ' && c != '\t' && c != '\r' && c != '\n')
                return false;
        return true;
    }

    std::vector<std::string> splitWords (std::string_view text, char separator)
    {
        std::vector<std::string> out;
        std::size_t start = 0;
        while (true)
        {
            const auto end = text.find (separator, start);
            out.emplace_back (text.substr (start, end == std::string_view::npos ? std::string_view::npos : end - start));
            if (end == std::string_view::npos)
                break;
            start = end + 1;
        }
        return out;
    }
}
