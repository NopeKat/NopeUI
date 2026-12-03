#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <Windows.h>

#include "nopeui_c/nopeui.h"
#include "nopeui_c/platform.h"

#include "offscreen_backend.h"
#include "win32_backend.h"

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
namespace {

using nopeui::Element;
using nopeui::Ref;

static_assert(sizeof(wchar_t) == 2, "the C ABI passes UTF-16 code units");

thread_local std::string g_error;

// Strings handed back to C live here until later calls push them out. A deque
// keeps element addresses stable, so a returned pointer stays valid until it is
// overwritten by the ring.
thread_local std::deque<std::wstring> g_borrowed;

std::mutex g_copies_mutex;
std::unordered_map<const void*, std::size_t> g_copies;

std::unordered_map<Element*, std::vector<nopeui::Subscription>> g_subscriptions;

// A dialog needs its host window to open, and its footer buttons report back by
// result, so both live beside the element until it is released.
struct DialogState {
    nopeui_window window = nullptr;
    int buttons = 0;
    nopeui_event_fn handlers[3] = {nullptr, nullptr, nullptr};
    void* users[3] = {nullptr, nullptr, nullptr};
};

std::unordered_map<Element*, DialogState> g_dialogs;

// Every open window, so an anchor can be traced back to the window that owns
// its popup layer.
std::vector<nopeui_window> g_windows;

// The window a shown popup belongs to; dismissal goes through that window.
std::unordered_map<Element*, nopeui_window> g_popups;

bool g_initialized = false;

nopeui_result Fail(nopeui_result code, const char* message) {
    g_error = message;
    return code;
}

nopeui_result Succeed() {
    g_error.clear();
    return NOPEUI_OK;
}

std::wstring Widen(nopeui_str text) {
    if (text.data == nullptr || text.size == 0) {
        return {};
    }
    return std::wstring(reinterpret_cast<const wchar_t*>(text.data), text.size);
}

nopeui_str Borrow(std::wstring text) {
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

std::string Utf8FromWide(std::wstring_view text) {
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

Element* ToElement(nopeui_node node) {
    return reinterpret_cast<Element*>(node);
}

nopeui_node ToNode(Element* element) {
    return reinterpret_cast<nopeui_node>(element);
}

Ref<Element> CreateByType(std::wstring_view type) {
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

const std::wstring_view kKnownTypes[] = {
    L"button",        L"toggle_button", L"check_box",  L"radio_button",
    L"label",         L"text_box",      L"combo_box",  L"slider",
    L"progress_bar",  L"border",        L"canvas",     L"dock_panel",
    L"flex_panel",    L"fluid_grid",    L"grid",       L"stack_panel",
    L"scroll_viewer", L"list_box",      L"flyout",     L"menu_flyout",
    L"tooltip"};

const wchar_t* PropertyTypeName(nopeui::PropertyValueType type) {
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
void AppendQuoted(std::wstring& out, const wchar_t* text) {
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
std::wstring SchemaJson() {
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
bool AppendChild(Element* parent, Element* child) {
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

bool ValueToProperty(const nopeui_value& value, nopeui::PropertyValue* out) {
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

void PropertyToValue(const nopeui::PropertyValue& property, nopeui_value* out) {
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

void DumpNode(Element* element, int depth, std::wstring* out) {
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

const nopeui_platform* g_platform = nullptr;

// Walks up from an element to the root a window owns, which is how a flyout
// finds the window whose popup layer will dismiss it.
nopeui_window WindowOf(Element* element) {
    for (Element* cursor = element; cursor != nullptr; cursor = cursor->Parent()) {
        for (nopeui_window candidate : g_windows) {
            if (candidate->content.Get() == cursor) {
                return candidate;
            }
        }
    }
    return nullptr;
}

// The window reports what it dispatches; the ABI hands it to the client without
// changing what the content tree already saw.
void InputBridge(void* user, int kind, double x, double y, int32_t key,
                 double wheel) {
    auto* window = static_cast<nopeui_window>(user);
    if (window == nullptr || window->input == nullptr) {
        return;
    }
    window->input(window, kind, x, y, key, wheel, window->input_user);
}

// Accessibility actions are mirrored the same way, after the engine applied
// them, so a host never has to second-guess the content tree.
void AccessibleBridge(void* user, Element* element, int action) {
    auto* window = static_cast<nopeui_window>(user);
    if (window == nullptr || window->accessible == nullptr) {
        return;
    }
    window->accessible(window, ToNode(element), action, window->accessible_user);
}

nopeui_result RenderWindow(nopeui_window window) {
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
    // A windowed backend builds its native surface only when the window is
    // shown: creating a device behind the caller's back can wait on the
    // compositor, and a hidden window has nothing to paint anyway.
    const bool windowed = g_platform->name != nullptr &&
                          std::string_view(g_platform->name) != "offscreen";
    if (windowed && !window->shown) {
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
    // A windowed backend owns the whole present path: hand it the tree once and
    // let it lay out, paint and present on its own schedule. A hidden window is
    // only prepared, never presented, so an offscreen test run stays cheap.
    if (auto* host = nopeui::abi::HostWindowOf(window->surface)) {
        if (host->Content() != window->content.Get()) {
            host->SetContent(Ref<Element>(window->content.Get()));
        }
        host->SetInputObserver(&InputBridge, window);
        host->SetAccessibilityObserver(&AccessibleBridge, window);
        if (!window->shown) {
            return Succeed();
        }
        if (!host->IsVisible()) {
            host->Show();
        }
        nopeui_frame frame = NOPEUI_FRAME_INIT;
        return g_platform->surface->present(g_platform->backend, window->surface, nullptr,
                                            &frame);
    }
    if (windowed) {
        return Fail(NOPEUI_ERROR_NOT_SUPPORTED,
                    "a windowed backend that is not built in paints on its own");
    }
    auto* surface = nopeui::abi::OffscreenSurfaceOf(window->surface);
    if (surface == nullptr) {
        return Fail(NOPEUI_ERROR_NOT_SUPPORTED,
                    "the active backend does not share its target in process");
    }
    window->content->SetTheme(&nopeui::LightTheme());
    window->content->Measure(nopeui::Size{static_cast<float>(window->width),
                                          static_cast<float>(window->height)});
    window->content->Arrange(nopeui::Rect{0.0f, 0.0f, static_cast<float>(window->width),
                                          static_cast<float>(window->height)});
    if (!surface->BeginDraw().ok()) {
        return Fail(NOPEUI_ERROR_INTERNAL, "cannot begin the offscreen draw");
    }
    window->content->Paint(surface->Target());
    if (!surface->EndDraw().ok()) {
        return Fail(NOPEUI_ERROR_INTERNAL, "cannot end the offscreen draw");
    }
    nopeui_frame frame = NOPEUI_FRAME_INIT;
    frame.scale = 1.0;
    return g_platform->surface->present(g_platform->backend, window->surface, nullptr,
                                        &frame);
}

}  // namespace

extern "C" {

const char* nopeui_last_error(void) {
    return g_error.c_str();
}

void nopeui_abi_version(int32_t* major, int32_t* minor) {
    if (major != nullptr) {
        *major = NOPEUI_C_ABI_MAJOR;
    }
    if (minor != nullptr) {
        *minor = NOPEUI_C_ABI_MINOR;
    }
}

nopeui_str nopeui_str_from_utf16(const nopeui_char16* text) {
    nopeui_str result{};
    result.data = text;
    if (text != nullptr) {
        result.size = std::wcslen(reinterpret_cast<const wchar_t*>(text));
    }
    return result;
}

nopeui_result nopeui_str_copy(nopeui_str source, nopeui_str* copy) {
    if (copy == nullptr) {
        return Fail(NOPEUI_ERROR_INVALID_ARGUMENT, "copy must not be null");
    }
    *copy = nopeui_str{};
    if (source.size == 0 || source.data == nullptr) {
        return Succeed();
    }
    auto* buffer = new (std::nothrow) nopeui_char16[source.size];
    if (buffer == nullptr) {
        return Fail(NOPEUI_ERROR_OUT_OF_MEMORY, "cannot allocate the copy");
    }
    std::memcpy(buffer, source.data, source.size * sizeof(nopeui_char16));
    {
        const std::lock_guard<std::mutex> lock(g_copies_mutex);
        g_copies.emplace(buffer, source.size);
    }
    copy->data = buffer;
    copy->size = source.size;
    return Succeed();
}

void nopeui_str_free(nopeui_str* value) {
    if (value == nullptr || value->data == nullptr) {
        return;
    }
    const nopeui_char16* data = value->data;
    {
        const std::lock_guard<std::mutex> lock(g_copies_mutex);
        if (g_copies.erase(data) == 0) {
            return;
        }
    }
    delete[] data;
    value->data = nullptr;
    value->size = 0;
}

nopeui_result nopeui_schema_json(nopeui_str* json) {
    if (json == nullptr) {
        return Fail(NOPEUI_ERROR_INVALID_ARGUMENT, "output must not be null");
    }
    *json = nopeui_str{};
    const std::wstring text = SchemaJson();
    auto* buffer = new (std::nothrow) nopeui_char16[text.size()];
    if (buffer == nullptr) {
        return Fail(NOPEUI_ERROR_OUT_OF_MEMORY, "cannot allocate the schema");
    }
    std::memcpy(buffer, text.data(), text.size() * sizeof(nopeui_char16));
    {
        const std::lock_guard<std::mutex> lock(g_copies_mutex);
        g_copies.emplace(buffer, text.size());
    }
    json->data = buffer;
    json->size = text.size();
    return Succeed();
}

nopeui_result nopeui_init(const nopeui_init_desc* desc) {
    if (desc != nullptr && desc->size < sizeof(std::uint32_t)) {
        return Fail(NOPEUI_ERROR_INVALID_ARGUMENT, "init descriptor is too small");
    }
    if (g_initialized) {
        return Succeed();
    }
    const nopeui_platform* requested = nullptr;
    if (desc != nullptr) {
        requested = ReadField<const nopeui_platform*>(
            desc, desc->size, offsetof(nopeui_init_desc, platform), nullptr);
    }
    if (requested != nullptr) {
        const nopeui_result accepted = nopeui_platform_set(requested, nullptr);
        if (accepted != NOPEUI_OK) {
            return accepted;
        }
    }
    if (g_platform == nullptr) {
        g_platform = nopeui::abi::BuiltinOffscreenPlatform();
    }
    g_initialized = true;
    return Succeed();
}

nopeui_result nopeui_platform_set(const nopeui_platform* platform,
                                  const nopeui_host* host) {
    if (platform == nullptr) {
        return Fail(NOPEUI_ERROR_INVALID_ARGUMENT, "platform must not be null");
    }
    if (platform->size < sizeof(nopeui_platform)) {
        return Fail(NOPEUI_ERROR_INVALID_ARGUMENT, "platform packet is too small");
    }
    const std::uint32_t required = NOPEUI_PLATFORM_VERSION;
    if ((platform->version >> 16) != (required >> 16)) {
        return Fail(NOPEUI_ERROR_NOT_SUPPORTED, "platform ABI major version differs");
    }
    if (platform->surface == nullptr) {
        return Fail(NOPEUI_ERROR_INVALID_ARGUMENT, "a backend must offer surfaces");
    }
    g_platform = platform;
    static_cast<void>(host);
    return Succeed();
}

const nopeui_platform* nopeui_platform_current(void) {
    return g_platform;
}

const nopeui_platform* nopeui_platform_builtin(nopeui_str name) {
    const std::wstring key = Widen(name);
    if (key == L"offscreen") {
        return nopeui::abi::BuiltinOffscreenPlatform();
    }
    if (key == L"win32") {
        return nopeui::abi::BuiltinWin32Platform();
    }
    return nullptr;
}

void nopeui_shutdown(void) {
    g_subscriptions.clear();
    g_dialogs.clear();
    g_borrowed.clear();
    g_platform = nullptr;
    g_initialized = false;
}

nopeui_result nopeui_post(nopeui_task_fn task, void* user) {
    if (task == nullptr) {
        return Fail(NOPEUI_ERROR_INVALID_ARGUMENT, "task must not be null");
    }
    // The offscreen backend has no loop, so work runs straight away.
    task(user);
    return Succeed();
}

nopeui_result nopeui_window_create(const nopeui_window_desc* desc, nopeui_window* window) {
    if (desc == nullptr || window == nullptr) {
        return Fail(NOPEUI_ERROR_INVALID_ARGUMENT, "descriptor and output are required");
    }
    auto* created = new (std::nothrow) nopeui_window_s();
    if (created == nullptr) {
        return Fail(NOPEUI_ERROR_OUT_OF_MEMORY, "cannot allocate the window");
    }
    const nopeui_str title =
        ReadField<nopeui_str>(desc, desc->size, offsetof(nopeui_window_desc, title),
                              nopeui_str{});
    created->title = Widen(title);
    const double width =
        ReadField<double>(desc, desc->size, offsetof(nopeui_window_desc, width), 800.0);
    const double height =
        ReadField<double>(desc, desc->size, offsetof(nopeui_window_desc, height), 600.0);
    created->width = width > 0.0 ? width : 800.0;
    created->height = height > 0.0 ? height : 600.0;
    g_windows.push_back(created);
    *window = created;
    return Succeed();
}

nopeui_result nopeui_window_set_content(nopeui_window window, nopeui_node content) {
    if (window == nullptr) {
        return Fail(NOPEUI_ERROR_INVALID_ARGUMENT, "window must not be null");
    }
    Ref<Element> next;
    if (content != nullptr) {
        next = Ref<Element>(ToElement(content));
    }
    window->content = next;
    return Succeed();
}

nopeui_node nopeui_window_content(nopeui_window window) {
    if (window == nullptr || !window->content) {
        return nullptr;
    }
    return ToNode(window->content.Get());
}

nopeui_result nopeui_window_show(nopeui_window window) {
    if (window == nullptr) {
        return Fail(NOPEUI_ERROR_INVALID_ARGUMENT, "window must not be null");
    }
    window->shown = true;
    if (auto* host = nopeui::abi::HostWindowOf(window->surface)) {
        if (!host->IsVisible()) {
            host->Show();
        }
        return Succeed();
    }
    // The first show is what creates and presents a native surface.
    if (g_platform != nullptr && g_platform->name != nullptr &&
        std::string_view(g_platform->name) != "offscreen") {
        return RenderWindow(window);
    }
    return Succeed();
}

nopeui_result nopeui_window_set_title(nopeui_window window, nopeui_str title) {
    if (window == nullptr) {
        return Fail(NOPEUI_ERROR_INVALID_ARGUMENT, "window must not be null");
    }
    window->title = Widen(title);
    return Succeed();
}

nopeui_result nopeui_window_invalidate(nopeui_window window) {
    if (window == nullptr) {
        return Fail(NOPEUI_ERROR_INVALID_ARGUMENT, "window must not be null");
    }
    if (!window->shown) {
        return Succeed();
    }
    return RenderWindow(window);
}

nopeui_result nopeui_window_close(nopeui_window window) {
    if (window == nullptr) {
        return Fail(NOPEUI_ERROR_INVALID_ARGUMENT, "window must not be null");
    }
    if (window->surface != nullptr && g_platform != nullptr &&
        g_platform->surface != nullptr) {
        if (auto* host = nopeui::abi::HostWindowOf(window->surface)) {
            host->SetInputObserver(nullptr, nullptr);
            host->SetAccessibilityObserver(nullptr, nullptr);
        }
        g_platform->surface->destroy(g_platform->backend, window->surface);
        window->surface = nullptr;
    }
    window->content = Ref<Element>();
    for (auto it = g_popups.begin(); it != g_popups.end();) {
        it = it->second == window ? g_popups.erase(it) : std::next(it);
    }
    g_windows.erase(std::remove(g_windows.begin(), g_windows.end(), window),
                    g_windows.end());
    delete window;
    return Succeed();
}

nopeui_result nopeui_window_run(nopeui_window window) {
    if (window == nullptr) {
        return Fail(NOPEUI_ERROR_INVALID_ARGUMENT, "window must not be null");
    }
    if (g_platform != nullptr && g_platform->loop != nullptr &&
        g_platform->loop->run != nullptr) {
        return g_platform->loop->run(g_platform->backend);
    }
    return RenderWindow(window);
}

nopeui_result nopeui_window_close_popup(nopeui_window window) {
    if (window == nullptr) {
        return Fail(NOPEUI_ERROR_INVALID_ARGUMENT, "window must not be null");
    }
    if (auto* host = nopeui::abi::HostWindowOf(window->surface)) {
        host->ClosePopup();
        return Succeed();
    }
    return Fail(NOPEUI_ERROR_NOT_SUPPORTED,
                "an offscreen surface has no popup layer to dismiss");
}

void* nopeui_window_native(nopeui_window window) {
    if (window == nullptr) {
        return nullptr;
    }
    if (auto* host = nopeui::abi::HostWindowOf(window->surface)) {
        return host->Handle();
    }
    return nullptr;
}

void nopeui_quit(void) {}

nopeui_result nopeui_window_on_close(nopeui_window window, nopeui_event_fn callback,
                                     void* user) {
    if (window == nullptr) {
        return Fail(NOPEUI_ERROR_INVALID_ARGUMENT, "window must not be null");
    }
    // Nothing can close an offscreen window, so the handler is accepted but
    // never raised. It is kept for API symmetry with the windowed backend.
    static_cast<void>(callback);
    static_cast<void>(user);
    return Succeed();
}

nopeui_result nopeui_window_on_input(nopeui_window window, nopeui_input_fn callback,
                                     void* user) {
    if (window == nullptr) {
        return Fail(NOPEUI_ERROR_INVALID_ARGUMENT, "window must not be null");
    }
    window->input = callback;
    window->input_user = user;
    return Succeed();
}

nopeui_result nopeui_window_on_accessible(nopeui_window window,
                                          nopeui_accessible_fn callback, void* user) {
    if (window == nullptr) {
        return Fail(NOPEUI_ERROR_INVALID_ARGUMENT, "window must not be null");
    }
    window->accessible = callback;
    window->accessible_user = user;
    return Succeed();
}

nopeui_result nopeui_window_render_png(nopeui_window window, nopeui_str path) {
    if (window == nullptr) {
        return Fail(NOPEUI_ERROR_INVALID_ARGUMENT, "window must not be null");
    }
    const nopeui_result rendered = RenderWindow(window);
    if (rendered != NOPEUI_OK) {
        return rendered;
    }
    const std::string utf8 = Utf8FromWide(Widen(path));
    if (utf8.empty()) {
        return Fail(NOPEUI_ERROR_INVALID_ARGUMENT, "path must not be empty");
    }
    auto* surface = nopeui::abi::OffscreenSurfaceOf(window->surface);
    if (surface == nullptr) {
        return Fail(NOPEUI_ERROR_NOT_SUPPORTED, "the backend surface is not readable");
    }
    if (!surface->SavePng(utf8).ok()) {
        return Fail(NOPEUI_ERROR_INTERNAL, "cannot write the image");
    }
    return Succeed();
}

nopeui_result nopeui_node_create(nopeui_str type_name, nopeui_node* node) {
    if (node == nullptr) {
        return Fail(NOPEUI_ERROR_INVALID_ARGUMENT, "node output is required");
    }
    *node = nullptr;
    Ref<Element> created = CreateByType(Widen(type_name));
    if (!created) {
        return Fail(NOPEUI_ERROR_NOT_FOUND, "unknown node type");
    }
    created->AddRef();
    *node = ToNode(created.Get());
    return Succeed();
}

nopeui_node nopeui_node_retain(nopeui_node node) {
    if (node != nullptr) {
        ToElement(node)->AddRef();
    }
    return node;
}

void nopeui_node_release(nopeui_node node) {
    if (node != nullptr) {
        ToElement(node)->Release();
    }
}

nopeui_result nopeui_node_append_child(nopeui_node parent, nopeui_node child) {
    if (parent == nullptr || child == nullptr) {
        return Fail(NOPEUI_ERROR_INVALID_ARGUMENT, "parent and child are required");
    }
    Element* parent_element = ToElement(parent);
    if (!AppendChild(parent_element, ToElement(child))) {
        return Fail(NOPEUI_ERROR_NOT_SUPPORTED, "the parent takes no children");
    }
    return Succeed();
}

nopeui_result nopeui_node_insert_child(nopeui_node parent, uint32_t index,
                                       nopeui_node child) {
    if (parent == nullptr || child == nullptr) {
        return Fail(NOPEUI_ERROR_INVALID_ARGUMENT, "parent and child are required");
    }
    // The handle is consumed only when the container accepts it, so the range
    // is checked against the tree first.
    Element* element = ToElement(parent);
    std::vector<Element*> children;
    element->CollectChildren(children);
    if (index > children.size()) {
        return Fail(NOPEUI_ERROR_INVALID_ARGUMENT, "index is out of range");
    }
    if (!element->InsertChild(index, Ref<Element>(ToElement(child)))) {
        return Fail(NOPEUI_ERROR_NOT_SUPPORTED, "the parent rejects that index");
    }
    return Succeed();
}

nopeui_result nopeui_node_remove_child(nopeui_node parent, nopeui_node child) {
    if (parent == nullptr || child == nullptr) {
        return Fail(NOPEUI_ERROR_INVALID_ARGUMENT, "parent and child are required");
    }
    Element* element = ToElement(child);
    // Take the reference before the container drops its own, otherwise the node
    // can reach zero and die before the caller gets a handle back.
    element->AddRef();
    if (!ToElement(parent)->RemoveChild(element)) {
        element->Release();
        return Fail(NOPEUI_ERROR_NOT_FOUND, "the child is not attached here");
    }
    return Succeed();
}

nopeui_result nopeui_node_clear_children(nopeui_node node) {
    if (node == nullptr) {
        return Fail(NOPEUI_ERROR_INVALID_ARGUMENT, "node must not be null");
    }
    ToElement(node)->ClearChildren();
    return Succeed();
}

uint32_t nopeui_node_child_count(nopeui_node node) {
    if (node == nullptr) {
        return 0;
    }
    std::vector<Element*> children;
    ToElement(node)->CollectChildren(children);
    return static_cast<uint32_t>(children.size());
}

nopeui_node nopeui_node_child(nopeui_node node, uint32_t index) {
    if (node == nullptr) {
        return nullptr;
    }
    std::vector<Element*> children;
    ToElement(node)->CollectChildren(children);
    if (index >= children.size()) {
        return nullptr;
    }
    return ToNode(children[index]);
}

nopeui_result nopeui_node_apply(nopeui_node node, const nopeui_prop* props, uint32_t count) {
    if (node == nullptr) {
        return Fail(NOPEUI_ERROR_INVALID_ARGUMENT, "node must not be null");
    }
    if (props == nullptr && count != 0) {
        return Fail(NOPEUI_ERROR_INVALID_ARGUMENT, "properties are required");
    }
    Element* element = ToElement(node);
    for (uint32_t index = 0; index < count; ++index) {
        nopeui::PropertyValue value;
        if (!ValueToProperty(props[index].value, &value)) {
            return Fail(NOPEUI_ERROR_INVALID_ARGUMENT, "unsupported property value");
        }
        if (!element->SetProperty(Widen(props[index].name), value)) {
            return Fail(NOPEUI_ERROR_NOT_FOUND, "unknown property");
        }
    }
    return Succeed();
}

nopeui_result nopeui_node_set_str(nopeui_node node, nopeui_str name, nopeui_str value) {
    nopeui_prop write{name, nopeui_value{NOPEUI_VALUE_TEXT, {}}};
    write.value.as.text = value;
    return nopeui_node_apply(node, &write, 1);
}

nopeui_result nopeui_node_set_number(nopeui_node node, nopeui_str name, double value) {
    nopeui_prop write{name, nopeui_value{NOPEUI_VALUE_NUMBER, {}}};
    write.value.as.number = value;
    return nopeui_node_apply(node, &write, 1);
}

nopeui_result nopeui_node_set_bool(nopeui_node node, nopeui_str name, int32_t value) {
    nopeui_prop write{name, nopeui_value{NOPEUI_VALUE_BOOLEAN, {}}};
    write.value.as.boolean = value;
    return nopeui_node_apply(node, &write, 1);
}

nopeui_result nopeui_node_set_color(nopeui_node node, nopeui_str name, uint32_t argb) {
    nopeui_prop write{name, nopeui_value{NOPEUI_VALUE_COLOR, {}}};
    write.value.as.color = argb;
    return nopeui_node_apply(node, &write, 1);
}

nopeui_result nopeui_node_set_thickness(nopeui_node node, nopeui_str name,
                                        double left, double top, double right,
                                        double bottom) {
    nopeui_prop write{name, nopeui_value{NOPEUI_VALUE_THICKNESS, {}}};
    write.value.as.thickness.left = left;
    write.value.as.thickness.top = top;
    write.value.as.thickness.right = right;
    write.value.as.thickness.bottom = bottom;
    return nopeui_node_apply(node, &write, 1);
}

nopeui_result nopeui_node_get_str(nopeui_node node, nopeui_str name, nopeui_str* value) {
    if (node == nullptr || value == nullptr) {
        return Fail(NOPEUI_ERROR_INVALID_ARGUMENT, "node and output are required");
    }
    nopeui::PropertyValue property;
    if (!ToElement(node)->GetProperty(Widen(name), &property)) {
        return Fail(NOPEUI_ERROR_NOT_FOUND, "unknown property");
    }
    std::wstring text;
    if (!property.AsString(&text)) {
        return Fail(NOPEUI_ERROR_INVALID_ARGUMENT, "the property is not a string");
    }
    *value = Borrow(std::move(text));
    return Succeed();
}

nopeui_result nopeui_node_get_number(nopeui_node node, nopeui_str name, double* value) {
    if (node == nullptr || value == nullptr) {
        return Fail(NOPEUI_ERROR_INVALID_ARGUMENT, "node and output are required");
    }
    nopeui::PropertyValue property;
    if (!ToElement(node)->GetProperty(Widen(name), &property)) {
        return Fail(NOPEUI_ERROR_NOT_FOUND, "unknown property");
    }
    nopeui_value converted{};
    PropertyToValue(property, &converted);
    if (converted.kind != NOPEUI_VALUE_NUMBER) {
        return Fail(NOPEUI_ERROR_INVALID_ARGUMENT, "the property is not a number");
    }
    *value = converted.as.number;
    return Succeed();
}

nopeui_result nopeui_node_get_bool(nopeui_node node, nopeui_str name, int32_t* value) {
    if (node == nullptr || value == nullptr) {
        return Fail(NOPEUI_ERROR_INVALID_ARGUMENT, "node and output are required");
    }
    nopeui::PropertyValue property;
    if (!ToElement(node)->GetProperty(Widen(name), &property)) {
        return Fail(NOPEUI_ERROR_NOT_FOUND, "unknown property");
    }
    bool flag = false;
    if (!property.AsBool(&flag)) {
        return Fail(NOPEUI_ERROR_INVALID_ARGUMENT, "the property is not a boolean");
    }
    *value = flag ? 1 : 0;
    return Succeed();
}

nopeui_result nopeui_node_get_color(nopeui_node node, nopeui_str name, uint32_t* argb) {
    if (node == nullptr || argb == nullptr) {
        return Fail(NOPEUI_ERROR_INVALID_ARGUMENT, "node and output are required");
    }
    nopeui::PropertyValue property;
    if (!ToElement(node)->GetProperty(Widen(name), &property)) {
        return Fail(NOPEUI_ERROR_NOT_FOUND, "unknown property");
    }
    std::uint32_t color = 0;
    if (!property.AsColor(&color)) {
        return Fail(NOPEUI_ERROR_INVALID_ARGUMENT, "the property is not a color");
    }
    *argb = color;
    return Succeed();
}

nopeui_result nopeui_node_get_thickness(nopeui_node node, nopeui_str name, double* left,
                                        double* top, double* right, double* bottom) {
    if (node == nullptr || left == nullptr || top == nullptr || right == nullptr ||
        bottom == nullptr) {
        return Fail(NOPEUI_ERROR_INVALID_ARGUMENT, "node and outputs are required");
    }
    nopeui::PropertyValue property;
    if (!ToElement(node)->GetProperty(Widen(name), &property)) {
        return Fail(NOPEUI_ERROR_NOT_FOUND, "unknown property");
    }
    nopeui::Thickness thickness;
    if (!property.AsThickness(&thickness)) {
        return Fail(NOPEUI_ERROR_INVALID_ARGUMENT, "the property is not a thickness");
    }
    *left = thickness.left;
    *top = thickness.top;
    *right = thickness.right;
    *bottom = thickness.bottom;
    return Succeed();
}

nopeui_result nopeui_node_focus(nopeui_node node) {
    if (node == nullptr) {
        return Fail(NOPEUI_ERROR_INVALID_ARGUMENT, "node must not be null");
    }
    ToElement(node)->RequestFocus();
    return Succeed();
}

nopeui_result nopeui_node_invalidate(nopeui_node node) {
    if (node == nullptr) {
        return Fail(NOPEUI_ERROR_INVALID_ARGUMENT, "node must not be null");
    }
    ToElement(node)->Invalidate();
    return Succeed();
}

nopeui_result nopeui_node_on(nopeui_node node, nopeui_event_kind kind,
                            nopeui_event_fn callback, void* user) {
    if (node == nullptr) {
        return Fail(NOPEUI_ERROR_INVALID_ARGUMENT, "node must not be null");
    }
    Element* element = ToElement(node);
    if (callback == nullptr) {
        g_subscriptions.erase(element);
        return Succeed();
    }
    if (kind != NOPEUI_EVENT_CLICK) {
        return Fail(NOPEUI_ERROR_NOT_SUPPORTED, "only click is wired in this build");
    }
    auto* button = dynamic_cast<nopeui::Button*>(element);
    if (button == nullptr) {
        return Fail(NOPEUI_ERROR_NOT_SUPPORTED, "the node is not clickable");
    }
    auto subscription = button->SubscribeClick([element, callback, user]() {
        nopeui_event event{};
        event.size = sizeof(nopeui_event);
        event.kind = NOPEUI_EVENT_CLICK;
        event.target = ToNode(element);
        callback(user, &event);
    });
    g_subscriptions[element].push_back(std::move(subscription));
    return Succeed();
}

nopeui_result nopeui_button_create(nopeui_button* button) {
    if (button == nullptr) {
        return Fail(NOPEUI_ERROR_INVALID_ARGUMENT, "button output is required");
    }
    Ref<Element> created = nopeui::Button::Create(L"");
    created->AddRef();
    *button = ToNode(created.Get());
    return Succeed();
}

nopeui_result nopeui_button_set_text(nopeui_button button, nopeui_str text) {
    if (dynamic_cast<nopeui::Button*>(ToElement(button)) == nullptr) {
        return Fail(NOPEUI_ERROR_INVALID_ARGUMENT, "handle is not a button");
    }
    // The caption is a regular property, so it takes the same write path.
    return nopeui_node_set_str(button, nopeui_str_from_utf16(u"Text"), text);
}

nopeui_result nopeui_button_on_click(nopeui_button button, nopeui_event_fn callback,
                                     void* user) {
    return nopeui_node_on(button, NOPEUI_EVENT_CLICK, callback, user);
}

nopeui_result nopeui_toggle_button_create(nopeui_toggle_button* button) {
    if (button == nullptr) {
        return Fail(NOPEUI_ERROR_INVALID_ARGUMENT, "button output is required");
    }
    Ref<Element> created = nopeui::ToggleButton::Create(L"");
    created->AddRef();
    *button = ToNode(created.Get());
    return Succeed();
}

nopeui_result nopeui_toggle_button_set_text(nopeui_toggle_button button,
                                            nopeui_str text) {
    if (dynamic_cast<nopeui::ToggleButton*>(ToElement(button)) == nullptr) {
        return Fail(NOPEUI_ERROR_INVALID_ARGUMENT, "handle is not a toggle button");
    }
    return nopeui_node_set_str(button, nopeui_str_from_utf16(u"Text"), text);
}

nopeui_result nopeui_toggle_button_set_checked(nopeui_toggle_button button,
                                               int32_t checked) {
    if (dynamic_cast<nopeui::ToggleButton*>(ToElement(button)) == nullptr) {
        return Fail(NOPEUI_ERROR_INVALID_ARGUMENT, "handle is not a toggle button");
    }
    return nopeui_node_set_bool(button, nopeui_str_from_utf16(u"IsChecked"), checked);
}

nopeui_result nopeui_text_box_create(nopeui_text_box* text_box) {
    if (text_box == nullptr) {
        return Fail(NOPEUI_ERROR_INVALID_ARGUMENT, "text box output is required");
    }
    Ref<Element> created = nopeui::TextBox::Create();
    created->AddRef();
    *text_box = ToNode(created.Get());
    return Succeed();
}

nopeui_result nopeui_text_box_set_text(nopeui_text_box text_box, nopeui_str text) {
    auto* target = dynamic_cast<nopeui::TextBox*>(ToElement(text_box));
    if (target == nullptr) {
        return Fail(NOPEUI_ERROR_INVALID_ARGUMENT, "handle is not a text box");
    }
    target->SetText(Widen(text));
    return Succeed();
}

nopeui_result nopeui_text_box_get_text(nopeui_text_box text_box, nopeui_str* text) {
    if (text == nullptr) {
        return Fail(NOPEUI_ERROR_INVALID_ARGUMENT, "text output is required");
    }
    auto* target = dynamic_cast<nopeui::TextBox*>(ToElement(text_box));
    if (target == nullptr) {
        return Fail(NOPEUI_ERROR_INVALID_ARGUMENT, "handle is not a text box");
    }
    *text = Borrow(target->Text());
    return Succeed();
}

nopeui_result nopeui_text_box_set_placeholder(nopeui_text_box text_box,
                                              nopeui_str text) {
    auto* target = dynamic_cast<nopeui::TextBox*>(ToElement(text_box));
    if (target == nullptr) {
        return Fail(NOPEUI_ERROR_INVALID_ARGUMENT, "handle is not a text box");
    }
    target->SetPlaceholder(Widen(text));
    return Succeed();
}

nopeui_result nopeui_combo_box_create(nopeui_combo_box* combo_box) {
    if (combo_box == nullptr) {
        return Fail(NOPEUI_ERROR_INVALID_ARGUMENT, "combo box output is required");
    }
    Ref<Element> created = nopeui::ComboBox::Create();
    created->AddRef();
    *combo_box = ToNode(created.Get());
    return Succeed();
}

nopeui_result nopeui_combo_box_add_item(nopeui_combo_box combo_box, nopeui_str text) {
    auto* target = dynamic_cast<nopeui::ComboBox*>(ToElement(combo_box));
    if (target == nullptr) {
        return Fail(NOPEUI_ERROR_INVALID_ARGUMENT, "handle is not a combo box");
    }
    std::vector<std::wstring> items;
    items.reserve(target->ItemCount() + 1);
    for (std::size_t index = 0; index < target->ItemCount(); ++index) {
        items.push_back(target->ItemText(index));
    }
    items.push_back(Widen(text));
    target->SetItems(std::move(items));
    return Succeed();
}

nopeui_result nopeui_combo_box_clear_items(nopeui_combo_box combo_box) {
    auto* target = dynamic_cast<nopeui::ComboBox*>(ToElement(combo_box));
    if (target == nullptr) {
        return Fail(NOPEUI_ERROR_INVALID_ARGUMENT, "handle is not a combo box");
    }
    target->SetItems({});
    return Succeed();
}

nopeui_result nopeui_combo_box_set_selected(nopeui_combo_box combo_box,
                                            int32_t index) {
    auto* target = dynamic_cast<nopeui::ComboBox*>(ToElement(combo_box));
    if (target == nullptr) {
        return Fail(NOPEUI_ERROR_INVALID_ARGUMENT, "handle is not a combo box");
    }
    if (index < 0) {
        target->ClearSelection();
        return Succeed();
    }
    if (static_cast<std::size_t>(index) >= target->ItemCount()) {
        return Fail(NOPEUI_ERROR_INVALID_ARGUMENT, "index is out of range");
    }
    target->SetSelectedIndex(static_cast<std::size_t>(index));
    return Succeed();
}

nopeui_result nopeui_combo_box_selected(nopeui_combo_box combo_box, int32_t* index) {
    if (index == nullptr) {
        return Fail(NOPEUI_ERROR_INVALID_ARGUMENT, "index output is required");
    }
    auto* target = dynamic_cast<nopeui::ComboBox*>(ToElement(combo_box));
    if (target == nullptr) {
        return Fail(NOPEUI_ERROR_INVALID_ARGUMENT, "handle is not a combo box");
    }
    const std::size_t selected = target->SelectedIndex();
    *index = selected == nopeui::ComboBox::kNoSelection
                 ? -1
                 : static_cast<int32_t>(selected);
    return Succeed();
}

nopeui_result nopeui_list_box_create(nopeui_list_box* list_box) {
    if (list_box == nullptr) {
        return Fail(NOPEUI_ERROR_INVALID_ARGUMENT, "list box output is required");
    }
    Ref<Element> created = nopeui::ListBox::Create();
    created->AddRef();
    *list_box = ToNode(created.Get());
    return Succeed();
}

nopeui_result nopeui_list_box_add_item(nopeui_list_box list_box, nopeui_str text) {
    auto* target = dynamic_cast<nopeui::ListBox*>(ToElement(list_box));
    if (target == nullptr) {
        return Fail(NOPEUI_ERROR_INVALID_ARGUMENT, "handle is not a list box");
    }
    std::vector<std::wstring> items;
    items.reserve(target->ItemCount() + 1);
    for (std::size_t index = 0; index < target->ItemCount(); ++index) {
        items.push_back(target->ItemText(index));
    }
    items.push_back(Widen(text));
    target->SetItems(std::move(items));
    return Succeed();
}

nopeui_result nopeui_list_box_clear_items(nopeui_list_box list_box) {
    auto* target = dynamic_cast<nopeui::ListBox*>(ToElement(list_box));
    if (target == nullptr) {
        return Fail(NOPEUI_ERROR_INVALID_ARGUMENT, "handle is not a list box");
    }
    target->SetItems({});
    return Succeed();
}

nopeui_result nopeui_list_box_set_selected(nopeui_list_box list_box, int32_t index) {
    auto* target = dynamic_cast<nopeui::ListBox*>(ToElement(list_box));
    if (target == nullptr) {
        return Fail(NOPEUI_ERROR_INVALID_ARGUMENT, "handle is not a list box");
    }
    if (index < 0) {
        target->ClearSelection();
        return Succeed();
    }
    if (static_cast<std::size_t>(index) >= target->ItemCount()) {
        return Fail(NOPEUI_ERROR_INVALID_ARGUMENT, "index is out of range");
    }
    target->SetSelectedIndex(static_cast<std::size_t>(index));
    return Succeed();
}

nopeui_result nopeui_content_dialog_create(nopeui_window window,
                                           nopeui_content_dialog* dialog) {
    if (window == nullptr || dialog == nullptr) {
        return Fail(NOPEUI_ERROR_INVALID_ARGUMENT, "window and output are required");
    }
    if (!window->content) {
        return Fail(NOPEUI_ERROR_STATE, "the window needs content before a dialog");
    }
    Ref<nopeui::ContentDialog> created = nopeui::ContentDialog::Create();
    created->AddRef();
    Element* raw = created.Get();
    g_dialogs[raw] = DialogState{window, 0, {}, {}};
    created->SetOnResult([raw](nopeui::ContentDialogResult result) {
        const auto found = g_dialogs.find(raw);
        if (found == g_dialogs.end()) {
            return;
        }
        const int index = result == nopeui::ContentDialogResult::Primary
                              ? 0
                              : (result == nopeui::ContentDialogResult::Secondary ? 1 : 2);
        nopeui_event_fn callback = found->second.handlers[index];
        if (callback == nullptr) {
            return;
        }
        nopeui_event event{};
        event.size = sizeof(nopeui_event);
        event.kind = NOPEUI_EVENT_CLICK;
        event.target = ToNode(raw);
        callback(found->second.users[index], &event);
    });
    *dialog = ToNode(raw);
    return Succeed();
}

nopeui_result nopeui_content_dialog_set_title(nopeui_content_dialog dialog,
                                              nopeui_str title) {
    auto* target = dynamic_cast<nopeui::ContentDialog*>(ToElement(dialog));
    if (target == nullptr) {
        return Fail(NOPEUI_ERROR_INVALID_ARGUMENT, "handle is not a dialog");
    }
    target->SetTitle(Widen(title));
    return Succeed();
}

nopeui_result nopeui_content_dialog_set_message(nopeui_content_dialog dialog,
                                                nopeui_str message) {
    auto* target = dynamic_cast<nopeui::ContentDialog*>(ToElement(dialog));
    if (target == nullptr) {
        return Fail(NOPEUI_ERROR_INVALID_ARGUMENT, "handle is not a dialog");
    }
    target->SetMessage(Widen(message));
    return Succeed();
}

nopeui_result nopeui_content_dialog_add_button(nopeui_content_dialog dialog,
                                               nopeui_str text,
                                               nopeui_event_fn callback, void* user) {
    auto* target = dynamic_cast<nopeui::ContentDialog*>(ToElement(dialog));
    if (target == nullptr) {
        return Fail(NOPEUI_ERROR_INVALID_ARGUMENT, "handle is not a dialog");
    }
    const auto found = g_dialogs.find(target);
    if (found == g_dialogs.end()) {
        return Fail(NOPEUI_ERROR_STATE, "the dialog was not created by this ABI");
    }
    DialogState& state = found->second;
    if (state.buttons >= 3) {
        return Fail(NOPEUI_ERROR_STATE, "a dialog takes at most three buttons");
    }
    const std::wstring caption = Widen(text);
    switch (state.buttons) {
        case 0:
            target->SetPrimaryButtonText(caption);
            break;
        case 1:
            target->SetSecondaryButtonText(caption);
            break;
        default:
            target->SetCloseButtonText(caption);
            break;
    }
    state.handlers[state.buttons] = callback;
    state.users[state.buttons] = user;
    ++state.buttons;
    return Succeed();
}

nopeui_result nopeui_content_dialog_show(nopeui_content_dialog dialog) {
    auto* target = dynamic_cast<nopeui::ContentDialog*>(ToElement(dialog));
    if (target == nullptr) {
        return Fail(NOPEUI_ERROR_INVALID_ARGUMENT, "handle is not a dialog");
    }
    const auto found = g_dialogs.find(target);
    if (found == g_dialogs.end() || found->second.window == nullptr) {
        return Fail(NOPEUI_ERROR_STATE, "the dialog lost its host window");
    }
    nopeui_window window = found->second.window;
    if (!window->content) {
        return Fail(NOPEUI_ERROR_STATE, "the host window has no content");
    }
    target->Show(*window->content.Get());
    return Succeed();
}

nopeui_result nopeui_content_dialog_close(nopeui_content_dialog dialog) {
    auto* target = dynamic_cast<nopeui::ContentDialog*>(ToElement(dialog));
    if (target == nullptr) {
        return Fail(NOPEUI_ERROR_INVALID_ARGUMENT, "handle is not a dialog");
    }
    target->Hide();
    return Succeed();
}

nopeui_result nopeui_flyout_create(nopeui_flyout* flyout) {
    if (flyout == nullptr) {
        return Fail(NOPEUI_ERROR_INVALID_ARGUMENT, "flyout output is required");
    }
    Ref<Element> created = nopeui::Flyout::Create();
    created->AddRef();
    *flyout = ToNode(created.Get());
    return Succeed();
}

nopeui_result nopeui_flyout_set_content(nopeui_flyout flyout, nopeui_node content) {
    auto* target = dynamic_cast<nopeui::Flyout*>(ToElement(flyout));
    if (target == nullptr || content == nullptr) {
        return Fail(NOPEUI_ERROR_INVALID_ARGUMENT, "flyout and content are required");
    }
    target->SetContent(Ref<Element>(ToElement(content)));
    return Succeed();
}

nopeui_result nopeui_flyout_show_at(nopeui_flyout flyout, nopeui_node anchor) {
    if (flyout == nullptr || anchor == nullptr) {
        return Fail(NOPEUI_ERROR_INVALID_ARGUMENT, "flyout and anchor are required");
    }
    Element* popup = ToElement(flyout);
    popup->AddRef();
    g_popups[popup] = WindowOf(ToElement(anchor));
    ToElement(anchor)->RequestPopup(Ref<Element>(popup), nopeui::Point{});
    return Succeed();
}

nopeui_result nopeui_flyout_close(nopeui_flyout flyout) {
    if (flyout == nullptr) {
        return Fail(NOPEUI_ERROR_INVALID_ARGUMENT, "flyout must not be null");
    }
    Element* popup = ToElement(flyout);
    const auto entry = g_popups.find(popup);
    if (entry == g_popups.end()) {
        return Fail(NOPEUI_ERROR_NOT_FOUND, "the flyout was never shown");
    }
    nopeui_window owner = entry->second;
    g_popups.erase(entry);
    if (owner == nullptr) {
        return Fail(NOPEUI_ERROR_NOT_SUPPORTED,
                    "the anchor does not belong to a window");
    }
    // An offscreen window has no popup layer, so nothing was ever on screen and
    // forgetting the record is the whole dismissal.
    if (nopeui::abi::HostWindowOf(owner->surface) == nullptr) {
        return Succeed();
    }
    return nopeui_window_close_popup(owner);
}

nopeui_result nopeui_menu_flyout_create(nopeui_menu_flyout* menu) {
    if (menu == nullptr) {
        return Fail(NOPEUI_ERROR_INVALID_ARGUMENT, "menu output is required");
    }
    Ref<Element> created = nopeui::ContextMenu::Create();
    created->AddRef();
    *menu = ToNode(created.Get());
    return Succeed();
}

nopeui_result nopeui_menu_flyout_add_item(nopeui_menu_flyout menu, nopeui_str text,
                                          nopeui_event_fn callback, void* user) {
    auto* target = dynamic_cast<nopeui::ContextMenu*>(ToElement(menu));
    if (target == nullptr) {
        return Fail(NOPEUI_ERROR_INVALID_ARGUMENT, "handle is not a menu flyout");
    }
    Element* self = ToElement(menu);
    target->AddItem(Widen(text), [self, callback, user]() {
        if (callback == nullptr) {
            return;
        }
        nopeui_event event{};
        event.size = sizeof(nopeui_event);
        event.kind = NOPEUI_EVENT_CLICK;
        event.target = ToNode(self);
        callback(user, &event);
    });
    return Succeed();
}

nopeui_result nopeui_menu_flyout_add_separator(nopeui_menu_flyout menu) {
    auto* target = dynamic_cast<nopeui::ContextMenu*>(ToElement(menu));
    if (target == nullptr) {
        return Fail(NOPEUI_ERROR_INVALID_ARGUMENT, "handle is not a menu flyout");
    }
    target->AddSeparator();
    return Succeed();
}

nopeui_result nopeui_tooltip_create(nopeui_tooltip* tooltip) {
    if (tooltip == nullptr) {
        return Fail(NOPEUI_ERROR_INVALID_ARGUMENT, "tooltip output is required");
    }
    Ref<Element> created = nopeui::ToolTip::Create(L"");
    created->AddRef();
    *tooltip = ToNode(created.Get());
    return Succeed();
}

nopeui_result nopeui_tooltip_set_text(nopeui_tooltip tooltip, nopeui_str text) {
    auto* target = dynamic_cast<nopeui::ToolTip*>(ToElement(tooltip));
    if (target == nullptr) {
        return Fail(NOPEUI_ERROR_INVALID_ARGUMENT, "handle is not a tooltip");
    }
    target->SetText(Widen(text));
    return Succeed();
}

nopeui_result nopeui_scroll_viewer_create(nopeui_scroll_viewer* viewer) {
    if (viewer == nullptr) {
        return Fail(NOPEUI_ERROR_INVALID_ARGUMENT, "scroll viewer output is required");
    }
    Ref<Element> created = nopeui::ScrollViewer::Create();
    created->AddRef();
    *viewer = ToNode(created.Get());
    return Succeed();
}

nopeui_result nopeui_scroll_viewer_set_content(nopeui_scroll_viewer viewer,
                                               nopeui_node content) {
    auto* target = dynamic_cast<nopeui::ScrollViewer*>(ToElement(viewer));
    if (target == nullptr || content == nullptr) {
        return Fail(NOPEUI_ERROR_INVALID_ARGUMENT, "viewer and content are required");
    }
    target->SetChild(Ref<Element>(ToElement(content)));
    return Succeed();
}

nopeui_result nopeui_scroll_viewer_scroll_to(nopeui_scroll_viewer viewer, double x,
                                             double y) {
    auto* target = dynamic_cast<nopeui::ScrollViewer*>(ToElement(viewer));
    if (target == nullptr) {
        return Fail(NOPEUI_ERROR_INVALID_ARGUMENT, "handle is not a scroll viewer");
    }
    target->SetHorizontalOffset(static_cast<float>(x));
    target->SetVerticalOffset(static_cast<float>(y));
    return Succeed();
}

nopeui_result nopeui_slider_create(nopeui_slider* slider) {
    if (slider == nullptr) {
        return Fail(NOPEUI_ERROR_INVALID_ARGUMENT, "slider output is required");
    }
    Ref<Element> created = nopeui::Slider::Create();
    created->AddRef();
    *slider = ToNode(created.Get());
    return Succeed();
}

nopeui_result nopeui_slider_set_range(nopeui_slider slider, double minimum,
                                      double maximum) {
    auto* target = dynamic_cast<nopeui::Slider*>(ToElement(slider));
    if (target == nullptr) {
        return Fail(NOPEUI_ERROR_INVALID_ARGUMENT, "handle is not a slider");
    }
    target->SetRange(minimum, maximum);
    return Succeed();
}

nopeui_result nopeui_slider_set_value(nopeui_slider slider, double value) {
    auto* target = dynamic_cast<nopeui::Slider*>(ToElement(slider));
    if (target == nullptr) {
        return Fail(NOPEUI_ERROR_INVALID_ARGUMENT, "handle is not a slider");
    }
    target->SetValue(value);
    return Succeed();
}

nopeui_result nopeui_slider_value(nopeui_slider slider, double* value) {
    if (value == nullptr) {
        return Fail(NOPEUI_ERROR_INVALID_ARGUMENT, "value output is required");
    }
    auto* target = dynamic_cast<nopeui::Slider*>(ToElement(slider));
    if (target == nullptr) {
        return Fail(NOPEUI_ERROR_INVALID_ARGUMENT, "handle is not a slider");
    }
    *value = target->Value();
    return Succeed();
}

nopeui_result nopeui_progress_bar_create(nopeui_progress_bar* progress_bar) {
    if (progress_bar == nullptr) {
        return Fail(NOPEUI_ERROR_INVALID_ARGUMENT, "progress bar output is required");
    }
    Ref<Element> created = nopeui::ProgressBar::Create();
    created->AddRef();
    *progress_bar = ToNode(created.Get());
    return Succeed();
}

nopeui_result nopeui_progress_bar_set_value(nopeui_progress_bar progress_bar,
                                            double value) {
    auto* target = dynamic_cast<nopeui::ProgressBar*>(ToElement(progress_bar));
    if (target == nullptr) {
        return Fail(NOPEUI_ERROR_INVALID_ARGUMENT, "handle is not a progress bar");
    }
    target->SetValue(static_cast<float>(value));
    return Succeed();
}

nopeui_result nopeui_node_dump(nopeui_node node, nopeui_str* dump) {
    if (node == nullptr || dump == nullptr) {
        return Fail(NOPEUI_ERROR_INVALID_ARGUMENT, "node and dump are required");
    }
    std::wstring text;
    DumpNode(ToElement(node), 0, &text);
    *dump = Borrow(std::move(text));
    return Succeed();
}

}  // extern "C"
