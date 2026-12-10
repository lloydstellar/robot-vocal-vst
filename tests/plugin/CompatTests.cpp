#include <cstdio>
#include <algorithm>
#include "../helpers/TestData.h"

#include "dsp/Effect.h"
#include "engine/SongState.h"
#include "play/LineScore.h"
#include "score/FlowPreset.h"
#include "voice/native/NativeVoices.h"

#include <catch2/catch_test_macros.hpp>

#include <cmath>
#include <cstdlib>
#include <fstream>
#include <functional>
#include <sstream>

/*
 * A song saved with version 0.1 of the plugin must sound the same after an
 * update. These tests render a set of such songs (every voice, every effect,
 * every flow, and lines edited by hand) and hold them against fingerprints
 * made with version 0.1.1: per take its placement, and its loudness per 50 ms.
 * The loudness is compared with some room, as compilers differ in the last
 * bits of a float; a syllable on another step or an effect changed is far
 * outside it.
 *
 * RV_WRITE_FINGERPRINTS=<file> writes the fingerprints of this build instead.
 */

namespace
{
    constexpr double bpm = 120.0;
    constexpr double rate = 48'000.0;
    constexpr int window = 2'400; // 50 ms

    const char* const lyrics = "I am the voice of the machine\nTurn the dial, push the key, robot vocal talk to me";

    struct Song
    {
        std::string name;
        std::function<void (juce::ValueTree&)> set;
    };

    /** A state as version 0.1 saved it: version 1, every property it knew. */
    juce::ValueTree savedState (const Song& song)
    {
        juce::ValueTree state (songState::ids::root);
        state.setProperty (songState::ids::version, 1, nullptr);
        state.setProperty (songState::ids::lyrics, lyrics, nullptr);
        songState::repair (state);
        song.set (state);
        return state;
    }

    std::vector<Song> songs()
    {
        using namespace songState;
        std::vector<Song> out;
        const auto property = [] (const juce::Identifier& id, juce::var value) {
            return [id, value] (juce::ValueTree& s) { s.setProperty (id, value, nullptr); };
        };
        for (const auto& voice : rv::VoiceRegistry::standard()->all())
            out.push_back ({ "voice " + voice.id, property (ids::voice, juce::String (voice.id)) });
        for (const auto& robot : rv::robotPresets::robots())
            out.push_back ({ "robot " + robot.id, property (ids::effect, juce::String (robot.id)) });
        for (const auto& motion : rv::robotPresets::motions())
            out.push_back ({ "motion " + motion.id, property (ids::motion, juce::String (motion.id)) });
        for (const auto& space : rv::robotPresets::spaces())
            out.push_back ({ "space " + space.id, property (ids::space, juce::String (space.id)) });
        for (const auto& flow : rv::FlowPreset::all())
            out.push_back ({ "flow " + flow.id, property (ids::flow, juce::String (flow.id)) });
        out.push_back ({ "feel, gate and note", [] (juce::ValueTree& s) {
                            s.setProperty (ids::feel, 25.0, nullptr);
                            s.setProperty (ids::gate, 0.5, nullptr);
                            s.setProperty (ids::note, 41, nullptr);
                        } });
        out.push_back ({ "a talking robot with movement and room", [] (juce::ValueTree& s) {
                            s.setProperty (ids::voice, "retro/arpeggio", nullptr);
                            s.setProperty (ids::effect, "brazen2", nullptr);
                            s.setProperty (ids::motion, "widechorus", nullptr);
                            s.setProperty (ids::space, "pingpong316", nullptr);
                        } });
        out.push_back ({ "lines edited by hand", [] (juce::ValueTree& s) {
                            rv::SongLine first { "I am the voice of the machine" };
                            first.locks = { { 0, -2 }, { 1, 0 }, { 2, 3 }, { 3, 4 }, { 4, 6 }, { 5, 8 }, { 6, 9 }, { 7, 12 } };
                            first.notes = { { 2, 5 }, { 7, -3 } };
                            first.holds = { { 4, 2 } };
                            first.stutters = { { 1, 4 } };
                            setLineEdits (s, 0, first);
                            rv::SongLine second { "Turn the dial, push the key, robot vocal talk to me" };
                            second.flow = "triplet";
                            second.bars = 3;
                            setLineEdits (s, 1, second);
                        } });
        return out;
    }

    std::shared_ptr<rv::LineScore> render (const juce::ValueTree& state)
    {
        static const auto lyricsParser = std::make_shared<const rv::Lyrics> (testData::lexicon());
        rv::native::setEspeakDataPath (RV_ESPEAK_DATA);
        rv::LineRenderer renderer (lyricsParser, rv::VoiceRegistry::standard());
        return renderer.render (songState::toRequest (state, bpm, rate));
    }

    /** One take: what is fixed exactly, then the loudness of every 50 ms of it. */
    struct Print
    {
        std::string head;
        std::vector<double> loudness;
    };

