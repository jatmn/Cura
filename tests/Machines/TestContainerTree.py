# Copyright (c) 2019 Ultimaker B.V.
# Cura is released under the terms of the LGPLv3 or higher.

from unittest.mock import patch, MagicMock
import pytest
from cura.Machines.ContainerTree import ContainerTree
from cura.Settings.GlobalStack import GlobalStack


def createMockedStack(definition_id: str):
    result = MagicMock(spec = GlobalStack)
    result.definition.getId = MagicMock(return_value = definition_id)

    extruder_left_mock = MagicMock()
    extruder_left_mock.variant.getName = MagicMock(return_value = definition_id + "_left_variant_name")
    extruder_left_mock.material.getMetaDataEntry = MagicMock(return_value = definition_id + "_left_material_base_file")
    extruder_left_mock.isEnabled = True
    extruder_right_mock = MagicMock()
    extruder_right_mock.variant.getName = MagicMock(return_value = definition_id + "_right_variant_name")
    extruder_right_mock.material.getMetaDataEntry = MagicMock(return_value = definition_id + "_right_material_base_file")
    extruder_right_mock.isEnabled = True
    extruder_list = [extruder_left_mock, extruder_right_mock]
    result.extruderList = extruder_list
    return result


@pytest.fixture
def container_registry():
    result = MagicMock()
    result.findContainerStacks = MagicMock(return_value = [createMockedStack("machine_1"), createMockedStack("machine_2")])
    result.findContainersMetadata = lambda id: [{"id": id}] if id in {"machine_1", "machine_2"} else []
    result.containerAdded = MagicMock(connect = MagicMock())
    result.containerRemoved = MagicMock(connect = MagicMock())
    result.containerMetaDataChanged = MagicMock(connect = MagicMock())
    return result

@pytest.fixture
def application():
    app = MagicMock(getGlobalContainerStack = MagicMock(return_value = createMockedStack("current_global_stack")))
    app.initializationFinished = MagicMock(connect = MagicMock())
    return app


@pytest.fixture
def native_tree():
    tree = MagicMock()
    cached = set()
    cloned_nodes = {}

    def get_machine_node(definition_id):
        cached.add(definition_id)
        return MagicMock()

    def clone_machine_node(definition_id):
        cached.add(definition_id)
        if definition_id not in cloned_nodes:
            cloned_nodes[definition_id] = MagicMock()
        return cloned_nodes[definition_id]

    def invalidate_all():
        cached.clear()
        cloned_nodes.clear()

    def remove_container(_container_id):
        cached.clear()
        cloned_nodes.clear()

    def update_container_metadata(_container_id):
        cached.clear()
        cloned_nodes.clear()

    tree.getMachineNode.side_effect = get_machine_node
    tree.cloneMachineNode.side_effect = clone_machine_node
    tree._cloned_nodes = cloned_nodes
    tree.invalidateAll.side_effect = invalidate_all
    tree.onContainerRemoved.side_effect = remove_container
    tree.onContainerMetaDataChanged.side_effect = update_container_metadata
    tree.containsMachineDefinition.side_effect = lambda definition_id: definition_id in {"machine_1", "machine_2", "current_global_stack"}
    tree.isMachineCached.side_effect = lambda definition_id: definition_id in cached
    tree.getCurrentQualityGroups = MagicMock(return_value = {"normal": MagicMock()})
    tree.getCurrentQualityChangesGroups = MagicMock(return_value = [MagicMock(name = "Draft")])
    return tree


def test_containerTreeInit(container_registry, native_tree, application):
    with patch("UM.Settings.ContainerRegistry.ContainerRegistry.getInstance", MagicMock(return_value = container_registry)):
        with patch("cura.Machines.ContainerTree._container_registry.ContainerTree.instance", MagicMock(return_value = native_tree)):
            with patch("cura.CuraApplication.CuraApplication.getInstance", MagicMock(return_value = application)):
                container_tree = ContainerTree()

        assert "machine_1" in container_tree.machines
        assert "machine_2" in container_tree.machines
        assert not container_tree.machines.is_loaded("machine_1")
        assert not container_tree.machines.is_loaded("machine_2")


def test_onStartupFinished_keeps_machine_nodes_lazy(container_registry, native_tree, application):
    with patch("UM.Settings.ContainerRegistry.ContainerRegistry.getInstance", MagicMock(return_value = container_registry)):
        with patch("cura.Machines.ContainerTree._container_registry.ContainerTree.instance", MagicMock(return_value = native_tree)):
            with patch("cura.CuraApplication.CuraApplication.getInstance", MagicMock(return_value = application)):
                container_tree = ContainerTree()

    container_tree._onStartupFinished()

    assert not container_tree.machines.is_loaded("machine_1")
    assert not container_tree.machines.is_loaded("machine_2")


def test_getCurrentQualityGroupsNoGlobalStack(container_registry, native_tree):
    with patch("UM.Settings.ContainerRegistry.ContainerRegistry.getInstance", MagicMock(return_value = container_registry)):
        app = MagicMock(getGlobalContainerStack = MagicMock(return_value = None))
        app.initializationFinished = MagicMock(connect = MagicMock())
        with patch("cura.Machines.ContainerTree._container_registry.ContainerTree.instance", MagicMock(return_value = native_tree)):
            with patch("cura.CuraApplication.CuraApplication.getInstance", MagicMock(return_value = app)):
                container_tree = ContainerTree()
                result = container_tree.getCurrentQualityGroups()

    assert len(result) == 0


