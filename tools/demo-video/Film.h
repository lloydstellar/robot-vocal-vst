#pragma once

#include <PluginEditor.h>
#include <PluginProcessor.h>

#include <functional>
#include <optional>
#include <vector>

/**
 * A demo film of Robot Vocal for a phone, upright, made from the plugin
 * itself: the processor plays PREVIEW at a tempo the film sets and its output
 * is the sound track, while parts of its editor are painted into every frame,
 * enlarged, as tiles under the captions. A script puts actions, cursor and
 * camera moves and captions on the timeline, in seconds of film. Every action
 * lands on the frame at or after its time; an action that changes the song can
 * hold the film still until the plugin has rendered it.
 */
class Film
{
public:
    static constexpr int width = 1080, height = 1920, fps = 30;
    static constexpr int sampleRate = 48'000;

    /** Where a tile is in the frame, and which part of the panel shows in it (the same shape). */
    struct Tile
    {
        juce::Rectangle<float> view;
        juce::Rectangle<float> camera;
    };

    /** The tiles a frame shows. A move between two shots of as many tiles glides; any other is a cut. */
    using Shot = std::vector<Tile>;

    /** A point on the panel, found when it is needed: controls on a page only get their place when the page shows them. */
    using Target = std::function<juce::Point<float>()>;

    Film();
    ~Film();

    PluginProcessor& plugin() { return processor; }
    juce::Component& panel() { return *editor; }

    /** The time of the frame an action at [time] lands on. */
    static double frameTime (double time);

    void at (double time, std::function<void()> action, bool waitForRender = false);
    void shot (double time, double duration, Shot target);
    /** A caption over the tiles: a kicker in amber over a title, and an optional smaller line under it. */
    void caption (double start, double end, juce::String kicker, juce::String title, juce::String body = {});
    void cursorTo (double time, double duration, Target target);
    void cursorTo (double time, double duration, juce::Component& c);
    void showCursor (double time, bool visible);

    /** The cursor presses [button] at [time] and lets go a moment later, which clicks it. */
    void click (double time, juce::Button& button, bool waitForRender = false);

    /** The mouse goes down and up at [target], as a click there: for controls that act on the mouse themselves. */
    void press (double time, Target target, bool waitForRender = false);

    /** The mouse goes down at [from], moves with the cursor to [to] over [duration] and lets go there. */
    void drag (double time, double duration, Target from, Target to, bool waitForRender = false);

    /** The mouse wheel turns [notches] at [target], one notch every [spacing] seconds: up counts up. */
    void wheel (double time, Target target, int notches, double spacing, bool waitForRender = false);

    /**
     * [old] in the lyrics is selected at [start], then typed over with [text]
     * at about [charsPerSecond]; no [old]: [text] is typed at the end. Returns
     * when it is typed.
     */
    double typeOver (double start, double charsPerSecond, const juce::String& old, const juce::String& text);

    /** Where [text] is in the lyrics, on the panel; no [text]: the end of the lyrics. */
    juce::Rectangle<float> lyricsArea (const juce::String& text);

    /** From [start] to [end] the cursor carries a MIDI clip, as when the clip is dragged out of the panel. */
    void carryClip (double start, double end);

    /**
     * A cut to [bpm]: PREVIEW stops and its sound dies away off the film, [setup]
     * changes the song, the film holds until it is rendered, and PREVIEW plays
     * on so that the cut's frame is the bar line of the first line, or with
     * [barsIn] that many bars later.
     */
    void cut (double time, double bpm, std::function<void()> setup, int barsIn = 0);

    /** How long before that bar line the cut's frame comes, so the consonants before the beat are heard. */
    static constexpr double leadIn = 0.04;

    /** From [time] to the end the captions make way for the name, the price, the systems and the site. */
    void endCard (double time);

