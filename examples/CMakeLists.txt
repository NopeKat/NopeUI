add_executable(nopeui_platform_text_example
    platform_text/main.c
    platform_text/d2d_paint.cpp
)
target_link_libraries(nopeui_platform_text_example PRIVATE nopeui_c d2d1)
target_compile_features(nopeui_platform_text_example PRIVATE c_std_11)
