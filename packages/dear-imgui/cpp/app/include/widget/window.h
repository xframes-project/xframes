#include "styled_widget.h"

// An ImGui window inside the native window, placed by ImGui and moved and resized by its user. It is a
// layout root (ADR 0014 in xframes-core): its node is out of its parent's flow, as a tooltip's is, so
// it takes no space where it is declared, and its children are laid out in its content region, from
// the content origin and at the region's size, as the root's children are in the native window.
class Window final : public StyledWidget {
public:
    ImGuiWindowFlags m_flags;
    bool m_open;
    std::string m_title;
    float m_width;
    float m_height;

    static std::unique_ptr<Window> makeWidget(const json& widgetDef, std::optional<WidgetStyle> maybeStyle, XFrames* view) {
        auto id = widgetDef["id"].template get<int>();
        auto title = widgetDef.contains("title") ? widgetDef["title"].template get<std::string>() : "";
        auto width = widgetDef.contains("width") ? widgetDef["width"].template get<float>() : 720.0f;
        auto height = widgetDef.contains("height") ? widgetDef["height"].template get<float>() : 480.0f;

        return std::make_unique<Window>(view, id, title, width, height, maybeStyle);

        // throw std::invalid_argument("Invalid JSON data");
    }

    Window(XFrames* view, int id, const std::string& title, float width, float height, std::optional<WidgetStyle>& style);

    void Render(XFrames* view, const std::optional<ImRect>& viewport) override;

    void Patch(const json& widgetPatchDef, XFrames* view) override;

    // Sizes the node to the content region, over any style, after every style application.
    void OnLayoutStyleApplied() override;

private:
    // The content region where the window was last drawn. A change is laid out from the next frame.
    std::optional<ImVec2> m_contentSize;

    void SetContentSize(const ImVec2& size);
};
