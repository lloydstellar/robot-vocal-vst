#include "Film.h"

#include "VideoWriter.h"

#include <juce_audio_formats/juce_audio_formats.h>

#include <iostream>

using namespace theme;

namespace
{
    float easeInOut (float x)
    {
        x = juce::jlimit (0.0f, 1.0f, x);
        return x < 0.5f ? 4.0f * x * x * x : 1.0f - std::pow (-2.0f * x + 2.0f, 3.0f) / 2.0f;
    }

    juce::Rectangle<float> mix (juce::Rectangle<float> a, juce::Rectangle<float> b, float k)
    {
        return { a.getX() + (b.getX() - a.getX()) * k, a.getY() + (b.getY() - a.getY()) * k,
            a.getWidth() + (b.getWidth() - a.getWidth()) * k, a.getHeight() + (b.getHeight() - a.getHeight()) * k };
    }

    /** Lays out wrapped text from [x, y] and draws it; returns its height. */
    float drawWrapped (juce::Graphics& g, const juce::String& text, const juce::Font& font, juce::Colour colour, float x, float y, float width)
    {
        if (text.isEmpty())
            return 0.0f;
        juce::AttributedString s;
        s.append (text, font, colour);
        s.setWordWrap (juce::AttributedString::byWord);
        s.setLineSpacing (font.getHeight() * 0.04f);
        juce::TextLayout layout;
        layout.createLayout (s, width);
        layout.draw (g, { x, y, width, layout.getHeight() });
        return layout.getHeight();
    }

    /** Fades in over [in] seconds from [start] (at once from the first frame) and out over [out] seconds before [end]. */
    float fadeWindow (double t, double start, double end, double in, double out)
    {
        if (t < start || t >= end)
            return 0.0f;
        const auto rise = start <= 0.0 ? 1.0 : (t - start) / in;
        return static_cast<float> (juce::jmin (1.0, rise, (end - t) / out));
    }

    juce::AffineTransform tileTransform (const Film::Tile& tile)
    {
        const float scale = tile.view.getWidth() / tile.camera.getWidth();
        return juce::AffineTransform::translation (-tile.camera.getX(), -tile.camera.getY()).scaled (scale).translated (tile.view.getX(), tile.view.getY());
    }

    void stopFocusOnClick (juce::Component& c)
    {
        c.setMouseClickGrabsKeyboardFocus (false);
        for (auto* child : c.getChildren())
            stopFocusOnClick (*child);
    }

    const juce::Colour background { 0xff0b0b0a };
    const juce::Colour bodyText = colour::legend.interpolatedWith (colour::legendDim, 0.25f);

    /* the captions: a column clear of the app's buttons at the right and of its text at the top */
    constexpr float captionX = 110.0f, captionWidth = 830.0f, captionTop = 300.0f;
}

juce::Optional<juce::AudioPlayHead::PositionInfo> Film::Head::getPosition() const
{
    /* a host that stands still at this tempo: PREVIEW plays only then */
    PositionInfo info;
    info.setBpm (bpm);
    info.setIsPlaying (false);
    info.setTimeSignature (TimeSignature { 4, 4 });
    info.setPpqPosition (0.0);
    info.setPpqPositionOfLastBarStart (0.0);
    return info;
}

Film::Film()
{
    processor.setPlayHead (&head);
    processor.setRateAndBufferSizeDetails (sampleRate, blockSize);
    processor.prepareToPlay (sampleRate, blockSize);
    block.setSize (2, blockSize);
    processor.song().setProperty (songState::ids::editorWidth, PanelView::baseWidth, nullptr);
    editor.reset (processor.createEditorAndMakeActive());

    /*
     * The panel's help line says what the control under the mouse does, and
     * some controls act on the mouse themselves. To let the film's cursor work
     * them, the editor gets a window far off the screen that never takes the
     * focus, and the film moves a mouse over it in JUCE's own events; the real
     * mouse is never touched. A click there takes no keyboard focus either.
     */
    editor->setTopLeftPosition (-20'000, -20'000);
    editor->addToDesktop (juce::ComponentPeer::windowIsTemporary | juce::ComponentPeer::windowIgnoresKeyPresses);
    editor->setVisible (true);
    stopFocusOnClick (*editor);
    pump (300);

    firstShot = { { { 40.0f, 700.0f, 1000.0f, 660.0f }, { 0.0f, 0.0f, 1000.0f, 660.0f } } };
}

