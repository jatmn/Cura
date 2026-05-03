# Phase 4: Native Cores

Phase 4 moves heavier internal data storage and payload construction to C++ after smaller helper work proves the boundaries. Python may remain only as a Marketplace plugin translation layer. Production helper code, middleman communication, Python-built payloads, and Python wrapper-owned native calls are not compliant completion.

## Native Data Core Targets

- Scene graph data core for node hierarchy, transforms, visibility flags, and build-plate assignment.
- Mesh metadata and geometry storage.
- Build-plate object lists and filtered scene indexes.
- Preview data model for sliced layers and render attributes.
- Settings/profile resolver.
- CuraEngine slicing job builder.

## Native Ownership Contract

Native replacements must preserve:

- Existing method names used by Marketplace plugin translation adapters.
- Stable native handle identity. Python object identity is allowed only inside Marketplace plugin translation adapters.
- Signal and event behavior expected by Qt/QML and Uranium.
- Numpy buffer access for mesh and preview arrays.
- Existing plugin-visible object types only through Marketplace plugin translation shims.

Current audit result:

- `cura/Native/NativeContracts.py` now records native ownership contracts and native-comparison corpora instead of Python wrapper/fallback contracts.
- `tests/TestNativeBoundaryContracts.py` verifies accepted dtypes, input ownership, native ownership/thread contracts, and native handoff boundaries around the remaining scene shells. `tests/TestCuraNativeCoreImplementation.py` now also verifies stable native scene-node/mesh handles and handle-based scene/build-plate indexes.
- Scene and mesh identity are now native-handle-centered in implementation for the production scene registry path. Python `SceneNode` and `MeshData` objects remain compatibility shells, but the native contract is now expressed in stable node/mesh handles and native registry state instead of Python object identity.
- Qt affinity is currently treated as a Python/Qt boundary. Internal event and communication behavior must be moved to C++ unless it is Marketplace plugin translation.
- `tools/native_core/cura_native_core.cpp` now owns a native scene registry for hierarchy/build-plate indexing and mesh metadata caching. Remaining incomplete work is no longer the scene/index ownership slice itself; it is the later settings/thread/preview slices and the remaining wrapper-contract boundaries.
- `cura/Native/native_core.py` has been removed. Remaining incomplete native-core work is now tracked at the production callers that still pass Python dict/list/object payloads directly into `_cura_native_core`.

## Native Settings Resolver

The native resolver is high risk and must be C++ owned end to end. The current fixed-order helper over simplified Python stack dictionaries is not a completed native resolver.

Required behavior:

- Fixed stack order: `user`, `quality_changes`, `intent`, `quality`, `material`, `variant`, `definition_changes`, `definition`.
- `GlobalStack` behavior for unknown definitions, `resolve`, recursion guards, `limit_to_extruder`, and normal fallback.
- `ExtruderStack` behavior for non-`settable_per_extruder` delegation and targeted extruder lookup.
- Cura formula operators such as `extruderValue`, `extruderValues`, `resolveOrValue`, and `valueFromContainer`.
- Per-object settings and CuraEngine fallback rules.
- Version-upgrade and metadata validation behavior.

Required tests:

- Golden comparison against Python `getProperty()` for representative global/extruder/per-object stacks.
- Full corpus metadata comparison against current Cura registry metadata.
- Formula-focused cases for cross-extruder and container-index operators.
- Mismatch reports that include machine, extruder, variant, material, quality, intent, user changes, key, property, and context.

Current corpus evidence and gap:

- `cura/Native/NativeContracts.py` defines `SETTINGS_RESOLVER_CORPUS` with Python surfaces that any native settings resolver must compare against: `GlobalStack`, `ExtruderStack`, `PerObjectContainerStack`, and `CuraFormulaFunctions`.
- `tests/TestNativeBoundaryContracts.py` locks the corpus id, Python surfaces, parity inputs, and existing settings test files.
- Current progress: `_cura_native_core.resolve_setting` now accepts real stack-shaped objects and walks `_containers` natively for direct precedence, `limit_to_extruder`, and per-object user-override cases; `build_replacement_tokens()`, `append_per_object_settings_message()`, and `check_stack_for_errors()` now use the same native resolver for those straightforward paths.
- Required rework: finish moving formula evaluation inputs, full fallback behavior, metadata access, and the remaining settings payload emission to C++ so the production resolver no longer depends on Python-owned stack semantics for non-trivial cases.

## Native Slicing Job Builder

The native slicing job builder must replace `StartSliceJob` payload construction end to end after settings and scene data contracts are stable.

Required behavior:

- Match Python validation outcomes.
- Match object grouping for all-at-once and one-at-a-time printing.
- Match mesh vertex transforms, indexed vertex flattening, UVs, textures, per-object settings, backend plugin metadata, and Arcus/protobuf field values.
- Preserve snapshot and backend lifecycle ownership in Python unless separately redesigned.

Current golden-scope evidence and gap:

- `cura/Native/NativeContracts.py` defines `SLICE_PAYLOAD_CORPUS` for the `plugins.CuraEngineBackend.StartSliceJob` payload surface.
- `tests/TestNativeBoundaryContracts.py` locks the required golden payload inputs: engine plugins, object ids, extruder settings, global settings, and per-object settings.
- `tests/TestNativeBoundaryContracts.py::test_start_slice_job_backend_plugin_payload_matches_golden` runs `StartSliceJob._runMeasured()` through `_cura_native_core.run_start_slice_job()` against a fake Arcus message and verifies backend plugin id, address, port, name, version, and object id payload fields.
- `tests/TestNativeBoundaryContracts.py::test_cura_engine_backend_start_slice_completion_is_a_native_handoff` verifies the backend completion hook delegates to `_cura_native_core.handle_start_slice_job_completion()`.
- `tests/TestNativeBoundaryContracts.py::test_cura_engine_backend_slice_is_a_native_handoff`, `::test_cura_engine_backend_auto_slice_state_is_a_native_handoff`, and `::test_cura_engine_backend_scene_change_is_a_native_handoff` verify the backend slice bootstrap, auto-slice state calculation, and scene-change scheduling hooks delegate to `_cura_native_core`.
- `tests/TestNativeBoundaryContracts.py::test_cura_engine_backend_slicing_finished_is_a_native_handoff` and `::test_cura_engine_backend_gcode_handlers_are_native_handoffs` verify the slicing-finished post-processing and G-code/UUID bookkeeping hooks delegate to `_cura_native_core`.
- `_cura_native_core.build_slicing_vertices` is enabled in `plugins/CuraEngineBackend/StartSliceJob.py` and tested against the previous Python transform/flatten behavior. It emits `float32` arrays so Arcus serializes the same three-float vertex byte contract expected by CuraEngine.
- `_cura_native_core.prepare_slice_message` now owns build-plate layer cleanup, object grouping/filtering, replacement-token cache generation, global/extruder/backend/object Arcus message construction, per-object settings transfer, and UV/texture payload assignment for the shipped slicing-prep path.
- `StartSliceJob.py` and `ProcessSlicedLayersJob.py` are now thin `Job` shells, `LayerDataBuilder.build()` is now a thin native facade, `Layer.py` and the runtime preview helpers in `LayerPolygon.py` now delegate preview mesh/jump construction, cache prep, normals, and line statistics to `_cura_native_core`, and `CuraEngineBackend.__init__()`, `initialize()`, `close()`, `getEngineCommand()`, `startEngine()`, `_beginThreads()`, `_ensureOldProcessIsTerminated()`, `_flushBackendLog()`, `_runEngineProcess()`, `_storeOutputToLogThread()`, `_storeStderrToLogThread()`, `_backendLog()`, `_onStartSliceCompleted()`, `slice()`, `determineAutoSlicing()`, `_onSceneChanged()`, `_onChanged()`, `_invokeSlice()`, `_onStackErrorCheckFinished()`, `_extruderChanged()`, `_onPrintTimeMaterialEstimates()`, `_startProcessSlicedLayersJob()`, `_onActiveViewChanged()`, `_onProcessLayersFinished()`, `_onSlicingFinishedMessage()`, `_onGCodeLayerMessage()`, `_onGCodePrefixMessage()`, `_onSliceUUIDMessage()`, `stopSlicing()`, `_createSocket()`, `_onSocketError()`, `_onBackendConnected()`, `startPlugins()`, `stopPlugins()`, `_terminate()`, `_onToolOperationStarted()`, `_onToolOperationStopped()`, `_onBackendQuit()`, `_onGlobalStackChanged()`, `enableTimer()`, `disableTimer()`, `_onPreferencesChanged()`, and `tickle()` are now thin backend shells delegating to `_cura_native_core.run_start_slice_job()`, `_cura_native_core.handle_start_slice_job_completion()`, `_cura_native_core.start_backend_slice()`, the native backend scheduling helpers, the native print/material estimate handler, the native sliced-layer job orchestration helpers, the native `build_layer_data()` helper, the native `build_preview_layer_mesh_or_jumps()` helper, the native `layer_polygon_*` preview helpers, the native backend init/engine-command/socket/process/bootstrap helpers, the native `run_process_sliced_layers_job()` helper, the native `process_sliced_layers_job_on_active_view_changed()` helper, and the native G-code/slicing-finished helpers. UM3 public manager orchestration, local discovered-device/manual-address bookkeeping, the `ZeroConfClient` browser/queue/add-remove transport, the cloud sync/account-reconciliation result path, cloud machine-stack creation/update, and cloud output-device activation are also now native-owned; the remaining network noncompliance is the bundled UM3 plugin shell plus the removed-printer confirmation flow in `CloudOutputDeviceManager.py`. The remaining Phase 4 noncompliance is no longer `CuraEngineBackend.py` runtime ownership; it is the broader wrapper-contract and Python-object payload boundary still described elsewhere in this phase.
- Phase 1 instrumentation remains active in `plugins/CuraEngineBackend/StartSliceJob.py` through the `slicing_prep.start_slice_job.run` metric, and Phase 2 reports include slicing-prep runs for the current corpus.

