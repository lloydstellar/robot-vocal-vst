#pragma once

#include <cstdint>
#include <string>
#include <vector>

/*
 * Kitten TTS nano 0.8 (KittenML, Apache-2.0, see licenses/), a small neural
 * speech model, run by ONNX Runtime (Microsoft, MIT). The runtime is a shared
 * library in the plug-in's Resources, loaded by its full path the first time a
 * voice needs it, so it never clashes with another copy in the host.
 */
namespace rv::kitten
{
    /** Kitten speaks at 24 kHz; the durations it reports count steps of 600 samples. */
    constexpr int rate = 24000;
    constexpr int step = 600;

    /** The male voice of the model that sounds closest to the toy's (expr-voice-3-m). */
    constexpr int toySpeaker = 2;

    /** The folder with the runtime, the model and its voices: Resources/kitten in a bundle. */
    void setDataPath (const std::string& folder);

    /** Whether the runtime and the model load; tried once per data path. */
    bool ready();

    /** Kitten's token for one IPA symbol, -1 if it has none. */
    int token (char32_t symbol);

    struct Speech
    {
        std::vector<float> samples;
        /** For every input token, how many steps of speech it got: the samples are their sum times [step]. */
        std::vector<int> steps;
    };

    /**
     * Speaks [tokens], start and end tokens included, in [speaker] at [speed];
     * [textLength], the length of the phoneme text in symbols, picks the style
     * as Kitten's own front end does. Empty if the model cannot be loaded. The
     * same input always gives the same speech: the model's two random sources
     * draw fixed noise instead (see Kitten.cpp). The last 64 lines are kept,
     * so a song that renders again costs nothing.
     */
    Speech speak (const std::vector<std::int64_t>& tokens, int speaker, int textLength, float speed);

    /** Drops the lines [speak] keeps, so the next call runs the model again. */
    void forget();
}
