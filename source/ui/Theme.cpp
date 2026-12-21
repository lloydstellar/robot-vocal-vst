#include "Theme.h"

#include <BinaryData.h>

namespace theme
{
    namespace
    {
        juce::Typeface::Ptr load (const char* data, int size) { return juce::Typeface::createSystemTypefaceFor (data, static_cast<size_t> (size)); }

        juce::Font make (const juce::Typeface::Ptr& typeface, float height, float tracking)
        {
            return juce::Font (juce::FontOptions (typeface).withHeight (height).withKerningFactor (tracking));
        }
    }

    const Fonts& Fonts::get()
    {
        static const Fonts fonts = [] {
            Fonts f;
            f.legendMedium = load (BinaryData::barlow_semicondensed_medium_ttf, BinaryData::barlow_semicondensed_medium_ttfSize);
            f.legendSemiBold = load (BinaryData::barlow_semicondensed_semibold_ttf, BinaryData::barlow_semicondensed_semibold_ttfSize);
            f.legendBold = load (BinaryData::barlow_semicondensed_bold_ttf, BinaryData::barlow_semicondensed_bold_ttfSize);
            f.bodyRegular = load (BinaryData::barlow_regular_ttf, BinaryData::barlow_regular_ttfSize);
            f.bodyMedium = load (BinaryData::barlow_medium_ttf, BinaryData::barlow_medium_ttfSize);
            f.bodySemiBold = load (BinaryData::barlow_semibold_ttf, BinaryData::barlow_semibold_ttfSize);
            f.seg7 = load (BinaryData::dseg7_classic_bold_ttf, BinaryData::dseg7_classic_bold_ttfSize);
            f.seg14 = load (BinaryData::dseg14_classic_regular_ttf, BinaryData::dseg14_classic_regular_ttfSize);
            return f;
        }();
        return fonts;
    }

    juce::Font legend (float height, Weight weight, float tracking)
    {
        const auto& f = Fonts::get();
        const auto& typeface = weight == Weight::medium ? f.legendMedium : (weight == Weight::bold ? f.legendBold : f.legendSemiBold);
        return make (typeface, height, tracking);
    }

    juce::Font body (float height, Weight weight)
    {
        const auto& f = Fonts::get();
        const auto& typeface = weight == Weight::medium ? f.bodyMedium : (weight == Weight::bold ? f.bodySemiBold : f.bodyRegular);
        return make (typeface, height, 0.0f);
    }

    juce::Font seg7 (float height) { return make (Fonts::get().seg7, height, 0.0f); }
    juce::Font seg14 (float height) { return make (Fonts::get().seg14, height, 0.0f); }

    void drawKeyCap (juce::Graphics& g, juce::Rectangle<float> area, juce::Colour cap, juce::Colour edge, bool pressed)
    {
        constexpr float radius = 3.0f;
        const float sink = pressed ? 2.0f : 0.0f;
        constexpr float edgeHeight = 3.0f;
        g.setColour (edge);
        g.fillRoundedRectangle (area.withTrimmedTop (sink), radius);
        g.setColour (cap);
        g.fillRoundedRectangle (area.withTrimmedTop (sink).withTrimmedBottom (edgeHeight), radius);
        /* the light catches the top of the cap */
        g.setColour (juce::Colours::white.withAlpha (0.07f));
        g.fillRect (area.getX() + 3.0f, area.getY() + sink, area.getWidth() - 6.0f, 1.0f);
    }

    void drawLamp (juce::Graphics& g, juce::Point<float> centre, float diameter, bool on, juce::Colour lit, juce::Colour off)
    {
        const auto r = diameter / 2.0f;
        g.setColour (on ? lit : off);
        g.fillEllipse (centre.x - r, centre.y - r, diameter, diameter);
        if (on)
        {
            g.setColour (juce::Colours::white.withAlpha (0.45f));
            const auto spot = diameter * 0.32f;
            g.fillEllipse (centre.x - diameter * 0.14f - spot / 2, centre.y - diameter * 0.14f - spot / 2, spot, spot);
        }
    }

    void drawGlass (juce::Graphics& g, juce::Rectangle<float> area, juce::Colour glass)
    {
        g.setColour (glass);
        g.fillRoundedRectangle (area, 2.0f);
        g.setColour (juce::Colours::black);
        g.drawRoundedRectangle (area.reduced (0.5f), 2.0f, 1.0f);
    }

    juce::Image knobPicture (float turn, int pixels)
    {
        constexpr int lastStep = 120;
        const auto step = juce::jlimit (0, lastStep, juce::roundToInt (turn * lastStep));
        int size = 0;
        const auto* data = BinaryData::getNamedResource (("knob_" + juce::String (step).paddedLeft ('0', 3) + "_png").toRawUTF8(), size);
        jassert (data != nullptr);
        auto image = juce::SoftwareImageType().convert (juce::ImageFileFormat::loadFrom (data, static_cast<size_t> (size)).convertedToFormat (juce::Image::ARGB));
        /* halved by averaging: drawn much smaller in one go, the fluted edge would flicker */
        while (image.getWidth() / 2 >= pixels)
        {
            juce::Image half (juce::Image::ARGB, image.getWidth() / 2, image.getHeight() / 2, false, juce::SoftwareImageType());
            const juce::Image::BitmapData from (image, juce::Image::BitmapData::readOnly);
            juce::Image::BitmapData to (half, juce::Image::BitmapData::writeOnly);
            for (int y = 0; y < half.getHeight(); ++y)
                for (int x = 0; x < half.getWidth(); ++x)
                    for (int c = 0; c < 4; ++c)
                    {
                        const auto* top = from.getPixelPointer (2 * x, 2 * y) + c;
                        const auto* bottom = from.getPixelPointer (2 * x, 2 * y + 1) + c;
                        to.getPixelPointer (x, y)[c] = static_cast<juce::uint8> ((top[0] + top[from.pixelStride] + bottom[0] + bottom[from.pixelStride] + 2) / 4);
                    }
            image = half;
        }
        return image;
    }

    void drawGroupRule (juce::Graphics& g, juce::Rectangle<float> area, const juce::String& title, const juce::String& trailing)
    {
        const auto font = legend (11.0f, Weight::semiBold, 0.12f);
        g.setFont (font);
        g.setColour (colour::legendDim);
        const auto titleWidth = juce::GlyphArrangement::getStringWidth (font, title);
        g.drawText (title, area.withWidth (titleWidth + 2.0f), juce::Justification::centredLeft, false);
        auto ruleArea = title.isEmpty() ? area : area.withTrimmedLeft (titleWidth + 8.0f);
        if (trailing.isNotEmpty())
        {
            const auto trailingWidth = juce::GlyphArrangement::getStringWidth (font, trailing);
            g.drawText (trailing, area.removeFromRight (trailingWidth + 2.0f), juce::Justification::centredRight, false);
            ruleArea = ruleArea.withTrimmedRight (trailingWidth + 8.0f);
        }
        g.setColour (colour::rule);
        g.fillRect (ruleArea.getX(), area.getCentreY(), ruleArea.getWidth(), 1.0f);
    }

    juce::String vfdCells (const juce::String& text, int cells)
    {
        static const juce::String allowed = "ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789'-?/&+*()<>=%$\"";
        juce::String out;
        for (auto c : text.toUpperCase())
        {
            if (out.length() == cells)
                break;
            out << (allowed.containsChar (c) ? juce::String::charToString (c) : juce::String ("!"));
        }
        while (out.length() < cells)
            out << "!";
        return out;
    }
}
