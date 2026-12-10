# The vocal engine, ported from the Android app (lloydstellar/robot-vocal-android).
# Plain C++20 without JUCE, so the plugin, the tests and rv-render all share it.

# Flite 2.2 with its kal voice and eSpeak NG 1.52.0: C, as the app has them, with their own licences.
set(THIRD_PARTY "${CMAKE_CURRENT_SOURCE_DIR}/../third_party")

file(GLOB FliteSources
    "${THIRD_PARTY}/flite/src/hrg/*.c" "${THIRD_PARTY}/flite/src/lexicon/*.c" "${THIRD_PARTY}/flite/src/regex/*.c"
    "${THIRD_PARTY}/flite/src/speech/*.c" "${THIRD_PARTY}/flite/src/stats/*.c" "${THIRD_PARTY}/flite/src/synth/*.c"
    "${THIRD_PARTY}/flite/src/utils/*.c" "${THIRD_PARTY}/flite/src/wavesynth/*.c" "${THIRD_PARTY}/flite/src/cg/*.c"
    "${THIRD_PARTY}/flite/lang/usenglish/*.c" "${THIRD_PARTY}/flite/lang/cmu_us_kal/*.c")
# the other cmulex files are tables included by these; mapping files is POSIX and not needed
list(APPEND FliteSources
    "${THIRD_PARTY}/flite/src/audio/audio.c" "${THIRD_PARTY}/flite/src/audio/au_none.c" "${THIRD_PARTY}/flite/src/audio/au_streaming.c"
    "${THIRD_PARTY}/flite/lang/cmulex/cmu_lts_rules.c" "${THIRD_PARTY}/flite/lang/cmulex/cmu_lts_model.c"
    "${THIRD_PARTY}/flite/lang/cmulex/cmu_lex.c" "${THIRD_PARTY}/flite/lang/cmulex/cmu_lex_entries.c"
    "${THIRD_PARTY}/flite/lang/cmulex/cmu_lex_data.c" "${THIRD_PARTY}/flite/lang/cmulex/cmu_postlex.c")
if (WIN32)
    list(FILTER FliteSources EXCLUDE REGEX "cst_mmap_posix\\.c$")
    list(APPEND FliteSources "${CMAKE_CURRENT_SOURCE_DIR}/voice/native/flite_mmap_none.c")
endif ()
add_library(flite STATIC ${FliteSources})
target_include_directories(flite PUBLIC "${THIRD_PARTY}/flite/include" PRIVATE "${THIRD_PARTY}/flite/lang/usenglish" "${THIRD_PARTY}/flite/lang/cmulex")
target_compile_definitions(flite PRIVATE CST_AUDIO_NONE CST_NO_SOCKETS _CRT_SECURE_NO_WARNINGS _CRT_NONSTDC_NO_WARNINGS)
set_target_properties(flite PROPERTIES POSITION_INDEPENDENT_CODE TRUE)

file(GLOB EspeakSources "${THIRD_PARTY}/espeak-ng/libespeak-ng/*.c" "${THIRD_PARTY}/espeak-ng/ucd-tools/src/*.c")
add_library(espeak-ng STATIC ${EspeakSources})
target_include_directories(espeak-ng
    PUBLIC "${THIRD_PARTY}/espeak-ng/include"
    PRIVATE "${THIRD_PARTY}/espeak-ng/libespeak-ng" "${THIRD_PARTY}/espeak-ng/include/espeak-ng" "${THIRD_PARTY}/espeak-ng/ucd-tools/src/include")
target_compile_definitions(espeak-ng PUBLIC LIBESPEAK_NG_STATIC PRIVATE "PATH_ESPEAK_DATA=\"\"" _CRT_SECURE_NO_WARNINGS _CRT_NONSTDC_NO_WARNINGS)
set_target_properties(espeak-ng PROPERTIES POSITION_INDEPENDENT_CODE TRUE)

if (MSVC)
    target_compile_options(flite PRIVATE /W0 /utf-8)
    target_compile_options(espeak-ng PRIVATE /W0 /utf-8)
    target_include_directories(espeak-ng PRIVATE "${THIRD_PARTY}/espeak-ng-msvc")
    target_compile_definitions(espeak-ng PRIVATE _USE_MATH_DEFINES)
    target_compile_options(espeak-ng PRIVATE "/FI${THIRD_PARTY}/espeak-ng-msvc/msvc-compat.h")
else ()
    target_compile_options(flite PRIVATE -w)
    target_compile_options(espeak-ng PRIVATE -w -fwrapv)
endif ()
if (APPLE)
    # macOS has no <endian.h>
    target_include_directories(espeak-ng PRIVATE "${THIRD_PARTY}/espeak-ng-mac")
endif ()

file(GLOB_RECURSE CoreSources CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/*.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/*.h")

add_library(RobotVocalCore STATIC ${CoreSources}
    "${CMAKE_CURRENT_SOURCE_DIR}/voice/native/flite_glue.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/voice/native/espeak_glue.c")
target_include_directories(RobotVocalCore PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}")
target_compile_features(RobotVocalCore PUBLIC cxx_std_20)
target_link_libraries(RobotVocalCore PRIVATE flite espeak-ng)
set_target_properties(RobotVocalCore PROPERTIES POSITION_INDEPENDENT_CODE TRUE)

if (MSVC)
    target_compile_options(RobotVocalCore PRIVATE $<$<COMPILE_LANGUAGE:CXX>:/W4 /permissive- /wd4458> /utf-8)
    target_compile_definitions(RobotVocalCore PRIVATE _CRT_SECURE_NO_WARNINGS)
else ()
    target_compile_options(RobotVocalCore PRIVATE $<$<COMPILE_LANGUAGE:CXX>:-Wall -Wextra -Wshadow -Wconversion -Wno-sign-conversion>)
    # No fused multiply-add: MSVC never fuses, clang does on Apple Silicon, and the 4-bit
    # voices and the speech chip's encoder then come out audibly different from the
    # Windows builds that saved songs were made with
    foreach (target RobotVocalCore flite espeak-ng)
        target_compile_options(${target} PRIVATE -ffp-contract=off)
    endforeach ()
    # No loop vectoriser with clang: on Apple Silicon it turns sums such as the speech
    # chip's correlations into vector code whose last bits differ from the plain loop,
    # enough to move the SPELLER voice's codes (only -O1 or -fno-vectorize matched Windows)
    if (CMAKE_CXX_COMPILER_ID MATCHES "Clang")
        foreach (target RobotVocalCore flite espeak-ng)
            target_compile_options(${target} PRIVATE -fno-vectorize)
        endforeach ()
    endif ()
endif ()

# eSpeak NG reads its English data and voice variants from files
set(RV_ESPEAK_DATA "${CMAKE_CURRENT_SOURCE_DIR}/../resources/espeak-ng-data" PARENT_SCOPE)
