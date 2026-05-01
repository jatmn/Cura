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
