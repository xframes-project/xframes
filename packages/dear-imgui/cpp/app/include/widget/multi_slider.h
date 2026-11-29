#include "styled_widget.h"

class MultiSlider final : public StyledWidget {
    protected:
        MultiSlider(XFrames* view, const int id, const float min, const float max, const int numValues, const int decimalDigits, std::optional<WidgetStyle>& style) : StyledWidget(view, id, style) {
            m_type = "multi-slider";
            m_numValues = numValues;
            m_values.assign(numValues, 0.0f);
            m_min = min;
            m_max = max;
            m_decimalDigits = decimalDigits;
        }

    public:
        // One value for each slider, 2 to 4 of them; m_numValues is their number.
        std::vector<float> m_values;
        float m_min;
        float m_max;
        int m_numValues;
        int m_decimalDigits;

        static std::unique_ptr<MultiSlider> makeWidget(const json& widgetDef, std::optional<WidgetStyle> maybeStyle, XFrames* view) {
            const auto id = widgetDef["id"].template get<int>();
            // values is the application's values, and sets their number when numValues is absent;
            // defaultValues only seeds a multi-slider without them.
            const bool hasValues = widgetDef.contains("values") && widgetDef["values"].is_array();
            const auto numValues = widgetDef.contains("numValues") && widgetDef["numValues"].is_number() ? widgetDef["numValues"].template get<int>()
                : hasValues ? static_cast<int>(widgetDef["values"].size()) : 2;
            const auto decimalDigits = widgetDef.contains("decimalDigits") && widgetDef["decimalDigits"].is_number() ? widgetDef["decimalDigits"].template get<int>() : 0;

            const auto min = widgetDef.contains("min") && widgetDef["min"].is_number() ? widgetDef["min"].template get<float>() : 0.0f;
            const auto max = widgetDef.contains("max") && widgetDef["max"].is_number() ? widgetDef["max"].template get<float>() : 10.0f;

            MultiSlider instance(view, id, min, max, numValues, decimalDigits, maybeStyle);
            if (hasValues) {
                instance.SetValues(widgetDef["values"]);
            } else if (widgetDef.contains("defaultValues") && widgetDef["defaultValues"].is_array() && widgetDef["defaultValues"].size() == numValues) {
                instance.SetValues(widgetDef["defaultValues"]);
            }
            return std::make_unique<MultiSlider>(std::move(instance));
        }

        // Shows `values`, as many as there are: their number becomes the slider's.
        void SetValues(const json& values) {
            m_values.clear();
            for (const auto& value : values) m_values.push_back(value.template get<float>());
            SetNumValues(static_cast<int>(m_values.size()));
        }

        // Keeps the values it can and adds zeros; a new number of values changes the natural width.
        // numValues is not controlled: while the user has an edit the application has not seen, a
        // patch of it still applies, so the user's values are shown padded or cut until the committed
        // values return, and a move meanwhile reports as many values as the application now has.
        void SetNumValues(const int numValues) {
            m_values.resize(numValues, 0.0f);
            if (numValues == m_numValues) return;
            m_numValues = numValues;
            if (m_layoutNode && YGNodeGetParent(m_layoutNode->m_node)) YGNodeMarkDirty(m_layoutNode->m_node);
        }

        // A multi-slider has a natural width of five font sizes for each value, so one of two values
        // is as wide as a slider, and in a row it leaves room for its siblings; a width it is given
        // exactly, as a stretched column item, it fills. ImGui divides the width among its sliders.
        static YGSize Measure(const YGNodeConstRef node, float width, YGMeasureMode widthMode, float height, YGMeasureMode heightMode) {
            YGSize size{};
            const auto context = YGNodeGetContext(node);
            if (context) {
                const auto widget = static_cast<MultiSlider*>(context);

                const float natural = widget->m_view->GetWidgetFontSize(widget) * 5.0f * static_cast<float>(widget->m_numValues);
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

        // Under controlled values moving one of the sliders is the user's edit: the multi-slider shows
        // the user's values, and the committed ones return once the application has seen the edit.
        const std::vector<std::string>& ControlledProps() const override {
            static const std::vector<std::string> props = {"values"};
            return props;
        }

        void ApplyControlled(const json& values) override {
            if (values.contains("values") && values["values"].is_array()) SetValues(values["values"]);
        }

        void Init(const json& elementDef) override {
            Element::Init(elementDef);

            YGNodeSetContext(m_layoutNode->m_node, this);
            YGNodeSetMeasureFunc(m_layoutNode->m_node, Measure);
        }
};
