#include <PluginProcessor.h>

#include "engine/SongState.h"
#include "voice/VoiceEngine.h"

#include <catch2/catch_test_macros.hpp>

/* The song's settings as the host's parameters: automation, the host's own parameter view, randomisers. */

namespace
{
    namespace ids = songState::ids;

    void runMessageLoop (int milliseconds) { juce::MessageManager::getInstance()->runDispatchLoopUntil (milliseconds); }

    /** Runs the message loop until [done] holds, for at most [milliseconds]: on a busy machine the message thread can lag behind. */
    template <typename Condition>
    bool runMessageLoopUntil (Condition done, int milliseconds = 2'000)
    {
        for (int waited = 0; waited < milliseconds && ! done(); waited += 20)
            runMessageLoop (20);
        return done();
    }

    juce::RangedAudioParameter& parameter (PluginProcessor& plugin, const char* id)
    {
        auto* p = plugin.parameters.getParameter (id);
        REQUIRE (p != nullptr);
        return *p;
    }

    /** The host moves [p] to [plain], as its automation does: the value changes without the plugin asking. */
    void hostSets (juce::RangedAudioParameter& p, float plain)
    {
        const auto value = p.convertTo0to1 (plain);
        static_cast<juce::AudioProcessorParameter&> (p).setValue (value);
        p.sendValueChangedMessageToListeners (value);
    }

    float choice (juce::RangedAudioParameter& p, const juce::String& name)
    {
        auto* c = dynamic_cast<juce::AudioParameterChoice*> (&p);
        REQUIRE (c != nullptr);
        const int index = c->choices.indexOf (name);
        REQUIRE (index >= 0);
        return static_cast<float> (index);
    }

    juce::String shown (juce::RangedAudioParameter& p) { return p.getCurrentValueAsText(); }
}

TEST_CASE ("the host lists LEVEL and the song's settings, at the song's values", "[plugin][parameters]")
{
    PluginProcessor plugin;
    juce::StringArray names;
    for (auto* p : plugin.getParameters())
        names.add (p->getName (100));
    CHECK (names.joinIntoString (", ") == "Level, Voice, Flow, Robot, Motion, Space, Note It Raps On, Laid Back, Syllable Length, Robot Mix, Motion Depth, Space Mix, Space Time");
    CHECK (shown (parameter (plugin, "voice")) == "UNIT ONE");
    CHECK (shown (parameter (plugin, "flow")) == "ROBOT 8THS");
    CHECK (shown (parameter (plugin, "robot")) == "DRY");
    CHECK (shown (parameter (plugin, "note")) == "Its Own");
    CHECK (shown (parameter (plugin, "gate")) == "From Flow");
    CHECK (shown (parameter (plugin, "feel")) == "0");
    CHECK (parameter (plugin, "feel").getLabel() == "%");
    CHECK (shown (parameter (plugin, "robotMix")) == "100");
    CHECK (shown (parameter (plugin, "spaceMix")) == "100");
    CHECK (shown (parameter (plugin, "spaceTime")) == "100");
}

TEST_CASE ("what the host sets goes into the song, and what the panel sets reaches the host", "[plugin][parameters]")
{
    PluginProcessor plugin;
    plugin.prepareToPlay (48'000.0, 512);
    auto& song = plugin.song();

    auto& robot = parameter (plugin, "robot");
    hostSets (robot, choice (robot, "JET"));
    auto& note = parameter (plugin, "note");
    hostSets (note, choice (note, "C2"));
    auto& gate = parameter (plugin, "gate");
    hostSets (gate, choice (gate, "60 %"));
    hostSets (parameter (plugin, "spaceTime"), 200.0f);
    hostSets (parameter (plugin, "robotMix"), 30.0f);
    runMessageLoopUntil ([&song] { return static_cast<double> (song[ids::robotMix]) == 0.3; });
    CHECK (song[ids::effect].toString() == "jet");
    CHECK (static_cast<int> (song[ids::note]) == 48);
    CHECK (static_cast<double> (song[ids::gate]) == 0.6);
    CHECK (static_cast<double> (song[ids::spaceTime]) == 2.0);
    CHECK (static_cast<double> (song[ids::robotMix]) == 0.3);

    /* the other way: a change on the panel moves the parameter, so the host can record it */
    const auto& voice = rv::VoiceRegistry::standard()->all()[3];
    song.setProperty (ids::voice, juce::String (voice.id), nullptr);
    song.setProperty (ids::feel, 0.15, nullptr);
    song.setProperty (ids::gate, -1.0, nullptr);
    CHECK (shown (parameter (plugin, "voice")) == juce::String (voice.name));
    CHECK (shown (parameter (plugin, "feel")) == "15");
    CHECK (shown (parameter (plugin, "gate")) == "From Flow");
    runMessageLoop (200);
    CHECK (song[ids::voice].toString() == juce::String (voice.id));
    CHECK (static_cast<double> (song[ids::gate]) < 0.0);
}

TEST_CASE ("a flow set by the host places every line again, as one set on the panel does", "[plugin][parameters]")
{
    PluginProcessor plugin;
    plugin.prepareToPlay (48'000.0, 512);
    auto edits = songState::lineEdits (plugin.song(), 0);
    edits.locks = { { 0, 0 }, { 1, 2 } };
    edits.bars = 2;
    songState::setLineEdits (plugin.song(), 0, edits);
    auto& flow = parameter (plugin, "flow");
    hostSets (flow, choice (flow, "BOOM BAP LAID BACK"));
    runMessageLoop (200);
    CHECK (plugin.song()[ids::flow].toString() == "boombap");
    const auto now = songState::lineEdits (plugin.song(), 0);
    CHECK (now.locks.empty());
    CHECK_FALSE (now.bars.has_value());
}

TEST_CASE ("a song saved by 0.1 keeps its settings, and the new parameters follow them", "[plugin][parameters][compat]")
{
    /* as 0.1 saved it: version 1, its own properties, and only LEVEL among the parameters */
    juce::ValueTree saved (ids::root);
    saved.setProperty (ids::version, 1, nullptr);
    songState::repair (saved);
    for (const auto& id : { ids::robotMix, ids::motionDepth, ids::spaceMix, ids::spaceTime, ids::pickup })
        saved.removeProperty (id, nullptr);
    const auto& voice = rv::VoiceRegistry::standard()->all()[30];
    saved.setProperty (ids::voice, juce::String (voice.id), nullptr);
    saved.setProperty (ids::effect, "phase", nullptr);
    saved.setProperty (ids::space, "dub", nullptr);
    saved.setProperty (ids::note, 41, nullptr);
    saved.setProperty (ids::gate, 0.5, nullptr);
    juce::ValueTree parameters ("Parameters");
    parameters.appendChild (juce::ValueTree ("PARAM", { { "id", "level" }, { "value", -6.0 } }), nullptr);
    saved.appendChild (parameters, nullptr);
    juce::MemoryBlock data;
    juce::AudioProcessor::copyXmlToBinary (*saved.createXml(), data);

    PluginProcessor plugin;
    plugin.prepareToPlay (48'000.0, 512);
    plugin.setStateInformation (data.getData(), static_cast<int> (data.getSize()));
    runMessageLoop (300);
    const auto& song = plugin.song();
    CHECK (static_cast<int> (song[ids::version]) == 1);
    CHECK (song[ids::voice].toString() == juce::String (voice.id));
    CHECK (song[ids::effect].toString() == "phase");
    CHECK (song[ids::space].toString() == "dub");
    CHECK (static_cast<int> (song[ids::note]) == 41);
    CHECK (static_cast<double> (song[ids::gate]) == 0.5);
    CHECK (static_cast<double> (song[ids::spaceTime]) == 1.0);
    CHECK (static_cast<bool> (song[ids::pickup]));

    CHECK (shown (parameter (plugin, "voice")) == juce::String (voice.name));
    CHECK (shown (parameter (plugin, "robot")) == "PHASE ROBOT");
    CHECK (shown (parameter (plugin, "space")) == "DUB DELAY");
    CHECK (shown (parameter (plugin, "note")) == "F1");
    CHECK (shown (parameter (plugin, "gate")) == "50 %");
    CHECK (std::abs (parameter (plugin, "level").convertFrom0to1 (parameter (plugin, "level").getValue()) + 6.0f) < 0.01f);
}

TEST_CASE ("the choices of the parameters keep their order, so saved automation picks the same one", "[plugin][parameters]")
{
    PluginProcessor plugin;
    const auto choices = [&plugin] (const char* id) {
        auto* c = dynamic_cast<juce::AudioParameterChoice*> (&parameter (plugin, id));
        REQUIRE (c != nullptr);
        return c->choices.joinIntoString ("|");
    };
    /* new choices go at the end */
    CHECK (choices ("voice").startsWith ("UNIT ONE|ALLOPHONE|ROBOVOX|TIN MAN|DEEP UNIT|HOME MICRO|STUFFED|TINY BOT|VISITOR|CRISP MICRO|DESKTOP|MONOTONE|GRAVEL|KID|ALTO|"
                                         "TREBLE|WHEEZE|ALIEN|HUSH|UNDERWATER|BLEAT|UNHINGED|GIGGLE|ARPEGGIO|FANFARE|MOUNTAIN KING|DIRGE|ORGAN|KAL|SPELLER|ROBOSOFT|"
                                         "ROBOSOFT 2|ROBOSOFT 3|ROBOSOFT 4|ROBOSOFT 5|ROBOSOFT 6|ROBOSOFT 7|ROBOSOFT 8|UNIROBOT|ANIKA ROBOT|KLATT 1|KLATT 2|KLATT 3|"
                                         "KLATT 4|KLATT 5|WHISPER|CROAK|STANDARD M|STANDARD F|SPELLER II|OPERATOR|CONCIERGE|CAPTAIN|NAVIGATOR|COURIER|TUTOR|MEDIC|ANNOUNCER"));
    CHECK (choices ("flow").startsWith ("ROBOT 8THS|WORD PER BEAT|CALL AND RESPONSE|ELECTRO 3+3+2|COUNTDOWN|MANTRA|BACKBEAT POP|DOTTED DRIVE|SHUFFLE BOT|"
                                        "COMMAND|OLD-SCHOOL COUPLET|BOOM BAP LAID BACK|PICKUP FLOW|16TH RAPID FIRE|TRIPLET FLOW|HALF-TIME TRAP|STUTTER SNAP"));
    CHECK (choices ("robot").startsWith ("DRY|BRAZEN HEAD I|BRAZEN HEAD II|BRAZEN HEAD III|FLAT TWENTY|SIXTEEN CHANNEL|SUPERSAW CHOIR|MONOTONE UNIT|MOUTH TUBE|"
                                         "TALK TUBE|SPELLING CHIP|EXTERMINATOR|CENTURION|PHASE ROBOT|JET|TIN CAN|TIGHT DELAY|STUTTER|BASS DROID|WHISPER UNIT|EIGHT BIT"));
    CHECK (choices ("motion").startsWith ("NONE|ENSEMBLE|FILTER SWEEP|FILTER WAH|BEAT REPEAT|BEAT REPEAT 8|TAPE STOP|WIDE CHORUS|AUTO PAN|AUTO PAN 1/2"));
    CHECK (choices ("space").startsWith ("NONE|DELAY 3/16|DELAY 1/4|DELAY 1/8|DUB DELAY|ECHO THROW|SMALL PLATE|BIG PLATE|GATED PLATE|DELAY AND PLATE|"
                                         "REVERSE SWELL|PING-PONG 3/16|PING-PONG 1/8|STEREO PLATE"));
}
