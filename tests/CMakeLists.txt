# Every test carries a timeout so a hung case fails instead of stalling the run.
set(NOPEUI_TEST_TIMEOUT 30)

function(nopeui_add_test test_name)
    add_test(NAME "${test_name}" COMMAND ${ARGN})
    set_tests_properties("${test_name}" PROPERTIES TIMEOUT ${NOPEUI_TEST_TIMEOUT})
endfunction()

function(add_nopeui_base_test test_name source_file)
    set(target "nopeui_base_${test_name}")
    add_executable(${target} ${source_file})
    target_link_libraries(${target} PRIVATE nopeui_base)
    nopeui_add_test("nopeui_base.${test_name}" ${target})
endfunction()

add_nopeui_base_test(event_test base/event_test.cpp)
add_nopeui_base_test(geometry_test base/geometry_test.cpp)
add_nopeui_base_test(ref_test base/ref_test.cpp)
add_nopeui_base_test(result_test base/result_test.cpp)
add_nopeui_base_test(strings_test base/strings_test.cpp)
add_nopeui_base_test(version_test base/version_test.cpp)
add_nopeui_base_test(diagnostic_test base/diagnostic_test.cpp)

add_executable(nopeui_base_diagnostic_internal_test base/diagnostic_internal_test.cpp)
target_include_directories(nopeui_base_diagnostic_internal_test PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(nopeui_base_diagnostic_internal_test PRIVATE nopeui_base)
nopeui_add_test(nopeui_base.diagnostic_internal_test nopeui_base_diagnostic_internal_test)

add_executable(nopeui_base_diagnostic_watchdog_test base/diagnostic_watchdog_test.cpp)
target_include_directories(nopeui_base_diagnostic_watchdog_test PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(nopeui_base_diagnostic_watchdog_test PRIVATE nopeui_base)
nopeui_add_test(nopeui_base.diagnostic_watchdog_test nopeui_base_diagnostic_watchdog_test)
# The case blocks its thread on purpose and writes a real minidump, so it needs
# more room than a pure unit test but stays inside a few seconds.
set_tests_properties(nopeui_base.diagnostic_watchdog_test PROPERTIES TIMEOUT 120)

add_executable(nopeui_theme_theme_test theme/theme_test.cpp)
target_link_libraries(nopeui_theme_theme_test PRIVATE nopeui_theme)
nopeui_add_test(nopeui_theme.theme_test nopeui_theme_theme_test)
add_executable(nopeui_theme_system_test theme/theme_system_test.cpp)
target_include_directories(nopeui_theme_system_test PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(nopeui_theme_system_test PRIVATE nopeui_theme)
nopeui_add_test(nopeui_theme.theme_system_test nopeui_theme_system_test)

add_executable(nopeui_platform_window_test platform/window_test.cpp)
target_link_libraries(nopeui_platform_window_test PRIVATE nopeui_platform)
nopeui_add_test(nopeui_platform.window_test nopeui_platform_window_test)

add_executable(nopeui_platform_window_async_test platform/window_async_test.cpp)
target_link_libraries(nopeui_platform_window_async_test PRIVATE nopeui_platform)
nopeui_add_test(nopeui_platform.window_async_test nopeui_platform_window_async_test)

add_executable(nopeui_platform_popup_test platform/popup_test.cpp)
target_link_libraries(nopeui_platform_popup_test PRIVATE nopeui_platform nopeui_controls)
nopeui_add_test(nopeui_platform.popup_test nopeui_platform_popup_test)

add_executable(nopeui_platform_dpi_test platform/dpi_test.cpp)
target_link_libraries(nopeui_platform_dpi_test PRIVATE nopeui_platform)
nopeui_add_test(nopeui_platform.dpi_test nopeui_platform_dpi_test)

add_executable(nopeui_platform_window_paths_test platform/window_paths_test.cpp)
target_link_libraries(nopeui_platform_window_paths_test PRIVATE nopeui_platform nopeui_controls)
nopeui_add_test(nopeui_platform.window_paths_test nopeui_platform_window_paths_test)
# This case creates a real window, a composition device and the popup layer, so
# a freshly linked binary on a loaded desktop can take minutes before the first
# frame settles. Measured cold runs have reached 362 s while warm runs finish in
# seconds, so the budget stays generous instead of racing the machine.
set_tests_properties(nopeui_platform.window_paths_test PROPERTIES TIMEOUT 600)

add_executable(nopeui_platform_vblank_detail_test platform/vblank_detail_test.cpp)
target_link_libraries(nopeui_platform_vblank_detail_test PRIVATE nopeui_platform)
nopeui_add_test(nopeui_platform.vblank_detail_test nopeui_platform_vblank_detail_test)

add_executable(nopeui_platform_window_theme_test platform/window_theme_test.cpp)
target_link_libraries(nopeui_platform_window_theme_test PRIVATE nopeui_platform nopeui_controls nopeui_theme)
nopeui_add_test(nopeui_platform.window_theme_test nopeui_platform_window_theme_test)

add_executable(nopeui_platform_text_input_test platform/text_input_test.cpp)
target_link_libraries(nopeui_platform_text_input_test PRIVATE nopeui_base)
nopeui_add_test(nopeui_platform.text_input_test nopeui_platform_text_input_test)

add_executable(nopeui_layout_element_base_test layout/element_base_test.cpp)
target_link_libraries(nopeui_layout_element_base_test PRIVATE nopeui_layout nopeui_controls nopeui_theme)
nopeui_add_test(nopeui_layout.element_base_test nopeui_layout_element_base_test)
add_executable(nopeui_layout_property_style_test layout/property_style_test.cpp)
target_link_libraries(nopeui_layout_property_style_test PRIVATE nopeui_controls nopeui_layout)
nopeui_add_test(nopeui_layout.property_style_test nopeui_layout_property_style_test)

add_executable(nopeui_layout_property_store_test layout/property_store_test.cpp)
target_link_libraries(nopeui_layout_property_store_test PRIVATE nopeui_controls nopeui_layout)
nopeui_add_test(nopeui_layout.property_store_test nopeui_layout_property_store_test)

add_executable(nopeui_layout_element_theme_resources_test layout/element_theme_resources_test.cpp)
target_link_libraries(nopeui_layout_element_theme_resources_test PRIVATE nopeui_layout nopeui_controls nopeui_theme)
nopeui_add_test(nopeui_layout.element_theme_resources_test nopeui_layout_element_theme_resources_test)

add_executable(nopeui_layout_element_test layout/element_layout_test.cpp)
target_link_libraries(nopeui_layout_element_test PRIVATE nopeui_controls nopeui_layout)
nopeui_add_test(nopeui_layout.element_test nopeui_layout_element_test)

add_executable(nopeui_layout_fluid_test layout/fluid_test.cpp)
target_link_libraries(nopeui_layout_fluid_test PRIVATE nopeui_layout)
nopeui_add_test(nopeui_layout.fluid_test nopeui_layout_fluid_test)

add_executable(nopeui_layout_grid_test layout/grid_test.cpp)
target_link_libraries(nopeui_layout_grid_test PRIVATE nopeui_controls nopeui_layout)
nopeui_add_test(nopeui_layout.grid_test nopeui_layout_grid_test)

add_executable(nopeui_layout_panel_test layout/panel_test.cpp)
target_link_libraries(nopeui_layout_panel_test PRIVATE nopeui_controls nopeui_layout)
nopeui_add_test(nopeui_layout.panel_test nopeui_layout_panel_test)

add_executable(nopeui_layout_resource_test layout/resource_test.cpp)
target_link_libraries(nopeui_layout_resource_test PRIVATE nopeui_controls nopeui_layout)
nopeui_add_test(nopeui_layout.resource_test nopeui_layout_resource_test)

add_executable(nopeui_layout_state_test layout/state_test.cpp)
target_link_libraries(nopeui_layout_state_test PRIVATE nopeui_controls nopeui_layout)
nopeui_add_test(nopeui_layout.state_test nopeui_layout_state_test)

if(NOPEUI_BUILD_MARKUP)
    add_executable(nopeui_markup_xaml_test markup/xaml_test.cpp)
    target_link_libraries(nopeui_markup_xaml_test PRIVATE nopeui_markup nopeui_controls)
    nopeui_add_test(nopeui_markup.xaml_test nopeui_markup_xaml_test)

    add_executable(nopeui_markup_xaml_value_test markup/xaml_value_test.cpp)
    target_link_libraries(nopeui_markup_xaml_value_test PRIVATE nopeui_markup nopeui_controls)
    nopeui_add_test(nopeui_markup.xaml_value_test nopeui_markup_xaml_value_test)

    add_executable(nopeui_markup_xaml_build_test markup/xaml_build_test.cpp)
    target_link_libraries(nopeui_markup_xaml_build_test PRIVATE nopeui_markup nopeui_controls)
    nopeui_add_test(nopeui_markup.xaml_build_test nopeui_markup_xaml_build_test)

    add_executable(nopeui_markup_xaml_resources_test markup/xaml_resources_test.cpp)
    target_link_libraries(nopeui_markup_xaml_resources_test PRIVATE nopeui_markup nopeui_controls)
    nopeui_add_test(nopeui_markup.xaml_resources_test nopeui_markup_xaml_resources_test)

    add_executable(nopeui_markup_xaml_scalar_test markup/xaml_scalar_test.cpp)
    target_include_directories(nopeui_markup_xaml_scalar_test PRIVATE ${CMAKE_SOURCE_DIR}/src)
    target_link_libraries(nopeui_markup_xaml_scalar_test PRIVATE nopeui_markup nopeui_controls)
    nopeui_add_test(nopeui_markup.xaml_scalar_test nopeui_markup_xaml_scalar_test)
    add_executable(nopeui_markup_xaml_events_test markup/xaml_events_test.cpp)
    target_link_libraries(nopeui_markup_xaml_events_test PRIVATE nopeui_markup nopeui_controls)
    nopeui_add_test(nopeui_markup.xaml_events_test nopeui_markup_xaml_events_test)

    add_executable(nopeui_markup_xaml_menu_test markup/xaml_menu_test.cpp)
    target_link_libraries(nopeui_markup_xaml_menu_test PRIVATE nopeui_markup nopeui_controls)
    nopeui_add_test(nopeui_markup.xaml_menu_test nopeui_markup_xaml_menu_test)

    add_executable(nopeui_markup_xaml_template_test markup/xaml_template_test.cpp)
    target_link_libraries(nopeui_markup_xaml_template_test PRIVATE nopeui_markup nopeui_controls)
    nopeui_add_test(nopeui_markup.xaml_template_test nopeui_markup_xaml_template_test)
    add_executable(nopeui_markup_xaml_properties_test markup/xaml_properties_test.cpp)
    target_link_libraries(nopeui_markup_xaml_properties_test PRIVATE nopeui_markup nopeui_controls nopeui_theme)
    nopeui_add_test(nopeui_markup.xaml_properties_test nopeui_markup_xaml_properties_test)
    add_executable(nopeui_markup_fuzz_test markup/fuzz_test.cpp)
    target_link_libraries(nopeui_markup_fuzz_test PRIVATE nopeui_markup nopeui_controls nopeui_base)
    nopeui_add_test(nopeui_markup.fuzz_test nopeui_markup_fuzz_test)

endif()

add_executable(nopeui_controls_text_box_test controls/text_box_test.cpp)
target_link_libraries(nopeui_controls_text_box_test PRIVATE nopeui_controls)
nopeui_add_test(nopeui_controls.text_box_test nopeui_controls_text_box_test)

add_executable(nopeui_controls_controls_test controls/controls_test.cpp)
target_link_libraries(nopeui_controls_controls_test PRIVATE nopeui_controls nopeui_graphics)
nopeui_add_test(nopeui_controls.controls_test nopeui_controls_controls_test)

add_executable(nopeui_controls_text_box_edit_test controls/text_box_edit_test.cpp)
target_link_libraries(nopeui_controls_text_box_edit_test PRIVATE nopeui_controls nopeui_graphics)
nopeui_add_test(nopeui_controls.text_box_edit_test nopeui_controls_text_box_edit_test)

add_executable(nopeui_controls_toggle_switch_test controls/toggle_switch_test.cpp)
target_link_libraries(nopeui_controls_toggle_switch_test PRIVATE nopeui_controls nopeui_graphics)
nopeui_add_test(nopeui_controls.toggle_switch_test nopeui_controls_toggle_switch_test)

add_executable(nopeui_controls_dock_panel_test controls/dock_panel_test.cpp)
target_link_libraries(nopeui_controls_dock_panel_test PRIVATE nopeui_controls nopeui_graphics)
nopeui_add_test(nopeui_controls.dock_panel_test nopeui_controls_dock_panel_test)

add_executable(nopeui_controls_grid_panel_test controls/grid_panel_test.cpp)
target_link_libraries(nopeui_controls_grid_panel_test PRIVATE nopeui_controls nopeui_graphics)
nopeui_add_test(nopeui_controls.grid_panel_test nopeui_controls_grid_panel_test)

add_executable(nopeui_controls_flex_panel_test controls/flex_panel_test.cpp)
target_link_libraries(nopeui_controls_flex_panel_test PRIVATE nopeui_controls nopeui_graphics)
nopeui_add_test(nopeui_controls.flex_panel_test nopeui_controls_flex_panel_test)

add_executable(nopeui_controls_adaptive_panel_test controls/adaptive_panel_test.cpp)
target_link_libraries(nopeui_controls_adaptive_panel_test PRIVATE nopeui_controls)
nopeui_add_test(nopeui_controls.adaptive_panel_test nopeui_controls_adaptive_panel_test)

add_executable(nopeui_controls_fluid_grid_test controls/fluid_grid_test.cpp)
target_link_libraries(nopeui_controls_fluid_grid_test PRIVATE nopeui_controls)
nopeui_add_test(nopeui_controls.fluid_grid_test nopeui_controls_fluid_grid_test)

add_executable(nopeui_controls_scroll_viewer_input_test controls/scroll_viewer_input_test.cpp)
target_link_libraries(nopeui_controls_scroll_viewer_input_test PRIVATE nopeui_controls)
nopeui_add_test(nopeui_controls.scroll_viewer_input_test nopeui_controls_scroll_viewer_input_test)

add_executable(nopeui_controls_input_focus_test controls/input_focus_test.cpp)
target_link_libraries(nopeui_controls_input_focus_test PRIVATE nopeui_layout nopeui_controls nopeui_theme)
nopeui_add_test(nopeui_controls.input_focus_test nopeui_controls_input_focus_test)

add_executable(nopeui_controls_virtualizing_panel_test controls/virtualizing_panel_test.cpp)
target_link_libraries(nopeui_controls_virtualizing_panel_test PRIVATE nopeui_layout nopeui_controls nopeui_theme)
nopeui_add_test(nopeui_controls.virtualizing_panel_test nopeui_controls_virtualizing_panel_test)

add_executable(nopeui_controls_list_box_test controls/list_box_test.cpp)
target_link_libraries(nopeui_controls_list_box_test PRIVATE nopeui_layout nopeui_controls nopeui_theme)
nopeui_add_test(nopeui_controls.list_box_test nopeui_controls_list_box_test)

add_executable(nopeui_controls_list_view_test controls/list_view_test.cpp)
target_link_libraries(nopeui_controls_list_view_test PRIVATE nopeui_layout nopeui_controls nopeui_theme)
nopeui_add_test(nopeui_controls.list_view_test nopeui_controls_list_view_test)

add_executable(nopeui_graphics_graphics_test graphics/graphics_test.cpp)
target_link_libraries(nopeui_graphics_graphics_test PRIVATE nopeui_graphics)
nopeui_add_test(nopeui_graphics.graphics_test nopeui_graphics_graphics_test)

# The automation providers take the narrow host surface and an element tree, so
# the tests drive them directly. The internal header is the seam the provider
# units already share with each other.
add_executable(nopeui_a11y_element_provider_test a11y/element_provider_test.cpp)
target_include_directories(nopeui_a11y_element_provider_test PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(nopeui_a11y_element_provider_test
    PRIVATE nopeui_a11y nopeui_controls uiautomationcore oleaut32 ole32 user32)
nopeui_add_test(nopeui_a11y.element_provider_test nopeui_a11y_element_provider_test)

add_executable(nopeui_a11y_text_range_test a11y/text_range_test.cpp)
target_include_directories(nopeui_a11y_text_range_test PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(nopeui_a11y_text_range_test
    PRIVATE nopeui_a11y nopeui_controls uiautomationcore oleaut32 ole32 user32)
nopeui_add_test(nopeui_a11y.text_range_test nopeui_a11y_text_range_test)

add_executable(nopeui_a11y_menu_provider_test a11y/menu_provider_test.cpp)
target_include_directories(nopeui_a11y_menu_provider_test PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(nopeui_a11y_menu_provider_test
    PRIVATE nopeui_a11y nopeui_controls uiautomationcore oleaut32 ole32 user32)
nopeui_add_test(nopeui_a11y.menu_provider_test nopeui_a11y_menu_provider_test)

add_executable(nopeui_a11y_window_entry_test a11y/window_entry_test.cpp)
target_include_directories(nopeui_a11y_window_entry_test PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(nopeui_a11y_window_entry_test
    PRIVATE nopeui_a11y nopeui_controls uiautomationcore oleaut32 ole32 user32)
nopeui_add_test(nopeui_a11y.window_entry_test nopeui_a11y_window_entry_test)

add_executable(nopeui_a11y_selection_client_test a11y/selection_client_test.cpp)
target_link_libraries(nopeui_a11y_selection_client_test
    PRIVATE nopeui_platform nopeui_controls nopeui_a11y nopeui_theme
            uiautomationcore oleaut32 ole32 user32)
nopeui_add_test(nopeui_a11y.selection_client_test nopeui_a11y_selection_client_test)
# The client talks to the provider through UI Automation, so give the COM
# round trip more room than a plain unit test.
set_tests_properties(nopeui_a11y.selection_client_test PROPERTIES TIMEOUT 120)

add_executable(nopeui_a11y_scroll_client_test a11y/scroll_client_test.cpp)
target_link_libraries(nopeui_a11y_scroll_client_test
    PRIVATE nopeui_platform nopeui_controls nopeui_a11y nopeui_theme
            uiautomationcore oleaut32 ole32 user32)
nopeui_add_test(nopeui_a11y.scroll_client_test nopeui_a11y_scroll_client_test)
set_tests_properties(nopeui_a11y.scroll_client_test PROPERTIES TIMEOUT 120)

add_executable(nopeui_a11y_list_view_client_test a11y/list_view_client_test.cpp)
target_link_libraries(nopeui_a11y_list_view_client_test
    PRIVATE nopeui_platform nopeui_controls nopeui_a11y nopeui_theme
            uiautomationcore oleaut32 ole32 user32)
nopeui_add_test(nopeui_a11y.list_view_client_test nopeui_a11y_list_view_client_test)
set_tests_properties(nopeui_a11y.list_view_client_test PROPERTIES TIMEOUT 120)

# The C ABI is exercised through its own header only, so the test catches any
# drift between the published contract and the implementation.
add_executable(nopeui_c_abi_test abi/c_abi_test.cpp)
target_link_libraries(nopeui_c_abi_test PRIVATE nopeui_c)
nopeui_add_test(nopeui_c.c_abi_test nopeui_c_abi_test)

# The generated wrapper is committed, so this compiles the generator's output and
# runs it against the real exports.
add_executable(nopeui_c_bindings_test abi/bindings_test.cpp)
target_link_libraries(nopeui_c_bindings_test PRIVATE nopeui_c)
nopeui_add_test(nopeui_c.bindings_test nopeui_c_bindings_test)

# The ABI against a platform package that owns no desktop. The fake forwards
# surfaces to the offscreen renderer, so this case paints without a window
# manager and proves a host supplied backend is enough to drive the library.
add_executable(nopeui_c_fake_platform_test abi/fake_platform_test.cpp abi/fake_platform.cpp)
target_include_directories(nopeui_c_fake_platform_test PRIVATE ${CMAKE_SOURCE_DIR}/src ${CMAKE_SOURCE_DIR}/src/abi)
target_link_libraries(nopeui_c_fake_platform_test PRIVATE nopeui_c)
nopeui_add_test(nopeui_c.fake_platform_test nopeui_c_fake_platform_test)

# The win32 text packet paints through the same DirectWrite run as the built-in
# one, so the two frames have to match. Composition presents a native window
# without a readback path, so this compares two offscreen targets instead.
add_executable(nopeui_c_win32_text_test abi/win32_text_test.cpp)
target_include_directories(nopeui_c_win32_text_test PRIVATE ${CMAKE_SOURCE_DIR}/src ${CMAKE_SOURCE_DIR}/src/abi)
target_link_libraries(nopeui_c_win32_text_test PRIVATE nopeui_c)
nopeui_add_test(nopeui_c.win32_text_test nopeui_c_win32_text_test)

# A second language proves the exports are usable as published, not just from
# C++. The check is skipped when Python is not installed.find_program(NOPEUI_PYTHON_EXECUTABLE python)
if(NOPEUI_PYTHON_EXECUTABLE)
    add_test(NAME nopeui_c.python_binding
        COMMAND ${NOPEUI_PYTHON_EXECUTABLE}
                ${CMAKE_SOURCE_DIR}/tools/bindings/python/nopeui_demo.py
                $<TARGET_FILE:nopeui_c_dll>)
    set_tests_properties(nopeui_c.python_binding PROPERTIES TIMEOUT 120)

    # The reflected schema is what a binding generator consumes, so it is
    # checked from a real caller and not only from C++.
    add_test(NAME nopeui_c.schema_dump
        COMMAND ${NOPEUI_PYTHON_EXECUTABLE}
                ${CMAKE_SOURCE_DIR}/tools/bindings/python/dump_schema.py
                $<TARGET_FILE:nopeui_c_dll>)
    set_tests_properties(nopeui_c.schema_dump PROPERTIES TIMEOUT 120)

    # The committed wrapper must match what the DLL reflects today.
    add_test(NAME nopeui_c.bindings_in_sync
        COMMAND ${NOPEUI_PYTHON_EXECUTABLE}
                ${CMAKE_SOURCE_DIR}/tools/bindings/python/generate_bindings.py
                $<TARGET_FILE:nopeui_c_dll>
                ${CMAKE_SOURCE_DIR}/include/nopeui_c/nopeui_bindings.h
                --check)
    set_tests_properties(nopeui_c.bindings_in_sync PROPERTIES TIMEOUT 120)

    # The same schema feeds the C# and Rust wrappers, and each committed file
    # must match what the DLL reflects today.
    add_test(NAME nopeui_c.bindings_cs_sync
        COMMAND ${NOPEUI_PYTHON_EXECUTABLE}
                ${CMAKE_SOURCE_DIR}/tools/bindings/python/generate_bindings.py
                $<TARGET_FILE:nopeui_c_dll>
                ${CMAKE_SOURCE_DIR}/tools/bindings/csharp/NopeUI.g.cs
                --lang=cs --check)
    set_tests_properties(nopeui_c.bindings_cs_sync PROPERTIES TIMEOUT 120)

    add_test(NAME nopeui_c.bindings_rust_sync
        COMMAND ${NOPEUI_PYTHON_EXECUTABLE}
                ${CMAKE_SOURCE_DIR}/tools/bindings/python/generate_bindings.py
                $<TARGET_FILE:nopeui_c_dll>
                ${CMAKE_SOURCE_DIR}/tools/bindings/rust/src/lib.rs
                --lang=rust --check)
    set_tests_properties(nopeui_c.bindings_rust_sync PROPERTIES TIMEOUT 120)

    add_test(NAME nopeui_c.bindings_overrides
        COMMAND ${NOPEUI_PYTHON_EXECUTABLE}
                ${CMAKE_SOURCE_DIR}/tools/bindings/python/overrides_test.py)
    set_tests_properties(nopeui_c.bindings_overrides PROPERTIES TIMEOUT 120)

    # Every declared export must exist in the DLL: the header is the contract.
    add_test(NAME nopeui_c.exports
        COMMAND ${NOPEUI_PYTHON_EXECUTABLE}
                ${CMAKE_SOURCE_DIR}/tools/scripts/check_exports.py
                $<TARGET_FILE:nopeui_c_dll>
                ${CMAKE_SOURCE_DIR}/include/nopeui_c)
    set_tests_properties(nopeui_c.exports PROPERTIES TIMEOUT 120)

    # The other casing is a copy of the same binary; a broken copy step would
    # ship a stale or missing file, so it is checked the same way.
    add_test(NAME nopeui_c.exports_alt_casing
        COMMAND ${NOPEUI_PYTHON_EXECUTABLE}
                ${CMAKE_SOURCE_DIR}/tools/scripts/check_exports.py
                $<TARGET_FILE_DIR:nopeui_c_dll>/NopeUI/NopeUI.dll
                ${CMAKE_SOURCE_DIR}/include/nopeui_c)
    set_tests_properties(nopeui_c.exports_alt_casing PROPERTIES TIMEOUT 120)
endif()

# Script driven checks live in tools/scripts next to the code they guard.
find_program(NOPEUI_PWSH_EXECUTABLE pwsh)
if(NOPEUI_PWSH_EXECUTABLE)
    nopeui_add_test(nopeui_tools.deps_guard
        ${NOPEUI_PWSH_EXECUTABLE} -NoProfile -File
        ${CMAKE_SOURCE_DIR}/tools/scripts/deps_test.ps1)
    set_tests_properties(nopeui_tools.deps_guard PROPERTIES LABELS "tools")

    # The performance gate needs an idle machine and an x64-release build, so
    # it only measures when NOPEUI_PERF_CHECK=1 asks for it.
    nopeui_add_test(nopeui_perf.budget
        ${NOPEUI_PWSH_EXECUTABLE} -NoProfile -File
        ${CMAKE_SOURCE_DIR}/tools/scripts/perf_test.ps1)
    set_tests_properties(nopeui_perf.budget PROPERTIES LABELS "perf" TIMEOUT 600 RUN_SERIAL TRUE)
else()
    message(STATUS "pwsh not found: the script driven checks are not registered")
endif()

