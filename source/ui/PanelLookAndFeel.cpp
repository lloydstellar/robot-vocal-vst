#include "PanelLookAndFeel.h"

using namespace theme;

PanelLookAndFeel::PanelLookAndFeel()
{
    setColour (juce::ResizableWindow::backgroundColourId, colour::panel);
    setColour (juce::TextEditor::backgroundColourId, colour::glass);
    setColour (juce::TextEditor::textColourId, colour::legend);
    setColour (juce::TextEditor::highlightColourId, colour::rule);
    setColour (juce::TextEditor::highlightedTextColourId, colour::legend);
    setColour (juce::TextEditor::outlineColourId, colour::rule);
    setColour (juce::TextEditor::focusedOutlineColourId, colour::legendFaint);
    setColour (juce::CaretComponent::caretColourId, colour::amber);
    setColour (juce::PopupMenu::backgroundColourId, colour::panelHigh);
    setColour (juce::PopupMenu::textColourId, colour::legend);
    setColour (juce::PopupMenu::highlightedBackgroundColourId, colour::keyCap);
    setColour (juce::PopupMenu::highlightedTextColourId, colour::legend);
    setColour (juce::ScrollBar::thumbColourId, colour::rule);
    setColour (juce::TooltipWindow::backgroundColourId, colour::panelHigh);
    setColour (juce::TooltipWindow::textColourId, colour::legend);
}

juce::Font PanelLookAndFeel::getPopupMenuFont() { return legend (14.0f, Weight::semiBold, 0.06f); }

void PanelLookAndFeel::getIdealPopupMenuItemSize (const juce::String& text, bool isSeparator, int standardHeight, int& idealWidth, int& idealHeight)
{
    LookAndFeel_V4::getIdealPopupMenuItemSize (text, isSeparator, standardHeight, idealWidth, idealHeight);
    /* room for the lamp before the text and the arrow of a submenu after it */
    idealWidth += 36;
}

void PanelLookAndFeel::drawPopupMenuBackground (juce::Graphics& g, int width, int height)
{
    g.fillAll (colour::panelHigh);
    g.setColour (colour::rule);
    g.drawRect (0, 0, width, height, 1);
}

void PanelLookAndFeel::drawPopupMenuItem (juce::Graphics& g, const juce::Rectangle<int>& area, bool isSeparator, bool isActive,
    bool isHighlighted, bool isTicked, bool hasSubMenu, const juce::String& text, const juce::String&, const juce::Drawable*, const juce::Colour*)
{
    if (isSeparator)
    {
        g.setColour (colour::rule);
        g.fillRect (area.reduced (8, 0).withHeight (1).withY (area.getCentreY()));
        return;
    }
    if (isHighlighted && isActive)
    {
        g.setColour (colour::keyCap);
        g.fillRect (area);
    }
    auto row = area.reduced (10, 0);
    drawLamp (g, { static_cast<float> (row.getX()) + 4.0f, static_cast<float> (row.getCentreY()) }, 7.0f, isTicked);
    row.removeFromLeft (18);
    if (hasSubMenu)
    {
        /* a small arrow: the item opens a list of its own */
        const auto arrow = row.removeFromRight (10).toFloat().withSizeKeepingCentre (5.0f, 9.0f);
        juce::Path p;
        p.startNewSubPath (arrow.getX(), arrow.getY());
        p.lineTo (arrow.getRight(), arrow.getCentreY());
        p.lineTo (arrow.getX(), arrow.getBottom());
        g.setColour (colour::legendDim);
        g.strokePath (p, juce::PathStrokeType (1.5f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }
    g.setFont (getPopupMenuFont());
    g.setColour (isActive ? colour::legend : colour::legendFaint);
    g.drawText (text, row, juce::Justification::centredLeft, true);
}

void PanelLookAndFeel::fillTextEditorBackground (juce::Graphics& g, int width, int height, juce::TextEditor&)
{
    g.setColour (colour::glass);
    g.fillRoundedRectangle (0.0f, 0.0f, static_cast<float> (width), static_cast<float> (height), 2.0f);
}

void PanelLookAndFeel::drawTextEditorOutline (juce::Graphics& g, int width, int height, juce::TextEditor& editor)
{
    g.setColour (editor.hasKeyboardFocus (true) ? colour::legendFaint : colour::rule);
    g.drawRoundedRectangle (0.5f, 0.5f, static_cast<float> (width) - 1.0f, static_cast<float> (height) - 1.0f, 2.0f, 1.0f);
}

void PanelLookAndFeel::drawScrollbar (juce::Graphics& g, juce::ScrollBar&, int x, int y, int width, int height, bool vertical,
    int thumbStart, int thumbSize, bool, bool)
{
    const auto thumb = vertical ? juce::Rectangle<int> (x + 2, thumbStart, width - 4, thumbSize)
                                : juce::Rectangle<int> (thumbStart, y + 2, thumbSize, height - 4);
    g.setColour (colour::rule);
    g.fillRoundedRectangle (thumb.toFloat(), 2.0f);
}
