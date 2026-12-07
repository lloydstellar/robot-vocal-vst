#include "Pages.h"

#include "dsp/Effect.h"
#include "engine/AudioExport.h"
#include "engine/LineEdit.h"
#include "engine/LineFit.h"
#include "engine/NamesRack.h"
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

    std::vector<std::pair<juce::String, juce::String>> presetChoices (const std::vector<rv::RobotPreset>& presets)
    {
        std::vector<std::pair<juce::String, juce::String>> out;
        for (const auto& p : presets)
            out.emplace_back (p.id, p.name);
        return out;
    }

    juce::String presetDescription (const std::vector<rv::RobotPreset>& presets, const juce::String& id)
    {
        for (const auto& p : presets)
            if (id == juce::String (p.id))
                return p.description;
        return {};
    }

    /** Percentages from [lowest] to [highest] in [step]s, for a share of the song kept as 0 to 1 and more; the number alone, as a small display has three cells. */
    std::vector<std::pair<juce::String, juce::String>> percentages (int lowest, int highest, int step)
    {
        std::vector<std::pair<juce::String, juce::String>> out;
        for (int p = lowest; p <= highest; p += step)
            out.emplace_back (juce::String (p), juce::String (p));
        return out;
    }

    /** The choice of a percentage selector in [step]s for the song's [value]. */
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
    keys.setTooltip ("The key that plays each line. Its lamp blinks while the line waits for its bar line, and is lit while it plays. Click a line to see its steps.");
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
    /* typing on, past the bar: in a song of 0.1 only Enter makes a new line */
    const bool wraps = static_cast<int> (processor.song()[ids::version]) >= 2;
    lyrics.setTooltip (juce::String ("The lyrics: one line per line, and each line has a key of its own. A blank line ends a block; a held note goes on to the next line of its block. ")
                       + (wraps ? "Red words do not fit in the bar of their line: a space or Enter after them puts them on a new line."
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
        if (score != nullptr && i < static_cast<int> (score->lines.size()) && score->lines[static_cast<std::size_t> (i)].text == split.texts[static_cast<std::size_t> (i)])
        {
            const auto& take = *score->lines[static_cast<std::size_t> (i)].withPickup;
            row.info = juce::String (take.bars) + (take.bars == 1 ? " BAR" : " BARS");
            if (take.pickupSlots > 0)
                row.info = "PICKUP " + juce::String (take.pickupSlots) + "  " + row.info;
        }
        /* what the STEPS page changed in the line */
        const auto edits = songState::lineEdits (processor.song(), i);
        if (! edits.locks.empty())
            row.info = "MOVED  " + row.info;
        if (edits.flow)
            row.info = juce::String (rv::FlowPreset::byId (*edits.flow).name) + "  " + row.info;
        if (i + 1 < static_cast<int> (split.texts.size()) && split.blocks[static_cast<std::size_t> (i + 1)] != split.blocks[static_cast<std::size_t> (i)])
            row.info += "  END";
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

    /* what was typed or pasted: the part of the text that changed */
    const int shortest = juce::jmin (before.length(), now.length());
    int head = 0;
    while (head < shortest && before[head] == now[head])
        ++head;
    int tail = 0;
    while (tail < shortest - head && before[before.length() - 1 - tail] == now[now.length() - 1 - tail])
        ++tail;
    const int changedEnd = now.length() - tail;
    if (! now.substring (head, changedEnd).containsAnyOf (" \t\n"))
        return;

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
                : wraps ? juce::String ("Red: past the bar of its line. A space after it puts it on a new line, with a key of its own.")
                        : juce::String ("Red: past the bar of its line. Press Enter before it for a line and a key of its own."),
                left.removeFromBottom (18), juce::Justification::bottomLeft, true);
    area.removeFromLeft (24);
    drawGroupRule (g, area.removeFromTop (14).toFloat(), "KEYS");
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

StepsPage::StepsPage (PluginProcessor& p)
    : Page (p),
      lineFlow ("LINE FLOW", FlowMenu::make (true).choices)
{
    earlier.setTooltip ("Starts the chosen syllable a step earlier. The other syllables of the line stay where they are.");
    later.setTooltip ("Starts the chosen syllable a step later. The other syllables of the line stay where they are.");
    shorter.setTooltip ("The chosen syllable sounds a step shorter. The bar under the steps after it shows how long it sounds.");
    longer.setTooltip ("The chosen syllable sounds a step longer, up to the next syllable. For a longer hold, move the next syllable later or give the line more bars.");
    stutter.setTooltip ("Repeats the start of the chosen syllable two, four or eight times: ro-ro-ro-robot.");
    base.setTooltip ("Puts the chosen syllable back on the song's note, the key with the dot.");
    keyboard.setTooltip ("The note of the chosen syllable: a melody over the song's note, which has the dot.");
    reflow.setTooltip ("Lets the flow place the line again. Lit while syllables of the line are moved by hand.");
    lineFlow.setHelp ("A flow for this line only. SONG FLOW: the flow on the panel.");
    lineFlow.setGroups (FlowMenu::make (true).groups);

    earlier.onClick = [this] { moveBy (-1); };
    later.onClick = [this] { moveBy (1); };
    shorter.onClick = [this] { holdBy (-1); };
    longer.onClick = [this] { holdBy (1); };
    stutter.onClick = [this] {
        if (const int s = chosenSyllable(); s >= 0)
            edit (lineEdit::cycleStutter (edits(), s));
    };
    base.onClick = [this] {
        if (const int s = chosenSyllable(); s >= 0)
            edit (lineEdit::shiftNote (edits(), s, 0));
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
    reflow.onClick = [this] { edit (lineEdit::reflow (edits())); };
    lineFlow.onChange = [this] (const juce::String& id) {
        edit (lineEdit::setFlow (edits(), id.isEmpty() ? std::nullopt : std::optional<std::string> (id.toStdString())));
    };
    for (int n = 1; n <= 4; ++n)
    {
        auto* key = barKeys.add (new KeyButton (n == 1 ? juce::String ("1 BAR") : juce::String (n) + " BARS", KeyButton::Style::dark, KeyButton::Lamp::onCap));
        key->setTooltip ("The line over " + juce::String (n) + (n == 1 ? " bar" : " bars") + ", placed by the flow. Lit: the bars the line has now.");
        key->onClick = [this, n] { edit (lineEdit::setBars (edits(), n)); };
        addAndMakeVisible (key);
    }
    for (auto* c : std::initializer_list<juce::Component*> { &earlier, &later, &shorter, &longer, &stutter, &base, &keyboard, &reflow, &lineFlow })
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
    for (auto* c : std::initializer_list<juce::Component*> { &earlier, &later, &shorter, &longer, &stutter, &base, &keyboard })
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

    const int lineBars = t != nullptr ? lineEdit::bars (e, *t) : 0;
    for (int i = 0; i < barKeys.size(); ++i)
        barKeys[i]->setLampOn (lineBars == i + 1);
    reflow.setLampOn (! e.locks.empty());
    lineFlow.setSelected (juce::String (e.flow.value_or ("")));

    const auto& song = processor.song();
    lineText = "LINE " + juce::String (line + 1) + "   KEY " + songState::keyName (static_cast<int> (song[ids::baseKey]) + line);
    repaint();
}

void StepsPage::resized()
{
    constexpr int gap = 10;
    auto area = getLocalBounds();
    area.removeFromTop (22);
    const int column = (area.getWidth() - 32) / 2;
    auto left = area.removeFromLeft (column);
    area.removeFromLeft (32);
    auto right = area;

    /* the syllable: when it starts and how long it sounds, then its stutter and note */
    auto keys = left.removeFromTop (40);
    const int quarter = (column - 3 * gap) / 4;
    for (auto* key : { &earlier, &later, &shorter, &longer })
    {
        key->setBounds (keys.removeFromLeft (quarter));
        keys.removeFromLeft (gap);
    }
    left.removeFromTop (gap);
    auto row = left.removeFromTop (40);
    stutter.setBounds (row.removeFromLeft (2 * quarter + gap));
    row.removeFromLeft (gap);
    base.setBounds (row.removeFromLeft (2 * quarter + gap));
    left.removeFromTop (gap + 4);
    keyboard.setBounds (left.removeFromTop (juce::jmin (78, left.getHeight())));

    /* the line: its bars and its flow */
    auto barRow = right.removeFromTop (40);
    for (auto* key : barKeys)
    {
        key->setBounds (barRow.removeFromLeft (quarter));
        barRow.removeFromLeft (gap);
    }
    right.removeFromTop (gap);
    auto flowRow = right.removeFromTop (58);
    reflow.setBounds (flowRow.removeFromRight (quarter).removeFromTop (40));
    flowRow.removeFromRight (16);
    lineFlow.setBounds (flowRow);
}

void StepsPage::paint (juce::Graphics& g)
{
    auto area = getLocalBounds();
    const int column = (area.getWidth() - 32) / 2;
    auto rules = area.removeFromTop (14).toFloat();
    drawGroupRule (g, rules.removeFromLeft (static_cast<float> (column)), "SYLLABLE", syllableText.isEmpty() ? juce::String ("CLICK ONE ON THE STEP ROW") : syllableText);
    rules.removeFromLeft (32.0f);
    drawGroupRule (g, rules, "LINE", lineText);
}

/* ---------- VOICE ---------- */

namespace
{
    /** Room for the description of a voice or a preset under its selector. */
    constexpr int descriptionHeight = 44;

    /** The banks of voices, in the order of the voices. */
    std::vector<std::pair<juce::String, juce::String>> bankChoices()
    {
        std::vector<std::pair<juce::String, juce::String>> out;
        for (const auto& v : rv::VoiceRegistry::standard()->all())
            if (out.empty() || out.back().first != juce::String (v.engine))
                out.emplace_back (v.engine, v.engine);
        return out;
    }

    std::vector<std::pair<juce::String, juce::String>> voiceChoices()
    {
        std::vector<std::pair<juce::String, juce::String>> out;
        for (const auto& v : rv::VoiceRegistry::standard()->all())
            out.emplace_back (v.id, v.name);
        return out;
    }

    const rv::VoiceInfo* voiceInfo (const juce::String& id)
    {
        for (const auto& v : rv::VoiceRegistry::standard()->all())
            if (juce::String (v.id) == id)
                return &v;
        return nullptr;
    }
}

VoicePage::VoicePage (PluginProcessor& p)
    : Page (p),
      bank ("BANK", bankChoices()),
      voice ("VOICE", voiceChoices()),
      note ("NOTE", [] {
          std::vector<std::pair<juce::String, juce::String>> out { { "-1", "VOICE" } };
          for (int n = 24; n <= 84; ++n)
              out.emplace_back (juce::String (n), songState::keyName (n));
          return out;
      }()),
      feel ("FEEL", [] {
          std::vector<std::pair<juce::String, juce::String>> out;
          for (int f = 0; f <= 40; f += 5)
              out.emplace_back (juce::String (f), juce::String (f) + " %");
          return out;
      }()),
      gate ("GATE", [] {
          std::vector<std::pair<juce::String, juce::String>> out { { "-1", "FLOW" } };
          for (int f = 50; f <= 100; f += 5)
              out.emplace_back (juce::String (f), juce::String (f) + " %");
          return out;
      }())
{
    std::vector<juce::String> groups;
    for (const auto& v : rv::VoiceRegistry::standard()->all())
    {
        groups.emplace_back (v.engine);
        if (juce::String (v.id).startsWith ("espeak/") && ! processor.espeakReady())
            silentBank = v.engine;
    }
    bank.setHelp ("The kind of voice machine: a click on the display lists the banks, and the first voice of the bank is chosen.");
    bank.onChange = [this] (const juce::String& chosen) {
        for (const auto& v : rv::VoiceRegistry::standard()->all())
            if (juce::String (v.engine) == chosen)
            {
                processor.song().setProperty (ids::voice, juce::String (v.id), nullptr);
                return;
            }
    };
    voice.setHelp ("The voice that raps the lyrics. The arrows go through every voice, bank after bank; a click on the display lists them by bank.");
    voice.setGroups (std::move (groups));
    voice.onChange = [this] (const juce::String& id) { processor.song().setProperty (ids::voice, id, nullptr); };
    note.setHelp ("The note the voice raps on. VOICE: the note it was made for.");
    note.onChange = [this] (const juce::String& id) { processor.song().setProperty (ids::note, id.getIntValue(), nullptr); };
    feel.setHelp ("How far each vowel lands after its step, as a share of the consonants before it. 0 %: the vowel on the step.");
    feel.onChange = [this] (const juce::String& id) { processor.song().setProperty (ids::feel, id.getIntValue() / 100.0, nullptr); };
    gate.setHelp ("How long a syllable sounds within its steps. FLOW: what the flow does.");
    gate.onChange = [this] (const juce::String& id) {
        const int value = id.getIntValue();
        processor.song().setProperty (ids::gate, value < 0 ? -1.0 : value / 100.0, nullptr);
    };
    key.setTooltip ("KEY: light the notes of the song's key, and melodies the voice sings by itself, its own note, the chord of BRAZEN HEAD II "
                    "and the ring of TIN CAN and TIGHT DELAY stay in it. Shift-click: the major scale from a note. Alt-click: the minor.");
    key.onChange = [this] (int notes) { processor.song().setProperty (ids::keyNotes, notes, nullptr); };
    for (auto* c : std::initializer_list<juce::Component*> { &bank, &voice, &note, &key, &feel, &gate })
        addAndMakeVisible (c);
    refresh();
}

void VoicePage::refresh()
{
    const auto& song = processor.song();
    const auto id = song[ids::voice].toString();
    voice.setSelected (id);
    if (const auto* info = voiceInfo (id))
    {
        bank.setSelected (info->engine);
        description = info->description;
    }
    note.setSelected (juce::String (static_cast<int> (song[ids::note])));
    feel.setSelected (juce::String (juce::roundToInt (static_cast<double> (song[ids::feel]) * 20.0) * 5));
    const double g = song[ids::gate];
    gate.setSelected (g < 0 ? juce::String ("-1") : juce::String (juce::roundToInt (g * 20.0) * 5));
    key.setKey (song[ids::keyNotes]);
    repaint();
}

void VoicePage::resized()
{
    auto area = getLocalBounds();
    area.removeFromTop (22);
    /* BANK and VOICE as the EFFECT page's columns: BANK one, VOICE the other two */
    auto row = area.removeFromTop (58);
    const int column = (row.getWidth() - 2 * 24) / 3;
    bank.setBounds (row.removeFromLeft (column));
    row.removeFromLeft (24);
    voice.setBounds (row);

    area.removeFromTop (10 + descriptionHeight + 18);
    auto controls = area.removeFromTop (58);
    const int width = (controls.getWidth() - 3 * 24) / 4;
    for (auto* c : std::initializer_list<juce::Component*> { &note, &key, &feel, &gate })
    {
        c->setBounds (controls.removeFromLeft (width));
        controls.removeFromLeft (24);
    }
}

void VoicePage::paint (juce::Graphics& g)
{
    auto area = getLocalBounds();
    drawGroupRule (g, area.removeFromTop (14).toFloat(), "VOICE", juce::String (static_cast<int> (rv::VoiceRegistry::standard()->all().size())) + " VOICES");
    area.removeFromTop (8 + 58 + 10);
    const bool silent = silentBank.isNotEmpty() && bank.selected() == silentBank;
    drawParagraph (g, silent ? juce::String (espeakMissing) : description, area.withTrimmedLeft (voice.getX()).withHeight (descriptionHeight));
}

/* ---------- EFFECT ---------- */

EffectPage::EffectPage (PluginProcessor& p)
    : Page (p),
      robot ("ROBOT", presetChoices (rv::robotPresets::robots())),
      motion ("MOTION", presetChoices (rv::robotPresets::motions())),
      space ("SPACE", presetChoices (rv::robotPresets::spaces())),
      robotMix ("ROBOT MIX", percentages (0, 100, 10)),
      motionDepth ("MOTION DEPTH", percentages (0, 100, 10)),
      spaceMix ("SPACE MIX", percentages (0, 200, 10)),
      spaceTime ("SPACE TIME", percentages (25, 400, 25))
{
    robot.setHelp ("The robot: vocoders, talkboxes, a speech chip and more, on the notes the voice raps on.");
    motion.setHelp ("Movement after the robot: ensembles, filter sweeps, beat repeats, all in bars.");
    space.setHelp ("Room around the voice: delays on the beat and plates.");
    robot.onChange = [this] (const juce::String& id) { processor.song().setProperty (ids::effect, id, nullptr); };
    motion.onChange = [this] (const juce::String& id) { processor.song().setProperty (ids::motion, id, nullptr); };
    space.onChange = [this] (const juce::String& id) { processor.song().setProperty (ids::space, id, nullptr); };
    robotMix.setHelp ("ROBOT MIX, in %: how much of the robot you hear. 100: only the robot. 0: the bare voice, brought to the robot's level.");
    motionDepth.setHelp ("MOTION DEPTH, in %: how much of the movement you hear against the voice before it. 0: no movement.");
    spaceMix.setHelp ("SPACE MIX, in %: how loud the delay or reverb is. 100: as the preset has it. 200: twice that.");
    spaceTime.setHelp ("SPACE TIME, in %: how long the delay or reverb rings. A delay gives more or fewer echoes, still on the beat; a plate a longer or shorter tail.");
    const std::pair<Selector*, juce::Identifier> amounts[] {
        { &robotMix, ids::robotMix }, { &motionDepth, ids::motionDepth }, { &spaceMix, ids::spaceMix }, { &spaceTime, ids::spaceTime }
    };
    for (const auto& [selector, id] : amounts)
        selector->onChange = [this, id] (const juce::String& choice) { processor.song().setProperty (id, choice.getIntValue() / 100.0, nullptr); };
    for (auto* c : std::initializer_list<juce::Component*> { &robot, &motion, &space, &robotMix, &motionDepth, &spaceMix, &spaceTime })
        addAndMakeVisible (c);
    refresh();
}

void EffectPage::refresh()
{
    const auto& song = processor.song();
    robot.setSelected (song[ids::effect].toString());
    motion.setSelected (song[ids::motion].toString());
    space.setSelected (song[ids::space].toString());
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
    auto area = getLocalBounds();
    area.removeFromTop (22);
    const int width = (area.getWidth() - 2 * 24) / 3;
    auto row = area.removeFromTop (58);
    robot.setBounds (row.removeFromLeft (width));
    row.removeFromLeft (24);
    motion.setBounds (row.removeFromLeft (width));
    row.removeFromLeft (24);
    space.setBounds (row.removeFromLeft (width));

    /* under the descriptions, how much of each, in half columns */
    area.removeFromTop (10 + descriptionHeight + 8);
    auto amounts = area.removeFromTop (58);
    const int half = (width - 16) / 2;
    robotMix.setBounds (amounts.getX(), amounts.getY(), half, amounts.getHeight());
    motionDepth.setBounds (amounts.getX() + width + 24, amounts.getY(), half, amounts.getHeight());
    spaceMix.setBounds (amounts.getX() + 2 * (width + 24), amounts.getY(), half, amounts.getHeight());
    spaceTime.setBounds (spaceMix.getRight() + 16, amounts.getY(), half, amounts.getHeight());
}

void EffectPage::paint (juce::Graphics& g)
{
    auto area = getLocalBounds();
    drawGroupRule (g, area.removeFromTop (14).toFloat(), "EFFECT");
    area.removeFromTop (8 + 58 + 10);
    const int width = (area.getWidth() - 2 * 24) / 3;
    const auto& song = processor.song();
    const std::pair<const std::vector<rv::RobotPreset>*, juce::String> columns[] {
        { &rv::robotPresets::robots(), song[ids::effect].toString() },
        { &rv::robotPresets::motions(), song[ids::motion].toString() },
        { &rv::robotPresets::spaces(), song[ids::space].toString() },
    };
    for (const auto& [presets, id] : columns)
    {
        drawParagraph (g, presetDescription (*presets, id), area.removeFromLeft (width).withHeight (descriptionHeight));
        area.removeFromLeft (24);
    }
}

/* ---------- OUT ---------- */

namespace
{
    /** The OUT page's groups, left to right: keys, audio, window. */
    constexpr int keysWidth = 456, audioWidth = 220, groupGap = 32;
}

OutPage::OutPage (PluginProcessor& p)
    : Page (p),
      firstKey ("FIRST KEY", [] {
          std::vector<std::pair<juce::String, juce::String>> out;
          for (int n = 0; n <= 72; n += 12)
              out.emplace_back (juce::String (n), songState::keyName (n));
          return out;
      }()),
      size ("SIZE", [] {
          std::vector<std::pair<juce::String, juce::String>> out;
          for (int width : windowSize::widths)
              out.emplace_back (juce::String (width), juce::String (width * 100 / windowSize::baseWidth) + " %");
          return out;
      }())
{
    firstKey.setHelp ("The key that plays the first line. The keys above it play the lines after it.");
    firstKey.onChange = [this] (const juce::String& id) { processor.song().setProperty (ids::baseKey, id.getIntValue(), nullptr); };
    size.setHelp ("The size of this window. New windows of Robot Vocal open at the size chosen last.");
    size.onChange = [this] (const juce::String& id) {
        rememberedSize.set (id.getIntValue());
        processor.song().setProperty (ids::editorWidth, id.getIntValue(), nullptr);
    };
    dragNames.setTooltip ("Drag this key onto the MIDI track, before Robot Vocal: a MIDI Effect Rack that shows the words of every line on its key in "
                          "Live's piano roll. Drag it again after changing the lyrics.");
    /* the rack is a device of Live: other hosts cannot open it */
    if (! juce::PluginHostType().isAbletonLive())
    {
        dragNames.setEnabled (false);
        dragNames.setTooltip ("Key names are a MIDI Effect Rack for Ableton Live, so this key only works in Live.");
    }
    dragAudio.setTooltip ("Drag this key into an audio track: the song as a WAV loop at this tempo, from the first line's bar line, as the MIDI clip loops it.");
    for (auto* key : { &dragNames, &dragAudio })
    {
        key->addMouseListener (this, false);
        addAndMakeVisible (key);
    }
    addAndMakeVisible (firstKey);
    addAndMakeVisible (size);
    refresh();
}

void OutPage::mouseDown (const juce::MouseEvent& e)
{
    if (e.eventComponent == &dragAudio || e.eventComponent == &dragNames)
        dragStarted = false;
}

void OutPage::mouseDrag (const juce::MouseEvent& e)
{
    if ((e.eventComponent == &dragAudio || e.eventComponent == &dragNames) && ! dragStarted && e.getDistanceFromDragStart() > 6)
    {
        dragStarted = true;
        startDrag (*e.eventComponent);
    }
}

void OutPage::startDrag (juce::Component& key)
{
    const auto title = processor.song()[ids::title].toString();
    const int baseKey = processor.song()[ids::baseKey];
    juce::File file;
    if (&key == &dragNames)
    {
        file = namesRack::writeTemporary (rv::splitIntoLines (processor.song()[ids::lyrics].toString().toStdString()).texts, baseKey, title);
    }
    else
    {
        const auto score = processor.score();
        if (score == nullptr || score->lines.empty())
            return;
        const auto gain = juce::Decibels::decibelsToGain (processor.parameters.getRawParameterValue ("level")->load(), -60.0f);
        const auto latency = juce::roundToInt (PluginProcessor::latencySeconds * score->sampleRate);
        file = audioExport::writeTemporary (*score, baseKey, latency, gain, title);
    }
    if (file != juce::File())
        juce::DragAndDropContainer::performExternalDragDropOfFiles ({ file.getFullPathName() }, false, &key);
}

void OutPage::refresh()
{
    firstKey.setSelected (juce::String (static_cast<int> (processor.song()[ids::baseKey])));
    /* a window sized by its corner shows the nearest size of the list */
    const int width = processor.song()[ids::editorWidth];
    int nearest = windowSize::baseWidth;
    for (int w : windowSize::widths)
        if (std::abs (w - width) < std::abs (nearest - width))
            nearest = w;
    size.setSelected (juce::String (nearest));
    repaint();
}

void OutPage::resized()
{
    auto area = getLocalBounds();
    area.removeFromTop (22);
    auto row = area.removeFromTop (58);
    auto keys = row.removeFromLeft (keysWidth);
    firstKey.setBounds (keys.removeFromLeft (220));
    keys.removeFromLeft (16);
    dragNames.setBounds (keys.removeFromTop (40));
    row.removeFromLeft (groupGap);
    dragAudio.setBounds (row.removeFromLeft (audioWidth).removeFromTop (40));
    row.removeFromLeft (groupGap);
    size.setBounds (row);
}

void OutPage::paint (juce::Graphics& g)
{
    auto area = getLocalBounds();
    auto rules = area.removeFromTop (14).toFloat();
    drawGroupRule (g, rules.removeFromLeft (static_cast<float> (keysWidth)), "KEYS");
    rules.removeFromLeft (static_cast<float> (groupGap));
    drawGroupRule (g, rules.removeFromLeft (static_cast<float> (audioWidth)), "AUDIO");
    rules.removeFromLeft (static_cast<float> (groupGap));
    drawGroupRule (g, rules, "WINDOW");
    g.setFont (legend (11.0f, Weight::semiBold, 0.12f));
    g.setColour (colour::legendDim);
    g.drawText ("FOR LIVE'S PIANO ROLL", dragNames.getBounds().translated (0, 42).withHeight (16), juce::Justification::bottomLeft, false);
    g.drawText ("WAV, THE CLIP'S LOOP", dragAudio.getBounds().translated (0, 42).withHeight (16), juce::Justification::bottomLeft, false);
    area.removeFromTop (8 + 58 + 14);
    const auto first = songState::keyName (processor.song()[ids::baseKey]);
    const juce::String keys = "A note on " + first + " plays the first line, the key above it the second line, and so on. ";
    const juce::String rest = "When the note stops, the line finishes the syllable it is in. Hold a note past its line and the next line of the block follows.\n";
    const juce::String latency = "The plugin tells the host it has 150 ms of latency, so the consonants before a beat can sound before it.";
    if (static_cast<bool> (processor.song()[ids::pickup]))
        drawParagraph (g,
            keys + "A line starts on the first bar line after its note starts: start the note a beat early and a line with a pickup has room for it. "
                   "A note on the bar line plays the line without its pickup.\n"
                + rest
                + "The MIDI clip starts with a bar of silence for the first pickup, then loops the song from the first line's bar line, with that pickup in its last beat.\n"
                + latency,
            area.removeFromTop (130).withTrimmedRight (40), 14.5f);
    else
        drawParagraph (g,
            keys + "A line starts on the first bar line after its note starts.\n" + rest
                + "The MIDI clip has one note per line, from its bar line to the next line's, and loops the whole song.\n" + latency + "\n"
                + "PICKUP, over the four pickup keys, lets a line start a few steps before its bar line, as a rapper does; its note then starts a beat early.",
            area.removeFromTop (130).withTrimmedRight (40), 14.5f);
}
