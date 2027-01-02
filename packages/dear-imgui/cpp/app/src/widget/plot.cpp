#include <algorithm>
#include <cmath>
#include <cstdint>
#include <utility>

#include <imgui.h>
#include <implot.h>
#include <implot_internal.h>

#include "color_helpers.h"
#include "widget/plot.h"
#include "widget/plot_line.h"
#include "xframes.h"

namespace {
json FirstOrNull(const std::vector<double>& values) { return values.empty() ? json(nullptr) : json(values.front()); }
json LastOrNull(const std::vector<double>& values) { return values.empty() ? json(nullptr) : json(values.back()); }
}

void PlotLineItem::ReadProps(const json& def) {
    ReadYAxis(def);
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
        {"yAxis", YAxisNumber()}, {"pointsLimit", m_dataPointsLimit}, {"pointCount", m_xs.size()}, {"firstX", FirstOrNull(m_xs)},
        {"lastX", LastOrNull(m_xs)}};
}

void PlotBarsItem::ReadProps(const json& def) {
    ReadYAxis(def);
    if (def.contains("label") && def["label"].is_string()) m_label = def["label"].get<std::string>();
    // null is ImPlot's next automatic colour.
    if (def.contains("color")) m_color = def["color"].is_null() ? std::nullopt : extractColor(def["color"]);
    if (def.contains("barWidth") && def["barWidth"].is_number()) m_barWidth = def["barWidth"].get<double>();
    if (def.contains("dataPointsLimit") && def["dataPointsLimit"].is_number_integer()) {
        m_dataPointsLimit = def["dataPointsLimit"].get<int>();
        PlotWidget::KeepNewest(m_xs, m_dataPointsLimit);
        PlotWidget::KeepNewest(m_ys, m_dataPointsLimit);
    }
}

void PlotBarsItem::Patch(const json& widgetPatchDef, XFrames* view) {
    Widget::Patch(widgetPatchDef, view);
    ReadProps(widgetPatchDef);
}

void PlotBarsItem::Draw() {
    if (m_xs.empty()) return;
    // Filled and outlined in one colour, so only the fill is drawn.
    if (m_color) {
        ImPlot::SetNextFillStyle(*m_color);
        ImPlot::SetNextLineStyle(*m_color);
    }
    // The width is in x-axis units: on a time axis, seconds.
    ImPlot::PlotBars(m_label.c_str(), m_xs.data(), m_ys.data(), static_cast<int>(m_xs.size()), m_barWidth);
}

json PlotBarsItem::GetDiagnosticsState() const {
    return {{"label", m_label}, {"color", m_color ? json(IV4toHexRGBA(*m_color)) : json(nullptr)}, {"barWidth", m_barWidth},
        {"yAxis", YAxisNumber()}, {"pointsLimit", m_dataPointsLimit}, {"pointCount", m_xs.size()}, {"firstX", FirstOrNull(m_xs)},
        {"lastX", LastOrNull(m_xs)}};
}

void PlotHorizontalLineItem::ReadProps(const json& def) {
    ReadYAxis(def);
    if (def.contains("label") && def["label"].is_string()) m_label = def["label"].get<std::string>();
    // null is ImPlot's next automatic colour.
    if (def.contains("color")) m_color = def["color"].is_null() ? std::nullopt : extractColor(def["color"]);
    if (def.contains("value") && def["value"].is_number()) m_value = def["value"].get<double>();
}

void PlotHorizontalLineItem::Patch(const json& widgetPatchDef, XFrames* view) {
    Widget::Patch(widgetPatchDef, view);
    ReadProps(widgetPatchDef);
}

void PlotHorizontalLineItem::Draw() {
    if (m_color) ImPlot::SetNextLineStyle(*m_color);
    // Not ImPlot's infinite line, which culls a line lying on the edge of the plot area, as it does at the
    // value its axis is fitted to, such as a last price that is the highest shown: drawn here instead, across
    // the plot area at the value on the current y axis, and kept inside the area by half its weight.
    if (!ImPlot::BeginItem(m_label.c_str(), ImPlotItemFlags_None, ImPlotCol_Line)) return;
    if (ImPlot::FitThisFrame()) ImPlot::FitPointY(m_value);
    const ImPlotNextItemData& style = ImPlot::GetItemData();
    const ImRect& area = ImPlot::GetCurrentPlot()->PlotRect;
    const float y = ImPlot::PlotToPixels(0, m_value).y;
    // A pixel's leeway, for a value the axis was fitted to that maps a little outside the area.
    if (style.RenderLine && y >= area.Min.y - 1 && y <= area.Max.y + 1) {
        const float half = style.LineWeight / 2;
        const float drawn = std::clamp(y, area.Min.y + half, std::max(area.Min.y + half, area.Max.y - half));
        ImPlot::GetPlotDrawList()->AddLine(ImVec2(area.Min.x, drawn), ImVec2(area.Max.x, drawn),
            ImGui::GetColorU32(style.Colors[ImPlotCol_Line]), style.LineWeight);
    }
    ImPlot::EndItem();
}

