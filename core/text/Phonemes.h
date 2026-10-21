#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace rv
{
    /**
     * The 39 phonemes of CMUdict (ARPAbet), in the order of the codes in the
     * packed lexicon. Every engine gets its phonemes in this set.
     */
    enum class Ph : std::uint8_t
    {
        AA, AE, AH, AO, AW, AY, B, CH, D, DH, EH, ER, EY, F, G, HH, IH, IY, JH, K,
        L, M, N, NG, OW, OY, P, R, S, SH, T, TH, UH, UW, V, W, Y, Z, ZH
    };

    constexpr int phonemeCount = 39;

    enum class Manner { vowel, stop, affricate, fricative, aspirate, nasal, liquid, glide };

    /** Stress as CMUdict marks it on vowels; the value is CMUdict's digit (0 none, 1 primary, 2 secondary). */
    enum class Stress { none = 0, primary = 1, secondary = 2 };

    Stress stressFromDigit (int digit);

    const char* name (Ph ph);
    bool isVowel (Ph ph);
    bool isVoiced (Ph ph);
    Manner manner (Ph ph);

    /** Long vowels and diphthongs; a syllable with one of these, or with a coda, counts as heavy. */
    bool isLong (Ph ph);

    std::optional<Ph> phonemeFromName (std::string_view name);

    /** One phoneme of a pronunciation; the stress only means something on vowels. */
    struct Phone
    {
        Ph ph = Ph::AH;
        Stress stress = Stress::none;

        bool operator== (const Phone&) const = default;

        /** "AH0", "B", "IY1". */
        std::string toString() const;

        /** Parses "AH0", "B", "IY1"; nothing for anything that is not an ARPAbet phoneme. */
        static std::optional<Phone> parse (std::string_view token);

        /** Parses a pronunciation such as "R OW1 B AA2 T". */
        static std::optional<std::vector<Phone>> parseAll (std::string_view text);
    };

    using Phones = std::vector<Phone>;

    /** "R OW1 B AA2 T". */
    std::string arpabet (const Phones& phones);
}
