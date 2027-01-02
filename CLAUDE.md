# CLAUDE.md

This file provides guidance to Claude Code (claude.ai/code) when working with code in this repository.

## Project Overview

XFrames is a DOM-free GUI framework that renders native desktop and browser UIs using Dear ImGui. Developers write React/TypeScript components that drive an ImGui widget tree through a custom React Native Fabric renderer. The C++ core is exposed via Node-API (NAPI v9) for desktop and WebAssembly (Emscripten/WebGPU) for browsers.

## Current Strategic Direction

XFrames is focused on GPU-accelerated technical visualization: Plot, Table, Map, Canvas, streaming data, and cross-platform React integration. It is not attempting broad parity with conventional desktop or web UI frameworks.

The project deliberately retains its battle-tested React Native Fabric reconciler and its RxJS/ReactivePlusPlus bindings. The current architectural priority is to harden the bridge around them:

- Publish one versioned atomic native transaction at Fabric's `completeRoot` boundary.
- Derive destruction and JavaScript/native mapping cleanup from final committed reachability.
- Replace fixed 30 Hz rendering with event/deadline-driven invalidation.
- Correlate transactions with frames for measurement, recording, replay, and automation.

Read these documents before changing the Fabric adapter, native operation queue, or render-loop policy:

- [`docs/strategy/gpuix-comparison-2026-08.md`](docs/strategy/gpuix-comparison-2026-08.md)
- [`docs/architecture/fabric-runtime-hardening.md`](docs/architecture/fabric-runtime-hardening.md)
- [`ROADMAP.md`](ROADMAP.md)

Visual Studio 17/2022 is the supported Windows toolchain. macOS is technically plausible through the existing portable dependencies but remains unvalidated until it is built and tested on Mac hardware.

## Build Commands

### Node.js Native Addon (desktop)
```bash
cd packages/dear-imgui/npm/node
npm run cpp:compile         # cmake-js compile + copy .node to src/lib
npm run build:library       # tsc + copy artifacts to dist
npm run start               # tsx ./src/index.tsx (runs demo)
```

### WASM Module (browser)
```bash
# Requires emsdk installed and sourced
cd packages/dear-imgui/cpp/wasm
cmake -S . -B build -GNinja
cmake --build ./build --target xframes
```

### Unit Tests (C++ / Google Test)
```bash
# Linux
cd packages/dear-imgui/cpp/tests
cmake -S . -B build && cd build && make && ./Google_Tests_run

# Windows
cd packages/dear-imgui/cpp/tests
cmake -S . -B build
cmake --build ./build --target Google_tests_run
build/Debug/Google_Tests_run.exe
```

### Quick Start (end user)
```bash
npx create-xframes-node-app
cd <project-name>
npm start
```

## Architecture

### C++ Core (`packages/dear-imgui/cpp/app/`)

The shared C++ library is not a standalone CMake target — it is compiled as source files included by each build target (Node addon, WASM, tests).

**Class hierarchy:**
```
Element → Widget → StyledWidget → (Button, Checkbox, InputText, Table, Window, ...)
                                → PlotWidget → (PlotLine, PlotBar, PlotScatter, PlotHistogram, Plot, ...)
                  → PlotItem → (PlotLineItem, PlotCandlesItem, PlotBarsItem, PlotHorizontalLineItem)
```

**Key classes:**
- **`XFrames`** (`xframes.h/.cpp`) — Main orchestrator. Owns element registry (`unordered_map<int, unique_ptr<Element>>`), element hierarchy, and the RPP reactive subject for queuing UI operations (`CreateElement`, `PatchElement`, `SetChildren`, `AppendChild`). Drives the render loop.
- **`ImGuiRenderer`** (`imgui_renderer.h/.cpp`) — Initializes GLFW window + OpenGL3 (desktop) or WebGPU (WASM) backend. Manages font loading and the main render loop.
- **`LayoutNode`** (`element/layout_node.h/.cpp`) — Wraps a Yoga `YGNodeRef`. Translates JSON style definitions into Yoga flexbox API calls.

