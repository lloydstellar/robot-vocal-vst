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

# The SPELLER II voice: Kitten TTS nano 0.8 (Apache-2.0) speaks, ONNX Runtime (MIT) runs it. The runtime is
# a shared library the voice loads from the plug-in's Resources/kitten the first time it speaks, so only its
# headers are built in. Both come from their GitHub releases; the files go together in kitten/ of the build.
include(FetchContent)
set(RV_ORT_VERSION 1.29.0)
if (WIN32)
    set(RV_ORT_PACKAGE "onnxruntime-win-x64-${RV_ORT_VERSION}.zip")
    set(RV_ORT_HASH c9b4b7086b529ad814f428c1bad028e20a25d7dc0699836775faace4ab5b78b2)
    set(RV_ORT_LIBRARY "lib/onnxruntime.dll")
    set(RV_ORT_RUNTIME "rv-onnxruntime.dll")
elseif (APPLE)
    # The last version with an Intel build, in one library for both kinds of Mac (macOS 13.4 and later). Do not
    # use it on Windows or Linux: up to 1.24 the model comes out as noise on processors with AMX.
    set(RV_ORT_VERSION 1.23.2)
    set(RV_ORT_PACKAGE "onnxruntime-osx-universal2-${RV_ORT_VERSION}.tgz")
    set(RV_ORT_HASH 49ae8e3a66ccb18d98ad3fe7f5906b6d7887df8a5edd40f49eb2b14e20885809)
    set(RV_ORT_LIBRARY "lib/libonnxruntime.${RV_ORT_VERSION}.dylib")
    set(RV_ORT_RUNTIME "librv-onnxruntime.dylib")
else ()
    set(RV_ORT_PACKAGE "onnxruntime-linux-x64-${RV_ORT_VERSION}.tgz")
    set(RV_ORT_HASH c3fddc4f139a045b0c4902c57410f0694f1c2fdf9b6939fbe38b1aeae7cd14ba)
    set(RV_ORT_LIBRARY "lib/libonnxruntime.so.${RV_ORT_VERSION}")
    set(RV_ORT_RUNTIME "librv-onnxruntime.so")
endif ()
FetchContent_Declare(onnxruntime
    URL "https://github.com/microsoft/onnxruntime/releases/download/v${RV_ORT_VERSION}/${RV_ORT_PACKAGE}"
    URL_HASH SHA256=${RV_ORT_HASH}
    DOWNLOAD_EXTRACT_TIMESTAMP TRUE)
FetchContent_Declare(kitten
    URL "https://github.com/k2-fsa/sherpa-onnx/releases/download/tts-models/kitten-nano-en-v0_8-int8.tar.bz2"
    URL_HASH SHA256=6fa5be852612ce761094ba74ee6123b4fc4acfefa79bf64dc63acae4a83af2fd
    DOWNLOAD_EXTRACT_TIMESTAMP TRUE)
FetchContent_MakeAvailable(onnxruntime kitten)
set(RV_KITTEN_DATA "${CMAKE_BINARY_DIR}/kitten")
foreach (file model.int8.onnx voices.bin tokens.txt)
    configure_file("${kitten_SOURCE_DIR}/${file}" "${RV_KITTEN_DATA}/${file}" COPYONLY)
endforeach ()
configure_file("${onnxruntime_SOURCE_DIR}/${RV_ORT_LIBRARY}" "${RV_KITTEN_DATA}/${RV_ORT_RUNTIME}" COPYONLY)
set(RV_KITTEN_DATA "${RV_KITTEN_DATA}" PARENT_SCOPE)

file(GLOB_RECURSE CoreSources CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/*.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/*.h")

add_library(RobotVocalCore STATIC ${CoreSources}
    "${CMAKE_CURRENT_SOURCE_DIR}/voice/native/flite_glue.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/voice/native/espeak_glue.c")
target_include_directories(RobotVocalCore PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}")
target_compile_features(RobotVocalCore PUBLIC cxx_std_20)
target_include_directories(RobotVocalCore PRIVATE "${onnxruntime_SOURCE_DIR}/include")
target_link_libraries(RobotVocalCore PRIVATE flite espeak-ng ${CMAKE_DL_LIBS})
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
