cmake_minimum_required(VERSION 3.28)

project(NopeUI VERSION 0.0.0.0 LANGUAGES CXX C)

# The shipped DLL must not need the VC++ redistributable, so every target links
# the static CRT. Mixing runtimes across the static libraries and the DLL would
# give each module its own heap.
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(MSVC)
    add_compile_options(/W4 /WX /permissive- /utf-8)
else()
    add_compile_options(-Wall -Wextra -Wpedantic -Werror)
endif()

# Code analysis is a separate build: /analyze is slow and its findings are
# reported as warnings, so -WX is turned off to collect the whole set in one
# pass instead of stopping at the first hit.
option(NOPEUI_ANALYZE "Run the MSVC code analysis pass" OFF)
if(NOPEUI_ANALYZE AND MSVC)
    add_compile_options(/analyze /WX-)
endif()

# The XAML layer is an optional C++ layer on top of controls: a host that builds
# its tree in code can leave it out, and the C ABI never needs it.
option(NOPEUI_BUILD_MARKUP "Build the XAML markup layer" ON)

add_library(nopeui_base STATIC
    src/base/diagnostic.cpp
    src/base/diagnostic_crash.cpp
    src/base/diagnostic_environment.cpp
    src/base/diagnostic_log.cpp
    src/base/diagnostic_watchdog.cpp
    src/base/diagnostic_archive.cpp
    src/base/strings.cpp
    src/base/version.cpp
)

target_link_libraries(nopeui_base PRIVATE dbghelp psapi user32)

target_include_directories(nopeui_base PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/include
)

target_compile_features(nopeui_base PUBLIC cxx_std_20)

add_library(nopeui_theme STATIC
    src/theme/theme.cpp
)

# Only nopeui_base is a public link: it owns the shared include directory.
# Every other module link is private, so a dependency does not leak its
# interface to consumers; static linking still resolves the symbols.
target_link_libraries(nopeui_theme PUBLIC nopeui_base PRIVATE advapi32)
target_compile_features(nopeui_theme PUBLIC cxx_std_20)

add_library(nopeui_layout STATIC
    src/layout/attached.cpp
    src/layout/element.cpp
    src/layout/element_properties.cpp
    src/layout/element_styles.cpp
    src/layout/property_store.cpp
    src/layout/style.cpp
)

target_link_libraries(nopeui_layout PUBLIC nopeui_base PRIVATE nopeui_theme)
target_compile_features(nopeui_layout PUBLIC cxx_std_20)

add_library(nopeui_a11y STATIC
    src/a11y/automation.cpp
    src/a11y/automation_menu.cpp
    src/a11y/automation_text.cpp
    src/a11y/automation_window.cpp
)

target_link_libraries(nopeui_a11y
    PUBLIC nopeui_base
    PRIVATE nopeui_layout uiautomationcore oleaut32 ole32
)
target_compile_features(nopeui_a11y PUBLIC cxx_std_20)

add_library(nopeui_platform STATIC
    src/platform/host/loop.cpp
    src/platform/present/window_graphics.cpp
    src/platform/present/window_graphics_commit.cpp
    src/platform/present/window_graphics_render.cpp
    src/platform/present/window_graphics_state.cpp
    src/platform/present/window_graphics_surface.cpp
    src/platform/text_input_imm32.cpp
    src/platform/window.cpp
    src/platform/window_focus.cpp
    src/platform/window_input.cpp
    src/platform/window_popup.cpp
    src/platform/window_proc.cpp
    src/platform/window_render.cpp
    src/platform/window_resize.cpp
)

target_link_libraries(nopeui_platform
    PUBLIC nopeui_base
    PRIVATE nopeui_theme user32 d3d11 dxgi d2d1 dcomp dwrite dwmapi imm32 uiautomationcore oleaut32 nopeui_graphics nopeui_layout nopeui_controls nopeui_a11y
)
target_compile_features(nopeui_platform PUBLIC cxx_std_20)

add_library(nopeui_graphics STATIC
    src/graphics/hardware.cpp
    src/graphics/image.cpp
    src/graphics/offscreen.cpp
    src/graphics/scene.cpp
    src/graphics/text.cpp
)

target_link_libraries(nopeui_graphics
    PUBLIC nopeui_base
    PRIVATE d2d1 d3d11 dwrite dxgi windowscodecs ole32
)
target_compile_features(nopeui_graphics PUBLIC cxx_std_20)

