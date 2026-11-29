cmake_minimum_required(VERSION 3.16)
project(PS5Buddy VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# Static MSVC CRT (/MT) so ps5buddy.exe has zero external vcruntime140.dll dependencies on PS5 prospero-win!
if(MSVC)
    set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
endif()

option(PS5BUDDY_BUILD_TESTS "Build unit and integration tests" ON)
option(PS5BUDDY_USE_ALSA "Enable ALSA audio backend on Linux" ON)
option(PS5BUDDY_WITH_LIBSPEECH "Link directly against nyosegawa/speech.cpp C API (optional)" OFF)

add_library(ps5buddy_core STATIC
    src/resampler.cpp
    src/vad.cpp
    src/dualsense_hid.cpp
    src/audio_device.cpp
    src/memory_watchdog.cpp
    src/ws_client.cpp
    src/http_client.cpp
    src/vk_shim.cpp
    src/local_llm.cpp
    src/local_tts.cpp
    src/backend_remote.cpp
    src/backend_local.cpp
    src/backend_embedded.cpp
    src/backend_cascade.cpp
    src/backend_forward.cpp
    src/backend_loopback.cpp
    src/hud_window.cpp
    src/i18n.cpp
    src/qr_code.cpp
    src/model_manager.cpp
    src/web_call_server.cpp
    src/daemon.cpp
)

target_include_directories(ps5buddy_core PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/include
)

if(WIN32)
    target_compile_definitions(ps5buddy_core PUBLIC WIN32_LEAN_AND_MEAN NOMINMAX _CRT_SECURE_NO_WARNINGS)
    target_link_libraries(ps5buddy_core PUBLIC ws2_32 winmm hid setupapi psapi user32 gdi32)
    if(MSVC)
        target_compile_options(ps5buddy_core PRIVATE /W4)
    endif()
else()
    find_package(Threads REQUIRED)
    target_link_libraries(ps5buddy_core PUBLIC Threads::Threads)
    target_compile_options(ps5buddy_core PRIVATE -Wall -Wextra -Wpedantic)
    if(CMAKE_SYSTEM_NAME STREQUAL "Linux" AND PS5BUDDY_USE_ALSA)
        find_package(ALSA QUIET)
        if(ALSA_FOUND)
            target_compile_definitions(ps5buddy_core PRIVATE PS5BUDDY_USE_ALSA=1)
            target_include_directories(ps5buddy_core PRIVATE ${ALSA_INCLUDE_DIRS})
            target_link_libraries(ps5buddy_core PUBLIC ${ALSA_LIBRARIES})
        else()
            message(STATUS "ALSA not found; Linux build will fall back to null audio unless libasound2-dev is installed.")
        endif()
    endif()
endif()

if(PS5BUDDY_WITH_LIBSPEECH)
    target_compile_definitions(ps5buddy_core PRIVATE PS5BUDDY_WITH_LIBSPEECH=1)
endif()

add_executable(ps5buddy src/main.cpp)
target_link_libraries(ps5buddy PRIVATE ps5buddy_core)

if(PS5BUDDY_BUILD_TESTS)
    enable_testing()
    add_executable(ps5buddy_tests tests/unit_tests.cpp)
    target_link_libraries(ps5buddy_tests PRIVATE ps5buddy_core)
    add_test(NAME ps5buddy_unit_and_integration COMMAND ps5buddy_tests)
endif()
