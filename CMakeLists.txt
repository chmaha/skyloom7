cmake_minimum_required(VERSION 3.22)

set(CMAKE_OSX_DEPLOYMENT_TARGET 10.13 CACHE STRING "Minimum macOS version")
set(CMAKE_POSITION_INDEPENDENT_CODE ON)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>" CACHE STRING "Runtime Library")

project(SKYLOOM7 VERSION 1.0.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

option(SKYLOOM7_DEV_IR "Let local builds find the impulse responses in resources/ir" ON)
option(SKYLOOM7_CLAP "Build the CLAP plugin" ON)
option(SKYLOOM7_COPY_AFTER_BUILD "Install the plugins into the user plugin folders after building" OFF)
option(SKYLOOM7_PRIVATE_SKIN "Personal build: classic look under its own name and IDs (never distribute)" OFF)

if(SKYLOOM7_PRIVATE_SKIN)
    set(SKYLOOM7_NAME "Skyloom 7 Private")
    set(SKYLOOM7_CODE Sk7P)
    set(SKYLOOM7_ID com.github.chmaha.skyloom7.private)
else()
    set(SKYLOOM7_NAME "Skyloom 7")
    set(SKYLOOM7_CODE Sky7)
    set(SKYLOOM7_ID com.github.chmaha.skyloom7)
endif()

add_subdirectory(libs/JUCE)
if(SKYLOOM7_CLAP)
    set(SKYLOOM7_CJE "${CMAKE_CURRENT_SOURCE_DIR}/libs/clap-juce-extensions")
    set(SKYLOOM7_CJE_PATCH "${CMAKE_CURRENT_SOURCE_DIR}/patches/clap-juce-extensions-surround.patch")
    execute_process(COMMAND patch -p1 -R -s -f --dry-run -i "${SKYLOOM7_CJE_PATCH}" WORKING_DIRECTORY "${SKYLOOM7_CJE}"
                    RESULT_VARIABLE SKYLOOM7_CJE_DONE OUTPUT_QUIET ERROR_QUIET)
    if(NOT SKYLOOM7_CJE_DONE EQUAL 0)
        execute_process(COMMAND patch -p1 -N -s -i "${SKYLOOM7_CJE_PATCH}" WORKING_DIRECTORY "${SKYLOOM7_CJE}"
                        RESULT_VARIABLE SKYLOOM7_CJE_OK)
        if(NOT SKYLOOM7_CJE_OK EQUAL 0)
            message(FATAL_ERROR "Could not apply ${SKYLOOM7_CJE_PATCH}")
        endif()
    endif()
    add_subdirectory(libs/clap-juce-extensions EXCLUDE_FROM_ALL)
endif()

file(GLOB CONCERT7_SOURCES CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/src/concert7/*.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/concert7/dsp/*.cpp")
file(GLOB SKYLOOM_DSP_SOURCES CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/src/skyloom/*.cpp")
file(GLOB PLUGIN_SOURCES CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/src/plugin/*.cpp")
file(GLOB GUI_SOURCES CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/src/gui/*.cpp")
if(SKYLOOM7_PRIVATE_SKIN)
    file(GLOB GUI_PRIVATE_SOURCES CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/src/gui/private/*.cpp")
    if(NOT GUI_PRIVATE_SOURCES)
        message(FATAL_ERROR "SKYLOOM7_PRIVATE_SKIN needs the classic skin in src/gui/private (not in the repository)")
    endif()
    list(APPEND GUI_SOURCES ${GUI_PRIVATE_SOURCES})
endif()
file(GLOB FFTCONVOLVER_SOURCES CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/libs/FFTConvolver/*.cpp")

set(SKYLOOM_GEN "${CMAKE_CURRENT_BINARY_DIR}/gen")
set(SKYLOOM_FONTS
    "Regular|liberation/LiberationSans-Regular" "Bold|liberation/LiberationSans-Bold"
    "FiraRegular|fira/FiraSans-Regular" "FiraMedium|fira/FiraSans-Medium" "FiraSemiBold|fira/FiraSans-SemiBold" "Lcd|doto/Doto")
set(SKYLOOM_FONT_INCS "")
foreach(pair ${SKYLOOM_FONTS})
    string(REPLACE "|" ";" pl "${pair}")
    list(GET pl 0 nm)
    list(GET pl 1 src)
    add_custom_command(
        OUTPUT "${SKYLOOM_GEN}/fonts_${nm}.inc"
        COMMAND "${CMAKE_COMMAND}" -DINPUT=${CMAKE_CURRENT_SOURCE_DIR}/resources/fonts/${src}.ttf
                -DOUTPUT=${SKYLOOM_GEN}/fonts_${nm}.inc -DNAME=kFont${nm} -P ${CMAKE_CURRENT_SOURCE_DIR}/cmake/embed.cmake
        DEPENDS resources/fonts/${src}.ttf cmake/embed.cmake
        VERBATIM)
    list(APPEND SKYLOOM_FONT_INCS "${SKYLOOM_GEN}/fonts_${nm}.inc")
endforeach()
add_custom_target(skyloom_fonts DEPENDS ${SKYLOOM_FONT_INCS})

set(SKYLOOM_DEFINITIONS
    SKYLOOM7_VERSION="${PROJECT_VERSION}"
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_DISPLAY_SPLASH_SCREEN=0)
if(APPLE)
    list(APPEND SKYLOOM_DEFINITIONS AUDIOFFT_APPLE_ACCELERATE)
endif()
if(SKYLOOM7_PRIVATE_SKIN)
    list(APPEND SKYLOOM_DEFINITIONS SKYLOOM7_PRIVATE_SKIN)
endif()
if(SKYLOOM7_DEV_IR)
    list(APPEND SKYLOOM_DEFINITIONS SKYLOOM7_DEV_IR_DIR="${CMAKE_CURRENT_SOURCE_DIR}/resources/ir")
endif()


function(skyloom_configure_target target)
    target_sources(${target} PRIVATE ${CONCERT7_SOURCES} ${SKYLOOM_DSP_SOURCES} ${FFTCONVOLVER_SOURCES} ${GUI_SOURCES})
    add_dependencies(${target} skyloom_fonts)
    target_include_directories(${target} PRIVATE
        "${CMAKE_CURRENT_SOURCE_DIR}/src"
        "${CMAKE_CURRENT_SOURCE_DIR}/src/concert7"
        "${CMAKE_CURRENT_SOURCE_DIR}/src/gui"
        "${SKYLOOM_GEN}")
    target_include_directories(${target} SYSTEM PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/libs/FFTConvolver" "${CMAKE_CURRENT_SOURCE_DIR}/libs/stb")
    target_compile_definitions(${target} PUBLIC ${SKYLOOM_DEFINITIONS})
    target_link_libraries(${target}
        PRIVATE
            juce::juce_audio_utils
            juce::juce_audio_processors
            juce::juce_audio_formats
            juce::juce_dsp
        PUBLIC
            juce::juce_recommended_config_flags)
    if(NOT CMAKE_CROSSCOMPILING)
        target_link_libraries(${target} PUBLIC juce::juce_recommended_lto_flags)
    endif()
    if(APPLE)
        target_link_libraries(${target} PRIVATE "-framework Accelerate")
    endif()
    if(MSVC)
        target_compile_options(${target} PRIVATE /utf-8)
    endif()
    set_source_files_properties(${FFTCONVOLVER_SOURCES} PROPERTIES COMPILE_OPTIONS "-w")
    set_source_files_properties("${CMAKE_CURRENT_SOURCE_DIR}/src/gui/Gfx.cpp" PROPERTIES COMPILE_OPTIONS "-w")
endfunction()

if(CMAKE_CROSSCOMPILING)
    set(SKYLOOM7_VST3_MANIFEST FALSE)
else()
    set(SKYLOOM7_VST3_MANIFEST TRUE)
endif()
set(plugin_formats VST3)
if(APPLE)
    list(APPEND plugin_formats AU)
endif()

juce_add_plugin(Skyloom7
    COMPANY_NAME "chmaha"
    COMPANY_WEBSITE "https://github.com/chmaha"
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT FALSE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    COPY_PLUGIN_AFTER_BUILD ${SKYLOOM7_COPY_AFTER_BUILD}
    PLUGIN_MANUFACTURER_CODE Chmh
    PLUGIN_CODE ${SKYLOOM7_CODE}
    FORMATS ${plugin_formats}
    PRODUCT_NAME "${SKYLOOM7_NAME}"
    BUNDLE_ID "${SKYLOOM7_ID}"
    AU_MAIN_TYPE kAudioUnitType_Effect
    VST3_CATEGORIES Fx Reverb
    VST3_AUTO_MANIFEST ${SKYLOOM7_VST3_MANIFEST})
skyloom_configure_target(Skyloom7)
target_sources(Skyloom7 PRIVATE ${PLUGIN_SOURCES})
if(APPLE AND CMAKE_CROSSCOMPILING)
    target_sources(Skyloom7 PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/src/plugin/MacAvailability.c")
endif()
target_include_directories(Skyloom7 PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/src/plugin")
target_link_libraries(Skyloom7 PRIVATE juce::juce_gui_basics juce::juce_gui_extra)
if(SKYLOOM7_CLAP)
    clap_juce_extensions_plugin(TARGET Skyloom7
        CLAP_ID "${SKYLOOM7_ID}"
        CLAP_FEATURES audio-effect reverb stereo)
endif()

if(NOT CMAKE_CROSSCOMPILING)
    juce_add_console_app(Skyloom7Dev PRODUCT_NAME "skyloom7-dev")
    skyloom_configure_target(Skyloom7Dev)
    target_sources(Skyloom7Dev PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/tools/DevMain.cpp" ${PLUGIN_SOURCES})
    target_include_directories(Skyloom7Dev PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/src/plugin")
    target_link_libraries(Skyloom7Dev PRIVATE juce::juce_gui_basics juce::juce_gui_extra)
    target_compile_definitions(Skyloom7Dev PRIVATE JUCE_MODAL_LOOPS_PERMITTED=1 SKYLOOM7_DEVTOOL=1 JUCE_PLUGINHOST_VST3=1
        JucePlugin_Build_Standalone=0 JucePlugin_VersionString="dev")

    add_executable(Skyloom7Pack tools/PackIR.cpp)
    file(GLOB SKYLOOM_IR_FILES CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/resources/ir/*.flac")
    set(SKYLOOM7_IRPACK "${CMAKE_CURRENT_BINARY_DIR}/Skyloom7.irpack")
    add_custom_command(
        OUTPUT "${SKYLOOM7_IRPACK}"
        COMMAND Skyloom7Pack "${CMAKE_CURRENT_SOURCE_DIR}/resources/ir" "${SKYLOOM7_IRPACK}"
        DEPENDS Skyloom7Pack ${SKYLOOM_IR_FILES}
        VERBATIM)
    add_custom_target(Skyloom7_IRPack DEPENDS "${SKYLOOM7_IRPACK}")
endif()

set(SKYLOOM7_MANUAL "${CMAKE_CURRENT_SOURCE_DIR}/docs/Skyloom 7 Manual.pdf" CACHE FILEPATH "PDF manual added to the installers")
if(CMAKE_SYSTEM_NAME STREQUAL "Linux" AND NOT CMAKE_CROSSCOMPILING)
    add_custom_target(Skyloom7_Installer
        COMMAND sh "${CMAKE_CURRENT_SOURCE_DIR}/installer/linux/package.sh" "${CMAKE_CURRENT_SOURCE_DIR}" "${CMAKE_CURRENT_BINARY_DIR}"
                "${PROJECT_VERSION}" "${CMAKE_CURRENT_BINARY_DIR}/installer" "${SKYLOOM7_MANUAL}"
        DEPENDS Skyloom7_VST3 Skyloom7_CLAP Skyloom7_IRPack
        VERBATIM)
elseif(APPLE)
    add_custom_target(Skyloom7_Installer
        COMMAND sh "${CMAKE_CURRENT_SOURCE_DIR}/installer/macos/build-pkg.sh" "${CMAKE_CURRENT_SOURCE_DIR}" "${CMAKE_CURRENT_BINARY_DIR}"
                "${PROJECT_VERSION}" "${CMAKE_CURRENT_BINARY_DIR}/installer" "${SKYLOOM7_MANUAL}"
        DEPENDS Skyloom7_VST3 Skyloom7_CLAP Skyloom7_AU Skyloom7_IRPack
        VERBATIM)
elseif(WIN32)
    find_program(SKYLOOM7_ISCC iscc PATHS "C:/Program Files (x86)/Inno Setup 6" "C:/Program Files/Inno Setup 6")
    if(SKYLOOM7_ISCC)
        add_custom_target(Skyloom7_Installer
            COMMAND "${SKYLOOM7_ISCC}" "/DVersion=${PROJECT_VERSION}" "/DSourceDir=${CMAKE_CURRENT_SOURCE_DIR}"
                    "/DBuildDir=${CMAKE_CURRENT_BINARY_DIR}" "${CMAKE_CURRENT_SOURCE_DIR}/installer/windows/Skyloom7.iss"
            DEPENDS Skyloom7_VST3 Skyloom7_CLAP Skyloom7_IRPack
            VERBATIM)
    endif()
endif()
