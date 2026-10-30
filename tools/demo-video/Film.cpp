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
    float drawWrapped (juce::Graphics& g, const juce::String& text, const juce::Font& font, juce::Colour colour, float x, float y, float width,
        juce::Justification justification = juce::Justification::left)
    {
        if (text.isEmpty())
            return 0.0f;
        juce::AttributedString s;
        s.append (text, font, colour);
        s.setWordWrap (juce::AttributedString::byWord);
        s.setJustification (justification);
        s.setLineSpacing (font.getHeight() * 0.12f);
        juce::TextLayout layout;
        layout.createLayout (s, width);
        layout.draw (g, { x, y, width, layout.getHeight() });
        return layout.getHeight();
    }

    /** Fades in over [in] seconds from [start] and out over [out] seconds before [end]. */
    float fadeWindow (double t, double start, double end, double in, double out)
    {
        if (t < start || t >= end)
            return 0.0f;
        return static_cast<float> (juce::jmin (1.0, (t - start) / in, (end - t) / out));
    }

    const juce::Colour background { 0xff0b0b0a };
    const juce::Colour bodyText = colour::legend.interpolatedWith (colour::legendDim, 0.3f);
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
     * The panel's help line says what the control under the mouse does. To let
     * the film's cursor point at controls, the editor gets a window far off the
     * screen that never takes the focus, and the film moves a mouse over it in
     * JUCE's own events; the real mouse is never touched.
     */
    editor->setTopLeftPosition (-20'000, -20'000);
    editor->addToDesktop (juce::ComponentPeer::windowIsTemporary | juce::ComponentPeer::windowIgnoresKeyPresses);
    editor->setVisible (true);
    pump (300);

    firstShot = { { 440.0f, 70.0f, 1424.0f, 940.0f }, { 0.0f, 0.0f, 1000.0f, 660.0f } };
}

Film::~Film()
{
    processor.editorBeingDeleted (editor.get());
    editor = nullptr;
}

double Film::frameTime (double time) { return std::ceil (time * fps - 1e-6) / fps; }

void Film::at (double time, std::function<void()> action, bool wait) { events.push_back ({ time, std::move (action), wait }); }

void Film::shot (double time, double duration, Shot target) { shots.push_back ({ time, duration, target }); }

void Film::caption (double start, double end, Place place, juce::String kicker, juce::String title, juce::String body)
{
    captions.push_back ({ start, end, place, std::move (kicker), std::move (title), std::move (body) });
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

void Film::clickAt (double time, Target target, std::function<void()> action, bool wait)
{
    clicks.push_back ({ time, std::move (target), {} });
    at (time + 0.1, std::move (action), wait);
}

double Film::type (double start, double charsPerSecond, const juce::String& text)
{
    auto t = start;
    typingFrom = start;
    for (const auto c : text)
    {
        const auto s = juce::String::charToString (c);
        at (t, [this, s] {
            auto* page = all<WordsPage>().front();
            auto* lyrics = all<juce::TextEditor> (page).front();
            lyrics->moveCaretToEnd();
            lyrics->insertTextAtCaret (s);
        });
        t += (0.55 + 0.9 * random.nextDouble()) / charsPerSecond * (c == '\n' ? 3.0 : 1.0);
    }
    typingTo = t;
    return t;
}

void Film::cut (double time, double bpm, std::function<void()> setup, bool startPreview)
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
    if (startPreview)
        at (t, [this] { processor.setPreview (true); });
}

void Film::endCard (double time) { endCardTime = time; }

void Film::fadeOut (double time, double duration)
{
    fadeStart = time;
    fadeLength = duration;
}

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

