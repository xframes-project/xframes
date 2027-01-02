// Element lifetimes on real frames: subjects, imperative data, asynchronous jobs, diagnostics and disposal.
#include "xframes_test_support.h"

TEST_F(XFramesQueueTest, ApplicationDiagnosticsReportRetainedHistoryAndMapOverlays) {
    Publish({{0, {1}}, {1, {2, 3, 4}}, {2, {}}, {3, {}}, {4, {}}}, {
        Create(2, "plot-line", {{"dataPointsLimit", 2}}),
        Create(3, "plot-scatter", {{"dataPointsLimit", 2}}), Create(4, "map-view"),
    });
    Internal(4, {{"op", "setPolylines"}, {"polylines", json::array({{{"points", json::array()}, {"pointsLimit", 2}}})}});
    Internal(4, {{"op", "setMarkers"}, {"markers", json::array({{{"lat", 51.5}, {"lon", -0.12}}})}});
    Internal(4, {{"op", "setOverlays"}, {"overlays", json::array({{{"lat", 51.5}, {"lon", -0.12}, {"radiusMeters", 30}}})}});
    for (int i = 0; i < 5; ++i) {
        const double point[] = {static_cast<double>(i), static_cast<double>(i)};
        xf->AppendPlotPoints(2, 0, point, 1);
        xf->AppendPlotPoints(3, 0, point, 1);
        Internal(4, {{"op", "appendPolylinePoint"}, {"polylineIndex", 0}, {"lat", 51.5}, {"lon", -0.12 + i * .001}});
    }
    Frame();
    const auto state = xf->GetDiagnosticsState();
    EXPECT_EQ(Node(state, 2)["state"]["pointCount"], 2);
    EXPECT_EQ(Node(state, 3)["state"]["pointCount"], 2);
    const auto map = Node(state, 4)["state"];
    EXPECT_EQ(map["polylinePoints"], 2);
    EXPECT_EQ(map["firstPolylineLimit"], 2);
    EXPECT_EQ(map["markerCount"], 1);
    EXPECT_EQ(map["overlayCount"], 1);
    EXPECT_EQ(map["lastMarker"], (json{{"lat", 51.5}, {"lon", -0.12}}));
    EXPECT_EQ(map["lastOverlayRadiusMeters"], 30);
}

// #72: a patched limit is adopted; a lower one drops the oldest points at once.
TEST_F(XFramesQueueTest, PlotPatchAdoptsDataPointsLimitAndKeepsTheNewestPoints) {
    const json three = {{"dataPointsLimit", 3}};
    Publish({{0, {1}}, {1, {2, 3, 4, 5, 6}}, {2, {}}, {3, {}}, {4, {}}, {5, {}}, {6, {}}}, {Create(2, "plot-line", three), Create(3, "plot-scatter", three), Create(4, "plot-bar", three),
        Create(5, "plot-histogram", three), Create(6, "plot-candlestick", three)});
    const auto append = [&](int from, int to) {
        for (int i = from; i < to; ++i) {
            const double point[] = {static_cast<double>(i), static_cast<double>(i)};
            for (int id : {2, 3}) xf->AppendPlotPoints(id, 0, point, 1);
            Internal(4, {{"op", "appendData"}, {"x", i}, {"y", i}});
            Internal(5, {{"op", "appendData"}, {"value", i}});
        }
    };
    json candles = json::array();
    for (int i = 0; i < 3; ++i) candles.push_back({{"date", i}, {"open", i}, {"close", i}, {"low", i}, {"high", i}});
    append(0, 3); Internal(6, {{"op", "setData"}, {"data", candles}});
    const auto patchAll = [&](int limit) {
        const json props = {{"dataPointsLimit", limit}};
        Publish({{0, {1}}, {1, {2, 3, 4, 5, 6}}, {2, {}}, {3, {}}, {4, {}}, {5, {}}, {6, {}}},
            {Patch(2, props), Patch(3, props), Patch(4, props), Patch(5, props), Patch(6, props)});
    };
    const auto expectAll = [&](int count, int limit) {
        const auto state = xf->GetDiagnosticsState();
        for (int id : {2, 3, 5, 6}) {
            // The candlestick has no append; it keeps the two candles the first patch left it.
            EXPECT_EQ(Node(state, id)["state"]["pointCount"], id == 6 ? 2 : count) << id;
            EXPECT_EQ(Node(state, id)["state"]["pointsLimit"], limit) << id;
        }
        EXPECT_EQ(Node(state, 4)["state"]["series"][0]["count"], count);
        EXPECT_EQ(Node(state, 4)["state"]["limit"], limit);
    };
    patchAll(2); expectAll(2, 2);
    EXPECT_EQ(Node(xf->GetDiagnosticsState(), 4)["state"]["series"][0]["firstX"], 1);
    patchAll(5); append(3, 7); expectAll(5, 5);
    EXPECT_EQ(Node(xf->GetDiagnosticsState(), 4)["state"]["series"][0]["firstX"], 2);
    Frame();
}

// #72: plot-line's axis scales are adopted by a patch, not only at creation.
TEST_F(XFramesQueueTest, PlotLinePatchAdoptsAxisScales) {
    Publish({{0, {1}}, {1, {2}}, {2, {}}}, {Create(2, "plot-line")});
    EXPECT_EQ(Node(xf->GetDiagnosticsState(), 2)["state"]["xAxisScale"], 0);
    EXPECT_EQ(Node(xf->GetDiagnosticsState(), 2)["state"]["yAxisScale"], 0);
    Publish({{0, {1}}, {1, {2}}, {2, {}}}, {Patch(2, {{"xAxisScale", 2}, {"yAxisScale", 3}})});
    EXPECT_EQ(Node(xf->GetDiagnosticsState(), 2)["state"]["xAxisScale"], 2);
    EXPECT_EQ(Node(xf->GetDiagnosticsState(), 2)["state"]["yAxisScale"], 3);
    const double point[] = {1, 1};
    xf->AppendPlotPoints(2, 0, point, 1);
    Frame();
}