    /** A key on the panel by its legend, or nullptr. */
    juce::Button* key (const juce::String& text, juce::Component* within = nullptr);
    /** A selector by the start of its help text, or nullptr. */
    Selector* selector (const juce::String& helpStart, juce::Component* within = nullptr);
    /** The arrow keys of a selector: back and next. */
    std::pair<juce::Button*, juce::Button*> arrows (Selector&);

    template <typename Type>
    std::vector<Type*> all (juce::Component* within = nullptr)
    {
        std::vector<Type*> out;
        findAll (within != nullptr ? *within : *editor, out);
        return out;
    }

    /** Where the middle of [c] is on the panel. */
    juce::Point<float> centreOf (juce::Component& c) const;
    juce::Rectangle<float> areaOf (juce::Component& c) const;

    /** Renders the film to an MP4 (and its sound track to a WAV beside it). With [stills], only paints the frames at those times as PNGs. */
    bool render (const juce::File& out, double length, const std::vector<double>& stills = {});

private:
    struct Head : juce::AudioPlayHead
    {
        double bpm = 120.0;
        juce::Optional<PositionInfo> getPosition() const override;
    };

    struct Event
    {
        double time;
        std::function<void()> action;
        bool waitForRender;
    };

    struct Shift
    {
        double start, duration;
        Shot to;
    };

    struct CursorMove
    {
        double start, duration;
        Target target;
        mutable std::optional<juce::Point<float>> to;
    };

    struct Click
    {
        double time;
        Target target;
        mutable std::optional<juce::Point<float>> at;
    };

    struct Caption
    {
        double start, end;
        juce::String kicker, title, body;
    };

    template <typename Type>
    static void findAll (juce::Component& root, std::vector<Type*>& out)
    {
        for (auto* child : root.getChildren())
        {
            if (auto* found = dynamic_cast<Type*> (child))
                out.push_back (found);
            findAll<Type> (*child, out);
        }
    }

    LyricsEditor& lyrics();
    void process (int frames, float* left, float* right);
    void pump (int milliseconds);
    void waitForRender();
    /** The mouse over the panel, held down or not, in JUCE's own events. */
    void mouseAt (juce::Point<float> onPanel, bool down);
    Shot shotAt (double time) const;
    juce::Point<float> cursorAt (double time) const;
    float cursorAlpha (double time) const;
    float gainAt (double time) const;
    /** Where [onPanel] is in the frame, in the first tile that shows it; nothing when none does. */
    std::optional<juce::Point<float>> toFrame (juce::Point<float> onPanel, const Shot&) const;
    void paintFrame (juce::Image& frame, double time);
    void paintTile (juce::Graphics&, const Tile&, double time);
    void paintCaption (juce::Graphics&, const Caption&, double time) const;
    void paintEndCard (juce::Graphics&, double time) const;
    void paintClip (juce::Graphics&, juce::Point<float> at, float alpha) const;
    void paintCursor (juce::Graphics&, juce::Point<float> at, float alpha) const;

    Head head;
    PluginProcessor processor;
    std::unique_ptr<juce::AudioProcessorEditor> editor;
    juce::AudioBuffer<float> block;
    juce::MidiBuffer midi;

    std::vector<Event> events;
    Shot firstShot;
    std::vector<Shift> shots;
    juce::Point<float> firstCursor { 300.0f, 470.0f };
    std::vector<CursorMove> cursorMoves;
    std::vector<std::pair<double, bool>> cursorShown;
    std::vector<Click> clicks;
    std::vector<Caption> captions;
    std::vector<double> cuts;
    /* when the lyrics are typed, and when the cursor carries the clip */
    std::vector<std::pair<double, double>> typing, carrying;
    bool mouseDown = false;
    double endCardTime = -1.0;
    juce::Random random { 1978 };

    static constexpr int blockSize = 400;
    /** The whole film a little under full scale: the plugin's own peaks stay below clipping. */
    static constexpr float masterGain = 0.65f;
};
