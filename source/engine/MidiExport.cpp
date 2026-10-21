#include "MidiExport.h"

namespace midiExport
{
    namespace
    {
        constexpr int ticksPerQuarter = 960;
        constexpr double beatsPerBar = 4.0;
    }

    std::vector<ClipNote> arrange (const rv::LineScore& score, int baseKey)
    {
        std::vector<ClipNote> out;
        if (score.lines.empty())
            return out;
        /*
         * Whether the pickup of [take] starts after the step the last syllable of
         * the line before starts on, as the renderer decides when a line makes
         * way for the next one: that syllable is cut short, never left out.
         */
        const auto leavesRoom = [] (const rv::LineTake& before, const rv::LineTake& take) {
            if (before.syllables.empty() || take.syllables.empty())
                return true;
            const double lastStep = (before.syllables.back().slot + 1) * beatsPerBar / before.slotsPerBar - before.bars * beatsPerBar;
            const double pickup = take.syllables.front().slot * beatsPerBar / take.slotsPerBar;
            return pickup >= lastStep - 1e-9;
        };

        double bar = 0.0;
        const rv::LineTake* before = nullptr;
        for (int i = 0; i < static_cast<int> (score.lines.size()); ++i)
        {
            const auto& line = score.lines[static_cast<std::size_t> (i)];
            const rv::LineTake* take = line.withPickup.get();
            const double lineBar = bar * beatsPerBar;
            double start = lineBar - 1.0;
            if (i == 0)
                start = lineBar;
            else if (take->pickupSlots > 0 && ! leavesRoom (*before, *take))
            {
                start = lineBar;
                take = line.onBar.get();
            }
            bar += take->bars;
            out.push_back ({ baseKey + i, start, bar * beatsPerBar, i, lineBar });
            before = take;
        }

        /* the first line's pickup in the last beat: round again it comes in on time */
        const auto& first = *score.lines.front().withPickup;
        if (first.pickupSlots > 0 && leavesRoom (*before, first))
            out.push_back ({ baseKey, bar * beatsPerBar - 1.0, bar * beatsPerBar, 0, bar * beatsPerBar });
        return out;
    }

    double clipLength (const std::vector<ClipNote>& notes)
    {
        double end = beatsPerBar;
        for (const auto& n : notes)
            end = std::max (end, n.end);
        return std::ceil (end / beatsPerBar) * beatsPerBar;
    }

    juce::MidiFile toMidiFile (const std::vector<ClipNote>& notes, double bpm, const juce::String& name)
    {
        juce::MidiMessageSequence track;
        auto title = juce::MidiMessage::textMetaEvent (3, name);
        title.setTimeStamp (0);
        track.addEvent (title);
        auto tempo = juce::MidiMessage::tempoMetaEvent (juce::roundToInt (60'000'000.0 / bpm));
        tempo.setTimeStamp (0);
        track.addEvent (tempo);
        auto signature = juce::MidiMessage::timeSignatureMetaEvent (4, 4);
        signature.setTimeStamp (0);
        track.addEvent (signature);
        for (const auto& n : notes)
        {
            track.addEvent (juce::MidiMessage::noteOn (1, n.key, static_cast<juce::uint8> (100)), n.start * ticksPerQuarter);
            track.addEvent (juce::MidiMessage::noteOff (1, n.key), n.end * ticksPerQuarter);
        }
        auto end = juce::MidiMessage::endOfTrack();
        end.setTimeStamp (clipLength (notes) * ticksPerQuarter);
        track.addEvent (end);
        track.updateMatchedPairs();

        juce::MidiFile file;
        file.setTicksPerQuarterNote (ticksPerQuarter);
        file.addTrack (track);
        return file;
    }

    juce::File writeTemporary (const rv::LineScore& score, int baseKey, const juce::String& name)
    {
        const auto folder = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("Robot Vocal");
        folder.createDirectory();
        const auto safe = juce::File::createLegalFileName (name.isEmpty() ? juce::String ("Robot Vocal") : name);
        auto file = folder.getChildFile (safe + " " + juce::String (score.bpm, 1).trimCharactersAtEnd ("0").trimCharactersAtEnd (".") + "bpm.mid");
        file.deleteFile();
        juce::FileOutputStream out (file);
        if (! out.openedOk())
            return {};
        toMidiFile (arrange (score, baseKey), score.bpm, name).writeTo (out);
        return file;
    }
}
