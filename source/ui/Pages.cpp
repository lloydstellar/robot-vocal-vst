#include "Pages.h"

#include "dsp/Effect.h"
#include "engine/LineEdit.h"
#include "engine/LineFit.h"
#include "ui/FlowMenu.h"
#include "score/Scale.h"
#include "score/Ticks.h"
#include "text/TextUtil.h"

using namespace theme;
namespace ids = songState::ids;

namespace
{
    /** On the VOICE page when eSpeak NG cannot read its data inside the plug-in. */
    constexpr const char* espeakMissing = "ESPEAK NG cannot find its data, so these voices are silent. Copy the whole plug-in folder again, see chapter 2 of the manual.";

    /** Percentages from [lowest] to [highest] in [step]s, for a share of the song kept as 0 to 1 and more. */
    std::vector<std::pair<juce::String, juce::String>> percentages (int lowest, int highest, int step)
    {
        std::vector<std::pair<juce::String, juce::String>> out;
        for (int p = lowest; p <= highest; p += step)
            out.emplace_back (juce::String (p), juce::String (p) + " %");
        return out;
    }

    /** The position of a percentage knob in [step]s for the song's [value]. */
    juce::String percentage (const juce::var& value, int step)
    {
        return juce::String (juce::roundToInt (static_cast<double> (value) * 100.0 / step) * step);
    }

    void drawParagraph (juce::Graphics& g, const juce::String& text, juce::Rectangle<int> area, float height = 14.0f, juce::Colour colour = colour::legendDim)
    {
        juce::AttributedString s;
        s.append (text, body (height, Weight::medium), colour);
        s.setLineSpacing (height * 0.3f);
        s.draw (g, area.toFloat());
    }
}

/* ---------- KeyList ---------- */

void KeyList::setRows (std::vector<Row> r)
{
    rows = std::move (r);
    setSize (getWidth(), juce::jmax (1, static_cast<int> (rows.size())) * rowHeight);
    repaint();
}

void KeyList::setSelected (int line)
{
    if (selected != line)
    {
        selected = line;
        repaint();
    }
}

void KeyList::setPlaying (int line, int waitingLine, bool lit)
{
    if (waitingLine < 0)
        lit = false;
    if (playing != line || waiting != waitingLine || waitingLit != lit)
    {
        playing = line;
        waiting = waitingLine;
        waitingLit = lit;
        repaint();
    }
}

void KeyList::paint (juce::Graphics& g)
{
    for (int i = 0; i < static_cast<int> (rows.size()); ++i)
    {
        const auto& row = rows[static_cast<std::size_t> (i)];
        auto area = juce::Rectangle<int> (0, i * rowHeight, getWidth(), rowHeight);
        if (i == selected)
        {
            g.setColour (colour::panelHigh);
            g.fillRect (area);
        }
        drawLamp (g, { 6.0f, static_cast<float> (area.getCentreY()) }, 6.0f, i == playing || (i == waiting && waitingLit));
        area.removeFromLeft (16);
        g.setFont (legend (13.0f, Weight::bold, 0.06f));
        g.setColour (colour::legend);
        g.drawText (row.key, area.removeFromLeft (40), juce::Justification::centredLeft, false);
        g.setFont (legend (11.0f, Weight::semiBold, 0.1f));
        g.setColour (colour::legendDim);
        const auto infoWidth = juce::roundToInt (juce::GlyphArrangement::getStringWidth (g.getCurrentFont(), row.info)) + 6;
        g.drawText (row.info, area.removeFromRight (infoWidth), juce::Justification::centredRight, false);
        g.setFont (body (14.5f, Weight::medium));
        g.setColour (row.guessed ? colour::legendDim : colour::legend);
        g.drawText (row.text, area.reduced (4, 0), juce::Justification::centredLeft, true);
        g.setColour (colour::rule.withAlpha (0.5f));
        g.fillRect (0, (i + 1) * rowHeight - 1, getWidth(), 1);
    }
}

void KeyList::mouseUp (const juce::MouseEvent& e)
{
    const int row = e.y / rowHeight;
    if (row >= 0 && row < static_cast<int> (rows.size()) && onSelect)
        onSelect (row);
}

/* ---------- WORDS ---------- */

void LyricsEditor::setMarked (std::vector<juce::Range<int>> ranges)
{
    if (ranges != marked)
    {
        marked = std::move (ranges);
        repaint();
    }
}

void LyricsEditor::paintOverChildren (juce::Graphics& g)
{
    juce::TextEditor::paintOverChildren (g);
    /* behind the display glass: red, as the seven-segment digits */
    g.reduceClipRegion (getLocalBounds().reduced (1));
    for (const auto& range : marked)
        for (const auto& r : getTextBounds (range))
        {
            g.setColour (colour::seg.withAlpha (0.16f));
            g.fillRect (r);
            g.setColour (colour::seg);
            g.fillRect (r.getX(), r.getBottom() - 2, r.getWidth(), 2);
        }
}

namespace
{
    /** The undo keys, as the host's computer has them. */
    juce::String undoKeys()
    {
       #if JUCE_MAC
        return "Cmd+Z";
       #else
        return "Ctrl+Z";
       #endif
    }

