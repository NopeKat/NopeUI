// A minimal text stack for the NopeUI platform packet, in C.
//
// It replaces DirectWrite with a fixed advance so the code stays small: text is
// laid out as `length * size / 2` wide and painted as an underline under each
// run. Direct2D itself is a C++ interface, so the draw call hands the target to
// d2d_paint.cpp; everything the packet asks for stays in this file.
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

#include "nopeui_c/nopeui.h"
#include "nopeui_c/platform.h"

// Paints a one DIP underline at (x, y) in d2d_paint.cpp.
int nopeui_example_paint_underline(void* target, float x, float y, float width,
                                   uint32_t color);

typedef struct sample_run {
    double width;
    double height;
} sample_run;

static nopeui_result sample_measure(void* backend, const nopeui_font_desc* font,
                                    nopeui_str text, double max_width,
                                    nopeui_text_metrics* metrics) {
    (void)backend;
    (void)max_width;
    if (font == NULL || metrics == NULL) {
        return NOPEUI_ERROR_INVALID_ARGUMENT;
    }
    const double em = font->size_dip > 0.0 ? font->size_dip : 14.0;
    metrics->width = (double)text.size * em * 0.5;
    metrics->height = em * 1.35;
    metrics->ascent = em;
    metrics->descent = em * 0.35;
    metrics->line_gap = 0.0;
    metrics->glyph_count = (uint32_t)text.size;
    return NOPEUI_OK;
}

static nopeui_result sample_shape(void* backend, const nopeui_font_desc* font,
                                  nopeui_str text, nopeui_text_run* run) {
    (void)backend;
    (void)font;
    if (run == NULL) {
        return NOPEUI_ERROR_INVALID_ARGUMENT;
    }
    sample_run* shaped = (sample_run*)calloc(1, sizeof(sample_run));
    if (shaped == NULL) {
        return NOPEUI_ERROR_OUT_OF_MEMORY;
    }
    const double em = font != NULL && font->size_dip > 0.0 ? font->size_dip : 14.0;
    shaped->width = (double)text.size * em * 0.5;
    shaped->height = em * 1.35;
    *run = (nopeui_text_run)shaped;
    return NOPEUI_OK;
}

static void sample_release(void* backend, nopeui_text_run run) {
    (void)backend;
    free(run);
}

// The engine owns the target for the duration of the call. On Windows it is an
// ID2D1RenderTarget*, so the underline is painted through a C++ shim.
static nopeui_result sample_draw(void* backend, nopeui_text_run run, void* target,
                                 double x, double y, uint32_t color) {
    (void)backend;
    sample_run* shaped = (sample_run*)run;
    if (shaped == NULL || target == NULL) {
        return NOPEUI_ERROR_INVALID_ARGUMENT;
    }
    if (!nopeui_example_paint_underline(target, (float)x,
                                        (float)(y + shaped->height - 2.0),
                                        (float)shaped->width, color)) {
        return NOPEUI_ERROR_INTERNAL;
    }
    return NOPEUI_OK;
}

static const nopeui_platform_text kSampleText = {
    sizeof(nopeui_platform_text), sample_measure, sample_shape, sample_release,
    NULL, sample_draw};

int main(void) {
    const nopeui_platform* builtin =
        nopeui_platform_builtin(nopeui_str_from_utf16((const nopeui_char16*)L"win32"));
    if (builtin == NULL) {
        fprintf(stderr, "the win32 backend is not available\n");
        return 1;
    }

    // Keep the built-in surface and loop, replace only the text stack.
    nopeui_platform platform = *builtin;
    platform.text = &kSampleText;

    nopeui_init_desc init = NOPEUI_INIT_DESC_INIT;
    init.platform = &platform;
    if (nopeui_init(&init) != NOPEUI_OK) {
        fprintf(stderr, "nopeui_init: %s\n", nopeui_last_error());
        return 1;
    }

    nopeui_window_desc desc = NOPEUI_WINDOW_DESC_INIT;
    desc.title = nopeui_str_from_utf16((const nopeui_char16*)L"NopeUI text packet");
    desc.width = 640.0;
    desc.height = 360.0;
    nopeui_window window = NULL;
    if (nopeui_window_create(&desc, &window) != NOPEUI_OK) {
        fprintf(stderr, "nopeui_window_create: %s\n", nopeui_last_error());
        nopeui_shutdown();
        return 1;
    }

    nopeui_node panel = NULL;
    nopeui_node label = NULL;
    nopeui_node_create(nopeui_str_from_utf16((const nopeui_char16*)L"stack_panel"), &panel);
    nopeui_node_create(nopeui_str_from_utf16((const nopeui_char16*)L"label"), &label);
    nopeui_node_set_str(label, nopeui_str_from_utf16((const nopeui_char16*)L"Text"),
                        nopeui_str_from_utf16((const nopeui_char16*)L"Painted by the platform text stack"));
    nopeui_node_append_child(panel, label);
    nopeui_window_set_content(window, panel);

    nopeui_window_show(window);
    nopeui_window_run(window);
    nopeui_window_close(window);
    nopeui_shutdown();
    return 0;
}
