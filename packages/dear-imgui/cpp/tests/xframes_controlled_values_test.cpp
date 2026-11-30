// Controlled values (ADR 0011 in xframes-core): eventsApplied, and the widgets that show a user edit until the application has seen it.
#include "xframes_test_support.h"
#include <imgui_internal.h>

// Controlled values: a commit's eventsApplied names the last widget event the
// application had applied. An element edited after it keeps what the user typed;
// any other shows the committed value, even when the commit does not patch it.
namespace {
json Applied(json wire, uint64_t events) { wire["eventsApplied"] = std::to_string(events); return wire; }
}
TEST_F(XFramesTest, ControlledValuesAreAdvertisedAndEventsAreNumbered) {
    const auto features = xf->GetCommitState()["commitFeatures"];
    EXPECT_NE(std::find(features.begin(), features.end(), "controlledValues"), features.end());
    EXPECT_EQ(xf->LastEventSequence(), 0u);
    EXPECT_EQ(xf->NoteWidgetEvent(0), 1u);
    EXPECT_EQ(xf->NoteWidgetEvent(7), 2u);
    EXPECT_EQ(xf->LastEventSequence(), 2u);
    auto leadingZero = Wire(); leadingZero["eventsApplied"] = "01";
    Reject(leadingZero, "invalid_field");
    auto number = Wire(); number["eventsApplied"] = 3;
    Reject(number, "invalid_field");
}
TEST_F(XFramesTest, ControlledValueIsShownWithoutUnacknowledgedEdits) {
    const auto text = [&] { return static_cast<InputText*>(ElementAt(1))->m_value; };
    auto created = xf->ApplyCommit(Applied(Wire({{0, {1}}, {1, {}}}, {Create(1, "input-text", {{"value", "a"}})}), 0).dump());
    ASSERT_EQ(created.status, "applied") << created.ToJson();
    EXPECT_EQ(text(), "a");
    // Nobody edited it: a patch is shown at once.
    ASSERT_EQ(xf->ApplyCommit(Applied(Wire({{0, {1}}, {1, {}}}, {Patch(1, {{"value", "x"}})}), 0).dump()).status, "applied");
    EXPECT_EQ(text(), "x");
    EXPECT_EQ(ElementAt(1)->m_committedControlled, (json{{"value", "x"}}));
}
TEST_F(XFramesTest, EditAfterEventsAppliedKeepsTheUsersValueUntilAcknowledged) {
    const auto input = [&] { return static_cast<InputText*>(ElementAt(1)); };
    ASSERT_EQ(xf->ApplyCommit(Applied(Wire({{0, {1}}, {1, {}}}, {Create(1, "input-text", {{"value", ""}})}), 0).dump()).status, "applied");
    // The user types "a" (event 1), then "ab" (event 2). A commit built after event 1 crosses event 2.
    input()->SetValue("a"); const auto first = xf->NoteWidgetEvent(1);
    input()->SetValue("ab"); const auto second = xf->NoteWidgetEvent(1);
    ASSERT_EQ(xf->ApplyCommit(Applied(Wire({{0, {1}}, {1, {}}}, {Patch(1, {{"value", "a"}})}), first).dump()).status, "applied");
    EXPECT_EQ(input()->m_value, "ab");
    EXPECT_EQ(input()->m_committedControlled["value"], "a");
    // The model rejected "ab" and kept "a": a commit acknowledging event 2, with no patch, restores it.
    ASSERT_EQ(xf->ApplyCommit(Applied(Wire({{0, {1}}, {1, {}}}), second).dump()).status, "applied");
    EXPECT_EQ(input()->m_value, "a");
    EXPECT_TRUE(input()->m_reloadEditBuffer);
    // Settled: with no new edit, a commit that does not touch it leaves it alone.
    input()->m_value = "untouched";
    ASSERT_EQ(xf->ApplyCommit(Applied(Wire({{0, {1}}, {1, {}}}), second).dump()).status, "applied");
    EXPECT_EQ(input()->m_value, "untouched");
}
TEST_F(XFramesTest, ControlledValuesWithoutEventsAppliedAreIgnoredAsBefore) {
    Publish({{0, {1}}, {1, {}}}, {Create(1, "input-text", {{"value", "a"}})});
    EXPECT_EQ(static_cast<InputText*>(ElementAt(1))->m_value, "");
    Publish({{0, {1}}, {1, {}}}, {Patch(1, {{"value", "b"}})});
    EXPECT_EQ(static_cast<InputText*>(ElementAt(1))->m_value, "");
    EXPECT_TRUE(ElementAt(1)->m_committedControlled.empty());
}
TEST_F(XFramesTest, DestroyingAnElementForgetsItsUnacknowledgedEdit) {
    ASSERT_EQ(xf->ApplyCommit(Applied(Wire({{0, {1}}, {1, {}}}, {Create(1, "input-text", {{"value", "a"}})}), 0).dump()).status, "applied");
    xf->NoteWidgetEvent(1);
    ASSERT_EQ(xf->ApplyCommit(Applied(Wire(), 0).dump()).status, "applied");
    // The ID comes back for a new input: the old edit does not hold its value back.
    ASSERT_EQ(xf->ApplyCommit(Applied(Wire({{0, {1}}, {1, {}}}, {Create(1, "input-text", {{"value", "new"}})}), 0).dump()).status, "applied");
    EXPECT_EQ(static_cast<InputText*>(ElementAt(1))->m_value, "new");
}

namespace {
XFrames* g_clickedView = nullptr;
std::vector<uint64_t> g_clickSequences;
// As the C library queues a click: the event is numbered for the element it names.
void NoteClick(int id) { g_clickSequences.push_back(g_clickedView->NoteWidgetEvent(id)); }
}

