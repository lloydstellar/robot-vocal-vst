#include "PluginEditor.h"

#include "engine/LiveClip.h"

using namespace theme;
namespace ids = songState::ids;

/* ---------- PanelView ---------- */

PanelView::PanelView (PluginProcessor& p)
    : processor (p),
      words (p, [this] (int line) { selectLine (line); }),
      stepsPage (p),
      flowPage (p),
      voicePage (p),
      effectPage (p),
      outPage (p)
{
    setLookAndFeel (&lookAndFeel);
    setOpaque (true);

    for (auto* c : std::initializer_list<juce::Component*> { &plate, &lineDisplay, &bpmDisplay, &lineLegend, &bpmLegend, &dragMidi, &preview, &steps, &rowBack, &rowNext, &pickup, &follow, &wordsKey, &stepsKey, &flowKey, &voiceKey, &effectKey, &outKey, &site })
        addAndMakeVisible (c);
    for (auto* child : std::initializer_list<juce::Component*> { &words, &stepsPage, &flowPage, &voicePage, &effectPage, &outPage, &updateNotice })
        addChildComponent (child);

    bpmDisplay.setText ("120.0");
    site.setTooltip ("Robot Vocal is made by Lloyd Stellar. Opens lloydstellar.nl in the browser.");
    plate.setTooltip ("Robot Vocal " VERSION " by Lloyd Stellar. Click to turn the daily check for a newer version on or off.");
    plate.onClick = [this] { showPlateMenu(); };
    dragMidi.addMouseListener (this, false);
    preview.setTooltip ("Plays the song as the MIDI clip would, at Live's tempo and round and round, so a flow can be heard at once. While Live stands still.");
    preview.onClick = [this] { processor.setPreview (! processor.previewing()); };
    dragMidi.onClick = [this] {
        if (! dragStarted)
        {
            help = "Drag the key itself into the arrangement or a clip slot of a MIDI track.";
            repaint (getLocalBounds().removeFromBottom (36));
        }
    };

    wordsKey.setTooltip ("The lyrics and the MIDI key of every line.");
    stepsKey.setTooltip ("The syllable chosen on the step row: move it, make it longer or shorter, stutter it, give it a note.");
    flowKey.setTooltip ("The flow: where the syllables of every line fall on the steps, how laid back and how long they are, and a flow for one line.");
    voiceKey.setTooltip ("The voice that raps, the note it raps on and the key of the song.");
    effectKey.setTooltip ("The robot effect, movement and room.");
    outKey.setTooltip ("The first key, its names in Live's piano roll, the song as audio, and how notes start and stop lines.");
    wordsKey.onClick = [this] { showPage (PageId::words); };
    stepsKey.onClick = [this] { showPage (PageId::steps); };
    flowKey.onClick = [this] { showPage (PageId::flow); };
    voiceKey.onClick = [this] { showPage (PageId::voice); };
    effectKey.onClick = [this] { showPage (PageId::effect); };
    outKey.onClick = [this] { showPage (PageId::out); };

    steps.setTooltip ("Click a syllable to change it on the STEPS page. Drag it to another step, drag its right edge to make it sound longer, "
                      "or turn the mouse wheel over it to change its note. A line of more bars shows them all small above the steps: click one to see it.");
    steps.onStep = [this] (int step, bool inPickup) { stepClicked (step, inPickup); };
    steps.onBar = [this] (int bar) {
        stoppedBar = bar;
        shownLine = -2;
    };
    rowBack.setTooltip ("The line before on the step row, or the bar before in a line of more bars. While the song plays with FOLLOW on, a click switches FOLLOW off.");
    rowNext.setTooltip ("The next line on the step row, or the next bar in a line of more bars. While the song plays with FOLLOW on, a click switches FOLLOW off.");
    rowBack.onClick = [this] { pageRow (-1); };
    rowNext.onClick = [this] { pageRow (1); };
    steps.moveRoom = [this] (int key) {
        editRowLine();
        const auto [lowest, highest] = stepsPage.roomOf (slotOfKey (key));
        return std::pair { keyOfSlot (lowest), keyOfSlot (highest) };
    };
    steps.reach = [this] (int key) {
        editRowLine();
        return keyOfSlot (stepsPage.reachOf (slotOfKey (key)));
    };
    steps.onMove = [this] (int from, int to) {
        editRowLine();
        stepsPage.moveSyllable (slotOfKey (from), slotOfKey (to));
        showPage (PageId::steps);
    };
    steps.onStretch = [this] (int key, int lastKey) {
        editRowLine();
        stepsPage.holdTo (slotOfKey (key), slotOfKey (lastKey));
        showPage (PageId::steps);
    };
    steps.onTurn = [this] (int key, int semitones) {
        editRowLine();
        stepsPage.turnNote (slotOfKey (key), semitones);
        showPage (PageId::steps);
    };
    pickup.setTooltip ("PICKUP: a line may start a few steps before its bar line, as a rapper does, and its note in the MIDI clip a beat early. "
                       "Off: every line and every note starts on its bar line.");
    pickup.setToggleState (processor.song()[ids::pickup], juce::dontSendNotification);
    pickup.onClick = [this] { processor.song().setProperty (ids::pickup, pickup.getToggleState(), nullptr); };
    follow.setTooltip ("FOLLOW: while the song plays, the step row follows the line and bar that play. Off: it stays on the line you edit.");
    follow.setToggleState (processor.song()[ids::follow], juce::dontSendNotification);
    follow.onClick = [this] { processor.song().setProperty (ids::follow, follow.getToggleState(), nullptr); };
    words.onMessage = [this] (const juce::String& message) {
        help = message;
        repaint (getLocalBounds().removeFromBottom (36));
    };
    stepsPage.onChooseSlot = [this] (int slot) {
        chosenSlot = slot;
        shownLine = -2;
    };

    processor.song().addListener (this);
    refreshAll();
    showPage (PageId::words);
    startTimerHz (30);
    startUpdateCheck();
}

