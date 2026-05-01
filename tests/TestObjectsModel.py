import pytest
import copy
from unittest.mock import patch, MagicMock

from UM.Scene.GroupDecorator import GroupDecorator
from UM.Scene.SceneNode import SceneNode
from cura.Scene.BuildPlateDecorator import BuildPlateDecorator
from cura.Scene.SliceableObjectDecorator import SliceableObjectDecorator
from cura.UI.ObjectsModel import ObjectsModel


@pytest.fixture()
def objects_model(application):
    with patch("UM.Application.Application.getInstance", MagicMock(return_value=application)):
        return ObjectsModel()


@pytest.fixture()
def group_scene_node():
    node = SceneNode()
    node.addDecorator(GroupDecorator())
    return node


@pytest.fixture()
def slicable_scene_node():
    node = SceneNode()
    node.addDecorator(SliceableObjectDecorator())
    return node

@pytest.fixture()
def application_with_mocked_scene(application):
    mocked_controller = MagicMock(name = "Controller")
    mocked_scene = MagicMock(name = "Scene")
    mocked_controller.getScene = MagicMock(return_value = mocked_scene)
    application.getController = MagicMock(return_value = mocked_controller)
    return application


def test_setActiveBuildPlate(objects_model):
    objects_model._update = MagicMock()

    objects_model.setActiveBuildPlate(12)
    assert objects_model._update.call_count == 1

    objects_model.setActiveBuildPlate(12)
    assert objects_model._update.call_count == 1


