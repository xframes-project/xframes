#include <algorithm>
#include <optional>

#include "widget/styled_widget.h"
#include "color_helpers.h"
#include "xframes.h"
#include "imgui_renderer.h"

bool WidgetStyle::HasCustomFont(const std::optional<ElementState> widgetState, XFrames* view) {
    const auto hasBaseValue = maybeBase.has_value() && maybeBase.value().maybeFontIndex.has_value() && view->m_renderer->IsFontIndexValid(maybeBase.value().maybeFontIndex.value());

    switch(widgetState.value_or(ElementState_Base)) {
        case ElementState_Disabled: {
            const auto hasDisabledValue = maybeDisabled.has_value() && maybeDisabled.value().maybeFontIndex.has_value() && view->m_renderer->IsFontIndexValid(maybeDisabled.value().maybeFontIndex.value());
            return hasDisabledValue || hasBaseValue;
        }

        case ElementState_Hover: {
            const auto hasOverValue = maybeHover.has_value() && maybeHover.value().maybeFontIndex.has_value() && view->m_renderer->IsFontIndexValid(maybeHover.value().maybeFontIndex.value());
            return hasOverValue || hasBaseValue;
        }

        case ElementState_Active: {
            const auto hasActiveValue = maybeActive.has_value() && maybeActive.value().maybeFontIndex.has_value() && view->m_renderer->IsFontIndexValid(maybeActive.value().maybeFontIndex.value());
            return hasActiveValue || hasBaseValue;
        }

        default:
            break;
    }

    return hasBaseValue;
}

bool WidgetStyle::HasCustomColors(const std::optional<ElementState> widgetState) const {
    const auto hasBaseValue = maybeBase.has_value() && maybeBase.value().maybeColors.has_value();

    switch(widgetState.value_or(ElementState_Base)) {
        case ElementState_Disabled: {
            const auto hasDisabledValue = maybeDisabled.has_value() && maybeDisabled.value().maybeColors.has_value();
            return hasDisabledValue || hasBaseValue;
        }

        case ElementState_Hover: {
            const auto hasHoverValue = maybeHover.has_value() && maybeHover.value().maybeColors.has_value();
            return hasHoverValue || hasBaseValue;
        }

        case ElementState_Active: {
            const auto hasActiveValue = maybeActive.has_value() && maybeActive.value().maybeColors.has_value();
            return hasActiveValue || hasBaseValue;
        }

        default:
            return hasBaseValue;
    }
}

bool WidgetStyle::HasCustomStyleVars(const std::optional<ElementState> widgetState) const {
    const auto hasBaseValue = maybeBase.has_value() && maybeBase.value().maybeStyleVars.has_value();

    switch(widgetState.value_or(ElementState_Base)) {
        case ElementState_Disabled: {
            const auto hasDisabledValue = maybeDisabled.has_value() && maybeDisabled.value().maybeStyleVars.has_value();
            return hasDisabledValue || hasBaseValue;
        }

        case ElementState_Hover: {
            const auto hasHoverValue = maybeHover.has_value() && maybeHover.value().maybeStyleVars.has_value();
            return hasHoverValue || hasBaseValue;
        }

        case ElementState_Active: {
            const auto hasActiveValue = maybeActive.has_value() && maybeActive.value().maybeStyleVars.has_value();
            return hasActiveValue || hasBaseValue;
        }

        default:
            return hasBaseValue;
    }
}

bool WidgetStyle::HasCustomStyleVar(const std::optional<ElementState> widgetState, const ImGuiStyleVar key) const {
    const auto hasBaseValue = maybeBase.has_value() && maybeBase.value().maybeStyleVars.has_value() && maybeBase.value().maybeStyleVars.value().contains(key);

    switch(widgetState.value_or(ElementState_Base)) {
        case ElementState_Disabled: {
            const auto hasDisabledValue = maybeDisabled.has_value() && maybeDisabled.value().maybeStyleVars.has_value() && maybeDisabled.value().maybeStyleVars.value().contains(key);
            return hasDisabledValue || hasBaseValue;
        }

        case ElementState_Hover: {
            const auto hasHoverValue = maybeHover.has_value() && maybeHover.value().maybeStyleVars.has_value() && maybeHover.value().maybeStyleVars.value().contains(key);
            return hasHoverValue || hasBaseValue;
        }

        case ElementState_Active: {
            const auto hasActiveValue = maybeActive.has_value() && maybeActive.value().maybeStyleVars.has_value() && maybeActive.value().maybeStyleVars.value().contains(key);
            return hasActiveValue || hasBaseValue;
        }

        default:
            return hasBaseValue;
    }
}

