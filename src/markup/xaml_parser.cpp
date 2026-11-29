#include "nopeui/markup/xaml.h"

#include <algorithm>
#include <cstdint>
#include <cwchar>
#include <deque>
#include <filesystem>
#include <fstream>
#include <functional>
#include <iterator>
#include <memory>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "nopeui/base/strings.h"
#include "nopeui/controls/border.h"
#include "nopeui/controls/button.h"
#include "nopeui/controls/canvas.h"
#include "nopeui/controls/check_box.h"
#include "nopeui/controls/content_presenter.h"
#include "nopeui/controls/context_menu.h"
#include "nopeui/controls/dock_panel.h"
#include "nopeui/controls/flex_panel.h"
#include "nopeui/controls/flyout.h"
#include "nopeui/controls/grid.h"
#include "nopeui/controls/image.h"
#include "nopeui/controls/label.h"
#include "nopeui/controls/menu_bar.h"
#include "nopeui/controls/progress_bar.h"
#include "nopeui/controls/radio_button.h"
#include "nopeui/controls/scroll_viewer.h"
#include "nopeui/controls/slider.h"
#include "nopeui/controls/stack_panel.h"
#include "nopeui/controls/text_box.h"
#include "nopeui/controls/toggle_button.h"
#include "nopeui/controls/toggle_switch.h"
#include "nopeui/controls/tooltip.h"
#include "nopeui/layout/attached.h"
#include "nopeui/layout/style.h"
#include "nopeui/layout/control_template.h"


#include "xaml_internal.h"

namespace nopeui {
namespace xaml {
namespace {

using detail::IsSpace;
using detail::IsHexDigit;
using detail::HexValue;

bool IsNameStart(wchar_t value) noexcept {
    return (value >= L'a' && value <= L'z') || (value >= L'A' && value <= L'Z') ||
           value == L'_' || value == L':';
}

bool IsNameChar(wchar_t value) noexcept {
    return IsNameStart(value) || (value >= L'0' && value <= L'9') || value == L'-' ||
           value == L'.';
}

std::wstring NormalizeSource(std::wstring_view source) {
    std::wstring result;
    result.reserve(source.size());
    std::size_t index = 0;
    if (!source.empty() && source.front() == 0xfeff) {
        index = 1;
    }
    while (index < source.size()) {
        const wchar_t value = source[index];
        if (value == L'\r') {
            if (index + 1 < source.size() && source[index + 1] == L'\n') {
                ++index;
            }
            result.push_back(L'\n');
        } else {
            result.push_back(value);
        }
        ++index;
    }
    return result;
}

bool DecodeEntities(std::wstring_view raw, std::wstring* out) {
    out->clear();
    for (std::size_t index = 0; index < raw.size(); ++index) {
        if (raw[index] != L'&') {
            out->push_back(raw[index]);
            continue;
        }
        const std::size_t semicolon = raw.find(L';', index + 1);
        if (semicolon == std::wstring_view::npos) {
            return false;
        }
        const std::wstring_view body = raw.substr(index + 1, semicolon - index - 1);
        if (body == L"amp") {
            out->push_back(L'&');
        } else if (body == L"lt") {
            out->push_back(L'<');
        } else if (body == L"gt") {
            out->push_back(L'>');
        } else if (body == L"quot") {
            out->push_back(L'"');
        } else if (body == L"apos") {
            out->push_back(L'\'');
        } else if (body.size() > 1 && body.front() == L'#') {
            std::uint32_t codepoint = 0;
            std::size_t start = 1;
            const bool hex = body.size() > 2 && (body[1] == L'x' || body[1] == L'X');
            if (hex) {
                start = 2;
            }
            if (start >= body.size()) {
                return false;
            }
            for (std::size_t part = start; part < body.size(); ++part) {
                const wchar_t digit = body[part];
                if (hex) {
                    if (!IsHexDigit(digit)) {
                        return false;
                    }
                    codepoint = codepoint * 16u + static_cast<std::uint32_t>(HexValue(digit));
                } else {
                    if (digit < L'0' || digit > L'9') {
                        return false;
                    }
                    codepoint = codepoint * 10u + static_cast<std::uint32_t>(digit - L'0');
                }
                if (codepoint > 0x10ffffu) {
                    return false;
                }
            }
            if (codepoint >= 0xd800u && codepoint <= 0xdfffu) {
                return false;
            }
            if (codepoint <= 0xffffu) {
                out->push_back(static_cast<wchar_t>(codepoint));
            } else {
                codepoint -= 0x10000u;
                out->push_back(static_cast<wchar_t>(0xd800u + (codepoint >> 10u)));
                out->push_back(static_cast<wchar_t>(0xdc00u + (codepoint & 0x3ffu)));
            }
        } else {
            return false;
        }
        index = semicolon;
    }
    return true;
}

class Parser {
public:
    explicit Parser(std::wstring_view source)
        : source_(NormalizeSource(source)) {}

    bool ParseDocument(Node* root) {
        SkipMisc();
        if (Peek() != L'<') {
            return Fail("expected a root element");
        }
        if (!ParseNode(root)) {
            return false;
        }
        SkipMisc();
        if (!AtEnd()) {
            return Fail("unexpected content after the root element");
        }
        return true;
    }

    const Error& error() const noexcept {
        return error_;
    }

private:
    bool AtEnd() const noexcept {
        return position_ >= source_.size();
    }

    wchar_t Peek(std::size_t offset = 0) const noexcept {
        const std::size_t index = position_ + offset;
        return index < source_.size() ? source_[index] : L'\0';
    }

    bool StartsWith(std::wstring_view text) const noexcept {
        if (position_ + text.size() > source_.size()) {
            return false;
        }
        return source_.compare(position_, text.size(), text) == 0;
    }

