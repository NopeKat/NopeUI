#include "nopeui/controls/text_box.h"

#include <algorithm>
#include <iterator>
#include <utility>

#include "nopeui/graphics/text.h"

#include "text_box_internal.h"

namespace nopeui {

using namespace detail;

namespace {

const PropertyMetadata kTextBoxProperties[] = {
    {L"Text", PropertyValueType::String, PropertyFlags::AffectsMeasure, PropertyValue(std::wstring())},
    {L"Placeholder", PropertyValueType::String, PropertyFlags::AffectsRender, PropertyValue(std::wstring())},
};

}  // namespace

Ref<TextBox> TextBox::Create(std::wstring text, graphics::TextStyle style) noexcept {
    Ref<TextBox> box(new TextBox());
    box->text_ = std::move(text);
    box->style_ = std::move(style);
    box->caret_ = box->text_.size();
    box->anchor_ = box->caret_;
    box->RebuildRun();
    return box;
}

void TextBox::SetText(std::wstring text) noexcept {
    text_ = std::move(text);
    caret_ = text_.size();
    anchor_ = caret_;
    scroll_x_ = 0.0f;
    ClearComposition();
    RebuildRun();
    InvalidateLayout();
}

void TextBox::SetPlaceholder(std::wstring placeholder) noexcept {
    placeholder_ = std::move(placeholder);
    RebuildPlaceholder();
    Invalidate();
}

void TextBox::RebuildRun() noexcept {
    run_.reset();
    if (text_.empty()) {
        return;
    }
    auto created = graphics::TextRun::Create(text_, style_, 8192.0f);
    if (created.ok()) {
        run_ = std::move(created.value());
    }
}

void TextBox::RebuildPlaceholder() noexcept {
    placeholder_run_.reset();
    if (placeholder_.empty()) {
        return;
    }
    graphics::TextStyle style = style_;
    style.ellipsis = false;
    auto created = graphics::TextRun::Create(placeholder_, style, 8192.0f);
    if (created.ok()) {
        placeholder_run_ = std::move(created.value());
    }
}

void TextBox::RebuildCompositionRun() noexcept {
    composition_run_.reset();
    if (composition_.empty()) {
        return;
    }
    std::wstring display = text_;
    display.insert(caret_, composition_);
    auto created = graphics::TextRun::Create(display, style_, 8192.0f);
    if (created.ok()) {
        composition_run_ = std::move(created.value());
    }
}

void TextBox::ClearComposition() noexcept {
    composition_.clear();
    composition_run_.reset();
    composing_ = false;
}

void TextBox::DropSelection() noexcept {
    if (!HasSelection()) {
        return;
    }
    const std::size_t start = SelectionStart();
    text_.erase(start, SelectionEnd() - start);
    caret_ = start;
    anchor_ = start;
    RebuildRun();
    InvalidateLayout();
}

void TextBox::MoveCaret(std::size_t position, bool extend) noexcept {
    caret_ = std::min(position, text_.size());
    if (!extend) {
        anchor_ = caret_;
    }
    Invalidate();
}

std::size_t TextBox::SelectionStart() const noexcept {
    return std::min(caret_, anchor_);
}

std::size_t TextBox::SelectionEnd() const noexcept {
    return std::max(caret_, anchor_);
}

bool TextBox::HasSelection() const noexcept {
    return caret_ != anchor_;
}

const PropertyMetadata* TextBox::ControlPropertyTable(std::size_t* count) const noexcept {
    if (count != nullptr) {
        *count = std::size(kTextBoxProperties);
    }
    return kTextBoxProperties;
}

bool TextBox::GetControlProperty(std::wstring_view name, PropertyValue* value) const noexcept {
    if (name == L"Text") {
        *value = PropertyValue(text_);
        return true;
    }
    if (name == L"Placeholder") {
        *value = PropertyValue(placeholder_);
        return true;
    }
    return false;
}

bool TextBox::SetControlProperty(
    std::wstring_view name,
    const PropertyValue& value) noexcept {
    std::wstring text;
    if (!value.AsString(&text)) {
        return false;
    }
    if (name == L"Text") {
        SetText(std::move(text));
        return true;
    }
    if (name == L"Placeholder") {
        SetPlaceholder(std::move(text));
        return true;
    }
    return false;
}

AccessibleRole TextBox::AccessibilityRole() const noexcept {
    return AccessibleRole::Edit;
}

std::wstring TextBox::AccessibilityName() const {
    return placeholder_.empty() ? L"Text" : placeholder_;
}

std::wstring TextBox::AccessibilityValue() const {
    return text_;
}

bool TextBox::SetAccessibilityValue(std::wstring_view value) {
    if (!IsEnabled()) {
        return false;
    }
    SetText(std::wstring(value));
    return true;
}

bool TextBox::HasAccessibilityValue() const noexcept {
    return true;
}

bool TextBox::HasAccessibilityText() const noexcept {
    return true;
}

std::wstring TextBox::AccessibilityText() const {
    return text_;
}

int TextBox::AccessibilitySelectionStart() const noexcept {
    return static_cast<int>(SelectionStart());
}

int TextBox::AccessibilitySelectionEnd() const noexcept {
    return static_cast<int>(SelectionEnd());
}

bool TextBox::SetAccessibilitySelection(int start, int end) {
    const int length = static_cast<int>(text_.size());
    int first = std::clamp(start, 0, length);
    int last = std::clamp(end, 0, length);
    if (first > last) {
        std::swap(first, last);
    }
    anchor_ = static_cast<std::size_t>(first);
    caret_ = static_cast<std::size_t>(last);
    EnsureCaretVisible();
    Invalidate();
    return true;
}
}  // namespace nopeui
