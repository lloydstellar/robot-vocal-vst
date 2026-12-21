#include "Controls.h"

#include "score/Scale.h"

using namespace theme;

namespace
{
    void drawSymbol (juce::Graphics& g, KeySymbol symbol, juce::Rectangle<float> box, juce::Colour ink)
    {
        const auto w = box.getWidth();
        const auto h = box.getHeight();
        const auto x = box.getX();
        const auto y = box.getY();
        g.setColour (ink);
        switch (symbol)
        {
            case KeySymbol::play:
            {
                juce::Path p;
                p.addTriangle (x + w * 0.16f, y, x + w, y + h / 2.0f, x + w * 0.16f, y + h);
                g.fillPath (p);
                break;
            }
            case KeySymbol::stop:
                g.fillRect (x + w * 0.1f, y + h * 0.1f, w * 0.8f, h * 0.8f);
                break;
            case KeySymbol::back:
            case KeySymbol::next:
            {
                juce::Path p;
                if (symbol == KeySymbol::back)
                {
                    p.startNewSubPath (x + w * 0.7f, y);
                    p.lineTo (x + w * 0.2f, y + h / 2.0f);
                    p.lineTo (x + w * 0.7f, y + h);
                }
                else
                {
                    p.startNewSubPath (x + w * 0.3f, y);
                    p.lineTo (x + w * 0.8f, y + h / 2.0f);
                    p.lineTo (x + w * 0.3f, y + h);
                }
                g.strokePath (p, juce::PathStrokeType (2.0f, juce::PathStrokeType::mitered, juce::PathStrokeType::square));
                break;
            }
            case KeySymbol::none:
                break;
        }
    }
}

KeyButton::KeyButton (const juce::String& label, Style s, Lamp l, KeySymbol sym)
    : juce::Button (label), style (s), lamp (l), symbol (sym)
{
    setMouseCursor (juce::MouseCursor::PointingHandCursor);
}

void KeyButton::setLampOn (bool on)
{
    if (lampOn != on)
    {
        lampOn = on;
        repaint();
    }
}

void KeyButton::paintButton (juce::Graphics& g, bool, bool down)
{
    auto area = getLocalBounds().toFloat();
    if (lamp == Lamp::above)
    {
        drawLamp (g, { area.getCentreX(), area.getY() + 4.0f }, 7.0f, lampOn);
        area.removeFromTop (14.0f);
    }
    const bool amber = style == Style::amber && isEnabled();
    const auto cap = amber ? (down ? colour::amberPressed : colour::amber) : (down ? colour::keyCapPressed : colour::keyCap);
    drawKeyCap (g, area, cap, amber ? colour::amberEdge : colour::keyEdge, down);

    const auto ink = ! isEnabled() ? colour::legendFaint : (amber ? colour::ink : colour::legend);
    auto face = area.withTrimmedBottom (3.0f).translated (0.0f, down ? 1.0f : -1.0f).reduced (8.0f, 0.0f);
    auto font = legend (textHeight, Weight::semiBold, 0.08f);
    const auto label = getButtonText();
    float textWidth = label.isEmpty() ? 0.0f : juce::GlyphArrangement::getStringWidth (font, label);
    const float symbolSize = symbol == KeySymbol::none ? 0.0f : 12.0f;
    const float lampSize = lamp == Lamp::onCap ? 7.0f : 0.0f;
    const float gap = 8.0f;
    float fixed = symbolSize + lampSize;
    if (symbolSize > 0 && textWidth > 0)
        fixed += gap;
    if (lampSize > 0)
        fixed += gap;
    /* a legend too long for a narrow key is printed narrower, as on a real cap */
    const float room = face.getWidth() - fixed;
    if (textWidth > room && room > 0.0f)
    {
        font = font.withHorizontalScale (room / textWidth);
        textWidth = room;
    }
    float x = face.getCentreX() - (fixed + textWidth) / 2.0f;
    if (lampSize > 0)
    {
        drawLamp (g, { x + lampSize / 2.0f, face.getCentreY() }, lampSize, lampOn);
        x += lampSize + gap;
    }
    if (symbolSize > 0)
    {
        drawSymbol (g, symbol, { x, face.getCentreY() - symbolSize / 2.0f, symbolSize, symbolSize }, ink);
        x += symbolSize + (textWidth > 0 ? gap : 0.0f);
    }
    if (textWidth > 0)
    {
        g.setFont (font);
        g.setColour (ink);
        g.drawText (label, juce::Rectangle<float> (x, face.getY(), textWidth + 2.0f, face.getHeight()), juce::Justification::centredLeft, false);
    }
}

SegmentDisplay::SegmentDisplay (Kind k, int c, float h) : kind (k), cells (c), height (h)
{
    setInterceptsMouseClicks (false, false);
}

void SegmentDisplay::setText (const juce::String& t)
{
    if (text != t)
    {
        text = t;
        repaint();
    }
}

void SegmentDisplay::setCells (int count)
{
    cells = count;
    repaint();
}

void SegmentDisplay::paint (juce::Graphics& g)
{
    const auto area = getLocalBounds().toFloat();
    const bool seven = kind == Kind::seg7;
    drawGlass (g, area, seven ? colour::ledGlass : colour::glass);
    const auto font = seven ? seg7 (height) : seg14 (height);
    g.setFont (font);
    juce::String shown, ghost;
    if (seven)
    {
        /* digits right-aligned, blank cells in front; the ghost lights every segment of every cell */
        juce::String digits = text.replaceCharacter (' ', '!');
        int width = 0;
        for (auto c : digits)
            if (c != '.' && c != ':')
                ++width;
        while (width < cells)
        {
            digits = "!" + digits;
            ++width;
        }
        shown = digits;
        for (auto c : digits)
            ghost << (c == '.' || c == ':' ? juce::String::charToString (c) : juce::String ("8"));
    }
    else
    {
        shown = vfdCells (text, cells);
        ghost = juce::String::repeatedString ("~", cells);
    }
    const auto inner = area.reduced (seven ? 8.0f : 10.0f, 0.0f);
    const auto justification = seven ? juce::Justification::centredRight : juce::Justification::centredLeft;
    g.setColour (seven ? colour::segGhost : colour::vfdGhost);
    g.drawText (ghost, inner, justification, false);
    if (! isEnabled())
        return;
    g.setColour (seven ? colour::seg : colour::vfd);
    g.drawText (shown, inner, justification, false);
}

