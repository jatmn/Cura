# Cura Native Core Audit

This package currently contains Python-callable native helper modules for measured Cura hot paths and data-core operations. Under the de-Python requirement, these helpers are not complete production ownership until C++ owns the full path and Python is used only for Marketplace plugin translation.

## Helper Boundary

`project_unique_rounded_xz(vertices)` targets the `scene.convex_hull.compute_2d` timing bucket recorded in the Phase 1/2 reports. The current production path is not de-Python compliant: Python accepts the numpy array, performs rounding, calls `_convex_hull_core`, and keeps a Python oracle/debug path.

## Required Ownership

Completed native work must move rounding, projection, duplicate removal, and production entry into C++. Python wrappers are allowed only when translating Marketplace plugin calls to native APIs.

The existing helper returns a new contiguous numpy array and does not mutate the input. That is useful implementation evidence, but it is not enough to mark the surface complete while Python remains the production middleman.