StyleColors& WidgetStyle::GetCustomColors(std::optional<ElementState> widgetState) {
    switch(widgetState.value_or(ElementState_Base)) {
        case ElementState_Disabled: {
            if (maybeDisabled.has_value() && maybeDisabled.value().maybeColors.has_value()) {
                return maybeDisabled.value().maybeColors.value();
            }
        }

        case ElementState_Hover: {
            if (maybeHover.has_value() && maybeHover.value().maybeColors.has_value()) {
                return maybeHover.value().maybeColors.value();
            }
        }

        case ElementState_Active: {
            if (maybeActive.has_value() && maybeActive.value().maybeColors.has_value()) {
                return maybeActive.value().maybeColors.value();
            }
        }

        default:
            break;
    }

    return maybeBase.value().maybeColors.value();
}

StyleVars& WidgetStyle::GetCustomStyleVars(std::optional<ElementState> widgetState) {
    switch(widgetState.value_or(ElementState_Base)) {
        case ElementState_Disabled: {
            if (maybeDisabled.has_value() && maybeDisabled.value().maybeStyleVars.has_value()) {
                return maybeDisabled.value().maybeStyleVars.value();
            }
        }

        case ElementState_Hover: {
            if (maybeHover.has_value() && maybeHover.value().maybeStyleVars.has_value()) {
                return maybeHover.value().maybeStyleVars.value();
            }
        }

        case ElementState_Active: {
            if (maybeActive.has_value() && maybeActive.value().maybeStyleVars.has_value()) {
                return maybeActive.value().maybeStyleVars.value();
            }
        }

        default:
            break;
    }

    return maybeBase.value().maybeStyleVars.value();
}

StyleColors* WidgetStyle::GetCustomColorsOrNull(std::optional<ElementState> widgetState) {
    switch(widgetState.value_or(ElementState_Base)) {
        case ElementState_Disabled:
            if (maybeDisabled.has_value() && maybeDisabled.value().maybeColors.has_value())
                return &maybeDisabled.value().maybeColors.value();
            [[fallthrough]];
        case ElementState_Hover:
            if (maybeHover.has_value() && maybeHover.value().maybeColors.has_value())
                return &maybeHover.value().maybeColors.value();
            [[fallthrough]];
        case ElementState_Active:
            if (maybeActive.has_value() && maybeActive.value().maybeColors.has_value())
                return &maybeActive.value().maybeColors.value();
            [[fallthrough]];
        default: break;
    }
    if (maybeBase.has_value() && maybeBase.value().maybeColors.has_value())
        return &maybeBase.value().maybeColors.value();
    return nullptr;
}

StyleVars* WidgetStyle::GetCustomStyleVarsOrNull(std::optional<ElementState> widgetState) {
    switch(widgetState.value_or(ElementState_Base)) {
        case ElementState_Disabled:
            if (maybeDisabled.has_value() && maybeDisabled.value().maybeStyleVars.has_value())
                return &maybeDisabled.value().maybeStyleVars.value();
            [[fallthrough]];
        case ElementState_Hover:
            if (maybeHover.has_value() && maybeHover.value().maybeStyleVars.has_value())
                return &maybeHover.value().maybeStyleVars.value();
            [[fallthrough]];
        case ElementState_Active:
            if (maybeActive.has_value() && maybeActive.value().maybeStyleVars.has_value())
                return &maybeActive.value().maybeStyleVars.value();
            [[fallthrough]];
        default: break;
    }
    if (maybeBase.has_value() && maybeBase.value().maybeStyleVars.has_value())
        return &maybeBase.value().maybeStyleVars.value();
    return nullptr;
}

int WidgetStyle::GetCustomFontId(std::optional<ElementState> widgetState, XFrames* view) {
    switch(widgetState.value_or(ElementState_Base)) {
        case ElementState_Disabled: {
            if (maybeDisabled.has_value() && maybeDisabled.value().maybeFontIndex.has_value()) {
                return maybeDisabled.value().maybeFontIndex.value();
            }
        }

        case ElementState_Hover: {
            if (maybeHover.has_value() && maybeHover.value().maybeFontIndex.has_value()) {
                return maybeHover.value().maybeFontIndex.value();
            }
        }

        case ElementState_Active: {
            if (maybeActive.has_value() && maybeActive.value().maybeFontIndex.has_value()) {
                return maybeActive.value().maybeFontIndex.value();
            }
        }

        default:
            break;
    }

    return maybeBase.value().maybeFontIndex.value();
}

