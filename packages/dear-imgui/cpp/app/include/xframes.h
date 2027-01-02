#ifndef __EMSCRIPTEN__
#include <GLES3/gl3.h>
#endif

#include <queue>
#include <string>
#include <mutex>
#include <atomic>
#include <memory>
#include <new>
#include <rpp/rpp.hpp>
#include "imgui.h"
#include "imgui_internal.h"
#include <nlohmann/json.hpp>
#include "yoga/YGEnums.h"

#include "shared.h"
#include "imgui_helpers.h"
#include "texture_helpers.h"
#include "commit.h"
#include "frame_scheduler.h"
#include "map_worker.h"

using json = nlohmann::json;

#pragma once

class ImGuiRenderer;
class Widget;
class MapGenerator;
class Element;
class StyledWidget;
class LayoutNode;
struct WidgetStyle;

struct CommitRequest {
    xframes::CommitBatch batch;
    xframes::CommitResult result;
    std::exception_ptr exception;
    bool completed = false;
};

class XFrames {
    private:
        // SetLogText and AppendLogText: the locks, checks and frame invalidation they share.
        void WriteLogText(int id, const char* text, size_t length, bool replace);
        // SetPlotPoints and AppendPlotPoints: the same, for a line or scatter plot's series or a line item's.
        void WritePlotPoints(int id, int series, const double* xy, size_t count, bool replace);

        friend class XFramesTest;
        friend class Element;
        friend class Widget;

        std::optional<std::string> m_rawStyleOverridesDefs;

        const char* m_windowId;

        // The root's window covers the display, so it stays behind every other ImGui window, even
        // when focused (ADR 0014 in xframes-core).
        ImGuiWindowFlags m_window_flags = ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoNavInputs | ImGuiWindowFlags_NoNavFocus | ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoBringToFrontOnFocus;

        // Lock order: structural dispatch -> subject -> hierarchy -> elements. A widget operation
        // takes structural dispatch, then elements.
        // Rendering takes hierarchy -> elements. Publication holds both for the
        // entire preflight/application/revision boundary.
        std::mutex m_commitMutex;
        uint64_t m_nativeSequence = 0;
        uint64_t m_nativeRevision = 0;
        std::atomic<uint64_t> m_visibleRevision{0};
        std::unordered_set<int> m_publicationOwnedIds;
        std::atomic<bool> m_surfaceQuarantined{false};
        std::atomic<bool> m_runtimeDisposed{false};
        bool m_subjectsReady = false;
        rpp::subjects::serialized_replay_subject<std::weak_ptr<CommitRequest>> m_elementOpSubject;
        rpp::composite_disposable_wrapper m_commitSubscription = rpp::composite_disposable_wrapper::make();
        json m_lastCommitDiagnostics;
        xframes::CommitResult DispatchCommit(xframes::CommitBatch batch);
        xframes::CommitResult ApplyCommitOperations(xframes::CommitBatch& batch);
        void ApplyCompleteChildLists(xframes::PublicationPlan& plan, std::vector<int>& destroyedIds);
        void ApplyChangedChildLists(const xframes::ChangedPublicationPlan& plan, std::vector<int>& destroyedIds);
        // Widget events numbered by NoteWidgetEvent. m_unsyncedEdits holds, per element, the
        // last event no commit has acknowledged yet. Taken last: after the tree locks, and
        // after an embedder's own event lock.
        std::mutex m_eventMutex;
        uint64_t m_eventSequence = 0;
        std::unordered_map<int, uint64_t> m_unsyncedEdits;
        // Shows committed controlled values where the element has no unacknowledged edit.
        void SyncControlledUnlocked(uint64_t eventsApplied, const std::unordered_set<int>& touched);

        std::unordered_map<std::string, std::function<std::unique_ptr<Element>(const json&, std::optional<WidgetStyle>, XFrames*)>> m_element_init_fn;

        std::unordered_map<int, std::unique_ptr<Element>> m_elements;
        std::mutex m_elements_mutex;
        std::unordered_map<int, std::vector<int>> m_hierarchy;
        // The parent of every publication-owned node (0 for roots); kept with m_hierarchy
        // by publication so a changed-list commit can validate without copying the tree.
        std::unordered_map<int, int> m_parentOf;
        std::mutex m_hierarchy_mutex;

        bool m_debug;
        bool m_debugFocusRequested = false; // consumed on the render thread

