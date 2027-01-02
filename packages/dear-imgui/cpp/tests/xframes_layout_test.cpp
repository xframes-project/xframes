// Layout on a real ImGui frame: containers place their children where Yoga says, and each widget is laid out at the size ImGui draws it.
#include "xframes_test_support.h"

TEST_F(XFramesQueueTest, InactiveTabHeadersDoNotExtendParentCursorWithoutAnItem) {
    Publish({{0, {1}}, {1, {2}}, {2, {3, 4, 5}}, {3, {6}}, {4, {}}, {5, {}}, {6, {}}}, {
        Create(2, "tab-bar", {{"style", {{"flex", 1}, {"width", "100%"}}}}),
        Create(3, "tab-item", {{"label", "Connection"}, {"style", {{"flex", 1}, {"width", "100%"}}}}),
        Create(4, "tab-item", {{"label", "Map"}, {"style", {{"flex", 1}, {"width", "100%"}}}}),
        Create(5, "tab-item", {{"label", "Signals"}, {"style", {{"flex", 1}, {"width", "100%"}}}}),
        Create(6, "unformatted-text", {{"text", "Disconnected"}}),
    });
    auto& io = ImGui::GetIO();
    io.ConfigErrorRecoveryEnableAssert = false;
    io.ConfigErrorRecoveryEnableDebugLog = true;
    io.ConfigErrorRecoveryEnableTooltip = false;
    for (int i = 0; i < 4; ++i) {
        Frame();
        EXPECT_EQ(ImGui::GetCurrentContext()->ErrorCountCurrentFrame, 0);
    }
}

namespace { int g_lastClick = 0; }
// A group or text-wrap opens no ImGui window, but its children's Yoga positions are
// relative to it: they must be placed from the container's position, not from the
// enclosing window's origin. A button below a text, inside one, is where Yoga says.
TEST_F(XFramesQueueTest, InPlaceContainersPlaceChildrenFromTheirOwnPosition) {
    xf->m_onClick = [](int id) { g_lastClick = id; };
    // A node opens its own window and is the control: it places its children correctly already.
    for (const char* container : {"node", "group", "text-wrap"}) {
        SCOPED_TRACE(container);
        g_lastClick = 0;
        Publish({{0, {1}}, {1, {2, 3}}, {2, {}}, {3, {4}}, {4, {}}}, {
            Create(2, "unformatted-text", {{"text", "Above"}}),
            Create(3, container, std::string(container) == "text-wrap" ? json{{"width", 400}} : json::object()),
            Create(4, "di-button", {{"label", "Inside"}})});
        const auto frame = [&] { xf->m_frameScheduler.Invalidate(xframes::FrameReason::Imperative); ASSERT_TRUE(xf->Render(900, 700)); };
        for (int i = 0; i < 3; ++i) frame();
        ASSERT_GT(YGNodeLayoutGetTop(ElementAt(3)->m_layoutNode->m_node), 0.f) << "the container is below the text";
        ImVec2 at(0, 0);
        for (int id : {1, 3, 4}) {
            at.x += YGNodeLayoutGetLeft(ElementAt(id)->m_layoutNode->m_node);
            at.y += YGNodeLayoutGetTop(ElementAt(id)->m_layoutNode->m_node);
        }
        const auto* button = ElementAt(4)->m_layoutNode->m_node;
        auto& io = ImGui::GetIO();
        io.AddMousePosEvent(at.x + YGNodeLayoutGetWidth(button) / 2, at.y + YGNodeLayoutGetHeight(button) / 2);
        frame();
        io.AddMouseButtonEvent(0, true); frame();
        io.AddMouseButtonEvent(0, false); frame();
        EXPECT_EQ(g_lastClick, 4);
        Publish({{0, {1}}, {1, {}}});
        io.AddMousePosEvent(-FLT_MAX, -FLT_MAX); frame();
    }
}

// Origins compose: a group inside a group adds both positions. A node inside a group opens a
// window of its own, so its children start again from that window's corner.
TEST_F(XFramesQueueTest, NestedContainersComposeLayoutOrigins) {
    xf->m_onClick = [](int id) { g_lastClick = id; };
    for (const char* inner : {"group", "node"}) {
        SCOPED_TRACE(inner);
        g_lastClick = 0;
        Publish({{0, {1}}, {1, {2, 3}}, {2, {}}, {3, {5, 6}}, {5, {}}, {6, {4}}, {4, {}}}, {
            Create(2, "unformatted-text", {{"text", "Above"}}), Create(3, "group"),
            Create(5, "unformatted-text", {{"text", "Also above"}}), Create(6, inner),
            Create(4, "di-button", {{"label", "Inside"}})});
        const auto frame = [&] { xf->m_frameScheduler.Invalidate(xframes::FrameReason::Imperative); ASSERT_TRUE(xf->Render(900, 700)); };
        for (int i = 0; i < 3; ++i) frame();
        ASSERT_GT(YGNodeLayoutGetTop(ElementAt(6)->m_layoutNode->m_node), 0.f) << "the inner container is below the inner text";
        ImVec2 at(0, 0);
        for (int id : {1, 3, 6, 4}) {
            at.x += YGNodeLayoutGetLeft(ElementAt(id)->m_layoutNode->m_node);
            at.y += YGNodeLayoutGetTop(ElementAt(id)->m_layoutNode->m_node);
        }
        const auto* button = ElementAt(4)->m_layoutNode->m_node;
        auto& io = ImGui::GetIO();
        io.AddMousePosEvent(at.x + YGNodeLayoutGetWidth(button) / 2, at.y + YGNodeLayoutGetHeight(button) / 2);
        frame();
        io.AddMouseButtonEvent(0, true); frame();
        io.AddMouseButtonEvent(0, false); frame();
        EXPECT_EQ(g_lastClick, 4);
        EXPECT_TRUE(xf->m_layoutOrigins.empty());
        Publish({{0, {1}}, {1, {}}});
        io.AddMousePosEvent(-FLT_MAX, -FLT_MAX); frame();
    }
}

namespace {
std::vector<std::pair<int, bool>> g_booleanChanges;
// The centre of the close button of the `index`th tab of the only tab bar, where ImGui draws it.
ImVec2 TabCloseButtonCentre(int index) {
    ImGuiContext& g = *ImGui::GetCurrentContext();
    const ImGuiTabBar* bar = g.TabBars.GetByIndex(0);
    const ImGuiTabItem& tab = bar->Tabs[index];
    const float right = bar->BarRect.Min.x + tab.Offset - bar->ScrollingAnim + tab.Width;
    return ImVec2(right - g.Style.FramePadding.x - g.FontSize / 2, bar->BarRect.Min.y + g.Style.FramePadding.y + g.FontSize / 2);
}
}

// Closing a tab only reports it: the tab stays where it was, selected and showing its children,
// until the view drops it, as an input shows the model's value.
TEST_F(XFramesQueueTest, ClosedTabStaysUntilTheViewDropsIt) {
    g_booleanChanges.clear();
    xf->m_onBooleanValueChange = [](int id, bool value) { g_booleanChanges.emplace_back(id, value); };
    const json fill = {{"flex", 1}, {"width", "100%"}};
    Publish({{0, {1}}, {1, {2}}, {2, {3, 4}}, {3, {5}}, {4, {6}}, {5, {}}, {6, {}}}, {
        Create(2, "tab-bar", {{"style", fill}}),
        Create(3, "tab-item", {{"label", "One"}, {"closeable", true}, {"style", fill}}),
        Create(4, "tab-item", {{"label", "Two"}, {"closeable", true}, {"style", fill}}),
        Create(5, "unformatted-text", {{"text", "first"}}), Create(6, "unformatted-text", {{"text", "second"}})});
    const auto frame = [&] { xf->m_frameScheduler.Invalidate(xframes::FrameReason::Imperative); ASSERT_TRUE(xf->Render(900, 700)); };
    const auto shown = [&](int id) { return YGNodeStyleGetDisplay(ElementAt(id)->m_layoutNode->m_node) != YGDisplayNone; };
    for (int i = 0; i < 3; ++i) frame();
    ASSERT_TRUE(shown(3)) << "the first tab starts selected";
    ASSERT_FALSE(shown(4));
    const ImGuiTabBar* bar = ImGui::GetCurrentContext()->TabBars.GetByIndex(0);
    ASSERT_EQ(bar->Tabs.Size, 2);
    const ImGuiID first = bar->Tabs[0].ID;

    auto& io = ImGui::GetIO();
    const auto close = TabCloseButtonCentre(0);
    io.AddMousePosEvent(close.x, close.y); frame();
    io.AddMouseButtonEvent(0, true); frame();
    io.AddMouseButtonEvent(0, false); frame();
    io.AddMousePosEvent(-FLT_MAX, -FLT_MAX);
    for (int i = 0; i < 3; ++i) frame();
    EXPECT_EQ(g_booleanChanges, (std::vector<std::pair<int, bool>>{{3, false}})) << "a close is reported once";
    EXPECT_TRUE(shown(3)) << "the closed tab is still selected and shows its children";
    EXPECT_FALSE(shown(4));
    ASSERT_EQ(bar->Tabs.Size, 2);
    EXPECT_EQ(bar->Tabs[0].ID, first) << "the closed tab keeps its place";
    EXPECT_EQ(bar->SelectedTabId, first);

    // The view drops the tab: the other tab is selected.
    Publish({{0, {1}}, {1, {2}}, {2, {4}}, {4, {6}}, {6, {}}});
    for (int i = 0; i < 3; ++i) frame();
    EXPECT_TRUE(shown(4));
    EXPECT_EQ(g_booleanChanges.size(), 1u);
}

namespace {
// What ImGui itself gives one widget, drawn in a frame of its own: the item's rectangle, and the
// size it reserves for layout, which for a widget that draws to the edge of its window, such as a
// separator text, is its minimum.
struct Drawn { ImVec2 item; ImVec2 reserved; };
Drawn DrawnByImGui(const std::function<void()>& draw, std::optional<std::pair<ImGuiStyleVar, ImVec2>> styleVar = std::nullopt) {
    ImGui::NewFrame();
    ImGui::Begin("imgui-oracle");
    if (styleVar) ImGui::PushStyleVar(styleVar->first, styleVar->second);
    const auto* window = ImGui::GetCurrentWindow();
    const ImVec2 start = window->DC.CursorPos;
    draw();
    const Drawn drawn{ImGui::GetItemRectSize(), {window->DC.CursorMaxPos.x - start.x, window->DC.CursorMaxPos.y - start.y}};
    if (styleVar) ImGui::PopStyleVar();
    ImGui::End();
    ImGui::EndFrame();
    return drawn;
}

// A style that sets one vector style variable, sent as floats as a serializer that keeps floats does.
json StyleWithVar(ImGuiStyleVar var, ImVec2 value) {
    return {{"vars", {{std::to_string(var), json::array({double(value.x), double(value.y)})}}}};
}
}

