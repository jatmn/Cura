# Cura+Plus Checklists

Use this file as the project tracker. A phase is not complete until every required gate is checked and linked to measurement or test output.

## Phase 0: Research And Risk Gates

- [x] Local repo startup path documented.
- [x] Plugin loading path documented.
- [x] Settings/profile/container stack path documented.
- [x] Scene, mesh, preview, and slicing-prep paths documented.
- [x] Local loading surface counted.
- [x] Upstream Cura, Uranium, CuraEngine, plugin, settings, scene, and profiling sources linked.
- [x] Local source-backed claims include a file path, function/class, or reproducible command.
- [x] Local sibling CuraEngine checkout documented for Phase 1 test setup.
- [x] Upstream source-backed claims include an upstream URL.
- [x] Research risks map to later measurement or compatibility gates.
- [x] Unknown performance claims are tracked until measurement proves them.
- [x] Phase 0 is complete as a documentation and risk-gating phase; no runtime implementation is required.

## Cross-Phase Evidence Gates

- [x] Requirement-miss findings documented. Evidence: `plan/native-requirement-findings.md`.
- [x] Python minimum policy documented. Evidence: `plan/README.md` limits production Python to Marketplace/third-party plugin support and translation to native C++ APIs.
- [ ] Python minimum policy implemented and verified across production code. Required evidence: source audit, classified remaining Python surfaces, migration list for all non-plugin production Python, native replacements for helper/middleman/payload paths, and regression/performance results.
- [x] Phase 1 startup measurement output generated locally. Current evidence: `build/performance-phase1/cold-startup.*`, `build/performance-phase1/warm-startup.*`, and `build/performance-phase1/baseline-manifest.json`.
- [x] Phase 1 corpus measurement output generated locally. Current evidence: `build/performance-phase2-lazy-tree/*-run01.*`, `*-run02.*`, `*-run03.*`, `summary.*`, and `baseline-manifest.json`.
- [ ] Phase 2 implemented items comply with de-Python requirements. Marketplace deferral work is classified as Marketplace translation, but active-printer/container loading, parsed-cache orchestration, UM3 network discovery, and broader loading/container behavior still need native ownership.
- [x] Search plan docs for speed, improve, faster, defer, lazy, native, cache, and hot path; track unmeasured claims. Current audit command: `rg -n "speed|improve|faster|defer|lazy|native|cache|hot path" plan`.

## Phase 1: Measure First

- [x] Define benchmark corpus. Implemented by `scripts/run_performance_baseline.py` manifest; current local corpus uses `resources\meshes\arjun300_platform.stl` for mesh-load, preview, and slicing-prep.
- [x] Record CuraEngine source/executable path for slicing-prep runs. Captured in `CURAENGINE_SOURCE`, `CURAENGINE_EXECUTABLE`, JSON reports, and baseline manifest.
- [x] Add startup phase timers. Implemented in `cura_app.py` and `cura/CuraApplication.py`.
- [x] Add import-time profiling. Implemented by `cura/PerformanceProfiler.py`.
- [x] Add plugin discovery/import/register timers. Cura wrapper/plugin load buckets are implemented in `cura/CuraApplication.py`; Python import events are recorded by the import timer.
- [x] Add metadata/container loading timers. Implemented in `cura/Settings/CuraContainerRegistry.py`.
- [x] Add scene/mesh/projection timers. Implemented in Trimesh reader, scene node, convex hull, objects model, and arrangers.
- [x] Add preview/layer-data timers. Implemented in preview pass, layer-data builder, and sliced-layer processing job.
- [x] Add CuraEngine job-prep timers. Implemented in `plugins/CuraEngineBackend/StartSliceJob.py`.
- [x] Produce cold startup baseline. Current local output: `build/performance-phase1/cold-startup.*`.
- [x] Produce warm startup baseline. Current local output: `build/performance-phase1/warm-startup.*`.
- [x] Produce mesh load baseline. Current local output: `build/performance-phase2-lazy-tree/mesh-load-run01.*`, `mesh-load-run02.*`, and `mesh-load-run03.*`.
- [x] Produce preview baseline. Current local output: `build/performance-phase2-lazy-tree/preview-run01.*`, `preview-run02.*`, and `preview-run03.*`; preview activation is triggered by the profiling harness.
- [x] Produce slicing-prep baseline. Current local output: `build/performance-phase2-lazy-tree/slicing-prep-run01.*`, `slicing-prep-run02.*`, and `slicing-prep-run03.*`; reports include `slicing_prep.start_slice_job.run`.
- [x] Windows Conan launcher supports startup benchmark runs. `run-cura-from-conan.py` now quotes the `conanrun.bat` chain safely and constrains DLL search paths to generated build/Conan roots to avoid incompatible system Python DLLs.
- [x] Repeated-run summary support exists. `scripts/run_performance_baseline.py --repeat 3` writes per-run reports plus `summary.json` and `summary.md`.

