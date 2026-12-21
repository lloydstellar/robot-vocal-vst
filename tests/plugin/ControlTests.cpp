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

namespace
{
    /** A knob of [count] positions, with position 2 as its normal one, that counts its changes. */
    struct KnobFixture
    {
        explicit KnobFixture (int count) : knob ("TEST", numbers (count), { "0" }, "2")
        {
            knob.setBounds (0, 0, 140, 143);
            knob.onChange = [this] (const juce::String&) { ++changes; };
        }

        juce::MouseEvent event (juce::Point<float> at, juce::Point<float> downAt, bool dragged)
        {
            return { juce::Desktop::getInstance().getMainMouseSource(), at, {}, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, &knob, &knob,
                juce::Time::getCurrentTime(), downAt, juce::Time::getCurrentTime(), 1, dragged };
        }

        void drag (float x, float y)
        {
            const juce::Point<float> down (70.0f, 70.0f);
            knob.mouseDown (event (down, down, false));
            knob.mouseDrag (event (down + juce::Point<float> (x, y), down, true));
        }

        juce::Image shot() { return knob.createComponentSnapshot (knob.getLocalBounds(), true, 2.0f); }

        Knob knob;
        int changes = 0;
    };
}

TEST_CASE ("a knob turns with a drag and the wheel, stops at its ends and goes back on a double click", "[ui]")
{
    KnobFixture f (11);
    f.knob.setSelected ("5");
    CHECK (f.changes == 0);
    const auto per = static_cast<float> (f.knob.pixelsPerPosition());

    f.drag (0.0f, -2.0f * per);
    CHECK (f.knob.selected() == "7");
    f.drag (-3.0f * per, 0.0f);
    CHECK (f.knob.selected() == "4");
    CHECK (f.changes == 2);
    f.drag (0.0f, -100.0f * per);
    CHECK (f.knob.selected() == "10");
    f.drag (0.0f, 100.0f * per);
    CHECK (f.knob.selected() == "0");

    juce::MouseWheelDetails notch {};
    notch.deltaY = 0.234f;
    f.knob.mouseWheelMove (f.event ({ 70.0f, 70.0f }, { 70.0f, 70.0f }, false), notch);
    CHECK (f.knob.selected() == "1");
    f.knob.mouseDoubleClick (f.event ({ 70.0f, 70.0f }, { 70.0f, 70.0f }, false));
    CHECK (f.knob.selected() == "2");
    CHECK (f.changes == 6);

    /* an id it does not have leaves it where it is */
    f.knob.setSelected ("99");
    CHECK (f.knob.selected() == "2");
}

TEST_CASE ("a knob's pointer points at the position it is set to", "[ui]")
{
    KnobFixture f (5);
    for (int position = 0; position < 5; ++position)
    {
        INFO (position);
        f.knob.setSelected (juce::String (position));
        const auto image = f.shot();
        /* the middle of what is orange, seen from the middle of the ring */
        juce::Point<double> sum;
        int count = 0;
        for (int y = 0; y < image.getHeight(); ++y)
            for (int x = 0; x < image.getWidth(); ++x)
                if (const auto c = image.getPixelAt (x, y); c.getRed() > 150 && c.getRed() > c.getBlue() * 2 && c.getSaturation() > 0.6f)
                {
                    sum += { static_cast<double> (x), static_cast<double> (y) };
                    ++count;
                }
        REQUIRE (count > 40);
        const auto middle = sum / static_cast<double> (count) - juce::Point<double> (140.0, 2.0 * (18.0 + 104.0 / 2.0));
        const double angle = std::atan2 (middle.x, -middle.y);
        CHECK (std::abs (angle - (position / 4.0 - 0.5) * static_cast<double> (theme::knobSweep)) < 0.06);
    }
}
