#include "text/Lyrics.h"

#include "text/TextUtil.h"

#include <algorithm>
#include <set>

namespace rv
{
    std::vector<Syllable> LyricLine::syllables() const
    {
        std::vector<Syllable> out;
        for (const auto& w : words)
            out.insert (out.end(), w.syllables.begin(), w.syllables.end());
        return out;
    }

    Lyrics::Lyrics (std::shared_ptr<const Lexicon> lexicon)
        : lex (std::move (lexicon)), normalizer (*lex), letterToSound (*lex)
    {
    }

    std::vector<LyricLine> Lyrics::parse (std::string_view text) const
    {
        std::vector<LyricLine> out;
        for (const auto& l : splitLines (text))
            if (! isBlank (l))
                out.push_back (line (l));
        return out;
    }

    LyricLine Lyrics::line (std::string_view text) const
    {
        const auto tokens = normalizer.tokens (text);
        std::vector<LyricWord> words;
        for (std::size_t i = 0; i < tokens.size(); ++i)
        {
            const auto* token = std::get_if<WordToken> (&tokens[i]);
            if (token == nullptr)
                continue;
            std::optional<Pause> pause;
            if (i + 1 < tokens.size())
                if (const auto* p = std::get_if<PauseToken> (&tokens[i + 1]))
                    pause = p->pause;
            words.push_back (word (*token, static_cast<int> (words.size()), pause));
        }
        /* the last word of a line can carry the rhyme, also "me" in "talk to me" */
        if (! words.empty() && words.back().syllables.size() == 1 && words.back().syllables[0].function)
            words.back().syllables[0].stress = Stress::primary;
        return { std::string (text), words };
    }

    LyricWord Lyrics::word (const WordToken& token, int index, std::optional<Pause> pause) const
    {
        const bool function = isFunctionWord (token.spoken);
        std::vector<std::pair<std::string, SyllablePhones>> parts;
        bool guessed = false;
        if (token.respelling)
        {
            for (const auto& chunk : *token.respelling)
                for (auto& part : respelledChunk (chunk))
                    parts.push_back (std::move (part));
        }
        else
        {
            const auto known = lex->lookup (token.spoken);
            guessed = ! known.has_value();
            const auto phones = known ? *known : letterToSound.pronounce (token.spoken);
            const auto split = syllabifier::split (phones);
            const auto pieces = spell (token.shown, static_cast<int> (split.size()));
            for (std::size_t k = 0; k < std::min (pieces.size(), split.size()); ++k)
                parts.emplace_back (pieces[k], split[k]);
        }

        LyricWord out { token.shown, {}, guessed };
        for (std::size_t s = 0; s < parts.size(); ++s)
        {
            const auto& [text, sp] = parts[s];
            const bool last = s + 1 == parts.size();
            Syllable syllable;
            syllable.text = text;
            syllable.phones = sp.phones;
            syllable.nucleus = sp.nucleus;
            syllable.stress = function && parts.size() == 1 ? Stress::none : sp.vowel().stress;
            syllable.word = index;
            syllable.wordStart = s == 0;
            syllable.wordEnd = last;
            syllable.pause = last ? pause : std::nullopt;
            syllable.function = function;
            syllable.guessed = guessed;
            out.syllables.push_back (std::move (syllable));
        }
        return out;
    }

    std::vector<std::pair<std::string, SyllablePhones>> Lyrics::respelledChunk (const std::string& chunk) const
    {
        const auto lower = toLowerAscii (chunk);
        bool anyUpper = false, anyLower = false;
        for (auto c : chunk)
        {
            anyUpper = anyUpper || (c >= 'A' && c <= 'Z');
            anyLower = anyLower || (c >= 'a' && c <= 'z');
        }
        const bool stressed = anyUpper && ! anyLower;
        const auto known = lex->lookup (lower);
        const auto phones = known ? *known : letterToSound.pronounce (lower);
        auto split = syllabifier::split (phones);
        for (auto& sp : split)
            sp.phones[static_cast<std::size_t> (sp.nucleus)].stress = stressed ? Stress::primary : Stress::none;
        const auto pieces = spell (chunk, static_cast<int> (split.size()));
        std::vector<std::pair<std::string, SyllablePhones>> out;
        for (std::size_t k = 0; k < std::min (pieces.size(), split.size()); ++k)
            out.emplace_back (pieces[k], split[k]);
        return out;
    }