Film::~Film()
{
    processor.editorBeingDeleted (editor.get());
    editor = nullptr;
}

double Film::frameTime (double time) { return std::ceil (time * fps - 1e-6) / fps; }

void Film::at (double time, std::function<void()> action, bool wait) { events.push_back ({ time, std::move (action), wait }); }

void Film::shot (double time, double duration, Shot target) { shots.push_back ({ time, duration, std::move (target) }); }

void Film::caption (double start, double end, juce::String kicker, juce::String title, juce::String body)
{
    captions.push_back ({ start, end, std::move (kicker), std::move (title), std::move (body) });
}

void Film::cursorTo (double time, double duration, Target target) { cursorMoves.push_back ({ time, duration, std::move (target), {} }); }

void Film::cursorTo (double time, double duration, juce::Component& c)
{
    cursorTo (time, duration, [this, safe = juce::Component::SafePointer<juce::Component> (&c)] { return centreOf (*safe); });
}

void Film::showCursor (double time, bool visible) { cursorShown.emplace_back (time, visible); }

void Film::click (double time, juce::Button& button, bool wait)
{
    juce::Component::SafePointer<juce::Button> b (&button);
    clicks.push_back ({ time, [this, b] { return centreOf (*b); }, {} });
    at (time, [b] {
        if (b != nullptr)
            b->setState (juce::Button::buttonDown);
    });
    at (time + 0.12, [this, b] {
        if (b == nullptr)
            return;
        b->setState (juce::Button::buttonNormal);
        b->triggerClick();
        pump (5);
    }, wait);
}

void Film::press (double time, Target target, bool wait)
{
    auto point = std::make_shared<juce::Point<float>>();
    clicks.push_back ({ time, target, {} });
    at (time, [this, target, point] {
        *point = target();
        mouseAt (*point, true);
        pump (5);
    });
    at (time + 0.1, [this, point] {
        mouseAt (*point, false);
        pump (5);
    }, wait);
}

void Film::drag (double time, double duration, Target from, Target to, bool wait)
{
    clicks.push_back ({ time, from, {} });
    at (time, [this, from] {
        mouseAt (from(), true);
        pump (5);
    });
    cursorTo (time, duration, to);
    at (time + duration + 1.0 / fps, [this, to] {
        mouseAt (to(), false);
        pump (5);
    }, wait);
}

void Film::wheel (double time, Target target, int notches, double spacing, bool wait)
{
    for (int i = 0; i < std::abs (notches); ++i)
        at (time + spacing * i, [this, target, up = notches > 0] {
            if (auto* peer = editor->getPeer())
            {
                juce::MouseWheelDetails details;
                details.deltaX = 0.0f;
                details.deltaY = up ? 0.25f : -0.25f;
                details.isReversed = false;
                details.isSmooth = false;
                details.isInertial = false;
                peer->handleMouseWheel (juce::MouseInputSource::InputSourceType::mouse, target(), juce::Time::currentTimeMillis(), details);
            }
            pump (5);
        }, wait && i == std::abs (notches) - 1);
}

LyricsEditor& Film::lyrics() { return *all<LyricsEditor>().front(); }

juce::Rectangle<float> Film::lyricsArea (const juce::String& text)
{
    auto& l = lyrics();
    if (text.isEmpty())
        return editor->getLocalArea (&l, l.getCaretRectangleForCharIndex (l.getTotalNumChars())).toFloat();
    const int from = l.getText().indexOf (text);
    if (from < 0)
        return areaOf (l).withSizeKeepingCentre (2.0f, 2.0f);
    const auto bounds = l.getTextBounds ({ from, from + text.length() }).getBounds();
    return editor->getLocalArea (&l, bounds).toFloat();
}

double Film::typeOver (double start, double charsPerSecond, const juce::String& old, const juce::String& text)
{
    clicks.push_back ({ start, [this, old] { return lyricsArea (old).getCentre(); }, {} });
    at (start, [this, old] {
        auto& l = lyrics();
        const int from = old.isEmpty() ? l.getTotalNumChars() : l.getText().indexOf (old);
        if (from >= 0)
            l.setHighlightedRegion ({ from, from + old.length() });
        else
            std::cerr << "warning: no \"" << old << "\" in the lyrics" << std::endl;
    });
    auto t = start + 0.35;
    for (const auto c : text)
    {
        at (t, [this, s = juce::String::charToString (c)] { lyrics().insertTextAtCaret (s); });
        t += (0.55 + 0.9 * random.nextDouble()) / charsPerSecond * (c == ' ' ? 1.6 : 1.0);
    }
    typing.emplace_back (start, t);
    return t;
}

