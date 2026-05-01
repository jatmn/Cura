# Phase 3: C++ Hot Paths

Phase 3 moves measured isolated bottlenecks into native C++ cores while preserving the existing Python call surface for compatibility. Plugins still see Python objects, but completed native paths are expected to run in C++.

## Entry Criteria

- Phase 1 identifies the specific hot path.
- A Python oracle test exists for current behavior.
- Inputs and outputs are small enough to define a stable boundary.
- Native extension loading is part of the build/test gate; Python oracle code is used for parity checks and explicit debugging only.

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
- For completed and enabled native helpers, Python oracle code can be enabled for explicit debugging, but production execution is native-owned. Quarantined helpers such as CuraEngine object vertex payload construction remain off the production path until integration coverage passes.
- No plugin-facing API change is required.
- Golden output matches current Python behavior within documented numeric tolerances.

## Phase 3 Implementation

The completed convex-hull native core targets `scene.convex_hull.compute_2d`, selected from the Phase 1/2 corpus reports:

- `mesh-load`: `scene.convex_hull.compute_2d` averaged about 6.75 ms across the three local runs.
- `preview`: `scene.convex_hull.compute_2d` averaged about 5.80 ms across the three local runs.
- `slicing-prep`: `scene.convex_hull.compute_2d` averaged about 6.50 ms across the three local runs.

Implemented files:

- `cura/Native/convex_hull.py`: thin Python wrapper, exact Python oracle for parity checks, native availability check, and `CURA_CONVEX_HULL_DISABLE_NATIVE=1` debug switch.
- `tools/native_core/convex_hull_core.cpp`: C++/NumPy C API helper for the rounded X/Z projection and duplicate-removal boundary.
- `tools/native_core/CMakeLists.txt`: standalone native helper build that outputs `_convex_hull_core` into `cura/Native`.
- `conanfile.py`: exports `tools/native_core` and builds the helper during the normal Conan build step before packaging `cura/Native`.
- `cura/Scene/ConvexHullDecorator.py`: uses the wrapper in `_compute2DConvexHull` before constructing the existing `Polygon` and running the existing hull/offset logic.
- `tests/TestConvexHullNativeCore.py`: Python oracle, dtype, copy/no-mutation, and native availability tests.
- `scripts/benchmark_convex_hull_native.py`: repeatable helper benchmark comparing the Python oracle and native wrapper.

Build command used locally, matching the Conan build hook:

```powershell
$py = "C:\temp\UlitMaker-Cura\build\generators\cura_venv\Scripts\python.exe"
cmake -S tools\\native_core -B build\native-core -DPython3_EXECUTABLE="$py"
cmake --build build\native-core --config Release
```

## Current Evidence

- Native helper build output: `cura\Native\_convex_hull_core.cp312-win_amd64.pyd`.
- Helper benchmark output: `build\performance-native\convex-hull-helper.json`.
- Benchmark command: `build\generators\cura_venv\Scripts\python.exe scripts\benchmark_convex_hull_native.py --repeat 25 --output build\performance-native\convex-hull-helper.json` after activating `build\generators\conanrun.bat`.
- Benchmark result: 2.2816x speedup on 5000 generated float32 vertices, 1.6464x on 50000 vertices, and 1.6462x on 200000 vertices, each with duplicated second half.
- Focused tests passed locally with `python scripts\run_pytest_from_conan.py tests\TestPerformanceProfiler.py tests\TestConvexHullNativeCore.py tests\TestConvexHullDecorator.py tests\TestBuildVolume.py -q`.
- Test result: 76 passed, 1 warning.

## Boundary And Ownership

`project_unique_rounded_xz(vertices)` accepts a `(n, 3)` numpy array of transformed vertices. The wrapper rounds coordinates to one decimal place, then the native helper projects X/Z columns and removes duplicate rows. The returned array is a new contiguous numpy array and never mutates or views the input. The output preserves `float32` and `float64` dtype for supported native inputs; unsupported dtypes are handled by the explicit Python oracle/debug path.

The helper does not expose a plugin-facing API. Cura code calls the Python wrapper, and plugins continue to observe the same `ConvexHullDecorator` and `Polygon` behavior. Set `CURA_CONVEX_HULL_DISABLE_NATIVE=1` only when explicitly comparing against the Python oracle.
