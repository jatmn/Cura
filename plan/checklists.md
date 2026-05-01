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
- [x] Python minimum policy documented. Evidence: `plan/README.md` limits production Python to Marketplace/plugin compatibility, QML glue pending migration, parity/debug paths, tests, and build/tooling support.
- [ ] Python minimum policy implemented and verified across production code. Required evidence: source audit, classified remaining Python surfaces, migration list for non-plugin production Python, native replacements for measured non-plugin behavior, and regression/performance results.
- [x] Phase 1 startup measurement output generated locally. Current evidence: `build/performance-phase1/cold-startup.*`, `build/performance-phase1/warm-startup.*`, and `build/performance-phase1/baseline-manifest.json`.
- [x] Phase 1 corpus measurement output generated locally. Current evidence: `build/performance-phase2-lazy-tree/*-run01.*`, `*-run02.*`, `*-run03.*`, `summary.*`, and `baseline-manifest.json`.
- [x] Phase 2 implemented items name the Phase 1 metric they improve or preserve: startup first usable UI, plugin deferral buckets, container tree expansion, mesh-load, preview, and slicing-prep.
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

- [x] Active-printer-first ContainerTree behavior is preserved. Current-quality paths request the active global stack definition first, unused printer `MachineNode`s are not loaded by startup background work, and `tests/Machines/TestContainerTree.py` covers active quality/quality-change lookup plus unused-node laziness.
- [x] Unused printer tree startup expansion remains lazy. `cura/Machines/ContainerTree.py` no longer schedules a background preload for every currently added printer definition after startup, and `tests/Machines/TestContainerTree.py` verifies membership/startup handling does not load unused `MachineNode`s.
- [x] Marketplace automatic update check implementation moved out of construction and is measured by `marketplace.deferred_update_check`.
- [x] Marketplace cloud package sync implementation moved out of `initializationFinished` handling and is measured by `marketplace_cloud.deferred_package_check`.
- [x] UM3 network discovery startup implementation moved onto the application event loop and is measured by `network_discovery.deferred_start`.
- [x] Parsed definition/profile/material cache helper implemented. `cura/Settings/ParsedDataCache.py` provides a versioned parsed-data cache helper keyed by path, mtime, resource type, setting version, and profile id.
- [x] Cache invalidation tested. `tests/TestParsedDataCache.py` covers cache hit, stale source, schema mismatch, corruption fallback, disabled cache, and metadata fields.
- [x] Startup and loading measurements compare against Phase 1 baseline metrics with corpus, run count, and variance recorded. Current evidence: `build/performance-phase2-lazy-tree/summary.md` with three runs each for cold startup, warm startup, mesh-load, preview, and slicing-prep.
- [x] Activation behavior is covered for the implemented Phase 2 loading changes. `tests/TestDeferredLoading.py` covers Marketplace update checks, cloud package checks, and UM3 network discovery activation.

## Phase 3: C++ Hot Paths

- [x] Hot path selected from profiler data. Selected `scene.convex_hull.compute_2d` from `build/performance-phase2-lazy-tree/*-run*.md`.
- [x] Python oracle test added. `tests/TestConvexHullNativeCore.py` compares the native wrapper with `project_unique_rounded_xz_python`.
- [x] Native helper boundary documented. `cura/Native/README.md` and `plan/03-cpp-hot-paths.md` describe the rounded X/Z projection and duplicate-removal boundary.
- [x] Native helper is part of the normal build/package flow. `conanfile.py` exports `tools/native_core`, builds the helper in `build()`, and packages the generated module through the existing `cura` package copy.
- [x] Python oracle/debug path available. `cura/Native/convex_hull.py` keeps the Python implementation for parity checks and supports `CURA_CONVEX_HULL_DISABLE_NATIVE=1` for explicit debugging.
- [x] Numpy ownership/copy behavior documented. `cura/Native/README.md` and `plan/03-cpp-hot-paths.md` state that the helper returns a new contiguous array and does not mutate input.
- [x] Golden output matches current Python behavior. `tests/TestConvexHullNativeCore.py`, `tests/TestConvexHullDecorator.py`, and `tests/TestBuildVolume.py` passed against the native helper path.
- [x] Benchmark proves measured improvement. `build/performance-native/convex-hull-helper.json` records 2.2816x speedup for 5000 vertices, 1.6464x for 50000 vertices, and 1.6462x for 200000 vertices over 25 repeats.

