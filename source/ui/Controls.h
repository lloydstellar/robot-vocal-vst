#pragma once

#include "Theme.h"

#include <functional>

/** Symbols printed on keys, drawn rather than taken from a font so they sit exactly in the middle. */
enum class KeySymbol { none, play, stop, back, next };

/**
 * A hardware key: a cap with a darker lower edge, as if seen slightly from the
 * front. While pressed the cap sinks onto its edge. A lamp above the key or on
 * the cap shows a real state, nothing else. Its tooltip is the help line's text.
 */
class KeyButton : public juce::Button
{
public:
    enum class Style { dark, amber };
    enum class Lamp { none, above, onCap };

    KeyButton (const juce::String& label, Style style = Style::dark, Lamp lamp = Lamp::none, KeySymbol symbol = KeySymbol::none);

    void setLampOn (bool on);
    void setTextHeight (float height) { textHeight = height; }

    void paintButton (juce::Graphics&, bool highlighted, bool down) override;

private:
    Style style;
    Lamp lamp;
    KeySymbol symbol;
    bool lampOn = false;
    float textHeight = 13.5f;
};

/**
 * A segment display window: [ghost] segments faintly lit, as unlit segments show
 * on real LED and VFD displays, and the text over them. A seven-segment display
 * shows red digits, a fourteen-segment display teal letters.
 */
class SegmentDisplay : public juce::Component
{
public:
    enum class Kind { seg7, seg14 };

    SegmentDisplay (Kind kind, int cells, float textHeight);

    void setText (const juce::String& text);
    void setCells (int count);

    /** Disabled, it shows its unlit cells only, as a display whose function is off. */
    void paint (juce::Graphics&) override;
    void enablementChanged() override { repaint(); }

private:
    Kind kind;
    int cells;
    float height;
    juce::String text;
};

/**
 * The tab of a page, on the top edge of the frame the pages share. The open
 * page's tab has the frame's face and no line under it, so tab and page are one
 * piece; the other tabs are outlines, behind it.
 */
class PageTab : public juce::Button
{
public:
    explicit PageTab (const juce::String& label);

    void paintButton (juce::Graphics&, bool highlighted, bool down) override;
};

/**
 * A two-position slide switch, as on the back panel of a drum machine: a cap
 * that slides in a dark slot, on to the right, with its legend and a lamp that
 * is lit while it is on.
 */
class SlideSwitch : public juce::Button, private juce::Timer
{
public:
    explicit SlideSwitch (const juce::String& legend);

    /** The width of the legend, the lamp and the slot. */
    int idealWidth() const;

    void paintButton (juce::Graphics&, bool highlighted, bool down) override;

private:
    void clicked() override;
    void timerCallback() override;

    /** Where the cap is, from 0 (off) to 1 (on); it slides there after a click. */
    float position = 1.0f;
};

/**
 * Text that opens a web page when clicked: the maker's address, printed small
 * and dim on the panel, or a notice in the panel's bright legend lettering.
 */
class SiteLink : public juce::Component, public juce::SettableTooltipClient
{
public:
    enum class Look { address, notice };

    SiteLink (const juce::String& text, const juce::URL& url, Look look = Look::address);

    /** Shows [text] and opens [url]. */
    void setLink (const juce::String& text, const juce::URL& url);

    /** The width the text needs. */
    int idealWidth() const;

    void paint (juce::Graphics&) override;
    void mouseEnter (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;

private:
    juce::Font font() const;

    juce::String text;
    juce::URL url;
    Look look;
};

/** The maker's plate: the plug-in's name, printed on the panel, that opens a small menu when clicked. */
class MakerPlate : public juce::Component, public juce::SettableTooltipClient
{
public:
    explicit MakerPlate (const juce::String& name);

    std::function<void()> onClick;

    /** The width the name needs. */
    int idealWidth() const;

    void paint (juce::Graphics&) override;
    void mouseUp (const juce::MouseEvent&) override;

private:
    juce::String name;
};

/** A printed label under or over a control, in the panel's legend lettering. */
class Legend : public juce::Component
{
public:
    explicit Legend (const juce::String& text = {}, juce::Justification justification = juce::Justification::centredLeft);