add_library(nopeui_controls STATIC
    src/controls/border.cpp
    src/controls/button.cpp
    src/controls/canvas.cpp
    src/controls/check_box.cpp
    src/controls/combo_box.cpp
    src/controls/content_presenter.cpp
    src/controls/content_dialog.cpp
    src/controls/context_menu.cpp
    src/controls/dock_panel.cpp
    src/controls/flex_panel.cpp
    src/controls/fluid_grid.cpp
    src/controls/flyout.cpp
    src/controls/grid.cpp
    src/controls/image.cpp
    src/controls/info_bar.cpp
    src/controls/label.cpp
    src/controls/list_box.cpp
    src/controls/list_box_item.cpp
    src/controls/list_view.cpp
    src/controls/list_view_header.cpp
    src/controls/menu_bar.cpp
    src/controls/progress_bar.cpp
    src/controls/radio_button.cpp
    src/controls/scroll_viewer.cpp
    src/controls/scroll_viewer_input.cpp
    src/controls/scroll_viewer_render.cpp
    src/controls/slider.cpp
    src/controls/stack_panel.cpp
    src/controls/text_box.cpp
    src/controls/text_box_edit.cpp
    src/controls/text_box_render.cpp
    src/controls/toggle_button.cpp
    src/controls/toggle_switch.cpp
    src/controls/tooltip.cpp
    src/controls/virtualizing_panel.cpp
)

target_link_libraries(nopeui_controls
    PUBLIC nopeui_base
    PRIVATE nopeui_layout d2d1 nopeui_graphics
)
target_compile_features(nopeui_controls PUBLIC cxx_std_20)

if(NOPEUI_BUILD_MARKUP)
    add_library(nopeui_markup STATIC
        src/markup/xaml.cpp
        src/markup/xaml_build.cpp
        src/markup/xaml_events.cpp
        src/markup/xaml_menu.cpp
        src/markup/xaml_parser.cpp
        src/markup/xaml_properties.cpp
        src/markup/xaml_scalar.cpp
        src/markup/xaml_resources.cpp
        src/markup/xaml_source.cpp
        src/markup/xaml_style.cpp
        src/markup/xaml_template.cpp
        src/markup/xaml_value.cpp
    )

    target_link_libraries(nopeui_markup
        PUBLIC nopeui_base
        PRIVATE nopeui_layout nopeui_theme nopeui_controls
    )
    target_compile_features(nopeui_markup PUBLIC cxx_std_20)
endif()

# The C ABI lives on top of everything: it is the only surface other languages
# link against, so it depends on the public libraries and adds nothing below.
# The entry points are grouped by what they touch, so a change lands in one file.
set(NOPEUI_ABI_SOURCES
    src/abi/nopeui_c.cpp
    src/abi/nopeui_c_window.cpp
    src/abi/nopeui_c_node.cpp
    src/abi/nopeui_c_controls.cpp
    src/abi/nopeui_c_popup.cpp
    src/abi/platform_text.cpp
    src/abi/offscreen_backend.cpp
    src/abi/win32_backend.cpp
)

# A headless window has no host window to own its popup layer, so the ABI hosts
# one itself and needs the private overlay root header to do it.
set(NOPEUI_ABI_INCLUDE_DIRS ${CMAKE_CURRENT_SOURCE_DIR}/src/platform)

add_library(nopeui_c STATIC
    ${NOPEUI_ABI_SOURCES}
)

target_include_directories(nopeui_c PRIVATE ${NOPEUI_ABI_INCLUDE_DIRS})

target_link_libraries(nopeui_c
    PUBLIC nopeui_base
    PRIVATE nopeui_platform nopeui_controls nopeui_layout nopeui_graphics nopeui_theme
)
target_compile_features(nopeui_c PUBLIC cxx_std_20)

