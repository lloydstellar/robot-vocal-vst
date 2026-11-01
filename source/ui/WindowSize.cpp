#include "WindowSize.h"

#include <juce_data_structures/juce_data_structures.h>

namespace windowSize
{
    namespace
    {
        constexpr const char* widthKey = "windowWidth";

        /* room for the title bar and the frame of the host's window around the panel */
        constexpr int frameWidth = 16, frameHeight = 64;
    }

    /** Robot Vocal.settings in the user's application data: %APPDATA%, ~/Library/Application Support or ~/.config. */
    struct Remembered::Settings
    {
        static juce::PropertiesFile::Options options (juce::InterProcessLock& lock)
        {
            juce::PropertiesFile::Options o;
            o.applicationName = "Robot Vocal";
            o.filenameSuffix = ".settings";
           #if JUCE_LINUX || JUCE_BSD
            o.folderName = ".config/Robot Vocal";
           #else
            o.folderName = "Robot Vocal";
           #endif
            o.osxLibrarySubFolder = "Application Support";
            o.millisecondsBeforeSaving = 1000;
            o.processLock = &lock;
            return o;
        }

        juce::InterProcessLock lock { "RobotVocalSettings" };
        juce::PropertiesFile file { options (lock) };
    };

    Remembered::Remembered() = default;
    Remembered::~Remembered() = default;

    int Remembered::get() const
    {
        /* a window in another host may have been given a size since */
        if (! settings->file.needsToBeSaved())
            settings->file.reload();
        return juce::jlimit (widths.front(), widths.back(), settings->file.getIntValue (widthKey, baseWidth));
    }

    void Remembered::set (int width) { settings->file.setValue (widthKey, width); }

    int fitting (int width, juce::Rectangle<int> screen)
    {
        const auto fits = [&screen] (int w) { return w + frameWidth <= screen.getWidth() && heightFor (w) + frameHeight <= screen.getHeight(); };
        if (fits (width))
            return width;
        for (auto w = widths.rbegin(); w != widths.rend(); ++w)
            if (*w < width && fits (*w))
                return *w;
        return widths.front();
    }
}
