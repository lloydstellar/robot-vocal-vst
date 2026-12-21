#include "SongState.h"

#include "LineEdit.h"

namespace songState
{
    namespace
    {
        juce::String mapToString (const std::map<int, int>& map)
        {
            juce::StringArray parts;
            for (const auto& [key, value] : map)
                parts.add (juce::String (key) + ":" + juce::String (value));
            return parts.joinIntoString (" ");
        }

        std::map<int, int> mapFromString (const juce::String& text)
        {
            std::map<int, int> out;
            for (const auto& part : juce::StringArray::fromTokens (text, " ", {}))
                if (part.containsChar (':'))
                    out[part.upToFirstOccurrenceOf (":", false, false).getIntValue()] = part.fromFirstOccurrenceOf (":", false, false).getIntValue();
            return out;
        }

        std::vector<std::string> lineTexts (const juce::ValueTree& state)
        {
            return rv::splitIntoLines (state[ids::lyrics].toString().toStdString()).texts;
        }

        /** The child of line [index] when it still belongs to that line's text. */
        juce::ValueTree lineChild (const juce::ValueTree& state, int index, const std::string& text)
        {
            const auto child = state.getChildWithName (ids::lines).getChild (index);
            return child.isValid() && child[ids::text].toString().toStdString() == text ? child : juce::ValueTree();
        }

        rv::SongLine editsOf (const juce::ValueTree& child, const std::string& text)
        {
            rv::SongLine line { text };
            if (! child.isValid())
                return line;
            if (const auto flow = child[ids::lineFlow].toString(); flow.isNotEmpty())
                line.flow = flow.toStdString();
            if (const int bars = child[ids::bars]; bars > 0)
                line.bars = bars;
            line.locks = mapFromString (child[ids::locks].toString());
            line.notes = mapFromString (child[ids::notes].toString());
            line.stutters = mapFromString (child[ids::stutters].toString());
            line.holds = mapFromString (child[ids::holds].toString());
            return line;
        }

        void writeEdits (juce::ValueTree& child, const rv::SongLine& edits)
        {
            const auto set = [&child] (const juce::Identifier& id, const juce::var& value, bool keep) {
                if (keep)
                    child.setProperty (id, value, nullptr);
                else
                    child.removeProperty (id, nullptr);
            };
            set (ids::lineFlow, juce::String (edits.flow.value_or ("")), edits.flow.has_value());
            set (ids::bars, edits.bars.value_or (0), edits.bars.has_value());
            set (ids::locks, mapToString (edits.locks), ! edits.locks.empty());
            set (ids::notes, mapToString (edits.notes), ! edits.notes.empty());
            set (ids::stutters, mapToString (edits.stutters), ! edits.stutters.empty());
            set (ids::holds, mapToString (edits.holds), ! edits.holds.empty());
        }

        bool hasEdits (const juce::ValueTree& child)
        {
            for (const auto* id : { &ids::lineFlow, &ids::bars, &ids::locks, &ids::notes, &ids::stutters, &ids::holds })
                if (child.hasProperty (*id))
                    return true;
            return false;
        }

        /** The syllables of a line as they sound, so a change of case or punctuation changes none. */
        std::vector<std::string> syllableKeys (const rv::Lyrics& lyrics, const std::string& text)
        {
            std::vector<std::string> out;
            for (const auto& syllable : lyrics.line (text).syllables())
            {
                std::string key;
                for (const auto& phone : syllable.phones)
                    key += phone.toString() + " ";
                out.push_back (std::move (key));
            }
            return out;
        }
    }

    juce::String defaultLyrics()
    {
        return "Hear the voice of the machine\n"
               "Every word right on the beat\n"
               "Turn the dial, push the key\n"
               "Robot vocal, talk to me";
    }

    juce::ValueTree createDefault()
    {
        juce::ValueTree state (ids::root);
        state.setProperty (ids::version, currentVersion, nullptr);
        repair (state);
        return state;
    }

