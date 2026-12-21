#include <PluginEditor.h>
#include <PluginProcessor.h>

#include "engine/LineFit.h"
#include "engine/MidiExport.h"
#include "engine/LiveClip.h"
#include "score/Scale.h"

#include <catch2/catch_test_macros.hpp>

/* The plugin as a host sees it: state, rendering, MIDI, and the panel. */

namespace
{
    /** Lets the message thread run, so the processor's timer asks for a render and the render lands. */
    void runMessageLoop (int milliseconds) { juce::MessageManager::getInstance()->runDispatchLoopUntil (milliseconds); }

    /** Runs the message loop until [done] holds, for at most [milliseconds]: on a busy machine the message thread can lag behind. */
    template <typename Condition>
    bool runMessageLoopUntil (Condition done, int milliseconds = 2'000)
    {
        for (int waited = 0; waited < milliseconds && ! done(); waited += 20)
            runMessageLoop (20);
        return done();
    }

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

    /** PICKUP on and the lyrics new songs had in 0.1, whose first line has a pickup ("I"). */
    void startWithPickups (PluginProcessor& plugin)
    {
        plugin.song().setProperty (songState::ids::pickup, true, nullptr);
        plugin.song().setProperty (songState::ids::lyrics,
            "I am the voice of the machine\nEvery word right on the beat\nTurn the dial, push the key\nRobot vocal, talk to me", nullptr);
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

TEST_CASE ("a new instance plays at the current version, a song saved by 0.1 keeps version 1", "[plugin][compat]")
{
    CHECK (static_cast<int> (PluginProcessor().song()[songState::ids::version]) == songState::currentVersion);
    CHECK (songState::currentVersion > 1);

    /* a song as 0.1 saved it */
    juce::MemoryBlock old;
    {
        PluginProcessor plugin;
        plugin.song().setProperty (songState::ids::version, 1, nullptr);
        plugin.getStateInformation (old);
    }
    juce::MemoryBlock again;
    {
        PluginProcessor plugin;
        plugin.setStateInformation (old.getData(), static_cast<int> (old.getSize()));
        CHECK (static_cast<int> (plugin.song()[songState::ids::version]) == 1);
        plugin.song().setProperty (songState::ids::lyrics, "edited after the update", nullptr);
        plugin.getStateInformation (again);
    }
    PluginProcessor plugin;
    plugin.setStateInformation (again.getData(), static_cast<int> (again.getSize()));
    CHECK (static_cast<int> (plugin.song()[songState::ids::version]) == 1);
}

TEST_CASE ("a new instance starts without pickups, a song saved by 0.1 keeps them", "[plugin][compat]")
{
    CHECK_FALSE (static_cast<bool> (PluginProcessor().song()[songState::ids::pickup]));

    /* a song as 0.1 saved it: version 1, and no word about pickups */
    juce::MemoryBlock old;
    {
        PluginProcessor plugin;
        plugin.song().setProperty (songState::ids::version, 1, nullptr);
        plugin.song().removeProperty (songState::ids::pickup, nullptr);
        plugin.getStateInformation (old);
    }
    PluginProcessor plugin;
    plugin.setStateInformation (old.getData(), static_cast<int> (old.getSize()));
    CHECK (static_cast<bool> (plugin.song()[songState::ids::pickup]));
    CHECK (songState::toRequest (plugin.song(), 120.0, 48'000.0).pickups);

    /* switched off by hand, it stays off */
    plugin.song().setProperty (songState::ids::pickup, false, nullptr);
    juce::MemoryBlock again;
    plugin.getStateInformation (again);
    PluginProcessor reloaded;
    reloaded.setStateInformation (again.getData(), static_cast<int> (again.getSize()));
    CHECK_FALSE (static_cast<bool> (reloaded.song()[songState::ids::pickup]));
}

namespace
{
    /** Counts the host's notes that the plugin's state changed outside its parameters. */
    struct StateChanges : juce::AudioProcessorListener
    {
        void audioProcessorParameterChanged (juce::AudioProcessor*, int, float) override {}
        void audioProcessorChanged (juce::AudioProcessor*, const ChangeDetails& details) override { count += details.nonParameterStateChanged ? 1 : 0; }
        int count = 0;
    };
}

TEST_CASE ("the host hears that the song changed, so it asks to save it, but not that a state was loaded", "[plugin]")
{
    PluginProcessor plugin;
    juce::MemoryBlock saved;
    plugin.getStateInformation (saved);
    StateChanges changes;
    plugin.addListener (&changes);
    plugin.song().setProperty (songState::ids::lyrics, "one line", nullptr);
    CHECK (changes.count > 0);
    changes.count = 0;
    plugin.setStateInformation (saved.getData(), static_cast<int> (saved.getSize()));
    CHECK (changes.count == 0);
    plugin.removeListener (&changes);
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
    startWithPickups (plugin);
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

    template <typename Type>
    void findAll (juce::Component& root, std::vector<Type*>& out)
    {
        for (auto* child : root.getChildren())
        {
            if (auto* found = dynamic_cast<Type*> (child))
                out.push_back (found);
            findAll<Type> (*child, out);
        }
    }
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
    for (const juce::String page : { "WORDS", "STEPS", "FLOW", "VOICE", "EFFECT" })
    {
        INFO (page);
        auto* key = findKey (*editor, page);
        REQUIRE (key != nullptr);
        key->triggerClick();
        runMessageLoop (100);
        checkInside (*editor);
        writeSnapshot (*editor, "panel-" + page.toLowerCase());
    }
    /* a voice chosen by the host: the VOICE page opens its bank and shows it */
    findKey (*editor, "VOICE")->triggerClick();
    plugin.song().setProperty (songState::ids::voice, "espeak/klatt5", nullptr);
    runMessageLoop (100);
    std::vector<Browser*> browsers;
    findAll<Browser> (*editor, browsers);
    Browser* voices = nullptr;
    for (auto* b : browsers)
        if (b->getTooltip().startsWith ("The voice that raps the lyrics"))
            voices = b;
    REQUIRE (voices != nullptr);
    CHECK (voices->openedFolder() == "ESPEAK NG");
    CHECK_FALSE (voices->itemArea ("espeak/klatt5").isEmpty());
    checkInside (*editor);
    writeSnapshot (*editor, "panel-voice-espeak");
    plugin.editorBeingDeleted (editor.get());
}

TEST_CASE ("a new window opens at a size of the list that fits the screen, a saved one at its own size", "[plugin][editor]")
{
    using namespace windowSize;
    /* a 1920 x 1080 laptop with Windows at 150 %, and a screen of that size at 100 % */
    const juce::Rectangle<int> laptop (0, 0, 1280, 672), screen (0, 0, 1920, 1040);
    CHECK (fitting (1000, screen) == 1000);
    CHECK (fitting (1137, screen) == 1137);
    CHECK (fitting (1000, laptop) == 900);
    CHECK (fitting (2000, laptop) == 900);
    CHECK (fitting (1000, { 0, 0, 640, 480 }) == 750);

    PluginProcessor plugin;
    {
        /* the size last chosen on this computer, so any of the list */
        std::unique_ptr<juce::AudioProcessorEditor> editor (plugin.createEditorAndMakeActive());
        REQUIRE (editor != nullptr);
        const int width = plugin.song()[songState::ids::editorWidth];
        CHECK (width == editor->getWidth());
        CHECK (width >= widths.front());
        CHECK (width <= widths.back());
        CHECK (editor->getHeight() == heightFor (width));
        plugin.editorBeingDeleted (editor.get());
    }
    plugin.song().setProperty (songState::ids::editorWidth, 1100, nullptr);
    std::unique_ptr<juce::AudioProcessorEditor> editor (plugin.createEditorAndMakeActive());
    REQUIRE (editor != nullptr);
    CHECK (editor->getWidth() == 1100);

    /* a set loaded while the window is open brings its size */
    juce::MemoryBlock saved;
    {
        PluginProcessor other;
        other.song().setProperty (songState::ids::editorWidth, 1250, nullptr);
        other.getStateInformation (saved);
    }
    plugin.setStateInformation (saved.getData(), static_cast<int> (saved.getSize()));
    CHECK (editor->getWidth() == 1250);
    CHECK (editor->getHeight() == heightFor (1250));
    plugin.editorBeingDeleted (editor.get());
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

TEST_CASE ("a syllable on the step row moves by a drag, turns by the wheel and stretches by its right edge", "[plugin][editor][steps]")
{
    PluginProcessor plugin;
    plugin.prepareToPlay (48'000.0, 512);
    REQUIRE (waitForScore (plugin));
    std::unique_ptr<juce::AudioProcessorEditor> editor (plugin.createEditorAndMakeActive());
    REQUIRE (editor != nullptr);
    runMessageLoop (200);
    auto* row = findChild<StepRow> (*editor);
    REQUIRE (row != nullptr);

    const auto event = [row] (juce::Point<float> at, juce::Point<float> downAt, bool dragged) {
        return juce::MouseEvent (juce::Desktop::getInstance().getMainMouseSource(), at, {}, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, row, row,
                                 juce::Time::getCurrentTime(), downAt, juce::Time::getCurrentTime(), 1, dragged);
    };
    const auto dragFrom = [&] (juce::Point<float> down, juce::Point<float> to) {
        row->mouseDown (event (down, down, false));
        row->mouseDrag (event (to, down, true));
        row->mouseUp (event (to, down, true));
    };
    const auto settle = [&] {
        runMessageLoop (150);
        REQUIRE (waitForScore (plugin));
        runMessageLoop (150);
    };

    /* "the" of line 1, in the first bar: dragged a step earlier, it is locked there with a free step after it */
    const auto& take = *plugin.score()->lines[0].withPickup;
    const auto the = std::find_if (take.syllables.begin(), take.syllables.end(), [] (const rv::TakeSyllable& s) { return s.text == "the"; });
    REQUIRE (the != take.syllables.end());
    REQUIRE (the->slot >= 0);
    const int syllable = the->syllable;
    const int from = 4 + the->slot;
    REQUIRE (row->moveRoom != nullptr);
    const auto [lowest, highest] = row->moveRoom (from);
    const int to = from - 1;
    REQUIRE (to >= lowest);
    REQUIRE (highest >= from);
    dragFrom (row->keyArea (from).getCentre(), row->keyArea (to).getCentre());
    settle();
    auto edits = songState::lineEdits (plugin.song(), 0);
    REQUIRE (edits.locks.contains (syllable));
    CHECK (edits.locks.at (syllable) == to - 4);

    /* two clicks of the wheel up: two semitones */
    juce::MouseWheelDetails wheel {};
    wheel.deltaY = 1.0f;
    const auto over = row->keyArea (to).getCentre();
    row->mouseWheelMove (event (over, over, false), wheel);
    row->mouseWheelMove (event (over, over, false), wheel);
    settle();
    edits = songState::lineEdits (plugin.song(), 0);
    REQUIRE (edits.notes.contains (syllable));
    CHECK (edits.notes.at (syllable) == 2);

    /* its right edge dragged to the last step it may reach: it holds up to there */
    REQUIRE (row->reach != nullptr);
    const int last = row->reach (to);
    REQUIRE (last > to);
    const auto edge = row->keyArea (to).getTopRight().translated (-StepRow::edgeWidth / 2.0f, row->keyArea (to).getHeight() / 2.0f);
    dragFrom (edge, row->keyArea (last).getCentre());
    settle();
    edits = songState::lineEdits (plugin.song(), 0);
    REQUIRE (edits.holds.contains (syllable));
    CHECK (edits.holds.at (syllable) == last - to + 1);
    CHECK (edits.locks.at (syllable) == to - 4);
    writeSnapshot (*editor, "panel-steps-gestures");
    plugin.editorBeingDeleted (editor.get());
}

TEST_CASE ("the help line gives the next step while the mouse points at nothing", "[plugin][editor]")
{
    PluginProcessor plugin;
    plugin.prepareToPlay (48'000.0, 512);
    REQUIRE (waitForScore (plugin));
    std::unique_ptr<juce::AudioProcessorEditor> editor (plugin.createEditorAndMakeActive());
    REQUIRE (editor != nullptr);
    auto* panel = findChild<PanelView> (*editor);
    REQUIRE (panel != nullptr);
    runMessageLoopUntil ([panel] { return panel->helpLine().startsWith ("To start"); });
    CHECK (panel->helpLine().startsWith ("To start: drag DRAG MIDI CLIP"));
    writeSnapshot (*editor, "panel-next-step");

    /* the clip in the host plays these lines */
    plugin.song().setProperty (songState::ids::draggedClip, liveClip::signature (*plugin.score(), plugin.song()[songState::ids::baseKey]), nullptr);
    runMessageLoopUntil ([panel] { return panel->helpLine().startsWith ("Point at any key"); });
    CHECK (panel->helpLine().startsWith ("Point at any key"));

    /* a clip dragged for other lines: the drag key asks for it again, at once */
    plugin.song().setProperty (songState::ids::draggedClip, "4-20 36:3-4", nullptr);
    runMessageLoopUntil ([&editor] { return findKey (*editor, "DRAG AGAIN") != nullptr; });
    runMessageLoop (100);
    CHECK (panel->helpLine().startsWith ("The lines changed"));
    CHECK (findKey (*editor, "DRAG AGAIN") != nullptr);
    CHECK (findKey (*editor, "DRAG MIDI CLIP") == nullptr);

    /* dragged again */
    plugin.song().setProperty (songState::ids::draggedClip, liveClip::signature (*plugin.score(), plugin.song()[songState::ids::baseKey]), nullptr);
    runMessageLoopUntil ([&editor] { return findKey (*editor, "DRAG MIDI CLIP") != nullptr; });
    CHECK (findKey (*editor, "DRAG MIDI CLIP") != nullptr);
    plugin.editorBeingDeleted (editor.get());
}

TEST_CASE ("the amounts on the EFFECT page are off without their effect, and set the song", "[plugin][editor]")
{
    PluginProcessor plugin;
    plugin.prepareToPlay (48'000.0, 512);
    REQUIRE (waitForScore (plugin));
    std::unique_ptr<juce::AudioProcessorEditor> editor (plugin.createEditorAndMakeActive());
    REQUIRE (editor != nullptr);
    findKey (*editor, "EFFECT")->triggerClick();
    runMessageLoop (100);
    std::vector<Knob*> knobs;
    findAll<Knob> (*editor, knobs);
    const auto named = [&knobs] (const juce::String& help) -> Knob* {
        for (auto* k : knobs)
            if (k->getTooltip().startsWith (help))
                return k;
        return nullptr;
    };
    auto* robotMix = named ("ROBOT MIX");
    auto* spaceTime = named ("SPACE TIME");
    REQUIRE (robotMix != nullptr);
    REQUIRE (spaceTime != nullptr);
    CHECK_FALSE (robotMix->isEnabled());
    CHECK_FALSE (spaceTime->isEnabled());

    plugin.song().setProperty (songState::ids::effect, "exterminator", nullptr);
    plugin.song().setProperty (songState::ids::motion, "autopan", nullptr);
    plugin.song().setProperty (songState::ids::space, "dub", nullptr);
    runMessageLoop (200);
    CHECK (robotMix->isEnabled());
    CHECK (spaceTime->isEnabled());
    robotMix->setSelected ("60");
    robotMix->onChange ("60");
    spaceTime->onChange ("200");
    CHECK (static_cast<double> (plugin.song()[songState::ids::robotMix]) == 0.6);
    CHECK (static_cast<double> (plugin.song()[songState::ids::spaceTime]) == 2.0);
    runMessageLoop (200);
    checkInside (*editor);
    writeSnapshot (*editor, "panel-effect-amounts");
    plugin.editorBeingDeleted (editor.get());
}

TEST_CASE ("a project keeps the settings the panel no longer shows, also when every page of it is opened", "[plugin][editor][compat]")
{
    namespace ids = songState::ids;
    juce::MemoryBlock saved;
    {
        PluginProcessor before;
        auto& song = before.song();
        song.setProperty (ids::lyrics, "one two three four\nfive six seven eight", nullptr);
        song.setProperty (ids::keyNotes, rv::scale::major (4), nullptr);
        song.setProperty (ids::baseKey, 48, nullptr);
        song.setProperty (ids::feel, 0.15, nullptr);
        song.setProperty (ids::gate, 0.75, nullptr);
        song.setProperty (ids::editorWidth, 1100, nullptr);
        auto edits = songState::lineEdits (song, 1);
        edits.flow = "boombap";
        edits.locks = { { 0, 1 }, { 1, 4 }, { 2, 8 }, { 3, 12 } };
        songState::setLineEdits (song, 1, edits);
        before.getStateInformation (saved);
    }
    PluginProcessor plugin;
    plugin.setStateInformation (saved.getData(), static_cast<int> (saved.getSize()));
    plugin.prepareToPlay (48'000.0, 512);
    REQUIRE (waitForScore (plugin));
    const auto loaded = plugin.song().createCopy();
    std::unique_ptr<juce::AudioProcessorEditor> editor (plugin.createEditorAndMakeActive());
    REQUIRE (editor != nullptr);
    CHECK (editor->getWidth() == 1100);
    for (const juce::String page : { "WORDS", "STEPS", "FLOW", "VOICE", "EFFECT" })
    {
        findKey (*editor, page)->triggerClick();
        runMessageLoop (100);
    }
    CHECK (plugin.song().isEquivalentTo (loaded));

    const auto request = songState::toRequest (plugin.song(), 120.0, 48'000.0);
    CHECK (request.song.key == rv::scale::major (4));
    CHECK (request.song.feel == 0.15);
    CHECK (request.song.gate == 0.75);
    REQUIRE (request.song.lines.size() == 2);
    CHECK (request.song.lines[1].flow == "boombap");
    CHECK (request.song.lines[1].locks == std::map<int, int> { { 0, 1 }, { 1, 4 }, { 2, 8 }, { 3, 12 } });
    CHECK (static_cast<int> (plugin.song()[ids::baseKey]) == 48);
    plugin.editorBeingDeleted (editor.get());
}

TEST_CASE ("a flow chosen on the FLOW page is for every line, one set by the host leaves a line its own", "[plugin][editor][compat]")
{
    namespace ids = songState::ids;
    PluginProcessor plugin;
    plugin.prepareToPlay (48'000.0, 512);
    REQUIRE (waitForScore (plugin));
    auto edits = songState::lineEdits (plugin.song(), 1);
    edits.flow = "boombap";
    edits.notes = { { 0, 3 } };
    songState::setLineEdits (plugin.song(), 1, edits);
    std::unique_ptr<juce::AudioProcessorEditor> editor (plugin.createEditorAndMakeActive());
    REQUIRE (editor != nullptr);

    /* the host's automation goes through the song's property alone */
    const juce::String first (rv::FlowPreset::all()[0].id), second (rv::FlowPreset::all()[1].id);
    plugin.song().setProperty (ids::flow, first, nullptr);
    runMessageLoop (100);
    CHECK (songState::lineEdits (plugin.song(), 1).flow == "boombap");

    std::vector<Browser*> browsers;
    findAll<Browser> (*editor, browsers);
    Browser* flows = nullptr;
    for (auto* b : browsers)
        if (b->getTooltip().startsWith ("The flow puts"))
            flows = b;
    REQUIRE (flows != nullptr);
    flows->onChoose ({ {}, second, {}, {} });
    CHECK (plugin.song()[ids::flow].toString() == second);
    CHECK_FALSE (songState::lineEdits (plugin.song(), 1).flow.has_value());
    CHECK (songState::lineEdits (plugin.song(), 1).notes == std::map<int, int> { { 0, 3 } });
    plugin.editorBeingDeleted (editor.get());
}

TEST_CASE ("a line of more bars shows them all small over the step row, and a click there shows that bar", "[plugin][editor][steps]")
{
    PluginProcessor plugin;
    /* a song from 0.1: only there a line takes more bars */
    plugin.song().setProperty (songState::ids::version, 1, nullptr);
    plugin.prepareToPlay (48'000.0, 512);
    plugin.song().setProperty (songState::ids::lyrics, "I am the voice of the machine, every word right on the beat, turn the dial and push the key", nullptr);
    runMessageLoop (100);
    auto edits = songState::lineEdits (plugin.song(), 0);
    edits.bars = 3;
    songState::setLineEdits (plugin.song(), 0, edits);
    runMessageLoop (100);
    REQUIRE (waitForScore (plugin));
    REQUIRE (plugin.score()->lines[0].withPickup->bars == 3);
    std::unique_ptr<juce::AudioProcessorEditor> editor (plugin.createEditorAndMakeActive());
    REQUIRE (editor != nullptr);
    findKey (*editor, "STEPS")->triggerClick();
    runMessageLoop (200);
    auto* row = findChild<StepRow> (*editor);
    REQUIRE (row != nullptr);
    writeSnapshot (*editor, "panel-bar-map");
    CHECK (row->barLabelText() == "LINE 1 OF 1   BAR 1 OF 3");

    const auto at = row->barMapArea (2).getCentre();
    row->mouseUp ({ juce::Desktop::getInstance().getMainMouseSource(), at, {}, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, row, row,
                    juce::Time::getCurrentTime(), at, juce::Time::getCurrentTime(), 1, false });
    runMessageLoop (200);
    CHECK (row->barLabelText() == "LINE 1 OF 1   BAR 3 OF 3");
    writeSnapshot (*editor, "panel-bar-map-3");
    plugin.editorBeingDeleted (editor.get());
}

TEST_CASE ("the keys over the step row page through the lines, and through the bars of a longer line", "[plugin][editor][steps]")
{
    PluginProcessor plugin;
    /* a song from 0.1: only there a line takes more bars */
    plugin.song().setProperty (songState::ids::version, 1, nullptr);
    plugin.prepareToPlay (48'000.0, 512);
    plugin.song().setProperty (songState::ids::lyrics, "I am the voice of the machine, every word right on the beat\nTurn the dial", nullptr);
    runMessageLoop (100);
    auto edits = songState::lineEdits (plugin.song(), 0);
    edits.bars = 2;
    songState::setLineEdits (plugin.song(), 0, edits);
    runMessageLoop (100);
    REQUIRE (waitForScore (plugin));
    REQUIRE (plugin.score()->lines[0].withPickup->bars == 2);
    std::unique_ptr<juce::AudioProcessorEditor> editor (plugin.createEditorAndMakeActive());
    REQUIRE (editor != nullptr);
    runMessageLoop (200);
    auto* row = findChild<StepRow> (*editor);
    REQUIRE (row != nullptr);
    std::vector<KeyButton*> keys;
    findAll<KeyButton> (*editor, keys);
    const auto key = [&keys] (const juce::String& help) -> KeyButton* {
        for (auto* k : keys)
            if (k->getTooltip().startsWith (help))
                return k;
        return nullptr;
    };
    auto* back = key ("The line before on the step row");
    auto* next = key ("The next line on the step row");
    REQUIRE (back != nullptr);
    REQUIRE (next != nullptr);

    CHECK (row->barLabelText() == "LINE 1 OF 2   BAR 1 OF 2");
    CHECK_FALSE (back->isEnabled());
    next->triggerClick();
    runMessageLoopUntil ([row] { return row->barLabelText() != "LINE 1 OF 2   BAR 1 OF 2"; });
    CHECK (row->barLabelText() == "LINE 1 OF 2   BAR 2 OF 2");
    next->triggerClick();
    runMessageLoopUntil ([row] { return row->barLabelText() != "LINE 1 OF 2   BAR 2 OF 2"; });
    CHECK (row->barLabelText() == "LINE 2 OF 2");
    CHECK_FALSE (next->isEnabled());
    checkInside (*editor);
    writeSnapshot (*editor, "panel-row-paged");
    back->triggerClick();
    runMessageLoopUntil ([row] { return row->barLabelText() != "LINE 2 OF 2"; });
    CHECK (row->barLabelText() == "LINE 1 OF 2   BAR 2 OF 2");
    CHECK (back->isEnabled());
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
    auto* follow = findKey (*editor, "FOLLOW");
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

TEST_CASE ("a newer version on lloydstellar.nl shows as a notice next to the maker's name", "[plugin][editor]")
{
    PluginProcessor plugin;
    plugin.prepareToPlay (48'000.0, 512);
    REQUIRE (waitForScore (plugin));
    std::unique_ptr<juce::AudioProcessorEditor> editor (plugin.createEditorAndMakeActive());
    REQUIRE (editor != nullptr);
    auto* panel = findChild<PanelView> (*editor);
    auto* plate = findChild<MakerPlate> (*editor);
    std::vector<SiteLink*> links;
    findAll<SiteLink> (*editor, links);
    REQUIRE (panel != nullptr);
    REQUIRE (plate != nullptr);
    REQUIRE (links.size() == 2);
    auto* site = links[0]->isVisible() ? links[0] : links[1];
    auto* notice = links[0]->isVisible() ? links[1] : links[0];
    CHECK (plate->getTooltip().startsWith ("Robot Vocal " VERSION " by Lloyd Stellar."));
    CHECK (site->getTooltip().contains ("Opens lloydstellar.nl"));
    CHECK_FALSE (notice->isVisible());

    panel->showUpdate ("0.9.1");
    runMessageLoop (100);
    CHECK (notice->isVisible());
    CHECK (notice->getTooltip().startsWith ("Robot Vocal 0.9.1 is out. You have " VERSION "."));
    /* in the maker's plate, after the name, the whole text clear of the tempo */
    CHECK (notice->getY() == plate->getY());
    CHECK (notice->getX() > plate->getRight());
    CHECK (notice->getWidth() == notice->idealWidth());
    std::vector<Legend*> legends;
    findAll<Legend> (*editor, legends);
    for (auto* legend : legends)
        if (legend->getY() == plate->getY())
            CHECK (notice->getRight() < legend->getX());
    CHECK (site->getTooltip().contains ("Opens lloydstellar.nl"));
    writeSnapshot (*editor, "panel-update");

    /* the check turned off */
    panel->showUpdate ({});
    CHECK_FALSE (notice->isVisible());
    plugin.editorBeingDeleted (editor.get());
}

TEST_CASE ("the KEYS list shows the pickup of the score rendered after a change of flow", "[plugin][editor]")
{
    PluginProcessor plugin;
    /* a song from 0.1, whose first line has a pickup to lose */
    startWithPickups (plugin);
    plugin.prepareToPlay (48'000.0, 512);
    REQUIRE (waitForScore (plugin));
    std::unique_ptr<juce::AudioProcessorEditor> editor (plugin.createEditorAndMakeActive());
    REQUIRE (editor != nullptr);
    runMessageLoop (200);
    auto* keys = findChild<KeyList> (*editor);
    REQUIRE (keys != nullptr);
    REQUIRE (keys->shownRows().size() == 4);
    CHECK (keys->shownRows()[0].info == "PICKUP 2");

    /* ELECTRO 3+3+2 starts the first line on the bar line, once it is rendered */
    plugin.song().setProperty (songState::ids::flow, "electro332", nullptr);
    for (int waited = 0; waited < 10'000 && plugin.score()->lines[0].withPickup->pickupSlots != 0; waited += 50)
        runMessageLoop (50);
    REQUIRE (plugin.score()->lines[0].withPickup->pickupSlots == 0);
    runMessageLoop (100);
    CHECK (keys->shownRows()[0].info.isEmpty());
    plugin.editorBeingDeleted (editor.get());
}

TEST_CASE ("a line fits in one bar up to the word that the flow needs a second bar for", "[plugin][words]")
{
    PluginProcessor plugin;
    const auto flow = plugin.song()[songState::ids::flow].toString().toStdString();
    CHECK_FALSE (lineFit::overflow (plugin.lyrics(), { "Hear the voice of the machine" }, flow, 120.0));

    rv::SongLine longer { "Hear the voice of the machine, every word right on the beat" };
    const auto at = lineFit::overflow (plugin.lyrics(), longer, flow, 120.0);
    REQUIRE (at.has_value());
    CHECK (longer.text[*at - 1] == ' ');
    /* the words before it fit in a bar, with it they do not */
    CHECK_FALSE (lineFit::overflow (plugin.lyrics(), { longer.text.substr (0, *at) }, flow, 120.0));
    const auto next = longer.text.find (' ', *at);
    CHECK (lineFit::overflow (plugin.lyrics(), { longer.text.substr (0, next) }, flow, 120.0) == at);

    /* a line given its bars keeps them */
    longer.bars = 2;
    CHECK_FALSE (lineFit::overflow (plugin.lyrics(), longer, flow, 120.0));
}

namespace
{
    /** Types [text] into the lyrics at the caret, a key at a time. */
    void type (LyricsEditor& lyrics, const juce::String& text)
    {
        for (const auto c : text)
        {
            lyrics.insertTextAtCaret (juce::String::charToString (c));
            runMessageLoop (5);
        }
        runMessageLoop (50);
    }
}

TEST_CASE ("words typed past the bar of their line go on to a new line, and an undo takes that back", "[plugin][editor][words]")
{
    PluginProcessor plugin;
    plugin.prepareToPlay (48'000.0, 512);
    plugin.song().setProperty (songState::ids::lyrics, "Hear the voice of the machine\nTurn the dial", nullptr);
    std::unique_ptr<juce::AudioProcessorEditor> editor (plugin.createEditorAndMakeActive());
    REQUIRE (editor != nullptr);
    runMessageLoop (100);
    auto* lyrics = findChild<LyricsEditor> (*editor);
    REQUIRE (lyrics != nullptr);

    lyrics->setCaretPosition (juce::String ("Hear the voice of the machine").length());
    type (*lyrics, ", every");
    /* a word the caret is still at waits for the space after it */
    CHECK (lyrics->getText() == "Hear the voice of the machine, every\nTurn the dial");
    CHECK (lyrics->markedRanges().size() == 1);
    type (*lyrics, " ");
    CHECK (lyrics->getText() == "Hear the voice of the machine,\nevery \nTurn the dial");
    CHECK (lyrics->getCaretPosition() == lyrics->getText().indexOf ("every ") + 6);
    CHECK (lyrics->markedRanges().empty());

    SECTION ("typed on, every line gets its own bar")
    {
        type (*lyrics, "word right on the beat, turn the dial and push the key");
        const auto text = lyrics->getText();
        INFO (text);
        const auto lines = juce::StringArray::fromLines (text);
        CHECK (lines.size() >= 4);
        CHECK (lines[lines.size() - 1] == "Turn the dial");
        CHECK (text.replace ("\n", " ") == "Hear the voice of the machine, every word right on the beat, turn the dial and push the key Turn the dial");
        CHECK (plugin.song()[songState::ids::lyrics].toString() == text);
        /* nothing red, but the last word, which may still be typed on */
        CHECK (lyrics->markedRanges().size() <= 1);
        CHECK (lyrics->getCaretPosition() == text.indexOf ("the key") + 7);
    }
    SECTION ("an undo puts the word back, and it stays there")
    {
        lyrics->undo();
        runMessageLoop (100);
        CHECK (lyrics->getText() == "Hear the voice of the machine, every \nTurn the dial");
        CHECK (lyrics->markedRanges().size() == 1);
        runMessageLoop (100);
        CHECK (lyrics->getText() == "Hear the voice of the machine, every \nTurn the dial");
    }
    plugin.editorBeingDeleted (editor.get());
}

TEST_CASE ("a song from 0.1 keeps its lines as typed and only marks the words past the bar", "[plugin][editor][words][compat]")
{
    PluginProcessor plugin;
    plugin.prepareToPlay (48'000.0, 512);
    plugin.song().setProperty (songState::ids::version, 1, nullptr);
    plugin.song().setProperty (songState::ids::lyrics, "Hear the voice of the machine\nTurn the dial", nullptr);
    std::unique_ptr<juce::AudioProcessorEditor> editor (plugin.createEditorAndMakeActive());
    REQUIRE (editor != nullptr);
    runMessageLoop (100);
    auto* lyrics = findChild<LyricsEditor> (*editor);
    REQUIRE (lyrics != nullptr);

    lyrics->setCaretPosition (juce::String ("Hear the voice of the machine").length());
    type (*lyrics, ", every word right on the beat");
    CHECK (lyrics->getText() == "Hear the voice of the machine, every word right on the beat\nTurn the dial");
    REQUIRE (lyrics->markedRanges().size() == 1);
    const auto marked = lyrics->markedRanges().front();
    CHECK (marked.getEnd() == juce::String ("Hear the voice of the machine, every word right on the beat").length());
    CHECK (lyrics->getText()[marked.getStart() - 1] == ' ');
    findKey (*editor, "WORDS")->triggerClick();
    runMessageLoop (100);
    checkInside (*editor);
    writeSnapshot (*editor, "panel-words-past-the-bar");
    plugin.editorBeingDeleted (editor.get());
}
