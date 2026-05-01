# Copyright (c) 2020 Ultimaker B.V.
# Cura is released under the terms of the LGPLv3 or higher.
from typing import List

from PyQt6.QtCore import QTimer, Qt

from UM.Application import Application
from UM.Qt.ListModel import ListModel
from UM.Scene.Camera import Camera
from UM.Scene.Iterator.DepthFirstIterator import DepthFirstIterator
from UM.Scene.Selection import Selection
from UM.i18n import i18nCatalog
from cura.Native import _cura_native_core

from cura.PrintOrderManager import PrintOrderManager
from cura import PerformanceProfiler
from cura.Scene.CuraSceneNode import CuraSceneNode

catalog = i18nCatalog("cura")


class ObjectsModel(ListModel):
    """Keep track of all objects in the project"""

    NameRole = Qt.ItemDataRole.UserRole + 1
    SelectedRole = Qt.ItemDataRole.UserRole + 2
    OutsideAreaRole = Qt.ItemDataRole.UserRole + 3
    BuilplateNumberRole = Qt.ItemDataRole.UserRole + 4
    NodeRole = Qt.ItemDataRole.UserRole + 5
    PerObjectSettingsCountRole = Qt.ItemDataRole.UserRole + 6
    MeshTypeRole = Qt.ItemDataRole.UserRole + 7
    ExtruderNumberRole = Qt.ItemDataRole.UserRole + 8

    def __init__(self, parent = None) -> None:
        super().__init__(parent)

        self.addRoleName(self.NameRole, "name")
        self.addRoleName(self.SelectedRole, "selected")
        self.addRoleName(self.OutsideAreaRole, "outside_build_area")
        self.addRoleName(self.BuilplateNumberRole, "buildplate_number")
        self.addRoleName(self.ExtruderNumberRole, "extruder_number")
        self.addRoleName(self.PerObjectSettingsCountRole, "per_object_settings_count")
        self.addRoleName(self.MeshTypeRole, "mesh_type")
        self.addRoleName(self.NodeRole, "node")

        Application.getInstance().getController().getScene().sceneChanged.connect(self._updateSceneDelayed)
        Application.getInstance().getPreferences().preferenceChanged.connect(self._updateDelayed)
        Selection.selectionChanged.connect(self._updateDelayed)

        self._update_timer = QTimer()
        self._update_timer.setInterval(200)
        self._update_timer.setSingleShot(True)
        self._update_timer.timeout.connect(self._update)

        self._build_plate_number = -1

        self._group_name_template = catalog.i18nc("@label", "Group #{group_nr}")
        self._group_name_prefix = self._group_name_template.split("#")[0]

    def setActiveBuildPlate(self, nr: int) -> None:
        if self._build_plate_number != nr:
            self._build_plate_number = nr
            self._update()

    def getNodes(self) -> List[CuraSceneNode]:
        return list(map(lambda n: n["node"], self.items))

    def _updateSceneDelayed(self, source) -> None:
        if not isinstance(source, Camera):
            self._update_timer.start()

    def _updateDelayed(self, *args) -> None:
        self._update_timer.start()

    def _update(self, *args) -> None:
        with PerformanceProfiler.measure("scene.objects_model.update"):
            self._updateMeasured(*args)

    def _updateMeasured(self, *args) -> None:
        scene_nodes = list(DepthFirstIterator(Application.getInstance().getController().getScene().getRoot()))  # type: ignore
        filter_current_build_plate = Application.getInstance().getPreferences().getValue("view/filter_current_build_plate") is True
        user_defined_print_order_enabled = PrintOrderManager.isUserDefinedPrintOrderEnabled()

        self.setItems(_cura_native_core.build_objects_model_entries_from_nodes(
            scene_nodes,
            self._group_name_prefix,
            self._build_plate_number,
            filter_current_build_plate,
            user_defined_print_order_enabled,
            Selection.isSelected,
            PrintOrderManager.initializePrintOrders if user_defined_print_order_enabled else None
        ))
