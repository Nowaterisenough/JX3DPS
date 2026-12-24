cmake_minimum_required(VERSION 3.16)

project(JX3DPSDesktop LANGUAGES CXX)

# Only the desktop application needs diagnostic logging. Keep the runtime,
# CLI, and browser builds independent of Qt and BqLog.
if(NOT EXISTS "${CMAKE_SOURCE_DIR}/3rd/bqlog/src/CMakeLists.txt")
    message(FATAL_ERROR "Initialize desktop logging with: git submodule update --init 3rd/bqlog")
endif()
block()
    set(BUILD_LIB_TYPE static_lib)
    set(APPLE_LIB_FORMAT a)
    set(BQ_WERROR OFF)
    add_subdirectory("${CMAKE_SOURCE_DIR}/3rd/bqlog/src" "${CMAKE_BINARY_DIR}/3rd/bqlog" EXCLUDE_FROM_ALL)
    # BqLog normally prints its platform banner before main(). Keep stdout
    # machine-readable for --update-identity and --pgo-workload.
    target_compile_definitions(BqLog PRIVATE BQ_TOOLS)
    set_target_properties(BqLog PROPERTIES ARCHIVE_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/lib")
endblock()

include(${CMAKE_SOURCE_DIR}/cmake/Version.cmake)
VERSION()

# 设置项目名称&版本
set(VERSION ${PROJECT_VERSION})

set(CMAKE_INCLUDE_CURRENT_DIR ON)

set(CMAKE_AUTOUIC ON)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)

include(${CMAKE_SOURCE_DIR}/cmake/Common.cmake)

# Add controls subdirectory
add_subdirectory(controls/frameless)
add_subdirectory(controls/theme)
add_subdirectory(controls/code_editor)
add_subdirectory(controls/timeline)
add_subdirectory(controls/player_state_panel)
add_subdirectory(controls/equipment_panel)

find_package(QT NAMES Qt6 REQUIRED COMPONENTS Widgets Network)
find_package(Qt6 6.12 REQUIRED COMPONENTS Widgets Network)
add_subdirectory("${CMAKE_SOURCE_DIR}/components/updates" "${CMAKE_BINARY_DIR}/components/updates")

include_directories(${CMAKE_CURRENT_SOURCE_DIR})

set(HEADER_FILES
    ${CMAKE_CURRENT_SOURCE_DIR}/controls/theme/magpie_shell.h
    ${CMAKE_CURRENT_SOURCE_DIR}/controls/theme/history_chart.h
    ${CMAKE_CURRENT_SOURCE_DIR}/game_icons.h
    ${CMAKE_CURRENT_SOURCE_DIR}/talent_panel.h
    ${CMAKE_CURRENT_SOURCE_DIR}/flow_timeline_editor.h
    ${CMAKE_CURRENT_SOURCE_DIR}/combat_history.h
    ${CMAKE_CURRENT_SOURCE_DIR}/history_panel.h
    ${CMAKE_CURRENT_SOURCE_DIR}/traced_rules.h
    ${CMAKE_CURRENT_SOURCE_DIR}/debug_session.h
    ${CMAKE_CURRENT_SOURCE_DIR}/debug_simulator.h
    ${CMAKE_CURRENT_SOURCE_DIR}/batch_worker.h
    ${CMAKE_CURRENT_SOURCE_DIR}/combat_event.h
    ${CMAKE_CURRENT_SOURCE_DIR}/buff_trace.h
    ${CMAKE_CURRENT_SOURCE_DIR}/buff_panel.h
    ${CMAKE_CURRENT_SOURCE_DIR}/macro_step.h
    ${CMAKE_CURRENT_SOURCE_DIR}/macro_trace_panel.h
    ${CMAKE_CURRENT_SOURCE_DIR}/macro_editor.h
    ${CMAKE_CURRENT_SOURCE_DIR}/macro_search_bar.h
    ${CMAKE_CURRENT_SOURCE_DIR}/simulation_result.h
    ${CMAKE_CURRENT_SOURCE_DIR}/results_panel.h
    ${CMAKE_CURRENT_SOURCE_DIR}/simulation_options.h
    ${CMAKE_CURRENT_SOURCE_DIR}/workbench.h
)

