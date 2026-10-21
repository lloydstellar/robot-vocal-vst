#include "helpers/TestData.h"

#include "text/LetterToSound.h"
#include "text/Normalizer.h"
#include "text/Syllabifier.h"

#include <catch2/catch_test_macros.hpp>

#include <algorithm>

using namespace rv;

/* From typed text to phonemes, syllables and stress; the cases of the app's TextTest. */

namespace
{
    std::string spoken (const std::string& line)
    {
        std::string out;
        for (const auto& token : Normalizer (*testData::lexicon()).tokens (line))
            if (const auto* word = std::get_if<WordToken> (&token))
                out += (out.empty() ? "" : " ") + word->spoken;
        return out;
    }

    std::vector<std::string> texts (const std::vector<Syllable>& syllables)
    {
        std::vector<std::string> out;
        for (const auto& s : syllables)
            out.push_back (s.text);
        return out;
    }
}

TEST_CASE ("the lexicon finds words in any case", "[text]")
{
    const auto& lexicon = *testData::lexicon();
    CHECK (lexicon.size() == 126'052);
    CHECK (arpabet (*lexicon.lookup ("robot")) == "R OW1 B AA2 T");
    CHECK (arpabet (*lexicon.lookup ("ROBOT")) == "R OW1 B AA2 T");
    CHECK (arpabet (*lexicon.lookup ("don't")) == "D OW1 N T");
    CHECK_FALSE (lexicon.lookup ("zzxqv").has_value());
}

TEST_CASE ("of the variants the one with the fewest syllables is kept", "[text]")
{
    const auto& lexicon = *testData::lexicon();
    CHECK (syllabifier::split (*lexicon.lookup ("every")).size() == 2);
    CHECK (syllabifier::split (*lexicon.lookup ("fire")).size() == 1);
}

TEST_CASE ("bass is said as in a bassline, and the text stays as typed", "[text]")
{
    const auto& lexicon = *testData::lexicon();
    CHECK (arpabet (*lexicon.lookup ("bass")) == "B EY1 S");
    CHECK (arpabet (*lexicon.lookup ("lead")) == "L IY1 D");
    CHECK (arpabet (LetterToSound (lexicon).pronounce ("bassline")) == "B EY1 S L AY2 N");
    const auto bass = testData::lyrics().line ("Drop the BASS").syllables().back();
    CHECK (bass.text == "BASS");
    CHECK (bass.vowel().ph == Ph::EY);
}

TEST_CASE ("numbers are said the way lyrics say them", "[text]")
{
    CHECK (spoken ("808") == "eight oh eight");
    CHECK (spoken ("1984") == "nineteen eighty four");
    CHECK (spoken ("2026") == "twenty twenty six");
    CHECK (spoken ("24/7") == "twenty four seven");
    CHECK (spoken ("124") == "one hundred twenty four");
    CHECK (spoken ("21st") == "twenty first");
    CHECK (spoken ("90s") == "nineties");
    CHECK (spoken ("$5") == "five dollars");
    CHECK (spoken ("12:30") == "twelve thirty");
    CHECK (spoken ("50%") == "fifty percent");
    CHECK (spoken ("3.5") == "three point five");
}

TEST_CASE ("initialisms are spelled, symbols become words", "[text]")
{
    CHECK (spoken ("BPM") == "b p m");
    CHECK (spoken ("DJ") == "d j");
    CHECK (spoken ("rock & roll") == "rock and roll");
    CHECK (spoken ("NASA") == "nasa");
}

TEST_CASE ("punctuation becomes pauses, curly apostrophes are read", "[text]")
{
    const auto tokens = Normalizer (*testData::lexicon()).tokens ("Turn the dial, push the key. Don\xE2\x80\x99t stop");
    std::vector<Pause> pauses;
    bool dont = false;
    for (const auto& t : tokens)
    {
        if (const auto* p = std::get_if<PauseToken> (&t))
            pauses.push_back (p->pause);
        if (const auto* w = std::get_if<WordToken> (&t))
            dont = dont || w->spoken == "don't";
    }
    CHECK (pauses == std::vector<Pause> { Pause::comma, Pause::stop });
    CHECK (dont);
}

TEST_CASE ("maximal onset puts str in the second syllable of extra", "[text]")
{
    const auto parts = syllabifier::split (*testData::lexicon()->lookup ("extra"));
    REQUIRE (parts.size() == 2);
    CHECK (arpabet (parts[0].phones) == "EH1 K");
    CHECK (arpabet (parts[1].phones) == "S T R AH0");
}

TEST_CASE ("missing words are built from an ending, a compound or the rules", "[text]")
{
    const auto& lexicon = *testData::lexicon();
    const LetterToSound l2s (lexicon);
    CHECK_FALSE (lexicon.lookup ("dancefloor").has_value());
    CHECK (arpabet (l2s.pronounce ("dancefloor")) == "D AE1 N S F L AO2 R");
    const auto zarvox = l2s.pronounce ("zarvox");
    CHECK (std::count_if (zarvox.begin(), zarvox.end(), [] (const Phone& p) { return p.stress == Stress::primary; }) == 1);
    CHECK (zarvox.front().ph == Ph::Z);
}

TEST_CASE ("a line becomes syllables with spelling, stress and word bounds", "[text]")
{
    const auto syllables = testData::lyrics().line ("Every word right on the beat").syllables();
    CHECK (texts (syllables) == std::vector<std::string> { "Eve", "ry", "word", "right", "on", "the", "beat" });
    CHECK (syllables[0].stress == Stress::primary);
    CHECK (syllables[5].stress == Stress::none); // "the" is a function word
    CHECK ((syllables[1].wordEnd && ! syllables[0].wordEnd));
    CHECK (syllables[6].vowel().ph == Ph::IY);
}

TEST_CASE ("a respelling sets syllables and stress", "[text]")
{
    const auto syllables = testData::lyrics().line ("[ro-BOT] vocal").syllables();
    CHECK (texts (syllables) == std::vector<std::string> { "ro", "BOT", "vo", "cal" });
    CHECK (syllables[0].stress == Stress::none);
    CHECK (syllables[1].stress == Stress::primary);
}

TEST_CASE ("spelling is cut along the vowel groups", "[text]")
{
    CHECK (spell ("robot", 2) == std::vector<std::string> { "ro", "bot" });
    CHECK (spell ("family", 2) == std::vector<std::string> { "fami", "ly" });
    CHECK (spell ("machine", 2) == std::vector<std::string> { "ma", "chine" });
    CHECK (spell ("vocoder", 3) == std::vector<std::string> { "vo", "co", "der" });
}