// todo: is it really that difficult to return the variant by reference?
StyleVarValue WidgetStyle::GetCustomStyleVar(std::optional<ElementState> widgetState, ImGuiStyleVar key) {
    // if (HasCustomStyleVar(widgetState, key)) {
    //     return maybeDisabled.value().maybeFontIndex.value();
    // } else
    if (HasCustomStyleVar(ElementState_Base, key)) {
        return maybeBase.value().maybeStyleVars.value().at(key);
    } else {
        StyleVarValue nothing;

        return nothing;
    }
}

WidgetStyleParts extractStyleParts(const json& styleDef, XFrames* view) {
    auto widgetStyleParts = WidgetStyleParts{};

    if (styleDef.contains("font")
        && styleDef["font"].is_object()
        && styleDef["font"]["name"].is_string()
        && styleDef["font"]["size"].is_number_unsigned()) {

        widgetStyleParts.maybeFontIndex.emplace(view->m_renderer->GetFontIndex(
            styleDef["font"]["name"].template get<std::string>(),
            styleDef["font"]["size"].template get<int>()
        ));
    }

    if (styleDef.contains("colors") && styleDef["colors"].is_object()) {
        StyleColors colors;

        for (auto& [key, item] : styleDef["colors"].items()) {
            if (auto maybeColor = extractColor(item); maybeColor.has_value()) {
                colors[stoi(key)] = maybeColor.value();
            }
        }

        if (!colors.empty()) {
            widgetStyleParts.maybeColors.emplace(colors);
        }
    }

    if (styleDef.contains("vars") && styleDef["vars"].is_object()) {
        StyleVars styleVars;

        // Commit validation accepts any finite number, and ImGui's style variables are floats.
        for (auto& [key, item] : styleDef["vars"].items()) {
            StyleVarValue value;

            if (item.is_array() && item.size() == 2
                 && item[0].is_number() && item[1].is_number()) { // ImVec2
                value = ImVec2(
                    item[0].template get<float>(),
                    item[1].template get<float>()
                );
            } else if (item.is_number()) { // float
                value = item.template get<float>();
            }

            if (value.index() != 0) {
                styleVars[stoi(key)] = value;
            }
        }

        if (!styleVars.empty()) {
            widgetStyleParts.maybeStyleVars.emplace(styleVars);
        }
    }

    return widgetStyleParts;
}

std::optional<WidgetStyle> StyledWidget::ExtractStyle(const json& widgetDef, XFrames* view) {
    std::optional<WidgetStyle> maybeStyle;

    WidgetStyle widgetStyle;

    if (widgetDef.contains("style") && widgetDef["style"].is_object()) {
        widgetStyle.maybeBase = extractStyleParts(widgetDef["style"], view);
    }

    if (widgetDef.contains("hoverStyle") && widgetDef["hoverStyle"].is_object()) {
        widgetStyle.maybeHover = extractStyleParts(widgetDef["hoverStyle"], view);
    }

    if (widgetDef.contains("activeStyle") && widgetDef["activeStyle"].is_object()) {
        widgetStyle.maybeActive = extractStyleParts(widgetDef["activeStyle"], view);
    }

    if (widgetDef.contains("disabledStyle") && widgetDef["disabledStyle"].is_object()) {
        widgetStyle.maybeDisabled = extractStyleParts(widgetDef["disabledStyle"], view);
    }

    maybeStyle.emplace(widgetStyle);

    return maybeStyle;
};

StyledWidget::StyledWidget(XFrames* view, const int id) : Widget(view, id) {}

StyledWidget::StyledWidget(XFrames* view, const int id, std::optional<WidgetStyle>& maybeStyle) : Widget(view, id) {
    if (maybeStyle.has_value()) {
        m_style.emplace(std::make_unique<WidgetStyle>(maybeStyle.value()));
    }
}

void StyledWidget::ReplaceStyle(WidgetStyle& newStyle) {
    m_style.reset();
    m_style.emplace(std::make_unique<WidgetStyle>(newStyle));
};