## Phase 2: Loading Speed

- [ ] Active-printer-first ContainerTree behavior is de-Pythoned properly. Current-quality paths request the active global stack definition first and tests cover unused-node laziness, but `cura/Machines/ContainerTree.py` remains Python-owned production loading behavior.
- [ ] Unused printer tree startup expansion is de-Pythoned properly. `cura/Machines/ContainerTree.py` no longer schedules a background preload for every currently added printer definition after startup, but the lazy expansion and membership behavior are still Python-owned.
- [x] Marketplace automatic update check deferral is allowed by the Python minimum policy as Marketplace translation. Evidence: `cura/PluginCompatibility.py` classifies Marketplace/cloud behavior as `marketplace_translation`; `tests/TestPluginCompatibilityMatrix.py` verifies the Marketplace classification and deferred-loading tests cover activation.
- [x] Marketplace cloud package sync deferral is allowed by the Python minimum policy as Marketplace translation. Evidence: `cura/PluginCompatibility.py` classifies Marketplace/cloud behavior as `marketplace_translation`; `tests/TestPluginCompatibilityMatrix.py` verifies the Marketplace classification and deferred-loading tests cover activation.
- [ ] UM3 network discovery startup is C++ compliant. Current implementation moved Python work onto the application event loop and is measured by `network_discovery.deferred_start`; it must be moved to C++ unless it is Marketplace plugin translation.
- [ ] Parsed definition/profile/material cache implemented in C++ end to end. `tools/native_core/cura_native_core.cpp` owns parsed-cache key construction, metadata payload creation, and validation, but `cura/Settings/ParsedDataCache.py` still orchestrates file IO, JSON read/write, parser fallback, and cache enablement in Python.
- [ ] Cache invalidation tested for native cache implementation end to end. `tests/TestParsedDataCache.py` requires native-core availability for metadata validation, but the exercised cache path still runs through Python `ParsedDataCache` orchestration.
- [x] Startup and loading measurements compare against Phase 1 baseline metrics with corpus, run count, and variance recorded. Current evidence: `build/performance-phase2-lazy-tree/summary.md` with three runs each for cold startup, warm startup, mesh-load, preview, and slicing-prep.
- [x] Activation behavior is covered for the implemented Phase 2 loading changes. `tests/TestDeferredLoading.py` covers Marketplace update checks, cloud package checks, and UM3 network discovery activation.

## Phase 3: C++ Hot Paths

- [x] Hot path selected from profiler data. Selected `scene.convex_hull.compute_2d` from `build/performance-phase2-lazy-tree/*-run*.md`.
- [x] Non-production parity test added without Python oracle in shipped path. `tests/TestConvexHullNativeCore.py` now uses literal golden arrays; no shipped `project_unique_rounded_xz_python` oracle remains.
- [ ] Native convex-hull boundary is C++ owned end to end. `tools/native_core/convex_hull_core.cpp` performs rounding, projection, and duplicate removal, but production still enters through `cura/Native/convex_hull.py` and `cura/Scene/ConvexHullDecorator.py`, so the boundary is not fully de-Pythoned.
- [x] Native helper is part of the normal build/package flow. `conanfile.py` exports `tools/native_core`, builds the helper in `build()`, and packages the generated module through the existing `cura` package copy.
- [x] Python oracle/debug path removed from production package or isolated outside shipped runtime. `cura/Native/convex_hull.py` no longer exposes `project_unique_rounded_xz_python`, `native_module()`, or `CURA_CONVEX_HULL_DISABLE_NATIVE`.
- [x] Numpy ownership/copy behavior documented. `cura/Native/README.md` and `plan/03-cpp-hot-paths.md` state that the helper returns a new contiguous array and does not mutate input.
- [x] Golden output for the native helper matches required behavior without Python production oracle helpers. `tests/TestConvexHullNativeCore.py` verifies static float32/float64 golden outputs and input ownership, but this does not complete the full production boundary.
- [x] Benchmark proves measured improvement. `build/performance-native/convex-hull-helper.json` records 2.2816x speedup for 5000 vertices, 1.6464x for 50000 vertices, and 1.6462x for 200000 vertices over 25 repeats.

