#include "voice/kitten/KittenLine.h"

#include "voice/kitten/Kitten.h"
#include "voice/kitten/Signal.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <map>
#include <numeric>
#include <set>

namespace rv
{
    namespace
    {
        namespace signal = kitten::signal;

        /* The settings of the prototype that sounded right (round 11) */
        constexpr double hop = 0.010;               // seconds per frame
        constexpr double encodeRate = 48000.0;      // the frame times the encoder works in, as the prototype's
        constexpr double silentShare = 0.02;        // a frame under this share of the loudest is silent
        constexpr double highPassHz = 300.0;        // the toy's words have little under 300 Hz
        constexpr double fill = 0.9;                // a line is spoken in this share of its slot
        constexpr double slowest = 0.6, fastest = 1.2;
        constexpr double pauseSeconds = 0.2;        // a comma where the flow leaves this much between words
        constexpr double legatoSeconds = 0.12;      // shorter rests between syllables are held through
        constexpr double maxStretch = 4.0;          // a vowel holds at most this many times its own length
        constexpr int closureEnergy = 1;            // a closure is a whisper of noise, as in the toy's "score"
        constexpr int burstBelow = 8;               // a stop's burst, in codes under the vowels
        constexpr std::array<int, 6> releaseBelow { 7, 8, 9, 10, 11, 12 };   // a final stop's burst and breath
        constexpr int tailSteps = 3;                // 10 ms steps the voice rings on into a rest
        constexpr double tailMinMs = 120.0;         // the shortest rest it rings on into
        constexpr double liftDb = 9.0;              // most a word is lifted towards the loudest of its line
        constexpr int headroom = 2;                 // codes every energy goes down, so the chip does not clip
        constexpr double wordGapSeconds = 0.03;     // least silence between words when an onset is squeezed
        constexpr int lostLead = 10;                // Kitten steps: an opening pause shorter than this, and Kitten lost its way
        constexpr int minBreath = 2;                // frames: the shortest breath Kitten takes before a line
        constexpr int maxBreath = 10;               // frames: the longest
        constexpr int periods[] { 41, 43, 45, 47, 49, 51, 53, 55, 58, 60, 63, 66, 70, 73, 76, 79, 83, 87, 90, 94, 99, 103, 107, 112, 118, 123, 129, 134, 140, 147, 153 };

        /** Python's round, which the prototype used: halves go to the even neighbour. */
        int pyRound (double x) { return static_cast<int> (std::nearbyint (x)); }

        /** [hz] times [shift], on the chip's own table of pitch periods. */
        double quantize (double hz, double shift = 1.0)
        {
            const double p = 8000.0 / (hz * shift);
            int best = periods[0];
            for (int q : periods)
                if (std::abs (q - p) < std::abs (best - p))
                    best = q;
            return 8000.0 / best;
        }

        double rmsOf (const std::vector<double>& x, std::size_t a, std::size_t b)
        {
            b = std::min (b, x.size());
            if (b <= a)
                return 0.0;
            double sum = 0.0;
            for (auto i = a; i < b; ++i)
                sum += x[i] * x[i];
            return std::sqrt (sum / static_cast<double> (b - a) + 1e-12);
        }

        /** A 10 ms frame of a line's speech for the chip, and what the phonemes say about it. */
        struct Fr
        {
            int energy = 0;
            bool voiced = false;
            double hz = 100.0;
            std::array<int, 10> k {};
            /** Part of a vowel: only these frames stretch (a held l turns spell into spill). */
            bool vowel = false;
            /** The burst and breath of a stop before a rest: they keep their own timing after the vowel. */
            bool tail = false;
            /** Its index in the line's speech, its energy as encoded and its pitch on the song's note before the chip's table. */
            int source = -1, was = 0;
            double target = 0.0, note = 0.0;
        };

        using Frames = std::vector<Fr>;

        int maxVoiced (const Frames& fr, int fallback)
        {
            int top = -1;
            for (const auto& f : fr)
                if (f.voiced)
                    top = std::max (top, f.energy);
            return top < 0 ? fallback : top;
        }

        Frames slice (const Frames& fr, int a, int b)
        {
            const int n = static_cast<int> (fr.size());
            a = std::clamp (a, 0, n);
            b = std::clamp (b, a, n);
            return { fr.begin() + a, fr.begin() + b };
        }

        /* ---------- voicing and pitch ---------- */

        struct Track
        {
            std::vector<double> rms, hz;
            std::vector<bool> voiced;
        };

        /** Voicing, pitch and loudness of 8 kHz speech in frames of [frame] samples, steadier than a plain autocorrelation. */
        Track track (const std::vector<double>& y, int frame)
        {
            const int len = static_cast<int> (y.size());
            const int n = (len + frame - 1) / frame;
            const auto lp = signal::filtfilt (signal::butter (4, signal::Band::lowPass, 1000.0, 0.0, 8000.0), y);
            Track t;
            t.rms.resize (static_cast<std::size_t> (n));
            for (int i = 0; i < n; ++i)
                t.rms[static_cast<std::size_t> (i)] = rmsOf (y, static_cast<std::size_t> (i * frame), static_cast<std::size_t> ((i + 1) * frame));
            const double peak = n > 0 ? *std::max_element (t.rms.begin(), t.rms.end()) : 0.0;
            std::vector<double> acPeak (static_cast<std::size_t> (n), 0.0), zcr (static_cast<std::size_t> (n), 0.0);
            std::vector<int> lags (static_cast<std::size_t> (n), 0);
            constexpr int lo = 40, hi = 160;
            for (int i = 0; i < n; ++i)
            {
                const int c = i * frame + frame / 2;
                const int s0 = std::max (0, c - 160), s1 = std::min (len, c + 160);
                if (s1 - s0 < 200)
                    continue;
                std::vector<double> s (lp.begin() + s0, lp.begin() + s1);
                const double mean = std::accumulate (s.begin(), s.end(), 0.0) / static_cast<double> (s.size());
                for (auto& v : s)
                    v -= mean;
                const int lagCount = std::min (static_cast<int> (s.size()), hi + 3);
                std::vector<double> ac (static_cast<std::size_t> (lagCount), 0.0);
                for (int l = 0; l < lagCount; ++l)
                    for (std::size_t j = 0; j + static_cast<std::size_t> (l) < s.size(); ++j)
                        ac[static_cast<std::size_t> (l)] += s[j] * s[j + static_cast<std::size_t> (l)];
                if (ac[0] <= 0.0)
                    continue;
                const double ac0 = ac[0];
                for (auto& v : ac)
                    v /= ac0;
                const auto argmax = [&ac] (int a, int b) { return static_cast<int> (std::max_element (ac.begin() + a, ac.begin() + b) - ac.begin()); };
                int lag = argmax (lo, hi);
                /* the shortest lag whose peak is nearly as strong: no octave-low pitch */
                for (int div : { 2, 3 })
                {
                    const int l2 = pyRound (lag / static_cast<double> (div));
                    if (l2 < lo)
                        continue;
                    const int w = argmax (l2 - 2, l2 + 3);
                    if (ac[static_cast<std::size_t> (w)] > 0.85 * ac[static_cast<std::size_t> (lag)])
                    {
                        lag = w;
                        break;
                    }
                }
                acPeak[static_cast<std::size_t> (i)] = ac[static_cast<std::size_t> (lag)];
                lags[static_cast<std::size_t> (i)] = lag;
                const int r0 = std::max (0, c - 100), r1 = std::min (len, c + 100);
                const auto sign = [] (double v) { return v > 0.0 ? 1.0 : v < 0.0 ? -1.0 : 0.0; };
                double changes = 0.0;
                for (int j = r0 + 1; j < r1; ++j)
                    changes += std::abs (sign (y[static_cast<std::size_t> (j)]) - sign (y[static_cast<std::size_t> (j - 1)]));
                zcr[static_cast<std::size_t> (i)] = r1 - r0 > 1 ? changes / (r1 - r0 - 1) / 2.0 : 0.0;
            }

            auto& voiced = t.voiced;
            voiced.assign (static_cast<std::size_t> (n), false);
            std::vector<bool> loud (static_cast<std::size_t> (n));
            for (std::size_t i = 0; i < loud.size(); ++i)
            {
                loud[i] = t.rms[i] > peak * 0.06;
                voiced[i] = loud[i] && ((acPeak[i] > 0.35 && zcr[i] < 0.45) || acPeak[i] > 0.6);
            }
            /* single unvoiced gaps inside voice filled, lone voiced frames dropped */
            for (int i = 1; i < n - 1; ++i)
            {
                const auto u = static_cast<std::size_t> (i);
                if (! voiced[u] && voiced[u - 1] && voiced[u + 1] && loud[u])
                    voiced[u] = true;
            }
            for (int i = 1; i < n - 1; ++i)
            {
                const auto u = static_cast<std::size_t> (i);
                if (voiced[u] && ! voiced[u - 1] && ! voiced[u + 1])
                    voiced[u] = false;
            }
            /* a voiced sound fading out (or in) stays voiced while it has no hiss in it */
            const auto spread = [&] (int i, int j) {
                const auto u = static_cast<std::size_t> (i), v = static_cast<std::size_t> (j);
                if (! voiced[u] && voiced[v] && t.rms[u] > peak * 0.02 && zcr[u] < 0.4 && acPeak[u] > 0.3)
                {
                    voiced[u] = true;
                    if (lags[u] == 0 || acPeak[u] < 0.2)
                        lags[u] = lags[v];
                }
            };
            for (int i = 1; i < n; ++i)
                spread (i, i - 1);
            for (int i = n - 2; i >= 0; --i)
                spread (i, i + 1);

            t.hz.assign (static_cast<std::size_t> (n), 0.0);
            std::vector<double> voicedHz;
            for (std::size_t i = 0; i < t.hz.size(); ++i)
                if (voiced[i])
                {
                    t.hz[i] = 8000.0 / std::max (lags[i], 1);
                    voicedHz.push_back (t.hz[i]);
                }
            if (! voicedHz.empty())
            {
                const double med = signal::median (voicedHz);
                for (std::size_t i = 0; i < t.hz.size(); ++i)
                    if (voiced[i])
                    {
                        while (t.hz[i] > med * 1.7)
                            t.hz[i] /= 2;
                        while (t.hz[i] < med / 1.7)
                            t.hz[i] *= 2;
                    }
                auto smooth = t.hz;
                for (int i = 0; i < n; ++i)
                    if (voiced[static_cast<std::size_t> (i)])
                    {
                        std::vector<double> w;
                        for (int j = std::max (0, i - 1); j < std::min (n, i + 2); ++j)
                            if (voiced[static_cast<std::size_t> (j)])
                                w.push_back (t.hz[static_cast<std::size_t> (j)]);
                        smooth[static_cast<std::size_t> (i)] = signal::median (w);
                    }
                t.hz = smooth;
            }
            return t;
        }