void StyledWidget::Patch(const json& widgetPatchDef, XFrames* view) {
    Widget::Patch(widgetPatchDef, view);

    // Creation extracts a complete definition. Patches replace only the named
    // families: null removes one, and an object (including {}) replaces one.
    const auto patchFamily = [&](const char* name, auto member) {
        const auto it = widgetPatchDef.find(name);
        if (it == widgetPatchDef.end() || (!it->is_object() && !it->is_null())) return;
        if (!m_style) m_style.emplace(std::make_unique<WidgetStyle>());
        auto& family = (*m_style.value()).*member;
        if (it->is_null()) family.reset();
        else family = extractStyleParts(*it, view);
    };
    patchFamily("style", &WidgetStyle::maybeBase);
    patchFamily("hoverStyle", &WidgetStyle::maybeHover);
    patchFamily("activeStyle", &WidgetStyle::maybeActive);
    patchFamily("disabledStyle", &WidgetStyle::maybeDisabled);

    if (YGNodeGetParent(m_layoutNode->m_node) && YGNodeHasMeasureFunc(m_layoutNode->m_node)) {
        YGNodeMarkDirty(m_layoutNode->m_node);
    }
};

bool StyledWidget::HasCustomStyles() const {
    return m_style.has_value();
};

// Assumes m_style is not null, you should call HasCustomStyles() first
bool StyledWidget::HasCustomFont(XFrames* view) const {
    return m_style.value()->HasCustomFont(GetState(), view);
};

// Assumes m_style is not null, you should call HasCustomStyles() first
bool StyledWidget::HasCustomWidth() {
    return !YGFloatIsUndefined(YGNodeLayoutGetWidth(m_layoutNode->m_node));
};

// Assumes m_style is not null, you should call HasCustomStyles() first
bool StyledWidget::HasCustomHeight() {
    return false;
};

// Assumes m_style is not null, you should call HasCustomStyles() first
bool StyledWidget::HasCustomColors() const {
    return m_style.value()->HasCustomColors(GetState());
};

// Assumes m_style is not null, you should call HasCustomStyles() first
bool StyledWidget::HasCustomStyleVars() const {
    return m_style.value()->HasCustomStyleVars(GetState());
};

void StyledWidget::PreRender(XFrames* view) {
    const float left = YGNodeLayoutGetLeft(m_layoutNode->m_node);
    const float top = YGNodeLayoutGetTop(m_layoutNode->m_node);

    // Tab headers use ImGui's tab-bar cursor flow. Inactive tabs submit no
    // content item, so positioning them from Yoga can extend the parent without
    // an item and trigger ImGui's SetCursorPos boundary assertion.
    if (m_type != "tab-item" && !YGFloatIsUndefined(left)) {
        // printf("%d %s %f %f\n", m_id, m_type.c_str(), left, top);
        ImGui::SetCursorPos(view->LayoutPosition(left, top));
    }

    if (HasCustomWidth()) {
        const float width = YGNodeLayoutGetWidth(m_layoutNode->m_node);
        ImGui::PushItemWidth(width);
    }

    if (HasCustomStyles()) {
        const auto state = GetState();

        if (m_style.value()->HasCustomFont(state, view)) {
            view->m_renderer->PushFont(m_style.value()->GetCustomFontId(state, view));
        }

        if (auto* colors = m_style.value()->GetCustomColorsOrNull(state)) {
            for (auto const& [key, val] : *colors) {
                ImGui::PushStyleColor(key, val);
            }
        }

        if (auto* styleVars = m_style.value()->GetCustomStyleVarsOrNull(state)) {
            for (auto const& [key, val] : *styleVars) {
                if (std::holds_alternative<float>(val)) {
                    ImGui::PushStyleVar(key, std::get<float>(val));
                } else if (std::holds_alternative<ImVec2>(val)) {
                    ImGui::PushStyleVar(key, std::get<ImVec2>(val));
                } else {
                    // todo: throw?
                }
            }
        }
    }
};

