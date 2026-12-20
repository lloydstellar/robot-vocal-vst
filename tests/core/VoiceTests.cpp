#include "helpers/Analysis.h"
#include "helpers/TestData.h"

#include "dsp/Lpc.h"
#include "export/WavWriter.h"
#include "render/Renderer.h"
#include "voice/chip/Chip.h"
#include "voice/formant/FormantEngine.h"
#include "voice/kitten/Humanoid.h"
#include "voice/kitten/Kitten.h"
#include "voice/kitten/KittenSpell.h"
#include "voice/native/NativeVoices.h"
#include "score/Scale.h"
#include "voice/retro/Retro.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <algorithm>
#include <cstdio>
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
    std::pair<Rendered, TimedPhones> sustained (const VoiceEngine& engine, const std::string& voice, std::vector<Ph> phs, double hz, std::set<int> lineStarts = { 0 }, int key = 0)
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
            p.key = key;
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

TEST_CASE ("in a key a singing voice moves its tune into the key, and keeps the song's own note", "[voices][key]")
{
    const RetroEngine engine;
    /* ARPEGGIO sings 0, 4, 7, 12 over A: in A minor the major third C# goes down to C, the lower of C and D */
    const auto [out, phones] = sustained (engine, "retro/arpeggio", { Ph::AA, Ph::AA, Ph::AA, Ph::AA }, 110.0, { 0 }, scale::minor (9));
    const int semitones[] { 0, 3, 7, 12 };
    for (std::size_t i = 0; i < phones.size(); ++i)
    {
        const double hz = 110.0 * std::pow (2.0, semitones[i] / 12.0);
        CHECK_THAT (analysis::pitch (out.samples, middle (out, phones[i])), WithinAbs (hz, hz * 0.004));
    }

    /* over a note outside the key, where the tune rests on the song's note, that note stays */
    const auto [off, offPhones] = sustained (engine, "retro/arpeggio", { Ph::AA, Ph::AA }, 116.54, { 0 }, scale::minor (9));
    CHECK_THAT (analysis::pitch (off.samples, middle (off, offPhones[0])), WithinAbs (116.54, 116.54 * 0.004));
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


TEST_CASE ("a phone shorter than Flite allows does not push the rest of the line later", "[voices]")
{
    constexpr std::int64_t ms = rate / 1000;
    const auto phone = [] (Ph ph, std::int64_t from, std::int64_t to) {
        TimedPhone p;
        p.ph = ph;
        p.start = from * ms;
        p.end = to * ms;
        p.stressed = true;
        p.pitchHz = 110.0;
        p.vowel = isVowel (ph);
        return p;
    };
    const auto ends = [] (const TimedPhones& phones) {
        double t = -100.0;
        std::vector<double> out;
        for (const auto& s : FliteEngine::segments (phones, rate))
            out.push_back (t += s.seconds * 1000.0);
        return std::vector<double> (out.begin() + 1, out.end() - 1);
    };
    /* the 5 ms r gets Flite's shortest 12 ms; the vowel after it is that much shorter and ends on its plan */
    const auto a = ends ({ phone (Ph::T, 0, 100), phone (Ph::R, 100, 105), phone (Ph::IY, 105, 300) });
    CHECK_THAT (a[0], WithinAbs (100.0, 0.01));
    CHECK_THAT (a[1], WithinAbs (112.0, 0.01));
    CHECK_THAT (a[2], WithinAbs (300.0, 0.01));
    /* after a rest the next phone starts on its plan */
    const auto b = ends ({ phone (Ph::AA, 0, 100), phone (Ph::T, 160, 200) });
    REQUIRE (b.size() == 3);
    CHECK_THAT (b[0], WithinAbs (100.0, 0.01));
    CHECK_THAT (b[1], WithinAbs (160.0, 0.01));
    CHECK_THAT (b[2], WithinAbs (200.0, 0.01));
}

TEST_CASE ("Flite's kal speaks every phone where it is planned", "[voices]")
{
    const FliteEngine engine;
    REQUIRE (native::fliteRate() > 0);
    const auto [out, phones] = sustained (engine, "flite/kal", { Ph::AA, Ph::IY }, 110.0);
    CHECK (analysis::rms (out.samples, middle (out, phones[0])) > 0.01);
    CHECK (analysis::rms (out.samples, middle (out, phones[1])) > 0.01);
}

TEST_CASE ("the speech chip keeps the formants of the speech in its ten poles", "[voices]")
{
    /* as in the app's test, the chip speaks the retro engine's DESKTOP here, so what is measured is the chip and its encoder */
    const SpellEngine engine (std::make_shared<const RetroEngine>(), "retro/desktop");
    const std::map<Ph, std::pair<double, double>> expected { { Ph::IY, { 270, 2290 } }, { Ph::EH, { 530, 1840 } }, { Ph::AA, { 730, 1090 } }, { Ph::UW, { 300, 870 } } };
    std::vector<Ph> order;
    for (const auto& e : expected)
        order.push_back (e.first);
    const auto [out, phones] = sustained (engine, "chip/speller", order, 110.0);
    for (const auto& p : phones)
    {
        const auto [f1, f2] = analysis::formants (out.samples, middle (out, p));
        const auto e1 = expected.at (p.ph).first * 0.98, e2 = expected.at (p.ph).second * 0.98;
        INFO (name (p.ph) << " F1 " << f1 << " F2 " << f2);
        CHECK (std::abs (f1 - e1) / e1 < 0.3);
        CHECK (std::abs (f2 - e2) / e2 < 0.12);
    }
    for (double hz : { 98.0, 220.0, 392.0 })
    {
        const auto [note, notePhones] = sustained (engine, "chip/speller", { Ph::AA }, hz);
        CHECK_THAT (analysis::pitch (note.samples, middle (note, notePhones[0])), WithinAbs (hz, hz * 0.003));
    }
}

TEST_CASE ("the speech chip starts a vowel after a rest on its frame and ends a word on time", "[voices]")
{
    const SpellEngine engine (std::make_shared<const RetroEngine>(), "retro/desktop");
    {
        const auto [out, phones] = sustained (engine, "chip/speller", { Ph::AA, Ph::AA }, 110.0);
        const auto start = static_cast<int> (phones[1].start - out.origin);
        const double before = analysis::rms (out.samples, start - rate / 200, rate / 200);
        const double after = analysis::rms (out.samples, start + rate / 200, rate / 200);
        CHECK (before < after * 0.05);
    }
    {
        const auto [out, phones] = sustained (engine, "chip/speller", { Ph::AA, Ph::N }, 110.0);
        const auto& n = phones[1];
        const auto end = static_cast<int> (n.end - out.origin);
        const double body = analysis::rms (out.samples, middle (out, n));
        CHECK (analysis::rms (out.samples, end - rate / 200, rate / 200) > body * 0.5);
        CHECK (analysis::rms (out.samples, end + rate * 15 / 1000, rate / 100) < body * 0.01);
    }
}

TEST_CASE ("eSpeak NG starts every vowel near its step", "[voices]")
{
    native::setEspeakDataPath (RV_ESPEAK_DATA);
    REQUIRE (native::espeakRate() > 0);
    const EspeakEngine engine;
    auto song = tinVoice();
    song.voice = "espeak/robosoft";
    const auto arrangement = arranger::arrange (song, testData::lyrics());
    const auto take = renderer::render (song, arrangement, engine, rate);
    const auto& x = take.channels[0];
    /* where each vowel that follows a rest first reaches a tenth of its loudness */
    std::vector<double> late;
    for (const auto& v : take.phones)
    {
        if (! v.vowel)
            continue;
        const auto at = static_cast<int> (v.start - take.origin);
        if (at - 480 < 0 || at + 2400 >= static_cast<int> (x.size()))
            continue;
        float top = 0.0f;
        for (int i = at; i < at + 2400; ++i)
            top = std::max (top, std::abs (x[static_cast<std::size_t> (i)]));
        bool loudBefore = false;
        for (int i = at - 480; i < at; ++i)
            loudBefore = loudBefore || std::abs (x[static_cast<std::size_t> (i)]) > top * 0.1f;
        if (loudBefore || top <= 0.0f)
            continue;
        int i = at;
        while (std::abs (x[static_cast<std::size_t> (i)]) < top * 0.1f)
            ++i;
        late.push_back ((i - at) / 48.0);
    }
    std::sort (late.begin(), late.end());
    REQUIRE (late.size() >= 2);
    CHECK (std::abs (late[late.size() / 2]) < 10.0);
}

TEST_CASE ("eSpeak NG renders a word the same whatever it spoke before", "[voices]")
{
    /* lines render in parallel, so the words of a song reach eSpeak in any order */
    native::setEspeakDataPath (RV_ESPEAK_DATA);
    REQUIRE (native::espeakRate() > 0);
    for (const std::string variant : { "klatt4", "whisper", "UniRobot", "robosoft3" })
    {
        INFO (variant);
        const auto voice = "en-us+" + variant;
        const auto first = native::espeakRender (voice, "[[h@l'oU]]", 190, 50, 0);
        native::espeakRender ("en-us+croak", "[[m@S'i:n]]", 190, 70, 0);
        native::espeakRender (voice, "[[s'eI]]", 160, 30, 0);
        const auto again = native::espeakRender (voice, "[[h@l'oU]]", 190, 50, 0);
        REQUIRE (first.has_value());
        REQUIRE (again.has_value());
        CHECK (first->samples == again->samples);
        /* a word that ends in a voiced fricative left a trace in the next one */
        native::espeakRender (voice, "[[D@]]", 190, 50, 0);
        const auto afterThe = native::espeakRender (voice, "[[m@S'i:n]]", 190, 50, 0);
        native::espeakRender (voice, "[[@v]]", 190, 50, 0);
        const auto afterOf = native::espeakRender (voice, "[[m@S'i:n]]", 190, 50, 0);
        REQUIRE (afterThe.has_value());
        REQUIRE (afterOf.has_value());
        CHECK (afterThe->samples == afterOf->samples);
    }
}

TEST_CASE ("every eSpeak NG voice sounds different from the others", "[voices]")
{
    /* a variant eSpeak cannot read falls back to its plain voice without a word */
    native::setEspeakDataPath (RV_ESPEAK_DATA);
    REQUIRE (native::espeakRate() > 0);
    const EspeakEngine engine;
    std::set<std::vector<float>> takes;
    for (const auto& voice : engine.voices())
    {
        INFO (voice.id);
        const auto take = native::espeakRender ("en-us+" + voice.id.substr (voice.id.find ('/') + 1), "[[h@l'oU m@S'i:n]]", 190, 50, 0);
        REQUIRE (take.has_value());
        CHECK (takes.insert (take->samples).second);
    }
}

TEST_CASE ("eSpeak NG reads its data where it finds its voice variants, also in a folder with an accent", "[voices]")
{
    namespace fs = std::filesystem;
    const auto utf8 = [] (const fs::path& path) {
        const auto text = path.u8string();
        return std::string (text.begin(), text.end());
    };
    CHECK (native::espeakDataReadable (RV_ESPEAK_DATA));
    const auto folder = fs::temp_directory_path() / "rv-espeak-data";
    fs::remove_all (folder);
    CHECK_FALSE (native::espeakDataReadable (utf8 (folder / "espeak-ng-data")));

    /* on Windows eSpeak gets this folder by its short name */
    const auto accented = folder / u8"Donn\u00e9es" / "espeak-ng-data";
    fs::create_directories (accented);
    fs::copy (RV_ESPEAK_DATA, accented, fs::copy_options::recursive);
    CHECK (native::espeakDataReadable (utf8 (accented)));

    fs::remove_all (accented / "voices" / "!v");
    CHECK_FALSE (native::espeakDataReadable (utf8 (accented)));
    fs::remove_all (folder);
}

TEST_CASE ("every Flite, speech chip and eSpeak NG voice sounds a whole song and keeps its rests", "[voices][slow]")
{
    native::setEspeakDataPath (RV_ESPEAK_DATA);
    const auto flite = std::make_shared<const FliteEngine>();
    everyVoice (*flite, "flite");
    everyVoice (SpellEngine (flite, "flite/kal"), "chip");
    everyVoice (EspeakEngine(), "espeak");
    kitten::setDataPath (RV_KITTEN_DATA);
    everyVoice (KittenSpellEngine(), "kitten");
    everyVoice (HumanoidEngine(), "humanoid");
}

TEST_CASE ("Kitten says a line in the same steps and the same samples every time", "[voices]")
{
    kitten::setDataPath (RV_KITTEN_DATA);
    REQUIRE (kitten::ready());
    const auto tokens = [] (std::u32string text) {
        std::vector<std::int64_t> out { 0 };
        for (auto c : text)
            out.push_back (kitten::token (c));
        out.push_back (0);
        return out;
    };
    const auto line = tokens (U"sp\u02c8\u025bl \u026at \u02c8a\u028at.\u2026");
    REQUIRE (std::find (line.begin(), line.end(), -1) == line.end());
    const auto first = kitten::speak (line, kitten::toySpeaker, 14, 0.8f);
    /* the steps Kitten's own Python front end gets for "spell it out" */
    CHECK (first.steps == std::vector<int> { 29, 4, 2, 3, 3, 2, 2, 2, 1, 2, 4, 3, 4, 8, 3, 1, 1 });
    CHECK (first.samples.size() == 74 * kitten::step);
    /* the model draws random noise: a line must get the same noise whatever was said before it */
    kitten::forget();
    kitten::speak (tokens (U"\u02c8a\u026a.\u2026"), kitten::toySpeaker, 4, 1.0f);
    kitten::forget();
    CHECK (kitten::speak (line, kitten::toySpeaker, 14, 0.8f).samples == first.samples);
}

TEST_CASE ("SPELLER II and the HUMANOID voices come after every voice of 0.2", "[voices]")
{
    const auto& all = VoiceRegistry::standard()->all();
    REQUIRE (all.size() == 55);
    CHECK (all[49].id == "kitten/speller");
    CHECK_FALSE (all[49].clarity);
    for (std::size_t i = 50; i < all.size(); ++i)
    {
        INFO (all[i].name);
        CHECK (all[i].engine == "HUMANOID");
    }
    /* the voices of 0.2 keep the clarity chain, so saved songs sound as they did */
    CHECK (std::all_of (all.begin(), all.begin() + 49, [] (const VoiceInfo& v) { return v.clarity; }));
}

TEST_CASE ("a HUMANOID voice sings a held vowel on the song's note", "[voices]")
{
    kitten::setDataPath (RV_KITTEN_DATA);
    REQUIRE (kitten::ready());
    const HumanoidEngine engine;
    const auto hz = [] (int note) { return 440.0 * std::pow (2.0, (note - 69) / 12.0); };
    for (const auto& voice : engine.voices())
    {
        INFO (voice.name);
        std::vector<double> sung;
        for (const int note : { voice.note - 3, voice.note + 4 })
        {
            const auto [out, phones] = sustained (engine, voice.id, { Ph::AA }, hz (note));
            REQUIRE_FALSE (out.samples.empty());
            CHECK (analysis::rms (out.samples, middle (out, phones[0])) > 0.01);
            sung.push_back (analysis::pitch (out.samples, middle (out, phones[0])));
            /* half of the speech's own tune stays around the note: within two semitones of it here */
            CHECK_THAT (sung.back(), WithinAbs (hz (note), hz (note) * (std::pow (2.0, 2.0 / 12.0) - 1.0)));
        }
        CHECK_THAT (sung[1] / sung[0], WithinAbs (std::pow (2.0, 7.0 / 12.0), 0.02));
    }
}

namespace
{
    /** Leaves freed memory full of [value], so code that reads memory nobody wrote gets another answer. */
    void dirtyTheHeap (double value)
    {
        std::vector<std::vector<double>> blocks;
        for (int size = 16; size < 400'000; size = size * 3 / 2)
            blocks.emplace_back (static_cast<std::size_t> (size), value);
    }
}

TEST_CASE ("the speech chip encodes the same frames whatever memory held before", "[voices]")
{
    const RetroEngine retro;
    const auto [speech, phones] = sustained (retro, "retro/desktop", { Ph::AA, Ph::EH, Ph::IY, Ph::UW }, 100.0);
    const auto low = resampler::convert (speech.samples, rate, chip::rate);
    const auto spans = SpellEngine::spans (phones, speech.origin, rate, static_cast<int> (speech.samples.size()));
    const auto encode = [&] (double junk) {
        dirtyTheHeap (junk);
        return chip::encode (low, static_cast<double> (chip::rate) / rate, spans, chip::Tables::tms5100());
    };
    const auto first = encode (1.0e30);
    for (double junk : { -0.37, 0.0, -1.0e30, 0.5 })
    {
        const auto again = encode (junk);
        REQUIRE (again.size() == first.size());
        int differing = 0;
        for (std::size_t i = 0; i < first.size(); ++i)
            if (again[i].energy != first[i].energy || again[i].k != first[i].k)
                ++differing;
        INFO ("memory left full of " << junk);
        CHECK (differing == 0);
    }
}
