# Code Review Findings

## 2026-05-04 Review 1

- Scope reviewed: current native-core settings/slice/preview batch in `cura/`, `plugins/CuraEngineBackend/`, `tools/native_core/`, and the touched tests/checklist updates.
- Required findings: none.
- Validation:
  - Rebuilt `_cura_native_core` with `cmake -S tools\native_core -B build\native-core -DPython3_EXECUTABLE=build\generators\cura_venv\Scripts\python.exe` and `cmake --build build\native-core --config Release`.
  - Ran `python scripts/run_pytest_from_conan.py tests/TestCuraNativeCoreImplementation.py tests/TestNativeBoundaryContracts.py tests/TestPythonSurfaceAudit.py tests/TestWhatsNewPagesModel.py -q`.
  - Result: `180 passed`.

## 2026-05-04 Review 2

- Scope reviewed: preview-shell port batch covering `cura/Layer.py`, `cura/LayerPolygon.py`, and the new native preview buffer entry points in `_cura_native_core`.
- Required finding 1:
  - File: `tools/native_core/cura_native_core/cura_native_core_preview_buffers.inc`
  - Issue: `layer_build_internal` still contained draft placeholder arithmetic after the first implementation pass. The code compiled and the current tests stayed green, but the leftover block was dead logic in a production native path and needed to be removed before the batch could be considered review-clean.
  - Resolution: removed the placeholder block and kept `element_count` computation to the actual native per-polygon index span.
- Validation after fix:
  - Rebuilt `_cura_native_core` with `cmake --build build\native-core --config Release`.
  - Ran `python scripts/run_pytest_from_conan.py tests/TestLayer.py tests/TestNativeBoundaryContracts.py tests/TestCuraNativeCoreImplementation.py -q`.
  - Result: `179 passed`.
- Final review status: no required findings remain for this batch.

## 2026-05-04 Review 3

- Scope reviewed: second preview-shell port batch covering native `LayerPolygon` initialization ownership, the Python constructor handoff, and the new boundary/implementation regression coverage.
- Required findings: none.
- Validation:
  - Rebuilt `_cura_native_core` with `cmake --build build\native-core --config Release`.
  - Ran `python scripts/run_pytest_from_conan.py tests/TestLayer.py tests/TestNativeBoundaryContracts.py tests/TestCuraNativeCoreImplementation.py -q`.
  - Result: `181 passed`.

## 2026-05-04 Review 4

- Scope reviewed: `LayerDataBuilder` shell reduction for native layer creation/height/thickness ownership plus the `run_process_sliced_layers_job()` and `build_layer_data()` call paths that previously bounced through Python builder methods.
- Required findings: none.
- Validation:
  - Rebuilt `_cura_native_core` with `cmake --build build\native-core --config Release`.
  - Ran `python scripts/run_pytest_from_conan.py tests/TestNativeBoundaryContracts.py tests/TestCuraNativeCoreImplementation.py -k "layer_data_builder or process_sliced_layers_job or build_layer_data" -q`.
  - Result: `11 passed`.
  - Ran `python scripts/run_pytest_from_conan.py tests/TestLayer.py tests/TestNativeBoundaryContracts.py tests/TestCuraNativeCoreImplementation.py -q`.
  - Result: `184 passed`.

## 2026-05-04 Review 5

- Scope reviewed: preview data-shell reduction covering native `LayerData` accessors, direct `LayerPolygon._colors` consumption in `build_layer_data()`, and cached-span ownership for native line-mesh counts.
- Required finding 1:
  - File: `tools/native_core/cura_native_core/cura_native_core_preview_mesh.inc`
  - Issue: `layer_line_mesh_vertex_count()` and `layer_line_mesh_element_count()` now required cached `_vertex_*` and `_index_*` attributes unconditionally. That broke existing compatibility callers, including `tests/TestLayer.py`, where mocked polygons expose the public `lineMeshVertexCount()` / `lineMeshElementCount()` methods but do not carry the cached native span attributes yet.
  - Resolution: kept the cached-span fast path for native polygons and restored the compatibility fallback when cached span attributes are absent or non-integer, which preserves existing mocked/test callers without giving up the direct native path for production polygons.
