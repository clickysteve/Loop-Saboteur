cmake_minimum_required(VERSION 3.22)
project(LoopSaboteur VERSION 1.0.0 LANGUAGES C CXX)
# NB: C is required alongside CXX because juce_graphics pulls in SheenBidi,
# which is a C library. Without `C` here, CMake never generates a C compile
# rule and the linker chokes on the missing juce_graphics_Sheenbidi.c.o.

# ---------- macOS universal binary (Intel + Apple Silicon) ----------
if(APPLE)
    set(CMAKE_OSX_ARCHITECTURES "arm64;x86_64" CACHE STRING "" FORCE)
    set(CMAKE_OSX_DEPLOYMENT_TARGET "10.13" CACHE STRING "" FORCE)
endif()

# ---------- JUCE ----------
# JUCE is expected as a sibling-level clone (or symlink) at ./JUCE.
# This repo deliberately doesn't vendor JUCE — see .gitignore.
add_subdirectory(JUCE)

# ---------- Demo build flag ----------
# Pass -DLOOPSAB_DEMO=ON to produce a demo build that mutes output
# for the last 5 seconds of every 35.
option(LOOPSAB_DEMO  "Build demo version with periodic silence" OFF)
option(LOOPSAB_TESTS "Build the engine tests (turns link-time optimisation off)" OFF)
if(LOOPSAB_DEMO)
    message(STATUS "LoopSaboteur: DEMO BUILD (periodic silence enabled)")
endif()

# ---------- Embedded files ----------
juce_add_binary_data(LoopSaboteurData
    HEADER_NAME BinaryData.h
    SOURCES     Resources/fonts/Anton-Regular.ttf)
set_target_properties(LoopSaboteurData PROPERTIES POSITION_INDEPENDENT_CODE TRUE)

# Everything the plugin targets have in common.
function(loopsab_configure target)
    target_sources(${target}
        PRIVATE
            Source/PluginProcessor.cpp
            Source/PluginEditor.cpp
    )
    target_include_directories(${target} PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/Source)
    target_compile_features(${target} PRIVATE cxx_std_17)

    if(LOOPSAB_DEMO)
        target_compile_definitions(${target} PRIVATE LOOPSAB_DEMO=1)
    endif()
    target_compile_definitions(${target}
        PUBLIC
            JUCE_VST3_CAN_REPLACE_VST2=0
            JUCE_WEB_BROWSER=0
            JUCE_USE_CURL=0
    )

    juce_generate_juce_header(${target})

    target_link_libraries(${target}
        PRIVATE
            LoopSaboteurData
            juce::juce_audio_utils
            juce::juce_gui_extra
            juce::juce_dsp
        PUBLIC
            juce::juce_recommended_config_flags
            # NB: juce_recommended_warning_flags deliberately omitted: it enables
            # -Werror on GCC/Clang, and GCC's -Wsign-conversion fires on every
            # std::array access with an int index, breaking the Linux CI.
    )
    if(NOT LOOPSAB_TESTS)
        target_link_libraries(${target} PUBLIC juce::juce_recommended_lto_flags)
    endif()
endfunction()

# ---------- Plugin target ----------
juce_add_plugin(LoopSaboteur
    COMPANY_NAME             "AMFAS"
    IS_SYNTH                 FALSE
    IS_MIDI_EFFECT           FALSE
    NEEDS_MIDI_INPUT         TRUE
    NEEDS_MIDI_OUTPUT        FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS TRUE
    PLUGIN_MANUFACTURER_CODE Amfs
    PLUGIN_CODE              Lpsb
    FORMATS                  AU VST3
    PRODUCT_NAME             "Loop Saboteur"
    BUNDLE_ID                "com.amfas.loopsaboteur"

    # AU-specific: audio effect (aufx). Must never change, or Logic sessions
    # lose the plugin.
    AU_MAIN_TYPE             "kAudioUnitType_Effect"
)
loopsab_configure(LoopSaboteur)

# ---------- MIDI-controlled AU (macOS) ----------
# Logic only sends MIDI to Audio Units of type "music effect", so Act switching
# from a keyboard needs a second component. Same code, listed in Logic under
# AU MIDI-controlled Effects.
if(APPLE)
    juce_add_plugin(LoopSaboteurMIDI
        COMPANY_NAME             "AMFAS"
        IS_SYNTH                 FALSE
        IS_MIDI_EFFECT           FALSE
        NEEDS_MIDI_INPUT         TRUE
        NEEDS_MIDI_OUTPUT        FALSE
        EDITOR_WANTS_KEYBOARD_FOCUS TRUE
        PLUGIN_MANUFACTURER_CODE Amfs
        PLUGIN_CODE              Lpsm
        FORMATS                  AU
        PRODUCT_NAME             "Loop Saboteur MIDI"
        BUNDLE_ID                "com.amfas.loopsaboteur.midi"
        AU_MAIN_TYPE             "kAudioUnitType_MusicEffect"
        AU_EXPORT_PREFIX         "LoopSaboteurMIDIAU"
    )
    loopsab_configure(LoopSaboteurMIDI)
endif()

# ---------- CLAP format (via clap-juce-extensions) ----------
include(FetchContent)
FetchContent_Declare(clap-juce-extensions
    GIT_REPOSITORY https://github.com/free-audio/clap-juce-extensions.git
    # Pinned: an unpinned branch means a rebuild can silently pick up an
    # untested wrapper. Bump deliberately and re-run the tests.
    GIT_TAG        b37119e4ddf7da3cc386370ae51831c6b37c0333
)
FetchContent_MakeAvailable(clap-juce-extensions)

