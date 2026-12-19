#include "LiveClip.h"

#include <BinaryData.h>

#include <map>

namespace liveClip
{
    namespace
    {
        constexpr double beatsPerBar = 4.0;
        constexpr int ticksPerQuarter = 960;

        juce::XmlElement& add (juce::XmlElement& parent, const juce::String& tag) { return *parent.createNewChildElement (tag); }

        void value (juce::XmlElement& parent, const juce::String& tag, const juce::String& v) { add (parent, tag).setAttribute ("Value", v); }
        void value (juce::XmlElement& parent, const juce::String& tag, double v) { value (parent, tag, juce::String (v)); }
        void flag (juce::XmlElement& parent, const juce::String& tag, bool v) { value (parent, tag, juce::String (v ? "true" : "false")); }

        void grid (juce::XmlElement& parent, const juce::String& tag, bool snap)
        {
            auto& g = add (parent, tag);
            value (g, "FixedNumerator", 1);
            value (g, "FixedDenominator", 16);
            value (g, "GridIntervalPixel", 20);
            value (g, "Ntoles", 2);
            flag (g, "SnapToGrid", snap);
            flag (g, "Fixed", false);
        }

        juce::XmlElement clip (const Layout& layout, const juce::String& name)
        {
            juce::XmlElement c ("MidiClip");
            c.setAttribute ("Id", 0);
            c.setAttribute ("Time", 0);
            value (c, "LomId", 0);
            value (c, "LomIdView", 0);
            value (c, "CurrentStart", 0);
            value (c, "CurrentEnd", layout.loopEnd);
            /* the start marker at the clip's start, a bar before the loop for a song with pickups: the silence and the first pickup play once */
            auto& loop = add (c, "Loop");
            value (loop, "LoopStart", layout.loopStart);
            value (loop, "LoopEnd", layout.loopEnd);
            value (loop, "StartRelative", -layout.loopStart);
            flag (loop, "LoopOn", true);
            value (loop, "OutMarker", layout.loopEnd);
            value (loop, "HiddenLoopStart", 0);
            value (loop, "HiddenLoopEnd", layout.loopEnd);
            value (c, "Name", name);
            value (c, "Annotation", juce::String());
            value (c, "Color", 7);
            value (c, "LaunchMode", 0);
            value (c, "LaunchQuantisation", 0);
            auto& signature = add (add (add (c, "TimeSignature"), "TimeSignatures"), "RemoteableTimeSignature");
            signature.setAttribute ("Id", 0);
            value (signature, "Numerator", 4);
            value (signature, "Denominator", 4);
            value (signature, "Time", 0);
            add (add (c, "Envelopes"), "Envelopes");
            auto& scroller = add (c, "ScrollerTimePreserver");
            value (scroller, "LeftTime", 0);
            value (scroller, "RightTime", layout.loopEnd);
            auto& selection = add (c, "TimeSelection");
            value (selection, "AnchorTime", 0);
            value (selection, "OtherTime", 0);
            flag (c, "Legato", false);
            flag (c, "Ram", false);
            value (add (c, "GrooveSettings"), "GrooveId", -1);
            flag (c, "Disabled", false);
            value (c, "VelocityAmount", 0);
            auto& follow = add (c, "FollowAction");
            value (follow, "FollowTime", 4);
            flag (follow, "IsLinked", true);
            value (follow, "LoopIterations", 1);
            value (follow, "FollowActionA", 4);
            value (follow, "FollowActionB", 0);
            value (follow, "FollowChanceA", 100);
            value (follow, "FollowChanceB", 0);
            value (follow, "JumpIndexA", 0);
            value (follow, "JumpIndexB", 0);
            flag (follow, "FollowActionEnabled", false);
            grid (c, "Grid", true);
            value (c, "FreezeStart", 0);
            value (c, "FreezeEnd", 0);
            flag (c, "IsWarped", true);
            value (c, "TakeId", 0);
            flag (c, "IsInKey", false);
            auto& scale = add (c, "ScaleInformation");
            value (scale, "Root", 0);
            value (scale, "Name", 0);
            add (c, "AutomationEnvelopesListWrapper").setAttribute ("LomId", 0);

            /* one key track per key, as Live keeps its notes */
            auto& notes = add (c, "Notes");
            auto& keyTracks = add (notes, "KeyTracks");
            std::map<int, std::vector<const midiExport::ClipNote*>> byKey;
            for (const auto& n : layout.notes)
                byKey[n.key].push_back (&n);
            int keyTrackId = 0;
            int noteId = 1;
            for (const auto& [key, keyNotes] : byKey)
            {
                auto& keyTrack = add (keyTracks, "KeyTrack");
                keyTrack.setAttribute ("Id", keyTrackId++);
                auto& events = add (keyTrack, "Notes");
                for (const auto* n : keyNotes)
                {
                    auto& e = add (events, "MidiNoteEvent");
                    e.setAttribute ("Time", n->start);
                    e.setAttribute ("Duration", n->end - n->start);
                    e.setAttribute ("Velocity", 100);
                    e.setAttribute ("OffVelocity", 64);
                    e.setAttribute ("NoteId", noteId++);
                }
                value (keyTrack, "MidiKey", key);
            }
            add (add (notes, "PerNoteEventStore"), "EventLists");
            add (notes, "NoteProbabilityGroups");
            value (add (notes, "ProbabilityGroupIdGenerator"), "NextId", 1);
            value (add (notes, "NoteIdGenerator"), "NextId", noteId);

            value (c, "BankSelectCoarse", -1);
            value (c, "BankSelectFine", -1);
            value (c, "ProgramChange", -1);
            value (c, "NoteEditorFoldInZoom", -1);
            value (c, "NoteEditorFoldInScroll", 0);
            value (c, "NoteEditorFoldOutZoom", -1);
            value (c, "NoteEditorFoldOutScroll", 0);
            value (c, "NoteEditorFoldScaleZoom", -1);
            value (c, "NoteEditorFoldScaleScroll", 0);
            value (c, "NoteSpellingPreference", 0);
            value (c, "AccidentalSpellingPreference", 3);
            flag (c, "PreferFlatRootNote", false);
            grid (c, "ExpressionGrid", false);
            return c;
        }
    }