PanelView::~PanelView()
{
    processor.song().removeListener (this);
    setLookAndFeel (nullptr);
}

void PanelView::startUpdateCheck()
{
    updates = std::make_unique<lloydstellar::UpdateCheck> ("robot-vocal", VERSION);
    if (processor.wrapperType != juce::AudioProcessor::wrapperType_Undefined)
        updates->start ([this] (const juce::String& version) { showUpdate (version); });
}

void PanelView::showPlateMenu()
{
    const bool checking = lloydstellar::UpdateCheck::isEnabled();
    juce::PopupMenu menu;
    menu.setLookAndFeel (&lookAndFeel);
    menu.addItem (2, "ROBOT VOCAL " VERSION, false);
    menu.addItem (1, "CHECK FOR UPDATES", true, checking);
    menu.showMenuAsync (juce::PopupMenu::Options().withTargetScreenArea (plate.getScreenBounds()),
                        [safe = juce::Component::SafePointer<PanelView> (this), checking] (int result) {
                            if (result != 1 || safe == nullptr)
                                return;
                            /* turned on, it asks at once; turned off, the notice goes */
                            lloydstellar::UpdateCheck::setEnabled (! checking);
                            safe->showUpdate ({});
                            safe->startUpdateCheck();
                        });
}

void PanelView::showUpdate (const juce::String& version)
{
    updateNotice.setVisible (version.isNotEmpty());
    if (version.isEmpty())
        return;
    updateNotice.setLink ("NEW VERSION " + version + " AVAILABLE (YOU HAVE " VERSION "). GET IT AT LLOYDSTELLAR.NL", updates->downloadPage());
    updateNotice.setTooltip ("Robot Vocal " + version + " is out. You have " VERSION ". Opens its page on lloydstellar.nl, where you download it. Updates are free.");
    placeUpdateNotice();
}

void PanelView::placeUpdateNotice()
{
    const auto room = plate.getBounds().withLeft (plate.getRight() + 28).withRight (bpmLegend.getX() - 16);
    updateNotice.setBounds (room.withWidth (juce::jmin (room.getWidth(), updateNotice.idealWidth())));
}