        /* ---------- encoding for the chip ---------- */

        struct Encoded
        {
            Frames frames;
            std::vector<double> hz;
            std::vector<bool> voiced;
        };

        /**
         * Kitten's 24 kHz speech as 10 ms frames for the chip. [expect] says per
         * frame what the phonemes have there: 'S' an unvoiced stop, 'U' an unvoiced
         * fricative, 'V' anything voiced, 0 nothing known. A t or an f stays
         * unvoiced however short; a short drop inside a voiced phoneme is no closure.
         */
        Encoded encode (const std::vector<float>& wav, const std::vector<char>& expect)
        {
            const std::vector<double> x (wav.begin(), wav.end());
            const auto y = signal::third (x);
            const auto filtered = signal::filtfilt (signal::butter (2, signal::Band::highPass, highPassHz, 0.0, 8000.0), y);
            auto t = track (y, static_cast<int> (std::lround (8000 * hop)));
            const int n = static_cast<int> (t.rms.size());
            if (n == 0)
                return {};
            const auto un = static_cast<std::size_t> (n);
            auto& rms = t.rms;
            auto& voiced = t.voiced;
            auto& hz = t.hz;
            const double peak = *std::max_element (rms.begin(), rms.end());

            /* hiss above 4 kHz (s, sh, f) is gone at 8 kHz, so it is measured in the 24 kHz speech */
            const auto high = signal::filtfilt (signal::butter (4, signal::Band::highPass, 3500.0, 0.0, kitten::rate), x);
            const auto m = static_cast<std::size_t> (std::lround (kitten::rate * hop));
            std::vector<double> hiss (un), full (un);
            for (std::size_t i = 0; i < un; ++i)
            {
                hiss[i] = rmsOf (high, i * m, (i + 1) * m);
                full[i] = rmsOf (x, i * m, (i + 1) * m);
            }
            const double loudest = *std::max_element (full.begin(), full.end());
            std::vector<bool> hissy (un);
            for (std::size_t i = 0; i < un; ++i)
                hissy[i] = hiss[i] > loudest * 0.04 && ! voiced[i];
            const auto ex = [&expect] (int i) { return i >= 0 && i < static_cast<int> (expect.size()) ? expect[static_cast<std::size_t> (i)] : char (0); };

            std::vector<int> gaps;
            for (int i = 0; i < n; ++i)
                if (! voiced[static_cast<std::size_t> (i)] && ! hissy[static_cast<std::size_t> (i)])
                    gaps.push_back (i);
            for (int i : gaps)
            {
                if (ex (i) == 'S' || ex (i) == 'U')
                    continue;
                std::vector<int> before, after;
                for (int j = std::max (0, i - 3); j < i; ++j)
                    if (voiced[static_cast<std::size_t> (j)])
                        before.push_back (j);
                for (int j = i + 1; j < std::min (n, i + 4); ++j)
                    if (voiced[static_cast<std::size_t> (j)])
                        after.push_back (j);
                const bool inside = ex (i - 1) == 'V' && ex (i) == 'V' && ex (i + 1) == 'V';
                if ((! before.empty() && ! after.empty()) || (inside && (! before.empty() || ! after.empty())))
                {
                    voiced[static_cast<std::size_t> (i)] = true;
                    hz[static_cast<std::size_t> (i)] = hz[static_cast<std::size_t> (! before.empty() ? before.back() : after.front())];
                }
            }
            /* a one-frame drop inside voiced phonemes (l into i) is no closure; left silent it sounds like a d */
            for (std::size_t i = 1; i + 1 < un; ++i)
                if (ex (static_cast<int> (i) - 1) == 'V' && ex (static_cast<int> (i)) == 'V' && ex (static_cast<int> (i) + 1) == 'V'
                    && voiced[i - 1] && voiced[i + 1] && ! voiced[i])
                {
                    voiced[i] = true;
                    hz[i] = hz[i - 1];
                    rms[i] = std::max (rms[i], std::min (rms[i - 1], rms[i + 1]));
                }

            const double frame = encodeRate * hop;
            std::vector<chip::Span> spans;
            for (std::size_t i = 0; i < un; ++i)
            {
                const bool weak = ! voiced[i] && ! hissy[i] && rms[i] < peak * 0.06 && ex (static_cast<int> (i)) != 'U';
                const bool silent = (rms[i] < peak * silentShare && ! hissy[i]) || weak;
                chip::Span s;
                s.start = static_cast<double> (i) * frame;
                s.end = static_cast<double> (i + 1) * frame;
                s.at = (s.start + s.end) / 2;
                s.width = encodeRate * 0.030;
                s.voiced = voiced[i] && ! silent;
                s.hz = voiced[i] ? quantize (hz[i]) : 100.0;
                s.silent = silent;
                spans.push_back (s);
            }
            std::vector<float> speech (filtered.size());
            std::transform (filtered.begin(), filtered.end(), speech.begin(), [] (double v) { return static_cast<float> (v); });
            const auto encoded = chip::encode (speech, chip::rate / encodeRate, spans, chip::Tables::tms5100());

            Encoded out;
            for (const auto& c : encoded)
            {
                Fr f;
                f.energy = c.energy;
                f.voiced = c.voiced;
                f.hz = c.hz;
                f.k = c.k;
                out.frames.push_back (f);
            }
            /* hiss as loud as the toy's (5 to 8 codes under the vowels); any other noise only ever softer */
            const int top = maxVoiced (out.frames, 14);
            for (std::size_t i = 0; i < out.frames.size(); ++i)
            {
                auto& f = out.frames[i];
                if (f.voiced || f.energy <= 0)
                    continue;
                f.energy = hissy[i] ? std::clamp (f.energy, std::max (1, top - 8), std::max (1, top - 5)) : std::min (f.energy, std::max (1, top - 7));
            }
            out.hz = hz;
            out.voiced = voiced;
            return out;
        }

