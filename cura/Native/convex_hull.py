# Copyright (c) 2026 UltiMaker
# Cura is released under the terms of the LGPLv3 or higher.

import os
from typing import Any

import numpy

try:
    from cura.Native import _convex_hull_core
except ImportError:
    _convex_hull_core = None


_ENV_DISABLE_NATIVE = "CURA_CONVEX_HULL_DISABLE_NATIVE"


def native_helper_available() -> bool:
    return _convex_hull_core is not None and os.environ.get(_ENV_DISABLE_NATIVE, "").lower() not in {"1", "true", "yes", "on"}


def project_unique_rounded_xz(vertices: numpy.ndarray) -> numpy.ndarray:
    if native_helper_available() and vertices.dtype in {numpy.dtype("float32"), numpy.dtype("float64")}:
        return _convex_hull_core.project_unique_rounded_xz(numpy.round(vertices, 1))
    if _convex_hull_core is None:
        raise RuntimeError("Cura convex-hull native core extension is required for this operation")
    return project_unique_rounded_xz_python(vertices)


def project_unique_rounded_xz_python(vertices: numpy.ndarray) -> numpy.ndarray:
    rounded_vertices = numpy.round(vertices, 1)
    projected_vertices = rounded_vertices[:, [0, 2]]
    vertex_byte_view = numpy.ascontiguousarray(projected_vertices).view(
        numpy.dtype((numpy.void, projected_vertices.dtype.itemsize * projected_vertices.shape[1]))
    )
    _, unique_indices = numpy.unique(vertex_byte_view, return_index = True)
    return projected_vertices[unique_indices]


def native_module() -> Any:
    return _convex_hull_core
