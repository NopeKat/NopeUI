# Smoke apps belong to the test tooling: they drive a full window and the XAML
# subset and are built locally, never shipped to users.
add_executable(smoke_window WIN32
    smoke_window/main.cpp
)

target_include_directories(smoke_window PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/../samples/common)
target_link_libraries(smoke_window PRIVATE nopeui_platform nopeui_controls)

add_executable(nopeui_image_diff imagediff/main.cpp)
target_link_libraries(nopeui_image_diff PRIVATE nopeui_graphics)

# The tools below read XAML, so they follow the markup layer's option.
if(NOPEUI_BUILD_MARKUP)
    add_executable(smoke_xaml WIN32
        smoke_xaml/main.cpp
    )

    target_link_libraries(smoke_xaml PRIVATE nopeui_platform nopeui_markup)

    add_custom_command(
        TARGET smoke_xaml POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            "${CMAKE_CURRENT_SOURCE_DIR}/smoke_xaml/page.xaml"
            "$<TARGET_FILE_DIR:smoke_xaml>/page.xaml"
        VERBATIM
    )

    add_executable(nopeui_golden golden/main.cpp)
    target_include_directories(nopeui_golden PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/../samples/common)
    target_link_libraries(nopeui_golden PRIVATE nopeui_graphics nopeui_controls nopeui_layout nopeui_theme nopeui_markup)

    add_executable(nopeui_xaml_fuzz xaml_fuzz/main.cpp)
    target_link_libraries(nopeui_xaml_fuzz PRIVATE nopeui_markup nopeui_controls)
endif()