        /** The frames that have sound. */
        std::vector<int> sounding (const Frames& fr)
        {
            std::vector<int> on;
            for (std::size_t i = 0; i < fr.size(); ++i)
                if (fr[i].energy > 0)
                    on.push_back (static_cast<int> (i));
            return on;
        }

        /* ---------- what Kitten says ---------- */

        /** One input token of Kitten: its symbol, the word of the line and the phone it stands for (-1 for punctuation). */
        struct Token
        {
            char32_t symbol = U'$';
            std::int64_t id = 0;
            int word = -1;
            int phone = -1;
        };

        struct Spoken
        {
            std::vector<float> wav;
            std::vector<Token> tokens;
            /** Where every token starts, in frames, by Kitten's own durations. */
            std::vector<double> start;
        };

        bool isStressMark (char32_t c) { return c == U'ˈ' || c == U'ˌ'; }
        bool isLengthMark (char32_t c) { return c == U'ː' || c == U'ˑ'; }

        bool isVowelSymbol (char32_t c) { return std::u32string_view (U"aeiouyɑɐɒæɔəɘɚɛɜɝɞɨɪʊʌɯɤøœɵɶʉ").find (c) != std::u32string_view::npos; }

        /**
         * A phoneme in the IPA of eSpeak NG's American English, which Kitten was
         * trained on. The stress mark goes right before the vowel, and only the
         * first stressed vowel of a word gets one, as eSpeak marks short words.
         */
        std::u32string ipa (const TimedPhone& p, bool firstStress)
        {
            const std::u32string mark = isVowel (p.ph) && p.stressed && firstStress ? U"ˈ" : U"";
            switch (p.ph)
            {
                case Ph::AA: return mark + U"ɑː";
                case Ph::AE: return mark + U"æ";
                case Ph::AH: return p.stressed ? mark + U"ʌ" : U"ə";
                case Ph::AO: return mark + U"ɔː";
                case Ph::AW: return mark + U"aʊ";
                case Ph::AY: return mark + U"aɪ";
                case Ph::EH: return mark + U"ɛ";
                case Ph::ER: return p.stressed ? mark + U"ɜː" : U"ɚ";
                case Ph::EY: return mark + U"eɪ";
                case Ph::IH: return mark + U"ɪ";
                case Ph::IY: return p.stressed ? mark + U"iː" : U"i";
                case Ph::OW: return mark + U"oʊ";
                case Ph::OY: return mark + U"ɔɪ";
                case Ph::UH: return mark + U"ʊ";
                case Ph::UW: return mark + U"uː";
                case Ph::B: return U"b";
                case Ph::CH: return U"tʃ";
                case Ph::D: return U"d";
                case Ph::DH: return U"ð";
                case Ph::F: return U"f";
                case Ph::G: return U"ɡ";
                case Ph::HH: return U"h";
                case Ph::JH: return U"dʒ";
                case Ph::K: return U"k";
                case Ph::L: return U"l";
                case Ph::M: return U"m";
                case Ph::N: return U"n";
                case Ph::NG: return U"ŋ";
                case Ph::P: return U"p";
                case Ph::R: return U"ɹ";
                case Ph::S: return U"s";
                case Ph::SH: return U"ʃ";
                case Ph::T: return U"t";
                case Ph::TH: return U"θ";
                case Ph::V: return U"v";
                case Ph::W: return U"w";
                case Ph::Y: return U"j";
                case Ph::Z: return U"z";
                case Ph::ZH: return U"ʒ";
            }
            return {};
        }

        /** A line: its words, each the indices of its phones. */
        using Words = std::vector<std::vector<std::size_t>>;

        /** One symbol of a word for Kitten, and the phone it belongs to. */
        struct Symbol
        {
            char32_t c;
            std::size_t phone;
        };

        /**
         * Short function words as eSpeak NG says them on their own, which is how
         * the voice was tuned: the plugin's dictionary has them unstressed and
         * reduced ("my" as maɪ, "up" as əp), and Kitten swallows those.
         */
        const std::map<std::u32string, std::u32string>& functionWords()
        {
            static const std::map<std::u32string, std::u32string> table {
                { U"ə", U"ɐ" }, { U"ənd", U"ænd" }, { U"nɔːɹ", U"nˈɔːɹ" }, { U"soʊ", U"sˈoʊ" }, { U"jɛt", U"jˈɛt" }, { U"ðæn", U"ðɐn" },
                { U"ðæt", U"ðˈæt" }, { U"əv", U"ʌv" }, { U"ɪn", U"ˈɪn" }, { U"ɑːn", U"ˈɔn" }, { U"baɪ", U"bˈaɪ" }, { U"fɹəm", U"fɹʌm" },
                { U"əp", U"ˈʌp" }, { U"aʊt", U"ˈaʊt" }, { U"ɔːf", U"ˈɔf" }, { U"aɪ", U"ˈaɪ" }, { U"mi", U"mˈiː" }, { U"maɪ", U"mˈaɪ" },
                { U"jɔːɹ", U"jʊɹ" }, { U"hi", U"hiː" }, { U"hɪz", U"hˈɪz" }, { U"ʃi", U"ʃiː" }, { U"hɚ", U"hɜː" },
                { U"wi", U"wiː" }, { U"əs", U"ʌs" }, { U"aʊɹ", U"aʊɚ" }, { U"ðɛm", U"ðɛm" }, { U"ðɪs", U"ðˈɪs" }, { U"ðiz", U"ðˈiːz" },
                { U"ðoʊz", U"ðˈoʊz" }, { U"huː", U"hˈuː" }, { U"huːm", U"hˈuːm" }, { U"huːz", U"huːz" }, { U"wɪtʃ", U"wˈɪtʃ" }, { U"wət", U"wʌt" },
                { U"wɑːz", U"wʌz" }, { U"wɚ", U"wɜː" }, { U"bi", U"bˈiː" }, { U"duː", U"dˈuː" }, { U"dəz", U"dˈʌz" },
                { U"dɪd", U"dˈɪd" }, { U"hæv", U"hˈæv" }, { U"hæz", U"hˈæz" }, { U"kæn", U"kˈæn" }, { U"kʊd", U"kˈʊd" },
                { U"wɪl", U"wˈɪl" }, { U"wʊd", U"wˈʊd" }, { U"ʃæl", U"ʃˈæl" }, { U"ʃʊd", U"ʃˈʊd" }, { U"meɪ", U"mˈeɪ" }, { U"maɪt", U"mˈaɪt" },
                { U"məst", U"mˈʌst" }, { U"wiɹ", U"wɪɹ" }, { U"doʊnt", U"dˈoʊnt" }, { U"kænt", U"kˈænt" }, { U"woʊnt", U"wˈoʊnt" }, { U"eɪnt", U"ˈeɪnt" },
            };
            return table;
        }

