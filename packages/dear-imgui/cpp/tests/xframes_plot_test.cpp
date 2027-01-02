// The composite plot and its items (xframes-core #87, ADR 0019).
#include <array>

#include <implot.h>
#include <implot_internal.h>

#include "xframes_test_support.h"

namespace {
json ChangedLists(json wire) { wire["childLists"] = "changed"; return wire; }

// The position of the first vertex the last frame drew in `colour`, counted across its draw lists in
// order, or none.
std::optional<size_t> FirstDrawnIn(ImU32 colour) {
    size_t index = 0;
    for (const ImDrawList* list : ImGui::GetDrawData()->CmdLists)
        for (const ImDrawVert& vertex : list->VtxBuffer) {
            if (vertex.col == colour) return index;
            ++index;
        }
    return std::nullopt;
}

std::vector<double> Pairs(int from, int count) {
    std::vector<double> xy;
    for (int i = from; i < from + count; ++i) { xy.push_back(i); xy.push_back(i * 10.0); }
    return xy;
}
}

// A composite plot's children are plot items, and only plot items; a plot item is a leaf whose parent
// is always a composite plot. Anything else is refused as an invalid relationship, in a complete
// publication and in one of changed child lists. Items are not in the layout tree.
TEST_F(XFramesTest, CompositePlotOwnsOnlyPlotItems) {
    // An item in a node, at the root, or in another plot kind; an item that owns an item or a node;
    // a plot that owns a text beside an item.
    Reject(Wire({{0, {1}}, {1, {2}}, {2, {}}}, {Create(1), Create(2, "plot-item-line")}), "invalid_relationship");
    Reject(Wire({{0, {1}}, {1, {}}}, {Create(1, "plot-item-line")}), "invalid_relationship");
    Reject(Wire({{0, {1}}, {1, {2}}, {2, {}}}, {Create(1, "plot-line"), Create(2, "plot-item-line")}), "invalid_relationship");
    Reject(Wire({{0, {1}}, {1, {2}}, {2, {3}}, {3, {}}}, {Create(1, "plot"), Create(2, "plot-item-line"), Create(3, "plot-item-line")}),
        "invalid_relationship");
    Reject(Wire({{0, {1}}, {1, {2}}, {2, {3}}, {3, {}}}, {Create(1, "plot"), Create(2, "plot-item-line"), Create(3)}), "invalid_relationship");
    Reject(Wire({{0, {1}}, {1, {2, 3}}, {2, {}}, {3, {}}},
        {Create(1, "plot"), Create(2, "plot-item-line"), Create(3, "unformatted-text", {{"text", "x"}})}), "invalid_relationship");

    Publish({{0, {1}}, {1, {2}}, {2, {3, 4}}, {3, {}}, {4, {}}},
        {Create(1), Create(2, "plot"), Create(3, "plot-item-line"), Create(4, "plot-item-line")});
    const auto state = xf->GetDiagnosticsState();
    EXPECT_EQ(Node(state, 2)["children"], json::array({3, 4}));
    EXPECT_EQ(Node(state, 2)["yogaChildren"], json::array()) << "items are not in the layout tree";
    EXPECT_EQ(Node(state, 3)["yogaParent"], nullptr);
    EXPECT_EQ(Node(state, 4)["yogaParent"], nullptr);

    // Changed lists: an item moved into a node or to the root, a node put in the plot, and a child
    // given to an item.
    Reject(ChangedLists(Wire({{0, {1}}, {1, {2, 4}}, {2, {3}}})), "invalid_relationship");
    Reject(ChangedLists(Wire({{0, {1, 4}}, {2, {3}}})), "invalid_relationship");
    Reject(ChangedLists(Wire({{0, {1}}, {2, {3, 4, 5}}}, {Create(5)})), "invalid_relationship");
    Reject(ChangedLists(Wire({{0, {1}}, {3, {5}}}, {Create(5, "plot-item-line")})), "invalid_relationship");
    Reject(ChangedLists(Wire({{0, {1}}, {3, {5}}}, {Create(5)})), "invalid_relationship");

    // A reorder, a new item and a removed one are applied.
    auto result = xf->ApplyCommit(ChangedLists(Wire({{0, {1}}, {2, {5, 4}}}, {Create(5, "plot-item-line")})).dump());
    ASSERT_EQ(result.status, "applied") << result.ToJson();
    EXPECT_EQ(result.destroyedIds, std::vector<int>{3});
    EXPECT_EQ(Node(xf->GetDiagnosticsState(), 2)["children"], json::array({5, 4}));
    EXPECT_EQ(Node(xf->GetDiagnosticsState(), 2)["yogaChildren"], json::array());
}

// Items are drawn in child order in the plot's one ImPlot plot, so a later item is drawn in front of
// an earlier one, and reordering them changes only which is in front.
TEST_F(XFramesQueueTest, PlotItemsAreDrawnInChildOrder) {
    const ImU32 red = IM_COL32(255, 0, 0, 255), blue = IM_COL32(0, 0, 255, 255);
    Publish({{0, {1}}, {1, {2}}, {2, {3, 4}}, {3, {}}, {4, {}}}, {
        Create(2, "plot", {{"style", {{"width", 300}, {"height", 200}}}}),
        Create(3, "plot-item-line", {{"label", "red"}, {"color", "#ff0000"}}),
        Create(4, "plot-item-line", {{"label", "blue"}, {"color", "#0000ff"}})});
    const auto xy = Pairs(0, 2);
    xf->SetPlotPoints(3, 0, xy.data(), 2);
    xf->SetPlotPoints(4, 0, xy.data(), 2);
    Frame();
    Frame();
    auto first = FirstDrawnIn(red), second = FirstDrawnIn(blue);
    ASSERT_TRUE(first && second) << "both items are drawn in their colours";
    EXPECT_LT(*first, *second) << "the first item is drawn before the second, behind it";

    Publish({{0, {1}}, {1, {2}}, {2, {4, 3}}, {3, {}}, {4, {}}});
    Frame();
    Frame();
    first = FirstDrawnIn(red), second = FirstDrawnIn(blue);
    ASSERT_TRUE(first && second) << "both items are still drawn after a reorder";
    EXPECT_LT(*second, *first) << "reordered, the second item is drawn first";
}