    void repair (juce::ValueTree& state)
    {
        const auto ensure = [&state] (const juce::Identifier& id, const juce::var& value) {
            if (! state.hasProperty (id))
                state.setProperty (id, value, nullptr);
        };
        ensure (ids::version, 1);
        ensure (ids::title, "Robot Vocal");
        ensure (ids::lyrics, defaultLyrics());
        ensure (ids::flow, juce::String (rv::FlowPreset::defaultPreset().id));
        ensure (ids::voice, "formant/unit1");
        ensure (ids::effect, "dry");
        ensure (ids::motion, "none");
        ensure (ids::space, "none");
        ensure (ids::robotMix, 1.0);
        ensure (ids::motionDepth, 1.0);
        ensure (ids::spaceMix, 1.0);
        ensure (ids::spaceTime, 1.0);
        ensure (ids::keyNotes, 0);
        ensure (ids::feel, 0.0);
        ensure (ids::gate, -1.0);
        ensure (ids::note, -1);
        ensure (ids::baseKey, 36);
        /* 0.1 had pickups only; from version 2 a song starts without them */
        ensure (ids::pickup, static_cast<int> (state[ids::version]) < 2);
        ensure (ids::editorWidth, 0);
        ensure (ids::follow, true);
        if (! state.getChildWithName (ids::memory).isValid())
            state.appendChild (juce::ValueTree (ids::memory), nullptr);
        if (! state.getChildWithName (ids::lines).isValid())
            state.appendChild (juce::ValueTree (ids::lines), nullptr);
        matchLines (state);
    }

    void matchLines (juce::ValueTree& state, const rv::Lyrics* lyrics)
    {
        const auto texts = lineTexts (state);
        auto lines = state.getOrCreateChildWithName (ids::lines, nullptr);
        std::vector<juce::ValueTree> old;
        for (const auto& child : lines)
            old.push_back (child);
        std::vector<bool> used (old.size(), false);
        std::vector<juce::ValueTree> next (texts.size());
        const auto textOf = [] (const juce::ValueTree& child) { return child[ids::text].toString().toStdString(); };

        /* the same line in the same place, then the same text wherever it went, then a new line */
        for (std::size_t i = 0; i < texts.size() && i < old.size(); ++i)
            if (textOf (old[i]) == texts[i])
            {
                next[i] = old[i];
                used[i] = true;
            }
        for (std::size_t i = 0; i < texts.size(); ++i)
            for (std::size_t j = 0; j < old.size() && ! next[i].isValid(); ++j)
                if (! used[j] && textOf (old[j]) == texts[i])
                {
                    next[i] = old[j];
                    used[j] = true;
                }
        if (lyrics != nullptr)
        {
            std::vector<std::optional<std::vector<std::string>>> oldKeys (old.size());
            for (std::size_t i = 0; i < texts.size(); ++i)
            {
                if (next[i].isValid())
                    continue;
                const auto now = syllableKeys (*lyrics, texts[i]);
                std::optional<std::size_t> from;
                int mostShared = 0;
                for (std::size_t j = 0; j < old.size(); ++j)
                {
                    if (used[j] || ! hasEdits (old[j]))
                        continue;
                    if (! oldKeys[j])
                        oldKeys[j] = syllableKeys (*lyrics, textOf (old[j]));
                    const int shared = lineEdit::sharedSyllables (*oldKeys[j], now);
                    if (shared == 0 || shared * 2 < static_cast<int> (std::min (oldKeys[j]->size(), now.size())))
                        continue;
                    const auto distance = [i] (std::size_t k) { return k > i ? k - i : i - k; };
                    if (shared > mostShared || (shared == mostShared && distance (j) < distance (*from)))
                    {
                        from = j;
                        mostShared = shared;
                    }
                }
                if (! from)
                    continue;
                used[*from] = true;
                next[i] = juce::ValueTree (ids::line, { { ids::text, juce::String (texts[i]) } });
                writeEdits (next[i], lineEdit::carry (editsOf (old[*from], textOf (old[*from])), *oldKeys[*from], now));
            }
        }
        for (std::size_t i = 0; i < texts.size(); ++i)
            if (! next[i].isValid())
                next[i] = juce::ValueTree (ids::line, { { ids::text, juce::String (texts[i]) } });

        if (next == old)
            return;
        lines.removeAllChildren (nullptr);
        for (auto& child : next)
            lines.appendChild (child, nullptr);
    }