Legend::Legend (const juce::String& t, juce::Justification j) : text (t), justification (j)
{
    setInterceptsMouseClicks (false, false);
}

void Legend::setText (const juce::String& t)
{
    if (text != t)
    {
        text = t;
        repaint();
    }
}

void Legend::setColour (juce::Colour c)
{
    colour = c;
    repaint();
}

void Legend::paint (juce::Graphics& g)
{
    g.setFont (legend (11.0f, Weight::semiBold, 0.12f));
    g.setColour (colour);
    g.drawText (text, getLocalBounds(), justification, true);
}

SlideSwitch::SlideSwitch (const juce::String& legendText) : juce::Button (legendText)
{
    setClickingTogglesState (true);
    setMouseCursor (juce::MouseCursor::PointingHandCursor);
}

namespace
{
    constexpr float slotWidth = 30.0f, slotHeight = 14.0f, lampSize = 6.0f;
    juce::Font switchLegend() { return legend (11.0f, Weight::semiBold, 0.12f); }
}

PageTab::PageTab (const juce::String& label) : juce::Button (label) {}

void PageTab::paintButton (juce::Graphics& g, bool highlighted, bool)
{
    const auto area = getLocalBounds().toFloat();
    const bool open = getToggleState();
    constexpr float radius = 4.0f;
    /* the outline runs up the sides and over the top; its bottom is the frame's top line, open under the open tab */
    juce::Path outline;
    outline.addRoundedRectangle (area.getX() + 0.5f, area.getY() + 0.5f, area.getWidth() - 1.0f, area.getHeight() + radius, radius, radius, true, true, false, false);
    g.saveState();
    g.reduceClipRegion (getLocalBounds().withTrimmedBottom (open ? 0 : 1));
    if (open)
    {
        g.setColour (colour::panelHigh);
        g.fillPath (outline);
    }
    g.setColour (colour::rule);
    g.strokePath (outline, juce::PathStrokeType (1.0f));
    g.restoreState();
    if (open)
    {
        g.setColour (colour::panelHigh);
        g.fillRect (area.getX() + 1.0f, area.getBottom() - 1.0f, area.getWidth() - 2.0f, 1.0f);
    }
    g.setFont (legend (13.5f, Weight::semiBold, 0.08f));
    g.setColour (open || highlighted ? colour::legend : colour::legendDim);
    g.drawText (getButtonText(), area.translated (0.0f, 1.0f), juce::Justification::centred, false);
}

int SlideSwitch::idealWidth() const
{
    /* the measured width leaves out the tracking of the last letters: a little extra */
    return juce::roundToInt (juce::GlyphArrangement::getStringWidth (switchLegend(), getButtonText()) * 1.15f + 8.0f + lampSize + 6.0f + slotWidth);
}

void SlideSwitch::clicked() { startTimerHz (60); }

void SlideSwitch::timerCallback()
{
    const float target = getToggleState() ? 1.0f : 0.0f;
    position += juce::jlimit (-0.25f, 0.25f, target - position);
    if (std::abs (target - position) < 0.001f)
    {
        position = target;
        stopTimer();
    }
    repaint();
}

void SlideSwitch::paintButton (juce::Graphics& g, bool highlighted, bool)
{
    if (! isTimerRunning())
        position = getToggleState() ? 1.0f : 0.0f;
    auto area = getLocalBounds().toFloat();

    const auto slot = area.removeFromRight (slotWidth).withSizeKeepingCentre (slotWidth, slotHeight);
    area.removeFromRight (6.0f);
    drawLamp (g, { area.getRight() - lampSize / 2.0f, area.getCentreY() }, lampSize, getToggleState());
    area.removeFromRight (lampSize + 8.0f);
    g.setFont (switchLegend());
    g.setColour (highlighted ? colour::legend : colour::legendDim);
    g.drawText (getButtonText(), area, juce::Justification::centredRight, false);

    /* the slot, sunk into the panel, and the ridged cap in it */
    g.setColour (colour::keyEdge);
    g.fillRoundedRectangle (slot, 3.0f);
    g.setColour (colour::rule.withAlpha (0.6f));
    g.drawRoundedRectangle (slot.reduced (0.5f), 3.0f, 1.0f);
    const float capWidth = 15.0f;
    const auto travel = slot.getWidth() - capWidth - 4.0f;
    const auto cap = juce::Rectangle<float> (slot.getX() + 2.0f + travel * position, slot.getY() + 2.0f, capWidth, slot.getHeight() - 4.0f);
    g.setColour (colour::stepKeys[3]);
    g.fillRoundedRectangle (cap, 2.0f);
    g.setColour (colour::stepEdges[3]);
    for (int i = -1; i <= 1; ++i)
    {
        const float x = cap.getCentreX() + static_cast<float> (i) * 3.5f;
        g.fillRect (x - 0.5f, cap.getY() + 2.5f, 1.0f, cap.getHeight() - 5.0f);
    }
}

SiteLink::SiteLink (const juce::String& t, const juce::URL& u, Look l) : text (t), url (u), look (l)
{
    setMouseCursor (juce::MouseCursor::PointingHandCursor);
}

void SiteLink::setLink (const juce::String& t, const juce::URL& u)
{
    text = t;
    url = u;
    repaint();
}

juce::Font SiteLink::font() const { return look == Look::notice ? legend (12.5f, Weight::bold, 0.1f) : body (13.0f, Weight::medium); }

int SiteLink::idealWidth() const { return juce::roundToInt (juce::GlyphArrangement::getStringWidth (font(), text)) + 4; }

void SiteLink::paint (juce::Graphics& g)
{
    const auto f = font();
    g.setFont (f);
    if (look == Look::address)
    {
        g.setColour (isMouseOver() ? colour::legend : colour::legendDim);
        g.drawText (text, getLocalBounds(), juce::Justification::centredRight, false);
        return;
    }
    /* a notice is always bright; under the mouse it is underlined, as a link */
    g.setColour (colour::legend);
    g.drawText (text, getLocalBounds(), juce::Justification::centredLeft, false);
    if (isMouseOver())
    {
        const float baseline = (static_cast<float> (getHeight()) + f.getAscent() - f.getDescent()) / 2.0f;
        g.fillRect (0.0f, baseline + 2.0f, juce::GlyphArrangement::getStringWidth (f, text), 1.0f);
    }
}