void PanelView::showPage (PageId id)
{
    page = id;
    words.setVisible (id == PageId::words);
    stepsPage.setVisible (id == PageId::steps);
    flowPage.setVisible (id == PageId::flow);
    voicePage.setVisible (id == PageId::voice);
    effectPage.setVisible (id == PageId::effect);
    outPage.setVisible (id == PageId::out);
    wordsKey.setToggleState (id == PageId::words, juce::dontSendNotification);
    stepsKey.setToggleState (id == PageId::steps, juce::dontSendNotification);
    flowKey.setToggleState (id == PageId::flow, juce::dontSendNotification);
    voiceKey.setToggleState (id == PageId::voice, juce::dontSendNotification);
    effectKey.setToggleState (id == PageId::effect, juce::dontSendNotification);
    outKey.setToggleState (id == PageId::out, juce::dontSendNotification);
}

void PanelView::selectLine (int line)
{
    if (line != selectedLine)
    {
        chosenSlot = StepsPage::noSlot;
        stoppedBar = 0;
        shownLine = -2;
    }
    selectedLine = line;
    words.setSelected (line);
    stepsPage.setChoice (selectedLine, chosenSlot);
    flowPage.setLine (selectedLine);
}

int PanelView::slotOfKey (int key) const { return rowBar * rowSlots + key - 4; }

int PanelView::keyOfSlot (int slot) const { return juce::jlimit (0, 3 + rowSlots, slot - rowBar * rowSlots + 4); }

void PanelView::editRowLine()
{
    if (rowLine != selectedLine)
        selectLine (rowLine);
    stepsPage.setChoice (selectedLine, chosenSlot);
}

void PanelView::stepClicked (int step, bool inPickup)
{
    /* while the song plays the row shows the line that plays */
    editRowLine();
    const int slot = (inPickup ? rowBar - 1 : rowBar) * rowSlots + step;
    stepsPage.stepClicked (slot);
    showPage (PageId::steps);
}

juce::String PanelView::dragHelp() const
{
    if (clipOutdated)
        return outdatedHelp();
    if (! static_cast<bool> (processor.song()[ids::pickup]))
        return inLive ? "Drag this key into Live: a clip with one note per line, each from its bar line to the next line's, as a loop of the song."
                      : "Drag this key into the arrangement: a MIDI file with one note per line, each from its bar line to the next line's. Loop it whole.";
    return inLive ? "Drag this key into Live: a clip with one note per line. A bar of silence with the first pickup, then the song as a loop from the first line's bar line."
                  : "Drag this key into the arrangement: a MIDI file with one note per line. A bar of silence with the first pickup, then the song: loop it from its second bar.";
}

void PanelView::refreshAll()
{
    const auto& song = processor.song();
    pickup.setToggleState (song[ids::pickup], juce::dontSendNotification);
    dragMidi.setTooltip (dragHelp());
    words.refresh();
    stepsPage.setChoice (selectedLine, chosenSlot);
    flowPage.refresh();
    voicePage.refresh();
    effectPage.refresh();
    outPage.refresh();
    shownLine = -2;
}

void PanelView::valueTreePropertyChanged (juce::ValueTree&, const juce::Identifier& property)
{
    if (property == ids::editorWidth)
    {
        outPage.refresh();
        return;
    }
    if (property == ids::draggedClip)
        return;
    if (property == ids::follow)
    {
        follow.setToggleState (processor.song()[ids::follow], juce::dontSendNotification);
        shownLine = -2;
        return;
    }
    if (property == ids::lyrics)
    {
        words.refresh();
        shownLine = -2;
        return;
    }
    refreshAll();
}

void PanelView::placeSwitches()
{
    /* at the right end of the label rows: PICKUP over the four pickup keys, FOLLOW over the bar */
    const int followWidth = follow.idealWidth();
    follow.setBounds (steps.getRight() - 3 - followWidth, steps.getY() - 1, followWidth, 18);
    const int pickupRight = steps.getX() + juce::roundToInt (steps.keyArea (3).getRight());
    const int pickupWidth = pickup.idealWidth();
    pickup.setBounds (pickupRight - 3 - pickupWidth, steps.getY() - 1, pickupWidth, 18);
    /* the paging keys at the start of the bar's label row, the line's name after them */
    const int barLeft = steps.getX() + juce::roundToInt (steps.keyArea (4).getX());
    rowBack.setBounds (barLeft, steps.getY() - 3, 30, 21);
    rowNext.setBounds (rowBack.getRight() + 4, rowBack.getY(), 30, 21);
    steps.setLabelRoom (pickupRight - pickup.getX() + 7, rowNext.getRight() + 10 - barLeft, steps.getRight() - follow.getX() + 7);
}

