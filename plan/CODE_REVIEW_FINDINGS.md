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

## 2026-05-04 Review 34

- Scope reviewed: bundled plugin entry reduction for `plugins/MakerbotWriter/__init__.py`, `plugins/UFPReader/__init__.py`, and `plugins/UFPWriter/__init__.py`, plus the new native metadata/register helper coverage.
- Required finding 1:
  - File: `tests/TestCuraNativeCoreImplementation.py`
  - Issue: `test_native_makerbot_and_ufp_entry_helpers_match_python_contracts()` patched `plugins.MakerbotWriter.MakerbotWriter.MakerbotWriter` with a callable return value, but `plugin_entry_makerbot_writer_metadata()` reads `MakerbotWriter.OutputMode.BinaryMode` from the imported class object itself. The focused review slice therefore exercised the real class-level `OutputMode` instead of the fake sentinel and failed the new metadata parity assertion.
  - Validation failure: `python scripts/run_pytest_from_conan.py tests/TestNativeBoundaryContracts.py tests/TestCuraNativeCoreImplementation.py tests/TestPluginCompatibilityMatrix.py -k "makerbot or ufp or plugin_entry" -q` failed with `AssertionError` on `assert all(item["mode"] is makerbot_binary_mode ...)`.
- Resolution:
  - Reworked `test_native_makerbot_and_ufp_entry_helpers_match_python_contracts()` to inject a fake `plugins.MakerbotWriter.MakerbotWriter` module through `patch.dict(sys.modules, ...)`, with the fake `MakerbotWriter` class carrying the sentinel `OutputMode.BinaryMode` attribute that the native metadata helper actually imports.
- Validation after fix:
  - Rebuilt both native-core targets with `cmake --build build\native-core --config Release` and `cmake --build build\native-core-py314 --config Release`, then verified the runtime imports `cura/Native/_cura_native_core.cp314-win_amd64.pyd` and exposes the new Makerbot/UFP plugin-entry helpers.
  - Ran `python scripts/run_pytest_from_conan.py tests/TestNativeBoundaryContracts.py tests/TestCuraNativeCoreImplementation.py tests/TestPluginCompatibilityMatrix.py -k "makerbot or ufp or plugin_entry" -q`.
  - Result: `5 passed`.
  - Ran `python scripts/run_pytest_from_conan.py tests/TestNativeBoundaryContracts.py tests/TestCuraNativeCoreImplementation.py tests/TestPluginCompatibilityMatrix.py -q`.
  - Result: `256 passed`.
- Final review status: no required findings remain for this batch.

## 2026-05-04 Review 35

- Scope reviewed: bundled plugin entry reduction for `plugins/MachineSettingsAction/__init__.py`, `plugins/ModelChecker/__init__.py`, and `plugins/SliceInfoPlugin/__init__.py`, plus the new native register-helper coverage.
- Required findings: none.
- Validation:
  - Rebuilt both native-core targets with `cmake --build build\native-core --config Release` and `cmake --build build\native-core-py314 --config Release`, then verified the runtime imports `cura/Native/_cura_native_core.cp314-win_amd64.pyd` and exposes the new MachineSettingsAction/ModelChecker/SliceInfoPlugin registration helpers.
  - Ran `python scripts/run_pytest_from_conan.py tests/TestNativeBoundaryContracts.py tests/TestCuraNativeCoreImplementation.py tests/TestPluginCompatibilityMatrix.py -k "machine_settings_action or model_checker or slice_info or plugin_entry" -q`.
  - Result: `5 passed`.
  - Ran `python scripts/run_pytest_from_conan.py tests/TestNativeBoundaryContracts.py tests/TestCuraNativeCoreImplementation.py tests/TestPluginCompatibilityMatrix.py -q`.
  - Result: `259 passed`.
- Final review status: no required findings remain for this batch.

## 2026-05-04 Review 36

- Scope reviewed: bundled plugin entry reduction for `plugins/FirmwareUpdater/__init__.py`, `plugins/UltimakerMachineActions/__init__.py`, and `plugins/LegacyProfileReader/__init__.py`, plus the new native metadata/register helper coverage.
- Required findings: none.
- Validation:
  - Rebuilt both native-core targets with `cmake --build build\native-core --config Release` and `cmake --build build\native-core-py314 --config Release`, then verified the runtime imports `cura/Native/_cura_native_core.cp314-win_amd64.pyd` and exposes the new FirmwareUpdater/UltimakerMachineActions/LegacyProfileReader plugin-entry helpers.
  - Ran `python scripts/run_pytest_from_conan.py tests/TestNativeBoundaryContracts.py tests/TestCuraNativeCoreImplementation.py tests/TestPluginCompatibilityMatrix.py -k "firmware_updater or ultimaker_machine_actions or legacy_profile_reader or plugin_entry" -q`.
  - Result: `5 passed`.
  - Ran `python scripts/run_pytest_from_conan.py tests/TestNativeBoundaryContracts.py tests/TestCuraNativeCoreImplementation.py tests/TestPluginCompatibilityMatrix.py -q`.
  - Result: `262 passed`.
- Final review status: no required findings remain for this batch.

## 2026-05-04 Review 37

- Scope reviewed: bundled plugin entry reduction for `plugins/PerObjectSettingsTool/__init__.py`, `plugins/PaintTool/__init__.py`, and `plugins/SupportEraser/__init__.py`, plus the new native metadata/register helper coverage.
- Required findings: none.
- Validation:
  - Rebuilt both native-core targets with `cmake --build build\native-core --config Release` and `cmake --build build\native-core-py314 --config Release`, then verified the runtime imports `cura/Native/_cura_native_core.cp314-win_amd64.pyd` and exposes the new PerObjectSettingsTool/PaintTool/SupportEraser plugin-entry helpers.
  - Ran `python scripts/run_pytest_from_conan.py tests/TestNativeBoundaryContracts.py tests/TestCuraNativeCoreImplementation.py tests/TestPluginCompatibilityMatrix.py -k "per_object_settings or paint_tool or support_eraser or plugin_entry" -q`.
  - Result: `15 passed`.
  - Ran `python scripts/run_pytest_from_conan.py tests/TestNativeBoundaryContracts.py tests/TestCuraNativeCoreImplementation.py tests/TestPluginCompatibilityMatrix.py -q`.
  - Result: `265 passed`.