**Key patterns:**
- **Reactive operation delivery**: Native operations are published through an RPP `serialized_replay_subject<ElementOpDef>`. Handlers mutate retained state under the element/hierarchy mutexes while the renderer reads that state from its render thread. A replay subject serializes delivery but is not itself a durable operation log. Widget operations (`DeliverElementInternalOp`) do not pass through a subject: each is handed to its widget at once, under the commit and element locks, and an operation for a node that is not alive is ignored (xframes-core ADR 0018).
- **JSON as API contract**: All element definitions, patches, styles, and font configs cross the C++/JS boundary as JSON strings (nlohmann/json).
- **Per-state styling**: Widgets support base/hover/active/disabled style variants for both Yoga layout and ImGui color/stylevar overrides.

### TypeScript/JavaScript Layer (`packages/dear-imgui/npm/`)

Uses a **vendored React Native Fabric renderer** (`ReactFabric-prod.js`) — not React DOM. The custom `nativeFabricUiManager` intercepts `createNode`, `appendChild`, etc. and calls the native module (NAPI or WASM).

**Packages:**
- **`@xframes/common`** (`npm/common/`) — Platform-agnostic React components, types, stylesheet system (`RWStyleSheet`, `XFramesStyle`, `YogaStyle`), `WidgetRegistrationService`, hooks
- **`@xframes/node`** (`npm/node/`) — Node.js native addon wrapper + render entry point
- **`@xframes/wasm`** (`npm/wasm/`) — WASM wrapper for browser (Webpack bundled)

### Native Bindings

- **Node.js** (`npm/node/src/xframes-node.cpp`): Uses `node-addon-api` (NAPI v9). `Napi::ThreadSafeFunction` for C++ → JS callbacks.
- **WASM** (`cpp/wasm/src/main.cpp`): Uses Emscripten `embind`. `EM_ASM` for C++ → JS callbacks via `Module.eventHandlers`.

## Dependencies

- **vcpkg** (submodule at `cpp/deps/vcpkg`) manages most C++ deps. Per-target `vcpkg.json` files in `cpp/app/`, `cpp/wasm/`, `cpp/tests/`.
- **Git submodules** (15 total in `cpp/deps/`): imgui, implot, glfw, yoga, ReactivePlusPlus, googletest, nlohmann/json, stb, IconFontCppHeaders, css-color-parser-cpp, node-addon-api, node-api-headers, and others.
- **C++ standard**: C++23 (tests/addon), C++20 (Python binding).
- **cmake-js** compiles the Node.js native addon from npm scripts.

## Local Development

`npm run start` in `npm/node/` auto-rebuilds `@xframes/common` from source via `prestart` (tsup build + cpy copy into `node_modules`). No manual patching needed when editing common's source files.

**Important:** Do not use esbuild directly to bundle `@xframes/common` on Windows — it truncates output at 128KB. Use tsup (which works correctly with `splitting: false`).

## Table Widget

The Table widget supports sorting, per-column filtering, row selection, column reordering, and column visibility toggles.

**Table-level boolean props:** `filterable`, `reorderable`, `hideable`

**Per-column config:** Each column definition has `heading`, `fieldId`, and optional `type` (`"number"`, `"boolean"`). Boolean fields on column definitions (`defaultHide`, `defaultSort`, `widthFixed`, `noSort`, `noResize`, `noReorder`, `noHide`) map to `ImGuiTableColumnFlags_*` and are parsed in `Table::extractColumns()`.

**Type-aware filtering:** Boolean columns render a Combo dropdown (All/Yes/No) instead of a text filter. Number columns filter against displayed values (formatted integers/decimals). String columns use `ImGuiTextFilter`.

**Flag logic:** When `hideable` is set on the table, columns are hideable by default (the `NoHide` flag is dropped). Use `noHide: true` on individual columns to pin them. When `hideable` is not set, all columns get `NoHide` automatically (original behavior).

**Event callbacks:** `onSort`, `onFilter`, `onRowClick`, `onItemAction`, `onPrefetchProgress` — each follows the same pipeline: C++ Render() → XFrames callback → NAPI TSFN / WASM EM_ASM → JS `dispatchEvent`. The Node `init()` function takes a single options object with named keys: `assetsBasePath`, `fontDefs`, `theme`, `onInit`, `onTextChange`, `onComboChange`, `onNumericValueChange`, `onBooleanValueChange`, `onMultiValueChange`, `onClick`, `onTableSort`, `onTableFilter`, `onTableRowClick`, `onTableItemAction`, `onPrefetchProgress`, `onScriptError`, `onBeforeExit`.