    void setText (const juce::String& text);
    void setColour (juce::Colour colour);

    void paint (juce::Graphics&) override;

private:
    juce::String text;
    juce::Justification justification;
    juce::Colour colour = theme::colour::legendDim;
};

/** Turns of a mouse wheel, or swipes of a trackpad, counted in whole steps. */
class WheelSteps
{
public:
    /** The steps this turn completes: up or to the right counts up. A wheel with notches steps once a notch; a trackpad once for about 25 points of a swipe, not for the glide after it. */
    int add (const juce::MouseWheelDetails& details);

private:
    float turned = 0.0f;
};

/**
 * A choice from a list, the way hardware steps through presets: two arrow keys
 * around a small display window, in plain lettering. A click on the display
 * opens the list; the mouse wheel over the selector, or a drag on its display
 * (up or to the right: on), steps through it as the arrow keys do.
 */
class Selector : public juce::Component, public juce::SettableTooltipClient
{
public:
    Selector (const juce::String& label, std::vector<std::pair<juce::String, juce::String>> choices);

    /** The id of the choice. */
    void setSelected (const juce::String& id);
    juce::String selected() const;

    std::function<void (const juce::String& id)> onChange;

    void setHelp (const juce::String& text);

    void resized() override;
    void paint (juce::Graphics&) override;
    void enablementChanged() override { repaint(); }
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;

    /** How far a drag goes for one choice. */
    static constexpr int pixelsPerChoice = 8;

private:
    /** Moves [delta] choices on. Only the arrow keys go round: a wheel or a drag stops at the ends. */
    void step (int delta, bool mayWrap);

    juce::String label;
    std::vector<std::pair<juce::String, juce::String>> choices; // id, name
    int index = 0;
    /* the choice a drag on the display started from (-1: no drag) */
    int dragFrom = -1;
    WheelSteps wheel;
    KeyButton previous { {}, KeyButton::Style::dark, KeyButton::Lamp::none, KeySymbol::back };
    KeyButton next { {}, KeyButton::Style::dark, KeyButton::Lamp::none, KeySymbol::next };
    /* the display window between the arrow keys */
    juce::Rectangle<int> field;
};

/**
 * An amount on a big knob, after the TEMPO knob of a classic drum machine: its
 * name over it, a printed ring around it with a dot for every position and
 * numbers at some, and the setting in words under it. A drag (up or to the
 * right: on) or the mouse wheel turns it, a double click sets it back.
 */
class Knob : public juce::Component, public juce::SettableTooltipClient, private juce::Timer
{
public:
    /** [positions]: id and name of each, from the first on; [numbers]: the ids printed on the ring; [normal]: where a double click sets it. */
    Knob (const juce::String& label, std::vector<std::pair<juce::String, juce::String>> positions, juce::StringArray numbers, const juce::String& normal);

    void setSelected (const juce::String& id);
    juce::String selected() const { return positions[static_cast<std::size_t> (index)].first; }

    std::function<void (const juce::String& id)> onChange;

    void paint (juce::Graphics&) override;
    void enablementChanged() override { repaint(); }
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;

    /** How far a drag goes for one position: the whole turn takes about as long on every knob. */
    int pixelsPerPosition() const;

private:
    void timerCallback() override;
    int indexOf (const juce::String& id) const;
    /** Turns the knob to position [next], as far as there are, and tells it. */
    void turnTo (int next);
    /** The knob goes to its position, in a few frames when it is in view. */
    void follow();
    int last() const { return static_cast<int> (positions.size()) - 1; }

