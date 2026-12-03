// Shared helpers for the C ABI translation units.
//
// Everything here used to sit in one anonymous namespace beside the entry
// points. It keeps that shape, but inline so the split files share one copy
// of the state instead of each getting a private one.
#ifndef NOPEUI_ABI_DETAIL_H_
#define NOPEUI_ABI_DETAIL_H_

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <Windows.h>
#include <d2d1helper.h>

#include "nopeui_c/nopeui.h"
#include "nopeui_c/platform.h"

#include "offscreen_backend.h"
#include "win32_backend.h"
#include "host/overlay_root.h"

#include <algorithm>
#include <cstddef>
#include <cstdio>
#include <cstring>
#include <deque>
#include <memory>
#include <mutex>
#include <new>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <vector>

#include "nopeui/base/event.h"
#include "nopeui/base/ref.h"
#include "nopeui/controls/border.h"
#include "nopeui/controls/button.h"
#include "nopeui/controls/canvas.h"
#include "nopeui/controls/check_box.h"
#include "nopeui/controls/combo_box.h"
#include "nopeui/controls/content_dialog.h"
#include "nopeui/controls/dock_panel.h"
#include "nopeui/controls/flex_panel.h"
#include "nopeui/controls/fluid_grid.h"
#include "nopeui/controls/flyout.h"
#include "nopeui/controls/grid.h"
#include "nopeui/controls/label.h"
#include "nopeui/controls/list_box.h"
#include "nopeui/controls/context_menu.h"
#include "nopeui/controls/progress_bar.h"
#include "nopeui/controls/radio_button.h"
#include "nopeui/controls/scroll_viewer.h"
#include "nopeui/controls/slider.h"
#include "nopeui/controls/stack_panel.h"
#include "nopeui/controls/text_box.h"
#include "nopeui/controls/toggle_button.h"
#include "nopeui/controls/tooltip.h"
#include "nopeui/graphics/offscreen.h"
#include "nopeui/platform/window.h"
#include "nopeui/layout/element.h"
#include "nopeui/theme/theme.h"

struct nopeui_window_s {
    nopeui::Ref<nopeui::Element> content;
    // A windowed backend hands popups to its host window; a headless one has no
    // host, so the ABI keeps a layer of its own above the content.
    nopeui::Ref<nopeui::OverlayRoot> overlay;
    std::wstring title;
    double width = 800.0;
    double height = 600.0;
    bool shown = false;
    nopeui_surface surface = nullptr;
    nopeui_input_fn input = nullptr;
    void* input_user = nullptr;
    nopeui_accessible_fn accessible = nullptr;
    void* accessible_user = nullptr;
};