        /** A word's symbols for Kitten, each with its phone. */
        std::vector<Symbol> wordSymbols (const TimedPhones& phones, const std::vector<std::size_t>& word)
        {
            std::vector<Symbol> out;
            bool stressSeen = false;
            for (const auto i : word)
            {
                const auto& p = phones[i];
                for (const auto c : ipa (p, ! stressSeen))
                    out.push_back ({ c, i });
                stressSeen = stressSeen || (isVowel (p.ph) && p.stressed);
            }
            std::u32string spelled;
            for (const auto& s : out)
                spelled += s.c;
            const bool oneSyllable = std::all_of (word.begin(), word.end(), [&] (std::size_t i) { return phones[i].syllable == phones[word.front()].syllable; });
            if (const auto found = functionWords().find (spelled); oneSyllable && found != functionWords().end())
            {
                /* the vowel and its marks belong to the vowel phone, what comes before to the first phone, after to the last */
                const auto vowel = std::find_if (word.begin(), word.end(), [&] (std::size_t i) { return phones[i].vowel; });
                const auto vowelPhone = vowel != word.end() ? *vowel : word.front();
                const auto& said = found->second;
                std::size_t first = said.size(), last = 0;
                for (std::size_t i = 0; i < said.size(); ++i)
                {
                    if (isVowelSymbol (said[i]) || isStressMark (said[i]))
                        first = std::min (first, i);
                    if (isVowelSymbol (said[i]) || isLengthMark (said[i]))
                        last = i;
                }
                out.clear();
                for (std::size_t i = 0; i < said.size(); ++i)
                    out.push_back ({ said[i], i >= first && i <= last ? vowelPhone : (i < first ? word.front() : word.back()) });
            }
            /* an unstressed r-vowel gets its r, unless a consonant follows: "correct" as kɚɹˈɛkt, "never" as nˈɛvɚɹ */
            std::vector<Symbol> linked;
            for (std::size_t i = 0; i < out.size(); ++i)
            {
                linked.push_back (out[i]);
                const char32_t next = i + 1 < out.size() ? out[i + 1].c : U'\0';
                if (out[i].c == U'ɚ' && (next == U'\0' || isVowelSymbol (next) || isStressMark (next)))
                    linked.push_back ({ U'ɹ', out[i].phone });
            }
            /* a t between a vowel (or r) and an unstressed vowel is a flap, as in American English: "letter" as lˈɛɾɚɹ */
            for (std::size_t i = 1; i + 1 < linked.size(); ++i)
            {
                const auto before = linked[i - 1].c;
                if (linked[i].c == U't' && (isVowelSymbol (before) || isLengthMark (before) || before == U'ɹ') && isVowelSymbol (linked[i + 1].c))
                    linked[i].c = U'ɾ';
            }
            return linked;
        }

        /** Kitten speaks the line's words at [speed], with a comma after the words in [pauses]. */
        /**
         * Kitten's speech of a line. On a line of a word or two Kitten can lose its way: the opening pause shrinks
         * to nothing and it babbles. Such a line is said again [padded] with a space before it and a second full
         * stop after it, which keeps Kitten on track; every other line is said exactly as the prototype said it.
         */
        Spoken speakLine (const TimedPhones& phones, const Words& words, const std::set<int>& pauses, float speed, int speaker, bool padded = false)
        {
            Spoken out;
            const auto add = [&out] (char32_t symbol, int word, int phone) {
                const int id = kitten::token (symbol);
                if (id >= 0)
                    out.tokens.push_back ({ symbol, id, word, phone });
            };
            add (U'$', -1, -1);
            int textLength = 1;
            if (padded)
            {
                add (U' ', -1, -1);
                textLength += 3;
            }
            for (std::size_t k = 0; k < words.size(); ++k)
            {
                if (k > 0)
                {
                    if (pauses.contains (static_cast<int> (k) - 1))
                        add (U',', -1, -1);
                    add (U' ', -1, -1);
                    textLength += pauses.contains (static_cast<int> (k) - 1) ? 2 : 1;
                }
                const auto symbols = wordSymbols (phones, words[k]);
                textLength += static_cast<int> (symbols.size());
                for (const auto& symbol : symbols)
                    add (symbol.c, static_cast<int> (k), static_cast<int> (symbol.phone));
            }
            add (U'.', -1, -1);
            if (padded)
            {
                add (U' ', -1, -1);
                add (U'.', -1, -1);
            }
            add (U'…', -1, -1);
            add (U'$', -1, -1);

            std::vector<std::int64_t> ids;
            for (const auto& t : out.tokens)
                ids.push_back (t.id);
            auto speech = kitten::speak (ids, speaker, textLength, speed);
            if (speech.samples.empty() || speech.steps.size() != out.tokens.size())
                return {};
            if (! padded && speech.steps.front() < lostLead)
                return speakLine (phones, words, pauses, speed, speaker, true);
            out.wav = std::move (speech.samples);
            const double unit = static_cast<double> (kitten::step) / kitten::rate;
            double at = 0.0;
            for (const int s : speech.steps)
            {
                out.start.push_back (at);
                at += s * unit / hop;
            }
            return out;
        }

        /**
         * Where a line's sound starts, given the first frame the encoder [heard]. The encoder hears at 8 kHz and
         * misses a soft s, which is nearly all above 4 kHz: hiss in the full band just before that frame, at most a
         * closure apart (the p of spell), is where the line starts.
         */
        int firstSound (const std::vector<float>& wav, int heard)
        {
            const auto m = static_cast<std::size_t> (std::lround (kitten::rate * hop));
            const std::vector<double> x (wav.begin(), wav.end());
            const auto high = signal::filtfilt (signal::butter (4, signal::Band::highPass, 3500.0, 0.0, kitten::rate), x);
            const auto frames = static_cast<int> (x.size() / m);
            std::vector<double> hiss (static_cast<std::size_t> (frames)), full (hiss.size());
            for (std::size_t i = 0; i < hiss.size(); ++i)
            {
                hiss[i] = rmsOf (high, i * m, (i + 1) * m);
                full[i] = rmsOf (x, i * m, (i + 1) * m);
            }
            if (full.empty())
                return heard;
            const double loudest = *std::max_element (full.begin(), full.end());
            const auto hissy = [&] (int f) { return f >= 0 && hiss[static_cast<std::size_t> (f)] > loudest * 0.008 && hiss[static_cast<std::size_t> (f)] > full[static_cast<std::size_t> (f)] * 0.5; };
            int f = std::min (heard, frames) - 1;
            for (int gap = 0; f >= 0 && ! hissy (f) && gap < 10; ++gap)
                --f;
            if (! hissy (f))
                return heard;
            int first = f;
            /* a frame's dip inside the hiss does not end it */
            while (hissy (f) || hissy (f - 1))
            {
                if (hissy (f))
                    first = f;
                --f;
            }
            return first;
        }

        /** How long Kitten's speech has sound, in seconds. */
        double spokenSeconds (const std::vector<float>& wav)
        {
            const auto on = sounding (encode (wav, {}).frames);
            return on.empty() ? 0.0 : (on.back() + 1 - on.front()) * hop;
        }

        /** Per frame, what the phonemes have there ('S', 'U', 'V' as for encode), with Kitten's token times moved by [shift]. */
        std::vector<char> expected (const Spoken& s, double shift, int n)
        {
            std::vector<char> e (static_cast<std::size_t> (n), 0);
            const auto& t = s.tokens;
            for (std::size_t i = 0; i + 1 < t.size(); ++i)
            {
                if (t[i].word < 0)
                    continue;
                auto c = t[i].symbol;
                if (isStressMark (c))
                    c = t[i + 1].symbol;
                else if (isLengthMark (c) && i > 0)
                    c = t[i - 1].symbol;
                const char kind = std::u32string_view (U"ptk").find (c) != std::u32string_view::npos ? 'S'
                                : std::u32string_view (U"fθsʃhçx").find (c) != std::u32string_view::npos ? 'U' : 'V';
                for (int f = pyRound (s.start[i] + shift); f < pyRound (s.start[i + 1] + shift); ++f)
                    if (f >= 0 && f < n)
                        e[static_cast<std::size_t> (f)] = kind;
            }
            return e;
        }

