#include <optional>
#include <widget/widget.h>

#pragma once

class XFrames;

struct WidgetStyleParts {
    std::optional<StyleColors> maybeColors;
    std::optional<StyleVars> maybeStyleVars;
    std::optional<int> maybeFontIndex;
};

struct WidgetStyle {
    std::optional<WidgetStyleParts> maybeBase;
    std::optional<WidgetStyleParts> maybeDisabled;
    std::optional<WidgetStyleParts> maybeHover;
    std::optional<WidgetStyleParts> maybeActive;

    bool HasCustomFont(std::optional<ElementState> widgetState, XFrames* view);
    [[nodiscard]] bool HasCustomStyleVar(std::optional<ElementState> widgetState, ImGuiStyleVar key) const;
    [[nodiscard]] bool HasCustomColors(std::optional<ElementState> widgetState) const;
    [[nodiscard]] bool HasCustomStyleVars(std::optional<ElementState> widgetState) const;
    StyleColors& GetCustomColors(std::optional<ElementState> widgetState);
    StyleVars& GetCustomStyleVars(std::optional<ElementState> widgetState);
    StyleColors* GetCustomColorsOrNull(std::optional<ElementState> widgetState);
    StyleVars* GetCustomStyleVarsOrNull(std::optional<ElementState> widgetState);
    int GetCustomFontId(std::optional<ElementState> widgetState, XFrames* view);
    StyleVarValue GetCustomStyleVar(std::optional<ElementState> widgetState, ImGuiStyleVar key);
};

WidgetStyleParts extractStyleParts(const json& styleDef, XFrames* view);

class StyledWidget : public Widget {
public:
    std::optional<std::unique_ptr<WidgetStyle>> m_style;

    static std::optional<WidgetStyle> ExtractStyle(const json& widgetDef, XFrames* view);

    explicit StyledWidget(XFrames* view, int id);

    StyledWidget(XFrames* view, int id, std::optional<WidgetStyle>& maybeStyle);

    void PreRender(XFrames* view) override;

    void PostRender(XFrames* view) override;

    [[nodiscard]] bool HasCustomStyles() const;

    bool HasCustomFont(XFrames* view) const;

    [[nodiscard]] bool HasCustomColors() const;

    virtual bool HasCustomWidth();

    virtual bool HasCustomHeight();

    [[nodiscard]] bool HasCustomStyleVars() const;

    void ReplaceStyle(WidgetStyle& newStyle);

    void Patch(const json& widgetPatchDef, XFrames* view) override;

    [[nodiscard]] bool HasCustomStyleVar(ImGuiStyleVar key) const;

    [[nodiscard]] StyleVarValue GetCustomStyleVar(ImGuiStyleVar key) const;
};

// A widget that draws a header across the top of its box: a tree node, a collapsing header or a
// tab bar. The header is inside the box (ADR 0013 in xframes-core). After every application of a
// style, its height is added to the style's top padding, so a size the style gives includes the
// header and the padding insets only the children. Closed, a widget is exactly as tall as its
// header, and one with a floor is at least as wide as its header, as CSS's automatic minimum size:
// a width or a minimum width the style gives replaces the floor, and a maximum width in pixels caps it.
class HeaderedWidget : public StyledWidget {
public:
    // The header as ImGui draws it. A width of 0 is no floor.
    struct Header {
        float height = 0.0f;
        float width = 0.0f;
        bool open = true;

        bool operator==(const Header&) const = default;
    };

    HeaderedWidget(XFrames* view, int id, std::optional<WidgetStyle>& maybeStyle) : StyledWidget(view, id, maybeStyle) {}

    // Takes the header measured where it is about to be drawn. A change is laid out from the next frame.
    void SetHeader(const Header& header);

    [[nodiscard]] const Header& GetHeader() const { return m_header; }

    // The width of the frame ImGui gives a header that spans its arrow and label, in the current
    // frame's font and style: the font size, the label and three frame paddings (TreeNodeBehavior).
    static float ArrowAndLabelWidth(const ImVec2& label);

    void OnLayoutStyleApplied() override;

protected:
    // Opens the window the widget is drawn in, over its box. ImGui draws a header across the work
    // rectangle of its window, so this keeps the header within the box's width. An empty box opens
    // nothing and returns false, because ImGui fills the space left for a child of size 0.
    bool BeginBox(XFrames* view) const;

private:
    Header m_header;
};