- Final review status: no required findings remain for this batch.

## 2026-05-04 Review 38

- Scope reviewed: bundled plugin entry reduction for `plugins/TrimeshReader/__init__.py`, `plugins/GCodeProfileReader/__init__.py`, and `plugins/3MFReader/__init__.py`, plus the new native metadata/register helper coverage.
- Required findings: none.
- Validation:
  - Rebuilt both native-core targets with `cmake --build build\native-core --config Release` and `cmake --build build\native-core-py314 --config Release`, then verified the runtime imports `cura/Native/_cura_native_core.cp314-win_amd64.pyd` and exposes the new TrimeshReader/GCodeProfileReader/3MFReader plugin-entry helpers.
  - Ran `python scripts/run_pytest_from_conan.py tests/TestNativeBoundaryContracts.py tests/TestCuraNativeCoreImplementation.py tests/TestPluginCompatibilityMatrix.py -k "trimesh_reader or gcode_profile_reader or 3mf_reader or plugin_entry" -q`.
  - Result: `5 passed`.
  - Ran `python scripts/run_pytest_from_conan.py tests/TestNativeBoundaryContracts.py tests/TestCuraNativeCoreImplementation.py tests/TestPluginCompatibilityMatrix.py -q`.
  - Result: `268 passed`.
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

## 2026-05-04 Review 26

- Scope reviewed: profiled shell reduction for `cura/UI/ObjectsModel.py`, profiled shell reduction for `cura/Scene/ConvexHullDecorator.py`, and slice-time-stats helper reduction for `plugins/CuraEngineBackend/CuraEngineBackend.py`.
- Required finding 1:
  - File: `tools/native_core/cura_native_core/cura_native_core_methods.inc`
  - Issue: after rebuilding `_cura_native_core`, the runtime module still did not expose `objects_model_profiled_update`, `convex_hull_decorator_profiled_compute_2d`, or the new backend slice-time-stats helpers. Tracing the import showed the tests were loading `cura/Native/_cura_native_core.cp314-win_amd64.pyd` while the rebuild had only refreshed the `cp312` artifact, so the new Python wrappers failed immediately with `AttributeError` in the first focused regression pass.
  - Validation failure: `python scripts/run_pytest_from_conan.py tests/TestNativeBoundaryContracts.py tests/TestCuraNativeCoreImplementation.py tests/TestObjectsModel.py tests/TestConvexHullDecorator.py -k "slice_time or profiled_update or compute_2d or objects_model or convex_hull" -q` failed with 7 errors on the missing native attributes.
- Resolution:
  - Reconfigured and rebuilt the matching Python 3.14 native-core tree with `cmake -S tools\native_core -B build\native-core-py314 -DPython3_EXECUTABLE=C:\Users\jat\AppData\Local\Programs\Python\Python314\python.exe -Dpybind11_DIR=C:\temp\UlitMaker-Cura\build\generators\cura_venv\Lib\site-packages\pybind11\share\cmake\pybind11` and `cmake --build build\native-core-py314 --config Release`, which refreshed `cura/Native/_cura_native_core.cp314-win_amd64.pyd` with the new entrypoints.
- Validation after fix:
  - Verified the loaded module path and symbols with `python -c` and confirmed the runtime imports `cura/Native/_cura_native_core.cp314-win_amd64.pyd` and exposes all four new helpers.
  - Ran `python scripts/run_pytest_from_conan.py tests/TestNativeBoundaryContracts.py tests/TestCuraNativeCoreImplementation.py tests/TestObjectsModel.py tests/TestConvexHullDecorator.py -k "slice_time or profiled_update or compute_2d or objects_model or convex_hull" -q`.
  - Result: `25 passed`.
  - Ran `python scripts/run_pytest_from_conan.py tests/TestNativeBoundaryContracts.py tests/TestCuraNativeCoreImplementation.py tests/TestObjectsModel.py tests/TestConvexHullDecorator.py -q`.
  - Result: `280 passed`.
  - Ran `python scripts/run_pytest_from_conan.py tests/TestConvexHullNativeCore.py tests/TestNativeBoundaryContracts.py tests/TestCuraNativeCoreImplementation.py tests/TestObjectsModel.py tests/TestConvexHullDecorator.py -q`.
  - Result: `285 passed`.
- Final review status: no required findings remain for this batch.

## 2026-05-04 Review 27

- Scope reviewed: cache-reset shell reduction for `cura/Scene/ConvexHullDecorator.py`, cancel-flow shell reduction for `plugins/CuraEngineBackend/StartSliceJob.py`, and manual-device capability reduction for `plugins/UM3NetworkPrinting/src/UM3OutputDevicePlugin.py`.
- Required finding 1:
  - File: `tests/TestCuraNativeCoreImplementation.py`
  - Issue: `test_native_start_slice_job_helpers_manage_wrapper_state()` still asserted the pre-port mock signature for the base `Job.cancel()` call. The native helper now invokes `Job.cancel(job)`, so the focused review pass failed on the test harness instead of validating the new wrapper contract.
  - Validation failure: `python scripts/run_pytest_from_conan.py tests/TestNativeBoundaryContracts.py tests/TestCuraNativeCoreImplementation.py tests/TestConvexHullDecorator.py tests/TestDeferredLoading.py -k "start_slice_job or convex_hull or um3_output_device_plugin or manual_device or cache_reset" -q` failed with `AssertionError: Expected: cancel() Actual: cancel(<StartSliceJob ...>)`.
