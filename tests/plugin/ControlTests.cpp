#include "ui/Controls.h"

#include <catch2/catch_test_macros.hpp>

/* The panel's controls, worked with the mouse as a person would. */

namespace
{
    std::vector<std::pair<juce::String, juce::String>> numbers (int count)
    {
        std::vector<std::pair<juce::String, juce::String>> out;
        for (int i = 0; i < count; ++i)
            out.emplace_back (juce::String (i), "NUMBER " + juce::String (i));
        return out;
    }

    /** A selector of [count] choices, laid out as the panel lays it out, that counts its changes. */
    struct Fixture
    {
        explicit Fixture (int count) : selector ("TEST", numbers (count))
        {
            selector.setBounds (0, 0, 220, 60);
            selector.onChange = [this] (const juce::String&) { ++changes; };
        }

        juce::MouseEvent event (juce::Point<float> at, juce::Point<float> downAt, bool dragged) const
        {
            auto& self = const_cast<Selector&> (selector);
            return { juce::Desktop::getInstance().getMainMouseSource(), at, {}, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, &self, &self,
                juce::Time::getCurrentTime(), downAt, juce::Time::getCurrentTime(), 1, dragged };
        }

        void turn (float deltaY, bool smooth = false, bool inertial = false)
        {
            juce::MouseWheelDetails wheel {};
            wheel.deltaY = deltaY;
            wheel.isSmooth = smooth;
            wheel.isInertial = inertial;
            const auto middle = selector.getLocalBounds().getCentre().toFloat();
            selector.mouseWheelMove (event (middle, middle, false), wheel);
        }

        /** Presses on the display's middle, drags by [moves] in turn, and lets go. */
        void drag (std::initializer_list<juce::Point<float>> moves)
        {
            const auto down = juce::Point<float> (110.0f, 20.0f);
            selector.mouseDown (event (down, down, false));
            auto at = down;
            for (const auto by : moves)
            {
                at = down + by;
                selector.mouseDrag (event (at, down, true));
            }
            selector.mouseUp (event (at, down, true));
        }

        Selector selector;
        int changes = 0;
    };
}

TEST_CASE ("the mouse wheel steps a selector one choice a notch, and stops at the ends", "[ui]")
{
    Fixture f (5);
    f.selector.setSelected ("2");

    f.turn (0.234f); /* one notch up on Windows */
    CHECK (f.selector.selected() == "3");
    f.turn (-0.234f);
    f.turn (-0.234f);
    CHECK (f.selector.selected() == "1");
    CHECK (f.changes == 3);

    SECTION ("the wheel does not go round, though the arrow keys do")
    {
        for (int i = 0; i < 8; ++i)
            f.turn (0.234f);
        CHECK (f.selector.selected() == "4");
        CHECK (f.changes == 6);
    }

    SECTION ("a trackpad steps once for every bit of a swipe, and not for the glide after it")
    {
        for (int i = 0; i < 8; ++i)
            f.turn (1.0f / 64.0f, true);
        CHECK (f.selector.selected() == "3");
        for (int i = 0; i < 20; ++i)
            f.turn (0.01f, true, true);
        CHECK (f.selector.selected() == "3");
        /* a swipe back starts afresh */
        f.turn (-0.05f, true);
        CHECK (f.selector.selected() == "2");
    }
}

TEST_CASE ("a drag on a selector's display steps through its choices", "[ui]")
{
    Fixture f (40);
    f.selector.setSelected ("10");
    const auto per = static_cast<float> (Selector::pixelsPerChoice);

    SECTION ("up or to the right is on, down or to the left is back")
    {
        f.drag ({ { 0.0f, -3.0f * per } });
        CHECK (f.selector.selected() == "13");
        f.drag ({ { 2.0f * per, 0.0f } });
        CHECK (f.selector.selected() == "15");
        f.drag ({ { 0.0f, 5.0f * per } });
        CHECK (f.selector.selected() == "10");
        f.drag ({ { -1.0f * per - 1.0f, 0.0f } });
        CHECK (f.selector.selected() == "9");
    }

    SECTION ("the choice follows the mouse during the drag, also back towards where it started")
    {
        f.drag ({ { 0.0f, -4.0f * per }, { 0.0f, -2.0f * per }, { 0.0f, -2.0f * per - 3.0f } });
        CHECK (f.selector.selected() == "12");
        CHECK (f.changes == 2);
    }

    SECTION ("a drag stops at the ends of the list")
    {
        f.drag ({ { 0.0f, -100.0f * per } });
        CHECK (f.selector.selected() == "39");
        f.drag ({ { 0.0f, 100.0f * per } });
        CHECK (f.selector.selected() == "0");
    }

    SECTION ("a drag that starts on an arrow key does nothing")
    {
        const auto down = juce::Point<float> (5.0f, 20.0f);
        f.selector.mouseDown (f.event (down, down, false));
        f.selector.mouseDrag (f.event (down + juce::Point<float> (0.0f, -10.0f * per), down, true));
        CHECK (f.selector.selected() == "10");
        CHECK (f.changes == 0);
    }
}
