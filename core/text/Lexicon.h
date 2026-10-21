#pragma once

#include "text/Phonemes.h"

#include <cstdint>
#include <memory>
#include <optional>
#include <string_view>
#include <vector>

namespace rv
{
    /**
     * CMUdict, packed by tools/make_lexicon.py of the Android app: 126,052
     * words with their pronunciation. The whole file stays in one byte array
     * (2.7 MB) and words are found by binary search, so loading costs one copy
     * and no parsing.
     */
    class Lexicon
    {
    public:
        /** Reads a packed lexicon; throws std::runtime_error when the data is not one. */
        explicit Lexicon (std::vector<std::uint8_t> data);

        static std::shared_ptr<const Lexicon> fromFile (const char* path);

        int size() const { return count; }

        /** The pronunciation of [word] (any case), or nothing when the dictionary does not have it. */
        std::optional<Phones> lookup (std::string_view word) const;

        bool contains (std::string_view word) const { return lookup (word).has_value(); }

    private:
        std::uint32_t u32 (std::size_t at) const;
        int compare (int index, std::string_view key) const;
        Phones phones (int index) const;

        std::vector<std::uint8_t> data;
        int count = 0;
        std::size_t wordOffsets = 0, phoneOffsets = 0, wordBlob = 0, phoneBlob = 0;
    };
}