TEST_F(XFramesQueueTest, PublicationPreservesImperativeDataAndIgnoresOperationsToDestroyedWidgets) {
    xf->SetDiagnosticsEnabled(true);
    Publish({{0, {1}}, {1, {2, 3}}, {2, {}}, {3, {}}},
        {Create(2, "plot-bar", {{"series", json::array({{{"label", "A"}}, {{"label", "B"}}})}}), Create(3, "di-table", TableProps())});
    Internal(2, {{"op", "appendSeriesData"}, {"seriesIndex", 1}, {"x", 42}, {"y", 100}});
    Internal(3, {{"op", "setData"}, {"data", json::array({{{"v", 42}}})}});
    auto state = xf->GetDiagnosticsState();
    EXPECT_EQ(Node(state, 2)["state"]["series"][1]["lastX"], 42);
    EXPECT_EQ(Node(state, 3)["state"]["rowCount"], 1);
    EXPECT_GT(Node(state, 2)["lastInternalOpMs"].get<double>(), 0);
    EXPECT_EQ(Publish({{0, {1}}, {1, {}}}).destroyedIds, (std::vector<int>{2, 3}));
    EXPECT_FALSE(xf->DeliverElementInternalOp(2, json{{"op", "appendData"}, {"x", 43}, {"y", 0}}));
    EXPECT_FALSE(xf->IsElementAlive(2));
}
// #80 (ADR 0018 item 4 in xframes-core): an operation reaches its widget at once, as the value the
// caller parsed, under the commit and element locks; no per-widget subject holds it or a copy.
TEST_F(XFramesQueueTest, WidgetOperationsReachTheWidgetDirectlyUnderTheCommitAndElementLocks) {
    std::vector<const json*> received; bool locked = false;
    RegisterOperationProbe("di-button", [&](const json& op) { received.push_back(&op); locked = OperationLocksHeld(); });
    Publish({{0, {1}}, {1, {2}}, {2, {}}}, {Create(2, "di-button")});
    const json op = {{"op", "probe"}};
    EXPECT_TRUE(xf->DeliverElementInternalOp(2, op));
    EXPECT_EQ(received, std::vector<const json*>{&op}); EXPECT_TRUE(locked);
    EXPECT_FALSE(xf->GetDiagnosticsState().contains("internalSubjectCount"));
    // A destroyed widget's operations are ignored, and reported as not delivered; the widget that
    // reuses its ID gets only its own.
    Publish({{0, {1}}, {1, {}}});
    received.clear(); EXPECT_FALSE(xf->DeliverElementInternalOp(2, op)); EXPECT_TRUE(received.empty());
    Publish({{0, {1}}, {1, {2}}, {2, {}}}, {Create(2, "di-button")});
    EXPECT_TRUE(xf->DeliverElementInternalOp(2, op)); EXPECT_EQ(received.size(), 1);
}
// #80: a widget's exception reaches DeliverElementInternalOp's caller, which xf_element_op reports;
// the bindings' string form, called from C exports, prints it instead. The locks are released.
TEST_F(XFramesQueueTest, WidgetOperationFailureReachesTheCallerOrIsPrintedForTheBindings) {
    RegisterOperationProbe("di-button", [](const json&) { throw std::runtime_error("injected operation failure"); });
    Publish({{0, {1}}, {1, {2}}, {2, {}}}, {Create(2, "di-button")});
    EXPECT_THROW(xf->DeliverElementInternalOp(2, json{{"op", "fail"}}), std::runtime_error);
    EXPECT_NO_THROW(Internal(2, {{"op", "fail"}}));
    EXPECT_TRUE(OperationLocksFree());
    EXPECT_EQ(Publish({{0, {1}}, {1, {}}}).destroyedIds, (std::vector<int>{2}));
}
TEST_F(XFramesQueueTest, XF_LIFE_005_SameIdMovePreservesExactWidgetsAndPopulatedData) {
    Publish({{0, {1}}, {1, {2, 3}}, {2, {4, 5}}, {3, {}}, {4, {}}, {5, {}}},
        {Create(2), Create(3), Create(4, "plot-bar"), Create(5, "di-table", TableProps())});
    Internal(4, {{"op", "appendData"}, {"x", 42}, {"y", 7}});
    Internal(5, {{"op", "setData"}, {"data", json::array({{{"v", 19}}})}});
    auto plot = ElementAt(4), table = ElementAt(5); auto yoga = plot->m_layoutNode->m_node;
    const auto before = xf->GetDiagnosticsState();
    // Receiving assignment precedes detachment in the envelope.
    const auto result = Publish({{0, {1}}, {1, {2, 3}}, {3, {5, 4}}, {2, {}}, {4, {}}, {5, {}}});
    EXPECT_TRUE(result.destroyedIds.empty()); EXPECT_EQ(ElementAt(4), plot); EXPECT_EQ(ElementAt(5), table);
    EXPECT_EQ(plot->m_layoutNode->m_node, yoga);
    const auto after = xf->GetDiagnosticsState();
    EXPECT_EQ(Node(after, 4)["state"], Node(before, 4)["state"]); EXPECT_EQ(Node(after, 5)["state"], Node(before, 5)["state"]);
    EXPECT_EQ(Node(after, 2)["yogaChildren"], json::array()); EXPECT_EQ(Node(after, 3)["yogaChildren"], json::array({5, 4}));
    EXPECT_EQ(Node(after, 4)["yogaParent"], 3);
    // Operations still reach the moved widgets.
    Internal(4, {{"op", "appendData"}, {"x", 43}, {"y", 8}});
    EXPECT_EQ(Node(xf->GetDiagnosticsState(), 4)["state"]["series"][0]["lastX"], 43);
    Frame();
}
TEST_F(XFramesQueueTest, PublicationMovesSurvivingDescendantsOutOfRemovedAncestors) {
    Publish({{0, {1}}, {1, {2, 3}}, {2, {4}}, {3, {}}, {4, {5}}, {5, {}}},
        {Create(2), Create(3), Create(4), Create(5, "plot-bar")});
    Internal(5, {{"op", "appendData"}, {"x", 21}, {"y", 8}}); auto plot = ElementAt(5);
    EXPECT_EQ(Publish({{0, {1}}, {1, {3}}, {3, {5}}, {5, {}}}).destroyedIds, (std::vector<int>{4, 2}));
    EXPECT_EQ(ElementAt(5), plot); EXPECT_EQ(Node(xf->GetDiagnosticsState(), 5)["yogaParent"], 3);
    EXPECT_EQ(Node(xf->GetDiagnosticsState(), 5)["state"]["series"][0]["lastX"], 21); Frame();
    EXPECT_EQ(Publish().destroyedIds, (std::vector<int>{5, 3, 1})); AssertEmpty();
}
TEST_F(XFramesQueueTest, PublicationReusedNativeIdStartsWithoutTheOldWidgetsOperations) {
    Publish({{0, {1}}, {1, {2}}, {2, {}}}, {Create(2, "plot-bar")});
    Internal(2, {{"op", "appendData"}, {"x", 1}, {"y", 2}});
    EXPECT_EQ(Publish({{0, {1}}, {1, {}}}).destroyedIds, (std::vector<int>{2}));
    Publish({{0, {1}}, {1, {2}}, {2, {}}}, {Create(2, "plot-bar")});
    Internal(2, {{"op", "appendData"}, {"x", 10}, {"y", 20}});
    const auto series = Node(xf->GetDiagnosticsState(), 2)["state"]["series"][0];
    EXPECT_EQ(series["count"], 1); EXPECT_EQ(series["lastX"], 10);
}
TEST_F(XFramesQueueTest, PublicationGuardedNullRemovalPreservesWidgetData) {
    Publish({{0, {1}}, {1, {2, 3}}, {2, {}}, {3, {}}}, {Create(2, "plot-bar"), Create(3, "di-table", TableProps())});
    Internal(2, {{"op", "appendData"}, {"x", 12}, {"y", 21}}); Internal(3, {{"op", "setData"}, {"data", json::array({{{"v", 19}}})}});
    const auto before = xf->GetDiagnosticsState();
    Publish({{0, {1}}, {1, {2, 3, 4, 5, 6}}, {2, {}}, {3, {}}, {4, {}}, {5, {}}, {6, {}}}, {
        Patch(2, {{"series", nullptr}, {"bullColor", nullptr}}), Patch(3, {{"columns", nullptr}, {"contextMenuItems", nullptr}, {"clipRows", nullptr}}),
        Create(4, "multi-slider", {{"numValues", nullptr}, {"decimalDigits", nullptr}, {"defaultValues", nullptr}}),
        Create(5, "color-indicator", {{"color", nullptr}}), Create(6, "di-window"),
        Patch(6, {{"title", nullptr}, {"width", nullptr}, {"height", nullptr}}),
        Patch(4, {{"style", {{"font", nullptr}, {"colors", nullptr}, {"vars", nullptr}, {"roundCorners", nullptr}}}})});
    EXPECT_EQ(Node(xf->GetDiagnosticsState(), 2)["state"], Node(before, 2)["state"]);
    EXPECT_EQ(Node(xf->GetDiagnosticsState(), 3)["state"], Node(before, 3)["state"]);
    EXPECT_EQ(Publish({{0, {1}}, {1, {2, 3}}, {2, {}}, {3, {}}}).destroyedIds, (std::vector<int>{4, 5, 6}));
}
TEST_F(XFramesQueueTest, PublicationThousandCyclesReturnToBaselineIncludingMovesAndKeyedReplacement) {
    Publish(); const auto baseline = xf->GetDiagnosticsState();
    for (int cycle = 0; cycle < 1000; ++cycle) {
        Publish({{0, {1}}, {1, {2, 3}}, {2, {4, 5}}, {3, {}}, {4, {}}, {5, {}}},
            {Create(1, "node", {{"root", true}}), Create(2), Create(3), Create(4, "plot-bar"), Create(5, "di-table", TableProps())});
        Internal(4, {{"op", "appendData"}, {"x", cycle}, {"y", 7}});
        Internal(5, {{"op", "setData"}, {"data", json::array({{{"v", cycle}}})}});
        auto plot = ElementAt(4);
        Publish({{0, {1}}, {1, {2, 3}}, {3, {4, 5}}, {2, {}}, {4, {}}, {5, {}}});
        ASSERT_EQ(ElementAt(4), plot); ASSERT_EQ(Node(xf->GetDiagnosticsState(), 4)["state"]["series"][0]["lastX"], cycle);
        if (cycle % 2 == 0) {
            EXPECT_EQ(Publish({{0, {1}}, {1, {}}}).destroyedIds, (std::vector<int>{2, 4, 5, 3}));
            Publish();
        } else {
            EXPECT_EQ(Publish({{0, {1}}, {1, {3}}, {3, {6, 5}}, {6, {}}, {5, {}}}, {Create(6, "plot-bar")}).destroyedIds, (std::vector<int>{2, 4}));
            Internal(6, {{"op", "appendData"}, {"x", cycle}, {"y", 9}});
            EXPECT_EQ(Publish().destroyedIds, (std::vector<int>{6, 5, 3, 1}));
        }
        ASSERT_EQ(xf->GetDiagnosticsState(), baseline) << cycle;
        ASSERT_TRUE(LastRequestExpired());
    }
    AssertEmpty();
}
TEST_F(XFramesQueueTest, PublicationFailureQuarantinesBeforeReadersOrDrawingCanResume) {
    OnButtonCreate([] { throw std::runtime_error("injected constructor failure"); });
    auto wire = Wire({{0, {1}}, {1, {2, 3}}, {2, {}}, {3, {}}}, {Create(2), Create(3, "di-button", {{"label", "fail"}})});
    const auto result = xf->ApplyCommit(wire.dump());
    EXPECT_EQ(result.status, "failed"); EXPECT_EQ(result.nativeSequence, 2); EXPECT_EQ(result.nativeRevision, 1);
    ASSERT_TRUE(result.error); EXPECT_EQ(result.error->code, "application_error"); EXPECT_EQ(result.error->operationIndex, 1);
    EXPECT_EQ(xf->GetCommitState()["surfaceStatus"], "quarantined");
    EXPECT_FALSE(xf->IsElementAlive(1)); EXPECT_FALSE(xf->IsElementAlive(2));
    EXPECT_THROW(xf->GetChildren(0), xframes::CommitError);
    EXPECT_THROW(xf->GetDiagnosticsState(), xframes::CommitError);
    const auto rejected = xf->ApplyCommit(Wire().dump()); ASSERT_TRUE(rejected.error); EXPECT_EQ(rejected.error->code, "surface_quarantined");
    xf->SetDiagnosticsEnabled(true); Frame(); EXPECT_EQ(xf->GetDiagnosticsFrame()["surfaceStatus"], "quarantined");
    EXPECT_EQ(xf->GetCommitState()["nativeSequence"], "2"); EXPECT_TRUE(LastRequestExpired());
}
TEST_F(XFramesQueueTest, CanvasBootstrapFailureQuarantinesWithoutCallingApplicationScriptHandlers) {
    for (const auto& type : {"di-js-canvas", "di-lua-canvas", "di-janet-canvas"}) {
        SCOPED_TRACE(type);
        xf = std::make_unique<XFrames>("bootstrap-failure", std::nullopt);
        static int callbacks = 0;
        callbacks = 0;
        xf->m_onScriptError = [](int, const std::string&) { ++callbacks; };
        BreakCanvasBootstrap(type);
        const auto result = xf->ApplyCommit(Wire({{0, {1}}, {1, {2}}, {2, {}}},
            {Create(1, "node", {{"root", true}}), Create(2, type)}).dump());
        EXPECT_EQ(result.status, "failed"); ASSERT_TRUE(result.error);
        EXPECT_EQ(result.error->code, "application_error"); EXPECT_EQ(result.error->operationIndex, 1);
        EXPECT_EQ(result.nativeRevision, 0); EXPECT_EQ(result.nativeSequence, 1);
        EXPECT_EQ(callbacks, 0); EXPECT_FALSE(xf->IsElementAlive(1)); EXPECT_FALSE(xf->IsElementAlive(2));
        EXPECT_EQ(xf->GetCommitState()["surfaceStatus"], "quarantined");
        EXPECT_TRUE(LastRequestExpired());
        // Failed constructors must release their engine and GC ownership. A new
        // runtime can still create and delete the same real widget normally.
        xf = std::make_unique<XFrames>("after-bootstrap-failure", std::nullopt);
        Publish({{0, {1}}, {1, {2}}, {2, {}}}, {Create(1, "node", {{"root", true}}), Create(2, type)});
        EXPECT_EQ(Publish().destroyedIds, (std::vector<int>{2, 1})); AssertEmpty();
    }
}
TEST_F(XFramesQueueTest, PublicationVisibilityLocksExcludeCoordinatedReaderAndRendererThroughRealSubject) {
    Publish({{0, {1}}, {1, {2, 4}}, {2, {}}, {4, {}}}, {Create(2), Create(4, "plot-bar")});
    const auto next = Wire({{0, {1}}, {1, {3, 5}}, {3, {}}, {5, {}}},
        {Create(3), Create(5, "di-button", {{"label", "new"}}), Patch(1, {{"style", {{"width", 400}}}})}).dump();
    std::latch inside(1), probed(2), release(1);
    OnButtonCreate([&] { inside.count_down(); release.wait(); });
    auto writer = std::async(std::launch::async, [&] { return xf->ApplyCommit(next); });
    inside.wait();
    auto reader = std::async(std::launch::async, [&] {
        ProbeVisibilityLocks(); probed.count_down(); return xf->GetDiagnosticsState();
    });
    auto render = std::async(std::launch::async, [&] {
        ProbeVisibilityLocks(); probed.count_down(); xf->Render(900, 700);
    });
    probed.wait();
    // These are nonblocking observations at a deterministic rendezvous, not
    // sleep-based attempts to miss a race. Neither operation can pass tree locks.
    EXPECT_EQ(reader.wait_for(std::chrono::seconds(0)), std::future_status::timeout);
    EXPECT_EQ(render.wait_for(std::chrono::seconds(0)), std::future_status::timeout);
    release.count_down();
    const auto result = writer.get(); EXPECT_EQ(result.status, "applied");
    EXPECT_EQ(result.destroyedIds, (std::vector<int>{2, 4}));
    const auto state = reader.get(); render.get();
    EXPECT_EQ(state["elementCount"], 3);
    EXPECT_EQ(Node(state, 1)["children"], json::array({3, 5})); EXPECT_EQ(Node(state, 1)["yogaChildren"], json::array({3, 5}));
    EXPECT_TRUE(Node(state, 2).is_null()); EXPECT_TRUE(Node(state, 4).is_null());
    EXPECT_EQ(YGNodeStyleGetWidth(ElementAt(1)->m_layoutNode->m_node).value, 400);
}

