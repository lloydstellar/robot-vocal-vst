#include "LineFit.h"

#include "score/FlowPlacer.h"

#include <climits>
#include <utility>
#include <vector>

namespace lineFit
{
    std::optional<std::size_t> overflow (const rv::Lyrics& lyrics, const rv::SongLine& line, const std::string& songFlow, double bpm)
    {
        if (line.bars)
            return std::nullopt;
        const auto& preset = rv::FlowPreset::byId (line.flow.value_or (songFlow));
        /* the bars the flow gives a line of [text], as the renderer places it: a pickup allowed */
        const auto barsOf = [&] (std::string_view text, const std::map<int, int>& locks) {
            const auto syllables = lyrics.line (text).syllables();
            return syllables.empty() ? 1 : rv::flowPlacer::place (syllables, preset, bpm, std::nullopt, locks, INT_MIN).bars;
        };
        if (barsOf (line.text, line.locks) <= 1)
            return std::nullopt;

        /* the words: the runs between spaces, by where they start and end */
        std::vector<std::pair<std::size_t, std::size_t>> words;
        const auto& text = line.text;
        for (std::size_t i = 0; i < text.size();)
        {
            if (text[i] == ' ' || text[i] == '\t')
            {
                ++i;
                continue;
            }
            const auto start = i;
            while (i < text.size() && text[i] != ' ' && text[i] != '\t')
                ++i;
            words.emplace_back (start, i);
        }
        /* the first word stays on the line, whatever its length */
        for (std::size_t k = 1; k < words.size(); ++k)
            if (barsOf (std::string_view (text).substr (0, words[k].second), {}) > 1)
                return words[k].first;
        return std::nullopt;
    }
}
