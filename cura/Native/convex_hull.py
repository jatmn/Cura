# Copyright (c) 2026 UltiMaker
# Cura is released under the terms of the LGPLv3 or higher.

import numpy

try:
    from cura.Native import _convex_hull_core
except ImportError:
    _convex_hull_core = None


def native_helper_available() -> bool:
    return _convex_hull_core is not None


def project_unique_rounded_xz(vertices: numpy.ndarray) -> numpy.ndarray:
    if _convex_hull_core is None:
        raise RuntimeError("Cura convex-hull native core extension is required for this operation")
    return _convex_hull_core.project_unique_rounded_xz(vertices)
