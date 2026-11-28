#include "widget/tabs.h"
#include "xframes.h"

TabBar::TabBar(XFrames* view, const int id, std::optional<WidgetStyle>& style) : HeaderedWidget(view, id, style) {
    m_type = "tab-bar";
    m_handlesChildrenWithinRenderMethod = true;
}

bool TabBar::HasCustomWidth() {
    return false;
}

bool TabBar::HasCustomHeight() {
    return false;
}

void TabBar::Render(XFrames* view, const std::optional<ImRect>& viewport) {
    // ImGui draws the tabs in a bar one frame tall across the top of the window (BeginTabBarEx).
    // ImGui shrinks or scrolls the tabs to fit, so the bar sets no floor.
    SetHeader({.height = ImGui::GetFrameHeight(), .width = 0.0f, .open = true});

    ImGui::PushID(m_id);

    if (BeginBox(view)) {
        ImGuiTabBarFlags flags = ImGuiTabBarFlags_None;
        if (m_reorderable) flags |= ImGuiTabBarFlags_Reorderable;

        if (ImGui::BeginTabBar("", flags)) {
            Widget::HandleChildren(view, viewport);
            ImGui::EndTabBar();
        }

        ImGui::EndChild();
    }

    ImGui::PopID();
};

void TabBar::Patch(const json& widgetPatchDef, XFrames* view) {
    StyledWidget::Patch(widgetPatchDef, view);

    if (widgetPatchDef.contains("reorderable") && widgetPatchDef["reorderable"].is_boolean()) {
        m_reorderable = widgetPatchDef["reorderable"].template get<bool>();
    }
};

TabItem::TabItem(XFrames* view, const int id, const std::string& label, std::optional<WidgetStyle>& style) : StyledWidget(view, id, style) {
    m_type = "tab-item";
    m_handlesChildrenWithinRenderMethod = true;
    m_label = label;
}

bool TabItem::HasCustomWidth() {
    return false;
}

bool TabItem::HasCustomHeight() {
    return false;
}

void TabItem::Render(XFrames* view, const std::optional<ImRect>& viewport) {
    ImGui::PushID(m_id);

    // Pressing the close button only reports it: the tab is open again next frame and stays,
    // in its place and still selected, until the view removes it.
    bool open = true;
    bool* pOpen = m_closeable ? &open : nullptr;
    const ImGuiTabItemFlags flags = m_closeable ? ImGuiTabItemFlags_NoAssumedClosure : ImGuiTabItemFlags_None;

    if (ImGui::BeginTabItem(m_label.c_str(), pOpen, flags)) {
        m_pageShown = true;
        m_layoutNode->SetDisplay(YGDisplayFlex);

        const float left = YGNodeLayoutGetLeft(m_layoutNode->m_node);
        const float top = YGNodeLayoutGetTop(m_layoutNode->m_node);
        const float width = YGNodeLayoutGetWidth(m_layoutNode->m_node);
        const float height = YGNodeLayoutGetHeight(m_layoutNode->m_node);

        // The page is drawn where it is laid out in the bar, below its header. ImGui fills the
        // space left for a child of size 0, so an empty page is not drawn.
        if (width > 0 && height > 0) {
            ImGui::SetCursorPos(view->LayoutPosition(left, top));
            ImGui::BeginChild("##", ImVec2(width, height), ImGuiChildFlags_None);
            Widget::HandleChildren(view, viewport);
            ImGui::EndChild();
        }

        ImGui::EndTabItem();
    } else {
        m_pageShown = false;
        m_layoutNode->SetDisplay(YGDisplayNone);
    }

    if (!open) {
        view->m_onBooleanValueChange(m_id, false);
    }

    ImGui::PopID();
};

void TabItem::OnLayoutStyleApplied() {
    if (!m_pageShown) {
        m_layoutNode->SetDisplay(YGDisplayNone);
    }
};

void TabItem::Patch(const json& widgetPatchDef, XFrames* view) {
    StyledWidget::Patch(widgetPatchDef, view);

    if (widgetPatchDef.contains("label") && widgetPatchDef["label"].is_string()) {
        m_label = widgetPatchDef["label"].template get<std::string>();
    }

    if (widgetPatchDef.contains("closeable") && widgetPatchDef["closeable"].is_boolean()) {
        m_closeable = widgetPatchDef["closeable"].template get<bool>();
    }
};