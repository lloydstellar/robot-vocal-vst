#include <PluginEditor.h>
#include <PluginProcessor.h>

#include "dsp/Effect.h"
#include "score/FlowPreset.h"
#include "score/Scale.h"
#include "ui/FlowMenu.h"

#include <catch2/catch_test_macros.hpp>

/*
 * Not a test: makes the screenshots and the tables of the user manual
 * (docs/manual), from the plugin itself. Run with Tests.exe "[.manual]".
 */

namespace
{
    void runMessageLoop (int milliseconds) { juce::MessageManager::getInstance()->runDispatchLoopUntil (milliseconds); }

    juce::File manualFolder() { return juce::File (RV_ASSETS_DIR).getParentDirectory().getChildFile ("docs").getChildFile ("manual"); }

    void save (const juce::Image& image, const juce::String& name)
    {
        const auto file = manualFolder().getChildFile ("img").getChildFile (name + ".png");
        file.getParentDirectory().createDirectory();
        file.deleteFile();
        juce::FileOutputStream out (file);
        REQUIRE (out.openedOk());
        juce::PNGImageFormat().writeImageToStream (image, out);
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

    juce::Button* key (juce::Component& root, const juce::String& text)
    {
        std::vector<juce::Button*> buttons;
        findAll<juce::Button> (root, buttons);
        for (auto* b : buttons)
            if (b->getButtonText() == text)
                return b;
        return nullptr;
    }

    /** Where [c] is in [root], as a JSON object. */
    juce::var area (juce::Component& root, juce::Component& c)
    {
        const auto r = root.getLocalArea (&c, c.getLocalBounds());
        auto* o = new juce::DynamicObject();
        o->setProperty ("x", r.getX());
        o->setProperty ("y", r.getY());
        o->setProperty ("w", r.getWidth());
        o->setProperty ("h", r.getHeight());
        return o;
    }
}

TEST_CASE ("the screenshots and tables of the manual", "[.manual]")
{
    PluginProcessor plugin;
    plugin.prepareToPlay (48'000.0, 512);
    for (int waited = 0; waited < 10'000 && (plugin.score() == nullptr || plugin.rendering()); waited += 50)
        runMessageLoop (50);
    REQUIRE (plugin.score() != nullptr);
    plugin.song().setProperty (songState::ids::editorWidth, 1500, nullptr);
    std::unique_ptr<juce::AudioProcessorEditor> editor (plugin.createEditorAndMakeActive());
    REQUIRE (editor != nullptr);
    runMessageLoop (400);
    const auto snap = [&] { return editor->createComponentSnapshot (editor->getLocalBounds(), true, 1.0f); };

    /* the panel, and where its parts are for the numbered callouts */
    save (snap(), "panel");
    juce::DynamicObject::Ptr parts = new juce::DynamicObject();
    parts->setProperty ("width", editor->getWidth());
    parts->setProperty ("height", editor->getHeight());
    std::vector<SegmentDisplay*> displays;
    findAll<SegmentDisplay> (*editor, displays);
    parts->setProperty ("line", area (*editor, *displays[0]));
    parts->setProperty ("tempo", area (*editor, *displays[1]));
    auto& drag = *key (*editor, "DRAG MIDI CLIP");
    auto& preview = *key (*editor, "PREVIEW");
    parts->setProperty ("drag", area (*editor, drag));
    parts->setProperty ("preview", area (*editor, preview));
    std::vector<StepRow*> rows;
    findAll<StepRow> (*editor, rows);
    parts->setProperty ("steps", area (*editor, *rows.front()));
    std::vector<KeyButton*> keys;
    findAll<KeyButton> (*editor, keys);
    for (auto* k : keys)
        if (k->getTooltip().startsWith ("The line before on the step row"))
            parts->setProperty ("paging", area (*editor, *k));
    parts->setProperty ("pickup", area (*editor, *key (*editor, "PICKUP")));
    parts->setProperty ("follow", area (*editor, *key (*editor, "FOLLOW")));
    parts->setProperty ("pages", area (*editor, *key (*editor, "WORDS")));
    std::vector<SiteLink*> links;
    findAll<SiteLink> (*editor, links);
    parts->setProperty ("site", area (*editor, *links.front()));
    std::vector<MakerPlate*> plates;
    findAll<MakerPlate> (*editor, plates);
    parts->setProperty ("plate", area (*editor, *plates.front()));

    /* the notice of a newer version, next to the maker's name */
    std::vector<PanelView*> panels;
    findAll<PanelView> (*editor, panels);
    panels.front()->showUpdate ("0.2.1");
    runMessageLoop (100);
    const auto plate = editor->getLocalArea (plates.front(), plates.front()->getLocalBounds());
    const auto notice = editor->getLocalArea (links.back(), links.back()->getLocalBounds());
    save (snap().getClippedImage (plate.getUnion (notice).expanded (20, 12).getIntersection (editor->getLocalBounds())), "update");
    panels.front()->showUpdate ({});
    runMessageLoop (100);

    /* the main keys with PREVIEW on and a clip to drag again, its lamp lit: shot early in a blink */
    plugin.setPreview (true);
    plugin.song().setProperty (songState::ids::draggedClip, "old", nullptr);
    runMessageLoop (300);
    while (juce::Time::getMillisecondCounter() % 800 < 100 || juce::Time::getMillisecondCounter() % 800 > 300)
        runMessageLoop (10);
    const auto keysArea = editor->getLocalArea (&drag, drag.getLocalBounds()).getUnion (editor->getLocalArea (&preview, preview.getLocalBounds()));
    save (snap().getClippedImage (keysArea.expanded (20, 14).withTrimmedBottom (-17)), "actions");
    plugin.setPreview (false);
    plugin.song().setProperty (songState::ids::draggedClip, juce::String(), nullptr);

    /* every page, from the page keys down; STEPS from the step row, with "voice" chosen */
    const auto below = [&] (juce::Component& c) {
        const auto top = editor->getLocalArea (&c, c.getLocalBounds()).getY() - 14;
        return snap().getClippedImage (editor->getLocalBounds().withTrimmedTop (top));
    };
    auto& wordsKey = *key (*editor, "WORDS");
    for (const juce::String page : { "WORDS", "STEPS", "FLOW", "VOICE", "EFFECT", "OUT" })
    {
        /* VOICE in E minor and EFFECT with an effect of each kind, so that KEY and the amounts are lit */
        auto& song = plugin.song();
        song.setProperty (songState::ids::keyNotes, page == "VOICE" ? rv::scale::minor (4) : 0, nullptr);
        song.setProperty (songState::ids::effect, page == "EFFECT" ? "brazen1" : "dry", nullptr);
        song.setProperty (songState::ids::motion, page == "EFFECT" ? "ensemble" : "none", nullptr);
        song.setProperty (songState::ids::space, page == "EFFECT" ? "delay316" : "none", nullptr);
        key (*editor, page)->triggerClick();
        runMessageLoop (200);
        if (page == "STEPS")
        {
            const auto& take = *plugin.score()->lines[0].withPickup;
            for (const auto& s : take.syllables)
                if (s.text == "voice")
                    rows.front()->onStep (s.slot, false);
            runMessageLoop (300);
        }
        save (below (page == "STEPS" ? static_cast<juce::Component&> (*rows.front()) : wordsKey), "page-" + page.toLowerCase());
    }
    /* a first line too long for its bar, its last words red */
    key (*editor, "WORDS")->triggerClick();
    plugin.song().setProperty (songState::ids::lyrics, "Hear the voice of the machine, every word right on the beat\nTurn the dial, push the key\nRobot vocal, talk to me", nullptr);
    runMessageLoop (300);
    std::vector<LyricsEditor*> lyrics;
    findAll<LyricsEditor> (*editor, lyrics);
    REQUIRE (lyrics.size() == 1);
    REQUIRE (lyrics.front()->markedRanges().size() == 1);
    const auto field = editor->getLocalArea (lyrics.front(), lyrics.front()->getLocalBounds().withHeight (110)).expanded (14, 0).withTrimmedTop (-34);
    const auto hint = editor->getLocalArea (lyrics.front(), lyrics.front()->getLocalBounds()).getBottom();
    auto picture = juce::Image (juce::Image::ARGB, field.getWidth(), field.getHeight() + 40, true);
    {
        juce::Graphics g (picture);
        g.drawImageAt (snap().getClippedImage (field), 0, 0);
        g.drawImageAt (snap().getClippedImage (field.withY (hint).withHeight (40)), 0, field.getHeight());
    }
    save (picture, "words-past-the-bar");
    plugin.song().setProperty (songState::ids::lyrics, songState::defaultLyrics(), nullptr);
    runMessageLoop (300);

    key (*editor, "VOICE")->triggerClick();
    plugin.song().setProperty (songState::ids::voice, "espeak/klatt5", nullptr);
    runMessageLoop (200);
    save (below (wordsKey), "page-voice-espeak");
    plugin.song().setProperty (songState::ids::voice, "formant/unit1", nullptr);

    /* the tables at the end */
    juce::Array<juce::var> flowRows;
    for (const auto& f : rv::FlowPreset::all())
    {
        auto* o = new juce::DynamicObject();
        o->setProperty ("name", juce::String (f.name));
        o->setProperty ("bpm", juce::String (f.bpmMin) + "-" + juce::String (f.bpmMax));
        o->setProperty ("group", FlowMenu::groupOf (f.bpmMin, f.bpmMax));
        o->setProperty ("syllables", juce::String (f.syllablesMin) + "-" + juce::String (f.syllablesMax));
        o->setProperty ("echoes", juce::String (f.echoes));
        o->setProperty ("middle", (f.bpmMin + f.bpmMax) / 2.0);
        flowRows.add (o);
    }
    juce::Array<juce::var> voiceRows;
    for (const auto& v : rv::VoiceRegistry::standard()->all())
    {
        auto* o = new juce::DynamicObject();
        o->setProperty ("bank", juce::String (v.engine));
        o->setProperty ("name", juce::String (v.name));
        o->setProperty ("description", juce::String (v.description));
        voiceRows.add (o);
    }
    const auto presets = [] (const std::vector<rv::RobotPreset>& list) {
        juce::Array<juce::var> rows;
        for (const auto& p : list)
        {
            auto* o = new juce::DynamicObject();
            o->setProperty ("name", juce::String (p.name));
            o->setProperty ("description", juce::String (p.description));
            rows.add (o);
        }
        return rows;
    };
    juce::DynamicObject::Ptr data = new juce::DynamicObject();
    data->setProperty ("version", juce::String (VERSION));
    data->setProperty ("panel", parts.get());
    data->setProperty ("flows", flowRows);
    data->setProperty ("voices", voiceRows);
    data->setProperty ("robots", presets (rv::robotPresets::robots()));
    data->setProperty ("motions", presets (rv::robotPresets::motions()));
    data->setProperty ("spaces", presets (rv::robotPresets::spaces()));
    const auto json = manualFolder().getChildFile ("data.json");
    json.replaceWithText (juce::JSON::toString (juce::var (data.get())));

    plugin.editorBeingDeleted (editor.get());
}
