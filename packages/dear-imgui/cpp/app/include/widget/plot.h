#pragma once

#include <optional>
#include <string>
#include <vector>

#include <implot.h>
#include "plot_widget.h"
#include "widget.h"

// An item of a composite plot (xframes-core ADR 0019): a leaf whose parent is always a `plot`, drawn by
// that plot in its one ImPlot plot, in child order and under its node's ID, so a later item is drawn in
// front of an earlier one. It has no box: it is not in the layout tree and lays nothing out. It names its
// y axis, `yAxis` 1 or 2, the plot's first or second (xframes-core #88); the plot shows the second while
// an item uses it, and draws each item against its own.
class PlotItem : public Widget {
    ImAxis m_yAxis = ImAxis_Y1;

public:
    using Widget::Widget;

    // Draws the item, between the plot's BeginPlot and EndPlot, with its y axis current.
    virtual void Draw() = 0;

    virtual json GetDiagnosticsState() const = 0;

    ImAxis YAxis() const { return m_yAxis; }

protected:
    void ReadYAxis(const json& def) {
        if (def.contains("yAxis") && def["yAxis"].is_number_integer()) m_yAxis = def["yAxis"].get<int>() == 2 ? ImAxis_Y2 : ImAxis_Y1;
    }
    // The y axis as the diagnostics report it: 1 or 2.
    int YAxisNumber() const { return m_yAxis == ImAxis_Y2 ? 2 : 1; }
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

// plot-item-bars (xframes-core #88): a bar at each point, centred on its x and rising from 0 to its y,
// `barWidth` wide in x-axis units, so bars show on a time axis, where a unit is a second. It has a label
// that names it in the legend and a colour, or ImPlot's next automatic one. Its points arrive through
// XFrames::SetPlotPoints and AppendPlotPoints as series 0, never as widget operations, as a line item's
// do; it keeps its newest dataPointsLimit of them.
class PlotBarsItem final : public PlotItem {
    std::string m_label;
    std::optional<ImVec4> m_color;
    double m_barWidth = 0.67;
    int m_dataPointsLimit = 6000;
    std::vector<double> m_xs;
    std::vector<double> m_ys;

public:
    PlotBarsItem(XFrames* view, const int id) : PlotItem(view, id) { m_type = "plot-item-bars"; }

    static std::unique_ptr<PlotBarsItem> makeWidget(const json& widgetDef, std::optional<WidgetStyle> maybeStyle, XFrames* view) {
        auto item = std::make_unique<PlotBarsItem>(view, widgetDef["id"].template get<int>());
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

// plot-item-horizontal-line (xframes-core #88): a line across the plot at `value` on its y axis, with a
// label that names it in the legend and a colour, or ImPlot's next automatic one. All three are props, so
// moving it is a patch; it takes no points. The plot fits its y axis to the value, and the line is drawn
// even where that puts it on the edge of the plot area.
class PlotHorizontalLineItem final : public PlotItem {
    std::string m_label;
    std::optional<ImVec4> m_color;
    double m_value = 0;

public:
    PlotHorizontalLineItem(XFrames* view, const int id) : PlotItem(view, id) { m_type = "plot-item-horizontal-line"; }

    static std::unique_ptr<PlotHorizontalLineItem> makeWidget(const json& widgetDef, std::optional<WidgetStyle> maybeStyle, XFrames* view) {
        auto item = std::make_unique<PlotHorizontalLineItem>(view, widgetDef["id"].template get<int>());
        item->ReadProps(widgetDef);
        return item;
    }

    void Patch(const json& widgetPatchDef, XFrames* view) override;

    void Draw() override;

    json GetDiagnosticsState() const override;

private:
    void ReadProps(const json& def);
};

// plot-item-candles: a candle per row of time, open, high, low and close (ADR 0019). A candle is drawn in
// the rising colour when it closes at or above its open, else in the falling one, and its body is half as
// wide as the smallest gap between consecutive times, so candles never overlap, whatever the interval and
// with intervals missing. Its rows arrive through XFrames::SetCandles, set whole, never as widget
// operations; there is no append. It keeps its newest dataPointsLimit rows. Hovered, its tooltip shows the
// candle nearest the pointer, formatted as the axes format values, in the theme's text colour.
class PlotCandlesItem final : public PlotItem {
public:
    struct Row { double time, open, high, low, close; };

private:
    std::string m_label;
    ImVec4 m_risingColor = ImVec4(0.0f, 1.0f, 112 / 255.0f, 1.0f);
    ImVec4 m_fallingColor = ImVec4(218 / 255.0f, 13 / 255.0f, 79 / 255.0f, 1.0f);
    bool m_showTooltip = true;
    int m_dataPointsLimit = 6000;
    std::vector<Row> m_rows;
    // The body width in x-axis units: half the smallest gap between consecutive times.
    double m_width = 0.5;
    // What the tooltip showed on the last frame drawn, for the diagnostics; empty for nothing.
    std::vector<std::string> m_tooltipText;

public:
    PlotCandlesItem(XFrames* view, const int id) : PlotItem(view, id) { m_type = "plot-item-candles"; }

    static std::unique_ptr<PlotCandlesItem> makeWidget(const json& widgetDef, std::optional<WidgetStyle> maybeStyle, XFrames* view) {
        auto item = std::make_unique<PlotCandlesItem>(view, widgetDef["id"].template get<int>());
        item->ReadProps(widgetDef);
        return item;
    }

    void Patch(const json& widgetPatchDef, XFrames* view) override;

    void Draw() override;

    json GetDiagnosticsState() const override;

    // Replaces the rows with the newest dataPointsLimit of `count` rows of five doubles.
    void SetRows(const double* rows, size_t count);

private:
    void ReadProps(const json& def);
    // Drops all but the newest dataPointsLimit rows.
    void KeepNewest();
    // Sets the body width from the rows' times: half the smallest gap between consecutive ones.
    void MeasureWidth();
    void DrawTooltip(ImDrawList* drawList);
};

// plot: the composite plot (ADR 0019). A measured leaf of the layout tree, at the natural size every
// plot has, whose children are plot items, and only plot items, which it draws in child order in its
// one ImPlot plot. It reads PlotOptions' properties (axis labels, legend, automatic fitting), a typed
// scale and decimal places for x, y and the second y axis, that axis's label, and whether a crosshair is
// drawn under the pointer. It shows the second y axis, on the right, only while an item uses it (#88).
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
    std::string m_y2AxisLabel;
    ImPlotScale m_y2AxisScale = ImPlotScale_Linear;
    int m_y2AxisDecimalDigits = 0;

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
    // Whether an item uses the second y axis.
    bool UsesY2() const;
};
