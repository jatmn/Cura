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

        self._convex_hull_node = None  # type: Optional["SceneNode"]
        self._init2DConvexHullCache()

        self._global_stack = None  # type: Optional[GlobalStack]

        # Make sure the timer is created on the main thread
        self._recompute_convex_hull_timer = None  # type: Optional[QTimer]
        self._timer_scheduled_to_be_created = False
        from cura.CuraApplication import CuraApplication
        if CuraApplication.getInstance() is not None:
            self._timer_scheduled_to_be_created = True
            CuraApplication.getInstance().callLater(self.createRecomputeConvexHullTimer)

        self._raft_thickness = 0.0
        self._build_volume = CuraApplication.getInstance().getBuildVolume()
        self._build_volume.raftThicknessChanged.connect(self._onChanged)

        CuraApplication.getInstance().globalContainerStackChanged.connect(self._onGlobalStackChanged)
        controller = CuraApplication.getInstance().getController()
        controller.toolOperationStarted.connect(self._onChanged)
        controller.toolOperationStopped.connect(self._onChanged)
        #CuraApplication.getInstance().sceneBoundingBoxChanged.connect(self._onChanged)

        self._root = Application.getInstance().getController().getScene().getRoot()

        self._onGlobalStackChanged()

    def createRecomputeConvexHullTimer(self) -> None:
        self._recompute_convex_hull_timer = QTimer()
        self._recompute_convex_hull_timer.setInterval(200)
        self._recompute_convex_hull_timer.setSingleShot(True)
        self._recompute_convex_hull_timer.timeout.connect(self.recomputeConvexHull)

    def setNode(self, node: "SceneNode") -> None:
        previous_node = self._node
        # Disconnect from previous node signals
        if previous_node is not None and node is not previous_node:
            previous_node.boundingBoxChanged.disconnect(self._onChanged)

        super().setNode(node)

        node.boundingBoxChanged.connect(self._onChanged)

        per_object_stack = node.callDecoration("getStack")
        if per_object_stack:
            per_object_stack.propertyChanged.connect(self._onSettingValueChanged)

        self._onChanged()

    def __deepcopy__(self, memo):
        """Force that a new (empty) object is created upon copy."""

        return ConvexHullDecorator()

    def getAdhesionArea(self) -> Optional[Polygon]:
        """The polygon representing the 2D adhesion area."""
        if self._node is None:
            return None
        if self._cached_boundary_hull is not None:
            return self._cached_boundary_hull
        settings = self._build_settings_dict()
        result = _cura_native_core.compute_convex_hull_2d_for_node(self._node, settings, ConvexHullNode.ConvexHullNode, "boundary")
        if result is None:
            return None
        if len(result) == 0:
            self._cached_boundary_hull = Polygon([])
            return self._cached_boundary_hull
        self._cached_boundary_hull = Polygon(numpy.array(result, numpy.float32))
        return self._cached_boundary_hull

    def getConvexHull(self) -> Optional[Polygon]:
        """Get the unmodified 2D projected convex hull of the node (if any)

        In case of one-at-a-time, this includes adhesion and head+fans clearance
        """
        if self._node is None:
            return None
        if self._node.callDecoration("isNonPrintingMesh"):
            return None

        # Parent can be None if node is just loaded.
        if self._isSingularOneAtATimeNode():
            return self.getConvexHullHeadFull()

        return self._compute2DConvexHull()

    def getConvexHullHeadFull(self) -> Optional[Polygon]:
        """For one at the time this is the convex hull of the node with the full head size"""
        if self._node is None:
            return None
        if not self._isSingularOneAtATimeNode():
            return None
        if self._cached_head_full_hull is not None:
            return self._cached_head_full_hull
        settings = self._build_settings_dict()
        result = _cura_native_core.compute_convex_hull_2d_for_node(self._node, settings, ConvexHullNode.ConvexHullNode, "head_full")
        if result is None or len(result) == 0:
            return None
        self._cached_head_full_hull = Polygon(numpy.array(result, numpy.float32))
        return self._cached_head_full_hull

    @staticmethod
    def hasGroupAsParent(node: "SceneNode") -> bool:
        parent = node.getParent()
        if parent is None:
            return False
        return bool(parent.callDecoration("isGroup"))

    def getConvexHullHead(self) -> Optional[Polygon]:
        """Get convex hull of the object + head size

        In case of printing all at once this is None.
        For one at the time this is area with intersection of mirrored head
        """
        if self._node is None:
            return None
        if self._node.callDecoration("isNonPrintingMesh"):
            return None
        if self._isSingularOneAtATimeNode():
            head_with_fans = self._compute2DConvexHeadMin()
            if head_with_fans is None:
                return None
            head_with_fans_with_adhesion_margin = self._add2DAdhesionMargin(head_with_fans)
            return head_with_fans_with_adhesion_margin
        return None

    def getConvexHullBoundary(self) -> Optional[Polygon]:
        """Get convex hull of the node

        In case of printing all at once this None??
        For one at the time this is the area without the head.
        """
        if self._node is None:
            return None

        if self._node.callDecoration("isNonPrintingMesh"):
            return None

        if self._isSingularOneAtATimeNode():
            # Printing one at a time and it's not an object in a group
            return self._compute2DConvexHull()
        return None

    def getPrintingArea(self) -> Optional[Polygon]:
        """Get the buildplate polygon where will be printed

        In case of printing all at once this is the same as convex hull (no individual adhesion)
        For one at the time this includes the adhesion area
        """
        if self._isSingularOneAtATimeNode():
            # In one-at-a-time mode, every printed object gets it's own adhesion
            printing_area = self.getAdhesionArea()
        else:
            printing_area = self.getConvexHull()
        return printing_area

    def recomputeConvexHullDelayed(self) -> None:
        """The same as recomputeConvexHull, but using a timer if it was set."""
        if self._recompute_convex_hull_timer is not None:
            self._recompute_convex_hull_timer.start()
        else:
            from cura.CuraApplication import CuraApplication
            if not self._timer_scheduled_to_be_created:
                # The timer is not created and we never scheduled it. Time to create it now!
                CuraApplication.getInstance().callLater(self.createRecomputeConvexHullTimer)
            # Now we know for sure that the timer has been scheduled for creation, so we can try this again.
            CuraApplication.getInstance().callLater(self.recomputeConvexHullDelayed)

    def recomputeConvexHull(self) -> None:
        if self._node is None or not self.__isDescendant(self._root, self._node):
            if self._convex_hull_node:
                # Convex hull node still exists, but the node is removed or no longer in the scene.
                self._convex_hull_node.setParent(None)
                self._convex_hull_node = None
            return

        if self._convex_hull_node:
            self._convex_hull_node.setParent(None)
        hull_node = ConvexHullNode.ConvexHullNode(self._node, self.getPrintingArea(), self._raft_thickness, self._root)
        self._convex_hull_node = hull_node

    def _onSettingValueChanged(self, key: str, property_name: str) -> None:
        if property_name != "value":  # Not the value that was changed.
            return

        if key in self._affected_settings:
            self._onChanged()
        if key in self._influencing_settings:
            self._init2DConvexHullCache()  # Invalidate the cache.
            self._onChanged()

    def _init2DConvexHullCache(self) -> None:
        PerformanceProfiler.mark("scene.convex_hull.cache_invalidated")
        self._cached_offset_hull = None  # type: Optional[Polygon]
        self._cached_boundary_hull = None  # type: Optional[Polygon]
        self._cached_head_full_hull = None  # type: Optional[Polygon]

    def _build_settings_dict(self) -> dict:
        settings = {
            "scale_x": self._node.callDecoration("getScaleX") if self._node else 1.0,
            "shrinkage_xy": 100.0,
            "shrinkage_center_x": 0.0,
            "shrinkage_center_z": 0.0,
            "xy_offset": 0.0,
            "mold_enabled": False,
            "mold_width": 0.0,
            "print_sequence": "all_at_once",
            "skirt_brim_line_count": 0,
            "initial_layer_line_width_factor": 100.0,
            "skirt_gap": 0.0,
            "line_width": 0.35,
            "adhesion_type": "none",
            "raft_thickness": self._raft_thickness,
            "head_with_fans_polygon": None,
        }
        if self._global_stack is None:
            return settings

        settings["shrinkage_xy"] = self._global_stack.getProperty("material_shrinkage_percentage_xy", "value") or 100.0
        settings["xy_offset"] = max(
            self._getSettingProperty("xy_offset", "value") or 0.0,
            self._getSettingProperty("xy_offset_layer_0", "value") or 0.0
        )
        settings["mold_enabled"] = bool(self._getSettingProperty("mold_enabled", "value"))
        settings["mold_width"] = self._getSettingProperty("mold_width", "value") or 0.0
        settings["print_sequence"] = self._global_stack.getProperty("print_sequence", "value") or "all_at_once"
        settings["skirt_brim_line_count"] = self._getSettingProperty("skirt_brim_line_count", "value") or 0
        settings["initial_layer_line_width_factor"] = self._getSettingProperty("initial_layer_line_width_factor", "value") or 100.0
        settings["skirt_gap"] = self._getSettingProperty("skirt_gap", "value") or 0.0
        settings["line_width"] = self._getSettingProperty("line_width", "value") or 0.35
        settings["adhesion_type"] = self._global_stack.getProperty("adhesion_type", "value") or "none"
        settings["head_with_fans_polygon"] = self._getHeadAndFans().getPoints()
        settings["machine_width"] = self._getSettingProperty("machine_width", "value") or 0.0
        settings["machine_depth"] = self._getSettingProperty("machine_depth", "value") or 0.0
        settings["raft_margin"] = self._getSettingProperty("raft_margin", "value") or 0.0
        settings["brim_line_count"] = self._getSettingProperty("brim_line_count", "value") or 0.0
        settings["skirt_brim_line_width"] = self._getSettingProperty("skirt_brim_line_width", "value") or 0.0
        settings["skirt_line_count"] = self._getSettingProperty("skirt_line_count", "value") or 0.0

        if self._node and self._node.callDecoration("isGroup"):
            settings["shrinkage_xy"] = 100.0
            return settings

        # Compute shrinkage center if needed
        shrinkage = settings["shrinkage_xy"]
        if shrinkage and shrinkage > 0 and self._node:
            center = None
            if settings["print_sequence"] == "one_at_a_time":
                ancestor = self._node
                while ancestor.getParent() != self._root and ancestor.getParent() is not None:
                    ancestor = ancestor.getParent()
                center = ancestor.getBoundingBox().center
            else:
                aabb = None
                for printed_node in self._root.getChildren():
                    if not printed_node.callDecoration("isSliceable") and not printed_node.callDecoration("isGroup"):
                        continue
                    if aabb is None:
                        aabb = printed_node.getBoundingBox()
                    else:
                        aabb = aabb + printed_node.getBoundingBox()
                if aabb:
                    center = aabb.center
            if center:
                settings["shrinkage_center_x"] = center.x
                settings["shrinkage_center_z"] = center.z
            else:
                settings["shrinkage_xy"] = 100.0

        return settings

    def _compute2DConvexHull(self) -> Optional[Polygon]:
        with PerformanceProfiler.measure("scene.convex_hull.compute_2d"):
            if self._node is None:
                return None
            if self._cached_offset_hull is not None:
                return self._cached_offset_hull
            settings = self._build_settings_dict()
            result = _cura_native_core.compute_convex_hull_2d_for_node(self._node, settings, ConvexHullNode.ConvexHullNode, "offset")
            if result is None:
                return None
            if len(result) == 0:
                self._cached_offset_hull = Polygon([])
                return self._cached_offset_hull
            self._cached_offset_hull = Polygon(numpy.array(result, numpy.float32))
            return self._cached_offset_hull

    def _getHeadAndFans(self) -> Polygon:
        if not self._global_stack:
            return Polygon()

        polygon = Polygon(numpy.array(self._global_stack.getHeadAndFansCoordinates(), numpy.float32))
        offset_x = self._getSettingProperty("machine_nozzle_offset_x", "value")
        offset_y = self._getSettingProperty("machine_nozzle_offset_y", "value")
        return polygon.translate(-offset_x, -offset_y)

    def _compute2DConvexHeadFull(self) -> Optional[Polygon]:
        convex_hull = self._compute2DConvexHull()
        convex_hull = self._add2DAdhesionMargin(convex_hull)
        if convex_hull:
            return convex_hull.getMinkowskiHull(self._getHeadAndFans())
        return None

    def _compute2DConvexHeadMin(self) -> Optional[Polygon]:
        head_and_fans = self._getHeadAndFans()
        mirrored = head_and_fans.mirror([0, 0], [0, 1]).mirror([0, 0], [1, 0])  # Mirror horizontally & vertically.
        head_and_fans = self._getHeadAndFans().intersectionConvexHulls(mirrored)

        # Min head hull is used for the push free
        convex_hull = self._compute2DConvexHull()
        if convex_hull:
            return convex_hull.getMinkowskiHull(head_and_fans)
        return None

    def _add2DAdhesionMargin(self, poly: Polygon) -> Polygon:
        """Compensate given 2D polygon with adhesion margin via native core."""
        if not self._global_stack:
            return Polygon()
        settings = self._build_settings_dict()
        points = poly.getPoints()
        if points is None or len(points) == 0:
            return poly
        result = _cura_native_core.apply_adhesion_margin_to_hull(numpy.array(points, numpy.float64), settings)
        if result is None or len(result) == 0:
            return poly
        return Polygon(numpy.array(result, numpy.float32))

    def _offsetHull(self, convex_hull: Polygon) -> Polygon:
        """Offset is now computed in native core; this method is preserved for compatibility only."""
        return convex_hull

    def _onChanged(self, *args) -> None:
        self._raft_thickness = self._build_volume.getRaftThickness()
        self._init2DConvexHullCache()
        self.recomputeConvexHullDelayed()

    def _onGlobalStackChanged(self) -> None:
        if self._global_stack:
            self._global_stack.propertyChanged.disconnect(self._onSettingValueChanged)
            self._global_stack.containersChanged.disconnect(self._onChanged)
            extruders = ExtruderManager.getInstance().getActiveExtruderStacks()
            for extruder in extruders:
                extruder.propertyChanged.disconnect(self._onSettingValueChanged)

        self._global_stack = Application.getInstance().getGlobalContainerStack()

        if self._global_stack:
            self._global_stack.propertyChanged.connect(self._onSettingValueChanged)
            self._global_stack.containersChanged.connect(self._onChanged)

            extruders = ExtruderManager.getInstance().getActiveExtruderStacks()
            for extruder in extruders:
                extruder.propertyChanged.connect(self._onSettingValueChanged)

            self._onChanged()

    def _getSettingProperty(self, setting_key: str, prop: str = "value") -> Any:
        """Private convenience function to get a setting from the correct extruder (as defined by limit_to_extruder property)."""

        if self._global_stack is None or self._node is None:
            return None
        per_mesh_stack = self._node.callDecoration("getStack")
        if per_mesh_stack:
            return per_mesh_stack.getProperty(setting_key, prop)

        extruder_index = self._global_stack.getProperty(setting_key, "limit_to_extruder")
        if extruder_index == "-1":
            # No limit_to_extruder
            extruder_stack_id = self._node.callDecoration("getActiveExtruder")
            if not extruder_stack_id:
                # Decoration doesn't exist
                extruder_stack_id = ExtruderManager.getInstance().extruderIds["0"]
            extruder_stack = ContainerRegistry.getInstance().findContainerStacks(id = extruder_stack_id)[0]
            return extruder_stack.getProperty(setting_key, prop)
        else:
            # Limit_to_extruder is set. The global stack handles this then
            return self._global_stack.getProperty(setting_key, prop)

    def __isDescendant(self, root: "SceneNode", node: Optional["SceneNode"]) -> bool:
        """Returns True if node is a descendant or the same as the root node."""

        if node is None:
            return False
        if root is node:
            return True
        return self.__isDescendant(root, node.getParent())

    def _isSingularOneAtATimeNode(self) -> bool:
        """True if print_sequence is one_at_a_time and _node is not part of a group"""

        if self._node is None:
            return False
        return self._global_stack is not None \
            and self._global_stack.getProperty("print_sequence", "value") == "one_at_a_time" \
            and not self.hasGroupAsParent(self._node)

    _affected_settings = [
        "adhesion_type", "raft_margin", "print_sequence",
        "skirt_gap", "skirt_line_count", "skirt_brim_line_width", "skirt_distance", "brim_line_count"]

    _influencing_settings = {"xy_offset", "xy_offset_layer_0", "mold_enabled", "mold_width", "anti_overhang_mesh", "infill_mesh", "cutting_mesh", "material_shrinkage_percentage_xy"}
    """Settings that change the convex hull.

    If these settings change, the convex hull should be recalculated.
    """