    Layout arrange (const rv::LineScore& score, int baseKey)
    {
        Layout out;
        const auto loop = midiExport::arrange (score, baseKey);
        if (loop.empty())
            return out;
        out.loopStart = score.pickups ? beatsPerBar : 0.0;
        out.loopEnd = out.loopStart + midiExport::clipLength (loop);
        /* in the bar of silence: the first line's pickup, a beat before the loop; its own note strikes again on the loop's start */
        if (score.lines.front().withPickup->pickupSlots > 0)
            out.notes.push_back ({ baseKey, beatsPerBar - 1.0, beatsPerBar, 0, beatsPerBar });
        for (auto n : loop)
        {
            n.start += out.loopStart;
            n.end += out.loopStart;
            n.bar += out.loopStart;
            out.notes.push_back (n);
        }
        return out;
    }

    juce::String signature (const rv::LineScore& score, int baseKey)
    {
        const auto layout = arrange (score, baseKey);
        juce::String out = juce::String (layout.loopStart) + "-" + juce::String (layout.loopEnd);
        for (const auto& n : layout.notes)
            out << " " << n.key << ":" << n.start << "-" << n.end;
        return out;
    }

    juce::String toXml (const Layout& layout, const juce::String& name)
    {
        juce::XmlElement::TextFormat format;
        format.addDefaultHeader = false;
        format.newLineChars = "\n";
        format.lineWrapLength = 100'000;
        const auto clipText = clip (layout, name).toString (format);
        /* the template takes the track's name as an attribute value */
        const auto trackName = name.replace ("&", "&amp;").replace ("<", "&lt;").replace (">", "&gt;").replace ("\"", "&quot;");
        return juce::String::fromUTF8 (BinaryData::cliptemplate_xml, BinaryData::cliptemplate_xmlSize)
            .replace ("{{CLIP}}", clipText)
            .replace ("{{TRACK}}", trackName);
    }

    juce::MidiFile toMidiFile (const Layout& layout, double bpm, const juce::String& name)
    {
        juce::MidiMessageSequence track;
        auto title = juce::MidiMessage::textMetaEvent (3, name);
        title.setTimeStamp (0);
        track.addEvent (title);
        auto tempo = juce::MidiMessage::tempoMetaEvent (juce::roundToInt (60'000'000.0 / bpm));
        tempo.setTimeStamp (0);
        track.addEvent (tempo);
        auto timeSignature = juce::MidiMessage::timeSignatureMetaEvent (4, 4);
        timeSignature.setTimeStamp (0);
        track.addEvent (timeSignature);
        for (const auto& n : layout.notes)
        {
            track.addEvent (juce::MidiMessage::noteOn (1, n.key, static_cast<juce::uint8> (100)), n.start * ticksPerQuarter);
            track.addEvent (juce::MidiMessage::noteOff (1, n.key), n.end * ticksPerQuarter);
        }
        /* the clip ends on the loop's end, so the host sees whole bars */
        auto end = juce::MidiMessage::endOfTrack();
        end.setTimeStamp (layout.loopEnd * ticksPerQuarter);
        track.addEvent (end);
        track.updateMatchedPairs();

        juce::MidiFile file;
        file.setTicksPerQuarterNote (ticksPerQuarter);
        file.addTrack (track);
        return file;
    }

    juce::File writeTemporary (const rv::LineScore& score, int baseKey, const juce::String& name, Format format)
    {
        const auto folder = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("Robot Vocal");
        folder.createDirectory();
        const auto title = name.isEmpty() ? juce::String ("Robot Vocal") : name;
        const auto extension = format == Format::live ? "alc" : "mid";
        auto file = folder.getChildFile (juce::File::createLegalFileName (title) + " " + juce::String (score.bpm, 1).trimCharactersAtEnd ("0").trimCharactersAtEnd (".") + "bpm." + extension);
        file.deleteFile();
        juce::FileOutputStream out (file);
        if (! out.openedOk())
            return {};
        if (format == Format::midi)
        {
            toMidiFile (arrange (score, baseKey), score.bpm, title).writeTo (out);
            return file;
        }
        {
            juce::GZIPCompressorOutputStream gzip (out, 9, juce::GZIPCompressorOutputStream::windowBitsGZIP);
            const auto xml = toXml (arrange (score, baseKey), title);
            gzip.write (xml.toRawUTF8(), xml.getNumBytesAsUTF8());
            gzip.flush();
        }
        return file;
    }
}