- Validation after fix:
  - Rebuilt `_cura_native_core` with `cmake --build build\native-core --config Release`.
  - Ran `python scripts/run_pytest_from_conan.py tests/TestNativeBoundaryContracts.py tests/TestCuraNativeCoreImplementation.py -k "layer_data or line_mesh or build_layer_data" -q`.
  - Result: `14 passed`.
  - Ran `python scripts/run_pytest_from_conan.py tests/TestLayer.py tests/TestNativeBoundaryContracts.py tests/TestCuraNativeCoreImplementation.py -q`.
  - Result: `187 passed`.
- Final review status: no required findings remain for this batch.

## 2026-05-04 Review 6

- Scope reviewed: remaining `Layer` and `LayerPolygon` shell accessors/mutators moved to native handoffs, including `Layer.setHeight()`, `Layer.setThickness()`, and the cached color/type/count helpers on `LayerPolygon`.
- Required findings: none.
- Validation:
  - Rebuilt `_cura_native_core` with `cmake --build build\native-core --config Release`.
  - Ran `python scripts/run_pytest_from_conan.py tests/TestLayer.py tests/TestNativeBoundaryContracts.py tests/TestCuraNativeCoreImplementation.py -q`.
  - Result: `187 passed`.

## 2026-05-04 Review 7

- Scope reviewed: property-shell cleanup for `LayerDataBuilder`, `Layer`, and `LayerPolygon`, moving the remaining direct state accessors onto native entry points while preserving the existing runtime data shapes.
- Required findings: none.
- Validation:
  - Rebuilt `_cura_native_core` with `cmake --build build\native-core --config Release`.
  - Ran `python scripts/run_pytest_from_conan.py tests/TestLayer.py tests/TestNativeBoundaryContracts.py tests/TestCuraNativeCoreImplementation.py -q`.
  - Result: `187 passed`.

## 2026-05-04 Review 8

- Scope reviewed: `ProcessSlicedLayersJob` shell-state reduction covering the Python job wrapper, the native preview-job state helpers, and the updated boundary/implementation regression coverage.
- Required findings: none.
- Validation:
  - Rebuilt `_cura_native_core` with `cmake --build build\native-core --config Release`.
  - Ran `python scripts/run_pytest_from_conan.py tests/TestNativeBoundaryContracts.py tests/TestCuraNativeCoreImplementation.py -k "process_sliced_layers_job" -q`.
  - Result: `5 passed`.
  - Ran `python scripts/run_pytest_from_conan.py tests/TestLayer.py tests/TestNativeBoundaryContracts.py tests/TestCuraNativeCoreImplementation.py -q`.
  - Result: `189 passed`.

## 2026-05-04 Review 9

- Scope reviewed: backend preview-message shell reduction covering native storage of `cura.proto.Layer` and `cura.proto.LayerOptimized` payloads plus native dispatch of slicing progress updates from `CuraEngineBackend`.
- Required findings: none.
- Validation:
  - Rebuilt `_cura_native_core` with `cmake --build build\native-core --config Release`.
  - Ran `python scripts/run_pytest_from_conan.py tests/TestNativeBoundaryContracts.py tests/TestCuraNativeCoreImplementation.py -k "layer_message_handlers or backend_layer_message_handlers_update_state or process_sliced_layers_job" -q`.
  - Result: `7 passed`.
  - Ran `python scripts/run_pytest_from_conan.py tests/TestLayer.py tests/TestNativeBoundaryContracts.py tests/TestCuraNativeCoreImplementation.py -q`.
  - Result: `191 passed`.

## 2026-05-04 Review 10