void SiteLink::mouseEnter (const juce::MouseEvent&) { repaint(); }

void SiteLink::mouseExit (const juce::MouseEvent&) { repaint(); }

void SiteLink::mouseUp (const juce::MouseEvent& e)
{
    if (e.mouseWasClicked() && getLocalBounds().contains (e.getPosition()))
        url.launchInDefaultBrowser();
}

MakerPlate::MakerPlate (const juce::String& n) : name (n)
{
    setMouseCursor (juce::MouseCursor::PointingHandCursor);
}

int MakerPlate::idealWidth() const { return juce::roundToInt (juce::GlyphArrangement::getStringWidth (legend (17.0f, Weight::bold, 0.12f), name)) + 4; }

void MakerPlate::paint (juce::Graphics& g)
{
    g.setFont (legend (17.0f, Weight::bold, 0.12f));
    g.setColour (colour::legend);
    g.drawText (name, getLocalBounds(), juce::Justification::centredLeft, false);
}

void MakerPlate::mouseUp (const juce::MouseEvent& e)
{
    if (e.mouseWasClicked() && getLocalBounds().contains (e.getPosition()) && onClick != nullptr)
        onClick();
}

Selector::Selector (const juce::String& l, std::vector<std::pair<juce::String, juce::String>> c) : label (l), choices (std::move (c))
{
    addAndMakeVisible (previous);
    addAndMakeVisible (next);
    previous.onClick = [this] { step (-1, true); };
    next.onClick = [this] { step (1, true); };
    setMouseCursor (juce::MouseCursor::PointingHandCursor);
}

void Selector::setHelp (const juce::String& text)
{
    previous.setTooltip (text);
    next.setTooltip (text);
    setTooltip (text);
}

void Selector::setSelected (const juce::String& id)
{
    for (int i = 0; i < static_cast<int> (choices.size()); ++i)
        if (choices[static_cast<std::size_t> (i)].first == id)
        {
            index = i;
            repaint();
            return;
        }
}

juce::String Selector::selected() const
{
    return choices.empty() ? juce::String() : choices[static_cast<std::size_t> (index)].first;
}

void Selector::step (int delta, bool mayWrap)
{
    if (choices.empty())
        return;
    const auto count = static_cast<int> (choices.size());
    const int chosen = mayWrap ? (index + delta % count + count) % count : juce::jlimit (0, count - 1, index + delta);
    if (chosen == index)
        return;
    index = chosen;
    repaint();
    if (onChange)
        onChange (selected());
}

void Selector::resized()
{
    auto area = getLocalBounds();
    area.removeFromBottom (18);
    const int key = 34;
    previous.setBounds (area.removeFromLeft (key));
    next.setBounds (area.removeFromRight (key));
    field = area.reduced (6, 0).withTrimmedBottom (3);
}

void Selector::paint (juce::Graphics& g)
{
    g.setFont (legend (11.0f, Weight::semiBold, 0.12f));
    g.setColour (colour::legendDim);
    const auto row = getLocalBounds().removeFromBottom (16);
    g.drawText (label, row, juce::Justification::bottomLeft, false);

    drawGlass (g, field.toFloat());
    if (choices.empty())
        return;
    g.setFont (legend (15.0f, Weight::semiBold, 0.06f));
    g.setColour (isEnabled() ? colour::legend : colour::legendFaint);
    g.drawText (choices[static_cast<std::size_t> (index)].second, field.reduced (12, 0), juce::Justification::centredLeft, true);
}

void Selector::mouseDown (const juce::MouseEvent& e)
{
    dragFrom = field.contains (e.getPosition()) ? index : -1;
}

void Selector::mouseDrag (const juce::MouseEvent& e)
{
    if (dragFrom < 0 || ! e.mouseWasDraggedSinceMouseDown())
        return;
    /* on the screen, so a window that changes size under the drag (SIZE) does not move it */
    const auto moved = e.getScreenPosition() - e.getMouseDownScreenPosition();
    const auto distance = moved.x - moved.y;
    const int choicesOn = distance >= 0 ? distance / pixelsPerChoice : -(-distance / pixelsPerChoice);
    step (dragFrom + choicesOn - index, false);
}

int WheelSteps::add (const juce::MouseWheelDetails& details)
{
    if (details.isInertial)
        return 0;
    const auto amount = (std::abs (details.deltaX) > std::abs (details.deltaY) ? -details.deltaX : details.deltaY) * (details.isReversed ? -1.0f : 1.0f);
    if (juce::exactlyEqual (amount, 0.0f))
        return 0;
    if (! details.isSmooth)
    {
        turned = 0.0f;
        return amount > 0.0f ? 1 : -1;
    }
    if ((turned > 0.0f) != (amount > 0.0f))
        turned = 0.0f;
    turned += amount;
    constexpr float perStep = 0.05f;
    int steps = 0;
    while (std::abs (turned) >= perStep)
    {
        steps += turned > 0.0f ? 1 : -1;
        turned -= turned > 0.0f ? perStep : -perStep;
    }
    return steps;
}

void Selector::mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails& details)
{
    for (int steps = wheel.add (details); steps != 0; steps -= steps > 0 ? 1 : -1)
        step (steps > 0 ? 1 : -1, false);
}

void Selector::mouseUp (const juce::MouseEvent& e)
{
    const bool dragged = std::exchange (dragFrom, -1) >= 0 && e.mouseWasDraggedSinceMouseDown();
    if (dragged || ! field.contains (e.getPosition()))
        return;
    /* the list in the panel's own lettering and colours */
    juce::PopupMenu menu;
    menu.setLookAndFeel (&getLookAndFeel());
    for (int i = 0; i < static_cast<int> (choices.size()); ++i)
        menu.addItem (i + 1, choices[static_cast<std::size_t> (i)].second, true, i == index);
    menu.showMenuAsync (juce::PopupMenu::Options().withTargetScreenArea (localAreaToGlobal (field)), [this] (int result) {
        if (result > 0)
            step (result - 1 - index, false);
    });
}

