# Copyright (c) 2020 Ultimaker B.V.
# Cura is released under the terms of the LGPLv3 or higher.
from typing import List, TYPE_CHECKING

from PyQt6.QtCore import Qt

from UM.Qt.ListModel import ListModel
from UM.i18n import i18nCatalog
from cura.Native import _cura_native_core
from cura.PrintOrderManager import PrintOrderManager
from cura import PerformanceProfiler

if TYPE_CHECKING:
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
        _cura_native_core.objects_model_initialize(self)

    def setActiveBuildPlate(self, nr: int) -> None:
        _cura_native_core.objects_model_set_active_build_plate(self, nr)

    def getNodes(self) -> List["CuraSceneNode"]:
        return _cura_native_core.objects_model_get_nodes(self)

    def _updateSceneDelayed(self, source) -> None:
        _cura_native_core.objects_model_on_scene_changed(self, source)

    def _updateDelayed(self, *args) -> None:
        _cura_native_core.objects_model_schedule_update(self)

    def _update(self, *args) -> None:
        with PerformanceProfiler.measure("scene.objects_model.update"):
            self._updateMeasured(*args)

    def _updateMeasured(self, *args) -> None:
        _cura_native_core.objects_model_update(self)
