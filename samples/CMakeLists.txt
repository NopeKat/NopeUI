add_executable(nopeui_gallery WIN32
    gallery/main.cpp
)

# The executable carries its own icon so Explorer, the taskbar and the Alt+Tab
# switcher show the product mark without the app touching the window at run time.
if(MSVC)
    target_sources(nopeui_gallery PRIVATE gallery/gallery.rc)
endif()

target_link_libraries(nopeui_gallery PRIVATE nopeui_c nopeui_platform nopeui_controls nopeui_theme)
target_include_directories(nopeui_gallery PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/common ${CMAKE_SOURCE_DIR}/src/abi)

if(BUILD_TESTING)
    add_test(
        NAME nopeui_samples.gallery_self_test
        COMMAND nopeui_gallery --self-test)
endif()

add_executable(nopeui_frame_benchmark
    frame_benchmark/main.cpp
)

target_link_libraries(nopeui_frame_benchmark PRIVATE nopeui_platform dwmapi)

add_executable(nopeui_resize_probe
    resize_probe/main.cpp
)

target_link_libraries(nopeui_resize_probe PRIVATE user32)

add_executable(nopeui_resize_benchmark
    resize_benchmark/main.cpp
)

target_link_libraries(nopeui_resize_benchmark PRIVATE nopeui_platform)

add_executable(nopeui_text_list_benchmark
    text_list_benchmark/main.cpp
)

target_link_libraries(nopeui_text_list_benchmark PRIVATE nopeui_platform)

add_executable(nopeui_present_benchmark
    present_benchmark/main.cpp
)

target_link_libraries(nopeui_present_benchmark PRIVATE d3d11 dxgi dcomp user32)

add_executable(nopeui_startup_benchmark
    startup_benchmark/main.cpp
)

target_include_directories(nopeui_startup_benchmark PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/common)
target_link_libraries(nopeui_startup_benchmark PRIVATE nopeui_platform nopeui_controls nopeui_theme psapi)

add_executable(nopeui_theme_benchmark
    theme_benchmark/main.cpp
)

target_include_directories(nopeui_theme_benchmark PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/common)
target_link_libraries(nopeui_theme_benchmark PRIVATE nopeui_platform nopeui_controls nopeui_theme psapi)
