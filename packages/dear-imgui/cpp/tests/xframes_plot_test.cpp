// The composite plot and its items (xframes-core #87, ADR 0019).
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