        std::atomic<bool> m_diagnosticsEnabled{false};
        std::mutex m_diagnosticsMutex;
        json m_diagnosticsFrame = {{"enabled", false}};
        json m_pendingDiagnosticsFrame;
        std::optional<xframes::FrameScheduler::Frame> m_pendingFrame;
        struct PrefetchEvent { xframes::FrameScheduler::Source source; int id, completed, total; };
        std::mutex m_resourceEventMutex;
        std::unordered_map<int, PrefetchEvent> m_prefetchEvents;
#ifndef __EMSCRIPTEN__
        MapWorker m_mapWorker;
#endif
        std::unordered_map<int, double> m_diagnosticsLastInternalOpMs; // element-mutex owned
        json BuildDiagnosticsStateUnlocked();

        void CreateElementUnlocked(const json& elementDef);

        void PatchElementUnlocked(const json& patchDef);



        void DestroyElementUnlocked(int id, std::vector<int>* destroyedIds);
        
        void SetUpFloatFormatChars();

        void SetUpElementCreatorFunctions();

        // Render traversal helpers require Render's hierarchy/element locks.
        // Widget/Element call them while constructing that same frame.
        void RenderElementById(int id, const std::optional<ImRect>& viewport = std::nullopt);
        void RenderDebugWindow();
        void SetChildrenDisplay(int id, YGDisplay display);
        void RenderChildren(int id, const std::optional<ImRect>& viewport = std::nullopt);
        void RenderElementTree(int id = 0);
        void RenderElements(int id = 0, const std::optional<ImRect>& viewport = std::nullopt);
        float GetChildrenMaxBottom(int parentId) const;
        void InvalidateMaxBottomCaches();

    public:
        // Yoga positions are relative to the parent element; ImGui cursor positions to the current
        // window. A container that draws its children in place, without a window of its own
        // (group, text-wrap), pushes its position so that its children are placed from it.
        std::vector<std::pair<ImGuiWindow*, ImVec2>> m_layoutOrigins;
        void PushLayoutOrigin();
        void PopLayoutOrigin();
        ImVec2 LayoutPosition(float left, float top) const;

        xframes::FrameScheduler m_frameScheduler;
        ImGuiRenderer* m_renderer = nullptr;

        std::unordered_map<int, std::unique_ptr<char[]>> m_floatFormatChars;

        ImGuiStyle m_appStyle;

        OnInitCallback m_onInit = nullptr;
        OnTextChangedCallback m_onInputTextChange = nullptr;
        OnComboChangedCallback m_onComboChange = nullptr;
        OnNumericValueChangedCallback m_onNumericValueChange = nullptr;
        OnMultipleNumericValuesChangedCallback m_onMultiValueChange = nullptr;
        OnBooleanValueChangedCallback m_onBooleanValueChange = nullptr;
        OnClickCallback m_onClick = nullptr;
        OnTableSortCallback m_onTableSort = nullptr;
        OnTableFilterCallback m_onTableFilter = nullptr;
        OnTableRowClickCallback m_onTableRowClick = nullptr;
        OnTableRangeCallback m_onTableRange = nullptr; // virtual-table visible rows; optional
        OnTableItemActionCallback m_onTableItemAction = nullptr;
        OnPrefetchProgressCallback m_onPrefetchProgress = nullptr;
        std::function<void(xframes::FrameScheduler::Source, int, int, int)> m_onGuardedPrefetchProgress;
        OnScriptErrorCallback m_onScriptError = nullptr;

        XFrames(const char* newWindowId, std::optional<std::string> rawStyleOverridesDefs);
        ~XFrames();
        void Dispose(); // Render-thread shutdown; ordering metadata remains observable.

        void Init(ImGuiRenderer* renderer);

        void SetDebug(bool debug);

        // Observational test API. Frame snapshots are copied from the render thread.
        void SetDiagnosticsEnabled(bool enabled);
        json GetDiagnosticsFrame();
        json GetDiagnosticsState(); // CPU-only snapshot for native tests
        void CompleteDiagnosticsFrame();
        void AbandonFrame();
        void QueuePrefetchProgress(xframes::FrameScheduler::Source source, int id, int completed, int total);
        void FlushResourceEvents(); // Called after Render releases tree locks.
#ifndef __EMSCRIPTEN__
        MapWorker& GetMapWorker() { return m_mapWorker; }
#endif
        static double DiagnosticsNowMs();

        void ShowDebugWindow();

        void SetUpSubjects();

        void SetTableRangeHandler(OnTableRangeCallback onTableRangeFn) { m_onTableRange = onTableRangeFn; }

        void SetEventHandlers(
            OnInitCallback onInitFn,
            OnTextChangedCallback onInputTextChangeFn,
            OnComboChangedCallback onComboChangeFn,
            OnNumericValueChangedCallback onNumericValueChangeFn,
            OnMultipleNumericValuesChangedCallback onMultiValueChangeFn,
            OnBooleanValueChangedCallback onBooleanValueChangeFn,
            OnClickCallback onClickFn,
            OnTableSortCallback onTableSortFn,
            OnTableFilterCallback onTableFilterFn,
            OnTableRowClickCallback onTableRowClickFn,
            OnTableItemActionCallback onTableItemActionFn,
            OnPrefetchProgressCallback onPrefetchProgressFn,
            OnScriptErrorCallback onScriptErrorFn
        );