// A line item reports its label, marker, colour, y axis, point limit and points, as it was created and as
// it is patched. Its points arrive through SetPlotPoints and AppendPlotPoints as series 0, its only series,
// and it keeps its newest dataPointsLimit of them, as a line plot's series does (ADR 0018).
TEST_F(XFramesQueueTest, LinePlotItemReportsWhatItWasSent) {
    Publish({{0, {1}}, {1, {2}}, {2, {3, 4}}, {3, {}}, {4, {}}}, {Create(2, "plot"),
        Create(3, "plot-item-line", {{"label", "Trades"}, {"markerStyle", 2}, {"color", "#26c281"}, {"dataPointsLimit", 3}}),
        Create(4, "plot-item-line")});
    const auto state = [this](int id) { return Node(xf->GetDiagnosticsState(), id)["state"]; };
    const auto expected = [](const char* label, int marker, json color, int limit, int count, json firstX, json lastX, int yAxis = 1) {
        return json{{"label", label}, {"markerStyle", marker}, {"color", color}, {"yAxis", yAxis}, {"pointsLimit", limit},
            {"pointCount", count}, {"firstX", firstX}, {"lastX", lastX}};
    };
    EXPECT_EQ(state(3), expected("Trades", 2, "#26c281ff", 3, 0, nullptr, nullptr));
    EXPECT_EQ(state(4), expected("", -1, nullptr, 6000, 0, nullptr, nullptr)) << "an item given nothing";

    auto xy = Pairs(0, 2);
    xf->SetPlotPoints(3, 0, xy.data(), 2);
    EXPECT_EQ(state(3), expected("Trades", 2, "#26c281ff", 3, 2, 0, 1));
    xy = Pairs(2, 2);
    xf->AppendPlotPoints(3, 0, xy.data(), 2);
    EXPECT_EQ(state(3), expected("Trades", 2, "#26c281ff", 3, 3, 1, 3)) << "passing the limit drops the oldest";
    xf->AppendPlotPoints(3, 0, nullptr, 0);
    EXPECT_EQ(state(3), expected("Trades", 2, "#26c281ff", 3, 3, 1, 3)) << "appending nothing changes nothing";

    // A patch: a new label, no marker, the automatic colour, the second y axis and a lower limit, which
    // keeps the newest.
    Publish({{0, {1}}, {1, {2}}, {2, {3, 4}}, {3, {}}, {4, {}}},
        {Patch(3, {{"label", "Price"}, {"markerStyle", -1}, {"color", nullptr}, {"yAxis", 2}, {"dataPointsLimit", 2}})});
    EXPECT_EQ(state(3), expected("Price", -1, nullptr, 2, 2, 2, 3, 2));
    Publish({{0, {1}}, {1, {2}}, {2, {3, 4}}, {3, {}}, {4, {}}}, {Patch(3, {{"color", json::array({"#ff0000", 0.5})}})});
    EXPECT_EQ(state(3), expected("Price", -1, "#ff000080", 2, 2, 2, 3, 2)) << "a colour with its alpha";
    xf->SetPlotPoints(3, 0, nullptr, 0);
    EXPECT_EQ(state(3), expected("Price", -1, "#ff000080", 2, 0, nullptr, nullptr, 2)) << "setting nothing clears it";

    // An item has series 0 only; the plot takes no points, nor does a plot kind the entry points do not take.
    xy = Pairs(0, 1);
    EXPECT_THROW(xf->SetPlotPoints(3, 1, xy.data(), 1), std::invalid_argument);
    EXPECT_THROW(xf->AppendPlotPoints(3, -1, xy.data(), 1), std::invalid_argument);
    EXPECT_THROW(xf->AppendPlotPoints(3, 0, nullptr, 1), std::invalid_argument);
    EXPECT_THROW(xf->SetPlotPoints(2, 0, xy.data(), 1), std::invalid_argument);
    EXPECT_EQ(state(3)["pointCount"], 0);
    Frame();
}

