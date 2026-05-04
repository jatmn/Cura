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
- [ ] Python minimum policy implemented and verified across production code. Current source audit now keeps non-Marketplace runtime shells such as `ConvexHullDecorator`, `StartSliceJob`, `CuraEngineBackend`, `ProcessSlicedLayersJob`, `LayerDataBuilder`, `Layer`, `LayerPolygon`, `SettingVisibilityPresetsModel`, and `ObjectsModel` classified as migration candidates in `cura/PythonSurfaceAudit.py`; completion still requires removing those Python runtime shells/middlemen, closing the remaining migration list, and rerunning regression/performance evidence.
- [x] Phase 1 startup measurement output generated locally. Current evidence: `build/performance-phase1/cold-startup.*`, `build/performance-phase1/warm-startup.*`, and `build/performance-phase1/baseline-manifest.json`.
- [x] Phase 1 corpus measurement output generated locally. Current evidence: `build/performance-phase2-lazy-tree/*-run01.*`, `*-run02.*`, `*-run03.*`, `summary.*`, and `baseline-manifest.json`.
- [x] Phase 2 implemented items comply with de-Python requirements. Marketplace deferral work is classified as Marketplace translation, parsed-cache orchestration and UM3 discovery startup are native-owned, and `ContainerTree` runtime loading is now native-owned for active-printer-first callers through native machine mapping/cache, native metadata snapshot queries, native quality-group assembly, and native `QualityChangesNode` construction that no longer imports Python `QualityChangesGroup`.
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

- [x] Active-printer-first ContainerTree behavior is fully de-Pythoned. Evidence: `cura/Machines/ContainerTree.py` now delegates current quality lookup to `cura.Native._container_registry`, `tools/native_core/tree_nodes.cpp` owns the active-stack lookup path, `tests/Machines/TestContainerTree.py` plus `tests/TestNativeContainerTree.py` cover the native path, and `getCurrentQualityChangesGroups()` now returns native `QualityChangesNode` objects without importing Python `QualityChangesGroup`.
- [x] Unused printer tree startup expansion is de-Pythoned properly. Evidence: `tools/native_core/tree_nodes.cpp` now owns machine-definition membership and cached-node tracking through `_container_registry.ContainerTree`, `cura/Machines/ContainerTree.py` uses the native cache-state for membership/laziness, and `tests/Machines/TestContainerTree.py` verifies startup leaves unused machine nodes unloaded.
- [x] ContainerTree machine-node mapping and invalidation are native-owned. Evidence: `cura/Machines/ContainerTree.py` now exposes `_container_registry.ContainerTree.machines` directly, and `tools/native_core/tree_nodes.cpp` owns cloned machine-node caching, invalidation, and loaded-machine traversal for material-change notifications.
- [x] ContainerTree metadata queries primarily execute from a native snapshot instead of repeated Python registry searches. Evidence: `tools/native_core/container_registry_wrapper.cpp` now mirrors `ContainerRegistry.metadata` into a native cache, updates it from add/remove/metadata-change signals, and serves the runtime `find*Metadata` scans from that native snapshot while preserving the provider-backed `findContainersMetadata(id=...)` lazy-load fallback for IDs that are not yet present in `ContainerRegistry.metadata`.
- [x] Native quality-group assembly preserves fallback and empty-quality behavior. Evidence: `tools/native_core/tree_nodes.cpp` now owns quality-group construction and empty-quality fallback handling, and `tests/TestNativeContainerTree.py` covers ordered fallback, empty-quality fallback, runtime metadata refresh, and the previous empty-quality crash path.
- [x] Marketplace automatic update check deferral is allowed by the Python minimum policy as Marketplace translation. Evidence: `cura/PluginCompatibility.py` classifies Marketplace/cloud behavior as `marketplace_translation`; `tests/TestPluginCompatibilityMatrix.py` verifies the Marketplace classification and deferred-loading tests cover activation.
- [x] Marketplace cloud package sync deferral is allowed by the Python minimum policy as Marketplace translation. Evidence: `cura/PluginCompatibility.py` classifies Marketplace/cloud behavior as `marketplace_translation`; `tests/TestPluginCompatibilityMatrix.py` verifies the Marketplace classification and deferred-loading tests cover activation.
- [x] UM3 network discovery startup is C++ compliant. Evidence: `_cura_native_core` now owns deferred-start state/idempotence, ZeroConf browser lifecycle, manual/local discovery transport, public local/cloud manager lifecycle/orchestration, local discovered-device/manual-address bookkeeping, cloud sync/account reconciliation, cloud machine-stack creation/update, and cloud output-device activation through `tools/native_core/cura_native_core/cura_native_core_network_devices.inc`; `tests/TestDeferredLoading.py`, `tests/TestNativeBoundaryContracts.py`, and `tests/TestCuraNativeCoreImplementation.py` cover the native startup, activation, and cloud-manager handoff paths.
- [x] Parsed definition/profile/material cache implemented in C++ end to end. `_cura_native_core.parsed_cache_get_or_parse` owns stat lookup, key construction, cache path creation, JSON read/write, metadata validation, parser dispatch, corruption fallback, and cache enablement; the Python `ParsedDataCache.py` helper was removed.
- [x] Cache invalidation tested for native cache implementation end to end. `_cura_native_core.parsed_cache_invalidate` owns unlink behavior and `tests/TestParsedDataCache.py` verifies native cache reuse, stale source invalidation, schema invalidation, corrupted and incomplete metadata fallback, disabled-cache behavior, and removal of the Python cache helper.
- [x] Startup and loading measurements compare against Phase 1 baseline metrics with corpus, run count, and variance recorded. Current evidence: `build/performance-phase2-lazy-tree/summary.md` with three runs each for cold startup, warm startup, mesh-load, preview, and slicing-prep.
- [x] Activation behavior is covered for the implemented Phase 2 loading changes. `tests/TestDeferredLoading.py` covers Marketplace update checks, cloud package checks, and UM3 network discovery activation.