        /**
         * Spoken lines get softer towards their end, a rap does not: every word of
         * the speech is lifted towards the loudest word of its line (at most
         * [liftDb]), measured where the chip will hear it, before encoding.
         */
        std::vector<float> levelSource (const std::vector<float>& wav, const Spoken& s, double shift, int wordCount)
        {
            const auto m = static_cast<int> (std::lround (kitten::rate * hop));
            const int n = static_cast<int> (wav.size());
            const std::vector<double> x (wav.begin(), wav.end());
            const auto low = signal::filtfilt (signal::butter (4, signal::Band::bandPass, highPassHz, 2000.0, kitten::rate), x);
            const int window = 3 * m;
            std::vector<std::pair<int, int>> spans;
            std::vector<double> peaks;
            for (int k = 0; k < wordCount; ++k)
            {
                int first = -1, last = -1;
                for (std::size_t i = 0; i < s.tokens.size(); ++i)
                    if (s.tokens[i].word == k)
                    {
                        if (first < 0)
                            first = static_cast<int> (i);
                        last = static_cast<int> (i);
                    }
                if (first < 0 || last + 1 >= static_cast<int> (s.start.size()))
                    continue;
                const int a = static_cast<int> (std::max (0.0, (s.start[static_cast<std::size_t> (first)] + shift) * m));
                const int b = static_cast<int> (std::min (static_cast<double> (n), (s.start[static_cast<std::size_t> (last + 1)] + shift) * m));
                if (b - a < window)
                    continue;
                double peak = 0.0;
                for (int i = a; i < std::max (a + 1, b - window); i += m)
                    peak = std::max (peak, rmsOf (low, static_cast<std::size_t> (i), static_cast<std::size_t> (i + window)));
                spans.emplace_back (a, b);
                peaks.push_back (peak);
            }
            if (peaks.empty())
                return wav;
            const double top = *std::max_element (peaks.begin(), peaks.end());
            std::vector<double> xs, gs;
            for (std::size_t w = 0; w < spans.size(); ++w)
            {
                const double g = std::min (std::pow (10.0, liftDb / 20.0), top / peaks[w]);
                xs.push_back (spans[w].first);
                xs.push_back (spans[w].second);
                gs.push_back (g);
                gs.push_back (g);
            }
            std::vector<double> gain (static_cast<std::size_t> (n));
            for (int i = 0; i < n; ++i)
                gain[static_cast<std::size_t> (i)] = signal::interp (i, xs, gs);
            /* a 20 ms glide between the words' gains */
            const int k = 2 * m, half = m;
            std::vector<float> out (static_cast<std::size_t> (n));
            for (int i = 0; i < n; ++i)
            {
                double sum = 0.0;
                for (int j = i - half; j < i - half + k; ++j)
                    sum += gain[static_cast<std::size_t> (std::clamp (j, 0, n - 1))];
                out[static_cast<std::size_t> (i)] = static_cast<float> (static_cast<double> (wav[static_cast<std::size_t> (i)]) * (sum / k));
            }
            return out;
        }

        /** A p, t or k that the speech ran through on voice gets a closure and a release. */
        void addStops (Frames& fr, const Spoken& s, double shift)
        {
            const int n = static_cast<int> (fr.size());
            const int top = maxVoiced (fr, 0);
            std::vector<int> bursts;
            for (int j = 0; j < n; ++j)
                if (! fr[static_cast<std::size_t> (j)].voiced && fr[static_cast<std::size_t> (j)].energy > 0)
                    bursts.push_back (j);
            const auto original = fr;
            for (std::size_t i = 0; i + 1 < s.tokens.size(); ++i)
            {
                const auto c = s.tokens[i].symbol;
                if (s.tokens[i].word < 0 || (c != U'p' && c != U't' && c != U'k'))
                    continue;
                const int a = pyRound (s.start[i] + shift), b = pyRound (s.start[i + 1] + shift);
                std::vector<int> region;
                for (int j = a - 1; j < b + 1; ++j)
                    if (j >= 0 && j < n)
                        region.push_back (j);
                if (region.empty())
                    continue;
                std::vector<int> noisy;
                for (int j : region)
                    if (! fr[static_cast<std::size_t> (j)].voiced && fr[static_cast<std::size_t> (j)].energy > 0)
                        noisy.push_back (j);
                if (! noisy.empty())
                {
                    /* a release is there: the voice stops before it (a t sung through sounds like a d), in the stop's own time only */
                    const auto k = fr[static_cast<std::size_t> (noisy[0])].k;
                    for (int j = std::max ({ 0, a, noisy[0] - 2 }); j < noisy[0]; ++j)
                    {
                        auto& f = fr[static_cast<std::size_t> (j)];
                        if (f.voiced && f.energy > 0)
                        {
                            f.energy = closureEnergy;
                            f.voiced = false;
                            f.k = k;
                        }
                    }
                    continue;
                }
                /* no release anywhere: keep any closure the speech has, 20 ms at least, then a burst */
                std::vector<int> closure, silent;
                for (int j : region)
                    if (fr[static_cast<std::size_t> (j)].energy == 0)
                        silent.push_back (j);
                if (! silent.empty())
                    for (int j = silent.front(); j <= std::max (silent.back(), silent.front() + 1); ++j)
                        closure.push_back (j);
                else
                    closure = { std::max (a, b - 3), std::max (a, b - 3) + 1 };
                const int release = closure.back() + 1;
                if (release >= n || closure.front() < 0)
                    continue;
                std::array<int, 10> k = fr[static_cast<std::size_t> (release)].k;
                if (! bursts.empty())
                {
                    int nearest = bursts.front();
                    for (int j : bursts)
                        if (std::abs (j - release) < std::abs (nearest - release))
                            nearest = j;
                    k = original[static_cast<std::size_t> (nearest)].k;
                }
                for (int j : closure)
                {
                    auto& f = fr[static_cast<std::size_t> (j)];
                    f.energy = closureEnergy;
                    f.voiced = false;
                    f.k = k;
                }
                auto& r = fr[static_cast<std::size_t> (release)];
                r.energy = std::max (1, top - burstBelow);
                r.voiced = false;
                r.k = k;
            }
        }

        /**
         * A stop before a pause: a closure, then a burst whose breath dies away over
         * 60 ms, instead of the single 10 ms noise frame the speech leaves (which
         * sounds like a click). Nothing if [v, end) has no room for it.
         */
        void release (Frames& fr, int v, int end, int top, const std::array<int, 10>& fallback)
        {
            const int n = static_cast<int> (fr.size());
            end = std::min (end, n);
            int burst = -1;
            for (int i = v; i < end && burst < 0; ++i)
                if (! fr[static_cast<std::size_t> (i)].voiced && fr[static_cast<std::size_t> (i)].energy > 0)
                    burst = i;
            const int closure = std::clamp (burst >= 0 ? burst - v : 3, 3, 5);
            if (end - v < closure + 4)
                return;
            const auto k = burst >= 0 ? fr[static_cast<std::size_t> (burst)].k : fallback;
            for (int j = std::max (0, v); j < end; ++j)
            {
                const int r = j - v - closure;
                const int e = r >= 0 && r < static_cast<int> (releaseBelow.size()) ? std::max (1, top - releaseBelow[static_cast<std::size_t> (r)])
                                                                                    : (r < 0 ? closureEnergy : 0);
                auto& f = fr[static_cast<std::size_t> (j)];
                f.voiced = false;
                f.energy = e;
                if (e > 0)
                    f.k = k;
                f.tail = true;
            }
        }

