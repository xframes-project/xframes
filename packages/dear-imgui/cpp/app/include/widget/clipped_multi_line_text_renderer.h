#include "styled_widget.h"

// todo: should we preallocate buffer size?
class ClippedMultiLineTextRenderer final : public StyledWidget {
    protected:
        ClippedMultiLineTextRenderer(XFrames* view, const int id, const int numberOfLines, std::optional<WidgetStyle>& style) : StyledWidget(view, id, style) {
            m_type = "clipped-multi-line-text-renderer";
            m_numberOfLines = numberOfLines;
            // A new widget holds one empty line, so the first text appended starts it.
            Clear();
        }

    public:
        int m_numberOfLines;
        // 0 keeps every line; otherwise only the last m_linesLimit lines are kept.
        int m_linesLimit = 0;
        ImVector<int> m_lineOffsets;
        ImGuiTextBuffer m_textBuffer;

        static std::unique_ptr<ClippedMultiLineTextRenderer> makeWidget(const json& widgetDef, std::optional<WidgetStyle> maybeStyle, XFrames* view) {
            const auto id = widgetDef["id"].template get<int>();
            int numberOfLines = 10;

            if (widgetDef.contains("numberOfLines") && widgetDef["numberOfLines"].is_number_unsigned()) {
                numberOfLines = widgetDef["numberOfLines"].template get<int>();
            }

            auto widget = makeWidget(view, id, numberOfLines, maybeStyle);
            if (widgetDef.contains("linesLimit") && widgetDef["linesLimit"].is_number_unsigned()) {
                widget->SetLinesLimit(widgetDef["linesLimit"].template get<int>());
            }

            return widget;

            // throw std::invalid_argument("Invalid JSON data");
        }

        static std::unique_ptr<ClippedMultiLineTextRenderer> makeWidget(XFrames* view, int id, const int numberOfLines, std::optional<WidgetStyle>& style) {
            ClippedMultiLineTextRenderer instance(view, id, numberOfLines, style);

            return std::make_unique<ClippedMultiLineTextRenderer>(std::move(instance));
        }

        static YGSize Measure(const YGNodeConstRef node, float width, YGMeasureMode widthMode, float height, YGMeasureMode heightMode) {
            YGSize size{};
            const auto context = YGNodeGetContext(node);
            if (context) {
                auto widget = static_cast<ClippedMultiLineTextRenderer*>(context);

                size.width = width;
                size.height = widget->m_view->GetFrameHeight(widget) * static_cast<float>(widget->m_numberOfLines);
            }

            return size;
        }

        void Render(XFrames* view, const std::optional<ImRect>& viewport) override;

        void Patch(const json& widgetPatchDef, XFrames* view) override;

        bool HasInternalOps() override;

        // setText replaces the text, appendText appends to it: {"op": ..., "text": string}.
        void HandleInternalOp(const json& opDef) override;

        json GetDiagnosticsState() const;

        void SetNumberOfLines(int numberOfLines) {
            m_numberOfLines = numberOfLines;
        }

        void SetLinesLimit(int linesLimit) {
            m_linesLimit = linesLimit;
            TrimToLimit();
        }

        // Drops the oldest lines beyond the limit, with their text.
        void TrimToLimit() {
            if (m_linesLimit <= 0 || m_lineOffsets.Size <= m_linesLimit) return;
            const int dropped = m_lineOffsets.Size - m_linesLimit;
            const int cut = m_lineOffsets[dropped];
            m_textBuffer.Buf.erase(m_textBuffer.Buf.begin(), m_textBuffer.Buf.begin() + cut);
            m_lineOffsets.erase(m_lineOffsets.begin(), m_lineOffsets.begin() + dropped);
            for (auto& offset : m_lineOffsets) offset -= cut;
        }

        void Clear() {
            m_lineOffsets.clear();
            m_lineOffsets.push_back(0);
            m_textBuffer.clear();
        }

        // Without strEnd, str ends at its first NUL; with it, the text may hold NULs.
        void SetData(const char* str, const char* strEnd = nullptr) {
            Clear();
            AppendText(str, strEnd);
        }

        void AppendText(const char* str, const char* strEnd = nullptr) {
            int old_size = m_textBuffer.size();

            m_textBuffer.append(str, strEnd);

            for (const int new_size = m_textBuffer.size(); old_size < new_size; old_size++)
                if (m_textBuffer[old_size] == '\n')
                    m_lineOffsets.push_back(old_size + 1);

            TrimToLimit();
        }

        void Init(const json& elementDef) override {
            Element::Init(elementDef);

            YGNodeSetContext(m_layoutNode->m_node, this);
            YGNodeSetMeasureFunc(m_layoutNode->m_node, Measure);
        }
};