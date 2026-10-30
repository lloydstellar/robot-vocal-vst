cmake_minimum_required(VERSION 3.25)

# Build setup after the Pamplejuce template (https://github.com/sudara/pamplejuce):
# its CMake helpers live in the cmake/ submodule, JUCE in the JUCE/ submodule.
list(APPEND CMAKE_MODULE_PATH "${CMAKE_CURRENT_SOURCE_DIR}/cmake")
include(PamplejuceVersion)
include(CPM)
include(PamplejuceMacOS)
include(JUCEDefaults)

# Ableton Live 12 runs on macOS 11 and later; the code needs at least 10.15 (std::filesystem)
set(CMAKE_OSX_DEPLOYMENT_TARGET "11.0" CACHE STRING "Support macOS from Big Sur, as Live 12 does" FORCE)

# Internal name (no spaces) and the name DAWs show
set(PROJECT_NAME "RobotVocal")
set(PRODUCT_NAME "Robot Vocal")
set(COMPANY_NAME "Lloyd Stellar")
set(BUNDLE_ID "nl.lloydstellar.robotvocal")

# Live 12 loads VST3 on Windows, and VST3 and Audio Units on macOS; Linux DAWs load
# VST3 (Bitwig, Reaper) or LV2 (Ardour, Carla)
if (APPLE)
    set(FORMATS VST3 AU)
elseif (CMAKE_HOST_SYSTEM_NAME STREQUAL "Linux")
    set(FORMATS VST3 LV2)
else ()
    set(FORMATS VST3)
endif ()

set(CMAKE_POLICY_DEFAULT_CMP0141 NEW CACHE STRING "" FORCE)
set(CMAKE_MSVC_DEBUG_INFORMATION_FORMAT Embedded CACHE STRING "" FORCE)

project(${PROJECT_NAME} VERSION ${CURRENT_VERSION})

include(PamplejuceLog)
include(PamplejuceFunctions)

add_subdirectory(JUCE)

# The vocal engine: text, flow, timing, voices and effects, in plain C++ without JUCE
add_subdirectory(core)

# The update check of the Lloyd Stellar plug-ins (MIT): asks lloydstellar.nl at most
# once a day whether there is a newer version. What it sends: see its README.
include(FetchContent)
FetchContent_Declare(lloydstellar_update_check
    GIT_REPOSITORY https://github.com/lloydstellar/update-check.git
    GIT_TAG v1.0.0
    GIT_SHALLOW ON)
FetchContent_MakeAvailable(lloydstellar_update_check)

juce_add_plugin("${PROJECT_NAME}"
    COMPANY_NAME "${COMPANY_NAME}"
    COMPANY_WEBSITE "https://lloydstellar.nl"
    BUNDLE_ID "${BUNDLE_ID}"
    COPY_PLUGIN_AFTER_BUILD FALSE
    PLUGIN_MANUFACTURER_CODE LlSt
    PLUGIN_CODE RbVc
    FORMATS "${FORMATS}"
    IS_SYNTH TRUE
    NEEDS_MIDI_INPUT TRUE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS TRUE
    VST3_CATEGORIES Instrument Synth
    NEEDS_CURL TRUE
    LV2URI "https://lloydstellar.nl/plugins/robot-vocal"
    PRODUCT_NAME "${PRODUCT_NAME}")

# The plugin code, shared by the plugin target and the tests (no ODR trouble)
add_library(SharedCode INTERFACE)

pamplejuce_shared_code_defaults()