/* ---------- Knob ---------- */

Knob::Knob (const juce::String& l, std::vector<std::pair<juce::String, juce::String>> p, juce::StringArray n, const juce::String& normalId)
    : label (l), positions (std::move (p)), numbers (std::move (n)), normal (normalId)
{
    jassert (positions.size() > 1);
    setMouseCursor (juce::MouseCursor::PointingHandCursor);
}

int Knob::indexOf (const juce::String& id) const
{
    for (int i = 0; i <= last(); ++i)
        if (positions[static_cast<std::size_t> (i)].first == id)
            return i;
    return -1;
}

void Knob::setSelected (const juce::String& id)
{
    const int found = indexOf (id);
    if (found < 0)
        return;
    index = found;
    follow();
}

void Knob::turnTo (int next)
{
    next = juce::jlimit (0, last(), next);
    if (next == index)
        return;
    index = next;
    follow();
    if (onChange)
        onChange (selected());
}

void Knob::follow()
{
    if (isShowing())
        startTimerHz (60);
    else
        shown = static_cast<float> (index);
    repaint();
}

void Knob::timerCallback()
{
    const auto target = static_cast<float> (index);
    shown += (target - shown) * 0.4f;
    if (std::abs (target - shown) < 0.01f * static_cast<float> (last()))
    {
        shown = target;
        stopTimer();
    }
    repaint();
}

int Knob::pixelsPerPosition() const { return juce::jmax (8, 160 / last()); }

void Knob::mouseDown (const juce::MouseEvent&) { dragFrom = index; }

void Knob::mouseDrag (const juce::MouseEvent& e)
{
    if (! e.mouseWasDraggedSinceMouseDown())
        return;
    const auto moved = e.getOffsetFromDragStart();
    turnTo (dragFrom + (moved.x - moved.y) / pixelsPerPosition());
}

void Knob::mouseDoubleClick (const juce::MouseEvent&) { turnTo (indexOf (normal)); }

void Knob::mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails& details) { turnTo (index + wheel.add (details)); }

void Knob::paint (juce::Graphics& g)
{
    auto area = getLocalBounds().toFloat();
    g.setFont (legend (11.0f, Weight::semiBold, 0.12f));
    g.setColour (colour::legendDim);
    g.drawText (label, area.removeFromTop (14.0f), juce::Justification::centred, false);
    const auto value = area.removeFromBottom (18.0f);
    g.setFont (legend (15.0f, Weight::semiBold, 0.06f));
    g.setColour (isEnabled() ? colour::legend : colour::legendFaint);
    g.drawText (positions[static_cast<std::size_t> (index)].second, value, juce::Justification::centred, false);

    /* the printed ring; the knob stands in the middle of it */
    area = area.withTrimmedTop (4.0f).withTrimmedBottom (3.0f);
    const auto radius = juce::jmin (area.getWidth(), area.getHeight()) / 2.0f;
    const auto centre = area.getCentre();
    const float band = radius * 0.29f, knob = radius * 0.6f;
    g.setColour (isEnabled() ? colour::legendDim : colour::rule);
    g.drawEllipse (juce::Rectangle<float> (2.0f * radius - band, 2.0f * radius - band).withCentre (centre), band);
    const auto angleOf = [this] (float position) { return (position / static_cast<float> (last()) - 0.5f) * knobSweep; };
    g.setFont (legend (radius * 0.18f, Weight::bold, 0.0f));
    for (int i = 0; i <= last(); ++i)
    {
        const auto& id = positions[static_cast<std::size_t> (i)].first;
        const auto angle = angleOf (static_cast<float> (i));
        const bool numbered = numbers.contains (id);
        g.setColour (isEnabled() ? colour::legend : colour::legendFaint);
        const float dot = numbered ? 2.6f : 1.6f;
        g.fillEllipse (juce::Rectangle<float> (dot, dot).withCentre (centre.getPointOnCircumference (radius * 0.655f, angle)));
        if (! numbered)
            continue;
        g.setColour (colour::ink);
        g.drawText (id, juce::Rectangle<float> (30.0f, 14.0f).withCentre (centre.getPointOnCircumference (radius - band / 2.0f, angle)), juce::Justification::centred, false);
    }

    const auto pictureArea = juce::Rectangle<float> (2.0f * knob, 2.0f * knob).withCentre (centre).expanded (knob * (knobPictureWidth - 1.0f));
    const auto pixels = juce::roundToInt (std::ceil (pictureArea.getWidth() * g.getInternalContext().getPhysicalPixelScaleFactor()));
    const auto turn = shown / static_cast<float> (last());
    if (! juce::exactlyEqual (turn, pictureTurn) || pixels != picturePixels)
    {
        picture = knobPicture (turn, pixels);
        pictureTurn = turn;
        picturePixels = pixels;
    }
    g.setImageResamplingQuality (juce::Graphics::highResamplingQuality);
    g.setOpacity (isEnabled() ? 1.0f : 0.45f);
    g.drawImage (picture, pictureArea);
}

/* ---------- Browser ---------- */

void Browser::setItems (std::vector<Item> i)
{
    items = std::move (i);
    firstColumn = 0;
    repaint();
}

void Browser::setChosen (std::vector<juce::String> ids)
{
    if (ids == chosen)
        return;
    /* an item chosen from elsewhere, by the host or a song that loads: its folder opens with it in view */
    for (const auto& id : ids)
        if (std::find (chosen.begin(), chosen.end(), id) == chosen.end())
        {
            for (const auto& item : items)
                if (item.id == id)
                    openFolder (item.folder);
            break;
        }
    chosen = std::move (ids);
    showChosen();
    repaint();
}

void Browser::showChosen()
{
    const auto open = openItems();
    for (int i = 0; i < static_cast<int> (open.size()); ++i)
        if (std::find (chosen.begin(), chosen.end(), open[static_cast<std::size_t> (i)]->id) != chosen.end())
            if (i / rows() < firstColumn || i / rows() >= firstColumn + columns())
                firstColumn = i / rows();
}

