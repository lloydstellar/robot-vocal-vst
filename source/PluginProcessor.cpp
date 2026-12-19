#include "PluginProcessor.h"

#include "PluginEditor.h"

#include "voice/kitten/Kitten.h"
#include "voice/native/NativeVoices.h"

#include <BinaryData.h>

namespace
{
    /** The lexicon and the lyrics parser, shared by every instance in the host: 2.7 MB, read once. */
    std::shared_ptr<const rv::Lyrics> sharedLyrics()
    {
        static const auto lyrics = [] {
            const auto* data = reinterpret_cast<const std::uint8_t*> (BinaryData::cmudict_bin);
            std::vector<std::uint8_t> bytes (data, data + BinaryData::cmudict_binSize);
            return std::make_shared<const rv::Lyrics> (std::make_shared<const rv::Lexicon> (std::move (bytes)));
        }();
        return lyrics;
    }

    /**
     * eSpeak NG reads its data from files, which the build puts in the Resources
     * folder of the plugin bundle: next to the Contents/<platform> folder of the
     * binary in a VST3 or AU, next to the binary in an LV2. The tests read them
     * from the source tree.
     */
    juce::String espeakDataPath()
    {
        const auto binary = juce::File::getSpecialLocation (juce::File::currentExecutableFile);
        const auto bundled = binary.getParentDirectory().getParentDirectory().getChildFile ("Resources").getChildFile ("espeak-ng-data");
        if (bundled.getChildFile ("phondata").existsAsFile())
            return bundled.getFullPathName();
        const auto besideBinary = binary.getParentDirectory().getChildFile ("Resources").getChildFile ("espeak-ng-data");
        if (besideBinary.getChildFile ("phondata").existsAsFile())
            return besideBinary.getFullPathName();
       #ifdef RV_ESPEAK_DATA
        return RV_ESPEAK_DATA;
       #else
        return bundled.getFullPathName();
       #endif
    }

    /** SPELLER II's model and runtime, which the build puts next to the eSpeak NG data; the tests read them from the build tree. */
    juce::String kittenDataPath()
    {
        const auto binary = juce::File::getSpecialLocation (juce::File::currentExecutableFile);
        for (const auto& resources : { binary.getParentDirectory().getParentDirectory().getChildFile ("Resources"), binary.getParentDirectory().getChildFile ("Resources") })
            if (resources.getChildFile ("kitten").getChildFile ("model.int8.onnx").existsAsFile())
                return resources.getChildFile ("kitten").getFullPathName();
       #ifdef RV_KITTEN_DATA
        return RV_KITTEN_DATA;
       #else
        return binary.getParentDirectory().getParentDirectory().getChildFile ("Resources").getChildFile ("kitten").getFullPathName();
       #endif
    }

    /**
     * How long to wait after the last change before rendering it: after a key
     * typed in the lyrics, a change of tempo or automation from the host long
     * enough that the next one does not start a render each, after a click
     * hardly at all.
     */
    constexpr double settleMsTyping = 250.0, settleMsClick = 40.0;

    /** The example beat under PREVIEW, below the voice. */
    constexpr float beatGain = 0.5f;
}

PluginProcessor::PluginProcessor()
    : AudioProcessor (BusesProperties().withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      parameters (*this, nullptr, "Parameters", hostParameters::layout()),
      lyricsParser (sharedLyrics()),
      state (songState::createDefault()),
      worker (lyricsParser, scores),
      hostLink (parameters, state)
{
    const auto espeakData = espeakDataPath().toStdString();
    rv::native::setEspeakDataPath (espeakData);
    espeakFound = rv::native::espeakDataReadable (espeakData);
    rv::kitten::setDataPath (kittenDataPath().toStdString());
    level = parameters.getRawParameterValue ("level");
    hostLink.takeSong();
    notes.reserve (1024);
    previewNotes.reserve (256);
    state.addListener (this);
    startTimerHz (20);
}

PluginProcessor::~PluginProcessor()
{
    stopTimer();
    state.removeListener (this);
}

void PluginProcessor::prepareToPlay (double sampleRate, int)
{
    const auto latency = static_cast<int> (std::lround (latencySeconds * sampleRate));
    setLatencySamples (latency);
    player.prepare (sampleRate, latency);
    previewPlayer.prepare (sampleRate, latency);
    beatPlayer.prepare (sampleRate);
    preparedRate = sampleRate;
}

void PluginProcessor::releaseResources() {}

bool PluginProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto out = layouts.getMainOutputChannelSet();
    return out == juce::AudioChannelSet::stereo() || out == juce::AudioChannelSet::mono();
}

void PluginProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;
    buffer.clear();
    adoptRestoredMemory();

    rv::HostTransport transport;
    if (auto* head = getPlayHead())
        if (const auto position = head->getPosition())
        {
            transport.playing = position->getIsPlaying();
            if (const auto bpm = position->getBpm())
                transport.bpm = *bpm;
            if (const auto ppq = position->getPpqPosition())
                transport.ppq = *ppq;
            if (const auto bar = position->getPpqPositionOfLastBarStart())
                transport.barStartPpq = *bar;
            if (const auto signature = position->getTimeSignature(); signature && signature->denominator > 0)
                transport.barQuarters = signature->numerator * 4.0 / signature->denominator;
            if (position->getIsLooping())
                if (const auto loop = position->getLoopPoints())
                {
                    transport.loopStart = loop->ppqStart;
                    transport.loopEnd = loop->ppqEnd;
                }
        }
    hostBpm = transport.bpm;
    hostPpq = transport.ppq;
    hostPlaying = transport.playing;

    /* an export runs faster than real time: render for this tempo now and wait for it */
    if (isNonRealtime())
    {
        const auto* latest = scores.latest();
        if (latest == nullptr || std::abs (latest->bpm - transport.bpm) > 1e-6 || worker.busy())
        {
            if (std::abs (worker.requestedBpm() - transport.bpm) > 1e-6)
            {
                std::optional<rv::ScoreRequest> request;
                {
                    const std::scoped_lock lock (requestMutex);
                    request = lastRequest;
                }
                if (request)
                {
                    request->bpm = request->song.bpm = transport.bpm;
                    worker.request (std::move (*request));
                }
            }
            worker.waitUntilIdle (60'000);
        }
    }

    notes.clear();
    for (const auto metadata : midi)
    {
        const auto message = metadata.getMessage();
        if (message.isNoteOn())
            notes.push_back ({ metadata.samplePosition, message.getNoteNumber(), true });
        else if (message.isNoteOff())
            notes.push_back ({ metadata.samplePosition, message.getNoteNumber(), false });
        else if (message.isAllNotesOff() || message.isAllSoundOff())
            for (int key = 0; key < 128 && notes.size() < notes.capacity(); ++key)
                notes.push_back ({ metadata.samplePosition, key, false });
        if (notes.size() == notes.capacity())
            break;
    }
    midi.clear();

    player.baseKey = baseKeyCache.load();
    player.process (scores.latest(), transport, notes.data(), static_cast<int> (notes.size()),
        buffer.getArrayOfWritePointers(), buffer.getNumChannels(), buffer.getNumSamples());
    /* the clip itself plays when the host plays: PREVIEW stops */
    if (transport.playing)
        previewWanted = false;
    buffer.applyGain (juce::Decibels::decibelsToGain (level->load(), -60.0f));
    renderPreview (buffer, transport.bpm);
    copyMemoryOut();
}