- Scope reviewed: `StartSliceJob` shell-state reduction covering the Python job wrapper, native start-slice job state helpers, and the updated boundary/implementation regression coverage.
- Required finding 1:
  - File: `tools/native_core/cura_native_core/cura_native_core_shared.inc`
  - Issue: the first `StartSliceJob` state migration assumed every caller carried the new `_native_start_slice_job_state` capsule. That broke compatibility callers and regression fakes that still exercise `run_start_slice_job()` through plain `_build_plate_number`, `_scene`, `_slice_message`, `_associated_disabled_extruders`, and `_is_cancelled` attributes.
  - Resolution: added compatibility fallbacks in the native start-slice state helpers so capsule-backed production jobs use native-owned state while attr-backed callers still behave correctly during transition.
- Validation after fix:
  - Rebuilt `_cura_native_core` with `cmake --build build\native-core --config Release`.
  - Ran `python scripts/run_pytest_from_conan.py tests/TestNativeBoundaryContracts.py tests/TestCuraNativeCoreImplementation.py -k "start_slice_job" -q`.
  - Result: `8 passed`.
  - Ran `python scripts/run_pytest_from_conan.py tests/TestLayer.py tests/TestNativeBoundaryContracts.py tests/TestCuraNativeCoreImplementation.py -q`.
  - Result: `193 passed`.
- Final review status: no required findings remain for this batch.

## 2026-05-04 Review 11

- Scope reviewed: backend small-control shell reduction covering native `forceSlice`, `_onSettingChanged`, and `_onMessageActionTriggered` handoffs plus their boundary/implementation regression coverage.
- Required finding 1:
  - File: `tools/native_core/cura_native_core/cura_native_core_backend_control.inc`
  - Issue: the first native `_onMessageActionTriggered` port passed the enabled flag into `setExtruderEnabled()` with an invalid `PyObject_CallMethod` format code. That caused a runtime `SystemError` when the disable/enable extruder actions fired, so the batch was not review-clean after the first focused test pass.
  - Resolution: switched the native call to pass `Py_True` / `Py_False` objects with the `"OO"` signature, preserving the original Python behavior for both disable and enable action paths.
- Validation after fix:
  - Rebuilt `_cura_native_core` with `cmake --build build\native-core --config Release`.
  - Ran `python scripts/run_pytest_from_conan.py tests/TestNativeBoundaryContracts.py tests/TestCuraNativeCoreImplementation.py -k "small_control_handlers or backend_force_slice or backend_on_setting_changed or backend_on_message_action_triggered" -q`.
  - Result: `2 passed`.
  - Ran `python scripts/run_pytest_from_conan.py tests/TestLayer.py tests/TestNativeBoundaryContracts.py tests/TestCuraNativeCoreImplementation.py -q`.
  - Result: `195 passed`.
- Final review status: no required findings remain for this batch.

## 2026-05-04 Review 12

- Scope reviewed: backend snapshot/error shell reduction covering native `_createSnapshot`, `getLatestSnapshot`, and `_reportBackendError` handoffs plus their boundary/implementation regression coverage.
- Required finding 1:
  - File: `tools/native_core/cura_native_core/cura_native_core_shared.inc`
  - Issue: the first native snapshot-error path attempted to log the snapshot failure while the original Python exception was still active. That produced a `SystemError` instead of matching the original "log and continue with `_snapshot = None`" behavior.
  - Resolution: captured and normalized the active exception first, then logged the failure and traceback safely from native code before clearing the snapshot result path.
- Validation after fix:
  - Rebuilt `_cura_native_core` with `cmake --build build\native-core --config Release`.
  - Ran `python scripts/run_pytest_from_conan.py tests/TestNativeBoundaryContracts.py tests/TestCuraNativeCoreImplementation.py -k "snapshot and backend or report_error" -q`.
  - Result: `5 passed`.
  - Ran `python scripts/run_pytest_from_conan.py tests/TestLayer.py tests/TestNativeBoundaryContracts.py tests/TestCuraNativeCoreImplementation.py -q`.
  - Result: `200 passed`.