    bool isSpace (juce::juce_wchar c) { return c == ' ' || c == '\t'; }
}

WordsPage::WordsPage (PluginProcessor& p, std::function<void (int)> select) : Page (p), onSelectLine (std::move (select))
{
    lyrics.setMultiLine (true, true);
    lyrics.setReturnKeyStartsNewLine (true);
    lyrics.setScrollbarsShown (true);
    lyrics.setFont (body (17.0f, Weight::medium));
    lyrics.setIndents (12, 10);
    lyrics.addListener (this);
    lyrics.onReturnKey = [] {};
    addAndMakeVisible (lyrics);

    keys.onSelect = [this] (int line) {
        setSelected (line);
        if (onSelectLine)
            onSelectLine (line);
    };
    keys.setTooltip ("The MIDI key that plays each line: a note on that key in the MIDI clip plays the line. Its lamp blinks while the line waits for its bar line, "
                     "and is lit while it plays. Click a line to see its steps.");
    viewport.setViewedComponent (&keys, false);
    viewport.setScrollBarsShown (true, false);
    addAndMakeVisible (viewport);

    lyrics.setText (processor.song()[ids::lyrics].toString(), false);
    lastText = lyrics.getText();
    refresh();
}

void WordsPage::refresh()
{
    const auto text = processor.song()[ids::lyrics].toString();
    if (lyrics.getText() != text)
    {
        lyrics.setText (text, false);
        lastText = lyrics.getText();
    }
    /* words past the bar: in a song of 0.1 only Enter makes a new line */
    const bool wraps = static_cast<int> (processor.song()[ids::version]) >= 2;
    lyrics.setTooltip (juce::String ("The lyrics: one line per line, each line one bar, and each line has a MIDI key of its own. A blank line ends a block; a held note goes on to the next line of its block. ")
                       + (wraps ? "Red words do not fit in the bar of their line: when you change the line, they start a new line."
                                : "Red words do not fit in the bar of their line: press Enter before them to give them a line of their own."));
    findOverflows();

    const int base = processor.song()[ids::baseKey];
    std::vector<KeyList::Row> rows;
    const auto score = processor.score();
    const auto split = rv::splitIntoLines (text.toStdString());
    for (int i = 0; i < static_cast<int> (split.texts.size()); ++i)
    {
        KeyList::Row row;
        row.key = songState::keyName (base + i);
        row.text = juce::String (split.texts[static_cast<std::size_t> (i)]);
        /* what the STEPS page changed in the line, its pickup, the bars of a longer line in a song of 0.1, the end of a block */
        juce::StringArray info;
        const auto edits = songState::lineEdits (processor.song(), i);
        if (edits.flow)
            info.add (rv::FlowPreset::byId (*edits.flow).name);
        if (! edits.locks.empty())
            info.add ("MOVED");
        if (score != nullptr && i < static_cast<int> (score->lines.size()) && score->lines[static_cast<std::size_t> (i)].text == split.texts[static_cast<std::size_t> (i)])
        {
            const auto& take = *score->lines[static_cast<std::size_t> (i)].withPickup;
            if (take.pickupSlots > 0)
                info.add ("PICKUP " + juce::String (take.pickupSlots));
            if (take.bars > 1)
                info.add (juce::String (take.bars) + " BARS");
        }
        if (i + 1 < static_cast<int> (split.texts.size()) && split.blocks[static_cast<std::size_t> (i + 1)] != split.blocks[static_cast<std::size_t> (i)])
            info.add ("END");
        row.info = info.joinIntoString ("  ");
        rows.push_back (row);
    }
    keys.setRows (std::move (rows));
}

void WordsPage::findOverflows()
{
    const auto& song = processor.song();
    const auto text = lyrics.getText();
    const auto songFlow = song[ids::flow].toString().toStdString();
    const double bpm = processor.host().bpm;
    if (fits.size() > 2000)
        fits.clear();

    const bool had = ! overflows.empty();
    overflows.clear();
    std::vector<juce::Range<int>> marked;
    int index = 0;
    for (int start = 0; start <= text.length();)
    {
        int end = text.indexOfChar (start, '\n');
        if (end < 0)
            end = text.length();
        auto line = text.substring (start, end);
        if (line.endsWithChar ('\r'))
            line = line.dropLastCharacters (1);
        const auto utf8 = line.toStdString();
        if (! rv::isBlank (utf8))
        {
            auto edits = songState::lineEdits (song, index);
            if (edits.text != utf8)
                edits = rv::SongLine { utf8 };
            /* from version 2 on every line is one bar, whatever bars an earlier build gave it */
            if (static_cast<int> (song[ids::version]) >= 2)
                edits.bars.reset();
            std::optional<std::size_t> at;
            if (edits.bars || ! edits.locks.empty())
                at = lineFit::overflow (processor.lyrics(), edits, songFlow, bpm);
            else
            {
                const auto key = edits.flow.value_or (songFlow) + "|" + juce::String (bpm, 2).toStdString() + "|" + utf8;
                auto found = fits.find (key);
                if (found == fits.end())
                    found = fits.emplace (key, lineFit::overflow (processor.lyrics(), edits, songFlow, bpm)).first;
                at = found->second;
            }
            if (at)
            {
                const int from = start + juce::String::fromUTF8 (utf8.data(), static_cast<int> (*at)).length();
                const int to = start + line.trimEnd().length();
                overflows.push_back ({ index, start, start + line.length(), from, to });
                marked.emplace_back (from, to);
            }
            ++index;
        }
        start = end + 1;
    }
    lyrics.setMarked (std::move (marked));
    /* the note under the lyrics says what red means */
    if (had != ! overflows.empty())
        repaint();
}