void StyledWidget::PostRender(XFrames* view) {
    if (HasCustomWidth()) {
        ImGui::PopItemWidth();
    }

    if (HasCustomStyles()) {
        const auto state = GetState();

        if (m_style.value()->HasCustomFont(state, view)) {
            view->m_renderer->PopFont();
        }

        if (auto* colors = m_style.value()->GetCustomColorsOrNull(state)) {
            ImGui::PopStyleColor(colors->size());
        }

        if (auto* styleVars = m_style.value()->GetCustomStyleVarsOrNull(state)) {
            ImGui::PopStyleVar(styleVars->size());
        }
    }

    // todo: need a way to track state changes that does not kill performance
    const auto isHovered = ImGui::IsItemHovered(ImGuiHoveredFlags_DelayNone);
    const auto isActive = ImGui::IsItemActive();
    const auto isFocused = ImGui::IsItemFocused();

    auto hoveredStateChanged = false;
    auto activeStateChanged = false;
    auto focusedStateChanged = false;

    if (m_isHovered != isHovered) {
        hoveredStateChanged = true;
        m_isHovered = isHovered;
    }

    if (m_isActive != isActive) {
        activeStateChanged = true;
        m_isActive = isActive;
    }

    if (m_isFocused != isFocused) {
        focusedStateChanged = true;
        m_isFocused = isFocused;
    }

    if (hoveredStateChanged || activeStateChanged || focusedStateChanged) {
        ApplyStyle();
        // These styles were selected after drawing this item. Keep the next
        // frame pending so its pixels/layout represent the new interaction state.
        view->m_frameScheduler.Invalidate(xframes::FrameReason::Layout);
    }
};

bool StyledWidget::HasCustomStyleVar(const ImGuiStyleVar key) const {
    if (!m_style.has_value()) {
        return false;
    }

    return m_style.value()->HasCustomStyleVar(GetState(), key);
};

// todo: is it really that difficult to return the variant by reference?
StyleVarValue StyledWidget::GetCustomStyleVar(const ImGuiStyleVar key) const {
    if (!m_style.has_value()) {
        StyleVarValue nothing;

        return nothing;
    }

    return m_style.value()->GetCustomStyleVar(GetState(), key);
};

namespace {
// Yoga resolves the top or bottom edge from the edge itself, then vertical, then all. A layout style
// sets padding in points only.
float StylePadding(const YGNodeConstRef node, const YGEdge edge) {
    for (const auto candidate : {edge, YGEdgeVertical, YGEdgeAll}) {
        const YGValue value = YGNodeStyleGetPadding(node, candidate);
        if (value.unit == YGUnitPoint) return value.value;
    }
    return 0.0f;
}

bool IsGiven(const YGValue length) {
    return length.unit == YGUnitPoint || length.unit == YGUnitPercent;
}
}

float HeaderedWidget::ArrowAndLabelWidth(const ImVec2& label) {
    return ImGui::GetFontSize() + label.x + ImGui::GetStyle().FramePadding.x * 3.0f;
}

void HeaderedWidget::SetHeader(const Header& header) {
    if (header == m_header) return;
    m_header = header;
    m_styleDirty = true;
    ApplyStyle();
    m_view->m_frameScheduler.Invalidate(xframes::FrameReason::Layout);
}

void HeaderedWidget::OnLayoutStyleApplied() {
    const YGNodeRef node = m_layoutNode->m_node;

    if (m_header.width > 0.0f && !IsGiven(YGNodeStyleGetWidth(node)) && !IsGiven(YGNodeStyleGetMinWidth(node))) {
        const YGValue maxWidth = YGNodeStyleGetMaxWidth(node);
        YGNodeStyleSetMinWidth(node, maxWidth.unit == YGUnitPoint ? std::min(m_header.width, maxWidth.value) : m_header.width);
    }

    if (m_header.open) {
        YGNodeStyleSetPadding(node, YGEdgeTop, StylePadding(node, YGEdgeTop) + m_header.height);
    } else {
        // Yoga never lays a box out smaller than its padding, and its bounds win over its size,
        // basis, growth and stretch.
        YGNodeStyleSetPadding(node, YGEdgeTop, m_header.height);
        YGNodeStyleSetPadding(node, YGEdgeBottom, 0.0f);
        YGNodeStyleSetHeight(node, m_header.height);
        YGNodeStyleSetMinHeight(node, m_header.height);
        YGNodeStyleSetMaxHeight(node, m_header.height);
    }
}

bool HeaderedWidget::BeginBox(XFrames* view) const {
    const YGNodeRef node = m_layoutNode->m_node;
    const float width = YGNodeLayoutGetWidth(node);
    const float height = YGNodeLayoutGetHeight(node);

    if (!(width > 0.0f && height > 0.0f)) {
        // An item, so that the cursor set for this widget does not extend its window on its own.
        ImGui::Dummy(ImVec2(0.0f, 0.0f));
        return false;
    }

    ImGui::SetCursorPos(view->LayoutPosition(YGNodeLayoutGetLeft(node), YGNodeLayoutGetTop(node)));
    ImGui::BeginChild("##", ImVec2(width, height), ImGuiChildFlags_None);
    return true;
}