// The composite plot reports its typed axes and its options, as it was created and as it is patched: the
// second y axis's label, scale and decimal places among them, and whether an item uses that axis.
TEST_F(XFramesQueueTest, CompositePlotReportsItsAxesAndOptions) {
    const auto state = [this] { return Node(xf->GetDiagnosticsState(), 2)["state"]; };
    const auto expected = [](const char* x, const char* y, bool fit, bool legend, int location, int xScale, int yScale,
                             int xDigits, int yDigits, bool crosshair, const char* y2 = "", int y2Scale = 0, int y2Digits = 0) {
        return json{{"xAxisLabel", x}, {"yAxisLabel", y}, {"axisAutoFit", fit}, {"showLegend", legend},
            {"legendLocation", location}, {"xAxisScale", xScale}, {"yAxisScale", yScale},
            {"xAxisDecimalDigits", xDigits}, {"yAxisDecimalDigits", yDigits}, {"crosshair", crosshair},
            {"y2AxisLabel", y2}, {"y2AxisScale", y2Scale}, {"y2AxisDecimalDigits", y2Digits}, {"y2AxisShown", false},
            {"itemCount", 0}};
    };
    Publish({{0, {1}}, {1, {2}}, {2, {}}}, {Create(2, "plot")});
    EXPECT_EQ(state(), expected("", "", false, false, 5, 0, 0, 0, 0, false)) << "a plot given nothing";
    Publish({{0, {1}}, {1, {}}});
    const json props = {{"xAxisLabel", "Time"}, {"yAxisLabel", "Price"}, {"axisAutoFit", true}, {"showLegend", true},
        {"legendLocation", 9}, {"xAxisScale", 1}, {"yAxisScale", 2}, {"xAxisDecimalDigits", 0}, {"yAxisDecimalDigits", 2},
        {"crosshair", true}, {"y2AxisLabel", "BTC"}, {"y2AxisScale", 2}, {"y2AxisDecimalDigits", 3}};
    Publish({{0, {1}}, {1, {2}}, {2, {}}}, {Create(2, "plot", props)});
    EXPECT_EQ(state(), expected("Time", "Price", true, true, 9, 1, 2, 0, 2, true, "BTC", 2, 3));
    Publish({{0, {1}}, {1, {2}}, {2, {}}}, {Patch(2, {{"xAxisLabel", ""}, {"axisAutoFit", false}, {"showLegend", false},
        {"legendLocation", 5}, {"xAxisScale", 0}, {"yAxisScale", 3}, {"xAxisDecimalDigits", 4}, {"yAxisDecimalDigits", 0},
        {"crosshair", false}, {"y2AxisLabel", ""}, {"y2AxisScale", 0}, {"y2AxisDecimalDigits", 1}})});
    EXPECT_EQ(state(), expected("", "Price", false, false, 5, 0, 3, 4, 0, false, "", 0, 1));
    for (const json& refused : {json{{"y2AxisScale", 5}}, json{{"y2AxisDecimalDigits", 10}}, json{{"y2AxisLabel", 1}}})
        Reject(Wire({{0, {1}}, {1, {2}}, {2, {}}}, {Patch(2, refused)}), "invalid_props");
    Frame();
}

// With its crosshair on, the plot hides the pointer over its plot area and draws crosshairs there;
// without it the pointer stays.
TEST_F(XFramesQueueTest, CompositePlotDrawsACrosshairOnlyWhenAskedTo) {
    for (const bool crosshair : {true, false}) {
        SCOPED_TRACE(crosshair ? "with a crosshair" : "without one");
        Publish({{0, {1}}, {1, {2}}, {2, {}}},
            {Create(2, "plot", {{"crosshair", crosshair}, {"style", {{"width", 300}, {"height", 200}}}})});
        const auto* root = ElementAt(1)->m_layoutNode->m_node;
        const auto* plot = ElementAt(2)->m_layoutNode->m_node;
        // A pointer event alone renders no frame.
        const auto frames = [this](int count) {
            for (int i = 0; i < count; ++i) { xf->m_frameScheduler.Invalidate(xframes::FrameReason::Imperative); Frame(); }
        };
        frames(1);
        auto& io = ImGui::GetIO();
        io.AddMousePosEvent(YGNodeLayoutGetLeft(root) + YGNodeLayoutGetLeft(plot) + YGNodeLayoutGetWidth(plot) / 2,
            YGNodeLayoutGetTop(root) + YGNodeLayoutGetTop(plot) + YGNodeLayoutGetHeight(plot) / 2);
        frames(3);
        EXPECT_EQ(ImGui::GetMouseCursor() == ImGuiMouseCursor_None, crosshair);
        io.AddMousePosEvent(-FLT_MAX, -FLT_MAX);
        frames(1);
        Publish({{0, {1}}, {1, {}}});
    }
}

// The candles item (xframes-core #51, ADR 0019).
namespace {
using CandleRows = std::vector<std::array<double, 5>>;

// Rows of time, open, high, low and close, flattened as SetCandles takes them.
std::vector<double> Flat(const CandleRows& rows) {
    std::vector<double> flat;
    for (const auto& row : rows) flat.insert(flat.end(), row.begin(), row.end());
    return flat;
}

// The one plot ImPlot knows of, in a test that draws one, or null.
const ImPlotPlot* OnlyPlot() {
    auto& plots = ImPlot::GetCurrentContext()->Plots;
    return plots.GetBufSize() == 1 ? plots.GetByIndex(0) : nullptr;
}
}

