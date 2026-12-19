// rv-render: renders lyrics to a WAV file with the plugin's engine, for listening without a DAW.
//
//   rv-render --text "I am the voice of the machine" --bpm 124 --flow robot8 --voice formant/unit1 --out vocal.wav
//   rv-render --lyrics lyrics.txt --bpm 96 --flow boombap --out verse.wav
//
// Every line of the lyrics is one line of the song. The WAV is a loop of whole bars at 48 kHz.

#include "export/WavWriter.h"
#include "text/TextUtil.h"
#include "render/Renderer.h"
#include "voice/VoiceEngine.h"
#include "voice/kitten/Kitten.h"
#include "voice/native/NativeVoices.h"

#include <fstream>
#include <iostream>
#include <map>
#include <sstream>

namespace
{
    int usage()
    {
        std::cerr << "usage: rv-render (--text TEXT | --lyrics FILE) [--bpm 120] [--flow robot8] [--voice formant/unit1]\n"
                     "                 [--rate 48000] [--once] --out FILE.wav\n"
                     "flows: ";
        for (const auto& f : rv::FlowPreset::all())
            std::cerr << f.id << ' ';
        std::cerr << "\nvoices: ";
        for (const auto& v : rv::VoiceRegistry::standard()->all())
            std::cerr << v.id << ' ';
        std::cerr << '\n';
        return 2;
    }
}

int main (int argc, char* argv[])
{
    std::map<std::string, std::string> args;
    bool once = false;
    for (int i = 1; i < argc; ++i)
    {
        const std::string key = argv[i];
        if (key == "--once")
            once = true;
        else if (key.rfind ("--", 0) == 0 && i + 1 < argc)
            args[key.substr (2)] = argv[++i];
        else
            return usage();
    }
    std::string text = args["text"];
    if (args.contains ("lyrics"))
    {
        std::ifstream in (args["lyrics"]);
        std::stringstream all;
        all << in.rdbuf();
        text = all.str();
    }
    if (text.empty() || ! args.contains ("out"))
        return usage();

    try
    {
        rv::native::setEspeakDataPath (RV_ESPEAK_DATA);
        rv::kitten::setDataPath (RV_KITTEN_DATA);
        const auto lexicon = rv::Lexicon::fromFile ((std::string (RV_ASSETS_DIR) + "/lexicon/cmudict.bin").c_str());
        const rv::Lyrics lyrics (lexicon);
        rv::Song song;
        song.id = args.contains ("id") ? args["id"] : "rv-render";
        song.title = args.contains ("title") ? args["title"] : "Robot Vocal";
        song.bpm = args.contains ("bpm") ? std::stod (args["bpm"]) : 120.0;
        if (args.contains ("flow"))
            song.flow = args["flow"];
        if (args.contains ("voice"))
            song.voice = args["voice"];
        for (const auto& line : rv::splitLines (text))
            if (! rv::isBlank (line))
                song.lines.push_back ({ line });
        const double rate = args.contains ("rate") ? std::stod (args["rate"]) : 48'000.0;

        const auto registry = rv::VoiceRegistry::standard();
        const auto arrangement = rv::arranger::arrange (song, lyrics);
        const auto take = rv::renderer::render (song, arrangement, registry->engineFor (song.voice), rate);
        const auto audio = once ? rv::renderer::preview (take).second : rv::renderer::loop (take);
        const bool written = rv::wavWriter::write (args["out"], audio, static_cast<int> (rate), rv::WavFormat::pcm24,
            { song.title, song.bpm, arrangement.bars * 4, ! once });
        if (! written)
        {
            std::cerr << "cannot write " << args["out"] << '\n';
            return 1;
        }
        for (const auto& line : arrangement.lines)
        {
            std::cout << "bar " << line.startBar + 1 << "  " << line.preset->id << "  ";
            for (const auto& p : line.placement.placed)
                std::cout << line.syllables[static_cast<std::size_t> (p.syllable)].text << '@' << p.slot << ' ';
            std::cout << '\n';
        }
        std::cout << arrangement.bars << " bars, " << audio[0].size() << " frames -> " << args["out"] << '\n';
    }
    catch (const std::exception& e)
    {
        std::cerr << e.what() << '\n';
        return 1;
    }
    return 0;
}