    wchar_t Advance() {
        const wchar_t value = source_[position_];
        ++position_;
        if (value == L'\n') {
            ++line_;
            column_ = 1;
        } else {
            ++column_;
        }
        return value;
    }

    void SkipWhitespace() {
        while (!AtEnd() && IsSpace(Peek())) {
            Advance();
        }
    }

    bool SkipComment() {
        if (!StartsWith(L"<!--")) {
            return true;
        }
        position_ += 4;
        column_ += 4;
        const std::wstring_view end = L"-->";
        while (!AtEnd()) {
            if (StartsWith(end)) {
                position_ += 3;
                column_ += 3;
                return true;
            }
            Advance();
        }
        return Fail("unterminated comment");
    }

    bool SkipProcessingInstruction() {
        if (!StartsWith(L"<?")) {
            return true;
        }
        position_ += 2;
        column_ += 2;
        while (!AtEnd()) {
            if (StartsWith(L"?>")) {
                position_ += 2;
                column_ += 2;
                return true;
            }
            Advance();
        }
        return Fail("unterminated processing instruction");
    }

    bool SkipDeclaration() {
        if (!StartsWith(L"<!DOCTYPE")) {
            return true;
        }
        position_ += 9;
        column_ += 9;
        while (!AtEnd()) {
            if (Peek() == L'>') {
                Advance();
                return true;
            }
            Advance();
        }
        return Fail("unterminated declaration");
    }

    bool SkipMisc() {
        while (!AtEnd()) {
            SkipWhitespace();
            if (SkipComment() && SkipProcessingInstruction() && SkipDeclaration()) {
                if (AtEnd() || (!StartsWith(L"<!--") && !StartsWith(L"<?") &&
                                !StartsWith(L"<!DOCTYPE") && !IsSpace(Peek()))) {
                    break;
                }
            } else {
                return false;
            }
        }
        return true;
    }

    std::wstring ReadName() {
        std::wstring name;
        if (!IsNameStart(Peek())) {
            return name;
        }
        name.push_back(Advance());
        while (!AtEnd() && IsNameChar(Peek())) {
            name.push_back(Advance());
        }
        return name;
    }

    bool ParseNode(Node* node) {
        node->line = line_;
        node->column = column_;
        if (Peek() != L'<') {
            return Fail("expected '<'");
        }
        Advance();
        if (Peek() == L'/' || Peek() == L'!' || Peek() == L'?') {
            return Fail("expected an element name");
        }
        node->name = ReadName();
        if (node->name.empty()) {
            return Fail("expected an element name");
        }

        while (true) {
            SkipWhitespace();
            if (AtEnd()) {
                return Fail("unterminated start tag");
            }
            if (StartsWith(L"/>")) {
                position_ += 2;
                column_ += 2;
                return true;
            }
            if (Peek() == L'>') {
                Advance();
                break;
            }
            std::wstring name = ReadName();
            if (name.empty()) {
                return Fail("expected an attribute name");
            }
            for (const Attribute& existing : node->attributes) {
                if (existing.name == name) {
                    return Fail("duplicate attribute");
                }
            }
            SkipWhitespace();
            if (Peek() != L'=') {
                return Fail("expected '=' after an attribute name");
            }
            Advance();
            SkipWhitespace();
            const wchar_t quote = Peek();
            if (quote != L'"' && quote != L'\'') {
                return Fail("expected a quoted attribute value");
            }
            Advance();
            std::wstring raw;
            while (!AtEnd() && Peek() != quote) {
                raw.push_back(Advance());
            }
            if (AtEnd()) {
                return Fail("unterminated attribute value");
            }
            Advance();
            std::wstring value;
            if (!DecodeEntities(raw, &value)) {
                return Fail("invalid entity in an attribute value");
            }
            node->attributes.push_back(Attribute{std::move(name), std::move(value)});
        }

        while (true) {
            if (AtEnd()) {
                return Fail("unterminated element");
            }
            if (StartsWith(L"</")) {
                position_ += 2;
                column_ += 2;
                std::wstring closing = ReadName();
                if (closing != node->name) {
                    return Fail("mismatched closing tag");
                }
                SkipWhitespace();
                if (Peek() != L'>') {
                    return Fail("expected '>' after a closing tag");
                }
                Advance();
                return true;
            }
            if (SkipComment() && SkipProcessingInstruction()) {
                if (AtEnd() || StartsWith(L"</")) {
                    continue;
                }
                if (Peek() == L'<') {
                    Node child;
                    if (!ParseNode(&child)) {
                        return false;
                    }
                    node->children.push_back(std::move(child));
                    continue;
                }
                std::wstring raw;
                while (!AtEnd() && Peek() != L'<') {
                    raw.push_back(Advance());
                }
                std::wstring text;
                if (!DecodeEntities(raw, &text)) {
                    return Fail("invalid entity in text");
                }
                node->text += text;
            } else {
                return false;
            }
        }
    }

    bool Fail(std::string message) {
        if (error_.code == ErrorCode::None) {
            error_.code = ErrorCode::ParseFailure;
            error_.message = "xaml " + std::to_string(line_) + ":" +
                             std::to_string(column_) + ": " + std::move(message);
        }
        return false;
    }

    std::wstring source_;
    std::size_t position_ = 0;
    int line_ = 1;
    int column_ = 1;
    Error error_{};
};

}  // namespace
}  // namespace xaml

Result<xaml::Node> xaml::Parse(std::wstring_view source) {
    Parser parser(source);
    Node root;
    if (!parser.ParseDocument(&root)) {
        return Result<Node>::Fail(parser.error());
    }
    return Result<Node>::Ok(std::move(root));
}

}  // namespace nopeui
