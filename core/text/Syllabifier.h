#pragma once

#include "text/Phonemes.h"

#include <vector>

namespace rv
{
    /** The phonemes of one syllable; [nucleus] is the index of its vowel. */
    struct SyllablePhones
    {
        Phones phones;
        int nucleus = 0;

        const Phone& vowel() const { return phones[static_cast<std::size_t> (nucleus)]; }
    };

    /**
     * Splits a pronunciation into syllables by the maximal onset rule: of the
     * consonants between two vowels, the longest tail that can start an English
     * syllable goes to the second one ("ex-tra" is EH K . S T R AH).
     */
    namespace syllabifier
    {
        std::vector<SyllablePhones> split (const Phones& phones);

        bool isOnset (const std::vector<Ph>& cluster);
    }
}