// A candles item reports its label, colours, tooltip switch, limit and rows, as it was created and as it
// is patched. Its rows arrive through SetCandles, set whole, never as widget operations; no rows clears
// them. It keeps its newest dataPointsLimit rows, and a patched limit keeps the newest (#72). An unknown
// node, a node that is not a candles item, a null pointer with rows and a quarantined surface are refused
// before anything changes.
TEST_F(XFramesQueueTest, CandlesItemReportsWhatItWasSent) {
    Publish({{0, {1}}, {1, {2}}, {2, {3, 4, 5}}, {3, {}}, {4, {}}, {5, {}}}, {Create(2, "plot"),
        Create(3, "plot-item-candles", {{"label", "BTC/USD"}, {"risingColor", "#26c281"}, {"fallingColor", "rgb(240, 80, 80)"},
            {"showTooltip", false}, {"dataPointsLimit", 3}}),
        Create(4, "plot-item-candles"), Create(5, "plot-item-line")});
    const auto state = [this](int id) { return Node(xf->GetDiagnosticsState(), id)["state"]; };
    const auto props = [&](int id) {
        const auto s = state(id);
        return json{{"label", s.at("label")}, {"risingColor", s.at("risingColor")}, {"fallingColor", s.at("fallingColor")},
            {"showTooltip", s.at("showTooltip")}, {"yAxis", s.at("yAxis")}, {"rowsLimit", s.at("rowsLimit")}};
    };
    const auto rows = [&](int id) {
        const auto s = state(id);
        return json{{"rowCount", s.at("rowCount")}, {"firstRow", s.at("firstRow")}, {"lastRow", s.at("lastRow")}};
    };
    const auto expectedRows = [](int count, json first, json last) { return json{{"rowCount", count}, {"firstRow", first}, {"lastRow", last}}; };
    const auto row = [](int i) { return std::array<double, 5>{i * 5.0, 10.0 + i, 12.0 + i, 9.0 + i, 11.5 + i}; };
    const auto reported = [&](int i) { const auto r = row(i); return json(std::vector<double>(r.begin(), r.end())); };

    EXPECT_EQ(props(3), (json{{"label", "BTC/USD"}, {"risingColor", "#26c281ff"}, {"fallingColor", "#f05050ff"},
        {"showTooltip", false}, {"yAxis", 1}, {"rowsLimit", 3}}));
    EXPECT_EQ(props(4), (json{{"label", ""}, {"risingColor", "#00ff70ff"}, {"fallingColor", "#da0d4fff"},
        {"showTooltip", true}, {"yAxis", 1}, {"rowsLimit", 6000}})) << "an item given nothing";
    EXPECT_EQ(rows(3), expectedRows(0, nullptr, nullptr));

    auto flat = Flat({row(0), row(1)});
    xf->SetCandles(3, flat.data(), 2);
    EXPECT_EQ(rows(3), expectedRows(2, reported(0), reported(1)));
    flat = Flat({row(0), row(1), row(2), row(3), row(4)});
    xf->SetCandles(3, flat.data(), 5);
    EXPECT_EQ(rows(3), expectedRows(3, reported(2), reported(4))) << "rows set whole keep the newest under the limit";

    // A patch: a new label, colours with their alpha, the tooltip on, the second y axis and a lower limit,
    // which keeps the newest.
    Publish({{0, {1}}, {1, {2}}, {2, {3, 4, 5}}, {3, {}}, {4, {}}, {5, {}}}, {Patch(3, {{"label", "Price"},
        {"risingColor", json::array({"#0000ff", 0.5})}, {"fallingColor", "red"}, {"showTooltip", true}, {"yAxis", 2},
        {"dataPointsLimit", 2}})});
    EXPECT_EQ(props(3), (json{{"label", "Price"}, {"risingColor", "#0000ff80"}, {"fallingColor", "#ff0000ff"},
        {"showTooltip", true}, {"yAxis", 2}, {"rowsLimit", 2}}));
    EXPECT_EQ(rows(3), expectedRows(2, reported(3), reported(4)));
    Publish({{0, {1}}, {1, {2}}, {2, {3, 4, 5}}, {3, {}}, {4, {}}, {5, {}}}, {Patch(3, {{"dataPointsLimit", 5}})});
    EXPECT_EQ(rows(3), expectedRows(2, reported(3), reported(4))) << "a higher limit brings back nothing";
    EXPECT_EQ(props(3)["rowsLimit"], 5);
    Frame();

    // Refused, changing nothing: an unknown node, the plot, a line item, a node, and null rows with a count.
    const auto one = Flat({row(9)});
    EXPECT_THROW(xf->SetCandles(99, one.data(), 1), std::invalid_argument);
    EXPECT_THROW(xf->SetCandles(2, one.data(), 1), std::invalid_argument);
    EXPECT_THROW(xf->SetCandles(5, one.data(), 1), std::invalid_argument);
    EXPECT_THROW(xf->SetCandles(1, one.data(), 1), std::invalid_argument);
    EXPECT_THROW(xf->SetCandles(3, nullptr, 1), std::invalid_argument);
    EXPECT_EQ(rows(3), expectedRows(2, reported(3), reported(4)));
    EXPECT_EQ(state(5)["pointCount"], 0);

    // No rows clears them; a null pointer is allowed with none.
    xf->SetCandles(3, nullptr, 0);
    EXPECT_EQ(rows(3), expectedRows(0, nullptr, nullptr));
    Frame();

    // A quarantined surface refuses rows.
    OnButtonCreate([] { throw std::runtime_error("injected constructor failure"); });
    const auto failed = xf->ApplyCommit(Wire({{0, {1}}, {1, {2, 6}}, {2, {3, 4, 5}}, {3, {}}, {4, {}}, {5, {}}, {6, {}}},
        {Create(6, "di-button", {{"label", "fail"}})}).dump());
    ASSERT_EQ(xf->GetCommitState()["surfaceStatus"], "quarantined") << failed.status;
    EXPECT_THROW(xf->SetCandles(3, one.data(), 1), std::invalid_argument);
}

// The candle width comes from the smallest gap between consecutive times, whatever the interval and
// with intervals missing: each body is half that gap wide, so candles never overlap. With fewer than two
// times, or none apart, the gap is one x-axis unit. Rows the limit drops no longer count.
TEST_F(XFramesQueueTest, CandleWidthComesFromTheSmallestGap) {
    Publish({{0, {1}}, {1, {2}}, {2, {3}}, {3, {}}}, {Create(2, "plot"), Create(3, "plot-item-candles", {{"dataPointsLimit", 3}})});
    const auto width = [&](const std::vector<double>& times) {
        CandleRows rows;
        for (double time : times) rows.push_back({time, 1, 2, 0.5, 1.5});
        const auto flat = Flat(rows);
        xf->SetCandles(3, flat.data(), rows.size());
        return Node(xf->GetDiagnosticsState(), 3)["state"].at("width").get<double>();
    };
    EXPECT_EQ(width({100, 160, 175}), 7.5) << "a gap of 15 between the second and third";
    EXPECT_EQ(width({0, 60, 120}), 30) << "one-minute candles";
    EXPECT_EQ(width({0, 5, 10}), 2.5) << "five-second candles";
    EXPECT_EQ(width({0, 0.25, 10}), 0.125) << "a gap below one unit";
    EXPECT_EQ(width({10}), 0.5) << "one candle";
    EXPECT_EQ(width({}), 0.5) << "none";
    EXPECT_EQ(width({10, 10, 30}), 10) << "equal times are no gap";
    EXPECT_EQ(width({0, 1, 21, 41}), 10) << "the limit drops the row at 0, and its gap of 1";
    Frame();
}

