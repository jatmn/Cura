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