// A commit's style variable may be any finite number or pair of them, and ImGui's style variables
// are floats. The widget must keep every value the commit accepts: a fractional or negative one, and
// a whole one that a serializer sends as a float.
TEST_F(XFramesQueueTest, WidgetKeepsEveryStyleVarValueACommitAccepts) {
    const auto var = [](ImGuiStyleVar key) { return std::to_string(key); };
    const json vars = {{var(ImGuiStyleVar_Alpha), 0.5}, {var(ImGuiStyleVar_FrameRounding), -2},
        {var(ImGuiStyleVar_FramePadding), json::array({11.0, 7.0})},
        {var(ImGuiStyleVar_ItemSpacing), json::array({-1, 4.5})}};
    Publish({{0, {1}}, {1, {2}}, {2, {}}}, {Create(2, "unformatted-text", {{"text", "Encrypt"}, {"style", {{"vars", vars}}}})});
    const auto* widget = dynamic_cast<StyledWidget*>(ElementAt(2));
    ASSERT_TRUE(widget && widget->m_style && widget->m_style.value()->maybeBase);
    const auto& parts = widget->m_style.value()->maybeBase.value();
    ASSERT_TRUE(parts.maybeStyleVars);
    const auto& kept = parts.maybeStyleVars.value();
    ASSERT_EQ(kept.size(), 4);
    EXPECT_FLOAT_EQ(std::get<float>(kept.at(ImGuiStyleVar_Alpha)), 0.5f);
    EXPECT_FLOAT_EQ(std::get<float>(kept.at(ImGuiStyleVar_FrameRounding)), -2.0f);
    const auto padding = std::get<ImVec2>(kept.at(ImGuiStyleVar_FramePadding));
    EXPECT_FLOAT_EQ(padding.x, 11.0f);
    EXPECT_FLOAT_EQ(padding.y, 7.0f);
    const auto spacing = std::get<ImVec2>(kept.at(ImGuiStyleVar_ItemSpacing));
    EXPECT_FLOAT_EQ(spacing.x, -1.0f);
    EXPECT_FLOAT_EQ(spacing.y, 4.5f);
}

// The app-wide theme keeps every number it is sent, as the float ImGui's style holds, as a widget's style
// variables do (xframes-core #65): a fractional and a negative scalar, a whole one sent as a float, and
// vectors of fractional, negative and float-encoded values. It keeps a boolean too.
TEST_F(XFramesQueueTest, ThemeKeepsEveryNumberItIsSent) {
    xf->PatchStyle({{"alpha", 0.5}, {"frameRounding", -2}, {"windowRounding", 11.0}, {"indentSpacing", 12.25},
        {"framePadding", json::array({11.0, 7.0})}, {"itemSpacing", json::array({-1, 4.5})}, {"antiAliasedFill", false}});
    const ImGuiStyle& style = ImGui::GetStyle();
    EXPECT_FLOAT_EQ(style.Alpha, 0.5f);
    EXPECT_FLOAT_EQ(style.FrameRounding, -2.0f);
    EXPECT_FLOAT_EQ(style.WindowRounding, 11.0f);
    EXPECT_FLOAT_EQ(style.IndentSpacing, 12.25f);
    EXPECT_FLOAT_EQ(style.FramePadding.x, 11.0f);
    EXPECT_FLOAT_EQ(style.FramePadding.y, 7.0f);
    EXPECT_FLOAT_EQ(style.ItemSpacing.x, -1.0f);
    EXPECT_FLOAT_EQ(style.ItemSpacing.y, 4.5f);
    EXPECT_FALSE(style.AntiAliasedFill);
    Frame();
}

// A colour is a CSS string or [CSS string, alpha]. The string keeps its own alpha, which a tuple's
// alpha multiplies: a translucent colour must not reach the widget opaque (#63).
TEST_F(XFramesQueueTest, WidgetKeepsTheAlphaOfEveryColourForm) {
    struct Case { ImGuiCol key; json color; ImVec4 expected; };
    const std::array cases{
        Case{ImGuiCol_Text, "rgba(255, 0, 0, 0.5)", {1, 0, 0, 0.5f}},
        Case{ImGuiCol_Border, "transparent", {0, 0, 0, 0}},
        Case{ImGuiCol_FrameBg, "#FF000080", {1, 0, 0, 128 / 255.0f}},
        Case{ImGuiCol_Button, "#0f08", {0, 1, 0, 136 / 255.0f}},
        Case{ImGuiCol_Header, json::array({"rgba(0, 0, 255, 0.5)", 0.5}), {0, 0, 1, 0.25f}},
        Case{ImGuiCol_PlotLines, json::array({"#0000ff", 0.4}), {0, 0, 1, 0.4f}},
    };
    json colors = json::object();
    for (const auto& c : cases) colors[std::to_string(c.key)] = c.color;
    Publish({{0, {1}}, {1, {2}}, {2, {}}}, {Create(2, "unformatted-text", {{"text", "Encrypt"}, {"style", {{"colors", colors}}}})});
    const auto* widget = dynamic_cast<StyledWidget*>(ElementAt(2));
    ASSERT_TRUE(widget && widget->m_style && widget->m_style.value()->maybeBase);
    const auto& kept = widget->m_style.value()->maybeBase->maybeColors;
    ASSERT_TRUE(kept);
    for (const auto& c : cases) {
        SCOPED_TRACE(c.color.dump());
        ASSERT_TRUE(kept->contains(c.key));
        const auto color = kept->at(c.key);
        EXPECT_FLOAT_EQ(color.x, c.expected.x);
        EXPECT_FLOAT_EQ(color.y, c.expected.y);
        EXPECT_FLOAT_EQ(color.z, c.expected.z);
        EXPECT_FLOAT_EQ(color.w, c.expected.w);
    }
}

// ImGui draws a bullet text with the bullet and twice the frame padding before its text, and an
// empty one as the bullet alone. Yoga must lay it out at that size, or in a row the next sibling
// is drawn over it.
TEST_F(XFramesQueueTest, BulletTextIsLaidOutAtTheSizeImGuiDrawsIt) {
    struct Case { const char* name; std::string text; std::optional<ImVec2> framePadding; };
    for (const auto& c : {Case{"text", "Encrypt a file", std::nullopt}, Case{"empty", "", std::nullopt},
                          Case{"its own frame padding", "Encrypt a file", ImVec2(11, 7)}}) {
        SCOPED_TRACE(c.name);
        json props = {{"text", c.text}};
        if (c.framePadding) props["style"] = StyleWithVar(ImGuiStyleVar_FramePadding, *c.framePadding);
        Publish({{0, {1}}, {1, {2}}, {2, {3}}, {3, {}}}, {
            Create(2, "node", {{"style", {{"flexDirection", "row"}}}}), Create(3, "bullet-text", props)});
        xf->m_frameScheduler.Invalidate(xframes::FrameReason::Imperative);
        ASSERT_TRUE(xf->Render(900, 700));
        const auto* laidOut = ElementAt(3)->m_layoutNode->m_node;
        std::optional<std::pair<ImGuiStyleVar, ImVec2>> styleVar;
        if (c.framePadding) styleVar = {{ImGuiStyleVar_FramePadding, *c.framePadding}};
        const auto drawn = DrawnByImGui([&] { ImGui::BulletText("%s", c.text.c_str()); }, styleVar).item;
        // Yoga rounds layout to whole pixels.
        EXPECT_NEAR(YGNodeLayoutGetWidth(laidOut), drawn.x, 1.0f);
        EXPECT_NEAR(YGNodeLayoutGetHeight(laidOut), drawn.y, 1.0f);
        Publish({{0, {1}}, {1, {}}});
    }
}

// ImGui draws text containing line breaks one line high per line. Every text widget must be laid
// out that tall, or in a column the next sibling is drawn over its later lines.
TEST_F(XFramesQueueTest, MultiLineTextIsLaidOutAsTallAsImGuiDrawsIt) {
    const std::string text = "Encrypt\na file\n\nand sign it";
    struct Case { const char* type; std::function<void()> draw; };
    for (const auto& c : {Case{"unformatted-text", [&] { ImGui::TextUnformatted(text.c_str()); }},
                          Case{"disabled-text", [&] { ImGui::TextDisabled("%s", text.c_str()); }},
                          Case{"bullet-text", [&] { ImGui::BulletText("%s", text.c_str()); }}}) {
        SCOPED_TRACE(c.type);
        Publish({{0, {1}}, {1, {2}}, {2, {3}}, {3, {}}}, {
            Create(2, "node", {{"style", {{"flexDirection", "row"}}}}), Create(3, c.type, {{"text", text}})});
        xf->m_frameScheduler.Invalidate(xframes::FrameReason::Imperative);
        ASSERT_TRUE(xf->Render(900, 700));
        const auto* laidOut = ElementAt(3)->m_layoutNode->m_node;
        const auto drawn = DrawnByImGui(c.draw).item;
        ASSERT_GT(drawn.y, ImGui::GetFontSize() * 3) << "the oracle draws four lines";
        EXPECT_NEAR(YGNodeLayoutGetWidth(laidOut), drawn.x, 1.0f);
        EXPECT_NEAR(YGNodeLayoutGetHeight(laidOut), drawn.y, 1.0f);
        Publish({{0, {1}}, {1, {}}});
    }
}