// The tooltip finds the candle nearest the pointer, at any interval, and shows its time, open, high,
// low and close, formatted as the axes format values (here UTC times and two decimal places), with no
// currency sign. Switched off, or with the pointer off the plot, it shows nothing.
TEST_F(XFramesQueueTest, CandleTooltipShowsTheCandleNearestThePointer) {
    const double t0 = 1767225600;  // 2026-01-01 00:00:00 UTC
    Publish({{0, {1}}, {1, {2}}, {2, {3}}, {3, {}}}, {Create(2, "plot", {{"axisAutoFit", true}, {"xAxisScale", 1},
        {"yAxisDecimalDigits", 2}, {"style", {{"width", 600}, {"height", 400}}}}), Create(3, "plot-item-candles")});
    // Five-second candles, with those at 15, 20 and 25 missing.
    const auto flat = Flat({{t0, 10.5, 12, 9.25, 11}, {t0 + 5, 11, 13.75, 10, 12.5}, {t0 + 10, 12.5, 12.5, 8, 8.5},
        {t0 + 30, 8.5, 9, 7, 7.25}});
    xf->SetCandles(3, flat.data(), 4);
    const auto frames = [this](int count) {
        for (int i = 0; i < count; ++i) { xf->m_frameScheduler.Invalidate(xframes::FrameReason::Imperative); Frame(); }
    };
    frames(2);
    auto& io = ImGui::GetIO();
    const auto tooltipAt = [&](double time) {
        const ImPlotPlot* plot = OnlyPlot();
        if (!plot) { ADD_FAILURE() << "the plot is drawn"; return json("no plot"); }
        const ImPlotRange& range = plot->Axes[ImAxis_X1].Range;
        const float x = plot->PlotRect.Min.x + static_cast<float>((time - range.Min) / range.Size()) * plot->PlotRect.GetWidth();
        io.AddMousePosEvent(x, plot->PlotRect.GetCenter().y);
        frames(3);
        return Node(xf->GetDiagnosticsState(), 3)["state"].at("tooltipText");
    };
    EXPECT_EQ(tooltipAt(t0 + 7), json::array({"Time: 1/1/26 12:00:05am", "Open: 11.00", "High: 13.75", "Low: 10.00", "Close: 12.50"}))
        << "nearer 5 than 10";
    EXPECT_EQ(tooltipAt(t0 + 21), json::array({"Time: 1/1/26 12:00:30am", "Open: 8.50", "High: 9.00", "Low: 7.00", "Close: 7.25"}))
        << "across the missing candles, nearer 30 than 10";
    EXPECT_EQ(tooltipAt(t0 + 0.5).at(0), "Time: 1/1/26 12:00:00am");
    EXPECT_EQ(tooltipAt(t0 + 9).at(0), "Time: 1/1/26 12:00:10am");

    Publish({{0, {1}}, {1, {2}}, {2, {3}}, {3, {}}}, {Patch(3, {{"showTooltip", false}})});
    EXPECT_EQ(tooltipAt(t0 + 7), nullptr) << "switched off";
    Publish({{0, {1}}, {1, {2}}, {2, {3}}, {3, {}}}, {Patch(3, {{"showTooltip", true}})});
    EXPECT_NE(tooltipAt(t0 + 7), nullptr);
    io.AddMousePosEvent(-FLT_MAX, -FLT_MAX);
    frames(2);
    EXPECT_EQ(Node(xf->GetDiagnosticsState(), 3)["state"].at("tooltipText"), nullptr) << "the pointer off the plot";
}

// With axisAutoFit the plot fits its axes to the candles on every frame, so they follow new rows: each
// candle's lows, highs and body are inside them.
TEST_F(XFramesQueueTest, CandlesAreFittedOnEveryFrameWithAxisAutoFit) {
    Publish({{0, {1}}, {1, {2}}, {2, {3}}, {3, {}}}, {Create(2, "plot", {{"axisAutoFit", true}}), Create(3, "plot-item-candles")});
    auto flat = Flat({{100, 12, 20, 10, 15}, {110, 15, 16, 11, 12}});
    xf->SetCandles(3, flat.data(), 2);
    Frame();
    Frame();
    const ImPlotPlot* plot = OnlyPlot();
    ASSERT_NE(plot, nullptr);
    auto x = plot->Axes[ImAxis_X1].Range, y = plot->Axes[ImAxis_Y1].Range;
    EXPECT_TRUE(x.Min <= 97.5 && x.Max >= 112.5) << x.Min << ", " << x.Max;
    EXPECT_TRUE(y.Min <= 10 && y.Max >= 20) << y.Min << ", " << y.Max;
    flat = Flat({{1000, 52, 60, 50, 55}, {1010, 55, 56, 51, 52}});
    xf->SetCandles(3, flat.data(), 2);
    Frame();
    Frame();
    x = plot->Axes[ImAxis_X1].Range, y = plot->Axes[ImAxis_Y1].Range;
    EXPECT_TRUE(x.Min <= 997.5 && x.Max >= 1012.5 && x.Min > 112.5) << x.Min << ", " << x.Max;
    EXPECT_TRUE(y.Min <= 50 && y.Max >= 60 && y.Min > 20) << y.Min << ", " << y.Max;
}

