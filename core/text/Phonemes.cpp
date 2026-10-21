#include "text/Phonemes.h"

#include <array>

namespace rv
{
    namespace
    {
        struct Info
        {
            const char* name;
            bool vowel;
            bool voiced;
            Manner manner;
        };

        constexpr std::array<Info, phonemeCount> infos { {
            { "AA", true, true, Manner::vowel },
            { "AE", true, true, Manner::vowel },
            { "AH", true, true, Manner::vowel },
            { "AO", true, true, Manner::vowel },
            { "AW", true, true, Manner::vowel },
            { "AY", true, true, Manner::vowel },
            { "B", false, true, Manner::stop },
            { "CH", false, false, Manner::affricate },
            { "D", false, true, Manner::stop },
            { "DH", false, true, Manner::fricative },
            { "EH", true, true, Manner::vowel },
            { "ER", true, true, Manner::vowel },
            { "EY", true, true, Manner::vowel },
            { "F", false, false, Manner::fricative },
            { "G", false, true, Manner::stop },
            { "HH", false, false, Manner::aspirate },
            { "IH", true, true, Manner::vowel },
            { "IY", true, true, Manner::vowel },
            { "JH", false, true, Manner::affricate },
            { "K", false, false, Manner::stop },
            { "L", false, true, Manner::liquid },
            { "M", false, true, Manner::nasal },
            { "N", false, true, Manner::nasal },
            { "NG", false, true, Manner::nasal },
            { "OW", true, true, Manner::vowel },
            { "OY", true, true, Manner::vowel },
            { "P", false, false, Manner::stop },
            { "R", false, true, Manner::liquid },
            { "S", false, false, Manner::fricative },
            { "SH", false, false, Manner::fricative },
            { "T", false, false, Manner::stop },
            { "TH", false, false, Manner::fricative },
            { "UH", true, true, Manner::vowel },
            { "UW", true, true, Manner::vowel },
            { "V", false, true, Manner::fricative },
            { "W", false, true, Manner::glide },
            { "Y", false, true, Manner::glide },
            { "Z", false, true, Manner::fricative },
            { "ZH", false, true, Manner::fricative },
        } };

        const Info& info (Ph ph) { return infos[static_cast<std::size_t> (ph)]; }

        std::vector<std::string_view> splitOnSpace (std::string_view text)
        {
            std::vector<std::string_view> out;
            std::size_t i = 0;
            while (i < text.size())
            {
                while (i < text.size() && (text[i] == ' ' || text[i] == '\t' || text[i] == '\n' || text[i] == '\r'))
                    ++i;
                auto start = i;
                while (i < text.size() && ! (text[i] == ' ' || text[i] == '\t' || text[i] == '\n' || text[i] == '\r'))
                    ++i;
                if (i > start)
                    out.push_back (text.substr (start, i - start));
            }
            return out;
        }
    }

    Stress stressFromDigit (int digit)
    {
        if (digit == 1)
            return Stress::primary;
        if (digit == 2)
            return Stress::secondary;
        return Stress::none;
    }

    const char* name (Ph ph) { return info (ph).name; }
    bool isVowel (Ph ph) { return info (ph).vowel; }
    bool isVoiced (Ph ph) { return info (ph).voiced; }
    Manner manner (Ph ph) { return info (ph).manner; }

    bool isLong (Ph ph)
    {
        switch (ph)
        {
            case Ph::AA: case Ph::AO: case Ph::AW: case Ph::AY: case Ph::ER:
            case Ph::EY: case Ph::IY: case Ph::OW: case Ph::OY: case Ph::UW:
                return true;
            default:
                return false;
        }
    }

    std::optional<Ph> phonemeFromName (std::string_view text)
    {
        for (std::size_t i = 0; i < infos.size(); ++i)
            if (text == infos[i].name)
                return static_cast<Ph> (i);
        return std::nullopt;
    }

    std::string Phone::toString() const
    {
        std::string out = name (ph);
        if (isVowel (ph))
            out += static_cast<char> ('0' + static_cast<int> (stress));
        return out;
    }

    std::optional<Phone> Phone::parse (std::string_view token)
    {
        if (token.empty())
            return std::nullopt;
        std::optional<int> digit;
        if (token.back() >= '0' && token.back() <= '9')
        {
            digit = token.back() - '0';
            token.remove_suffix (1);
        }
        auto ph = phonemeFromName (token);
        if (! ph)
            return std::nullopt;
        return Phone { *ph, isVowel (*ph) ? stressFromDigit (digit.value_or (0)) : Stress::none };
    }

    std::optional<std::vector<Phone>> Phone::parseAll (std::string_view text)
    {
        std::vector<Phone> out;
        for (auto token : splitOnSpace (text))
        {
            auto phone = parse (token);
            if (! phone)
                return std::nullopt;
            out.push_back (*phone);
        }
        return out;
    }

    std::string arpabet (const Phones& phones)
    {
        std::string out;
        for (const auto& p : phones)
        {
            if (! out.empty())
                out += ' ';
            out += p.toString();
        }
        return out;
    }
}