# The shipped artifact is a DLL: a binding in any language loads it by name and
# calls the flat exports. Every symbol is exported, and the import library comes
# along for C and C++ consumers.
# The export table is the published contract, so it is built from the headers
# instead of from every symbol the linker happens to see. An undeclared helper
# stays private, and a declaration that never gets exported fails the check.
if(MSVC)
    file(GLOB NOPEUI_C_HEADERS CONFIGURE_DEPENDS "${CMAKE_SOURCE_DIR}/include/nopeui_c/*.h")
    set(NOPEUI_EXPORT_NAMES "")
    foreach(header IN LISTS NOPEUI_C_HEADERS)
        file(STRINGS "${header}" api_lines REGEX "NOPEUI_API")
        foreach(line IN LISTS api_lines)
            if(line MATCHES "nopeui_[A-Za-z0-9_]+[ \t]*\\(")
                string(REGEX REPLACE ".*(nopeui_[A-Za-z0-9_]+)[ \t]*\\(.*" "\\1"
                    name "${line}")
                list(APPEND NOPEUI_EXPORT_NAMES "${name}")
            endif()
        endforeach()
    endforeach()
    list(REMOVE_DUPLICATES NOPEUI_EXPORT_NAMES)
    list(SORT NOPEUI_EXPORT_NAMES)
    set(NOPEUI_DEF_TEXT "EXPORTS\n")
    foreach(name IN LISTS NOPEUI_EXPORT_NAMES)
        string(APPEND NOPEUI_DEF_TEXT "    ${name}\n")
    endforeach()
    file(WRITE "${CMAKE_BINARY_DIR}/nopeui.def" "${NOPEUI_DEF_TEXT}")
endif()

add_library(nopeui_c_dll SHARED
    ${NOPEUI_ABI_SOURCES}
)
target_include_directories(nopeui_c_dll PRIVATE ${NOPEUI_ABI_INCLUDE_DIRS})
if(MSVC)
    target_sources(nopeui_c_dll PRIVATE
        "${CMAKE_BINARY_DIR}/nopeui.def"
        src/abi/nopeui.rc
    )
endif()
target_compile_definitions(nopeui_c_dll PRIVATE NOPEUI_C_BUILD_DLL)
# Consumers name the DLL after their own casing convention: some projects use
# lower case file names, others use the product name as written. Windows loads
# either spelling, but the artifact should read the way the host project does.
set(NOPEUI_DLL_NAME "nopeui" CACHE STRING "Base name of the shipped shared library")
set_target_properties(nopeui_c_dll PROPERTIES
    OUTPUT_NAME ${NOPEUI_DLL_NAME}
    # Exports come from the generated module definition file, not from every
    # symbol the linker sees.
    WINDOWS_EXPORT_ALL_SYMBOLS FALSE
    # The import library must not land next to the static one, or the linker
    # picks the wrong nopeui_c.lib and every consumer suddenly needs the DLL.
    RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/dist
    LIBRARY_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/dist
    ARCHIVE_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/dist
)

# Windows cannot hold nopeui.dll and NopeUI.dll in one directory, so the second
# spelling ships in its own folder. It is the same binary, only the name differs.
if(NOT NOPEUI_ALT_DLL_NAME)
    set(NOPEUI_ALT_DLL_NAME "NopeUI")
endif()
if(NOT NOPEUI_ALT_DLL_NAME STREQUAL NOPEUI_DLL_NAME)
    add_custom_command(TARGET nopeui_c_dll POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E make_directory
            "$<TARGET_FILE_DIR:nopeui_c_dll>/${NOPEUI_ALT_DLL_NAME}"
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            "$<TARGET_FILE:nopeui_c_dll>"
            "$<TARGET_FILE_DIR:nopeui_c_dll>/${NOPEUI_ALT_DLL_NAME}/${NOPEUI_ALT_DLL_NAME}$<TARGET_FILE_SUFFIX:nopeui_c_dll>"
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            "$<TARGET_LINKER_FILE:nopeui_c_dll>"
            "$<TARGET_FILE_DIR:nopeui_c_dll>/${NOPEUI_ALT_DLL_NAME}/${NOPEUI_ALT_DLL_NAME}$<TARGET_LINKER_FILE_SUFFIX:nopeui_c_dll>"
        VERBATIM)
endif()
target_link_libraries(nopeui_c_dll
    PRIVATE nopeui_platform nopeui_controls nopeui_layout nopeui_graphics nopeui_theme
)
target_compile_features(nopeui_c_dll PRIVATE cxx_std_20)

include(CTest)

if(BUILD_TESTING)
    add_subdirectory(tests)
endif()

add_subdirectory(samples)
add_subdirectory(examples)
add_subdirectory(tools)
add_subdirectory(designer)
