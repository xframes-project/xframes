#include <nlohmann/json.hpp>

#include "styled_widget.h"
#include "color_helpers.h"

class ColorPicker final : public StyledWidget {
    protected:
        ColorPicker(XFrames* view, const int id, const ImVec4& color, std::optional<WidgetStyle>& style) : StyledWidget(view, id, style) {
            m_type = "color-picker";
            m_color = color;
        }

        // Sets `color` from def[key] when it holds a colour; a missing, null or unreadable one leaves it.
        static void ReadColor(const json& def, const char* key, ImVec4& color) {
            if (!def.contains(key) || def[key].is_null()) return;
            if (const auto maybeColor = extractColor(def[key])) color = *maybeColor;
        }

    public:
        ImVec4 m_color;

        static std::unique_ptr<ColorPicker> makeWidget(const json& widgetDef, std::optional<WidgetStyle> maybeStyle, XFrames* view) {
            const auto id = widgetDef["id"].template get<int>();

            // color is the application's colour; defaultColor only seeds a picker created without one.
            ImVec4 color(1.0f, 1.0f, 1.0f, 1.0f);
            ReadColor(widgetDef, "defaultColor", color);
            ReadColor(widgetDef, "color", color);

            return makeWidget(view, id, color, maybeStyle);
        }

        static std::unique_ptr<ColorPicker> makeWidget(XFrames* view, const int id, const ImVec4& color, std::optional<WidgetStyle>& style) {
            ColorPicker instance(view, id, color, style);
            return std::make_unique<ColorPicker>(std::move(instance));
        }

        static YGSize Measure(const YGNodeConstRef node, float width, YGMeasureMode widthMode, float height, YGMeasureMode heightMode) {
            YGSize size{};
            const auto context = YGNodeGetContext(node);
            if (context) {
                auto widget = static_cast<ColorPicker*>(context);
                const auto frameHeight = widget->m_view->GetFrameHeight(widget);

                size.width = frameHeight;
                size.height = frameHeight;
            }

            return size;
        }

        void Render(XFrames* view, const std::optional<ImRect>& viewport) override;

        void Patch(const json& widgetPatchDef, XFrames* view) override;

        bool HasCustomWidth() override;

        bool HasCustomHeight() override;

        // Under controlled values picking a colour is the user's edit: the picker shows the user's
        // colour, and the committed one returns once the application has seen the edit.
        const std::vector<std::string>& ControlledProps() const override {
            static const std::vector<std::string> props = {"color"};
            return props;
        }

        void ApplyControlled(const json& values) override { ReadColor(values, "color", m_color); }

        void Init(const json& elementDef) override {
            Element::Init(elementDef);

            YGNodeSetContext(m_layoutNode->m_node, this);
            YGNodeSetMeasureFunc(m_layoutNode->m_node, Measure);
        }
};
