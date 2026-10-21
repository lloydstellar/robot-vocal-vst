#include "text/Normalizer.h"

#include "text/TextUtil.h"

#include <array>
#include <map>

namespace rv
{
    namespace
    {
        bool isCurrency (char32_t c) { return c == U'$' || c == U'£' || c == U'€'; }

        bool isNumberPart (char32_t c) { return isAsciiDigit (c) || c == U',' || c == U'.' || c == U':'; }

        bool isSymbol (char32_t c)
        {
            return c == U'&' || c == U'+' || c == U'@' || c == U'#' || c == U'%' || c == U'°' || c == U'=';
        }

        bool isPunctuation (char32_t c)
        {
            return c == U',' || c == U'.' || c == U';' || c == U':' || c == U'!' || c == U'?' || c == U'–' || c == U'—';
        }

        bool startsWith (const std::u32string& s, std::size_t at, std::u32string_view prefix)
        {
            return s.size() >= at + prefix.size() && std::u32string_view (s).substr (at, prefix.size()) == prefix;
        }

        /*
         * The pieces of a line, as the app's regular expression finds them, left to right:
         * brackets, numbers with their signs, words with inner apostrophes and hyphens,
         * symbols, an ellipsis, punctuation, and a dash between spaces. Anything else is
         * skipped. Each alternative is tried in that order at every position.
         */
        std::size_t matchAt (const std::u32string& s, std::size_t i)
        {
            const auto n = s.size();
            /* \[[^\]]*\] */
            if (s[i] == U'[')
            {
                auto j = i + 1;
                while (j < n && s[j] != U']')
                    ++j;
                if (j < n)
                    return j + 1 - i;
            }
            /* [$£€]?\d[\d,.:]*(?:st|nd|rd|th|s|%)? */
            {
                auto j = i;
                if (isCurrency (s[j]))
                    ++j;
                if (j < n && isAsciiDigit (s[j]))
                {
                    ++j;
                    while (j < n && isNumberPart (s[j]))
                        ++j;
                    for (std::u32string_view suffix : { U"st", U"nd", U"rd", U"th", U"s", U"%" })
                        if (startsWith (s, j, suffix))
                        {
                            j += suffix.size();
                            break;
                        }
                    return j - i;
                }
            }
            /* [A-Za-z]+(?:'[A-Za-z]+)*(?:-[A-Za-z]+)* */
            if (isAsciiLetter (s[i]))
            {
                auto j = i;
                while (j < n && isAsciiLetter (s[j]))
                    ++j;
                while (j + 1 < n && s[j] == U'\'' && isAsciiLetter (s[j + 1]))
                {
                    j += 1;
                    while (j < n && isAsciiLetter (s[j]))
                        ++j;
                }
                while (j + 1 < n && s[j] == U'-' && isAsciiLetter (s[j + 1]))
                {
                    j += 1;
                    while (j < n && isAsciiLetter (s[j]))
                        ++j;
                }
                return j - i;
            }
            if (isSymbol (s[i]))
                return 1;
            if (startsWith (s, i, U"..."))
                return 3;
            if (isPunctuation (s[i]))
                return 1;
            if (startsWith (s, i, U" - "))
                return 3;
            return 0;
        }

        std::vector<std::u32string> pieces (std::u32string line)
        {
            for (auto& c : line)
                if (c == U'’')
                    c = U'\'';
            std::vector<std::u32string> out;
            std::size_t i = 0;
            while (i < line.size())
            {
                const auto length = matchAt (line, i);
                if (length == 0)
                {
                    ++i;
                    continue;
                }
                out.push_back (line.substr (i, length));
                i += length;
            }
            return out;
        }

        void addPause (std::vector<Token>& out, Pause pause)
        {
            if (out.empty())
                return;
            if (std::holds_alternative<WordToken> (out.back()))
                out.push_back (PauseToken { pause });
            else if (pause == Pause::stop)
                out.back() = PauseToken { Pause::stop };
        }

        bool isLetterLike (char32_t c) { return isAsciiLetter (c) || c >= 0xC0; }

        std::string trimChars (std::string_view s, std::string_view chars)
        {
            const auto a = s.find_first_not_of (chars);
            if (a == std::string_view::npos)
                return {};
            const auto b = s.find_last_not_of (chars);
            return std::string (s.substr (a, b - a + 1));
        }

        std::optional<WordToken> respelled (const std::u32string& piece)
        {
            const auto inner = trimChars (utf32ToUtf8 (piece), "[]");
            std::vector<std::string> syllables;
            std::string current;
            auto flush = [&] {
                const auto u = utf8ToUtf32 (current);
                bool letter = false;
                for (auto c : u)
                    letter = letter || isLetterLike (c);
                if (letter)
                    syllables.push_back (current);
                current.clear();
            };
            for (auto c : inner)
            {
                if (c == '-' || c == ' ' || c == '.')
                    flush();
                else
                    current.push_back (c);
            }
            flush();
            if (syllables.empty())
                return std::nullopt;
            std::string spoken, shown;
            for (const auto& s : syllables)
            {
                spoken += toLowerAscii (s);
                shown += s;
            }
            return WordToken { spoken, shown, syllables };
        }