set(SOURCE_FILES
    ${CMAKE_CURRENT_SOURCE_DIR}/game_icons.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/talent_panel.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/flow_timeline_editor.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/combat_history.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/history_panel.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/desktop_data.qrc
    ${CMAKE_CURRENT_SOURCE_DIR}/debug_session.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/debug_simulator.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/batch_worker.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/buff_trace.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/buff_panel.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/macro_trace_panel.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/macro_editor.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/macro_search_bar.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/results_panel.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/fight_flame_graph.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/simulation_options.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/workbench.cpp
)

add_library(DesktopWorkbench STATIC ${HEADER_FILES} ${SOURCE_FILES})
target_sources(DesktopWorkbench PRIVATE encounter_panel.cpp encounter_panel.h overview.cpp overview.h application_log.cpp application_log.h combat_event_model.h)
target_link_libraries(DesktopWorkbench PRIVATE BqLog PUBLIC ReleaseWidgets)
target_sources(DesktopWorkbench PRIVATE release_updater.cpp portable_update.cpp)
set(_desktop_version "$ENV{JX3DPS_RELEASE_TAG}")
if(NOT _desktop_version)
    set(_desktop_version "${VERSION}")
endif()
if(NOT _desktop_version MATCHES "^v?[0-9]+(\\.[0-9]+)+$")
    # Custom tags may still be published. Only numeric stable releases are comparable.
    set(_desktop_version "${VERSION}")
endif()
set(_build_id "unsupported")
if(WIN32 AND CMAKE_SIZEOF_VOID_P EQUAL 8 AND NOT CMAKE_SYSTEM_PROCESSOR MATCHES "[Aa][Rr][Mm]|aarch64")
    if(CMAKE_CXX_COMPILER_ID STREQUAL "Clang")
        set(_build_id windows-x86_64-clang)
    elseif(MSVC)
        set(_build_id windows-x86_64-msvc)
    elseif(MINGW)
        set(_build_id windows-x86_64-gcc)
    endif()
elseif(APPLE AND CMAKE_SYSTEM_PROCESSOR MATCHES "arm64|aarch64" AND CMAKE_CXX_COMPILER_ID STREQUAL "AppleClang")
    set(_build_id macos-arm64-appleclang)
