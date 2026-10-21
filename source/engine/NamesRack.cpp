#include "NamesRack.h"

namespace namesRack
{
    namespace
    {
        /* The preset format of Live 12, as Live writes it for a MIDI Effect Rack. */
        constexpr const char* schemaVersion = "12.0_12402";
        constexpr int overwriteProtection = 3077;
        constexpr int macros = 16;

        juce::XmlElement& add (juce::XmlElement& parent, const juce::String& tag) { return *parent.createNewChildElement (tag); }

        void value (juce::XmlElement& parent, const juce::String& tag, const juce::String& v) { add (parent, tag).setAttribute ("Value", v); }
        void value (juce::XmlElement& parent, const juce::String& tag, int v) { value (parent, tag, juce::String (v)); }
        void flag (juce::XmlElement& parent, const juce::String& tag, bool v) { value (parent, tag, juce::String (v ? "true" : "false")); }

        juce::XmlElement& withId (juce::XmlElement& element)
        {
            element.setAttribute ("Id", 0);
            return element;
        }

        void lockedTarget (juce::XmlElement& parent, const juce::String& tag) { value (withId (add (parent, tag)), "LockEnvelope", 0); }

        void range (juce::XmlElement& parent, const juce::String& tag, int low, int high)
        {
            auto& r = add (parent, tag);
            value (r, "Min", low);
            value (r, "Max", high);
            value (r, "CrossfadeMin", low);
            value (r, "CrossfadeMax", high);
        }

        /** An on/off switch of a device, not automated. */
        void switchOn (juce::XmlElement& parent, const juce::String& tag)
        {
            auto& s = add (parent, tag);
            value (s, "LomId", 0);
            flag (s, "Manual", true);
            lockedTarget (s, "AutomationTarget");
            auto& thresholds = add (s, "MidiCCOnOffThresholds");
            value (thresholds, "Min", 64);
            value (thresholds, "Max", 127);
        }

        /** A continuous control, not automated or mapped. */
        void control (juce::XmlElement& parent, const juce::String& tag, int manual, int low, int high)
        {
            auto& c = add (parent, tag);
            value (c, "LomId", 0);
            value (c, "Manual", manual);
            auto& midi = add (c, "MidiControllerRange");
            value (midi, "Min", low);
            value (midi, "Max", high);
            lockedTarget (c, "AutomationTarget");
            lockedTarget (c, "ModulationTarget");
        }

        void defaultPresetRef (juce::XmlElement& parent, const juce::String& deviceId)
        {
            auto& ref = withId (add (parent, "AbletonDefaultPresetRef"));
            auto& file = add (ref, "FileRef");
            value (file, "RelativePathType", 0);
            value (file, "RelativePath", juce::String());
            value (file, "Path", juce::String());
            value (file, "Type", 2);
            value (file, "LivePackName", juce::String());
            value (file, "LivePackId", juce::String());
            value (file, "OriginalFileSize", 0);
            value (file, "OriginalCrc", 0);
            value (file, "SourceHint", juce::String());
            add (ref, "DeviceId").setAttribute ("Name", deviceId);
        }

        /** What every device of Live starts with. [defaultDevice]: the default preset it came from, if any. */
        void deviceHeader (juce::XmlElement& device, const juce::String& userName, const juce::String& defaultDevice)
        {
            value (device, "LomId", 0);
            value (device, "LomIdView", 0);
            flag (device, "IsExpanded", true);
            flag (device, "BreakoutIsExpanded", false);
            switchOn (device, "On");
            value (device, "ModulationSourceCount", 0);
            add (device, "ParametersListWrapper").setAttribute ("LomId", 0);
            withId (add (device, "Pointee"));
            value (device, "LastSelectedTimeableIndex", 0);
            value (device, "LastSelectedClipEnvelopeIndex", 0);
            auto& last = add (add (device, "LastPresetRef"), "Value");
            if (defaultDevice.isNotEmpty())
                defaultPresetRef (last, defaultDevice);
            add (device, "LockedScripts");
            flag (device, "IsFolded", false);
            flag (device, "ShouldShowPresetName", true);
            value (device, "UserName", userName);
            value (device, "Annotation", juce::String());
            add (add (device, "SourceContext"), "Value");
            flag (device, "MpePitchBendUsesTuning", true);
            value (device, "ViewData", juce::String ("{}"));
            value (device, "OverwriteProtectionNumber", overwriteProtection);
        }