// Inside a text-wrap ImGui wraps text at the wrap position, which it gives as a position in the
// enclosing window, so the width it wraps at depends on where the text is drawn. The text learns it
// when it is drawn and is laid out again: from the next frame on it is as tall as ImGui draws it.
TEST_F(XFramesQueueTest, WrappedTextIsLaidOutAsTallAsImGuiDrawsIt) {
    const std::string text = "Encrypt a file with a key that only its recipient holds, then sign it";
    const float wrapAt = 200.0f, indent = 30.0f;
    struct Case { const char* type; std::function<void()> draw; };
    for (const auto& c : {Case{"unformatted-text", [&] { ImGui::TextUnformatted(text.c_str()); }},
                          Case{"disabled-text", [&] { ImGui::TextDisabled("%s", text.c_str()); }}}) {
        SCOPED_TRACE(c.type);
        Publish({{0, {1}}, {1, {2}}, {2, {3}}, {3, {4, 5}}, {4, {}}, {5, {}}}, {
            Create(2, "node", {{"style", {{"padding", {{"left", indent}}}}}}), Create(3, "text-wrap", {{"width", wrapAt}}),
            Create(4, c.type, {{"text", text}}), Create(5, "unformatted-text", {{"text", "Next"}})});
        for (int frame = 0; frame < 3; ++frame) {
            xf->m_frameScheduler.Invalidate(xframes::FrameReason::Imperative);
            ASSERT_TRUE(xf->Render(900, 700));
        }
        const auto* laidOut = ElementAt(4)->m_layoutNode->m_node;
        // The text starts indent into the node's window, so ImGui wraps it that much short of wrapAt.
        EXPECT_EQ(static_cast<Text*>(ElementAt(4))->m_wrapWidth, wrapAt - indent);
        const auto drawn = DrawnByImGui([&] {
            ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + wrapAt - indent);
            c.draw();
            ImGui::PopTextWrapPos();
        }).item;
        ASSERT_GT(drawn.y, ImGui::GetFontSize() * 2) << "the oracle wraps the text";
        // Its width is not checked: a column stretches its children across.
        EXPECT_NEAR(YGNodeLayoutGetHeight(laidOut), drawn.y, 1.0f);
        EXPECT_NEAR(YGNodeLayoutGetTop(ElementAt(5)->m_layoutNode->m_node), drawn.y, 1.0f) << "the next sibling is below it";

        // Out of the text-wrap it is one line again.
        Publish({{0, {1}}, {1, {2}}, {2, {4}}, {4, {}}}, {});
        for (int frame = 0; frame < 3; ++frame) {
            xf->m_frameScheduler.Invalidate(xframes::FrameReason::Imperative);
            ASSERT_TRUE(xf->Render(900, 700));
        }
        EXPECT_NEAR(YGNodeLayoutGetHeight(ElementAt(4)->m_layoutNode->m_node), ImGui::GetFontSize(), 1.0f);
        Publish({{0, {1}}, {1, {}}});
    }
}

// ImGui reserves a separator text its label and the separator text padding around it, and draws
// its line on to the edge of the window. Yoga lays it out as tall as that, at that minimum width
// where nothing stretches it, and across the width its parent gives it where something does.
TEST_F(XFramesQueueTest, SeparatorTextIsLaidOutAtTheSizeImGuiDrawsIt) {
    struct Case { const char* name; std::string label; std::optional<ImVec2> padding; };
    for (const auto& c : {Case{"label", "Settings", std::nullopt}, Case{"empty", "", std::nullopt},
                          Case{"two lines", "Network\nsettings", std::nullopt},
                          Case{"text after ## hidden", "Settings##network", std::nullopt},
                          Case{"its own padding", "Settings", ImVec2(11, 7)}}) {
        SCOPED_TRACE(c.name);
        json props = {{"label", c.label}};
        if (c.padding) props["style"] = StyleWithVar(ImGuiStyleVar_SeparatorTextPadding, *c.padding);
        std::optional<std::pair<ImGuiStyleVar, ImVec2>> styleVar;
        if (c.padding) styleVar = {{ImGuiStyleVar_SeparatorTextPadding, *c.padding}};
        const auto drawn = DrawnByImGui([&] { ImGui::SeparatorText(c.label.c_str()); }, styleVar);

        // In a row nothing stretches it across: its minimum width.
        Publish({{0, {1}}, {1, {2}}, {2, {3}}, {3, {}}}, {
            Create(2, "node", {{"style", {{"flexDirection", "row"}}}}), Create(3, "separator-text", props)});
        xf->m_frameScheduler.Invalidate(xframes::FrameReason::Imperative);
        ASSERT_TRUE(xf->Render(900, 700));
        const auto* inRow = ElementAt(3)->m_layoutNode->m_node;
        EXPECT_NEAR(YGNodeLayoutGetWidth(inRow), drawn.reserved.x, 1.0f);
        EXPECT_NEAR(YGNodeLayoutGetHeight(inRow), drawn.item.y, 1.0f);
        EXPECT_NEAR(drawn.reserved.y, drawn.item.y, 1.0f) << "ImGui reserves the height it draws";
        Publish({{0, {1}}, {1, {}}});

        // In a column it is stretched across its parent.
        Publish({{0, {1}}, {1, {2}}, {2, {3}}, {3, {}}}, {
            Create(2, "node", {{"style", {{"width", 400}}}}), Create(3, "separator-text", props)});
        xf->m_frameScheduler.Invalidate(xframes::FrameReason::Imperative);
        ASSERT_TRUE(xf->Render(900, 700));
        const auto* inColumn = ElementAt(3)->m_layoutNode->m_node;
        EXPECT_NEAR(YGNodeLayoutGetWidth(inColumn), 400.0f, 1.0f);
        EXPECT_NEAR(YGNodeLayoutGetHeight(inColumn), drawn.item.y, 1.0f);
        Publish({{0, {1}}, {1, {}}});
    }
}

// An item tooltip is drawn in a tooltip window of its own, over everything else, so it must take
// no space where it sits among its siblings: the sibling after it is laid out as if it were not
// there, gap included, in a column and in a row.
TEST_F(XFramesQueueTest, ItemTooltipTakesNoSpaceAmongItsSiblings) {
    struct Case { const char* name; json style; bool row; };
    for (const auto& c : {Case{"column", {{"gap", {{"row", 10}}}}, false},
                          Case{"row", {{"flexDirection", "row"}, {"gap", {{"column", 10}}}}, true}}) {
        SCOPED_TRACE(c.name);
        Publish({{0, {1}}, {1, {2}}, {2, {3, 4, 6}}, {3, {}}, {4, {5}}, {5, {}}, {6, {}}}, {
            Create(2, "node", {{"style", c.style}}), Create(3, "di-button", {{"label", "Save"}}), Create(4, "item-tooltip"),
            Create(5, "unformatted-text", {{"text", "Saves the file\nto disk"}}), Create(6, "unformatted-text", {{"text", "Next"}})});
        xf->m_frameScheduler.Invalidate(xframes::FrameReason::Imperative);
        ASSERT_TRUE(xf->Render(900, 700));
        const auto* button = ElementAt(3)->m_layoutNode->m_node;
        const auto* next = ElementAt(6)->m_layoutNode->m_node;
        if (c.row) EXPECT_NEAR(YGNodeLayoutGetLeft(next), YGNodeLayoutGetLeft(button) + YGNodeLayoutGetWidth(button) + 10, 1.0f);
        else EXPECT_NEAR(YGNodeLayoutGetTop(next), YGNodeLayoutGetTop(button) + YGNodeLayoutGetHeight(button) + 10, 1.0f);
        Publish({{0, {1}}, {1, {}}});
    }
}

// ImGui shows an item tooltip while the item drawn before it is hovered. Its children are drawn
// inside the tooltip window from the window's padding, as ImGui draws a tooltip's contents.
TEST_F(XFramesQueueTest, ItemTooltipShowsItsChildrenWhileThePreviousItemIsHovered) {
    const std::string tip = "Saves the file";
    Publish({{0, {1}}, {1, {2}}, {2, {3, 4, 6}}, {3, {}}, {4, {5}}, {5, {}}, {6, {}}}, {
        Create(2, "node"), Create(3, "di-button", {{"label", "Save"}}), Create(4, "item-tooltip"),
        Create(5, "unformatted-text", {{"text", tip}}), Create(6, "di-button", {{"label", "Other"}})});
    const auto frames = [&](int count) {
        for (int i = 0; i < count; ++i) { xf->m_frameScheduler.Invalidate(xframes::FrameReason::Imperative); ASSERT_TRUE(xf->Render(900, 700)); }
    };
    const auto tooltip = [&]() -> ImGuiWindow* {
        for (auto* window : ImGui::GetCurrentContext()->Windows)
            if ((window->Flags & ImGuiWindowFlags_Tooltip) && window->Active) return window;
        return nullptr;
    };
    const auto center = [&](int id) {
        ImVec2 at(0, 0);
        for (int each : {1, 2, id}) {
            at.x += YGNodeLayoutGetLeft(ElementAt(each)->m_layoutNode->m_node);
            at.y += YGNodeLayoutGetTop(ElementAt(each)->m_layoutNode->m_node);
        }
        const auto* node = ElementAt(id)->m_layoutNode->m_node;
        return ImVec2(at.x + YGNodeLayoutGetWidth(node) / 2, at.y + YGNodeLayoutGetHeight(node) / 2);
    };
    auto& io = ImGui::GetIO();
    frames(3);
    EXPECT_EQ(tooltip(), nullptr) << "nothing is hovered";
    const auto top = [&](int id) { return YGNodeLayoutGetTop(ElementAt(id)->m_layoutNode->m_node); };
    const auto otherTop = top(6);
    EXPECT_NEAR(otherTop, top(3) + YGNodeLayoutGetHeight(ElementAt(3)->m_layoutNode->m_node), 1.0f);

    io.AddMousePosEvent(center(3).x, center(3).y);
    frames(60);
    const auto* shown = tooltip();
    ASSERT_NE(shown, nullptr) << "hovering the button shows its tooltip";
    const auto size = ImGui::CalcTextSize(tip.c_str());
    EXPECT_NEAR(shown->DC.CursorMaxPos.x - shown->DC.CursorStartPos.x, size.x, 1.0f) << "the text starts at the window padding";
    EXPECT_NEAR(shown->DC.CursorMaxPos.y - shown->DC.CursorStartPos.y, size.y, 1.0f);
    EXPECT_NEAR(top(6), otherTop, 0.5f) << "a hover restyles the tooltip and it still takes no space";

    io.AddMousePosEvent(center(6).x, center(6).y);
    frames(60);
    EXPECT_EQ(tooltip(), nullptr) << "the tooltip follows the item before it, not the one after";

    io.AddMousePosEvent(-FLT_MAX, -FLT_MAX);
    frames(3);
    EXPECT_EQ(tooltip(), nullptr);
}