- Final review status: no required findings remain for this batch.

## 2026-05-04 Review 13

- Scope reviewed: `SettingVisibilityPresetsModel` accessor-shell reduction covering native `getVisibilityPresetById`, `items`, and `activePreset` handoffs plus their boundary/UI regression coverage.
- Required findings: none.
- Validation:
  - Rebuilt `_cura_native_core` with `cmake --build build\native-core --config Release`.
  - Ran `python scripts/run_pytest_from_conan.py tests/TestNativeBoundaryContracts.py tests/TestNativeUIModel.py tests/Settings/TestSettingVisibilityPresets.py -k "setting_visibility_model" -q`.
  - Result: `5 passed`.
  - Ran `python scripts/run_pytest_from_conan.py tests/TestNativeBoundaryContracts.py tests/TestNativeUIModel.py tests/Settings/TestSettingVisibilityPresets.py -q`.
  - Result: `47 passed`.
- Final review status: no required findings remain for this batch.

## 2026-05-04 Review 14

- Scope reviewed: preview constructor/color-map shell reduction covering native `Layer.__init__`, `LayerDataBuilder.__init__`, and `LayerPolygon.getColorMap()` handoffs plus their boundary/implementation regression coverage.
- Required findings: none.
- Validation:
  - Rebuilt `_cura_native_core` with `cmake --build build\native-core --config Release`.
  - Ran `python scripts/run_pytest_from_conan.py tests/TestLayer.py tests/TestNativeBoundaryContracts.py tests/TestCuraNativeCoreImplementation.py -k "layer_preview_constructors or layer_and_builder_initializers or layer_polygon_get_color_map or layer_polygon_constructor" -q`.
  - Result: `4 passed`.
  - Ran `python scripts/run_pytest_from_conan.py tests/TestLayer.py tests/TestNativeBoundaryContracts.py tests/TestCuraNativeCoreImplementation.py -q`.
  - Result: `203 passed`.
- Final review status: no required findings remain for this batch.

## 2026-05-04 Review 15

- Scope reviewed: constructor-shell reduction for `StartSliceJob`, `ProcessSlicedLayersJob`, and `SettingVisibilityPresetsModel`, covering native scene/progress/preferences wiring and the updated boundary/implementation coverage.
- Required findings: none.
- Validation:
  - Rebuilt `_cura_native_core` with `cmake --build build\native-core --config Release`.
  - Ran `python scripts/run_pytest_from_conan.py tests/TestNativeBoundaryContracts.py tests/TestCuraNativeCoreImplementation.py tests/Settings/TestSettingVisibilityPresets.py -k "start_slice_job_state_helpers or process_sliced_layers_job_state_helpers or setting_visibility_model_shell or native_start_slice_job_helpers_manage_wrapper_state or native_process_sliced_layers_job_state_helpers_round_trip or visibility" -q`.
  - Result: `12 passed`.
  - Ran `python scripts/run_pytest_from_conan.py tests/TestLayer.py tests/TestNativeBoundaryContracts.py tests/TestCuraNativeCoreImplementation.py tests/Settings/TestSettingVisibilityPresets.py -q`.
  - Result: `207 passed`.
- Final review status: no required findings remain for this batch.

## 2026-05-04 Review 16

- Scope reviewed: `ConvexHullDecorator` setup-shell reduction covering native `__init__`, `createRecomputeConvexHullTimer()`, and `setNode()` handoffs plus their boundary/implementation regression coverage.
- Required findings: none.
- Validation:
  - Rebuilt `_cura_native_core` with `cmake --build build\native-core --config Release`.
  - Ran `python scripts/run_pytest_from_conan.py tests/TestNativeBoundaryContracts.py tests/TestCuraNativeCoreImplementation.py tests/TestConvexHullDecorator.py -k "convex_hull_decorator or convex_hull_helper" -q`.
  - Result: `5 passed`.
  - Ran `python scripts/run_pytest_from_conan.py tests/TestConvexHullDecorator.py tests/TestConvexHullNativeCore.py tests/TestNativeBoundaryContracts.py tests/TestCuraNativeCoreImplementation.py -q`.
  - Result: `239 passed`.
