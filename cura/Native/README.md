# Cura Native Helpers

This package contains native cores for measured Cura hot paths and data-core operations.

## Helper Boundary

`project_unique_rounded_xz(vertices)` is the first convex-hull native core. It targets the `scene.convex_hull.compute_2d` timing bucket recorded in the Phase 1/2 reports. The helper takes a two-dimensional numpy array of transformed mesh vertices shaped `(n, 3)`, rounds all coordinates to one decimal place, projects the data to X/Z columns, removes duplicate projected rows, and returns a new `(m, 2)` numpy array.

## Ownership And Fallback

The wrapper preserves the public Python call surface. `cura.Native.convex_hull.project_unique_rounded_xz` uses `_convex_hull_core`; `project_unique_rounded_xz_python` is kept as an explicit oracle for parity tests and benchmarks, not as the production core.

The helper returns a new contiguous numpy array and does not mutate the input. The Python oracle preserves the dtype behavior of the existing numpy implementation for parity checks.
