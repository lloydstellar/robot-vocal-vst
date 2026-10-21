#include "helpers/Analysis.h"
#include "helpers/TestData.h"

#include "export/WavWriter.h"
#include "render/Renderer.h"
#include "voice/formant/FormantEngine.h"
#include "voice/retro/Retro.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <algorithm>
#include <filesystem>
#include <map>
#include <set>

using namespace rv;
using Catch::Matchers::WithinAbs;

/* The voices measured: formants, hiss, tuning, tunes, and a whole song in every voice; the app's engine tests. */

namespace
{
    constexpr int rate = analysis::rate;

    /** Sounds of 300 ms with 100 ms between them, each its own syllable. */
    std::pair<Rendered, TimedPhones> sustained (const VoiceEngine& engine, const std::string& voice, std::vector<Ph> phs, double hz, std::set<int> lineStarts = { 0 })
    {
        std::int64_t t = 0;
        TimedPhones phones;
        for (int i = 0; i < static_cast<int> (phs.size()); ++i)
        {
            TimedPhone p;
            p.ph = phs[static_cast<std::size_t> (i)];
            p.start = t;
            p.end = t + rate * 3 / 10;
            p.stressed = true;
            p.pitchHz = hz;
            p.syllable = i;
            p.word = i;
            p.lineStart = lineStarts.contains (i);
            p.vowel = isVowel (p.ph);
            phones.push_back (p);
            t += rate * 4 / 10;
        }
        return { engine.render (phones, voice, rate, 1), phones };
    }

    int middle (const Rendered& r, const TimedPhone& p) { return static_cast<int> ((p.start + p.end) / 2 - r.origin); }

    Song tinVoice()
    {
        Song song;
        song.id = "tin-voice";
        song.title = "Tin Voice";
        song.bpm = 124.0;
        for (const char* text : { "I am the voice of the machine", "Every word right on the beat", "Turn the dial, push the key", "Robot vocal, talk to me" })
            song.lines.push_back ({ text });
        return song;
    }

    double level (const std::vector<float>& x, std::int64_t from, std::int64_t to)
    {
        const auto a = std::clamp<std::int64_t> (from, 0, static_cast<std::int64_t> (x.size()));
        const auto b = std::clamp<std::int64_t> (to, a, static_cast<std::int64_t> (x.size()));
        double sum = 0.0;
        for (auto i = a; i < b; ++i)
            sum += static_cast<double> (x[static_cast<std::size_t> (i)]) * x[static_cast<std::size_t> (i)];
        return b > a ? std::sqrt (sum / static_cast<double> (b - a)) : 0.0;
    }

    /**
     * Every vowel sounds, a rest of more than 80 ms is quiet after 30 ms of
     * ringing out, and two renders are the same. Each take goes to audio/ for listening.
     */
    void everyVoice (const VoiceEngine& engine, const std::string& prefix)
    {
        const auto song0 = tinVoice();
        const auto arrangement = arranger::arrange (song0, testData::lyrics());
        const auto folder = std::filesystem::path (RV_ASSETS_DIR).parent_path() / "audio";
        std::filesystem::create_directories (folder);
        for (const auto& voice : engine.voices())
        {
            INFO (voice.name);
            auto song = song0;
            song.voice = voice.id;
            const auto take = renderer::render (song, arrangement, engine, rate);
            const auto& x = take.channels[0];
            CHECK (x == renderer::render (song, arrangement, engine, rate).channels[0]);
            CHECK (std::all_of (x.begin(), x.end(), [] (float v) { return std::isfinite (v); }));
            std::vector<std::pair<TimedPhone, double>> vowels;
            for (const auto& p : take.phones)
                if (p.vowel)
                    vowels.emplace_back (p, level (x, p.start - take.origin, p.end - take.origin));
            std::vector<double> levels;
            for (const auto& v : vowels)
                levels.push_back (v.second);
            std::sort (levels.begin(), levels.end());
            const double typical = levels[levels.size() / 2];
            for (const auto& [v, l] : vowels)
            {
                INFO ("vowel " << name (v.ph) << " at " << v.start);
                CHECK (l > typical * 0.2);
            }
            for (std::size_t i = 1; i < take.phones.size(); ++i)
            {
                const auto& a = take.phones[i - 1];
                const auto& b = take.phones[i];
                if (b.start - a.end < rate * 80 / 1000)
                    continue;
                INFO ("rest after " << name (a.ph) << " at " << a.end);
                CHECK (level (x, a.end + rate * 30 / 1000 - take.origin, b.start - rate * 5 / 1000 - take.origin) < typical * 0.03);
            }
            const auto id = voice.id.substr (voice.id.find ('/') + 1);
            wavWriter::write ((folder / ("tin-voice-" + prefix + "-" + id + ".wav")).string(), renderer::loop (take), rate, WavFormat::pcm24, { "Tin Voice", song.bpm, arrangement.bars * 4, true });
        }
    }
}