class TreeNodeFrameTest : public XFramesQueueTest {
protected:
    // The tree node is 2, the only child of the root; its child is the text 3.
    void Commit(std::initializer_list<json> operations, std::optional<uint64_t> events) {
        auto wire = Wire({{0, {1}}, {1, {2}}, {2, {3}}, {3, {}}}, operations);
        if (events) wire = Applied(wire, *events);
        const auto result = xf->ApplyCommit(wire.dump());
        ASSERT_EQ(result.status, "applied") << result.ToJson();
    }
    void CreateNode(json props, std::optional<uint64_t> events) {
        Commit({Create(2, "tree-node", props), Create(3, "unformatted-text", {{"text", "child"}})}, events);
    }
    TreeNode* Node() { return static_cast<TreeNode*>(ElementAt(2)); }
    void Frames(int count = 3) {
        for (int i = 0; i < count; ++i) { xf->m_frameScheduler.Invalidate(xframes::FrameReason::Imperative); ASSERT_TRUE(xf->Render(900, 700)); }
    }
    bool ChildShown() { return YGNodeStyleGetDisplay(ElementAt(3)->m_layoutNode->m_node) != YGDisplayNone; }
    // Presses and releases the mouse on the node's header line, where ImGui draws it.
    void ClickHeader() {
        ImVec2 at(0, 0);
        for (int id : {1, 2}) {
            at.x += YGNodeLayoutGetLeft(ElementAt(id)->m_layoutNode->m_node);
            at.y += YGNodeLayoutGetTop(ElementAt(id)->m_layoutNode->m_node);
        }
        auto& io = ImGui::GetIO();
        io.AddMousePosEvent(at.x + 40, at.y + ImGui::GetFontSize() / 2); Frames(1);
        io.AddMouseButtonEvent(0, true); Frames(1);
        io.AddMouseButtonEvent(0, false); Frames(1);
        io.AddMousePosEvent(-FLT_MAX, -FLT_MAX); Frames();
    }
    void SetUp() override {
        XFramesQueueTest::SetUp();
        g_clickedView = xf.get(); g_clickSequences.clear();
        xf->m_onClick = NoteClick;
    }
};

// A controlled tree node (ADR 0011 in xframes-core): a click is the user's edit. The node shows it
// toggled, open and selected, until a commit says the application has seen the click. It then
// shows the committed values, whether the application took the edit or not.
TEST_F(TreeNodeFrameTest, ControlledTreeNodeShowsAClickUntilTheApplicationHasSeenIt) {
    CreateNode({{"itemId", "a"}, {"label", "Node"}, {"selectable", true}, {"open", false}, {"selected", false}}, 0);
    Frames();
    EXPECT_FALSE(ChildShown()) << "a closed node hides its child";
    ClickHeader();
    ASSERT_EQ(g_clickSequences.size(), 1u) << "the click is reported once";
    EXPECT_EQ(Node()->m_open, true) << "the click shows the node open at once";
    EXPECT_EQ(Node()->m_selected, true) << "and selected";
    EXPECT_TRUE(ChildShown());

    // A commit built before the application saw the click does not undo it.
    Commit({Patch(2, {{"label", "Renamed"}, {"open", false}, {"selected", false}})}, g_clickSequences[0] - 1);
    Frames();
    EXPECT_EQ(Node()->m_open, true);
    EXPECT_EQ(Node()->m_selected, true);
    EXPECT_TRUE(ChildShown());

    // The application takes the click.
    Commit({Patch(2, {{"open", true}, {"selected", true}})}, g_clickSequences[0]);
    Frames();
    EXPECT_EQ(Node()->m_open, true);
    EXPECT_TRUE(ChildShown());

    // A second click, which the application rejects: shown closed until the application has
    // seen it, then open again although the commit carries no patch.
    ClickHeader();
    ASSERT_EQ(g_clickSequences.size(), 2u);
    EXPECT_EQ(Node()->m_open, false);
    EXPECT_EQ(Node()->m_selected, false);
    EXPECT_FALSE(ChildShown());
    Commit({}, g_clickSequences[1]);
    Frames();
    EXPECT_EQ(Node()->m_open, true) << "a rejected click is undone once the application has seen it";
    EXPECT_EQ(Node()->m_selected, true);
    EXPECT_TRUE(ChildShown());

    // With no edit pending, the application's change is shown at once.
    Commit({Patch(2, {{"open", false}, {"selected", false}})}, g_clickSequences[1]);
    EXPECT_EQ(Node()->m_open, false);
    EXPECT_EQ(Node()->m_selected, false);
}

// A node that is not selectable is never shown selected, by a click or by the application.
TEST_F(TreeNodeFrameTest, ControlledTreeNodeThatIsNotSelectableIsNeverSelected) {
    CreateNode({{"itemId", "a"}, {"label", "Node"}, {"selectable", false}, {"open", false}, {"selected", false}}, 0);
    Frames();
    ClickHeader();
    ASSERT_EQ(g_clickSequences.size(), 1u);
    EXPECT_EQ(Node()->m_open, true);
    EXPECT_NE(Node()->m_selected, std::optional<bool>(true));
    Commit({Patch(2, {{"selected", true}})}, g_clickSequences[0]);
    EXPECT_NE(Node()->m_selected, std::optional<bool>(true));
}

// A patch of leaf turns an open node into a leaf, which shows nothing below it, and back.
TEST_F(TreeNodeFrameTest, PatchingLeafTurnsANodeIntoALeafAndBack) {
    CreateNode({{"itemId", "a"}, {"label", "Node"}, {"selectable", false}, {"open", true}, {"selected", false}, {"leaf", false}}, 0);
    Frames();
    EXPECT_TRUE(ChildShown());
    Commit({Patch(2, {{"leaf", true}})}, 0);
    Frames();
    EXPECT_TRUE(Node()->m_leaf);
    EXPECT_FALSE(ChildShown()) << "a leaf shows nothing below it";
    Commit({Patch(2, {{"leaf", false}})}, 0);
    Frames();
    EXPECT_TRUE(ChildShown());
}

// Without eventsApplied, open and selected props hold as before: a click only reports.
TEST_F(TreeNodeFrameTest, TreeNodePropsWithoutEventsAppliedHoldAsBefore) {
    CreateNode({{"itemId", "a"}, {"label", "Node"}, {"selectable", true}, {"open", false}, {"selected", false}}, std::nullopt);
    Frames();
    ClickHeader();
    ASSERT_EQ(g_clickSequences.size(), 1u);
    EXPECT_EQ(Node()->m_open, false);
    EXPECT_EQ(Node()->m_selected, false);
    EXPECT_FALSE(ChildShown());
    EXPECT_TRUE(Node()->m_committedControlled.empty());
}

namespace {
// As the C library queues a boolean change: the event is numbered for the element it names.
std::vector<uint64_t> g_toggleSequences;
void NoteToggle(int id, bool) { g_toggleSequences.push_back(g_clickedView->NoteWidgetEvent(id)); }
}

