#include <string>
#include <nlohmann/json.hpp>

#include <xframes.h>
#include <element/element.h>

using json = nlohmann::json;

#pragma once

class XFrames;

class Widget : public Element {
    public:


        // todo: does this belong here?
        inline static OnTextChangedCallback onInputTextChange_;

        explicit Widget(XFrames* view, int id);

        const char* GetElementType() override;

        void HandleChildren(XFrames* view, const std::optional<ImRect>& viewport) override;

        void SetChildrenDisplay(XFrames* view, YGDisplay display) const;

        // Its children, in child order, for a widget that draws them itself, such as a composite plot
        // (xframes-core ADR 0019). Only under the hierarchy and element locks, as Render and the
        // diagnostics hold them.
        std::vector<Element*> ChildElements() const;

        void PreRender(XFrames* view) override;

        void Render(XFrames* view, const std::optional<ImRect>& viewport) override;

        void PostRender(XFrames* view) override;

        void Patch(const json& elementPatchDef, XFrames* view) override;
};

