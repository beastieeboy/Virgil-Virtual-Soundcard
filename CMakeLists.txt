cmake_minimum_required(VERSION 3.16)
project(virgil VERSION 0.9.4 LANGUAGES C CXX)
# Marks a patched build in the version Audio Kolektyw shows (e.g. -DVIRGIL_VERSION_SUFFIX=-dcfix
# shows 0.8.3-dcfix); the numeric version used by packages and bundles stays.
# Defaults to the VIRGIL_BUILD_SUFFIX environment variable, so every platform's
# packaging script (and the Release workflow's `suffix` input) marks the build.
set(_ak_suffix "$ENV{VIRGIL_BUILD_SUFFIX}")
if(_ak_suffix STREQUAL "")
  set(_ak_suffix "-ak1")  # Audio Kolektyw build number
endif()
set(VIRGIL_VERSION_SUFFIX "${_ak_suffix}" CACHE STRING "text appended to the version Audio Kolektyw shows")
set(VIRGIL_VERSION_STRING "${PROJECT_VERSION}${VIRGIL_VERSION_SUFFIX}")

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE Release)
endif()

# Audio Kolektyw Controller is a macOS app for Apple silicon. Elsewhere only
# the service and the tests build (for development and CI).
option(VIRGIL_BUILD_COREAUDIO "Build the CoreAudio AudioServerPlugIn (macOS)" ${APPLE})
option(VIRGIL_BUILD_TESTS "Build unit and loopback tests" ON)
if(NOT APPLE)
  message(STATUS "Not macOS: building the service and tests only (no app, no driver)")
endif()

find_package(Threads REQUIRED)

if(MSVC)
  add_compile_options(/W4 /permissive- /wd4324)  # C4324: intentional alignas padding
  add_compile_definitions(_CRT_SECURE_NO_WARNINGS NOMINMAX)
else()
  add_compile_options(-Wall -Wextra -Wno-unused-parameter)
endif()
if(WIN32)
  add_compile_definitions(NOMINMAX _WIN32_WINNT=0x0A00)
endif()

# ---- client library: everything a driver needs to attach to virgild ----------
add_library(virgil_client STATIC
  src/common/platform.cpp
  src/common/shm.cpp
  src/common/client.cpp
  src/common/resampler.cpp)
target_include_directories(virgil_client PUBLIC include)
set_target_properties(virgil_client PROPERTIES POSITION_INDEPENDENT_CODE ON)
target_link_libraries(virgil_client PUBLIC Threads::Threads)
if(WIN32)
  target_link_libraries(virgil_client PUBLIC avrt winmm advapi32)
elseif(CMAKE_SYSTEM_NAME STREQUAL "Linux")
  target_link_libraries(virgil_client PUBLIC rt)
endif()

# ---- network library: PTP + Dante (Inferno) --------------------------------------
add_library(virgil_net STATIC
  src/common/log.cpp
  src/common/net.cpp
  src/common/ptp.cpp
  src/common/config.cpp
  src/common/work_interval.cpp
  src/daemon/engine.cpp)
include(cmake/rust_bridge.cmake)
target_link_libraries(virgil_net PUBLIC virgil_client virgil_dante)
if(APPLE)
  # Audio Workgroup intervals (audio_workgroup), for the engine and the
  # Dante threads alike (the Rust staticlib's own link line is not used).
  target_link_libraries(virgil_net PUBLIC "-framework AudioToolbox")
endif()
if(WIN32)
  target_link_libraries(virgil_net PUBLIC ws2_32 iphlpapi)
endif()

include(GNUInstallDirs)

# Control panel page, embedded into virgild.
set(VIRGIL_UI_HEADER ${CMAKE_BINARY_DIR}/generated/ui_html.h)
add_custom_command(
  OUTPUT ${VIRGIL_UI_HEADER}
  COMMAND ${CMAKE_COMMAND} -DIN=${CMAKE_SOURCE_DIR}/src/daemon/ui/index.html
          -DOUT=${VIRGIL_UI_HEADER} -DNAME=kUiHtml -P ${CMAKE_SOURCE_DIR}/cmake/embed.cmake
  DEPENDS ${CMAKE_SOURCE_DIR}/src/daemon/ui/index.html ${CMAKE_SOURCE_DIR}/cmake/embed.cmake
  COMMENT "Embedding control panel UI")

# App icon (branding/make_logo.py generates the files).

add_executable(virgild src/daemon/main.cpp src/daemon/awdl.cpp src/daemon/sleep_guard.cpp src/daemon/control.cpp src/daemon/diagnostics.cpp src/daemon/http_server.cpp src/daemon/remote_auth.cpp
                    ${VIRGIL_UI_HEADER})
