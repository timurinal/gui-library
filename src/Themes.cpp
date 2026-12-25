#include <gui/gui.hpp>

namespace gui {
std::string_view StyleSheet(Theme theme) {
    switch (theme) {
    case Theme::Light:
        return "";
    case Theme::Dark:
        return R"(
        Window {background:#17191e}
        Column {color:#f7f8fa}
        Heading {color:#f7f8fa}
        Text {color:#e6e8ed}
        Button {background:#363a44;color:#f1f2f6}
        Button:hover {background:#464c5e}
        .primary {background:#6467df;color:#ffffff}
        .card {background:#24272f;border:1px solid #3b404e}
        .chrome {background:#202229}
        .sheet {background:#23252c;border:1px solid #383c47}
        .tab {background:#45495a;color:#ffffff;border:1px solid #54596a}
        .selected {background:#383a66;color:#eeefff}
        .muted {color:#adb4c8}
        .glass {background:#242735ef;border:1px solid #444855}
        .tint {background:linear-gradient(#464467,#263e42)}
        TextEditor {background:#23252c;color:#ebedf6}
        SearchBox {background:#30333b;color:#fff;border:1px solid #464957}
    )";
    case Theme::Glass:
        return R"(
        Window {background:linear-gradient(#c4caff,#b4f5e7)}
        .card {background:#ffffff80;border:1px solid #ffffffdd;backdrop-filter:blur(12px);box-shadow:0 12px 28px #454d8c29}
        .chrome {background:#ffffff65;backdrop-filter:blur(8px)}
        .selected {background:#ffffffa6;color:#30386b}
        .sheet {background:#ffffffaa}
        TextEditor {background:transparent}
        Button {background:#ffffff73;border-radius:18px}
        .primary {background:#4544bf;color:#fff}
    )";
    case Theme::Soft:
        return R"(
        Window {background:#e8edf5}
        .chrome {background:#e8edf5}
        .card {background:#e8edf5;border:1px solid #ffffffcc;box-shadow:8px 10px 16px #8a9eb655}
        Button {background:#e8edf5;border:1px solid #ffffffbb;border-radius:15px;box-shadow:3px 4px 6px #98a6bd50}
        Button:active {background:#c7d3e4}
        .primary {background:#596ac9;color:#fff}
    )";
    case Theme::Brutalist:
        return R"(
        Window {background:#fff8de}
        .chrome {background:#ffe878}
        .card {background:#fff;border:2px solid #181818;border-radius:2px;box-shadow:6px 6px 0 #181818}
        .sheet {border:2px solid #181818;border-radius:2px;box-shadow:5px 5px 0 #181818}
        Button {background:#fff;border:2px solid #181818;border-radius:2px;box-shadow:2px 3px 0 #181818;font-weight:700}
        .primary {background:#a1f5b8;color:#181818}
        Button:hover {background:#f9a9da}
    )";
    }
    return {};
}
} // namespace gui
