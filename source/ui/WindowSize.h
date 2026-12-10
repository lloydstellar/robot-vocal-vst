#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

#include <array>

/**
 * The sizes of the window: the panel's own, the list of the SIZE selector, the
 * size last chosen on this computer, which a new instance opens at, and the
 * largest size that fits the screen a new window opens on.
 */
namespace windowSize
{
    /** The panel at 100 %, in pixels. */
    inline constexpr int baseWidth = 1000, baseHeight = 660;

    /** The widths of the SIZE list, 75 % to 200 %; the corner sizes the window between the first and the last. */
    inline constexpr std::array<int, 8> widths { 750, 900, 1000, 1100, 1250, 1500, 1750, 2000 };

    inline int heightFor (int width) { return width * baseHeight / baseWidth; }

    /**
     * The width a window of Robot Vocal was last given on this computer, by the
     * SIZE list, its corner or the host's window: new instances open at it. It is
     * kept in a settings file of the user's, which the instances in a host share
     * and which is written a moment after a change. Message thread only.
     */
    class Remembered
    {
    public:
        Remembered();
        ~Remembered();

        /** The width last given, or the panel's own before any. */
        int get() const;
        void set (int width);

    private:
        struct Settings;
        juce::SharedResourcePointer<Settings> settings;
    };

    /**
     * [width] if the window fits [screen] at it, with room for the title bar and
     * frame of the host's window; else the largest width of the list below it
     * that fits, and the smallest of the list on a screen that small.
     */
    int fitting (int width, juce::Rectangle<int> screen);
}
