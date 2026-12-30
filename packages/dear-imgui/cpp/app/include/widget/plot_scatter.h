#include <cstdint>

#include <implot.h>
#include "plot_widget.h"

class PlotScatter final : public PlotWidget {
private:
    std::vector<double> m_xValues;
    std::vector<double> m_yValues;

    int m_dataPointsLimit = 6000;

    bool m_axisAutoFit;

    std::string m_xAxisLabel;
    std::string m_yAxisLabel;

    bool m_showLegend = false;
    int m_legendLocation = 5;
    std::string m_legendLabel = "scatter-plot";

public:
    json GetDiagnosticsState() const {
        return {{"pointCount", m_xValues.size()}, {"pointsLimit", m_dataPointsLimit},
            {"firstX", m_xValues.empty() ? json(nullptr) : json(m_xValues.front())},
            {"lastX", m_xValues.empty() ? json(nullptr) : json(m_xValues.back())}};
    }

    static std::unique_ptr<PlotScatter> makeWidget(const json& widgetDef, std::optional<WidgetStyle> maybeStyle, XFrames* view) {
        auto id = widgetDef["id"].template get<int>();
        bool axisAutoFit = false;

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
        std::string legendLabel = "scatter-plot";
        if (widgetDef.contains("showLegend")) {
            showLegend = widgetDef["showLegend"].template get<bool>();
        }
        if (widgetDef.contains("legendLocation")) {
            legendLocation = widgetDef["legendLocation"].template get<int>();
        }
        if (widgetDef.contains("legendLabel") && widgetDef["legendLabel"].is_string()) {
            legendLabel = widgetDef["legendLabel"].template get<std::string>();
        }

        auto widget = std::make_unique<PlotScatter>(view, id, axisAutoFit, dataPointsLimit, xAxisLabel, yAxisLabel, maybeStyle);
        widget->m_showLegend = showLegend;
        widget->m_legendLocation = legendLocation;
        widget->m_legendLabel = legendLabel;
        return widget;
    }

    PlotScatter(
        XFrames* view,
        const int id,
        const bool axisAutoFit,
        const int dataPointsLimit,
        const std::string& xAxisLabel,
        const std::string& yAxisLabel,
        std::optional<WidgetStyle>& style) : PlotWidget(view, id, style
            ) {
        m_type = "plot-scatter";
        m_axisAutoFit = axisAutoFit;
        m_dataPointsLimit = dataPointsLimit;
        m_xAxisLabel = xAxisLabel;
        m_yAxisLabel = yAxisLabel;

        m_xValues.reserve(m_dataPointsLimit);
        m_yValues.reserve(m_dataPointsLimit);
    }

    void RenderPlot(const ImVec2& size) override;

    void Patch(const json& widgetPatchDef, XFrames* view) override;

    bool HasInternalOps() override;

    void HandleInternalOp(const json& opDef) override;

    // Points arrive through XFrames::SetPlotPoints and AppendPlotPoints as series 0, never as widget
    // operations (xframes-core ADR 0018): `count` x, y pairs from `xy`. The plot keeps its newest
    // dataPointsLimit points, and passing the limit drops the oldest once per call, not once per point.
    void SetPoints(const double* xy, const size_t count) {
        m_xValues.clear();
        m_yValues.clear();
        AppendPoints(xy, count);
    }

    void AppendPoints(const double* xy, const size_t count) {
        AppendNewest(m_xValues, m_yValues, m_dataPointsLimit, xy, count);
    }

    void SetAxesAutoFit(const bool enabled) {
        m_axisAutoFit = enabled;
    }
};