class CheckboxFrameTest : public XFramesQueueTest {
protected:
    // The checkbox is 2, the only child of the root.
    void Commit(std::initializer_list<json> operations, std::optional<uint64_t> events) {
        auto wire = Wire({{0, {1}}, {1, {2}}, {2, {}}}, operations);
        if (events) wire = Applied(wire, *events);
        const auto result = xf->ApplyCommit(wire.dump());
        ASSERT_EQ(result.status, "applied") << result.ToJson();
    }
    Checkbox* Box() { return static_cast<Checkbox*>(ElementAt(2)); }
    void Frames(int count = 3) {
        for (int i = 0; i < count; ++i) { xf->m_frameScheduler.Invalidate(xframes::FrameReason::Imperative); ASSERT_TRUE(xf->Render(900, 700)); }
    }
    // Presses and releases the mouse on the checkbox's square, where ImGui draws it.
    void ClickBox() {
        ImVec2 at(0, 0);
        for (int id : {1, 2}) {
            at.x += YGNodeLayoutGetLeft(ElementAt(id)->m_layoutNode->m_node);
            at.y += YGNodeLayoutGetTop(ElementAt(id)->m_layoutNode->m_node);
        }
        const float half = ImGui::GetFrameHeight() / 2;
        auto& io = ImGui::GetIO();
        io.AddMousePosEvent(at.x + half, at.y + half); Frames(1);
        io.AddMouseButtonEvent(0, true); Frames(1);
        io.AddMouseButtonEvent(0, false); Frames(1);
        io.AddMousePosEvent(-FLT_MAX, -FLT_MAX); Frames();
    }
    void SetUp() override {
        XFramesQueueTest::SetUp();
        g_clickedView = xf.get(); g_toggleSequences.clear();
        xf->m_onBooleanValueChange = NoteToggle;
    }
};

// A controlled checkbox (ADR 0011 in xframes-core): a click is the user's edit. The checkbox shows
// it toggled until a commit says the application has seen the click, and then shows the committed
// value, whether the application took the edit or not.
TEST_F(CheckboxFrameTest, ControlledCheckboxShowsAClickUntilTheApplicationHasSeenIt) {
    Commit({Create(2, "checkbox", {{"label", "Wrap"}, {"checked", false}})}, 0);
    Frames();
    EXPECT_FALSE(Box()->m_checked);
    ClickBox();
    ASSERT_EQ(g_toggleSequences.size(), 1u) << "the click is reported once";
    EXPECT_TRUE(Box()->m_checked) << "the click shows the checkbox checked at once";

    // A commit built before the application saw the click does not undo it.
    Commit({Patch(2, {{"label", "Wrap lines"}, {"checked", false}})}, g_toggleSequences[0] - 1);
    Frames();
    EXPECT_TRUE(Box()->m_checked);
    EXPECT_EQ(Box()->m_label, "Wrap lines");

    // The application takes the click.
    Commit({Patch(2, {{"checked", true}})}, g_toggleSequences[0]);
    Frames();
    EXPECT_TRUE(Box()->m_checked);

    // A second click, which the application rejects: shown unchecked until the application has
    // seen it, then checked again although the commit carries no patch.
    ClickBox();
    ASSERT_EQ(g_toggleSequences.size(), 2u);
    EXPECT_FALSE(Box()->m_checked);
    Commit({}, g_toggleSequences[1]);
    Frames();
    EXPECT_TRUE(Box()->m_checked) << "a rejected click is undone once the application has seen it";

    // With no edit pending, the application's change is shown at once.
    Commit({Patch(2, {{"checked", false}})}, g_toggleSequences[1]);
    EXPECT_FALSE(Box()->m_checked);
}

// Without eventsApplied, checked set by props holds as a plain property: created and patched.
TEST_F(CheckboxFrameTest, CheckboxCheckedWithoutEventsAppliedIsAProperty) {
    Commit({Create(2, "checkbox", {{"label", "Wrap"}, {"checked", true}})}, std::nullopt);
    EXPECT_TRUE(Box()->m_checked);
    Commit({Patch(2, {{"checked", false}})}, std::nullopt);
    EXPECT_FALSE(Box()->m_checked);
    EXPECT_TRUE(Box()->m_committedControlled.empty());
    // defaultChecked still seeds a checkbox created without checked.
    ASSERT_EQ(xf->ApplyCommit(Wire({{0, {1}}, {1, {}}}).dump()).status, "applied");
    Commit({Create(2, "checkbox", {{"label", "Other"}, {"defaultChecked", true}})}, std::nullopt);
    EXPECT_TRUE(Box()->m_checked);
}

namespace {
// As the C library queues a combo change: the event is numbered for the element it names.
std::vector<uint64_t> g_pickSequences;
std::vector<int> g_pickedIndexes;
void NotePick(int id, int index) { g_pickSequences.push_back(g_clickedView->NoteWidgetEvent(id)); g_pickedIndexes.push_back(index); }
}

class ComboFrameTest : public XFramesQueueTest {
protected:
    // The combo is 2, the only child of the root.
    void Commit(std::initializer_list<json> operations, std::optional<uint64_t> events) {
        auto wire = Wire({{0, {1}}, {1, {2}}, {2, {}}}, operations);
        if (events) wire = Applied(wire, *events);
        const auto result = xf->ApplyCommit(wire.dump());
        ASSERT_EQ(result.status, "applied") << result.ToJson();
    }
    Combo* Box() { return static_cast<Combo*>(ElementAt(2)); }
    void Frames(int count = 3) {
        for (int i = 0; i < count; ++i) { xf->m_frameScheduler.Invalidate(xframes::FrameReason::Imperative); ASSERT_TRUE(xf->Render(900, 700)); }
    }
    void Click(ImVec2 at) {
        auto& io = ImGui::GetIO();
        io.AddMousePosEvent(at.x, at.y); Frames(1);
        io.AddMouseButtonEvent(0, true); Frames(1);
        io.AddMouseButtonEvent(0, false); Frames(1);
        io.AddMousePosEvent(-FLT_MAX, -FLT_MAX); Frames();
    }
    // Opens the combo with a click on its frame, then clicks option n where ImGui draws it in the
    // combo's popup: one line per option, the item spacing between them.
    void Pick(int n) {
        ImVec2 at(0, 0);
        for (int id : {1, 2}) {
            at.x += YGNodeLayoutGetLeft(ElementAt(id)->m_layoutNode->m_node);
            at.y += YGNodeLayoutGetTop(ElementAt(id)->m_layoutNode->m_node);
        }
        Click(ImVec2(at.x + 10, at.y + ImGui::GetFrameHeight() / 2));
        const ImGuiContext& g = *ImGui::GetCurrentContext();
        ASSERT_FALSE(g.OpenPopupStack.empty()) << "the click opens the combo";
        const ImGuiWindow* popup = g.OpenPopupStack.back().Window;
        ASSERT_NE(popup, nullptr);
        const auto start = popup->DC.CursorStartPos;
        Click(ImVec2(start.x + 5, start.y + n * (g.FontSize + g.Style.ItemSpacing.y) + g.FontSize / 2));
        EXPECT_TRUE(g.OpenPopupStack.empty()) << "picking an option closes the combo";
    }
    void SetUp() override {
        XFramesQueueTest::SetUp();
        g_clickedView = xf.get(); g_pickSequences.clear(); g_pickedIndexes.clear();
        xf->m_onComboChange = NotePick;
    }
};

