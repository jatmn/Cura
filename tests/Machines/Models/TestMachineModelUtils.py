from types import SimpleNamespace
from unittest.mock import MagicMock, patch

from cura.Machines.Models.MachineModelUtils import fetchLayerHeight


def test_fetchLayerHeight_uses_extruder_quality_when_global_quality_is_empty():
    global_stack = SimpleNamespace(
        definition = MagicMock(getProperty = MagicMock(return_value = 0.3))
    )
    machine_manager = SimpleNamespace(activeMachine = global_stack)
    application = SimpleNamespace(getMachineManager = MagicMock(return_value = machine_manager))

    empty_global_container = MagicMock()
    empty_global_container.hasProperty = MagicMock(return_value = False)

    extruder_quality_container = MagicMock()
    extruder_quality_container.hasProperty = MagicMock(return_value = True)
    extruder_quality_container.getProperty = MagicMock(return_value = 0.12)

    quality_group = SimpleNamespace(
        node_for_global = SimpleNamespace(container = empty_global_container),
        nodes_for_extruders = {0: SimpleNamespace(container = extruder_quality_container)}
    )

    with patch("cura.CuraApplication.CuraApplication.getInstance", MagicMock(return_value = application)):
        assert fetchLayerHeight(quality_group) == 0.12
