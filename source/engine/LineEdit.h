#pragma once

#include "play/LineScore.h"

#include <optional>
#include <string>
#include <utility>
#include <vector>

/**
 * The edits of the STEPS page, as functions of a line's edits and the take
 * the panel shows (the one with the pickup). As in the app, moving a syllable
 * locks every syllable of the line where it is, so the flow does not shift
 * the others; REFLOW hands the line back to the flow.
 */
namespace lineEdit
{
    /** How far a syllable may move before the line's first bar line: the four steps the step row shows. */
    constexpr int pickupSteps = 4;

    /** A syllable of the line and the slot it starts on. */
    struct Spot
    {
        int syllable = 0;
        int slot = 0;
    };

    /**
     * Where the syllables of the line are: as rendered, or where the latest
     * moves put them while the take with those moves is still being rendered,
     * so a key pressed twice in a row moves a syllable two steps.
     */
    std::vector<Spot> spots (const rv::SongLine& edits, const rv::LineTake& take);

    /** The bars the line has, counting a set number that is not rendered yet. */
    int bars (const rv::SongLine& edits, const rv::LineTake& take);

    /** The syllable that starts on [slot], or -1. */
    int syllableOn (const rv::SongLine& edits, const rv::LineTake& take, int slot);

    /**
     * The first and last slot the syllable on [slot] may move to: after the
     * syllable before it, before the one after it. The first syllable may move
     * into the pickup when the song has [pickups], else no earlier than the bar line.
     */
    std::pair<int, int> room (const rv::SongLine& edits, const rv::LineTake& take, int slot, bool pickups = true);

    /** Moves the syllable on [slot] to [target], or nothing when it does not fit there. */
    std::optional<rv::SongLine> move (const rv::SongLine& edits, const rv::LineTake& take, int slot, int target, bool pickups = true);

    /** The steps from syllable [syllable] to the next one (or the end of the line): the longest it can sound. */
    int stepsFree (const rv::SongLine& edits, const rv::LineTake& take, int syllable);

    /** How many steps syllable [syllable] sounds: as set by hand, or the gate's share of its free steps, from one to the flow's longest. */
    int hold (const rv::SongLine& edits, const rv::LineTake& take, int syllable);

    /** Syllable [syllable] sounding [steps] steps, from one step to its free steps. */
    rv::SongLine setHold (rv::SongLine edits, const rv::LineTake& take, int syllable, int steps);

    /** Moves syllable [syllable] [semitones] up or down from the song's note, within two octaves; 0 sets it back. */
    rv::SongLine shiftNote (rv::SongLine edits, int syllable, int semitones);

    /** Off, two, four and eight repeats of the start of syllable [syllable], and round again. */
    rv::SongLine cycleStutter (rv::SongLine edits, int syllable);

    /** The line over [bars] bars (1 to 4), placed by the flow. */
    rv::SongLine setBars (rv::SongLine edits, int bars);

    /** Lets the flow place the line again: no moved syllables, no set bars. */
    rv::SongLine reflow (rv::SongLine edits);

    /** The line's own flow, or the song's (nothing); the line is placed again. */
    rv::SongLine setFlow (rv::SongLine edits, std::optional<std::string> flow);

    /**
     * Which syllable of a line's old text each syllable of its new text is:
     * first the syllables both share in the same order (as many as can be),
     * then, between two of those, changed syllables one for one where as many
     * changed on both sides. -1: a new syllable.
     */
    std::vector<int> alignSyllables (const std::vector<std::string>& before, const std::vector<std::string>& after);

    /** How many syllables [before] and [after] share in the same order. */
    int sharedSyllables (const std::vector<std::string>& before, const std::vector<std::string>& after);

    /**
     * The edits of a line whose syllables went from [before] to [after]: a
     * syllable that stays keeps its step, note, length and stutter; a new one
     * is unlocked, so the flow places it between the others. The line keeps its
     * own flow and bars.
     */
    rv::SongLine carry (const rv::SongLine& edits, const std::vector<std::string>& before, const std::vector<std::string>& after);
}
