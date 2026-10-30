#pragma once

#include <PluginEditor.h>
#include <PluginProcessor.h>

#include <functional>
#include <optional>
#include <vector>

/**
 * A demo film of Robot Vocal, made from the plugin itself: the processor plays
 * PREVIEW at a tempo the film sets and its output is the sound track, while its
 * editor is painted into every frame. A script puts actions, cursor and camera
 * moves and captions on the timeline, in seconds of film. Every action lands
 * on the frame at or after its time; an action that changes the song can hold
 * the film still until the plugin has rendered it.
 */
class Film
{
public:
    static constexpr int width = 1920, height = 1080, fps = 30;
    static constexpr int sampleRate = 48'000;

    /** Where the panel is in the frame, and which part of the panel shows there (the same shape). */
    struct Shot
    {
        juce::Rectangle<float> view;
        juce::Rectangle<float> camera;
    };

    /** Captions go in a column left of the panel, or in a band under it. */
    enum class Place { column, band };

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
    void caption (double start, double end, Place place, juce::String kicker, juce::String title, juce::String body);
    void cursorTo (double time, double duration, Target target);
    void cursorTo (double time, double duration, juce::Component& c);
    void showCursor (double time, bool visible);

    /** The cursor presses [button] at [time] and lets go a moment later, which clicks it. */
    void click (double time, juce::Button& button, bool waitForRender = false);

    /** The cursor clicks at [target], which does [action]. */
    void clickAt (double time, Target target, std::function<void()> action, bool waitForRender = false);

    /** Types [text] at the end of the lyrics, about [charsPerSecond]; returns when it is done. */
    double type (double start, double charsPerSecond, const juce::String& text);

    /**
     * A cut to [bpm]: PREVIEW stops and its sound dies away off the film, [setup]
     * changes the song, the film holds until it is rendered, and with
     * [startPreview] PREVIEW starts on the cut's frame.
     */
    void cut (double time, double bpm, std::function<void()> setup, bool startPreview = true);

    void endCard (double time);
    void fadeOut (double time, double duration);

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
        Place place;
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

    void process (int frames, float* left, float* right);
    void pump (int milliseconds);
    void waitForRender();
    void moveMouse (juce::Point<float> onPanel);
    Shot shotAt (double time) const;
    juce::Point<float> cursorAt (double time) const;
    float cursorAlpha (double time) const;
    float gainAt (double time) const;
    void paintFrame (juce::Image& frame, double time);
    void paintCaption (juce::Graphics&, const Caption&, double time, const Shot&) const;
    void paintEndCard (juce::Graphics&, double time) const;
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
    double endCardTime = -1.0, fadeStart = -1.0, fadeLength = 1.0;
    double typingFrom = -1.0, typingTo = -1.0;
    juce::Random random { 1978 };

    static constexpr int blockSize = 400;
    /** The whole film a little under full scale: the plugin's own peaks stay below clipping. */
    static constexpr float masterGain = 0.65f;
};