    Print print (const rv::LineTake& take, float gain)
    {
        std::ostringstream head;
        head << "bars " << take.bars << " slots " << take.slotsPerBar << " pickup " << take.pickupSlots << " syllables";
        for (const auto& s : take.syllables)
            head << " " << s.slot;
        Print p { head.str(), {} };
        const auto length = static_cast<std::size_t> (take.length());
        for (std::size_t from = 0; from < length; from += window)
        {
            double sum = 0.0;
            const auto to = std::min (length, from + window);
            for (const auto& channel : take.channels)
                for (auto i = from; i < to; ++i)
                    sum += static_cast<double> (channel[i]) * channel[i];
            const double rms = gain * std::sqrt (sum / static_cast<double> ((to - from) * take.channels.size()));
            /* below -80 dB it is silence, whatever the last bits say */
            p.loudness.push_back (rms < 1e-4 ? 0.0 : rms);
        }
        return p;
    }

    /** Every take of the song, in order: line by line, with its pickup and on the bar line ("same" when they are one). */
    std::vector<Print> prints (const rv::LineScore& score)
    {
        std::vector<Print> out;
        for (const auto& line : score.lines)
        {
            out.push_back (print (*line.withPickup, score.gain));
            out.push_back (line.onBar == line.withPickup ? Print { "same", {} } : print (*line.onBar, score.gain));
        }
        return out;
    }

    std::string fingerprintFile() { return std::string (RV_TESTS_DIR) + "/data/fingerprints-0.1.1.txt"; }

    /** The fingerprints in the file, by song. */
    std::map<std::string, std::vector<Print>> readFingerprints()
    {
        std::map<std::string, std::vector<Print>> out;
        std::ifstream in (fingerprintFile());
        std::string row;
        std::vector<Print>* song = nullptr;
        while (std::getline (in, row))
        {
            if (row.starts_with ("song "))
                song = &out[row.substr (5)];
            else if (row.starts_with ("take ") && song != nullptr)
                song->push_back ({ row.substr (5), {} });
            else if (row.starts_with ("loudness") && song != nullptr && ! song->empty())
            {
                std::istringstream values (row.substr (8));
                double v = 0.0;
                while (values >> v)
                    song->back().loudness.push_back (v);
            }
        }
        return out;
    }
}

TEST_CASE ("a song saved with version 0.1 sounds as it did in 0.1.1", "[compat]")
{
    if (const char* path = std::getenv ("RV_WRITE_FINGERPRINTS"))
    {
        std::ofstream out (path);
        out.precision (3);
        for (const auto& song : songs())
        {
            out << "song " << song.name << "\n";
            for (const auto& p : prints (*render (savedState (song))))
            {
                out << "take " << p.head << "\nloudness";
                for (const double v : p.loudness)
                    out << " " << v;
                out << "\n";
            }
        }
        SUCCEED ("fingerprints written");
        return;
    }

    const auto expected = readFingerprints();
    REQUIRE (expected.size() == songs().size());
    for (const auto& song : songs())
    {
        INFO ("song: " << song.name);
        const auto it = expected.find (song.name);
        REQUIRE (it != expected.end());
        const auto now = prints (*render (savedState (song)));
        REQUIRE (now.size() == it->second.size());
        for (std::size_t t = 0; t < now.size(); ++t)
        {
            INFO ("take " << t);
            const auto& was = it->second[t];
            CHECK (now[t].head == was.head);
            /* a take may come out a sample longer or shorter with another compiler */
            CHECK (std::abs (static_cast<int> (now[t].loudness.size()) - static_cast<int> (was.loudness.size())) <= 1);
            const auto count = std::min (now[t].loudness.size(), was.loudness.size());
            int off = 0;
            for (std::size_t i = 0; i + 1 < count; ++i)
            {
                const double a = now[t].loudness[i], b = was.loudness[i];
                if (std::abs (a - b) > 2e-3 + 0.02 * std::max (a, b))
                    ++off;
            }
            if (song.name.find ("speller") != std::string::npos) { std::vector<double> r; for (std::size_t i = 0; i + 1 < count; ++i) { const double a = now[t].loudness[i], b = was.loudness[i]; if (std::max (a, b) > 1e-3) r.push_back (a / std::max (b, 1e-9)); } std::sort (r.begin(), r.end()); if (! r.empty()) std::printf ("DIAG take %zu off %d/%zu ratio min %.3f p10 %.3f med %.3f p90 %.3f max %.3f\n", t, off, count, r.front(), r[r.size() / 10], r[r.size() / 2], r[r.size() * 9 / 10], r.back()); }
            CHECK (off == 0);
        }
    }
}

TEST_CASE ("every engine sings from C0 to C5, the range of NOTE", "[voices]")
{
    std::map<std::string, std::string> firstOfEngine;
    for (const auto& voice : rv::VoiceRegistry::standard()->all())
        firstOfEngine.emplace (voice.id.substr (0, voice.id.find ('/')), voice.id);
    for (const auto& [engine, voice] : firstOfEngine)
        for (const int note : { 24, 84 })
        {
            INFO (voice << " on " << note);
            auto state = savedState ({ "", [] (juce::ValueTree&) {} });
            state.setProperty (songState::ids::voice, juce::String (voice), nullptr);
            state.setProperty (songState::ids::note, note, nullptr);
            const auto score = render (state);
            REQUIRE (score != nullptr);
            const auto& take = *score->lines.front().withPickup;
            float peak = 0.0f;
            bool finite = true;
            for (const float x : take.channels[0])
            {
                peak = std::max (peak, std::abs (x));
                finite = finite && std::isfinite (x);
            }
            CHECK (finite);
            CHECK (peak > 0.01f);
        }
}