void PanelView::pageRow (int direction)
{
    const auto score = processor.score();
    if (score == nullptr || score->lines.empty())
        return;
    const int lines = static_cast<int> (score->lines.size());
    const auto barsOf = [&score] (int l) { return juce::jmax (1, score->lines[static_cast<std::size_t> (l)].withPickup->bars); };
    int line = juce::jlimit (0, lines - 1, rowLine);
    int bar = juce::jlimit (0, barsOf (line) - 1, rowBar) + direction;
    if (bar < 0)
    {
        if (--line < 0)
            return;
        bar = barsOf (line) - 1;
    }
    else if (bar >= barsOf (line))
    {
        if (++line >= lines)
            return;
        bar = 0;
    }
    /* while the song plays the row follows it: paging takes the row over */
    if (follow.getToggleState() && processor.now().line >= 0)
        processor.song().setProperty (ids::follow, false, nullptr);
    selectLine (line);
    stoppedBar = bar;
    shownLine = -2;
}

void PanelView::refreshSteps (int line, int bar, bool onBar)
{
    std::vector<StepCell> pickupCells (4), cells;
    const int lines = shownScore != nullptr ? static_cast<int> (shownScore->lines.size()) : 0;
    juce::String label = "LINE " + juce::String (line + 1) + (lines > 0 ? " OF " + juce::String (lines) : juce::String());
    /* over the pickup keys the PICKUP switch is their title; a later bar names the bar before it */
    const juce::String pickupLabel = bar == 0 ? juce::String() : "BAR " + juce::String (bar);
    const rv::LineTake* take = nullptr;
    if (shownScore != nullptr)
        if (const auto* l = shownScore->line (line))
            take = onBar ? l->onBar.get() : l->withPickup.get();
    const int slots = take != nullptr ? take->slotsPerBar : 16;
    cells.resize (static_cast<std::size_t> (slots));
    if (take != nullptr)
    {
        const auto notes = songState::lineEdits (processor.song(), line).notes;
        if (take->bars > 1)
            label += "   BAR " + juce::String (bar + 1) + " OF " + juce::String (take->bars);
        for (const auto& s : take->syllables)
        {
            const int b = rv::floorDiv (s.slot, slots);
            const int step = rv::floorMod (s.slot, slots);
            StepCell* cell = nullptr;
            if (b == bar)
                cell = &cells[static_cast<std::size_t> (step)];
            else if (b == bar - 1 && step >= slots - 4)
                cell = &pickupCells[static_cast<std::size_t> (step - (slots - 4))];
            if (cell != nullptr)
            {
                cell->syllable = juce::String (s.text);
                cell->stressed = s.stressed;
                if (const auto note = notes.find (s.syllable); note != notes.end() && note->second != 0)
                    cell->note = songState::keyName (stepsPage.baseNote() + note->second);
            }
        }
        /* a step shows a hold bar when the syllable before it still sounds for most of the step, as rendered */
        const double slotFrames = 60.0 / shownScore->bpm * shownScore->sampleRate * 4.0 / slots;
        for (int step = 0; step < slots; ++step)
        {
            const int slot = bar * slots + step;
            auto& cell = cells[static_cast<std::size_t> (step)];
            if (cell.syllable.isNotEmpty())
                continue;
            for (const auto& s : take->syllables)
                if (slot > s.slot && static_cast<double> (s.end) - slot * slotFrames >= 0.75 * slotFrames)
                    cell.hold = true;
        }
    }
    /* a longer line, every bar of it small over the row: a mark where a syllable starts, a line where one holds */
    std::vector<std::vector<StepCell>> map;
    if (take != nullptr && take->bars > 1)
    {
        const double slotFrames = 60.0 / shownScore->bpm * shownScore->sampleRate * 4.0 / slots;
        map.assign (static_cast<std::size_t> (take->bars), std::vector<StepCell> (static_cast<std::size_t> (slots)));
        for (const auto& s : take->syllables)
        {
            if (s.slot < 0 || s.slot >= take->bars * slots)
                continue;
            auto& cell = map[static_cast<std::size_t> (s.slot / slots)][static_cast<std::size_t> (s.slot % slots)];
            cell.syllable = juce::String (s.text);
            cell.stressed = s.stressed;
        }
        for (int slot = 0; slot < take->bars * slots; ++slot)
        {
            auto& cell = map[static_cast<std::size_t> (slot / slots)][static_cast<std::size_t> (slot % slots)];
            for (const auto& s : take->syllables)
                if (cell.syllable.isEmpty() && slot > s.slot && static_cast<double> (s.end) - slot * slotFrames >= 0.75 * slotFrames)
                    cell.hold = true;
        }
    }
    steps.setSteps (std::move (pickupCells), std::move (cells), pickupLabel, label);
    /* a flow of twelve steps a bar has wider keys */
    placeSwitches();
    rowBack.setEnabled (line > 0 || bar > 0);
    rowNext.setEnabled (line + 1 < lines || (take != nullptr && bar + 1 < take->bars));
    steps.setBarMap (std::move (map), bar);
    steps.setPickupOff (bar == 0 && ! static_cast<bool> (processor.song()[ids::pickup]));

    rowLine = line;
    rowBar = bar;
    rowSlots = slots;
    /* the ring around the chosen syllable's step */
    int chosenStep = -1;
    bool chosenInPickup = false;
    if (line == selectedLine && chosenSlot != StepsPage::noSlot)
    {
        const int b = rv::floorDiv (chosenSlot, slots);
        const int step = rv::floorMod (chosenSlot, slots);
        if (b == bar)
            chosenStep = step;
        else if (b == bar - 1 && step >= slots - 4)
        {
            chosenStep = step;
            chosenInPickup = true;
        }
    }
    steps.setChosen (chosenStep, chosenInPickup);
}