- Resolution:
  - Updated `test_native_start_slice_job_helpers_manage_wrapper_state()` to assert `Job.cancel(job)`, which matches the new native wrapper contract and the real base-call signature.
- Validation after fix:
  - Rebuilt both native-core targets with `cmake --build build\native-core --config Release` and `cmake --build build\native-core-py314 --config Release`, then verified the runtime imports `cura/Native/_cura_native_core.cp314-win_amd64.pyd`.
  - Ran `python scripts/run_pytest_from_conan.py tests/TestNativeBoundaryContracts.py tests/TestCuraNativeCoreImplementation.py tests/TestConvexHullDecorator.py tests/TestDeferredLoading.py -k "start_slice_job or convex_hull or um3_output_device_plugin or manual_device or cache_reset" -q`.
  - Result: `35 passed`.
  - Ran `python scripts/run_pytest_from_conan.py tests/TestNativeBoundaryContracts.py tests/TestCuraNativeCoreImplementation.py tests/TestConvexHullDecorator.py tests/TestDeferredLoading.py -q`.
  - Result: `266 passed`.
  - Ran `python scripts/run_pytest_from_conan.py tests/TestConvexHullNativeCore.py tests/TestNativeBoundaryContracts.py tests/TestCuraNativeCoreImplementation.py tests/TestConvexHullDecorator.py tests/TestDeferredLoading.py -q`.
  - Result: `271 passed`.
- Final review status: no required findings remain for this batch.

## 2026-05-04 Review 28

- Scope reviewed: bundled plugin entry reduction for `plugins/CuraEngineBackend/__init__.py`, `plugins/UM3NetworkPrinting/__init__.py`, and `plugins/USBPrinting/__init__.py`, plus the new native plugin-entry helper coverage.
- Required finding 1:
  - File: `tests/TestNativeBoundaryContracts.py`
  - Issue: `test_bundled_plugin_entry_modules_route_metadata_and_registration_through_native_helpers()` patched `plugin_entry_empty_metadata` three different ways through three different plugin modules, but all of those modules share the same imported `_cura_native_core` module object. The last patch won, so the first metadata assertion failed on the review slice.
  - Validation failure: `python scripts/run_pytest_from_conan.py tests/TestNativeBoundaryContracts.py tests/TestCuraNativeCoreImplementation.py tests/TestPluginCompatibilityMatrix.py -k "plugin_entry or plugin_registration or um3_network_plugin_registration or native_plugin_api" -q` failed with `AssertionError: assert {'usb': 'meta'} == {'backend': 'meta'}`.
- Required finding 2:
  - File: `tests/TestCuraNativeCoreImplementation.py`
  - Issue: the new plugin-entry implementation test was inserted before the tail assertions of `test_native_plugin_api_event_bridge_and_wrapper_handles_are_real_surfaces()`, leaving those existing assertions in the wrong test body. The focused review slice then failed with `NameError` because `event` and `wrapper` were no longer defined in the new test.
  - Validation failure: the same focused command failed with `NameError: name 'event' is not defined`.
- Resolution:
  - Collapsed the shared metadata patch in `tests/TestNativeBoundaryContracts.py` to one helper mock with `call_count == 3`, which matches the single imported `_cura_native_core` module object used by all three plugin entry modules.
  - Moved the `event` and `wrapper` assertions back into `test_native_plugin_api_event_bridge_and_wrapper_handles_are_real_surfaces()` so the new plugin-entry implementation test validates only the new registration helpers.
- Validation after fix:
  - Rebuilt both native-core targets with `cmake --build build\native-core --config Release` and `cmake --build build\native-core-py314 --config Release`, then verified the runtime imports `cura/Native/_cura_native_core.cp314-win_amd64.pyd` and exposes the four new plugin-entry helpers.
  - Ran `python scripts/run_pytest_from_conan.py tests/TestNativeBoundaryContracts.py tests/TestCuraNativeCoreImplementation.py tests/TestPluginCompatibilityMatrix.py -k "plugin_entry or plugin_registration or um3_network_plugin_registration or native_plugin_api" -q`.
  - Result: `5 passed`.
  - Ran `python scripts/run_pytest_from_conan.py tests/TestNativeBoundaryContracts.py tests/TestCuraNativeCoreImplementation.py tests/TestPluginCompatibilityMatrix.py -q`.
  - Result: `242 passed`.
  - Ran `python scripts/run_pytest_from_conan.py tests/TestNativeBoundaryContracts.py tests/TestCuraNativeCoreImplementation.py tests/TestPluginCompatibilityMatrix.py tests/TestDeferredLoading.py -q`.
  - Result: `247 passed`.
- Final review status: no required findings remain for this batch.

## 2026-05-04 Review 29

- Scope reviewed: bundled plugin entry reduction for `plugins/PrepareStage/__init__.py`, `plugins/SolidView/__init__.py`, and `plugins/PostProcessingPlugin/__init__.py`, plus the new native metadata/register helper coverage.
- Required findings: none.
- Validation:
  - Rebuilt both native-core targets with `cmake --build build\native-core --config Release` and `cmake --build build\native-core-py314 --config Release`, then verified the runtime imports `cura/Native/_cura_native_core.cp314-win_amd64.pyd` and exposes the new stage/view/post-processing plugin-entry helpers.
  - Ran `python scripts/run_pytest_from_conan.py tests/TestNativeBoundaryContracts.py tests/TestCuraNativeCoreImplementation.py tests/TestPluginCompatibilityMatrix.py -k "prepare_stage or solid_view or post_processing or plugin_entry" -q`.
  - Result: `5 passed`.
  - Ran `python scripts/run_pytest_from_conan.py tests/TestNativeBoundaryContracts.py tests/TestCuraNativeCoreImplementation.py tests/TestPluginCompatibilityMatrix.py -q`.
  - Result: `244 passed`.
