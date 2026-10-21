# The vocal engine, ported from the Android app (lloydstellar/robot-vocal-android).
# Plain C++20 without JUCE, so the plugin, the tests and rv-render all share it.

file(GLOB_RECURSE CoreSources CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/*.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/*.h")

add_library(RobotVocalCore STATIC ${CoreSources})
target_include_directories(RobotVocalCore PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}")
target_compile_features(RobotVocalCore PUBLIC cxx_std_20)
set_target_properties(RobotVocalCore PROPERTIES POSITION_INDEPENDENT_CODE TRUE)

if (MSVC)
    target_compile_options(RobotVocalCore PRIVATE /W4 /permissive- /utf-8 /wd4458)
else ()
    target_compile_options(RobotVocalCore PRIVATE -Wall -Wextra -Wshadow -Wconversion -Wno-sign-conversion)
endif ()