void WordsPage::wrapFullLines (const juce::String& before, const juce::String& now)
{
    /* a song of 0.1 keeps its lines, and the keys that play them, as they were; an undo of a new line stays undone */
    if (static_cast<int> (processor.song()[ids::version]) < 2 || now == beforeWrap)
        return;

    /* what was typed, pasted or deleted: the part of the text that changed */
    const int shortest = juce::jmin (before.length(), now.length());
    int head = 0;
    while (head < shortest && before[head] == now[head])
        ++head;
    int tail = 0;
    while (tail < shortest - head && before[before.length() - 1 - tail] == now[now.length() - 1 - tail])
        ++tail;
    const int changedEnd = now.length() - tail;

    /* the lines it touched that run past their bar; a last word the caret is still at may be typed on */
    const int caret = lyrics.getCaretPosition();
    std::vector<Overflow> full;
    for (const auto& o : overflows)
    {
        const bool touched = o.lineEnd >= head && o.lineStart <= changedEnd;
        const bool stillTyped = caret == o.to && ! now.substring (o.from, o.to).containsAnyOf (" \t");
        if (touched && ! stillTyped)
            full.push_back (o);
    }
    if (full.empty())
        return;

    beforeWrap = now;
    lyrics.startUndoStep();
    int newCaret = caret;
    /* the last line first, so the places before it stay where they are */
    for (auto o = full.rbegin(); o != full.rend(); ++o)
    {
        int gap = o->from;
        while (gap > o->lineStart && isSpace (now[gap - 1]))
            --gap;
        lyrics.setHighlightedRegion ({ gap, o->from });
        lyrics.insertTextAtCaret ("\n");
        if (newCaret >= o->from)
            newCaret += 1 - (o->from - gap);
        else if (newCaret > gap)
            newCaret = gap + 1;
    }
    lyrics.setCaretPosition (newCaret);
    lyrics.startUndoStep();

    if (onMessage)
    {
        const int base = processor.song()[ids::baseKey];
        const auto& o = full.front();
        onMessage (full.size() == 1
                       ? "Line " + juce::String (o.line + 1) + " ran past its bar, so \"" + now.substring (o.from, o.to) + "\" starts line " + juce::String (o.line + 2)
                             + " now, on key " + songState::keyName (base + o.line + 1) + ". " + undoKeys() + " puts it back."
                       : juce::String (static_cast<int> (full.size())) + " lines ran past their bar: what did not fit starts a new line, each on a key of its own. "
                             + undoKeys() + " puts them back.");
    }
}

void WordsPage::setSelected (int line) { keys.setSelected (line); }

void WordsPage::tick()
{
    if (lyrics.hasKeyboardFocus (false) && lyrics.getCaretPosition() != lastCaret)
    {
        lastCaret = lyrics.getCaretPosition();
        caretMoved();
    }
}

void WordsPage::textEditorTextChanged (juce::TextEditor&)
{
    const auto now = lyrics.getText();
    processor.song().setProperty (ids::lyrics, now, nullptr);
    findOverflows();
    const auto before = std::exchange (lastText, now);
    wrapFullLines (before, now);
    caretMoved();
}

void WordsPage::caretMoved()
{
    /* the line the caret is in, counted over the lines that are not blank */
    const auto text = lyrics.getText().substring (0, lyrics.getCaretPosition());
    const auto lines = rv::splitLines (lyrics.getText().toStdString());
    const auto caretLine = juce::StringArray::fromLines (text).size() - 1;
    if (caretLine < 0 || caretLine >= static_cast<int> (lines.size()) || rv::isBlank (lines[static_cast<std::size_t> (caretLine)]))
        return;
    int index = 0;
    for (int i = 0; i < caretLine; ++i)
        if (! rv::isBlank (lines[static_cast<std::size_t> (i)]))
            ++index;
    if (index != lastCaretLine)
    {
        lastCaretLine = index;
        setSelected (index);
        if (onSelectLine)
            onSelectLine (index);
    }
}

void WordsPage::resized()
{
    auto area = getLocalBounds();
    auto left = area.removeFromLeft (juce::roundToInt (area.getWidth() * 0.56f));
    left.removeFromTop (20);
    left.removeFromBottom (24);
    lyrics.setBounds (left);
    area.removeFromLeft (24);
    area.removeFromTop (20);
    viewport.setBounds (area);
    keys.setSize (area.getWidth() - (keys.getHeight() > area.getHeight() ? 10 : 0), keys.getHeight());
}

