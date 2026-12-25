#pragma once
#include <string>
#include <string_view>

namespace gui::detail {
inline std::string buttons(std::string_view layout, bool kde) {
    std::string result;
    if (kde) {
        for (char c : layout)
            if (std::string_view("MIAX_").contains(c))
                result += c;
    } else {
        while (!layout.empty()) {
            const auto pos = layout.find(',');
            const auto name = layout.substr(0, pos);
            if (name == "minimize")
                result += 'I';
            if (name == "maximize")
                result += 'A';
            if (name == "close")
                result += 'X';
            if (name == "menu" || name == "icon")
                result += 'M';
            if (pos == layout.npos)
                break;
            layout.remove_prefix(pos + 1);
        }
    }
    return result;
}
} // namespace gui::detail
