# Copyright (c) 2021 Ultimaker B.V.
# Cura is released under the terms of the LGPLv3 or higher.

from typing import TYPE_CHECKING

from UM.Settings.SettingFunction import SettingFunction

if TYPE_CHECKING:
    from cura.Machines.QualityGroup import QualityGroup

layer_height_unit = ""


def fetchLayerHeight(quality_group: "QualityGroup") -> float:
    from cura.CuraApplication import CuraApplication
    global_stack = CuraApplication.getInstance().getMachineManager().activeMachine

    default_layer_height = global_stack.definition.getProperty("layer_height", "value")

    # Prefer the global quality profile, but fall back to an extruder quality profile when the
    # synthesized group uses empty_quality globally and only real per-extruder qualities exist.
    container = None
    if quality_group.node_for_global is not None:
        container = quality_group.node_for_global.container

    if (container is None or not container.hasProperty("layer_height", "value")) and quality_group.nodes_for_extruders:
        for node in quality_group.nodes_for_extruders.values():
            candidate_container = node.container
            if candidate_container and candidate_container.hasProperty("layer_height", "value"):
                container = candidate_container
                break

    layer_height = default_layer_height
    if container and container.hasProperty("layer_height", "value"):
        layer_height = container.getProperty("layer_height", "value")
    else:
        # Look for layer_height in the GlobalStack from material -> definition
        container = global_stack.definition
        if container and container.hasProperty("layer_height", "value"):
            layer_height = container.getProperty("layer_height", "value")

    if isinstance(layer_height, SettingFunction):
        layer_height = layer_height(global_stack)

    return round(float(layer_height), 3)
