#pragma once

#include "play/LineScore.h"
#include "text/Lyrics.h"

#include <juce_data_structures/juce_data_structures.h>

/**
 * Everything the user sets in the plugin, kept in one ValueTree so the host
 * saves it with the Live Set and the panel can listen to it. The tempo and
 * the sample rate are not in it: they come from the host.
 */
namespace songState
{
    namespace ids
    {
        inline const juce::Identifier root { "RobotVocal" };
        inline const juce::Identifier version { "version" };
        inline const juce::Identifier title { "title" };
        inline const juce::Identifier lyrics { "lyrics" };
        inline const juce::Identifier flow { "flow" };
        inline const juce::Identifier voice { "voice" };
        inline const juce::Identifier effect { "effect" };
        inline const juce::Identifier motion { "motion" };
        inline const juce::Identifier space { "space" };
        /** How much of the robot, the movement and the room is heard, 1 the preset as it is (rv::Song::robotMix and the rest). */
        inline const juce::Identifier robotMix { "robotMix" };
        inline const juce::Identifier motionDepth { "motionDepth" };
        inline const juce::Identifier spaceMix { "spaceMix" };
        inline const juce::Identifier spaceTime { "spaceTime" };
        /** The notes of the song's key, twelve bits with bit 0 for C (rv::scale); 0: no key. Only set by 0.2, whose songs keep it. */
        inline const juce::Identifier keyNotes { "keyNotes" };
        inline const juce::Identifier feel { "feel" };
        /** Negative: the flow's own gate. */
        inline const juce::Identifier gate { "gate" };
        /** Negative: the voice's own note. */
        inline const juce::Identifier note { "note" };
        inline const juce::Identifier baseKey { "baseKey" };
        /** Whether lines may start a few steps before their bar line, and the notes of the clip a beat before it. Off in a new song, on in one saved by 0.1. */
        inline const juce::Identifier pickup { "pickup" };
        /** The notes of the MIDI clip dragged last (liveClip::signature), so the panel can tell when it needs dragging again. */
        inline const juce::Identifier draggedClip { "draggedClip" };
        /** Whether the step row follows what plays, or stays on the line being edited. */
        inline const juce::Identifier follow { "follow" };
        /** The width of the plugin window, in pixels at 100 %; 0 until it first opens, at the size last chosen on the computer. */
        inline const juce::Identifier editorWidth { "editorWidth" };
        /** The edits of every line, one child per line of the lyrics, matched by its text. */
        inline const juce::Identifier lines { "Lines" };
        inline const juce::Identifier line { "Line" };
        inline const juce::Identifier text { "text" };
        /** Empty: the song's flow. Only set by versions up to 0.2. */
        inline const juce::Identifier lineFlow { "lineFlow" };
        /** 0: as many bars as the flow wants. */
        inline const juce::Identifier bars { "bars" };
        /** "syllable:slot ...", "syllable:semitones ...", "syllable:repeats ...". */
        inline const juce::Identifier locks { "locks" };
        inline const juce::Identifier notes { "notes" };
        inline const juce::Identifier stutters { "stutters" };
        /** "syllable:steps ...": how long syllables sound, set by hand. */
        inline const juce::Identifier holds { "holds" };
        inline const juce::Identifier memory { "Memory" };
        inline const juce::Identifier entry { "Note" };
        inline const juce::Identifier key { "key" };
        inline const juce::Identifier start { "start" };
        inline const juce::Identifier end { "end" };
    }

    /**
     * How a new instance plays its song. A song keeps the version it was made
     * with: one saved by 0.1 (version 1) plays as 0.1 played it, whatever is
     * new since then.
     */
    constexpr int currentVersion = 2;

    /** The lyrics a new instance starts with: one block that shows what the plugin does. */
    juce::String defaultLyrics();

    /** The song of a new instance, at the current version. */
    juce::ValueTree createDefault();

    /** Fills in what an older or damaged state misses, as that state's version had it. */
    void repair (juce::ValueTree& state);

    /**
     * Gives every line of the lyrics its child in Lines again after the lyrics
     * changed. A line keeps its edits while its text stays the same, also when
     * lines above it come or go. With [lyrics], a line whose text changed keeps
     * the edits of the syllables it still has (see lineEdit::carry), taken from
     * the old line it shares the most syllables with; without, or when it
     * shares less than half, it starts without edits.
     */
    void matchLines (juce::ValueTree& state, const rv::Lyrics* lyrics = nullptr);

    /** The flow, bars, locks, notes and stutters of line [index] of the lyrics. */
    rv::SongLine lineEdits (const juce::ValueTree& state, int index);
    void setLineEdits (juce::ValueTree& state, int index, const rv::SongLine& edits);

    /** Lets the flow place every line again: after the song's flow changed, the slots mean something else. */
    void clearPlacements (juce::ValueTree& state);

    /** Every line goes by the song's flow again: the panel no longer sets a flow for one line, but a song from before may have one. */
    void clearLineFlows (juce::ValueTree& state);

    /** The song and lyrics as the renderer wants them, for this tempo and sample rate. */
    rv::ScoreRequest toRequest (const juce::ValueTree& state, double bpm, double sampleRate);

    /** "C1" for MIDI note 36, the way Ableton Live names keys (C3 is middle C). */
    juce::String keyName (int midiNote);
}
