# Phase 3: C++ Hot Paths

Phase 3 adds small native helper libraries only for measured, isolated bottlenecks. Python APIs stay in place; plugins still see Python objects.

## Entry Criteria

- Phase 1 identifies the specific hot path.
- A Python oracle test exists for current behavior.
- Inputs and outputs are small enough to define a stable boundary.
- The helper can fail safely and fall back to Python during development.

## Candidate Helpers

- Mesh bounds and transformed extents.
- Mesh analysis used by load validation and build-volume checks.
- Projected convex hull extraction and hull cache preparation.
- Arrange/collision preprocessing for 2D polygons.
- Settings search/filter indexing for UI models.
- Preview layer data packing and render attribute assembly.
- Large JSON/profile/material parsing caches.
- CuraEngine slice payload packing: vertex transforms, index flattening, UV/texture transfer, and object grouping helpers.

## Integration Pattern

- Use existing C++/Python precedents in the tree: `pyArcus`, `pySavitar`, `pynest2d`, `pybind11`, CuraEngine dependencies, and the Arcus/protobuf protocol boundary.
- Keep Python wrapper functions as the public import surface.
- Return numpy-compatible buffers or explicit Python values with documented ownership.
- Release the GIL only for pure compute work that does not touch Qt or Python objects.
- Keep Qt signals, timers, decorators, and plugin callbacks in Python.

## Compatibility Requirements

- Preserve Python object identity where existing code or plugins observe it.
- Preserve numpy dtype, shape, mutability, and copy/view behavior where existing code relies on it.
- Preserve coordinate transforms, especially the Cura-to-CuraEngine Y/Z swap and Y negation in slice payloads.
- Preserve error behavior or document and test intentional differences.

## Tests

- Unit tests compare native helper output to current Python output.
- Golden mesh tests compare bounds, convex hull points, transformed vertices, and arranged positions.
- Preview tests compare vertex/index/attribute arrays for layer data.
- Slice payload tests compare Arcus/protobuf message fields for representative scenes.
- Benchmarks compare Python and native paths on small, medium, and large datasets.

## Acceptance Criteria

- Native helper improves the measured hot path enough to justify added complexity.
- Python fallback can be enabled for debugging.
- No plugin-facing API change is required.
- Golden output matches current Python behavior within documented numeric tolerances.

## Phase 3 Implementation

The completed Phase 3 helper targets `scene.convex_hull.compute_2d`, selected from the Phase 1/2 corpus reports:

- `mesh-load`: `scene.convex_hull.compute_2d` averaged about 6.75 ms across the three local runs.
- `preview`: `scene.convex_hull.compute_2d` averaged about 5.80 ms across the three local runs.
- `slicing-prep`: `scene.convex_hull.compute_2d` averaged about 6.50 ms across the three local runs.

Implemented files:

- `cura/Native/convex_hull.py`: Python wrapper, exact Python oracle/fallback, native availability check, and `CURA_PHASE3_DISABLE_NATIVE=1` debug switch.
- `tools/phase3_native/phase3_helper.cpp`: C++/NumPy C API helper for the rounded X/Z projection and duplicate-removal boundary.
- `tools/phase3_native/CMakeLists.txt`: standalone native helper build that outputs `_phase3_helper` into `cura/Native`.
- `conanfile.py`: exports `tools/phase3_native` and builds the helper during the normal Conan build step before packaging `cura/Native`.
- `cura/Scene/ConvexHullDecorator.py`: uses the wrapper in `_compute2DConvexHull` before constructing the existing `Polygon` and running the existing hull/offset logic.
- `tests/TestPhase3NativeHelper.py`: Python oracle, dtype, copy/no-mutation, and native availability tests.
- `scripts/benchmark_phase3_native.py`: repeatable helper benchmark comparing the Python fallback and native wrapper.

Build command used locally, matching the Conan build hook:

```powershell
$py = "C:\temp\UlitMaker-Cura\build\generators\cura_venv\Scripts\python.exe"
cmake -S tools\phase3_native -B build\phase3-native -DPython3_EXECUTABLE="$py"
cmake --build build\phase3-native --config Release
```

## Current Evidence

- Native helper build output: `cura\Native\_phase3_helper.cp312-win_amd64.pyd`.
- Helper benchmark output: `build\performance-phase3\convex-hull-helper.json`.
- Benchmark command: `build\generators\cura_venv\Scripts\python.exe scripts\benchmark_phase3_native.py --repeat 25 --output build\performance-phase3\convex-hull-helper.json` after activating `build\generators\conanrun.bat`.
- Benchmark result: 2.2816x speedup on 5000 generated float32 vertices, 1.6464x on 50000 vertices, and 1.6462x on 200000 vertices, each with duplicated second half.
- Focused tests passed locally with `python scripts\run_pytest_from_conan.py tests\TestPerformanceProfiler.py tests\TestPhase3NativeHelper.py tests\TestConvexHullDecorator.py tests\TestBuildVolume.py -q`.
- Test result: 76 passed, 1 warning.

## Boundary And Ownership

`project_unique_rounded_xz(vertices)` accepts a `(n, 3)` numpy array of transformed vertices. The wrapper rounds coordinates to one decimal place, then the native helper projects X/Z columns and removes duplicate rows. The returned array is a new contiguous numpy array and never mutates or views the input. The output preserves `float32` and `float64` dtype for supported native inputs; other dtypes use the Python fallback.

The helper does not expose a plugin-facing API. Cura code calls the Python wrapper, and plugins continue to observe the same `ConvexHullDecorator` and `Polygon` behavior. Set `CURA_PHASE3_DISABLE_NATIVE=1` to force the Python fallback.
