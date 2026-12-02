add_executable(nopeui_designer WIN32
    main.cpp
)

target_link_libraries(nopeui_designer PRIVATE nopeui_platform nopeui_controls nopeui_theme)
