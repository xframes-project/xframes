#pragma once

#include <algorithm>
#include <optional>
#include <vector>

#include <implot.h>
#include "styled_widget.h"

// Every plot kind draws one ImPlot plot across the box it is laid out with. ImPlot draws a side of
// 0 at its default plot size, so given no size a plot is laid out at that size, ImPlot's own, or at
// as much of it as there is room for. A size its style gives, or a width it is stretched to, as in
// a column, is the box it fills instead.
class PlotWidget : public StyledWidget {
    // A side of the natural size, fitted to the room Yoga offers for it.
    static float FitSide(float natural, float room, YGMeasureMode mode) {
        switch (mode) {
            case YGMeasureModeExactly: return room;
            case YGMeasureModeAtMost: return std::min(natural, room);
            default: return natural;
        }
    }

public:
    using StyledWidget::StyledWidget;

    static YGSize Measure(YGNodeConstRef node, float width, YGMeasureMode widthMode, float height, YGMeasureMode heightMode) {
        const auto natural = ImPlot::GetStyle().PlotDefaultSize;
        return {FitSide(natural.x, width, widthMode), FitSide(natural.y, height, heightMode)};
    }

    void Init(const json& elementDef) override {
        Element::Init(elementDef);

        YGNodeSetMeasureFunc(m_layoutNode->m_node, Measure);
    }

    // The plot is sized by its box, not by an ImGui item width.
    bool HasCustomWidth() final { return false; }

    bool HasCustomHeight() final { return false; }

    // A plot whose box has a side under a pixel draws nothing, since ImPlot would draw that side at its
    // default size, over what is laid out after it.
    void Render(XFrames* view, const std::optional<ImRect>& viewport) final {
        const ImVec2 box(YGNodeLayoutGetWidth(m_layoutNode->m_node), YGNodeLayoutGetHeight(m_layoutNode->m_node));
        if (box.x < 1.0f || box.y < 1.0f) return;

        ImGui::PushID(m_id);
        RenderPlot(box);
        ImGui::PopID();
    }

protected:
    // Drops the oldest of `values` until at most `limit` remain, as appending past the limit does.
    static void KeepNewest(std::vector<double>& values, const int limit) {
        if (static_cast<int>(values.size()) > limit) values.erase(values.begin(), values.end() - limit);
    }

    // Draws the plot, beginning it at `size`, its box.
    virtual void RenderPlot(const ImVec2& size) = 0;
};
