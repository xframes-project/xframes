#include <cstdint>

#include <imgui.h>

#include "color_helpers.h"
#include "widget/plot.h"
#include "widget/plot_line.h"
#include "xframes.h"

namespace {
json FirstOrNull(const std::vector<double>& values) { return values.empty() ? json(nullptr) : json(values.front()); }
json LastOrNull(const std::vector<double>& values) { return values.empty() ? json(nullptr) : json(values.back()); }
}

void PlotLineItem::ReadProps(const json& def) {
    if (def.contains("label") && def["label"].is_string()) m_label = def["label"].get<std::string>();
    if (def.contains("markerStyle") && def["markerStyle"].is_number_integer()) m_markerStyle = def["markerStyle"].get<int>();
    // null is ImPlot's next automatic colour.
    if (def.contains("color")) m_color = def["color"].is_null() ? std::nullopt : extractColor(def["color"]);
    if (def.contains("dataPointsLimit") && def["dataPointsLimit"].is_number_integer()) {
        m_dataPointsLimit = def["dataPointsLimit"].get<int>();
        PlotWidget::KeepNewest(m_xs, m_dataPointsLimit);
        PlotWidget::KeepNewest(m_ys, m_dataPointsLimit);
    }
}

void PlotLineItem::Patch(const json& widgetPatchDef, XFrames* view) {
    Widget::Patch(widgetPatchDef, view);
    ReadProps(widgetPatchDef);
}

void PlotLineItem::Draw() {
    if (m_xs.empty()) return;
    if (m_color) ImPlot::SetNextLineStyle(*m_color);
    ImPlot::SetNextMarkerStyle(m_markerStyle);
    ImPlot::PlotLine(m_label.c_str(), m_xs.data(), m_ys.data(), static_cast<int>(m_xs.size()));
}

json PlotLineItem::GetDiagnosticsState() const {
    return {{"label", m_label}, {"markerStyle", m_markerStyle}, {"color", m_color ? json(IV4toHexRGBA(*m_color)) : json(nullptr)},
        {"pointsLimit", m_dataPointsLimit}, {"pointCount", m_xs.size()}, {"firstX", FirstOrNull(m_xs)}, {"lastX", LastOrNull(m_xs)}};
}

void Plot::ReadProps(const json& def) {
    if (def.contains("xAxisLabel") && def["xAxisLabel"].is_string()) m_xAxisLabel = def["xAxisLabel"].get<std::string>();
    if (def.contains("yAxisLabel") && def["yAxisLabel"].is_string()) m_yAxisLabel = def["yAxisLabel"].get<std::string>();
    if (def.contains("axisAutoFit") && def["axisAutoFit"].is_boolean()) m_axisAutoFit = def["axisAutoFit"].get<bool>();
    if (def.contains("showLegend") && def["showLegend"].is_boolean()) m_showLegend = def["showLegend"].get<bool>();
    if (def.contains("legendLocation") && def["legendLocation"].is_number_integer()) m_legendLocation = def["legendLocation"].get<int>();
    if (def.contains("xAxisScale") && def["xAxisScale"].is_number_integer()) m_xAxisScale = def["xAxisScale"].get<int>();
    if (def.contains("yAxisScale") && def["yAxisScale"].is_number_integer()) m_yAxisScale = def["yAxisScale"].get<int>();
    if (def.contains("xAxisDecimalDigits") && def["xAxisDecimalDigits"].is_number_integer())
        m_xAxisDecimalDigits = def["xAxisDecimalDigits"].get<int>();
    if (def.contains("yAxisDecimalDigits") && def["yAxisDecimalDigits"].is_number_integer())
        m_yAxisDecimalDigits = def["yAxisDecimalDigits"].get<int>();
    if (def.contains("crosshair") && def["crosshair"].is_boolean()) m_crosshair = def["crosshair"].get<bool>();
}

void Plot::Patch(const json& widgetPatchDef, XFrames* view) {
    StyledWidget::Patch(widgetPatchDef, view);
    ReadProps(widgetPatchDef);
}

void Plot::RenderPlot(const ImVec2& size) {
    ImPlotFlags flags = ImPlotFlags_NoMenus | ImPlotFlags_NoMouseText | ImPlotFlags_NoTitle;
    if (!m_showLegend) flags |= ImPlotFlags_NoLegend;
    if (m_crosshair) flags |= ImPlotFlags_Crosshairs;
    if (!ImPlot::BeginPlot("plot", size, flags)) return;
    if (m_showLegend) ImPlot::SetupLegend(static_cast<ImPlotLocation>(m_legendLocation));
    // Automatic fitting is honoured on every axis.
    const ImPlotAxisFlags fit = m_axisAutoFit ? ImPlotAxisFlags_AutoFit : ImPlotAxisFlags_None;
    ImPlot::SetupAxes(m_xAxisLabel.empty() ? nullptr : m_xAxisLabel.c_str(), m_yAxisLabel.empty() ? nullptr : m_yAxisLabel.c_str(), fit, fit);
    ImPlot::SetupAxisScale(ImAxis_X1, m_xAxisScale);
    ImPlot::SetupAxisScale(ImAxis_Y1, m_yAxisScale);
    // Tick labels with the line plot's formatter: the decimal places, and 0 written "0".
    if (m_xAxisDecimalDigits > 0)
        ImPlot::SetupAxisFormat(ImAxis_X1, PlotLine::axisValueFormatter, reinterpret_cast<void*>(static_cast<intptr_t>(m_xAxisDecimalDigits)));
    if (m_yAxisDecimalDigits > 0)
        ImPlot::SetupAxisFormat(ImAxis_Y1, PlotLine::axisValueFormatter, reinterpret_cast<void*>(static_cast<intptr_t>(m_yAxisDecimalDigits)));
    // In child order, each under its node's ID: a later item is drawn in front of an earlier one.
    for (Element* child : ChildElements()) {
        auto* item = dynamic_cast<PlotItem*>(child);
        if (!item) continue;
        ImGui::PushID(item->m_id);
        item->Draw();
        ImGui::PopID();
    }
    ImPlot::EndPlot();
}

json Plot::GetDiagnosticsState() const {
    return {{"xAxisLabel", m_xAxisLabel}, {"yAxisLabel", m_yAxisLabel}, {"axisAutoFit", m_axisAutoFit}, {"showLegend", m_showLegend},
        {"legendLocation", m_legendLocation}, {"xAxisScale", m_xAxisScale}, {"yAxisScale", m_yAxisScale},
        {"xAxisDecimalDigits", m_xAxisDecimalDigits}, {"yAxisDecimalDigits", m_yAxisDecimalDigits}, {"crosshair", m_crosshair},
        {"itemCount", ChildElements().size()}};
}