void PluginProcessor::renderPreview (juce::AudioBuffer<float>& buffer, double bpm)
{
    const auto* score = scores.latest();
    const bool wanted = previewWanted.load() && score != nullptr && ! score->songNotes.empty() && score->loopEnd > score->loopStart;
    const int frames = buffer.getNumSamples();
    if (wanted && ! previewRunning)
        previewBeat = score->loopStart - 1.0; // a beat before the loop: the first line comes in with its pickup
    previewRunning = wanted;

    rv::HostTransport transport;
    transport.bpm = bpm;
    previewNotes.clear();
    const double samplesPerBeat = 60.0 * preparedRate.load() / bpm;
    /* the beat under it, where the voice is heard: a latency after the notes */
    const auto latencyBeats = getLatencySamples() / samplesPerBeat;
    beatPlayer.process (*beatPattern.load(), previewRunning, previewBeat - latencyBeats, samplesPerBeat, beatSwing.load(), beatGain,
        buffer.getArrayOfWritePointers(), buffer.getNumChannels(), frames);
    if (previewRunning)
    {
        const double from = previewBeat;
        const double to = from + frames / samplesPerBeat;
        const double loop = score->loopEnd - score->loopStart;
        const auto add = [&] (double beat, int line, bool on) {
            if (beat >= from && beat < to && previewNotes.size() < previewNotes.capacity())
                previewNotes.push_back ({ static_cast<int> ((beat - from) * samplesPerBeat), line, on });
        };
        /* the clip's notes in this block: those before the loop once, the others every time round */
        const int round = static_cast<int> (std::floor ((from - score->loopStart) / loop));
        for (const auto& n : score->songNotes)
        {
            if (n.start < score->loopStart)
            {
                add (n.start, n.line, true);
                add (n.end, n.line, false);
                continue;
            }
            for (int k = std::max (0, round - 1); k <= round + 1; ++k)
            {
                add (n.start + k * loop, n.line, true);
                add (n.end + k * loop, n.line, false);
            }
        }
        /* as hosts send them: at the same time, notes stop before notes start */
        std::sort (previewNotes.begin(), previewNotes.end(), [] (const rv::MidiNote& a, const rv::MidiNote& b) {
            return a.offset < b.offset || (a.offset == b.offset && ! a.on && b.on);
        });
        transport.playing = true;
        transport.ppq = from;
        transport.barStartPpq = std::floor (from / 4.0) * 4.0;
        previewBeat = to;
    }
    previewPlayer.baseKey = 0;
    previewPlayer.process (score, transport, previewNotes.data(), static_cast<int> (previewNotes.size()),
        buffer.getArrayOfWritePointers(), buffer.getNumChannels(), frames);
}

void PluginProcessor::copyMemoryOut()
{
    const auto& memory = player.memory;
    if (memory.changes() == memorySeen)
        return;
    memorySeen = memory.changes();
    memorySequence.fetch_add (1, std::memory_order_acq_rel);
    const int count = memory.size();
    for (int i = 0; i < count; ++i)
        memoryCopy[static_cast<std::size_t> (i)] = memory.at (i);
    memoryCopyCount.store (count, std::memory_order_relaxed);
    memorySequence.fetch_add (1, std::memory_order_acq_rel);
}

std::vector<rv::NoteMemory::Entry> PluginProcessor::memorySnapshot() const
{
    for (int attempt = 0; attempt < 100; ++attempt)
    {
        const auto before = memorySequence.load (std::memory_order_acquire);
        if (before % 2 == 1)
        {
            juce::Thread::yield();
            continue;
        }
        const int count = memoryCopyCount.load (std::memory_order_relaxed);
        std::vector<rv::NoteMemory::Entry> out (memoryCopy.begin(), memoryCopy.begin() + count);
        if (memorySequence.load (std::memory_order_acquire) == before)
            return out;
    }
    return {};
}

void PluginProcessor::adoptRestoredMemory()
{
    if (! memoryToRestore.load())
        return;
    const juce::SpinLock::ScopedTryLockType lock (restoreLock);
    if (! lock.isLocked())
        return;
    player.memory.clear();
    for (const auto& e : restoredMemory)
        player.memory.add (e);
    memoryToRestore = false;
}

juce::AudioProcessorEditor* PluginProcessor::createEditor() { return new PluginEditor (*this); }

void PluginProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    auto saved = state.createCopy();
    auto memory = saved.getChildWithName (songState::ids::memory);
    memory.removeAllChildren (nullptr);
    for (const auto& e : memorySnapshot())
        memory.appendChild (juce::ValueTree (songState::ids::entry, {
                                { songState::ids::key, e.key },
                                { songState::ids::start, e.start },
                                { songState::ids::end, e.end },
                            }),
            nullptr);
    saved.appendChild (parameters.copyState(), nullptr);
    if (const auto xml = saved.createXml())
        copyXmlToBinary (*xml, destData);
}

void PluginProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    const auto xml = getXmlFromBinary (data, sizeInBytes);
    if (xml == nullptr || ! xml->hasTagName (songState::ids::root.toString()))
        return;
    auto loaded = juce::ValueTree::fromXml (*xml);
    if (const auto params = loaded.getChildWithName (parameters.state.getType()); params.isValid())
    {
        parameters.replaceState (params.createCopy());
        loaded.removeChild (params, nullptr);
    }
    songState::repair (loaded);

    std::vector<rv::NoteMemory::Entry> memory;
    for (const auto& e : loaded.getChildWithName (songState::ids::memory))
        memory.push_back ({ static_cast<int> (e[songState::ids::key]), static_cast<double> (e[songState::ids::start]), static_cast<double> (e[songState::ids::end]) });
    {
        const juce::SpinLock::ScopedLockType lock (restoreLock);
        restoredMemory = std::move (memory);
        memoryToRestore = true;
    }
    loaded.getChildWithName (songState::ids::memory).removeAllChildren (nullptr);
    const juce::ScopedValueSetter<bool> loading (loadingState, true);
    state.copyPropertiesAndChildrenFrom (loaded, nullptr);
    hostLink.takeSong();
}

void PluginProcessor::valueTreePropertyChanged (juce::ValueTree& tree, const juce::Identifier& property)
{
    /* the host's project holds the song, the window's size with it: tell the host it changed, so it asks to save it */
    if (! loadingState)
        updateHostDisplay (ChangeDetails().withNonParameterStateChanged (true));
    if (tree == state && ! loadingState)
    {
        /* the slots of another flow mean something else: every line is placed again */
        if (property == songState::ids::flow)
            songState::clearPlacements (state);
        hostLink.songChanged (property);
    }
    if (tree == state && property == songState::ids::lyrics)
        songState::matchLines (state, lyricsParser.get());
    if (property == songState::ids::baseKey)
    {
        /* which key plays which line changes nothing in the sound */
        baseKeyCache = static_cast<int> (state[songState::ids::baseKey]);
        return;
    }
    if (property == songState::ids::editorWidth || property == songState::ids::follow || property == songState::ids::draggedClip)
        return;
    changedAt = juce::Time::getMillisecondCounterHiRes();
    /* typing, and automation that may glide through values, wait for the last change */
    settleMs = property == songState::ids::lyrics || hostLink.fromHost() ? settleMsTyping : settleMsClick;
    renderWanted = true;
}

void PluginProcessor::timerCallback()
{
    hostLink.readHost();
    scores.collect (std::min (player.oldestGenerationInUse(), previewPlayer.oldestGenerationInUse()));
    if (preparedRate.load() <= 0.0)
        return;
    const auto now = juce::Time::getMillisecondCounterHiRes();
    const double bpm = hostBpm.load();
    if (std::abs (bpm - lastSeenBpm) > 1e-9)
    {
        lastSeenBpm = bpm;
        changedAt = now;
        settleMs = settleMsTyping;
        renderWanted = true;
    }
    if (std::abs (worker.requestedRate() - preparedRate.load()) > 1e-9)
        renderWanted = true;
    const auto& flow = rv::FlowPreset::byId (state[songState::ids::flow].toString().toStdString());
    beatPattern = &rv::beats::BeatPattern::byId (flow.beat);
    beatSwing = flow.swing;
    if (renderWanted && now - changedAt >= settleMs)
        requestRender();
}

void PluginProcessor::requestRender()
{
    renderWanted = false;
    baseKeyCache = static_cast<int> (state[songState::ids::baseKey]);
    auto request = songState::toRequest (state, hostBpm.load(), preparedRate.load());
    {
        const std::scoped_lock lock (requestMutex);
        lastRequest = request;
    }
    worker.request (std::move (request));
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new PluginProcessor(); }