json PlotHorizontalLineItem::GetDiagnosticsState() const {
    return {{"label", m_label}, {"color", m_color ? json(IV4toHexRGBA(*m_color)) : json(nullptr)}, {"value", m_value},
        {"yAxis", YAxisNumber()}};
}

void PlotCandlesItem::ReadProps(const json& def) {
    ReadYAxis(def);
    if (def.contains("label") && def["label"].is_string()) m_label = def["label"].get<std::string>();
    if (def.contains("risingColor"))
        if (const auto color = extractColor(def["risingColor"])) m_risingColor = *color;
    if (def.contains("fallingColor"))
        if (const auto color = extractColor(def["fallingColor"])) m_fallingColor = *color;
    if (def.contains("showTooltip") && def["showTooltip"].is_boolean()) m_showTooltip = def["showTooltip"].get<bool>();
    if (def.contains("dataPointsLimit") && def["dataPointsLimit"].is_number_integer()) {
        m_dataPointsLimit = def["dataPointsLimit"].get<int>();
        KeepNewest();
        MeasureWidth();
    }
}

void PlotCandlesItem::Patch(const json& widgetPatchDef, XFrames* view) {
    Widget::Patch(widgetPatchDef, view);
    ReadProps(widgetPatchDef);
}

void PlotCandlesItem::SetRows(const double* rows, const size_t count) {
    // Only the newest dataPointsLimit rows can stay.
    const size_t limit = m_dataPointsLimit > 0 ? static_cast<size_t>(m_dataPointsLimit) : 0;
    const size_t skipped = count > limit ? count - limit : 0;
    m_rows.clear();
    m_rows.reserve(count - skipped);
    for (size_t i = skipped; i < count; ++i) {
        const double* row = rows + 5 * i;
        m_rows.push_back({row[0], row[1], row[2], row[3], row[4]});
    }
    MeasureWidth();
}

void PlotCandlesItem::KeepNewest() {
    const size_t limit = m_dataPointsLimit > 0 ? static_cast<size_t>(m_dataPointsLimit) : 0;
    if (m_rows.size() > limit) m_rows.erase(m_rows.begin(), m_rows.end() - static_cast<std::ptrdiff_t>(limit));
}

void PlotCandlesItem::MeasureWidth() {
    // Half the smallest gap between consecutive times, so candles never overlap; with no gap, one x-axis unit.
    double gap = 0;
    for (size_t i = 1; i < m_rows.size(); ++i) {
        const double step = std::abs(m_rows[i].time - m_rows[i - 1].time);
        if (step > 0 && (gap == 0 || step < gap)) gap = step;
    }
    m_width = (gap > 0 ? gap : 1.0) / 2;
}

void PlotCandlesItem::Draw() {
    m_tooltipText.clear();
    if (m_rows.empty()) return;
    if (!ImPlot::BeginItem(m_label.c_str())) return;
    // The legend shows the rising colour.
    ImPlot::GetCurrentItem()->Color = ImGui::GetColorU32(m_risingColor);
    const double half = m_width / 2;
    // The plot fits its axes to every candle when it fits them: on every frame with axisAutoFit, else on its first.
    if (ImPlot::FitThisFrame())
        for (const Row& row : m_rows) {
            ImPlot::FitPoint(ImPlotPoint(row.time - half, row.low));
            ImPlot::FitPoint(ImPlotPoint(row.time + half, row.high));
        }
    ImDrawList* drawList = ImPlot::GetPlotDrawList();
    for (const Row& row : m_rows) {
        const ImU32 color = ImGui::GetColorU32(row.close < row.open ? m_fallingColor : m_risingColor);
        drawList->AddLine(ImPlot::PlotToPixels(row.time, row.low), ImPlot::PlotToPixels(row.time, row.high), color);
        drawList->AddRectFilled(ImPlot::PlotToPixels(row.time - half, std::max(row.open, row.close)),
            ImPlot::PlotToPixels(row.time + half, std::min(row.open, row.close)), color);
    }
    if (m_showTooltip && ImPlot::IsPlotHovered()) DrawTooltip(drawList);
    ImPlot::EndItem();
}