void WordsPage::paint (juce::Graphics& g)
{
    auto area = getLocalBounds();
    auto left = area.removeFromLeft (juce::roundToInt (area.getWidth() * 0.56f));
    drawGroupRule (g, left.removeFromTop (14).toFloat(), "LYRICS, ONE LINE PER LINE");
    g.setFont (body (13.0f, Weight::medium));
    g.setColour (colour::legendDim);
    const bool wraps = static_cast<int> (processor.song()[ids::version]) >= 2;
    g.drawText (overflows.empty() ? juce::String ("A blank line ends a block. Type a word in brackets to set its syllables and stress: [ro-BOT].")
                : wraps ? juce::String ("Red: does not fit in the bar. Change that line and the red words move to a new line with its own key.")
                        : juce::String ("Red: does not fit in the bar. Press Enter before it for a line and a key of its own."),
                left.removeFromBottom (18), juce::Justification::bottomLeft, true);
    area.removeFromLeft (24);
    drawGroupRule (g, area.removeFromTop (14).toFloat(), "MIDI KEY OF EACH LINE");
}

/* ---------- STEPS ---------- */

namespace
{
    /** "STEP 5", "BAR 2 STEP 5", or "PICKUP STEP 15" for a slot before the first bar line. */
    juce::String slotName (int slot, int slotsPerBar)
    {
        const int bar = rv::floorDiv (slot, slotsPerBar);
        const int step = rv::floorMod (slot, slotsPerBar) + 1;
        if (bar < 0)
            return "PICKUP STEP " + juce::String (step);
        return (bar > 0 ? "BAR " + juce::String (bar + 1) + " " : juce::String()) + "STEP " + juce::String (step);
    }
}

StepsPage::StepsPage (PluginProcessor& p) : Page (p)
{
    earlier.setTooltip ("Starts the chosen syllable a step earlier. The other syllables of the line stay where they are.");
    later.setTooltip ("Starts the chosen syllable a step later. The other syllables of the line stay where they are.");
    shorter.setTooltip ("The chosen syllable sounds a step shorter. The bar under the steps after it shows how long it sounds.");
    longer.setTooltip ("The chosen syllable sounds a step longer, up to the next syllable. For a longer hold, move the next syllable later.");
    stutter.setTooltip ("Repeats the start of the chosen syllable two, four or eight times: ro-ro-ro-robot.");
    keyboard.setTooltip ("Click a key to give the chosen syllable a note of its own, for a melody. The key with the dot is the note the voice raps on: "
                         "click it to put the syllable back on that note.");

    earlier.onClick = [this] { moveBy (-1); };
    later.onClick = [this] { moveBy (1); };
    shorter.onClick = [this] { holdBy (-1); };
    longer.onClick = [this] { holdBy (1); };
    stutter.onClick = [this] {
        if (const int s = chosenSyllable(); s >= 0)
            edit (lineEdit::cycleStutter (edits(), s));
    };
    keyboard.onNote = [this] (int note) {
        const int s = chosenSyllable();
        if (s < 0)
            return;
        const auto e = edits();
        const auto found = e.notes.find (s);
        const int now = found != e.notes.end() ? found->second : 0;
        const int wanted = note - baseNote();
        if (wanted != now)
            edit (wanted == 0 ? lineEdit::shiftNote (e, s, 0) : lineEdit::shiftNote (e, s, wanted - now));
    };
    for (auto* c : std::initializer_list<juce::Component*> { &earlier, &later, &shorter, &longer, &stutter, &keyboard })
        addAndMakeVisible (c);
    refresh();
}

void StepsPage::setChoice (int l, int s)
{
    line = l;
    slot = s;
    refresh();
}

const rv::LineTake* StepsPage::take() const
{
    if (score == nullptr)
        return nullptr;
    const auto* l = score->line (line);
    return l != nullptr ? l->withPickup.get() : nullptr;
}

rv::SongLine StepsPage::edits() const { return songState::lineEdits (processor.song(), line); }

int StepsPage::chosenSyllable() const
{
    const auto* t = take();
    return t != nullptr && slot != noSlot ? lineEdit::syllableOn (edits(), *t, slot) : -1;
}

int StepsPage::baseNote() const
{
    const auto& song = processor.song();
    if (const int note = song[ids::note]; note >= 0)
        return note;
    /* the voice's own note, in the song's key as the renderer puts it there */
    if (const auto* info = rv::VoiceRegistry::standard()->info (song[ids::voice].toString().toStdString()))
        return rv::scale::nearest (info->note, song[ids::keyNotes]);
    return 48;
}

void StepsPage::edit (const rv::SongLine& next) { songState::setLineEdits (processor.song(), line, next); }

void StepsPage::moveBy (int delta)
{
    const auto* t = take();
    if (t == nullptr || slot == noSlot)
        return;
    if (const auto next = lineEdit::move (edits(), *t, slot, slot + delta, score->pickups))
    {
        slot += delta;
        if (onChooseSlot)
            onChooseSlot (slot);
        edit (*next);
    }
}

