#include "color_helpers.h"
#include "styled_widget.h"

class ColorIndicator final : public StyledWidget {
public:
    ImVec4 m_color;
    bool m_isCircle = false;

    static std::unique_ptr<ColorIndicator> makeWidget(const json& widgetDef, std::optional<WidgetStyle> maybeStyle, XFrames* view) {
        auto id = widgetDef["id"].template get<int>();

        ImVec4 color = ImVec4(1.0f, 0.0f, 0.0f, 1.0f);
        if (widgetDef.contains("color")) {
            auto maybeColor = extractColor(widgetDef["color"]);
            if (maybeColor.has_value()) {
                color = maybeColor.value();
            }
        }

        std::string shape = "rect";
        if (widgetDef.contains("shape") && widgetDef["shape"].is_string()) {
            shape = widgetDef["shape"].template get<std::string>();
        }

        return std::make_unique<ColorIndicator>(view, id, color, shape, maybeStyle);
    }

    ColorIndicator(XFrames* view, const int id, const ImVec4& color, const std::string& shape, std::optional<WidgetStyle>& style) : StyledWidget(view, id, style) {
        m_type = "color-indicator";
        m_color = color;
        m_isCircle = (shape == "circle");
    }

    // An indicator fills the box it is laid out with, so given no size it is a square one frame high,
    // in the widget's own style, as ImGui's own colour button is. A size its style gives, or a width
    // it is stretched to, as in a column, is the box it fills instead.
    static YGSize Measure(YGNodeConstRef node, float width, YGMeasureMode widthMode, float height, YGMeasureMode heightMode) {
        YGSize size{};
        if (const auto context = YGNodeGetContext(node)) {
            const auto widget = static_cast<ColorIndicator*>(context);
            size.width = size.height = widget->m_view->GetFrameHeight(widget);
        }
        return size;
    }

    void Render(XFrames* view, const std::optional<ImRect>& viewport) override;

    void Patch(const json& widgetPatchDef, XFrames* view) override;

    void Init(const json& elementDef) override {
        Element::Init(elementDef);

        YGNodeSetContext(m_layoutNode->m_node, this);
        YGNodeSetMeasureFunc(m_layoutNode->m_node, Measure);
    }
};
