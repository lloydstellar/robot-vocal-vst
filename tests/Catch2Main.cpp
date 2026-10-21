// All test files are compiled into one executable (see pamplejuce_add_tests)

#include <catch2/catch_session.hpp>
#include <juce_gui_basics/juce_gui_basics.h>

int main (int argc, char* argv[])
{
    // Lets tests use JUCE's MessageManager (the processor, the editor, timers)
    juce::ScopedJuceInitialiser_GUI gui;

    return Catch::Session().run (argc, argv);
}
