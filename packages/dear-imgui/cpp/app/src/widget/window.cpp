#include <imgui.h>

#include "widget/window.h"
#include "widget/styled_widget.h"
#include "xframes.h"

Window::Window(XFrames* view, const int id, const std::string& title, const float width, const float height, std::optional<WidgetStyle>& style)
: StyledWidget(view, id, style), m_flags(ImGuiWindowFlags_None), m_open(false), m_title(title), m_width(width), m_height(height) {
    m_type = "di-window";
    m_handlesChildrenWithinRenderMethod = true;
    m_layoutNode->TakeOutOfFlow();
}

// Its props size it on first use only. Its children are placed from where the window starts its
// contents, below its title bar and inside its padding.
void Window::Render(XFrames* view, const std::optional<ImRect>& viewport) {
    // ImGui::PushID(m_id);
    ImGui::SetNextWindowSize(ImVec2(m_width, m_height), ImGuiCond_FirstUseEver);

    if (!ImGui::Begin(m_title.c_str(), &m_open, m_flags)) {
        ImGui::End();
        return;
    }
    // At ImGui's smallest window size the title bar and padding leave less than nothing, which Yoga
    // would read as an automatic size.
    SetContentSize(ImMax(ImGui::GetContentRegionAvail(), ImVec2(0.0f, 0.0f)));
    view->PushLayoutOrigin();
    Widget::HandleChildren(view, viewport);
    view->PopLayoutOrigin();
    ImGui::End();
    // ImGui::PopID();
};

void Window::SetContentSize(const ImVec2& size) {
    if (m_contentSize && m_contentSize->x == size.x && m_contentSize->y == size.y) return;
    m_contentSize = size;
    m_styleDirty = true;
    ApplyStyle();
    m_view->m_frameScheduler.Invalidate(xframes::FrameReason::Layout);
}

void Window::OnLayoutStyleApplied() {
    if (!m_contentSize) return;
    YGNodeStyleSetWidth(m_layoutNode->m_node, m_contentSize->x);
    YGNodeStyleSetHeight(m_layoutNode->m_node, m_contentSize->y);
}

void Window::Patch(const json& widgetPatchDef, XFrames* view) {
    StyledWidget::Patch(widgetPatchDef, view);

    if (widgetPatchDef.contains("title") && widgetPatchDef["title"].is_string()) {
        m_title = widgetPatchDef["title"].template get<std::string>();
    }
    if (widgetPatchDef.contains("width") && widgetPatchDef["width"].is_number()) {
        m_width = widgetPatchDef["width"].template get<float>();
    }
    if (widgetPatchDef.contains("height") && widgetPatchDef["height"].is_number()) {
        m_height = widgetPatchDef["height"].template get<float>();
    }
};
