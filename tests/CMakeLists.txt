add_executable(virgil_unit_tests unit_tests.cpp ${CMAKE_SOURCE_DIR}/src/daemon/diagnostics.cpp
               ${CMAKE_SOURCE_DIR}/src/daemon/remote_auth.cpp
               ${CMAKE_SOURCE_DIR}/tools/control_common/api.cpp
               ${CMAKE_SOURCE_DIR}/tools/control_common/settings_model.cpp ${CMAKE_SOURCE_DIR}/tools/control_common/update_check.cpp
               ${CMAKE_SOURCE_DIR}/tools/control_common/diagnostics_model.cpp
               ${CMAKE_SOURCE_DIR}/tools/control_common/config_model.cpp
               ${CMAKE_SOURCE_DIR}/tools/control_common/desktop_audio_settings.cpp
               ${CMAKE_SOURCE_DIR}/tools/control_common/view.cpp)
target_include_directories(virgil_unit_tests PRIVATE ${CMAKE_SOURCE_DIR}/src/daemon
                           ${CMAKE_SOURCE_DIR}/tools/control_common)
target_link_libraries(virgil_unit_tests PRIVATE virgil_net)
add_test(NAME unit COMMAND virgil_unit_tests)

# Desktop audio engine (Linux / macOS engine; built everywhere) against a fake
# sound system and an in-process Audio Kolektyw engine.
add_executable(virgil_desktop_audio_test desktop_audio_test.cpp
               ${CMAKE_SOURCE_DIR}/tools/control_common/desktop_audio_engine.cpp
               ${CMAKE_SOURCE_DIR}/tools/control_common/desktop_audio_settings.cpp)
target_include_directories(virgil_desktop_audio_test PRIVATE ${CMAKE_SOURCE_DIR}/tools/control_common)
target_link_libraries(virgil_desktop_audio_test PRIVATE virgil_net)
add_test(NAME desktop_audio COMMAND virgil_desktop_audio_test)

# macOS: the Core Audio backend lists devices and apps, reports what the OS
# version allows and opens / closes a render stream (skipped without a
# device). Creates no process tap (that would need the recording permission).
if(TARGET virgil_desktop_audio AND APPLE)
  add_executable(virgil_desktop_audio_coreaudio_test desktop_audio_coreaudio_test.cpp)
  target_link_libraries(virgil_desktop_audio_coreaudio_test PRIVATE virgil_desktop_audio)
  add_test(NAME desktop_audio_coreaudio COMMAND virgil_desktop_audio_coreaudio_test)
endif()

add_executable(virgil_loopback_test loopback_test.cpp)
target_link_libraries(virgil_loopback_test PRIVATE virgil_net)
add_test(NAME loopback COMMAND virgil_loopback_test)


# End-to-end helper for tests/e2e_netns.sh (two daemons, one test network).
add_executable(virgil_tone tone_tool.cpp)
target_link_libraries(virgil_tone PRIVATE virgil_client)

# Windows: checks desktop audio capture (WASAPI loopback, process loopback) on a
# PC without Audio Kolektyw; writes a WAV file. Not installed.
# (built from the top-level CMakeLists.txt, so release builds include it)