## Phase 3: C++ Hot Paths

- [x] Hot path selected from profiler data. Selected `scene.convex_hull.compute_2d` from `build/performance-phase2-lazy-tree/*-run*.md`.
- [x] Non-production parity test added without Python oracle in shipped path. `tests/TestConvexHullNativeCore.py` now uses literal golden arrays; no shipped `project_unique_rounded_xz_python` oracle remains.
- [x] Native convex-hull boundary is C++ owned end to end. `cura/Scene/ConvexHullDecorator.py` is now a thin decorator shell; `_cura_native_core.compute_convex_hull_2d_for_node` handles recursive scene traversal, mesh vertex extraction, hull computation, offset logic (shrinkage center, horizontal expansion, mold), adhesion margin (raft/skirt/brim), and head/fans Minkowski. `_offsetHull` and `_add2DAdhesionMargin` remain as thin compatibility wrappers.
- [x] Native helper is part of the normal build/package flow. `conanfile.py` exports `tools/native_core`, builds the helper in `build()`, and packages the generated module through the existing `cura` package copy.
- [x] Python oracle/debug path removed from production package or isolated outside shipped runtime. `cura/Native/convex_hull.py` was removed, and no shipped `project_unique_rounded_xz_python`, `native_module()`, or `CURA_CONVEX_HULL_DISABLE_NATIVE` path remains.
- [x] Numpy ownership/copy behavior documented. `cura/Native/README.md` and `plan/03-cpp-hot-paths.md` state that the helper returns a new contiguous array and does not mutate input.
- [x] Golden output for the native helper matches required behavior without Python production oracle helpers. `tests/TestConvexHullNativeCore.py` verifies static float32/float64 golden outputs and input ownership, but this does not complete the full production boundary.
- [x] Benchmark proves measured improvement. `build/performance-native/convex-hull-helper.json` records 2.2816x speedup for 5000 vertices, 1.6464x for 50000 vertices, and 1.6462x for 200000 vertices over 25 repeats.

## Phase 4: Native Cores

Execution order for the remaining open work is dependency-driven, not checklist order:

1. Scene ownership core: native scene/mesh identity, scene graph, build-plate filtering, and mesh metadata.
2. Settings resolver core: native traversal of real stack/property state.
3. Slice payload closure: native slice prep over native-owned scene/settings state.
4. Native thread ownership: native event routing and backend/UI communication.
5. Preview data core: native-owned layer and preview storage.

Guardrails for every Phase 4 item:

- No new production Python dict/list/object middleware for native entrypoints.
- No Python-owned identity/lifetime counted as completion outside Marketplace plugin translation.
- No Python internal event middleman counted as completion.