// A controlled combo (ADR 0011 in xframes-core): picking an option is the user's edit. The combo
// shows it until a commit says the application has seen the pick, and then shows the committed
// selection, whether the application took the pick or not.
TEST_F(ComboFrameTest, ControlledComboShowsAPickUntilTheApplicationHasSeenIt) {
    const json options = {"Low", "Medium", "High"};
    Commit({Create(2, "combo", {{"placeholder", "Quality"}, {"options", options}, {"selectedIndex", -1}})}, 0);
    Frames();
    EXPECT_EQ(Box()->m_selectedIndex, -1);
    Pick(1);
    ASSERT_EQ(g_pickSequences.size(), 1u) << "the pick is reported once";
    EXPECT_EQ(g_pickedIndexes[0], 1);
    EXPECT_EQ(Box()->m_selectedIndex, 1) << "the pick is shown at once";

    // A commit built before the application saw the pick does not undo it.
    Commit({Patch(2, {{"placeholder", "Detail"}, {"selectedIndex", -1}})}, g_pickSequences[0] - 1);
    Frames();
    EXPECT_EQ(Box()->m_selectedIndex, 1);
    EXPECT_EQ(Box()->m_placeholder, "Detail");

    // The application takes the pick.
    Commit({Patch(2, {{"selectedIndex", 1}})}, g_pickSequences[0]);
    Frames();
    EXPECT_EQ(Box()->m_selectedIndex, 1);

    // A second pick, which the application rejects: shown until the application has seen it, then
    // the committed selection again although the commit carries no patch.
    Pick(2);
    ASSERT_EQ(g_pickSequences.size(), 2u);
    EXPECT_EQ(g_pickedIndexes[1], 2);
    EXPECT_EQ(Box()->m_selectedIndex, 2);
    Commit({}, g_pickSequences[1]);
    Frames();
    EXPECT_EQ(Box()->m_selectedIndex, 1) << "a rejected pick is undone once the application has seen it";

    // With no edit pending, the application's change is shown at once, back to the placeholder too.
    Commit({Patch(2, {{"selectedIndex", 0}})}, g_pickSequences[1]);
    EXPECT_EQ(Box()->m_selectedIndex, 0);
    Commit({Patch(2, {{"selectedIndex", -1}})}, g_pickSequences[1]);
    EXPECT_EQ(Box()->m_selectedIndex, -1);
}

// Without eventsApplied, selectedIndex set by props holds as a plain property: created and patched.
TEST_F(ComboFrameTest, ComboSelectedIndexWithoutEventsAppliedIsAProperty) {
    const json options = {"Low", "Medium", "High"};
    Commit({Create(2, "combo", {{"options", options}, {"selectedIndex", 2}})}, std::nullopt);
    EXPECT_EQ(Box()->m_selectedIndex, 2);
    Commit({Patch(2, {{"selectedIndex", -1}})}, std::nullopt);
    EXPECT_EQ(Box()->m_selectedIndex, -1);
    EXPECT_TRUE(Box()->m_committedControlled.empty());
    // initialSelectedIndex still seeds a combo created without selectedIndex.
    ASSERT_EQ(xf->ApplyCommit(Wire({{0, {1}}, {1, {}}}).dump()).status, "applied");
    Commit({Create(2, "combo", {{"options", options}, {"initialSelectedIndex", 1}})}, std::nullopt);
    EXPECT_EQ(Box()->m_selectedIndex, 1);
}

// selectedIndex is an option's index, or -1 for none.
TEST_F(XFramesQueueTest, ComboSelectedIndexMustBeAnIndexOrNone) {
    for (const json bad : {json(-2), json(1.5), json("1"), json(true)}) {
        SCOPED_TRACE(bad.dump());
        auto wire = Wire({{0, {1}}, {1, {2}}, {2, {}}}, {Create(2, "combo", {{"options", {"a"}}, {"selectedIndex", bad}})});
        EXPECT_EQ(xf->ApplyCommit(wire.dump()).status, "rejected");
    }
}

namespace {
// As the C library queues a number change: the event is numbered for the element it names.
std::vector<uint64_t> g_slideSequences;
std::vector<float> g_slidValues;
void NoteSlide(int id, float value) { g_slideSequences.push_back(g_clickedView->NoteWidgetEvent(id)); g_slidValues.push_back(value); }
}

class SliderFrameTest : public XFramesQueueTest {
protected:
    // The slider is 2, the only child of the root.
    void Commit(std::initializer_list<json> operations, std::optional<uint64_t> events) {
        auto wire = Wire({{0, {1}}, {1, {2}}, {2, {}}}, operations);
        if (events) wire = Applied(wire, *events);
        const auto result = xf->ApplyCommit(wire.dump());
        ASSERT_EQ(result.status, "applied") << result.ToJson();
    }
    Slider* Bar() { return static_cast<Slider*>(ElementAt(2)); }
    void Frames(int count = 3) {
        for (int i = 0; i < count; ++i) { xf->m_frameScheduler.Invalidate(xframes::FrameReason::Imperative); ASSERT_TRUE(xf->Render(900, 700)); }
    }
    // Presses and releases the mouse on the slider at one end of its frame, where ImGui draws it:
    // a press sets the value under the pointer, the minimum at the left end, the maximum at the right.
    void ClickEnd(bool right) { ClickAt(right ? 1.0f : 0.0f); }
    // Presses and releases the mouse at a fraction of the way along the slider's frame, 2 px inside
    // either end.
    void ClickAt(float fraction) {
        ImVec2 at(0, 0);
        for (int id : {1, 2}) {
            at.x += YGNodeLayoutGetLeft(ElementAt(id)->m_layoutNode->m_node);
            at.y += YGNodeLayoutGetTop(ElementAt(id)->m_layoutNode->m_node);
        }
        const float width = YGNodeLayoutGetWidth(ElementAt(2)->m_layoutNode->m_node);
        auto& io = ImGui::GetIO();
        io.AddMousePosEvent(at.x + 2 + (width - 4) * fraction, at.y + ImGui::GetFrameHeight() / 2); Frames(1);
        io.AddMouseButtonEvent(0, true); Frames(1);
        io.AddMouseButtonEvent(0, false); Frames(1);
        io.AddMousePosEvent(-FLT_MAX, -FLT_MAX); Frames();
    }
    void SetUp() override {
        XFramesQueueTest::SetUp();
        g_clickedView = xf.get(); g_slideSequences.clear(); g_slidValues.clear();
        xf->m_onNumericValueChange = NoteSlide;
    }
};