void PlotCandlesItem::DrawTooltip(ImDrawList* drawList) {
    // The candle nearest the pointer, at any interval: rows need not be evenly spaced, nor sorted.
    const double pointer = ImPlot::GetPlotMousePos().x;
    const Row* nearest = &m_rows.front();
    for (const Row& row : m_rows)
        if (std::abs(row.time - pointer) < std::abs(nearest->time - pointer)) nearest = &row;
    // A band over it, one and a half bodies wide.
    const float left = ImPlot::PlotToPixels(nearest->time - 0.75 * m_width, 0).x;
    const float right = ImPlot::PlotToPixels(nearest->time + 0.75 * m_width, 0).x;
    const float top = ImPlot::GetPlotPos().y;
    drawList->AddRectFilled(ImVec2(left, top), ImVec2(right, top + ImPlot::GetPlotSize().y), IM_COL32(128, 128, 128, 64));

    // Formatted as the axes format values, with no currency sign: a time with its date, to the second, as
    // ImPlot's style writes dates and times; any other value as its axis labels it.
    const ImPlotPlot& plot = *ImPlot::GetCurrentPlot();
    const ImPlotAxis& xAxis = plot.Axes[plot.CurrentX];
    const ImPlotAxis& yAxis = plot.Axes[plot.CurrentY];
    char buffer[64];
    if (xAxis.Scale == ImPlotScale_Time) {
        const ImPlotStyle& style = ImPlot::GetStyle();
        ImPlot::FormatDateTime(ImPlotTime::FromDouble(nearest->time), buffer, static_cast<int>(sizeof buffer),
            ImPlotDateTimeSpec(ImPlotDateFmt_DayMoYr, ImPlotTimeFmt_HrMinS, style.Use24HourClock, style.UseISO8601));
    } else ImPlot::LabelAxisValue(xAxis, nearest->time, buffer, static_cast<int>(sizeof buffer));
    m_tooltipText.push_back(std::string("Time: ") + buffer);
    for (const auto& [name, value] : {std::pair{"Open: ", nearest->open}, std::pair{"High: ", nearest->high},
             std::pair{"Low: ", nearest->low}, std::pair{"Close: ", nearest->close}}) {
        ImPlot::LabelAxisValue(yAxis, value, buffer, static_cast<int>(sizeof buffer));
        m_tooltipText.push_back(name + std::string(buffer));
    }
    // In the theme's text colour.
    if (ImGui::BeginTooltip()) {
        for (const auto& line : m_tooltipText) ImGui::TextUnformatted(line.c_str());
        ImGui::EndTooltip();
    }
}

json PlotCandlesItem::GetDiagnosticsState() const {
    const auto row = [](const Row& r) { return json::array({r.time, r.open, r.high, r.low, r.close}); };
    return {{"label", m_label}, {"risingColor", IV4toHexRGBA(m_risingColor)}, {"fallingColor", IV4toHexRGBA(m_fallingColor)},
        {"showTooltip", m_showTooltip}, {"yAxis", YAxisNumber()}, {"rowsLimit", m_dataPointsLimit}, {"rowCount", m_rows.size()},
        {"firstRow", m_rows.empty() ? json(nullptr) : row(m_rows.front())},
        {"lastRow", m_rows.empty() ? json(nullptr) : row(m_rows.back())}, {"width", m_width},
        {"tooltipText", m_tooltipText.empty() ? json(nullptr) : json(m_tooltipText)}};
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
    if (def.contains("y2AxisLabel") && def["y2AxisLabel"].is_string()) m_y2AxisLabel = def["y2AxisLabel"].get<std::string>();
    if (def.contains("y2AxisScale") && def["y2AxisScale"].is_number_integer()) m_y2AxisScale = def["y2AxisScale"].get<int>();
    if (def.contains("y2AxisDecimalDigits") && def["y2AxisDecimalDigits"].is_number_integer())
        m_y2AxisDecimalDigits = def["y2AxisDecimalDigits"].get<int>();
}

bool Plot::UsesY2() const {
    for (Element* child : ChildElements())
        if (const auto* item = dynamic_cast<PlotItem*>(child); item && item->YAxis() == ImAxis_Y2) return true;
    return false;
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
    // The second y axis, on the right and without grid lines, only while an item uses it.
    if (UsesY2()) {
        ImPlot::SetupAxis(ImAxis_Y2, m_y2AxisLabel.empty() ? nullptr : m_y2AxisLabel.c_str(), ImPlotAxisFlags_AuxDefault | fit);
        ImPlot::SetupAxisScale(ImAxis_Y2, m_y2AxisScale);
        if (m_y2AxisDecimalDigits > 0)
            ImPlot::SetupAxisFormat(ImAxis_Y2, PlotLine::axisValueFormatter, reinterpret_cast<void*>(static_cast<intptr_t>(m_y2AxisDecimalDigits)));
    }
    // In child order, each under its node's ID and against its y axis: a later item is drawn in front of an
    // earlier one.
    for (Element* child : ChildElements()) {
        auto* item = dynamic_cast<PlotItem*>(child);
        if (!item) continue;
        ImPlot::SetAxes(ImAxis_X1, item->YAxis());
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
        {"y2AxisLabel", m_y2AxisLabel}, {"y2AxisScale", m_y2AxisScale}, {"y2AxisDecimalDigits", m_y2AxisDecimalDigits},
        {"y2AxisShown", UsesY2()}, {"itemCount", ChildElements().size()}};
}