- Final review status: no required findings remain for this batch.

## 2026-05-04 Review 30

- Scope reviewed: bundled plugin entry reduction for `plugins/CuraProfileReader/__init__.py`, `plugins/CuraProfileWriter/__init__.py`, and `plugins/GCodeWriter/__init__.py`, plus the new native metadata/register helper coverage.
- Required findings: none.
- Validation:
  - Rebuilt both native-core targets with `cmake --build build\native-core --config Release` and `cmake --build build\native-core-py314 --config Release`, then verified the runtime imports `cura/Native/_cura_native_core.cp314-win_amd64.pyd` and exposes the new profile-reader/profile-writer/GCodeWriter plugin-entry helpers.
  - Ran `python scripts/run_pytest_from_conan.py tests/TestNativeBoundaryContracts.py tests/TestCuraNativeCoreImplementation.py tests/TestPluginCompatibilityMatrix.py -k "profile_reader or profile_writer or gcode_writer or plugin_entry" -q`.
  - Result: `4 passed`.
  - Ran `python scripts/run_pytest_from_conan.py tests/TestNativeBoundaryContracts.py tests/TestCuraNativeCoreImplementation.py tests/TestPluginCompatibilityMatrix.py -q`.
  - Result: `246 passed`.
- Final review status: no required findings remain for this batch.

## 2026-05-04 Review 31

- Scope reviewed: bundled plugin entry reduction for `plugins/PreviewStage/__init__.py`, `plugins/MonitorStage/__init__.py`, and `plugins/XRayView/__init__.py`, plus the new native metadata/register helper coverage.
- Required findings: none.
- Validation:
  - Rebuilt both native-core targets with `cmake --build build\native-core --config Release` and `cmake --build build\native-core-py314 --config Release`, then verified the runtime imports `cura/Native/_cura_native_core.cp314-win_amd64.pyd` and exposes the new PreviewStage/MonitorStage/XRayView plugin-entry helpers.
  - Ran `python scripts/run_pytest_from_conan.py tests/TestNativeBoundaryContracts.py tests/TestCuraNativeCoreImplementation.py tests/TestPluginCompatibilityMatrix.py -k "preview_stage or monitor_stage or xray_view or plugin_entry" -q`.
  - Result: `2 passed`.
  - Ran `python scripts/run_pytest_from_conan.py tests/TestNativeBoundaryContracts.py tests/TestCuraNativeCoreImplementation.py tests/TestPluginCompatibilityMatrix.py -q`.
  - Result: `248 passed`.
- Final review status: no required findings remain for this batch.

## 2026-05-04 Review 33

- Scope reviewed: bundled plugin entry reduction for `plugins/GCodeReader/__init__.py`, `plugins/GCodeGzReader/__init__.py`, and `plugins/GCodeGzWriter/__init__.py`, plus the new native metadata/register helper coverage.
- Required finding 1:
  - File: `plugins/GCodeReader/__init__.py`
  - Issue: the new entry-shim tests imported `plugins.GCodeReader`, which still eagerly imported `plugins.GCodeReader.GCodeReader` at module import time. That cascaded into `FlavorParser` construction and immediately crashed during test collection because `CuraApplication.getInstance()` was still `None`.
  - Validation failure: `python scripts/run_pytest_from_conan.py tests/TestNativeBoundaryContracts.py tests/TestCuraNativeCoreImplementation.py tests/TestPluginCompatibilityMatrix.py -k "gcode_reader or gcode_gz_reader or gcode_gz_writer or plugin_entry" -q` failed during collection with `AttributeError: 'NoneType' object has no attribute 'hideMessageSignal'`.
- Required finding 2:
  - File: `tests/TestCuraNativeCoreImplementation.py`
  - Issue: after removing the eager plugin-module import, the implementation test still patched `plugins.GCodeReader.GCodeReader.GCodeReader` directly. Resolving that patch imported the heavy reader submodule again and reproduced the same startup-only crash path inside the test harness.
  - Validation failure: the next focused rerun failed in `test_native_gcode_reader_and_gzip_entry_helpers_match_python_contracts` while resolving the patch target, again with `AttributeError: 'NoneType' object has no attribute 'hideMessageSignal'`.
- Resolution:
  - Removed the eager `GCodeReader` submodule import from `plugins/GCodeReader/__init__.py` so the public plugin entry shim can be imported safely during test collection and startup-only metadata checks.
  - Reworked `test_native_gcode_reader_and_gzip_entry_helpers_match_python_contracts()` to inject fake reader/writer modules through `patch.dict(sys.modules, ...)` instead of patching the heavy submodule path directly, which preserves the public contract coverage without re-importing the startup-only implementation module.
- Validation after fix:
  - Rebuilt both native-core targets with `cmake --build build\native-core --config Release` and `cmake --build build\native-core-py314 --config Release`, then verified the runtime imports `cura/Native/_cura_native_core.cp314-win_amd64.pyd` and exposes the new GCodeReader/GCodeGzReader/GCodeGzWriter plugin-entry helpers.
  - Ran `python scripts/run_pytest_from_conan.py tests/TestNativeBoundaryContracts.py tests/TestCuraNativeCoreImplementation.py tests/TestPluginCompatibilityMatrix.py -k "gcode_reader or gcode_gz_reader or gcode_gz_writer or plugin_entry" -q`.
  - Result: `5 passed`.
  - Ran `python scripts/run_pytest_from_conan.py tests/TestNativeBoundaryContracts.py tests/TestCuraNativeCoreImplementation.py tests/TestPluginCompatibilityMatrix.py -q`.
  - Result: `253 passed`.
- Final review status: no required findings remain for this batch.

## 2026-05-05 Review 39

