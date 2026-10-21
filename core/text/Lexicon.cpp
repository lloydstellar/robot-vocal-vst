#include "text/Lexicon.h"

#include "text/TextUtil.h"

#include <fstream>
#include <iterator>
#include <stdexcept>

namespace rv
{
    Lexicon::Lexicon (std::vector<std::uint8_t> bytes) : data (std::move (bytes))
    {
        if (data.size() <= 9 || data[0] != 'R' || data[1] != 'V' || data[2] != 'L' || data[3] != 'X')
            throw std::runtime_error ("Not a Robot Vocal lexicon");
        if (data[4] != 1)
            throw std::runtime_error ("Unknown lexicon version");
        count = static_cast<int> (u32 (5));
        wordOffsets = 9;
        phoneOffsets = wordOffsets + (static_cast<std::size_t> (count) + 1) * 4;
        wordBlob = phoneOffsets + (static_cast<std::size_t> (count) + 1) * 4;
        phoneBlob = wordBlob + u32 (wordOffsets + static_cast<std::size_t> (count) * 4);
        if (phoneBlob > data.size())
            throw std::runtime_error ("Truncated lexicon");
    }

    std::shared_ptr<const Lexicon> Lexicon::fromFile (const char* path)
    {
        std::ifstream in (path, std::ios::binary);
        if (! in)
            throw std::runtime_error (std::string ("Cannot read lexicon ") + path);
        std::vector<std::uint8_t> bytes ((std::istreambuf_iterator<char> (in)), std::istreambuf_iterator<char>());
        return std::make_shared<const Lexicon> (std::move (bytes));
    }

    std::uint32_t Lexicon::u32 (std::size_t at) const
    {
        /* big-endian, as Python's struct ">I" wrote it */
        return (static_cast<std::uint32_t> (data[at]) << 24) | (static_cast<std::uint32_t> (data[at + 1]) << 16)
             | (static_cast<std::uint32_t> (data[at + 2]) << 8) | static_cast<std::uint32_t> (data[at + 3]);
    }

    std::optional<Phones> Lexicon::lookup (std::string_view word) const
    {
        const auto key = toLowerAscii (word);
        int lo = 0;
        int hi = count - 1;
        while (lo <= hi)
        {
            const int mid = (lo + hi) / 2;
            const int c = compare (mid, key);
            if (c < 0)
                lo = mid + 1;
            else if (c > 0)
                hi = mid - 1;
            else
                return phones (mid);
        }
        return std::nullopt;
    }

    int Lexicon::compare (int index, std::string_view key) const
    {
        const auto i = static_cast<std::size_t> (index);
        const auto start = wordBlob + u32 (wordOffsets + i * 4);
        const auto end = wordBlob + u32 (wordOffsets + (i + 1) * 4);
        const auto length = end - start;
        const auto n = std::min (length, key.size());
        for (std::size_t k = 0; k < n; ++k)
        {
            const int a = data[start + k];
            const int b = static_cast<unsigned char> (key[k]);
            if (a != b)
                return a - b;
        }
        return static_cast<int> (length) - static_cast<int> (key.size());
    }

    Phones Lexicon::phones (int index) const
    {
        const auto i = static_cast<std::size_t> (index);
        const auto start = phoneBlob + u32 (phoneOffsets + i * 4);
        const auto end = phoneBlob + u32 (phoneOffsets + (i + 1) * 4);
        Phones out;
        out.reserve (end - start);
        for (auto k = start; k < end; ++k)
        {
            const int code = data[k];
            const auto ph = static_cast<Ph> (code & 0x3F);
            const int stress = (code >> 6) - 1;
            out.push_back ({ ph, isVowel (ph) && stress >= 0 ? stressFromDigit (stress) : Stress::none });
        }
        return out;
    }
}