- Final review status: no required findings remain for this batch.

## 2026-05-04 Review 17

- Scope reviewed: `ConvexHullDecorator` recompute-flow shell reduction covering native `recomputeConvexHullDelayed()`, `recomputeConvexHull()`, and `_onChanged()` handoffs plus their boundary/implementation regression coverage.
- Required finding 1:
  - File: `tools/native_core/cura_native_core/cura_native_core_geometry.inc`
  - Issue: `convex_hull_decorator_recompute_delayed()` collapsed the `PyObject_IsTrue()` result into a boolean comparison too early. If the truthiness check raises, the helper silently treats the flag as false and keeps scheduling work instead of propagating the error.
  - Resolution: preserved the raw `PyObject_IsTrue()` result, checked the error case before computing the scheduling boolean, and added regression coverage for a flag object whose `__bool__` raises.
- Required finding 2:
  - File: `tools/native_core/cura_native_core/cura_native_core_geometry.inc`
  - Issue: `convex_hull_decorator_on_changed()` called `_init2DConvexHullCache()` and `recomputeConvexHullDelayed()` before storing the new `_raft_thickness`. The original Python path updated `_raft_thickness` first, so the first recompute after a raft-thickness change could still use stale state.
  - Resolution: restored the original ordering by storing `_raft_thickness` before cache invalidation/recompute scheduling and added coverage that asserts the cache-invalidating callback observes the new raft thickness.
- Validation after fix:
  - Rebuilt `_cura_native_core` with `cmake --build build\native-core --config Release`.
  - Ran `python scripts/run_pytest_from_conan.py tests/TestNativeBoundaryContracts.py tests/TestCuraNativeCoreImplementation.py tests/TestConvexHullDecorator.py -k "convex_hull_decorator and (recompute or changed or helper)" -q`.
  - Result: `3 passed`.
  - Ran `python scripts/run_pytest_from_conan.py tests/TestConvexHullDecorator.py tests/TestConvexHullNativeCore.py tests/TestNativeBoundaryContracts.py tests/TestCuraNativeCoreImplementation.py -q`.
  - Result: `242 passed`.
- Final review status: no required findings remain for this batch.

## 2026-05-04 Review 18

- Scope reviewed: `ConvexHullDecorator` settings-shell reduction covering native `_onSettingValueChanged()`, `_onGlobalStackChanged()`, and `_getSettingProperty()` handoffs plus their boundary/implementation regression coverage.
- Required findings: none.
- Validation:
  - Rebuilt `_cura_native_core` with `cmake --build build\native-core --config Release`.
  - Ran `python scripts/run_pytest_from_conan.py tests/TestNativeBoundaryContracts.py tests/TestCuraNativeCoreImplementation.py tests/TestConvexHullDecorator.py -k "convex_hull_decorator and (setting or global_stack or helper)" -q`.
  - Result: `3 passed`.
  - Ran `python scripts/run_pytest_from_conan.py tests/TestConvexHullDecorator.py tests/TestConvexHullNativeCore.py tests/TestNativeBoundaryContracts.py tests/TestCuraNativeCoreImplementation.py -q`.
  - Result: `245 passed`.
- Final review status: no required findings remain for this batch.

## 2026-05-04 Review 19