- Scope reviewed: bundled plugin entry reduction for `plugins/CuraDrive/__init__.py`, `plugins/FirmwareUpdateChecker/__init__.py`, and `plugins/SentryLogger/__init__.py`, plus the new native register-helper coverage.
- Required finding 1:
  - File: `tools/native_core/cura_native_core/cura_native_core_methods.inc`
  - Issue: the first validation pass rebuilt only the `cp314` runtime artifact successfully while the focused Conan test run was still importing `cura/Native/_cura_native_core.cp312-win_amd64.pyd`. That left the new entry helpers unavailable in the actual test runtime, so the first focused review run failed with `AttributeError` on `plugin_entry_register_cura_drive`, `plugin_entry_register_firmware_update_checker`, and `plugin_entry_register_sentry_logger`.
  - Resolution: retried the matching `build\native-core` build after the transient file lock cleared, which refreshed `cura/Native/_cura_native_core.cp312-win_amd64.pyd` with the new helper exports before rerunning the focused and full plugin-entry regressions.
- Validation after fix:
  - Rebuilt both native-core targets with `cmake --build build\native-core --config Release` and `cmake --build build\native-core-py314 --config Release`.
  - Ran `python scripts/run_pytest_from_conan.py tests/TestNativeBoundaryContracts.py tests/TestCuraNativeCoreImplementation.py tests/TestPluginCompatibilityMatrix.py -k "cura_drive or firmware_update_checker or sentry_logger or extension_and_logger_entry_modules" -q`.
  - Result: `3 passed`.
  - Ran `python scripts/run_pytest_from_conan.py tests/TestNativeBoundaryContracts.py tests/TestCuraNativeCoreImplementation.py tests/TestPluginCompatibilityMatrix.py -q`.
  - Result: `271 passed`.
- Final review status: no required findings remain for this batch.

## 2026-05-05 Review 40

- Scope reviewed: bundled plugin entry reduction for `plugins/Marketplace/__init__.py`, `plugins/RemovableDriveOutputDevice/__init__.py`, and `plugins/3DConnexion/__init__.py`, plus the new native metadata/register helper coverage.
- Required finding 1:
  - File: `tests/TestPluginCompatibilityMatrix.py`
  - Issue: `test_marketplace_cloud_registration_keeps_extension_list()` still patched `plugins.Marketplace.SyncOrchestrator` and `plugins.Marketplace.Marketplace` directly, but the port removed those eager imports from the Python shim. The review slice therefore failed on the test harness instead of validating the new native entry boundary.
  - Resolution: rewired the Marketplace compatibility test to patch `_cura_native_core.plugin_entry_register_marketplace`, which matches the new public shim contract.
- Required finding 2:
  - File: `plan/CODE_REVIEW_FINDINGS.md`
  - Issue: the first focused validation command for this batch was launched in parallel with the native rebuilds, so pytest could race against a stale `_cura_native_core` artifact and report missing helper attributes before the build finished.
  - Resolution: reran the review loop in the correct order: rebuild first, then execute the focused and broad regression commands against the refreshed runtime module.
- Validation after fix:
  - Rebuilt both native-core targets with `cmake --build build\native-core --config Release` and `cmake --build build\native-core-py314 --config Release`.
  - Ran `python scripts/run_pytest_from_conan.py tests/TestNativeBoundaryContracts.py tests/TestCuraNativeCoreImplementation.py tests/TestPluginCompatibilityMatrix.py -k "marketplace or removable_drive or 3dconnexion or marketplace_removable_drive_and_3dconnexion" -q`.
  - Result: `5 passed`.
  - Ran `python scripts/run_pytest_from_conan.py tests/TestNativeBoundaryContracts.py tests/TestCuraNativeCoreImplementation.py tests/TestPluginCompatibilityMatrix.py -q`.
  - Result: `274 passed`.
- Final review status: no required findings remain for this batch.

## 2026-05-05 Review 41

- Scope reviewed: bundled plugin entry reduction for `plugins/DigitalLibrary/__init__.py`, `plugins/SimulationView/__init__.py`, and `plugins/3MFWriter/__init__.py`, plus the new native metadata/register helper coverage.
- Required finding 1:
  - File: `tools/native_core/cura_native_core/cura_native_core_network_devices.inc`
  - Issue: the first `plugin_entry_register_3mf_writer()` implementation built the `qmlRegisterType(...)` argument tuple with the wrong `Py_BuildValue` format string, so the QML registration call would have received malformed arguments at runtime.
  - Resolution: corrected the tuple builder to pass the five expected arguments as `(SettingsExportGroup, "ThreeMFWriter", 1, 0, "SettingsExportGroup")`.
- Required finding 2:
  - File: `plan/CODE_REVIEW_FINDINGS.md`
  - Issue: the first focused validation pass for this batch was again launched in parallel with the native rebuild, which allowed pytest to observe a stale `_cura_native_core` artifact and report missing helper attributes before the build finished.
  - Resolution: verified the rebuilt runtime exports directly from `build\generators\cura_venv\Scripts\python.exe`, then reran the focused and full regressions only after the rebuild completed.
- Validation after fix:
  - Rebuilt both native-core targets with `cmake --build build\native-core --config Release` and `cmake --build build\native-core-py314 --config Release`.
  - Ran `python scripts/run_pytest_from_conan.py tests/TestNativeBoundaryContracts.py tests/TestCuraNativeCoreImplementation.py tests/TestPluginCompatibilityMatrix.py -k "digital_library or simulation_view or 3mf_writer or digital_library_simulation_view_and_3mf_writer" -q`.
  - Result: `3 passed`.
  - Ran `python scripts/run_pytest_from_conan.py tests/TestNativeBoundaryContracts.py tests/TestCuraNativeCoreImplementation.py tests/TestPluginCompatibilityMatrix.py -q`.
  - Result: `277 passed`.
