# Copyright (c) 2018 Ultimaker B.V.
# Cura is released under the terms of the LGPLv3 or higher.

from typing import Optional, List

from PyQt6.QtCore import pyqtProperty, pyqtSignal, pyqtSlot, QObject

from UM.Preferences import Preferences

from UM.i18n import i18nCatalog
from cura.Native import _cura_native_core
from cura.Settings.SettingVisibilityPreset import SettingVisibilityPreset

catalog = i18nCatalog("cura")


class SettingVisibilityPresetsModel(QObject):
    onItemsChanged = pyqtSignal()
    activePresetChanged = pyqtSignal()

    Version = 2

    def __init__(self, preferences: Preferences, parent = None) -> None:
        super().__init__(parent)
        _cura_native_core.setting_visibility_model_initialize(self, preferences)

    def getVisibilityPresetById(self, item_id: str) -> Optional[SettingVisibilityPreset]:
        return _cura_native_core.setting_visibility_model_get_preset_by_id(self, item_id)

    @pyqtProperty("QVariantList", notify = onItemsChanged)
    def items(self) -> List[SettingVisibilityPreset]:
        return _cura_native_core.setting_visibility_model_get_items(self)

    @pyqtSlot(str)
    def setActivePreset(self, preset_id: str) -> None:
        _cura_native_core.setting_visibility_model_set_active_preset(self, preset_id)

    @pyqtProperty(str, notify = activePresetChanged)
    def activePreset(self) -> str:
        return _cura_native_core.setting_visibility_model_get_active_preset(self)

    def _onPreferencesChanged(self, name: str) -> None:
        _cura_native_core.setting_visibility_model_on_preferences_changed(self, name)
