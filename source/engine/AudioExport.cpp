#include "AudioExport.h"

#include "MidiExport.h"
#include "play/LinePlayer.h"

#include <juce_audio_formats/juce_audio_formats.h>

namespace audioExport
{
    namespace
    {
        constexpr int blockSize = 512;
        constexpr double beatsPerBar = 4.0;

        struct Event
        {
            std::int64_t at = 0;
            rv::MidiNote note;
        };
    }

    juce::AudioBuffer<float> render (const rv::LineScore& score, int baseKey, int latency, float gain)
    {
        const double rate = score.sampleRate;
        const double samplesPerBeat = 60.0 * rate / score.bpm;
        const auto clip = midiExport::arrange (score, baseKey);
        const double loopBeats = midiExport::clipLength (clip);
        const auto loopFrames = static_cast<int> (std::llround (loopBeats * samplesPerBeat));
        constexpr int passes = 3;
        const int total = passes * loopFrames;

        /* the notes on the host's timeline, which runs [latency] ahead of the audio; the clip three times */
        std::vector<Event> events;
        for (int pass = 0; pass < passes; ++pass)
            for (const auto& n : clip)
            {
                const double shift = pass * loopBeats;
                events.push_back ({ std::llround ((n.start + shift) * samplesPerBeat), { 0, n.key, true } });
                events.push_back ({ std::llround ((n.end + shift) * samplesPerBeat), { 0, n.key, false } });
            }
        /* as hosts send them: at the same time, notes stop before notes start */
        std::stable_sort (events.begin(), events.end(), [] (const Event& a, const Event& b) {
            return a.at < b.at || (a.at == b.at && ! a.note.on && b.note.on);
        });

        auto player = std::make_unique<rv::LinePlayer>();
        player->prepare (rate, latency);
        player->baseKey = baseKey;
        juce::AudioBuffer<float> out (2, total);
        out.clear();
        std::vector<rv::MidiNote> block;
        std::size_t next = 0;
        for (int start = 0; start < total; start += blockSize)
        {
            const int frames = std::min (blockSize, total - start);
            const std::int64_t timeline = start + latency;
            block.clear();
            for (; next < events.size() && events[next].at < timeline + frames; ++next)
            {
                auto note = events[next].note;
                note.offset = static_cast<int> (std::max<std::int64_t> (0, events[next].at - timeline));
                block.push_back (note);
            }
            rv::HostTransport transport;
            transport.playing = true;
            transport.bpm = score.bpm;
            transport.ppq = static_cast<double> (timeline) / samplesPerBeat;
            transport.barStartPpq = std::floor (transport.ppq / beatsPerBar) * beatsPerBar;
            float* channels[] = { out.getWritePointer (0, start), out.getWritePointer (1, start) };
            player->process (&score, transport, block.data(), static_cast<int> (block.size()), channels, 2, frames);
        }
        /* the second time round: the pickup from the first, and the ring-out of the first at its start */
        juce::AudioBuffer<float> loop (2, loopFrames);
        for (int ch = 0; ch < 2; ++ch)
            loop.copyFrom (ch, 0, out, ch, loopFrames, loopFrames);
        loop.applyGain (gain);
        return loop;
    }

    juce::File writeTemporary (const rv::LineScore& score, int baseKey, int latency, float gain, const juce::String& name)
    {
        const auto audio = render (score, baseKey, latency, gain);
        const auto folder = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("Robot Vocal");
        folder.createDirectory();
        const auto safe = juce::File::createLegalFileName (name.isEmpty() ? juce::String ("Robot Vocal") : name);
        auto file = folder.getChildFile (safe + " " + juce::String (score.bpm, 1).trimCharactersAtEnd ("0").trimCharactersAtEnd (".") + "bpm.wav");
        file.deleteFile();
        auto fileStream = std::make_unique<juce::FileOutputStream> (file);
        if (! fileStream->openedOk())
            return {};
        std::unique_ptr<juce::OutputStream> stream = std::move (fileStream);
        juce::WavAudioFormat wav;
        const auto options = juce::AudioFormatWriterOptions {}
                                 .withSampleRate (score.sampleRate)
                                 .withNumChannels (2)
                                 .withBitsPerSample (24);
        auto writer = wav.createWriterFor (stream, options);
        if (writer == nullptr)
            return {};
        writer->writeFromAudioSampleBuffer (audio, 0, audio.getNumSamples());
        return file;
    }
}