target_include_directories(virgild PRIVATE ${CMAKE_BINARY_DIR}/generated)
target_compile_definitions(virgild PRIVATE VIRGIL_VERSION="${VIRGIL_VERSION_STRING}")
target_link_libraries(virgild PRIVATE virgil_net)
if(APPLE)
  target_link_libraries(virgild PRIVATE "-framework IOKit" "-framework CoreFoundation")
endif()

add_executable(virgil-latency-probe tools/virgil_latency_probe.cpp)
target_link_libraries(virgil-latency-probe PRIVATE virgil_client)

# Desktop audio for Audio Kolektyw Controller: the shared engine plus Core
# Audio process taps (macOS 14.2 or later for capture).
if(APPLE)
  enable_language(OBJCXX)
  set(VIRGIL_DESKTOP_AUDIO_SOURCES tools/control_common/desktop_audio_engine.cpp
                                   tools/control_common/desktop_audio_settings.cpp
                                   tools/control_mac/desktop_audio_coreaudio.mm)
  add_library(virgil_desktop_audio STATIC ${VIRGIL_DESKTOP_AUDIO_SOURCES})
  target_include_directories(virgil_desktop_audio PUBLIC tools/control_common)
  target_link_libraries(virgil_desktop_audio PUBLIC virgil_client ${CMAKE_DL_LIBS})
  if(APPLE)
    target_compile_options(virgil_desktop_audio PRIVATE $<$<COMPILE_LANGUAGE:OBJCXX>:-fobjc-arc>)
    target_link_libraries(virgil_desktop_audio PUBLIC "-framework CoreAudio" "-framework AppKit"
                          "-framework Foundation")
  endif()
endif()

# Audio Kolektyw Controller: opens the control panel (starts a portable virgild if needed).
if(APPLE)
  # Native menu bar app (AppKit).
  enable_language(OBJCXX)
  set_source_files_properties(branding/virgil.icns branding/virgil-256.png PROPERTIES
                              MACOSX_PACKAGE_LOCATION Resources)
  add_executable(virgil-control MACOSX_BUNDLE tools/control_mac/main.mm tools/control_mac/desktop_audio_mac.mm
                 tools/control_mac/windows_mac.mm tools/control_mac/updater_mac.mm
                 tools/control_common/api.cpp tools/control_common/settings_model.cpp tools/control_common/update_check.cpp
                 tools/control_common/diagnostics_model.cpp tools/control_common/config_model.cpp
                 tools/control_common/view.cpp branding/virgil.icns branding/virgil-256.png)
  target_include_directories(virgil-control PRIVATE tools/control_common tools/control_mac)
  target_compile_definitions(virgil-control PRIVATE VIRGIL_VERSION="${VIRGIL_VERSION_STRING}")
  target_compile_options(virgil-control PRIVATE $<$<COMPILE_LANGUAGE:OBJCXX>:-fobjc-arc>)
  target_link_libraries(virgil-control PRIVATE virgil_desktop_audio "-framework AppKit"
                        "-framework UserNotifications" "-framework CoreAudio")
  # CMake's default bundle Info.plist plus NSAudioCaptureUsageDescription
  # (desktop audio's process taps).
  set_target_properties(virgil-control PROPERTIES
    MACOSX_BUNDLE_INFO_PLIST ${CMAKE_SOURCE_DIR}/tools/control_mac/Info.plist.in
    MACOSX_BUNDLE_ICON_FILE virgil.icns
    OUTPUT_NAME "Audio Kolektyw Controller"
    MACOSX_BUNDLE_BUNDLE_NAME "Audio Kolektyw Controller"
    MACOSX_BUNDLE_GUI_IDENTIFIER pl.audiokolektyw.control
    MACOSX_BUNDLE_BUNDLE_VERSION ${PROJECT_VERSION}
    MACOSX_BUNDLE_SHORT_VERSION_STRING ${PROJECT_VERSION})
  target_link_libraries(virgil-control PRIVATE virgil_client)
endif()

install(TARGETS virgild virgil-latency-probe RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
if(APPLE)
  install(TARGETS virgil-control BUNDLE DESTINATION .)
endif()
install(FILES README.md LICENSE NOTICE.md config/virgil.conf.example DESTINATION ${CMAKE_INSTALL_DOCDIR})

# ---- drivers -----------------------------------------------------------------
if(VIRGIL_BUILD_COREAUDIO AND APPLE)
  add_subdirectory(drivers/coreaudio)
endif()

if(VIRGIL_BUILD_TESTS)
  enable_testing()
  add_subdirectory(tests)
endif()