    juce::String label;
    std::vector<std::pair<juce::String, juce::String>> positions; // id, name
    juce::StringArray numbers;
    juce::String normal;
    int index = 0;
    /* where the knob shows: a position, or between two on its way */
    float shown = 0.0f;
    int dragFrom = 0;
    WheelSteps wheel;
    /* the picture drawn last, and what it is of */
    juce::Image picture;
    float pictureTurn = -1.0f;
    int picturePixels = 0;
};

/**
 * A choice from folders, as a sound browser lists its presets: the folders on
 * the left, the items of the open folder on the right in columns, all behind
 * display glass. A click on a folder opens it, a click on an item chooses it.
 * A chosen item is lit in the display's teal and named after its folder.
 * Pointing at an item puts its description in the help line. A folder with
 * more items than fit shows marks at the side they go on: click one or turn
 * the mouse wheel to see them.
 */
class Browser : public juce::Component, public juce::SettableTooltipClient
{
public:
    struct Item
    {
        juce::String folder, id, name, help;
    };

    /** The items, folder by folder: the folders show in the order they first appear. */
    void setItems (std::vector<Item> items);
    /** The chosen items: one in all, or one in each folder. A newly chosen item's folder opens, with the item in view. */
    void setChosen (std::vector<juce::String> ids);
    void openFolder (const juce::String& folder);
    const juce::String& openedFolder() const { return opened; }

    std::function<void (const Item&)> onChoose;
    std::function<void (const juce::String& folder)> onOpen;

    /** Where an item shows, while its folder is open and it is in view. */
    juce::Rectangle<int> itemArea (const juce::String& id) const;
    juce::Rectangle<int> folderArea (const juce::String& folder) const;

    juce::String getTooltip() override;
    void paint (juce::Graphics&) override;
    void resized() override
    {
        firstColumn = 0;
        showChosen();
    }
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;

    static constexpr int rowHeight = 24;

private:
    std::vector<juce::String> folders() const;
    std::vector<const Item*> openItems() const;
    juce::Rectangle<int> folderRow (int index) const;
    /** The items' area, its rows and columns, and the column of a [index]th item. */
    juce::Rectangle<int> itemsArea() const;
    int rows() const;
    int columns() const;
    juce::Rectangle<int> itemRow (int index) const;
    /** The last column that can be the first in view. */
    int lastFirstColumn() const;
    void scrollColumns (int columns);
    void hover (juce::Point<int>);
    /** Scrolls the open folder's chosen item into view. */
    void showChosen();

    std::vector<Item> items;
    std::vector<juce::String> chosen;
    juce::String opened;
    int hoveredFolder = -1, hoveredItem = -1;
    /* the first column in view, when the open folder has more items than fit */
    int firstColumn = 0;
    WheelSteps wheel;
};

/**
 * A small keyboard to give a syllable its note: three octaves around the
 * song's note, which is marked with a dot. The chosen note's key has its lamp
 * lit. The C keys carry their names, as Live names keys.
 */
class NoteKeyboard : public juce::Component, public juce::SettableTooltipClient
{
public:
    NoteKeyboard();

    /** The song's note, and the chosen note (-1: none). */
    void setNotes (int base, int chosen);

    /** The song's key (rv::scale): the keys outside it are darker. 0: no key, all alike. */
    void setKey (int key);

    std::function<void (int note)> onNote;

    void paint (juce::Graphics&) override;
    void mouseUp (const juce::MouseEvent&) override;

    static constexpr int octaves = 3;

    /** Whether [note] is a black key. */
    static bool isBlack (int note);

private:
    /** The C the keyboard starts on: an octave or more below the song's note. */
    int lowest() const;
    juce::Rectangle<float> keyArea (int note) const;

    int base = 48;
    int chosen = -1;
    int key = 0;
};

/** The data of one step key: the syllable that starts on it, and whether a syllable holds over it. */
struct StepCell
{
    juce::String syllable;
    bool hold = false;
    bool stressed = false;
    /** The syllable's own note when it is not on the song's note, as Live names it: "D#2". */
    juce::String note;
};

/**
 * The step row: the last four steps of the bar before (the pickup) and the
 * sixteen steps of a bar, in the four colour groups of a classic drum
 * machine. A lamp above every key follows the playhead.
 */
class StepRow : public juce::Component, public juce::SettableTooltipClient
{
public:
    StepRow();

