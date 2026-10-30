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

TEST_CASE ("the MIDI clip is a loop: a note per line to the next line's bar line, the first line's pickup at the end", "[plugin]")
{
    PluginProcessor plugin;
    plugin.prepareToPlay (48'000.0, 512);
    REQUIRE (waitForScore (plugin));
    const auto score = plugin.score();
    const auto notes = midiExport::arrange (*score, 36);
    /* four lines, and the pickup of "I am the voice of the machine" round again */
    REQUIRE (notes.size() == 5);
    CHECK (notes[0].key == 36);
    CHECK (notes[0].start == 0.0);
    CHECK (notes[0].bar == 0.0);
    for (std::size_t i = 0; i < 4; ++i)
    {
        INFO ("line " << i + 1);
        CHECK (notes[i].key == 36 + static_cast<int> (i));
        CHECK (std::fmod (notes[i].end, 4.0) == 0.0);
        if (i + 1 < 4)
        {
            /* the next note starts a beat early, or on the bar line when this line leaves no room for a pickup */
            CHECK (notes[i + 1].bar == notes[i].end);
            CHECK ((notes[i + 1].start == notes[i].end - 1.0 || notes[i + 1].start == notes[i].end));
            if (notes[i + 1].start == notes[i].end)
                CHECK (score->lines[i].withPickup->nextKeepsPickup == false);
        }
    }
    const double length = midiExport::clipLength (notes);
    CHECK (length == notes[3].end);
    CHECK (notes[4].key == 36);
    CHECK (notes[4].start == length - 1.0);
    CHECK (notes[4].end == length);
}

namespace
{
    juce::Button* findKey (juce::Component& root, const juce::String& text)
    {
        for (auto* child : root.getChildren())
        {
            if (auto* button = dynamic_cast<juce::Button*> (child); button != nullptr && button->getButtonText() == text)
                return button;
            if (auto* found = findKey (*child, text))
                return found;
        }
        return nullptr;
    }

    /** Every shown control lies inside the control that holds it. */
    void checkInside (juce::Component& parent)
    {
        for (auto* child : parent.getChildren())
        {
            if (! child->isVisible())
                continue;
            INFO (parent.getName() << " holds " << child->getName() << " at " << child->getBoundsInParent().toString());
            CHECK (parent.getLocalBounds().expanded (1).contains (child->getBoundsInParent())); // a scaled child may round up a pixel
            checkInside (*child);
        }
    }

    void writeSnapshot (juce::Component& editor, const juce::String& name)
    {
        const auto image = editor.createComponentSnapshot (editor.getLocalBounds(), true, 1.0f);
        CHECK (image.getWidth() == editor.getWidth());
        juce::FileOutputStream out (outputFolder().getChildFile (name + ".png"));
        if (out.openedOk())
        {
            out.setPosition (0);
            out.truncate();
            juce::PNGImageFormat().writeImageToStream (image, out);
        }
    }
}

TEST_CASE ("the panel opens, every page fits it, and each draws", "[plugin][editor]")
{
    PluginProcessor plugin;
    plugin.prepareToPlay (48'000.0, 512);
    REQUIRE (waitForScore (plugin));
    plugin.song().setProperty (songState::ids::editorWidth, 1200, nullptr);
    std::unique_ptr<juce::AudioProcessorEditor> editor (plugin.createEditorAndMakeActive());
    REQUIRE (editor != nullptr);
    CHECK (editor->getWidth() == 1200);
    CHECK (editor->getHeight() == 792);
    runMessageLoop (200);
    writeSnapshot (*editor, "panel");
    for (const juce::String page : { "WORDS", "STEPS", "VOICE", "EFFECT", "OUT" })
    {
        INFO (page);
        auto* key = findKey (*editor, page);
        REQUIRE (key != nullptr);
        key->triggerClick();
        runMessageLoop (100);
        checkInside (*editor);
        writeSnapshot (*editor, "panel-" + page.toLowerCase());
    }
    /* the largest bank of voices, shown on the VOICE page */
    findKey (*editor, "VOICE")->triggerClick();
    auto* bank = findKey (*editor, "ESPEAK NG");
    REQUIRE (bank != nullptr);
    bank->triggerClick();
    runMessageLoop (100);
    auto* voice = findKey (*editor, "KLATT 5");
    REQUIRE (voice != nullptr);
    for (juce::Component* c = voice; c != editor.get(); c = c->getParentComponent())
        CHECK (c->isVisible());
    checkInside (*editor);
    writeSnapshot (*editor, "panel-voice-espeak");
    plugin.editorBeingDeleted (editor.get());
}

namespace
{
    template <typename Type>
    Type* findChild (juce::Component& root)
    {
        for (auto* child : root.getChildren())
        {
            if (auto* found = dynamic_cast<Type*> (child))
                return found;
            if (auto* found = findChild<Type> (*child))
                return found;
        }
        return nullptr;
    }
}

TEST_CASE ("a click on a step chooses its syllable, and LATER moves it a step", "[plugin][editor][steps]")
{
    PluginProcessor plugin;
    plugin.prepareToPlay (48'000.0, 512);
    REQUIRE (waitForScore (plugin));
    std::unique_ptr<juce::AudioProcessorEditor> editor (plugin.createEditorAndMakeActive());
    REQUIRE (editor != nullptr);
    runMessageLoop (200);
    auto* row = findChild<StepRow> (*editor);
    REQUIRE (row != nullptr);
    REQUIRE (row->onStep != nullptr);

    /* "the" of line 1 starts on step 3 of the first bar */
    const auto& take = *plugin.score()->lines[0].withPickup;
    const auto the = std::find_if (take.syllables.begin(), take.syllables.end(), [] (const rv::TakeSyllable& s) { return s.text == "the"; });
    REQUIRE (the != take.syllables.end());
    REQUIRE (the->slot >= 0);
    row->onStep (the->slot, false);
    runMessageLoop (100);
    auto* later = findKey (*editor, "LATER");
    REQUIRE (later != nullptr);
    CHECK (later->isEnabled());
    later->triggerClick();
    runMessageLoop (100);
    const auto edits = songState::lineEdits (plugin.song(), 0);
    REQUIRE (edits.locks.contains (the->syllable));
    CHECK (edits.locks.at (the->syllable) == the->slot + 1);
    writeSnapshot (*editor, "panel-steps-chosen");
    plugin.editorBeingDeleted (editor.get());
}

TEST_CASE ("FOLLOW starts on and its switch keeps its place in the song", "[plugin][editor]")
{
    PluginProcessor plugin;
    plugin.prepareToPlay (48'000.0, 512);
    REQUIRE (waitForScore (plugin));
    CHECK (static_cast<bool> (plugin.song()[songState::ids::follow]));
    std::unique_ptr<juce::AudioProcessorEditor> editor (plugin.createEditorAndMakeActive());
    REQUIRE (editor != nullptr);
    auto* follow = findChild<SlideSwitch> (*editor);
    REQUIRE (follow != nullptr);
    CHECK (follow->getToggleState());
    follow->triggerClick();
    runMessageLoop (200);
    CHECK_FALSE (static_cast<bool> (plugin.song()[songState::ids::follow]));
    CHECK_FALSE (plugin.rendering());
    writeSnapshot (*editor, "panel-follow-off");

    /* a clip dragged for other lines: the panel asks for it again */
    plugin.song().setProperty (songState::ids::draggedClip, "4-20 36:3-4", nullptr);
    runMessageLoop (200);
    CHECK_FALSE (plugin.rendering());
    writeSnapshot (*editor, "panel-clip-outdated");
    plugin.editorBeingDeleted (editor.get());
}

TEST_CASE ("the KEYS list shows the pickup of the score rendered after a change of flow", "[plugin][editor]")
{
    PluginProcessor plugin;
    plugin.prepareToPlay (48'000.0, 512);
    REQUIRE (waitForScore (plugin));
    std::unique_ptr<juce::AudioProcessorEditor> editor (plugin.createEditorAndMakeActive());
    REQUIRE (editor != nullptr);
    runMessageLoop (200);
    auto* keys = findChild<KeyList> (*editor);
    REQUIRE (keys != nullptr);
    REQUIRE (keys->shownRows().size() == 4);
    CHECK (keys->shownRows()[0].info == "PICKUP 2  1 BAR");

    /* ELECTRO 3+3+2 starts the first line on the bar line, once it is rendered */
    plugin.song().setProperty (songState::ids::flow, "electro332", nullptr);
    for (int waited = 0; waited < 10'000 && plugin.score()->lines[0].withPickup->pickupSlots != 0; waited += 50)
        runMessageLoop (50);
    REQUIRE (plugin.score()->lines[0].withPickup->pickupSlots == 0);
    runMessageLoop (100);
    CHECK (keys->shownRows()[0].info == "1 BAR");
    plugin.editorBeingDeleted (editor.get());
}
