#include "engine/NamesRack.h"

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

    /** The members of every class in a schema file of Live: class, member, the member's class. */
    using Schema = std::map<juce::String, std::map<juce::String, juce::String>>;

    Schema readSchema (const juce::File& file)
    {
        Schema out;
        if (const auto xml = juce::XmlDocument::parse (file))
            for (const auto* type : xml->getChildIterator())
                for (const auto* member : type->getChildIterator())
                    out[type->getTagName()][member->getTagName()] = member->getStringAttribute ("Class");
        return out;
    }

    /** Every element under [element] is a member of its class, all the way down. */
    void checkMembers (const Schema& schema, const juce::XmlElement& element, const juce::String& type)
    {
        const auto found = schema.find (type);
        if (found == schema.end())
            return;
        for (const auto* child : element.getChildIterator())
        {
            INFO (type << " holds " << child->getTagName());
            const auto member = found->second.find (child->getTagName());
            REQUIRE (member != found->second.end());
            if (schema.contains (member->second))
                checkMembers (schema, *child, member->second);
            else
                for (const auto* inner : child->getChildIterator())
                    if (schema.contains (inner->getTagName()))
                        checkMembers (schema, *inner, inner->getTagName());
        }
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
    const auto schemaFile = juce::File ("C:\\ProgramData\\Ableton\\Live 12 Suite\\Resources\\Schema\\12.0_12402.txt");
    if (! schemaFile.existsAsFile())
        SKIP ("Live 12 Suite is not installed here");
    const auto schema = readSchema (schemaFile);
    REQUIRE (schema.contains ("MidiEffectGroupDevice"));
    const auto rack = rackFor ({ "one", "two" });
    REQUIRE (rack != nullptr);
    checkMembers (schema, *rack->getChildByName ("GroupDevicePreset"), "GroupDevicePreset");
}