// ImGui draws a checkbox as its square, then its label after the item inner spacing, as tall as
// the frame. Yoga must lay it out at that size, or in a row the next sibling is drawn over its
// label. A label shows, and is sized, only up to a "##".
TEST_F(XFramesQueueTest, CheckboxIsLaidOutAtTheSizeImGuiDrawsIt) {
    struct Case { const char* name; std::string label; std::optional<std::pair<ImGuiStyleVar, ImVec2>> styleVar; };
    for (const auto& c : {Case{"label", "Wrap lines", std::nullopt}, Case{"empty", "", std::nullopt},
                          Case{"hidden id", "Wrap##wrap", std::nullopt},
                          Case{"its own frame padding", "Wrap lines", std::pair{ImGuiStyleVar_FramePadding, ImVec2(11, 7)}},
                          Case{"its own inner spacing", "Wrap lines", std::pair{ImGuiStyleVar_ItemInnerSpacing, ImVec2(13, 5)}}}) {
        SCOPED_TRACE(c.name);
        json props = {{"label", c.label}};
        if (c.styleVar) props["style"] = StyleWithVar(c.styleVar->first, c.styleVar->second);
        Publish({{0, {1}}, {1, {2}}, {2, {3}}, {3, {}}}, {
            Create(2, "node", {{"style", {{"flexDirection", "row"}}}}), Create(3, "checkbox", props)});
        xf->m_frameScheduler.Invalidate(xframes::FrameReason::Imperative);
        ASSERT_TRUE(xf->Render(900, 700));
        const auto* laidOut = ElementAt(3)->m_layoutNode->m_node;
        bool checked = false;
        // The engine pushes the checkbox's id, so an empty label is not an empty id.
        const auto drawn = DrawnByImGui([&] { ImGui::PushID(3); ImGui::Checkbox(c.label.c_str(), &checked); ImGui::PopID(); }, c.styleVar).item;
        // Yoga rounds layout to whole pixels.
        EXPECT_NEAR(YGNodeLayoutGetWidth(laidOut), drawn.x, 1.0f);
        EXPECT_NEAR(YGNodeLayoutGetHeight(laidOut), drawn.y, 1.0f);
        Publish({{0, {1}}, {1, {}}});
    }
}

// A new label is measured again: the checkbox is laid out at the new label's width.
TEST_F(XFramesQueueTest, CheckboxIsMeasuredAgainWhenItsLabelChanges) {
    Publish({{0, {1}}, {1, {2}}, {2, {3}}, {3, {}}}, {
        Create(2, "node", {{"style", {{"flexDirection", "row"}}}}), Create(3, "checkbox", {{"label", "A"}})});
    const auto frame = [&] { xf->m_frameScheduler.Invalidate(xframes::FrameReason::Imperative); ASSERT_TRUE(xf->Render(900, 700)); };
    frame();
    Publish({{0, {1}}, {1, {2}}, {2, {3}}, {3, {}}}, {Patch(3, {{"label", "A much longer label"}})});
    frame();
    bool checked = false;
    const auto drawn = DrawnByImGui([&] { ImGui::Checkbox("A much longer label", &checked); }).item;
    EXPECT_NEAR(YGNodeLayoutGetWidth(ElementAt(3)->m_layoutNode->m_node), drawn.x, 1.0f);
}

// A progress bar is drawn at the width it is laid out with, so it must be laid out with one: given
// no width, as in a row, it is ten font sizes wide, and the next sibling starts after it. Given a
// width, as in a column, it fills it. It is one frame tall, with its own frame padding. The oracle
// is the engine's own bar, drawn in a frame of its own.
TEST_F(XFramesQueueTest, ProgressBarIsLaidOutAtTheSizeItIsDrawn) {
    struct Case { const char* name; json containerStyle; std::optional<std::pair<ImGuiStyleVar, ImVec2>> styleVar; };
    float unstyledHeight = 0.0f;
    for (const auto& c : {Case{"in a row", {{"flexDirection", "row"}}, std::nullopt},
                          Case{"in a column of width 400", {{"width", 400}}, std::nullopt},
                          Case{"its own frame padding", {{"flexDirection", "row"}}, std::pair{ImGuiStyleVar_FramePadding, ImVec2(11, 7)}}}) {
        SCOPED_TRACE(c.name);
        json props = {{"fraction", 0.5}};
        if (c.styleVar) props["style"] = StyleWithVar(c.styleVar->first, c.styleVar->second);
        Publish({{0, {1}}, {1, {2}}, {2, {3, 4}}, {3, {}}, {4, {}}}, {
            Create(2, "node", {{"style", c.containerStyle}}), Create(3, "progress-bar", props),
            Create(4, "unformatted-text", {{"text", "Copying"}})});
        xf->m_frameScheduler.Invalidate(xframes::FrameReason::Imperative);
        ASSERT_TRUE(xf->Render(900, 700));
        auto* bar = ElementAt(3);
        const auto* laidOut = bar->m_layoutNode->m_node;
        float fontSize = 0.0f;
        const auto drawn = DrawnByImGui([&] {
            fontSize = ImGui::GetFontSize();
            bar->PreRender(xf.get()); bar->Render(xf.get(), std::nullopt); bar->PostRender(xf.get());
        }).item;
        // Yoga rounds layout to whole pixels.
        EXPECT_NEAR(YGNodeLayoutGetWidth(laidOut), drawn.x, 1.0f) << "drawn at the width it is laid out with";
        EXPECT_NEAR(YGNodeLayoutGetHeight(laidOut), drawn.y, 1.0f) << "drawn at the height it is laid out with";
        if (std::string(c.name) == "in a column of width 400") {
            EXPECT_NEAR(YGNodeLayoutGetWidth(laidOut), 400.0f, 1.0f) << "a given width is filled";
        } else {
            EXPECT_NEAR(YGNodeLayoutGetWidth(laidOut), fontSize * 10, 1.0f) << "with no width given, ten font sizes";
            EXPECT_GE(YGNodeLayoutGetLeft(ElementAt(4)->m_layoutNode->m_node),
                      YGNodeLayoutGetLeft(laidOut) + YGNodeLayoutGetWidth(laidOut) - 0.5f) << "the next sibling starts after it";
        }
        if (!c.styleVar && unstyledHeight == 0.0f) unstyledHeight = YGNodeLayoutGetHeight(laidOut);
        if (c.styleVar) EXPECT_GT(YGNodeLayoutGetHeight(laidOut), unstyledHeight + 1.0f) << "its own padding is measured";
        Publish({{0, {1}}, {1, {}}});
    }
}

// A slider is drawn at the width it is laid out with, as a progress bar is: given no width, as in a
// row, it is ten font sizes wide, and the next sibling starts after it. Given a width, as in a
// column, it fills it. It is one frame tall, with its own frame padding. The oracle is the engine's
// own slider, drawn in a frame of its own.
TEST_F(XFramesQueueTest, SliderIsLaidOutAtTheSizeItIsDrawn) {
    struct Case { const char* name; json containerStyle; std::optional<std::pair<ImGuiStyleVar, ImVec2>> styleVar; };
    float unstyledHeight = 0.0f;
    for (const auto& c : {Case{"in a row", {{"flexDirection", "row"}}, std::nullopt},
                          Case{"in a column of width 400", {{"width", 400}}, std::nullopt},
                          Case{"its own frame padding", {{"flexDirection", "row"}}, std::pair{ImGuiStyleVar_FramePadding, ImVec2(11, 7)}}}) {
        SCOPED_TRACE(c.name);
        json props = {{"min", 0}, {"max", 10}, {"value", 5}};
        if (c.styleVar) props["style"] = StyleWithVar(c.styleVar->first, c.styleVar->second);
        Publish({{0, {1}}, {1, {2}}, {2, {3, 4}}, {3, {}}, {4, {}}}, {
            Create(2, "node", {{"style", c.containerStyle}}), Create(3, "slider", props),
            Create(4, "unformatted-text", {{"text", "Volume"}})});
        xf->m_frameScheduler.Invalidate(xframes::FrameReason::Imperative);
        ASSERT_TRUE(xf->Render(900, 700));
        auto* slider = ElementAt(3);
        const auto* laidOut = slider->m_layoutNode->m_node;
        float fontSize = 0.0f;
        const auto drawn = DrawnByImGui([&] {
            fontSize = ImGui::GetFontSize();
            slider->PreRender(xf.get()); slider->Render(xf.get(), std::nullopt); slider->PostRender(xf.get());
        }).item;
        // Yoga rounds layout to whole pixels.
        EXPECT_NEAR(YGNodeLayoutGetWidth(laidOut), drawn.x, 1.0f) << "drawn at the width it is laid out with";
        EXPECT_NEAR(YGNodeLayoutGetHeight(laidOut), drawn.y, 1.0f) << "drawn at the height it is laid out with";
        if (std::string(c.name) == "in a column of width 400") {
            EXPECT_NEAR(YGNodeLayoutGetWidth(laidOut), 400.0f, 1.0f) << "a given width is filled";
        } else {
            EXPECT_NEAR(YGNodeLayoutGetWidth(laidOut), fontSize * 10, 1.0f) << "with no width given, ten font sizes";
            EXPECT_GE(YGNodeLayoutGetLeft(ElementAt(4)->m_layoutNode->m_node),
                      YGNodeLayoutGetLeft(laidOut) + YGNodeLayoutGetWidth(laidOut) - 0.5f) << "the next sibling starts after it";
        }
        if (!c.styleVar && unstyledHeight == 0.0f) unstyledHeight = YGNodeLayoutGetHeight(laidOut);
        if (c.styleVar) EXPECT_GT(YGNodeLayoutGetHeight(laidOut), unstyledHeight + 1.0f) << "its own padding is measured";
        Publish({{0, {1}}, {1, {}}});
    }
}