- Final review status: no required findings remain for this batch.

## 2026-05-05 Review 42

- Scope reviewed: bundled plugin entry reduction for `plugins/VersionUpgrade/VersionUpgrade21to22/__init__.py`, plus the new native metadata/register helper coverage.
- Required finding 1:
  - File: `plan/CODE_REVIEW_FINDINGS.md`
  - Issue: the first focused validation command for this final task was again launched before confirming the refreshed native runtime was the one pytest would import, which let the review slice report missing version-upgrade helpers even though the rebuilt `cp312` module already exported them.
  - Resolution: verified the helper exports directly from `build\generators\cura_venv\Scripts\python.exe`, then reran the focused and full regressions sequentially against the refreshed module.
- Validation after fix:
  - Rebuilt both native-core targets with `cmake --build build\native-core --config Release` and `cmake --build build\native-core-py314 --config Release`.
  - Ran `python scripts/run_pytest_from_conan.py tests/TestNativeBoundaryContracts.py tests/TestCuraNativeCoreImplementation.py tests/TestPluginCompatibilityMatrix.py -k "version_upgrade_21_to_22" -q`.
  - Result: `3 passed`.
  - Ran `python scripts/run_pytest_from_conan.py tests/TestNativeBoundaryContracts.py tests/TestCuraNativeCoreImplementation.py tests/TestPluginCompatibilityMatrix.py -q`.
  - Result: `280 passed`.
- Final review status: no required findings remain for this batch.

## 2026-05-05 Review 43

- Scope reviewed: Phase 5 native plugin API contract tightening for `cura/PluginCompatibility.py`, `_cura_native_core.plugin_api_descriptor()`, Marketplace-only bridge/wrapper policy enforcement, and the checklist/test evidence updates for the three newly completed plugin-API tasks.
- Required finding 1:
  - File: `tests/TestPluginCompatibilityMatrix.py`
  - Issue: the first pass over-focused the policy matrix on Marketplace-only translation and deleted the broader bundled-plugin metadata/register coverage that earlier completed checklist rows still cite as evidence. That would have left multiple already-checked plugin-family tasks with stale or missing proof even though their implementation tests still existed elsewhere.
  - Resolution: restored the broader plugin-family metadata/register compatibility assertions in `tests/TestPluginCompatibilityMatrix.py`, then layered the new Marketplace-only translation policy checks on top so the matrix still proves the historical plugin-family rows while also covering the new de-Python contract.
- Required finding 2:
  - File: `plan/checklists.md`
  - Issue: after tightening `_cura_native_core.bridge_event()` and `_cura_native_core.wrap_native_handle()` to Marketplace-only public translation surfaces, the existing checked checklist evidence still described those APIs as allowing Marketplace-or-third-party translation. That wording no longer matched the shipped contract.
  - Resolution: updated the checked evidence lines so they describe the Marketplace-only bridge/wrapper contract and the revised Marketplace-only translation proof in `tests/TestPluginCompatibilityMatrix.py`.
- Validation after fix:
  - Rebuilt both native-core targets with `cmake --build build\native-core --config Release` and `cmake --build build\native-core-py314 --config Release`.
  - Verified the active Conan test runtime imports `cura/Native/_cura_native_core.cp312-win_amd64.pyd` and that `plugin_api_descriptor()` reports the new Marketplace-only translation policy.
  - Ran `python scripts/run_pytest_from_conan.py tests/TestNativePluginAPI.py tests/TestPluginCompatibilityMatrix.py tests/TestNativeBoundaryContracts.py tests/TestCuraNativeCoreImplementation.py -q`.
  - Result: `280 passed`.
- Final review status: no required findings remain for this batch.

## 2026-05-05 Review 44

- Scope reviewed: bundled version-upgrade entry reduction for `plugins/VersionUpgrade/VersionUpgrade22to24/__init__.py`, `plugins/VersionUpgrade/VersionUpgrade25to26/__init__.py`, and `plugins/VersionUpgrade/VersionUpgrade26to27/__init__.py`, plus the new native metadata/register helper coverage.
- Initial static review findings: none before rebuild/validation.
- Required findings: none.
- Validation:
  - Rebuilt both native-core targets with `cmake --build build\native-core --config Release` and `cmake --build build\native-core-py314 --config Release`.
  - Verified the active Conan test runtime imports `cura/Native/_cura_native_core.cp312-win_amd64.pyd` and exposes the new `22to24`, `25to26`, and `26to27` version-upgrade helper exports.
  - Ran `python scripts/run_pytest_from_conan.py tests/TestNativeBoundaryContracts.py tests/TestCuraNativeCoreImplementation.py -k "version_upgrade_21_to_22 or version_upgrade_22_to_27" -q`.
  - Result: `4 passed`.
  - Ran `python scripts/run_pytest_from_conan.py tests/TestNativeBoundaryContracts.py tests/TestCuraNativeCoreImplementation.py -q`.
  - Result: `262 passed`.
- Final review status: no required findings remain for this batch.

## 2026-05-05 Review 45

- Scope reviewed: bundled version-upgrade entry reduction for `plugins/VersionUpgrade/VersionUpgrade27to30/__init__.py`, `plugins/VersionUpgrade/VersionUpgrade30to31/__init__.py`, and `plugins/VersionUpgrade/VersionUpgrade32to33/__init__.py`, plus the new native metadata/register helper coverage.
- Initial static review findings: none before rebuild/validation.
- Required findings: none.
- Validation:
  - Rebuilt both native-core targets with `cmake --build build\native-core --config Release` and `cmake --build build\native-core-py314 --config Release`.
  - Verified the active Conan test runtime imports `cura/Native/_cura_native_core.cp312-win_amd64.pyd` and exposes the new `27to30`, `30to31`, and `32to33` version-upgrade helper exports.
  - Ran `python scripts/run_pytest_from_conan.py tests/TestNativeBoundaryContracts.py tests/TestCuraNativeCoreImplementation.py -k "version_upgrade_27_to_33" -q`.
  - Result: `2 passed`.
  - Ran `python scripts/run_pytest_from_conan.py tests/TestNativeBoundaryContracts.py tests/TestCuraNativeCoreImplementation.py -q`.
  - Result: `264 passed`.
