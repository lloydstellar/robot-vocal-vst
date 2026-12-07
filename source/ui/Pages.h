#pragma once

#include "../PluginProcessor.h"
#include "Controls.h"
#include "WindowSize.h"

#include <map>
#include <optional>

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

/** The lyrics as typed: it marks the words that do not fit in the bar of their line. */
class LyricsEditor : public juce::TextEditor
{
public:
    /** The text to mark, in characters. */
    void setMarked (std::vector<juce::Range<int>> ranges);
    const std::vector<juce::Range<int>>& markedRanges() const { return marked; }

    /** The next change is undone on its own, apart from the typing before it. */
    void startUndoStep() { newTransaction(); }

    void paintOverChildren (juce::Graphics&) override;

private:
    std::vector<juce::Range<int>> marked;
};

/**
 * WORDS: the lyrics, one line per line and a blank line between blocks, and
 * the key of every line. Words past the bar of their line are marked; in a
 * song from version 2 on they go on to a line of their own as they are typed.
 */
class WordsPage : public Page, private juce::TextEditor::Listener
{
public:
    WordsPage (PluginProcessor&, std::function<void (int line)> onSelectLine);

    void refresh() override;
    void setSelected (int line);
    void setPlaying (int line, int waiting, bool waitingLit) { keys.setPlaying (line, waiting, waitingLit); }

    /** Called often by the editor: follows the caret to the line it is in. */
    void tick();

    /** A message for the help line: what the page did by itself. */
    std::function<void (const juce::String&)> onMessage;

    void resized() override;
    void paint (juce::Graphics&) override;

private:
    /** A line that does not fit in one bar, by places in the editor's text. */
    struct Overflow
    {
        int line = 0;
        int lineStart = 0, lineEnd = 0;
        /** The first word that does not fit, and the end of the line's last word. */
        int from = 0, to = 0;
    };

    void textEditorTextChanged (juce::TextEditor&) override;
    void caretMoved();
    void findOverflows();
    /** After typing or a paste that ends a word, the words of a line past its bar start a new line. */
    void wrapFullLines (const juce::String& before, const juce::String& now);

    std::function<void (int)> onSelectLine;
    LyricsEditor lyrics;
    juce::Viewport viewport;
    KeyList keys;
    int lastCaretLine = -1;
    int lastCaret = -1;
    std::vector<Overflow> overflows;
    /** Where lines stop fitting, by flow, tempo and text: typing asks again for every line. */
    std::map<std::string, std::optional<std::size_t>> fits;
    /** The text as the page last saw it, and as it was before the page last put words on a new line. */
    juce::String lastText, beforeWrap;
};

/**
 * STEPS: the syllable chosen on the step row: when it starts, how long it
 * sounds, a stutter and its note.
 */
class StepsPage : public Page
{
public:
    explicit StepsPage (PluginProcessor&);

    /** The line the step row shows and the slot chosen on it (noSlot: none). */
    void setChoice (int line, int slot);
    static constexpr int noSlot = INT_MIN;

    /** After a move the syllable stays chosen on its new slot. */
    std::function<void (int slot)> onChooseSlot;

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
    int line = 0, slot = noSlot;
    KeyButton earlier { "EARLIER", KeyButton::Style::dark, KeyButton::Lamp::none, KeySymbol::back };
    KeyButton later { "LATER", KeyButton::Style::dark, KeyButton::Lamp::none, KeySymbol::next };
    KeyButton shorter { "SHORTER" };
    KeyButton longer { "LONGER" };
    KeyButton stutter { "STUTTER", KeyButton::Style::dark, KeyButton::Lamp::onCap };
    NoteKeyboard keyboard;
    juce::String syllableText;
};

/**
 * FLOW: how the syllables of every line go on the steps, from the flows in
 * four folders by tempo; for all lines how far vowels lie after the beat and
 * how long syllables sound; for the line being edited a flow of its own and
 * the way back to what the flow does.
 */
class FlowPage : public Page
{
public:
    explicit FlowPage (PluginProcessor&);

    /** The line being edited, which FLOW OF THIS LINE and REFLOW work on. */
    void setLine (int line);

    void refresh() override;
    void resized() override;
    void paint (juce::Graphics&) override;

private:
    rv::SongLine edits() const;
    void edit (const rv::SongLine& next);

    Browser flows;
    Selector feel, gate, lineFlow;
    KeyButton reflow { "REFLOW", KeyButton::Style::dark, KeyButton::Lamp::onCap };
    int line = 0;
};

/**
 * VOICE: the voice, in banks of one engine each as a synth keeps its patches,
 * the note it raps on and the song's key.
 */
class VoicePage : public Page
{
public:
    explicit VoicePage (PluginProcessor&);

    void refresh() override;
    void resized() override;
    void paint (juce::Graphics&) override;

private:
    Browser voices;
    /* the bank of the ESPEAK NG voices when eSpeak NG cannot read its data, so they would be silent */
    juce::String silentBank;
    Selector note, key;
};

/** EFFECT: the robot effect, the movement after it and the room around it, each a folder of presets, and how much of each. */
class EffectPage : public Page
{
public:
    explicit EffectPage (PluginProcessor&);

    void refresh() override;
    void resized() override;
    void paint (juce::Graphics&) override;

private:
    Browser effects;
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