namespace nopeui_c_detail {


using nopeui::Element;
using nopeui::Ref;

static_assert(sizeof(wchar_t) == 2, "the C ABI passes UTF-16 code units");

inline thread_local std::string g_error;

// Strings handed back to C live here until later calls push them out. A deque
// keeps element addresses stable, so a returned pointer stays valid until it is
// overwritten by the ring.
inline thread_local std::deque<std::wstring> g_borrowed;

inline std::mutex g_copies_mutex;
inline std::unordered_map<const void*, std::size_t> g_copies;

inline std::unordered_map<Element*, std::vector<nopeui::Subscription>> g_subscriptions;

// A dialog needs its host window to open, and its footer buttons report back by
// result, so both live beside the element until it is released.
struct DialogState {
    nopeui_window window = nullptr;
    int buttons = 0;
    nopeui_event_fn handlers[3] = {nullptr, nullptr, nullptr};
    void* users[3] = {nullptr, nullptr, nullptr};
};

inline std::unordered_map<Element*, DialogState> g_dialogs;

// Every open window, so an anchor can be traced back to the window that owns
// its popup layer.
inline std::vector<nopeui_window> g_windows;

// The window a shown popup belongs to; dismissal goes through that window.
inline std::unordered_map<Element*, nopeui_window> g_popups;

inline bool g_initialized = false;

inline nopeui_result Fail(nopeui_result code, const char* message) {
    g_error = message;
    return code;
}

inline nopeui_result Succeed() {
    g_error.clear();
    return NOPEUI_OK;
}

inline std::wstring Widen(nopeui_str text) {
    if (text.data == nullptr || text.size == 0) {
        return {};
    }
    return std::wstring(reinterpret_cast<const wchar_t*>(text.data), text.size);
}

inline nopeui_str Borrow(std::wstring text) {
    constexpr std::size_t kKeep = 32;
    g_borrowed.push_back(std::move(text));
    while (g_borrowed.size() > kKeep) {
        g_borrowed.pop_front();
    }
    const std::wstring& back = g_borrowed.back();
    nopeui_str result{};
    result.data = reinterpret_cast<const nopeui_char16*>(back.data());
    result.size = back.size();
    return result;
}

inline std::string Utf8FromWide(std::wstring_view text) {
    if (text.empty()) {
        return {};
    }
    const int needed = ::WideCharToMultiByte(CP_UTF8, 0, text.data(),
                                             static_cast<int>(text.size()),
                                             nullptr, 0, nullptr, nullptr);
    if (needed <= 0) {
        return {};
    }
    std::string result(static_cast<std::size_t>(needed), '\0');
    ::WideCharToMultiByte(CP_UTF8, 0, text.data(), static_cast<int>(text.size()),
                          result.data(), needed, nullptr, nullptr);
    return result;
}

template <typename T>
T ReadField(const void* base, std::uint32_t size, std::size_t offset, T fallback) {
    if (base == nullptr || size < offset + sizeof(T)) {
        return fallback;
    }
    T value{};
    std::memcpy(&value, static_cast<const char*>(base) + offset, sizeof(T));
    return value;
}

inline Element* ToElement(nopeui_node node) {
    return reinterpret_cast<Element*>(node);
}

inline nopeui_node ToNode(Element* element) {
    return reinterpret_cast<nopeui_node>(element);
}

inline Ref<Element> CreateByType(std::wstring_view type) {
    if (type == L"button") {
        return nopeui::Button::Create(L"");
    }
    if (type == L"toggle_button") {
        return nopeui::ToggleButton::Create(L"");
    }
    if (type == L"check_box") {
        return nopeui::CheckBox::Create(L"");
    }
    if (type == L"radio_button") {
        return nopeui::RadioButton::Create(L"");
    }
    if (type == L"label") {
        return nopeui::Label::Create(L"");
    }
    if (type == L"text_box") {
        return nopeui::TextBox::Create();
    }
    if (type == L"combo_box") {
        return nopeui::ComboBox::Create();
    }
    if (type == L"slider") {
        return nopeui::Slider::Create();
    }
    if (type == L"progress_bar") {
        return nopeui::ProgressBar::Create();
    }
    if (type == L"border") {
        return nopeui::Border::Create();
    }
    if (type == L"canvas") {
        return nopeui::Canvas::Create();
    }
    if (type == L"dock_panel") {
        return nopeui::DockPanel::Create();
    }
    if (type == L"flex_panel") {
        return nopeui::FlexPanel::Create();
    }
    if (type == L"fluid_grid") {
        return nopeui::FluidGrid::Create();
    }
    if (type == L"grid") {
        return nopeui::Grid::Create();
    }
    if (type == L"stack_panel") {
        return nopeui::StackPanel::Create();
    }
    if (type == L"scroll_viewer") {
        return nopeui::ScrollViewer::Create();
    }
    if (type == L"list_box") {
        return nopeui::ListBox::Create();
    }
    if (type == L"flyout") {
        return nopeui::Flyout::Create();
    }
    if (type == L"menu_flyout") {
        return nopeui::ContextMenu::Create();
    }
    if (type == L"tooltip") {
        return nopeui::ToolTip::Create(L"");
    }
    return {};
}

inline const std::wstring_view kKnownTypes[] = {
    L"button",        L"toggle_button", L"check_box",  L"radio_button",
    L"label",         L"text_box",      L"combo_box",  L"slider",
    L"progress_bar",  L"border",        L"canvas",     L"dock_panel",
    L"flex_panel",    L"fluid_grid",    L"grid",       L"stack_panel",
    L"scroll_viewer", L"list_box",      L"flyout",     L"menu_flyout",
    L"tooltip"};

inline const wchar_t* PropertyTypeName(nopeui::PropertyValueType type) {
    switch (type) {
        case nopeui::PropertyValueType::Bool:
            return L"bool";
        case nopeui::PropertyValueType::Int:
            return L"int";
        case nopeui::PropertyValueType::Float:
            return L"float";
        case nopeui::PropertyValueType::Double:
            return L"double";
        case nopeui::PropertyValueType::Color:
            return L"color";
        case nopeui::PropertyValueType::String:
            return L"string";
        case nopeui::PropertyValueType::Thickness:
            return L"thickness";
    }
    return L"unknown";
}

// Property names and type names are ASCII identifiers, so quoting them is all
// the escaping the schema needs.
inline void AppendQuoted(std::wstring& out, const wchar_t* text) {
    out += L'"';
    for (const wchar_t* cursor = text; cursor != nullptr && *cursor != L'\0'; ++cursor) {
        if (*cursor == L'"' || *cursor == L'\\') {
            out += L'\\';
        }
        out += *cursor;
    }
    out += L'"';
}

// Reflects the property tables into one document a binding generator can read.
inline std::wstring SchemaJson() {
    std::wstring out = L"{\"types\":[";
    bool first_type = true;
    for (const std::wstring_view name : kKnownTypes) {
        Ref<Element> sample = CreateByType(name);
        if (!sample) {
            continue;
        }
        if (!first_type) {
            out += L',';
        }
        first_type = false;
        out += L"{\"name\":";
        AppendQuoted(out, std::wstring(name).c_str());
        out += L",\"properties\":[";
        bool first_prop = true;
        for (const nopeui::PropertyMetadata* meta : sample->Properties()) {
            if (meta == nullptr || meta->name == nullptr) {
                continue;
            }
            if (!first_prop) {
                out += L',';
            }
            first_prop = false;
            out += L"{\"name\":";
            AppendQuoted(out, meta->name);
            out += L",\"type\":";
            AppendQuoted(out, PropertyTypeName(meta->type));
            out += L",\"flags\":[";
            const auto bits = static_cast<std::uint32_t>(meta->flags);
            bool first_flag = true;
            const std::pair<std::uint32_t, const wchar_t*> kFlagNames[] = {
                {1u << 0, L"affects_measure"},
                {1u << 1, L"affects_arrange"},
                {1u << 2, L"affects_render"},
                {1u << 3, L"inherits"}};
            for (const auto& [bit, label] : kFlagNames) {
                if ((bits & bit) == 0) {
                    continue;
                }
                if (!first_flag) {
                    out += L',';
                }
                first_flag = false;
                AppendQuoted(out, label);
            }
            out += L"]}";
        }
        out += L"]}";
    }
    out += L"]}";
    return out;
}

// Containers own their children through different entry points, so appending
// asks each kind in turn. Everything else reports NOT_SUPPORTED.
inline bool AppendChild(Element* parent, Element* child) {
    if (auto* panel = dynamic_cast<nopeui::StackPanel*>(parent)) {
        panel->Add(Ref<Element>(child));
        return true;
    }
    if (auto* panel = dynamic_cast<nopeui::FlexPanel*>(parent)) {
        panel->Add(Ref<Element>(child));
        return true;
    }
    if (auto* panel = dynamic_cast<nopeui::Grid*>(parent)) {
        panel->Add(Ref<Element>(child));
        return true;
    }
    if (auto* panel = dynamic_cast<nopeui::DockPanel*>(parent)) {
        panel->Add(Ref<Element>(child));
        return true;
    }
    if (auto* panel = dynamic_cast<nopeui::Canvas*>(parent)) {
        panel->Add(Ref<Element>(child));
        return true;
    }
    if (auto* panel = dynamic_cast<nopeui::FluidGrid*>(parent)) {
        panel->Add(Ref<Element>(child));
        return true;
    }
    if (auto* border = dynamic_cast<nopeui::Border*>(parent)) {
        border->SetChild(Ref<Element>(child));
        return true;
    }
    if (auto* viewer = dynamic_cast<nopeui::ScrollViewer*>(parent)) {
        viewer->SetChild(Ref<Element>(child));
        return true;
    }
    return false;
}

inline bool ValueToProperty(const nopeui_value& value, nopeui::PropertyValue* out) {
    switch (value.kind) {
        case NOPEUI_VALUE_NUMBER:
            *out = nopeui::PropertyValue(static_cast<float>(value.as.number));
            return true;
        case NOPEUI_VALUE_INTEGER:
            *out = nopeui::PropertyValue(static_cast<int>(value.as.integer));
            return true;
        case NOPEUI_VALUE_BOOLEAN:
            *out = nopeui::PropertyValue(value.as.boolean != 0);
            return true;
        case NOPEUI_VALUE_TEXT:
            *out = nopeui::PropertyValue(Widen(value.as.text));
            return true;
        case NOPEUI_VALUE_COLOR:
            *out = nopeui::PropertyValue(value.as.color & 0x00FFFFFFu);
            return true;
        case NOPEUI_VALUE_THICKNESS: {
            nopeui::Thickness thickness;
            thickness.left = static_cast<float>(value.as.thickness.left);
            thickness.top = static_cast<float>(value.as.thickness.top);
            thickness.right = static_cast<float>(value.as.thickness.right);
            thickness.bottom = static_cast<float>(value.as.thickness.bottom);
            *out = nopeui::PropertyValue(thickness);
            return true;
        }
        case NOPEUI_VALUE_NULL:
        case NOPEUI_VALUE_OBJECT:
            return false;
    }
    return false;
}

inline void PropertyToValue(const nopeui::PropertyValue& property, nopeui_value* out) {
    *out = nopeui_value{};
    switch (property.Type()) {
        case nopeui::PropertyValueType::Bool: {
            bool value = false;
            if (property.AsBool(&value)) {
                out->kind = NOPEUI_VALUE_BOOLEAN;
                out->as.boolean = value ? 1 : 0;
            }
            return;
        }
        case nopeui::PropertyValueType::Int: {
            int value = 0;
            if (property.AsInt(&value)) {
                out->kind = NOPEUI_VALUE_INTEGER;
                out->as.integer = value;
            }
            return;
        }
        case nopeui::PropertyValueType::Float: {
            float value = 0.0f;
            if (property.AsFloat(&value)) {
                out->kind = NOPEUI_VALUE_NUMBER;
                out->as.number = static_cast<double>(value);
            }
            return;
        }
        case nopeui::PropertyValueType::Double: {
            double value = 0.0;
            if (property.AsDouble(&value)) {
                out->kind = NOPEUI_VALUE_NUMBER;
                out->as.number = value;
            }
            return;
        }
        case nopeui::PropertyValueType::Color: {
            std::uint32_t value = 0;
            if (property.AsColor(&value)) {
                out->kind = NOPEUI_VALUE_COLOR;
                out->as.color = value;
            }
            return;
        }
        case nopeui::PropertyValueType::String: {
            std::wstring value;
            if (property.AsString(&value)) {
                out->kind = NOPEUI_VALUE_TEXT;
                out->as.text = Borrow(std::move(value));
            }
            return;
        }
        case nopeui::PropertyValueType::Thickness: {
            nopeui::Thickness value;
            if (property.AsThickness(&value)) {
                out->kind = NOPEUI_VALUE_THICKNESS;
                out->as.thickness.left = value.left;
                out->as.thickness.top = value.top;
                out->as.thickness.right = value.right;
                out->as.thickness.bottom = value.bottom;
            }
            return;
        }
    }
}

// The property tables own typing, so one read serves all the get_* calls: the
// table name is resolved first and the stored value comes back as it lives.
inline nopeui_result ReadProperty(nopeui_node node, nopeui_str name, nopeui_value* value) {
    if (node == nullptr || value == nullptr) {
        return Fail(NOPEUI_ERROR_INVALID_ARGUMENT, "node and output are required");
    }
    nopeui::PropertyValue property;
    if (!ToElement(node)->GetProperty(Widen(name), &property)) {
        return Fail(NOPEUI_ERROR_NOT_FOUND, "unknown property");
    }
    PropertyToValue(property, value);
    return Succeed();
}

// The matching write path: build one value and hand it to the store, which is
// the only place that decides whether the type fits the property.
inline nopeui_result WriteProperty(nopeui_node node, nopeui_str name, const nopeui_value& value) {
    if (node == nullptr) {
        return Fail(NOPEUI_ERROR_INVALID_ARGUMENT, "node must not be null");
    }
    nopeui::PropertyValue property;
    if (!ValueToProperty(value, &property)) {
        return Fail(NOPEUI_ERROR_INVALID_ARGUMENT, "unsupported property value");
    }
    if (!ToElement(node)->SetProperty(Widen(name), property)) {
        return Fail(NOPEUI_ERROR_NOT_FOUND, "unknown property");
    }
    return Succeed();
}

inline void DumpNode(Element* element, int depth, std::wstring* out) {
    const nopeui::Rect bounds = element->Bounds();
    wchar_t line[160] = {};
    std::swprintf(line, std::size(line), L"%*s%ls %.1fx%.1f at %.1f,%.1f\n", depth * 2,
                  L"", std::wstring(element->TypeName()).c_str(),
                  static_cast<double>(bounds.width), static_cast<double>(bounds.height),
                  static_cast<double>(bounds.x), static_cast<double>(bounds.y));
    out->append(line);
    std::vector<Element*> children;
    element->CollectChildren(children);
    for (Element* child : children) {
        DumpNode(child, depth + 1, out);
    }
}

inline const nopeui_platform* g_platform = nullptr;

// Whether the backend paints without a desktop window. Only then does the ABI
// need to host the popup layer; a windowed backend gives that job to its host.
inline bool HeadlessBackend() {
    return g_platform != nullptr &&
           (g_platform->capabilities & NOPEUI_CAP_HEADLESS_SURFACE) != 0;
}

// The surface packet grew after its first release, so optional entries are
// read only when the backend says its struct covers them.
inline bool SurfaceHasClosePopup() {
    return g_platform != nullptr && g_platform->surface != nullptr &&
           g_platform->surface->size >=
               offsetof(nopeui_platform_surface, close_popup) +
                   sizeof(g_platform->surface->close_popup);
}

inline bool SurfaceHasNativeHandle() {
    return g_platform != nullptr && g_platform->surface != nullptr &&
           g_platform->surface->size >=
               offsetof(nopeui_platform_surface, native_handle) +
                   sizeof(g_platform->surface->native_handle);
}

inline void DismissPopupLayer(nopeui_window window) {
    if (window == nullptr || !window->overlay) {
        return;
    }
    window->overlay->ClearPopup();
    window->overlay->NotifyPopupClosed();
}

// Gives a headless window the root that owns content and popup together, so a
// dialog or flyout is laid out, painted into the PNG and can be dismissed.
inline void EnsurePopupLayer(nopeui_window window) {
    if (window == nullptr || window->overlay || !window->content || !HeadlessBackend()) {
        return;
    }
    Ref<nopeui::OverlayRoot> root = nopeui::OverlayRoot::Create();
    root->SetPrimaryContent(window->content);
    root->SetPopupHandler(
        [window](Ref<Element> popup, nopeui::Point anchor) {
            if (!window->overlay) {
                return;
            }
            window->overlay->SetPopup(std::move(popup), anchor);
            Element* opened = window->overlay->Popup();
            if (opened != nullptr) {
                opened->OnPopupOpened();
            }
        },
        [window] { DismissPopupLayer(window); });
    window->overlay = std::move(root);
}

// Walks up from an element to the root a window owns, which is how a flyout
// finds the window whose popup layer will dismiss it.
inline nopeui_window WindowOf(Element* element) {
    for (Element* cursor = element; cursor != nullptr; cursor = cursor->Parent()) {
        for (nopeui_window candidate : g_windows) {
            if (candidate->content.Get() == cursor ||
                (candidate->overlay && candidate->overlay.Get() == cursor)) {
                return candidate;
            }
        }
    }
    return nullptr;
}

// A backend that presents itself reports what the tree already saw, in the same
// packet shape the engine hands over. Each kind goes to its own client callback.
inline void WindowBridge(void* user, const nopeui_engine_event* event) {
    auto* window = static_cast<nopeui_window>(user);
    if (window == nullptr || event == nullptr) {
        return;
    }
    if (event->kind == NOPEUI_ENGINE_EVENT_INPUT) {
        if (window->input == nullptr) {
            return;
        }
        window->input(window, event->input, event->x, event->y, event->key,
                      event->wheel, window->input_user);
        return;
    }
    if (window->accessible == nullptr) {
        return;
    }
    window->accessible(window, event->element, event->action,
                       window->accessible_user);
}

inline nopeui_result RenderWindow(nopeui_window window) {
    if (window == nullptr || !window->content) {
        return Fail(NOPEUI_ERROR_STATE, "window has no content");
    }
    if (g_platform == nullptr || g_platform->surface == nullptr) {
        return Fail(NOPEUI_ERROR_STATE, "no backend surface is available");
    }
    const int width = static_cast<int>(window->width);
    const int height = static_cast<int>(window->height);
    if (width <= 0 || height <= 0) {
        return Fail(NOPEUI_ERROR_INVALID_ARGUMENT, "window size must be positive");
    }
    // A headless backend owns its surfaces instead of borrowing a desktop one:
    // painting it needs no shown window and never waits on the compositor.
    const bool headless = (g_platform->capabilities & NOPEUI_CAP_HEADLESS_SURFACE) != 0;
    if (!headless && !window->shown) {
        return Fail(NOPEUI_ERROR_NOT_SUPPORTED,
                    "a windowed backend paints only after the window is shown");
    }
    if (window->surface == nullptr) {
        nopeui_surface_desc desc = NOPEUI_SURFACE_DESC_INIT;
        desc.width = window->width;
        desc.height = window->height;
        desc.scale = 1.0;
        desc.title.data = reinterpret_cast<const nopeui_char16*>(window->title.c_str());
        desc.title.size = window->title.size();
        const nopeui_result created = g_platform->surface->create(
            g_platform->backend, &desc, &window->surface);
        if (created != NOPEUI_OK) {
            return Fail(created, "the backend cannot create a surface");
        }
    }
    // A backend that presents the surface itself is handed the tree once and
    // keeps the frame: the engine does not decide when a host window repaints.
    if (g_platform->surface->attach != nullptr) {
        const nopeui_result attached = g_platform->surface->attach(
            g_platform->backend, window->surface, ToNode(window->content.Get()),
            &WindowBridge, window);
        if (attached == NOPEUI_OK) {
            nopeui_frame frame = NOPEUI_FRAME_INIT;
            return g_platform->surface->present(g_platform->backend, window->surface,
                                                nullptr, &frame);
        }
        if (attached != NOPEUI_ERROR_NOT_SUPPORTED) {
            return Fail(attached, "the backend cannot take the content tree");
        }
    }
    if (!headless) {
        return Fail(NOPEUI_ERROR_NOT_SUPPORTED,
                    "a windowed backend that is not built in paints on its own");
    }
    auto* surface = nopeui::abi::OffscreenSurfaceOf(window->surface);
    if (surface == nullptr) {
        return Fail(NOPEUI_ERROR_NOT_SUPPORTED,
                    "the active backend does not share its target in process");
    }
    // A window that hosts popups paints the layer root, so the PNG shows the
    // dialog or flyout exactly where the window would.
    Element* painted = window->overlay ? window->overlay.Get() : window->content.Get();
    const nopeui::Theme& theme = nopeui::LightTheme();
    painted->SetTheme(&theme);
    painted->Measure(nopeui::Size{static_cast<float>(window->width),
                                  static_cast<float>(window->height)});
    painted->Arrange(nopeui::Rect{0.0f, 0.0f, static_cast<float>(window->width),
                                  static_cast<float>(window->height)});
    if (!surface->BeginDraw().ok()) {
        return Fail(NOPEUI_ERROR_INTERNAL, "cannot begin the offscreen draw");
    }
    // Every frame starts from the theme background: the surface is reused, so
    // without this a dismissed popup would leave its pixels behind.
    surface->Target()->Clear(D2D1::ColorF(
        static_cast<float>((theme.background >> 16) & 0xFFu) / 255.0f,
        static_cast<float>((theme.background >> 8) & 0xFFu) / 255.0f,
        static_cast<float>(theme.background & 0xFFu) / 255.0f, 1.0f));
    painted->Paint(surface->Target());
    if (!surface->EndDraw().ok()) {
        return Fail(NOPEUI_ERROR_INTERNAL, "cannot end the offscreen draw");
    }
    nopeui_frame frame = NOPEUI_FRAME_INIT;
    frame.scale = 1.0;
    return g_platform->surface->present(g_platform->backend, window->surface, nullptr,
                                        &frame);
}


}  // namespace nopeui_c_detail

#endif  // NOPEUI_ABI_DETAIL_H_