TEST_F(XFramesQueueTest, FrameDiagnosticsAreOptInAndPublishTheConstructedState) {
    Frame();
    EXPECT_FALSE(xf->GetDiagnosticsFrame().contains("frameId"));
    xf->SetDiagnosticsEnabled(true);
    xf->Render(900, 700);
    // Mutations after construction must not be misattributed to that frame.
    Publish({{0, {1}}, {1, {2}}, {2, {}}}, {Create(2)});
    EXPECT_FALSE(xf->GetDiagnosticsFrame().contains("frameId"));
    xf->CompleteDiagnosticsFrame();
    auto frame = xf->GetDiagnosticsFrame();
    EXPECT_EQ(frame["frameId"], "2");
    EXPECT_EQ(frame["elementCount"], 1);
    EXPECT_GE(frame["submittedAtMs"].get<double>(), frame["constructedAtMs"].get<double>());
    Frame();
    frame = xf->GetDiagnosticsFrame();
    EXPECT_EQ(frame["frameId"], "3");
    EXPECT_EQ(frame["elementCount"], 2);
    xf->SetDiagnosticsEnabled(false);
    Frame();
    EXPECT_EQ(xf->GetDiagnosticsFrame()["frameId"], "3");
    EXPECT_EQ(xf->GetDiagnosticsFrame()["enabled"], false);
    // An unsubmitted frame must not be published after disabling diagnostics.
    xf->SetDiagnosticsEnabled(true);
    xf->Render(900, 700);
    xf->SetDiagnosticsEnabled(false);
    Frame();
    EXPECT_EQ(xf->GetDiagnosticsFrame()["frameId"], "3");
}