void PanelView::timerCallback()
{
    const auto host = processor.host();
    const auto now = processor.now();
    const auto score = processor.score();

    bpmDisplay.setText (juce::String (host.bpm, 1));
    preview.setEnabled (! host.playing);
    preview.setLampOn (processor.previewing());

    /* a clip dragged before the lines changed: the drag key asks for it again, its lamp blinking, and the help line says why */
    const auto dragged = processor.song()[ids::draggedClip].toString();
    const bool outdated = score != nullptr && dragged.isNotEmpty() && dragged != liveClip::signature (*score, processor.song()[ids::baseKey]);
    if (outdated != clipOutdated)
    {
        clipOutdated = outdated;
        dragMidi.setButtonText (outdated ? "DRAG AGAIN" : "DRAG MIDI CLIP");
        dragMidi.setTooltip (dragHelp());
        if (outdated)
            help = outdatedHelp();
        repaint (clipNoticeArea());
        repaint (getLocalBounds().removeFromBottom (36));
    }
    dragMidi.setLampOn (clipOutdated && (juce::Time::getMillisecondCounter() / 400) % 2 == 0);
    if (processor.rendering() != busy)
    {
        busy = processor.rendering();
        repaint (getLocalBounds().removeFromTop (54));
    }

    const bool playing = now.line >= 0;
    /* the step row follows what plays, or with FOLLOW off stays on the line being edited */
    const bool following = playing && follow.getToggleState();
    const int line = following ? now.line : selectedLine;
    const auto slotsOf = [&score] (int l) {
        const auto* scoreLine = score != nullptr ? score->line (l) : nullptr;
        return scoreLine != nullptr ? scoreLine->withPickup->slotsPerBar : 16;
    };
    const int slots = slotsOf (line);
    int bar = 0;
    if (following)
        bar = juce::jmax (0, rv::floorDiv (now.slot, slots));
    else if (score != nullptr)
        if (const auto* l = score->line (line))
            bar = juce::jlimit (0, juce::jmax (0, l->withPickup->bars - 1), stoppedBar);
    const bool onBar = following && now.onBar;
    if (line != shownLine || bar != shownBar || score != shownScore || onBar != shownOnBar)
    {
        /* the KEYS list shows the bars and pickups of the newest score: a render lands after the change that asked for it */
        if (score != shownScore)
            words.refresh();
        shownLine = line;
        shownBar = bar;
        shownScore = score;
        shownOnBar = onBar;
        refreshSteps (line, bar, onBar);
        stepsPage.setChoice (selectedLine, chosenSlot);
        juce::String text, legendText = "LINE";
        if (score != nullptr)
            if (const auto* l = score->line (line))
            {
                text = juce::String (l->text);
                legendText = "LINE " + juce::String (line + 1) + "   KEY " + songState::keyName (static_cast<int> (processor.song()[ids::baseKey]) + line);
                if (l->withPickup->pickupSlots > 0)
                    legendText += "   PICKUP " + juce::String (l->withPickup->pickupSlots) + (l->withPickup->pickupSlots == 1 ? " STEP" : " STEPS");
            }
        lineDisplay.setText (text);
        lineLegend.setText (legendText);
    }
    if (playing)
    {
        /* the lamp of the step that plays, when the row shows it */
        const int playSlots = slotsOf (now.line);
        const int playBar = rv::floorDiv (now.slot, playSlots);
        const int step = rv::floorMod (now.slot, playSlots);
        if (now.line == line && playBar == bar)
            steps.setLamp (step, false);
        else if (now.line == line && playBar == bar - 1 && step >= slots - 4)
            steps.setLamp (step, true);
        else
            steps.setLamp (-1, false);
    }
    else
        steps.setLamp (-1, false);
    /* a line waits for its bar line the way a clip in Live waits for its start: its lamp blinks */
    words.setPlaying (now.line, now.waiting, (juce::Time::getMillisecondCounter() / 250) % 2 == 0);

    words.tick();
    /* the help of what the mouse points at; a message stays until the mouse moves on, and after a while on nothing, the next step */
    const auto underMouse = helpUnderMouse();
    const auto ms = juce::Time::getMillisecondCounter();
    auto shown = help;
    if (underMouse != pointedAt)
    {
        pointedAt = underMouse;
        if (underMouse.isNotEmpty())
            shown = underMouse;
    }
    if (underMouse.isNotEmpty())
        pointedLast = ms;
    else if (ms - pointedLast >= nextStepDelayMs)
        shown = nextStep();
    if (shown != help)
    {
        help = shown;
        repaint (getLocalBounds().removeFromBottom (36));
    }
}