elseif(CMAKE_SYSTEM_NAME STREQUAL "Linux" AND CMAKE_SYSTEM_PROCESSOR MATCHES "x86_64|amd64" AND CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
    set(_build_id linux-x86_64-gcc)
endif()
if(DEFINED ENV{JX3DPS_BUILD_ID} AND NOT "$ENV{JX3DPS_BUILD_ID}" STREQUAL "${_build_id}")
    message(FATAL_ERROR "Release package and updater toolchain disagree: $ENV{JX3DPS_BUILD_ID} / ${_build_id}")
endif()
target_compile_definitions(DesktopWorkbench PRIVATE JX3DPS_RELEASE_TAG="${_desktop_version}" JX3DPS_BUILD_ID="${_build_id}")
target_include_directories(DesktopWorkbench PUBLIC ${CMAKE_SOURCE_DIR} ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(DesktopWorkbench PUBLIC jx3dps_engine_client Qt${QT_VERSION_MAJOR}::Widgets Frameless Theme CodeEditor Timeline PlayerStatePanel Resources EquipmentPanel Qt${QT_VERSION_MAJOR}::Network)
if(CMAKE_CXX_COMPILER_ID STREQUAL "MSVC" AND NOT "cxx_std_26" IN_LIST CMAKE_CXX_COMPILE_FEATURES)
    # MSVC exposes its current draft standard through /std:c++latest.
    target_compile_options(DesktopWorkbench PUBLIC /std:c++latest)
else()
    target_compile_features(DesktopWorkbench PUBLIC cxx_std_26)
endif()

set(JX3DPS_DESKTOP_PGO OFF CACHE STRING "GCC Release batch-worker PGO: OFF, GENERATE or USE")
set_property(CACHE JX3DPS_DESKTOP_PGO PROPERTY STRINGS OFF GENERATE USE)
if(NOT JX3DPS_DESKTOP_PGO STREQUAL "OFF")
    if(NOT CMAKE_CXX_COMPILER_ID STREQUAL "GNU" OR NOT JX3DPS_DESKTOP_PGO MATCHES "^(GENERATE|USE)$")
        message(FATAL_ERROR "Desktop PGO requires GCC and JX3DPS_DESKTOP_PGO=GENERATE or USE")
    endif()
    if(NOT CMAKE_CONFIGURATION_TYPES AND NOT CMAKE_BUILD_TYPE STREQUAL "Release")
        message(FATAL_ERROR "Desktop PGO requires a Release build")
    endif()
    if(JX3DPS_DESKTOP_PGO STREQUAL "GENERATE")
        set(_batch_pgo_flags -fprofile-generate -fprofile-update=atomic)
        target_link_options(DesktopWorkbench INTERFACE "$<$<CONFIG:Release>:-fprofile-generate>")
    else()
        set(_batch_pgo_flags -fprofile-use -fprofile-partial-training -Werror=missing-profile -Werror=coverage-mismatch)
    endif()
    set_property(SOURCE "${CMAKE_SOURCE_DIR}/src/engine/engine.cpp" TARGET_DIRECTORY JX3DPS APPEND PROPERTY COMPILE_OPTIONS "$<$<CONFIG:Release>:${_batch_pgo_flags}>")
    if(JX3DPS_DESKTOP_PGO STREQUAL "GENERATE")
        target_link_options(JX3DPS INTERFACE "$<$<CONFIG:Release>:-fprofile-generate>")
    endif()
    set_property(SOURCE batch_worker.cpp APPEND PROPERTY COMPILE_OPTIONS "$<$<CONFIG:Release>:${_batch_pgo_flags}>")
endif()
if(JX3DPS_DESKTOP_TESTS)
    find_package(Qt${QT_VERSION_MAJOR} REQUIRED COMPONENTS Test)
    add_executable(application_log_tests ${CMAKE_SOURCE_DIR}/tests/desktop/application_log_tests.cpp)
    target_link_libraries(application_log_tests PRIVATE DesktopWorkbench)
    add_test(NAME desktop_logging COMMAND application_log_tests)
    add_executable(desktop_tests ${CMAKE_SOURCE_DIR}/tests/desktop/desktop_tests.cpp)
    target_link_libraries(desktop_tests PRIVATE DesktopWorkbench Qt${QT_VERSION_MAJOR}::Test)
    add_test(NAME desktop_tests COMMAND desktop_tests -platform offscreen)
    add_executable(update_tests ${CMAKE_SOURCE_DIR}/components/updates/tests/update_tests.cpp)
    target_link_libraries(update_tests PRIVATE ReleaseWidgets Qt6::Test)
    add_test(NAME desktop_updates COMMAND update_tests -platform offscreen)
    set_tests_properties(desktop_tests PROPERTIES TIMEOUT 180)
endif()

if(${QT_VERSION_MAJOR} GREATER_EQUAL 6)
    qt_add_executable(${PROJECT_NAME}
        MANUAL_FINALIZATION
        ${CMAKE_CURRENT_SOURCE_DIR}/main.cpp
        ${CMAKE_SOURCE_DIR}/data/win32app_icon.rc
    )
else()
    add_executable(${PROJECT_NAME}
        ${CMAKE_CURRENT_SOURCE_DIR}/main.cpp
        ${CMAKE_SOURCE_DIR}/data/win32app_icon.rc
    )
endif(${QT_VERSION_MAJOR} GREATER_EQUAL 6)

if(${QT_VERSION_MAJOR} EQUAL 6)
    qt_finalize_executable(${PROJECT_NAME})
endif()

option(JX3DPS_DESKTOP_WORKLOAD "Enable the desktop PGO training and timing entry point" OFF)
if(JX3DPS_DESKTOP_WORKLOAD)
    target_sources(${PROJECT_NAME} PRIVATE ${CMAKE_SOURCE_DIR}/tests/performance/desktop_pgo_workload.cpp)
    target_compile_definitions(${PROJECT_NAME} PRIVATE JX3DPS_DESKTOP_WORKLOAD)
    file(GENERATE OUTPUT "${CMAKE_BINARY_DIR}/desktop-workload-$<CONFIG>.txt" CONTENT "$<TARGET_FILE:${PROJECT_NAME}>")
    if(JX3DPS_DESKTOP_TESTS)
        add_test(NAME desktop_school_catalog COMMAND ${PROJECT_NAME} --pgo-workload --list-schools)
        set_tests_properties(desktop_school_catalog PROPERTIES PASS_REGULAR_EXPRESSION "^[{]" FAIL_REGULAR_EXPRESSION "\\[Bq\\]")
    endif()
endif()

target_link_libraries(${PROJECT_NAME} PRIVATE
    Qt${QT_VERSION_MAJOR}::Widgets
    Qt${QT_VERSION_MAJOR}::Network
    Frameless
    Theme
    CodeEditor
    Timeline
    PlayerStatePanel
    EquipmentPanel
    Resources
    DesktopWorkbench
)

target_include_directories(${PROJECT_NAME} PRIVATE
    ${CMAKE_SOURCE_DIR}/src
)

set(APP_NAME "JX3DPS Desktop")

if(NOT APPLE)
    set_target_properties(${PROJECT_NAME} PROPERTIES
        OUTPUT_NAME ${APP_NAME}
    )
endif()

set_target_properties(${PROJECT_NAME} PROPERTIES
    MACOSX_BUNDLE_GUI_IDENTIFIER "my.example.com"
    MACOSX_BUNDLE_BUNDLE_VERSION "${PROJECT_VERSION}"
    MACOSX_BUNDLE_SHORT_VERSION_STRING "${PROJECT_VERSION_MAJOR}.${PROJECT_VERSION_MINOR}"
    MACOSX_BUNDLE TRUE
    WIN32_EXECUTABLE TRUE
    FOLDER app
)

install(TARGETS ${PROJECT_NAME}
    RUNTIME DESTINATION ${PROJECT_NAME}/bin
    BUNDLE DESTINATION ${PROJECT_NAME}/bin
)

# Keep the last synchronized 魔盒 snapshot beside the desktop binary. The
# application never downloads data during simulation; it only refreshes this
# file through tools/sync_jx3box_data.ps1.
install(DIRECTORY ${CMAKE_SOURCE_DIR}/data/jx3box
    DESTINATION ${PROJECT_NAME}/data
)

if(WIN32)
    get_target_property(_qmake_executable Qt${QT_VERSION_MAJOR}::qmake IMPORTED_LOCATION)
    get_filename_component(_qt_bin_dir "${_qmake_executable}" DIRECTORY)
    find_program(DEPLOYQT_EXECUTABLE NAMES windeployqt HINTS "${_qt_bin_dir}")
    if(NOT DEPLOYQT_EXECUTABLE)
        message(FATAL_ERROR "windeployqt is required to deploy the desktop application")
    endif()

    get_filename_component(_compiler_bin_dir "${CMAKE_CXX_COMPILER}" DIRECTORY)
    set(_runtime_scan_args)
    if(MINGW)
        list(APPEND _runtime_scan_args
            "-DCMAKE_GET_RUNTIME_DEPENDENCIES_PLATFORM=windows+pe"
            "-DCMAKE_GET_RUNTIME_DEPENDENCIES_TOOL=objdump"
            "-DCMAKE_GET_RUNTIME_DEPENDENCIES_COMMAND=${CMAKE_OBJDUMP}"
        )
    endif()
    set(_runtime_deploy_script "${CMAKE_SOURCE_DIR}/cmake/DeployWindowsRuntime.cmake")
    set_property(TARGET ${PROJECT_NAME} APPEND PROPERTY LINK_DEPENDS "${_runtime_deploy_script}")

    add_custom_command(TARGET ${PROJECT_NAME}
        POST_BUILD
        COMMAND "${DEPLOYQT_EXECUTABLE}"
        --verbose 1
        --no-compiler-runtime
        --translations zh_CN
        "$<IF:$<CONFIG:Debug>,--debug,--release>"
        "$<TARGET_FILE:${PROJECT_NAME}>"
        COMMAND "${CMAKE_COMMAND}"
            "-DRUNTIME_APPLICATION=$<TARGET_FILE:${PROJECT_NAME}>"
            "-DRUNTIME_QT_BIN_DIR=${_qt_bin_dir}"
            "-DRUNTIME_COMPILER_BIN_DIR=${_compiler_bin_dir}"
            ${_runtime_scan_args}
            -P "${_runtime_deploy_script}"
        VERBATIM
    )
endif()

add_subdirectory("${CMAKE_SOURCE_DIR}/src/raid" "${CMAKE_BINARY_DIR}/src/raid")
target_sources(DesktopWorkbench PRIVATE raid/raid_page.cpp raid/raid_page.h raid/raid_widgets.h raid/raid_views.cpp raid/raid_edit.cpp raid/raid_loadout.cpp raid/raid_loadout.h)
target_link_libraries(DesktopWorkbench PUBLIC jx3dps_raid)