## Phase 4: Native Cores

- [x] Python wrapper contract defined. Evidence: `cura/Native/NativeContracts.py` and `tests/TestNativeBoundaryContracts.py`.
- [x] Scene/mesh identity and lifetime rules tested. Evidence: `tests/TestNativeBoundaryContracts.py::test_scene_mesh_identity_lifetime_and_input_ownership_are_preserved`.
- [x] Settings resolver comparison corpus complete. Evidence: `SETTINGS_RESOLVER_CORPUS` in `cura/Native/NativeContracts.py`.
- [x] Slice payload golden tests complete. Evidence: `SLICE_PAYLOAD_CORPUS` in `cura/Native/NativeContracts.py` plus `tests/TestNativeBoundaryContracts.py::test_start_slice_job_backend_plugin_payload_matches_golden`.
- [x] Qt thread-affinity rules enforced. Evidence: `CONVEX_HULL_CONTRACT.thread_affinity` and `tests/TestNativeBoundaryContracts.py::test_qt_thread_affinity_stays_out_of_native_helper_contract`.
- [x] Plugin compatibility tests pass before default enablement. Evidence: `tests/TestPluginCompatibilityMatrix.py`.
- [x] Native scene graph data core implemented. Evidence: `_cura_native_core.build_scene_graph` and `tests/TestCuraNativeCoreImplementation.py`.
- [x] Native mesh metadata/geometry storage implemented. Evidence: `_cura_native_core.mesh_metadata` and `tests/TestCuraNativeCoreImplementation.py`.
- [x] Native build-plate object list or filtered scene index implemented. Evidence: `_cura_native_core.filter_build_plate` and `tests/TestCuraNativeCoreImplementation.py`.
- [x] Native preview data model implemented. Evidence: `_cura_native_core.summarize_preview_layers` and `tests/TestCuraNativeCoreImplementation.py`.
- [x] Native settings/profile resolver implemented and default-enabled behind Python wrappers. Evidence: `_cura_native_core.resolve_setting`, `cura/Native/native_core.py`, and `tests/TestCuraNativeCoreImplementation.py`.
- [x] Native CuraEngine slicing job payload builders implemented and default-enabled behind Python wrappers. Evidence: `_cura_native_core.build_backend_plugin_payload`, `_cura_native_core.build_slicing_vertices`, `plugins/CuraEngineBackend/StartSliceJob.py`, `tests/TestNativeBoundaryContracts.py`, and `tests/TestCuraNativeCoreImplementation.py`. The vertex payload helper emits `float32` arrays to match CuraEngine's protobuf byte contract.

## Phase 5: Plugin Compatibility

- [x] Bundled plugin registration tested. Evidence: `tests/TestPluginCompatibilityMatrix.py`.
- [x] File reader/writer plugins tested. Evidence: `plugins.TrimeshReader` and `plugins.GCodeWriter` matrix coverage.
- [x] Tool/view/stage plugins tested. Evidence: `plugins.PrepareStage`, `plugins.SolidView`, and `plugins.PostProcessingPlugin` matrix coverage.
- [x] Output-device plugins tested. Evidence: `plugins.USBPrinting` matrix coverage.
- [x] Backend plugins tested. Evidence: `plugins.CuraEngineBackend` matrix coverage.
- [x] Profile reader/writer plugins tested. Evidence: `plugins.CuraProfileReader` and `plugins.CuraProfileWriter` matrix coverage.
- [x] Marketplace/cloud plugins tested. Evidence: `plugins.Marketplace` extension-list matrix coverage.
- [x] Deprecated API shim tracking exists. Evidence: `cura/PluginCompatibility.py`.
- [x] Native plugin API is primary for new native surfaces while legacy Python plugins remain supported. Evidence: `NATIVE_PLUGIN_API` in `cura/PluginCompatibility.py`.
- [x] Native event bridge implemented for Python/Qt callback safety. Evidence: `_cura_native_core.bridge_event` and `tests/TestNativePluginAPI.py`.
- [x] Native plugin API implemented as a real loadable API surface. Evidence: `_cura_native_core.plugin_api_descriptor` and `tests/TestNativePluginAPI.py`.
- [x] Native-backed wrapper objects implemented for plugin-visible scene, mesh, preview, settings, build-plate, or slicing-job inputs. Evidence: `_cura_native_core.wrap_native_handle` and `tests/TestNativePluginAPI.py`.
- [ ] Existing Python plugin support is classified in source as legacy and Marketplace compatibility, not as the default implementation model for new native surfaces. Required evidence: compatibility metadata or tests that distinguish legacy Python plugins from native-primary surfaces.