- Final review status: no required findings remain for this batch.

## 2026-05-05 Review 46

- Scope reviewed: bundled version-upgrade entry reduction for `plugins/VersionUpgrade/VersionUpgrade33to34/__init__.py`, `plugins/VersionUpgrade/VersionUpgrade34to35/__init__.py`, and `plugins/VersionUpgrade/VersionUpgrade35to40/__init__.py`, plus the new native metadata/register helper coverage.
- Initial static review findings: none before rebuild/validation.
- Required findings: none.
- Validation:
  - Rebuilt both native-core targets with `cmake --build build\native-core --config Release` and `cmake --build build\native-core-py314 --config Release`.
  - Verified the active Conan test runtime imports `cura/Native/_cura_native_core.cp312-win_amd64.pyd` and exposes the new `33to34`, `34to35`, and `35to40` version-upgrade helper exports.
  - Ran `python scripts/run_pytest_from_conan.py tests/TestNativeBoundaryContracts.py tests/TestCuraNativeCoreImplementation.py -k "version_upgrade_33_to_40" -q`.
  - Result: `2 passed`.
  - Ran `python scripts/run_pytest_from_conan.py tests/TestNativeBoundaryContracts.py tests/TestCuraNativeCoreImplementation.py -q`.
  - Result: `266 passed`.
- Final review status: no required findings remain for this batch.

## 2026-05-05 Review 47

- Scope reviewed: bundled version-upgrade entry reduction for `plugins/VersionUpgrade/VersionUpgrade40to41/__init__.py`, `plugins/VersionUpgrade/VersionUpgrade41to42/__init__.py`, and `plugins/VersionUpgrade/VersionUpgrade42to43/__init__.py`, plus the new native metadata/register helper coverage.
- Initial static review findings: none before rebuild/validation.
- Required findings: none.
- Validation:
  - Rebuilt both native-core targets with `cmake --build build\native-core --config Release` and `cmake --build build\native-core-py314 --config Release`.
  - Verified the active Conan test runtime imports `cura/Native/_cura_native_core.cp312-win_amd64.pyd` and exposes the new `40to41`, `41to42`, and `42to43` version-upgrade helper exports.
  - Ran `python scripts/run_pytest_from_conan.py tests/TestNativeBoundaryContracts.py tests/TestCuraNativeCoreImplementation.py -k "version_upgrade_40_to_43" -q`.
  - Result: `2 passed`.
  - Ran `python scripts/run_pytest_from_conan.py tests/TestNativeBoundaryContracts.py tests/TestCuraNativeCoreImplementation.py -q`.
  - Result: `268 passed`.
- Final review status: no required findings remain for this batch.

## 2026-05-05 Review 48

- Scope reviewed: bundled version-upgrade entry reduction for `plugins/VersionUpgrade/VersionUpgrade43to44/__init__.py`, `plugins/VersionUpgrade/VersionUpgrade44to45/__init__.py`, and `plugins/VersionUpgrade/VersionUpgrade45to46/__init__.py`, plus the new native metadata/register helper coverage.
- Initial static review findings: none before rebuild/validation.

## 2026-05-05 Review 49

- Scope reviewed: bundled version-upgrade entry reduction for `plugins/VersionUpgrade/VersionUpgrade460to462/__init__.py`, `plugins/VersionUpgrade/VersionUpgrade462to47/__init__.py`, and `plugins/VersionUpgrade/VersionUpgrade47to48/__init__.py`, plus the new native metadata/register helper coverage.
- Initial static review findings: none before rebuild/validation.
- Required findings: none.
- Validation:
  - Rebuilt both native-core targets with `cmake --build build\native-core --config Release` and `cmake --build build\native-core-py314 --config Release`.
  - Verified the active Conan test runtime imports `cura/Native/_cura_native_core.cp312-win_amd64.pyd` and exposes the new `460to462`, `462to47`, and `47to48` version-upgrade helper exports.
  - Ran `python scripts/run_pytest_from_conan.py tests/TestNativeBoundaryContracts.py tests/TestCuraNativeCoreImplementation.py -k "version_upgrade_460_to_48" -q`.
  - Result: `2 passed`.
  - Ran `python scripts/run_pytest_from_conan.py tests/TestNativeBoundaryContracts.py tests/TestCuraNativeCoreImplementation.py -q`.
  - Result: `272 passed`.
- Final review status: no required findings remain for this batch.
- Required findings: none.
- Validation:
  - Rebuilt both native-core targets with `cmake --build build\native-core --config Release` and `cmake --build build\native-core-py314 --config Release`.
  - Verified the active Conan test runtime imports `cura/Native/_cura_native_core.cp312-win_amd64.pyd` and exposes the new `43to44`, `44to45`, and `45to46` version-upgrade helper exports.
  - Ran `python scripts/run_pytest_from_conan.py tests/TestNativeBoundaryContracts.py tests/TestCuraNativeCoreImplementation.py -k "version_upgrade_43_to_46" -q`.
  - Result: `2 passed`.
  - Ran `python scripts/run_pytest_from_conan.py tests/TestNativeBoundaryContracts.py tests/TestCuraNativeCoreImplementation.py -q`.
  - Result: `270 passed`.
- Final review status: no required findings remain for this batch.

## 2026-05-05 Review 50

