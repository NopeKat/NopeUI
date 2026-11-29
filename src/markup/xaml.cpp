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
#include "xaml_loader.h"

namespace nopeui {
namespace xaml {
namespace detail {

Result<LoadResult> Loader::Load(){
    Ref<Element> element = BuildElement(root_);
    if (!element) {
        return Failure();
    }
    if (!BuildResourceObjects()) {
        return Failure();
    }

    ApplyStyles(*element);
    for (const DirectStyle& direct : direct_styles_) {
        if (direct.element != nullptr) {
            if (Ref<Style> style = FindStyle(direct.scope, direct.key)) {
                style->Apply(*direct.element);
            } else if (direct.node != nullptr) {
                Fail(*direct.node, "Style references an unknown resource");
                return Failure();
            }
        }
    }
    for (const DirectTemplate& direct : direct_templates_) {
        if (direct.element != nullptr) {
            if (Ref<ControlTemplate> control_template =
                    FindTemplate(direct.scope, direct.key)) {
                direct.element->ApplyControlTemplate(*control_template);
            } else if (direct.node != nullptr) {
                Fail(*direct.node, "Template references an unknown resource");
                return Failure();
            }
        }
    }
    for (const LocalAttributes& local : locals_) {
        if (!ApplyProperties(*local.element, *local.node, true)) {
            return Failure();
        }
    }

    // Bindings recorded before their resource existed resolve here, once the
    // whole tree and every Resources block are in place.
    if (!element->RefreshThemeResources()) {
        Fail(root_, "ThemeResource key is unknown or its type does not match");
        return Failure();
    }

    LoadResult result;
    result.root = std::move(element);
    result.names = std::move(names_);
    return Result<LoadResult>::Ok(std::move(result));
}

Result<LoadResult> Loader::Failure(){
    if (error_.code == ErrorCode::None) {
        error_ = Error{ErrorCode::InvalidState, "xaml loader failed"};
    }
    return Result<LoadResult>::Fail(error_);
}

bool Loader::Fail(const Node& node, std::string message){
    if (error_.code == ErrorCode::None) {
        error_.code = ErrorCode::ParseFailure;
        error_.message = "xaml " + std::to_string(node.line) + ":" +
                         std::to_string(node.column) + ": " + std::move(message);
    }
    return false;
}

}  // namespace detail
}  // namespace xaml

Result<xaml::LoadResult> xaml::Load(
    std::wstring_view source,
    const LoadContext& context) {
    Result<Node> parsed = Parse(source);
    if (!parsed.ok()) {
        return Result<LoadResult>::Fail(parsed.error());
    }
    detail::Loader loader(context, parsed.value());
    return loader.Load();
}

Result<xaml::LoadResult> xaml::LoadFile(
    std::string_view utf8_path,
    const LoadContext& context) {
    Result<std::u16string> path = Utf8ToUtf16(utf8_path);
    if (!path.ok()) {
        return Result<LoadResult>::Fail(path.error());
    }
    const std::wstring wide_path(path.value().begin(), path.value().end());
    std::ifstream stream(std::filesystem::path(wide_path), std::ios::binary);
    if (!stream) {
        return Result<LoadResult>::Fail(
            Error{ErrorCode::NotFound, "xaml file not found"});
    }
    std::string bytes((std::istreambuf_iterator<char>(stream)),
                      std::istreambuf_iterator<char>());
    if (bytes.size() >= 3 && static_cast<unsigned char>(bytes[0]) == 0xef &&
        static_cast<unsigned char>(bytes[1]) == 0xbb &&
        static_cast<unsigned char>(bytes[2]) == 0xbf) {
        bytes.erase(0, 3);
    }
    Result<std::u16string> text = Utf8ToUtf16(bytes);
    if (!text.ok()) {
        return Result<LoadResult>::Fail(text.error());
    }
    return Load(std::wstring(text.value().begin(), text.value().end()), context);
}

}  // namespace nopeui
