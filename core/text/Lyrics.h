#pragma once

#include "text/LetterToSound.h"
#include "text/Lexicon.h"
#include "text/Normalizer.h"
#include "text/Syllabifier.h"

#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace rv
{
    /**
     * One syllable of a lyric line, with what the flow and the voices need.
     *
     * [stress] is the stress for the rhythm: function words ("the", "to", "my")
     * count as unstressed even where the dictionary marks them, because rappers
     * and listeners treat them that way. The phonemes keep the dictionary stress.
     */
    struct Syllable
    {
        std::string text;
        Phones phones;
        int nucleus = 0;
        Stress stress = Stress::none;
        int word = 0;
        bool wordStart = false;
        bool wordEnd = false;
        std::optional<Pause> pause;
        bool function = false;
        bool guessed = false;

        const Phone& vowel() const { return phones[static_cast<std::size_t> (nucleus)]; }
        Phones onset() const { return { phones.begin(), phones.begin() + nucleus }; }
        Phones coda() const { return { phones.begin() + nucleus + 1, phones.end() }; }

        /** A long vowel or a closing consonant: such syllables take more time to say. */
        bool heavy() const { return isLong (vowel().ph) || nucleus < static_cast<int> (phones.size()) - 1; }
    };

    struct LyricWord
    {
        std::string shown;
        std::vector<Syllable> syllables;
        bool guessed = false;
    };

    struct LyricLine
    {
        std::string text;
        std::vector<LyricWord> words;

        std::vector<Syllable> syllables() const;
    };

    /** From typed lyrics to syllables with phonemes and stress, line by line. */
    class Lyrics
    {
    public:
        explicit Lyrics (std::shared_ptr<const Lexicon> lexicon);

        /** Every line that is not blank. */
        std::vector<LyricLine> parse (std::string_view text) const;

        LyricLine line (std::string_view text) const;

        const Lexicon& lexicon() const { return *lex; }

        static bool isFunctionWord (const std::string& word);

    private:
        LyricWord word (const WordToken& token, int index, std::optional<Pause> pause) const;
        std::vector<std::pair<std::string, SyllablePhones>> respelledChunk (const std::string& chunk) const;

        std::shared_ptr<const Lexicon> lex;
        Normalizer normalizer;
        LetterToSound letterToSound;
    };

    /**
     * The letters of a word cut into [n] pieces for the step keys: "robot" into
     * RO and BOT, "every" into EV and ERY. It follows the vowel groups of the
     * spelling, skips a silent final e, and puts one consonant before each
     * following vowel group. Only for display; the sound comes from the phonemes.
     */
    std::vector<std::string> spell (const std::string& word, int n);
}