- Scope reviewed: Marketplace-only native plugin API helper enforcement for `_cura_native_core.bridge_event()` and `_cura_native_core.wrap_native_handle()`, plus the plugin-API checklist evidence.
- Required finding 1:
  - File: `tools/native_core/cura_native_core/cura_native_core_data_utils.inc`
  - Issue: the renamed Marketplace helper predicates still accepted `third_party.*` event names and `third_party_*` wrapper kinds, so the shipped native helper surface did not actually enforce the Marketplace-only contract recorded in `NATIVE_PLUGIN_API` and `_cura_native_core.plugin_api_descriptor()`.
  - Resolution: restricted the helper predicates to Marketplace prefixes only, updated the native error text, and rewrote the runtime tests to reject third-party helper calls while preserving the separate legacy-plugin classification metadata.
- Validation after fix:
  - Rebuilt both native-core targets with `cmake --build build\native-core --config Release` and `cmake --build build\native-core-py314 --config Release`.
  - Verified the active Conan test runtime imports `cura/Native/_cura_native_core.cp312-win_amd64.pyd`.
  - Ran `python scripts/run_pytest_from_conan.py tests/TestNativePluginAPI.py tests/TestPluginCompatibilityMatrix.py tests/TestNativeBoundaryContracts.py tests/TestCuraNativeCoreImplementation.py -q`.
  - Result: `292 passed`.
- Final review status: no required findings remain for this batch.

## 2026-05-05 Review 51

- Scope reviewed: bundled version-upgrade entry reduction for `plugins/VersionUpgrade/VersionUpgrade48to49/__init__.py`, `plugins/VersionUpgrade/VersionUpgrade49to410/__init__.py`, and `plugins/VersionUpgrade/VersionUpgrade411to412/__init__.py`, plus the new native metadata/register helper coverage.
- Initial static review findings: none before rebuild/validation.
- Required findings: none.
- Validation:
  - Rebuilt both native-core targets with `cmake --build build\native-core --config Release` and `cmake --build build\native-core-py314 --config Release`.
  - Verified the active Conan test runtime imports `cura/Native/_cura_native_core.cp312-win_amd64.pyd` and exposes the new `48to49`, `49to410`, and `411to412` version-upgrade helper exports.
  - Ran `python scripts/run_pytest_from_conan.py tests/TestNativeBoundaryContracts.py tests/TestCuraNativeCoreImplementation.py -k "version_upgrade_48_to_412" -q`.
  - Result: `2 passed`.
  - Ran `python scripts/run_pytest_from_conan.py tests/TestNativeBoundaryContracts.py tests/TestCuraNativeCoreImplementation.py -q`.
  - Result: `276 passed`.
- Final review status: no required findings remain for this batch.

## 2026-05-05 Review 52

- Scope reviewed: bundled version-upgrade entry reduction for `plugins/VersionUpgrade/VersionUpgrade413to50/__init__.py`, `plugins/VersionUpgrade/VersionUpgrade52to53/__init__.py`, and `plugins/VersionUpgrade/VersionUpgrade53to54/__init__.py`, plus the new native metadata/register helper coverage.
- Initial static review findings: none before rebuild/validation.
- Required findings: none.
- Validation:
  - Rebuilt both native-core targets with `cmake --build build\native-core --config Release` and `cmake --build build\native-core-py314 --config Release`.
  - Ran `python scripts/run_pytest_from_conan.py tests/TestNativeBoundaryContracts.py tests/TestCuraNativeCoreImplementation.py -k "version_upgrade_413_to_54" -q`.
  - Result: `2 passed`.
  - Ran `python scripts/run_pytest_from_conan.py tests/TestNativeBoundaryContracts.py tests/TestCuraNativeCoreImplementation.py -q`.
  - Result: `278 passed`.
- Final review status: no required findings remain for this batch.

## 2026-05-05 Review 53

- Scope reviewed: bundled version-upgrade entry reduction for `plugins/VersionUpgrade/VersionUpgrade54to55/__init__.py`, `plugins/VersionUpgrade/VersionUpgrade56to57/__init__.py`, and `plugins/VersionUpgrade/VersionUpgrade58to59/__init__.py`, plus the new native metadata/register helper coverage.
- Initial static review findings: none before rebuild/validation.
- Required findings: none.
- Validation:
  - Rebuilt both native-core targets with `cmake --build build\native-core --config Release` and `cmake --build build\native-core-py314 --config Release`.
  - Ran `python scripts/run_pytest_from_conan.py tests/TestNativeBoundaryContracts.py tests/TestCuraNativeCoreImplementation.py -k "version_upgrade_54_to_59" -q`.
  - Result: `2 passed`.
  - Ran `python scripts/run_pytest_from_conan.py tests/TestNativeBoundaryContracts.py tests/TestCuraNativeCoreImplementation.py -q`.
  - Result: `280 passed`.
- Final review status: no required findings remain for this batch.

## 2026-05-05 Review 54

- Scope reviewed: bundled version-upgrade entry reduction for `plugins/VersionUpgrade/VersionUpgrade59to510/__init__.py`, `plugins/VersionUpgrade/VersionUpgrade511to512/__init__.py`, and `plugins/VersionUpgrade/VersionUpgrade512to513/__init__.py`, plus the new native metadata/register helper coverage.
- Initial static review findings: none before rebuild/validation.
- Required findings: none.
- Validation:
  - Rebuilt both native-core targets with `cmake --build build\native-core --config Release` and `cmake --build build\native-core-py314 --config Release`.
  - Ran `python scripts/run_pytest_from_conan.py tests/TestNativeBoundaryContracts.py tests/TestCuraNativeCoreImplementation.py -k "version_upgrade_59_to_513" -q`.
  - Result: `2 passed`.
  - Ran `python scripts/run_pytest_from_conan.py tests/TestNativeBoundaryContracts.py tests/TestCuraNativeCoreImplementation.py -q`.
  - Result: `282 passed`.
- Final review status: no required findings remain for this batch.
