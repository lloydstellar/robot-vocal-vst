#include "text/LetterToSound.h"

#include "text/NrlRules.h"
#include "text/TextUtil.h"

#include <algorithm>
#include <functional>
#include <map>
#include <stdexcept>

namespace rv
{
    namespace
    {
        struct Rule
        {
            std::string left, match, right;
            std::vector<std::string> out;
        };

        Rule parseRule (const std::string& line)
        {
            const auto open = line.find ('[');
            const auto close = line.find (']', open);
            const auto eq = line.find ('=', close);
            if (open == std::string::npos || close == std::string::npos || close <= open + 1 || eq == std::string::npos)
                throw std::logic_error ("Bad NRL rule: " + line);
            Rule rule { line.substr (0, open), line.substr (open + 1, close - open - 1), line.substr (close + 1, eq - close - 1), {} };
            for (const auto& name : splitWords (line.substr (eq + 1)))
            {
                if (name.empty())
                    continue;
                if (name != "AX" && ! phonemeFromName (name))
                    throw std::logic_error ("Unknown phoneme " + name + " in " + line);
                rule.out.push_back (name);
            }
            return rule;
        }

        /** The rules grouped by the first letter they match, in their order. */
        const std::map<char, std::vector<Rule>>& rules()
        {
            static const auto grouped = [] {
                std::map<char, std::vector<Rule>> out;
                for (const char* line : nrlRules())
                {
                    auto rule = parseRule (line);
                    out[rule.match.front()].push_back (std::move (rule));
                }
                return out;
            }();
            return grouped;
        }

        constexpr std::string_view vowels = "AEIOUY";
        constexpr std::string_view consonants = "BCDFGHJKLMNPQRSTVWXZ";
        constexpr std::string_view voiced = "BDVGJLMNRWZ";
        constexpr std::string_view front = "EIY";
        const std::vector<std::string_view> sibilants { "CH", "SH", "S", "C", "G", "Z", "X", "J" };
        const std::vector<std::string_view> palatalising { "TH", "CH", "SH", "T", "S", "R", "D", "L", "Z", "N", "J" };
        const std::vector<std::string_view> suffixes { "ING", "ELY", "ER", "ES", "ED", "E" };

        bool in (std::string_view set, char c) { return set.find (c) != std::string_view::npos; }

        bool in (const std::vector<std::string_view>& set, std::string_view s)
        {
            return std::find (set.begin(), set.end(), s) != set.end();
        }

        bool matchLeft (const std::string& text, int pos, const std::string& pattern)
        {
            int t = pos - 1;
            const auto at = [&] (int k) { return text[static_cast<std::size_t> (k)]; };
            for (int p = static_cast<int> (pattern.size()) - 1; p >= 0; --p)
            {
                const char c = pattern[static_cast<std::size_t> (p)];
                switch (c)
                {
                    case '#':
                        if (t < 0 || ! in (vowels, at (t)))
                            return false;
                        while (t >= 0 && in (vowels, at (t)))
                            --t;
                        break;
                    case ':':
                        while (t >= 0 && in (consonants, at (t)))
                            --t;
                        break;
                    case '^':
                        if (t < 0 || ! in (consonants, at (t)))
                            return false;
                        --t;
                        break;
                    case '.':
                        if (t < 0 || ! in (voiced, at (t)))
                            return false;
                        --t;
                        break;
                    case '+':
                        if (t < 0 || ! in (front, at (t)))
                            return false;
                        --t;
                        break;
                    case '&':
                    case '@':
                    {
                        const auto& set = c == '&' ? sibilants : palatalising;
                        if (t >= 1 && in (set, std::string_view (text).substr (static_cast<std::size_t> (t - 1), 2)))
                            t -= 2;
                        else if (t >= 0 && in (set, std::string_view (text).substr (static_cast<std::size_t> (t), 1)))
                            t -= 1;
                        else
                            return false;
                        break;
                    }
                    default:
                        if (t < 0 || at (t) != c)
                            return false;
                        --t;
                }
            }
            return true;
        }