- [x] Native ownership contract defined without production Python wrappers. Evidence: `cura/Native/NativeContracts.py` now defines native ownership contracts and comparison corpora; `tests/TestNativeBoundaryContracts.py` verifies the native ownership/thread contract surface.
- [x] Scene/mesh identity and lifetime rules are C++ owned. Slice 1 foundation. Evidence: `_cura_native_core` now keeps stable native scene-node and mesh handles in a native scene registry, exposes them through `build_scene_graph()`, `scene_node_handle()`, and `scene_mesh_handle()`, and `tests/TestCuraNativeCoreImplementation.py` plus `tests/TestNativeBoundaryContracts.py` verify stable native handle ownership without treating Python object identity as the production contract.
- [x] Settings resolver comparison corpus complete. Evidence: `SETTINGS_RESOLVER_CORPUS` in `cura/Native/NativeContracts.py`.
- [ ] Slice payload golden tests complete for C++-owned payload construction. Slice 3 after native scene/settings ownership. Current evidence uses `SLICE_PAYLOAD_CORPUS`, `tests/TestNativeBoundaryContracts.py`, `_cura_native_core.prepare_slice_message`, `_cura_native_core.run_start_slice_job()`, `_cura_native_core.handle_start_slice_job_completion()`, `_cura_native_core.start_backend_slice()`, the native backend scheduling helpers, the native print/material estimate handler, the native sliced-layer job orchestration helpers, the native `build_layer_data()` helper, the native `run_process_sliced_layers_job()` helper, the native `process_sliced_layers_job_on_active_view_changed()` helper, the native `build_preview_layer_mesh_or_jumps()` helper, the native `layer_polygon_*` preview helpers, the native backend init/engine-command/socket/process/bootstrap helpers, and native G-code/slicing-finished helpers; the remaining blockers are native-owned settings/thread completion and removal of the Python runtime shells that still host those entry points.
- [ ] Qt/thread-affinity rules enforced without Python as an internal event middleman. Slice 4 after native production ownership exists. Contract/tests now describe native-owned thread-affinity rules, but production communication still preserves Python/Qt boundaries through the `CuraEngineBackend` QObject shell, Python signal connect/disconnect paths, and Python-hosted process/view callbacks; those internal event paths must move to native-owned communication except Marketplace plugin callbacks.
- [x] Plugin compatibility tests pass before default enablement. Evidence: `tests/TestPluginCompatibilityMatrix.py`.
- [x] Native scene graph data core implemented without Python dict/list middleman payloads. Slice 1 foundation. Evidence: `_cura_native_core.build_scene_graph()` now syncs a native scene registry from the live scene traversal, returns native handle-based hierarchy/build-plate indexes, and production callers such as `ObjectsModel` now consume the registry instead of Python-built node lists.
- [x] Native mesh metadata/geometry storage implemented end to end. Slice 1 foundation. Evidence: the native scene registry caches mesh handles, vertices, indices, and bounds metadata; `_cura_native_core.mesh_metadata()` now accepts live scene nodes/mesh objects; and the handle/metadata path is covered by `tests/TestCuraNativeCoreImplementation.py`.
- [x] Native build-plate object list or filtered scene index implemented without Python middleman payloads. Slice 1 foundation. Evidence: `_cura_native_core.filter_build_plate()` now serves native handle indexes from the scene registry, `build_num_objects_per_plate()` now uses the same native index, and `build_slice_object_groups()`/`ObjectsModel` consume native scene indexing instead of Python-built filtering payloads.
- [ ] Native preview data model implemented end to end. Slice 5 after native thread and payload ownership. Current evidence includes native `build_layer_data()`, native `run_process_sliced_layers_job()`, native `build_preview_layer_mesh_or_jumps()`, native `layer_polygon_*` preview helpers, native line-count queries, and native preview-layer summary handling over real `Layer` objects; the remaining blocker is removing the Python `LayerDataBuilder`/`Layer`/`LayerPolygon` runtime shells and the Python job/UI event shell around them.
- [ ] Native settings/profile resolver implemented end to end. Slice 2 after native scene ownership. `_cura_native_core.resolve_setting` now accepts real Cura stack-shaped objects and walks `_containers` natively for direct precedence, `limit_to_extruder`, inherited per-object routing, `build_replacement_tokens()`, `build_extruder_settings_cache()`, `append_global_inherits_stack_message()`, and `append_per_object_settings_message()` on the straightforward container-order cases, but formula resolution, fallback-heavy stack state, and full removal of Python runtime handlers are not yet fully native-owned.
- [x] Native CuraEngine slicing job payload builders implemented end to end. `_cura_native_core.prepare_slice_message`, `_cura_native_core.run_start_slice_job`, `_cura_native_core.handle_start_slice_job_completion`, `_cura_native_core.start_backend_slice`, the native backend scheduling helpers, the native print/material estimate handler, the native sliced-layer job orchestration helpers, the native `build_layer_data` helper, the native `run_process_sliced_layers_job` helper, the native `process_sliced_layers_job_on_active_view_changed` helper, the native `build_preview_layer_mesh_or_jumps` helper, the native `layer_polygon_*` preview helpers, the native backend init/engine-command/socket/process/bootstrap helpers, and the native G-code/slicing-finished helpers now own layer cleanup, grouping/filtering, preflight validation, Arcus message construction, crash/account metadata assignment, backend queueing, scene-change scheduling, print/material estimate handling, preview-job kickoff/completion routing, `LayerDataBuilder.build()`, `ProcessSlicedLayersJob` execution, `Layer` preview mesh/jump generation, `LayerPolygon` cache/stat math, backend initialization wiring, engine-command construction, engine-path bootstrap, backend process launch/log threads, socket creation/reconnect handling, G-code/UUID bookkeeping, slicing-finished post-processing, result handling, backend plugin lifecycle, timer control, and send/error routing through thin Python shells.