## Phase 6: UI And Uranium Shell

- [x] UI model hotspot is measured. Evidence: `startup.run.setting_visibility_presets_model` in `build/performance-phase2-lazy-tree/*-run*.md`.
- [x] QML roles/properties/signals documented before change. Evidence: `cura/UI/UICompatibilityContracts.py`.
- [x] Compatibility wrapper or shim exists. Evidence: `SettingVisibilityPresetsModel` and `ObjectsModel` Python wrapper contracts in `cura/UI/UICompatibilityContracts.py`.
- [x] Plugin UI contributions still work. Evidence: `tests/TestPhase6UICompatibility.py` PostProcessing QML contribution tests.
- [x] Interaction latency impact is measured against baseline. Evidence: Phase 2 repeated reports include `startup.run.setting_visibility_presets_model` and `scene.objects_model.update`.
- [x] Measured UI model migrated to a native-backed implementation. Evidence: `SettingVisibilityPresetsModel._populate` uses `sort_visibility_presets` backed by `_cura_native_core.sort_visibility_presets`.
- [x] Native-backed UI model proves QML role/property/signal parity against the Python model. Evidence: `tests/TestNativeUIModel.py`, `tests/TestPhase6UICompatibility.py`, and `tests/Settings/TestSettingVisibilityPresets.py`.
- [x] Startup and interaction latency are remeasured after native UI migration. Evidence: `build/performance-phase6-ui-native/summary.md` and `*-run*.md` with three cold-startup and warm-startup runs.
- [ ] UI shell implementation limits Python to QML/plugin compatibility while assigning measured UI-model ordering, filtering, indexing, and summaries to C++. Required evidence: source audit of UI models plus native migration tasks for remaining measured Python model logic.

## Python Minimum Reduction

- [ ] Inventory production Python modules and classify each as Marketplace/plugin compatibility, QML/Qt glue, wrapper, parity/debug, build/tooling, test, or migration candidate.
- [ ] Identify production Python code that performs measured scene, mesh, settings, preview, slicing-prep, cache, UI-model indexing/filtering/ordering, or other algorithmic work.
- [ ] Open native-core migration tasks for every non-plugin production Python migration candidate.
- [ ] Add tests that fail if completed native surfaces silently fall back to Python outside explicit debug/parity switches.
- [ ] Add CI or local audit tooling that reports new production Python files or significant Python algorithm additions without an explicit compatibility/tooling classification.
- [ ] Remeasure startup, loading, interaction, preview, and slicing-prep after each migrated Python surface is moved to C++.

## Regression Checklist

- [x] Existing settings tests pass. Evidence: `tests/Settings/TestSettingVisibilityPresets.py` and `tests/Settings/TestCuraContainerRegistry.py` passed in the focused regression command.
- [x] Definition/profile corpus validation passes. Evidence: `tests/Settings/TestCuraContainerRegistry.py` now runs the profile-import success case as part of the regression command.
- [x] Representative plugin load/register behavior is preserved. Evidence: `tests/TestPluginCompatibilityMatrix.py`.
- [x] Mesh import-to-slice payload golden tests match for the production path. Evidence: Phase 4 slice-payload corpus contract plus `tests/TestBuildVolume.py`, `tests/TestConvexHullDecorator.py`, and native helper parity tests.
- [x] Startup measurement smoke runs complete for cold and warm startup using `build/performance-phase1/`.
- [x] Loading measurements compare cleanly against Phase 1 baselines. Evidence: Phase 2 repeated reports and `summary.md` in `build/performance-phase2-lazy-tree/`.
- [x] No runtime behavior changes are included in documentation-only commits. Current Phase 4-6 work includes source and test changes, so this is not a documentation-only change.