// A multi-slider is drawn at the width it is laid out with, as a slider is: given no width, as in a
// row, it is five font sizes wide for each value, so one of two values is as wide as a slider, and
// the next sibling starts after it. Given a width, as in a column, it fills it. It is one frame tall.
// The oracle is the engine's own multi-slider, drawn in a frame of its own.
TEST_F(XFramesQueueTest, MultiSliderIsLaidOutAtTheSizeItIsDrawn) {
    struct Case { const char* name; json containerStyle; int numValues; };
    for (const auto& c : {Case{"two in a row", {{"flexDirection", "row"}}, 2},
                          Case{"four in a row", {{"flexDirection", "row"}}, 4},
                          Case{"three in a column of width 400", {{"width", 400}}, 3}}) {
        SCOPED_TRACE(c.name);
        Publish({{0, {1}}, {1, {2}}, {2, {3, 4}}, {3, {}}, {4, {}}}, {
            Create(2, "node", {{"style", c.containerStyle}}),
            Create(3, "multi-slider", {{"min", 0}, {"max", 10}, {"numValues", c.numValues}}),
            Create(4, "unformatted-text", {{"text", "Volume"}})});
        xf->m_frameScheduler.Invalidate(xframes::FrameReason::Imperative);
        ASSERT_TRUE(xf->Render(900, 700));
        auto* slider = ElementAt(3);
        const auto* laidOut = slider->m_layoutNode->m_node;
        float fontSize = 0.0f;
        const auto drawn = DrawnByImGui([&] {
            fontSize = ImGui::GetFontSize();
            slider->PreRender(xf.get()); slider->Render(xf.get(), std::nullopt); slider->PostRender(xf.get());
        }).item;
        // Yoga rounds layout to whole pixels.
        EXPECT_NEAR(YGNodeLayoutGetWidth(laidOut), drawn.x, 1.0f) << "drawn at the width it is laid out with";
        EXPECT_NEAR(YGNodeLayoutGetHeight(laidOut), drawn.y, 1.0f) << "drawn at the height it is laid out with";
        if (c.numValues == 3) {
            EXPECT_NEAR(YGNodeLayoutGetWidth(laidOut), 400.0f, 1.0f) << "a given width is filled";
        } else {
            EXPECT_NEAR(YGNodeLayoutGetWidth(laidOut), fontSize * 5 * c.numValues, 1.0f) << "with no width given, five font sizes a value";
            EXPECT_GE(YGNodeLayoutGetLeft(ElementAt(4)->m_layoutNode->m_node),
                      YGNodeLayoutGetLeft(laidOut) + YGNodeLayoutGetWidth(laidOut) - 0.5f) << "the next sibling starts after it";
        }
        Publish({{0, {1}}, {1, {}}});
    }
}

// A colour indicator fills the box it is laid out with, so given no size it needs one of its own: a
// square one frame high, as ImGui's own colour button is, with its own frame padding, in a row and
// in a column it does not stretch across. Given a width, as stretched across a column, it fills it,
// and a size its style gives is kept. In a row the next sibling starts after it, and in a column
// below it. The oracles are ImGui's colour button and the engine's own indicator, each drawn in a
// frame of its own.
TEST_F(XFramesQueueTest, ColorIndicatorIsASquareOneFrameHighUnlessGivenASize) {
    // width and height are the size it is given, if any; otherwise it is a colour button's.
    struct Case { const char* name; json containerStyle; json layout; std::optional<std::pair<ImGuiStyleVar, ImVec2>> styleVar;
                  std::optional<float> width; std::optional<float> height; };
    const json row = {{"flexDirection", "row"}}, column = {{"width", 400}};
    for (const auto& c : {Case{"in a row", row, json::object(), std::nullopt, std::nullopt, std::nullopt},
                          Case{"its own frame padding", row, json::object(), std::pair{ImGuiStyleVar_FramePadding, ImVec2(11, 7)}, std::nullopt, std::nullopt},
                          Case{"in a column it does not stretch across", column, {{"alignSelf", "flex-start"}}, std::nullopt, std::nullopt, std::nullopt},
                          Case{"stretched across a column", column, json::object(), std::nullopt, 400.0f, std::nullopt},
                          Case{"given a size", row, {{"width", 40}, {"height", 10}}, std::nullopt, 40.0f, 10.0f}}) {
        SCOPED_TRACE(c.name);
        json style = c.styleVar ? StyleWithVar(c.styleVar->first, c.styleVar->second) : json::object();
        style.update(c.layout);
        json props = {{"color", json::array({"#26a69a", 1})}, {"shape", "circle"}};
        if (!style.empty()) props["style"] = style;
        Publish({{0, {1}}, {1, {2}}, {2, {3, 4}}, {3, {}}, {4, {}}}, {
            Create(2, "node", {{"style", c.containerStyle}}), Create(3, "color-indicator", props),
            Create(4, "unformatted-text", {{"text", "Online"}})});
        xf->m_frameScheduler.Invalidate(xframes::FrameReason::Imperative);
        ASSERT_TRUE(xf->Render(900, 700));
        auto* indicator = ElementAt(3);
        const auto* laidOut = indicator->m_layoutNode->m_node;
        const auto drawn = DrawnByImGui([&] {
            indicator->PreRender(xf.get()); indicator->Render(xf.get(), std::nullopt); indicator->PostRender(xf.get());
        }).item;
        // Yoga rounds layout to whole pixels.
        EXPECT_NEAR(YGNodeLayoutGetWidth(laidOut), drawn.x, 1.0f) << "drawn at the width it is laid out with";
        EXPECT_NEAR(YGNodeLayoutGetHeight(laidOut), drawn.y, 1.0f) << "drawn at the height it is laid out with";
        const auto button = DrawnByImGui([] { ImGui::ColorButton("##oracle", ImVec4(1, 0, 0, 1)); }, c.styleVar).item;
        EXPECT_NEAR(YGNodeLayoutGetWidth(laidOut), c.width.value_or(button.x), 1.0f) << "as wide as it is given, or else as a colour button";
        EXPECT_NEAR(YGNodeLayoutGetHeight(laidOut), c.height.value_or(button.y), 1.0f) << "as high as it is given, or else as a colour button";
        const auto* next = ElementAt(4)->m_layoutNode->m_node;
        if (c.containerStyle == row) {
            EXPECT_GE(YGNodeLayoutGetLeft(next), YGNodeLayoutGetLeft(laidOut) + YGNodeLayoutGetWidth(laidOut) - 0.5f)
                << "in a row the next sibling starts after it";
        } else {
            EXPECT_GE(YGNodeLayoutGetTop(next), YGNodeLayoutGetTop(laidOut) + YGNodeLayoutGetHeight(laidOut) - 0.5f)
                << "in a column the next sibling starts below it";
        }
        Publish({{0, {1}}, {1, {}}});
    }
}

// A plot is drawn across the box it is laid out with, and ImPlot draws a side of 0 at its default
// plot size, so given no size a plot needs one of its own: ImPlot's default, in a row and in a
// column it does not stretch across, or as much of it as there is room for. Given a width, as
// stretched across a column, it fills it, and a size its style gives is kept. In a row the next
// sibling starts after it, and in a column below it. ImPlot's default is the one its style holds.
// The oracle is ImPlot's own plot begun at size 0, drawn in a frame of its own.
TEST_F(XFramesQueueTest, PlotIsLaidOutAtImPlotsDefaultSizeUnlessGivenOne) {
    // width and height are the size it is given or has room for, if any; otherwise ImPlot's default,
    // which plotDefaultSize changes in ImPlot's style.
    struct Case { const char* name; json containerStyle; json style; std::optional<float> width; std::optional<float> height;
                  std::optional<ImVec2> plotDefaultSize = std::nullopt; };
    const json row = {{"flexDirection", "row"}}, column = {{"width", 600}};
    const json lowRow = {{"flexDirection", "row"}, {"height", 200}, {"alignItems", "flex-start"}};
    for (const char* type : PlotTypes) {
        for (const auto& c : {Case{"in a row", row, json::object(), std::nullopt, std::nullopt},
                              Case{"in a column it does not stretch across", column, {{"alignSelf", "flex-start"}}, std::nullopt, std::nullopt},
                              Case{"in a column narrower than it", {{"width", 250}}, {{"alignSelf", "flex-start"}}, 250.0f, std::nullopt},
                              Case{"in a row lower than it", lowRow, json::object(), std::nullopt, 200.0f},
                              Case{"stretched across a column", column, json::object(), 600.0f, std::nullopt},
                              Case{"given a size", row, {{"width", 120}, {"height", 80}}, 120.0f, 80.0f},
                              Case{"with ImPlot's default changed", row, json::object(), std::nullopt, std::nullopt, ImVec2(320, 240)}}) {
            SCOPED_TRACE(std::string(type) + ", " + c.name);
            auto& plotStyle = ImPlot::GetStyle();
            const auto plotDefaultSize = plotStyle.PlotDefaultSize;
            if (c.plotDefaultSize) plotStyle.PlotDefaultSize = *c.plotDefaultSize;
            const auto defaultSize = DrawnByImGui([] { if (ImPlot::BeginPlot("##oracle", ImVec2(0, 0))) ImPlot::EndPlot(); }).item;
            const json props = c.style.empty() ? json::object() : json{{"style", c.style}};
            Publish({{0, {1}}, {1, {2}}, {2, {3, 4}}, {3, {}}, {4, {}}}, {
                Create(2, "node", {{"style", c.containerStyle}}), Create(3, type, props),
                Create(4, "unformatted-text", {{"text", "After"}})});
            xf->m_frameScheduler.Invalidate(xframes::FrameReason::Imperative);
            ASSERT_TRUE(xf->Render(900, 700));
            auto* plot = ElementAt(3);
            const auto* laidOut = plot->m_layoutNode->m_node;
            const auto drawn = DrawnByImGui([&] {
                plot->PreRender(xf.get()); plot->Render(xf.get(), std::nullopt); plot->PostRender(xf.get());
            }).item;
            // Yoga rounds layout to whole pixels.
            EXPECT_NEAR(YGNodeLayoutGetWidth(laidOut), drawn.x, 1.0f) << "drawn at the width it is laid out with";
            EXPECT_NEAR(YGNodeLayoutGetHeight(laidOut), drawn.y, 1.0f) << "drawn at the height it is laid out with";
            EXPECT_NEAR(YGNodeLayoutGetWidth(laidOut), c.width.value_or(defaultSize.x), 1.0f) << "as wide as it is given or has room for, or else as ImPlot's default";
            EXPECT_NEAR(YGNodeLayoutGetHeight(laidOut), c.height.value_or(defaultSize.y), 1.0f) << "as high as it is given or has room for, or else as ImPlot's default";
            const auto* next = ElementAt(4)->m_layoutNode->m_node;
            if (c.containerStyle.value("flexDirection", "") == "row") {
                EXPECT_GE(YGNodeLayoutGetLeft(next), YGNodeLayoutGetLeft(laidOut) + YGNodeLayoutGetWidth(laidOut) - 0.5f)
                    << "in a row the next sibling starts after it";
            } else {
                EXPECT_GE(YGNodeLayoutGetTop(next), YGNodeLayoutGetTop(laidOut) + YGNodeLayoutGetHeight(laidOut) - 0.5f)
                    << "in a column the next sibling starts below it";
            }
            plotStyle.PlotDefaultSize = plotDefaultSize;
            Publish({{0, {1}}, {1, {}}});
        }
    }
}