## Phase 4: Native Cores

- [ ] Native ownership contract defined without production Python wrappers. Current `cura/Native/NativeContracts.py` defines Python wrapper/fallback contracts and must be redone.
- [ ] Scene/mesh identity and lifetime rules are C++ owned. Current tests preserve Python object identity, which is not compliant outside Marketplace plugin translation.
- [x] Settings resolver comparison corpus complete. Evidence: `SETTINGS_RESOLVER_CORPUS` in `cura/Native/NativeContracts.py`.
- [ ] Slice payload golden tests complete for C++-owned payload construction. Current evidence uses `SLICE_PAYLOAD_CORPUS` and `StartSliceJob._runMeasured()`, but the production payload path is still Python-owned.
- [ ] Qt/thread-affinity rules enforced without Python as an internal event middleman. Current evidence preserves Python/Qt boundaries and must be redone for native-owned communication, except Marketplace plugin callbacks.
- [x] Plugin compatibility tests pass before default enablement. Evidence: `tests/TestPluginCompatibilityMatrix.py`.
- [ ] Native scene graph data core implemented without Python dict/list middleman payloads. Current `_cura_native_core.build_scene_graph` consumes Python entries through `cura/Native/native_core.py`.
- [ ] Native mesh metadata/geometry storage implemented end to end. Current `_cura_native_core.mesh_metadata` is only a Python-called helper.
- [ ] Native build-plate object list or filtered scene index implemented without Python middleman payloads. Current `_cura_native_core.filter_build_plate` consumes Python entries.
- [ ] Native preview data model implemented end to end. Current `_cura_native_core.summarize_preview_layers` consumes Python layer dictionaries and returns Python summaries.
- [ ] Native settings/profile resolver implemented end to end. Current `_cura_native_core.resolve_setting` is default-enabled behind Python wrappers and handles only simplified Python stack dictionaries.
- [ ] Native CuraEngine slicing job payload builders implemented end to end. Current `StartSliceJob.py` still performs validation, grouping, setting expansion, Arcus message construction, per-object settings, UV/texture payloads, and plugin payload assignment in Python.

## Phase 5: Plugin Compatibility

- [ ] Bundled plugin registration classified as Marketplace/third-party translation or moved to native. Existing `tests/TestPluginCompatibilityMatrix.py` proves Python registration still works; it does not prove de-Python compliance.
- [ ] File reader/writer plugins classified as Marketplace plugin translation or moved to C++.
- [ ] Tool/view/stage plugins classified as Marketplace plugin translation or moved to C++.
- [ ] Output-device plugins classified as Marketplace plugin translation or moved to C++.
- [ ] Backend plugins classified as Marketplace plugin translation or moved to C++.
- [ ] Profile reader/writer plugins classified as Marketplace plugin translation or moved to C++.
- [ ] Marketplace/cloud plugins tested as the only allowed Python plugin support surface.
- [ ] Deprecated API shim tracking exists only for Marketplace plugin translation. Current `cura/PluginCompatibility.py` keeps broad Python shim tracking.
- [ ] Native plugin API is primary for all new surfaces, with Python limited to Marketplace plugin translation.
- [ ] Native event bridge avoids Python/Qt as an internal middleman. Current `_cura_native_core.bridge_event` explicitly returns `python_qt_main_thread`.
- [ ] Native plugin API implemented as a real loadable C++ API surface independent of Python module calls.
- [ ] Native-backed wrapper objects limited to Marketplace plugin translation. Current `_cura_native_core.wrap_native_handle` returns Python dictionaries.
- [x] Existing Python plugin support is classified in source as legacy and Marketplace compatibility, not as the default implementation model for new native surfaces. Evidence: `PluginCompatibilityCase` classification fields in `cura/PluginCompatibility.py` and `tests/TestPluginCompatibilityMatrix.py`.

