// The win32 text packet against the built-in run.
//
// Both paths end in the same DirectWrite run, so painting the same string
// through either one must produce an identical frame. The win32 backend
// presents through composition and cannot read pixels back, so the comparison
// runs on two offscreen targets instead of a native window screenshot.
#include <Windows.h>
#include <d2d1.h>
#include <d2d1helper.h>

#include <cmath>
#include <cstddef>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>

#include "../test_check.h"
#include "nopeui/graphics/offscreen.h"
#include "nopeui/graphics/text.h"
#include "win32_backend.h"

namespace {

using nopeui::graphics::OffscreenSurface;
using nopeui::graphics::TextRun;
using nopeui::graphics::TextStyle;

std::string ReadAll(const std::filesystem::path& path) {
    std::ifstream file(path, std::ios::binary);
    return std::string(std::istreambuf_iterator<char>(file),
                       std::istreambuf_iterator<char>());
}

}  // namespace

int main() {
    const nopeui_platform_text* packet = nopeui::abi::BuiltinWin32Text();
    NOPEUI_CHECK(packet != nullptr);
    NOPEUI_CHECK(packet->size >=
                 offsetof(nopeui_platform_text, draw) + sizeof(packet->draw));
    NOPEUI_CHECK(packet->measure != nullptr);
    NOPEUI_CHECK(packet->shape != nullptr);
    NOPEUI_CHECK(packet->release_run != nullptr);
    NOPEUI_CHECK(packet->draw != nullptr);

    TextStyle style;
    style.size = 28.0f;
    style.font_family = L"Segoe UI";
    const std::wstring text = L"Hello, NopeUI";

    auto builtin = TextRun::Create(text, style);
    NOPEUI_CHECK(builtin.ok());

    nopeui_font_desc font = NOPEUI_FONT_DESC_INIT;
    font.family.data =
        reinterpret_cast<const nopeui_char16*>(style.font_family.data());
    font.family.size = style.font_family.size();
    font.size_dip = static_cast<double>(style.size);
    nopeui_str content{reinterpret_cast<const nopeui_char16*>(text.data()),
                       text.size()};

    // Measurement has to agree with the run the packet shapes, or layout and
    // painting would disagree about the same string.
    nopeui_text_metrics metrics = NOPEUI_TEXT_METRICS_INIT;
    NOPEUI_CHECK(packet->measure(nullptr, &font, content, 4096.0, &metrics) ==
                 NOPEUI_OK);
    const nopeui::Size measured = builtin.value()->Measure();
    NOPEUI_CHECK(std::abs(metrics.width - measured.width) < 0.01);
    NOPEUI_CHECK(std::abs(metrics.height - measured.height) < 0.01);

    auto left = OffscreenSurface::Create(240, 80);
    auto right = OffscreenSurface::Create(240, 80);
    NOPEUI_CHECK(left.ok());
    NOPEUI_CHECK(right.ok());

    NOPEUI_CHECK(left.value()->BeginDraw().ok());
    left.value()->Target()->Clear(D2D1::ColorF(D2D1::ColorF::White));
    builtin.value()->Draw(left.value()->Target(),
                          nopeui::Point{10.0f, 10.0f}, 0xFF000000u);
    NOPEUI_CHECK(left.value()->EndDraw().ok());

    nopeui_text_run run = nullptr;
    NOPEUI_CHECK(packet->shape(nullptr, &font, content, &run) == NOPEUI_OK);
    NOPEUI_CHECK(run != nullptr);
    NOPEUI_CHECK(right.value()->BeginDraw().ok());
    right.value()->Target()->Clear(D2D1::ColorF(D2D1::ColorF::White));
    NOPEUI_CHECK(packet->draw(nullptr, run, right.value()->Target(), 10.0, 10.0,
                              0xFF000000u) == NOPEUI_OK);
    NOPEUI_CHECK(right.value()->EndDraw().ok());
    packet->release_run(nullptr, run);

    const auto directory = std::filesystem::temp_directory_path();
    const auto builtin_path = directory / "nopeui_text_builtin.png";
    const auto packet_path = directory / "nopeui_text_packet.png";
    NOPEUI_CHECK(left.value()->SavePng(builtin_path.string()).ok());
    NOPEUI_CHECK(right.value()->SavePng(packet_path.string()).ok());
    const std::string first_frame = ReadAll(builtin_path);
    const std::string second_frame = ReadAll(packet_path);
    NOPEUI_CHECK(!first_frame.empty());
    NOPEUI_CHECK(first_frame == second_frame);
    std::filesystem::remove(builtin_path);
    std::filesystem::remove(packet_path);
    return 0;
}
