#include "helpers/TestData.h"

#include "dsp/Effects.h"
#include "export/WavWriter.h"
#include "render/Renderer.h"
#include "score/Scale.h"
#include "voice/formant/FormantEngine.h"

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <numbers>
#include <tuple>

using namespace rv;

/* The effects: the cases of the app's SpaceTest, VocoderTest and PresetsTest. */

namespace
{
    constexpr double rate = 48'000.0;

    FxContext context (double bpm, std::vector<FrameRange> lineEnds = {})
    {
        FxContext ctx;
        ctx.rate = rate;
        ctx.bpm = bpm;
        ctx.seed = 1;
        ctx.lineEnds = std::move (lineEnds);
        ctx.pitch = [] (std::int64_t) { return 110.0; };
        return ctx;
    }

    /** A vowel-like modulator: the first 30 harmonics of 110 Hz, loudest around 700 and 1200 Hz. */
    double vowel (int i)
    {
        double v = 0.0;
        for (int h = 1; h <= 30; ++h)
        {
            const double f = 110.0 * h;
            const double a = (f - 700) / 300, b = (f - 1200) / 300;
            v += (1 / (1 + a * a) + 0.6 / (1 + b * b)) * std::sin (2 * std::numbers::pi * f * i / rate);
        }
        return v * 0.05;
    }

    double rms (const std::vector<float>& x, int from, int to)
    {
        double sum = 0.0;
        for (int i = from; i < to; ++i)
            sum += static_cast<double> (x[static_cast<std::size_t> (i)]) * x[static_cast<std::size_t> (i)];
        return std::sqrt (sum / (to - from));
    }

    /** How alike the signal is to itself one pitch period later: 1 for a steady tone, about 0 for noise. */
    double periodicity (const std::vector<float>& x, int from, int to, int lag)
    {
        double xy = 0.0, xx = 0.0, yy = 0.0;
        for (int i = from; i < to; ++i)
        {
            const double a = x[static_cast<std::size_t> (i)], b = x[static_cast<std::size_t> (i + lag)];
            xy += a * b;
            xx += a * a;
            yy += b * b;
        }
        return xy / std::sqrt (xx * yy);
    }

    int loudestNear (const std::vector<float>& y, int at, int reach)
    {
        int best = at;
        for (int i = at - reach; i <= at + reach; ++i)
            if (std::abs (y[static_cast<std::size_t> (i)]) > std::abs (y[static_cast<std::size_t> (best)]))
                best = i;
        return best;
    }

    std::filesystem::path presetFolder()
    {
        const auto folder = std::filesystem::path (RV_ASSETS_DIR).parent_path() / "audio" / "presets";
        std::filesystem::create_directories (folder);
        return folder;
    }

    Song exampleSong()
    {
        Song song;
        song.id = "tin-voice";
        song.title = "Tin Voice";
        song.bpm = 124.0;
        for (const char* text : { "I am the voice of the machine", "Every word right on the beat", "Turn the dial, push the key", "Robot vocal, talk to me" })
            song.lines.push_back ({ text });
        return song;
    }
}

