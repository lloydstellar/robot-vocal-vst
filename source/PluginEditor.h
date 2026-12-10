#pragma once

#include "PluginProcessor.h"
#include "ui/Controls.h"
#include "ui/PanelLookAndFeel.h"
#include "ui/Pages.h"
#include "ui/WindowSize.h"

#include <lloydstellar/UpdateCheck.h>

/**
 * The front panel, landscape: the tempo on seven-segment digits in the
 * maker's plate, the main action and the line that sounds on a
 * fourteen-segment display under it, the step row in the middle with keys
 * that page through the lines, the page tabs and their page below, and one
 * line at the bottom that says what the control under the mouse does.
 */
class PanelView : public juce::Component, private juce::Timer, private juce::ValueTree::Listener
{
public:
    explicit PanelView (PluginProcessor&);
    ~PanelView() override;

    static constexpr int baseWidth = windowSize::baseWidth;
    static constexpr int baseHeight = windowSize::baseHeight;

    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;

    /** What the help line at the bottom says now. */
    const juce::String& helpLine() const { return help; }

    /** A notice of a newer [version] next to the maker's name, which opens its page; none hides it. */
    void showUpdate (const juce::String& version);

private:
    enum class PageId { words, steps, flow, voice, effect, out };

    void timerCallback() override;
    void valueTreePropertyChanged (juce::ValueTree&, const juce::Identifier&) override;
    void showPage (PageId page);
    void selectLine (int line);
    /** The step row one bar on or back: through the bars of a longer line, then to the next or the line before. */
    void pageRow (int direction);
    void stepClicked (int step, bool inPickup);
    /** The slot of a key of the step row, as it shows now (keys count from the first of the four before the bar). */
    int slotOfKey (int key) const;
    /** The key of the step row that shows [slot], or the nearest end of the row. */
    int keyOfSlot (int slot) const;
    /** Makes the line the step row shows the one that is edited, for an edit on the row itself. */
    void editRowLine();
    void refreshSteps (int line, int bar, bool onBar);
    /** PICKUP, the paging keys and FOLLOW over the step row: where they go depends on how many steps the bar has. */
    void placeSwitches();
    void refreshAll();
    void startMidiDrag();
    /** The help of the drag key, for the host and for a song with or without pickups. */
    juce::String dragHelp() const;
    juce::String helpUnderMouse() const;
    /** What the help line says once the mouse has pointed at nothing for a while: the next step to take. */
    juce::String nextStep() const;
    /** Where the notice under the drag key goes. */
    juce::Rectangle<int> clipNoticeArea() const;
    /** What the help line says while the clip in the host no longer matches the lines. */
    juce::String outdatedHelp() const;
    /** Asks lloydstellar.nl, at most once a day, whether there is a newer Robot Vocal; not in tools without a host, such as the tests. */
    void startUpdateCheck();
    /** The menu of the maker's plate: the version, and the update check on or off. */
    void showPlateMenu();
    /** The update notice in the maker's plate, after the name, as wide as its text and clear of the tempo. */
    void placeUpdateNotice();

    PluginProcessor& processor;
    PanelLookAndFeel lookAndFeel;

    MakerPlate plate { "ROBOT VOCAL" };
    SegmentDisplay lineDisplay { SegmentDisplay::Kind::seg14, 28, 17.0f };
    SegmentDisplay bpmDisplay { SegmentDisplay::Kind::seg7, 4, 20.0f };
    Legend lineLegend { "LINE" }, bpmLegend { "BPM", juce::Justification::centredRight };

    /** Its lamp blinks while the clip in the host no longer matches the lines. */
    KeyButton dragMidi { "DRAG MIDI CLIP", KeyButton::Style::amber, KeyButton::Lamp::onCap };
    KeyButton preview { "PREVIEW", KeyButton::Style::dark, KeyButton::Lamp::onCap };
    SiteLink site { "lloydstellar.nl", juce::URL ("https://lloydstellar.nl") };
    SiteLink updateNotice { {}, {}, SiteLink::Look::notice };
    StepRow steps;
    KeyButton rowBack { {}, KeyButton::Style::dark, KeyButton::Lamp::none, KeySymbol::back };
    KeyButton rowNext { {}, KeyButton::Style::dark, KeyButton::Lamp::none, KeySymbol::next };
    SlideSwitch pickup { "PICKUP" };
    SlideSwitch follow { "FOLLOW" };

    PageTab wordsKey { "WORDS" };
    PageTab stepsKey { "STEPS" };
    PageTab flowKey { "FLOW" };
    PageTab voiceKey { "VOICE" };
    PageTab effectKey { "EFFECT" };
    PageTab outKey { "OUT" };
    /** The frame the pages share, under their tabs. */
    juce::Rectangle<int> pageFrame;

    WordsPage words;
    StepsPage stepsPage;
    FlowPage flowPage;
    VoicePage voicePage;
    EffectPage effectPage;
    OutPage outPage;
    PageId page = PageId::words;

    int selectedLine = 0;
    /** The syllable chosen on the step row, by its slot, and the bar the row shows while the song stops. */
    int chosenSlot = StepsPage::noSlot;
    int stoppedBar = 0;
    /** What the step row shows now. */
    int rowLine = 0, rowBar = 0, rowSlots = 16;
    int shownLine = -2, shownBar = -1;
    bool shownOnBar = false;
    std::shared_ptr<const rv::LineScore> shownScore;
    bool busy = false;
    juce::String help;
    /** The help of what the mouse pointed at last, and when it last pointed at something with help (0: never). */
    juce::String pointedAt;
    juce::uint32 pointedLast = 0;
    static constexpr juce::uint32 nextStepDelayMs = 1500;
    bool dragStarted = false;
    /** Live takes the clip as a Live clip with its loop; any other host as a MIDI file. */
    const bool inLive = juce::PluginHostType().isAbletonLive();
    /** The lines changed since the MIDI clip was dragged: it needs dragging again. */
    bool clipOutdated = false;
    /** Made anew when the check is turned on again; last, so it stops before what its answer changes goes. */
    std::unique_ptr<lloydstellar::UpdateCheck> updates;
};

class PluginEditor : public juce::AudioProcessorEditor, public juce::DragAndDropContainer, private juce::ValueTree::Listener
{
public:
    explicit PluginEditor (PluginProcessor&);
    ~PluginEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    void valueTreePropertyChanged (juce::ValueTree&, const juce::Identifier&) override;
    /** The width the window opens at: the song's, or for a new instance the one last chosen, as large as fits the screen. */
    int openingWidth() const;

    PluginProcessor& processor;
    PanelView panel;
    windowSize::Remembered remembered;
    /** From the end of the constructor on, a new size is the song's. */
    bool opened = false;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PluginEditor)
};