        const std::map<std::string, std::string>& symbols()
        {
            static const std::map<std::string, std::string> table {
                { "&", "and" }, { "+", "plus" }, { "@", "at" }, { "#", "number" }, { "%", "percent" },
                { "\xC2\xB0", "degrees" }, { "=", "equals" },
            };
            return table;
        }

        bool hasDigit (std::string_view s)
        {
            for (auto c : s)
                if (c >= '0' && c <= '9')
                    return true;
            return false;
        }
    }

    std::vector<Token> Normalizer::tokens (std::string_view line) const
    {
        std::vector<Token> out;
        for (const auto& piece : pieces (utf8ToUtf32 (line)))
        {
            const auto first = piece[0];
            if (first == U'[')
            {
                if (auto token = respelled (piece))
                    out.push_back (*token);
            }
            else if (first == U',' || first == U';' || first == U':' || first == U'–' || first == U'—' || piece == U" - ")
                addPause (out, Pause::comma);
            else if (first == U'.' || first == U'!' || first == U'?')
                addPause (out, Pause::stop);
            else
                for (auto& word : words (utf32ToUtf8 (piece)))
                    out.push_back (std::move (word));
        }
        while (! out.empty() && std::holds_alternative<PauseToken> (out.back()))
            out.pop_back();
        return out;
    }

