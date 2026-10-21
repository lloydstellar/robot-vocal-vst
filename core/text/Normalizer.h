#pragma once

#include "text/Lexicon.h"

#include <optional>
#include <string>
#include <variant>
#include <vector>

namespace rv
{
    /** Punctuation that asks for a rest: a comma (short) or a full stop (a breath). */
    enum class Pause { comma, stop };

    /**
     * A word to say. [spoken] is the lower-case form looked up in the dictionary;
     * [shown] is how it appears on screen. [respelling] holds the syllables the
     * user typed in brackets, an upper-case one carrying the stress: [ro-BOT].
     */
    struct WordToken
    {
        std::string spoken;
        std::string shown;
        std::optional<std::vector<std::string>> respelling;
    };

    struct PauseToken
    {
        Pause pause;
    };

    using Token = std::variant<WordToken, PauseToken>;

    /**
     * Turns a typed lyric line into words to say: numbers become words ("808" is
     * "eight oh eight", 1984 a year), symbols become words, initialisms are
     * spelled ("BPM" as B P M) and punctuation becomes a pause.
     */
    class Normalizer
    {
    public:
        explicit Normalizer (const Lexicon& lexicon) : lexicon (lexicon) {}

        std::vector<Token> tokens (std::string_view line) const;

    private:
        std::vector<WordToken> words (const std::string& piece) const;
        bool isInitialism (const std::string& piece) const;

        const Lexicon& lexicon;
    };

    /** Numbers as words, the way they are said in lyrics. */
    namespace numbers
    {
        /** The words for a number as typed ("808", "1984", "3.5", "21st", "$5", "12:30", "90s"), or nothing when it is not one. */
        std::optional<std::string> say (std::string_view text);

        std::string cardinal (long long n);

        /** 1984 "nineteen eighty four", 1905 "nineteen oh five", 2000 "two thousand", 2026 "twenty twenty six". */
        std::string year (int y);

        std::string ordinal (long long n);
    }
}
