#include <imgui.h>

#include <nlohmann/json.hpp>

#include "widget/color_picker.h"
#include "xframes.h"

void ColorPicker::Render(XFrames* view, const std::optional<ImRect>& viewport) {
    ImGui::PushID(m_id);
    ImVec4 color = m_color;
    if (ImGui::ColorEdit4("##", (float*)&color, ImGuiColorEditFlags_NoInputs)) {
        m_color = color;
        // The colour as the picker shows it, alpha included, so an application that sends it back
        // leaves the picker as the user left it.
        view->m_onInputTextChange(m_id, IV4toHexRGBA(m_color));
    }
    ImGui::PopID();
};

bool ColorPicker::HasCustomWidth() {
    return false;
}

bool ColorPicker::HasCustomHeight() {
    return false;
}

void ColorPicker::Patch(const json& widgetPatchDef, XFrames* view) {
    StyledWidget::Patch(widgetPatchDef, view);

    // A patch of defaultColor still sets the colour, as a combo's initialSelectedIndex sets its
    // selection. xframes-core sends only color, which a commit carrying eventsApplied stores as a
    // controlled value instead of patching.
    ReadColor(widgetPatchDef, "defaultColor", m_color);
    ReadColor(widgetPatchDef, "color", m_color);
};
