#include "styled_widget.h"

// A scrollable region drawn at its layout box, as a node is, with its children laid out in that box
// (ADR 0014 in xframes-core). Its style sizes it; it has no width or height props.
class Child final : public StyledWidget {
public:
    ImGuiChildFlags m_flags = ImGuiChildFlags_None;
    ImGuiWindowFlags m_window_flags = ImGuiWindowFlags_None;

    static std::unique_ptr<Child> makeWidget(const json& widgetDef, std::optional<WidgetStyle> maybeStyle, XFrames* view) {
        auto id = widgetDef["id"].template get<int>();

        return std::make_unique<Child>(view, id, maybeStyle);
    }

    Child(XFrames* view, int id, std::optional<WidgetStyle>& style);

    void Render(XFrames* view, const std::optional<ImRect>& viewport) override;
};
