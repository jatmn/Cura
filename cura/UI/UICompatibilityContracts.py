# Copyright (c) 2026 UltiMaker
# Cura is released under the terms of the LGPLv3 or higher.

from dataclasses import dataclass
from typing import Dict, Tuple


@dataclass(frozen = True)
class UIModelCompatibilityContract:
    model: str
    phase1_metric: str
    roles: Tuple[str, ...]
    properties: Tuple[str, ...]
    signals: Tuple[str, ...]
    plugin_surface: str
    compatibility_wrapper: str


SETTING_VISIBILITY_PRESETS_CONTRACT = UIModelCompatibilityContract(
    model = "cura.Machines.Models.SettingVisibilityPresetsModel.SettingVisibilityPresetsModel",
    phase1_metric = "startup.run.setting_visibility_presets_model",
    roles = (),
    properties = ("items", "activePreset", "setActivePreset(str)"),
    signals = ("onItemsChanged", "activePresetChanged"),
    plugin_surface = "QML menus and preferences pages consume the Python QObject property wrapper",
    compatibility_wrapper = "SettingVisibilityPresetsModel remains the QObject/QML-facing wrapper around preset storage"
)


OBJECTS_MODEL_CONTRACT = UIModelCompatibilityContract(
    model = "cura.UI.ObjectsModel.ObjectsModel",
    phase1_metric = "scene.objects_model.update",
    roles = (
        "name",
        "selected",
        "outside_build_area",
        "buildplate_number",
        "extruder_number",
        "per_object_settings_count",
        "mesh_type",
        "node"
    ),
    properties = (),
    signals = ("itemsChanged",),
    plugin_surface = "plugins continue to receive Python SceneNode objects through the node role",
    compatibility_wrapper = "existing ObjectsModel Python ListModel remains the QML/plugin-facing wrapper"
)


UI_MODEL_COMPATIBILITY_CONTRACTS: Dict[str, UIModelCompatibilityContract] = {
    SETTING_VISIBILITY_PRESETS_CONTRACT.model: SETTING_VISIBILITY_PRESETS_CONTRACT,
    OBJECTS_MODEL_CONTRACT.model: OBJECTS_MODEL_CONTRACT
}