def test_getCurrentQualityGroups(container_registry, native_tree, application):
    with patch("UM.Settings.ContainerRegistry.ContainerRegistry.getInstance", MagicMock(return_value = container_registry)):
        with patch("cura.Machines.ContainerTree._container_registry.ContainerTree.instance", MagicMock(return_value = native_tree)):
            with patch("cura.CuraApplication.CuraApplication.getInstance", MagicMock(return_value = application)):
                container_tree = ContainerTree()
                result = container_tree.getCurrentQualityGroups()

    native_tree.getCurrentQualityGroups.assert_called_once_with()
    assert result == native_tree.getCurrentQualityGroups.return_value


def test_getCurrentQualityChangesGroupsNoGlobalStack(container_registry, native_tree):
    with patch("UM.Settings.ContainerRegistry.ContainerRegistry.getInstance", MagicMock(return_value = container_registry)):
        app = MagicMock(getGlobalContainerStack = MagicMock(return_value = None))
        app.initializationFinished = MagicMock(connect = MagicMock())
        with patch("cura.Machines.ContainerTree._container_registry.ContainerTree.instance", MagicMock(return_value = native_tree)):
            with patch("cura.CuraApplication.CuraApplication.getInstance", MagicMock(return_value = app)):
                container_tree = ContainerTree()
                result = container_tree.getCurrentQualityChangesGroups()

    assert len(result) == 0


def test_getCurrentQualityChangesGroups(container_registry, native_tree, application):
    with patch("UM.Settings.ContainerRegistry.ContainerRegistry.getInstance", MagicMock(return_value = container_registry)):
        with patch("cura.Machines.ContainerTree._container_registry.ContainerTree.instance", MagicMock(return_value = native_tree)):
            with patch("cura.CuraApplication.CuraApplication.getInstance", MagicMock(return_value = application)):
                container_tree = ContainerTree()
                result = container_tree.getCurrentQualityChangesGroups()

    native_tree.getCurrentQualityChangesGroups.assert_called_once_with()
    assert result == native_tree.getCurrentQualityChangesGroups.return_value


def test_machine_node_lookup_primes_native_cache(container_registry, native_tree, application):
    with patch("UM.Settings.ContainerRegistry.ContainerRegistry.getInstance", MagicMock(return_value = container_registry)):
        with patch("cura.Machines.ContainerTree._container_registry.ContainerTree.instance", MagicMock(return_value = native_tree)):
            with patch("cura.CuraApplication.CuraApplication.getInstance", MagicMock(return_value = application)):
                container_tree = ContainerTree()
                machine_node = container_tree.machines["machine_1"]

    assert machine_node is native_tree._cloned_nodes["machine_1"]
    native_tree.cloneMachineNode.assert_called_once_with("machine_1")
    assert container_tree.machines.is_loaded("machine_1")


def test_machine_node_lookup_rebuilds_after_native_invalidation(container_registry, native_tree, application):
    first_machine_node = MagicMock()
    second_machine_node = MagicMock()

    with patch("UM.Settings.ContainerRegistry.ContainerRegistry.getInstance", MagicMock(return_value = container_registry)):
        with patch("cura.Machines.ContainerTree._container_registry.ContainerTree.instance", MagicMock(return_value = native_tree)):
            with patch("cura.CuraApplication.CuraApplication.getInstance", MagicMock(return_value = application)):
                native_tree.cloneMachineNode.side_effect = [first_machine_node, second_machine_node]
                container_tree = ContainerTree()

                original = container_tree.machines["machine_1"]
                assert original is first_machine_node
                assert container_tree.machines.is_loaded("machine_1")

                container_tree._onContainerAdded(MagicMock())

                assert not container_tree.machines.is_loaded("machine_1")

                refreshed = container_tree.machines["machine_1"]
                assert refreshed is second_machine_node

    assert native_tree.cloneMachineNode.call_count == 2


def test_material_add_emits_materials_changed_for_loaded_machine(container_registry, native_tree, application):
    with patch("UM.Settings.ContainerRegistry.ContainerRegistry.getInstance", MagicMock(return_value = container_registry)):
        with patch("cura.Machines.ContainerTree._container_registry.ContainerTree.instance", MagicMock(return_value = native_tree)):
            with patch("cura.CuraApplication.CuraApplication.getInstance", MagicMock(return_value = application)):
                container_tree = ContainerTree()

    variant_node = MagicMock()
    variant_node.container_id = "variant_1"
    variant_node.materials = {}

    machine_node = MagicMock()
    machine_node.container_id = "machine_1"
    machine_node.has_variants = True
    machine_node.variants = {"Variant One": variant_node}
    container_tree.machines._machines["machine_1"] = machine_node
    container_tree.materialsChanged.emit = MagicMock()

    material_container = MagicMock()
    material_container.getMetaDataEntry.side_effect = lambda key: {
        "type": "material",
        "definition": "fdmprinter",
        "variant_name": "Variant One",
        "base_file": "material_1"
    }.get(key)
    material_container.getId = MagicMock(return_value = "material_1")

    container_tree._onContainerAdded(material_container)

    emitted_material = container_tree.materialsChanged.emit.call_args.args[0]
    assert emitted_material.variant.container_id == "variant_1"
    assert emitted_material.variant.machine.container_id == "machine_1"