void StepsPage::holdBy (int delta)
{
    const auto* t = take();
    const int s = chosenSyllable();
    if (t == nullptr || s < 0)
        return;
    const auto e = edits();
    const int now = lineEdit::hold (e, *t, s);
    const auto next = lineEdit::setHold (e, *t, s, now + delta);
    if (next.holds.at (s) != now)
        edit (next);
}

void StepsPage::stepClicked (int clicked)
{
    const auto* t = take();
    if (t == nullptr)
        return;
    const auto e = edits();
    if (lineEdit::syllableOn (e, *t, clicked) >= 0)
    {
        slot = clicked;
        if (onChooseSlot)
            onChooseSlot (slot);
        refresh();
        return;
    }
    /* an empty step: the chosen syllable moves there when it fits between its neighbours */
    if (chosenSyllable() < 0)
        return;
    if (const auto next = lineEdit::move (e, *t, slot, clicked, score->pickups))
    {
        slot = clicked;
        if (onChooseSlot)
            onChooseSlot (slot);
        edit (*next);
    }
}

void StepsPage::choose (int newSlot)
{
    slot = newSlot;
    if (onChooseSlot)
        onChooseSlot (slot);
}

std::pair<int, int> StepsPage::roomOf (int from) const
{
    const auto* t = take();
    return t != nullptr ? lineEdit::room (edits(), *t, from, score->pickups) : std::pair { from, from };
}

int StepsPage::reachOf (int from) const
{
    const auto* t = take();
    const int s = t != nullptr ? lineEdit::syllableOn (edits(), *t, from) : -1;
    return s >= 0 ? from + lineEdit::stepsFree (edits(), *t, s) - 1 : from;
}

void StepsPage::moveSyllable (int from, int to)
{
    const auto* t = take();
    if (t == nullptr)
        return;
    if (const auto next = lineEdit::move (edits(), *t, from, to, score->pickups))
    {
        choose (to);
        edit (*next);
    }
}

void StepsPage::holdTo (int from, int lastSlot)
{
    const auto* t = take();
    const int s = t != nullptr ? lineEdit::syllableOn (edits(), *t, from) : -1;
    if (s < 0)
        return;
    choose (from);
    const auto e = edits();
    const auto next = lineEdit::setHold (e, *t, s, lastSlot - from + 1);
    if (next.holds != e.holds)
        edit (next);
    else
        refresh();
}

void StepsPage::turnNote (int from, int semitones)
{
    const auto* t = take();
    const int s = t != nullptr ? lineEdit::syllableOn (edits(), *t, from) : -1;
    if (s < 0)
        return;
    choose (from);
    edit (lineEdit::shiftNote (edits(), s, semitones));
}

void StepsPage::refresh()
{
    score = processor.score();
    const auto* t = take();
    const auto e = edits();
    const int s = chosenSyllable();
    const bool chosen = s >= 0;
    for (auto* c : std::initializer_list<juce::Component*> { &earlier, &later, &shorter, &longer, &stutter, &keyboard })
        c->setEnabled (chosen);

    const auto found = e.notes.find (s);
    const int offset = chosen && found != e.notes.end() ? found->second : 0;
    keyboard.setNotes (baseNote(), chosen ? baseNote() + offset : -1);
    keyboard.setKey (processor.song()[ids::keyNotes]);

    syllableText = {};
    if (chosen)
        for (const auto& ts : t->syllables)
            if (ts.syllable == s)
            {
                const int steps = lineEdit::hold (e, *t, s);
                syllableText = juce::String (ts.text).toUpperCase() + "   " + slotName (slot, t->slotsPerBar) + "   SOUNDS " + juce::String (steps)
                             + (steps == 1 ? " STEP" : " STEPS") + "   " + songState::keyName (baseNote() + offset);
            }

    const auto repeats = e.stutters.find (s);
    const bool stutters = chosen && repeats != e.stutters.end();
    stutter.setButtonText (stutters ? "STUTTER X" + juce::String (repeats->second) : juce::String ("STUTTER"));
    stutter.setLampOn (stutters);
    repaint();
}

namespace
{
    /** On the STEPS page: the row of keys, and the rule over the keyboard under it. */
    constexpr int stepsKeysTop = 22, stepsKeysHeight = 40, noteRuleTop = stepsKeysTop + stepsKeysHeight + 22;
}

void StepsPage::resized()
{
    constexpr int gap = 10, groupGap = 32;
    auto area = getLocalBounds();

    /* when the syllable starts, how long it sounds and its stutter, in groups */
    auto keys = area.withY (stepsKeysTop).withHeight (stepsKeysHeight);
    const int key = (keys.getWidth() - 2 * groupGap - 2 * gap) / 5;
    const std::vector<std::vector<KeyButton*>> groups { { &earlier, &later }, { &shorter, &longer }, { &stutter } };
    for (const auto& group : groups)
    {
        for (auto* k : group)
        {
            k->setBounds (keys.removeFromLeft (key));
            keys.removeFromLeft (gap);
        }
        keys.removeFromLeft (groupGap - gap);
    }

    /* its note, on three octaves over the whole width */
    area.removeFromTop (noteRuleTop + 14 + 8);
    keyboard.setBounds (area.removeFromTop (juce::jmin (96, area.getHeight())));
}