        /** Frame lengths for one syllable in [target] samples: a long vowel holds, silences give way first, consonants keep their length longest. */
        std::vector<double> fit (const Frames& seg, double target, double frame)
        {
            std::vector<double> lens (seg.size(), frame);
            const int top = maxVoiced (seg, 0);
            std::vector<bool> core (seg.size()), quiet (seg.size());
            for (std::size_t i = 0; i < seg.size(); ++i)
                core[i] = seg[i].voiced && seg[i].energy >= top - 3;
            if (std::find (core.begin(), core.end(), true) == core.end())
                std::fill (core.begin(), core.end(), true);
            for (std::size_t i = 0; i < seg.size(); ++i)
                quiet[i] = seg[i].energy == 0 && ! core[i];
            double extra = target - std::accumulate (lens.begin(), lens.end(), 0.0);
            if (extra >= 0)
            {
                const auto count = static_cast<double> (std::count (core.begin(), core.end(), true));
                for (std::size_t i = 0; i < seg.size(); ++i)
                    if (core[i])
                        lens[i] += extra / count;
                return lens;
            }
            for (const auto& [group, keep] : { std::pair { &quiet, 0.3 }, std::pair { &core, 0.35 } })
            {
                if (extra >= 0 || std::none_of (group->begin(), group->end(), [] (bool b) { return b; }))
                    continue;
                double room = 0.0;
                for (std::size_t i = 0; i < seg.size(); ++i)
                    if ((*group)[i])
                        room += lens[i] * (1 - keep);
                const double take = std::min (room, -extra);
                for (std::size_t i = 0; i < seg.size(); ++i)
                    if ((*group)[i])
                        lens[i] -= lens[i] * (1 - keep) * take / room;
                extra += take;
            }
            if (extra < 0)
            {
                const double sum = std::accumulate (lens.begin(), lens.end(), 0.0);
                for (auto& l : lens)
                    l *= target / sum;
            }
            return lens;
        }

        /** Frame lengths for a vowel and its coda in [target] samples: the vowel holds, at most [maxStretch] times. */
        std::vector<double> place (const Frames& seg, double target, double frame)
        {
            std::vector<double> lens (seg.size(), frame);
            if (seg.empty())
                return lens;
            const int top = maxVoiced (seg, 0);
            std::vector<bool> core (seg.size()), vowelCore (seg.size());
            for (std::size_t i = 0; i < seg.size(); ++i)
            {
                core[i] = seg[i].voiced && seg[i].energy >= top - 4;
                vowelCore[i] = core[i] && seg[i].vowel;
            }
            if (std::find (vowelCore.begin(), vowelCore.end(), true) != vowelCore.end())
                core = vowelCore;
            if (std::find (core.begin(), core.end(), true) == core.end())
                core[0] = true;
            const double extra = target - std::accumulate (lens.begin(), lens.end(), 0.0);
            if (extra < 0)
                return fit (seg, target, frame);
            double coreLength = 0.0;
            for (std::size_t i = 0; i < seg.size(); ++i)
                if (core[i])
                    coreLength += lens[i];
            const auto count = static_cast<double> (std::count (core.begin(), core.end(), true));
            const double add = std::min (extra, coreLength * (maxStretch - 1)) / count;
            for (std::size_t i = 0; i < seg.size(); ++i)
                if (core[i])
                    lens[i] += add;
            return lens;
        }

        kitten::Placed placed (double start, double end, const Fr& f, int line)
        {
            kitten::Placed p;
            p.start = start;
            p.end = end;
            p.energy = f.energy;
            p.k = f.k;
            p.voiced = f.voiced;
            p.hz = f.hz;
            p.line = line;
            p.source = f.source;
            p.was = f.was;
            p.target = f.target;
            p.note = f.note;
            p.vowel = f.vowel;
            return p;
        }

        kitten::Placed rest (double start, double end)
        {
            kitten::Placed r;
            r.start = start;
            r.end = end;
            return r;
        }

        /** The song's frames, placed on the beat line by line. */
        class Toy
        {
        public:
            Toy (const TimedPhones& p, double r, int s) : phones (p), rate (r), frame (r * hop), speaker (s)
            {
                auto first = phones.front().start;
                for (const auto& ph : phones)
                    first = std::min (first, ph.start);
                origin = first - static_cast<std::int64_t> (std::lround (0.05 * rate));
            }

            /** Speaks one line of the song onto the beat. */
            void line (const Words& words);

            /** All frames, a little under full scale, with soft edges around the rests. */
            std::vector<kitten::Placed> finish();

            std::int64_t origin = 0;
            /** Every line's speech, levelled, in the order the lines came. */
            std::vector<kitten::LineSpeech> speeches;

        private:
            struct Syllable
            {
                int word;
                std::size_t from, to;
                std::vector<std::size_t> vowels;
            };

            double at (std::int64_t songFrame) const { return static_cast<double> (songFrame - origin); }
            void hold (const std::vector<Syllable>& syllables);

            const TimedPhones& phones;
            double rate, frame;
            int speaker;
            std::vector<kitten::Placed> all;
            /** Where the last syllable ended: a line's first onset gives way to the previous line's end. */
            double previous = -1e18;
        };

