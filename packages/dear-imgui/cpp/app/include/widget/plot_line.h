#include <cstdint>

#include <implot.h>
#include "plot_widget.h"

struct PlotLineSeries {
    std::string label;
    std::vector<double> xValues;
    std::vector<double> yValues;
    ImPlotMarker markerStyle = ImPlotMarker_None;
};

class PlotLine final : public PlotWidget {
private:
    std::vector<PlotLineSeries> m_series;

    int m_xAxisDecimalDigits;
    int m_yAxisDecimalDigits;

    ImPlotScale m_xAxisScale = ImPlotScale_Linear;
    ImPlotScale m_yAxisScale = ImPlotScale_Linear;

    ImPlotMarker m_markerStyle = ImPlotMarker_None;

    int m_dataPointsLimit = 6000;

    bool m_axisAutoFit;

    std::string m_xAxisLabel;
    std::string m_yAxisLabel;

    bool m_showLegend = false;
    int m_legendLocation = 5;
    std::string m_legendLabel = "line-plot";

public:
    json GetDiagnosticsState() const {
        size_t points = 0;
        json series = json::array();
        for (const auto& s : m_series) {
            points += s.xValues.size();
            series.push_back({{"label", s.label}, {"count", s.xValues.size()},
                {"firstX", s.xValues.empty() ? json(nullptr) : json(s.xValues.front())},
                {"lastX", s.xValues.empty() ? json(nullptr) : json(s.xValues.back())}});
        }
        return {{"seriesCount", m_series.size()}, {"pointCount", points}, {"pointsLimit", m_dataPointsLimit},
            {"xAxisScale", m_xAxisScale}, {"yAxisScale", m_yAxisScale}, {"series", series}};
    }

    static std::unique_ptr<PlotLine> makeWidget(const json& widgetDef, std::optional<WidgetStyle> maybeStyle, XFrames* view) {
        auto id = widgetDef["id"].template get<int>();
        int xAxisDecimalDigits = 0;
        int yAxisDecimalDigits = 0;
        ImPlotMarker markerStyle = ImPlotMarker_None;
        ImPlotScale xAxisScale = ImPlotScale_Linear;
        ImPlotScale yAxisScale = ImPlotScale_Linear;
        bool axisAutoFit = false;

        if (widgetDef.contains("xAxisDecimalDigits") && widgetDef.contains("yAxisDecimalDigits")) {
            xAxisDecimalDigits = widgetDef["xAxisDecimalDigits"].template get<int>();
            yAxisDecimalDigits = widgetDef["yAxisDecimalDigits"].template get<int>();
        }

        if (widgetDef.contains("markerStyle")) {
            markerStyle = widgetDef["markerStyle"].template get<int>();
        }

        if (widgetDef.contains("xAxisScale")) {
            xAxisScale = widgetDef["xAxisScale"].template get<int>();
        }

        if (widgetDef.contains("yAxisScale")) {
            yAxisScale = widgetDef["yAxisScale"].template get<int>();
        }

        if (widgetDef.contains("axisAutoFit")) {
            axisAutoFit = widgetDef["axisAutoFit"].template get<bool>();
        }

        int dataPointsLimit = 6000;
        if (widgetDef.contains("dataPointsLimit")) {
            dataPointsLimit = widgetDef["dataPointsLimit"].template get<int>();
        }

        std::string xAxisLabel, yAxisLabel;
        if (widgetDef.contains("xAxisLabel") && widgetDef["xAxisLabel"].is_string()) {
            xAxisLabel = widgetDef["xAxisLabel"].template get<std::string>();
        }
        if (widgetDef.contains("yAxisLabel") && widgetDef["yAxisLabel"].is_string()) {
            yAxisLabel = widgetDef["yAxisLabel"].template get<std::string>();
        }

        bool showLegend = false;
        int legendLocation = 5;
        std::string legendLabel = "line-plot";
        if (widgetDef.contains("showLegend")) {
            showLegend = widgetDef["showLegend"].template get<bool>();
        }
        if (widgetDef.contains("legendLocation")) {
            legendLocation = widgetDef["legendLocation"].template get<int>();
        }
        if (widgetDef.contains("legendLabel") && widgetDef["legendLabel"].is_string()) {
            legendLabel = widgetDef["legendLabel"].template get<std::string>();
        }

        auto widget = std::make_unique<PlotLine>(view, id, xAxisDecimalDigits, yAxisDecimalDigits, markerStyle, xAxisScale, yAxisScale, axisAutoFit, dataPointsLimit, xAxisLabel, yAxisLabel, maybeStyle);
        widget->m_showLegend = showLegend;
        widget->m_legendLocation = legendLocation;
        widget->m_legendLabel = legendLabel;

        if (widgetDef.contains("series") && widgetDef["series"].is_array()) {
            widget->m_series.clear();
            for (auto& [key, seriesDef] : widgetDef["series"].items()) {
                PlotLineSeries s;
                s.label = seriesDef.value("label", "series-" + key);
                s.markerStyle = seriesDef.value("markerStyle", ImPlotMarker_None);
                s.xValues.reserve(dataPointsLimit);
                s.yValues.reserve(dataPointsLimit);
                widget->m_series.push_back(std::move(s));
            }
        }

        return widget;
    }