// ImPlot draws a side of 0 at its default plot size, over whatever is laid out after the plot, so a
// plot whose box has a side of 0 draws nothing. Given a size, the same plot draws.
TEST_F(XFramesQueueTest, PlotWithASideOfZeroDrawsNothing) {
    struct Case { const char* name; json containerStyle; json style; bool draws; };
    const json row = {{"flexDirection", "row"}};
    for (const char* type : PlotTypes) {
        for (const auto& c : {Case{"no height", json::object(), {{"height", 0}}, false},
                              Case{"no width", row, {{"width", 0}}, false},
                              Case{"a size", row, {{"width", 120}, {"height", 80}}, true}}) {
            SCOPED_TRACE(std::string(type) + ", given " + c.name);
            Publish({{0, {1}}, {1, {2}}, {2, {3}}, {3, {}}}, {
                Create(2, "node", {{"style", c.containerStyle}}), Create(3, type, {{"style", c.style}})});
            xf->m_frameScheduler.Invalidate(xframes::FrameReason::Imperative);
            ASSERT_TRUE(xf->Render(900, 700));
            auto* plot = ElementAt(3);
            int vertices = 0;
            DrawnByImGui([&] {
                const auto* drawList = ImGui::GetWindowDrawList();
                const int before = drawList->VtxBuffer.Size;
                plot->PreRender(xf.get()); plot->Render(xf.get(), std::nullopt); plot->PostRender(xf.get());
                vertices = drawList->VtxBuffer.Size - before;
            });
            EXPECT_EQ(vertices > 0, c.draws) << vertices << " vertices drawn";
            Publish({{0, {1}}, {1, {}}});
        }
    }
}

// Where Yoga lays out a box is where it is drawn: a button inside is clicked at its laid-out centre.
class BoxLayoutTest : public XFramesQueueTest {
protected:
    void SetUp() override {
        XFramesQueueTest::SetUp();
        g_lastClick = 0;
        xf->m_onClick = [](int id) { g_lastClick = id; };
    }
    YGNodeRef Box(int id) { return ElementAt(id)->m_layoutNode->m_node; }
    float Width(int id) { return YGNodeLayoutGetWidth(Box(id)); }
    float Height(int id) { return YGNodeLayoutGetHeight(Box(id)); }
    float Left(int id) { return YGNodeLayoutGetLeft(Box(id)); }
    float Top(int id) { return YGNodeLayoutGetTop(Box(id)); }
    bool Shown(int id) { return YGNodeStyleGetDisplay(Box(id)) != YGDisplayNone; }
    void Frames(int count = 3) {
        for (int i = 0; i < count; ++i) { xf->m_frameScheduler.Invalidate(xframes::FrameReason::Imperative); ASSERT_TRUE(xf->Render(900, 700)); }
    }
    // The top-left corner of the last box of a path from the root, in the window.
    ImVec2 Corner(std::initializer_list<int> path) {
        ImVec2 at(0, 0);
        for (int id : path) { at.x += Left(id); at.y += Top(id); }
        return at;
    }
    // The centre of the last box of a path from the root, in the window.
    ImVec2 Centre(std::initializer_list<int> path) {
        const auto corner = Corner(path);
        const int last = *(path.end() - 1);
        return ImVec2(corner.x + Width(last) / 2, corner.y + Height(last) / 2);
    }
    // A di-window titled `title`, 300 by 200 when it first appears.
    json Window(const char* title, int id) { return Create(id, "di-window", {{"title", title}, {"width", 300}, {"height", 200}}); }
    // The centre of a window's child's box, in the window's content region.
    ImVec2 CentreIn(const ImGuiWindow* window, int id) {
        const ImVec2 origin = window->ContentRegionRect.Min;
        return ImVec2(origin.x + Left(id) + Width(id) / 2, origin.y + Top(id) + Height(id) / 2);
    }
    // Presses and releases the mouse at a point, and leaves.
    void Click(ImVec2 at) {
        auto& io = ImGui::GetIO();
        io.AddMousePosEvent(at.x, at.y); Frames(1);
        io.AddMouseButtonEvent(0, true); Frames(1);
        io.AddMouseButtonEvent(0, false); Frames(1);
        io.AddMousePosEvent(-FLT_MAX, -FLT_MAX); Frames();
    }
    // The windows the last frame opened directly inside the root node's, in the order it opened them.
    const ImVector<ImGuiWindow*>& WindowsInRoot() {
        const ImGuiWindow* surface = ImGui::FindWindowByName(WindowName());
        return surface->DC.ChildWindows[0]->DC.ChildWindows;
    }
};

// A tree node, a collapsing header and a tab bar draw a header across the top of their box, and a
// tab item's box is the page of its tab (ADR 0013 in xframes-core).
class HeaderLayoutTest : public BoxLayoutTest {
protected:
    // The right edge of what the last frame drew in ImGui's colour for a header, such as a selected
    // tree node's bar or a collapsing header's frame.
    float HeaderColourRight() {
        const ImU32 colour = ImGui::GetColorU32(ImGuiCol_Header);
        float right = -FLT_MAX;
        for (const ImDrawList* list : ImGui::GetDrawData()->CmdLists) {
            for (const ImDrawVert& vertex : list->VtxBuffer) {
                if (vertex.col == colour) right = std::max(right, vertex.pos.x);
            }
        }
        return right;
    }
    // The engine's only tab bar, as ImGui keeps it.
    const ImGuiTabBar* Bar() {
        ImGuiContext& g = *ImGui::GetCurrentContext();
        EXPECT_EQ(g.TabBars.GetAliveCount(), 1);
        return g.TabBars.GetByIndex(0);
    }
    // Closed in a row, with nothing else giving it a width, a header kind is as wide as its header.
    // A width or a minimum width its style gives replaces that floor, and a maximum width in pixels
    // caps it, as CSS's automatic minimum size; a flex basis does not lower it.
    void ExpectFloorInARow(const char* kind, json props, ImVec2 header) {
        const std::vector<std::pair<json, float>> cases = {
            {json::object(), header.x}, {json{{"width", 30}}, 30.0f}, {json{{"minWidth", 20}}, 20.0f},
            {json{{"maxWidth", 30}}, 30.0f}, {json{{"flexBasis", 10}}, header.x}};
        for (const auto& [style, width] : cases) {
            SCOPED_TRACE(style.dump());
            props["style"] = style;
            Publish({{0, {1}}, {1, {4}}, {4, {2, 5}}, {2, {3}}, {3, {}}, {5, {}}}, {
                Create(4, "node", {{"style", {{"flexDirection", "row"}}}}), Create(2, kind, props),
                Create(3, "di-button", {{"label", "Inside"}}), Create(5, "unformatted-text", {{"text", "Next"}})});
            Frames();
            EXPECT_FALSE(Shown(3)) << "closed";
            EXPECT_NEAR(Width(2), width, 1.0f);
            EXPECT_NEAR(Height(2), header.y, 1.0f);
            EXPECT_GE(Left(5), Left(2) + Width(2) - 0.5f) << "the next sibling starts after it";
            Publish({{0, {1}}, {1, {}}});
        }
    }
};

// A tree node is drawn as ImGui draws an unframed one. Its header is inside its box: a size its
// style gives includes the header, and padding insets the children from the header's bottom edge.
// A style patch keeps the header. Closed, it is exactly as tall as its header whatever its style's
// height, minimum height or flex growth, and its width still applies. Its bar, drawn when it is
// selected, stays within the box's width. In a row it has a floor: the frame ImGui gives a tree
// node spanning its arrow and label.
TEST_F(HeaderLayoutTest, TreeNodeKeepsItsHeaderInsideItsBox) {
    ImVec2 header;
    DrawnByImGui([&] {
        ImGui::BeginChild("box", ImVec2(600, 100));
        ImGui::TreeNodeEx("Files", ImGuiTreeNodeFlags_NoTreePushOnOpen | ImGuiTreeNodeFlags_SpanLabelWidth);
        header = ImGui::GetItemRectSize();
        ImGui::EndChild();
    });
    ASSERT_GT(header.y, 0.0f);

    Publish({{0, {1}}, {1, {2}}, {2, {3}}, {3, {}}}, {
        Create(2, "tree-node", {{"itemId", "files"}, {"label", "Files"}, {"defaultOpen", true},
            {"style", {{"width", 300}, {"height", 200}, {"padding", {{"left", 20}, {"top", 10}}}}}}),
        Create(3, "di-button", {{"label", "Inside"}})});
    Frames();
    EXPECT_NEAR(Width(2), 300.0f, 0.5f) << "the style's width";
    EXPECT_NEAR(Height(2), 200.0f, 0.5f) << "the style's height includes the header";
    EXPECT_NEAR(Left(3), 20.0f, 0.5f) << "padding insets the children";
    EXPECT_NEAR(Top(3), header.y + 10.0f, 1.0f) << "padding measures from the header's bottom edge";
    Click(Centre({1, 2, 3}));
    EXPECT_EQ(g_lastClick, 3) << "the button is drawn where it is laid out";

    Publish({{0, {1}}, {1, {2}}, {2, {3}}, {3, {}}}, {Patch(2, {{"style", {{"width", 250}, {"height", 150},
        {"minHeight", 120}, {"flexGrow", 1}, {"padding", {{"top", 4}}}}}})});
    Frames();
    EXPECT_NEAR(Height(2), Height(1), 0.5f) << "open, it grows to fill the root, as its style says";
    EXPECT_NEAR(Left(3), 0.0f, 0.5f);
    EXPECT_NEAR(Top(3), header.y + 4.0f, 1.0f) << "a style patch keeps the header";
    Click(Centre({1, 2, 3}));
    EXPECT_EQ(g_lastClick, 3);

    // Clicking the header closes it.
    const auto corner = Corner({1, 2});
    Click(ImVec2(corner.x + header.x / 2, corner.y + header.y / 2));
    EXPECT_EQ(g_lastClick, 2);
    EXPECT_FALSE(Shown(3));
    EXPECT_NEAR(Height(2), header.y, 1.0f) << "closed, exactly as tall as its header";
    EXPECT_NEAR(Width(2), 250.0f, 0.5f) << "closed, its width still applies";
    Click(ImVec2(corner.x + header.x / 2, corner.y + header.y / 2));
    EXPECT_TRUE(Shown(3));
    EXPECT_NEAR(Height(2), Height(1), 0.5f) << "open again, its style applies";
    Publish({{0, {1}}, {1, {}}});

    Publish({{0, {1}}, {1, {2}}, {2, {}}}, {Create(2, "tree-node", {{"itemId", "files"}, {"label", "Files"},
        {"selectable", true}, {"selected", true}, {"style", {{"width", 300}}}})});
    Frames();
    EXPECT_NEAR(HeaderColourRight(), Corner({1, 2}).x + 300.0f, 1.0f) << "a selected node's bar is drawn across its box and no further";
    Publish({{0, {1}}, {1, {}}});

    ExpectFloorInARow("tree-node", {{"itemId", "files"}, {"label", "Files"}}, header);
}