TEST_CASE ("retro vowels have the formants of the table, scaled by the voice", "[voices]")
{
    const RetroEngine engine;
    const std::map<Ph, std::pair<double, double>> expected { { Ph::IY, { 270, 2290 } }, { Ph::AA, { 730, 1090 } }, { Ph::UW, { 300, 870 } }, { Ph::AE, { 660, 1720 } } };
    std::vector<Ph> order;
    for (const auto& e : expected)
        order.push_back (e.first);
    const auto [out, phones] = sustained (engine, "retro/desktop", order, 120.0);
    for (const auto& p : phones)
    {
        const auto [f1, f2] = analysis::formants (out.samples, middle (out, p));
        const auto e1 = expected.at (p.ph).first * 0.98, e2 = expected.at (p.ph).second * 0.98;
        INFO (name (p.ph) << " F1 " << f1 << " F2 " << f2);
        CHECK (std::abs (f1 - e1) / e1 < 0.2);
        CHECK (std::abs (f2 - e2) / e2 < 0.15);
    }
}

TEST_CASE ("retro s hisses high, sh lower, both quieter than a vowel", "[voices]")
{
    const RetroEngine engine;
    const auto [out, phones] = sustained (engine, "retro/desktop", { Ph::S, Ph::SH, Ph::AA }, 120.0);
    const double s = analysis::centroid (out.samples, middle (out, phones[0]));
    const double sh = analysis::centroid (out.samples, middle (out, phones[1]));
    CHECK (s > 4000);
    CHECK (sh > 2000);
    CHECK (sh < s);
    const double vowel = analysis::rms (out.samples, middle (out, phones[2]));
    const double hiss = analysis::rms (out.samples, middle (out, phones[0]));
    CHECK (hiss < vowel);
    CHECK (hiss > vowel * 0.03);
}

TEST_CASE ("retro and micro notes are in tune, low and high", "[voices]")
{
    const RetroEngine retro;
    const MicroEngine micro;
    for (double hz : { 98.0, 220.0, 392.0 })
    {
        INFO (hz << " Hz");
        const auto [a, pa] = sustained (retro, "retro/monotone", { Ph::AA }, hz);
        CHECK_THAT (analysis::pitch (a.samples, middle (a, pa[0])), WithinAbs (hz, hz * 0.003));
        const auto [b, pb] = sustained (micro, "micro/home", { Ph::AA }, hz);
        CHECK_THAT (analysis::pitch (b.samples, middle (b, pb[0])), WithinAbs (hz, hz * 0.003));
    }
}

TEST_CASE ("a singing voice puts its tune over the notes, from the start of every line", "[voices]")
{
    const RetroEngine engine;
    /* ARPEGGIO sings 0, 4, 7, 12 ...; the third syllable starts a new line */
    const auto [out, phones] = sustained (engine, "retro/arpeggio", { Ph::AA, Ph::AA, Ph::AA, Ph::AA }, 110.0, { 0, 2 });
    const int semitones[] { 0, 4, 0, 4 };
    for (std::size_t i = 0; i < phones.size(); ++i)
    {
        const double hz = 110.0 * std::pow (2.0, semitones[i] / 12.0);
        CHECK_THAT (analysis::pitch (out.samples, middle (out, phones[i])), WithinAbs (hz, hz * 0.004));
    }
}

TEST_CASE ("home computer vowels have the first two formants of the table", "[voices]")
{
    const MicroEngine engine;
    const std::map<Ph, std::pair<double, double>> expected { { Ph::AA, { 730, 1090 } }, { Ph::UW, { 300, 870 } }, { Ph::AE, { 660, 1720 } }, { Ph::IH, { 390, 1990 } } };
    std::vector<Ph> order;
    for (const auto& e : expected)
        order.push_back (e.first);
    const auto [out, phones] = sustained (engine, "micro/home", order, 110.0);
    for (const auto& p : phones)
    {
        const auto [f1, f2] = analysis::formants (out.samples, middle (out, p));
        const auto [e1, e2] = expected.at (p.ph);
        INFO (name (p.ph) << " F1 " << f1 << " F2 " << f2);
        CHECK (std::abs (f1 - e1) / e1 < 0.2);
        CHECK (std::abs (f2 - e2) / e2 < 0.15);
    }
}

TEST_CASE ("every home computer hiss sounds in 4 bits, below the vowel", "[voices]")
{
    const MicroEngine engine;
    const auto [out, phones] = sustained (engine, "micro/home", { Ph::AA, Ph::S, Ph::SH, Ph::F, Ph::TH, Ph::HH }, 110.0);
    const double vowel = analysis::rms (out.samples, middle (out, phones[0]));
    for (std::size_t i = 1; i < phones.size(); ++i)
    {
        const double l = analysis::db (analysis::rms (out.samples, middle (out, phones[i])) / vowel);
        INFO (name (phones[i].ph) << " at " << l << " dB");
        CHECK (l > -25.0);
        CHECK (l < -1.0);
    }
    CHECK (analysis::centroid (out.samples, middle (out, phones[1])) > analysis::centroid (out.samples, middle (out, phones[2])));
}

TEST_CASE ("every formant, retro and home computer voice sounds a whole song and keeps its rests", "[voices][slow]")
{
    everyVoice (FormantEngine(), "formant");
    everyVoice (MicroEngine(), "micro");
    everyVoice (RetroEngine(), "retro");
}

