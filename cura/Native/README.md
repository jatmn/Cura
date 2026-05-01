# Cura Native Helpers

This package contains optional native helpers for measured Phase 3 hot paths.

## Helper Boundary

`project_unique_rounded_xz(vertices)` is the first Phase 3 helper. It targets the `scene.convex_hull.compute_2d` timing bucket recorded in the Phase 1/2 reports. The helper takes a two-dimensional numpy array of transformed mesh vertices shaped `(n, 3)`, rounds all coordinates to one decimal place, projects the data to X/Z columns, removes duplicate projected rows, and returns a new `(m, 2)` numpy array.

## Ownership And Fallback

The wrapper preserves the public Python call surface. `cura.Native.convex_hull.project_unique_rounded_xz` uses `_phase3_helper` when the native module is importable, and otherwise uses `project_unique_rounded_xz_python`. Set `CURA_PHASE3_DISABLE_NATIVE=1` to force the Python fallback for debugging and parity checks.

The helper returns a new contiguous numpy array and does not mutate the input. The fallback preserves the dtype behavior of the existing numpy implementation.