TEST_F(XFramesQueueTest, SubjectPublicationAfterDrawCaptureStaysPendingUntilItsOwnCoveringFrame) {
    xf->SetDiagnosticsEnabled(true);
    const auto revision = xf->GetCommitState()["nativeRevision"];
    const auto generation = xf->m_frameScheduler.GetState()["generation"];
    std::latch captured(1), published(1);
    auto next = Wire({{0, {1}}, {1, {2}}, {2, {}}}, {Create(2)});
    std::thread publisher([&] {
        captured.wait();
        EXPECT_EQ(xf->ApplyCommit(next.dump()).status, "applied");
        published.count_down();
    });
    const bool constructed = xf->Render(900, 700);
    captured.count_down();
    published.wait();
    publisher.join();
    ASSERT_TRUE(constructed);
    xf->CompleteDiagnosticsFrame();
    const auto earlier = xf->GetDiagnosticsFrame();
    EXPECT_EQ(earlier["nativeRevision"], revision);
    EXPECT_EQ(earlier["coveredGeneration"], generation);
    EXPECT_EQ(earlier["elementCount"], 1);
    EXPECT_TRUE(earlier["scheduler"]["dirty"]);
    ASSERT_TRUE(xf->m_frameScheduler.TakeOpportunity().render);
    Frame();
    const auto later = xf->GetDiagnosticsFrame();
    EXPECT_EQ(later["nativeRevision"], xf->GetCommitState()["nativeRevision"]);
    EXPECT_EQ(later["coveredGeneration"], later["scheduler"]["generation"]);
    EXPECT_EQ(later["elementCount"], 2);
    EXPECT_FALSE(xf->m_frameScheduler.TakeOpportunity().render);
}

TEST_F(XFramesQueueTest, ImperativeCoverageAdvancesWithoutStructuralRevisionOrDiagnostics) {
    Publish({{0, {1}}, {1, {2}}, {2, {}}}, {Create(2, "plot-bar")});
    Frame();
    const auto revision = xf->GetCommitState()["nativeRevision"];
    auto before = xf->m_frameScheduler.GetState();
    EXPECT_FALSE(before["dirty"]);
    ASSERT_TRUE(xf->Render(900, 700));
    Internal(2, {{"op", "appendData"}, {"x", 42}, {"y", 21}});
    const auto after = xf->m_frameScheduler.GetState();
    EXPECT_EQ(xf->GetCommitState()["nativeRevision"], revision);
    EXPECT_NE(after["generation"], before["generation"]);
    xf->CompleteDiagnosticsFrame();
    EXPECT_EQ(xf->m_frameScheduler.GetState()["coveredGeneration"], before["generation"]);
    EXPECT_TRUE(xf->m_frameScheduler.TakeOpportunity().render);
    Frame();
    EXPECT_EQ(xf->m_frameScheduler.GetState()["coveredGeneration"], after["generation"]);
    EXPECT_EQ(Node(xf->GetDiagnosticsState(), 2)["state"]["series"][0]["lastX"], 42);
    EXPECT_FALSE(xf->m_frameScheduler.TakeOpportunity().render);
    EXPECT_FALSE(xf->GetDiagnosticsFrame()["enabled"]);
    EXPECT_FALSE(xf->GetDiagnosticsFrame().contains("frameId")); // Expensive samples stayed off.
}

TEST_F(XFramesQueueTest, CanvasAnimationStaticRedrawAndSameIdMoveUseLifetimeOwnedActivity) {
    for (const auto* type : {"di-js-canvas", "di-lua-canvas", "di-janet-canvas"}) {
        Publish({{0, {1}}, {1, {2, 3}}, {2, {}}, {3, {}}}, {Create(2, type), Create(3)});
        Internal(2, {{"op", "setScript"}, {"script", ""}});
        Frame();
        const auto* identity = ElementAt(2);
        EXPECT_EQ(xf->m_frameScheduler.GetState()["reasons"]["canvas"]["activeOwners"], 1) << type;
        EXPECT_TRUE(xf->m_frameScheduler.TakeOpportunity().render);
        Internal(2, {{"op", "setContinuous"}, {"continuous", false}});
        Frame();
        EXPECT_FALSE(xf->m_frameScheduler.TakeOpportunity().render) << type;
        const auto revision = xf->GetCommitState()["nativeRevision"];
        Internal(2, {{"op", "redraw"}});
        EXPECT_TRUE(xf->m_frameScheduler.TakeOpportunity().render);
        Frame();
        EXPECT_FALSE(xf->m_frameScheduler.TakeOpportunity().render);
        EXPECT_EQ(xf->GetCommitState()["nativeRevision"], revision);
        Publish({{0, {1}}, {1, {3}}, {3, {2}}, {2, {}}});
        Frame();
        EXPECT_EQ(ElementAt(2), identity);
        EXPECT_EQ(xf->m_frameScheduler.GetState()["ownerCount"], 1);
        EXPECT_FALSE(xf->m_frameScheduler.TakeOpportunity().render); // Static policy survived move.
        Internal(2, {{"op", "setContinuous"}, {"continuous", true}});
        Frame();
        EXPECT_TRUE(xf->m_frameScheduler.TakeOpportunity().render);
        Publish({{0, {1}}, {1, {}}});
        Frame();
        EXPECT_EQ(xf->m_frameScheduler.GetState()["ownerCount"], 0);
        EXPECT_FALSE(xf->m_frameScheduler.TakeOpportunity().render);
    }
}

TEST_F(XFramesQueueTest, AllDesktopImageJobsDrainIncludingFailuresAndClippedElements) {
    Publish({{0, {1}}, {1, {2, 3, 4}}, {2, {}}, {3, {}}, {4, {}}}, {
        Create(2, "di-image", {{"url", "missing-first.png"}, {"style", {{"width", 80}, {"height", 60}}}}),
        Create(3, "di-image", {{"url", "missing-second.png"}, {"style", {{"width", 80}, {"height", 60}}}}),
        Create(4, "di-image", {{"url", "missing-clipped.png"}, {"style", {{"display", "none"}}}})
    });
    auto state = xf->GetDiagnosticsState();
    for (int id : {2, 3, 4}) EXPECT_EQ(Node(state, id)["resources"]["queuedLoads"], 1);
    Frame();
    state = xf->GetDiagnosticsState();
    EXPECT_EQ(ImGui::GetCurrentContext()->ErrorCountCurrentFrame, 0);
    for (int id : {2, 3, 4}) {
        EXPECT_EQ(Node(state, id)["resources"]["queuedLoads"], 0);
        EXPECT_TRUE(Node(state, id)["resources"]["lastLoadFailed"]);
    }
    EXPECT_FALSE(xf->m_frameScheduler.TakeOpportunity().render);
    Publish({{0, {1}}, {1, {}}}); Frame();
    EXPECT_EQ(xf->m_frameScheduler.GetState()["ownerCount"], 0);
}

// A patched url loads the new file; a patch carrying the same url does not load it again. A
// patched width and height lay the image out at the new size. (These tests have no GL context,
// so no file loads; xframes-core's rendered check loads one.)
TEST_F(XFramesQueueTest, PatchedImageUrlLoadsTheNewFileAndAPatchedSizeLaysItOut) {
    Publish({{0, {1}}, {1, {2}}, {2, {3}}, {3, {}}}, {
        Create(2, "node", {{"style", {{"flexDirection", "row"}}}}),
        Create(3, "di-image", {{"url", "missing-first.png"}, {"width", 80}, {"height", 60}})});
    const auto resources = [&] { return Node(xf->GetDiagnosticsState(), 3)["resources"]; };
    const auto laidOut = [&] {
        const auto* node = ElementAt(3)->m_layoutNode->m_node;
        return std::pair{YGNodeLayoutGetWidth(node), YGNodeLayoutGetHeight(node)};
    };
    Frame();
    EXPECT_EQ(resources()["queuedLoads"], 0);
    EXPECT_TRUE(resources()["lastLoadFailed"]);
    EXPECT_EQ(laidOut(), std::pair(80.0f, 60.0f));
    Publish({{0, {1}}, {1, {2}}, {2, {3}}, {3, {}}}, {Patch(3, {{"url", "missing-first.png"}, {"width", 40}, {"height", 30}})});
    EXPECT_EQ(resources()["queuedLoads"], 0) << "the same url is not loaded again";
    Frame();
    EXPECT_EQ(laidOut(), std::pair(40.0f, 30.0f)) << "laid out at the patched size";
    Publish({{0, {1}}, {1, {2}}, {2, {3}}, {3, {}}}, {Patch(3, {{"url", "missing-second.png"}, {"width", 40}, {"height", 30}})});
    EXPECT_EQ(resources()["queuedLoads"], 1) << "a new url is loaded";
    Frame();
    EXPECT_EQ(resources()["queuedLoads"], 0);
    EXPECT_TRUE(resources()["lastLoadFailed"]);
    Publish({{0, {1}}, {1, {}}}); Frame();
    EXPECT_EQ(xf->m_frameScheduler.GetState()["ownerCount"], 0);
}

