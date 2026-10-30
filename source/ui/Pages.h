#pragma once

#include "../PluginProcessor.h"
#include "Controls.h"
#include "WindowSize.h"

/** A page under the page keys; it shows the song state and the latest score. */
class Page : public juce::Component
{
public:
    explicit Page (PluginProcessor& p) : processor (p) {}

    /** The song state or the score changed. */
    virtual void refresh() {}

protected:
    PluginProcessor& processor;
};

/** One row per line of the lyrics: the key that plays it, its words, its bars and pickup. */
class KeyList : public juce::Component, public juce::SettableTooltipClient
{
public:
    struct Row
    {
        juce::String key, text, info;
        bool guessed = false;
    };

    void setRows (std::vector<Row> rows);
    const std::vector<Row>& shownRows() const { return rows; }
    void setSelected (int line);
    /** The lamp of [line] is lit; that of [waiting], a line that waits for its bar line, blinks: lit when [waitingLit]. */
    void setPlaying (int line, int waiting, bool waitingLit);

    std::function<void (int line)> onSelect;

    static constexpr int rowHeight = 26;

    void paint (juce::Graphics&) override;
    void mouseUp (const juce::MouseEvent&) override;

private:
    std::vector<Row> rows;
    int selected = -1;
    int playing = -1;
    int waiting = -1;
    bool waitingLit = false;
};

/** WORDS: the lyrics, one line per line and a blank line between blocks, and the key of every line. */
class WordsPage : public Page, private juce::TextEditor::Listener
{
public:
    WordsPage (PluginProcessor&, std::function<void (int line)> onSelectLine);

    void refresh() override;
    void setSelected (int line);
    void setPlaying (int line, int waiting, bool waitingLit) { keys.setPlaying (line, waiting, waitingLit); }

    /** Called often by the editor: follows the caret to the line it is in. */
    void tick();

    void resized() override;
    void paint (juce::Graphics&) override;

private:
    void textEditorTextChanged (juce::TextEditor&) override;
    void caretMoved();

    std::function<void (int)> onSelectLine;
    juce::TextEditor lyrics;
    juce::Viewport viewport;
    KeyList keys;
    int lastCaretLine = -1;
    int lastCaret = -1;
};

/**
 * STEPS: the syllable chosen on the step row (when it starts, how long it
 * sounds, its note, a stutter) and its line (which line and bar the step row
 * shows, bars, its own flow, back to the flow).
 */
class StepsPage : public Page
{
public:
    explicit StepsPage (PluginProcessor&);

    /** The line the step row shows, the slot chosen on it (noSlot: none) and the bar shown when the song stops. */
    void setChoice (int line, int slot, int shownBar);
    static constexpr int noSlot = INT_MIN;

    /** After a move the syllable stays chosen on its new slot. */
    std::function<void (int slot)> onChooseSlot;
    std::function<void (int line)> onShowLine;
    std::function<void (int bar)> onShowBar;

    /** A click on the step row: chooses the syllable on [slot], or moves the chosen one there. */
    void stepClicked (int slot);

    /*
     * A syllable worked on the step row itself, by the slot it starts on; it
     * is chosen after. A move or a length that does not fit changes nothing.
     */
    /** The first and last slot the syllable on [slot] may move to. */
    std::pair<int, int> roomOf (int slot) const;
    /** The last slot the syllable on [slot] may sound on: up to the next syllable. */
    int reachOf (int slot) const;
    void moveSyllable (int from, int to);
    /** The syllable on [slot] sounds up to and with [lastSlot]. */
    void holdTo (int slot, int lastSlot);
    /** The syllable on [slot] [semitones] up or down. */
    void turnNote (int slot, int semitones);

    /** The note the song raps on: NOTE, or the voice's own. */
    int baseNote() const;

    void refresh() override;
    void resized() override;
    void paint (juce::Graphics&) override;

private:
    const rv::LineTake* take() const;
    rv::SongLine edits() const;
    int chosenSyllable() const;
    void edit (const rv::SongLine& next);
    /** Chooses the syllable on [newSlot] and tells the panel. */
    void choose (int newSlot);
    void moveBy (int delta);
    void holdBy (int delta);

    std::shared_ptr<const rv::LineScore> score;
    int line = 0, slot = noSlot, shownBar = 0;
    KeyButton earlier { "EARLIER", KeyButton::Style::dark, KeyButton::Lamp::none, KeySymbol::back };
    KeyButton later { "LATER", KeyButton::Style::dark, KeyButton::Lamp::none, KeySymbol::next };
    KeyButton shorter { "SHORTER" };
    KeyButton longer { "LONGER" };
    KeyButton stutter { "STUTTER", KeyButton::Style::dark, KeyButton::Lamp::onCap };
    KeyButton base { "BASE NOTE" };
    KeyButton reflow { "REFLOW", KeyButton::Style::dark, KeyButton::Lamp::onCap };
    juce::OwnedArray<KeyButton> barKeys;
    NoteKeyboard keyboard;
    Selector lineFlow, lineChoice, bar;
    juce::String syllableText, lineText;
};

/**
 * VOICE: the voice, the note it sings on, the song's key, how far its vowels
 * sit after the step, and how long it holds them. The voices come in banks, one per engine,
 * the way a synth's patches do: a bank key shows its voices in the keys below.
 */
class VoicePage : public Page
{
public:
    explicit VoicePage (PluginProcessor&);

    void refresh() override;
    void resized() override;
    void paint (juce::Graphics&) override;

private:
    void showBank (const juce::String& bank);

    juce::OwnedArray<KeyButton> bankKeys;
    juce::StringArray banks;
    juce::OwnedArray<KeyButton> voiceKeys;
    juce::StringArray voiceBanks;
    juce::String shownBank, shownVoice;
    /* the bank of the ESPEAK NG voices when eSpeak NG cannot read its data, so they would be silent */
    juce::String silentBank;
    Selector note, feel, gate;
    KeyPicker key;
    juce::String description;
};

/** EFFECT: the robot effect, the movement after it and the room around it. */
class EffectPage : public Page
{
public:
    explicit EffectPage (PluginProcessor&);

    void refresh() override;
    void resized() override;
    void paint (juce::Graphics&) override;

private:
    Selector robot, motion, space;
    /* how much of each: 100 % is the preset as it is */
    Selector robotMix, motionDepth, spaceMix, spaceTime;
};

/**
 * OUT: which key plays the first line and a rack that names the keys in
 * Live's piano roll, the song as audio to drag into the host, the size of the
 * window, and how notes start and stop lines.
 */
class OutPage : public Page
{
public:
    explicit OutPage (PluginProcessor&);

    void refresh() override;
    void resized() override;
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;

private:
    void startDrag (juce::Component& key);

    Selector firstKey;
    Selector size;
    /* the size chosen on the list is the one new instances open at */
    windowSize::Remembered rememberedSize;
    KeyButton dragNames { "DRAG KEY NAMES" };
    KeyButton dragAudio { "DRAG AUDIO" };
    bool dragStarted = false;
};