// A controlled slider (ADR 0011 in xframes-core): moving it is the user's edit. The slider shows
// the user's value until a commit says the application has seen it, and then shows the committed
// value, whether the application took the edit or not.
TEST_F(SliderFrameTest, ControlledSliderShowsAnEditUntilTheApplicationHasSeenIt) {
    Commit({Create(2, "slider", {{"min", 0}, {"max", 10}, {"value", 5}})}, 0);
    Frames();
    EXPECT_FLOAT_EQ(Bar()->m_value, 5.0f);
    ClickEnd(true);
    ASSERT_EQ(g_slideSequences.size(), 1u) << "the edit is reported once";
    EXPECT_FLOAT_EQ(g_slidValues[0], 10.0f);
    EXPECT_FLOAT_EQ(Bar()->m_value, 10.0f) << "the edit is shown at once";

    // A commit built before the application saw the edit does not undo it.
    Commit({Patch(2, {{"max", 20}, {"value", 5}})}, g_slideSequences[0] - 1);
    Frames();
    EXPECT_FLOAT_EQ(Bar()->m_value, 10.0f);
    EXPECT_FLOAT_EQ(Bar()->m_max, 20.0f);

    // The application takes the edit.
    Commit({Patch(2, {{"value", 10}})}, g_slideSequences[0]);
    Frames();
    EXPECT_FLOAT_EQ(Bar()->m_value, 10.0f);

    // A second edit, which the application rejects: shown until the application has seen it, then
    // the committed value again although the commit carries no patch.
    ClickEnd(false);
    ASSERT_EQ(g_slideSequences.size(), 2u);
    EXPECT_FLOAT_EQ(g_slidValues[1], 0.0f);
    EXPECT_FLOAT_EQ(Bar()->m_value, 0.0f);
    Commit({}, g_slideSequences[1]);
    Frames();
    EXPECT_FLOAT_EQ(Bar()->m_value, 10.0f) << "a rejected edit is undone once the application has seen it";

    // With no edit pending, the application's change is shown at once.
    Commit({Patch(2, {{"value", 2.5}})}, g_slideSequences[1]);
    EXPECT_FLOAT_EQ(Bar()->m_value, 2.5f);
}

// Without eventsApplied, value set by props holds as a plain property: created and patched. A
// patch also changes the slider's type.
TEST_F(SliderFrameTest, SliderValueWithoutEventsAppliedIsAProperty) {
    Commit({Create(2, "slider", {{"min", 0}, {"max", 10}, {"value", 7}})}, std::nullopt);
    EXPECT_FLOAT_EQ(Bar()->m_value, 7.0f);
    Commit({Patch(2, {{"value", 2}})}, std::nullopt);
    EXPECT_FLOAT_EQ(Bar()->m_value, 2.0f);
    EXPECT_TRUE(Bar()->m_committedControlled.empty());
    EXPECT_FALSE(Bar()->m_isAngle);
    Commit({Patch(2, {{"sliderType", "angle"}})}, std::nullopt);
    EXPECT_TRUE(Bar()->m_isAngle) << "a patch makes it an angle slider";
    Commit({Patch(2, {{"sliderType", "default"}})}, std::nullopt);
    EXPECT_FALSE(Bar()->m_isAngle) << "and back";
    // defaultValue still seeds a slider created without value.
    ASSERT_EQ(xf->ApplyCommit(Wire({{0, {1}}, {1, {}}}).dump()).status, "applied");
    Commit({Create(2, "slider", {{"defaultValue", 4}})}, std::nullopt);
    EXPECT_FLOAT_EQ(Bar()->m_value, 4.0f);
}

// decimalDigits is a slider's precision (#67 in xframes-core): ImGui rounds a moved value to the
// format it draws with, so a slider from 0 to 1 with no digits produces only 0 or 1, and with two
// digits a value between them in hundredths. A patch changes the digits.
TEST_F(SliderFrameTest, DecimalDigitsAreTheSlidersPrecision) {
    Commit({Create(2, "slider", {{"min", 0}, {"max", 1}, {"value", 0}})}, std::nullopt);
    Frames();
    ClickAt(0.7f);
    ASSERT_EQ(g_slidValues.size(), 1u);
    EXPECT_FLOAT_EQ(g_slidValues[0], 1.0f) << "with no digits the value is a whole number";

    Commit({Patch(2, {{"decimalDigits", 2}, {"value", 0}})}, std::nullopt);
    EXPECT_EQ(Bar()->m_decimalDigits, 2);
    Frames();
    ClickAt(0.7f);
    ASSERT_EQ(g_slidValues.size(), 2u);
    const float value = g_slidValues[1];
    EXPECT_GT(value, 0.0f);
    EXPECT_LT(value, 1.0f);
    EXPECT_NEAR(value * 100.0f, std::round(value * 100.0f), 1e-3f) << value << " is in hundredths";

    Commit({Patch(2, {{"decimalDigits", 0}})}, std::nullopt);
    EXPECT_EQ(Bar()->m_decimalDigits, 0) << "a patch sets the digits back";
}

// A slider is created with its digits, for either type; without them it has none.
TEST_F(SliderFrameTest, SliderIsCreatedWithItsDecimalDigits) {
    Commit({Create(2, "slider", {{"sliderType", "angle"}, {"decimalDigits", 3}})}, std::nullopt);
    EXPECT_EQ(Bar()->m_decimalDigits, 3);
    ASSERT_EQ(xf->ApplyCommit(Wire({{0, {1}}, {1, {}}}).dump()).status, "applied");
    Commit({Create(2, "slider", {{"max", 1}})}, std::nullopt);
    EXPECT_EQ(Bar()->m_decimalDigits, 0);
}