// A collapsing header is drawn as ImGui draws one, framed, and starts closed. Its header is inside
// its box as a tree node's is, and its frame stays within the box's width: it is drawn no further,
// and a click on its row past the box's right edge does not toggle it.
TEST_F(HeaderLayoutTest, CollapsingHeaderKeepsItsHeaderInsideItsBox) {
    ImVec2 header;
    DrawnByImGui([&] {
        ImGui::BeginChild("box", ImVec2(600, 100));
        ImGui::CollapsingHeader("Network", ImGuiTreeNodeFlags_SpanLabelWidth);
        header = ImGui::GetItemRectSize();
        ImGui::EndChild();
    });
    ASSERT_GT(header.y, 0.0f);

    Publish({{0, {1}}, {1, {2}}, {2, {3}}, {3, {}}}, {
        Create(2, "collapsing-header", {{"label", "Network"},
            {"style", {{"width", 300}, {"height", 200}, {"padding", {{"left", 20}, {"top", 10}}}}}}),
        Create(3, "di-button", {{"label", "Inside"}})});
    Frames();
    EXPECT_FALSE(Shown(3)) << "it starts closed";
    EXPECT_NEAR(Height(2), header.y, 1.0f) << "closed, exactly as tall as its header";
    EXPECT_NEAR(Width(2), 300.0f, 0.5f) << "closed, its width still applies";
    const auto corner = Corner({1, 2});
    EXPECT_NEAR(HeaderColourRight(), corner.x + 300.0f, 1.0f) << "its frame is drawn across its box and no further";

    const ImVec2 onHeader(corner.x + 10, corner.y + header.y / 2);
    Click(onHeader);
    ASSERT_TRUE(Shown(3)) << "clicking the header opens it";
    EXPECT_NEAR(Height(2), 200.0f, 0.5f) << "the style's height includes the header";
    EXPECT_NEAR(Left(3), 20.0f, 0.5f) << "padding insets the children";
    EXPECT_NEAR(Top(3), header.y + 10.0f, 1.0f) << "padding measures from the header's bottom edge";
    Click(Centre({1, 2, 3}));
    EXPECT_EQ(g_lastClick, 3) << "the button is drawn where it is laid out";
    Click(ImVec2(corner.x + 300 + 40, corner.y + header.y / 2));
    EXPECT_TRUE(Shown(3)) << "past the box, its row is not its header";

    Publish({{0, {1}}, {1, {2}}, {2, {3}}, {3, {}}}, {Patch(2, {{"style", {{"width", 250}, {"height", 150},
        {"minHeight", 120}, {"flexGrow", 1}, {"padding", {{"top", 4}}}}}})});
    Frames();
    EXPECT_NEAR(Height(2), Height(1), 0.5f) << "open, it grows to fill the root, as its style says";
    EXPECT_NEAR(Top(3), header.y + 4.0f, 1.0f) << "a style patch keeps the header";
    Click(onHeader);
    EXPECT_FALSE(Shown(3));
    EXPECT_NEAR(Height(2), header.y, 1.0f) << "closed, whatever its height, minimum height or growth";
    EXPECT_NEAR(Width(2), 250.0f, 0.5f);
    Publish({{0, {1}}, {1, {}}});

    ExpectFloorInARow("collapsing-header", {{"label", "Network"}}, header);
}

// A tab bar's header is the bar ImGui draws its tabs in. It fills the top of the box across its
// width, padding or not, and a size its style gives includes it; padding insets the selected tab's
// page from the header's bottom edge. The header is kept on a style patch and on a hover change.
TEST_F(HeaderLayoutTest, TabBarKeepsItsHeaderInsideItsBox) {
    Publish({{0, {1}}, {1, {2}}, {2, {3}}, {3, {4}}, {4, {}}}, {
        Create(2, "tab-bar", {{"style", {{"width", 400}, {"height", 300}, {"padding", {{"left", 15}, {"top", 8}}}}}}),
        Create(3, "tab-item", {{"label", "One"}}), Create(4, "di-button", {{"label", "Inside"}})});
    Frames();
    const ImGuiTabBar* bar = Bar();
    const float header = bar->BarRect.GetHeight();
    ASSERT_GT(header, 0.0f);
    const auto corner = Corner({1, 2});
    EXPECT_NEAR(bar->BarRect.Min.x, corner.x, 0.5f) << "the header starts at the box's corner";
    EXPECT_NEAR(bar->BarRect.Min.y, corner.y, 0.5f);
    EXPECT_NEAR(bar->BarRect.GetWidth(), 400.0f, 0.5f) << "and spans the box's width";
    EXPECT_NEAR(Width(2), 400.0f, 0.5f) << "the style's width";
    EXPECT_NEAR(Height(2), 300.0f, 0.5f) << "the style's height includes the header";
    EXPECT_NEAR(Left(3), 15.0f, 0.5f) << "padding insets the page";
    EXPECT_NEAR(Top(3), header + 8.0f, 1.0f) << "padding measures from the header's bottom edge";
    Click(Centre({1, 2, 3, 4}));
    EXPECT_EQ(g_lastClick, 4) << "the button is drawn where it is laid out";

    Publish({{0, {1}}, {1, {2}}, {2, {3}}, {3, {4}}, {4, {}}}, {
        Patch(2, {{"style", {{"width", 350}, {"height", 250}, {"padding", {{"top", 4}}}}}})});
    Frames();
    EXPECT_NEAR(Height(2), 250.0f, 0.5f);
    EXPECT_NEAR(Left(3), 0.0f, 0.5f);
    EXPECT_NEAR(Top(3), header + 4.0f, 1.0f) << "a style patch keeps the header";

    // Below the page, the pointer is over the bar's own box.
    ImGui::GetIO().AddMousePosEvent(corner.x + 200, corner.y + 200);
    Frames();
    ASSERT_TRUE(ElementAt(2)->m_isHovered);
    EXPECT_NEAR(Top(3), header + 4.0f, 1.0f) << "a hover change keeps the header";
    ImGui::GetIO().AddMousePosEvent(-FLT_MAX, -FLT_MAX);
    Frames();
    EXPECT_NEAR(Top(3), header + 4.0f, 1.0f);
}

// A tab item's box is its page: its style lays the page out in the bar, below the header, and its
// margin insets the page within the bar. The page is drawn where it is laid out.
TEST_F(HeaderLayoutTest, TabItemIsItsPageLaidOutInTheBar) {
    Publish({{0, {1}}, {1, {2}}, {2, {3}}, {3, {4}}, {4, {}}}, {
        Create(2, "tab-bar", {{"style", {{"width", 400}, {"height", 300}}}}),
        Create(3, "tab-item", {{"label", "One"},
            {"style", {{"margin", {{"left", 30}, {"top", 12}}}, {"padding", {{"left", 5}, {"top", 6}}}}}}),
        Create(4, "di-button", {{"label", "Inside"}})});
    Frames();
    const float header = Bar()->BarRect.GetHeight();
    ASSERT_GT(header, 0.0f);
    EXPECT_NEAR(Left(3), 30.0f, 0.5f) << "its margin insets the page";
    EXPECT_NEAR(Top(3), header + 12.0f, 1.0f) << "below the header";
    EXPECT_NEAR(Left(4), 5.0f, 0.5f) << "its padding insets its children";
    EXPECT_NEAR(Top(4), 6.0f, 0.5f);
    Click(Centre({1, 2, 3, 4}));
    EXPECT_EQ(g_lastClick, 4) << "the button is drawn where it is laid out";

    Publish({{0, {1}}, {1, {2}}, {2, {3}}, {3, {4}}, {4, {}}}, {
        Patch(3, {{"style", {{"height", 100}, {"margin", {{"top", 40}}}}}})});
    Frames();
    EXPECT_NEAR(Top(3), header + 40.0f, 1.0f);
    EXPECT_NEAR(Height(3), 100.0f, 0.5f) << "its style sizes the page";
    g_lastClick = 0;
    Click(Centre({1, 2, 3, 4}));
    EXPECT_EQ(g_lastClick, 4);
}