TEST_F(XFramesQueueTest, CanvasFileScriptsAndTextureCancellationAreSharedAcrossAllEngines) {
    const auto script = (std::filesystem::path(__FILE__).parent_path() / "fixtures/canvas-script.txt").string();
    for (const auto* type : {"di-js-canvas", "di-lua-canvas", "di-janet-canvas"}) {
        Publish({{0, {1}}, {1, {2}}, {2, {}}}, {Create(2, type)});
        Internal(2, {{"op", "setScriptFile"}, {"path", script}});
        EXPECT_EQ(Node(xf->GetDiagnosticsState(), 2)["resources"]["queuedLoads"], 1) << type;
        Frame();
        EXPECT_EQ(Node(xf->GetDiagnosticsState(), 2)["resources"]["queuedLoads"], 0);
        EXPECT_EQ(xf->m_frameScheduler.GetState()["reasons"]["canvas"]["activeOwners"], 1);
        Internal(2, {{"op", "clear"}});
        Internal(2, {{"op", "loadTexture"}, {"textureId", "pending"}, {"source", __FILE__}});
        EXPECT_EQ(Node(xf->GetDiagnosticsState(), 2)["resources"]["queuedLoads"], 1);
        Internal(2, {{"op", "unloadTexture"}, {"textureId", "pending"}});
        EXPECT_EQ(Node(xf->GetDiagnosticsState(), 2)["resources"]["queuedLoads"], 0);
        Frame();
        EXPECT_FALSE(xf->m_frameScheduler.TakeOpportunity().render);
        Publish({{0, {1}}, {1, {}}}); Frame();
        EXPECT_EQ(xf->m_frameScheduler.GetState()["ownerCount"], 0);
    }
}

TEST_F(XFramesQueueTest, PendingImageMovesRetainOwnershipAndRemovalCannotFeedAReusedId) {
    Publish({{0, {1}}, {1, {2, 3}}, {2, {}}, {3, {}}},
        {Create(2, "di-image", {{"url", "missing-before-move.png"}}), Create(3)});
    const auto* image = ElementAt(2);
    Publish({{0, {1}}, {1, {3}}, {3, {2}}, {2, {}}});
    EXPECT_EQ(ElementAt(2), image);
    EXPECT_EQ(xf->m_frameScheduler.GetState()["ownerCount"], 1);
    EXPECT_EQ(Node(xf->GetDiagnosticsState(), 2)["resources"]["queuedLoads"], 1);
    Publish({{0, {1}}, {1, {}}});
    EXPECT_EQ(xf->m_frameScheduler.GetState()["ownerCount"], 0);
    Publish({{0, {1}}, {1, {2}}, {2, {}}}, {Create(2, "di-image", {{"url", "missing-new-lifetime.png"}})});
    Internal(2, {{"op", "reloadImage"}});
    Frame();
    EXPECT_EQ(Node(xf->GetDiagnosticsState(), 2)["resources"]["queuedLoads"], 0);
    EXPECT_EQ(xf->m_frameScheduler.GetState()["ownerCount"], 1);
    EXPECT_FALSE(xf->m_frameScheduler.TakeOpportunity().render);
}

TEST_F(XFramesQueueTest, DiagnosticTogglesPreserveCoverageAndOnlyEnablingRequestsWork) {
    Frame();
    auto before = xf->m_frameScheduler.GetState();
    xf->SetDiagnosticsEnabled(false);
    xf->SetUpSubjects();
    EXPECT_EQ(xf->m_frameScheduler.GetState(), before);
    xf->SetDiagnosticsEnabled(true);
    auto enabled = xf->m_frameScheduler.GetState();
    EXPECT_NE(enabled["generation"], before["generation"]);
    EXPECT_EQ(enabled["coveredGeneration"], before["coveredGeneration"]);
    xf->SetDiagnosticsEnabled(true);
    EXPECT_EQ(xf->m_frameScheduler.GetState(), enabled);
    Frame();
    auto frame = xf->GetDiagnosticsFrame();
    EXPECT_EQ(frame["coveredGeneration"], enabled["generation"]);
    EXPECT_EQ(frame["nativeRevision"], xf->GetCommitState()["nativeRevision"]);
    xf->SetDiagnosticsEnabled(false);
    before = xf->m_frameScheduler.GetState();
    EXPECT_EQ(xf->GetDiagnosticsFrame()["frameId"], frame["frameId"]);
    EXPECT_EQ(xf->m_frameScheduler.GetState(), before);
}


TEST_F(XFramesQueueTest, TableRenderAppliesNumericSortAndTypedFilters) {
    xf->SetDiagnosticsEnabled(true);
    Publish({{0, {1}}, {1, {2}}, {2, {}}}, {Create(2, "di-table", {{"filterable", true}, {"clipRows", 10},
        {"style", {{"width", 600}, {"height", 350}}},
        {"columns", json::array({{{"fieldId", "value"}, {"heading", "Value"}, {"type", "number"}, {"defaultSort", true}},
                                {{"fieldId", "used"}, {"heading", "Used"}, {"type", "boolean"}}})}})});
    Internal(2, {{"op", "setData"}, {"data", json::array({{{"value", 20}, {"used", true}},
        {{"value", 3}, {"used", false}}, {{"value", 100}, {"used", true}}})}});
    Frame();
    Frame();
    auto state = Node(xf->GetDiagnosticsFrame(), 2)["state"];
    EXPECT_DOUBLE_EQ(std::stod(state["firstRow"]["value"].get<std::string>()), 3);
    EXPECT_DOUBLE_EQ(std::stod(state["lastRow"]["value"].get<std::string>()), 100);
    Internal(2, {{"op", "setColumnFilter"}, {"columnIndex", 1}, {"filterText", "Yes"}});
    Frame();
    EXPECT_EQ(Node(xf->GetDiagnosticsFrame(), 2)["state"]["filteredCount"], 2);
    Internal(2, {{"op", "setColumnFilter"}, {"columnIndex", 0}, {"filterText", "20"}});
    Frame();
    EXPECT_EQ(Node(xf->GetDiagnosticsFrame(), 2)["state"]["filteredCount"], 1);
}

