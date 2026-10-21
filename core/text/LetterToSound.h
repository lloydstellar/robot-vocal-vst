#pragma once

#include "text/Lexicon.h"

#include <string>
#include <vector>

namespace rv
{
    /**
     * Pronunciations for words the dictionary does not have, in this order: a
     * dictionary word plus a common ending ("vocoders" from "vocoder" + S), two
     * dictionary words joined ("dancefloor"), and finally the NRL rules of 1976
     * with a stress guess. Every result is marked as guessed, so the editor can
     * show it.
     */
    class LetterToSound
    {
    public:
        explicit LetterToSound (const Lexicon& lexicon) : lexicon (lexicon) {}

        /** The pronunciation of [word] (lower case, letters and apostrophes). */
        Phones pronounce (const std::string& word) const;

        /** The NRL rules: the phoneme names they produce, where "AX" is the reduced vowel (schwa). */
        static std::vector<std::string> rulePhonemes (const std::string& word);

        /** A stress guess for a rule-made pronunciation. */
        static Phones guessStress (const std::vector<std::string>& names, const std::string& word);

    private:
        std::optional<Phones> withEnding (const std::string& word) const;
        std::optional<Phones> compound (const std::string& word) const;

        const Lexicon& lexicon;
    };
}