void Browser::openFolder (const juce::String& folder)
{
    if (folder == opened)
        return;
    opened = folder;
    firstColumn = 0;
    hoveredItem = -1;
    repaint();
    if (onOpen)
        onOpen (folder);
}

std::vector<juce::String> Browser::folders() const
{
    std::vector<juce::String> out;
    for (const auto& item : items)
        if (std::find (out.begin(), out.end(), item.folder) == out.end())
            out.push_back (item.folder);
    return out;
}

std::vector<const Browser::Item*> Browser::openItems() const
{
    std::vector<const Item*> out;
    for (const auto& item : items)
        if (item.folder == opened)
            out.push_back (&item);
    return out;
}

juce::Rectangle<int> Browser::folderRow (int index) const
{
    const int width = juce::jmin (220, getWidth() / 4);
    /* the folder rows close up a little where they would not all fit */
    const int count = juce::jmax (1, static_cast<int> (folders().size()));
    const int height = juce::jlimit (18, rowHeight, (getHeight() - 16) / count);
    return { 0, 8 + index * height, width, height };
}

juce::Rectangle<int> Browser::itemsArea() const
{
    return getLocalBounds().withTrimmedLeft (folderRow (0).getRight()).reduced (14, 8);
}

int Browser::rows() const { return juce::jmax (1, itemsArea().getHeight() / rowHeight); }

int Browser::columns() const { return juce::jmax (1, itemsArea().getWidth() / 160); }

int Browser::lastFirstColumn() const
{
    const int totalColumns = (static_cast<int> (openItems().size()) + rows() - 1) / rows();
    return juce::jmax (0, totalColumns - columns());
}

void Browser::scrollColumns (int count)
{
    const int first = juce::jlimit (0, lastFirstColumn(), firstColumn + count);
    if (first != firstColumn)
    {
        firstColumn = first;
        repaint();
    }
}

juce::Rectangle<int> Browser::itemRow (int index) const
{
    const int column = index / rows() - firstColumn;
    if (column < 0 || column >= columns())
        return {};
    const auto area = itemsArea();
    const int width = area.getWidth() / columns();
    return { area.getX() + column * width, area.getY() + (index % rows()) * rowHeight, width - 8, rowHeight };
}

juce::Rectangle<int> Browser::itemArea (const juce::String& id) const
{
    const auto open = openItems();
    for (int i = 0; i < static_cast<int> (open.size()); ++i)
        if (open[static_cast<std::size_t> (i)]->id == id)
            return itemRow (i);
    return {};
}

juce::Rectangle<int> Browser::folderArea (const juce::String& folder) const
{
    const auto all = folders();
    const auto found = std::find (all.begin(), all.end(), folder);
    return found == all.end() ? juce::Rectangle<int>() : folderRow (static_cast<int> (found - all.begin()));
}

juce::String Browser::getTooltip()
{
    const auto open = openItems();
    if (hoveredItem >= 0 && hoveredItem < static_cast<int> (open.size()) && open[static_cast<std::size_t> (hoveredItem)]->help.isNotEmpty())
        return open[static_cast<std::size_t> (hoveredItem)]->help;
    return SettableTooltipClient::getTooltip();
}

void Browser::paint (juce::Graphics& g)
{
    drawGlass (g, getLocalBounds().toFloat());
    const auto all = folders();
    const auto isChosen = [this] (const juce::String& id) { return std::find (chosen.begin(), chosen.end(), id) != chosen.end(); };

    /* the folders, each with the item chosen in it at its right */
    g.setColour (colour::vfdGhost);
    g.fillRect (folderRow (0).getRight(), 8, 1, getHeight() - 16);
    for (int i = 0; i < static_cast<int> (all.size()); ++i)
    {
        const auto& folder = all[static_cast<std::size_t> (i)];
        auto row = folderRow (i).reduced (6, 1);
        const bool open = folder == opened;
        if (open)
        {
            g.setColour (colour::vfdGhost);
            g.fillRoundedRectangle (row.toFloat(), 2.0f);
        }
        row.reduce (10, 0);
        const auto name = legend (13.5f, Weight::bold, 0.06f);
        g.setFont (name);
        g.setColour (open ? colour::vfd : (i == hoveredFolder ? colour::legend : colour::legend.withAlpha (0.78f)));
        g.drawText (folder, row, juce::Justification::centredLeft, true);
        row.removeFromLeft (juce::roundToInt (juce::GlyphArrangement::getStringWidth (name, folder)) + 10);
        for (const auto& item : items)
            if (item.folder == folder && isChosen (item.id))
            {
                g.setFont (legend (12.0f, Weight::medium, 0.04f));
                g.setColour (open ? colour::vfd.withAlpha (0.75f) : colour::legendDim);
                g.drawText (item.name, row, juce::Justification::centredRight, true);
            }
    }

    /* the open folder's items, column by column */
    const auto open = openItems();
    for (int i = 0; i < static_cast<int> (open.size()); ++i)
    {
        auto row = itemRow (i);
        if (row.isEmpty())
            continue;
        const bool lit = isChosen (open[static_cast<std::size_t> (i)]->id);
        if (lit)
        {
            g.setColour (colour::vfdGhost);
            g.fillRoundedRectangle (row.toFloat().reduced (0.0f, 1.0f), 2.0f);
        }
        g.setFont (legend (14.0f, lit ? Weight::bold : Weight::semiBold, 0.04f));
        g.setColour (lit ? colour::vfd : (i == hoveredItem ? colour::legend : colour::legend.withAlpha (0.78f)));
        g.drawText (open[static_cast<std::size_t> (i)]->name, row.withTrimmedLeft (10), juce::Justification::centredLeft, true);
    }
    /* more items than fit: a mark at the side they go on */
    g.setFont (legend (14.0f, Weight::bold, 0.0f));
    g.setColour (colour::legend);
    const auto area = itemsArea();
    if (firstColumn > 0)
        g.drawText ("<", area.withWidth (10).translated (-12, 0), juce::Justification::centred, false);
    if (firstColumn < lastFirstColumn())
        g.drawText (">", area.withX (area.getRight() + 2).withWidth (10), juce::Justification::centred, false);
}

