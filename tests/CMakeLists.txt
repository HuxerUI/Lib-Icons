cmake_minimum_required(VERSION 3.20)

if (CMAKE_SOURCE_DIR STREQUAL CMAKE_CURRENT_SOURCE_DIR)
    project(lib_icons_tests LANGUAGES CXX)
    set(CMAKE_CXX_STANDARD 20)
    set(CMAKE_CXX_STANDARD_REQUIRED ON)
    set(CMAKE_CXX_EXTENSIONS OFF)

    if (NOT TARGET HuxerUI::huxerui AND NOT TARGET HuxerUI::huxerui_static)
        find_package(HuxerUI CONFIG REQUIRED COMPONENTS static testing HINTS "$ENV{HUXERUI_HOME}")
    endif ()
    add_subdirectory(.. lib_icons)
    enable_testing()
endif ()

if (ANDROID)
    if (TARGET HuxerUI::huxerui_static)
        set(ICONS_TEST_FRAMEWORK HuxerUI::huxerui_static)
    else ()
        set(ICONS_TEST_FRAMEWORK HuxerUI::huxerui)
    endif ()
elseif (TARGET HuxerUI::huxerui_static)
    set(ICONS_TEST_FRAMEWORK HuxerUI::huxerui_static)
else ()
    set(ICONS_TEST_FRAMEWORK HuxerUI::huxerui)
endif ()

if ((ANDROID OR APPLE OR EMSCRIPTEN OR WIN32 OR CMAKE_SYSTEM_NAME STREQUAL "Linux") AND NOT TARGET HuxerUI::testing)
    find_package(HuxerUI CONFIG QUIET COMPONENTS static testing HINTS "${HUXERUI_HOME}" "$ENV{HUXERUI_HOME}")
endif ()

function(_icons_configure_test_target target_name)
    target_compile_features(${target_name} PRIVATE cxx_std_20)
    set_target_properties(${target_name} PROPERTIES CXX_EXTENSIONS OFF)
    if (WIN32)
        target_compile_definitions(${target_name} PRIVATE NOMINMAX)
    endif ()
    if (EMSCRIPTEN)
        target_link_options(${target_name} PRIVATE
                "-sALLOW_MEMORY_GROWTH=1"
                "-sEXPORTED_FUNCTIONS=['_main']"
                "-sMODULARIZE=1"
                "-sEXPORT_ES6=1"
        )
        set_target_properties(${target_name} PROPERTIES SUFFIX ".js")
    endif ()
endfunction()

add_executable(icons_contract_tests icons_contract_tests.cpp)
target_link_libraries(icons_contract_tests PRIVATE HuxerUI::Icons ${ICONS_TEST_FRAMEWORK})
_icons_configure_test_target(icons_contract_tests)

add_executable(icons_size_probe size_probe.cpp)
target_link_libraries(icons_size_probe PRIVATE HuxerUI::Icons ${ICONS_TEST_FRAMEWORK})
_icons_configure_test_target(icons_size_probe)
if (COMMAND _huxerui_configure_optimization)
    _huxerui_configure_optimization(icons_size_probe)
endif ()

if (TARGET HuxerUI::testing)
    add_executable(icons_ui_tests icons_ui_tests.cpp)
    target_link_libraries(icons_ui_tests PRIVATE HuxerUI::Icons ${ICONS_TEST_FRAMEWORK} HuxerUI::testing)
    _icons_configure_test_target(icons_ui_tests)
    if (COMMAND huxerui_enable_codegen)
        huxerui_enable_codegen(icons_ui_tests)
    endif ()
endif ()

if (EMSCRIPTEN)
    configure_file(web_tests.html "${CMAKE_CURRENT_BINARY_DIR}/web_tests.html" COPYONLY)
    configure_file(web_runner.cjs "${CMAKE_CURRENT_BINARY_DIR}/web_runner.cjs" COPYONLY)
    find_program(ICONS_NODE_EXECUTABLE node)
    if (ICONS_NODE_EXECUTABLE)
        add_test(NAME icons_web_contract
                COMMAND "${ICONS_NODE_EXECUTABLE}" "${CMAKE_CURRENT_BINARY_DIR}/web_runner.cjs"
                        "${CMAKE_CURRENT_BINARY_DIR}/icons_contract_tests.js")
        add_test(NAME icons_web_size_probe
                COMMAND "${ICONS_NODE_EXECUTABLE}" "${CMAKE_CURRENT_BINARY_DIR}/web_runner.cjs"
                        "${CMAKE_CURRENT_BINARY_DIR}/icons_size_probe.js")
        if (TARGET icons_ui_tests)
            add_test(NAME icons_web_ui
                    COMMAND "${ICONS_NODE_EXECUTABLE}" "${CMAKE_CURRENT_BINARY_DIR}/web_runner.cjs"
                            "${CMAKE_CURRENT_BINARY_DIR}/icons_ui_tests.js")
        endif ()
    endif ()
elseif (NOT ANDROID AND NOT IOS)
    add_test(NAME icons_contract COMMAND icons_contract_tests)
    add_test(NAME icons_size_probe_run COMMAND icons_size_probe)
    if (TARGET icons_ui_tests)
        add_test(NAME icons_ui COMMAND icons_ui_tests)
    endif ()
    add_test(NAME icons_dead_stripping
            COMMAND ${CMAKE_COMMAND}
                    "-DPROBE_BINARY=$<TARGET_FILE:icons_size_probe>"
                    "-DFULL_BINARY=$<TARGET_FILE:icons_contract_tests>"
                    "-DBUILD_CONFIG=$<CONFIG>"
                    -P "${CMAKE_CURRENT_SOURCE_DIR}/verify_dead_stripping.cmake")
endif ()
