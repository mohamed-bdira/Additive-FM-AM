cmake_minimum_required(VERSION 3.22)
project(Cortexia VERSION 1.0.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
endif()

option(CORTEXIA_BUILD_TESTS "Build the CortexiaTests console app" ON)
# The Windows plugin folder is under Program Files, which only an administrator can write to.
if(WIN32)
    set(CORTEXIA_COPY_DEFAULT OFF)
else()
    set(CORTEXIA_COPY_DEFAULT ON)
endif()
option(CORTEXIA_COPY_PLUGIN "Copy built plugins to the plugin folders" ${CORTEXIA_COPY_DEFAULT})
option(CORTEXIA_LTO "Link-time optimisation in Release (slower builds)" ON)
option(CORTEXIA_ASAN "Build with AddressSanitizer and UBSan" OFF)

# Build the Visual C++ runtime in, so the plugin loads on PCs that do not have it installed.
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

if(APPLE)
    enable_language(OBJC OBJCXX)
    set(CMAKE_OSX_DEPLOYMENT_TARGET "10.15" CACHE STRING "Minimum macOS version")
endif()

if(CORTEXIA_ASAN AND NOT MSVC)
    add_compile_options(-fsanitize=address,undefined -fno-omit-frame-pointer -g)
    add_link_options(-fsanitize=address,undefined)
endif()

if(NOT EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/JUCE/CMakeLists.txt")
    message(FATAL_ERROR "JUCE is missing. Run: git submodule update --init --depth 1")
endif()
add_subdirectory(JUCE)

juce_add_plugin(Cortexia
    COMPANY_NAME "CortexiaAudio"
    BUNDLE_ID com.cortexiaaudio.cortexia
    IS_SYNTH TRUE
    NEEDS_MIDI_INPUT TRUE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS TRUE
    COPY_PLUGIN_AFTER_BUILD ${CORTEXIA_COPY_PLUGIN}
    PLUGIN_MANUFACTURER_CODE Crtx
    PLUGIN_CODE Crx1
    FORMATS VST3 AU Standalone          # AU is only generated on macOS
    VST3_CATEGORIES Instrument Synth
    AU_MAIN_TYPE kAudioUnitType_MusicDevice
    PRODUCT_NAME "Cortexia"
)

juce_add_binary_data(CortexiaData SOURCES
    Resources/SairaSemiCondensed-Medium.ttf
    Resources/SairaSemiCondensed-SemiBold.ttf)

file(GLOB_RECURSE CORTEXIA_SOURCES CONFIGURE_DEPENDS "Source/*.cpp" "Source/*.h")
target_sources(Cortexia PRIVATE ${CORTEXIA_SOURCES})
target_include_directories(Cortexia PRIVATE Source)

target_compile_definitions(Cortexia PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
)

# Kept in one interface target: the plugin and the tests must agree on SIMD width.
add_library(cortexia_compile_flags INTERFACE)
if(MSVC)
    target_compile_options(cortexia_compile_flags INTERFACE $<$<NOT:$<CONFIG:Debug>>:/O2> /arch:AVX2 /fp:fast
        /wd4324) # padding added by alignas is intended
else()
    # JUCE's number parsing returns NaN and infinity, which plain -ffast-math makes undefined.
    target_compile_options(cortexia_compile_flags INTERFACE $<$<NOT:$<CONFIG:Debug>>:-O3> -ffast-math -fno-finite-math-only)
    if(APPLE)
        # Universal builds: only the Intel slice may see AVX2 flags.
        target_compile_options(cortexia_compile_flags INTERFACE
            "SHELL:-Xarch_x86_64 -mavx2" "SHELL:-Xarch_x86_64 -mfma")
    elseif(CMAKE_SYSTEM_PROCESSOR MATCHES "x86_64|AMD64|amd64")
        target_compile_options(cortexia_compile_flags INTERFACE -mavx2 -mfma)
    endif()
endif()

target_link_libraries(Cortexia PRIVATE
    cortexia_compile_flags
    CortexiaData
    juce::juce_audio_utils
    juce::juce_dsp
    juce::juce_opengl
    PUBLIC
    juce::juce_recommended_config_flags
    $<$<BOOL:${CORTEXIA_LTO}>:juce::juce_recommended_lto_flags>
    juce::juce_recommended_warning_flags
)

if(CORTEXIA_BUILD_TESTS)
    enable_testing()
    add_subdirectory(Tests)
endif()
