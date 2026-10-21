#pragma once

#include <juce_core/juce_core.h>

#include <catch2/catch_test_macros.hpp>

#include <map>

/* The document schema Ableton Live 12 installs, to check the files the plugin writes for Live. */
namespace liveSchema
{
    /** Every class of the schema with its members and their classes. */
    using Schema = std::map<juce::String, std::map<juce::String, juce::String>>;

    inline juce::File file() { return juce::File ("C:\\ProgramData\\Ableton\\Live 12 Suite\\Resources\\Schema\\12.0_12402.txt"); }

    inline Schema read()
    {
        Schema out;
        if (const auto xml = juce::XmlDocument::parse (file()))
            for (const auto* type : xml->getChildIterator())
                for (const auto* member : type->getChildIterator())
                    out[type->getTagName()][member->getTagName()] = member->getStringAttribute ("Class");
        return out;
    }

    /** Every element under [element] is a member of its class, all the way down. */
    inline void checkMembers (const Schema& schema, const juce::XmlElement& element, const juce::String& type)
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
