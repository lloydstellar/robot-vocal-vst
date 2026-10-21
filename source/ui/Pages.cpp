#include "Pages.h"

#include "dsp/Effect.h"
#include "text/TextUtil.h"

using namespace theme;
namespace ids = songState::ids;

namespace
{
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

void KeyList::setPlaying (int line)
{
    if (playing != line)
    {
        playing = line;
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
        drawLamp (g, { 6.0f, static_cast<float> (area.getCentreY()) }, 6.0f, i == playing);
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

WordsPage::WordsPage (PluginProcessor& p, std::function<void (int)> select) : Page (p), onSelectLine (std::move (select))
{
    lyrics.setMultiLine (true, true);
    lyrics.setReturnKeyStartsNewLine (true);
    lyrics.setScrollbarsShown (true);
    lyrics.setFont (body (17.0f, Weight::medium));
    lyrics.setIndents (12, 10);
    lyrics.setTooltip ("The lyrics: one line per line. A blank line ends a block; a held note goes on to the next line of its block.");
    lyrics.addListener (this);
    lyrics.onReturnKey = [] {};
    addAndMakeVisible (lyrics);

    keys.onSelect = [this] (int line) {
        setSelected (line);
        if (onSelectLine)
            onSelectLine (line);
    };
    keys.setTooltip ("The key that plays each line. Click a line to see its steps.");
    viewport.setViewedComponent (&keys, false);
    viewport.setScrollBarsShown (true, false);
    addAndMakeVisible (viewport);

    lyrics.setText (processor.song()[ids::lyrics].toString(), false);
    refresh();
}

void WordsPage::refresh()
{
    const auto text = processor.song()[ids::lyrics].toString();
    if (lyrics.getText() != text)
        lyrics.setText (text, false);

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
        if (i + 1 < static_cast<int> (split.texts.size()) && split.blocks[static_cast<std::size_t> (i + 1)] != split.blocks[static_cast<std::size_t> (i)])
            row.info += "  END";
        rows.push_back (row);
    }
    keys.setRows (std::move (rows));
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
    processor.song().setProperty (ids::lyrics, lyrics.getText(), nullptr);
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
    g.drawText ("A blank line ends a block. Type a word in brackets to set its syllables and stress: [ro-BOT].",
        left.removeFromBottom (18), juce::Justification::bottomLeft, true);
    area.removeFromLeft (24);
    drawGroupRule (g, area.removeFromTop (14).toFloat(), "KEYS");
}

/* ---------- VOICE ---------- */

VoicePage::VoicePage (PluginProcessor& p)
    : Page (p),
      note ("NOTE", [] {
          std::vector<std::pair<juce::String, juce::String>> out { { "-1", "VOICE" } };
          for (int n = 36; n <= 72; ++n)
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
    for (const auto& v : rv::VoiceRegistry::standard()->all())
    {
        const juce::String bank (v.engine);
        auto* key = voiceKeys.add (new KeyButton (v.name, KeyButton::Style::dark, KeyButton::Lamp::onCap));
        const juce::String id (v.id);
        key->setTextHeight (12.5f);
        key->setTooltip (juce::String (v.description));
        key->onClick = [this, id] { processor.song().setProperty (ids::voice, id, nullptr); };
        addChildComponent (key);
        voiceBanks.add (bank);
        banks.addIfNotAlreadyThere (bank);
    }
    for (const auto& bank : banks)
    {
        int count = 0;
        for (const auto& b : voiceBanks)
            count += b == bank ? 1 : 0;
        auto* key = bankKeys.add (new KeyButton (bank, KeyButton::Style::dark, KeyButton::Lamp::onCap));
        key->setTooltip ("The " + bank + " bank: " + juce::String (count) + (count == 1 ? " voice" : " voices") + ", shown in the keys below.");
        key->onClick = [this, bank] { showBank (bank); };
        addAndMakeVisible (key);
    }
    note.setHelp ("The note the voice raps on. VOICE: the note it was made for.");
    note.onChange = [this] (const juce::String& id) { processor.song().setProperty (ids::note, id.getIntValue(), nullptr); };
    feel.setHelp ("How far each vowel lands after its step, as a share of the consonants before it. 0 %: the vowel on the step.");
    feel.onChange = [this] (const juce::String& id) { processor.song().setProperty (ids::feel, id.getIntValue() / 100.0, nullptr); };
    gate.setHelp ("How long a syllable sounds within its steps. FLOW: what the flow does.");
    gate.onChange = [this] (const juce::String& id) {
        const int value = id.getIntValue();
        processor.song().setProperty (ids::gate, value < 0 ? -1.0 : value / 100.0, nullptr);
    };
    addAndMakeVisible (note);
    addAndMakeVisible (feel);
    addAndMakeVisible (gate);
    refresh();
}

void VoicePage::refresh()
{
    const auto& song = processor.song();
    const auto voice = song[ids::voice].toString();
    const auto& all = rv::VoiceRegistry::standard()->all();
    for (int i = 0; i < voiceKeys.size(); ++i)
    {
        const bool on = juce::String (all[static_cast<std::size_t> (i)].id) == voice;
        voiceKeys[i]->setLampOn (on);
        if (on)
            description = all[static_cast<std::size_t> (i)].description;
        /* a voice chosen elsewhere, on the panel or by the host, brings its bank */
        if (on && voice != shownVoice)
            shownBank = voiceBanks[i];
    }
    shownVoice = voice;
    showBank (shownBank.isEmpty() ? banks[0] : shownBank);
    note.setSelected (juce::String (static_cast<int> (song[ids::note])));
    feel.setSelected (juce::String (juce::roundToInt (static_cast<double> (song[ids::feel]) * 20.0) * 5));
    const double g = song[ids::gate];
    gate.setSelected (g < 0 ? juce::String ("-1") : juce::String (juce::roundToInt (g * 20.0) * 5));
    repaint();
}

void VoicePage::showBank (const juce::String& bank)
{
    shownBank = bank;
    for (int i = 0; i < bankKeys.size(); ++i)
        bankKeys[i]->setLampOn (banks[i] == bank);
    for (int i = 0; i < voiceKeys.size(); ++i)
        voiceKeys[i]->setVisible (voiceBanks[i] == bank);
    resized();
}

void VoicePage::resized()
{
    constexpr int gap = 8;
    auto area = getLocalBounds();
    area.removeFromTop (22);

    auto bankRow = area.removeFromTop (32);
    const int bankWidth = (bankRow.getWidth() - gap * (bankKeys.size() - 1)) / juce::jmax (1, bankKeys.size());
    for (auto* key : bankKeys)
    {
        key->setBounds (bankRow.removeFromLeft (bankWidth));
        bankRow.removeFromLeft (gap);
    }

    /* the shown bank's voices, ten to a row: the largest bank has nineteen */
    area.removeFromTop (12);
    auto grid = area.removeFromTop (78);
    constexpr int perRow = 10;
    const int keyWidth = (grid.getWidth() - gap * (perRow - 1)) / perRow;
    int shown = 0;
    for (auto* key : voiceKeys)
    {
        if (! key->isVisible())
            continue;
        const int row = shown / perRow;
        const int col = shown % perRow;
        key->setBounds (grid.getX() + col * (keyWidth + gap), grid.getY() + row * 42, keyWidth, 36);
        ++shown;
    }
    area.removeFromTop (32);
    auto controls = area.removeFromTop (58);
    const int width = (controls.getWidth() - 2 * 24) / 3;
    note.setBounds (controls.removeFromLeft (width));
    controls.removeFromLeft (24);
    feel.setBounds (controls.removeFromLeft (width));
    controls.removeFromLeft (24);
    gate.setBounds (controls.removeFromLeft (width));
}

void VoicePage::paint (juce::Graphics& g)
{
    auto area = getLocalBounds();
    drawGroupRule (g, area.removeFromTop (14).toFloat(), "VOICE", juce::String (static_cast<int> (rv::VoiceRegistry::standard()->all().size())) + " VOICES");
    area.removeFromTop (8 + 32 + 12 + 78 + 4);
    g.setFont (body (14.0f, Weight::medium));
    g.setColour (colour::legendDim);
    g.drawText (description, area.removeFromTop (22), juce::Justification::centredLeft, true);
}

/* ---------- EFFECT ---------- */

EffectPage::EffectPage (PluginProcessor& p)
    : Page (p),
      robot ("ROBOT", presetChoices (rv::robotPresets::robots())),
      motion ("MOTION", presetChoices (rv::robotPresets::motions())),
      space ("SPACE", presetChoices (rv::robotPresets::spaces()))
{
    robot.setHelp ("The robot: vocoders, talkboxes, a speech chip and more, on the notes the voice raps on.");
    motion.setHelp ("Movement after the robot: ensembles, filter sweeps, beat repeats, all in bars.");
    space.setHelp ("Room around the voice: delays on the beat and plates.");
    robot.onChange = [this] (const juce::String& id) { processor.song().setProperty (ids::effect, id, nullptr); };
    motion.onChange = [this] (const juce::String& id) { processor.song().setProperty (ids::motion, id, nullptr); };
    space.onChange = [this] (const juce::String& id) { processor.song().setProperty (ids::space, id, nullptr); };
    addAndMakeVisible (robot);
    addAndMakeVisible (motion);
    addAndMakeVisible (space);
    refresh();
}

void EffectPage::refresh()
{
    robot.setSelected (processor.song()[ids::effect].toString());
    motion.setSelected (processor.song()[ids::motion].toString());
    space.setSelected (processor.song()[ids::space].toString());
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
        drawParagraph (g, presetDescription (*presets, id), area.removeFromLeft (width).withHeight (60));
        area.removeFromLeft (24);
    }
}

/* ---------- OUT ---------- */

OutPage::OutPage (PluginProcessor& p)
    : Page (p),
      firstKey ("FIRST KEY", [] {
          std::vector<std::pair<juce::String, juce::String>> out;
          for (int n = 0; n <= 72; n += 12)
              out.emplace_back (juce::String (n), songState::keyName (n));
          return out;
      }()),
      windowSize ("WINDOW", [] {
          std::vector<std::pair<juce::String, juce::String>> out;
          for (int percent : { 75, 90, 100, 110, 125, 150, 175, 200 })
              out.emplace_back (juce::String (percent * 10), juce::String (percent) + " %");
          return out;
      }())
{
    firstKey.setHelp ("The key that plays the first line. The keys above it play the lines after it.");
    firstKey.onChange = [this] (const juce::String& id) { processor.song().setProperty (ids::baseKey, id.getIntValue(), nullptr); };
    windowSize.setHelp ("The size of this window.");
    windowSize.onChange = [this] (const juce::String& id) { processor.song().setProperty (ids::editorWidth, id.getIntValue(), nullptr); };
    addAndMakeVisible (firstKey);
    addAndMakeVisible (windowSize);
    refresh();
}

void OutPage::refresh()
{
    firstKey.setSelected (juce::String (static_cast<int> (processor.song()[ids::baseKey])));
    const int width = processor.song()[ids::editorWidth];
    windowSize.setSelected (juce::String (juce::roundToInt (width / 100.0) * 100));
    repaint();
}

void OutPage::resized()
{
    auto area = getLocalBounds();
    area.removeFromTop (22);
    auto row = area.removeFromTop (58);
    firstKey.setBounds (row.removeFromLeft (220));
    row.removeFromLeft (24);
    windowSize.setBounds (row.removeFromLeft (220));
}

void OutPage::paint (juce::Graphics& g)
{
    auto area = getLocalBounds();
    drawGroupRule (g, area.removeFromTop (14).toFloat(), "NOTES AND LINES");
    area.removeFromTop (8 + 58 + 14);
    const auto first = songState::keyName (processor.song()[ids::baseKey]);
    drawParagraph (g,
        "A note on " + first + " plays the first line, the key above it the second line, and so on. "
        "A line starts on the first bar line after its note starts: start the note a beat early and a line with a pickup has room for it. "
        "A note on the bar line plays the line without its pickup.\n"
        "When the note stops, the line finishes the syllable it is in. Hold a note past its line and the next line of the block follows.\n"
        "The plugin tells the host it has 150 ms of latency, so the consonants before a beat can sound before it.",
        area.removeFromTop (130).withTrimmedRight (40), 14.5f);
}
