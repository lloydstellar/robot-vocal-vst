/*
 * Films the Robot Vocal panel with its own sound, for a demo video.
 *
 *   DemoVideo film <out.mp4>              the whole film, and its sound track as a WAV beside it
 *   DemoVideo stills <folder> <s> ...     only the frames at these seconds, as PNGs
 *   DemoVideo check <film.mp4> <s> ...    decodes frames of a finished film to PNGs beside it
 *   DemoVideo info                        the lines, bars and loop of the song for the flows the script uses
 */

#include "Film.h"
#include "Script.h"
#include "VideoWriter.h"

#include <iostream>

namespace
{
    void info()
    {
        for (const auto& [bpm, flow] : script::flowsAndTempos())
        {
            Film film;
            auto& plugin = film.plugin();
            std::cout << "== " << flow << " at " << bpm << " BPM" << std::endl;
            film.cut (0.0, bpm, [&plugin, flow = flow] {
                songState::clearPlacements (plugin.song());
                plugin.song().setProperty (songState::ids::flow, juce::String (flow), nullptr);
            });
            film.render (juce::File::getSpecialLocation (juce::File::tempDirectory), 1.0 / Film::fps, { -1.0 });
            const auto score = plugin.score();
            std::cout << "loop " << score->loopStart << " to " << score->loopEnd << " quarters" << std::endl;
            for (const auto& n : score->songNotes)
                std::cout << "  note line " << n.line << " " << n.start << " to " << n.end << std::endl;
            for (const auto& line : score->lines)
            {
                std::cout << "  " << line.text << ": " << line.withPickup->bars << " bars, pickup " << line.withPickup->pickupSlots << ":";
                for (const auto& s : line.withPickup->syllables)
                    std::cout << " " << s.text << "@" << s.slot;
                std::cout << std::endl;
            }
        }
    }
}

int main (int argc, char* argv[])
{
    juce::ScopedJuceInitialiser_GUI gui;
    const juce::StringArray args (argv + 1, argc - 1);
    const auto mode = args[0];

    if (mode == "info")
    {
        info();
        return 0;
    }
    if ((mode == "film" || mode == "stills" || mode == "check") && args.size() >= 2)
    {
        const juce::File out (juce::File::getCurrentWorkingDirectory().getChildFile (args[1]));
        std::vector<double> times;
        for (int i = 2; i < args.size(); ++i)
            times.push_back (args[i].getDoubleValue());

        if (mode == "check")
        {
            for (const auto t : times)
            {
                const auto image = readVideoFrame (out, t);
                const auto file = out.getSiblingFile (out.getFileNameWithoutExtension() + "-" + juce::String (t, 2) + ".png");
                file.deleteFile();
                juce::FileOutputStream stream (file);
                if (image.isValid() && juce::PNGImageFormat().writeImageToStream (image, stream))
                    std::cout << file.getFullPathName() << std::endl;
                else
                    std::cerr << "no frame at " << t << " s" << std::endl;
            }
            return 0;
        }

        if (mode == "stills")
            out.createDirectory();
        Film film;
        const auto length = script::write (film);
        return film.render (out, length, times) ? 0 : 1;
    }

    std::cerr << "usage: DemoVideo film <out.mp4> | stills <folder> <seconds...> | check <film.mp4> <seconds...> | info" << std::endl;
    return 2;
}