clap_juce_extensions_plugin(TARGET LoopSaboteur
    CLAP_ID        "com.amfas.loopsaboteur"
    CLAP_FEATURES  audio-effect glitch crusher)

# ---------- macOS Developer ID code signing ----------
# Leave LOOPSAB_CODESIGN_IDENTITY empty for unsigned local dev builds. Set it at
# configure time to enable signing, e.g.:
#   cmake -B build \
#         -DLOOPSAB_CODESIGN_IDENTITY="Developer ID Application: Your Name (TEAMID)" \
#         -DCMAKE_BUILD_TYPE=Release
# Signing runs as a post-build step on each format's bundle (.component, .vst3, .app).
# Hardened runtime + secure timestamp are enabled — required for notarization.
set(LOOPSAB_CODESIGN_IDENTITY "" CACHE STRING
    "Developer ID Application identity for code signing (empty = unsigned)")

if(APPLE AND LOOPSAB_CODESIGN_IDENTITY)
    set(LOOPSAB_ENTITLEMENTS "${CMAKE_CURRENT_SOURCE_DIR}/Resources/LoopSaboteur.entitlements")
    if(NOT EXISTS "${LOOPSAB_ENTITLEMENTS}")
        message(FATAL_ERROR
            "Codesign requested but entitlements file not found: ${LOOPSAB_ENTITLEMENTS}")
    endif()

    foreach(signed_target IN ITEMS LoopSaboteur_AU LoopSaboteur_VST3 LoopSaboteur_CLAP LoopSaboteurMIDI_AU)
        if(TARGET ${signed_target})
            add_custom_command(TARGET ${signed_target} POST_BUILD
                COMMAND /usr/bin/codesign
                        --force
                        --options runtime
                        --timestamp
                        --sign "${LOOPSAB_CODESIGN_IDENTITY}"
                        --entitlements "${LOOPSAB_ENTITLEMENTS}"
                        "$<TARGET_BUNDLE_DIR:${signed_target}>"
                COMMENT "Code signing ${signed_target} with Developer ID"
                VERBATIM)
        endif()
    endforeach()

    message(STATUS "LoopSaboteur: Developer ID signing ENABLED (${LOOPSAB_CODESIGN_IDENTITY})")
else()
    message(STATUS "LoopSaboteur: Developer ID signing DISABLED (unsigned local build)")
endif()

# ---------- Auto-deploy to system plugin folders (macOS) ----------
if(APPLE)
    set(AU_DEST  "$ENV{HOME}/Library/Audio/Plug-Ins/Components")
    set(VST3_DEST "$ENV{HOME}/Library/Audio/Plug-Ins/VST3")

    if(TARGET LoopSaboteur_AU)
        add_custom_command(TARGET LoopSaboteur_AU POST_BUILD
            COMMAND ${CMAKE_COMMAND} -E make_directory "${AU_DEST}"
            COMMAND ${CMAKE_COMMAND} -E rm -rf "${AU_DEST}/Loop Saboteur.component"
            COMMAND ${CMAKE_COMMAND} -E copy_directory
                "$<TARGET_BUNDLE_DIR:LoopSaboteur_AU>"
                "${AU_DEST}/Loop Saboteur.component"
            COMMENT "Installing AU to ${AU_DEST}")
    endif()

    if(TARGET LoopSaboteurMIDI_AU)
        add_custom_command(TARGET LoopSaboteurMIDI_AU POST_BUILD
            COMMAND ${CMAKE_COMMAND} -E make_directory "${AU_DEST}"
            COMMAND ${CMAKE_COMMAND} -E rm -rf "${AU_DEST}/Loop Saboteur MIDI.component"
            COMMAND ${CMAKE_COMMAND} -E copy_directory
                "$<TARGET_BUNDLE_DIR:LoopSaboteurMIDI_AU>"
                "${AU_DEST}/Loop Saboteur MIDI.component"
            COMMENT "Installing MIDI AU to ${AU_DEST}")
    endif()

    if(TARGET LoopSaboteur_VST3)
        add_custom_command(TARGET LoopSaboteur_VST3 POST_BUILD
            COMMAND ${CMAKE_COMMAND} -E make_directory "${VST3_DEST}"
            COMMAND ${CMAKE_COMMAND} -E rm -rf "${VST3_DEST}/Loop Saboteur.vst3"
            COMMAND ${CMAKE_COMMAND} -E copy_directory
                "$<TARGET_BUNDLE_DIR:LoopSaboteur_VST3>"
                "${VST3_DEST}/Loop Saboteur.vst3"
            COMMENT "Installing VST3 to ${VST3_DEST}")
    endif()
endif()

# ---------- Engine tests ----------
#   cmake -B build-tests -DLOOPSAB_TESTS=ON
#   cmake --build build-tests --target LoopSaboteurTests
#   ctest --test-dir build-tests --output-on-failure
if(LOOPSAB_TESTS)
    enable_testing()
    add_executable(LoopSaboteurTests Tests/EngineTests.cpp)
    target_compile_features(LoopSaboteurTests PRIVATE cxx_std_17)
    target_include_directories(LoopSaboteurTests
        PRIVATE Source $<TARGET_PROPERTY:LoopSaboteur,INCLUDE_DIRECTORIES>)
    target_compile_definitions(LoopSaboteurTests
        PRIVATE $<TARGET_PROPERTY:LoopSaboteur,COMPILE_DEFINITIONS>)
    target_compile_options(LoopSaboteurTests PRIVATE -fno-access-control)
    target_link_libraries(LoopSaboteurTests PRIVATE LoopSaboteur)
    foreach(area state edges transparency filter buffer acts onsets robustness bypass undo presets controls cost)
        add_test(NAME ${area} COMMAND LoopSaboteurTests ${area})
    endforeach()
endif()
