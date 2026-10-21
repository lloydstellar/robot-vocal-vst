#include "engine/NamesRack.h"
#include "helpers/LiveSchema.h"

#include <catch2/catch_test_macros.hpp>

#include <map>
#include <set>

/* The rack that names the keys of the lyrics in Live's piano roll. */

namespace
{
    std::unique_ptr<juce::XmlElement> rackFor (const std::vector<std::string>& lines)
    {
        return juce::XmlDocument::parse (namesRack::toXml (lines, 36, "Test"));
    }

    juce::String valueOf (const juce::XmlElement& parent, const juce::String& tag)
    {
        const auto* child = parent.getChildByName (tag);
        return child != nullptr ? child->getStringAttribute ("Value") : juce::String();
    }
}

TEST_CASE ("the names rack has a chain per line on its key, named after the line", "[names]")
{
    const auto rack = rackFor ({ "I am the voice of the machine", "Every word & beat", "Turn the dial" });
    REQUIRE (rack != nullptr);
    CHECK (rack->getTagName() == "Ableton");
    const auto* preset = rack->getChildByName ("GroupDevicePreset");
    REQUIRE (preset != nullptr);
    const auto* device = preset->getChildByName ("Device")->getChildByName ("MidiEffectGroupDevice");
    REQUIRE (device != nullptr);
    CHECK (valueOf (*device, "ShowsZonesInsteadOfNoteNames") == "true");

    std::vector<juce::String> names;
    std::vector<int> keys;
    for (const auto* chain : preset->getChildByName ("BranchPresets")->getChildIterator())
    {
        names.push_back (valueOf (*chain, "Name"));
        const auto* key = chain->getChildByName ("ZoneSettings")->getChildByName ("KeyRange");
        CHECK (valueOf (*key, "Min") == valueOf (*key, "Max"));
        keys.push_back (valueOf (*key, "Min").getIntValue());
    }
    CHECK (names == std::vector<juce::String> { "I am the voice of the machine", "Every word & beat", "Turn the dial" });
    CHECK (keys == std::vector { 36, 37, 38 });
}

TEST_CASE ("the names rack file is gzipped preset XML", "[names]")
{
    const auto file = namesRack::writeTemporary ({ "one line" }, 36, "Test");
    REQUIRE (file.existsAsFile());
    CHECK (file.hasFileExtension ("adg"));
    juce::FileInputStream in (file);
    juce::GZIPDecompressorInputStream gzip (&in, false, juce::GZIPDecompressorInputStream::gzipFormat);
    const auto text = gzip.readEntireStreamAsString();
    CHECK (text.startsWith ("<?xml"));
    CHECK (juce::XmlDocument::parse (text) != nullptr);
}

TEST_CASE ("every element of the names rack is in the schema of the installed Live 12", "[names]")
{
    if (! liveSchema::file().existsAsFile())
        SKIP ("Live 12 Suite is not installed here");
    const auto schema = liveSchema::read();
    REQUIRE (schema.contains ("MidiEffectGroupDevice"));
    const auto rack = rackFor ({ "one", "two" });
    REQUIRE (rack != nullptr);
    liveSchema::checkMembers (schema, *rack->getChildByName ("GroupDevicePreset"), "GroupDevicePreset");
}