- Scope reviewed: `ConvexHullDecorator` helper-shell reduction covering native `hasGroupAsParent()`, `__isDescendant()`, and `_isSingularOneAtATimeNode()` handoffs plus their boundary/implementation regression coverage.
- Required findings: none.
- Validation:
  - Rebuilt `_cura_native_core` with `cmake --build build\native-core --config Release`.
  - Ran `python scripts/run_pytest_from_conan.py tests/TestNativeBoundaryContracts.py tests/TestCuraNativeCoreImplementation.py tests/TestConvexHullDecorator.py -k "convex_hull_decorator and (parent or descendant or singular or helper)" -q`.
  - Result: `1 passed`.
  - Ran `python scripts/run_pytest_from_conan.py tests/TestConvexHullDecorator.py tests/TestConvexHullNativeCore.py tests/TestNativeBoundaryContracts.py tests/TestCuraNativeCoreImplementation.py -q`.
  - Result: `246 passed`.
- Final review status: no required findings remain for this batch.

## 2026-05-04 Review 20

- Scope reviewed: `ConvexHullDecorator` cached result-shell reduction covering native `getAdhesionArea()`, `getConvexHullHeadFull()`, and `_compute2DConvexHull()` handoffs plus their boundary/implementation regression coverage.
- Required findings: none.
- Validation:
  - Rebuilt `_cura_native_core` with `cmake --build build\native-core --config Release`.
  - Ran `python scripts/run_pytest_from_conan.py tests/TestNativeBoundaryContracts.py tests/TestCuraNativeCoreImplementation.py tests/TestConvexHullDecorator.py -k "convex_hull_decorator and (adhesion or head_full or compute_2d or helper)" -q`.
  - Result: `3 passed`.
  - Ran `python scripts/run_pytest_from_conan.py tests/TestConvexHullDecorator.py tests/TestConvexHullNativeCore.py tests/TestNativeBoundaryContracts.py tests/TestCuraNativeCoreImplementation.py -q`.
  - Result: `248 passed`.
- Final review status: no required findings remain for this batch.

## 2026-05-04 Review 21

- Scope reviewed: `ConvexHullDecorator` high-level hull getter reduction covering native `getConvexHull()`, `getConvexHullHead()`, and `getConvexHullBoundary()` handoffs plus their boundary/implementation regression coverage.
- Required finding 1:
  - File: `tests/TestCuraNativeCoreImplementation.py`
  - Issue: the new high-level getter coverage still exercised the native helpers with a bare shell that did not expose `_isSingularOneAtATimeNode()`. The product code now correctly calls through that decorator method, so the regression suite failed on the test harness instead of validating the new behavior.
  - Resolution: updated the implementation test shell to expose `_isSingularOneAtATimeNode()` directly, which matches the real decorator contract and lets the regression suite validate the native high-level getter flow instead of failing on a synthetic harness mismatch.
- Validation after fix:
  - Ran `python scripts/run_pytest_from_conan.py tests/TestNativeBoundaryContracts.py tests/TestCuraNativeCoreImplementation.py tests/TestConvexHullDecorator.py -k "convex_hull_decorator and (convex_hull_head or convex_hull_boundary or helper)" -q`.
  - Result: `3 passed`.
  - Ran `python scripts/run_pytest_from_conan.py tests/TestConvexHullDecorator.py tests/TestConvexHullNativeCore.py tests/TestNativeBoundaryContracts.py tests/TestCuraNativeCoreImplementation.py -q`.
  - Result: `249 passed`.
- Final review status: no required findings remain for this batch.

## 2026-05-04 Review 22

- Scope reviewed: `ConvexHullDecorator` printing/head-helper reduction covering native `getPrintingArea()`, `_getHeadAndFans()`, and `_compute2DConvexHeadMin()` handoffs plus their boundary/implementation regression coverage.
- Required findings: none.
- Validation:
  - Rebuilt `_cura_native_core` with `cmake --build build\native-core --config Release`.
  - Ran `python scripts/run_pytest_from_conan.py tests/TestNativeBoundaryContracts.py tests/TestCuraNativeCoreImplementation.py tests/TestConvexHullDecorator.py -k "convex_hull_decorator and (printing_area or head_and_fans or head_min or helper)" -q`.
  - Result: `4 passed`.
  - Ran `python scripts/run_pytest_from_conan.py tests/TestConvexHullDecorator.py tests/TestConvexHullNativeCore.py tests/TestNativeBoundaryContracts.py tests/TestCuraNativeCoreImplementation.py -q`.
  - Result: `250 passed`.
