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

// A line item reports its label, marker, colour, point limit and points, as it was created and as it
// is patched. Its points arrive through SetPlotPoints and AppendPlotPoints as series 0, its only series,
// and it keeps its newest dataPointsLimit of them, as a line plot's series does (ADR 0018).
TEST_F(XFramesQueueTest, LinePlotItemReportsWhatItWasSent) {
    Publish({{0, {1}}, {1, {2}}, {2, {3, 4}}, {3, {}}, {4, {}}}, {Create(2, "plot"),
        Create(3, "plot-item-line", {{"label", "Trades"}, {"markerStyle", 2}, {"color", "#26c281"}, {"dataPointsLimit", 3}}),
        Create(4, "plot-item-line")});
    const auto state = [this](int id) { return Node(xf->GetDiagnosticsState(), id)["state"]; };
    const auto expected = [](const char* label, int marker, json color, int limit, int count, json firstX, json lastX) {
        return json{{"label", label}, {"markerStyle", marker}, {"color", color}, {"pointsLimit", limit},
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

    // A patch: a new label, no marker, the automatic colour and a lower limit, which keeps the newest.
    Publish({{0, {1}}, {1, {2}}, {2, {3, 4}}, {3, {}}, {4, {}}},
        {Patch(3, {{"label", "Price"}, {"markerStyle", -1}, {"color", nullptr}, {"dataPointsLimit", 2}})});
    EXPECT_EQ(state(3), expected("Price", -1, nullptr, 2, 2, 2, 3));
    Publish({{0, {1}}, {1, {2}}, {2, {3, 4}}, {3, {}}, {4, {}}}, {Patch(3, {{"color", json::array({"#ff0000", 0.5})}})});
    EXPECT_EQ(state(3), expected("Price", -1, "#ff000080", 2, 2, 2, 3)) << "a colour with its alpha";
    xf->SetPlotPoints(3, 0, nullptr, 0);
    EXPECT_EQ(state(3), expected("Price", -1, "#ff000080", 2, 0, nullptr, nullptr)) << "setting nothing clears it";

    // An item has series 0 only; the plot takes no points, nor does a plot kind the entry points do not take.
    xy = Pairs(0, 1);
    EXPECT_THROW(xf->SetPlotPoints(3, 1, xy.data(), 1), std::invalid_argument);
    EXPECT_THROW(xf->AppendPlotPoints(3, -1, xy.data(), 1), std::invalid_argument);
    EXPECT_THROW(xf->AppendPlotPoints(3, 0, nullptr, 1), std::invalid_argument);
    EXPECT_THROW(xf->SetPlotPoints(2, 0, xy.data(), 1), std::invalid_argument);
    EXPECT_EQ(state(3)["pointCount"], 0);
    Frame();
}

// The composite plot reports its typed axes and its options, as it was created and as it is patched.
TEST_F(XFramesQueueTest, CompositePlotReportsItsAxesAndOptions) {
    const auto state = [this] { return Node(xf->GetDiagnosticsState(), 2)["state"]; };
    const auto expected = [](const char* x, const char* y, bool fit, bool legend, int location, int xScale, int yScale,
                             int xDigits, int yDigits, bool crosshair) {
        return json{{"xAxisLabel", x}, {"yAxisLabel", y}, {"axisAutoFit", fit}, {"showLegend", legend},
            {"legendLocation", location}, {"xAxisScale", xScale}, {"yAxisScale", yScale},
            {"xAxisDecimalDigits", xDigits}, {"yAxisDecimalDigits", yDigits}, {"crosshair", crosshair}, {"itemCount", 0}};
    };
    Publish({{0, {1}}, {1, {2}}, {2, {}}}, {Create(2, "plot")});
    EXPECT_EQ(state(), expected("", "", false, false, 5, 0, 0, 0, 0, false)) << "a plot given nothing";
    Publish({{0, {1}}, {1, {}}});
    const json props = {{"xAxisLabel", "Time"}, {"yAxisLabel", "Price"}, {"axisAutoFit", true}, {"showLegend", true},
        {"legendLocation", 9}, {"xAxisScale", 1}, {"yAxisScale", 2}, {"xAxisDecimalDigits", 0}, {"yAxisDecimalDigits", 2},
        {"crosshair", true}};
    Publish({{0, {1}}, {1, {2}}, {2, {}}}, {Create(2, "plot", props)});
    EXPECT_EQ(state(), expected("Time", "Price", true, true, 9, 1, 2, 0, 2, true));
    Publish({{0, {1}}, {1, {2}}, {2, {}}}, {Patch(2, {{"xAxisLabel", ""}, {"axisAutoFit", false}, {"showLegend", false},
        {"legendLocation", 5}, {"xAxisScale", 0}, {"yAxisScale", 3}, {"xAxisDecimalDigits", 4}, {"yAxisDecimalDigits", 0},
        {"crosshair", false}})});
    EXPECT_EQ(state(), expected("", "Price", false, false, 5, 0, 3, 4, 0, false));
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
            {"showTooltip", s.at("showTooltip")}, {"rowsLimit", s.at("rowsLimit")}};
    };
    const auto rows = [&](int id) {
        const auto s = state(id);
        return json{{"rowCount", s.at("rowCount")}, {"firstRow", s.at("firstRow")}, {"lastRow", s.at("lastRow")}};
    };
    const auto expectedRows = [](int count, json first, json last) { return json{{"rowCount", count}, {"firstRow", first}, {"lastRow", last}}; };
    const auto row = [](int i) { return std::array<double, 5>{i * 5.0, 10.0 + i, 12.0 + i, 9.0 + i, 11.5 + i}; };
    const auto reported = [&](int i) { const auto r = row(i); return json(std::vector<double>(r.begin(), r.end())); };

    EXPECT_EQ(props(3), (json{{"label", "BTC/USD"}, {"risingColor", "#26c281ff"}, {"fallingColor", "#f05050ff"},
        {"showTooltip", false}, {"rowsLimit", 3}}));
    EXPECT_EQ(props(4), (json{{"label", ""}, {"risingColor", "#00ff70ff"}, {"fallingColor", "#da0d4fff"},
        {"showTooltip", true}, {"rowsLimit", 6000}})) << "an item given nothing";
    EXPECT_EQ(rows(3), expectedRows(0, nullptr, nullptr));

    auto flat = Flat({row(0), row(1)});
    xf->SetCandles(3, flat.data(), 2);
    EXPECT_EQ(rows(3), expectedRows(2, reported(0), reported(1)));
    flat = Flat({row(0), row(1), row(2), row(3), row(4)});
    xf->SetCandles(3, flat.data(), 5);
    EXPECT_EQ(rows(3), expectedRows(3, reported(2), reported(4))) << "rows set whole keep the newest under the limit";

    // A patch: a new label, colours with their alpha, the tooltip on and a lower limit, which keeps the newest.
    Publish({{0, {1}}, {1, {2}}, {2, {3, 4, 5}}, {3, {}}, {4, {}}, {5, {}}}, {Patch(3, {{"label", "Price"},
        {"risingColor", json::array({"#0000ff", 0.5})}, {"fallingColor", "red"}, {"showTooltip", true}, {"dataPointsLimit", 2}})});
    EXPECT_EQ(props(3), (json{{"label", "Price"}, {"risingColor", "#0000ff80"}, {"fallingColor", "#ff0000ff"},
        {"showTooltip", true}, {"rowsLimit", 2}}));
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