// A row's text colour travels in the row (xframes-core #89): a row given as {cells, color} has one, a
// row given as its cells alone has none. Both tables report each row's colour as "#rrggbbaa", or null
// for none, and a table keeps a row's colour with it when it sorts its rows.
TEST_F(XFramesQueueTest, TablesReportEachRowsColour) {
    const json half = json::array({"#00ff00", 0.5});
    Publish({{0, {1}}, {1, {2, 3}}, {2, {}}, {3, {}}}, {
        Create(2, "di-table", {{"columns", json::array({{{"fieldId", "name"}, {"heading", "Name"}}})}}),
        Create(3, "virtual-table", {{"columns", json::array({{{"heading", "Name"}}})}, {"rowCount", 3},
            {"rows", json::array({json{{"cells", json::array({"a"})}, {"color", "#ff000080"}}, json::array({"b"}),
                                  json{{"cells", json::array({"c"})}, {"color", half}}})}})});
    Internal(2, {{"op", "setData"}, {"data", json::array({json{{"name", "c"}},
        json{{"cells", {{"name", "b"}}}, {"color", half}}, json{{"cells", {{"name", "a"}}}, {"color", "#ff000080"}}})}});
    auto table = Node(xf->GetDiagnosticsState(), 2)["state"];
    EXPECT_EQ(table.value("rowColors", json()), json::array({nullptr, "#00ff0080", "#ff000080"}));
    EXPECT_EQ(table.value("lastRow", json()), json({{"name", "a"}})) << "a row's cells are its cells, not its colour";
    EXPECT_EQ(Node(xf->GetDiagnosticsState(), 3)["state"].value("rowColors", json()),
        json::array({"#ff000080", nullptr, "#00ff0080"}));
    Frame(); // the table sorts its rows by its first column on its first frame
    table = Node(xf->GetDiagnosticsState(), 2)["state"];
    EXPECT_EQ(table.value("firstRow", json()), json({{"name", "a"}}));
    EXPECT_EQ(table.value("rowColors", json()), json::array({"#ff000080", "#00ff0080", nullptr}));
    Internal(2, {{"op", "appendData"}, {"data", json::array({json{{"cells", {{"name", "d"}}}, {"color", "#00f"}}})}});
    EXPECT_EQ(Node(xf->GetDiagnosticsState(), 2)["state"].value("rowColors", json()),
        json::array({"#ff000080", "#00ff0080", nullptr, "#0000ffff"}));
}

// The top and bottom of what the last frame drew in a colour; nullopt if it drew nothing in it.
static std::optional<std::pair<float, float>> DrawnIn(ImU32 colour) {
    std::optional<std::pair<float, float>> extent;
    for (const ImDrawList* list : ImGui::GetDrawData()->CmdLists)
        for (const ImDrawVert& vertex : list->VtxBuffer) {
            if (vertex.col != colour) continue;
            if (!extent) extent = {vertex.pos.y, vertex.pos.y};
            extent->first = std::min(extent->first, vertex.pos.y);
            extent->second = std::max(extent->second, vertex.pos.y);
        }
    return extent;
}

// A coloured row above an uncoloured one: the first row's text is drawn in its colour and nothing in
// its band is drawn in the theme's text colour; the second row's text, below it, is (xframes-core #89).
static void ExpectFirstRowInRedSecondInTheme() {
    const auto red = DrawnIn(IM_COL32(255, 0, 0, 255));
    ASSERT_TRUE(red) << "nothing was drawn in the coloured row's colour";
    const ImU32 theme = ImGui::GetColorU32(ImGuiCol_Text);
    bool inBand = false, below = false;
    for (const ImDrawList* list : ImGui::GetDrawData()->CmdLists)
        for (const ImDrawVert& vertex : list->VtxBuffer) {
            if (vertex.col != theme) continue;
            if (vertex.pos.y >= red->first && vertex.pos.y <= red->second) inBand = true;
            if (vertex.pos.y > red->second) below = true;
        }
    EXPECT_FALSE(inBand) << "the coloured row is also drawn in the theme's text colour";
    EXPECT_TRUE(below) << "the uncoloured row is not drawn in the theme's text colour";
}

TEST_F(XFramesQueueTest, TableDrawsEachRowInItsColour) {
    Publish({{0, {1}}, {1, {2}}, {2, {}}}, {Create(2, "di-table", {{"style", {{"width", 300}, {"height", 200}}},
        {"columns", json::array({{{"fieldId", "name"}, {"heading", "Name"}}, {{"fieldId", "side"}, {"heading", "Side"}}})}})});
    Internal(2, {{"op", "setData"}, {"data", json::array({json{{"cells", {{"name", "a"}, {"side", "Ask"}}}, {"color", "#ff0000"}},
        json{{"name", "b"}, {"side", "Bid"}}})}});
    Frame();
    Frame();
    ExpectFirstRowInRedSecondInTheme();
}

TEST_F(XFramesQueueTest, VirtualTableDrawsEachRowInItsColour) {
    Publish({{0, {1}}, {1, {2}}, {2, {}}}, {Create(2, "virtual-table", {{"style", {{"width", 300}, {"height", 200}}},
        {"columns", json::array({{{"heading", "Name"}}, {{"heading", "Side"}}})}, {"rowCount", 2},
        {"rows", json::array({json{{"cells", json::array({"a", "Ask"})}, {"color", "#ff0000"}}, json::array({"b", "Bid"})})}})});
    Frame();
    Frame();
    ExpectFirstRowInRedSecondInTheme();
}

TEST_F(XFramesQueueTest, MapCompletionAfterCaptureRemainsPendingAndDispatchesOutsideTreeLocks) {
    Publish({{0, {1}}, {1, {2}}, {2, {}}}, {Create(2, "map-view")});
    Frame();
    EXPECT_FALSE(xf->m_frameScheduler.TakeOpportunity().render);
    auto complete = MapProgressCompletion(2);
    xf->Render(900, 700);
    std::latch released(1);
    auto worker = std::async(std::launch::async, [&] { released.wait(); complete(); });
    released.count_down(); worker.get();
    const auto generation = xf->m_frameScheduler.GetState()["generation"];
    xf->CompleteDiagnosticsFrame();
    EXPECT_NE(xf->m_frameScheduler.GetState()["coveredGeneration"], generation);
    EXPECT_TRUE(xf->m_frameScheduler.TakeOpportunity().render);
    int callbacks = 0;
    xf->m_onGuardedPrefetchProgress = [&](auto source, int id, int done, int total) {
        EXPECT_TRUE(source.IsAlive()); EXPECT_EQ(id, 2); EXPECT_EQ(done, 1); EXPECT_EQ(total, 1);
        EXPECT_EQ(xf->GetDiagnosticsState()["elementCount"], 2); // requires released tree locks
        ++callbacks;
    };
    Frame(); xf->FlushResourceEvents();
    EXPECT_EQ(callbacks, 1);
    EXPECT_EQ(xf->m_frameScheduler.GetState()["coveredGeneration"], generation);
    EXPECT_FALSE(xf->m_frameScheduler.TakeOpportunity().render);
}

TEST_F(XFramesQueueTest, MapMovesPreserveRequestsAndRemovedCompletionsCannotReachReusedIds) {
    Publish({{0, {1}}, {1, {2, 3}}, {2, {}}, {3, {}}}, {Create(2, "map-view"), Create(3)});
    auto* map = ElementAt(2);
    auto complete = MapProgressCompletion(2);
    Publish({{0, {1}}, {1, {3}}, {3, {2}}, {2, {}}});
    EXPECT_EQ(ElementAt(2), map);
    complete(); Frame(); // queues an event owned by the old Map lifetime
    auto late = MapProgressCompletion(2);
    Publish({{0, {1}}, {1, {}}});
    Publish({{0, {1}}, {1, {2}}, {2, {}}}, {Create(2, "map-view")});
    Frame();
    int callbacks = 0;
    xf->m_onGuardedPrefetchProgress = [&](auto, int, int, int) { ++callbacks; };
    const auto before = xf->m_frameScheduler.GetState();
    late(); xf->FlushResourceEvents();
    EXPECT_EQ(xf->m_frameScheduler.GetState(), before);
    EXPECT_EQ(callbacks, 0);
    EXPECT_EQ(Node(xf->GetDiagnosticsState(), 2)["resources"]["pendingRequests"], 0);
    Publish({{0, {1}}, {1, {}}}); Frame();
    EXPECT_EQ(xf->m_frameScheduler.GetState()["ownerCount"], 0);
}

TEST(MapWorkerTest, QueueIsBoundedAndCancellationReleasesQueuedLifetimesWithoutJoiningActiveCalls) {
    MapWorker worker;
    auto owner = std::make_shared<int>(1);
    std::latch running(MapWorker::WorkerCount), release(1), completed(MapWorker::WorkerCount);
    for (size_t i = 0; i < MapWorker::WorkerCount; ++i)
        EXPECT_TRUE(worker.Submit(owner, [&] { running.count_down(); release.wait(); completed.count_down(); }));
    running.wait();
    bool queuedRan = false;
    for (size_t i = 0; i < MapWorker::MaxQueued; ++i)
        EXPECT_TRUE(worker.Submit(owner, [&] { queuedRan = true; }));
    EXPECT_FALSE(worker.Submit(owner, [] {}));
    EXPECT_EQ(worker.Diagnostics()["queued"], MapWorker::MaxQueued);
    worker.Cancel(owner);
    EXPECT_EQ(worker.Diagnostics()["queued"], 0);
    worker.Stop();
    EXPECT_FALSE(worker.Submit(owner, [] {}));
    release.count_down(); completed.wait();
    EXPECT_FALSE(queuedRan);
}

