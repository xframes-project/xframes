#pragma once

#include <optional>
#include <string>
#include <vector>

#include <implot.h>
#include "plot_widget.h"
#include "widget.h"

// An item of a composite plot (xframes-core ADR 0019): a leaf whose parent is always a `plot`, drawn by
// that plot in its one ImPlot plot, in child order and under its node's ID, so a later item is drawn in
// front of an earlier one. It has no box: it is not in the layout tree and lays nothing out.
class PlotItem : public Widget {
public:
    using Widget::Widget;

    // Draws the item, between the plot's BeginPlot and EndPlot.
    virtual void Draw() = 0;

    virtual json GetDiagnosticsState() const = 0;
};

// plot-item-line: a line through its points, with a label that names it in the legend, a marker drawn
// at each point, or none, and a colour, or ImPlot's next automatic one. Its points arrive through
// XFrames::SetPlotPoints and AppendPlotPoints as series 0, never as widget operations (ADR 0018); it
// keeps its newest dataPointsLimit of them, trimmed once per call.
class PlotLineItem final : public PlotItem {
    std::string m_label;
    ImPlotMarker m_markerStyle = ImPlotMarker_None;
    std::optional<ImVec4> m_color;
    int m_dataPointsLimit = 6000;
    std::vector<double> m_xs;
    std::vector<double> m_ys;

public:
    PlotLineItem(XFrames* view, const int id) : PlotItem(view, id) { m_type = "plot-item-line"; }

    static std::unique_ptr<PlotLineItem> makeWidget(const json& widgetDef, std::optional<WidgetStyle> maybeStyle, XFrames* view) {
        auto item = std::make_unique<PlotLineItem>(view, widgetDef["id"].template get<int>());
        item->ReadProps(widgetDef);
        return item;
    }

    void Patch(const json& widgetPatchDef, XFrames* view) override;

    void Draw() override;

    json GetDiagnosticsState() const override;

    void SetPoints(const double* xy, const size_t count) {
        m_xs.clear();
        m_ys.clear();
        AppendPoints(xy, count);
    }

    void AppendPoints(const double* xy, const size_t count) {
        PlotWidget::AppendNewest(m_xs, m_ys, m_dataPointsLimit, xy, count);
    }

private:
    void ReadProps(const json& def);
};

// plot: the composite plot (ADR 0019). A measured leaf of the layout tree, at the natural size every
// plot has, whose children are plot items, and only plot items, which it draws in child order in its
// one ImPlot plot. It reads PlotOptions' properties (axis labels, legend, automatic fitting), a typed
// scale and decimal places for x and y, and whether a crosshair is drawn under the pointer.
class Plot final : public PlotWidget {
    std::string m_xAxisLabel;
    std::string m_yAxisLabel;
    bool m_axisAutoFit = false;
    bool m_showLegend = false;
    int m_legendLocation = ImPlotLocation_NorthWest;
    ImPlotScale m_xAxisScale = ImPlotScale_Linear;
    ImPlotScale m_yAxisScale = ImPlotScale_Linear;
    int m_xAxisDecimalDigits = 0;
    int m_yAxisDecimalDigits = 0;
    bool m_crosshair = false;

public:
    Plot(XFrames* view, const int id, std::optional<WidgetStyle>& style) : PlotWidget(view, id, style) {
        m_type = "plot";
        // It draws its items itself, inside its plot.
        m_handlesChildrenWithinRenderMethod = true;
    }

    static std::unique_ptr<Plot> makeWidget(const json& widgetDef, std::optional<WidgetStyle> maybeStyle, XFrames* view) {
        auto plot = std::make_unique<Plot>(view, widgetDef["id"].template get<int>(), maybeStyle);
        plot->ReadProps(widgetDef);
        return plot;
    }

    // Its items are drawn in its plot, not laid out.
    bool ChildrenInLayout() const override { return false; }

    void Patch(const json& widgetPatchDef, XFrames* view) override;

    void RenderPlot(const ImVec2& size) override;

    json GetDiagnosticsState() const;

private:
    void ReadProps(const json& def);
};