void Browser::hover (juce::Point<int> position)
{
    int folder = -1, item = -1;
    const auto all = folders();
    for (int i = 0; i < static_cast<int> (all.size()); ++i)
        if (folderRow (i).contains (position))
            folder = i;
    const auto open = openItems();
    for (int i = 0; i < static_cast<int> (open.size()); ++i)
        if (itemRow (i).contains (position))
            item = i;
    if (folder != hoveredFolder || item != hoveredItem)
    {
        hoveredFolder = folder;
        hoveredItem = item;
        repaint();
    }
    const bool mark = (position.x > folderRow (0).getRight() && position.x < itemsArea().getX() && firstColumn > 0)
                   || (position.x > itemsArea().getRight() && firstColumn < lastFirstColumn());
    setMouseCursor (folder >= 0 || item >= 0 || mark ? juce::MouseCursor::PointingHandCursor : juce::MouseCursor::NormalCursor);
}

void Browser::mouseMove (const juce::MouseEvent& e) { hover (e.getPosition()); }

void Browser::mouseExit (const juce::MouseEvent&) { hover ({ -1, -1 }); }

void Browser::mouseUp (const juce::MouseEvent& e)
{
    if (! e.mouseWasClicked())
        return;
    const auto all = folders();
    for (int i = 0; i < static_cast<int> (all.size()); ++i)
        if (folderRow (i).contains (e.getPosition()))
            openFolder (all[static_cast<std::size_t> (i)]);
    const auto open = openItems();
    for (int i = 0; i < static_cast<int> (open.size()); ++i)
        if (itemRow (i).contains (e.getPosition()) && onChoose)
            onChoose (*open[static_cast<std::size_t> (i)]);
    /* the marks of more items, in the margins left and right of them */
    if (e.x > folderRow (0).getRight() && e.x < itemsArea().getX())
        scrollColumns (-1);
    else if (e.x > itemsArea().getRight())
        scrollColumns (1);
}

void Browser::mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& details)
{
    if (lastFirstColumn() == 0)
        return;
    scrollColumns (-wheel.add (details));
    hover (e.getPosition());
}

NoteKeyboard::NoteKeyboard()
{
    setMouseCursor (juce::MouseCursor::PointingHandCursor);
}

void NoteKeyboard::setNotes (int b, int c)
{
    if (base != b || chosen != c)
    {
        base = b;
        chosen = c;
        repaint();
    }
}

void NoteKeyboard::setKey (int k)
{
    if (key != k)
    {
        key = k;
        repaint();
    }
}

bool NoteKeyboard::isBlack (int note)
{
    const int pitch = ((note % 12) + 12) % 12;
    return pitch == 1 || pitch == 3 || pitch == 6 || pitch == 8 || pitch == 10;
}

int NoteKeyboard::lowest() const
{
    const int below = base - 12;
    return below - (((below % 12) + 12) % 12);
}

juce::Rectangle<float> NoteKeyboard::keyArea (int note) const
{
    const auto area = getLocalBounds().toFloat();
    const float whiteWidth = area.getWidth() / static_cast<float> (octaves * 7);
    int whitesBefore = 0;
    for (int n = lowest(); n < note; ++n)
        whitesBefore += isBlack (n) ? 0 : 1;
    const float x = area.getX() + static_cast<float> (whitesBefore) * whiteWidth;
    if (! isBlack (note))
        return { x + 1.0f, area.getY(), whiteWidth - 2.0f, area.getHeight() };
    const float blackWidth = whiteWidth * 0.62f;
    return { x - blackWidth / 2.0f, area.getY(), blackWidth, area.getHeight() * 0.6f };
}

void NoteKeyboard::paint (juce::Graphics& g)
{
    const float alpha = isEnabled() ? 1.0f : 0.45f;
    const int first = lowest();
    const int last = first + octaves * 12;
    for (const bool black : { false, true })
        for (int note = first; note < last; ++note)
        {
            if (isBlack (note) != black)
                continue;
            const auto area = keyArea (note);
            /* in a key, its notes stand out: a white key outside it is darker, a black key in it lighter */
            const bool inKey = rv::scale::contains (key, note);
            const float shade = key == 0 ? 1.0f : black ? (inKey ? 1.9f : 1.0f) : (inKey ? 1.0f : 0.62f);
            const auto cap = (black ? colour::keyCap : colour::stepKeys[3]).withMultipliedBrightness (shade);
            const auto edge = (black ? colour::keyEdge : colour::stepEdges[3]).withMultipliedBrightness (shade);
            drawKeyCap (g, area, cap.withMultipliedAlpha (alpha), edge.withMultipliedAlpha (alpha), note == chosen);
            const auto bottom = area.getBottom() - (black ? 9.0f : 11.0f);
            if (note == chosen)
                drawLamp (g, { area.getCentreX(), bottom }, 6.0f, true);
            /* the song's note keeps its dot when it is chosen too, above the lamp */
            if (note == base)
            {
                g.setColour ((black ? colour::legend : colour::ink).withAlpha (0.8f * alpha));
                g.fillEllipse (juce::Rectangle<float> (6.0f, 6.0f).withCentre ({ area.getCentreX(), bottom - (note == chosen ? 12.0f : 0.0f) }));
            }
            if (! black && ((note % 12) + 12) % 12 == 0)
            {
                g.setFont (legend (9.5f, Weight::semiBold, 0.0f));
                g.setColour (colour::ink.withAlpha (0.7f * alpha));
                g.drawText ("C" + juce::String (note / 12 - 2), area.withTrimmedBottom (18.0f).removeFromBottom (12.0f), juce::Justification::centred, false);
            }
        }
}

void NoteKeyboard::mouseUp (const juce::MouseEvent& e)
{
    if (! e.mouseWasClicked() || ! onNote)
        return;
    /* black keys lie over the white ones */
    const int first = lowest();
    for (const bool black : { true, false })
        for (int note = first; note < first + octaves * 12; ++note)
            if (isBlack (note) == black && keyArea (note).contains (e.position))
            {
                onNote (note);
                return;
            }
}

StepRow::StepRow()
{
    setMouseCursor (juce::MouseCursor::PointingHandCursor);
}