void Film::carryClip (double start, double end) { carrying.emplace_back (start, end); }

void Film::cut (double time, double bpm, std::function<void()> setup, int barsIn)
{
    const auto t = frameTime (time);
    cuts.push_back (t);
    at (t, [this, bpm, setup] {
        processor.setPreview (false);
        process (2 * sampleRate, nullptr, nullptr);
        head.bpm = bpm;
        if (setup)
            setup();
        /* the processor reads the tempo from the play head */
        process (blockSize, nullptr, nullptr);
    }, true);
    at (t, [this, bpm, barsIn] {
        /* PREVIEW starts a beat before the first line's bar line, and is heard a latency after it plays */
        processor.setPreview (true);
        const auto beat = 60.0 / bpm;
        const auto preroll = beat * (1 + 4 * barsIn) + PluginProcessor::latencySeconds - leadIn;
        process (static_cast<int> (std::lround (preroll * sampleRate)), nullptr, nullptr);
        /* the panel's lamps and display catch up with what plays */
        pump (60);
    });
}

void Film::endCard (double time) { endCardTime = time; }

juce::Button* Film::key (const juce::String& text, juce::Component* within)
{
    for (auto* b : all<juce::Button> (within))
        if (b->getButtonText() == text)
            return b;
    return nullptr;
}

Selector* Film::selector (const juce::String& helpStart, juce::Component* within)
{
    for (auto* s : all<Selector> (within))
        if (s->getTooltip().startsWith (helpStart))
            return s;
    return nullptr;
}

std::pair<juce::Button*, juce::Button*> Film::arrows (Selector& s)
{
    const auto keys = all<KeyButton> (&s);
    return { keys[0], keys[1] };
}

juce::Rectangle<float> Film::areaOf (juce::Component& c) const { return editor->getLocalArea (&c, c.getLocalBounds()).toFloat(); }

juce::Point<float> Film::centreOf (juce::Component& c) const { return areaOf (c).getCentre(); }

void Film::process (int frames, float* left, float* right)
{
    for (int done = 0; done < frames;)
    {
        const int n = juce::jmin (blockSize, frames - done);
        block.setSize (2, n, false, false, true);
        midi.clear();
        processor.processBlock (block, midi);
        if (left != nullptr)
        {
            std::copy_n (block.getReadPointer (0), n, left + done);
            std::copy_n (block.getReadPointer (1), n, right + done);
        }
        done += n;
    }
}

void Film::pump (int milliseconds) { juce::MessageManager::getInstance()->runDispatchLoopUntil (milliseconds); }