// A slider's digits are a whole number from 0 to 9, created or patched.
TEST_F(XFramesQueueTest, SliderDecimalDigitsAreAWholeNumberFromZeroToNine) {
    const auto create = [&](json digits) {
        return xf->ApplyCommit(Wire({{0, {1}}, {1, {2}}, {2, {}}}, {Create(2, "slider", {{"decimalDigits", digits}})}).dump()).status;
    };
    for (const json bad : {json(-1), json(10), json(1.5), json("2")}) {
        SCOPED_TRACE(bad.dump());
        EXPECT_EQ(create(bad), "rejected");
    }
    for (int digits = 0; digits <= 9; ++digits) {
        SCOPED_TRACE(digits);
        EXPECT_EQ(create(digits), "applied");
        ASSERT_EQ(xf->ApplyCommit(Wire({{0, {1}}, {1, {}}}).dump()).status, "applied");
    }
    ASSERT_EQ(create(2), "applied");
    for (const json bad : {json(-1), json(10), json(1.5), json("2")}) {
        SCOPED_TRACE(bad.dump());
        EXPECT_EQ(xf->ApplyCommit(Wire({{0, {1}}, {1, {2}}, {2, {}}}, {Patch(2, {{"decimalDigits", bad}})}).dump()).status, "rejected");
    }
}

// A slider's value and default value are numbers, and its type is default or angle.
TEST_F(XFramesQueueTest, SliderPropsMustBeNumbersAndAKnownType) {
    const auto commit = [&](json props) {
        return xf->ApplyCommit(Wire({{0, {1}}, {1, {2}}, {2, {}}}, {Create(2, "slider", props)}).dump()).status;
    };
    for (const json bad : {json("1"), json(true), json::array({1})}) {
        SCOPED_TRACE(bad.dump());
        EXPECT_EQ(commit({{"value", bad}}), "rejected");
        EXPECT_EQ(commit({{"defaultValue", bad}}), "rejected");
    }
    EXPECT_EQ(commit({{"sliderType", "radial"}}), "rejected");
    for (const char* known : {"default", "angle"}) {
        SCOPED_TRACE(known);
        EXPECT_EQ(commit({{"sliderType", known}, {"value", 1.5}}), "applied");
        ASSERT_EQ(xf->ApplyCommit(Wire({{0, {1}}, {1, {}}}).dump()).status, "applied");
    }
}

namespace {
// As the C library queues a change of several numbers: the event is numbered for the element it names.
std::vector<uint64_t> g_multiSlideSequences;
std::vector<std::vector<float>> g_multiSlidValues;
void NoteMultiSlide(int id, const float* values, int size) {
    g_multiSlideSequences.push_back(g_clickedView->NoteWidgetEvent(id));
    g_multiSlidValues.emplace_back(values, values + size);
}
}

class MultiSliderFrameTest : public XFramesQueueTest {
protected:
    // The multi-slider is 2, the only child of the root.
    void Commit(std::initializer_list<json> operations, std::optional<uint64_t> events) {
        auto wire = Wire({{0, {1}}, {1, {2}}, {2, {}}}, operations);
        if (events) wire = Applied(wire, *events);
        const auto result = xf->ApplyCommit(wire.dump());
        ASSERT_EQ(result.status, "applied") << result.ToJson();
    }
    MultiSlider* Bar() { return static_cast<MultiSlider*>(ElementAt(2)); }
    std::vector<float> Shown() { return Bar()->m_values; }
    void Frames(int count = 3) {
        for (int i = 0; i < count; ++i) { xf->m_frameScheduler.Invalidate(xframes::FrameReason::Imperative); ASSERT_TRUE(xf->Render(900, 700)); }
    }
    // Presses and releases the mouse 2 px inside the left end of the first slider, which sets it to
    // the minimum, or inside the right end of the last, which sets it to the maximum.
    void ClickEnd(bool right) {
        ImVec2 at(0, 0);
        for (int id : {1, 2}) {
            at.x += YGNodeLayoutGetLeft(ElementAt(id)->m_layoutNode->m_node);
            at.y += YGNodeLayoutGetTop(ElementAt(id)->m_layoutNode->m_node);
        }
        const float width = YGNodeLayoutGetWidth(ElementAt(2)->m_layoutNode->m_node);
        auto& io = ImGui::GetIO();
        io.AddMousePosEvent(right ? at.x + width - 2 : at.x + 2, at.y + ImGui::GetFrameHeight() / 2); Frames(1);
        io.AddMouseButtonEvent(0, true); Frames(1);
        io.AddMouseButtonEvent(0, false); Frames(1);
        io.AddMousePosEvent(-FLT_MAX, -FLT_MAX); Frames();
    }
    void SetUp() override {
        XFramesQueueTest::SetUp();
        g_clickedView = xf.get(); g_multiSlideSequences.clear(); g_multiSlidValues.clear();
        xf->m_onMultiValueChange = NoteMultiSlide;
    }
};

// A controlled multi-slider (ADR 0011 in xframes-core), as a slider: moving one of its sliders is
// the user's edit, shown until a commit says the application has seen it, after which the
// committed values are shown, whether the application took the edit or not.
TEST_F(MultiSliderFrameTest, ControlledMultiSliderShowsAnEditUntilTheApplicationHasSeenIt) {
    Commit({Create(2, "multi-slider", {{"min", 0}, {"max", 10}, {"numValues", 2}, {"values", {4, 6}}})}, 0);
    Frames();
    EXPECT_EQ(Shown(), (std::vector<float>{4, 6}));
    ClickEnd(true);
    ASSERT_EQ(g_multiSlideSequences.size(), 1u) << "the edit is reported once";
    EXPECT_EQ(g_multiSlidValues[0], (std::vector<float>{4, 10})) << "with every value";
    EXPECT_EQ(Shown(), (std::vector<float>{4, 10})) << "the edit is shown at once";

    // A commit built before the application saw the edit does not undo it.
    Commit({Patch(2, {{"max", 20}, {"values", {4, 6}}})}, g_multiSlideSequences[0] - 1);
    Frames();
    EXPECT_EQ(Shown(), (std::vector<float>{4, 10}));
    EXPECT_FLOAT_EQ(Bar()->m_max, 20.0f);

    // The application takes the edit.
    Commit({Patch(2, {{"values", {4, 10}}})}, g_multiSlideSequences[0]);
    Frames();
    EXPECT_EQ(Shown(), (std::vector<float>{4, 10}));

    // A second edit, which the application rejects: shown until the application has seen it, then
    // the committed values again although the commit carries no patch.
    ClickEnd(false);
    ASSERT_EQ(g_multiSlideSequences.size(), 2u);
    EXPECT_EQ(g_multiSlidValues[1], (std::vector<float>{0, 10}));
    EXPECT_EQ(Shown(), (std::vector<float>{0, 10}));
    Commit({}, g_multiSlideSequences[1]);
    Frames();
    EXPECT_EQ(Shown(), (std::vector<float>{4, 10})) << "a rejected edit is undone once the application has seen it";

    // With no edit pending, the application's change is shown at once, its number of values included.
    Commit({Patch(2, {{"numValues", 3}, {"values", {1, 2, 3}}})}, g_multiSlideSequences[1]);
    EXPECT_EQ(Shown(), (std::vector<float>{1, 2, 3}));
    EXPECT_EQ(Bar()->m_numValues, 3);
}