void StepRow::setSteps (std::vector<StepCell> p, std::vector<StepCell> b, const juce::String& pickupText, const juce::String& barText)
{
    pickup = std::move (p);
    bar = std::move (b);
    pickupLabel = pickupText;
    barLabel = barText;
    repaint();
}

void StepRow::setLabelRoom (int pickupWidth, int barIndent, int barWidth)
{
    pickupLabelRoom = pickupWidth;
    labelIndent = barIndent;
    labelRoom = barWidth;
    repaint();
}

void StepRow::setPickupOff (bool off)
{
    if (pickupOff != off)
    {
        pickupOff = off;
        repaint();
    }
}

void StepRow::setChosen (int step, bool inPickup)
{
    if (chosen != step || chosenInPickup != inPickup)
    {
        chosen = step;
        chosenInPickup = inPickup;
        repaint();
    }
}

juce::Rectangle<float> StepRow::keyArea (int index) const
{
    /* room at the sides for the ring around a chosen key */
    auto area = getLocalBounds().toFloat().reduced (3.0f, 0.0f);
    const int slots = juce::jmax (1, static_cast<int> (bar.size()));
    const float groupGap = 18.0f;
    const float gap = 6.0f;
    const int keys = slots + 4;
    const float keyWidth = (area.getWidth() - groupGap - gap * static_cast<float> (keys - 2)) / static_cast<float> (keys);
    area.removeFromTop (16.0f + 6.0f);
    const float x = area.getX() + static_cast<float> (index) * (keyWidth + gap) + (index >= 4 ? groupGap - gap : 0.0f);
    return { x, area.getY(), keyWidth, area.getHeight() };
}

void StepRow::setBarMap (std::vector<std::vector<StepCell>> bars, int shown)
{
    barMap = std::move (bars);
    mapShown = shown;
    repaint (barLabelArea().toNearestInt());
}

juce::Rectangle<float> StepRow::barLabelArea() const
{
    const int slots = juce::jmax (1, static_cast<int> (bar.size()));
    const auto labels = getLocalBounds().toFloat().removeFromTop (16.0f);
    return labels.withX (keyArea (4).getX() + static_cast<float> (labelIndent)).withRight (keyArea (3 + slots).getRight() - static_cast<float> (labelRoom));
}

juce::Rectangle<float> StepRow::barMapArea (int index) const
{
    const auto font = legend (11.0f, Weight::semiBold, 0.12f);
    const auto area = barLabelArea().withTrimmedLeft (juce::GlyphArrangement::getStringWidth (font, barLabel) + 14.0f);
    const int count = juce::jmax (1, static_cast<int> (barMap.size()));
    constexpr float gap = 10.0f;
    const float width = (area.getWidth() - gap * static_cast<float> (count - 1)) / static_cast<float> (count);
    return { area.getX() + static_cast<float> (index) * (width + gap), area.getY(), width, area.getHeight() };
}

int StepRow::keyAt (juce::Point<float> position) const
{
    const int keys = 4 + static_cast<int> (bar.size());
    for (int i = 0; i < keys; ++i)
        if (keyArea (i).contains (position))
            return i;
    return -1;
}

const StepCell* StepRow::cellOf (int key) const
{
    if (key >= 0 && key < 4)
        return key < static_cast<int> (pickup.size()) ? &pickup[static_cast<std::size_t> (key)] : nullptr;
    const int step = key - 4;
    return step >= 0 && step < static_cast<int> (bar.size()) ? &bar[static_cast<std::size_t> (step)] : nullptr;
}

bool StepRow::holdsSyllable (int key) const
{
    const auto* cell = cellOf (key);
    return cell != nullptr && cell->syllable.isNotEmpty() && ! (key < 4 && pickupOff);
}

bool StepRow::onRightEdge (int key, juce::Point<float> position) const
{
    return holdsSyllable (key) && position.x >= keyArea (key).getRight() - edgeWidth;
}

void StepRow::mouseMove (const juce::MouseEvent& e)
{
    const int key = keyAt (e.position);
    if (onRightEdge (key, e.position))
        setMouseCursor (juce::MouseCursor::LeftRightResizeCursor);
    else if (holdsSyllable (key))
        setMouseCursor (juce::MouseCursor::DraggingHandCursor);
    else
        setMouseCursor (juce::MouseCursor::PointingHandCursor);
}

void StepRow::mouseDown (const juce::MouseEvent& e)
{
    drag = Drag::none;
    dragKey = keyAt (e.position);
    dragTo = dragKey;
    if (onRightEdge (dragKey, e.position) && reach)
    {
        drag = Drag::stretch;
        dragRange = { dragKey, reach (dragKey) };
    }
    else if (holdsSyllable (dragKey) && moveRoom)
    {
        drag = Drag::move;
        dragRange = moveRoom (dragKey);
    }
}

void StepRow::mouseDrag (const juce::MouseEvent& e)
{
    if (drag == Drag::none || ! e.mouseWasDraggedSinceMouseDown())
        return;
    /* the key under the mouse, or the nearest one it may go to */
    int to = dragKey;
    float nearest = std::numeric_limits<float>::max();
    for (int i = dragRange.first; i <= dragRange.second; ++i)
        if (const auto d = std::abs (keyArea (i).getCentreX() - e.position.x); d < nearest)
        {
            nearest = d;
            to = i;
        }
    if (to != dragTo)
    {
        dragTo = to;
        repaint();
    }
}

void StepRow::mouseUp (const juce::MouseEvent& e)
{
    const auto was = std::exchange (drag, Drag::none);
    const int from = dragKey, to = dragTo;
    dragKey = dragTo = -1;
    if (was != Drag::none && e.mouseWasDraggedSinceMouseDown())
    {
        repaint();
        if (was == Drag::move && to != from && onMove)
            onMove (from, to);
        if (was == Drag::stretch && onStretch)
            onStretch (from, to);
        return;
    }
    if (! e.mouseWasClicked())
        return;
    if (barMap.size() > 1 && onBar && barLabelArea().contains (e.position))
    {
        for (int b = 0; b < static_cast<int> (barMap.size()); ++b)
            if (barMapArea (b).expanded (4.0f, 0.0f).contains (e.position))
                onBar (b);
        return;
    }
    if (! onStep)
        return;
    const int key = keyAt (e.position);
    if (key < 0 || (key < 4 && pickupOff))
        return;
    const int slots = static_cast<int> (bar.size());
    if (key < 4)
        onStep (slots - 4 + key, true);
    else
        onStep (key - 4, false);
}

