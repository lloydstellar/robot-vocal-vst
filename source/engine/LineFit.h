#pragma once

#include "score/Song.h"
#include "text/Lyrics.h"

#include <optional>
#include <string>

/**
 * Whether a line of the lyrics fits in one bar of its flow. Each line has a
 * key of its own, so a line the flow spreads over a second bar is cut off by
 * the next line's note when every note lasts a bar. The WORDS page marks
 * where a line stops fitting and, as the words are typed, puts the rest on a
 * line of its own.
 */
namespace lineFit
{
    /**
     * Where in [line]'s text the first word starts that no longer fits in one
     * bar of the line's own flow, or else of [songFlow], at [bpm]: the line up
     * to that word is the longest start of it the flow places in one bar.
     * Nothing when the whole line fits, when it was given its bars on the
     * STEPS page, or when its syllables were moved by hand into a later bar.
     */
    std::optional<std::size_t> overflow (const rv::Lyrics& lyrics, const rv::SongLine& line, const std::string& songFlow, double bpm);
}