// Without eventsApplied, values set by props hold as a plain property, created and patched, and set
// the number of values. A patch of numValues alone keeps the values it can and adds zeros.
TEST_F(MultiSliderFrameTest, MultiSliderValuesWithoutEventsAppliedAreAProperty) {
    Commit({Create(2, "multi-slider", {{"values", {1.5, 2.5, 3.5}}})}, std::nullopt);
    EXPECT_EQ(Bar()->m_numValues, 3) << "values without numValues set how many there are";
    EXPECT_EQ(Shown(), (std::vector<float>{1.5, 2.5, 3.5}));
    Commit({Patch(2, {{"values", {7, 8}}})}, std::nullopt);
    EXPECT_EQ(Bar()->m_numValues, 2);
    EXPECT_EQ(Shown(), (std::vector<float>{7, 8}));
    EXPECT_TRUE(Bar()->m_committedControlled.empty());
    Commit({Patch(2, {{"numValues", 4}})}, std::nullopt);
    EXPECT_EQ(Shown(), (std::vector<float>{7, 8, 0, 0}));
    Commit({Patch(2, {{"numValues", 2}})}, std::nullopt);
    EXPECT_EQ(Shown(), (std::vector<float>{7, 8}));
    // defaultValues still seeds a multi-slider created without values.
    ASSERT_EQ(xf->ApplyCommit(Wire({{0, {1}}, {1, {}}}).dump()).status, "applied");
    Commit({Create(2, "multi-slider", {{"numValues", 2}, {"defaultValues", {3, 4}}})}, std::nullopt);
    EXPECT_EQ(Shown(), (std::vector<float>{3, 4}));
    ASSERT_EQ(xf->ApplyCommit(Wire({{0, {1}}, {1, {}}}).dump()).status, "applied");
    Commit({Create(2, "multi-slider", {{"numValues", 3}})}, std::nullopt);
    EXPECT_EQ(Shown(), (std::vector<float>{0, 0, 0})) << "and without either, every value is 0";
}

// A multi-slider's values are 2 to 4 numbers, as many as numValues when both are given.
TEST_F(XFramesQueueTest, MultiSliderValuesMustBeTwoToFourNumbers) {
    const auto create = [&](json props) {
        return xf->ApplyCommit(Wire({{0, {1}}, {1, {2}}, {2, {}}}, {Create(2, "multi-slider", props)}).dump()).status;
    };
    const auto clear = [&] { ASSERT_EQ(xf->ApplyCommit(Wire({{0, {1}}, {1, {}}}).dump()).status, "applied"); };
    for (const json bad : {json(1), json("1,2"), json::array({1}), json::array({1, 2, 3, 4, 5}),
                           json::array({1, "2"}), json::array({1, true}), json::array({1, json::array({2})})}) {
        SCOPED_TRACE(bad.dump());
        EXPECT_EQ(create({{"values", bad}}), "rejected");
    }
    EXPECT_EQ(create({{"numValues", 3}, {"values", {1, 2}}}), "rejected") << "as many as numValues";
    for (const json good : {json::array({1, 2}), json::array({1, 2.5, 3}), json::array({-1, 0, 1, 2})}) {
        SCOPED_TRACE(good.dump());
        EXPECT_EQ(create({{"numValues", good.size()}, {"values", good}}), "applied");
        clear();
    }
    ASSERT_EQ(create({{"values", {1, 2}}}), "applied");
    const auto patch = [&](json props) {
        return xf->ApplyCommit(Wire({{0, {1}}, {1, {2}}, {2, {}}}, {Patch(2, props)}).dump()).status;
    };
    EXPECT_EQ(patch({{"values", json::array({1})}}), "rejected");
    EXPECT_EQ(patch({{"numValues", 2}, {"values", {1, 2, 3}}}), "rejected");
    EXPECT_EQ(patch({{"values", {1, 2, 3}}}), "applied");
}

namespace {
// As the C library queues a text change: the event is numbered for the element it names.
std::vector<uint64_t> g_colorSequences;
std::vector<std::string> g_pickedColors;
void NotePickedColor(int id, const std::string& hex) {
    g_colorSequences.push_back(g_clickedView->NoteWidgetEvent(id));
    g_pickedColors.push_back(hex);
}
// One channel of a reported "#rrggbbaa", 0 for red to 3 for alpha.
ImU32 Channel(const std::string& hex, int channel) { return (ImU32)std::stoul(hex.substr(1 + 2 * channel, 2), nullptr, 16); }
// The colour ImGui would show for a reported "#rrggbbaa".
ImU32 Packed(const std::string& hex) { return IM_COL32(Channel(hex, 0), Channel(hex, 1), Channel(hex, 2), Channel(hex, 3)); }
// A reported colour as xframes-core sends it back: ["#rrggbb", alpha].
json Echo(const std::string& hex) { return json::array({hex.substr(0, 7), Channel(hex, 3) / 255.0}); }
}