// Without axisAutoFit the plot fits its axes to the candles on its first frame only, and then leaves them
// where the user pans and zooms them.
TEST_F(XFramesQueueTest, CandlesAreFittedOnlyOnThePlotsFirstFrameWithoutAxisAutoFit) {
    Publish({{0, {1}}, {1, {2}}, {2, {3}}, {3, {}}}, {Create(2, "plot", {{"axisAutoFit", false}}), Create(3, "plot-item-candles")});
    auto flat = Flat({{100, 12, 20, 10, 15}, {110, 15, 16, 11, 12}});
    xf->SetCandles(3, flat.data(), 2);
    Frame();
    Frame();
    const ImPlotPlot* plot = OnlyPlot();
    ASSERT_NE(plot, nullptr);
    const auto x = plot->Axes[ImAxis_X1].Range, y = plot->Axes[ImAxis_Y1].Range;
    EXPECT_TRUE(x.Min <= 97.5 && x.Max >= 112.5) << x.Min << ", " << x.Max;
    EXPECT_TRUE(y.Min <= 10 && y.Max >= 20) << y.Min << ", " << y.Max;
    flat = Flat({{1000, 52, 60, 50, 55}, {1010, 55, 56, 51, 52}});
    xf->SetCandles(3, flat.data(), 2);
    Frame();
    Frame();
    EXPECT_EQ(plot->Axes[ImAxis_X1].Range.Min, x.Min);
    EXPECT_EQ(plot->Axes[ImAxis_X1].Range.Max, x.Max);
    EXPECT_EQ(plot->Axes[ImAxis_Y1].Range.Max, y.Max);
}

// The bars item, the horizontal line item and the second y axis (xframes-core #88, ADR 0019).
namespace {
// The extent, in pixels, of what the last frame drew in `colour`: across the x axis, or down the y axis
// with `vertical`; none when nothing was.
std::optional<std::pair<float, float>> DrawnSpan(ImU32 colour, bool vertical = false) {
    std::optional<std::pair<float, float>> span;
    for (const ImDrawList* list : ImGui::GetDrawData()->CmdLists)
        for (const ImDrawVert& vertex : list->VtxBuffer) {
            if (vertex.col != colour) continue;
            const float at = vertical ? vertex.pos.y : vertex.pos.x;
            span = span ? std::pair{std::min(span->first, at), std::max(span->second, at)} : std::pair{at, at};
        }
    return span;
}
}

// A bars item reports its label, colour, width, y axis, point limit and points, as it was created and as
// it is patched. Its points arrive through SetPlotPoints and AppendPlotPoints as series 0, its only series,
// and it keeps its newest dataPointsLimit of them, as a line item does. A width that is not a positive
// number, and a y axis other than the first or the second, are refused.
TEST_F(XFramesQueueTest, BarsItemReportsWhatItWasSent) {
    const Edges edges = {{0, {1}}, {1, {2}}, {2, {3, 4}}, {3, {}}, {4, {}}};
    Publish(edges, {Create(2, "plot"),
        Create(3, "plot-item-bars", {{"label", "Volume"}, {"color", "#26c281"}, {"barWidth", 2.5}, {"yAxis", 2}, {"dataPointsLimit", 3}}),
        Create(4, "plot-item-bars")});
    const auto state = [this](int id) { return Node(xf->GetDiagnosticsState(), id)["state"]; };
    const auto expected = [](const char* label, json color, double width, int yAxis, int limit, int count, json firstX, json lastX) {
        return json{{"label", label}, {"color", color}, {"barWidth", width}, {"yAxis", yAxis}, {"pointsLimit", limit},
            {"pointCount", count}, {"firstX", firstX}, {"lastX", lastX}};
    };
    EXPECT_EQ(state(3), expected("Volume", "#26c281ff", 2.5, 2, 3, 0, nullptr, nullptr));
    EXPECT_EQ(state(4), expected("", nullptr, 0.67, 1, 6000, 0, nullptr, nullptr)) << "an item given nothing";

    auto xy = Pairs(0, 2);
    xf->SetPlotPoints(3, 0, xy.data(), 2);
    EXPECT_EQ(state(3), expected("Volume", "#26c281ff", 2.5, 2, 3, 2, 0, 1));
    xy = Pairs(2, 2);
    xf->AppendPlotPoints(3, 0, xy.data(), 2);
    EXPECT_EQ(state(3), expected("Volume", "#26c281ff", 2.5, 2, 3, 3, 1, 3)) << "passing the limit drops the oldest";

    // A patch: a new label, the automatic colour, a wider bar, the first y axis and a lower limit, which
    // keeps the newest.
    Publish(edges, {Patch(3, {{"label", "Size"}, {"color", nullptr}, {"barWidth", 60}, {"yAxis", 1}, {"dataPointsLimit", 2}})});
    EXPECT_EQ(state(3), expected("Size", nullptr, 60, 1, 2, 2, 2, 3));
    xf->SetPlotPoints(3, 0, nullptr, 0);
    EXPECT_EQ(state(3), expected("Size", nullptr, 60, 1, 2, 0, nullptr, nullptr)) << "setting nothing clears it";

    // An item has series 0 only.
    xy = Pairs(0, 1);
    EXPECT_THROW(xf->SetPlotPoints(3, 1, xy.data(), 1), std::invalid_argument);
    EXPECT_THROW(xf->AppendPlotPoints(3, -1, xy.data(), 1), std::invalid_argument);
    EXPECT_THROW(xf->AppendPlotPoints(3, 0, nullptr, 1), std::invalid_argument);
    EXPECT_EQ(state(3)["pointCount"], 0);

    for (const json& refused : {json{{"barWidth", 0}}, json{{"barWidth", -1.5}}, json{{"barWidth", "wide"}}, json{{"barWidth", nullptr}},
             json{{"yAxis", 0}}, json{{"yAxis", 3}}, json{{"yAxis", 1.5}}})
        Reject(Wire(edges, {Patch(3, refused)}), "invalid_props");
    Frame();
}