    bool Lyrics::isFunctionWord (const std::string& word)
    {
        static const std::set<std::string> words {
            "a", "an", "the", "and", "or", "but", "nor", "so", "yet", "if", "as", "than", "that",
            "of", "to", "in", "on", "at", "by", "for", "from", "with", "up", "out", "off", "into", "onto", "upon",
            "i", "me", "my", "you", "your", "he", "him", "his", "she", "her", "it", "its", "we", "us", "our",
            "they", "them", "their", "this", "these", "those", "who", "whom", "whose", "which", "what",
            "is", "am", "are", "was", "were", "be", "been", "being", "do", "does", "did", "have", "has", "had",
            "can", "could", "will", "would", "shall", "should", "may", "might", "must",
            "i'm", "you're", "we're", "they're", "it's", "i'll", "you'll", "don't", "can't", "won't", "ain't", "gonna", "wanna",
        };
        return words.contains (word);
    }

    std::vector<std::string> spell (const std::string& word, int n)
    {
        const auto chars = utf8ToUtf32 (word);
        const auto padded = [&] (std::vector<std::string> pieces) {
            while (static_cast<int> (pieces.size()) < n)
                pieces.emplace_back();
            return pieces;
        };
        if (n <= 1 || chars.size() < 2)
            return padded ({ word });

        std::u32string letters = chars;
        for (auto& c : letters)
            if (c >= U'A' && c <= U'Z')
                c = c - U'A' + U'a';
        const auto size = static_cast<int> (letters.size());
        const auto isVowelAt = [&] (int i) {
            const auto c = letters[static_cast<std::size_t> (i)];
            const auto plain = [] (char32_t x) { return x == U'a' || x == U'e' || x == U'i' || x == U'o' || x == U'u'; };
            return plain (c) || (c == U'y' && i > 0 && ! plain (letters[static_cast<std::size_t> (i - 1)]));
        };

        struct Range
        {
            int first, last;
            int count() const { return last - first + 1; }
        };
        std::vector<Range> groups;
        for (int i = 0; i < size;)
        {
            if (isVowelAt (i))
            {
                int j = i;
                while (j + 1 < size && isVowelAt (j + 1))
                    ++j;
                groups.push_back ({ i, j });
                i = j + 1;
            }
            else
                ++i;
        }
        if (static_cast<int> (groups.size()) > n && letters.back() == U'e' && groups.back().first == size - 1 && groups.back().last == size - 1)
            groups.pop_back();
        while (static_cast<int> (groups.size()) > n)
        {
            /* join the two groups that are closest, the first such pair on a tie */
            int pair = 0;
            for (int k = 1; k + 1 < static_cast<int> (groups.size()); ++k)
            {
                const auto gap = groups[static_cast<std::size_t> (k + 1)].first - groups[static_cast<std::size_t> (k)].last;
                const auto best = groups[static_cast<std::size_t> (pair + 1)].first - groups[static_cast<std::size_t> (pair)].last;
                if (gap < best)
                    pair = k;
            }
            groups[static_cast<std::size_t> (pair)].last = groups[static_cast<std::size_t> (pair + 1)].last;
            groups.erase (groups.begin() + pair + 1);
        }
        while (! groups.empty() && static_cast<int> (groups.size()) < n)
        {
            /* split the longest group, the first such one on a tie */
            int longest = 0;
            for (int k = 1; k < static_cast<int> (groups.size()); ++k)
                if (groups[static_cast<std::size_t> (k)].count() > groups[static_cast<std::size_t> (longest)].count())
                    longest = k;
            const auto g = groups[static_cast<std::size_t> (longest)];
            if (g.count() < 2)
                break;
            groups[static_cast<std::size_t> (longest)] = { g.first, g.first };
            groups.insert (groups.begin() + longest + 1, Range { g.first + 1, g.last });
        }
        if (groups.size() < 2)
            return padded ({ word });

        static const std::vector<std::u32string> digraphs { U"ch", U"sh", U"th", U"ph", U"wh", U"ck", U"ng", U"qu" };
        std::vector<int> cuts { 0 };
        for (std::size_t k = 1; k < groups.size(); ++k)
        {
            const int between = groups[k].first - groups[k - 1].last - 1;
            const int at = groups[k].first;
            bool digraph = false;
            if (at >= 2)
                for (const auto& d : digraphs)
                    digraph = digraph || letters.compare (static_cast<std::size_t> (at - 2), 2, d) == 0;
            if (between <= 1)
                cuts.push_back (at - between);
            else if (digraph)
                cuts.push_back (at - 2);
            else
                cuts.push_back (at - 1);
        }
        cuts.push_back (size);
        std::vector<std::string> pieces;
        for (std::size_t k = 0; k + 1 < cuts.size(); ++k)
            pieces.push_back (utf32ToUtf8 (std::u32string_view (chars).substr (static_cast<std::size_t> (cuts[k]), static_cast<std::size_t> (cuts[k + 1] - cuts[k]))));
        return padded (pieces);
    }
}