juce::String PanelView::nextStep() const
{
    if (processor.song()[ids::draggedClip].toString().isEmpty())
        return inLive ? "To start: drag DRAG MIDI CLIP onto this track and press play. Type your own lines on the WORDS page."
                      : "To start: drag DRAG MIDI CLIP onto this track in the arrangement and press play. Type your own lines on the WORDS page.";
    if (clipOutdated)
        return outdatedHelp();
    return "Point at any key and this line says what it does. Click a syllable on the step row to change it.";
}

juce::Rectangle<int> PanelView::clipNoticeArea() const
{
    return { dragMidi.getX(), dragMidi.getBottom() + 2, preview.getRight() - dragMidi.getX(), 18 };
}

juce::String PanelView::outdatedHelp() const
{
    return inLive ? "The lines changed since the clip was dragged, and the old clip in Live still plays the old ones. Drag DRAG AGAIN onto the track, in place of the old clip."
                  : "The lines changed since the clip was dragged, and the old clip still plays the old ones. Drag DRAG AGAIN onto the track, in place of the old clip.";
}

juce::String PanelView::helpUnderMouse() const
{
    auto* c = juce::Desktop::getInstance().getMainMouseSource().getComponentUnderMouse();
    while (c != nullptr && c != this)
    {
        if (auto* tip = dynamic_cast<juce::TooltipClient*> (c))
        {
            const auto text = tip->getTooltip();
            if (text.isNotEmpty())
                return text;
        }
        c = c->getParentComponent();
    }
    return {};
}