    static int axisValueFormatter(double value, char* buff, int size, void* decimalPlaces) {
        if (value == 0) {
            return snprintf(buff, size,"0");
        }

        return snprintf(buff, size, "%.*f", static_cast<int>(reinterpret_cast<intptr_t>(decimalPlaces)), value);
    };

    PlotLine(
        XFrames* view,
        const int id,
        const int xAxisDecimalDigits,
        const int yAxisDecimalDigits,
        const ImPlotMarker markerStyle,
        const ImPlotScale xAxisScale,
        const ImPlotScale yAxisScale,
        const bool axisAutoFit,
        const int dataPointsLimit,
        const std::string& xAxisLabel,
        const std::string& yAxisLabel,
        std::optional<WidgetStyle>& style) : PlotWidget(view, id, style
            ) {
        m_type = "plot-line";
        m_xAxisDecimalDigits = xAxisDecimalDigits;
        m_yAxisDecimalDigits = yAxisDecimalDigits;
        m_markerStyle = markerStyle;
        m_xAxisScale = xAxisScale;
        m_yAxisScale = yAxisScale;
        m_axisAutoFit = axisAutoFit;
        m_dataPointsLimit = dataPointsLimit;
        m_xAxisLabel = xAxisLabel;
        m_yAxisLabel = yAxisLabel;

        PlotLineSeries defaultSeries;
        defaultSeries.label = m_legendLabel;
        defaultSeries.markerStyle = m_markerStyle;
        defaultSeries.xValues.reserve(m_dataPointsLimit);
        defaultSeries.yValues.reserve(m_dataPointsLimit);
        m_series.push_back(std::move(defaultSeries));
    }

    void RenderPlot(const ImVec2& size) override;

    void Patch(const json& widgetPatchDef, XFrames* view) override;

    bool HasInternalOps() override;

    void HandleInternalOp(const json& opDef) override;

    int SeriesCount() const { return static_cast<int>(m_series.size()); }

    // Points arrive through XFrames::SetPlotPoints and AppendPlotPoints, never as widget operations
    // (xframes-core ADR 0018): `count` x, y pairs from `xy`. A series keeps its newest dataPointsLimit
    // points, and passing the limit drops the oldest once per call, not once per point.
    void SetSeriesPoints(const int seriesIndex, const double* xy, const size_t count) {
        auto& s = m_series[seriesIndex];
        s.xValues.clear();
        s.yValues.clear();
        AppendSeriesPoints(seriesIndex, xy, count);
    }

    void AppendSeriesPoints(const int seriesIndex, const double* xy, const size_t count) {
        auto& s = m_series[seriesIndex];
        const size_t limit = m_dataPointsLimit > 0 ? static_cast<size_t>(m_dataPointsLimit) : 0;
        // Only the newest `limit` of the new points can stay, and they leave room for as many old ones.
        const size_t skipped = count > limit ? count - limit : 0;
        const size_t added = count - skipped;
        const size_t kept = s.xValues.size() + added > limit ? limit - added : s.xValues.size();
        if (kept < s.xValues.size()) {
            s.xValues.erase(s.xValues.begin(), s.xValues.end() - kept);
            s.yValues.erase(s.yValues.begin(), s.yValues.end() - kept);
        }
        for (size_t i = skipped; i < count; ++i) {
            s.xValues.push_back(xy[2 * i]);
            s.yValues.push_back(xy[2 * i + 1]);
        }
    }

    void SetAxesDecimalDigits(const int x, const int y) {
        m_xAxisDecimalDigits = x;
        m_yAxisDecimalDigits = y;
    }

    void SetAxesAutoFit(const bool enabled) {
        m_axisAutoFit = enabled;
    }
};
