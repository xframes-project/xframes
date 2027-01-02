#include <imgui_internal.h>
#include <sstream>
#include <nlohmann/json.hpp>

#include "layout_node.h"

using json = nlohmann::json;

#pragma once

class XFrames;

// For simplicity, only 1 'non-base' state at a time is allowed
enum ElementState {
    ElementState_Base = 0,
    ElementState_Disabled = 1,
    ElementState_Hover = 2,
    ElementState_Active = 3,
};

struct BorderStyle {
    ImVec4 color;
    float thickness = 0;
};

struct ElementStyleParts {
    json styleDef;
    std::optional<ImVec4> backgroundColor;
    std::optional<BorderStyle> borderTop;
    std::optional<BorderStyle> borderRight;
    std::optional<BorderStyle> borderBottom;
    std::optional<BorderStyle> borderLeft;
    std::optional<BorderStyle> borderAll;
    std::optional<float> rounding;
    ImDrawFlags drawFlags = ImDrawFlags_RoundCornersNone;
};

struct ElementStyle {
    std::optional<ElementStyleParts> maybeBase;
    std::optional<ElementStyleParts> maybeDisabled;
    std::optional<ElementStyleParts> maybeHover;
    std::optional<ElementStyleParts> maybeActive;
};

BorderStyle extractBorderStyle(const json& borderStyleDef);
ElementStyleParts extractStyleParts(const json& styleDef);

class Element {
    public:
        int m_id;
        std::string m_type;
        XFrames* m_view;
        bool m_handlesChildrenWithinRenderMethod;
        bool m_isRoot;
        bool m_cull;
        bool m_isHovered = false;
        bool m_isActive = false;
        bool m_isFocused = false;
        bool m_trackMouseClickEvents = false;
        std::unique_ptr<LayoutNode> m_layoutNode;
        std::optional<ElementStyle> m_elementStyle;

        // Layout dirty check (root only)
        ImVec2 m_lastContentRegionAvail{0, 0};

        // ApplyStyle skip optimization
        ElementState m_lastAppliedState = ElementState_Base;
        bool m_styleDirty = true;

        // GetChildrenMaxBottom cache (m_cull elements)
        float m_cachedMaxBottom = 0;
        bool m_maxBottomDirty = true;

        Element(XFrames* view, int id, bool isRoot, bool cull, bool trackMouseClickEvents);
        virtual ~Element() = default;
        Element(Element&&) = default;
        Element& operator=(Element&&) = default;

        static std::unique_ptr<Element> makeElement(const json& val, XFrames* view);

        const char* GetType() const;

        virtual void Init(const json& elementDef);

        virtual const char* GetElementType();

        virtual void HandleChildren(XFrames* view, const std::optional<ImRect>& parentViewport);

        // Whether its children are laid out in it. A composite plot's items are not: they have no box
        // (xframes-core ADR 0019), so a commit keeps them out of the layout tree.
        virtual bool ChildrenInLayout() const { return true; }

        bool ShouldRenderContent(const std::optional<ImRect>& viewport) const;

        virtual bool ShouldRender(XFrames* view) const;

        virtual void PreRender(XFrames* view);

        // Runs once after coherent capture, even when this element is clipped.
        // Drain render-thread resources and clear activity before visible draw.
        virtual void PrepareFrame(XFrames* view) {}
        virtual json GetResourceDiagnostics() const { return nullptr; }

        virtual void Render(XFrames* view, const std::optional<ImRect>& viewport);

        virtual void PostRender(XFrames* view);

        virtual ElementState GetState() const;

        bool HasStyle(ElementState state);

        [[nodiscard]] const std::optional<ElementStyleParts>& GetElementStyleParts(ElementState state) const;

        void DrawBaseEffects(float width, float height) const;

        void ResetStyle();

        void ApplyStyle();

        // Called after every application of a layout style to the node, so a widget can add the
        // space it lays out itself, such as a header's, over what the style gives.
        virtual void OnLayoutStyleApplied() {}

        ImRect GetScrollingAwareViewport();

        virtual std::optional<ElementStyle> ExtractStyle(const json& elementDef);

        virtual void Patch(const json& elementPatchDef, XFrames* view);

        virtual bool HasInternalOps();

        virtual void HandleInternalOp(const json& opDef);

        // Controlled properties: values the application owns while the user may edit them,
        // such as an input's text. A commit carrying eventsApplied stores them here and
        // XFrames shows them with ApplyControlled only while the element has no edit the
        // application has not seen. Most elements have none.
        virtual const std::vector<std::string>& ControlledProps() const {
            static const std::vector<std::string> none;
            return none;
        }
        // Shows committed controlled values; a value equal to the one shown changes nothing.
        virtual void ApplyControlled(const json& values) {}
        json m_committedControlled = json::object();

        virtual float GetLayoutLeftFromParentNode(YGNodeRef node, float left);

        virtual float GetLayoutTopFromParentNode(YGNodeRef node, float top);
};

