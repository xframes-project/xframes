#include <cfloat>

#include "widget/styled_widget.h"
#include "widget/child.h"

Child::Child(XFrames* view, const int id, std::optional<WidgetStyle>& style) : StyledWidget(view, id, style) {
    m_type = "child";
    m_handlesChildrenWithinRenderMethod = true;
};

// PreRender has placed the cursor at the box's corner. ImGui reads a size of 0 as "to the window's
// edge", so an empty side opens at the smallest positive size instead. Nothing shows and ImGui skips
// the children's items, but their Render still runs, so a child measured there before it draws, such
// as a tree node measuring its label, gives the child its size.
void Child::Render(XFrames* view, const std::optional<ImRect>& viewport) {
    const auto side = [](const float length) { return length > 0.0f ? length : FLT_MIN; };
    const YGNodeRef node = m_layoutNode->m_node;

    ImGui::PushID(m_id);
    ImGui::BeginChild("", ImVec2(side(YGNodeLayoutGetWidth(node)), side(YGNodeLayoutGetHeight(node))), m_flags);
    Widget::HandleChildren(view, viewport);
    ImGui::EndChild();
    ImGui::PopID();
};