void StepsPage::paint (juce::Graphics& g)
{
    const auto area = getLocalBounds().toFloat();
    drawGroupRule (g, area.withHeight (14.0f), "SYLLABLE", syllableText.isEmpty() ? juce::String ("CLICK ONE ON THE STEP ROW") : syllableText);
    drawGroupRule (g, area.withY (static_cast<float> (noteRuleTop)).withHeight (14.0f), "NOTE", "THE KEY WITH THE DOT IS THE NOTE THE VOICE RAPS ON");
}

/* ---------- FLOW ---------- */

namespace
{
    /** Room for the description of the chosen flow, voice or preset under its browser. */
    constexpr int descriptionHeight = 40;

    /** How full a flow makes a bar, the tempos it suits and what it sounds like. */
    juce::String flowHelp (const rv::FlowPreset& f)
    {
        return juce::String (f.name) + " fits " + juce::String (f.syllablesMin) + " to " + juce::String (f.syllablesMax) + " syllables in a bar and suits "
             + juce::String (f.bpmMin) + " to " + juce::String (f.bpmMax) + " BPM, in the style of " + juce::String (f.echoes) + ".";
    }
}

FlowPage::FlowPage (PluginProcessor& p)
    : Page (p),
      feel ("LAID BACK", [] {
          auto out = percentages (0, 40, 5);
          out.front().second = "ON THE BEAT";
          return out;
      }(), { "0", "10", "20", "30", "40" }, "0"),
      gate ("SYLLABLE LENGTH", [] {
          auto out = percentages (50, 100, 5);
          out.insert (out.begin(), { "-1", "FROM FLOW" });
          return out;
      }(), { "50", "60", "70", "80", "90", "100" }, "-1")
{
    const auto menu = FlowMenu::make();
    std::vector<Browser::Item> items;
    for (std::size_t i = 0; i < menu.choices.size(); ++i)
        items.push_back ({ menu.groups[i], menu.choices[i].first, menu.choices[i].second, flowHelp (rv::FlowPreset::byId (menu.choices[i].first.toStdString())) });
    flows.setItems (std::move (items));
    flows.setTooltip ("The flow puts the syllables of every line on the steps of its bar. The flows are in folders by tempo: click a folder, then a flow.");
    flows.onChoose = [this] (const Browser::Item& item) {
        /* a flow chosen here is for every line, also for one that got its own in an earlier version */
        songState::clearLineFlows (processor.song());
        processor.song().setProperty (ids::flow, item.id, nullptr);
    };

    feel.setTooltip ("LAID BACK: each vowel lands a little after its step, by a share of the consonants before it, for a looser feel. "
                     "ON THE BEAT: every vowel right on its step, where robot voices sound tightest.");
    feel.onChange = [this] (const juce::String& id) { processor.song().setProperty (ids::feel, id.getIntValue() / 100.0, nullptr); };
    gate.setTooltip ("SYLLABLE LENGTH: how long each syllable sounds within its steps. 50 %: short and choppy. 100 %: held up to the next step. "
                     "FROM FLOW, all the way to the left: as the flow has it.");
    gate.onChange = [this] (const juce::String& id) {
        const int value = id.getIntValue();
        processor.song().setProperty (ids::gate, value < 0 ? -1.0 : value / 100.0, nullptr);
    };
    for (auto* c : std::initializer_list<juce::Component*> { &flows, &feel, &gate })
        addAndMakeVisible (c);
    refresh();
}

void FlowPage::refresh()
{
    const auto& song = processor.song();
    flows.setChosen ({ song[ids::flow].toString() });
    feel.setSelected (percentage (song[ids::feel], 5));
    const double g = song[ids::gate];
    gate.setSelected (g < 0 ? juce::String ("-1") : percentage (g, 5));
    repaint();
}

namespace
{
    /** The room for a page's group rules, over what they name. */
    constexpr int ruleHeight = 22;
    /** On FLOW and EFFECT: the knobs in two rows right of the browser, in one column or two. */
    constexpr int knobWidth = 140, knobsGap = 28, knobRowsGap = 10;
    /** On VOICE: the row of controls under the browser. */
    constexpr int controlsHeight = 58;

    /** The part of a page its [columns] of knobs take, with their group rule. */
    juce::Rectangle<int> knobsArea (juce::Rectangle<int> page, int columns) { return page.removeFromRight (columns * knobWidth); }

    /** The part of a page left of its [columns] of knobs: the browser with its rule and description. */
    juce::Rectangle<int> browserArea (juce::Rectangle<int> page, int columns) { return page.withTrimmedRight (columns * knobWidth + knobsGap); }
}

void FlowPage::resized()
{
    flows.setBounds (browserArea (getLocalBounds(), 1).withTrimmedTop (ruleHeight).withTrimmedBottom (descriptionHeight + 8));
    auto knobs = knobsArea (getLocalBounds(), 1).withTrimmedTop (ruleHeight);
    const int height = (knobs.getHeight() - knobRowsGap) / 2;
    feel.setBounds (knobs.removeFromTop (height));
    gate.setBounds (knobs.removeFromBottom (height));
}