TEST_F(XFramesQueueTest, RuntimeDisposalClosesResourcesWithoutInventingARevision) {
    Publish({{0, {1}}, {1, {2, 3, 4}}, {2, {}}, {3, {}}, {4, {}}}, {
        Create(2, "di-image", {{"url", "missing-on-shutdown.png"}}), Create(3, "di-js-canvas"), Create(4, "map-view")});
    auto complete = MapProgressCompletion(4);
    complete(); Frame();
    auto late = MapProgressCompletion(4);
    const auto before = xf->GetCommitState();
    const auto generation = xf->m_frameScheduler.GetState()["generation"];
    xf->Dispose();
    EXPECT_EQ(xf->GetCommitState()["nativeRevision"], before["nativeRevision"]);
    EXPECT_EQ(xf->GetCommitState()["nativeSequence"], before["nativeSequence"]);
    EXPECT_EQ(xf->GetCommitState()["initialized"], false);
    EXPECT_EQ(xf->GetCommitState()["surfaceStatus"], "disposed");
    EXPECT_EQ(xf->GetDiagnosticsState()["elementCount"], 0);
    EXPECT_EQ(xf->GetDiagnosticsState()["hierarchyCount"], 1);
    EXPECT_EQ(xf->m_frameScheduler.GetState()["ownerCount"], 0);
    EXPECT_EQ(xf->m_frameScheduler.GetStatus(), xframes::FrameScheduler::Status::Disposed);
    EXPECT_EQ(xf->GetDiagnosticsFrame()["resourceState"]["queuedPrefetchEvents"], 0);
    EXPECT_FALSE(xf->DeliverElementInternalOp(3, json{{"op", "redraw"}}));
    late(); xf->FlushResourceEvents(); xf->Dispose();
    EXPECT_EQ(xf->m_frameScheduler.GetState()["generation"], generation);
    auto result = xf->ApplyCommit(Wire().dump());
    ASSERT_TRUE(result.error); EXPECT_EQ(result.status, "rejected");
    EXPECT_EQ(result.error->code, "runtime_disposed");
    EXPECT_EQ(result.nativeRevision, std::stoull(before["nativeRevision"].get<std::string>()));
    EXPECT_FALSE(xf->Render(900, 700));
}

TEST_F(XFramesQueueTest, RendererCleanupIsPolymorphicAndIdempotent) {
    ImGuiRenderer* base = renderer.get();
    base->CleanUp();
    EXPECT_EQ(ImPlot::GetCurrentContext(), nullptr);
    EXPECT_EQ(renderer->m_imGuiCtx, nullptr);
    EXPECT_EQ(xf->GetCommitState()["surfaceStatus"], "disposed");
    EXPECT_TRUE(base->GetAvailableFonts().empty());
    base->CleanUp();
    EXPECT_EQ(base->GetResourceDiagnostics()["liveTextures"], 0);
}

// xframes-core#45 and #75: a log view starts with its first line, keeps only the last linesLimit lines,
// which a patch can change, and takes its text only through SetLogText and AppendLogText: it has no
// widget operations, and core no longer looks for a textLogOperations feature.
TEST_F(XFramesQueueTest, TextLogLinesLimitAndNoOperations) {
    const auto features = xf->GetCommitState()["commitFeatures"];
    EXPECT_EQ(std::find(features.begin(), features.end(), "textLogOperations"), features.end());
    Publish({{0, {1}}, {1, {2}}, {2, {}}}, {Create(2, "clipped-multi-line-text-renderer", {{"numberOfLines", 4}, {"linesLimit", 3}})});
    const auto state = [this] { return Node(xf->GetDiagnosticsState(), 2)["state"]; };
    const auto append = [this](const std::string& text) { xf->AppendLogText(2, text.data(), text.size()); };
    const auto set = [this](const std::string& text) { xf->SetLogText(2, text.data(), text.size()); };
    EXPECT_EQ(state()["lineCount"], 1);
    EXPECT_EQ(state()["byteCount"], 0);
    append("first");
    EXPECT_EQ(state()["lineCount"], 1);
    EXPECT_EQ(state()["lastLine"], "first");
    append("\nsecond\nthird");
    EXPECT_EQ(state()["lineCount"], 3);
    append("\nfourth");
    EXPECT_EQ(state()["lineCount"], 3);
    EXPECT_EQ(state()["byteCount"], std::string("second\nthird\nfourth").size());
    EXPECT_EQ(state()["lastLine"], "fourth");
    Publish({{0, {1}}, {1, {2}}, {2, {}}}, {Patch(2, {{"linesLimit", 1}})});
    EXPECT_EQ(state()["lineCount"], 1);
    EXPECT_EQ(state()["byteCount"], std::string("fourth").size());
    set("a\nb");
    EXPECT_EQ(state()["lineCount"], 1);
    EXPECT_EQ(state()["lastLine"], "b");
    Publish({{0, {1}}, {1, {2}}, {2, {}}}, {Patch(2, {{"linesLimit", 0}})});
    set("x\ny\nz");
    EXPECT_EQ(state()["lineCount"], 3);
    Internal(2, {{"op", "appendText"}, {"text", "\nignored"}});
    Internal(2, {{"op", "setText"}, {"text", "ignored"}});
    EXPECT_EQ(state()["lineCount"], 3);
    EXPECT_EQ(state()["lastLine"], "z");
    Reject(Wire({{0, {1}}, {1, {2}}, {2, {}}}, {Patch(2, {{"linesLimit", -1}})}), "invalid_props");
    Frame();
}

// xframes-core#75: log text arrives through SetLogText and AppendLogText, which take bytes and a length,
// parse nothing, keep NULs, respect linesLimit, and refuse an unknown node or one that is not a log view.
TEST_F(XFramesQueueTest, LogTextEntryPoints) {
    Publish({{0, {1}}, {1, {2, 3}}, {2, {}}, {3, {}}},
        {Create(2, "clipped-multi-line-text-renderer", {{"numberOfLines", 4}, {"linesLimit", 3}}),
         Create(3, "unformatted-text", {{"text", "not a log"}})});
    const auto state = [this] { return Node(xf->GetDiagnosticsState(), 2)["state"]; };
    const std::string first = "first";
    xf->AppendLogText(2, first.data(), first.size());
    EXPECT_EQ(state()["lineCount"], 1);
    EXPECT_EQ(state()["lastLine"], "first");
    const std::string more = "\nsecond\nthird\nfourth";
    xf->AppendLogText(2, more.data(), more.size());
    EXPECT_EQ(state()["lineCount"], 3);
    EXPECT_EQ(state()["lastLine"], "fourth");
    EXPECT_EQ(state()["byteCount"], std::string("second\nthird\nfourth").size());
    const std::string withNul("a\0b\nc", 5);
    xf->SetLogText(2, withNul.data(), withNul.size());
    EXPECT_EQ(state()["lineCount"], 2);
    EXPECT_EQ(state()["byteCount"], 5);
    EXPECT_EQ(state()["lastLine"], "c");
    xf->AppendLogText(2, nullptr, 0);
    EXPECT_EQ(state()["byteCount"], 5);
    xf->SetLogText(2, nullptr, 0);
    EXPECT_EQ(state()["lineCount"], 1);
    EXPECT_EQ(state()["byteCount"], 0);
    EXPECT_THROW(xf->AppendLogText(3, first.data(), first.size()), std::invalid_argument);
    EXPECT_THROW(xf->SetLogText(3, first.data(), first.size()), std::invalid_argument);
    EXPECT_THROW(xf->AppendLogText(99, first.data(), first.size()), std::invalid_argument);
    EXPECT_EQ(Node(xf->GetDiagnosticsState(), 3)["type"], "unformatted-text");
    Frame();
}