file(GLOB_RECURSE SourceFiles CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/source/*.cpp" "${CMAKE_CURRENT_SOURCE_DIR}/source/*.h")
target_sources(SharedCode INTERFACE ${SourceFiles})
target_include_directories(SharedCode INTERFACE "${CMAKE_CURRENT_SOURCE_DIR}/source")

# Fonts and the lexicon, compiled into the plugin as BinaryData
pamplejuce_add_assets()

target_compile_definitions(SharedCode
    INTERFACE
    JUCE_WEB_BROWSER=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_DISPLAY_SPLASH_SCREEN=0
    CMAKE_BUILD_TYPE="${CMAKE_BUILD_TYPE}"
    VERSION="${CURRENT_VERSION}"
    PRODUCT_NAME_WITHOUT_VERSION="Robot Vocal")

target_link_libraries(SharedCode
    INTERFACE
    Assets
    RobotVocalCore
    juce_audio_utils
    juce_audio_processors
    juce_dsp
    juce_gui_basics
    juce_gui_extra
    juce::juce_recommended_config_flags
    juce::juce_recommended_lto_flags
    juce::juce_recommended_warning_flags)

target_link_libraries("${PROJECT_NAME}" PRIVATE SharedCode)
lloydstellar_add_update_check("${PROJECT_NAME}")

pamplejuce_add_tests()

# The panel in the tests has no host, so it never checks for updates: on Linux the
# tests build without libcurl
lloydstellar_add_update_check(Tests)
target_compile_definitions(Tests PRIVATE JUCE_USE_CURL=0)

# The demo video: the panel filmed from the plugin itself, with its own sound; Media Foundation encodes it.
# The film has no host either, so its panel never checks for updates
if (WIN32)
    file(GLOB DemoVideoFiles CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/tools/demo-video/*.cpp" "${CMAKE_CURRENT_SOURCE_DIR}/tools/demo-video/*.h")
    add_executable(DemoVideo ${DemoVideoFiles})
    target_compile_features(DemoVideo PRIVATE cxx_std_20)
    target_include_directories(DemoVideo PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/source")
    target_compile_definitions(DemoVideo PRIVATE $<TARGET_PROPERTY:${PROJECT_NAME},COMPILE_DEFINITIONS> RV_ESPEAK_DATA="${RV_ESPEAK_DATA}"
        JUCE_MODAL_LOOPS_PERMITTED=1) # the film runs the message loop itself
    target_link_libraries(DemoVideo PRIVATE SharedCode mfplat mfreadwrite mfuuid propsys)
    lloydstellar_add_update_check(DemoVideo)
endif ()

# Tests read the assets and the eSpeak NG data from the source tree
target_compile_definitions(Tests PRIVATE RV_ASSETS_DIR="${CMAKE_CURRENT_SOURCE_DIR}/assets" RV_ESPEAK_DATA="${RV_ESPEAK_DATA}"
    RV_TESTS_DIR="${CMAKE_CURRENT_SOURCE_DIR}/tests")
target_include_directories(Tests PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/tests")

# A command-line renderer: lyrics in, WAV out, for listening without a DAW
add_executable(rv-render tools/render/main.cpp)
target_link_libraries(rv-render PRIVATE RobotVocalCore)
target_compile_definitions(rv-render PRIVATE RV_ASSETS_DIR="${CMAKE_CURRENT_SOURCE_DIR}/assets" RV_ESPEAK_DATA="${RV_ESPEAK_DATA}")

# eSpeak NG reads its data from files: they go into the Resources folder of every plugin bundle
# (next to the binary in an LV2 bundle, which has no Contents folder).
# On macOS the bundle is signed again afterwards (ad hoc until there is a Developer ID), so its
# signature covers the files added to it; Apple Silicon only loads signed code.
foreach (format ${FORMATS})
    set(target "${PROJECT_NAME}_${format}")
    if (format STREQUAL "LV2")
        set(resources "$<TARGET_FILE_DIR:${target}>/Resources")
    else ()
        set(resources "$<TARGET_FILE_DIR:${target}>/../Resources")
    endif ()
    add_custom_command(TARGET "${target}" POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_directory "${RV_ESPEAK_DATA}" "${resources}/espeak-ng-data"
        COMMAND ${CMAKE_COMMAND} -E copy_directory "${CMAKE_CURRENT_SOURCE_DIR}/licenses" "${resources}/licenses"
        VERBATIM)
    # A Linux build has to load on distributions older than the one it was built on: the C++
    # runtime goes into the plugin, so it only needs the system's glibc
    if (CMAKE_SYSTEM_NAME STREQUAL "Linux")
        target_link_options("${target}" PRIVATE -static-libstdc++ -static-libgcc)
    endif ()
    if (APPLE)
        add_custom_command(TARGET "${target}" POST_BUILD
            COMMAND codesign --force --deep --sign - "$<TARGET_BUNDLE_DIR:${target}>"
            VERBATIM)
    endif ()
endforeach ()

include(GitHubENV)