        void rackDevice (juce::XmlElement& parent, const juce::String& name)
        {
            auto& rack = withId (add (parent, "MidiEffectGroupDevice"));
            deviceHeader (rack, name, {});
            add (rack, "Branches");
            flag (rack, "IsBranchesListVisible", true);
            flag (rack, "IsReturnBranchesListVisible", false);
            flag (rack, "IsRangesEditorVisible", true);
            flag (rack, "AreDevicesVisible", false);
            value (rack, "NumVisibleMacroControls", 8);
            for (int i = 0; i < macros; ++i)
                control (rack, "MacroControls." + juce::String (i), 0, 0, 127);
            for (int i = 0; i < macros; ++i)
                value (rack, "MacroDisplayNames." + juce::String (i), "Macro " + juce::String (i + 1));
            for (int i = 0; i < macros; ++i)
                value (rack, "MacroDefaults." + juce::String (i), -1);
            for (int i = 0; i < macros; ++i)
                value (rack, "MacroAnnotations." + juce::String (i), juce::String());
            for (int i = 0; i < macros; ++i)
                flag (rack, "ForceDisplayGenericValue." + juce::String (i), false);
            flag (rack, "AreMacroControlsVisible", false);
            flag (rack, "IsAutoSelectEnabled", false);

            auto& selector = add (rack, "ChainSelector");
            value (selector, "LomId", 0);
            auto& keyMidi = add (selector, "KeyMidi");
            value (keyMidi, "PersistentKeyString", juce::String());
            flag (keyMidi, "IsNote", false);
            value (keyMidi, "Channel", 16);
            value (keyMidi, "NoteOrController", 1);
            value (keyMidi, "LowerRangeNote", -1);
            value (keyMidi, "UpperRangeNote", -1);
            value (keyMidi, "ControllerMapMode", 0);
            value (selector, "Manual", 0);
            auto& selectorRange = add (selector, "MidiControllerRange");
            value (selectorRange, "Min", 0);
            value (selectorRange, "Max", 127);
            lockedTarget (selector, "AutomationTarget");
            lockedTarget (selector, "ModulationTarget");

            value (rack, "ChainSelectorRelativePosition", -1073741824);
            value (rack, "ViewsToRestoreWhenUnfolding", 1);
            add (rack, "ReturnBranches");
            value (rack, "BranchesSplitterProportion", juce::String ("0.5"));
            flag (rack, "ShowBranchesInSessionMixer", false);
            for (int i = 0; i < macros; ++i)
                value (rack, "MacroColor." + juce::String (i), -1);
            add (rack, "ChainsListWrapper").setAttribute ("LomId", 0);
            add (rack, "ReturnChainsListWrapper").setAttribute ("LomId", 0);
            add (add (rack, "MacroVariations"), "MacroSnapshots");
            for (int i = 0; i < macros; ++i)
                flag (rack, "ExcludeMacroFromRandomization." + juce::String (i), false);
            for (int i = 0; i < macros; ++i)
                flag (rack, "ExcludeMacroFromSnapshots." + juce::String (i), false);
            flag (rack, "AreMacroVariationsControlsVisible", false);
            flag (rack, "ChainSelectorFilterMidiCtrl", false);
            value (rack, "RangeTypeIndex", 0);
            /* the reason for the rack: Live names the keys after the chains */
            flag (rack, "ShowsZonesInsteadOfNoteNames", true);
        }

        void chain (juce::XmlElement& presets, int index, const juce::String& name, int key)
        {
            auto& chainPreset = add (presets, "MidiEffectBranchPreset");
            chainPreset.setAttribute ("Id", index);
            value (chainPreset, "Name", name);
            flag (chainPreset, "IsSoloed", false);
            add (chainPreset, "DevicePresets");

            auto& mixerPreset = withId (add (add (chainPreset, "MixerPreset"), "AbletonDevicePreset"));
            value (mixerPreset, "OverwriteProtectionNumber", overwriteProtection);
            auto& mixer = withId (add (add (mixerPreset, "Device"), "MidiBranchMixerDevice"));
            deviceHeader (mixer, {}, "MidiBranchMixerDevice");
            switchOn (mixer, "Speaker");
            defaultPresetRef (add (mixerPreset, "PresetRef"), "MidiBranchMixerDevice");

            range (chainPreset, "BranchSelectorRange", 0, 127);
            value (chainPreset, "SessionViewBranchWidth", 55);
            value (chainPreset, "DocumentColorIndex", 15);
            flag (chainPreset, "AutoColored", true);
            value (chainPreset, "AutoColorScheme", 0);
            add (chainPreset, "SourceContext");
            auto& zones = add (chainPreset, "ZoneSettings");
            range (zones, "KeyRange", key, key);
            range (zones, "VelocityRange", 1, 127);
        }
    }

    juce::String toXml (const std::vector<std::string>& lines, int baseKey, const juce::String& name)
    {
        juce::XmlElement root ("Ableton");
        root.setAttribute ("MajorVersion", "5");
        root.setAttribute ("MinorVersion", schemaVersion);
        root.setAttribute ("SchemaChangeCount", "1");
        root.setAttribute ("Creator", "Robot Vocal");
        root.setAttribute ("Revision", "");
        auto& preset = add (root, "GroupDevicePreset");
        value (preset, "OverwriteProtectionNumber", overwriteProtection);
        rackDevice (add (preset, "Device"), name);
        auto& chains = add (preset, "BranchPresets");
        for (int i = 0; i < static_cast<int> (lines.size()); ++i)
        {
            const int key = baseKey + i;
            if (key > 127)
                break;
            chain (chains, i, juce::String::fromUTF8 (lines[static_cast<std::size_t> (i)].c_str()), key);
        }
        add (preset, "ReturnBranchPresets");
        juce::XmlElement::TextFormat format;
        format.newLineChars = "\n";
        format.lineWrapLength = 100'000;
        return root.toString (format);
    }

    juce::File writeTemporary (const std::vector<std::string>& lines, int baseKey, const juce::String& name)
    {
        const auto folder = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("Robot Vocal");
        folder.createDirectory();
        const auto safe = juce::File::createLegalFileName (name.isEmpty() ? juce::String ("Robot Vocal") : name);
        auto file = folder.getChildFile (safe + " key names.adg");
        file.deleteFile();
        juce::FileOutputStream out (file);
        if (! out.openedOk())
            return {};
        {
            juce::GZIPCompressorOutputStream gzip (out, 9, juce::GZIPCompressorOutputStream::windowBitsGZIP);
            const auto xml = toXml (lines, baseKey, name + " key names").toUTF8();
            gzip.write (xml.getAddress(), xml.sizeInBytes() - 1);
            gzip.flush();
        }
        return file;
    }
}
