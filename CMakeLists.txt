cmake_minimum_required(VERSION 3.25)
project(M1Arc VERSION 1.1.2 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
if(MSVC)
    add_compile_options(/utf-8)
endif()
include(FetchContent)

# Temporary 2.51 SDK candidate from upstream RED4ext.SDK PR #241.
# The old CGlobalFunction constructor was inlined in 2.51; the full SDK
# patch is required, not just a runtime override. Pin the reviewed candidate
# by commit, never a moving branch. Replace with official SDK after validation.
set(RED4EXT_HEADER_ONLY ON CACHE BOOL "" FORCE)
set(RED4EXT_INSTALL OFF CACHE BOOL "" FORCE)
FetchContent_Declare(
    red4ext_sdk
    GIT_REPOSITORY https://github.com/alphanin9/RED4ext.SDK.git
    GIT_TAG b7dcc7406965258dcf65539e6a753c4b910b94e6
)
FetchContent_Declare(
    nlohmann_json
    GIT_REPOSITORY https://github.com/nlohmann/json.git
    GIT_TAG v3.11.3
)
# Match the verified m1core/core renderer's 1.91.1 docking API.
# Its Win32 and DX12 backend implementations are preserved under src/backends.
FetchContent_Declare(
    imgui
    GIT_REPOSITORY https://github.com/ocornut/imgui.git
    GIT_TAG v1.91.1-docking
)
FetchContent_MakeAvailable(red4ext_sdk nlohmann_json imgui)

add_library(m1arc_imgui STATIC
    "${imgui_SOURCE_DIR}/imgui.cpp"
    "${imgui_SOURCE_DIR}/imgui_draw.cpp"
    "${imgui_SOURCE_DIR}/imgui_tables.cpp"
    "${imgui_SOURCE_DIR}/imgui_widgets.cpp"
    src/backends/win32.cpp
    src/backends/dx12.cpp
)
target_include_directories(m1arc_imgui PUBLIC
    "${imgui_SOURCE_DIR}" "${imgui_SOURCE_DIR}/backends"
    "${CMAKE_CURRENT_SOURCE_DIR}/src")
target_compile_definitions(m1arc_imgui PRIVATE
    WIN32_LEAN_AND_MEAN NOMINMAX)
target_link_libraries(m1arc_imgui PUBLIC
    d3d12 dxgi d3dcompiler dwmapi imm32 user32)

add_library(m1arc_state STATIC src/state.cpp)
target_include_directories(m1arc_state PUBLIC src)
target_link_libraries(m1arc_state PUBLIC nlohmann_json::nlohmann_json)
target_compile_definitions(m1arc_state PUBLIC WIN32_LEAN_AND_MEAN NOMINMAX
    M1ARC_BUILD_VERSION="${PROJECT_VERSION}"
    M1ARC_VERSION_MAJOR=${PROJECT_VERSION_MAJOR}
    M1ARC_VERSION_MINOR=${PROJECT_VERSION_MINOR}
    M1ARC_VERSION_PATCH=${PROJECT_VERSION_PATCH})

add_library(m1arc_registry STATIC src/registry.cpp src/mod_manifest.cpp)
target_include_directories(m1arc_registry PUBLIC src)
target_link_libraries(m1arc_registry PUBLIC m1arc_state)

add_library(m1arc_localization STATIC src/localization.cpp)
target_include_directories(m1arc_localization PUBLIC src)
target_link_libraries(m1arc_localization PUBLIC m1arc_registry)

option(M1ARC_ENABLE_DEV_PREVIEW "Compile development-only UI fixtures" OFF)

if(WIN32)
    add_library(m1arc_controller STATIC src/controller_session.cpp)
    target_include_directories(m1arc_controller PUBLIC src)
    target_compile_definitions(m1arc_controller PUBLIC WIN32_LEAN_AND_MEAN NOMINMAX)

    add_library(m1arc_overlay STATIC
        src/graphics.cpp
        src/presentation_hooks.cpp
        src/input.cpp
        src/gamepad_win32.cpp
        src/ui.cpp
        src/fonts.cpp
    )
    target_link_libraries(m1arc_overlay PUBLIC
        m1arc_controller m1arc_localization RED4ext::SDK m1arc_imgui
        d3d12 dxgi user32 shell32)
    target_compile_definitions(m1arc_overlay PUBLIC
        WIN32_LEAN_AND_MEAN NOMINMAX UNICODE _UNICODE RED4EXT_HEADER_ONLY)
    if(M1ARC_ENABLE_DEV_PREVIEW)
        target_compile_definitions(m1arc_overlay PRIVATE M1ARC_ENABLE_DEV_PREVIEW=1)
    endif()

    add_library(m1arc SHARED src/plugin.cpp src/mouse_click.cpp src/breach_select.cpp)
    target_link_libraries(m1arc PRIVATE m1arc_overlay version advapi32)
    if(M1ARC_ENABLE_DEV_PREVIEW)
        target_compile_definitions(m1arc PRIVATE M1ARC_ENABLE_DEV_PREVIEW=1)
    endif()
    set_target_properties(m1arc PROPERTIES OUTPUT_NAME "m1arc" PREFIX "")
endif()

option(M1ARC_BUILD_STANDALONE_TOOLS "Build Windows development test applications" OFF)
if(WIN32 AND M1ARC_BUILD_STANDALONE_TOOLS)
    add_executable(m1arc_dx12_integration tests/dx12_integration.cpp)
    target_link_libraries(m1arc_dx12_integration PRIVATE m1arc_overlay)

    add_executable(m1arc_controller_simulator tests/controller_simulator.cpp
        "${imgui_SOURCE_DIR}/backends/imgui_impl_dx11.cpp")
    target_link_libraries(m1arc_controller_simulator PRIVATE m1arc_controller m1arc_imgui d3d11)
    target_compile_definitions(m1arc_controller_simulator PRIVATE UNICODE _UNICODE)
endif()

include(CTest)
if(BUILD_TESTING)
    if(TARGET m1arc_dx12_integration)
        add_test(NAME dx12_integration COMMAND m1arc_dx12_integration)
        set_tests_properties(dx12_integration PROPERTIES TIMEOUT 60)
        add_test(NAME controller_simulator COMMAND m1arc_controller_simulator --self-test)
        set_tests_properties(controller_simulator PROPERTIES TIMEOUT 30)
    endif()
    add_executable(m1arc_toast_queue_tests tests/toast_queue_tests.cpp)
    target_include_directories(m1arc_toast_queue_tests PRIVATE src)
    add_test(NAME toast_queue COMMAND m1arc_toast_queue_tests)
    add_executable(m1arc_graphics_retry_tests tests/graphics_retry_tests.cpp)
    target_include_directories(m1arc_graphics_retry_tests PRIVATE src)
    add_test(NAME graphics_retry COMMAND m1arc_graphics_retry_tests)
    if(WIN32)
        add_executable(m1arc_dx12_smoke_tests tests/dx12_smoke_tests.cpp)
        target_link_libraries(m1arc_dx12_smoke_tests PRIVATE m1arc_imgui)
        target_compile_definitions(m1arc_dx12_smoke_tests PRIVATE WIN32_LEAN_AND_MEAN NOMINMAX)
        add_test(NAME dx12_smoke COMMAND m1arc_dx12_smoke_tests)
        set_tests_properties(dx12_smoke PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 60)
    endif()
    add_executable(m1arc_upgrade_tests tests/upgrade_tests.cpp)
    target_link_libraries(m1arc_upgrade_tests PRIVATE m1arc_state)
    add_test(NAME upgrade COMMAND m1arc_upgrade_tests)
    add_executable(m1arc_menu_shortcut_tests tests/menu_shortcut_tests.cpp)
    target_include_directories(m1arc_menu_shortcut_tests PRIVATE src)
    add_test(NAME menu_shortcut COMMAND m1arc_menu_shortcut_tests)
    add_executable(m1arc_controller_shortcut_tests tests/controller_shortcut_tests.cpp)
    target_include_directories(m1arc_controller_shortcut_tests PRIVATE src)
    add_test(NAME controller_shortcut COMMAND m1arc_controller_shortcut_tests)
    if(WIN32)
        add_executable(m1arc_gamepad_navigation_tests tests/gamepad_navigation_tests.cpp)
        target_link_libraries(m1arc_gamepad_navigation_tests PRIVATE m1arc_imgui)
        target_compile_definitions(m1arc_gamepad_navigation_tests PRIVATE WIN32_LEAN_AND_MEAN NOMINMAX)
        add_test(NAME gamepad_navigation COMMAND m1arc_gamepad_navigation_tests)

        # Reuse the working m1core click tests with a replaceable backend.
        # This target never clicks the OS cursor while running in CI.
        add_executable(m1arc_mouse_click_tests
            tests/mouse_click_tests.cpp src/mouse_click.cpp)
        target_include_directories(m1arc_mouse_click_tests PRIVATE src)
        target_compile_definitions(m1arc_mouse_click_tests PRIVATE
            M1ARC_MOUSE_CLICK_STANDALONE_TEST WIN32_LEAN_AND_MEAN NOMINMAX)
        target_link_libraries(m1arc_mouse_click_tests PRIVATE user32)
        add_test(NAME mouse_click COMMAND m1arc_mouse_click_tests)
    endif()

    add_executable(m1arc_disk_logs_tests tests/disk_logs_tests.cpp)
    target_include_directories(m1arc_disk_logs_tests PRIVATE src)
    add_test(NAME disk_logs COMMAND m1arc_disk_logs_tests)
    add_executable(m1arc_mod_logs_tests tests/mod_logs_tests.cpp)
    target_link_libraries(m1arc_mod_logs_tests PRIVATE m1arc_registry)
    add_test(NAME mod_logs COMMAND m1arc_mod_logs_tests)

    add_executable(m1arc_registry_tests tests/registry_tests.cpp)
    target_link_libraries(m1arc_registry_tests PRIVATE m1arc_registry)
    add_test(NAME registry COMMAND m1arc_registry_tests)

    add_executable(m1arc_manifest_tests tests/mod_manifest_tests.cpp)
    target_link_libraries(m1arc_manifest_tests PRIVATE m1arc_registry)
    add_test(NAME manifests COMMAND m1arc_manifest_tests)

    add_executable(m1arc_dev_fixture_tests tests/dev_fixture_tests.cpp)
    target_link_libraries(m1arc_dev_fixture_tests PRIVATE m1arc_registry)
    add_test(NAME dev_fixture COMMAND m1arc_dev_fixture_tests)

    add_executable(m1arc_localization_tests tests/localization_tests.cpp)
    target_link_libraries(m1arc_localization_tests PRIVATE m1arc_localization)
    add_test(NAME localization COMMAND m1arc_localization_tests)

    add_executable(m1arc_state_tests tests/state_tests.cpp)
    target_link_libraries(m1arc_state_tests PRIVATE m1arc_state)
    add_test(NAME persistence COMMAND m1arc_state_tests)
endif()