void StepRow::mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& details)
{
    const int key = keyAt (e.position);
    if (! holdsSyllable (key) || ! onTurn)
        return;
    if (const int steps = wheel.add (details); steps != 0)
        onTurn (key, steps);
}

void StepRow::setLamp (int step, bool inPickup)
{
    if (lamp != step || lampInPickup != inPickup)
    {
        lamp = step;
        lampInPickup = inPickup;
        repaint();
    }
}

void StepRow::paintKey (juce::Graphics& g, juce::Rectangle<float> area, int number, int group, const StepCell& cell, bool lit, bool isChosen) const
{
    drawLamp (g, { area.getCentreX(), area.getY() + 3.0f }, 6.0f, lit);
    auto key = area.withTrimmedTop (11.0f).withHeight (48.0f);
    if (isChosen)
    {
        g.setColour (colour::legend);
        g.drawRoundedRectangle (key.expanded (2.5f), 5.0f, 1.5f);
    }
    if (group < 0)
        drawKeyCap (g, key, colour::keyCap, colour::keyEdge, false);
    else
        drawKeyCap (g, key, colour::stepKeys[group], colour::stepEdges[group], false);
    if (cell.hold)
    {
        g.setColour (colour::ink.withAlpha (0.75f));
        g.fillRect (key.getX(), key.getBottom() - 10.0f, key.getWidth(), 3.0f);
    }
    if (cell.note.isNotEmpty())
    {
        g.setFont (legend (9.5f, Weight::semiBold, 0.04f));
        g.setColour (colour::ink.withAlpha (0.8f));
        g.drawText (cell.note, key.withTrimmedBottom (4.0f).withTrimmedTop (key.getHeight() - 16.0f), juce::Justification::centred, false);
    }
    if (cell.syllable.isNotEmpty())
    {
        const auto text = cell.syllable.toUpperCase();
        auto font = legend (14.0f, cell.stressed ? Weight::bold : Weight::medium, 0.02f);
        const auto room = key.getWidth() - 6.0f;
        const auto width = juce::GlyphArrangement::getStringWidth (font, text);
        if (width > room)
            font = font.withHeight (juce::jmax (8.0f, 14.0f * room / width));
        g.setFont (font);
        g.setColour (colour::ink);
        g.drawText (text, key.withTrimmedBottom (5.0f).reduced (3.0f, 0.0f), juce::Justification::centred, false);
    }
    g.setFont (legend (10.0f, Weight::medium, 0.0f));
    g.setColour (number % 4 == 1 && group >= 0 ? colour::legendDim : colour::legendFaint);
    g.drawText (juce::String (number), area.withTop (key.getBottom() + 3.0f).withHeight (12.0f), juce::Justification::centredTop, false);
}

void StepRow::paint (juce::Graphics& g)
{
    const int slots = juce::jmax (1, static_cast<int> (bar.size()));
    const int perBeat = juce::jmax (1, slots / 4);
    const auto firstPickup = keyArea (0);
    const auto lastPickup = keyArea (3);

    const auto labels = getLocalBounds().toFloat().removeFromTop (16.0f);
    drawGroupRule (g, labels.withX (firstPickup.getX()).withRight (lastPickup.getRight() - static_cast<float> (pickupLabelRoom)), pickupLabel);
    if (barMap.size() < 2)
        drawGroupRule (g, barLabelArea(), barLabel);
    else
    {
        /* the whole line, small, where the rule would be */
        drawGroupRule (g, barLabelArea().withWidth (barMapArea (0).getX() - barLabelArea().getX() - 6.0f), barLabel);
        for (std::size_t b = 0; b < barMap.size(); ++b)
        {
            const auto area = barMapArea (static_cast<int> (b));
            const bool isShown = static_cast<int> (b) == mapShown;
            const auto& cells = barMap[b];
            const float step = area.getWidth() / static_cast<float> (juce::jmax (1, static_cast<int> (cells.size())));
            const float middle = area.getCentreY();
            g.setColour (isShown ? colour::legendDim : colour::rule);
            g.fillRect (area.getX(), middle + 4.0f, area.getWidth(), 1.0f);
            g.setColour (isShown ? colour::legend : colour::legendDim);
            for (std::size_t i = 0; i < cells.size(); ++i)
            {
                const float x = area.getX() + static_cast<float> (i) * step;
                if (cells[i].syllable.isNotEmpty())
                    g.fillRect (x + 0.5f, middle - 3.0f, juce::jmax (1.0f, step - 1.5f), cells[i].stressed ? 6.0f : 4.0f);
                else if (cells[i].hold)
                    g.fillRect (x - 1.0f, middle - 0.5f, step, 1.0f);
            }
        }
    }

    /* while a syllable is dragged: the key it goes to ringed, or the steps it will sound on barred */
    const auto ringed = [this] (int key) { return drag == Drag::move && dragTo != dragKey && key == dragTo; };
    const auto shown = [this] (int key) {
        auto cell = cellOf (key) != nullptr ? *cellOf (key) : StepCell {};
        if (drag == Drag::stretch && key > dragKey && key <= dragRange.second)
            cell.hold = key <= dragTo;
        return cell;
    };
    for (int i = 0; i < 4; ++i)
    {
        const int step = slots - 4 + i;
        if (pickupOff)
        {
            paintKey (g, keyArea (i), step + 1, -1, {}, false, false);
            continue;
        }
        paintKey (g, keyArea (i), step + 1, (step / perBeat) % 4, shown (i), lampInPickup && lamp == step, (chosenInPickup && chosen == step) || ringed (i));
    }
    for (int i = 0; i < slots; ++i)
        paintKey (g, keyArea (4 + i), i + 1, (i / perBeat) % 4, shown (4 + i), ! lampInPickup && lamp == i, (! chosenInPickup && chosen == i) || ringed (4 + i));
}
