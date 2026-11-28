#include <string>

#include "widget/styled_widget.h"
#include "widget/collapsing_header.h"

CollapsingHeader::CollapsingHeader(XFrames* view, const int id, const std::string& label, std::optional<WidgetStyle>& style) : HeaderedWidget(view, id, style) {
    m_type = "collapsing-header";
    m_handlesChildrenWithinRenderMethod = true;
    m_label = label;
}

void CollapsingHeader::Render(XFrames* view, const std::optional<ImRect>& viewport) {
    // ImGui draws a collapsing header framed, as tall as its label and two frame paddings
    // (TreeNodeBehavior). Whether it is open is ImGui's: it is laid out as it was drawn last.
    const ImVec2 label = ImGui::CalcTextSize(m_label.c_str(), nullptr, true);
    Header header{.height = label.y + ImGui::GetStyle().FramePadding.y * 2.0f, .width = ArrowAndLabelWidth(label),
                  .open = GetHeader().open};

    ImGui::PushID(m_id);

    if (BeginBox(view)) {
        header.open = ImGui::CollapsingHeader(m_label.c_str());

        // The children's positions are in the box, below the header and within its padding.
        if (header.open) {
            SetChildrenDisplay(view, YGDisplayFlex);
            Widget::HandleChildren(view, viewport);
        } else {
            SetChildrenDisplay(view, YGDisplayNone);
        }

        ImGui::EndChild();
    } else {
        SetChildrenDisplay(view, YGDisplayNone);
    }

    ImGui::PopID();
    SetHeader(header);
};

void CollapsingHeader::Patch(const json& widgetPatchDef, XFrames* view) {
    StyledWidget::Patch(widgetPatchDef, view);

    if (widgetPatchDef.contains("label") && widgetPatchDef["label"].is_string()) {
        m_label = widgetPatchDef["label"].template get<std::string>();
    }
};

bool CollapsingHeader::HasCustomWidth() {
    return false;
}

bool CollapsingHeader::HasCustomHeight() {
    return false;
}