void PanelView::mouseDown (const juce::MouseEvent& e)
{
    if (e.eventComponent == &dragMidi)
        dragStarted = false;
}

void PanelView::mouseDrag (const juce::MouseEvent& e)
{
    if (e.eventComponent == &dragMidi && ! dragStarted && e.getDistanceFromDragStart() > 6)
    {
        dragStarted = true;
        startMidiDrag();
    }
}

void PanelView::startMidiDrag()
{
    const auto score = processor.score();
    if (score == nullptr || score->lines.empty())
    {
        help = "The lyrics are still being rendered.";
        repaint();
        return;
    }
    const auto format = inLive ? liveClip::Format::live : liveClip::Format::midi;
    const auto file = liveClip::writeTemporary (*score, processor.song()[ids::baseKey], processor.song()[ids::title].toString(), format);
    if (file == juce::File())
        return;
    processor.song().setProperty (ids::draggedClip, liveClip::signature (*score, processor.song()[ids::baseKey]), nullptr);
    juce::DragAndDropContainer::performExternalDragDropOfFiles ({ file.getFullPathName() }, false, &dragMidi);
}

void PanelView::paint (juce::Graphics& g)
{
    g.fillAll (colour::panel);
    auto area = getLocalBounds().reduced (24, 0);

    /* the maker's plate and the render lamp; the tempo sits between them */
    auto header = area.removeFromTop (44).withTrimmedTop (14);
    g.setFont (legend (11.0f, Weight::semiBold, 0.12f));
    g.setColour (colour::legendDim);
    g.drawText ("BUSY", header.removeFromRight (34), juce::Justification::centredRight, false);
    drawLamp (g, { static_cast<float> (header.getRight()) - 8.0f, static_cast<float> (header.getCentreY()) }, 7.0f, busy);

    /* under the drag key, when the clip in the host no longer matches the lines */
    if (clipOutdated)
    {
        g.setFont (legend (12.5f, Weight::bold, 0.1f));
        g.setColour (colour::legend);
        g.drawText ("THE MIDI CLIP IS OUT OF DATE", clipNoticeArea(), juce::Justification::centredLeft, false);
    }

    /* the pages' frame: its top line runs on from the open tab */
    g.setColour (colour::panelHigh);
    g.fillRoundedRectangle (pageFrame.toFloat(), 4.0f);
    g.setColour (colour::rule);
    g.drawRoundedRectangle (pageFrame.toFloat().reduced (0.5f), 4.0f, 1.0f);

    /* the help line, with the maker's address at its right */
    auto bottom = getLocalBounds().reduced (24, 0).removeFromBottom (36);
    g.setColour (colour::rule);
    g.fillRect (bottom.getX(), bottom.getY(), bottom.getWidth(), 1);
    g.setFont (body (13.5f, clipOutdated && help == outdatedHelp() ? Weight::semiBold : Weight::medium));
    g.setColour (clipOutdated && help == outdatedHelp() ? colour::legend : colour::legendDim);
    g.drawText (help, bottom.withTrimmedTop (4).withTrimmedRight (site.getWidth() + 24), juce::Justification::centredLeft, true);
}

