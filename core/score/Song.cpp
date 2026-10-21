#include "score/Song.h"

#include "text/TextUtil.h"

#include <cstdint>

namespace rv
{
    int javaHash (const std::string& text)
    {
        /* over UTF-16 code units, wrapping like a Java int */
        std::uint32_t h = 0;
        for (auto c : utf8ToUtf32 (text))
        {
            if (c >= 0x10000)
            {
                const auto v = c - 0x10000;
                h = 31 * h + static_cast<std::uint32_t> (0xD800 + (v >> 10));
                h = 31 * h + static_cast<std::uint32_t> (0xDC00 + (v & 0x3FF));
            }
            else
                h = 31 * h + static_cast<std::uint32_t> (c);
        }
        return static_cast<int> (h);
    }
}