// A bar is as wide as its width in x-axis units, centred on its x, so bars show on a time axis, where a
// unit is a second: bars at five-second intervals, 4 wide, span 4 seconds each, and 1 wide span one.
TEST_F(XFramesQueueTest, BarWidthIsInXAxisUnitsOnATimeAxis) {
    const double t0 = 1767225600;  // 2026-01-01 00:00:00 UTC
    const ImU32 teal = IM_COL32(38, 194, 129, 255);
    const Edges edges = {{0, {1}}, {1, {2}}, {2, {3}}, {3, {}}};
    Publish(edges, {Create(2, "plot", {{"axisAutoFit", true}, {"xAxisScale", 1}, {"style", {{"width", 600}, {"height", 400}}}}),
        Create(3, "plot-item-bars", {{"color", "#26c281"}})});
    const std::vector<double> xy = {t0, 10, t0 + 5, 30, t0 + 10, 20};
    xf->SetPlotPoints(3, 0, xy.data(), 3);
    const auto frames = [this](int count) {
        for (int i = 0; i < count; ++i) { xf->m_frameScheduler.Invalidate(xframes::FrameReason::Imperative); Frame(); }
    };
    for (const double width : {4.0, 1.0}) {
        SCOPED_TRACE(width);
        Publish(edges, {Patch(3, {{"barWidth", width}})});
        frames(2);
        const ImPlotPlot* plot = OnlyPlot();
        ASSERT_NE(plot, nullptr);
        const ImPlotAxis& x = plot->Axes[ImAxis_X1];
        ASSERT_EQ(x.Scale, ImPlotScale_Time);
        const auto span = DrawnSpan(teal);
        ASSERT_TRUE(span) << "the bars are drawn in their colour";
        EXPECT_NEAR(span->first, x.PlotToPixels(t0 - width / 2), 1) << "the first bar's left edge";
        EXPECT_NEAR(span->second, x.PlotToPixels(t0 + 10 + width / 2), 1) << "the last bar's right edge";
        EXPECT_GT(x.PlotToPixels(t0 + width / 2) - x.PlotToPixels(t0 - width / 2), 10) << "a bar is wide enough to see";
    }
}

// The plot shows its second y axis only while an item uses it, with that axis's label, scale and
// decimal places, and draws each item against the y axis it names, fitted to it: volume bars in the
// thousands on the second, a price line near 100 on the first, and a horizontal line at 500 on the
// second, drawn where the second axis places 500.
TEST_F(XFramesQueueTest, SecondYAxisIsShownOnlyWhenAnItemUsesIt) {
    const ImU32 red = IM_COL32(255, 0, 0, 255);
    const Edges edges = {{0, {1}}, {1, {2}}, {2, {3, 4, 5}}, {3, {}}, {4, {}}, {5, {}}};
    Publish(edges, {Create(2, "plot", {{"axisAutoFit", true}, {"y2AxisLabel", "BTC"}, {"y2AxisDecimalDigits", 2},
                                       {"style", {{"width", 600}, {"height", 400}}}}),
        Create(3, "plot-item-bars", {{"barWidth", 0.5}}), Create(4, "plot-item-line"),
        Create(5, "plot-item-horizontal-line", {{"value", 500}, {"color", "#ff0000"}})});
    const std::vector<double> volume = {0, 1000, 1, 2000, 2, 1500}, price = {0, 100, 1, 104, 2, 102};
    xf->SetPlotPoints(3, 0, volume.data(), 3);
    xf->SetPlotPoints(4, 0, price.data(), 3);
    const auto frames = [this](int count) {
        for (int i = 0; i < count; ++i) { xf->m_frameScheduler.Invalidate(xframes::FrameReason::Imperative); Frame(); }
    };
    const auto shown = [this] { return Node(xf->GetDiagnosticsState(), 2)["state"].at("y2AxisShown"); };
    frames(2);
    const ImPlotPlot* plot = OnlyPlot();
    ASSERT_NE(plot, nullptr);
    EXPECT_FALSE(plot->Axes[ImAxis_Y2].Enabled) << "no item uses the second y axis";
    EXPECT_EQ(shown(), false);
    EXPECT_GE(plot->Axes[ImAxis_Y1].Range.Max, 2000) << "every item is on the first";

    Publish(edges, {Patch(3, {{"yAxis", 2}}), Patch(5, {{"yAxis", 2}})});
    frames(2);
    const ImPlotAxis& y1 = plot->Axes[ImAxis_Y1];
    const ImPlotAxis& y2 = plot->Axes[ImAxis_Y2];
    EXPECT_TRUE(y2.Enabled) << "the bars and the horizontal line use the second y axis";
    EXPECT_EQ(shown(), true);
    EXPECT_TRUE(y2.HasLabel() && std::string(plot->GetAxisLabel(y2)) == "BTC") << "with its label";
    EXPECT_TRUE(y1.Range.Min <= 100 && y1.Range.Max >= 104 && y1.Range.Max < 200) << "the price alone is on the first: "
        << y1.Range.Min << ", " << y1.Range.Max;
    EXPECT_TRUE(y2.Range.Min <= 0 && y2.Range.Max >= 2000) << "the volume is on the second: " << y2.Range.Min << ", " << y2.Range.Max;
    const auto line = DrawnSpan(red, true);
    ASSERT_TRUE(line) << "the horizontal line is drawn in its colour";
    EXPECT_NEAR((line->first + line->second) / 2, y2.PlotToPixels(500), 2) << "at 500 on the second y axis";

    Publish(edges, {Patch(2, {{"y2AxisScale", 2}})});
    frames(2);
    EXPECT_EQ(plot->Axes[ImAxis_Y2].Scale, ImPlotScale_Log10) << "with its scale";

    Publish(edges, {Patch(3, {{"yAxis", 1}}), Patch(5, {{"yAxis", 1}})});
    frames(2);
    EXPECT_FALSE(plot->Axes[ImAxis_Y2].Enabled) << "no item uses it any more";
    EXPECT_EQ(shown(), false);
}

