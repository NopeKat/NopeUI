#include "../test_check.h"

#include <cmath>
#include <cstdint>
#include <string>
#include <string_view>

#include "nopeui/base/geometry.h"
#include "nopeui/layout/layout_types.h"

#include "markup/xaml_internal.h"

namespace {

bool near(float left, float right) {
    return std::fabs(left - right) < 0.001f;
}

bool SameThickness(const nopeui::Thickness& thickness, float left, float top,
                   float right, float bottom) {
    return near(thickness.left, left) && near(thickness.top, top) &&
           near(thickness.right, right) && near(thickness.bottom, bottom);
}

bool SameLength(const nopeui::GridLength& length, nopeui::GridUnitType unit,
                float value) {
    return length.unit == unit && near(length.value, value);
}

}  // namespace

int main() {
    // Booleans accept the two spellings and their one digit forms.
    {
        bool value = false;
        NOPEUI_CHECK(nopeui::xaml::detail::ParseBool(L"true", &value) && value);
        NOPEUI_CHECK(nopeui::xaml::detail::ParseBool(L"True", &value) && value);
        NOPEUI_CHECK(nopeui::xaml::detail::ParseBool(L"1", &value) && value);
        NOPEUI_CHECK(nopeui::xaml::detail::ParseBool(L"false", &value) && !value);
        NOPEUI_CHECK(nopeui::xaml::detail::ParseBool(L"False", &value) && !value);
        NOPEUI_CHECK(nopeui::xaml::detail::ParseBool(L"0", &value) && !value);
        NOPEUI_CHECK(nopeui::xaml::detail::ParseBool(L"  true  ", &value) && value);
        NOPEUI_CHECK(!nopeui::xaml::detail::ParseBool(L"yes", &value));
        NOPEUI_CHECK(!nopeui::xaml::detail::ParseBool(L"2", &value));
        NOPEUI_CHECK(!nopeui::xaml::detail::ParseBool(L"", &value));
    }

    // Numbers reject trailing junk and empty input.
    {
        float single = 0.0f;
        NOPEUI_CHECK(nopeui::xaml::detail::ParseFloat(L"1.5", &single) && near(single, 1.5f));
        NOPEUI_CHECK(nopeui::xaml::detail::ParseFloat(L" -2.25 ", &single) && near(single, -2.25f));
        NOPEUI_CHECK(!nopeui::xaml::detail::ParseFloat(L"1.5px", &single));
        NOPEUI_CHECK(!nopeui::xaml::detail::ParseFloat(L"", &single));

        double wide = 0.0;
        NOPEUI_CHECK(nopeui::xaml::detail::ParseDouble(L"3.25", &wide) && std::fabs(wide - 3.25) < 1e-9);
        NOPEUI_CHECK(nopeui::xaml::detail::ParseDouble(L"1e3", &wide) && std::fabs(wide - 1000.0) < 1e-9);
        NOPEUI_CHECK(!nopeui::xaml::detail::ParseDouble(L"3.25x", &wide));

        int number = 0;
        NOPEUI_CHECK(nopeui::xaml::detail::ParseInt(L"42", &number) && number == 42);
        NOPEUI_CHECK(nopeui::xaml::detail::ParseInt(L" -7 ", &number) && number == -7);
        NOPEUI_CHECK(!nopeui::xaml::detail::ParseInt(L"4.2", &number));
        NOPEUI_CHECK(!nopeui::xaml::detail::ParseInt(L"", &number));
    }

    // Colours take six hex digits with or without a prefix.
    {
        std::uint32_t color = 0;
        NOPEUI_CHECK(nopeui::xaml::detail::ParseColor(L"0xFFAA00", &color) && color == 0xFFAA00u);
        NOPEUI_CHECK(nopeui::xaml::detail::ParseColor(L"#ffaa00", &color) && color == 0xFFAA00u);
        NOPEUI_CHECK(nopeui::xaml::detail::ParseColor(L"FFAA00", &color) && color == 0xFFAA00u);
        NOPEUI_CHECK(nopeui::xaml::detail::ParseColor(L" #00ff00 ", &color) && color == 0x00FF00u);
        NOPEUI_CHECK(!nopeui::xaml::detail::ParseColor(L"0x1", &color));
        NOPEUI_CHECK(!nopeui::xaml::detail::ParseColor(L"#GG0000", &color));
        NOPEUI_CHECK(!nopeui::xaml::detail::ParseColor(L"", &color));
    }

    // Thickness takes one, two or four values and nothing else.
    {
        nopeui::Thickness thickness{};
        NOPEUI_CHECK(nopeui::xaml::detail::ParseThickness(L"4", &thickness));
        NOPEUI_CHECK(SameThickness(thickness, 4.0f, 4.0f, 4.0f, 4.0f));

        NOPEUI_CHECK(nopeui::xaml::detail::ParseThickness(L"1,2", &thickness));
        NOPEUI_CHECK(SameThickness(thickness, 1.0f, 2.0f, 1.0f, 2.0f));

        NOPEUI_CHECK(nopeui::xaml::detail::ParseThickness(L"1, 2, 3, 4", &thickness));
        NOPEUI_CHECK(SameThickness(thickness, 1.0f, 2.0f, 3.0f, 4.0f));

        NOPEUI_CHECK(!nopeui::xaml::detail::ParseThickness(L"1,2,3", &thickness));
        NOPEUI_CHECK(!nopeui::xaml::detail::ParseThickness(L"a", &thickness));
        NOPEUI_CHECK(!nopeui::xaml::detail::ParseThickness(L"", &thickness));
    }

    // Grid lengths cover Auto, star weights and pixels.
    {
        nopeui::GridLength length = nopeui::AutoLength();
        NOPEUI_CHECK(nopeui::xaml::detail::ParseGridLength(L"Auto", &length));
        NOPEUI_CHECK(SameLength(length, nopeui::GridUnitType::Auto, 0.0f));

        NOPEUI_CHECK(nopeui::xaml::detail::ParseGridLength(L"*", &length));
        NOPEUI_CHECK(SameLength(length, nopeui::GridUnitType::Star, 1.0f));

        NOPEUI_CHECK(nopeui::xaml::detail::ParseGridLength(L"2*", &length));
        NOPEUI_CHECK(SameLength(length, nopeui::GridUnitType::Star, 2.0f));

        NOPEUI_CHECK(nopeui::xaml::detail::ParseGridLength(L"120", &length));
        NOPEUI_CHECK(SameLength(length, nopeui::GridUnitType::Pixel, 120.0f));

        NOPEUI_CHECK(!nopeui::xaml::detail::ParseGridLength(L"abc", &length));
        NOPEUI_CHECK(!nopeui::xaml::detail::ParseGridLength(L"", &length));
    }

    // The five named entities decode, and numbers decode through either base.
    {
        std::wstring value;
        NOPEUI_CHECK(nopeui::xaml::detail::DecodeEntities(L"&amp;&lt;&gt;&quot;&apos;", &value));
        NOPEUI_CHECK(value == L"&<>\"'");

        NOPEUI_CHECK(nopeui::xaml::detail::DecodeEntities(L"a&amp;b", &value));
        NOPEUI_CHECK(value == L"a&b");

        NOPEUI_CHECK(nopeui::xaml::detail::DecodeEntities(L"&#65;", &value));
        NOPEUI_CHECK(value == L"A");

        NOPEUI_CHECK(nopeui::xaml::detail::DecodeEntities(L"&#x41;", &value));
        NOPEUI_CHECK(value == L"A");

        NOPEUI_CHECK(nopeui::xaml::detail::DecodeEntities(L"plain", &value));
        NOPEUI_CHECK(value == L"plain");

        NOPEUI_CHECK(nopeui::xaml::detail::DecodeEntities(L"", &value));
        NOPEUI_CHECK(value.empty());

        // Above the basic plane the decoder writes a surrogate pair.
        NOPEUI_CHECK(nopeui::xaml::detail::DecodeEntities(L"&#x1F600;", &value));
        NOPEUI_CHECK(value.size() == 2);
        NOPEUI_CHECK(value[0] == static_cast<wchar_t>(0xD83D));
        NOPEUI_CHECK(value[1] == static_cast<wchar_t>(0xDE00));

        // Broken or out of range references are rejected.
        NOPEUI_CHECK(!nopeui::xaml::detail::DecodeEntities(L"&unknown;", &value));
        NOPEUI_CHECK(!nopeui::xaml::detail::DecodeEntities(L"&amp", &value));
        NOPEUI_CHECK(!nopeui::xaml::detail::DecodeEntities(L"&#xD800;", &value));
        NOPEUI_CHECK(!nopeui::xaml::detail::DecodeEntities(L"&#x110000;", &value));
        NOPEUI_CHECK(!nopeui::xaml::detail::DecodeEntities(L"&#;", &value));
        NOPEUI_CHECK(!nopeui::xaml::detail::DecodeEntities(L"&#x;", &value));
        NOPEUI_CHECK(!nopeui::xaml::detail::DecodeEntities(L"&#12x;", &value));
    }

    // Normalisation drops the byte order mark and folds every line ending.
    {
        std::wstring source = nopeui::xaml::detail::NormalizeSource(L"\xfeff<a>\r\n<b/>\r<c/>\n</a>");
        NOPEUI_CHECK(source == L"<a>\n<b/>\n<c/>\n</a>");

        source = nopeui::xaml::detail::NormalizeSource(L"plain");
        NOPEUI_CHECK(source == L"plain");

        source = nopeui::xaml::detail::NormalizeSource(L"");
        NOPEUI_CHECK(source.empty());
    }

    return 0;
}