        void PrepareForRender();

        bool Render(int window_width, int window_height);


        // Synchronous structural API. uint64 counters use decimal strings on the wire.
        xframes::CommitResult ApplyCommit(std::string_view serializedCommit);
        json GetCommitState();
        // The native revision of the tree that frames show: stored where the revision
        // advances, under the visibility locks. An event raised while a frame is built
        // belongs to this tree. Safe to read from any thread.
        uint64_t VisibleRevision() const { return m_visibleRevision.load(std::memory_order_acquire); }
        // Numbers a widget event raised on element `id` (0 for none) and returns its sequence.
        // An embedder that publishes with eventsApplied calls it for every widget event, in
        // the order it queues them. Safe from any thread, including inside event callbacks.
        uint64_t NoteWidgetEvent(int id);
        uint64_t LastEventSequence();



        bool IsElementAlive(int id);


        // Hands a widget operation to its widget at once, under the commit and element locks;
        // false when the node is not alive or the surface is quarantined. A widget that takes
        // no operations ignores it. Exceptions the widget throws reach the caller.
        bool DeliverElementInternalOp(int id, const json& opDef);
        // The Node, Wasm and runner bindings' form: parses, then delivers as DeliverElementInternalOp;
        // a malformed operation or a widget's exception is printed, not thrown.
        void QueueElementInternalOp(int id, std::string& widgetOpDef);

        void AppendTextToClippedMultiLineTextRenderer(int id, const std::string& data);

        // Replace or append to a log view's text: `length` bytes from `text`, which may hold NULs; nothing
        // is parsed. Throws std::invalid_argument for an unknown node, a quarantined surface or a node that
        // is not a clipped-multi-line-text-renderer. Returns once the widget holds the text.
        void SetLogText(int id, const char* text, size_t length);
        void AppendLogText(int id, const char* text, size_t length);

        // Replace or append to one series of a line or scatter plot or a line or bars item: `count` x, y pairs
        // from `xy`, interleaved; nothing is parsed (xframes-core ADR 0018). A scatter plot and a line or bars
        // item have series 0 (ADR 0019). Throws std::invalid_argument for an unknown node, a quarantined
        // surface, a node that is not a plot-line, plot-scatter, plot-item-line or plot-item-bars, a series
        // index it does not have, or a null `xy` with a nonzero count, before changing anything. Returns once
        // the widget holds the points.
        void SetPlotPoints(int id, int series, const double* xy, size_t count);
        void AppendPlotPoints(int id, int series, const double* xy, size_t count);

        // Replace a candles item's rows (xframes-core ADR 0019): `count` rows of five doubles from `rows`, time,
        // open, high, low and close; nothing is parsed, and no rows clears them. There is no append. The item
        // keeps its newest dataPointsLimit rows. Throws std::invalid_argument for an unknown node, a
        // quarantined surface, a node that is not a plot-item-candles, or a null `rows` with a nonzero count,
        // before changing anything. Returns once the item holds the rows.
        void SetCandles(int id, const double* rows, size_t count);

        std::vector<int> GetChildren(int id);

        json GetAvailableFonts();

        template <typename T>
        void ExtractNumberFromStyleDef(const json& styleDef, const char* key, T& value);

        void ExtractBooleanFromStyleDef(const json& styleDef, const char* key, bool& value);

        void ExtractImVec2FromStyleDef(const json& styleDef, const char* key, ImVec2& value);

        void PatchStyle(const json& styleDef);

        StyleVarValueRef GetStyleVar(ImGuiStyleVar key);

        ImVec2 CalcTextSize(const StyledWidget* widget, const char* text, const char* text_end = nullptr, bool hide_text_after_double_hash = false, float wrap_width = -1.0f);

        ImFont* GetWidgetFont(const StyledWidget* widget);

        float GetWidgetFontSize(const StyledWidget* widget);

        float GetTextLineHeight(const StyledWidget* widget);

        float GetTextLineHeightWithSpacing(const StyledWidget* widget);

        float GetFrameHeight(const StyledWidget* widget);

        float GetFrameHeightWithSpacing(const StyledWidget* widget);

        void TakeStyleSnapshot();
};

template <typename T, typename std::enable_if<std::is_base_of<Widget, T>::value, int>::type = 0>
std::unique_ptr<T> makeWidget(const json& val, std::optional<WidgetStyle> maybeStyle, XFrames* view);

std::unique_ptr<Element> makeElement(const json& val, XFrames* view);
