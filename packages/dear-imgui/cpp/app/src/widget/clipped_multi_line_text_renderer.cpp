#include "widget/styled_widget.h"
#include "widget/clipped_multi_line_text_renderer.h"

void ClippedMultiLineTextRenderer::Render(XFrames* view, const std::optional<ImRect>& viewport) {
    ImGui::PushID(m_id);

    const char* buf = m_textBuffer.begin();
    const char* buf_end = m_textBuffer.end();
    ImGuiListClipper clipper;
    clipper.Begin(m_lineOffsets.Size);

    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(0, 0));

    while (clipper.Step()) {
        for (int line_no = clipper.DisplayStart; line_no < clipper.DisplayEnd; line_no++) {
            const char* line_start = buf + m_lineOffsets[line_no];
            const char* line_end = (line_no + 1 < m_lineOffsets.Size) ? (buf + m_lineOffsets[line_no + 1] - 1) : buf_end;
            ImGui::TextUnformatted(line_start, line_end);
        }
    }

    ImGui::PopStyleVar();

    // ImGui::Text("%d lines", m_lineOffsets.Size);

    ImGui::PopID();
};

void ClippedMultiLineTextRenderer::Patch(const json& widgetPatchDef, XFrames* view) {
    StyledWidget::Patch(widgetPatchDef, view);

    if (widgetPatchDef.contains("numberOfLines") && widgetPatchDef["numberOfLines"].is_number_unsigned()) {
        SetNumberOfLines(widgetPatchDef["numberOfLines"].template get<int>());
    }

    if (widgetPatchDef.contains("linesLimit") && widgetPatchDef["linesLimit"].is_number_unsigned()) {
        SetLinesLimit(widgetPatchDef["linesLimit"].template get<int>());
    }
};

bool ClippedMultiLineTextRenderer::HasInternalOps() {
    return true;
};

void ClippedMultiLineTextRenderer::HandleInternalOp(const json& opDef) {
    if (!opDef.contains("op") || !opDef["op"].is_string() || !opDef.contains("text") || !opDef["text"].is_string()) return;

    const auto op = opDef["op"].template get<std::string>();
    const auto text = opDef["text"].template get<std::string>();

    // By length: a NUL in the text does not end it.
    if (op == "setText") {
        SetData(text.data(), text.data() + text.size());
    } else if (op == "appendText") {
        AppendText(text.data(), text.data() + text.size());
    }
};

json ClippedMultiLineTextRenderer::GetDiagnosticsState() const {
    const int lines = m_lineOffsets.Size;
    const char* buf = m_textBuffer.begin();
    const std::string lastLine = lines == 0 ? std::string() : std::string(buf + m_lineOffsets[lines - 1], m_textBuffer.end());

    return {{"byteCount", m_textBuffer.size()}, {"lineCount", lines}, {"linesLimit", m_linesLimit},
        {"numberOfLines", m_numberOfLines}, {"lastLine", lastLine}};
};