        bool matchRight (const std::string& text, int pos, const std::string& pattern)
        {
            int t = pos;
            const int n = static_cast<int> (text.size());
            const auto at = [&] (int k) { return text[static_cast<std::size_t> (k)]; };
            for (const char c : pattern)
            {
                switch (c)
                {
                    case '#':
                        if (t >= n || ! in (vowels, at (t)))
                            return false;
                        while (t < n && in (vowels, at (t)))
                            ++t;
                        break;
                    case ':':
                        while (t < n && in (consonants, at (t)))
                            ++t;
                        break;
                    case '^':
                        if (t >= n || ! in (consonants, at (t)))
                            return false;
                        ++t;
                        break;
                    case '.':
                        if (t >= n || ! in (voiced, at (t)))
                            return false;
                        ++t;
                        break;
                    case '+':
                        if (t >= n || ! in (front, at (t)))
                            return false;
                        ++t;
                        break;
                    case '&':
                    case '@':
                    {
                        const auto& set = c == '&' ? sibilants : palatalising;
                        if (t + 2 <= n && in (set, std::string_view (text).substr (static_cast<std::size_t> (t), 2)))
                            t += 2;
                        else if (t < n && in (set, std::string_view (text).substr (static_cast<std::size_t> (t), 1)))
                            t += 1;
                        else
                            return false;
                        break;
                    }
                    case '%':
                    {
                        bool found = false;
                        for (auto suffix : suffixes)
                            if (std::string_view (text).substr (static_cast<std::size_t> (t)).starts_with (suffix))
                            {
                                t += static_cast<int> (suffix.size());
                                found = true;
                                break;
                            }
                        if (! found)
                            return false;
                        break;
                    }
                    default:
                        if (t >= n || at (t) != c)
                            return false;
                        ++t;
                }
            }
            return true;
        }

        bool endsWith (const std::string& s, std::string_view suffix) { return std::string_view (s).ends_with (suffix); }

        bool sibilant (Ph ph) { return ph == Ph::S || ph == Ph::Z || ph == Ph::SH || ph == Ph::ZH || ph == Ph::CH || ph == Ph::JH; }

        Phones sEnding (Ph last)
        {
            if (sibilant (last))
                return { { Ph::IH }, { Ph::Z } };
            if (! isVoiced (last))
                return { { Ph::S } };
            return { { Ph::Z } };
        }

        /** Common endings and the phonemes they add, chosen by the last phoneme of the stem. */
        const std::vector<std::pair<std::string, std::function<Phones (Ph)>>>& endings()
        {
            static const std::vector<std::pair<std::string, std::function<Phones (Ph)>>> table {
                { "'s", sEnding },
                { "s", sEnding },
                { "es", sEnding },
                { "ing", [] (Ph) { return Phones { { Ph::IH }, { Ph::NG } }; } },
                { "ed", [] (Ph last) {
                     if (last == Ph::T || last == Ph::D)
                         return Phones { { Ph::IH }, { Ph::D } };
                     if (! isVoiced (last))
                         return Phones { { Ph::T } };
                     return Phones { { Ph::D } };
                 } },
                { "ers", [] (Ph) { return Phones { { Ph::ER }, { Ph::Z } }; } },
                { "er", [] (Ph) { return Phones { { Ph::ER } }; } },
                { "est", [] (Ph) { return Phones { { Ph::AH }, { Ph::S }, { Ph::T } }; } },
                { "ly", [] (Ph) { return Phones { { Ph::L }, { Ph::IY } }; } },
                { "y", [] (Ph) { return Phones { { Ph::IY } }; } },
            };
            return table;
        }

        bool unstressedPrefix (const std::string& w)
        {
            for (std::string_view prefix : { "a", "be", "de", "re", "in", "un", "con", "com", "ex", "pre", "pro", "per", "sur", "to" })
            {
                if (! std::string_view (w).starts_with (prefix) || w.size() < prefix.size() + 3)
                    continue;
                bool letters = true;
                for (std::size_t k = prefix.size(); k < prefix.size() + 3; ++k)
                    letters = letters && w[k] >= 'a' && w[k] <= 'z';
                if (letters)
                    return true;
            }
            return false;
        }
    }

    Phones LetterToSound::pronounce (const std::string& word) const
    {
        if (auto p = withEnding (word))
            return *p;
        if (auto p = compound (word))
            return *p;
        return guessStress (rulePhonemes (word), word);
    }

    std::optional<Phones> LetterToSound::withEnding (const std::string& word) const
    {
        for (const auto& [ending, add] : endings())
        {
            if (word.size() <= ending.size() + 2 || ! endsWith (word, ending))
                continue;
            const auto stem = word.substr (0, word.size() - ending.size());
            auto base = lexicon.lookup (stem);
            if (! base)
                base = lexicon.lookup (stem + "e");
            if (! base || base->empty())
                continue;
            auto out = *base;
            for (const auto& p : add (base->back().ph))
                out.push_back (p);
            return out;
        }
        return std::nullopt;
    }