        void Toy::line (const Words& words)
        {
            const int wordCount = static_cast<int> (words.size());
            std::set<int> pauses;
            for (int k = 0; k + 1 < wordCount; ++k)
            {
                std::int64_t end = std::numeric_limits<std::int64_t>::min(), next = std::numeric_limits<std::int64_t>::max();
                for (auto i : words[static_cast<std::size_t> (k)])
                    end = std::max (end, phones[i].end);
                for (auto i : words[static_cast<std::size_t> (k + 1)])
                    next = std::min (next, phones[i].start);
                if (static_cast<double> (next - end) >= pauseSeconds * rate)
                    pauses.insert (k);
            }

            /* the speed that fills the line's slot, from how long Kitten takes at its own speed */
            std::int64_t lo = std::numeric_limits<std::int64_t>::max(), hi = std::numeric_limits<std::int64_t>::min();
            for (const auto& w : words)
                for (auto i : w)
                {
                    lo = std::min (lo, phones[i].start);
                    hi = std::max (hi, phones[i].end);
                }
            const auto probe = speakLine (phones, words, pauses, 1.0f, speaker);
            if (probe.wav.empty())
                return;
            const double slot = static_cast<double> (hi - lo) / rate;
            const double speed = std::clamp (spokenSeconds (probe.wav) / (slot * fill), slowest, fastest);
            const auto speech = speakLine (phones, words, pauses, static_cast<float> (speed), speaker);
            if (speech.wav.empty())
                return;

            double p0 = 0.0;
            for (std::size_t i = 0; i < speech.tokens.size(); ++i)
                if (speech.tokens[i].word >= 0)
                {
                    p0 = speech.start[i];
                    break;
                }
            const auto plain = encode (speech.wav, {});
            const auto plainOn = sounding (plain.frames);
            if (plainOn.empty())
                return;
            /* before a line that starts on a vowel, an m, an l or a w, Kitten may breathe in: unvoiced sound
               before its voice is that breath, not the line; a single unvoiced frame is the voice's own attack */
            const auto firstManner = manner (phones[words.front().front()].ph);
            const bool voiceFirst = firstManner == Manner::vowel || firstManner == Manner::nasal || firstManner == Manner::liquid || firstManner == Manner::glide;
            int heard = plainOn.front();
            if (voiceFirst)
                for (int f = heard; f < std::min (heard + maxBreath, static_cast<int> (plain.frames.size())); ++f)
                    if (plain.frames[static_cast<std::size_t> (f)].voiced)
                    {
                        if (f - heard >= minBreath)
                            heard = f;
                        break;
                    }
            /* the encoder hears at 8 kHz and misses a soft s, which is nearly all above 4 kHz: where the full band
               has sound well before it, the line starts there */
            const bool hissFirst = firstManner == Manner::fricative || firstManner == Manner::affricate;
            const int hissStart = hissFirst ? firstSound (speech.wav, heard) : heard;
            const bool soft = hissStart + 3 <= heard;
            const int start = soft ? hissStart : heard;
            /* Kitten's sound runs a constant 50-100 ms ahead of its token times */
            const double shift = start - p0;
            const auto expect = expected (speech, shift, static_cast<int> (plain.frames.size()));
            const auto leveled = levelSource (speech.wav, speech, shift, wordCount);
            auto encoded = encode (leveled, expect);
            auto& fr = encoded.frames;
            if (fr.empty())
                return;
            for (std::size_t i = 0; i < fr.size(); ++i)
            {
                if (static_cast<int> (i) < heard && voiceFirst)
                    fr[i].energy = 0;
                fr[i].source = static_cast<int> (i);
                fr[i].was = fr[i].energy;
            }
            speeches.push_back ({ leveled, encoded.voiced, encoded.hz });
            const int lineIndex = static_cast<int> (speeches.size()) - 1;
            addStops (fr, speech, shift);
            int n = static_cast<int> (fr.size());
            /* which frames are the vowel itself, so only those stretch */
            for (std::size_t i = 0; i + 1 < speech.tokens.size(); ++i)
            {
                const auto& t = speech.tokens[i];
                if (t.word < 0 || t.phone < 0 || ! isVowel (phones[static_cast<std::size_t> (t.phone)].ph))
                    continue;
                for (int f = pyRound (speech.start[i] + shift); f < pyRound (speech.start[i + 1] + shift); ++f)
                    if (f >= 0 && f < n)
                        fr[static_cast<std::size_t> (f)].vowel = true;
            }
            const auto on = sounding (fr);
            const int top = maxVoiced (fr, -1);
            if (on.empty() || top < 0)
                return;
            const int o0 = soft ? std::min (on.front(), start) : on.front();
            const double mapShift = o0 - p0;

            /* the syllables in order: speech onset and vowel frames, the plugin's vowel onset and end */
            std::vector<int> O, A, W;
            std::vector<double> B, E, pitch;
            std::vector<std::size_t> firstToken (phones.size(), std::string::npos);
            for (std::size_t i = 0; i < speech.tokens.size(); ++i)
                if (const int p = speech.tokens[i].phone; p >= 0 && firstToken[static_cast<std::size_t> (p)] == std::string::npos)
                    firstToken[static_cast<std::size_t> (p)] = i;
            for (int k = 0; k < wordCount; ++k)
            {
                const auto& w = words[static_cast<std::size_t> (k)];
                for (std::size_t g = 0; g < w.size();)
                {
                    std::size_t h = g;
                    while (h < w.size() && phones[w[h]].syllable == phones[w[g]].syllable)
                        ++h;
                    std::int64_t vowelStart = std::numeric_limits<std::int64_t>::max(), anyStart = vowelStart, end = std::numeric_limits<std::int64_t>::min();
                    std::size_t vowelPhone = std::string::npos;
                    for (auto q = g; q < h; ++q)
                    {
                        const auto& p = phones[w[q]];
                        anyStart = std::min (anyStart, p.start);
                        end = std::max (end, p.end);
                        if (p.vowel)
                        {
                            vowelStart = std::min (vowelStart, p.start);
                            if (vowelPhone == std::string::npos)
                                vowelPhone = w[q];
                        }
                    }
                    int o, a;
                    if (vowelPhone == std::string::npos || firstToken[w[g]] == std::string::npos || firstToken[vowelPhone] == std::string::npos)
                    {
                        o = A.empty() ? 0 : A.back() + 3;
                        a = A.empty() ? 1 : A.back() + 4;
                    }
                    else
                    {
                        /* a stress mark has its own duration, and that time is already spent on the vowel */
                        o = pyRound (speech.start[firstToken[w[g]]] + mapShift);
                        a = pyRound (speech.start[firstToken[vowelPhone]] + mapShift);
                    }
                    /* the vowel starts where the voice does */
                    int best = -1;
                    for (int i = std::max (1, a - 4); i < std::min (n, a + 5); ++i)
                        if (fr[static_cast<std::size_t> (i)].voiced && ! fr[static_cast<std::size_t> (i - 1)].voiced && (best < 0 || std::abs (i - a) < std::abs (best - a)))
                            best = i;
                    if (best >= 0)
                        a = best;
                    if (! A.empty())
                    {
                        o = std::max (o, A.back() + 1);
                        a = std::max (a, o);
                    }
                    O.push_back (std::min (o, a));
                    A.push_back (std::max (a, o));
                    B.push_back (at (vowelPhone != std::string::npos ? vowelStart : anyStart));
                    E.push_back (at (end));
                    W.push_back (k);
                    pitch.push_back (phones[vowelPhone != std::string::npos ? vowelPhone : w[g]].pitchHz);
                    g = h;
                }
            }
            if (O.empty())
                return;
            O[0] = std::max (0, std::min (O[0], o0));
            const auto count = O.size();

            /* every syllable on its own note, the speech's tune kept around it */
            std::vector<double> voicedHz;
            for (std::size_t i = 0; i < encoded.hz.size(); ++i)
                if (encoded.voiced[i])
                    voicedHz.push_back (encoded.hz[i]);
            const double median = voicedHz.empty() ? pitch.front() : signal::median (voicedHz);
            for (std::size_t j = 0; j < count; ++j)
            {
                const int to = j + 1 < count ? O[j + 1] : n;
                for (int i = std::max (0, O[j]); i < std::min (n, to); ++i)
                    if (auto& f = fr[static_cast<std::size_t> (i)]; f.voiced)
                    {
                        f.target = f.hz * pitch[j] / median;
                        f.note = pitch[j];
                        f.hz = quantize (f.hz, pitch[j] / median);
                    }
            }

            /* a stop at the end of a word before a rest: closure, burst and breath */
            std::array<int, 10> fallback = fr.front().k;
            {
                std::vector<std::size_t> noise;
                for (std::size_t i = 0; i < fr.size(); ++i)
                    if (! fr[i].voiced && fr[i].energy > 0)
                        noise.push_back (i);
                if (! noise.empty())
                    fallback = fr[noise[noise.size() / 2]].k;
            }
            for (int k = 0; k < wordCount; ++k)
            {
                const auto last = phones[words[static_cast<std::size_t> (k)].back()].ph;
                if (last != Ph::P && last != Ph::T && last != Ph::K && last != Ph::B && last != Ph::D && last != Ph::G)
                    continue;
                std::size_t j = 0;
                for (std::size_t x = 0; x < count; ++x)
                    if (W[x] == k)
                        j = x;
                const bool lineEnd = j + 1 == count;
                if (lineEnd)
                {
                    /* room after the line's last sound for the breath of its final stop */
                    auto silent = fr.back();
                    silent.energy = 0;
                    silent.voiced = false;
                    silent.was = 0;
                    for (int s = 0; s < 10; ++s)
                    {
                        silent.source = static_cast<int> (fr.size());
                        fr.push_back (silent);
                    }
                    n = static_cast<int> (fr.size());
                }
                const int end = lineEnd ? std::min (n, on.back() + 11) : O[j + 1];
                int v = A[j];
                while (v < end && v < n && fr[static_cast<std::size_t> (v)].voiced)
                    ++v;
                if (lineEnd || pauses.contains (k))
                    release (fr, v, end, top, fallback);
            }
            const auto onAfter = sounding (fr);
            if (onAfter.empty())
                return;
            std::vector<int> ends (O.begin() + 1, O.end());
            ends.push_back (std::min (n, onAfter.back() + 1));

            /* onto the beat: the onset runs up to the vowel, the vowel starts on the step and holds */
            std::vector<Syllable> syllables;
            for (std::size_t j = 0; j < count; ++j)
            {
                auto onset = slice (fr, O[j], A[j]);
                while (! onset.empty() && onset.front().energy == 0)
                    onset.erase (onset.begin());
                auto body = slice (fr, A[j], ends[j]);
                const double nextOnset = j + 1 < count ? B[j + 1] - (A[j + 1] - O[j + 1]) * frame : E[j] + 0.3 * rate;
                /* the onset ends on the beat, squeezed only if the previous syllable is in the way; words keep a breath apart */
                const double gap = j == 0 || W[j] != W[j - 1] ? wordGapSeconds * rate : 0.0;
                const double natural = static_cast<double> (onset.size()) * frame;
                const double room = std::max (B[j] - std::max (previous + gap, B[j] - natural), 0.35 * natural);
                const auto onsetLengths = ! onset.empty() && room < natural ? fit (onset, room, frame) : std::vector<double> (onset.size(), frame);
                double t = B[j] - std::accumulate (onsetLengths.begin(), onsetLengths.end(), 0.0);
                const auto from = all.size();
                for (std::size_t i = 0; i < onset.size(); ++i)
                {
                    all.push_back (placed (t, t + onsetLengths[i], onset[i], lineIndex));
                    t += onsetLengths[i];
                }
                double length = std::min (std::max (E[j] - B[j], 0.5 * static_cast<double> (body.size()) * frame), nextOnset - B[j]);
                /* a short rest is held through: cut off, an l or n before it sounds like a d */
                if (j + 1 < count && nextOnset - B[j] - length < legatoSeconds * rate)
                    length = nextOnset - B[j];
                /* a released stop keeps its own timing after the vowel, it does not take the vowel's room */
                const auto cut = static_cast<std::size_t> (std::find_if (body.begin(), body.end(), [] (const Fr& f) { return f.tail; }) - body.begin());
                Frames tail (body.begin() + static_cast<std::ptrdiff_t> (cut), body.end());
                body.resize (cut);
                auto lengths = body.empty() ? std::vector<double> {} : place (body, length, frame);
                const double used = std::accumulate (lengths.begin(), lengths.end(), 0.0);
                const auto roomFrames = static_cast<std::size_t> (std::max (0.0, std::floor ((nextOnset - B[j] - used) / frame)));
                while (! tail.empty() && tail.back().energy == 0)
                    tail.pop_back();
                const auto taken = std::min (roomFrames, tail.size());
                body.insert (body.end(), tail.begin(), tail.begin() + static_cast<std::ptrdiff_t> (taken));
                lengths.insert (lengths.end(), taken, frame);
                t = B[j];
                std::vector<std::size_t> vowels;
                for (std::size_t i = 0; i < body.size(); ++i)
                {
                    if (body[i].vowel && body[i].voiced && body[i].energy > 0)
                        vowels.push_back (all.size());
                    all.push_back (placed (t, t + lengths[i], body[i], lineIndex));
                    t += lengths[i];
                }
                previous = t;
                syllables.push_back ({ W[j], from, all.size(), vowels });
            }
            hold (syllables);
        }

