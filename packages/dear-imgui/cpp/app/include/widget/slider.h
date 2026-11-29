#include "styled_widget.h"

class Slider final : public StyledWidget {
    protected:
        Slider(XFrames* view, const int id, const float defaultValue, const float min, const float max, const std::string& sliderType, const int decimalDigits, std::optional<WidgetStyle>& style) : StyledWidget(view, id, style) {
            m_type = "slider";
            m_decimalDigits = decimalDigits;
            m_isAngle = (sliderType == "angle");
            m_value = defaultValue;
            m_min = min;
            m_max = max;

            if (m_min > m_max) {
                m_min = m_max;
            }
        }

    public:
        bool m_isAngle = false;
        float m_value;
        float m_min;
        float m_max;
        // Digits after the decimal point, 0 to 9, which are also the slider's precision: ImGui rounds
        // a moved value to the format it draws with.
        int m_decimalDigits;

        static std::unique_ptr<Slider> makeWidget(const json& widgetDef, std::optional<WidgetStyle> maybeStyle, XFrames* view) {
            const auto id = widgetDef["id"].template get<int>();
            // value is the application's value; defaultValue only seeds a slider without one.
            const auto valueKey = widgetDef.contains("value") && widgetDef["value"].is_number() ? "value" : "defaultValue";
            const auto initialValue = widgetDef.contains(valueKey) && widgetDef[valueKey].is_number() ? widgetDef[valueKey].template get<float>() : 0.0f;
            const auto min = widgetDef.contains("min") && widgetDef["min"].is_number() ? widgetDef["min"].template get<float>() : 0.0f;
            const auto max = widgetDef.contains("max") && widgetDef["max"].is_number() ? widgetDef["max"].template get<float>() : 10.0f;
            const auto sliderType = widgetDef.contains("sliderType") && widgetDef["sliderType"].is_string() ? widgetDef["sliderType"].template get<std::string>() : "default";
            const auto decimalDigits = widgetDef.contains("decimalDigits") && widgetDef["decimalDigits"].is_number_integer() ? widgetDef["decimalDigits"].template get<int>() : 0;

            return makeWidget(view, id, initialValue, min, max, sliderType, decimalDigits, maybeStyle);

            // throw std::invalid_argument("Invalid JSON data");
        }

        static std::unique_ptr<Slider> makeWidget(XFrames* view, const int id, const float defaultValue, const float min, const float max, const std::string& sliderType, const int decimalDigits, std::optional<WidgetStyle>& style) {
            Slider instance(view, id, defaultValue, min, max, sliderType, decimalDigits, style);
            return std::make_unique<Slider>(std::move(instance));
        }

        // A slider has a natural width of ten font sizes, like a progress bar, so in a row
        // it leaves room for its siblings; a width it is given exactly, as a stretched column item,
        // it fills. It is drawn at the laid-out width and one frame tall, in the widget's own style.
        static YGSize Measure(const YGNodeConstRef node, float width, YGMeasureMode widthMode, float height, YGMeasureMode heightMode) {
            YGSize size{};
            const auto context = YGNodeGetContext(node);
            if (context) {
                auto widget = static_cast<Slider*>(context);

                const float natural = widget->m_view->GetWidgetFontSize(widget) * 10.0f;
                if (widthMode == YGMeasureModeExactly) {
                    size.width = width;
                } else if (widthMode == YGMeasureModeAtMost) {
                    size.width = std::min(natural, width);
                } else {
                    size.width = natural;
                }
                size.height = widget->m_view->GetFrameHeight(widget);
            }

            return size;
        }

        void Render(XFrames* view, const std::optional<ImRect>& viewport) override;

        void Patch(const json& widgetPatchDef, XFrames* view) override;

        bool HasInternalOps() override;
        void HandleInternalOp(const json& opDef) override;

        // Under controlled values moving the slider is the user's edit: the slider shows the user's
        // value, and the committed value returns once the application has seen the edit.
        const std::vector<std::string>& ControlledProps() const override {
            static const std::vector<std::string> props = {"value"};
            return props;
        }

        void ApplyControlled(const json& values) override {
            if (values.contains("value") && values["value"].is_number()) m_value = values["value"].template get<float>();
        }

        void Init(const json& elementDef) override {
            Element::Init(elementDef);

            YGNodeSetContext(m_layoutNode->m_node, this);
            YGNodeSetMeasureFunc(m_layoutNode->m_node, Measure);
        }
};