void Film::moveMouse (juce::Point<float> onPanel)
{
    if (auto* peer = editor->getPeer())
        peer->handleMouseEvent (juce::MouseInputSource::InputSourceType::mouse, onPanel, juce::ModifierKeys(), juce::MouseInputSource::defaultPressure,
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
            const auto k = easeInOut (static_cast<float> ((t - m.start) / m.duration));
            return { mix (current.view, m.to.view, k), mix (current.camera, m.to.camera, k) };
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
        const auto k = static_cast<float> (juce::jmin (1.0, (t - time) / 0.25));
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
    if (fadeStart >= 0.0 && t > fadeStart)
    {
        const auto k = static_cast<float> (juce::jmax (0.0, 1.0 - (t - fadeStart) / fadeLength));
        gain *= k * k;
    }
    return gain;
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

    const int frames = static_cast<int> (std::ceil (length * fps));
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

        /* the mouse over the panel, for its help line; then the panel's timer reads what plays */
        const auto mouse = cursorAt (t);
        if (cursorAlpha (t) > 0.0f && mouse != lastMouse)
        {
            moveMouse (mouse);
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
    g.setGradientFill (juce::ColourGradient (juce::Colour (0xff1c1c1a), s.view.getCentre(), background, s.view.getCentre() + juce::Point<float> (1100.0f, 0.0f), true));
    g.fillAll();
    juce::DropShadow (juce::Colours::black.withAlpha (0.7f), 60, { 0, 20 }).drawForRectangle (g, s.view.toNearestInt());

    const float scale = s.view.getWidth() / s.camera.getWidth();
    const auto toFrame = juce::AffineTransform::translation (-s.camera.getX(), -s.camera.getY()).scaled (scale).translated (s.view.getX(), s.view.getY());
    {
        juce::Graphics::ScopedSaveState save (g);
        juce::Path clip;
        clip.addRoundedRectangle (s.view, 10.0f);
        g.reduceClipRegion (clip);
        g.addTransform (toFrame);
        editor->paintEntireComponent (g, true);

        /* the caret while the lyrics are typed: the window never has the focus, so the text field does not draw its own */
        if (t >= typingFrom && t < typingTo + 0.8)
        {
            auto* page = all<WordsPage>().front();
            auto* lyrics = all<juce::TextEditor> (page).front();
            if (lyrics->isShowing() && (t < typingTo || std::fmod (t - typingTo, 0.6) < 0.3))
            {
                const auto caret = editor->getLocalArea (lyrics, lyrics->getCaretRectangleForCharIndex (lyrics->getCaretPosition())).toFloat();
                g.setColour (colour::legend);
                g.fillRect (caret.withWidth (2.0f));
            }
        }
    }
    g.setColour (juce::Colour (0xff2c2b28));
    g.drawRoundedRectangle (s.view.expanded (0.5f), 10.5f, 1.0f);

    /* the end card darkens the panel */
    if (endCardTime >= 0.0 && t >= endCardTime)
    {
        g.setColour (background.withAlpha (0.97f * easeInOut (static_cast<float> ((t - endCardTime) / 0.8))));
        g.fillAll();
    }

    for (const auto& c : clicks)
        if (t >= c.time && t < c.time + 0.4)
        {
            if (! c.at.has_value())
                c.at = c.target();
            const auto k = static_cast<float> ((t - c.time) / 0.4);
            const auto centre = c.at->transformedBy (toFrame);
            const float r = 10.0f + 22.0f * k;
            g.setColour (juce::Colours::white.withAlpha (0.55f * (1.0f - k)));
            g.drawEllipse (centre.x - r, centre.y - r, 2.0f * r, 2.0f * r, 2.5f);
        }
    if (const auto alpha = cursorAlpha (t); alpha > 0.0f)
    {
        const auto at = cursorAt (t).transformedBy (toFrame);
        if (s.view.expanded (4.0f).contains (at))
            paintCursor (g, at, alpha);
    }

    for (const auto& c : captions)
        if (t >= c.start && t < c.end)
            paintCaption (g, c, t, s);
    if (endCardTime >= 0.0 && t >= endCardTime)
        paintEndCard (g, t);
}

void Film::paintCaption (juce::Graphics& g, const Caption& c, double t, const Shot& s) const
{
    const auto alpha = fadeWindow (t, c.start, c.end, 0.35, 0.25);
    const float rise = 14.0f * (1.0f - easeInOut (static_cast<float> ((t - c.start) / 0.35)));
    float x = 72.0f, y = 330.0f + rise, w = 330.0f;
    float titleSize = 54.0f, bodySize = 29.0f, bodyWidth = w;
    if (c.place == Place::band)
    {
        x = s.view.getX() + 8.0f;
        y = s.view.getBottom() + 44.0f + rise;
        w = s.view.getWidth() - 16.0f;
        titleSize = 60.0f;
        bodySize = 31.0f;
        bodyWidth = juce::jmin (w, 1180.0f);
    }
    y += drawWrapped (g, c.kicker, legend (22.0f, Weight::bold, 0.18f), colour::amber.withAlpha (alpha), x, y, w);
    y += 8.0f;
    y += drawWrapped (g, c.title, legend (titleSize, Weight::bold, 0.03f), colour::legend.withAlpha (alpha), x, y, w);
    y += 14.0f;
    drawWrapped (g, c.body, body (bodySize, Weight::medium), bodyText.withAlpha (alpha), x, y, bodyWidth);
}

void Film::paintEndCard (juce::Graphics& g, double t) const
{
    const auto appear = [&] (double delay) { return easeInOut (static_cast<float> ((t - endCardTime - delay) / 0.5)); };
    const float centre = width / 2.0f;

    auto a = appear (0.3);
    drawWrapped (g, "ROBOT VOCAL", legend (112.0f, Weight::bold, 0.12f), colour::legend.withAlpha (a), 0.0f, 170.0f + 12.0f * (1.0f - a),
        static_cast<float> (width), juce::Justification::centred);
    a = appear (0.5);
    drawWrapped (g, "Type lyrics. It raps them on the beat.", body (36.0f, Weight::medium), bodyText.withAlpha (a), 0.0f, 318.0f,
        static_cast<float> (width), juce::Justification::centred);

    struct Row
    {
        const char* label;
        const char* text;
    };
    const Row rows[] {
        { "WINDOWS", "VST3" },
        { "MACOS 11 OR LATER", "VST3 and AU, Apple Silicon and Intel" },
        { "LINUX 64-BIT", "VST3 and LV2, x86_64" },
        { "ANDROID", "A free app: set the tempo, pick a flow and a voice and preview it over example beats. Save a WAV loop or send the vocal straight to Ableton Live with LA2L." },
    };
    float y = 452.0f;
    for (std::size_t i = 0; i < std::size (rows); ++i)
    {
        a = appear (0.8 + 0.15 * static_cast<double> (i));
        if (i == 3)
            y += 26.0f;
        drawWrapped (g, rows[i].label, legend (24.0f, Weight::bold, 0.16f), colour::amber.withAlpha (a), centre - 560.0f, y + 6.0f, 500.0f,
            juce::Justification::right);
        y += juce::jmax (52.0f, drawWrapped (g, rows[i].text, body (33.0f, Weight::medium), colour::legend.withAlpha (a), centre - 20.0f, y, 640.0f) + 14.0f);
    }
    a = appear (1.6);
    drawWrapped (g, "lloydstellar.nl", legend (30.0f, Weight::semiBold, 0.08f), colour::legendDim.withAlpha (a), 0.0f, 950.0f,
        static_cast<float> (width), juce::Justification::centred);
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
    const auto place = juce::AffineTransform::scale (1.35f).translated (at);
    g.setColour (juce::Colours::black.withAlpha (0.35f * alpha));
    g.fillPath (arrow, place.translated (2.0f, 3.0f));
    g.setColour (juce::Colours::white.withAlpha (alpha));
    g.fillPath (arrow, place);
    g.setColour (juce::Colours::black.withAlpha (alpha));
    g.strokePath (arrow, juce::PathStrokeType (1.6f, juce::PathStrokeType::mitered), place);
}