        void Toy::hold (const std::vector<Syllable>& syllables)
        {
            /* a vowel keeps its loudness, as the toy's vowels do, until its last 20 ms */
            for (const auto& s : syllables)
            {
                if (s.vowels.size() < 2)
                    continue;
                int peak = 0;
                for (auto i : s.vowels)
                    peak = std::max (peak, all[i].energy);
                const double end = all[s.vowels.back()].end;
                for (auto i : s.vowels)
                    if (all[i].end <= end - 0.020 * rate + 0.5)
                        all[i].energy = std::max (all[i].energy, peak - 1);
            }
        }

        std::vector<kitten::Placed> Toy::finish()
        {
            for (auto& f : all)
            {
                if (f.energy >= 3)
                    f.energy -= headroom;
                if (f.was >= 3)
                    f.was -= headroom;
            }

            /* in time order, the gaps explicit rests, nothing shorter than half a sample */
            auto sorted = all;
            std::stable_sort (sorted.begin(), sorted.end(), [] (const kitten::Placed& a, const kitten::Placed& b) { return a.start < b.start; });
            std::vector<kitten::Placed> out;
            for (auto f : sorted)
            {
                if (! out.empty() && f.start < out.back().end)
                    f.start = out.back().end;
                if (! out.empty() && f.start > out.back().end + 0.5)
                    out.push_back (rest (out.back().end, f.start));
                if (f.end - f.start > 0.5)
                    out.push_back (f);
            }

            /* as the toy does it: the voice dies away into a rest instead of the chip cutting it (a click),
               and a vowel out of silence starts 10 ms softer */
            const double ms = rate / 1000.0;
            const auto quiet = [] (const kitten::Placed& f) { return f.energy <= closureEnergy && ! f.voiced; };
            const auto split = [&out] (double t) {
                for (std::size_t i = 0; i < out.size(); ++i)
                    if (out[i].start + 0.5 < t && t < out[i].end - 0.5)
                    {
                        auto second = out[i];
                        out[i].end = t;
                        second.start = t;
                        out.insert (out.begin() + static_cast<std::ptrdiff_t> (i + 1), second);
                        return;
                    }
            };
            std::vector<double> starts;
            for (std::size_t i = 0; i < out.size(); ++i)
                if (out[i].voiced && out[i].energy > 0 && (i == 0 || (out[i - 1].energy == 0 && out[i - 1].end - out[i - 1].start >= 15 * ms)))
                    starts.push_back (out[i].start);
            /* the voice keeps its full length; into a rest it rings on for up to 30 ms, 3 codes softer every 10 ms,
               and only where there is no room (a closure, a short gap) it softens in its own last 10 ms */
            std::vector<kitten::Placed> rung;
            std::vector<double> within;
            for (std::size_t i = 0; i < out.size(); ++i)
            {
                const auto f = out[i];
                rung.push_back (f);
                if (! (f.voiced && f.energy > 0 && i + 1 < out.size() && quiet (out[i + 1])))
                    continue;
                auto& next = out[i + 1];
                int steps = next.energy == 0 && next.end - next.start >= tailMinMs * ms
                              ? std::min (tailSteps, static_cast<int> (std::floor ((next.end - next.start - 10 * ms) / (10 * ms))))
                              : 0;
                for (int k = 1; k <= steps; ++k)
                {
                    const int e = f.energy - 3 * k;
                    if (e < 2)
                    {
                        steps = k - 1;
                        break;
                    }
                    auto ring = f;
                    ring.start = f.end + (k - 1) * 10 * ms;
                    ring.end = f.end + k * 10 * ms;
                    ring.energy = e;
                    rung.push_back (ring);
                }
                if (steps > 0)
                    next.start = f.end + steps * 10 * ms;
                else
                    within.push_back (f.end);
            }
            out = std::move (rung);
            for (const double t : within)
            {
                split (t - 10 * ms);
                for (auto& f : out)
                    if (f.voiced && f.energy > 0 && t - 10 * ms - 0.5 <= f.start && f.end <= t + 0.5)
                        f.energy = std::max (2, f.energy - 4);
            }
            for (const double t : starts)
            {
                split (t + 10 * ms);
                for (auto& f : out)
                    if (f.voiced && f.energy > 0 && t - 0.5 <= f.start && f.end <= t + 10 * ms + 0.5)
                        f.energy = std::max (2, f.energy - 3);
            }

            /* the chip plays every frame until the next one starts, so a gap must be an explicit rest */
            std::stable_sort (out.begin(), out.end(), [] (const kitten::Placed& a, const kitten::Placed& b) { return a.start < b.start; });
            std::vector<kitten::Placed> filled;
            for (const auto& f : out)
            {
                if (! filled.empty() && f.start > filled.back().end + 0.5)
                    filled.push_back (rest (filled.back().end, f.start));
                filled.push_back (f);
            }
            return filled;
        }
    }
}

namespace rv::kitten
{
    PlacedSong place (const TimedPhones& phones, double sampleRate, int speaker)
    {
        if (phones.empty() || ! ready())
            return {};
        Toy toy (phones, sampleRate, speaker);
        /* the lines: a new one starts with the first syllable of a line, its words in order */
        Words words;
        for (std::size_t i = 0; i < phones.size(); ++i)
        {
            const auto& p = phones[i];
            const bool newLine = i > 0 && p.lineStart && p.syllable != phones[i - 1].syllable;
            if (newLine)
            {
                toy.line (words);
                words.clear();
            }
            if (words.empty() || p.word != phones[words.back().back()].word)
                words.emplace_back();
            words.back().push_back (i);
        }
        if (! words.empty())
            toy.line (words);
        auto frames = toy.finish();
        return { toy.origin, std::move (frames), std::move (toy.speeches) };
    }
}
