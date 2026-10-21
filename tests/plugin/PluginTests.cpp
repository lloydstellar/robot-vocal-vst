#include <PluginEditor.h>
#include <PluginProcessor.h>

#include "engine/MidiExport.h"

#include <catch2/catch_test_macros.hpp>

/* The plugin as a host sees it: state, rendering, MIDI, and the panel. */

namespace
{
    /** Lets the message thread run, so the processor's timer asks for a render and the render lands. */
    void runMessageLoop (int milliseconds) { juce::MessageManager::getInstance()->runDispatchLoopUntil (milliseconds); }

    bool waitForScore (PluginProcessor& plugin, int milliseconds = 10'000)
    {
        for (int waited = 0; waited < milliseconds; waited += 50)
        {
            runMessageLoop (50);
            if (plugin.score() != nullptr && ! plugin.rendering())
                return true;
        }
        return false;
    }

    juce::File outputFolder()
    {
        auto folder = juce::File (RV_ASSETS_DIR).getParentDirectory().getChildFile ("audio");
        folder.createDirectory();
        return folder;
    }
}

TEST_CASE ("the plugin is called Robot Vocal and takes MIDI", "[plugin]")
{
    PluginProcessor plugin;
    CHECK (plugin.getName() == "Robot Vocal");
    CHECK (plugin.acceptsMidi());
    CHECK (plugin.getProgramName (0).isNotEmpty());
}

TEST_CASE ("the plugin reports 150 ms of latency and renders the lyrics in the background", "[plugin]")
{
    PluginProcessor plugin;
    plugin.prepareToPlay (48'000.0, 512);
    CHECK (plugin.getLatencySamples() == 7'200);
    REQUIRE (waitForScore (plugin));
    CHECK (plugin.score()->lines.size() == 4);
    CHECK (plugin.score()->sampleRate == 48'000.0);
}

TEST_CASE ("the state comes back with its lyrics, settings and parameters", "[plugin]")
{
    juce::MemoryBlock saved;
    float level = 0.0f;
    {
        PluginProcessor plugin;
        plugin.song().setProperty (songState::ids::lyrics, "one line\n\nand another", nullptr);
        plugin.song().setProperty (songState::ids::flow, "boombap", nullptr);
        plugin.song().setProperty (songState::ids::baseKey, 48, nullptr);
        plugin.parameters.getParameter ("level")->setValueNotifyingHost (0.5f);
        level = plugin.parameters.getParameter ("level")->getValue();
        plugin.getStateInformation (saved);
    }
    PluginProcessor restored;
    restored.setStateInformation (saved.getData(), static_cast<int> (saved.getSize()));
    CHECK (restored.song()[songState::ids::lyrics].toString() == "one line\n\nand another");
    CHECK (restored.song()[songState::ids::flow].toString() == "boombap");
    CHECK (static_cast<int> (restored.song()[songState::ids::baseKey]) == 48);
    CHECK (restored.parameters.getParameter ("level")->getValue() == level);
}

TEST_CASE ("a note on C1 plays the first line through processBlock", "[plugin]")
{
    PluginProcessor plugin;
    plugin.setPlayConfigDetails (0, 2, 48'000.0, 512);
    plugin.prepareToPlay (48'000.0, 512);
    REQUIRE (waitForScore (plugin));
    juce::AudioBuffer<float> buffer (2, 512);
    float peak = 0.0f;
    for (int block = 0; block < 200; ++block)
    {
        juce::MidiBuffer midi;
        if (block == 0)
            midi.addEvent (juce::MidiMessage::noteOn (1, 36, static_cast<juce::uint8> (100)), 0);
        plugin.processBlock (buffer, midi);
        peak = std::max (peak, buffer.getMagnitude (0, 0, 512));
    }
    CHECK (peak > 0.1f);
}

TEST_CASE ("the MIDI clip has one note per line, a beat before each bar line", "[plugin]")
{
    PluginProcessor plugin;
    plugin.prepareToPlay (48'000.0, 512);
    REQUIRE (waitForScore (plugin));
    const auto notes = midiExport::arrange (*plugin.score(), 36);
    REQUIRE (notes.size() == 4);
    CHECK (notes[0].key == 36);
    CHECK (notes[0].start == 3.0);
    for (std::size_t i = 1; i < notes.size(); ++i)
    {
        CHECK (notes[i].key == 36 + static_cast<int> (i));
        CHECK (notes[i].start == notes[i - 1].end);
        CHECK (std::fmod (notes[i].start + 1.0, 4.0) == 0.0);
    }
    const auto file = midiExport::toMidiFile (notes, 120.0, "Test");
    CHECK (file.getNumTracks() == 1);
}

TEST_CASE ("the panel opens and draws", "[plugin][editor]")
{
    PluginProcessor plugin;
    plugin.prepareToPlay (48'000.0, 512);
    REQUIRE (waitForScore (plugin));
    std::unique_ptr<juce::AudioProcessorEditor> editor (plugin.createEditorAndMakeActive());
    REQUIRE (editor != nullptr);
    runMessageLoop (200);
    const auto image = editor->createComponentSnapshot (editor->getLocalBounds(), true, 1.0f);
    CHECK (image.getWidth() == editor->getWidth());
    juce::FileOutputStream out (outputFolder().getChildFile ("panel.png"));
    if (out.openedOk())
    {
        out.setPosition (0);
        out.truncate();
        juce::PNGImageFormat().writeImageToStream (image, out);
    }
    plugin.editorBeingDeleted (editor.get());
}