void FlowPage::paint (juce::Graphics& g)
{
    drawGroupRule (g, browserArea (getLocalBounds(), 1).removeFromTop (14).toFloat(), "FLOW", juce::String (static_cast<int> (rv::FlowPreset::all().size())) + " FLOWS BY TEMPO");
    drawGroupRule (g, knobsArea (getLocalBounds(), 1).removeFromTop (14).toFloat(), "ALL LINES");
    const auto& flow = rv::FlowPreset::byId (processor.song()[ids::flow].toString().toStdString());
    drawParagraph (g, flowHelp (flow) + " Choosing another flow places every line again.", flows.getBounds().withY (flows.getBottom() + 8).withHeight (descriptionHeight), 14.5f, colour::legend);
}

/* ---------- VOICE ---------- */

VoicePage::VoicePage (PluginProcessor& p)
    : Page (p),
      note ("NOTE IT RAPS ON", [] {
          std::vector<std::pair<juce::String, juce::String>> out { { "-1", "ITS OWN" } };
          for (int n = 24; n <= 84; ++n)
              out.emplace_back (juce::String (n), songState::keyName (n));
          return out;
      }())
{
    std::vector<Browser::Item> items;
    for (const auto& v : rv::VoiceRegistry::standard()->all())
    {
        items.push_back ({ v.engine, v.id, v.name, juce::String (v.name) + ": " + juce::String (v.description) + "." });
        if (juce::String (v.id).startsWith ("espeak/") && ! processor.espeakReady())
            silentBank = v.engine;
    }
    voices.setItems (std::move (items));
    voices.setTooltip ("The voice that raps the lyrics. The voices are in banks, one for each kind of voice machine: click a bank, then a voice.");
    voices.onChoose = [this] (const Browser::Item& item) { processor.song().setProperty (ids::voice, item.id, nullptr); };
    voices.onOpen = [this] (const juce::String&) { repaint(); };
    note.setHelp ("NOTE IT RAPS ON: the note the voice raps on, from C0 to C5. ITS OWN: the note the voice was made for. "
                  "On the STEPS page it is the key with the dot.");
    note.onChange = [this] (const juce::String& id) { processor.song().setProperty (ids::note, id.getIntValue(), nullptr); };
    for (auto* c : std::initializer_list<juce::Component*> { &voices, &note })
        addAndMakeVisible (c);
    refresh();
}

void VoicePage::refresh()
{
    const auto& song = processor.song();
    voices.setChosen ({ song[ids::voice].toString() });
    note.setSelected (juce::String (static_cast<int> (song[ids::note])));
    repaint();
}

void VoicePage::resized()
{
    auto area = getLocalBounds();
    area.removeFromTop (22);
    auto controls = area.removeFromBottom (controlsHeight);
    area.removeFromBottom (descriptionHeight + 18);
    voices.setBounds (area);
    note.setBounds (controls.removeFromLeft (controls.getWidth() / 2 - 16));
}

void VoicePage::paint (juce::Graphics& g)
{
    auto area = getLocalBounds();
    drawGroupRule (g, area.removeFromTop (14).toFloat(), "VOICE", juce::String (static_cast<int> (rv::VoiceRegistry::standard()->all().size())) + " VOICES IN BANKS");
    const auto id = processor.song()[ids::voice].toString();
    juce::String text;
    for (const auto& v : rv::VoiceRegistry::standard()->all())
        if (juce::String (v.id) == id)
            text = juce::String (v.name) + ": " + juce::String (v.description) + ".";
    /* the ESPEAK NG bank open while eSpeak NG cannot read its data */
    if (silentBank.isNotEmpty() && voices.openedFolder() == silentBank)
        text = espeakMissing;
    drawParagraph (g, text, voices.getBounds().withY (voices.getBottom() + 8).withHeight (descriptionHeight), 14.5f, colour::legend);
}

/* ---------- EFFECT ---------- */

namespace
{
    /** The EFFECT page's folders and the song state each one sets. */
    struct EffectKind
    {
        const char* folder;
        const juce::Identifier& id;
        const std::vector<rv::RobotPreset>& (*presets)();
    };

    const EffectKind effectKinds[] {
        { "ROBOT", ids::effect, &rv::robotPresets::robots },
        { "MOTION", ids::motion, &rv::robotPresets::motions },
        { "SPACE", ids::space, &rv::robotPresets::spaces },
    };

    /** A preset's item id: its folder and its own id, as MOTION and SPACE both have a NONE. */
    juce::String effectItem (const EffectKind& kind, const juce::String& preset) { return juce::String (kind.folder) + "/" + preset; }
}