**Row colours** (xframes-core #89): a row of `setData` or `appendData` is an object of its cells by field ID, or `{"cells": {...}, "color": colour}` for a row whose text is drawn in a colour; a `virtual-table`'s window row (its `rows` prop) is likewise an array of its cells or `{"cells": [...], "color": colour}`. The colour is a CSS colour string or `[CSS color string, alpha]`, read by `extractColor`; a row without one, or whose colour string is not a colour, is drawn in the theme's text colour. A `virtual-table` row whose colour is neither a string nor `[string, alpha]` is refused as `invalid_props`, as any colour prop is; `setData` and `appendData` are not validated, so such a row there has no colour. A table's row keeps its colour when the table sorts. Both kinds report `rowColors` in their diagnostics state: each row's colour, in the table's order or the window's, as `"#rrggbbaa"`, or null for none.

**Context menu:** Set `contextMenuItems` prop (array of `{ id, label }`) to show a right-click context menu on table rows. `onItemAction` fires with `{ rowIndex, actionId }` when a menu item is clicked.

## PlotBar Widget

Wraps `ImPlot::PlotBars`. Parallel `double` vectors for X (positions) and Y (heights). Props: `axisAutoFit`, `dataPointsLimit`. Internal ops: `setData` (array of `{x, y}`), `appendData` (single `x, y`), `resetData`, `setAxesAutoFit`. The `setData` op accepts a JSON array of `{x, y}` objects. `setPlotBarData` is the dedicated batch setter on `WidgetRegistrationService`.

## PlotScatter Widget

Wraps `ImPlot::PlotScatter`. Parallel `double` vectors for X/Y; props `axisAutoFit`, `dataPointsLimit`. Its points are not widget operations (xframes-core ADR 0018): they arrive through `XFrames::SetPlotPoints` and `AppendPlotPoints` (`xf_set_points`, `xf_append_points`) as series 0, its only series, and are trimmed to the limit once per call. Its one internal op is `setAxesAutoFit`.

## Composite Plot

`plot` (xframes-core ADR 0019, #87) draws its children, plot items, together in its one ImPlot plot. It is a measured leaf of the layout tree at the natural size every plot has, and its items are not in the layout tree at all: a commit does not insert them into Yoga (`Element::ChildrenInLayout`). It draws them itself (`m_handlesChildrenWithinRenderMethod`), in child order, each under its node's ID, so a later item is drawn in front and a reorder changes only what is in front. A commit refuses, as `invalid_relationship`, a `plot` that owns anything but plot items, a plot item (a `plot-item-` kind) whose parent is not a `plot`, container 0 included, and a plot item that owns anything. Props: `xAxisLabel`, `yAxisLabel`, `axisAutoFit` (honoured on both axes), `showLegend`, `legendLocation`, `xAxisScale` and `yAxisScale` (ImPlotScale; on a time axis values are UNIX seconds, shown in UTC), `xAxisDecimalDigits` and `yAxisDecimalDigits` (0 is ImPlot's own format), `crosshair` (ImPlotFlags_Crosshairs: the pointer is hidden over the plot area and crosshairs drawn), and the second y axis's `y2AxisLabel`, `y2AxisScale` and `y2AxisDecimalDigits` (xframes-core #88). Every item names its y axis with `yAxis`, 1 (the default) or 2; the plot shows the second y axis, on the right and without grid lines (`ImPlotAxisFlags_AuxDefault`, fitted with `axisAutoFit` as the others are), only while an item uses it, and draws each item with its own y axis current (`ImPlot::SetAxes`), so it is fitted to and drawn against that axis. No internal ops. Diagnostics state: every prop, `y2AxisShown` (whether an item uses the second y axis) and `itemCount`.

`plot-item-line` (`PlotLineItem`) is a line through its points. Props: `label` (names it in the legend; empty or from `##` leaves it out), `markerStyle` (ImPlotMarker, -1 for none), `color` (a CSS colour or `[CSS colour, alpha]`; null is ImPlot's next automatic colour), `yAxis` and `dataPointsLimit`. Its points arrive through `SetPlotPoints` and `AppendPlotPoints` as series 0, its only series (they take a line plot's series, a scatter plot's series 0 and a line or bars item's, and refuse every other kind), and it keeps its newest `dataPointsLimit` of them, trimmed once per call; a patched limit keeps the newest. No internal ops. Diagnostics state: `label`, `markerStyle`, `color` (`"#rrggbbaa"` or null), `yAxis`, `pointsLimit`, `pointCount`, `firstX` and `lastX`.

`plot-item-candles` (`PlotCandlesItem`, xframes-core #51) draws a candle per row of time, open, high, low and close: a wick from low to high and a body between open and close, in `risingColor` when it closes at or above its open, else in `fallingColor`. Each body is half as wide as the smallest gap between consecutive times (one x-axis unit with fewer than two times, or none apart), so candles never overlap, whatever the interval and with intervals missing. When the plot fits its axes (every frame with its `axisAutoFit`, else its first) it fits them to every candle's wick and body. Hovered, with `showTooltip` on, it shades the candle nearest the pointer, at any interval (rows need be neither evenly spaced nor sorted), and shows a tooltip in the theme's text colour: `Time:`, `Open:`, `High:`, `Low:` and `Close:`, formatted as the axes format values, with no currency sign. On a time axis the time is its date and time to the second, as ImPlot's style writes them (UTC unless `UseLocalTime`); any other value is written as its axis labels it (`ImPlot::LabelAxisValue`: the plot's decimal places, or ImPlot's own format). Props: `label`, `risingColor` and `fallingColor` (a CSS colour or `[CSS colour, alpha]`), `showTooltip` (default true), `yAxis` and `dataPointsLimit`. Its rows arrive through `XFrames::SetCandles` (`xf_set_candles`): rows of five doubles, set whole, never as widget operations; no rows clears them, and there is no append. It keeps its newest `dataPointsLimit` rows; a patched limit keeps the newest and brings none back. `SetCandles` refuses an unknown node, a quarantined surface, any other kind and a null pointer with rows. No internal ops. Diagnostics state: `label`, `risingColor`, `fallingColor`, `showTooltip`, `yAxis`, `rowsLimit`, `rowCount`, `firstRow` and `lastRow` (`[time, open, high, low, close]` or null), `width` (a body's, in x-axis units) and `tooltipText` (the lines the tooltip showed on the last frame drawn, or null). The standalone `plot-candlestick`, ImPlot's finance demo, is removed with its `setData`, `resetData` and `setAxesAutoFit` operations (ADR 0019, item 13); the React product's `PlotCandlestick` component is now refused.

`plot-item-bars` (`PlotBarsItem`, xframes-core #88) draws a bar at each point, centred on its x and rising from 0 to its y (`ImPlot::PlotBars`), `barWidth` wide in x-axis units, so bars show on a time axis, where a unit is a second; the standalone `plot-bar` keeps ImPlot's fixed 0.67. Props: `label`, `color` (as a line item's; filled and outlined in it), `barWidth` (a positive number, default 0.67), `yAxis` and `dataPointsLimit`. Its points arrive through `SetPlotPoints` and `AppendPlotPoints` as series 0, as a line item's do, never as widget operations, and it keeps its newest `dataPointsLimit` of them. No internal ops. Diagnostics state: `label`, `color`, `barWidth`, `yAxis`, `pointsLimit`, `pointCount`, `firstX` and `lastX`.

`plot-item-horizontal-line` (`PlotHorizontalLineItem`, xframes-core #88) draws a line across the plot area at `value` on its y axis, in `color` (as a line item's), named in the legend by `label`. All three are props, so moving it is a patch; it takes no points, and `SetPlotPoints` refuses it. When the plot fits its axes it fits the y axis to the value. It is drawn on the plot's draw list, kept inside the plot area by half its weight, not as ImPlot's infinite line (`PlotInfLines`), which culls a line lying on the edge of the plot area: there, a line at the value its axis was fitted to, such as a last price that is the highest shown, would vanish. Props: `label`, `color`, `value` (a number, default 0) and `yAxis`. No internal ops. Diagnostics state: `label`, `color`, `value` and `yAxis`.

## PlotHeatmap Widget

Wraps `ImPlot::PlotHeatmap`. Different data model from other plots: flat 1D array of `rows × cols` doubles (row-major). Props: `axisAutoFit`, `scaleMin`, `scaleMax` (0/0 = auto-scale), `colormap` (ImPlotColormap enum, default `Viridis`). Internal ops: `setData` (with `rows`, `cols`, `values` array), `resetData`, `setAxesAutoFit`. No `appendData` — heatmaps are batch-only. `setPlotHeatmapData(id, rows, cols, values)` is the dedicated setter on `WidgetRegistrationService`. Bounds are set to `(0,0)-(cols,rows)` so cells map 1:1 to plot coordinates.

## PlotHistogram Widget

Wraps `ImPlot::PlotHistogram`. Unlike PlotBar (X/Y pairs), histogram takes a single `std::vector<double>` of raw values and auto-bins them. Props: `axisAutoFit`, `dataPointsLimit`, `bins` (int, default `ImPlotBin_Sturges`; negative values select algorithm, positive values set explicit bin count). Internal ops: `setData` (flat array of doubles), `appendData` (single `value`), `resetData`, `setAxesAutoFit`. `setPlotHistogramData(id, values)` and `appendDataToPlotHistogram(id, value)` are the dedicated methods on `WidgetRegistrationService`.

## PlotPieChart Widget

Wraps `ImPlot::PlotPieChart`. Takes parallel label (`std::vector<std::string>`) and value (`std::vector<double>`) arrays, renders labeled slices with `ImPlotFlags_Equal` for square aspect ratio. Props: `labelFormat` (printf-style, default `"%.1f"`, `""` to hide), `angle0` (starting angle in degrees, default `90`), `normalize` (bool, forces full circle), `showLegend` (default `true`), `legendLocation`. Axes use `NoDecorations` with fixed limits `(0,1,0,1)`, center `(0.5,0.5)`, radius `0.4`. Internal ops: `setData` (array of `{label, value}` objects), `resetData`. Batch-only (no `appendData`). `setPlotPieChartData(id, data)` is the dedicated setter on `WidgetRegistrationService`.

## ColorIndicator Widget

Renders a filled colored shape via `ImDrawList` across its laid-out box: a rect fills it, a circle is as wide as its shorter side, at its middle. Props: `color` (CSS color string or `[CSS color string, alpha]`, parsed via `extractColor`), `shape` (optional `"rect"` | `"circle"`, default `"rect"`). A measured leaf: given no size it is a square one frame high (font size plus the widget's own frame padding), as `ImGui::ColorButton` is; a Yoga `width`/`height`, or a width it is stretched to as in a column, overrides it. Uses `ImGui::Dummy` after drawing to advance the cursor. No events, no imperative handle.

## ProgressBar Widget

Wraps `ImGui::ProgressBar`. Simple props-only widget (no imperative handle). Props: `fraction` (0.0–1.0), `overlay` (optional text displayed on top of the bar, e.g. "75%"). Uses Yoga layout width; height is auto-measured from font size + frame padding.

## Image Widget

Draws a texture with `ImDrawList::AddImage` at the top left of its box. Props: `url` (required; checked as a URL relative to `file:///` on create and patch), `width` and `height` (together: the size it is measured and drawn at; without them it measures to the space offered, 0 high in a column, so give both). On desktop `url` is a file, not fetched: an absolute path is opened as is, any other under the renderer's assets base path (`assets` in the working directory for the C ABI), read as UTF-8. Web fetches it. A patched `url` drops the texture at once and loads the new one; the same `url` is not reloaded, which the `reloadImage` operation does. Diagnostics report `loadedTextures`, `queuedLoads` and `lastLoadFailed`. No events.

## InputText Widget

Uses `imgui_stdlib.h` for `std::string`-based input — no buffer size limits or manual buffer management. Supports optional props: `multiline` (renders `InputTextMultiline`), `password` (`ImGuiInputTextFlags_Password`), `readOnly` (`ImGuiInputTextFlags_ReadOnly`), `numericOnly` (`ImGuiInputTextFlags_CharsDecimal`). Flags are per-instance (not static) to avoid sharing state across widget instances.

## Layout & Scroll

`Element::Render()` calls `ImGui::BeginChild("##", size, ImGuiChildFlags_None)` for each element. Yoga computes layout once per frame from the root node.

**Scroll containers:** Set `overflow: "scroll"` on a Node's style. Children must use `flexShrink: 0` with fixed `height` so Yoga doesn't shrink them to fit — when children overflow the viewport, ImGui shows scrollbars automatically. Do **not** call `YGNodeCalculateLayout` a second time during render; it fights the root layout pass and causes flicker.

**Child and window** (ADR 0014 in xframes-core): a `Child` is drawn at its box, as an element is, and reads no `width` or `height` props; an empty side opens at `FLT_MIN`, because ImGui reads 0 as "to the window's edge". A `Window` (`di-window`) is a layout root: its node is out of its parent's flow, its children are placed from its content origin, and after every style application its node is sized to the content region it was last drawn with. A resize is laid out from the next frame. The root's window, which covers the display, has `ImGuiWindowFlags_NoBringToFrontOnFocus`, so a click on it never brings it in front of a `Window`.

**Plots:** every plot kind derives from `PlotWidget`, a measured leaf drawn across its box; each kind draws its plot in `RenderPlot(size)`, which `PlotWidget::Render` calls under the widget's ID. Given no size it is laid out at ImPlot's `PlotDefaultSize` (400×300), or as much of it as there is room for; a Yoga `width`/`height`, or a width it is stretched to as in a column, overrides it. A plot whose box has a side under a pixel (0, as Yoga rounds) draws nothing, since ImPlot draws a side of 0 at its default size. A commit that gives a plot children is refused as `invalid_relationship`, except the composite plot (`plot`), whose children are plot items and only plot items (see Composite Plot).

## Tab Widget

TabBar supports `reorderable` prop (`ImGuiTabBarFlags_Reorderable`). TabItem supports `closeable` prop (renders close button via `p_open` parameter). Close fires `onBooleanValueChange(id, false)` on the open→closed transition only (tracked via `wasOpen` flag). The tab stays closed C++-side until the element is removed.

**Headers:** TabBar, TreeNode and CollapsingHeader are `HeaderedWidget`s (ADR 0013 in xframes-core). Each draws in a child window over its box, so ImGui's bar stays within the box's width, and after every style application adds its header's height, measured in the frame it is drawn in, to the style's top padding. A closed tree node or collapsing header is exactly as tall as its header. A TabItem's box is its page, drawn at its Yoga position in the bar; a page whose tab is not selected stays `display: none` across style applications.

## MapView Widget

Interactive slippy map rendering OpenStreetMap raster tiles via a tile-grid model. Each visible 256×256 tile is fetched individually, decoded, uploaded to the GPU, and rendered with `ImDrawList::AddImage()`.

**Tile-grid architecture:** `Render()` computes the visible tile range from center coordinates, zoom level, and viewport size. Each tile is positioned via fractional tile coordinates → screen pixels. Old-zoom tiles render as scaled placeholders while current-zoom tiles load. Zoom debouncing (150ms) prevents tile fetch storms during rapid scroll.

**Three-tier cache (desktop):** GPU textures (LRU, max 512 tiles) → `TileCache` (in-memory, 1024 entries) → `DiskTileCache` (filesystem, no TTL) → network (libcurl). WASM skips the memory and disk tiers — relies on browser HTTP cache and GPU LRU only.

**Platform split:**
- **Desktop:** `FetchMissingTiles()` spawns a detached `std::thread` that calls `fetchTile()` (blocking libcurl). Decoded PNG bytes go to `m_pendingTiles` (mutex-protected). Render thread uploads via `glGenTextures`/`glTexImage2D`. Post-render eviction prunes non-nearby tiles via `glDeleteTextures`.
- **WASM:** `FetchMissingTiles()` calls `fetchTile()` directly (async `emscripten_fetch`, callback fires on main thread). Render thread uploads via `ImGuiRenderer::LoadTexture()` (WebGPU: `wgpuDeviceCreateTexture` + `wgpuQueueWriteTexture`). Post-render eviction is **disabled** on WASM — `wgpuTextureViewRelease()` immediately invalidates handles still pending in ImGui's draw list, unlike OpenGL which defers deletion.

**Props:** `tileUrlTemplate` (URL with `{z}`, `{x}`, `{y}` tokens), `tileRequestHeaders`, `attribution`, `minZoom`, `maxZoom`, `cachePath` (desktop only).

**Imperative handle (`MapImperativeHandle`):** `render(centerX, centerY, zoom)` where centerX=longitude, centerY=latitude. `setMarkers`/`clearMarkers`, `setPolylines`/`clearPolylines`/`appendPolylinePoint`, `setOverlays`/`clearOverlays`, `prefetchTiles`. All dispatch JSON ops via `HandleInternalOp()`.

**Overlays:** Markers are filled circles with optional labels. Polylines support `pointsLimit` for FIFO streaming trails. Overlays render circles or ellipses (`radiusMinorMeters > 0`) sized in meters, auto-scaled with zoom.

**Events:** `onChange` (zoom level via `m_onNumericValueChange`), `onPrefetchProgress` (completed/total via `m_onPrefetchProgress`).

**Key files:** `map_view.h/.cpp` (widget), `tiledownloader.h/.cpp` (platform-abstracted fetch), `tilecache.h/.cpp` (in-memory LRU), `disk_tile_cache.h/.cpp` (filesystem cache), `MapView.tsx` (React component + imperative handle).

**Warning:** `prefetchTiles()` bulk-downloads tiles. This violates the [OpenStreetMap tile usage policy](https://operations.osmfoundation.org/policies/tiles/). Only use with tile servers that permit bulk downloading.

## QuickJS Draw Bindings

QuickJS-NG is embedded for scripted canvas rendering. The bindings expose ImDrawList drawing primitives to JavaScript running in a QuickJS context.

**Key file:** `cpp/app/include/quickjs_draw_bindings.h` (header-only; `cpp/tests/quickjs_draw_bindings.h` only includes it).

**`DrawContext`** struct is stored as the QuickJS context opaque pointer (`JS_SetContextOpaque`/`JS_GetContextOpaque`). It holds an `ImDrawList*` (set per-frame by the Canvas widget's `Render()`) and an `ImVec2 offset` (screen-space translation from `GetCursorScreenPos`).

**14 bound JS functions:** `drawLine`, `drawRect`, `drawRectFilled`, `drawCircle`, `drawCircleFilled`, `drawTriangle`, `drawTriangleFilled`, `drawText`, `drawPolyline`, `drawBezierCubic`, `drawNgon`, `drawNgonFilled`, `drawEllipse`, `drawEllipseFilled`. Each extracts args from JSValue, parses CSS color strings, applies coordinate offset, and calls `ImDrawList::AddXxx()`.

**Color handling:** CSS color strings are parsed to `ImU32` by `parseCSSColor()` (`draw_context.h`), which reads them with `readCSSColor()` from `color_helpers.h`, the reader `extractColor()` uses, so `#rgba` and `#rrggbbaa` keep their alpha. Each `DrawContext` caches the colours it has parsed; a string that is not a colour draws white. No ImGui context needed.

**Testing pattern:** `DrawContext.recording = true` with `drawList = nullptr` captures call parameters into a `std::vector<DrawCall>` for verification without needing an ImGui/GL context. Tests verify argument parsing, color conversion, offset application, and null-safety.

**vcpkg:** `quickjs-ng` is in `cpp/tests/vcpkg.json`. Will be added to `cpp/app/vcpkg.json` in Stage 4.

## Canvas 2D API Shim

Wraps the 15 ImDrawList draw bindings in an HTML5 Canvas 2D-style API. Created by `canvas2d_shim.h` (JS source as C++ raw string literal), auto-evaluated in `Canvas::InitQuickJS()` after `registerDrawBindings()`. Available as `globalThis.ctx` in every Canvas widget script alongside the raw `drawXxx` functions.

**Key file:** `cpp/app/include/canvas2d_shim.h`

**State properties:** `fillStyle`, `strokeStyle`, `lineWidth`, `globalAlpha`, `font` (parses px size), `textAlign`, `textBaseline`, `lineDashOffset`.

**State stack:** `save()` / `restore()` push/pop all properties, transform matrix, dash pattern, and clip rects.

**Basic drawing:** `fillRect()` → `drawRectFilled`, `strokeRect()` → `drawRect`, `clearRect()` (fills black — ImDrawList is write-only), `fillText()` → `drawText` (with alignment offsets from `textAlign`/`textBaseline`).

**Path API:** `beginPath()`, `moveTo()`, `lineTo()`, `closePath()`, `arc()` (tessellated), `bezierCurveTo()`, `quadraticCurveTo()` (elevated to cubic), `rect()`. `stroke()` → `drawPolyline`, `fill()` → `drawConvexPolyFilled` (convex paths only).

**Transforms:** 3x2 affine matrix in JS. `translate()`, `rotate()`, `scale()`, `transform()`, `setTransform()`, `resetTransform()`, `getTransform()`. Coordinates transformed via `_tx(x,y)` before reaching draw calls. Rotated/scaled `fillRect`/`strokeRect` emit `drawConvexPolyFilled`/`drawPolyline` (4 transformed corners); identity/translation-only fast path uses `drawRectFilled` directly.

**Text measurement:** `measureText(text)` → C++ `__measureText` binding → `ImFont::CalcTextSizeA()`. `DrawContext::currentFont` set per-frame in `Canvas::Render()`.

**Dashed lines:** `setLineDash(segments)` / `getLineDash()` / `lineDashOffset` — pure JS polyline decomposition into dash/gap segments.

**Clipping:** `clip()` computes axis-aligned bounding box of current path → `__pushClipRect`. `restore()` pops clips pushed since matching `save()`.

**New C++ bindings (4 total):** `drawConvexPolyFilled(points, color)`, `__measureText(text)`, `__pushClipRect(x1, y1, x2, y2)`, `__popClipRect()`.

## Canvas Script Loading & Error Reporting

**`setScriptFile(path)`** loads canvas scripts from external `.js` files instead of inline strings. Desktop: `std::ifstream` (synchronous in `HandleInternalOp`). WASM: `emscripten_fetch` (async, queued into `m_pendingScripts`, evaluated next `Render()` frame). Shared `Canvas::SetScriptFromString()` handles wrapping, evaluation, and error extraction.

**`onScriptError` callback** surfaces QuickJS errors (compilation + runtime) back to React. Pipeline: `JS_GetException` → `JS_ToCString` → `m_view->m_onScriptError(m_id, msg)` → NAPI TSFN / WASM EM_ASM → `dispatchEvent(id, "onScriptError", { errorMessage })`. Three error sites: shim evaluation (`InitQuickJS`), script compilation (`SetScriptFromString`), per-frame execution (`Render`).

**Node `init()`** takes a single options object (see Table Widget section for full key list). `onBeforeExit` is called when the GLFW window closes, replacing the old `std::exit(0)` — JS controls shutdown via `process.exit(0)` in the callback.

**Demo scripts** live in `npm/node/src/scripts/` (filesystem paths) and `npm/wasm/public/assets/scripts/` (web-relative URLs). Both dashboards use `setScriptFile()` instead of inline `setScript()` template strings.

**Canvas dimensions:** `ctx.canvas.width` / `ctx.canvas.height` read from `__canvasWidth` / `__canvasHeight` globals, set per-frame in `Canvas::Render()` via `JS_SetPropertyStr`.

**Limitations:** `clearRect` fills with black (no true erase), `globalAlpha` stored but not applied to colors, `font` parses px size but doesn't switch ImGui fonts, `fill()` only correct for convex paths, `clip()` is axis-aligned bounding box only.

## Font Loading

Font files (.ttf) must be placed in `{assetsBasePath}/fonts/` (e.g. `assets/fonts/roboto-regular.ttf`). The C++ font loader resolves paths as `fmt::format("{}/fonts/{}.ttf", m_assetsBasePath, fontName)` — the font `name` in `fontDefs` must match the filename without extension. Font Awesome 6 Solid is automatically merged into every loaded font. Per-widget font is set via style: `font: { name: "roboto-mono", size: 14 }`. The font name+size must be declared in `fontDefs` at startup or it won't be loaded.

## C++ Gotchas

- MSVC does not allow default member initializers in unnamed structs used with `using` typedefs. Use named `struct Foo { ... };` instead of `using Foo = struct { ... };` when fields have defaults.

## Platform Notes

- Desktop rendering: GLFW + OpenGL 3
- WASM rendering: WebGPU only (Chrome, Edge, Firefox Nightly)
- WSL2 requires `export GALLIUM_DRIVER=d3d12`
- WASM output is a single `.mjs` file with embedded WASM (`-s SINGLE_FILE=1`)