    /**
     * [pickup] holds the last four steps of the bar before, [bar] the steps of
     * the bar (16, or 12 in triplets); the labels go over the two groups.
     */
    void setSteps (std::vector<StepCell> pickup, std::vector<StepCell> bar, const juce::String& pickupLabel, const juce::String& barLabel);

    /** The lit lamp: a step of the bar, or of the pickup when [inPickup]; -1 for none. */
    void setLamp (int step, bool inPickup);

    /** The chosen step, ringed: a step of the bar, or of the pickup when [inPickup]; -1 for none. */
    void setChosen (int step, bool inPickup);

    /** A click on a step of the bar, or of the pickup when [inPickup]. */
    std::function<void (int step, bool inPickup)> onStep;

    /*
     * A syllable worked on the keys themselves. Keys count from 0, the first of
     * the four before the bar, to 3 + the steps of the bar.
     */
    /** A syllable dragged from [fromKey] to [toKey]. [moveRoom]: the first and last key it may go to. */
    std::function<void (int fromKey, int toKey)> onMove;
    std::function<std::pair<int, int> (int key)> moveRoom;
    /** The right edge of a syllable dragged to [lastKey]: it sounds up to that key. [reach]: the last key it may sound on. */
    std::function<void (int key, int lastKey)> onStretch;
    std::function<int (int key)> reach;
    /** The mouse wheel over a syllable: its note [semitones] up or down. */
    std::function<void (int key, int semitones)> onTurn;

    /**
     * Room left free in the label rows: at the right end of the pickup's, for
     * its switch, and at the start and the right end of the bar's, for the
     * keys that page through the lines and for a switch.
     */
    void setLabelRoom (int pickupWidth, int barIndent, int barWidth);
    /** What the bar's label row says. */
    const juce::String& barLabelText() const { return barLabel; }

    /**
     * A line of more than one bar, drawn small in the bar's label row: a strip
     * per bar with a mark on every step a syllable starts on and a thin line
     * where one holds, the bar the row shows brighter. One bar or none: the
     * plain rule.
     */
    void setBarMap (std::vector<std::vector<StepCell>> bars, int shown);
    /** A click on a bar of that strip. */
    std::function<void (int bar)> onBar;

    /** The four keys before the bar stand for a pickup the song does not have: dark, and a click on them does nothing. */
    void setPickupOff (bool off);

    void paint (juce::Graphics&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;

    /** How wide the right edge of a syllable's key is that stretches it. */
    static constexpr float edgeWidth = 9.0f;

    /** Where key [index] is: 0 to 3 the pickup, then the steps of the bar. */
    juce::Rectangle<float> keyArea (int index) const;
    /** Where bar [index] of the bar map is, after the bar's label. */
    juce::Rectangle<float> barMapArea (int index) const;

private:
    /** The key at [position], or -1. */
    int keyAt (juce::Point<float> position) const;
    juce::Rectangle<float> barLabelArea() const;
    const StepCell* cellOf (int key) const;
    /** A key with a syllable that can be worked on: not one of a pickup that is off. */
    bool holdsSyllable (int key) const;
    bool onRightEdge (int key, juce::Point<float> position) const;
    /** [group]: the colour group of the key, -1 for a dark key that plays nothing. */
    void paintKey (juce::Graphics&, juce::Rectangle<float> area, int number, int group, const StepCell& cell, bool lamp, bool chosen) const;

    std::vector<StepCell> pickup, bar;
    juce::String pickupLabel, barLabel { "BAR 1" };
    int lamp = -1;
    bool lampInPickup = false;
    int chosen = -1;
    bool chosenInPickup = false;
    int pickupLabelRoom = 0, labelIndent = 0, labelRoom = 0;
    bool pickupOff = false;
    std::vector<std::vector<StepCell>> barMap;
    int mapShown = 0;
    /* a syllable being dragged: moved, or stretched by its right edge, from [dragKey] to [dragTo] within [dragRange] */
    enum class Drag { none, move, stretch };
    Drag drag = Drag::none;
    int dragKey = -1, dragTo = -1;
    std::pair<int, int> dragRange { 0, 0 };
    WheelSteps wheel;
};