## Phase 5: Plugin Compatibility

- [x] Bundled plugin registration classified as Marketplace/third-party translation or moved to native. Evidence: `cura/PluginCompatibility.py` uses explicit `third_party_plugin_translation`, `marketplace_translation`, and `migration_candidate` classifications; `tests/TestPluginCompatibilityMatrix.py` verifies every plugin family.
- [x] File reader/writer plugins classified as third-party plugin translation or moved to C++. Evidence: `file_reader` and `file_writer` cases in `cura/PluginCompatibility.py`.
- [x] Tool/view/stage plugins classified as third-party plugin translation or moved to C++. Evidence: `tool_view_stage` and `post_processing` cases in `cura/PluginCompatibility.py`.
- [x] Output-device plugins classified as third-party plugin translation or moved to C++. Evidence: `output_device` case in `cura/PluginCompatibility.py`; the bundled UM3 startup/runtime migration is tracked separately in `cura/PythonSurfaceAudit.py`.
- [ ] Backend plugins classified as Marketplace plugin translation or moved to C++.
- [x] Profile reader/writer plugins classified as third-party plugin translation or moved to C++. Evidence: `profile_reader` and `profile_writer` cases in `cura/PluginCompatibility.py`.
- [x] Marketplace/cloud plugins tested as the only allowed Marketplace Python plugin support surface. Evidence: `marketplace_cloud` classification and tests in `tests/TestPluginCompatibilityMatrix.py`; non-Marketplace plugin compatibility is classified separately as third-party plugin translation.
- [x] Deprecated API shim tracking exists only for classified plugin translation. `record_deprecated_api_call()` rejects unclassified shim names and `tests/TestPluginCompatibilityMatrix.py` covers that gate.
- [ ] Native plugin API is primary for all new surfaces, with Python limited to Marketplace plugin translation.
- [x] Native event bridge avoids Python/Qt as an internal middleman. `_cura_native_core.bridge_event` rejects non-Marketplace/non-third-party event names and is tested as plugin-translation-only.
- [ ] Native plugin API implemented as a real loadable C++ API surface independent of Python module calls.
- [x] Native-backed wrapper objects limited to Marketplace/third-party plugin translation. `_cura_native_core.wrap_native_handle` rejects unscoped internal wrapper kinds and tests cover rejection.
- [x] Existing Python plugin support is classified in source as legacy and Marketplace compatibility, not as the default implementation model for new native surfaces. Evidence: `PluginCompatibilityCase` classification fields in `cura/PluginCompatibility.py` and `tests/TestPluginCompatibilityMatrix.py`.

## Phase 6: UI And Uranium Shell

