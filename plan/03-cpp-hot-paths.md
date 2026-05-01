# Phase 3: C++ Hot Paths

Phase 3 moves measured isolated bottlenecks into native C++ cores without Python helper or middleman code in the production path. Python may only translate Marketplace plugin calls into native C++ APIs.

## Entry Criteria

- Phase 1 identifies the specific hot path.
- A non-production parity test exists for current behavior.
- Inputs and outputs are small enough to define a stable boundary.
- Native extension loading is part of the build/test gate; parity code must not be shipped as a production runtime helper.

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
- Expose native APIs directly to production code; Python wrappers are allowed only for Marketplace plugin translation.
- Return numpy-compatible buffers or explicit Python values with documented ownership.
- Release the GIL only for pure compute work that does not touch Qt or Python objects.
- Keep Python only for Marketplace plugin translation. Qt signals, timers, decorators, and internal callbacks remain migration candidates if they are production behavior.

## Compatibility Requirements

- Preserve object identity through native-owned handles. Python object identity preservation is allowed only for Marketplace plugin translation.
- Preserve numpy dtype, shape, mutability, and copy/view behavior where existing code relies on it.
- Preserve coordinate transforms, especially the Cura-to-CuraEngine Y/Z swap and Y negation in slice payloads.
- Preserve error behavior or document and test intentional differences.

## Tests

- Unit tests compare native helper output to current behavior without shipping Python helper code in production.
- Golden mesh tests compare bounds, convex hull points, transformed vertices, and arranged positions.
- Preview tests compare vertex/index/attribute arrays for layer data.
- Slice payload tests compare Arcus/protobuf message fields for representative scenes.
- Benchmarks compare Python and native paths on small, medium, and large datasets.

## Acceptance Criteria

- Native helper improves the measured hot path enough to justify added complexity.
- No Python oracle/helper code is present in the production runtime path.
- No plugin-facing API change is required.
- Golden output matches current Python behavior within documented numeric tolerances.

## Phase 3 Implementation

The current convex-hull native core targets `scene.convex_hull.compute_2d`, selected from the Phase 1/2 corpus reports. It is not complete under the stricter de-Python requirement because production still enters through `cura/Native/convex_hull.py`, Python/numpy performs rounding before the C++ helper, and a Python oracle/debug path remains in the shipped package.

- `mesh-load`: `scene.convex_hull.compute_2d` averaged about 6.75 ms across the three local runs.
- `preview`: `scene.convex_hull.compute_2d` averaged about 5.80 ms across the three local runs.
- `slicing-prep`: `scene.convex_hull.compute_2d` averaged about 6.50 ms across the three local runs.

Implemented files:

- `cura/Native/convex_hull.py`: non-compliant production middleman under the de-Python requirement; it wraps the helper, performs Python/numpy rounding, keeps an oracle, and exposes `CURA_CONVEX_HULL_DISABLE_NATIVE=1`.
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

## Boundary And Ownership Audit

`project_unique_rounded_xz(vertices)` currently accepts a `(n, 3)` numpy array of transformed vertices through Python. The Python wrapper rounds coordinates to one decimal place, then the native helper projects X/Z columns and removes duplicate rows. That is not compliant with the current requirement because Python prepares the native input and remains a production middleman.

Required rework: move rounding, projection, duplicate removal, and production entry into C++; remove the shipped Python oracle/debug switch or move it outside the production package; expose Python only if a Marketplace plugin needs a translation adapter.

## Implementation Status

Incomplete under the de-Python/C++ optimization requirement. The existing C++ helper is useful evidence, but the completed Phase 3 claim must be redone as an end-to-end native production path.