EffectPage::EffectPage (PluginProcessor& p)
    : Page (p),
      robotMix ("ROBOT MIX", percentages (0, 100, 10), { "0", "20", "40", "60", "80", "100" }, "100"),
      motionDepth ("MOTION DEPTH", percentages (0, 100, 10), { "0", "20", "40", "60", "80", "100" }, "100"),
      spaceMix ("SPACE MIX", percentages (0, 200, 10), { "0", "50", "100", "150", "200" }, "100"),
      spaceTime ("SPACE TIME", percentages (25, 400, 25), { "25", "100", "200", "300", "400" }, "100")
{
    std::vector<Browser::Item> items;
    for (const auto& kind : effectKinds)
        for (const auto& preset : kind.presets())
            items.push_back ({ kind.folder, effectItem (kind, preset.id), preset.name, juce::String (preset.name) + ": " + juce::String (preset.description) + "." });
    effects.setItems (std::move (items));
    effects.setTooltip ("ROBOT: vocoders, talkboxes, a speech chip and more, on the notes the voice raps on. MOTION: movement after it, in bars. "
                        "SPACE: delays on the beat and plates. Click a folder, then an effect.");
    effects.onChoose = [this] (const Browser::Item& item) {
        for (const auto& kind : effectKinds)
            if (item.folder == kind.folder)
                processor.song().setProperty (kind.id, item.id.fromFirstOccurrenceOf ("/", false, false), nullptr);
    };
    effects.onOpen = [this] (const juce::String&) { repaint(); };
    robotMix.setTooltip ("ROBOT MIX, in %: how much of the robot you hear. 100: only the robot. 0: the bare voice, brought to the robot's level.");
    motionDepth.setTooltip ("MOTION DEPTH, in %: how much of the movement you hear against the voice before it. 0: no movement.");
    spaceMix.setTooltip ("SPACE MIX, in %: how loud the delay or reverb is. 100: as the preset has it. 200: twice that.");
    spaceTime.setTooltip ("SPACE TIME, in %: how long the delay or reverb rings. A delay gives more or fewer echoes, still on the beat; a plate a longer or shorter tail.");
    const std::pair<Knob*, juce::Identifier> amounts[] {
        { &robotMix, ids::robotMix }, { &motionDepth, ids::motionDepth }, { &spaceMix, ids::spaceMix }, { &spaceTime, ids::spaceTime }
    };
    for (const auto& [knob, id] : amounts)
        knob->onChange = [this, id] (const juce::String& choice) { processor.song().setProperty (id, choice.getIntValue() / 100.0, nullptr); };
    for (auto* c : std::initializer_list<juce::Component*> { &effects, &robotMix, &motionDepth, &spaceMix, &spaceTime })
        addAndMakeVisible (c);
    refresh();
}

void EffectPage::refresh()
{
    const auto& song = processor.song();
    std::vector<juce::String> chosen;
    for (const auto& kind : effectKinds)
        chosen.push_back (effectItem (kind, song[kind.id].toString()));
    effects.setChosen (std::move (chosen));
    robotMix.setSelected (percentage (song[ids::robotMix], 10));
    motionDepth.setSelected (percentage (song[ids::motionDepth], 10));
    spaceMix.setSelected (percentage (song[ids::spaceMix], 10));
    spaceTime.setSelected (percentage (song[ids::spaceTime], 25));
    /* without a robot, a movement or a room there is nothing to set how much of */
    robotMix.setEnabled (song[ids::effect].toString() != "dry");
    motionDepth.setEnabled (song[ids::motion].toString() != "none");
    spaceMix.setEnabled (song[ids::space].toString() != "none");
    spaceTime.setEnabled (song[ids::space].toString() != "none");
    repaint();
}

void EffectPage::resized()
{
    effects.setBounds (browserArea (getLocalBounds(), 2).withTrimmedTop (ruleHeight).withTrimmedBottom (descriptionHeight + 8));
    const auto knobs = knobsArea (getLocalBounds(), 2).withTrimmedTop (ruleHeight);
    const auto cell = knobs.withSize (knobWidth, (knobs.getHeight() - knobRowsGap) / 2);
    robotMix.setBounds (cell);
    motionDepth.setBounds (cell.translated (knobWidth, 0));
    spaceMix.setBounds (cell.translated (0, cell.getHeight() + knobRowsGap));
    spaceTime.setBounds (cell.translated (knobWidth, cell.getHeight() + knobRowsGap));
}

void EffectPage::paint (juce::Graphics& g)
{
    drawGroupRule (g, browserArea (getLocalBounds(), 2).removeFromTop (14).toFloat(), "EFFECT", "ROBOT, MOTION AND SPACE, ONE OF EACH");
    drawGroupRule (g, knobsArea (getLocalBounds(), 2).removeFromTop (14).toFloat(), "HOW MUCH OF EACH");
    /* the effect chosen in the open folder */
    const auto& song = processor.song();
    juce::String text;
    for (const auto& kind : effectKinds)
        if (effects.openedFolder() == kind.folder)
            for (const auto& preset : kind.presets())
                if (song[kind.id].toString() == juce::String (preset.id))
                    text = juce::String (kind.folder) + ": " + juce::String (preset.name) + ". " + juce::String (preset.description) + ".";
    drawParagraph (g, text, effects.getBounds().withY (effects.getBottom() + 8).withHeight (descriptionHeight), 14.5f, colour::legend);
}