TEST_CASE ("echoes come exactly a dotted 8th apart at any tempo", "[effects]")
{
    for (double bpm : { 90.0, 124.0, 127.0, 140.0 })
    {
        std::vector<float> x (static_cast<std::size_t> (rate * 3), 0.0f);
        x[1000] = 1.0f;
        const auto y = fx::BeatDelay ({ 0.75, 0.5, 1.0, 20'000.0, 1.0, false, false }).process (x, context (bpm));
        const auto gap = static_cast<int> (std::llround (0.75 * 60.0 / bpm * rate));
        CHECK (std::abs (loudestNear (y, 1000 + gap, 3) - (1000 + gap)) <= 1);
        CHECK (std::abs (loudestNear (y, 1000 + 2 * gap, 3) - (1000 + 2 * gap)) <= 2);
    }
}

TEST_CASE ("an echo throw repeats only the line ends", "[effects]")
{
    std::vector<float> x (static_cast<std::size_t> (rate * 2), 0.0f);
    for (int i = 0; i < static_cast<int> (x.size()); ++i)
        if ((i >= 1000 && i <= 2000) || (i >= 30'000 && i <= 31'000))
            x[static_cast<std::size_t> (i)] = 0.5f;
    const auto y = fx::BeatDelay ({ 1.0, 0.0, 1.0, 4500.0, 250.0, false, true }).process (x, context (120.0, { { 30'000, 31'000 } }));
    const int beat = static_cast<int> (rate / 2);
    float early = 0.0f, late = 0.0f;
    for (int i = 1000 + beat; i <= 2000 + beat; ++i)
        early = std::max (early, std::abs (y[static_cast<std::size_t> (i)]));
    for (int i = 30'200 + beat; i <= 30'800 + beat; ++i)
        late = std::max (late, std::abs (y[static_cast<std::size_t> (i)]));
    CHECK (early < 1e-3f);
    CHECK (late > 0.05f);
}

TEST_CASE ("ping-pong puts the first echo left and the second right", "[effects]")
{
    std::vector<float> x (static_cast<std::size_t> (rate * 3), 0.0f);
    x[1000] = 1.0f;
    const auto gap = static_cast<int> (std::llround (0.5 * 60.0 / 120.0 * rate));
    const auto out = fx::PingPong (0.5, 0.6, 1.0, 20'000.0, 1.0).process ({ x }, context (120.0));
    const auto near = [] (const std::vector<float>& c, int at) {
        float m = 0.0f;
        for (int i = at - 4; i <= at + 4; ++i)
            m = std::max (m, std::abs (c[static_cast<std::size_t> (i)]));
        return m;
    };
    CHECK (near (out[0], 1000 + gap) > 0.3f);
    CHECK (near (out[1], 1000 + gap) < 0.05f);
    CHECK (near (out[1], 1000 + 2 * gap) > 0.1f);
    CHECK (near (out[0], 1000 + 2 * gap) < 0.05f);
}

TEST_CASE ("a tape stop slows the last word and then it is silent", "[effects]")
{
    std::vector<float> x (static_cast<std::size_t> (rate));
    for (std::size_t i = 0; i < x.size(); ++i)
        x[i] = static_cast<float> (std::sin (2 * std::numbers::pi * 440 * static_cast<double> (i) / rate) * 0.5);
    const auto y = fx::TapeStop().process (x, context (120.0, { { 10'000, 20'000 } }));
    for (int i = 0; i < 10'000; ++i)
        REQUIRE (y[static_cast<std::size_t> (i)] == x[static_cast<std::size_t> (i)]);
    for (int i = 20'000; i < 22'000; ++i)
        REQUIRE (y[static_cast<std::size_t> (i)] == 0.0f);
    int crossings = 0;
    for (int i = 14'000; i < 16'000; ++i)
        if (y[static_cast<std::size_t> (i)] < 0 && y[static_cast<std::size_t> (i + 1)] >= 0)
            ++crossings;
    CHECK (crossings >= 6);
    CHECK (crossings <= 13);
}

TEST_CASE ("where the voice is noise, the vocoder's carrier is noise", "[effects]")
{
    const int second = static_cast<int> (rate);
    std::vector<float> x (static_cast<std::size_t> (second));
    for (int i = 0; i < second; ++i)
        x[static_cast<std::size_t> (i)] = static_cast<float> (vowel (i));
    auto ctx = context (120.0);
    ctx.noise = [second] (std::int64_t f) { return f >= second / 3 && f < 2 * second / 3 ? 1.0 : 0.0; };
    fx::VocoderSettings settings;
    settings.hiss = 0.0;
    const auto y = fx::Vocoder (settings).process (x, ctx);
    const int lag = static_cast<int> (rate / 110.0) * 4;
    CHECK (periodicity (y, second / 6, second / 6 + 4800, lag) > 0.8);
    CHECK (periodicity (y, second / 2, second / 2 + 4800, lag) < 0.3);
    const double level = 20 * std::log10 (rms (y, second / 2 - 2400, second / 2 + 2400) / rms (y, second / 6 - 2400, second / 6 + 2400));
    CHECK (level > -6);
    CHECK (level < 6);
}

TEST_CASE ("the closure of a stop stays a gap in the vocoder", "[effects]")
{
    std::vector<float> x (static_cast<std::size_t> (rate / 2));
    for (int i = 0; i < static_cast<int> (x.size()); ++i)
        x[static_cast<std::size_t> (i)] = i >= 12'000 && i < 13'920 ? 0.0f : static_cast<float> (vowel (i));
    fx::VocoderSettings settings;
    settings.hiss = 0.0;
    settings.tightMs = 0.0;
    const auto y = fx::Vocoder (settings).process (x, context (120.0));
    CHECK (20 * std::log10 (rms (y, 12'480, 13'920) / rms (y, 6'000, 12'000)) < -10);
}

TEST_CASE ("every robot, motion and space preset sounds, stays in range and repeats exactly", "[effects][slow]")
{
    const FormantEngine engine;
    auto song = exampleSong();
    const auto arrangement = arranger::arrange (song, testData::lyrics());
    struct Variant
    {
        std::string name;
        Song song;
        bool stereo;
    };
    std::vector<Variant> variants;
    for (const auto& p : robotPresets::robots())
    {
        auto s = song;
        s.effect = p.id;
        variants.push_back ({ "robot-" + p.id, s, p.isStereo() });
    }
    for (const auto& p : robotPresets::motions())
    {
        auto s = song;
        s.effect = "monotone";
        s.motion = p.id;
        variants.push_back ({ "motion-" + p.id, s, p.isStereo() });
    }
    for (const auto& p : robotPresets::spaces())
    {
        auto s = song;
        s.effect = "monotone";
        s.space = p.id;
        variants.push_back ({ "space-" + p.id, s, p.isStereo() });
    }
    const auto folder = presetFolder();
    for (const auto& v : variants)
    {
        INFO (v.name);
        const auto a = renderer::loop (renderer::render (v.song, arrangement, engine, rate));
        const auto b = renderer::loop (renderer::render (v.song, arrangement, engine, rate));
        CHECK (a.size() == (v.stereo ? 2u : 1u));
        CHECK (a == b);
        bool sane = true;
        double sum = 0.0;
        for (const auto& c : a)
            for (auto s : c)
            {
                sane = sane && std::isfinite (s) && s >= -1.0f && s <= 1.0f;
                sum += static_cast<double> (s) * s;
            }
        CHECK (sane);
        CHECK (std::sqrt (sum / static_cast<double> (a[0].size() * a.size())) > 0.03);
        wavWriter::write ((folder / (v.name + ".wav")).string(), a, static_cast<int> (rate), WavFormat::pcm24, { v.name, song.bpm, arrangement.bars * 4, true });
    }
}

TEST_CASE ("an effect sounds the same whatever level the engine speaks at", "[effects][slow]")
{
    const FormantEngine engine;
    const auto song = exampleSong();
    const auto take = renderer::render (song, arranger::arrange (song, testData::lyrics()), engine, rate);
    auto ctx = context (song.bpm);
    ctx.origin = take.origin;
    for (const auto& preset : robotPresets::robots())
    {
        INFO (preset.name);
        std::vector<float> quiet (take.dry.size());
        for (std::size_t i = 0; i < quiet.size(); ++i)
            quiet[i] = take.dry[i] * 0.01f;
        const auto loud = preset.apply ({ take.dry }, ctx)[0];
        const auto soft = preset.apply ({ quiet }, ctx)[0];
        double a = 0.0, b = 0.0;
        for (std::size_t i = 0; i < loud.size(); ++i)
        {
            a += static_cast<double> (loud[i]) * loud[i];
            b += static_cast<double> (soft[i]) * soft[i];
        }
        a = std::sqrt (a);
        b = std::sqrt (b);
        double difference = 0.0;
        for (std::size_t i = 0; i < loud.size(); ++i)
        {
            const double d = loud[i] / a - soft[i] / b;
            difference += d * d;
        }
        CHECK (std::sqrt (difference) < 0.01);
    }
}

namespace
{
    /** Half a second of vowel, then three and a half of silence for the room to ring in. */
    Channels shortVowel()
    {
        std::vector<float> x (static_cast<std::size_t> (rate * 4), 0.0f);
        for (int i = 0; i < static_cast<int> (rate / 2); ++i)
            x[static_cast<std::size_t> (i)] = static_cast<float> (vowel (i));
        return { x };
    }

    Song withEffects (const std::string& effect, const std::string& motion, const std::string& space)
    {
        Song song;
        song.effect = effect;
        song.motion = motion;
        song.space = space;
        return song;
    }

    /** The energy after the vowel: what rings on. */
    double ringing (const Channels& x)
    {
        double sum = 0.0;
        for (const auto& c : x)
            sum += rms (c, static_cast<int> (rate * 0.6), static_cast<int> (c.size()));
        return sum;
    }
}

TEST_CASE ("at 1 the amounts leave the robot, the movement and the room as their presets make them", "[effects]")
{
    const auto voice = shortVowel();
    const auto ctx = context (120.0);
    for (const auto& [effect, motion, space] : { std::tuple { "exterminator", "autopan", "delay316" }, std::tuple { "tincan", "sweep", "gated" },
                                                 std::tuple { "dry", "none", "pingpong18" }, std::tuple { "phase", "ensemble", "reverse" } })
    {
        INFO (effect << " " << motion << " " << space);
        Channels expected = voice;
        for (const auto* preset : { &robotPresets::robot (effect), &robotPresets::motion (motion), &robotPresets::space (space) })
            expected = preset->apply (expected, ctx);
        CHECK (renderer::effects (voice, ctx, withEffects (effect, motion, space)) == expected);
    }
}

TEST_CASE ("ROBOT MIX at 0 gives the bare voice, at the level of the robot", "[effects]")
{
    const auto voice = shortVowel();
    const auto ctx = context (120.0);
    auto song = withEffects ("exterminator", "none", "none");
    const auto robot = renderer::effects (voice, ctx, song);
    song.robotMix = 0.0;
    const auto bare = renderer::effects (voice, ctx, song);
    const int to = static_cast<int> (rate / 2);
    CHECK (std::abs (rms (bare[0], 0, static_cast<int> (bare[0].size())) / rms (robot[0], 0, static_cast<int> (robot[0].size())) - 1.0) < 0.01);
    const double gain = rms (bare[0], 0, to) / rms (voice[0], 0, to);
    double off = 0.0;
    for (int i = 0; i < to; ++i)
        off = std::max (off, std::abs (bare[0][static_cast<std::size_t> (i)] - voice[0][static_cast<std::size_t> (i)] * gain));
    CHECK (off < 1e-4);

    /* half way: both, the robot at half */
    song.robotMix = 0.5;
    const auto half = renderer::effects (voice, ctx, song);
    for (int i = 0; i < to; i += 997)
        CHECK (std::abs (half[0][static_cast<std::size_t> (i)] - 0.5 * (robot[0][static_cast<std::size_t> (i)] + bare[0][static_cast<std::size_t> (i)])) < 1e-5);
}

TEST_CASE ("MOTION DEPTH at 0 leaves the voice where it is, also for a stereo movement", "[effects]")
{
    const auto voice = shortVowel();
    const auto ctx = context (120.0);
    auto song = withEffects ("dry", "autopan", "none");
    song.motionDepth = 0.0;
    const auto still = renderer::effects (voice, ctx, song);
    REQUIRE (still.size() == 2);
    CHECK (still[0] == voice[0]);
    CHECK (still[1] == voice[0]);
    song.motionDepth = 1.0;
    const auto moved = renderer::effects (voice, ctx, song);
    CHECK (moved[0] != voice[0]);
}

TEST_CASE ("SPACE MIX scales what the room adds to the voice", "[effects]")
{
    const auto voice = shortVowel();
    const auto ctx = context (120.0);
    auto song = withEffects ("dry", "none", "delay14");
    const auto once = renderer::effects (voice, ctx, song);
    song.spaceMix = 2.0;
    const auto twice = renderer::effects (voice, ctx, song);
    song.spaceMix = 0.0;
    const auto none = renderer::effects (voice, ctx, song);
    CHECK (none[0] == voice[0]);
    for (std::size_t i = 0; i < voice[0].size(); i += 101)
        CHECK (std::abs ((twice[0][i] - voice[0][i]) - 2.0f * (once[0][i] - voice[0][i])) < 1e-5f);
}

TEST_CASE ("SPACE TIME makes a delay and a plate ring longer or shorter", "[effects]")
{
    const auto voice = shortVowel();
    const auto ctx = context (120.0);
    for (const auto* space : { "delay14", "dub", "bigplate", "pingpong316", "stereoplate", "gated" })
    {
        INFO (space);
        auto song = withEffects ("dry", "none", space);
        song.spaceTime = 0.5;
        const double shorter = ringing (renderer::effects (voice, ctx, song));
        song.spaceTime = 1.0;
        const double preset = ringing (renderer::effects (voice, ctx, song));
        song.spaceTime = 2.0;
        const double longer = ringing (renderer::effects (voice, ctx, song));
        song.spaceTime = 4.0;
        const auto longest = renderer::effects (voice, ctx, song);
        CHECK (shorter < preset);
        CHECK (preset < longer);
        CHECK (longer < ringing (longest));
        /* still a room that dies away */
        for (const auto& c : longest)
            CHECK (std::all_of (c.begin(), c.end(), [] (float v) { return std::isfinite (v) && std::abs (v) < 4.0f; }));
    }
}

TEST_CASE ("a key is twelve notes, and a note goes to the nearest of them", "[effects][key]")
{
    const int cMajor = scale::major (0);
    CHECK (cMajor == 0b101010110101);
    CHECK (scale::minor (9) == cMajor);
    CHECK (scale::contains (cMajor, 60));
    CHECK_FALSE (scale::contains (cMajor, 61));
    CHECK (scale::contains (0, 61));
    CHECK (scale::nearest (61, cMajor) == 60);
    CHECK (scale::nearest (66, cMajor) == 65);
    CHECK (scale::nearest (61, 0) == 61);
    CHECK (scale::nearest (61, 1 << 7) == 55);
    CHECK (std::abs (scale::nearestHz (277.18, cMajor) - 261.63) < 0.01);
}

namespace
{
    /** How strong [hz] is in [x] (Goertzel). */
    double strength (const std::vector<float>& x, double hz)
    {
        const double w = 2 * std::numbers::pi * hz / rate;
        double s1 = 0.0, s2 = 0.0;
        for (auto v : x)
        {
            const double s = v + 2 * std::cos (w) * s1 - s2;
            s2 = s1;
            s1 = s;
        }
        return std::sqrt (s1 * s1 + s2 * s2 - 2 * std::cos (w) * s1 * s2) / static_cast<double> (x.size());
    }
}

TEST_CASE ("in a key the chord of BRAZEN HEAD II takes its third from the key", "[effects][key]")
{
    const auto play = [] (int key) {
        CarrierOsc osc (Carrier::chord, rate, 1);
        osc.setKey (key);
        std::vector<float> out (static_cast<std::size_t> (rate));
        for (auto& v : out)
            v = static_cast<float> (osc.next (261.63));
        return out;
    };
    /* over C: a minor third (E flat) without a key, a major third (E) in C major */
    const auto free = play (0);
    const auto inKey = play (scale::major (0));
    CHECK (strength (free, 311.13) > 5 * strength (free, 329.63));
    CHECK (strength (inKey, 329.63) > 5 * strength (inKey, 311.13));
    /* in C minor it stays minor */
    const auto minor = play (scale::minor (0));
    CHECK (strength (minor, 311.13) > 5 * strength (minor, 329.63));
}

TEST_CASE ("in a key the metal ring of TIN CAN sounds on a note of the key", "[effects][key]")
{
    /* the comb of TIN CAN rings at 400 Hz, between G and G sharp; in A major it goes to G sharp (415 Hz) */
    std::vector<float> click (static_cast<std::size_t> (rate / 2), 0.0f);
    click[100] = 1.0f;
    auto ctx = context (120.0);
    const fx::Comb comb (2.5, 0.7, 1.0);
    const auto ring = [&] {
        /* the first echo of the click comes one period of the ring later */
        const auto out = comb.process (click, ctx);
        const auto echo = std::find_if (out.begin() + 101, out.end(), [] (float v) { return std::abs (v) > 1e-6f; });
        return rate / static_cast<double> (echo - out.begin() - 100);
    };
    CHECK (std::abs (ring() - 400.0) < 2.0);
    ctx.key = scale::major (9);
    CHECK (std::abs (ring() - 415.3) < 2.0);
}