- [x] UI model hotspot is measured. Evidence: `startup.run.setting_visibility_presets_model` in `build/performance-phase2-lazy-tree/*-run*.md`.
- [x] QML roles/properties/signals documented before change. Evidence: `cura/UI/UICompatibilityContracts.py`.
- [ ] Compatibility wrapper or shim exists only for Marketplace plugin translation. `SettingVisibilityPresetsModel` now uses native initialization, preset storage, and preference synchronization, and `ObjectsModel` now uses native role registration/update scheduling/scene traversal, but both still remain broader Python UI shells.
- [ ] Plugin UI contributions still work through Marketplace plugin translation only. Existing tests verify Python/QML contribution behavior, not de-Python compliance.
- [x] Interaction latency impact is measured against baseline. Evidence: Phase 2 repeated reports include `startup.run.setting_visibility_presets_model` and `scene.objects_model.update`.
- [ ] Measured UI model migrated to C++ end to end. `SettingVisibilityPresetsModel` now delegates native preset file parsing, preset population, synthetic `all` preset construction, preset storage, ordering, model initialization, preference synchronization, active-settings matching, preset selection, and settings-string serialization to `_cura_native_core`; `ObjectsModel` now delegates native role registration, timer/signal wiring, scene traversal, selection/preference lookup, update orchestration, indexing, ordering, summaries, and node extraction to `_cura_native_core`; the remaining blocker is replacing the Python QObject/ListModel shells with native Qt models outside Marketplace translation.
- [ ] Native UI model proves QML role/property/signal parity without Python QObject shell outside Marketplace plugin translation.
- [x] Startup and interaction latency are remeasured after native UI migration. Evidence: `build/performance-phase6-ui-native/summary.md` and `*-run*.md` with three cold-startup and warm-startup runs.
- [ ] UI shell implementation limits Python to Marketplace plugin translation while assigning measured UI-model ordering, filtering, indexing, and summaries to C++. `SettingVisibilityPresetsModel` delegates preset parsing, preset storage, model construction, preference synchronization, and active lookup to `_cura_native_core`, and `ObjectsModel` now delegates role registration, timer/signal wiring, scene traversal, selection/preference lookup, node-list extraction, filtering, duplicate-name indexing, ordering, and per-object summaries to `_cura_native_core`; the Python ListModel/QObject shells and SceneNode plugin role are still open.

## Python Minimum Reduction

- [x] Inventory production Python modules and classify each as Marketplace/third-party plugin support, Marketplace plugin translation, or migration candidate. Evidence: `cura/PythonSurfaceAudit.py` and `tests/TestPythonSurfaceAudit.py`.
- [x] Identify production Python code that performs helper, middleman communication, payload construction, measured scene, mesh, settings, preview, slicing-prep, cache, UI-model indexing/filtering/ordering, or other algorithmic work. Evidence: `PRODUCTION_PYTHON_SURFACES` entries include `python_work` fields.
- [x] Open native-core migration tasks for every non-plugin production Python migration candidate. Evidence: `PRODUCTION_PYTHON_SURFACES` entries include `native_task` and `completion_gate` fields for each migration candidate.
- [x] Add tests that fail if completed native surfaces silently fall back to Python outside explicit debug/parity switches. Evidence: `tests/TestPythonSurfaceAudit.py` rejects known fallback tokens in completed native surfaces.
- [x] Add CI or local audit tooling that reports new production Python files or significant Python algorithm additions without an explicit compatibility/tooling classification. Evidence: `tests/TestPythonSurfaceAudit.py` verifies the checked-in classification manifest and migration task fields.
- [ ] Remeasure startup, loading, interaction, preview, and slicing-prep after each migrated Python surface is moved to C++.

## Regression Checklist

- [x] Existing settings tests pass. Evidence: `tests/Settings/TestSettingVisibilityPresets.py` and `tests/Settings/TestCuraContainerRegistry.py` passed in the focused regression command.
- [x] Definition/profile corpus validation passes. Evidence: `tests/Settings/TestCuraContainerRegistry.py` now runs the profile-import success case as part of the regression command.
- [ ] Representative plugin load/register behavior is preserved only as Marketplace plugin translation. Current evidence in `tests/TestPluginCompatibilityMatrix.py` proves broad Python plugin behavior, not de-Python compliance.
- [ ] Mesh import-to-slice payload golden tests match for a C++-owned production path. Current evidence now reaches `_cura_native_core.run_start_slice_job()`, `_cura_native_core.handle_start_slice_job_completion()`, `_cura_native_core.start_backend_slice()`, the native backend scheduling helpers, the native print/material estimate handler, the native sliced-layer job orchestration helpers, the native `build_layer_data()` helper, the native `run_process_sliced_layers_job()` helper, the native `process_sliced_layers_job_on_active_view_changed()` helper, the native `build_preview_layer_mesh_or_jumps()` helper, the native `layer_polygon_*` preview helpers, the native backend init/engine-command/socket/process/bootstrap helpers, and the native G-code/slicing-finished helpers through thin Python shells.
- [x] Startup measurement smoke runs complete for cold and warm startup using `build/performance-phase1/`.
- [x] Loading measurements compare cleanly against Phase 1 baselines. Evidence: Phase 2 repeated reports and `summary.md` in `build/performance-phase2-lazy-tree/`.
- [ ] No runtime behavior changes are included in this audit update. This is no longer true: native parsed-cache, convex-hull, bridge restriction, and ObjectsModel entry-building changes are runtime changes and must remain covered by regression tests.