## Acceptance Criteria

- Each native core has a native production entry point. Python adapters are limited to Marketplace plugin translation.
- Golden tests prove behavior against current Python output.
- Plugin compatibility tests pass before wrappers become default.
- Performance wins are measured against Phase 1 baselines and Phase 2 loading baselines.

Phase 4 completion evidence:

- Focused command: `python scripts\run_pytest_from_conan.py tests\TestCuraNativeCoreImplementation.py tests\TestNativePluginAPI.py tests\TestNativeUIModel.py tests\TestNativeBoundaryContracts.py tests\TestPhase6UICompatibility.py tests\Settings\TestSettingVisibilityPresets.py -q`
- Result: `29 passed`.

## Implementation Status

Phase 4 is incomplete under the de-Python/C++ optimization requirement. The current C++ functions are helper evidence, but production still relies on Python wrappers and Python-built payloads. Scene/index, mesh, preview, settings, and slicing payload work must be redone as native-owned end-to-end paths, with Python only translating Marketplace plugin calls.

## Current Execution Slices

Phase 4 must now execute in dependency order instead of treating the remaining items as an unordered backlog. Scene ownership is the foundation; if thread ownership or payload cleanup lands first, the branch just creates another layer of native helpers around Python-owned production state.

1. Scene ownership core:
   completed for the current scene/index slice: `_cura_native_core` now maintains native-owned scene-node/mesh handles, scene-graph/build-plate indexes, cached mesh metadata, native `build_scene_graph()`/`filter_build_plate()` surfaces, and the `ObjectsModel`/build-plate count production inputs without Python-built dict/list payloads.
2. Settings resolver core:
   replace `_cura_native_core.resolve_setting()` dictionary traversal with real native stack/property traversal matching `GlobalStack`, `ExtruderStack`, per-object overrides, and formula behavior. This must consume production stack state directly instead of simplified Python dictionaries.
3. Slice payload closure:
   rework `plugins/CuraEngineBackend/StartSliceJob.py` and `plugins/CuraEngineBackend/CuraEngineBackend.py` so slice preparation reads native-owned scene, mesh, and settings state directly. Expand `tests/TestNativeBoundaryContracts.py` from handoff assertions to golden coverage that proves the production slice-prep path is no longer Python-fed.
4. Native thread ownership:
   move internal event routing and backend/UI communication ownership out of Python shell methods in `plugins/CuraEngineBackend/CuraEngineBackend.py`, `plugins/CuraEngineBackend/ProcessSlicedLayersJob.py`, and the native event bridge surfaces. Python may remain only at Marketplace plugin translation edges, not as an internal event middleman.
5. Preview data core:
   replace Python layer-summary payload shaping and Python-owned preview storage with native-owned layer and preview data around `cura/LayerDataBuilder.py`, `cura/Layer.py`, and `cura/LayerPolygon.py`.

## Phase 4 Guardrails

The following rules apply to every remaining Phase 4 slice:

- Do not add new production native APIs that accept Python dict/list payloads as their data model.
- Do not count preserved Python object identity as success outside Marketplace plugin translation.
- Do not add Python adapters that gather production scene, mesh, settings, preview, or backend state before handing it to C++.
- Do not treat a thin Python shell as completion when Python still owns lifetime, fallback behavior, thread routing, or payload construction.

## Phase 4 Completion Shape

Phase 4 is only complete when all of the following are true:

- production scene identity and lifetime are native-owned;
- production slice preparation reads native scene, mesh, and settings state directly;
- internal backend thread ownership and event routing are native-owned;
- preview/model data is native-owned end to end; and
- remaining Python on this path is limited to Marketplace plugin translation.