// xframes-core#78 (ADR 0018): a line plot's points arrive through SetPlotPoints and AppendPlotPoints, a
// series index and x, y pairs, never as widget operations. A series keeps its newest dataPointsLimit
// points, trimmed once per call. An unknown node, one that is not a line plot, a series index it does not
// have and a null pointer with points are refused before anything changes.
TEST_F(XFramesQueueTest, PlotPointsEntryPoints) {
    // lineSeriesByPosition said how setData treated a null series; there is no setData now.
    const auto features = xf->GetCommitState()["commitFeatures"];
    EXPECT_EQ(std::find(features.begin(), features.end(), "lineSeriesByPosition"), features.end());
    const json series = json::array({{{"label", "A"}}, {{"label", "B"}}});
    Publish({{0, {1}}, {1, {2, 3}}, {2, {}}, {3, {}}},
        {Create(2, "plot-line", {{"series", series}, {"dataPointsLimit", 4}}), Create(3, "plot-bar")});
    const auto at = [this](int index) { return Node(xf->GetDiagnosticsState(), 2)["state"]["series"][index]; };
    const auto expect = [&](int index, int count, json firstX, json lastX) {
        EXPECT_EQ(at(index), (json{{"label", index == 0 ? "A" : "B"}, {"count", count}, {"firstX", firstX}, {"lastX", lastX}})) << index;
    };
    const auto pairs = [](int from, int count) {
        std::vector<double> xy;
        for (int i = from; i < from + count; ++i) { xy.push_back(i); xy.push_back(i * 10.0); }
        return xy;
    };
    const auto set = [this](int index, const std::vector<double>& xy) { xf->SetPlotPoints(2, index, xy.data(), xy.size() / 2); };
    const auto append = [this](int index, const std::vector<double>& xy) { xf->AppendPlotPoints(2, index, xy.data(), xy.size() / 2); };

    set(0, pairs(0, 2));
    expect(0, 2, 0, 1);
    expect(1, 0, nullptr, nullptr);
    append(1, pairs(10, 3));
    expect(1, 3, 10, 12);
    expect(0, 2, 0, 1);
    // At the limit: a batch that passes it drops the oldest once; one larger than it keeps its own newest.
    append(1, pairs(13, 3));
    expect(1, 4, 12, 15);
    append(1, pairs(20, 6));
    expect(1, 4, 22, 25);
    set(0, pairs(30, 5));
    expect(0, 4, 31, 34);
    append(0, pairs(40, 1));
    expect(0, 4, 32, 40);
    EXPECT_EQ(Node(xf->GetDiagnosticsState(), 2)["state"]["pointCount"], 8);
    // Each point is a pair, x then y.
    const std::vector<double> one = {7.5, -2.25};
    set(1, one);
    expect(1, 1, 7.5, 7.5);
    // No points: append changes nothing, set clears; a null pointer is allowed with none.
    xf->AppendPlotPoints(2, 1, nullptr, 0);
    expect(1, 1, 7.5, 7.5);
    xf->SetPlotPoints(2, 1, nullptr, 0);
    expect(1, 0, nullptr, nullptr);

    // The point widget operations are gone; the axis ones stay.
    for (const auto& op : {json{{"op", "appendData"}, {"x", 1}, {"y", 1}},
                           json{{"op", "appendSeriesData"}, {"seriesIndex", 0}, {"x", 1}, {"y", 1}},
                           json{{"op", "setData"}, {"series", json::array({json{{"data", json::array({{{"x", 1}, {"y", 1}}})}}})}},
                           json{{"op", "resetData"}}}) {
        Internal(2, op);
    }
    expect(0, 4, 32, 40);
    expect(1, 0, nullptr, nullptr);

    const auto xy = pairs(0, 1);
    EXPECT_THROW(xf->AppendPlotPoints(99, 0, xy.data(), 1), std::invalid_argument);
    EXPECT_THROW(xf->SetPlotPoints(3, 0, xy.data(), 1), std::invalid_argument);
    EXPECT_THROW(xf->AppendPlotPoints(2, 2, xy.data(), 1), std::invalid_argument);
    EXPECT_THROW(xf->SetPlotPoints(2, -1, xy.data(), 1), std::invalid_argument);
    EXPECT_THROW(xf->AppendPlotPoints(2, 0, nullptr, 1), std::invalid_argument);
    EXPECT_THROW(xf->SetPlotPoints(2, 0, nullptr, 1), std::invalid_argument);
    expect(0, 4, 32, 40);
    EXPECT_EQ(Node(xf->GetDiagnosticsState(), 3)["type"], "plot-bar");
    Frame();

    // A quarantined surface refuses points.
    OnButtonCreate([] { throw std::runtime_error("injected constructor failure"); });
    const auto failed = xf->ApplyCommit(Wire({{0, {1}}, {1, {2, 3, 4}}, {2, {}}, {3, {}}, {4, {}}}, {Create(4, "di-button", {{"label", "fail"}})}).dump());
    ASSERT_EQ(xf->GetCommitState()["surfaceStatus"], "quarantined") << failed.status;
    EXPECT_THROW(xf->SetPlotPoints(2, 0, xy.data(), 1), std::invalid_argument);
    EXPECT_THROW(xf->AppendPlotPoints(2, 0, xy.data(), 1), std::invalid_argument);
}

// xframes-core#79 (ADR 0018): a scatter plot's points arrive through the same entry points as series 0,
// its only series, and are trimmed to its newest dataPointsLimit points once per call. Its point widget
// operations are gone; setAxesAutoFit stays.
TEST_F(XFramesQueueTest, PlotScatterPointsEntryPoints) {
    Publish({{0, {1}}, {1, {2}}, {2, {}}}, {Create(2, "plot-scatter", {{"dataPointsLimit", 4}})});
    const auto expect = [this](int count, json firstX, json lastX) {
        const auto state = Node(xf->GetDiagnosticsState(), 2)["state"];
        EXPECT_EQ(state["pointCount"], count);
        EXPECT_EQ(state["firstX"], firstX);
        EXPECT_EQ(state["lastX"], lastX);
    };
    const auto pairs = [](int from, int count) {
        std::vector<double> xy;
        for (int i = from; i < from + count; ++i) { xy.push_back(i); xy.push_back(i * 10.0); }
        return xy;
    };
    const auto set = [this](const std::vector<double>& xy) { xf->SetPlotPoints(2, 0, xy.data(), xy.size() / 2); };
    const auto append = [this](const std::vector<double>& xy) { xf->AppendPlotPoints(2, 0, xy.data(), xy.size() / 2); };

    expect(0, nullptr, nullptr);
    set(pairs(0, 2));
    expect(2, 0, 1);
    append(pairs(2, 1));
    expect(3, 0, 2);
    // At the limit: a batch that passes it drops the oldest once; one larger than it keeps its own newest.
    append(pairs(3, 3));
    expect(4, 2, 5);
    append(pairs(10, 6));
    expect(4, 12, 15);
    set(pairs(20, 5));
    expect(4, 21, 24);
    // No points: append changes nothing, set clears.
    xf->AppendPlotPoints(2, 0, nullptr, 0);
    expect(4, 21, 24);
    xf->SetPlotPoints(2, 0, nullptr, 0);
    expect(0, nullptr, nullptr);
    set(pairs(30, 1));

    // The point widget operations are gone.
    for (const auto& op : {json{{"op", "appendData"}, {"x", 1}, {"y", 1}},
                           json{{"op", "setData"}, {"data", json::array({{{"x", 1}, {"y", 1}}})}},
                           json{{"op", "resetData"}}}) {
        Internal(2, op);
    }
    expect(1, 30, 30);

    // A scatter plot has series 0 only.
    const auto xy = pairs(0, 1);
    EXPECT_THROW(xf->AppendPlotPoints(2, 1, xy.data(), 1), std::invalid_argument);
    EXPECT_THROW(xf->SetPlotPoints(2, -1, xy.data(), 1), std::invalid_argument);
    EXPECT_THROW(xf->AppendPlotPoints(2, 0, nullptr, 1), std::invalid_argument);
    expect(1, 30, 30);
    Frame();
}
