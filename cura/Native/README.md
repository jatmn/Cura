# Cura Native Core Audit

This package currently contains Python-callable native helper modules for measured Cura hot paths and data-core operations. Under the de-Python requirement, these helpers are not complete production ownership until C++ owns the full path and Python is used only for Marketplace plugin translation.

## Helper Boundary

`project_unique_rounded_xz(vertices)` targets the `scene.convex_hull.compute_2d` timing bucket recorded in the Phase 1/2 reports. The native extension owns rounding, X/Z projection, and duplicate removal; the shipped Python oracle/debug switch has been removed. The surface is still incomplete under the de-Python requirement because production enters through Python wrapper/scene shell code.

## Required Ownership

Completed native work must keep rounding, projection, duplicate removal, and any future scene-core production entry in C++. Python wrappers are allowed only when translating Marketplace plugin calls to native APIs.

The existing helper returns a new contiguous numpy array and does not mutate the input. Broader scene ownership remains tracked in Phase 4 while `ConvexHullDecorator` is still a Python scene shell.