void PanelView::resized()
{
    auto area = getLocalBounds().reduced (24, 0);

    /* the tempo in the maker's plate, level with its name and left of the render lamp */
    auto header = area.removeFromTop (54).withTrimmedTop (14).withHeight (30).withTrimmedRight (34 + 28);
    plate.setBounds (header.withWidth (plate.idealWidth()));
    bpmDisplay.setBounds (header.removeFromRight (88));
    bpmLegend.setBounds (header.removeFromRight (48).withTrimmedRight (8));
    placeUpdateNotice();

    /* the main action and the preview, then the line that sounds; the step row's lamps show the step that plays */
    auto top = area.removeFromTop (44);
    dragMidi.setBounds (top.removeFromLeft (176));
    top.removeFromLeft (10);
    preview.setBounds (top.removeFromLeft (112));
    top.removeFromLeft (16);
    lineDisplay.setBounds (top);
    const auto cellWidth = juce::GlyphArrangement::getStringWidth (seg14 (17.0f), "~~~~~~~~~~") / 10.0f;
    lineDisplay.setCells (juce::jmax (1, static_cast<int> ((static_cast<float> (top.getWidth()) - 20.0f) / cellWidth)));
    auto legends = area.removeFromTop (20);
    lineLegend.setBounds (lineDisplay.getX(), legends.getY(), lineDisplay.getWidth(), 18);

    area.removeFromTop (14);
    steps.setBounds (area.removeFromTop (100));
    placeSwitches();

    /* the tabs on the top edge of the pages' frame */
    area.removeFromTop (18);
    auto tabs = area.removeFromTop (34);
    const int tabWidth = 126;
    for (auto* tab : { &wordsKey, &stepsKey, &flowKey, &voiceKey, &effectKey, &outKey })
    {
        tab->setBounds (tabs.removeFromLeft (tabWidth));
        tabs.removeFromLeft (6);
    }

    /* in the help line, clear of the corner the window is sized by */
    site.setBounds (getLocalBounds().reduced (24, 0).removeFromBottom (36).withTrimmedTop (4).removeFromRight (site.idealWidth()).translated (-16, 0));

    area.removeFromBottom (46);
    pageFrame = area;
    const auto inside = area.reduced (16, 0).withTrimmedTop (12).withTrimmedBottom (10);
    for (auto* child : std::initializer_list<juce::Component*> { &words, &stepsPage, &flowPage, &voicePage, &effectPage, &outPage })
        child->setBounds (inside);
}

/* ---------- PluginEditor ---------- */

PluginEditor::PluginEditor (PluginProcessor& p) : AudioProcessorEditor (&p), processor (p), panel (p)
{
    using namespace windowSize;
    addAndMakeVisible (panel);
    setResizable (true, true);
    setResizeLimits (widths.front(), heightFor (widths.front()), widths.back(), heightFor (widths.back()));
    getConstrainer()->setFixedAspectRatio (static_cast<double> (baseWidth) / baseHeight);
    const int width = openingWidth();
    setSize (width, heightFor (width));
    opened = true;
    processor.song().setProperty (ids::editorWidth, width, nullptr);
    processor.song().addListener (this);
}

PluginEditor::~PluginEditor() { processor.song().removeListener (this); }

int PluginEditor::openingWidth() const
{
    using namespace windowSize;
    const int stored = processor.song()[ids::editorWidth];
    if (stored > 0)
        return juce::jlimit (widths.front(), widths.back(), stored);
    /* a new instance opens where the mouse is, which has just asked for it */
    const auto& desktop = juce::Desktop::getInstance();
    const auto& displays = desktop.getDisplays();
    const auto* display = displays.getDisplayForPoint (desktop.getMainMouseSource().getScreenPosition());
    if (display == nullptr)
        display = displays.getPrimaryDisplay();
    return display != nullptr ? fitting (remembered.get(), display->userBounds.toNearestIntEdges()) : remembered.get();
}

void PluginEditor::paint (juce::Graphics& g) { g.fillAll (colour::panel); }

void PluginEditor::resized()
{
    const float scale = static_cast<float> (getWidth()) / PanelView::baseWidth;
    panel.setTransform (juce::AffineTransform::scale (scale));
    panel.setBounds (0, 0, PanelView::baseWidth, PanelView::baseHeight);
    /* a size the song does not have yet comes from the corner or the host's window: new instances open at it too */
    if (! opened || getWidth() == static_cast<int> (processor.song()[ids::editorWidth]))
        return;
    processor.song().setProperty (ids::editorWidth, getWidth(), nullptr);
    remembered.set (getWidth());
}

void PluginEditor::valueTreePropertyChanged (juce::ValueTree&, const juce::Identifier& property)
{
    if (property != ids::editorWidth)
        return;
    const int width = processor.song()[ids::editorWidth];
    if (width != getWidth() && width > 0)
        setSize (width, windowSize::heightFor (width));
}