class Test_Update:
    def test_updateWithGroup(self, objects_model, application_with_mocked_scene, group_scene_node):
        application_with_mocked_scene.getController().getScene().getRoot = MagicMock(return_value = group_scene_node)
        with patch("UM.Application.Application.getInstance", MagicMock(return_value=application_with_mocked_scene)):
            objects_model._update()
            assert objects_model.items == [{
                'name': 'Group #1',
                'selected': False,
                'outside_build_area': False,
                'buildplate_number': None,
                'node': group_scene_node,
                "extruder_number": -1,
                "per_object_settings_count": 0,
                "mesh_type": ""
            }]

    def test_updateWithNonGroup(self, objects_model, application_with_mocked_scene, slicable_scene_node):
        slicable_scene_node.setName("YAY(1)")
        application_with_mocked_scene.getController().getScene().getRoot = MagicMock(return_value=slicable_scene_node)
        with patch("UM.Application.Application.getInstance", MagicMock(return_value=application_with_mocked_scene)):
            objects_model._update()
            assert objects_model.items == [{
                'name': 'YAY(1)',
                'selected': False,
                'outside_build_area': False,
                'buildplate_number': None,
                'node': slicable_scene_node,
                "extruder_number": -1,
                "per_object_settings_count": 0,
                "mesh_type": ""
            }]

    def test_updateWithNonTwoNodes(self, objects_model, application_with_mocked_scene, slicable_scene_node):
        slicable_scene_node.setName("YAY")
        copied_node = copy.deepcopy(slicable_scene_node)
        copied_node.setParent(slicable_scene_node)
        application_with_mocked_scene.getController().getScene().getRoot = MagicMock(return_value=slicable_scene_node)
        with patch("UM.Application.Application.getInstance", MagicMock(return_value=application_with_mocked_scene)):
            objects_model._update()
            assert objects_model.items == [{
                'name': 'YAY',
                'selected': False,
                'outside_build_area': False,
                'buildplate_number': None,
                'node': slicable_scene_node,
                "extruder_number": -1,
                "per_object_settings_count": 0,
                "mesh_type": ""
            }, {
                'name': 'YAY(1)',
                'selected': False,
                'outside_build_area': False,
                'buildplate_number': None,
                'node': copied_node,
                "extruder_number": -1,
                "per_object_settings_count": 0,
                "mesh_type": ""
            }]

    def test_updateWithNonTwoGroups(self, objects_model, application_with_mocked_scene, group_scene_node):
        group_scene_node.setName("Group #1")
        copied_node = copy.deepcopy(group_scene_node)
        copied_node.setParent(group_scene_node)
        application_with_mocked_scene.getController().getScene().getRoot = MagicMock(return_value=group_scene_node)
        with patch("UM.Application.Application.getInstance", MagicMock(return_value=application_with_mocked_scene)):
            objects_model._update()
            assert objects_model.items == [{
                'name': 'Group #1',
                'selected': False,
                'outside_build_area': False,
                'buildplate_number': None,
                'node': group_scene_node,
                "extruder_number": -1,
                "per_object_settings_count": 0,
                "mesh_type": ""
            }]

    def test_updateOutsideBuildplate(self, objects_model, application_with_mocked_scene, group_scene_node):
        group_scene_node.setName("Group")
        group_scene_node.isOutsideBuildArea = MagicMock(return_value = True)
        application_with_mocked_scene.getController().getScene().getRoot = MagicMock(return_value=group_scene_node)
        with patch("UM.Application.Application.getInstance", MagicMock(return_value=application_with_mocked_scene)):
            objects_model._update()
            assert objects_model.items == [{
                'name': 'Group',
                'selected': False,
                'outside_build_area': True,
                'buildplate_number': None,
                'node': group_scene_node,
                "extruder_number": -1,
                "per_object_settings_count": 0,
                "mesh_type": ""
            }]

    def test_filtering_excludes_node_without_buildplate_on_plate_zero(self, objects_model, application_with_mocked_scene, slicable_scene_node):
        mocked_preferences = MagicMock(name="preferences")
        mocked_preferences.getValue = MagicMock(return_value = True)
        application_with_mocked_scene.getPreferences = MagicMock(return_value = mocked_preferences)
        objects_model._build_plate_number = 0
        application_with_mocked_scene.getController().getScene().getRoot = MagicMock(return_value=slicable_scene_node)

        with patch("UM.Application.Application.getInstance", MagicMock(return_value=application_with_mocked_scene)):
            objects_model._update()

        assert objects_model.items == []

    def test_filtering_excludes_non_integer_buildplate_on_plate_zero(self, objects_model, application_with_mocked_scene, slicable_scene_node):
        mocked_preferences = MagicMock(name="preferences")
        mocked_preferences.getValue = MagicMock(return_value = True)
        application_with_mocked_scene.getPreferences = MagicMock(return_value = mocked_preferences)
        objects_model._build_plate_number = 0
        original_call_decoration = slicable_scene_node.callDecoration

        def call_decoration(name):
            if name == "getBuildPlateNumber":
                return "0"
            return original_call_decoration(name)

        slicable_scene_node.callDecoration = MagicMock(side_effect = call_decoration)
        application_with_mocked_scene.getController().getScene().getRoot = MagicMock(return_value=slicable_scene_node)

        with patch("UM.Application.Application.getInstance", MagicMock(return_value=application_with_mocked_scene)):
            objects_model._update()

        assert objects_model.items == []

    def test_malformed_group_number_is_treated_as_custom_name(self, objects_model, application_with_mocked_scene, group_scene_node):
        group_scene_node.setName("Group #draft")
        application_with_mocked_scene.getController().getScene().getRoot = MagicMock(return_value=group_scene_node)

        with patch("UM.Application.Application.getInstance", MagicMock(return_value=application_with_mocked_scene)):
            objects_model._update()

        assert objects_model.items[0]["name"] == "Group #draft"

    def test_duplicate_rename_uses_first_name_bucket_type(self, objects_model, application_with_mocked_scene):
        root = SceneNode()
        first_model = SceneNode()
        first_model.addDecorator(SliceableObjectDecorator())
        first_model.setName("Thing")
        first_model.setParent(root)
        custom_group = SceneNode()
        custom_group.addDecorator(GroupDecorator())
        custom_group.setName("Thing")
        custom_group.setParent(root)
        application_with_mocked_scene.getController().getScene().getRoot = MagicMock(return_value=root)

        with patch("UM.Application.Application.getInstance", MagicMock(return_value=application_with_mocked_scene)):
            objects_model._update()

        assert [item["name"] for item in objects_model.items] == ["Thing", "Thing(1)"]

    def test_oversized_numbered_name_is_treated_as_custom_name(self, objects_model, application_with_mocked_scene, slicable_scene_node):
        slicable_scene_node.setName("part(999999999999999999999999)")
        application_with_mocked_scene.getController().getScene().getRoot = MagicMock(return_value=slicable_scene_node)

        with patch("UM.Application.Application.getInstance", MagicMock(return_value=application_with_mocked_scene)):
            objects_model._update()

        assert objects_model.items[0]["name"] == "part(999999999999999999999999)"

    def test_node_accessor_errors_propagate_from_native_update(self, objects_model, application_with_mocked_scene, slicable_scene_node):
        slicable_scene_node.getName = MagicMock(side_effect = RuntimeError("name failed"))
        application_with_mocked_scene.getController().getScene().getRoot = MagicMock(return_value=slicable_scene_node)

        with patch("UM.Application.Application.getInstance", MagicMock(return_value=application_with_mocked_scene)), \
                pytest.raises(RuntimeError, match="name failed"):
            objects_model._update()

    def test_parent_accessor_errors_propagate_from_native_update(self, objects_model, application_with_mocked_scene, slicable_scene_node):
        slicable_scene_node.getParent = MagicMock(side_effect = RuntimeError("parent failed"))
        application_with_mocked_scene.getController().getScene().getRoot = MagicMock(return_value=slicable_scene_node)

        with patch("UM.Application.Application.getInstance", MagicMock(return_value=application_with_mocked_scene)), \
                pytest.raises(RuntimeError, match="parent failed"):
            objects_model._update()

    def test_outside_build_area_lookup_errors_propagate_from_native_update(self, objects_model, application_with_mocked_scene):
        class BrokenOutsideBuildAreaNode(SceneNode):
            @property
            def isOutsideBuildArea(self):
                raise RuntimeError("outside lookup failed")

        node = BrokenOutsideBuildAreaNode()
        node.addDecorator(SliceableObjectDecorator())
        node.setName("A")
        application_with_mocked_scene.getController().getScene().getRoot = MagicMock(return_value=node)

        with patch("UM.Application.Application.getInstance", MagicMock(return_value=application_with_mocked_scene)), \
                pytest.raises(RuntimeError, match="outside lookup failed"):
            objects_model._update()

    def test_optional_mesh_decoration_truth_errors_propagate_from_native_update(self, objects_model, application_with_mocked_scene, slicable_scene_node):
        class BrokenTruth:
            def __bool__(self):
                raise RuntimeError("support mesh truth failed")

        original_call_decoration = slicable_scene_node.callDecoration

        def call_decoration(name):
            if name == "isSupportMesh":
                return BrokenTruth()
            return original_call_decoration(name)

        slicable_scene_node.callDecoration = MagicMock(side_effect = call_decoration)
        application_with_mocked_scene.getController().getScene().getRoot = MagicMock(return_value=slicable_scene_node)

        with patch("UM.Application.Application.getInstance", MagicMock(return_value=application_with_mocked_scene)), \
                pytest.raises(RuntimeError, match="support mesh truth failed"):
            objects_model._update()

    def test_skipped_nodes_do_not_read_optional_object_fields(self, objects_model, application_with_mocked_scene):
        skipped_node = SceneNode()
        skipped_node.getName = MagicMock(side_effect = RuntimeError("name should not be read"))
        application_with_mocked_scene.getController().getScene().getRoot = MagicMock(return_value=skipped_node)

        with patch("UM.Application.Application.getInstance", MagicMock(return_value=application_with_mocked_scene)):
            objects_model._update()

        assert objects_model.items == []

    def test_print_order_initializes_only_handled_nodes(self, objects_model, application_with_mocked_scene, slicable_scene_node):
        skipped_child = SceneNode()
        skipped_child.setParent(slicable_scene_node)
        buildplate_decorator = BuildPlateDecorator()
        buildplate_decorator.setBuildPlateNumber(-1)
        slicable_scene_node.addDecorator(buildplate_decorator)
        slicable_scene_node.printOrder = 0
        skipped_child.printOrder = 0
        application_with_mocked_scene.getController().getScene().getRoot = MagicMock(return_value=slicable_scene_node)

        def initialize(nodes):
            assert nodes == [slicable_scene_node]
            nodes[0].printOrder = 1

        with patch("UM.Application.Application.getInstance", MagicMock(return_value=application_with_mocked_scene)), \
                patch("cura.UI.ObjectsModel.PrintOrderManager.isUserDefinedPrintOrderEnabled", MagicMock(return_value=True)), \
                patch("cura.UI.ObjectsModel.PrintOrderManager.initializePrintOrders", MagicMock(side_effect=initialize)) as initialize_mock:
            objects_model._update()

        initialize_mock.assert_called_once()
        assert objects_model.items[0]["name"] == "1. " + slicable_scene_node.getName()

    def test_print_order_initializes_in_scene_discovery_order(self, objects_model, application_with_mocked_scene, slicable_scene_node):
        child = SceneNode()
        child.addDecorator(SliceableObjectDecorator())
        child.setParent(slicable_scene_node)
        slicable_scene_node.setName("B")
        child.setName("A")
        slicable_scene_node.printOrder = 0
        child.printOrder = 0
        application_with_mocked_scene.getController().getScene().getRoot = MagicMock(return_value=slicable_scene_node)

        def initialize(nodes):
            assert nodes == [slicable_scene_node, child]
            for index, node in enumerate(nodes, 1):
                node.printOrder = index

        with patch("UM.Application.Application.getInstance", MagicMock(return_value=application_with_mocked_scene)), \
                patch("cura.UI.ObjectsModel.PrintOrderManager.isUserDefinedPrintOrderEnabled", MagicMock(return_value=True)), \
                patch("cura.UI.ObjectsModel.PrintOrderManager.initializePrintOrders", MagicMock(side_effect=initialize)):
            objects_model._update()

        assert [item["name"] for item in objects_model.items] == ["1. B", "2. A"]

    def test_print_order_initializes_in_renamed_model_order(self, objects_model, application_with_mocked_scene, slicable_scene_node):
        other = SceneNode()
        other.addDecorator(SliceableObjectDecorator())
        duplicate = SceneNode()
        duplicate.addDecorator(SliceableObjectDecorator())
        other.setParent(slicable_scene_node)
        duplicate.setParent(slicable_scene_node)
        slicable_scene_node.setName("A")
        other.setName("B")
        duplicate.setName("A")
        slicable_scene_node.printOrder = 0
        other.printOrder = 0
        duplicate.printOrder = 0
        application_with_mocked_scene.getController().getScene().getRoot = MagicMock(return_value=slicable_scene_node)

        def initialize(nodes):
            assert nodes == [slicable_scene_node, duplicate, other]
            for index, node in enumerate(nodes, 1):
                node.printOrder = index

        with patch("UM.Application.Application.getInstance", MagicMock(return_value=application_with_mocked_scene)), \
                patch("cura.UI.ObjectsModel.PrintOrderManager.isUserDefinedPrintOrderEnabled", MagicMock(return_value=True)), \
                patch("cura.UI.ObjectsModel.PrintOrderManager.initializePrintOrders", MagicMock(side_effect=initialize)):
            objects_model._update()

        assert [item["name"] for item in objects_model.items] == ["1. A", "2. A(1)", "3. B"]

    def test_print_order_accessor_failure_is_propagated(self, objects_model, application_with_mocked_scene):
        class BrokenPrintOrderNode(SceneNode):
            @property
            def printOrder(self):
                raise RuntimeError("broken print order")

        node = BrokenPrintOrderNode()
        node.addDecorator(SliceableObjectDecorator())
        node.setName("A")
        application_with_mocked_scene.getController().getScene().getRoot = MagicMock(return_value=node)

        with patch("UM.Application.Application.getInstance", MagicMock(return_value=application_with_mocked_scene)), \
                patch("cura.UI.ObjectsModel.PrintOrderManager.isUserDefinedPrintOrderEnabled", MagicMock(return_value=True)), \
                patch("cura.UI.ObjectsModel.PrintOrderManager.initializePrintOrders", MagicMock(return_value=None)), \
                pytest.raises(RuntimeError):
            objects_model._update()

    def test_duplicate_print_orders_keep_scene_discovery_order(self, objects_model, application_with_mocked_scene, slicable_scene_node):
        child = SceneNode()
        child.addDecorator(SliceableObjectDecorator())
        child.setParent(slicable_scene_node)
        slicable_scene_node.setName("B")
        child.setName("A")
        slicable_scene_node.printOrder = 7
        child.printOrder = 7
        application_with_mocked_scene.getController().getScene().getRoot = MagicMock(return_value=slicable_scene_node)

        with patch("UM.Application.Application.getInstance", MagicMock(return_value=application_with_mocked_scene)), \
                patch("cura.UI.ObjectsModel.PrintOrderManager.isUserDefinedPrintOrderEnabled", MagicMock(return_value=True)):
            objects_model._update()

        assert [item["name"] for item in objects_model.items] == ["7. B", "7. A"]

    def test_duplicate_print_orders_keep_renamed_model_order(self, objects_model, application_with_mocked_scene, slicable_scene_node):
        other = SceneNode()
        other.addDecorator(SliceableObjectDecorator())
        duplicate = SceneNode()
        duplicate.addDecorator(SliceableObjectDecorator())
        other.setParent(slicable_scene_node)
        duplicate.setParent(slicable_scene_node)
        slicable_scene_node.setName("A")
        other.setName("B")
        duplicate.setName("A")
        slicable_scene_node.printOrder = 7
        other.printOrder = 7
        duplicate.printOrder = 7
        application_with_mocked_scene.getController().getScene().getRoot = MagicMock(return_value=slicable_scene_node)

        with patch("UM.Application.Application.getInstance", MagicMock(return_value=application_with_mocked_scene)), \
                patch("cura.UI.ObjectsModel.PrintOrderManager.isUserDefinedPrintOrderEnabled", MagicMock(return_value=True)):
            objects_model._update()

        assert [item["name"] for item in objects_model.items] == ["7. A", "7. A(1)", "7. B"]