    rv::SongLine lineEdits (const juce::ValueTree& state, int index)
    {
        const auto texts = lineTexts (state);
        if (index < 0 || index >= static_cast<int> (texts.size()))
            return {};
        const auto& text = texts[static_cast<std::size_t> (index)];
        return editsOf (lineChild (state, index, text), text);
    }

    void setLineEdits (juce::ValueTree& state, int index, const rv::SongLine& edits)
    {
        const auto texts = lineTexts (state);
        if (index < 0 || index >= static_cast<int> (texts.size()))
            return;
        matchLines (state);
        auto child = lineChild (state, index, texts[static_cast<std::size_t> (index)]);
        if (child.isValid())
            writeEdits (child, edits);
    }

    void clearPlacements (juce::ValueTree& state)
    {
        for (auto child : state.getChildWithName (ids::lines))
        {
            child.removeProperty (ids::bars, nullptr);
            child.removeProperty (ids::locks, nullptr);
        }
    }

    void clearLineFlows (juce::ValueTree& state)
    {
        for (auto child : state.getChildWithName (ids::lines))
            if (child.hasProperty (ids::lineFlow))
            {
                for (const auto* id : { &ids::lineFlow, &ids::bars, &ids::locks })
                    child.removeProperty (*id, nullptr);
            }
    }

    rv::ScoreRequest toRequest (const juce::ValueTree& state, double bpm, double sampleRate)
    {
        rv::ScoreRequest request;
        auto& song = request.song;
        song.id = state[ids::title].toString().toStdString();
        song.title = song.id;
        song.bpm = bpm;
        song.flow = state[ids::flow].toString().toStdString();
        song.voice = state[ids::voice].toString().toStdString();
        song.effect = state[ids::effect].toString().toStdString();
        song.motion = state[ids::motion].toString().toStdString();
        song.space = state[ids::space].toString().toStdString();
        song.feel = static_cast<double> (state[ids::feel]);
        song.robotMix = static_cast<double> (state[ids::robotMix]);
        song.motionDepth = static_cast<double> (state[ids::motionDepth]);
        song.spaceMix = static_cast<double> (state[ids::spaceMix]);
        song.spaceTime = static_cast<double> (state[ids::spaceTime]);
        song.key = static_cast<int> (state[ids::keyNotes]);
        if (const double gate = state[ids::gate]; gate > 0.0)
            song.gate = gate;
        if (const int note = state[ids::note]; note >= 0)
            song.note = note;
        request.lyrics = state[ids::lyrics].toString().toStdString();
        const auto texts = lineTexts (state);
        for (std::size_t i = 0; i < texts.size(); ++i)
            song.lines.push_back (editsOf (lineChild (state, static_cast<int> (i), texts[i]), texts[i]));
        request.bpm = bpm;
        request.sampleRate = sampleRate;
        request.pickups = state[ids::pickup];
        /* a song of 0.1 keeps the bars its lines had and its stutters as they sounded */
        request.oneBarLines = request.stuttersFit = static_cast<int> (state[ids::version]) >= 2;
        return request;
    }

    juce::String keyName (int midiNote)
    {
        static const char* const names[] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
        return juce::String (names[((midiNote % 12) + 12) % 12]) + juce::String (midiNote / 12 - 2);
    }
}
