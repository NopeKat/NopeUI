#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <Windows.h>

#include "nopeui_c/nopeui.h"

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
#include "nopeui/controls/dock_panel.h"
#include "nopeui/controls/flex_panel.h"
#include "nopeui/controls/fluid_grid.h"
#include "nopeui/controls/grid.h"
#include "nopeui/controls/label.h"
#include "nopeui/controls/progress_bar.h"
#include "nopeui/controls/radio_button.h"
#include "nopeui/controls/scroll_viewer.h"
#include "nopeui/controls/slider.h"
#include "nopeui/controls/stack_panel.h"
#include "nopeui/controls/text_box.h"
#include "nopeui/controls/toggle_button.h"
#include "nopeui/graphics/offscreen.h"
#include "nopeui/layout/element.h"
#include "nopeui/theme/theme.h"

struct nopeui_window_s {
    nopeui::Ref<nopeui::Element> content;
    std::wstring title;
    double width = 800.0;
    double height = 600.0;
    bool shown = false;
    std::unique_ptr<nopeui::graphics::OffscreenSurface> surface;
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

std::unordered_map<Element*, std::vector<Element*>> g_children;
std::unordered_map<Element*, std::vector<nopeui::Subscription>> g_subscriptions;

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
    return {};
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
        case nopeui::PropertyValueType::Thickness:
            return;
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
    const auto found = g_children.find(element);
    if (found == g_children.end()) {
        return;
    }
    for (Element* child : found->second) {
        DumpNode(child, depth + 1, out);
    }
}

nopeui_result RenderWindow(nopeui_window window) {
    if (window == nullptr || !window->content) {
        return Fail(NOPEUI_ERROR_STATE, "window has no content");
    }
    const int width = static_cast<int>(window->width);
    const int height = static_cast<int>(window->height);
    if (width <= 0 || height <= 0) {
        return Fail(NOPEUI_ERROR_INVALID_ARGUMENT, "window size must be positive");
    }
    if (!window->surface) {
        auto created = nopeui::graphics::OffscreenSurface::Create(width, height, 96.0f);
        if (!created.ok()) {
            return Fail(NOPEUI_ERROR_INTERNAL, "cannot create the offscreen surface");
        }
        window->surface = std::move(created.value());
    }
    window->content->SetTheme(&nopeui::LightTheme());
    window->content->Measure(nopeui::Size{static_cast<float>(window->width),
                                          static_cast<float>(window->height)});
    window->content->Arrange(nopeui::Rect{0.0f, 0.0f, static_cast<float>(window->width),
                                          static_cast<float>(window->height)});
    if (!window->surface->BeginDraw().ok()) {
        return Fail(NOPEUI_ERROR_INTERNAL, "cannot begin the offscreen draw");
    }
    window->content->Paint(window->surface->Target());
    if (!window->surface->EndDraw().ok()) {
        return Fail(NOPEUI_ERROR_INTERNAL, "cannot end the offscreen draw");
    }
    return Succeed();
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

nopeui_result nopeui_init(const nopeui_init_desc* desc) {
    if (desc != nullptr && desc->size < sizeof(std::uint32_t)) {
        return Fail(NOPEUI_ERROR_INVALID_ARGUMENT, "init descriptor is too small");
    }
    if (g_initialized) {
        return Succeed();
    }
    g_initialized = true;
    return Succeed();
}

void nopeui_shutdown(void) {
    g_subscriptions.clear();
    g_children.clear();
    g_borrowed.clear();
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
    window->content = Ref<Element>();
    window->surface.reset();
    delete window;
    return Succeed();
}

nopeui_result nopeui_window_run(nopeui_window window) {
    if (window == nullptr) {
        return Fail(NOPEUI_ERROR_INVALID_ARGUMENT, "window must not be null");
    }
    return RenderWindow(window);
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
    if (!window->surface->SavePng(utf8).ok()) {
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
    Element* child_element = ToElement(child);
    if (!AppendChild(parent_element, child_element)) {
        return Fail(NOPEUI_ERROR_NOT_SUPPORTED, "the parent takes no children");
    }
    // The container now owns one reference, which came from the caller.
    g_children[parent_element].push_back(child_element);
    return Succeed();
}

nopeui_result nopeui_node_insert_child(nopeui_node parent, uint32_t index,
                                       nopeui_node child) {
    if (parent == nullptr || child == nullptr) {
        return Fail(NOPEUI_ERROR_INVALID_ARGUMENT, "parent and child are required");
    }
    auto& list = g_children[ToElement(parent)];
    if (index > list.size()) {
        return Fail(NOPEUI_ERROR_INVALID_ARGUMENT, "index is out of range");
    }
    if (!AppendChild(ToElement(parent), ToElement(child))) {
        return Fail(NOPEUI_ERROR_NOT_SUPPORTED, "the parent takes no children");
    }
    list.insert(list.begin() + index, ToElement(child));
    return Succeed();
}

nopeui_result nopeui_node_remove_child(nopeui_node parent, nopeui_node child) {
    if (parent == nullptr || child == nullptr) {
        return Fail(NOPEUI_ERROR_INVALID_ARGUMENT, "parent and child are required");
    }
    auto found = g_children.find(ToElement(parent));
    if (found == g_children.end()) {
        return Fail(NOPEUI_ERROR_NOT_FOUND, "the parent has no children");
    }
    auto& list = found->second;
    const auto position = std::find(list.begin(), list.end(), ToElement(child));
    if (position == list.end()) {
        return Fail(NOPEUI_ERROR_NOT_FOUND, "the child is not attached");
    }
    list.erase(position);
    return Succeed();
}

nopeui_result nopeui_node_clear_children(nopeui_node node) {
    if (node == nullptr) {
        return Fail(NOPEUI_ERROR_INVALID_ARGUMENT, "node must not be null");
    }
    g_children[ToElement(node)].clear();
    return Succeed();
}

uint32_t nopeui_node_child_count(nopeui_node node) {
    if (node == nullptr) {
        return 0;
    }
    const auto found = g_children.find(ToElement(node));
    if (found == g_children.end()) {
        return 0;
    }
    return static_cast<uint32_t>(found->second.size());
}

nopeui_node nopeui_node_child(nopeui_node node, uint32_t index) {
    if (node == nullptr) {
        return nullptr;
    }
    const auto found = g_children.find(ToElement(node));
    if (found == g_children.end() || index >= found->second.size()) {
        return nullptr;
    }
    return ToNode(found->second[index]);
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
