#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

/**
 * The front panel of the Android app, landscape: the colours of Theme.kt and
 * the fonts of the app. Legends are printed in warm off-white on a near-black
 * panel; display colours appear only behind display glass. Amber marks the one
 * main action.
 */
namespace theme
{
    namespace colour
    {
        inline const juce::Colour panel { 0xff131312 };
        inline const juce::Colour panelHigh { 0xff1b1b19 };
        inline const juce::Colour rule { 0xff3a3934 };
        inline const juce::Colour legend { 0xffeae4d4 };
        inline const juce::Colour legendDim { 0xff948f82 };
        inline const juce::Colour legendFaint { 0xff5a574f };

        inline const juce::Colour keyCap { 0xff2b2a27 };
        inline const juce::Colour keyCapPressed { 0xff242320 };
        inline const juce::Colour keyEdge { 0xff0a0a09 };
        inline const juce::Colour ink { 0xff16140f };

        inline const juce::Colour amber { 0xffffb000 };
        inline const juce::Colour amberPressed { 0xffeba200 };
        inline const juce::Colour amberEdge { 0xff9e6a00 };

        inline const juce::Colour ledRed { 0xffff4433 };
        inline const juce::Colour ledRedOff { 0xff3a1612 };
        inline const juce::Colour ledGreen { 0xff4fe07f };
        inline const juce::Colour ledGreenOff { 0xff12301d };

        /** A vacuum fluorescent display: teal segments behind dark glass, unlit segments faintly visible. */
        inline const juce::Colour glass { 0xff060f0d };
        inline const juce::Colour vfd { 0xff66f2d3 };
        inline const juce::Colour vfdGhost { 0xff10261f };

        /** Red seven-segment LEDs. */
        inline const juce::Colour ledGlass { 0xff110605 };
        inline const juce::Colour seg { 0xffff4b38 };
        inline const juce::Colour segGhost { 0xff301009 };

        /** The step keys, in four groups of four like the step row of a classic drum machine. */
        inline const juce::Colour stepKeys[] { juce::Colour (0xffc9482d), juce::Colour (0xffdc7e2b), juce::Colour (0xffdcb53a), juce::Colour (0xffdcd4c1) };
        inline const juce::Colour stepEdges[] { juce::Colour (0xff6e2516), juce::Colour (0xff7a4214), juce::Colour (0xff7a621a), juce::Colour (0xff77715f) };
    }

    /** The four fonts of the app, all under the SIL Open Font License, loaded from the plugin's binary data. */
    struct Fonts
    {
        juce::Typeface::Ptr legendMedium, legendSemiBold, legendBold;
        juce::Typeface::Ptr bodyRegular, bodyMedium, bodySemiBold;
        juce::Typeface::Ptr seg7, seg14;

        static const Fonts& get();
    };

    enum class Weight { medium, semiBold, bold };

    /** Printed panel legends: upper case, condensed, a little tracking. */
    juce::Font legend (float height, Weight weight = Weight::semiBold, float tracking = 0.06f);

    /** Sentences and lyrics. */
    juce::Font body (float height, Weight weight = Weight::medium);

    juce::Font seg7 (float height);
    juce::Font seg14 (float height);

    /** Draws a hardware key cap with its darker lower edge; pressed, the cap sinks onto its edge. */
    void drawKeyCap (juce::Graphics& g, juce::Rectangle<float> area, juce::Colour cap, juce::Colour edge, bool pressed);

    /** A round lamp. Off, it still shows its coloured lens; on, it lights with a small reflection. */
    void drawLamp (juce::Graphics& g, juce::Point<float> centre, float diameter, bool on,
        juce::Colour lit = colour::ledRed, juce::Colour off = colour::ledRedOff);

    /** A display window: dark glass in a black bezel. */
    void drawGlass (juce::Graphics& g, juce::Rectangle<float> area, juce::Colour glass = colour::glass);

    /** How far the knob turns from its first to its last position, half to each side of straight up. */
    inline constexpr float knobSweep = juce::MathConstants<float>::pi * 5.0f / 3.0f;

    /** The knob's picture is this much wider than the knob, for its shadow. */
    inline constexpr float knobPictureWidth = 1.2f;

    /**
     * The knob, rendered in Blender (tools/knob), turned to [turn] from 0 to 1,
     * in a picture at least [pixels] wide and less than twice that, so it
     * stays sharp however small the window is.
     */
    juce::Image knobPicture (float turn, int pixels);

    /** A printed group label followed by a rule, the way hardware marks a group of controls. */
    void drawGroupRule (juce::Graphics& g, juce::Rectangle<float> area, const juce::String& title, const juce::String& trailing = {});

    /**
     * Text for a 14-segment display of [cells] characters, in upper case and padded
     * with blank cells ('!' in the DSEG fonts: a space as wide as a character).
     */
    juce::String vfdCells (const juce::String& text, int cells);
}
