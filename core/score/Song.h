#pragma once

#include "score/FlowPreset.h"

#include <map>
#include <optional>
#include <string>
#include <vector>

namespace rv
{
    /**
     * A line of lyrics as the user wrote it, with what they chose for it: another
     * flow than the song's, a fixed number of bars, syllables locked to a slot.
     */
    struct SongLine
    {
        std::string text;
        std::optional<std::string> flow;
        std::optional<int> bars;
        std::map<int, int> locks;
        /** Semitones above or below the song's note, per syllable: a melody. */
        std::map<int, int> notes;
        /** Syllables whose start repeats 2, 4 or 8 times: "ro-ro-ro-robot". */
        std::map<int, int> stutters;
        /** Steps a syllable sounds, set by hand; the others sound the gate's share of their steps. */
        std::map<int, int> holds;
    };

    /** Everything that makes a song; the rendered sound is always made from this again. */
    struct Song
    {
        std::string id = "song";
        std::string title;
        double bpm = 120.0;
        std::vector<SongLine> lines;
        std::string flow = FlowPreset::defaultPreset().id;
        std::string voice = "formant/unit1";
        /** A robot effect from the robot presets. */
        std::string effect = "dry";
        /** Movement and room after the robot effect. */
        std::string motion = "none";
        std::string space = "none";
        /** MIDI note of the monotone voice; nothing: the voice's own. */
        std::optional<int> note;
        /** Nothing: the flow preset's swing and gate. */
        std::optional<double> swing;
        std::optional<double> gate;
        /**
         * How far the vowel lands after its step, as a share of the consonants
         * before it (the P-centre lead of docs/research/04, at most 60 ms). 0: the
         * vowel exactly on the step, which is where robot voices are heard.
         */
        double feel = 0.0;
        /**
         * How much of the robot, the movement and the room is heard; 1 is the
         * preset as it is. [robotMix] and [motionDepth] go from the voice without
         * them (0) to the preset (1), [spaceMix] scales what the room adds (up to
         * 2) and [spaceTime] how long it rings (a quarter to four times).
         */
        double robotMix = 1.0;
        double motionDepth = 1.0;
        double spaceMix = 1.0;
        double spaceTime = 1.0;
        /** The key the song stays in (rv::scale); 0: none. */
        int key = 0;
    };

    /** Java's String.hashCode, which the app uses as the seed of every noise source. */
    int javaHash (const std::string& text);
}