- Final review status: no required findings remain for this batch.

## 2026-05-04 Review 23

- Scope reviewed: `ConvexHullDecorator` remaining helper-shell reduction covering native `_compute2DConvexHeadFull()`, `_add2DAdhesionMargin()`, and `_offsetHull()` handoffs plus their boundary/implementation regression coverage.
- Required finding 1:
  - File: `tests/TestNativeBoundaryContracts.py`
  - Issue: extending `test_convex_hull_decorator_setup_shell_is_native_handoff()` with three more patched native helpers pushed the test past Python's static context-manager nesting limit, so the focused review slice failed at import time with `SyntaxError: too many statically nested blocks` instead of exercising the new handoffs.
  - Resolution: rewired the boundary-contract test to use `ExitStack` for the native patch set, which keeps the coverage identical without hitting Python's parser nesting limit.
- Validation after fix:
  - Rebuilt `_cura_native_core` with `cmake --build build\native-core --config Release`.
  - Ran `python scripts/run_pytest_from_conan.py tests/TestNativeBoundaryContracts.py tests/TestCuraNativeCoreImplementation.py tests/TestConvexHullDecorator.py -k "convex_hull_decorator and (head_full or adhesion_margin or offset_hull or helper)" -q`.
  - Result: `5 passed`.
  - Ran `python scripts/run_pytest_from_conan.py tests/TestConvexHullDecorator.py tests/TestConvexHullNativeCore.py tests/TestNativeBoundaryContracts.py tests/TestCuraNativeCoreImplementation.py -q`.
  - Result: `251 passed`.
- Final review status: no required findings remain for this batch.

## 2026-05-04 Review 24

- Scope reviewed: `Layer` preview-shell reduction covering native `createMesh()`, `createJumps()`, and `_createMeshOrJumpsPython()` handoffs plus their boundary/implementation regression coverage.
- Required findings: none.
- Validation:
  - Rebuilt `_cura_native_core` with `cmake --build build\native-core --config Release`.
  - Ran `python scripts/run_pytest_from_conan.py tests/TestNativeBoundaryContracts.py tests/TestCuraNativeCoreImplementation.py tests/TestLayer.py -k "layer and (mesh or jumps or compat or preview)" -q`.
  - Result: `14 passed`.
  - Ran `python scripts/run_pytest_from_conan.py tests/TestLayer.py tests/TestNativeBoundaryContracts.py tests/TestCuraNativeCoreImplementation.py -q`.
  - Result: `220 passed`.
- Final review status: no required findings remain for this batch.

## 2026-05-04 Review 25

- Scope reviewed: profiled entry-shell reduction covering native `LayerDataBuilder.build()`, `StartSliceJob.run()`, and `ProcessSlicedLayersJob.run()` handoffs plus their boundary/implementation regression coverage.
- Required findings: none.
- Validation:
  - Rebuilt `_cura_native_core` with `cmake --build build\native-core --config Release`.
  - Ran `python scripts/run_pytest_from_conan.py tests/TestNativeBoundaryContracts.py tests/TestCuraNativeCoreImplementation.py tests/TestLayer.py -k "(start_slice_job or process_sliced_layers_job or layer_data_builder) and (run or build or profiled or handoff)" -q`.
  - Result: `18 passed`.
  - Ran `python scripts/run_pytest_from_conan.py tests/TestLayer.py tests/TestNativeBoundaryContracts.py tests/TestCuraNativeCoreImplementation.py -q`.
  - Result: `225 passed`.
- Final review status: no required findings remain for this batch.