    std::optional<Phones> LetterToSound::compound (const std::string& word) const
    {
        std::optional<Phones> best;
        std::size_t bestShorter = 0;
        for (std::size_t split = 3; split + 3 <= word.size(); ++split)
        {
            auto first = lexicon.lookup (word.substr (0, split));
            if (! first)
                continue;
            auto second = lexicon.lookup (word.substr (split));
            if (! second)
                continue;
            const auto shorter = std::min (split, word.size() - split);
            if (shorter > bestShorter)
            {
                bestShorter = shorter;
                Phones joined = *first;
                for (auto p : *second)
                {
                    if (p.stress == Stress::primary)
                        p.stress = Stress::secondary;
                    joined.push_back (p);
                }
                best = joined;
            }
        }
        return best;
    }

    std::vector<std::string> LetterToSound::rulePhonemes (const std::string& word)
    {
        std::string text = " ";
        for (auto c : toUpperAscii (word))
            if ((c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '\'' || c == '-')
                text.push_back (c);
        text.push_back (' ');

        std::vector<std::string> out;
        int i = 1;
        while (i < static_cast<int> (text.size()) - 1)
        {
            const Rule* found = nullptr;
            if (auto group = rules().find (text[static_cast<std::size_t> (i)]); group != rules().end())
                for (const auto& rule : group->second)
                    if (std::string_view (text).substr (static_cast<std::size_t> (i)).starts_with (rule.match)
                        && matchLeft (text, i, rule.left)
                        && matchRight (text, i + static_cast<int> (rule.match.size()), rule.right))
                    {
                        found = &rule;
                        break;
                    }
            if (found == nullptr)
            {
                ++i;
                continue;
            }
            out.insert (out.end(), found->out.begin(), found->out.end());
            i += static_cast<int> (found->match.size());
        }
        return out;
    }

    Phones LetterToSound::guessStress (const std::vector<std::string>& names, const std::string& word)
    {
        std::vector<int> vowelsAt;
        for (int k = 0; k < static_cast<int> (names.size()); ++k)
        {
            const auto& n = names[static_cast<std::size_t> (k)];
            const auto ph = phonemeFromName (n);
            if (n == "AX" || (ph && isVowel (*ph)))
                vowelsAt.push_back (k);
        }
        std::vector<int> full;
        for (auto k : vowelsAt)
            if (names[static_cast<std::size_t> (k)] != "AX")
                full.push_back (k);
        if (full.empty())
            full = vowelsAt;
        const int count = static_cast<int> (vowelsAt.size());
        const auto w = toLowerAscii (word);
        const auto anyEnding = [&] (std::initializer_list<std::string_view> list) {
            return std::any_of (list.begin(), list.end(), [&] (std::string_view e) { return std::string_view (w).ends_with (e); });
        };

        std::optional<int> primaryAt;
        if (count == 1)
            primaryAt = vowelsAt[0];
        else if (count > 1)
        {
            if (anyEnding ({ "ee", "eer", "ese", "ette", "oon", "ique", "esque" }))
                primaryAt = vowelsAt.back();
            else if (anyEnding ({ "ity", "ical", "ify", "ogy", "ometer" }) && count >= 3)
                primaryAt = vowelsAt[static_cast<std::size_t> (count - 3)];
            else if (anyEnding ({ "tion", "sion", "cian", "ic", "ial", "ious", "ian" }))
                primaryAt = vowelsAt[static_cast<std::size_t> (count - 2)];
            else if (unstressedPrefix (w))
            {
                auto later = std::find_if (full.begin(), full.end(), [&] (int k) { return k > vowelsAt[0]; });
                primaryAt = later != full.end() ? *later : full[0];
            }
            else
                primaryAt = full[0];
        }
        std::optional<int> secondaryAt;
        if (primaryAt && count >= 4)
        {
            const auto index = std::find (vowelsAt.begin(), vowelsAt.end(), *primaryAt) - vowelsAt.begin();
            if (index + 2 < count)
                secondaryAt = vowelsAt[static_cast<std::size_t> (index + 2)];
        }

        Phones out;
        for (int k = 0; k < static_cast<int> (names.size()); ++k)
        {
            const auto& n = names[static_cast<std::size_t> (k)];
            const auto ph = *phonemeFromName (n == "AX" ? "AH" : n);
            Stress stress = Stress::none;
            if (isVowel (ph))
            {
                if (primaryAt && k == *primaryAt)
                    stress = Stress::primary;
                else if (secondaryAt && k == *secondaryAt && n != "AX")
                    stress = Stress::secondary;
            }
            out.push_back ({ ph, stress });
        }
        return out;
    }
}