    std::vector<WordToken> Normalizer::words (const std::string& piece) const
    {
        if (auto symbol = symbols().find (piece); symbol != symbols().end())
        {
            std::vector<WordToken> out;
            for (const auto& w : splitWords (symbol->second))
                out.push_back ({ w, piece, std::nullopt });
            return out;
        }
        if (hasDigit (piece))
        {
            std::vector<WordToken> out;
            if (auto said = numbers::say (piece))
            {
                for (const auto& w : splitWords (*said))
                    if (! w.empty())
                        out.push_back ({ w, piece, std::nullopt });
            }
            else
            {
                for (auto c : piece)
                    if ((c >= '0' && c <= '9') || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z'))
                        out.push_back ({ toLowerAscii (std::string (1, c)), std::string (1, c), std::nullopt });
            }
            return out;
        }
        const auto lower = toLowerAscii (piece);
        if (lexicon.contains (lower) && ! isInitialism (piece))
            return { { lower, piece, std::nullopt } };
        if (piece.find ('-') != std::string::npos || piece.find ('/') != std::string::npos)
        {
            std::vector<WordToken> out;
            std::string part;
            auto flush = [&] {
                if (! isBlank (part))
                    for (auto& w : words (part))
                        out.push_back (std::move (w));
                part.clear();
            };
            for (auto c : piece)
            {
                if (c == '-' || c == '/')
                    flush();
                else
                    part.push_back (c);
            }
            flush();
            return out;
        }
        if (isInitialism (piece))
        {
            std::vector<WordToken> out;
            for (auto c : piece)
                out.push_back ({ toLowerAscii (std::string (1, c)), std::string (1, c), std::nullopt });
            return out;
        }
        return { { trimChars (lower, "'"), piece, std::nullopt } };
    }

    bool Normalizer::isInitialism (const std::string& piece) const
    {
        if (piece.size() < 2 || piece.size() > 5)
            return false;
        for (auto c : piece)
            if (c < 'A' || c > 'Z')
                return false;
        if (piece.find_first_of ("AEIOUY") == std::string::npos)
            return true;
        return ! lexicon.contains (toLowerAscii (piece));
    }

    namespace numbers
    {
        namespace
        {
            const std::array<const char*, 20> ones { "zero", "one", "two", "three", "four", "five", "six", "seven", "eight", "nine", "ten",
                "eleven", "twelve", "thirteen", "fourteen", "fifteen", "sixteen", "seventeen", "eighteen", "nineteen" };
            const std::array<const char*, 10> tens { "", "", "twenty", "thirty", "forty", "fifty", "sixty", "seventy", "eighty", "ninety" };

            std::string digitWords (std::string_view digits)
            {
                std::string out;
                for (auto d : digits)
                {
                    if (! out.empty())
                        out += ' ';
                    out += ones[static_cast<std::size_t> (d - '0')];
                }
                return out;
            }

            /** "nineties", "eighties": the decade word for "90s". */
            std::string plural (const std::string& words)
            {
                auto parts = splitWords (words);
                auto& last = parts.back();
                if (! last.empty() && last.back() == 'y')
                    last = last.substr (0, last.size() - 1) + "ies";
                else
                    last += "s";
                std::string out;
                for (const auto& p : parts)
                    out += (out.empty() ? "" : " ") + p;
                return out;
            }

            bool isDigit (char c) { return c >= '0' && c <= '9'; }
        }

        std::string cardinal (long long n)
        {
            if (n < 20)
                return ones[static_cast<std::size_t> (n)];
            if (n < 100)
                return std::string (tens[static_cast<std::size_t> (n / 10)]) + (n % 10 != 0 ? std::string (" ") + ones[static_cast<std::size_t> (n % 10)] : "");
            if (n < 1000)
                return std::string (ones[static_cast<std::size_t> (n / 100)]) + " hundred" + (n % 100 != 0 ? " " + cardinal (n % 100) : "");
            if (n < 1'000'000)
                return cardinal (n / 1000) + " thousand" + (n % 1000 != 0 ? " " + cardinal (n % 1000) : "");
            if (n < 1'000'000'000)
                return cardinal (n / 1'000'000) + " million" + (n % 1'000'000 != 0 ? " " + cardinal (n % 1'000'000) : "");
            return cardinal (n / 1'000'000'000) + " billion" + (n % 1'000'000'000 != 0 ? " " + cardinal (n % 1'000'000'000) : "");
        }

        std::string year (int y)
        {
            const int hi = y / 100;
            const int lo = y % 100;
            if (y >= 2000 && y <= 2009)
                return cardinal (y);
            if (lo == 0)
                return cardinal (hi) + " hundred";
            if (lo < 10)
                return cardinal (hi) + " oh " + ones[static_cast<std::size_t> (lo)];
            return cardinal (hi) + " " + cardinal (lo);
        }

        std::string ordinal (long long n)
        {
            static const std::map<std::string, std::string> irregular {
                { "one", "first" }, { "two", "second" }, { "three", "third" }, { "five", "fifth" }, { "eight", "eighth" },
                { "nine", "ninth" }, { "twelve", "twelfth" },
            };
            auto words = splitWords (cardinal (n));
            auto& last = words.back();
            if (auto found = irregular.find (last); found != irregular.end())
                last = found->second;
            else if (last.back() == 'y')
                last = last.substr (0, last.size() - 1) + "ieth";
            else
                last += "th";
            std::string out;
            for (const auto& w : words)
                out += (out.empty() ? "" : " ") + w;
            return out;
        }

        std::optional<std::string> say (std::string_view text)
        {
            /* a time: (\d{1,2}):(\d{2}) */
            if (const auto colon = text.find (':'); colon != std::string_view::npos)
            {
                const auto h = text.substr (0, colon);
                const auto m = text.substr (colon + 1);
                const bool time = (h.size() == 1 || h.size() == 2) && m.size() == 2 && isDigit (h[0]) && isDigit (h.back()) && isDigit (m[0]) && isDigit (m[1]);
                if (time)
                {
                    const int minutes = (m[0] - '0') * 10 + (m[1] - '0');
                    auto words = cardinal (std::stoll (std::string (h)));
                    if (minutes == 0)
                        return words + " o'clock";
                    if (minutes < 10)
                        return words + " oh " + cardinal (minutes);
                    return words + " " + cardinal (minutes);
                }
            }

            /* the shape ([$£€]?)(\d[\d,]*)(?:\.(\d+))?(st|nd|rd|th|s|%)?, matched whole */
            std::size_t i = 0;
            std::string currency;
            for (std::string_view sign : { "$", "\xC2\xA3", "\xE2\x82\xAC" })
                if (text.substr (0, sign.size()) == sign)
                {
                    currency = std::string (sign);
                    i = sign.size();
                    break;
                }
            if (i >= text.size() || ! isDigit (text[i]))
                return std::nullopt;
            const auto digitsStart = i;
            while (i < text.size() && (isDigit (text[i]) || text[i] == ','))
                ++i;
            const auto digits = text.substr (digitsStart, i - digitsStart);
            std::string_view decimals;
            if (i + 1 < text.size() && text[i] == '.' && isDigit (text[i + 1]))
            {
                const auto start = ++i;
                while (i < text.size() && isDigit (text[i]))
                    ++i;
                decimals = text.substr (start, i - start);
            }
            const auto suffix = text.substr (i);
            if (! (suffix.empty() || suffix == "st" || suffix == "nd" || suffix == "rd" || suffix == "th" || suffix == "s" || suffix == "%"))
                return std::nullopt;

            std::string whole;
            for (auto c : digits)
                if (c != ',')
                    whole.push_back (c);
            if (whole.size() > 12)
                return digitWords (whole);
            const auto n = std::stoll (whole);
            std::string words;
            if (suffix == "st" || suffix == "nd" || suffix == "rd" || suffix == "th")
                words = ordinal (n);
            else if (! decimals.empty())
                words = cardinal (n) + " point " + digitWords (decimals);
            else if (currency.empty() && whole.size() == 4 && n >= 1100 && n <= 2099 && digits == whole)
                words = year (static_cast<int> (n));
            else if (currency.empty() && whole.size() == 3 && whole[1] == '0' && whole[0] != '0' && whole[2] != '0')
                words = std::string (ones[static_cast<std::size_t> (whole[0] - '0')]) + " oh " + ones[static_cast<std::size_t> (whole[2] - '0')];
            else
                words = cardinal (n);
            if (suffix == "s")
                words = plural (words);
            if (suffix == "%")
                words += " percent";
            if (currency == "$")
                words += n == 1 ? " dollar" : " dollars";
            else if (currency == "\xC2\xA3")
                words += n == 1 ? " pound" : " pounds";
            else if (currency == "\xE2\x82\xAC")
                words += n == 1 ? " euro" : " euros";
            return words;
        }
    }
}