## Phase 6: UI And Uranium Shell

- [x] UI model hotspot is measured. Evidence: `startup.run.setting_visibility_presets_model` in `build/performance-phase2-lazy-tree/*-run*.md`.
- [x] QML roles/properties/signals documented before change. Evidence: `cura/UI/UICompatibilityContracts.py`.
- [ ] Compatibility wrapper or shim exists only for Marketplace plugin translation. Current `SettingVisibilityPresetsModel` and `ObjectsModel` Python wrapper contracts are broader UI shell behavior.
- [ ] Plugin UI contributions still work through Marketplace plugin translation only. Existing tests verify Python/QML contribution behavior, not de-Python compliance.
- [x] Interaction latency impact is measured against baseline. Evidence: Phase 2 repeated reports include `startup.run.setting_visibility_presets_model` and `scene.objects_model.update`.
- [ ] Measured UI model migrated to C++ end to end. Current `SettingVisibilityPresetsModel._populate` remains Python and only delegates sorting to `_cura_native_core.sort_visibility_presets`.
- [ ] Native UI model proves QML role/property/signal parity without Python QObject shell outside Marketplace plugin translation.
- [x] Startup and interaction latency are remeasured after native UI migration. Evidence: `build/performance-phase6-ui-native/summary.md` and `*-run*.md` with three cold-startup and warm-startup runs.
- [ ] UI shell implementation limits Python to Marketplace plugin translation while assigning measured UI-model ordering, filtering, indexing, and summaries to C++. Source audit evidence now exists in `cura/UI/UICompatibilityContracts.py` and `tests/TestPhase6UICompatibility.py`; full implementation remains open until Python QObject model logic is migrated.

## Python Minimum Reduction

- [ ] Inventory production Python modules and classify each as Marketplace/third-party plugin support, Marketplace plugin translation, or migration candidate.
- [ ] Identify production Python code that performs helper, middleman communication, payload construction, measured scene, mesh, settings, preview, slicing-prep, cache, UI-model indexing/filtering/ordering, or other algorithmic work.
- [ ] Open native-core migration tasks for every non-plugin production Python migration candidate.
- [ ] Add tests that fail if completed native surfaces silently fall back to Python outside explicit debug/parity switches.
- [ ] Add CI or local audit tooling that reports new production Python files or significant Python algorithm additions without an explicit compatibility/tooling classification.
- [ ] Remeasure startup, loading, interaction, preview, and slicing-prep after each migrated Python surface is moved to C++.

## Regression Checklist

- [x] Existing settings tests pass. Evidence: `tests/Settings/TestSettingVisibilityPresets.py` and `tests/Settings/TestCuraContainerRegistry.py` passed in the focused regression command.
- [x] Definition/profile corpus validation passes. Evidence: `tests/Settings/TestCuraContainerRegistry.py` now runs the profile-import success case as part of the regression command.
- [ ] Representative plugin load/register behavior is preserved only as Marketplace plugin translation. Current evidence in `tests/TestPluginCompatibilityMatrix.py` proves broad Python plugin behavior, not de-Python compliance.
- [ ] Mesh import-to-slice payload golden tests match for a C++-owned production path. Current evidence still passes through Python `StartSliceJob.py`, Python wrapper/helper calls, and native helper parity tests.
- [x] Startup measurement smoke runs complete for cold and warm startup using `build/performance-phase1/`.
- [x] Loading measurements compare cleanly against Phase 1 baselines. Evidence: Phase 2 repeated reports and `summary.md` in `build/performance-phase2-lazy-tree/`.
- [x] No runtime behavior changes are included in this audit update. Current changes are documentation/tracker updates only.