// Hovering a tab that is not selected changes its state, which applies its style again. Its page
// must stay out of the layout, or the selected page after it would be drawn lower for a frame.
TEST_F(HeaderLayoutTest, HoveringAnUnselectedTabKeepsItsPageOutOfTheLayout) {
    Publish({{0, {1}}, {1, {2}}, {2, {3, 4}}, {3, {5}}, {4, {6}}, {5, {}}, {6, {}}}, {
        Create(2, "tab-bar", {{"style", {{"width", 400}, {"height", 300}}}}),
        Create(3, "tab-item", {{"label", "One"}}), Create(4, "tab-item", {{"label", "Two"}}),
        Create(5, "di-button", {{"label", "First"}}), Create(6, "di-button", {{"label", "Second"}})});
    Frames();
    const ImGuiTabBar* bar = Bar();
    ASSERT_EQ(bar->Tabs.Size, 2);
    const auto tabCentre = [&](int index) {
        const ImGuiTabItem& tab = bar->Tabs[index];
        return ImVec2(bar->BarRect.Min.x + tab.Offset - bar->ScrollingAnim + tab.Width / 2, bar->BarRect.GetCenter().y);
    };
    Click(tabCentre(1));
    ASSERT_TRUE(Shown(4)) << "the second tab is selected";
    ASSERT_FALSE(Shown(3));
    const float top = Top(4);

    auto& io = ImGui::GetIO();
    for (const ImVec2 at : {tabCentre(0), ImVec2(-FLT_MAX, -FLT_MAX)}) {
        io.AddMousePosEvent(at.x, at.y);
        for (int frame = 0; frame < 3; ++frame) {
            SCOPED_TRACE(frame);
            Frames(1);
            EXPECT_FALSE(Shown(3)) << "the first tab's page stays hidden";
            EXPECT_NEAR(Top(4), top, 0.5f) << "the selected page stays where it is";
        }
        EXPECT_EQ(ElementAt(3)->m_isHovered, at.x > 0) << "the first tab's hover changes";
    }
}

// A child is drawn at its layout box, as a node is (ADR 0014 in xframes-core): its window opens at
// the box's position and size, and its children are laid out in that box. Its width and height
// props are not read. A style patch resizes it.
TEST_F(BoxLayoutTest, ChildIsDrawnAtItsBox) {
    const auto expectDrawnAt = [&](ImVec2 size) {
        ASSERT_EQ(WindowsInRoot().Size, 1);
        const ImGuiWindow* window = WindowsInRoot()[0];
        const ImVec2 corner = Corner({1, 2});
        EXPECT_GT(corner.y, 0.0f) << "below the text";
        EXPECT_NEAR(window->Pos.x, corner.x, 0.5f);
        EXPECT_NEAR(window->Pos.y, corner.y, 0.5f);
        EXPECT_NEAR(window->Size.x, size.x, 0.5f);
        EXPECT_NEAR(window->Size.y, size.y, 0.5f);
    };
    Publish({{0, {1}}, {1, {4, 2}}, {4, {}}, {2, {3}}, {3, {}}}, {
        Create(4, "unformatted-text", {{"text", "Above"}}),
        Create(2, "child", {{"width", 50}, {"height", 40},
            {"style", {{"width", 300}, {"height", 120}, {"padding", {{"left", 20}, {"top", 10}}}}}}),
        Create(3, "di-button", {{"label", "Inside"}})});
    Frames();
    expectDrawnAt({300, 120});
    EXPECT_NEAR(Left(3), 20.0f, 0.5f) << "its padding insets its children";
    EXPECT_NEAR(Top(3), 10.0f, 0.5f);
    Click(Centre({1, 2, 3}));
    EXPECT_EQ(g_lastClick, 3) << "the button is drawn where it is laid out";

    Publish({{0, {1}}, {1, {4, 2}}, {4, {}}, {2, {3}}, {3, {}}},
        {Patch(2, {{"width", 500}, {"height", 500}, {"style", {{"width", 200}, {"height", 80}}}})});
    Frames();
    expectDrawnAt({200, 80});
    g_lastClick = 0;
    Click(Centre({1, 2, 3}));
    EXPECT_EQ(g_lastClick, 3);
}

// Unstyled, a child is as big as its content and does not scroll. That holds for content measured
// while it is drawn too, such as a tree node's header. Given a height below its content's, it scrolls.
TEST_F(BoxLayoutTest, ChildIsAsBigAsItsContent) {
    const std::vector<std::pair<const char*, json>> contents = {
        {"di-button", {{"label", "Inside"}}}, {"tree-node", {{"itemId", "files"}, {"label", "Files"}}}};
    for (const auto& [kind, props] : contents) {
        SCOPED_TRACE(kind);
        Publish({{0, {1}}, {1, {2}}, {2, {3}}, {3, {}}}, {Create(2, "child"), Create(3, kind, props)});
        Frames();
        EXPECT_GT(Height(3), 0.0f) << "the content is measured";
        EXPECT_NEAR(Height(2), Height(3), 0.5f) << "as tall as its content";
        ASSERT_EQ(WindowsInRoot().Size, 1);
        const ImGuiWindow* window = WindowsInRoot()[0];
        EXPECT_NEAR(window->Size.x, Width(2), 0.5f) << "drawn at its box";
        EXPECT_NEAR(window->Size.y, Height(2), 0.5f);
        EXPECT_EQ(window->ScrollMax.x, 0.0f) << "it does not scroll";
        EXPECT_EQ(window->ScrollMax.y, 0.0f);
        Publish({{0, {1}}, {1, {}}});
    }

    Publish({{0, {1}}, {1, {2}}, {2, {3, 4, 5}}, {3, {}}, {4, {}}, {5, {}}}, {
        Create(2, "child", {{"style", {{"height", 30}}}}), Create(3, "di-button", {{"label", "One"}}),
        Create(4, "di-button", {{"label", "Two"}}), Create(5, "di-button", {{"label", "Three"}})});
    Frames();
    ASSERT_EQ(WindowsInRoot().Size, 1);
    EXPECT_NEAR(WindowsInRoot()[0]->Size.y, 30.0f, 0.5f);
    EXPECT_GT(WindowsInRoot()[0]->ScrollMax.y, 0.0f) << "a height below its content's scrolls";
}

// A window is a layout root (ADR 0014 in xframes-core). Its node is out of its parent's flow, so it
// moves none of its siblings, in a column or a row. Its children are laid out in its content region,
// from the content origin, below the title bar, and at the region's size, and are laid out again
// when the user resizes it. They are drawn there only. A window too small for any content is laid
// out empty.
TEST_F(BoxLayoutTest, WindowIsALayoutRoot) {
    struct Case { const char* name; json style; bool row; };
    for (const auto& c : {Case{"column", json::object(), false}, Case{"row", {{"flexDirection", "row"}}, true}}) {
        SCOPED_TRACE(c.name);
        Publish({{0, {1}}, {1, {2}}, {2, {3, 4, 6}}, {3, {}}, {4, {5}}, {5, {}}, {6, {}}}, {
            Create(2, "node", {{"style", c.style}}), Create(3, "unformatted-text", {{"text", "Above"}}),
            Window("Siblings", 4), Create(5, "di-button", {{"label", "Inside"}}),
            Create(6, "unformatted-text", {{"text", "Below"}})});
        Frames();
        if (c.row) EXPECT_NEAR(Left(6), Left(3) + Width(3), 0.5f) << "the window takes no space in the row";
        else EXPECT_NEAR(Top(6), Top(3) + Height(3), 0.5f) << "the window takes no space in the column";
        Publish({{0, {1}}, {1, {}}});
    }

    Publish({{0, {1}}, {1, {2}}, {2, {3, 4}}, {3, {}}, {4, {}}}, {
        Window("Tools", 2), Create(3, "di-button", {{"label", "Inside"}}), Create(4, "node", {{"style", {{"flexGrow", 1}}}})});
    Frames();
    ImGuiWindow* tools = ImGui::FindWindowByName("Tools");
    ASSERT_NE(tools, nullptr);
    const auto expectLaidOutInItsContentRegion = [&] {
        const ImVec2 content = tools->ContentRegionRect.GetSize();
        EXPECT_NEAR(Width(2), content.x, 0.5f) << "the window's node is its content region's size";
        EXPECT_NEAR(Height(2), content.y, 0.5f);
        EXPECT_NEAR(Width(4), content.x, 0.5f) << "a child that fills the window fills its content region";
        EXPECT_NEAR(Top(4) + Height(4), content.y, 0.5f);
        g_lastClick = 0;
        Click(CentreIn(tools, 3));
        EXPECT_EQ(g_lastClick, 3) << "the button is drawn from the content origin, below the title bar";
    };
    EXPECT_NEAR(Left(3), 0.0f, 0.5f);
    EXPECT_NEAR(Top(3), 0.0f, 0.5f);
    expectLaidOutInItsContentRegion();
    const float width = Width(4);
    ImGui::SetWindowSize("Tools", ImVec2(420, 260));
    Frames();
    EXPECT_GT(Width(4), width + 100.0f) << "a resize lays the window out again";
    expectLaidOutInItsContentRegion();
    g_lastClick = 0;
    Click(ImVec2(Left(3) + Width(3) / 2, Top(3) + Height(3) / 2));
    EXPECT_EQ(g_lastClick, 0) << "the button is drawn only in the window, not again at its offsets in the parent";
    ImGui::SetWindowSize("Tools", ImVec2(32, 32));
    Frames();
    ASSERT_LT(tools->ContentRegionRect.GetHeight(), 0.0f) << "at ImGui's smallest size the title bar and padding leave less than nothing";
    EXPECT_EQ(Height(2), 0.0f) << "an empty content region lays the window out empty";
}

// A window stays in front of the root's window, which covers the display, so a window it came in
// front of could not be reached again (ADR 0014 in xframes-core). A click outside the window, on
// empty space or on a button, leaves it in front, and the button still takes the click.
TEST_F(BoxLayoutTest, WindowStaysInFrontAfterAClickOutsideIt) {
    Publish({{0, {1}}, {1, {2, 4}}, {2, {3}}, {3, {}}, {4, {}}}, {
        Window("Tools", 2), Create(3, "di-button", {{"label", "Inside"}}), Create(4, "di-button", {{"label", "Outside"}})});
    Frames();
    const ImGuiWindow* tools = ImGui::FindWindowByName("Tools");
    ASSERT_NE(tools, nullptr);
    const ImVec2 button = Centre({1, 4});
    const ImVec2 empty(tools->Rect().Max.x + 50, tools->Rect().Max.y + 50);
    ASSERT_FALSE(tools->Rect().Contains(button)) << "the button is not under the window";
    const auto clickInside = [&] {
        g_lastClick = 0;
        Click(CentreIn(tools, 3));
        return g_lastClick;
    };
    ASSERT_EQ(clickInside(), 3);
    Click(empty);
    EXPECT_EQ(clickInside(), 3) << "a click on empty space leaves the window in front";
    g_lastClick = 0;
    Click(button);
    EXPECT_EQ(g_lastClick, 4) << "a button outside the window takes the click";
    EXPECT_EQ(clickInside(), 3) << "and leaves the window in front";
}