class ColorPickerFrameTest : public XFramesQueueTest {
protected:
    // The colour picker is 2, the only child of the root.
    void Commit(std::initializer_list<json> operations, std::optional<uint64_t> events) {
        auto wire = Wire({{0, {1}}, {1, {2}}, {2, {}}}, operations);
        if (events) wire = Applied(wire, *events);
        const auto result = xf->ApplyCommit(wire.dump());
        ASSERT_EQ(result.status, "applied") << result.ToJson();
    }
    ColorPicker* Picker() { return static_cast<ColorPicker*>(ElementAt(2)); }
    // The colour the picker shows, as ImGui packs it: 8 bits a channel.
    ImU32 Shown() { return ImGui::ColorConvertFloat4ToU32(Picker()->m_color); }
    void Frames(int count = 3) {
        for (int i = 0; i < count; ++i) { xf->m_frameScheduler.Invalidate(xframes::FrameReason::Imperative); ASSERT_TRUE(xf->Render(900, 700)); }
    }
    void Click(ImVec2 at) {
        auto& io = ImGui::GetIO();
        io.AddMousePosEvent(at.x, at.y); Frames(1);
        io.AddMouseButtonEvent(0, true); Frames(1);
        io.AddMouseButtonEvent(0, false); Frames(1);
        io.AddMousePosEvent(-FLT_MAX, -FLT_MAX); Frames();
    }
    // Clicks the picker's colour button, a frame-high square where ImGui draws it, which opens its popup.
    void OpenPopup() {
        ImVec2 at(0, 0);
        for (int id : {1, 2}) {
            at.x += YGNodeLayoutGetLeft(ElementAt(id)->m_layoutNode->m_node);
            at.y += YGNodeLayoutGetTop(ElementAt(id)->m_layoutNode->m_node);
        }
        const float half = ImGui::GetFrameHeight() / 2;
        Click(ImVec2(at.x + half, at.y + half));
    }
    // Clicks the popup's saturation and value square at a fraction of its side across and down: the
    // farther across, the more saturated, and the farther down, the darker. ImGui draws the square
    // first in the popup, as wide as the picker, twelve frames, less its hue bar and spacing.
    void ClickSquare(float across, float down) {
        ASSERT_FALSE(GImGui->OpenPopupStack.empty()) << "the picker's popup is open";
        const ImGuiWindow* popup = GImGui->OpenPopupStack.back().Window;
        ASSERT_NE(popup, nullptr);
        const float frame = ImGui::GetFrameHeight();
        const float side = frame * 12 - (frame + ImGui::GetStyle().ItemInnerSpacing.x);
        const ImVec2 origin = popup->DC.CursorStartPos;
        Click(ImVec2(origin.x + side * across, origin.y + side * down));
    }
    void SetUp() override {
        XFramesQueueTest::SetUp();
        g_clickedView = xf.get(); g_colorSequences.clear(); g_pickedColors.clear();
        xf->m_onInputTextChange = NotePickedColor;
    }
};

// A controlled colour picker (ADR 0011 in xframes-core): picking a colour in its popup is the user's
// edit. The picker shows it until a commit says the application has seen it, and then shows the
// committed colour, whether the application took the edit or not. The edit is reported as
// "#rrggbbaa", the colour the picker shows, its alpha included, so an application that sends it back
// leaves the picker showing exactly what the user picked.
TEST_F(ColorPickerFrameTest, ControlledColorPickerShowsAnEditUntilTheApplicationHasSeenIt) {
    const json translucentRed = json::array({"#ff0000", 0.5});
    Commit({Create(2, "color-picker", {{"color", translucentRed}})}, 0);
    Frames();
    EXPECT_EQ(Shown(), IM_COL32(255, 0, 0, 128));
    OpenPopup();
    EXPECT_TRUE(g_pickedColors.empty()) << "opening the popup picks nothing";
    ClickSquare(0.75f, 0.25f);
    ASSERT_EQ(g_pickedColors.size(), 1u) << "the edit is reported once";
    const auto picked = g_pickedColors[0];
    ASSERT_EQ(picked.size(), 9u) << picked;
    ASSERT_EQ(picked[0], '#') << picked;
    EXPECT_EQ(Packed(picked), Shown()) << picked << " is the colour the picker shows";
    EXPECT_EQ(Channel(picked, 3), 128u) << picked << " keeps the alpha";
    EXPECT_NE(Shown(), IM_COL32(255, 0, 0, 128)) << "the edit is shown at once";
    const auto edited = Shown();

    // A commit built before the application saw the edit does not undo it.
    Commit({Patch(2, {{"color", translucentRed}})}, g_colorSequences[0] - 1);
    Frames();
    EXPECT_EQ(Shown(), edited);

    // The application takes the edit, sending back the colour it was told.
    Commit({Patch(2, {{"color", Echo(picked)}})}, g_colorSequences[0]);
    Frames();
    EXPECT_EQ(Shown(), edited) << "the picker still shows what the user picked";

    // A second edit, which the application rejects: shown until the application has seen it, then
    // the committed colour again although the commit carries no patch.
    ClickSquare(0.25f, 0.5f);
    ASSERT_EQ(g_pickedColors.size(), 2u);
    EXPECT_NE(Shown(), edited);
    Commit({}, g_colorSequences[1]);
    Frames();
    EXPECT_EQ(Shown(), edited) << "a rejected edit is undone once the application has seen it";

    // With no edit pending, the application's change is shown at once.
    Commit({Patch(2, {{"color", "#0000ff"}})}, g_colorSequences[1]);
    EXPECT_EQ(Shown(), IM_COL32(0, 0, 255, 255));
}

// Without eventsApplied, color set by props holds as a plain property: created and patched. It takes
// the place of defaultColor, which still seeds a picker created without it.
TEST_F(ColorPickerFrameTest, ColorPickerColorWithoutEventsAppliedIsAProperty) {
    Commit({Create(2, "color-picker", {{"color", json::array({"#00ff00", 0.25})}, {"defaultColor", "#ff0000"}})}, std::nullopt);
    EXPECT_EQ(Shown(), IM_COL32(0, 255, 0, 64)) << "color, not defaultColor";
    Commit({Patch(2, {{"color", "#0000ff"}})}, std::nullopt);
    EXPECT_EQ(Shown(), IM_COL32(0, 0, 255, 255));
    EXPECT_TRUE(Picker()->m_committedControlled.empty());
    Reject(Wire({{0, {1}}, {1, {2}}, {2, {}}}, {Patch(2, {{"color", 5}})}), "invalid_props");
    ASSERT_EQ(xf->ApplyCommit(Wire({{0, {1}}, {1, {}}}).dump()).status, "applied");
    Commit({Create(2, "color-picker", {{"defaultColor", "#ff0000"}})}, std::nullopt);
    EXPECT_EQ(Shown(), IM_COL32(255, 0, 0, 255)) << "defaultColor seeds a picker created without color";
}
