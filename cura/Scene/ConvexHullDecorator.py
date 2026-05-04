# Copyright (c) 2020 Ultimaker B.V.
# Cura is released under the terms of the LGPLv3 or higher.

from PyQt6.QtCore import QTimer

from UM.Application import Application
from UM.Math.Polygon import Polygon
from UM.Scene.SceneNodeDecorator import SceneNodeDecorator
from UM.Settings.ContainerRegistry import ContainerRegistry

from cura.Settings.ExtruderManager import ExtruderManager
from cura.Scene import ConvexHullNode
from cura import PerformanceProfiler
from cura.Native import _convex_hull_core
from cura.Native import _cura_native_core

import numpy

from typing import TYPE_CHECKING, Any, Optional

if TYPE_CHECKING:
    from UM.Scene.SceneNode import SceneNode
    from cura.Settings.GlobalStack import GlobalStack
    from UM.Mesh.MeshData import MeshData
    from UM.Math.Matrix import Matrix


class ConvexHullDecorator(SceneNodeDecorator):
    """The convex hull decorator is a scene node decorator that adds the convex hull functionality to a scene node.

    If a scene node has a convex hull decorator, it will have a shadow in which other objects can not be printed.
    """

    def __init__(self) -> None:
        super().__init__()
        _cura_native_core.convex_hull_decorator_initialize(self)

    def createRecomputeConvexHullTimer(self) -> None:
        _cura_native_core.convex_hull_decorator_create_timer(self)

    def setNode(self, node: "SceneNode") -> None:
        _cura_native_core.convex_hull_decorator_set_node(self, node)

    def __deepcopy__(self, memo):
        """Force that a new (empty) object is created upon copy."""

        return ConvexHullDecorator()

    def getAdhesionArea(self) -> Optional[Polygon]:
        return _cura_native_core.convex_hull_decorator_get_adhesion_area(self)

    def getConvexHull(self) -> Optional[Polygon]:
        return _cura_native_core.convex_hull_decorator_get_convex_hull(self)

    def getConvexHullHeadFull(self) -> Optional[Polygon]:
        return _cura_native_core.convex_hull_decorator_get_head_full(self)

    @staticmethod
    def hasGroupAsParent(node: "SceneNode") -> bool:
        return _cura_native_core.convex_hull_decorator_has_group_as_parent(node)

    def getConvexHullHead(self) -> Optional[Polygon]:
        return _cura_native_core.convex_hull_decorator_get_convex_hull_head(self)

    def getConvexHullBoundary(self) -> Optional[Polygon]:
        return _cura_native_core.convex_hull_decorator_get_convex_hull_boundary(self)

    def getPrintingArea(self) -> Optional[Polygon]:
        return _cura_native_core.convex_hull_decorator_get_printing_area(self)

    def recomputeConvexHullDelayed(self) -> None:
        _cura_native_core.convex_hull_decorator_recompute_delayed(self)

    def recomputeConvexHull(self) -> None:
        _cura_native_core.convex_hull_decorator_recompute(self)

    def _onSettingValueChanged(self, key: str, property_name: str) -> None:
        _cura_native_core.convex_hull_decorator_on_setting_value_changed(self, key, property_name)

    def _init2DConvexHullCache(self) -> None:
        PerformanceProfiler.mark("scene.convex_hull.cache_invalidated")
        self._cached_offset_hull = None  # type: Optional[Polygon]
        self._cached_boundary_hull = None  # type: Optional[Polygon]
        self._cached_head_full_hull = None  # type: Optional[Polygon]

    def _compute2DConvexHull(self) -> Optional[Polygon]:
        with PerformanceProfiler.measure("scene.convex_hull.compute_2d"):
            return _cura_native_core.convex_hull_decorator_compute_2d(self)

    def _getHeadAndFans(self) -> Polygon:
        return _cura_native_core.convex_hull_decorator_get_head_and_fans(self)

    def _compute2DConvexHeadFull(self) -> Optional[Polygon]:
        return _cura_native_core.convex_hull_decorator_compute_head_full(self)

    def _compute2DConvexHeadMin(self) -> Optional[Polygon]:
        return _cura_native_core.convex_hull_decorator_compute_head_min(self)

    def _add2DAdhesionMargin(self, poly: Polygon) -> Polygon:
        return _cura_native_core.convex_hull_decorator_add_adhesion_margin(self, poly)

    def _offsetHull(self, convex_hull: Polygon) -> Polygon:
        return _cura_native_core.convex_hull_decorator_offset_hull(self, convex_hull)

    def _onChanged(self, *args) -> None:
        _cura_native_core.convex_hull_decorator_on_changed(self)

    def _onGlobalStackChanged(self) -> None:
        _cura_native_core.convex_hull_decorator_on_global_stack_changed(self)

    def _getSettingProperty(self, setting_key: str, prop: str = "value") -> Any:
        return _cura_native_core.convex_hull_decorator_get_setting_property(self, setting_key, prop)

    def __isDescendant(self, root: "SceneNode", node: Optional["SceneNode"]) -> bool:
        return _cura_native_core.convex_hull_decorator_is_descendant(root, node)

    def _isSingularOneAtATimeNode(self) -> bool:
        return _cura_native_core.convex_hull_decorator_is_singular_one_at_a_time_node(self)

    _affected_settings = [
        "adhesion_type", "raft_margin", "print_sequence",
        "skirt_gap", "skirt_line_count", "skirt_brim_line_width", "skirt_distance", "brim_line_count"]

    _influencing_settings = {"xy_offset", "xy_offset_layer_0", "mold_enabled", "mold_width", "anti_overhang_mesh", "infill_mesh", "cutting_mesh", "material_shrinkage_percentage_xy"}
    """Settings that change the convex hull.

    If these settings change, the convex hull should be recalculated.
    """