// A horizontal line is drawn across the plot at its value, on its y axis, in its colour, and moves when
// its value is patched; the plot fits its y axis to the value. At 150, above every point, the axis is
// fitted to the line itself, which puts it on the edge of the plot area, where ImPlot's infinite line
// would be culled: it is still drawn.
TEST_F(XFramesQueueTest, HorizontalLineIsDrawnAtItsValue) {
    const ImU32 red = IM_COL32(255, 0, 0, 255);
    const Edges edges = {{0, {1}}, {1, {2}}, {2, {3, 4}}, {3, {}}, {4, {}}};
    Publish(edges, {Create(2, "plot", {{"axisAutoFit", true}, {"style", {{"width", 600}, {"height", 400}}}}),
        Create(3, "plot-item-line"), Create(4, "plot-item-horizontal-line", {{"value", 103}, {"color", "#ff0000"}})});
    const std::vector<double> price = {0, 100, 1, 104, 2, 102};
    xf->SetPlotPoints(3, 0, price.data(), 3);
    const auto frames = [this](int count) {
        for (int i = 0; i < count; ++i) { xf->m_frameScheduler.Invalidate(xframes::FrameReason::Imperative); Frame(); }
    };
    for (const double value : {103.0, 101.5, 150.0}) {
        SCOPED_TRACE(value);
        Publish(edges, {Patch(4, {{"value", value}})});
        frames(2);
        const ImPlotPlot* plot = OnlyPlot();
        ASSERT_NE(plot, nullptr);
        const ImPlotAxis& y = plot->Axes[ImAxis_Y1];
        EXPECT_TRUE(y.Range.Min <= std::min(100.0, value) && y.Range.Max >= std::max(104.0, value)) << y.Range.Min << ", " << y.Range.Max;
        const auto down = DrawnSpan(red, true), across = DrawnSpan(red);
        ASSERT_TRUE(down && across) << "the line is drawn in its colour";
        // Its stroke, on a pixel's centre and with its anti-aliased edges, is centred on the value's pixel.
        EXPECT_NEAR((down->first + down->second) / 2, y.PlotToPixels(value), 1.5);
        EXPECT_LE(down->second - down->first, 4) << "a thin line";
        EXPECT_NEAR(across->first, plot->PlotRect.Min.x, 2) << "across the plot";
        EXPECT_NEAR(across->second, plot->PlotRect.Max.x, 2);
    }
}

// A horizontal line item reports its label, colour, value and y axis, as it was created and as it is
// patched. It takes no points, and a value that is not a number is refused.
TEST_F(XFramesQueueTest, HorizontalLineItemReportsWhatItWasSent) {
    const Edges edges = {{0, {1}}, {1, {2}}, {2, {3, 4}}, {3, {}}, {4, {}}};
    Publish(edges, {Create(2, "plot"),
        Create(3, "plot-item-horizontal-line", {{"label", "Last"}, {"color", "#ffcc00"}, {"value", 101.25}, {"yAxis", 2}}),
        Create(4, "plot-item-horizontal-line")});
    const auto state = [this](int id) { return Node(xf->GetDiagnosticsState(), id)["state"]; };
    const auto expected = [](const char* label, json color, double value, int yAxis) {
        return json{{"label", label}, {"color", color}, {"value", value}, {"yAxis", yAxis}};
    };
    EXPECT_EQ(state(3), expected("Last", "#ffcc00ff", 101.25, 2));
    EXPECT_EQ(state(4), expected("", nullptr, 0, 1)) << "an item given nothing";
    Publish(edges, {Patch(3, {{"label", "Price"}, {"color", nullptr}, {"value", -3}, {"yAxis", 1}})});
    EXPECT_EQ(state(3), expected("Price", nullptr, -3, 1));
    Publish(edges, {Patch(3, {{"color", json::array({"#0000ff", 0.5})}, {"value", 99.5}})});
    EXPECT_EQ(state(3), expected("Price", "#0000ff80", 99.5, 1)) << "a patched value and a colour with its alpha";

    const auto xy = Pairs(0, 1);
    EXPECT_THROW(xf->SetPlotPoints(3, 0, xy.data(), 1), std::invalid_argument) << "a horizontal line takes no points";
    for (const json& refused : {json{{"value", "high"}}, json{{"value", nullptr}}, json{{"yAxis", 3}}})
        Reject(Wire(edges, {Patch(3, refused)}), "invalid_props");
    EXPECT_EQ(state(3), expected("Price", "#0000ff80", 99.5, 1));
    Frame();
}
