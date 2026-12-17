/*
 * Films the Robot Vocal panel with its own sound, for a demo reel to watch upright on a phone.
 *
 *   DemoVideo film <out.mp4>              the whole film, and its sound track as a WAV beside it
 *   DemoVideo stills <folder> <s> ...     only the frames at these seconds, as PNGs
 *   DemoVideo check <film.mp4> <s> ...    decodes frames of a finished film to PNGs beside it
 *   DemoVideo info                        the lines, bars and loop of each flow the script plays, with its lyrics
 *   DemoVideo layout <folder>             every page's controls and where they are, and a picture of each page
 */

#include "Film.h"
#include "Script.h"
#include "VideoWriter.h"

#include <iostream>

namespace
{
    void info()
    {
        for (const auto& part : script::parts())
        {
            Film film;
            auto& plugin = film.plugin();
            std::cout << "== " << part.flow << " at " << part.bpm << " BPM" << std::endl;
            film.cut (0.0, part.bpm, [&plugin, part] {
                songState::clearPlacements (plugin.song());
                plugin.song().setProperty (songState::ids::flow, juce::String (part.flow), nullptr);
                plugin.song().setProperty (songState::ids::lyrics, part.lyrics, nullptr);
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

    /** Lists the showing controls under [c] with their place on the panel, for writing the camera moves of a script. */
    void listControls (Film& film, juce::Component& c, int depth)
    {
        for (auto* child : c.getChildren())
        {
            if (! child->isShowing())
                continue;
            juce::String name = typeid (*child).name();
            name = name.fromLastOccurrenceOf (" ", false, false);
            if (auto* b = dynamic_cast<juce::Button*> (child); b != nullptr && b->getButtonText().isNotEmpty())
                name << " \"" << b->getButtonText() << "\"";
            else if (auto* t = dynamic_cast<juce::SettableTooltipClient*> (child); t != nullptr && t->getTooltip().isNotEmpty())
                name << " (" << t->getTooltip().substring (0, 40) << ")";
            const auto area = film.areaOf (*child);
            std::cout << juce::String::repeatedString ("  ", depth) << name << " at " << area.getX() << ", " << area.getY() << ", "
                      << area.getWidth() << " x " << area.getHeight() << std::endl;
            listControls (film, *child, depth + 1);
        }
    }

    /** Every page in turn: its controls and their places, and a picture of the panel as [folder]/page-<name>.png. */
    void layout (const juce::File& folder)
    {
        Film film;
        folder.createDirectory();
        for (const auto* tab : { "WORDS", "STEPS", "FLOW", "VOICE", "EFFECT", "OUT" })
        {
            film.key (tab)->triggerClick();
            juce::MessageManager::getInstance()->runDispatchLoopUntil (200);
            std::cout << "== " << tab << std::endl;
            listControls (film, film.panel(), 0);
            const auto file = folder.getChildFile ("page-" + juce::String (tab).toLowerCase() + ".png");
            file.deleteFile();
            juce::FileOutputStream stream (file);
            juce::PNGImageFormat().writeImageToStream (film.panel().createComponentSnapshot (film.panel().getLocalBounds(), true, 2.0f), stream);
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
    if (mode == "layout" && args.size() >= 2)
    {
        layout (juce::File::getCurrentWorkingDirectory().getChildFile (args[1]));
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

    std::cerr << "usage: DemoVideo film <out.mp4> | stills <folder> <seconds...> | check <film.mp4> <seconds...> | info | layout <folder>" << std::endl;
    return 2;
}
