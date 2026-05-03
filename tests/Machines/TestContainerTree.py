# Copyright (c) 2019 Ultimaker B.V.
# Cura is released under the terms of the LGPLv3 or higher.

from unittest.mock import patch, MagicMock
import pytest
from PyQt6.QtCore import QObject
from cura.Machines.ContainerTree import ContainerTree
from cura.Machines.QualityChangesGroup import QualityChangesGroup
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
    class MockApplication(QObject):
        def __init__(self):
            super().__init__()
            self._global_container_stack = createMockedStack("current_global_stack")
            self.initializationFinished = MagicMock(connect = MagicMock())

        def getGlobalContainerStack(self):
            return self._global_container_stack

    app = MockApplication()
    return app


@pytest.fixture
def native_tree():
    tree = MagicMock()
    cloned_nodes = {}
    known_machines = {"machine_1", "machine_2", "current_global_stack"}

    machine_map = MagicMock()

    def get_machine_node(definition_id):
        return MagicMock()

    def clone_machine_node(definition_id):
        return MagicMock()

    def get_cloned_machine_node(definition_id):
        if definition_id not in cloned_nodes:
            cloned_nodes[definition_id] = tree.cloneMachineNode(definition_id)
        return cloned_nodes[definition_id]

    def invalidate_all():
        cloned_nodes.clear()

    def add_container(_container_id):
        cloned_nodes.clear()

    def remove_container(_container_id):
        cloned_nodes.clear()

    def update_container_metadata(_container_id):
        cloned_nodes.clear()

    tree.getMachineNode.side_effect = get_machine_node
    tree.cloneMachineNode.side_effect = clone_machine_node
    tree._cloned_nodes = cloned_nodes
    tree.invalidateAll.side_effect = invalidate_all
    tree.onContainerAdded.side_effect = add_container
    tree.onContainerRemoved.side_effect = remove_container
    tree.onContainerMetaDataChanged.side_effect = update_container_metadata
    tree.containsMachineDefinition.side_effect = lambda definition_id: definition_id in known_machines
    tree.isMachineCached.side_effect = lambda definition_id: definition_id in cloned_nodes
    tree.loadedMachineValues.side_effect = lambda: list(cloned_nodes.values())
    tree.getCurrentQualityGroups = MagicMock(return_value = {"normal": MagicMock()})
    native_quality_changes_group = MagicMock()
    native_quality_changes_group.name = "Draft"
    native_quality_changes_group.quality_type = "draft"
    native_quality_changes_group.intent_category = "engineering"
    native_quality_changes_group.is_available = True
    native_quality_changes_group.metadata_for_global = {"id": "draft_global"}
    native_quality_changes_group.metadata_per_extruder = {0: {"id": "draft_extruder_0"}}
    tree._native_quality_changes_group = native_quality_changes_group
    tree.getCurrentQualityChangesGroups = MagicMock(return_value = [native_quality_changes_group])
    machine_map.__contains__.side_effect = lambda definition_id: definition_id in known_machines
    machine_map.__getitem__.side_effect = get_cloned_machine_node
    machine_map.get.side_effect = lambda definition_id, default = None: get_cloned_machine_node(definition_id) if definition_id in known_machines else default
    machine_map.is_loaded.side_effect = lambda definition_id: definition_id in cloned_nodes
    machine_map.clear.side_effect = invalidate_all
    tree.machines = machine_map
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
                repeated_result = container_tree.getCurrentQualityChangesGroups()

    assert native_tree.getCurrentQualityChangesGroups.call_count == 2
    assert len(result) == 1
    assert isinstance(result[0], QualityChangesGroup)
    assert result[0].name == "Draft"
    assert result[0].quality_type == "draft"
    assert result[0].intent_category == "engineering"
    assert result[0].parent() is application
    assert result[0].is_available is True
    assert result[0].metadata_for_global is native_tree._native_quality_changes_group.metadata_for_global
    assert result[0].metadata_per_extruder is native_tree._native_quality_changes_group.metadata_per_extruder
    assert result[0].metadata_per_extruder[0] is native_tree._native_quality_changes_group.metadata_per_extruder[0]
    assert result[0].metadata_for_global == {"id": "draft_global"}
    assert result[0].metadata_per_extruder == {0: {"id": "draft_extruder_0"}}
    assert repeated_result[0] is result[0]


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
    created_nodes = iter([first_machine_node, second_machine_node])

    def clone_machine_node(_definition_id):
        return next(created_nodes)

    def clear_loaded_nodes(_container_id):
        native_tree._cloned_nodes.clear()

    with patch("UM.Settings.ContainerRegistry.ContainerRegistry.getInstance", MagicMock(return_value = container_registry)):
        with patch("cura.Machines.ContainerTree._container_registry.ContainerTree.instance", MagicMock(return_value = native_tree)):
            with patch("cura.CuraApplication.CuraApplication.getInstance", MagicMock(return_value = application)):
                native_tree.cloneMachineNode.side_effect = clone_machine_node
                native_tree.onContainerAdded.side_effect = clear_loaded_nodes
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
    native_tree.loadedMachineValues.side_effect = lambda: [machine_node]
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
