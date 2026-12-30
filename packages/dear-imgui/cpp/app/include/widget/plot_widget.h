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

    // Appends `count` x, y pairs from `xy`, interleaved, keeping the newest `limit` points: passing the
    // limit drops the oldest once per call, not once per point (xframes-core ADR 0018).
    static void AppendNewest(std::vector<double>& xs, std::vector<double>& ys, const int limit, const double* xy, const size_t count) {
        const size_t max = limit > 0 ? static_cast<size_t>(limit) : 0;
        // Only the newest `max` of the new points can stay, and they leave room for as many old ones.
        const size_t skipped = count > max ? count - max : 0;
        const size_t added = count - skipped;
        const size_t kept = xs.size() + added > max ? max - added : xs.size();
        if (kept < xs.size()) {
            xs.erase(xs.begin(), xs.end() - kept);
            ys.erase(ys.begin(), ys.end() - kept);
        }
        for (size_t i = skipped; i < count; ++i) {
            xs.push_back(xy[2 * i]);
            ys.push_back(xy[2 * i + 1]);
        }
    }

    // Draws the plot, beginning it at `size`, its box.
    virtual void RenderPlot(const ImVec2& size) = 0;
};