void Film::waitForRender()
{
    /* the processor asks for a render a quarter of a second after the last change, and is busy until it is published */
    const auto start = juce::Time::getMillisecondCounterHiRes();
    for (;;)
    {
        pump (10);
        const auto waited = juce::Time::getMillisecondCounterHiRes() - start;
        if (waited >= 450.0 && ! processor.rendering())
            return;
        if (waited > 20'000.0)
        {
            std::cerr << "warning: no new render after 20 s" << std::endl;
            return;
        }
    }
}

void Film::mouseAt (juce::Point<float> onPanel, bool down)
{
    mouseDown = down;
    if (auto* peer = editor->getPeer())
        peer->handleMouseEvent (juce::MouseInputSource::InputSourceType::mouse, onPanel,
            down ? juce::ModifierKeys (juce::ModifierKeys::leftButtonModifier) : juce::ModifierKeys(), juce::MouseInputSource::defaultPressure,
            juce::MouseInputSource::defaultOrientation, juce::Time::currentTimeMillis());
}

Film::Shot Film::shotAt (double t) const
{
    auto current = firstShot;
    for (const auto& m : shots)
    {
        if (t >= m.start + m.duration)
            current = m.to;
        else if (t >= m.start)
        {
            if (m.to.size() != current.size())
                return m.to;
            const auto k = easeInOut (static_cast<float> ((t - m.start) / m.duration));
            Shot between;
            for (std::size_t i = 0; i < current.size(); ++i)
                between.push_back ({ mix (current[i].view, m.to[i].view, k), mix (current[i].camera, m.to[i].camera, k) });
            return between;
        }
        else
            break;
    }
    return current;
}

juce::Point<float> Film::cursorAt (double t) const
{
    auto current = firstCursor;
    for (const auto& m : cursorMoves)
    {
        if (t < m.start)
            break;
        /* the target is found on the first frame of the move, after that frame's actions */
        if (! m.to.has_value())
            m.to = m.target();
        if (t >= m.start + m.duration)
            current = *m.to;
        else
        {
            const auto k = easeInOut (static_cast<float> ((t - m.start) / m.duration));
            return current + (*m.to - current) * k;
        }
    }
    return current;
}

float Film::cursorAlpha (double t) const
{
    float alpha = 0.0f;
    for (const auto& [time, visible] : cursorShown)
    {
        if (t < time)
            break;
        const auto k = static_cast<float> (juce::jmin (1.0, (t - time) / 0.2));
        alpha = visible ? juce::jmax (alpha, k) : juce::jmin (alpha, 1.0f - k);
    }
    return alpha;
}

float Film::gainAt (double t) const
{
    float gain = masterGain;
    for (const auto c : cuts)
    {
        /* the old sound ends in a few milliseconds before a cut, the new one starts as softly after it */
        if (t < c && t > c - 0.012)
            gain *= static_cast<float> ((c - t) / 0.012);
        else if (t >= c && t < c + 0.004)
            gain *= static_cast<float> ((t - c) / 0.004);
    }
    return gain;
}

std::optional<juce::Point<float>> Film::toFrame (juce::Point<float> onPanel, const Shot& s) const
{
    for (const auto& tile : s)
        if (tile.camera.contains (onPanel))
            return onPanel.transformedBy (tileTransform (tile));
    return std::nullopt;
}

bool Film::render (const juce::File& out, double length, const std::vector<double>& stills)
{
    std::stable_sort (events.begin(), events.end(), [] (const Event& a, const Event& b) { return a.time < b.time; });
    std::stable_sort (shots.begin(), shots.end(), [] (const auto& a, const auto& b) { return a.start < b.start; });
    std::stable_sort (cursorMoves.begin(), cursorMoves.end(), [] (const auto& a, const auto& b) { return a.start < b.start; });
    std::stable_sort (cursorShown.begin(), cursorShown.end(), [] (const auto& a, const auto& b) { return a.first < b.first; });

    const bool filming = stills.empty();
    std::unique_ptr<VideoWriter> writer;
    if (filming)
    {
        out.deleteFile();
        writer = std::make_unique<VideoWriter> (out, width, height, fps, sampleRate);
        if (writer->error().isNotEmpty())
        {
            std::cerr << writer->error() << std::endl;
            return false;
        }
    }

    const int frames = static_cast<int> (std::ceil (length * fps - 1e-6));
    const auto totalSamples = static_cast<int> (std::llround (static_cast<double> (frames) * sampleRate / fps));
    juce::AudioBuffer<float> track (2, totalSamples);
    track.clear();
    juce::Image frame (juce::Image::ARGB, width, height, true, juce::SoftwareImageType());

    std::size_t next = 0;
    int produced = 0;
    juce::Point<float> lastMouse { -1.0f, -1.0f };
    for (int n = 0; n < frames; ++n)
    {
        const double t = static_cast<double> (n) / fps;
        while (next < events.size() && events[next].time <= t + 1e-9)
        {
            auto& e = events[next++];
            e.action();
            if (e.waitForRender)
                waitForRender();
        }

        /* the sound of this frame */
        const auto target = static_cast<int> (std::llround (static_cast<double> (n + 1) * sampleRate / fps));
        const int count = target - produced;
        auto* left = track.getWritePointer (0, produced);
        auto* right = track.getWritePointer (1, produced);
        process (count, left, right);
        for (int i = 0; i < count; ++i)
        {
            const auto gain = gainAt (static_cast<double> (produced + i) / sampleRate);
            left[i] *= gain;
            right[i] *= gain;
        }
        if (writer != nullptr)
            writer->addAudio (left, right, count);
        produced = target;

        /* the mouse over the panel, for its help line and for a drag; then the panel's timer reads what plays */
        const auto mouse = cursorAt (t);
        if (cursorAlpha (t) > 0.0f && mouse != lastMouse)
        {
            mouseAt (mouse, mouseDown);
            lastMouse = mouse;
        }
        pump (36);

        if (filming)
        {
            paintFrame (frame, t);
            writer->addFrame (frame);
            if (writer->error().isNotEmpty())
            {
                std::cerr << writer->error() << std::endl;
                return false;
            }
        }
        else
            for (const auto s : stills)
                if (s >= t && s < t + 1.0 / fps)
                {
                    paintFrame (frame, t);
                    const auto file = out.getChildFile ("still-" + juce::String (s, 2) + ".png");
                    file.deleteFile();
                    juce::FileOutputStream stream (file);
                    juce::PNGImageFormat().writeImageToStream (frame, stream);
                }
        if (n % 150 == 0)
            std::cout << juce::String (t, 1) << " s of " << juce::String (length, 1) << " s" << std::endl;
    }

    if (writer != nullptr && ! writer->finish())
    {
        std::cerr << writer->error() << std::endl;
        return false;
    }

    const auto wav = filming ? out.withFileExtension ("wav") : out.getChildFile ("track.wav");
    wav.deleteFile();
    std::unique_ptr<juce::OutputStream> stream = std::make_unique<juce::FileOutputStream> (wav);
    const auto options = juce::AudioFormatWriterOptions {}.withSampleRate (sampleRate).withNumChannels (2).withBitsPerSample (24);
    if (auto wavWriter = juce::WavAudioFormat().createWriterFor (stream, options))
        wavWriter->writeFromAudioSampleBuffer (track, 0, track.getNumSamples());
    std::cout << "peak " << juce::Decibels::gainToDecibels (track.getMagnitude (0, track.getNumSamples())) << " dBFS" << std::endl;
    return true;
}

void Film::paintFrame (juce::Image& frame, double t)
{
    juce::Graphics g (frame);
    g.setImageResamplingQuality (juce::Graphics::highResamplingQuality);
    const auto s = shotAt (t);

    g.fillAll (background);
    g.setGradientFill (juce::ColourGradient (juce::Colour (0xff1d1c19), width / 2.0f, 1000.0f, background, width / 2.0f, 2000.0f, true));
    g.fillAll();
    for (const auto& tile : s)
        paintTile (g, tile, t);

    for (const auto& c : clicks)
        if (t >= c.time && t < c.time + 0.4)
        {
            if (! c.at.has_value())
                c.at = c.target();
            if (const auto centre = toFrame (*c.at, s))
            {
                const auto k = static_cast<float> ((t - c.time) / 0.4);
                const float r = 14.0f + 30.0f * k;
                g.setColour (juce::Colours::white.withAlpha (0.6f * (1.0f - k)));
                g.drawEllipse (centre->x - r, centre->y - r, 2.0f * r, 2.0f * r, 3.0f);
            }
        }
    if (const auto alpha = cursorAlpha (t); alpha > 0.0f)
    {
        /* a clip carried out of the panel goes on off the tiles, at the scale of the first tile */
        const auto carried = std::any_of (carrying.begin(), carrying.end(), [t] (const auto& c) { return t >= c.first && t < c.second; });
        auto at = toFrame (cursorAt (t), s);
        if (! at.has_value() && carried && ! s.empty())
            at = cursorAt (t).transformedBy (tileTransform (s.front()));
        if (at.has_value())
        {
            if (carried)
                paintClip (g, *at, alpha);
            paintCursor (g, *at, alpha);
        }
    }

    for (const auto& c : captions)
        if (t >= c.start && t < c.end)
            paintCaption (g, c, t);
    if (endCardTime >= 0.0 && t >= endCardTime)
        paintEndCard (g, t);
}

void Film::paintTile (juce::Graphics& g, const Tile& tile, double t)
{
    juce::DropShadow (juce::Colours::black.withAlpha (0.75f), 50, { 0, 18 }).drawForRectangle (g, tile.view.toNearestInt());
    {
        juce::Graphics::ScopedSaveState save (g);
        juce::Path clip;
        clip.addRoundedRectangle (tile.view, 16.0f);
        g.reduceClipRegion (clip);
        g.addTransform (tileTransform (tile));
        editor->paintEntireComponent (g, true);

        /* the caret while the lyrics are typed: the window never has the focus, so the text field does not draw its own */
        for (const auto& [from, to] : typing)
            if (t >= from && t < to + 0.8)
            {
                auto& l = lyrics();
                if (l.isShowing() && (t < to || std::fmod (t - to, 0.6) < 0.3))
                {
                    const auto caret = editor->getLocalArea (&l, l.getCaretRectangleForCharIndex (l.getCaretPosition())).toFloat();
                    g.setColour (colour::legend);
                    g.fillRect (caret.withWidth (1.5f));
                }
            }
    }
    g.setColour (juce::Colour (0xff34322d));
    g.drawRoundedRectangle (tile.view.expanded (0.5f), 16.5f, 1.5f);
}

void Film::paintCaption (juce::Graphics& g, const Caption& c, double t) const
{
    const auto alpha = fadeWindow (t, c.start, c.end, 0.15, 0.12);
    const float rise = c.start <= 0.0 ? 0.0f : 16.0f * (1.0f - easeInOut (static_cast<float> ((t - c.start) / 0.2)));
    float y = captionTop + rise;
    y += drawWrapped (g, c.kicker, legend (40.0f, Weight::bold, 0.16f), colour::amber.withAlpha (alpha), captionX, y, captionWidth);
    y += 14.0f;
    y += drawWrapped (g, c.title, legend (86.0f, Weight::bold, 0.01f), colour::legend.withAlpha (alpha), captionX, y, captionWidth);
    y += 18.0f;
    drawWrapped (g, c.body, body (46.0f, Weight::medium), bodyText.withAlpha (alpha), captionX, y, captionWidth);
}

void Film::paintEndCard (juce::Graphics& g, double t) const
{
    const auto appear = [&] (double delay) { return easeInOut (static_cast<float> ((t - endCardTime - delay) / 0.3)); };
    auto a = appear (0.0);
    float y = captionTop - 40.0f + 16.0f * (1.0f - a);
    y += drawWrapped (g, "ROBOT VOCAL 0.2", legend (104.0f, Weight::bold, 0.06f), colour::legend.withAlpha (a), captionX, y, captionWidth);
    a = appear (0.25);
    y += 22.0f;
    y += drawWrapped (g, "Free. Windows, macOS, Linux.", body (54.0f, Weight::medium), bodyText.withAlpha (a), captionX, y, captionWidth);
    a = appear (0.5);
    y += 26.0f;
    drawWrapped (g, "lloydstellar.nl", legend (64.0f, Weight::bold, 0.04f), colour::amber.withAlpha (a), captionX, y, captionWidth);
}

void Film::paintClip (juce::Graphics& g, juce::Point<float> at, float alpha) const
{
    /* a MIDI clip as a host draws one: a bar of notes, one for each line, each a key higher */
    const juce::Rectangle<float> clip { at.x + 26.0f, at.y + 26.0f, 250.0f, 120.0f };
    g.setColour (juce::Colours::black.withAlpha (0.4f * alpha));
    g.fillRoundedRectangle (clip.translated (4.0f, 6.0f), 10.0f);
    g.setColour (juce::Colour (0xff23211d).withAlpha (0.95f * alpha));
    g.fillRoundedRectangle (clip, 10.0f);
    g.setColour (colour::amber.withAlpha (alpha));
    g.drawRoundedRectangle (clip, 10.0f, 3.0f);
    auto header = clip.reduced (12.0f, 8.0f);
    g.setFont (legend (20.0f, Weight::bold, 0.12f));
    g.drawText ("ROBOT VOCAL", header.removeFromTop (24.0f), juce::Justification::centredLeft);
    const auto notes = header.reduced (0.0f, 6.0f);
    const float w = notes.getWidth() / 4.0f;
    for (int i = 0; i < 4; ++i)
        g.fillRoundedRectangle (notes.getX() + w * static_cast<float> (i) + 2.0f, notes.getBottom() - 10.0f - 14.0f * static_cast<float> (i), w - 4.0f, 10.0f, 2.0f);
}

void Film::paintCursor (juce::Graphics& g, juce::Point<float> at, float alpha) const
{
    juce::Path arrow;
    arrow.startNewSubPath (0.0f, 0.0f);
    arrow.lineTo (0.0f, 21.0f);
    arrow.lineTo (5.0f, 16.2f);
    arrow.lineTo (8.6f, 24.0f);
    arrow.lineTo (12.0f, 22.6f);
    arrow.lineTo (8.4f, 15.0f);
    arrow.lineTo (15.0f, 15.0f);
    arrow.closeSubPath();
    const auto place = juce::AffineTransform::scale (2.0f).translated (at);
    g.setColour (juce::Colours::black.withAlpha (0.35f * alpha));
    g.fillPath (arrow, place.translated (3.0f, 4.0f));
    g.setColour (juce::Colours::white.withAlpha (alpha));
    g.fillPath (arrow, place);
    g.setColour (juce::Colours::black.withAlpha (alpha));
    g.strokePath (arrow, juce::PathStrokeType (2.0f, juce::PathStrokeType::mitered), place);
}
