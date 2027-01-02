#include <unordered_map>
#include <optional>
#include <variant>
#include <string>
#include "imgui.h"

#ifndef IMGUI_HELPERS_H
#define IMGUI_HELPERS_H

using StyleVarValue = std::variant<std::monostate, ImVec2, float>;
using StyleVarValueRef = std::variant<std::monostate, const ImVec2*, const float*>;
using StyleColors = std::unordered_map<ImGuiCol, ImVec4>;
using StyleVars = std::unordered_map<ImGuiStyleVar, StyleVarValue>;
using WidgetColors = std::tuple<std::optional<StyleColors>, std::optional<StyleColors>>;

ImDrawFlags cornersToDrawFlags(ImDrawFlags accumulator, std::string_view side);

// While in scope, text is drawn in `color`, or in the current text colour when there is none: a
// table row's colour around its cells (xframes-core #89).
class ScopedTextColor {
    bool m_pushed;
public:
    explicit ScopedTextColor(const std::optional<ImVec4>& color) : m_pushed(color.has_value()) {
        if (m_pushed) ImGui::PushStyleColor(ImGuiCol_Text, *color);
    }
    ~ScopedTextColor() { if (m_pushed) ImGui::PopStyleColor(); }
    ScopedTextColor(const ScopedTextColor&) = delete;
    ScopedTextColor& operator=(const ScopedTextColor&) = delete;
};

#endif //IMGUI_HELPERS_H