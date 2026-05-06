from contextlib import contextmanager
import importlib
import numpy
import pytest
import sys
from unittest.mock import MagicMock, patch
import pyArcus as Arcus

from UM.Job import Job

from cura.Native import _cura_native_core
from cura.Layer import Layer
from cura.LayerData import LayerData
from cura.LayerDataBuilder import LayerDataBuilder
from cura.LayerPolygon import LayerPolygon
import cura.Scene.ConvexHullDecorator as ConvexHullDecoratorModule
from cura.Settings.SettingVisibilityPreset import SettingVisibilityPreset
import plugins.AMFReader as AMFReaderPluginModule
import plugins.CuraDrive as CuraDrivePluginModule
import plugins.CuraProfileReader as CuraProfileReaderPluginModule
import plugins.CuraProfileWriter as CuraProfileWriterPluginModule
import plugins.CuraEngineBackend as CuraEngineBackendPluginModule
import plugins.DigitalLibrary as DigitalLibraryPluginModule
import plugins.FirmwareUpdater as FirmwareUpdaterPluginModule
import plugins.FirmwareUpdateChecker as FirmwareUpdateCheckerPluginModule
import plugins.GCodeGzReader as GCodeGzReaderPluginModule
import plugins.GCodeGzWriter as GCodeGzWriterPluginModule
import plugins.GCodeProfileReader as GCodeProfileReaderPluginModule
import plugins.GCodeReader as GCodeReaderPluginModule
import plugins.GCodeWriter as GCodeWriterPluginModule
import plugins.ImageReader as ImageReaderPluginModule
import plugins.LegacyProfileReader as LegacyProfileReaderPluginModule
import plugins.MakerbotWriter as MakerbotWriterPluginModule
import plugins.Marketplace as MarketplacePluginModule
import plugins.MachineSettingsAction as MachineSettingsActionPluginModule
import plugins.MonitorStage as MonitorStagePluginModule
import plugins.ModelChecker as ModelCheckerPluginModule
import plugins.PaintTool as PaintToolPluginModule
import plugins.PerObjectSettingsTool as PerObjectSettingsToolPluginModule
import plugins.PrepareStage as PrepareStagePluginModule
import plugins.PreviewStage as PreviewStagePluginModule
import plugins.SentryLogger as SentryLoggerPluginModule
import plugins.SliceInfoPlugin as SliceInfoPluginModule
from plugins.CuraEngineBackend import CuraEngineBackend as CuraEngineBackendModule
from plugins.CuraEngineBackend import ProcessSlicedLayersJob as ProcessSlicedLayersJobModule
from plugins.CuraEngineBackend.StartSliceJob import StartJobResult, StartSliceJob
import plugins.RemovableDriveOutputDevice as RemovableDriveOutputDevicePluginModule
import plugins.SolidView as SolidViewPluginModule
import plugins.SupportEraser as SupportEraserPluginModule
import plugins.SimulationView as SimulationViewPluginModule
import plugins.TrimeshReader as TrimeshReaderPluginModule
import plugins.UM3NetworkPrinting as UM3NetworkPrintingPluginModule
import plugins.USBPrinting as USBPrintingPluginModule
import plugins.UFPReader as UFPReaderPluginModule
import plugins.UFPWriter as UFPWriterPluginModule
import plugins.UltimakerMachineActions as UltimakerMachineActionsPluginModule
import plugins.XRayView as XRayViewPluginModule
import plugins.X3DReader as X3DReaderPluginModule
from plugins.UM3NetworkPrinting.src import UM3OutputDevicePlugin as UM3OutputDevicePluginModule
from plugins.UM3NetworkPrinting.src.Cloud import CloudOutputDeviceManager as CloudOutputDeviceManagerModule
from plugins.UM3NetworkPrinting.src.Network import LocalClusterOutputDeviceManager as LocalClusterOutputDeviceManagerModule
from plugins.UM3NetworkPrinting.src.Network import ZeroConfClient as ZeroConfClientModule

ThreeMFReaderPluginModule = importlib.import_module("plugins.3MFReader")
ThreeMFWriterPluginModule = importlib.import_module("plugins.3MFWriter")
ThreeDConnexionPluginModule = importlib.import_module("plugins.3DConnexion")
VersionUpgrade21to22PluginModule = importlib.import_module("plugins.VersionUpgrade.VersionUpgrade21to22")
VersionUpgrade22to24PluginModule = importlib.import_module("plugins.VersionUpgrade.VersionUpgrade22to24")
VersionUpgrade25to26PluginModule = importlib.import_module("plugins.VersionUpgrade.VersionUpgrade25to26")
VersionUpgrade26to27PluginModule = importlib.import_module("plugins.VersionUpgrade.VersionUpgrade26to27")
VersionUpgrade27to30PluginModule = importlib.import_module("plugins.VersionUpgrade.VersionUpgrade27to30")
VersionUpgrade30to31PluginModule = importlib.import_module("plugins.VersionUpgrade.VersionUpgrade30to31")
VersionUpgrade32to33PluginModule = importlib.import_module("plugins.VersionUpgrade.VersionUpgrade32to33")
VersionUpgrade33to34PluginModule = importlib.import_module("plugins.VersionUpgrade.VersionUpgrade33to34")
VersionUpgrade34to35PluginModule = importlib.import_module("plugins.VersionUpgrade.VersionUpgrade34to35")
VersionUpgrade35to40PluginModule = importlib.import_module("plugins.VersionUpgrade.VersionUpgrade35to40")
VersionUpgrade40to41PluginModule = importlib.import_module("plugins.VersionUpgrade.VersionUpgrade40to41")
VersionUpgrade41to42PluginModule = importlib.import_module("plugins.VersionUpgrade.VersionUpgrade41to42")
VersionUpgrade42to43PluginModule = importlib.import_module("plugins.VersionUpgrade.VersionUpgrade42to43")
VersionUpgrade43to44PluginModule = importlib.import_module("plugins.VersionUpgrade.VersionUpgrade43to44")
VersionUpgrade44to45PluginModule = importlib.import_module("plugins.VersionUpgrade.VersionUpgrade44to45")
VersionUpgrade45to46PluginModule = importlib.import_module("plugins.VersionUpgrade.VersionUpgrade45to46")
VersionUpgrade460to462PluginModule = importlib.import_module("plugins.VersionUpgrade.VersionUpgrade460to462")
VersionUpgrade462to47PluginModule = importlib.import_module("plugins.VersionUpgrade.VersionUpgrade462to47")
VersionUpgrade47to48PluginModule = importlib.import_module("plugins.VersionUpgrade.VersionUpgrade47to48")
VersionUpgrade48to49PluginModule = importlib.import_module("plugins.VersionUpgrade.VersionUpgrade48to49")
VersionUpgrade49to410PluginModule = importlib.import_module("plugins.VersionUpgrade.VersionUpgrade49to410")
VersionUpgrade411to412PluginModule = importlib.import_module("plugins.VersionUpgrade.VersionUpgrade411to412")
VersionUpgrade413to50PluginModule = importlib.import_module("plugins.VersionUpgrade.VersionUpgrade413to50")
VersionUpgrade52to53PluginModule = importlib.import_module("plugins.VersionUpgrade.VersionUpgrade52to53")
VersionUpgrade53to54PluginModule = importlib.import_module("plugins.VersionUpgrade.VersionUpgrade53to54")
VersionUpgrade54to55PluginModule = importlib.import_module("plugins.VersionUpgrade.VersionUpgrade54to55")
VersionUpgrade56to57PluginModule = importlib.import_module("plugins.VersionUpgrade.VersionUpgrade56to57")
VersionUpgrade58to59PluginModule = importlib.import_module("plugins.VersionUpgrade.VersionUpgrade58to59")
VersionUpgrade59to510PluginModule = importlib.import_module("plugins.VersionUpgrade.VersionUpgrade59to510")
VersionUpgrade511to512PluginModule = importlib.import_module("plugins.VersionUpgrade.VersionUpgrade511to512")
VersionUpgrade512to513PluginModule = importlib.import_module("plugins.VersionUpgrade.VersionUpgrade512to513")


def test_cura_native_core_module_is_built_and_loaded():
    assert _cura_native_core is not None


def test_native_convex_hull_decorator_initialize_matches_python_setup():
    decorator = type("ConvexHullShell", (), {})()
    decorator._init2DConvexHullCache = MagicMock()
    decorator._onChanged = MagicMock()
    decorator._onGlobalStackChanged = MagicMock()
    decorator.createRecomputeConvexHullTimer = MagicMock()

    build_volume = MagicMock()
    build_volume.raftThicknessChanged.connect = MagicMock()
    controller = MagicMock()
    controller.toolOperationStarted.connect = MagicMock()
    controller.toolOperationStopped.connect = MagicMock()
    scene = MagicMock()
    root = object()
    scene.getRoot.return_value = root
    controller.getScene.return_value = scene

    application = MagicMock()
    application.callLater = MagicMock()
    application.getBuildVolume.return_value = build_volume
    application.getController.return_value = controller
    application.globalContainerStackChanged.connect = MagicMock()

    with patch.object(ConvexHullDecoratorModule.Application, "getInstance", return_value = application), \
            patch("cura.CuraApplication.CuraApplication.getInstance", return_value = application):
        _cura_native_core.convex_hull_decorator_initialize(decorator)

    assert decorator._convex_hull_node is None
    decorator._init2DConvexHullCache.assert_called_once_with()
    assert decorator._global_stack is None
    assert decorator._recompute_convex_hull_timer is None
    assert decorator._timer_scheduled_to_be_created is True
    assert decorator._raft_thickness == 0.0
    assert decorator._build_volume is build_volume
    assert decorator._root is root
    application.callLater.assert_called_once_with(decorator.createRecomputeConvexHullTimer)
    build_volume.raftThicknessChanged.connect.assert_called_once_with(decorator._onChanged)
    application.globalContainerStackChanged.connect.assert_called_once_with(decorator._onGlobalStackChanged)
    controller.toolOperationStarted.connect.assert_called_once_with(decorator._onChanged)
    controller.toolOperationStopped.connect.assert_called_once_with(decorator._onChanged)
    decorator._onGlobalStackChanged.assert_called_once_with()


def test_native_convex_hull_decorator_create_timer_uses_qtimer_shell():
    decorator = type("ConvexHullShell", (), {})()
    decorator.recomputeConvexHull = MagicMock()

    timeout = MagicMock()
    timeout.connect = MagicMock()
    timer = MagicMock()
    timer.timeout = timeout

    with patch.object(ConvexHullDecoratorModule, "QTimer", return_value = timer):
        _cura_native_core.convex_hull_decorator_create_timer(decorator)

    assert decorator._recompute_convex_hull_timer is timer
    timer.setInterval.assert_called_once_with(200)
    timer.setSingleShot.assert_called_once_with(True)
    timeout.connect.assert_called_once_with(decorator.recomputeConvexHull)


def test_native_convex_hull_decorator_set_node_updates_runtime_wiring():
    previous_node = MagicMock()
    previous_node.boundingBoxChanged.disconnect = MagicMock()
    node = MagicMock()
    node.boundingBoxChanged.connect = MagicMock()
    per_object_stack = MagicMock()
    per_object_stack.propertyChanged.connect = MagicMock()
    node.callDecoration.return_value = per_object_stack

    decorator = type("ConvexHullShell", (), {})()
    decorator._node = previous_node
    decorator._onChanged = MagicMock()
    decorator._onSettingValueChanged = MagicMock()

    def fake_set_node(shell, target_node):
        shell._node = target_node

    with patch("UM.Scene.SceneNodeDecorator.SceneNodeDecorator.setNode", side_effect = fake_set_node) as native_set_node:
        _cura_native_core.convex_hull_decorator_set_node(decorator, node)

    previous_node.boundingBoxChanged.disconnect.assert_called_once_with(decorator._onChanged)
    native_set_node.assert_called_once_with(decorator, node)
    node.boundingBoxChanged.connect.assert_called_once_with(decorator._onChanged)
    per_object_stack.propertyChanged.connect.assert_called_once_with(decorator._onSettingValueChanged)
    decorator._onChanged.assert_called_once_with()
    assert decorator._node is node


def test_native_convex_hull_decorator_recompute_delayed_uses_timer_or_call_later():
    timer = MagicMock()
    with_timer = type("ConvexHullShell", (), {})()
    with_timer._recompute_convex_hull_timer = timer

    _cura_native_core.convex_hull_decorator_recompute_delayed(with_timer)

    timer.start.assert_called_once_with()

    without_timer = type("ConvexHullShell", (), {})()
    without_timer._recompute_convex_hull_timer = None
    without_timer._timer_scheduled_to_be_created = False
    without_timer.createRecomputeConvexHullTimer = MagicMock()
    without_timer.recomputeConvexHullDelayed = MagicMock()
    application = MagicMock()
    application.callLater = MagicMock()

    with patch("cura.CuraApplication.CuraApplication.getInstance", return_value = application):
        _cura_native_core.convex_hull_decorator_recompute_delayed(without_timer)

    assert application.callLater.call_args_list[0].args == (without_timer.createRecomputeConvexHullTimer,)
    assert application.callLater.call_args_list[1].args == (without_timer.recomputeConvexHullDelayed,)

    class BadBool:
        def __bool__(self):
            raise RuntimeError("flag boom")

    invalid_flag = type("ConvexHullShell", (), {})()
    invalid_flag._recompute_convex_hull_timer = None
    invalid_flag._timer_scheduled_to_be_created = BadBool()

    with patch("cura.CuraApplication.CuraApplication.getInstance", return_value = application), \
            pytest.raises(RuntimeError, match = "flag boom"):
        _cura_native_core.convex_hull_decorator_recompute_delayed(invalid_flag)


def test_native_convex_hull_decorator_recompute_updates_hull_node_lifecycle():
    old_hull_node = MagicMock()
    new_hull_node = MagicMock()
    printing_area = object()
    root = object()
    node = object()

    decorator = type("ConvexHullShell", (), {})()
    decorator._node = node
    decorator._root = root
    decorator._raft_thickness = 0.4
    decorator._convex_hull_node = old_hull_node
    decorator.getPrintingArea = MagicMock(return_value = printing_area)
    decorator._ConvexHullDecorator__isDescendant = MagicMock(return_value = True)

    with patch.object(ConvexHullDecoratorModule.ConvexHullNode, "ConvexHullNode", return_value = new_hull_node) as hull_node_type:
        _cura_native_core.convex_hull_decorator_recompute(decorator)

    old_hull_node.setParent.assert_called_once_with(None)
    hull_node_type.assert_called_once_with(node, printing_area, 0.4, root)
    assert decorator._convex_hull_node is new_hull_node

    removed_hull_node = MagicMock()
    removed = type("ConvexHullShell", (), {})()
    removed._node = node
    removed._root = root
    removed._convex_hull_node = removed_hull_node
    removed._ConvexHullDecorator__isDescendant = MagicMock(return_value = False)

    _cura_native_core.convex_hull_decorator_recompute(removed)

    removed_hull_node.setParent.assert_called_once_with(None)
    assert removed._convex_hull_node is None


def test_native_convex_hull_decorator_on_changed_updates_raft_and_schedules_recompute():
    build_volume = MagicMock()
    build_volume.getRaftThickness.return_value = 1.25

    decorator = type("ConvexHullShell", (), {})()
    decorator._build_volume = build_volume
    def cache_side_effect():
        assert decorator._raft_thickness == 1.25

    decorator._init2DConvexHullCache = MagicMock(side_effect = cache_side_effect)
    decorator.recomputeConvexHullDelayed = MagicMock()

    _cura_native_core.convex_hull_decorator_on_changed(decorator)

    assert decorator._raft_thickness == 1.25
    decorator._init2DConvexHullCache.assert_called_once_with()
    decorator.recomputeConvexHullDelayed.assert_called_once_with()


def test_native_convex_hull_decorator_on_setting_value_changed_matches_python_rules():
    decorator = type("ConvexHullShell", (), {})()
    decorator._affected_settings = list(ConvexHullDecoratorModule.ConvexHullDecorator._affected_settings)
    decorator._influencing_settings = set(ConvexHullDecoratorModule.ConvexHullDecorator._influencing_settings)
    decorator._onChanged = MagicMock()
    decorator._init2DConvexHullCache = MagicMock()

    _cura_native_core.convex_hull_decorator_on_setting_value_changed(decorator, "speed", "not value")
    decorator._onChanged.assert_not_called()
    decorator._init2DConvexHullCache.assert_not_called()

    affected_key = decorator._affected_settings[0]
    _cura_native_core.convex_hull_decorator_on_setting_value_changed(decorator, affected_key, "value")
    decorator._onChanged.assert_called_once_with()
    decorator._init2DConvexHullCache.assert_not_called()

    decorator._onChanged.reset_mock()
    influencing_key = next(iter(decorator._influencing_settings))
    _cura_native_core.convex_hull_decorator_on_setting_value_changed(decorator, influencing_key, "value")
    decorator._init2DConvexHullCache.assert_called_once_with()
    decorator._onChanged.assert_called_once_with()


def test_native_convex_hull_decorator_on_global_stack_changed_rewires_active_stack_signals():
    old_stack = MagicMock()
    old_stack.propertyChanged.disconnect = MagicMock()
    old_stack.containersChanged.disconnect = MagicMock()
    new_stack = MagicMock()
    new_stack.propertyChanged.connect = MagicMock()
    new_stack.containersChanged.connect = MagicMock()
    extruder_a = MagicMock()
    extruder_a.propertyChanged.disconnect = MagicMock()
    extruder_a.propertyChanged.connect = MagicMock()
    extruder_b = MagicMock()
    extruder_b.propertyChanged.disconnect = MagicMock()
    extruder_b.propertyChanged.connect = MagicMock()

    manager = MagicMock()
    manager.getActiveExtruderStacks.return_value = [extruder_a, extruder_b]
    application = MagicMock()
    application.getGlobalContainerStack.return_value = new_stack

    decorator = type("ConvexHullShell", (), {})()
    decorator._global_stack = old_stack
    decorator._onSettingValueChanged = MagicMock()
    decorator._onChanged = MagicMock()

    with patch.object(ConvexHullDecoratorModule.ExtruderManager, "getInstance", return_value = manager), \
            patch.object(ConvexHullDecoratorModule.Application, "getInstance", return_value = application):
        _cura_native_core.convex_hull_decorator_on_global_stack_changed(decorator)

    old_stack.propertyChanged.disconnect.assert_called_once_with(decorator._onSettingValueChanged)
    old_stack.containersChanged.disconnect.assert_called_once_with(decorator._onChanged)
    extruder_a.propertyChanged.disconnect.assert_called_once_with(decorator._onSettingValueChanged)
    extruder_b.propertyChanged.disconnect.assert_called_once_with(decorator._onSettingValueChanged)
    assert decorator._global_stack is new_stack
    new_stack.propertyChanged.connect.assert_called_once_with(decorator._onSettingValueChanged)
    new_stack.containersChanged.connect.assert_called_once_with(decorator._onChanged)
    extruder_a.propertyChanged.connect.assert_called_once_with(decorator._onSettingValueChanged)
    extruder_b.propertyChanged.connect.assert_called_once_with(decorator._onSettingValueChanged)
    decorator._onChanged.assert_called_once_with()


def test_native_convex_hull_decorator_profiled_compute_2d_profiles_native_entry():
    observed = []

    @contextmanager
    def fake_measure(name, **kwargs):
        observed.append((name, kwargs))
        yield

    decorator = type("ConvexHullShell", (), {})()

    with patch("cura.PerformanceProfiler.measure", side_effect = fake_measure), \
            patch.object(_cura_native_core, "convex_hull_decorator_compute_2d", return_value = "offset") as native_compute:
        result = _cura_native_core.convex_hull_decorator_profiled_compute_2d(decorator)

    assert result == "offset"
    assert observed == [("scene.convex_hull.compute_2d", {})]
    native_compute.assert_called_once_with(decorator)


def test_native_convex_hull_decorator_init_cache_resets_cached_hulls_and_marks_profile():
    observed = []

    def fake_mark(name, **kwargs):
        observed.append((name, kwargs))

    decorator = type("ConvexHullShell", (), {})()
    decorator._cached_offset_hull = "offset"
    decorator._cached_boundary_hull = "boundary"
    decorator._cached_head_full_hull = "head"

    with patch("cura.PerformanceProfiler.mark", side_effect = fake_mark):
        _cura_native_core.convex_hull_decorator_init_cache(decorator)

    assert observed == [("scene.convex_hull.cache_invalidated", {})]
    assert decorator._cached_offset_hull is None
    assert decorator._cached_boundary_hull is None
    assert decorator._cached_head_full_hull is None


def test_native_convex_hull_decorator_get_setting_property_uses_mesh_or_extruder_stack():
    decorator = type("ConvexHullShell", (), {})()
    decorator._global_stack = None
    decorator._node = None
    assert _cura_native_core.convex_hull_decorator_get_setting_property(decorator, "speed", "value") is None

    per_mesh_stack = MagicMock()
    per_mesh_stack.getProperty.return_value = 12
    mesh_node = MagicMock()
    mesh_node.callDecoration.return_value = per_mesh_stack
    decorator._global_stack = MagicMock()
    decorator._node = mesh_node
    assert _cura_native_core.convex_hull_decorator_get_setting_property(decorator, "speed", "value") == 12

    global_stack = MagicMock()
    global_stack.getProperty.side_effect = lambda key, prop: "-1" if prop == "limit_to_extruder" else 44
    node = MagicMock()
    node.callDecoration.side_effect = lambda name: None if name == "getStack" else None
    extruder_stack = MagicMock()
    extruder_stack.getProperty.return_value = 99
    manager = MagicMock()
    manager.extruderIds = {"0": "stack-0"}
    registry = MagicMock()
    registry.findContainerStacks.return_value = [extruder_stack]
    decorator._global_stack = global_stack
    decorator._node = node

    with patch.object(ConvexHullDecoratorModule.ExtruderManager, "getInstance", return_value = manager), \
            patch.object(ConvexHullDecoratorModule.ContainerRegistry, "getInstance", return_value = registry):
        assert _cura_native_core.convex_hull_decorator_get_setting_property(decorator, "speed", "value") == 99

    registry.findContainerStacks.assert_called_once_with(id = "stack-0")
    extruder_stack.getProperty.assert_called_once_with("speed", "value")

    global_only_stack = MagicMock()
    global_only_stack.getProperty.side_effect = lambda key, prop: "0" if prop == "limit_to_extruder" else 55
    node = MagicMock()
    node.callDecoration.return_value = None
    decorator._global_stack = global_only_stack
    decorator._node = node
    assert _cura_native_core.convex_hull_decorator_get_setting_property(decorator, "speed", "value") == 55


def test_native_convex_hull_decorator_parent_and_sequence_helpers_match_python_rules():
    root = MagicMock()
    root.getParent.return_value = None
    group_parent = MagicMock()
    group_parent.callDecoration.return_value = True
    group_parent.getParent.return_value = root
    node = MagicMock()
    node.getParent.return_value = group_parent

    assert _cura_native_core.convex_hull_decorator_has_group_as_parent(node) is True
    assert _cura_native_core.convex_hull_decorator_is_descendant(root, node) is True
    assert _cura_native_core.convex_hull_decorator_is_descendant(group_parent, None) is False

    global_stack = MagicMock()
    global_stack.getProperty.return_value = "one_at_a_time"
    decorator = type("ConvexHullShell", (), {})()
    decorator._node = node
    decorator._global_stack = global_stack
    assert _cura_native_core.convex_hull_decorator_is_singular_one_at_a_time_node(decorator) is False

    non_group_parent = MagicMock()
    non_group_parent.callDecoration.return_value = False
    non_group_parent.getParent.return_value = root
    free_node = MagicMock()
    free_node.getParent.return_value = non_group_parent
    decorator._node = free_node
    assert _cura_native_core.convex_hull_decorator_is_singular_one_at_a_time_node(decorator) is True


def test_native_convex_hull_decorator_cached_stack_hull_helpers_match_python_behavior():
    polygon_result = [[1.0, 2.0], [3.0, 4.0]]
    decorator = type("ConvexHullShell", (), {})()
    decorator._node = object()
    decorator._global_stack = object()
    decorator._cached_boundary_hull = None
    decorator._cached_head_full_hull = None
    decorator._cached_offset_hull = None
    decorator._raft_thickness = 0.2

    with patch.object(ConvexHullDecoratorModule.ConvexHullNode, "ConvexHullNode", object()), \
            patch.object(ConvexHullDecoratorModule, "Polygon", side_effect = lambda points: ("polygon", points)), \
            patch.object(ConvexHullDecoratorModule.numpy, "array", side_effect = lambda points, dtype: ("array", points, dtype)), \
            patch.object(_cura_native_core, "compute_convex_hull_2d_for_node_from_stack", return_value = polygon_result), \
            patch.object(_cura_native_core, "convex_hull_decorator_is_singular_one_at_a_time_node", return_value = True):
        adhesion = _cura_native_core.convex_hull_decorator_get_adhesion_area(decorator)
        head_full = _cura_native_core.convex_hull_decorator_get_head_full(decorator)
        offset = _cura_native_core.convex_hull_decorator_compute_2d(decorator)

    assert adhesion == decorator._cached_boundary_hull
    assert head_full == decorator._cached_head_full_hull
    assert offset == decorator._cached_offset_hull

    with patch.object(_cura_native_core, "compute_convex_hull_2d_for_node_from_stack", side_effect = AssertionError("should use cache")), \
            patch.object(_cura_native_core, "convex_hull_decorator_is_singular_one_at_a_time_node", return_value = True):
        assert _cura_native_core.convex_hull_decorator_get_adhesion_area(decorator) == adhesion
        assert _cura_native_core.convex_hull_decorator_get_head_full(decorator) == head_full
        assert _cura_native_core.convex_hull_decorator_compute_2d(decorator) == offset


def test_native_convex_hull_decorator_stack_hull_helpers_handle_empty_and_guard_paths():
    decorator = type("ConvexHullShell", (), {})()
    decorator._node = None
    decorator._global_stack = object()
    decorator._cached_boundary_hull = None
    decorator._cached_head_full_hull = None
    decorator._cached_offset_hull = None
    decorator._raft_thickness = 0.2
    assert _cura_native_core.convex_hull_decorator_get_adhesion_area(decorator) is None
    assert _cura_native_core.convex_hull_decorator_get_head_full(decorator) is None
    assert _cura_native_core.convex_hull_decorator_compute_2d(decorator) is None

    decorator._node = object()
    decorator._global_stack = None
    assert _cura_native_core.convex_hull_decorator_get_adhesion_area(decorator) is None
    assert _cura_native_core.convex_hull_decorator_get_head_full(decorator) is None
    assert _cura_native_core.convex_hull_decorator_compute_2d(decorator) is None

    decorator._global_stack = object()
    with patch.object(ConvexHullDecoratorModule.ConvexHullNode, "ConvexHullNode", object()), \
            patch.object(ConvexHullDecoratorModule, "Polygon", side_effect = lambda points: ("polygon", points)), \
            patch.object(_cura_native_core, "compute_convex_hull_2d_for_node_from_stack", return_value = []), \
            patch.object(_cura_native_core, "convex_hull_decorator_is_singular_one_at_a_time_node", return_value = True):
        assert _cura_native_core.convex_hull_decorator_get_head_full(decorator) is None
        assert _cura_native_core.convex_hull_decorator_get_adhesion_area(decorator) == ("polygon", [])
        assert _cura_native_core.convex_hull_decorator_compute_2d(decorator) == ("polygon", [])

    with patch.object(_cura_native_core, "convex_hull_decorator_is_singular_one_at_a_time_node", return_value = False):
        assert _cura_native_core.convex_hull_decorator_get_head_full(decorator) is None


def test_native_convex_hull_decorator_high_level_hull_getters_match_python_rules():
    node = MagicMock()
    node.callDecoration.return_value = False
    decorator = type("ConvexHullShell", (), {})()
    decorator._node = node
    decorator.getConvexHullHeadFull = MagicMock(return_value = "head_full")
    decorator._compute2DConvexHull = MagicMock(return_value = "offset")
    decorator._compute2DConvexHeadMin = MagicMock(return_value = "head_min")
    decorator._add2DAdhesionMargin = MagicMock(return_value = "head_with_margin")
    decorator._isSingularOneAtATimeNode = MagicMock(return_value = False)

    assert _cura_native_core.convex_hull_decorator_get_convex_hull(decorator) == "offset"
    assert _cura_native_core.convex_hull_decorator_get_convex_hull_head(decorator) is None
    assert _cura_native_core.convex_hull_decorator_get_convex_hull_boundary(decorator) is None

    decorator._isSingularOneAtATimeNode.return_value = True
    assert _cura_native_core.convex_hull_decorator_get_convex_hull(decorator) == "head_full"
    assert _cura_native_core.convex_hull_decorator_get_convex_hull_head(decorator) == "head_with_margin"
    assert _cura_native_core.convex_hull_decorator_get_convex_hull_boundary(decorator) == "offset"

    decorator._node = None
    assert _cura_native_core.convex_hull_decorator_get_convex_hull(decorator) is None
    assert _cura_native_core.convex_hull_decorator_get_convex_hull_head(decorator) is None
    assert _cura_native_core.convex_hull_decorator_get_convex_hull_boundary(decorator) is None

    decorator._node = MagicMock()
    decorator._node.callDecoration.return_value = True
    assert _cura_native_core.convex_hull_decorator_get_convex_hull(decorator) is None
    assert _cura_native_core.convex_hull_decorator_get_convex_hull_head(decorator) is None
    assert _cura_native_core.convex_hull_decorator_get_convex_hull_boundary(decorator) is None


def test_native_convex_hull_decorator_printing_and_head_helpers_match_python_rules():
    decorator = type("ConvexHullShell", (), {})()
    decorator._isSingularOneAtATimeNode = MagicMock(return_value = True)
    decorator.getAdhesionArea = MagicMock(return_value = "adhesion")
    decorator.getConvexHull = MagicMock(return_value = "convex")
    assert _cura_native_core.convex_hull_decorator_get_printing_area(decorator) == "adhesion"

    decorator._isSingularOneAtATimeNode.return_value = False
    assert _cura_native_core.convex_hull_decorator_get_printing_area(decorator) == "convex"

    build_polygon = MagicMock()
    build_polygon.translate.return_value = "translated"
    global_stack = MagicMock()
    global_stack.getHeadAndFansCoordinates.return_value = [[1.0, 2.0], [3.0, 4.0]]
    decorator = type("ConvexHullShell", (), {})()
    decorator._global_stack = global_stack
    decorator._getSettingProperty = MagicMock(side_effect = [1.5, 2.5])

    with patch.object(ConvexHullDecoratorModule, "Polygon", return_value = build_polygon), \
            patch.object(ConvexHullDecoratorModule.numpy, "array", return_value = "points"):
        assert _cura_native_core.convex_hull_decorator_get_head_and_fans(decorator) == "translated"

    build_polygon.translate.assert_called_once_with(-1.5, -2.5)

    empty_polygon = MagicMock()
    decorator = type("ConvexHullShell", (), {})()
    decorator._global_stack = None
    with patch.object(ConvexHullDecoratorModule, "Polygon", return_value = empty_polygon):
        assert _cura_native_core.convex_hull_decorator_get_head_and_fans(decorator) is empty_polygon

    mirrored_once = MagicMock()
    mirrored = MagicMock()
    first_head = MagicMock()
    second_head = MagicMock()
    first_head.mirror.return_value = mirrored_once
    mirrored_once.mirror.return_value = mirrored
    second_head.intersectionConvexHulls.return_value = "intersection"
    convex_hull = MagicMock()
    convex_hull.getMinkowskiHull.return_value = "minkowski"
    decorator = type("ConvexHullShell", (), {})()
    decorator._getHeadAndFans = MagicMock(side_effect = [first_head, second_head])
    decorator._compute2DConvexHull = MagicMock(return_value = convex_hull)
    assert _cura_native_core.convex_hull_decorator_compute_head_min(decorator) == "minkowski"
    convex_hull.getMinkowskiHull.assert_called_once_with("intersection")

    decorator._getHeadAndFans = MagicMock(return_value = first_head)
    decorator._compute2DConvexHull = MagicMock(return_value = None)
    assert _cura_native_core.convex_hull_decorator_compute_head_min(decorator) is None


def test_native_convex_hull_decorator_remaining_helpers_match_python_rules():
    hull_with_margin = MagicMock()
    hull_with_margin.getMinkowskiHull.return_value = "head_full"
    decorator = type("ConvexHullShell", (), {})()
    decorator._compute2DConvexHull = MagicMock(return_value = "convex")
    decorator._add2DAdhesionMargin = MagicMock(return_value = hull_with_margin)
    decorator._getHeadAndFans = MagicMock(return_value = "fans")

    assert _cura_native_core.convex_hull_decorator_compute_head_full(decorator) == "head_full"
    decorator._add2DAdhesionMargin.assert_called_once_with("convex")
    hull_with_margin.getMinkowskiHull.assert_called_once_with("fans")

    decorator._add2DAdhesionMargin = MagicMock(return_value = None)
    assert _cura_native_core.convex_hull_decorator_compute_head_full(decorator) is None

    empty_polygon = MagicMock()
    decorator = type("ConvexHullShell", (), {})()
    decorator._global_stack = None
    with patch.object(ConvexHullDecoratorModule, "Polygon", return_value = empty_polygon):
        assert _cura_native_core.convex_hull_decorator_add_adhesion_margin(decorator, MagicMock()) is empty_polygon

    poly = MagicMock()
    poly.getPoints.return_value = None
    decorator = type("ConvexHullShell", (), {})()
    decorator._global_stack = object()
    assert _cura_native_core.convex_hull_decorator_add_adhesion_margin(decorator, poly) is poly

    poly.getPoints.return_value = []
    assert _cura_native_core.convex_hull_decorator_add_adhesion_margin(decorator, poly) is poly

    points = numpy.array([[0.0, 0.0], [2.0, 0.0], [0.0, 2.0]], dtype = numpy.float32)
    poly = MagicMock()
    poly.getPoints.return_value = points
    global_stack = MagicMock()
    global_stack.getProperty.side_effect = lambda key, prop: {
        ("adhesion_type", "value"): "skirt",
    }.get((key, prop), 0.0)
    decorator = type("ConvexHullShell", (), {})()
    decorator._global_stack = global_stack
    decorator._getSettingProperty = MagicMock(return_value = 0.0)

    with patch.object(ConvexHullDecoratorModule, "Polygon", return_value = "expanded"):
        assert _cura_native_core.convex_hull_decorator_add_adhesion_margin(decorator, poly) == "expanded"

    marker = object()
    assert _cura_native_core.convex_hull_decorator_offset_hull(object(), marker) is marker


def test_native_mesh_metadata_core_reports_geometry_bounds():
    vertices = numpy.array([
        [1.0, 2.0, 3.0],
        [-4.0, 5.0, 6.0],
        [7.0, -8.0, 9.0],
    ], dtype = numpy.float32)

    metadata = _cura_native_core.mesh_metadata(vertices)

    assert metadata["vertex_count"] == 3
    assert metadata["bounds_min"] == [-4.0, -8.0, 3.0]
    assert metadata["bounds_max"] == [7.0, 5.0, 9.0]


def test_native_scene_graph_traverses_scene_directly():
    # build_scene_graph now takes a scene object and traverses it natively
    # instead of consuming Python dict entries. DepthFirstIterator includes the
    # scene root itself, and top-level nodes are parented to that root.
    class MockSceneNode:
        def __init__(self, node_id, parent, build_plate):
            self._id = node_id
            self._parent = parent
            self._build_plate = build_plate

        def getParent(self):
            return self._parent

        def callDecoration(self, decorator):
            if decorator == "getBuildPlateNumber":
                return self._build_plate
            return None

    class MockScene:
        def __init__(self, root, nodes):
            self._root = root
            self._nodes = nodes

        def getRoot(self):
            return self._root

    scene_root = MockSceneNode(0, None, None)
    node1 = MockSceneNode(1, scene_root, 0)
    node2 = MockSceneNode(2, node1, 0)
    node3 = MockSceneNode(3, node1, 1)
    node4 = MockSceneNode(4, scene_root, 0)

    scene = MockScene(scene_root, [scene_root, node1, node2, node3, node4])
    with patch("UM.Scene.Iterator.DepthFirstIterator.DepthFirstIterator", side_effect = lambda root: iter(scene._nodes)):
        graph = _cura_native_core.build_scene_graph(scene)
        node1_handle = _cura_native_core.scene_node_handle(scene, node1)
        node2_handle = _cura_native_core.scene_node_handle(scene, node2)
        node3_handle = _cura_native_core.scene_node_handle(scene, node3)
        node4_handle = _cura_native_core.scene_node_handle(scene, node4)

    assert graph["node_count"] == 4
    assert graph["root_ids"] == [node1_handle, node4_handle]
    children = graph["children"]
    assert children[node1_handle] == [node2_handle, node3_handle]


def test_native_scene_registry_keeps_stable_node_and_mesh_handles():
    class MockMesh:
        def __init__(self, vertices):
            self._vertices = vertices
            self.vertices_calls = 0
            self.indices_calls = 0

        def getVertices(self):
            self.vertices_calls += 1
            return self._vertices

        def getIndices(self):
            self.indices_calls += 1
            return None

    class MockSceneNode:
        def __init__(self, node_id, parent, build_plate, mesh = None):
            self._id = node_id
            self._parent = parent
            self._build_plate = build_plate
            self._mesh = mesh

        def getParent(self):
            return self._parent

        def getMeshData(self):
            return self._mesh

        def isVisible(self):
            return True

        def callDecoration(self, decorator):
            if decorator == "getBuildPlateNumber":
                return self._build_plate
            if decorator == "isSliceable":
                return self._mesh is not None
            if decorator == "isGroup":
                return False
            if decorator == "isNonPrintingMesh":
                return False
            return None

    class MockScene:
        def __init__(self, root, nodes):
            self._root = root
            self._nodes = nodes

        def getRoot(self):
            return self._root

    scene_root = MockSceneNode(0, None, None)
    mesh = MockMesh(numpy.array([[0.0, 0.0, 0.0], [1.0, 2.0, 3.0]], dtype = numpy.float32))
    node = MockSceneNode(1, scene_root, 0, mesh)
    scene = MockScene(scene_root, [scene_root, node])

    with patch("UM.Scene.Iterator.DepthFirstIterator.DepthFirstIterator", side_effect = lambda root: iter(scene._nodes)):
        first_node_handle = _cura_native_core.scene_node_handle(scene, node)
        first_mesh_handle = _cura_native_core.scene_mesh_handle(scene, node)
        _cura_native_core.build_scene_graph(scene)
        second_node_handle = _cura_native_core.scene_node_handle(scene, node)
        second_mesh_handle = _cura_native_core.scene_mesh_handle(scene, node)

    assert first_node_handle == second_node_handle
    assert first_mesh_handle == second_mesh_handle
    assert mesh.vertices_calls == 0
    assert mesh.indices_calls == 0


def test_native_scene_graph_ignores_mesh_lookup_failures_after_handle_warmup():
    class MockMesh:
        pass

    class MockSceneNode:
        def __init__(self, parent, build_plate, mesh = None, fail_mesh = False):
            self._parent = parent
            self._build_plate = build_plate
            self._mesh = mesh
            self._fail_mesh = fail_mesh

        def getParent(self):
            return self._parent

        def getMeshData(self):
            if self._fail_mesh:
                raise RuntimeError("mesh lookup failed")
            return self._mesh

        def isVisible(self):
            return True

        def callDecoration(self, decorator):
            if decorator == "getBuildPlateNumber":
                return self._build_plate
            if decorator == "isSliceable":
                return self._mesh is not None
            if decorator == "isGroup":
                return False
            if decorator == "isNonPrintingMesh":
                return False
            return None

    class MockScene:
        def __init__(self, root, nodes):
            self._root = root
            self._nodes = nodes

        def getRoot(self):
            return self._root

    scene_root = MockSceneNode(None, None)
    node = MockSceneNode(scene_root, 0, MockMesh())
    scene = MockScene(scene_root, [scene_root, node])

    with patch("UM.Scene.Iterator.DepthFirstIterator.DepthFirstIterator", side_effect = lambda root: iter(scene._nodes)):
        assert _cura_native_core.scene_mesh_handle(scene, node) is not None
        node._fail_mesh = True
        graph = _cura_native_core.build_scene_graph(scene)

    assert graph["node_count"] == 1


def test_native_scene_registry_keeps_mesh_handle_when_mesh_moves_to_another_node():
    class MockMesh:
        pass

    class MockSceneNode:
        def __init__(self, parent, build_plate, mesh = None):
            self._parent = parent
            self._build_plate = build_plate
            self._mesh = mesh

        def getParent(self):
            return self._parent

        def getMeshData(self):
            return self._mesh

        def isVisible(self):
            return True

        def callDecoration(self, decorator):
            if decorator == "getBuildPlateNumber":
                return self._build_plate
            if decorator == "isSliceable":
                return self._mesh is not None
            if decorator == "isGroup":
                return False
            if decorator == "isNonPrintingMesh":
                return False
            return None

    class MockScene:
        def __init__(self, root, nodes):
            self._root = root
            self._nodes = nodes

        def getRoot(self):
            return self._root

    scene_root = MockSceneNode(None, None)
    shared_mesh = MockMesh()
    node_a = MockSceneNode(scene_root, 0, shared_mesh)
    node_b = MockSceneNode(scene_root, 0, None)
    scene = MockScene(scene_root, [scene_root, node_a, node_b])

    with patch("UM.Scene.Iterator.DepthFirstIterator.DepthFirstIterator", side_effect = lambda root: iter(scene._nodes)):
        original_handle = _cura_native_core.scene_mesh_handle(scene, node_a)
        node_a._mesh = None
        node_b._mesh = shared_mesh
        _cura_native_core.build_scene_graph(scene)
        moved_handle = _cura_native_core.scene_mesh_handle(scene, node_b)

    assert moved_handle == original_handle


def test_native_scene_registry_drops_removed_mesh_handles_before_replacement():
    class MockMesh:
        pass

    class MockSceneNode:
        def __init__(self, parent, build_plate, mesh = None):
            self._parent = parent
            self._build_plate = build_plate
            self._mesh = mesh

        def getParent(self):
            return self._parent

        def getMeshData(self):
            return self._mesh

        def isVisible(self):
            return True

        def callDecoration(self, decorator):
            if decorator == "getBuildPlateNumber":
                return self._build_plate
            if decorator == "isSliceable":
                return self._mesh is not None
            if decorator == "isGroup":
                return False
            if decorator == "isNonPrintingMesh":
                return False
            return None

    class MockScene:
        def __init__(self, root, nodes):
            self._root = root
            self._nodes = nodes

        def getRoot(self):
            return self._root

    scene_root = MockSceneNode(None, None)
    first_mesh = MockMesh()
    replacement_mesh = MockMesh()
    node = MockSceneNode(scene_root, 0, first_mesh)
    scene = MockScene(scene_root, [scene_root, node])

    with patch("UM.Scene.Iterator.DepthFirstIterator.DepthFirstIterator", side_effect = lambda root: iter(scene._nodes)):
        original_handle = _cura_native_core.scene_mesh_handle(scene, node)
        node._mesh = None
        _cura_native_core.build_scene_graph(scene)
        node._mesh = replacement_mesh
        replacement_handle = _cura_native_core.scene_mesh_handle(scene, node)

    assert replacement_handle != original_handle


def test_native_scene_graph_does_not_force_mesh_geometry_access():
    class MockMesh:
        def getVertices(self):
            raise AssertionError("build_scene_graph should not read vertices")

        def getIndices(self):
            raise AssertionError("build_scene_graph should not read indices")

    class MockSceneNode:
        def __init__(self, node_id, parent, build_plate, mesh = None):
            self._id = node_id
            self._parent = parent
            self._build_plate = build_plate
            self._mesh = mesh

        def getParent(self):
            return self._parent

        def getMeshData(self):
            raise AssertionError("build_scene_graph should not read mesh data")

        def callDecoration(self, decorator):
            if decorator == "getBuildPlateNumber":
                return self._build_plate
            if decorator == "isSliceable":
                return self._mesh is not None
            if decorator == "isGroup":
                return False
            if decorator == "isNonPrintingMesh":
                return False
            return None

    class MockScene:
        def __init__(self, root, nodes):
            self._root = root
            self._nodes = nodes

        def getRoot(self):
            return self._root

    scene_root = MockSceneNode(0, None, None)
    node = MockSceneNode(1, scene_root, 0, MockMesh())
    scene = MockScene(scene_root, [scene_root, node])

    with patch("UM.Scene.Iterator.DepthFirstIterator.DepthFirstIterator", side_effect = lambda root: iter(scene._nodes)):
        graph = _cura_native_core.build_scene_graph(scene)
        handle = _cura_native_core.scene_node_handle(scene, node)

    assert graph["root_ids"] == [handle]


def test_native_scene_mesh_handle_does_not_force_geometry_reads():
    class MockMesh:
        def __init__(self):
            self.vertices_calls = 0
            self.indices_calls = 0

        def getVertices(self):
            self.vertices_calls += 1
            raise AssertionError("scene_mesh_handle should not read vertices")

        def getIndices(self):
            self.indices_calls += 1
            raise AssertionError("scene_mesh_handle should not read indices")

    class MockSceneNode:
        def __init__(self, parent, mesh):
            self._parent = parent
            self._mesh = mesh

        def getParent(self):
            return self._parent

        def getMeshData(self):
            return self._mesh

        def callDecoration(self, decorator):
            if decorator == "getBuildPlateNumber":
                return 0
            if decorator == "isSliceable":
                return self._mesh is not None
            if decorator == "isGroup":
                return False
            if decorator == "isNonPrintingMesh":
                return False
            return None

    class MockScene:
        def __init__(self, root, nodes):
            self._root = root
            self._nodes = nodes

        def getRoot(self):
            return self._root

    scene_root = MockSceneNode(None, None)
    mesh = MockMesh()
    node = MockSceneNode(scene_root, mesh)
    scene = MockScene(scene_root, [scene_root, node])

    with patch("UM.Scene.Iterator.DepthFirstIterator.DepthFirstIterator", side_effect = lambda root: iter(scene._nodes)):
        assert _cura_native_core.scene_mesh_handle(scene, node) is not None

    assert mesh.vertices_calls == 0
    assert mesh.indices_calls == 0


def test_native_scene_mesh_handle_ignores_unrelated_mesh_failures():
    class Mesh:
        pass

    class MockSceneNode:
        def __init__(self, parent, mesh = None, fail_mesh = False):
            self._parent = parent
            self._mesh = mesh
            self._fail_mesh = fail_mesh

        def getParent(self):
            return self._parent

        def getMeshData(self):
            if self._fail_mesh:
                raise RuntimeError("other node failed")
            return self._mesh

        def callDecoration(self, decorator):
            if decorator == "getBuildPlateNumber":
                return 0
            if decorator == "isSliceable":
                return self._mesh is not None
            if decorator == "isGroup":
                return False
            if decorator == "isNonPrintingMesh":
                return False
            return None

    class MockScene:
        def __init__(self, root, nodes):
            self._root = root
            self._nodes = nodes

        def getRoot(self):
            return self._root

    scene_root = MockSceneNode(None, None)
    target = MockSceneNode(scene_root, Mesh())
    unrelated = MockSceneNode(scene_root, Mesh(), fail_mesh = True)
    scene = MockScene(scene_root, [scene_root, target, unrelated])

    with patch("UM.Scene.Iterator.DepthFirstIterator.DepthFirstIterator", side_effect = lambda root: iter(scene._nodes)):
        assert _cura_native_core.scene_mesh_handle(scene, target) is not None


def test_native_scene_registry_does_not_leak_shared_mesh_state():
    class MockMesh:
        def __init__(self, vertices):
            self._vertices = vertices

        def getVertices(self):
            return self._vertices

        def getIndices(self):
            return None

    class MockSceneNode:
        def __init__(self, parent, mesh = None):
            self._parent = parent
            self._mesh = mesh

        def getParent(self):
            return self._parent

        def getMeshData(self):
            return self._mesh

        def isVisible(self):
            return True

        def callDecoration(self, decorator):
            if decorator == "getBuildPlateNumber":
                return 0
            if decorator == "isSliceable":
                return self._mesh is not None
            if decorator == "isGroup":
                return False
            if decorator == "isNonPrintingMesh":
                return False
            return None

    class MockScene:
        def __init__(self, root, nodes):
            self._root = root
            self._nodes = nodes

        def getRoot(self):
            return self._root

    scene_root = MockSceneNode(None)
    shared_mesh = MockMesh(numpy.array([[0.0, 0.0, 0.0], [1.0, 2.0, 3.0]], dtype = numpy.float32))
    node_a = MockSceneNode(scene_root, shared_mesh)
    node_b = MockSceneNode(scene_root, shared_mesh)
    scene = MockScene(scene_root, [scene_root, node_a, node_b])

    with patch("UM.Scene.Iterator.DepthFirstIterator.DepthFirstIterator", side_effect = lambda root: iter(scene._nodes)):
        _cura_native_core.build_scene_graph(scene)
        first_refcount = sys.getrefcount(shared_mesh)
        _cura_native_core.build_scene_graph(scene)
        second_refcount = sys.getrefcount(shared_mesh)

    assert second_refcount == first_refcount


def test_native_scene_registry_releases_cached_mesh_states_after_topology_sync():
    import gc
    import weakref

    class Mesh:
        def getVertices(self):
            return numpy.array([[1.0, 2.0, 3.0]], dtype = numpy.float32)

        def getIndices(self):
            return None

    class SceneRoot:
        def __init__(self):
            self._scene = None
            self._one_at_a_time_nodes = []

        def getParent(self):
            return None

        def callDecoration(self, name):
            if name == "isSliceable":
                return False
            if name == "isGroup":
                return False
            if name == "isNonPrintingMesh":
                return False
            if name == "getBuildPlateNumber":
                return None
            raise AssertionError(name)

    class SliceNode:
        def __init__(self, parent, mesh):
            self._parent = parent
            self._mesh = mesh

        def getParent(self):
            return self._parent

        def getMeshData(self):
            return self._mesh

        def callDecoration(self, name):
            if name == "isSliceable":
                return True
            if name == "isGroup":
                return False
            if name == "isNonPrintingMesh":
                return False
            if name == "getBuildPlateNumber":
                return 0
            raise AssertionError(name)

    class Scene:
        def __init__(self, root, nodes):
            self._root = root
            self._nodes = nodes

        def getRoot(self):
            return self._root

    class DummyDepthIterator:
        def __init__(self, root):
            self._root = root

        def __iter__(self):
            return iter([])

    class OneAtATimeIterator:
        def __init__(self, root):
            self._root = root

        def __iter__(self):
            return iter(self._root._one_at_a_time_nodes)

    scene_root = SceneRoot()
    mesh = Mesh()
    node = SliceNode(scene_root, mesh)
    scene = Scene(scene_root, [scene_root, node])
    scene_root._scene = scene
    scene_root._one_at_a_time_nodes = [node]
    mesh_ref = weakref.ref(mesh)

    with patch("UM.Scene.Iterator.DepthFirstIterator.DepthFirstIterator", side_effect = lambda root: iter(scene._nodes)):
        assert _cura_native_core.build_slice_object_groups(scene_root, 0, True, DummyDepthIterator, OneAtATimeIterator) == [[node]]
        scene._nodes = [scene_root]
        scene_root._one_at_a_time_nodes = []
        _cura_native_core.build_scene_graph(scene)

    node = None
    mesh = None
    gc.collect()

    assert mesh_ref() is None


def test_native_scene_registry_failure_releases_temporary_node_and_mesh_refs():
    import gc
    import weakref

    class MockMesh:
        def getVertices(self):
            return numpy.array([[0.0, 0.0, 0.0], [1.0, 2.0, 3.0]], dtype = numpy.float32)

        def getIndices(self):
            return None

    class MockSceneNode:
        def __init__(self, parent, mesh = None, fail_parent = False):
            self._parent = parent
            self._mesh = mesh
            self._fail_parent = fail_parent

        def getParent(self):
            if self._fail_parent:
                raise RuntimeError("parent failed")
            return self._parent

        def getMeshData(self):
            return self._mesh

        def isVisible(self):
            return True

        def callDecoration(self, decorator):
            if decorator == "getBuildPlateNumber":
                return 0
            if decorator == "isSliceable":
                return self._mesh is not None
            if decorator == "isGroup":
                return False
            if decorator == "isNonPrintingMesh":
                return False
            return None

    class MockScene:
        def __init__(self, root, nodes):
            self._root = root
            self._nodes = nodes

        def getRoot(self):
            return self._root

    scene_root = MockSceneNode(None)
    mesh = MockMesh()
    node = MockSceneNode(scene_root, mesh)
    failing_node = MockSceneNode(scene_root, fail_parent = True)
    scene = MockScene(scene_root, [scene_root, node, failing_node])
    node_ref = weakref.ref(node)
    mesh_ref = weakref.ref(mesh)

    with patch("UM.Scene.Iterator.DepthFirstIterator.DepthFirstIterator", side_effect = lambda root: iter(scene._nodes)):
        with pytest.raises(RuntimeError, match = "parent failed"):
            _cura_native_core.build_scene_graph(scene)

    del scene
    del scene_root
    del node
    del failing_node
    del mesh
    gc.collect()

    assert node_ref() is None
    assert mesh_ref() is None


def test_native_scene_registry_requires_scene_registry_storage():
    class MockSceneNode:
        def __init__(self, node_id, parent):
            self._id = node_id
            self._parent = parent

        def getParent(self):
            return self._parent

        def isVisible(self):
            return True

        def callDecoration(self, decorator):
            if decorator == "getBuildPlateNumber":
                return 0
            return None

    class GuardedScene:
        def __init__(self, root, nodes):
            self._root = root
            self._nodes = nodes

        def __setattr__(self, name, value):
            if name in {"_root", "_nodes"}:
                object.__setattr__(self, name, value)
                return
            raise AttributeError(name)

        def getRoot(self):
            return self._root

    scene_root = MockSceneNode(0, None)
    node = MockSceneNode(1, scene_root)
    scene = GuardedScene(scene_root, [scene_root, node])

    with pytest.raises(AttributeError, match = "_native_scene_registry"):
        with patch("UM.Scene.Iterator.DepthFirstIterator.DepthFirstIterator", side_effect = lambda root: iter(scene._nodes)):
            _cura_native_core.scene_node_handle(scene, node)


def test_native_mesh_metadata_accepts_scene_nodes_with_real_mesh_objects():
    class MockMesh:
        def __init__(self, vertices):
            self._vertices = vertices

        def getVertices(self):
            return self._vertices

        def getIndices(self):
            return None

    class MockSceneNode:
        def __init__(self, mesh):
            self._mesh = mesh

        def getMeshData(self):
            return self._mesh

    node = MockSceneNode(MockMesh(numpy.array([[1.0, 2.0, 3.0], [-1.0, 0.0, 5.0]], dtype = numpy.float32)))

    metadata = _cura_native_core.mesh_metadata(node)

    assert metadata["vertex_count"] == 2
    assert metadata["bounds_min"] == [-1.0, 0.0, 3.0]
    assert metadata["bounds_max"] == [1.0, 2.0, 5.0]


def test_native_scene_graph_propagates_sliceable_decoration_errors():
    class MockSceneNode:
        def __init__(self, parent, raise_sliceable = False):
            self._parent = parent
            self._raise_sliceable = raise_sliceable

        def getParent(self):
            return self._parent

        def callDecoration(self, decorator):
            if decorator == "getBuildPlateNumber":
                return 0
            if decorator == "isSliceable" and self._raise_sliceable:
                raise RuntimeError("sliceable failed")
            return None

    class MockScene:
        def __init__(self, root, nodes):
            self._root = root
            self._nodes = nodes

        def getRoot(self):
            return self._root

    scene_root = MockSceneNode(None)
    scene = MockScene(scene_root, [scene_root, MockSceneNode(scene_root, raise_sliceable = True)])

    with pytest.raises(RuntimeError, match = "sliceable failed"):
        with patch("UM.Scene.Iterator.DepthFirstIterator.DepthFirstIterator", side_effect = lambda root: iter(scene._nodes)):
            _cura_native_core.build_scene_graph(scene)


def test_native_scene_graph_propagates_parent_errors():
    class MockSceneNode:
        def getParent(self):
            raise RuntimeError("parent failed")

        def callDecoration(self, decorator):
            if decorator == "getBuildPlateNumber":
                return 0
            return None

    class MockScene:
        def __init__(self, nodes):
            self._nodes = nodes

        def getRoot(self):
            return self._nodes

    with pytest.raises(RuntimeError, match = "parent failed"):
        with patch("UM.Scene.Iterator.DepthFirstIterator.DepthFirstIterator", side_effect = lambda root: iter(root)):
            _cura_native_core.build_scene_graph(MockScene([MockSceneNode()]))


def test_native_scene_graph_propagates_build_plate_errors():
    class MockSceneNode:
        def getParent(self):
            return None

        def callDecoration(self, decorator):
            if decorator == "getBuildPlateNumber":
                raise RuntimeError("build plate failed")
            return None

    class MockScene:
        def __init__(self, nodes):
            self._nodes = nodes

        def getRoot(self):
            return self._nodes

    with pytest.raises(RuntimeError, match = "build plate failed"):
        with patch("UM.Scene.Iterator.DepthFirstIterator.DepthFirstIterator", side_effect = lambda root: iter(root)):
            _cura_native_core.build_scene_graph(MockScene([MockSceneNode()]))


def test_native_build_plate_filter_skips_invalid_build_plate_values():
    class MockSceneNode:
        def __init__(self, parent, build_plate):
            self._parent = parent
            self._build_plate = build_plate

        def getParent(self):
            return self._parent

        def callDecoration(self, decorator):
            if decorator == "getBuildPlateNumber":
                return self._build_plate
            return None

        def isVisible(self):
            return True

    class MockScene:
        def __init__(self, root, nodes):
            self._root = root
            self._nodes = nodes

        def getRoot(self):
            return self._root

    scene_root = MockSceneNode(None, None)
    scene = MockScene(scene_root, [scene_root, MockSceneNode(scene_root, "not-a-build-plate")])

    with patch("UM.Scene.Iterator.DepthFirstIterator.DepthFirstIterator", side_effect = lambda root: iter(scene._nodes)):
        assert _cura_native_core.filter_build_plate(scene, 0) == []


def test_native_build_plate_filter_traverses_scene_directly():
    # filter_build_plate now takes a scene object and traverses it natively
    # instead of consuming Python dict entries
    class MockSceneNode:
        def __init__(self, node_id, build_plate, visible):
            self._id = node_id
            self._build_plate = build_plate
            self._visible = visible

        def callDecoration(self, decorator):
            if decorator == "getBuildPlateNumber":
                return self._build_plate
            return None

        def isVisible(self):
            return self._visible

        def getParent(self):
            return None

    class MockScene:
        def __init__(self, root, nodes):
            self._root = root
            self._nodes = nodes

        def getRoot(self):
            return self._root

    root = MockSceneNode(0, None, True)
    nodes = [
        root,
        MockSceneNode(1, 0, True),
        MockSceneNode(2, 0, True),
        MockSceneNode(3, 1, True),
        MockSceneNode(4, 0, False),
    ]
    scene = MockScene(root, nodes)
    with patch("UM.Scene.Iterator.DepthFirstIterator.DepthFirstIterator", side_effect = lambda root: iter(scene._nodes)):
        result = _cura_native_core.filter_build_plate(scene, 0)
        node1_handle = _cura_native_core.scene_node_handle(scene, nodes[1])
        node2_handle = _cura_native_core.scene_node_handle(scene, nodes[2])
    assert result == [node1_handle, node2_handle]


def test_native_build_plate_filter_propagates_visibility_errors():
    class BrokenBool:
        def __bool__(self):
            raise RuntimeError("visibility failed")

    class MockSceneNode:
        def callDecoration(self, decorator):
            if decorator == "getBuildPlateNumber":
                return 0
            return None

        def isVisible(self):
            return BrokenBool()

    class MockScene:
        def __init__(self, root, nodes):
            self._root = root
            self._nodes = nodes

        def getRoot(self):
            return self._root

    root = MockSceneNode()
    scene = MockScene(root, [root, MockSceneNode()])

    with pytest.raises(RuntimeError, match = "visibility failed"):
        with patch("UM.Scene.Iterator.DepthFirstIterator.DepthFirstIterator", side_effect = lambda root: iter(scene._nodes)):
            _cura_native_core.filter_build_plate(scene, 0)


def test_native_build_plate_filter_ignores_visibility_errors_on_other_plates():
    class BrokenBool:
        def __bool__(self):
            raise RuntimeError("visibility failed")

    class MockSceneNode:
        def __init__(self, node_id, parent, build_plate, visible = True):
            self._id = node_id
            self._parent = parent
            self._build_plate = build_plate
            self._visible = visible

        def callDecoration(self, decorator):
            if decorator == "getBuildPlateNumber":
                return self._build_plate
            return None

        def isVisible(self):
            return self._visible

        def getParent(self):
            return self._parent

    root = MockSceneNode(0, None, None)
    matching = MockSceneNode(1, root, 0, True)
    broken_other_plate = MockSceneNode(2, root, 1, BrokenBool())

    class MockScene:
        def __init__(self, scene_root, nodes):
            self._root = scene_root
            self._nodes = nodes

        def getRoot(self):
            return self._root

    scene = MockScene(root, [root, matching, broken_other_plate])

    with patch("UM.Scene.Iterator.DepthFirstIterator.DepthFirstIterator", side_effect = lambda node: iter(scene._nodes)):
        result = _cura_native_core.filter_build_plate(scene, 0)
        matching_handle = _cura_native_core.scene_node_handle(scene, matching)

    assert result == [matching_handle]


def test_native_preview_data_model_summary():
    # summarize_preview_layers now works with real Layer objects that have
    # .polygons and .elementCount attributes (not dict entries)
    class MockLayerPolygon:
        pass

    class MockLayer:
        def __init__(self, element_count):
            self._element_count = element_count
            self._polygons = [MockLayerPolygon() for _ in range(3)]

        @property
        def elementCount(self):
            return self._element_count

        @property
        def polygons(self):
            return self._polygons

    layers = [MockLayer(2), MockLayer(1)]  # 2 + 1 = 3 segments
    summary = _cura_native_core.summarize_preview_layers(layers)
    assert summary == {"layer_count": 2, "segment_count": 3}


def test_native_preview_summary_propagates_element_count_errors():
    class BrokenLayer:
        @property
        def polygons(self):
            return []

        @property
        def elementCount(self):
            raise RuntimeError("elementCount failed")

    with pytest.raises(RuntimeError, match = "elementCount failed"):
        _cura_native_core.summarize_preview_layers([BrokenLayer()])


def test_native_settings_resolver_uses_cura_stack_order():
    stacks = [
        {"type": "definition", "settings": {"speed": {"value": 50}}},
        {"type": "quality", "settings": {"speed": {"value": 60}}},
        {"type": "user", "settings": {"speed": {"value": 70}}},
    ]

    assert _cura_native_core.resolve_setting(stacks, "speed", "value") == 70
    assert _cura_native_core.resolve_setting(stacks, "missing", "value") is None


def test_native_settings_resolver_walks_real_stack_containers_without_stack_get_property():
    class Container:
        def __init__(self, values = None):
            self._values = values or {}

        def hasProperty(self, key, property_name):
            return key in self._values and property_name in self._values[key]

        def getProperty(self, key, property_name):
            return self._values[key][property_name]

    class Stack:
        def __init__(self):
            self._containers = [
                Container({"speed": {"value": 70}}),
                Container(),
                Container(),
                Container({"speed": {"value": 60}}),
                Container(),
                Container(),
                Container(),
                Container({"speed": {"value": 50}}),
            ]
            self._extruders = {}

        def getProperty(self, key, property_name):
            raise RuntimeError("stack.getProperty should not be used")

    stack = Stack()

    assert _cura_native_core.resolve_setting(stack, "speed", "value") == 70
    assert _cura_native_core.resolve_setting(stack, "missing", "value") is None


def test_native_settings_resolver_routes_global_limit_to_extruder_without_stack_get_property():
    class Container:
        def __init__(self, values = None):
            self._values = values or {}

        def hasProperty(self, key, property_name):
            return key in self._values and property_name in self._values[key]

        def getProperty(self, key, property_name):
            return self._values[key][property_name]

    class ExtruderStack:
        def __init__(self, position):
            self._next_stack = None
            self._position = position
            self._containers = [
                Container(),
                Container(),
                Container(),
                Container({"speed": {"value": 85}}),
                Container(),
                Container(),
                Container(),
                Container({"speed": {"settable_per_extruder": True}}),
            ]

        def getProperty(self, key, property_name):
            raise RuntimeError("extruder stack.getProperty should not be used")

        def getMetaDataEntry(self, key, fallback = None):
            assert key == "position"
            return str(self._position)

    class GlobalStack:
        def __init__(self, extruder_stack):
            self._containers = [
                Container(),
                Container(),
                Container(),
                Container(),
                Container(),
                Container(),
                Container(),
                Container({"speed": {"value": 40, "limit_to_extruder": 0, "settable_per_extruder": True}}),
            ]
            self._extruders = {"0": extruder_stack}

        def getProperty(self, key, property_name):
            raise RuntimeError("global stack.getProperty should not be used")

    extruder_stack = ExtruderStack(0)
    global_stack = GlobalStack(extruder_stack)
    extruder_stack._next_stack = global_stack

    assert _cura_native_core.resolve_setting(global_stack, "speed", "value") == 85


def test_native_settings_resolver_routes_expression_backed_global_limit_to_extruder():
    class Container:
        def __init__(self, values = None):
            self._values = values or {}

        def hasProperty(self, key, property_name):
            return key in self._values and property_name in self._values[key]

        def getProperty(self, key, property_name):
            return self._values[key][property_name]

    class ExtruderStack:
        def __init__(self, position):
            self._next_stack = None
            self._position = position
            self._containers = [
                Container(),
                Container(),
                Container(),
                Container({"speed": {"value": 85}}),
                Container(),
                Container(),
                Container(),
                Container({"speed": {"settable_per_extruder": True}}),
            ]

        def getProperty(self, key, property_name):
            raise RuntimeError("extruder stack.getProperty should not be used")

        def getMetaDataEntry(self, key, fallback = None):
            assert key == "position"
            return str(self._position)

    class GlobalStack:
        def __init__(self, extruder_stack):
            self._containers = [
                Container(),
                Container(),
                Container(),
                Container(),
                Container(),
                Container(),
                Container(),
                Container({
                    "speed": {
                        "value": 40,
                        "limit_to_extruder": "wall_0_extruder_nr if wall_x_extruder_nr == wall_0_extruder_nr else -1",
                        "settable_per_extruder": True,
                    },
                    "wall_0_extruder_nr": {"value": 0},
                    "wall_x_extruder_nr": {"value": 0},
                }),
            ]
            self._extruders = {"0": extruder_stack}

        def getProperty(self, key, property_name):
            if key == "speed" and property_name == "limit_to_extruder":
                return 0
            raise RuntimeError("global stack.getProperty should only resolve expression-backed limits")

    extruder_stack = ExtruderStack(0)
    global_stack = GlobalStack(extruder_stack)
    extruder_stack._next_stack = global_stack

    assert _cura_native_core.resolve_setting(global_stack, "speed", "value") == 85


def test_native_settings_resolver_routes_setting_function_backed_global_limit_to_extruder():
    class SettingFunction:
        def __call__(self, stack):
            return 0

    class Container:
        def __init__(self, values = None):
            self._values = values or {}

        def hasProperty(self, key, property_name):
            return key in self._values and property_name in self._values[key]

        def getProperty(self, key, property_name):
            return self._values[key][property_name]

    class ExtruderStack:
        def __init__(self, position):
            self._next_stack = None
            self._position = position
            self._containers = [
                Container(),
                Container(),
                Container(),
                Container({"speed": {"value": 85}}),
                Container(),
                Container(),
                Container(),
                Container({"speed": {"settable_per_extruder": True}}),
            ]

        def getProperty(self, key, property_name):
            raise RuntimeError("extruder stack.getProperty should not be used")

        def getMetaDataEntry(self, key, fallback = None):
            assert key == "position"
            return str(self._position)

    class GlobalStack:
        def __init__(self, extruder_stack):
            self._containers = [
                Container(),
                Container(),
                Container(),
                Container(),
                Container(),
                Container(),
                Container(),
                Container({
                    "speed": {
                        "value": 40,
                        "limit_to_extruder": SettingFunction(),
                        "settable_per_extruder": True,
                    },
                }),
            ]
            self._extruders = {"0": extruder_stack}

        def getProperty(self, key, property_name):
            raise RuntimeError("global stack.getProperty should not be used for function-backed limits")

    extruder_stack = ExtruderStack(0)
    global_stack = GlobalStack(extruder_stack)
    extruder_stack._next_stack = global_stack

    assert _cura_native_core.resolve_setting(global_stack, "speed", "value") == 85


def test_native_settings_resolver_inherits_settable_when_global_limit_routes_to_extruder():
    class Container:
        def __init__(self, values = None):
            self._values = values or {}

        def hasProperty(self, key, property_name):
            return key in self._values and property_name in self._values[key]

        def getProperty(self, key, property_name):
            return self._values[key][property_name]

    class ExtruderStack:
        def __init__(self, position):
            self._next_stack = None
            self._position = position
            self._containers = [
                Container(),
                Container(),
                Container(),
                Container({"speed": {"value": 85}}),
                Container(),
                Container(),
                Container(),
                Container(),
            ]

        def getProperty(self, key, property_name):
            raise RuntimeError("extruder stack.getProperty should not be used")

        def getMetaDataEntry(self, key, fallback = None):
            assert key == "position"
            return str(self._position)

    class GlobalStack:
        def __init__(self, extruder_stack):
            self._containers = [
                Container(),
                Container(),
                Container(),
                Container(),
                Container(),
                Container(),
                Container(),
                Container({"speed": {"value": 40, "limit_to_extruder": 0, "settable_per_extruder": True}}),
            ]
            self._extruders = {"0": extruder_stack}

        def getProperty(self, key, property_name):
            raise RuntimeError("global stack.getProperty should not be used")

    extruder_stack = ExtruderStack(0)
    global_stack = GlobalStack(extruder_stack)
    extruder_stack._next_stack = global_stack

    assert _cura_native_core.resolve_setting(global_stack, "speed", "value") == 85


def test_native_settings_resolver_falls_back_when_global_limit_target_is_missing():
    class Container:
        def __init__(self, values = None):
            self._values = values or {}

        def hasProperty(self, key, property_name):
            return key in self._values and property_name in self._values[key]

        def getProperty(self, key, property_name):
            return self._values[key][property_name]

    class ExtruderStack:
        def __init__(self, position):
            self._next_stack = None
            self._position = position
            self._containers = [
                Container(),
                Container(),
                Container(),
                Container({"speed": {"value": 85}}),
                Container(),
                Container(),
                Container(),
                Container({"speed": {"settable_per_extruder": True}}),
            ]

        def getProperty(self, key, property_name):
            raise RuntimeError("extruder stack.getProperty should not be used")

        def getMetaDataEntry(self, key, fallback = None):
            assert key == "position"
            return str(self._position)

    class GlobalStack:
        def __init__(self, extruder_stack):
            self._containers = [
                Container(),
                Container(),
                Container(),
                Container(),
                Container(),
                Container(),
                Container(),
                Container({"speed": {"value": 40, "limit_to_extruder": 0, "settable_per_extruder": True}}),
            ]
            self._extruders = {"1": extruder_stack}

        def getProperty(self, key, property_name):
            raise RuntimeError("global stack.getProperty should not be used")

    extruder_stack = ExtruderStack(1)
    global_stack = GlobalStack(extruder_stack)
    extruder_stack._next_stack = global_stack

    assert _cura_native_core.resolve_setting(global_stack, "speed", "value") == 40


def test_native_settings_resolver_treats_missing_settable_per_extruder_as_global():
    class Container:
        def __init__(self, values = None):
            self._values = values or {}

        def hasProperty(self, key, property_name):
            return key in self._values and property_name in self._values[key]

        def getProperty(self, key, property_name):
            return self._values[key][property_name]

    class GlobalStack:
        def __init__(self):
            self._containers = [
                Container(),
                Container(),
                Container(),
                Container(),
                Container(),
                Container(),
                Container(),
                Container({"speed": {"value": 40}}),
            ]
            self._extruders = {}

        def getProperty(self, key, property_name):
            raise RuntimeError("global stack.getProperty should not be used")

    class ExtruderStack:
        def __init__(self, global_stack):
            self._next_stack = global_stack
            self._containers = [
                Container(),
                Container(),
                Container(),
                Container({"speed": {"value": 85}}),
                Container(),
                Container(),
                Container(),
                Container(),
            ]

        def getProperty(self, key, property_name):
            raise RuntimeError("extruder stack.getProperty should not be used")

        def getMetaDataEntry(self, key, fallback = None):
            assert key == "position"
            return "0"

    global_stack = GlobalStack()
    extruder_stack = ExtruderStack(global_stack)

    assert _cura_native_core.resolve_setting(extruder_stack, "speed", "value") == 40


def test_native_settings_resolver_falls_back_to_python_for_formula_backed_definition_values():
    class Container:
        def __init__(self, values = None):
            self._values = values or {}

        def hasProperty(self, key, property_name):
            return key in self._values and property_name in self._values[key]

        def getProperty(self, key, property_name):
            return self._values[key][property_name]

    class Definition:
        type = "float"

    class Stack:
        def __init__(self):
            self._containers = [
                Container(),
                Container(),
                Container(),
                Container(),
                Container(),
                Container(),
                Container(),
                Container({"material_standby_temperature": {"value": "resolveOrValue('material_print_temperature')"}}),
            ]
            self._extruders = {}

        def getProperty(self, key, property_name):
            assert property_name == "value"
            assert key == "material_standby_temperature"
            return 205

        def getSettingDefinition(self, key):
            assert key == "material_standby_temperature"
            return Definition()

    assert _cura_native_core.resolve_setting(Stack(), "material_standby_temperature", "value") == 205


def test_native_slicing_backend_payload_builder_sorts_and_filters_plugins():
    class BackendPlugin:
        def __init__(self, plugin_id, use, slots, address, port, plugin_name, plugin_version):
            self._id = plugin_id
            self._use = use
            self._slots = slots
            self._address = address
            self._port = port
            self._plugin_name = plugin_name
            self._plugin_version = plugin_version

        def getId(self):
            return self._id

        def usePlugin(self):
            return self._use

        def getSupportedSlots(self):
            return self._slots

        def getAddress(self):
            return self._address

        def getPort(self):
            return self._port

        def getPluginId(self):
            return self._plugin_name

        def getVersion(self):
            return self._plugin_version

    payload = _cura_native_core.build_backend_plugin_payload([
        BackendPlugin("z", True, ["b"], "10.0.0.2", 2, "Zed", "2"),
        BackendPlugin("a", True, ["a", "c"], "10.0.0.1", 1, "Alpha", "1"),
        BackendPlugin("m", False, ["skip"], "10.0.0.3", 3, "Muted", "3"),
    ])

    assert payload == [
        {"id": "a", "address": "10.0.0.1", "port": 1, "plugin_name": "Alpha", "plugin_version": "1"},
        {"id": "c", "address": "10.0.0.1", "port": 1, "plugin_name": "Alpha", "plugin_version": "1"},
        {"id": "b", "address": "10.0.0.2", "port": 2, "plugin_name": "Zed", "plugin_version": "2"},
    ]


def test_native_slicing_backend_payload_builder_treats_missing_use_as_disabled():
    class DisabledPlugin:
        def getId(self):
            return "disabled"

        def usePlugin(self):
            return False

        def getSupportedSlots(self):
            return ["skip"]

        def getAddress(self):
            return "10.0.0.1"

        def getPort(self):
            return 1

        def getPluginId(self):
            return "Plugin"

        def getVersion(self):
            return "1"

    assert _cura_native_core.build_backend_plugin_payload([DisabledPlugin()]) == []


def test_native_slicing_backend_payload_builder_rejects_invalid_enabled_slots():
    with pytest.raises(TypeError, match = "slots must be a sequence"):
        class BadSlotsPlugin:
            def getId(self):
                return "bad-slots"

            def usePlugin(self):
                return True

            def getSupportedSlots(self):
                return 1

            def getAddress(self):
                return "10.0.0.1"

            def getPort(self):
                return 1

            def getPluginId(self):
                return "Plugin"

            def getVersion(self):
                return "1"

        _cura_native_core.build_backend_plugin_payload([
            BadSlotsPlugin()
        ])


def test_native_slicing_backend_message_appender_owns_arcus_assignment():
    class BackendPlugin:
        def __init__(self, plugin_id, slots):
            self._id = plugin_id
            self._slots = slots

        def getId(self):
            return self._id

        def usePlugin(self):
            return True

        def getSupportedSlots(self):
            return self._slots

        def getAddress(self):
            return "10.0.0.1"

        def getPort(self):
            return 100

        def getPluginId(self):
            return "Plugin"

        def getVersion(self):
            return "1"

    class SliceMessage:
        def __init__(self):
            self.engine_plugins = []

        def addRepeatedMessage(self, name):
            assert name == "engine_plugins"
            message = type("PluginMessage", (), {})()
            self.engine_plugins.append(message)
            return message

    message = SliceMessage()

    _cura_native_core.append_backend_plugin_messages(message, [
        BackendPlugin("z", ["b"]),
        BackendPlugin("a", ["a"]),
    ])

    assert [(plugin.id, plugin.address, plugin.port, plugin.plugin_name, plugin.plugin_version) for plugin in message.engine_plugins] == [
        ("a", "10.0.0.1", 100, "Plugin", "1"),
        ("b", "10.0.0.1", 100, "Plugin", "1"),
    ]


class NativeMessage:
    def addRepeatedMessage(self, name):
        message = NativeMessage()
        if not hasattr(self, name):
            setattr(self, name, [])
        getattr(self, name).append(message)
        return message

    def getMessage(self, name):
        if not hasattr(self, name):
            setattr(self, name, NativeMessage())
        return getattr(self, name)


def test_native_global_settings_message_appender_owns_arcus_assignment():
    message = NativeMessage()

    _cura_native_core.append_global_settings_message(message, {
        "speed": 70,
        "machine_name": "S5",
    })

    assert [(setting.name, setting.value) for setting in message.global_settings.settings] == [
        ("speed", b"70"),
        ("machine_name", b"S5"),
    ]


def test_native_global_inherits_stack_message_appender_owns_arcus_assignment():
    class Stack:
        def getAllKeys(self):
            return ["global", "left", "rounded"]

        def getProperty(self, key, property_name):
            assert property_name == "limit_to_extruder"
            return {"global": -1, "left": 0, "rounded": 2.5}[key]

    message = NativeMessage()

    _cura_native_core.append_global_inherits_stack_message(message, Stack())

    assert [(setting.name, setting.extruder) for setting in message.limit_to_extruder] == [
        ("left", 0),
        ("rounded", 2),
    ]


def test_native_global_inherits_stack_message_skips_missing_extruder_limits():
    class Stack:
        def getAllKeys(self):
            return ["global", "left"]

        def getProperty(self, key, property_name):
            assert property_name == "limit_to_extruder"
            return {"global": None, "left": 0}[key]

    message = NativeMessage()

    _cura_native_core.append_global_inherits_stack_message(message, Stack())

    assert [(setting.name, setting.extruder) for setting in message.limit_to_extruder] == [("left", 0)]


def test_native_global_inherits_stack_message_rejects_non_finite_extruder_limits():
    class Stack:
        def getAllKeys(self):
            return ["bad"]

        def getProperty(self, key, property_name):
            assert key == "bad"
            assert property_name == "limit_to_extruder"
            return float("nan")

    with pytest.raises(ValueError):
        _cura_native_core.append_global_inherits_stack_message(NativeMessage(), Stack())


def test_native_global_inherits_stack_message_evaluates_expression_backed_limits():
    class Container:
        def __init__(self, values = None):
            self._values = values or {}

        def hasProperty(self, key, property_name):
            return key in self._values and property_name in self._values[key]

        def getProperty(self, key, property_name):
            return self._values[key][property_name]

    class Stack:
        _containers = [
            Container({
                "global": {"limit_to_extruder": "-1"},
                "left": {"limit_to_extruder": "wall_0_extruder_nr"},
            })
        ]

        def getAllKeys(self):
            return ["global", "left"]

        def getProperty(self, key, property_name):
            assert property_name == "limit_to_extruder"
            return {"global": -1, "left": 0}[key]

    message = NativeMessage()

    _cura_native_core.append_global_inherits_stack_message(message, Stack())

    assert [(setting.name, setting.extruder) for setting in message.limit_to_extruder] == [("left", 0)]


def test_native_global_inherits_stack_message_evaluates_setting_function_backed_limits():
    class SettingFunction:
        def __call__(self, stack):
            return 0

    class Container:
        def __init__(self, values = None):
            self._values = values or {}

        def hasProperty(self, key, property_name):
            return key in self._values and property_name in self._values[key]

        def getProperty(self, key, property_name):
            return self._values[key][property_name]

    class Stack:
        _containers = [
            Container({
                "left": {"limit_to_extruder": SettingFunction()},
            })
        ]

        def getAllKeys(self):
            return ["left"]

        def getProperty(self, key, property_name):
            raise RuntimeError("stack.getProperty should not be used for function-backed limits")

    message = NativeMessage()

    _cura_native_core.append_global_inherits_stack_message(message, Stack())

    assert [(setting.name, setting.extruder) for setting in message.limit_to_extruder] == [("left", 0)]


def test_native_extruder_settings_message_appender_filters_settable_settings():
    class Definition:
        def __init__(self, enabled_keys):
            self._enabled_keys = enabled_keys

        def getProperty(self, key, property_name):
            assert property_name == "settable_per_extruder"
            return key in self._enabled_keys

    class NextStack:
        def getBottom(self):
            return Definition({"speed"})

    class Stack:
        def getMetaDataEntry(self, key):
            assert key == "position"
            return "1"

        def getNextStack(self):
            return NextStack()

        def getBottom(self):
            return Definition({"material_guid"})

    message = NativeMessage()

    _cura_native_core.append_extruder_settings_message(message, Stack(), {
        "speed": 70,
        "material_guid": "guid",
        "machine_width": 330,
    })

    assert message.extruders[0].id == 1
    assert [(setting.name, setting.value) for setting in message.extruders[0].settings.settings] == [
        ("speed", b"70"),
        ("material_guid", b"guid"),
    ]


def test_native_extruder_settings_message_appender_short_circuits_global_settable():
    class GlobalDefinition:
        def getProperty(self, key, property_name):
            assert property_name == "settable_per_extruder"
            return True

    class OwnDefinition:
        def getProperty(self, key, property_name):
            raise RuntimeError("own definition should not be queried")

    class NextStack:
        def getBottom(self):
            return GlobalDefinition()

    class Stack:
        def getMetaDataEntry(self, key):
            assert key == "position"
            return "1"

        def getNextStack(self):
            return NextStack()

        def getBottom(self):
            return OwnDefinition()

    message = NativeMessage()

    _cura_native_core.append_extruder_settings_message(message, Stack(), {"speed": 70})

    assert [(setting.name, setting.value) for setting in message.extruders[0].settings.settings] == [("speed", b"70")]


def test_native_all_extruder_settings_message_appender_uses_cache_and_material_guid():
    class Definition:
        def getProperty(self, key, property_name):
            assert property_name == "settable_per_extruder"
            return True

    class NextStack:
        def getBottom(self):
            return Definition()

    class Material:
        def __init__(self, guid):
            self._guid = guid

        def getMetaDataEntry(self, key, fallback):
            assert key == "GUID"
            return self._guid

    class ExtruderStack:
        def __init__(self, position, extruder_nr, guid):
            self._position = position
            self._extruder_nr = extruder_nr
            self.material = Material(guid)

        def getProperty(self, key, property_name):
            assert key == "extruder_nr"
            assert property_name == "value"
            return self._extruder_nr

        def getMetaDataEntry(self, key):
            assert key == "position"
            return self._position

        def getNextStack(self):
            return NextStack()

        def getBottom(self):
            return Definition()

    class GlobalStack:
        extruderList = [ExtruderStack(0, 0, "left"), ExtruderStack(1, 1, "right")]

    message = NativeMessage()

    _cura_native_core.append_all_extruder_settings_messages(message, GlobalStack(), {
        "0": {"speed": 40},
        "1": {"speed": 50},
    })

    assert [(extruder.id, {setting.name: setting.value for setting in extruder.settings.settings}) for extruder in message.extruders] == [
        (0, {"speed": b"40", "material_guid": b"left"}),
        (1, {"speed": b"50", "material_guid": b"right"}),
    ]


def test_native_per_object_settings_message_appender_adds_relation_keys():
    requires_target = object()
    other_relation_type = object()

    class Target:
        def __init__(self, key, relations = None):
            self.key = key
            self.relations = relations or []

    class Relation:
        def __init__(self, role, relation_type, target):
            self.role = role
            self.type = relation_type
            self.target = target

    related_target = Target("wall_line_count")
    relation = Relation("value", other_relation_type, related_target)
    skipped_relation = Relation("value", requires_target, Target("skipped"))

    class Definition:
        relations = [relation, skipped_relation]

    class Instance:
        definition = Definition()

    class Top:
        def getAllKeys(self):
            return {"wall_thickness"}

        def getInstance(self, key):
            assert key == "wall_thickness"
            return Instance()

    class Stack:
        def getTop(self):
            return Top()

        def getProperty(self, key, property_name):
            if property_name == "limit_to_extruder":
                return -1
            assert property_name == "value"
            return {
                "wall_thickness": 1.2,
                "wall_line_count": 3,
                "extruder_nr": 0,
            }[key]

    class Node:
        def callDecoration(self, name):
            assert name == "getStack"
            return Stack()

    message = NativeMessage()

    _cura_native_core.append_per_object_settings_message(message, Node(), requires_target)

    assert {setting.name: setting.value for setting in message.settings} == {
        "wall_thickness": b"1.2",
        "wall_line_count": b"3",
        "extruder_nr": b"0",
    }


def test_native_per_object_settings_message_uses_real_stack_containers_without_stack_get_property():
    from UM.Settings.SettingInstance import InstanceState

    requires_target = object()
    other_relation_type = object()

    class Container:
        def __init__(self, values = None):
            self._values = values or {}

        def hasProperty(self, key, property_name):
            return key in self._values and property_name in self._values[key]

        def getProperty(self, key, property_name):
            return self._values[key][property_name]

    class Target:
        def __init__(self, key, relations = None):
            self.key = key
            self.relations = relations or []

    class Relation:
        def __init__(self, role, relation_type, target):
            self.role = role
            self.type = relation_type
            self.target = target

    related_target = Target("wall_line_count")
    relation = Relation("value", other_relation_type, related_target)

    class Definition:
        relations = [relation]

    class Instance:
        definition = Definition()

    class Top:
        def getAllKeys(self):
            return {"wall_thickness"}

        def getInstance(self, key):
            assert key == "wall_thickness"
            return Instance()

    class Stack:
        def __init__(self):
            self._containers = [
                Container({
                    "wall_thickness": {"value": 1.2, "state": InstanceState.User, "limit_to_extruder": -1},
                    "extruder_nr": {"value": 0, "state": InstanceState.User, "limit_to_extruder": -1},
                }),
                Container(),
                Container(),
                Container(),
                Container(),
                Container(),
                Container(),
                Container({"wall_line_count": {"value": 3, "limit_to_extruder": -1}}),
            ]

        def getTop(self):
            return Top()

        def getProperty(self, key, property_name):
            raise RuntimeError("stack.getProperty should not be used")

    class Node:
        def callDecoration(self, name):
            assert name == "getStack"
            return Stack()

    message = NativeMessage()

    _cura_native_core.append_per_object_settings_message(message, Node(), requires_target)

    assert {setting.name: setting.value for setting in message.settings} == {
        "wall_thickness": b"1.2",
        "wall_line_count": b"3",
        "extruder_nr": b"0",
    }


def test_native_per_object_settings_message_falls_back_for_instance_formulas():
    from UM.Settings.SettingInstance import InstanceState

    requires_target = object()

    class Container:
        def __init__(self, values = None):
            self._values = values or {}

        def hasProperty(self, key, property_name):
            return key in self._values and property_name in self._values[key]

        def getProperty(self, key, property_name):
            return self._values[key][property_name]

    class Definition:
        relations = []

    class Instance:
        definition = Definition()

    class Top:
        def getAllKeys(self):
            return {"wall_thickness"}

        def getInstance(self, key):
            assert key == "wall_thickness"
            return Instance()

    class Stack:
        def __init__(self):
            self._containers = [
                Container({
                    "wall_thickness": {"value": "=round(layer_height * 3, 2)", "state": InstanceState.User, "limit_to_extruder": -1},
                    "extruder_nr": {"value": 0, "state": InstanceState.User, "limit_to_extruder": -1},
                }),
                Container(),
                Container(),
                Container(),
                Container(),
                Container(),
                Container(),
                Container(),
            ]

        def getTop(self):
            return Top()

        def getProperty(self, key, property_name):
            assert property_name == "value"
            return {
                "wall_thickness": 1.2,
                "extruder_nr": 0,
            }[key]

    class Node:
        def callDecoration(self, name):
            assert name == "getStack"
            return Stack()

    message = NativeMessage()

    _cura_native_core.append_per_object_settings_message(message, Node(), requires_target)

    assert {setting.name: setting.value for setting in message.settings} == {
        "wall_thickness": b"1.2",
        "extruder_nr": b"0",
    }


def test_native_settings_resolver_treats_real_per_object_stack_with_next_stack_as_per_object():
    from UM.Settings.SettingInstance import InstanceState
    from cura.Settings.PerObjectContainerStack import PerObjectContainerStack

    class Container:
        def __init__(self, values = None):
            self._values = values or {}

        def hasProperty(self, key, property_name):
            return key in self._values and property_name in self._values[key]

        def getProperty(self, key, property_name):
            return self._values[key][property_name]

    stack = PerObjectContainerStack(container_id = "per-object-native-test")
    stack._next_stack = object()
    stack._containers = [
        Container({"wall_thickness": {"value": 1.2, "state": InstanceState.Default, "limit_to_extruder": -1}}),
        Container(),
        Container(),
        Container(),
        Container(),
        Container(),
        Container(),
        Container({"wall_thickness": {"value": 0.8, "limit_to_extruder": -1}}),
    ]

    assert _cura_native_core.resolve_setting(stack, "wall_thickness", "value") == 0.8


def test_native_settings_resolver_routes_real_per_object_limit_to_extruder(monkeypatch):
    from UM.Settings.SettingInstance import InstanceState
    from cura.Settings.PerObjectContainerStack import PerObjectContainerStack

    class Container:
        def __init__(self, values = None):
            self._values = values or {}

        def hasProperty(self, key, property_name):
            return key in self._values and property_name in self._values[key]

        def getProperty(self, key, property_name):
            return self._values[key][property_name]

    class GlobalStack:
        def __init__(self, extruder_stack):
            self._extruders = {"1": extruder_stack}

    class ExtruderStack:
        def __init__(self):
            self._next_stack = None
            self._containers = [
                Container(),
                Container(),
                Container(),
                Container({"wall_thickness": {"value": 0.35}}),
                Container(),
                Container(),
                Container(),
                Container({"wall_thickness": {"settable_per_extruder": True}}),
            ]

        def getProperty(self, key, property_name):
            raise RuntimeError("extruder stack.getProperty should not be used")

        def getMetaDataEntry(self, key, fallback = None):
            assert key == "position"
            return "1"

    extruder_stack = ExtruderStack()
    global_stack = GlobalStack(extruder_stack)
    extruder_stack._next_stack = global_stack
    monkeypatch.setattr("UM.Application.Application.getInstance", lambda: type("App", (), {"getGlobalContainerStack": lambda self: global_stack})())

    stack = PerObjectContainerStack(container_id = "per-object-native-limit-test")
    stack._next_stack = object()
    stack._containers = [
        Container({"wall_thickness": {"state": InstanceState.Default, "limit_to_extruder": 1, "settable_per_extruder": True}}),
        Container(),
        Container(),
        Container(),
        Container(),
        Container(),
        Container(),
        Container(),
    ]

    assert _cura_native_core.resolve_setting(stack, "wall_thickness", "value") == 0.35


def test_native_settings_resolver_routes_inherited_real_per_object_limit_to_extruder(monkeypatch):
    from UM.Settings.SettingInstance import InstanceState
    from cura.Settings.PerObjectContainerStack import PerObjectContainerStack

    class Container:
        def __init__(self, values = None):
            self._values = values or {}

        def hasProperty(self, key, property_name):
            return key in self._values and property_name in self._values[key]

        def getProperty(self, key, property_name):
            return self._values[key][property_name]

    class GlobalStack:
        def __init__(self, extruder_stack):
            self._containers = [
                Container(),
                Container(),
                Container(),
                Container(),
                Container(),
                Container(),
                Container(),
                Container({"wall_thickness": {"limit_to_extruder": 1, "settable_per_extruder": True}}),
            ]
            self._extruders = {"1": extruder_stack}

    class ExtruderStack:
        def __init__(self):
            self._next_stack = None
            self._containers = [
                Container(),
                Container(),
                Container(),
                Container({"wall_thickness": {"value": 0.35}}),
                Container(),
                Container(),
                Container(),
                Container(),
            ]

        def getProperty(self, key, property_name):
            raise RuntimeError("extruder stack.getProperty should not be used")

        def getMetaDataEntry(self, key, fallback = None):
            assert key == "position"
            return "1"

    extruder_stack = ExtruderStack()
    global_stack = GlobalStack(extruder_stack)
    extruder_stack._next_stack = global_stack
    monkeypatch.setattr("UM.Application.Application.getInstance", lambda: type("App", (), {"getGlobalContainerStack": lambda self: global_stack})())

    stack = PerObjectContainerStack(container_id = "per-object-native-inherited-limit-test")
    stack._next_stack = extruder_stack
    stack._containers = [
        Container({"wall_thickness": {"value": 0.8, "state": InstanceState.Default}}),
        Container(),
        Container(),
        Container(),
        Container(),
        Container(),
        Container(),
        Container(),
    ]

    assert _cura_native_core.resolve_setting(stack, "wall_thickness", "value") == 0.35


def test_native_per_object_settings_message_appender_validates_extruder_limits():
    class Top:
        def getAllKeys(self):
            return {"wall_thickness"}

        def getInstance(self, key):
            return type("Instance", (), {"definition": type("Definition", (), {"relations": []})()})()

    class Stack:
        def getTop(self):
            return Top()

        def getProperty(self, key, property_name):
            if property_name == "limit_to_extruder":
                return float("inf")
            return 1.2

    class Node:
        def callDecoration(self, name):
            assert name == "getStack"
            return Stack()

    with pytest.raises(ValueError):
        _cura_native_core.append_per_object_settings_message(NativeMessage(), Node(), object())


def test_native_per_object_settings_message_skips_missing_extruder_limits():
    class Top:
        def getAllKeys(self):
            return {"wall_thickness"}

        def getInstance(self, key):
            return type("Instance", (), {"definition": type("Definition", (), {"relations": []})()})()

    class Stack:
        def getTop(self):
            return Top()

        def getProperty(self, key, property_name):
            if property_name == "limit_to_extruder":
                return None
            if property_name == "value":
                return {"wall_thickness": 1.2, "extruder_nr": 0}[key]
            raise AssertionError((key, property_name))

    class Node:
        def callDecoration(self, name):
            assert name == "getStack"
            return Stack()

    message = NativeMessage()

    _cura_native_core.append_per_object_settings_message(message, Node(), object())

    assert {setting.name: setting.value for setting in message.settings} == {
        "wall_thickness": b"1.2",
        "extruder_nr": b"0",
    }


def test_native_per_object_settings_message_preserves_original_limit_for_related_settings(monkeypatch):
    from UM.Settings.SettingInstance import InstanceState
    from cura.Settings.PerObjectContainerStack import PerObjectContainerStack

    class Target:
        def __init__(self, key):
            self.key = key
            self.relations = []

    class Relation:
        role = "value"
        type = object()

        def __init__(self, key):
            self.target = Target(key)

    class Container:
        def __init__(self, values = None):
            self._values = values or {}

        def hasProperty(self, key, property_name):
            return key in self._values and property_name in self._values[key]

        def getProperty(self, key, property_name):
            return self._values[key][property_name]

        def getAllKeys(self):
            return set(self._values)

        def getInstance(self, key):
            relations = [Relation("line_width")] if key == "skin_line_width" else []
            return type("Instance", (), {"definition": type("Definition", (), {"relations": relations})()})()

    class GlobalStack:
        def __init__(self, extruder_stack):
            self._containers = [
                Container(),
                Container(),
                Container(),
                Container(),
                Container(),
                Container(),
                Container(),
                Container({"line_width": {"settable_per_extruder": True}}),
            ]
            self._extruders = {"2": extruder_stack}

    class ExtruderStack:
        def __init__(self):
            self._next_stack = None
            self._containers = [
                Container(),
                Container(),
                Container(),
                Container({"line_width": {"value": 0.8}}),
                Container(),
                Container(),
                Container(),
                Container(),
            ]

        def getProperty(self, key, property_name):
            raise RuntimeError("extruder stack.getProperty should not be used")

        def getMetaDataEntry(self, key, fallback = None):
            assert key == "position"
            return "2"

    extruder_stack = ExtruderStack()
    global_stack = GlobalStack(extruder_stack)
    extruder_stack._next_stack = global_stack
    monkeypatch.setattr("UM.Application.Application.getInstance", lambda: type("App", (), {"getGlobalContainerStack": lambda self: global_stack})())

    stack = PerObjectContainerStack(container_id = "per-object-native-related-limit-test")
    stack._next_stack = extruder_stack
    stack._containers = [
        Container({"skin_line_width": {"value": 0.42, "state": InstanceState.User, "limit_to_extruder": 2}}),
        Container(),
        Container(),
        Container(),
        Container(),
        Container(),
        Container(),
        Container({
            "line_width": {"value": 0.4, "state": InstanceState.Default, "limit_to_extruder": -1},
            "extruder_nr": {"value": 0, "state": InstanceState.Default, "limit_to_extruder": -1},
        }),
    ]

    class Node:
        def callDecoration(self, name):
            assert name == "getStack"
            return stack

    message = NativeMessage()

    _cura_native_core.append_per_object_settings_message(message, Node(), object())

    assert {setting.name: setting.value for setting in message.settings}["line_width"] == b"0.8"


def test_native_per_object_settings_message_keeps_ambiguous_related_settings_on_local_stack(monkeypatch):
    from UM.Settings.SettingInstance import InstanceState
    from cura.Settings.PerObjectContainerStack import PerObjectContainerStack

    class Target:
        def __init__(self, key):
            self.key = key
            self.relations = []

    class Relation:
        role = "value"
        type = object()

        def __init__(self, key):
            self.target = Target(key)

    class Container:
        def __init__(self, values = None):
            self._values = values or {}

        def hasProperty(self, key, property_name):
            return key in self._values and property_name in self._values[key]

        def getProperty(self, key, property_name):
            return self._values[key][property_name]

        def getAllKeys(self):
            return set(self._values)

        def getInstance(self, key):
            relations = [Relation("line_width")] if key in {"skin_line_width", "infill_line_width"} else []
            return type("Instance", (), {"definition": type("Definition", (), {"relations": relations})()})()

    class GlobalStack:
        def __init__(self, extruder_stacks):
            self._containers = [
                Container(),
                Container(),
                Container(),
                Container(),
                Container(),
                Container(),
                Container(),
                Container({"line_width": {"settable_per_extruder": True}}),
            ]
            self._extruders = {stack.getMetaDataEntry("position"): stack for stack in extruder_stacks}

    class ExtruderStack:
        def __init__(self, position, line_width):
            self._position = position
            self._next_stack = None
            self._containers = [
                Container(),
                Container(),
                Container(),
                Container({"line_width": {"value": line_width}}),
                Container(),
                Container(),
                Container(),
                Container(),
            ]

        def getProperty(self, key, property_name):
            raise RuntimeError("extruder stack.getProperty should not be used")

        def getMetaDataEntry(self, key, fallback = None):
            assert key == "position"
            return str(self._position)

    extruder_stack_1 = ExtruderStack(1, 0.35)
    extruder_stack_2 = ExtruderStack(2, 0.8)
    global_stack = GlobalStack([extruder_stack_1, extruder_stack_2])
    extruder_stack_1._next_stack = global_stack
    extruder_stack_2._next_stack = global_stack
    monkeypatch.setattr("UM.Application.Application.getInstance", lambda: type("App", (), {"getGlobalContainerStack": lambda self: global_stack})())

    stack = PerObjectContainerStack(container_id = "per-object-native-ambiguous-related-limit-test")
    stack._next_stack = extruder_stack_2
    stack._containers = [
        Container({
            "skin_line_width": {"value": 0.42, "state": InstanceState.User, "limit_to_extruder": 2},
            "infill_line_width": {"value": 0.38, "state": InstanceState.User, "limit_to_extruder": 1},
        }),
        Container(),
        Container(),
        Container(),
        Container(),
        Container(),
        Container(),
        Container({
            "line_width": {"value": 0.4, "state": InstanceState.Default, "limit_to_extruder": -1},
            "extruder_nr": {"value": 0, "state": InstanceState.Default, "limit_to_extruder": -1},
        }),
    ]

    class Node:
        def callDecoration(self, name):
            assert name == "getStack"
            return stack

    message = NativeMessage()

    _cura_native_core.append_per_object_settings_message(message, Node(), object())

    assert {setting.name: setting.value for setting in message.settings}["line_width"] == b"0.4"


def test_native_per_object_settings_message_keeps_explicit_local_overrides_local(monkeypatch):
    from UM.Settings.SettingInstance import InstanceState
    from cura.Settings.PerObjectContainerStack import PerObjectContainerStack

    class Target:
        def __init__(self, key):
            self.key = key
            self.relations = []

    class Relation:
        role = "value"
        type = object()

        def __init__(self, key):
            self.target = Target(key)

    class Container:
        def __init__(self, values = None):
            self._values = values or {}

        def hasProperty(self, key, property_name):
            return key in self._values and property_name in self._values[key]

        def getProperty(self, key, property_name):
            return self._values[key][property_name]

        def getAllKeys(self):
            return set(self._values)

        def getInstance(self, key):
            relations = [Relation("line_width")] if key == "skin_line_width" else []
            return type("Instance", (), {"definition": type("Definition", (), {"relations": relations})()})()

    class GlobalStack:
        def __init__(self, extruder_stack):
            self._containers = [
                Container(),
                Container(),
                Container(),
                Container(),
                Container(),
                Container(),
                Container(),
                Container({"line_width": {"settable_per_extruder": True}}),
            ]
            self._extruders = {"2": extruder_stack}

    class ExtruderStack:
        def __init__(self):
            self._next_stack = None
            self._containers = [
                Container(),
                Container(),
                Container(),
                Container({"line_width": {"value": 0.8}}),
                Container(),
                Container(),
                Container(),
                Container(),
            ]

        def getProperty(self, key, property_name):
            raise RuntimeError("extruder stack.getProperty should not be used")

        def getMetaDataEntry(self, key, fallback = None):
            assert key == "position"
            return "2"

    extruder_stack = ExtruderStack()
    global_stack = GlobalStack(extruder_stack)
    extruder_stack._next_stack = global_stack
    monkeypatch.setattr("UM.Application.Application.getInstance", lambda: type("App", (), {"getGlobalContainerStack": lambda self: global_stack})())

    stack = PerObjectContainerStack(container_id = "per-object-native-explicit-override-test")
    stack._next_stack = extruder_stack
    stack._containers = [
        Container({
            "skin_line_width": {"value": 0.42, "state": InstanceState.User, "limit_to_extruder": 2},
            "line_width": {"value": 0.44, "state": InstanceState.User, "limit_to_extruder": -1},
        }),
        Container(),
        Container(),
        Container(),
        Container(),
        Container(),
        Container(),
        Container({
            "extruder_nr": {"value": 0, "state": InstanceState.Default, "limit_to_extruder": -1},
        }),
    ]

    class Node:
        def callDecoration(self, name):
            assert name == "getStack"
            return stack

    message = NativeMessage()

    _cura_native_core.append_per_object_settings_message(message, Node(), object())

    assert {setting.name: setting.value for setting in message.settings}["line_width"] == b"0.44"


def test_native_per_object_settings_message_evaluates_expression_backed_limits():
    class Container:
        def __init__(self, values = None):
            self._values = values or {}

        def hasProperty(self, key, property_name):
            return key in self._values and property_name in self._values[key]

        def getProperty(self, key, property_name):
            return self._values[key][property_name]

    class Top:
        def getAllKeys(self):
            return {"wall_thickness"}

        def getInstance(self, key):
            return type("Instance", (), {"definition": type("Definition", (), {"relations": []})()})()

    class Stack:
        def __init__(self):
            self._containers = [
                Container({
                    "wall_thickness": {
                        "value": 1.2,
                        "limit_to_extruder": "wall_0_extruder_nr if wall_x_extruder_nr == wall_0_extruder_nr else -1",
                    },
                    "extruder_nr": {"value": 0, "limit_to_extruder": -1},
                }),
                Container(),
                Container(),
                Container(),
                Container(),
                Container(),
                Container(),
                Container({
                    "wall_0_extruder_nr": {"value": 0},
                    "wall_x_extruder_nr": {"value": 0},
                }),
            ]

        def getTop(self):
            return Top()

        def getProperty(self, key, property_name):
            if property_name == "limit_to_extruder":
                return {"wall_thickness": 0, "extruder_nr": -1}[key]
            if property_name == "value":
                return {"wall_thickness": 1.2, "extruder_nr": 0}[key]
            raise AssertionError((key, property_name))

    class Node:
        def callDecoration(self, name):
            assert name == "getStack"
            return Stack()

    message = NativeMessage()

    _cura_native_core.append_per_object_settings_message(message, Node(), object())

    assert {setting.name: setting.value for setting in message.settings} == {
        "wall_thickness": b"1.2",
        "extruder_nr": b"0",
    }


def test_native_per_object_settings_message_appender_skips_nodes_without_stack():
    class Node:
        def callDecoration(self, name):
            assert name == "getStack"
            return None

    message = NativeMessage()

    _cura_native_core.append_per_object_settings_message(message, Node(), object())

    assert not hasattr(message, "settings")


def test_native_stack_error_checker_expands_relations_and_uses_validator_fallback():
    invalid_state = object()
    requires_target = object()
    valid_state = object()

    class Target:
        key = "related"
        relations = []

    class Relation:
        role = "value"
        type = object()
        target = Target()

    class Definition:
        type = "int"
        relations = [Relation()]

    class Instance:
        definition = Definition()

    class Top:
        def getAllKeys(self):
            return {"base"}

        def getInstance(self, key):
            return Instance()

    class Stack:
        def getTop(self):
            return Top()

        def getProperty(self, key, property_name):
            if property_name == "enabled":
                return True
            if property_name == "validationState":
                return invalid_state if key == "related" else None
            raise AssertionError(property_name)

        def getSettingDefinition(self, key):
            return Definition()

    def validator_getter(definition_type):
        assert definition_type == "int"

        class Validator:
            def __init__(self, key):
                self._key = key

            def __call__(self, stack):
                return valid_state

        return Validator

    assert _cura_native_core.check_stack_for_errors(Stack(), (invalid_state,), requires_target, validator_getter) == ("related", invalid_state)


def test_native_stack_error_checker_skips_disabled_expression_backed_settings():
    invalid_state = object()
    requires_target = object()

    class Container:
        def __init__(self, values = None):
            self._values = values or {}

        def hasProperty(self, key, property_name):
            return key in self._values and property_name in self._values[key]

        def getProperty(self, key, property_name):
            return self._values[key][property_name]

    class Target:
        key = "related"
        relations = []

    class Relation:
        role = "value"
        type = object()
        target = Target()

    class Definition:
        type = "int"
        relations = [Relation()]

    class Instance:
        definition = Definition()

    class Top:
        def getAllKeys(self):
            return {"base"}

        def getInstance(self, key):
            return Instance()

    class Stack:
        def __init__(self):
            self._containers = [
                Container({"related": {"enabled": "resolveOrValue('base')"}}),
                Container(),
                Container(),
                Container(),
                Container(),
                Container(),
                Container(),
                Container(),
            ]

        def getTop(self):
            return Top()

        def getProperty(self, key, property_name):
            if property_name == "enabled":
                return False
            if property_name == "validationState":
                return invalid_state
            raise AssertionError(property_name)

        def getSettingDefinition(self, key):
            return Definition()

    def validator_getter(definition_type):
        assert definition_type == "int"
        raise AssertionError("validator should not run for disabled settings")

    assert _cura_native_core.check_stack_for_errors(Stack(), (invalid_state,), requires_target, validator_getter) is None


def test_native_slice_object_message_appender_owns_object_payloads():
    class Mesh:
        def getVertices(self):
            return numpy.array([[1.0, 2.0, 3.0]], dtype = numpy.float32)

        def getIndices(self):
            return None

        def getUVCoordinates(self):
            return numpy.array([[0.25, 0.75]], dtype = numpy.float32)

    class Transform:
        def __init__(self, data):
            self._data = data

        def getTransposed(self):
            return Transform(self._data.transpose())

        def getData(self):
            return self._data

    class Parent:
        def callDecoration(self, name):
            if name == "isGroup":
                return False
            raise AssertionError(name)

    class Node:
        def getParent(self):
            return Parent()

        def getMeshData(self):
            return Mesh()

        def getWorldTransformation(self):
            data = numpy.identity(4, dtype = numpy.float32)
            data[:3, 3] = [10.0, 20.0, 30.0]
            return Transform(data)

        def getName(self):
            return "part"

        def callDecoration(self, name):
            if name == "packTexture":
                return b"texture"
            if name == "getStack":
                return None
            raise AssertionError(name)

    node = Node()
    message = NativeMessage()

    _cura_native_core.append_slice_object_messages(message, [[node]], object())

    obj = message.object_lists[0].objects[0]
    assert obj.id == id(node)
    assert obj.name == "part"
    assert numpy.array_equal(obj.vertices, numpy.array([[11.0, -33.0, 22.0]], dtype = numpy.float32))
    assert numpy.array_equal(obj.uv_coordinates, numpy.array([0.25, 0.75], dtype = numpy.float32))
    assert obj.texture == b"texture"


def test_native_slice_object_message_appender_keeps_group_settings_on_object_lists():
    class Mesh:
        def getVertices(self):
            return numpy.array([[1.0, 2.0, 3.0]], dtype = numpy.float32)

        def getIndices(self):
            return None

        def getUVCoordinates(self):
            return None

    class Transform:
        def __init__(self, data):
            self._data = data

        def getTransposed(self):
            return Transform(self._data.transpose())

        def getData(self):
            return self._data

    class Top:
        def __init__(self, keys):
            self._keys = keys

        def getAllKeys(self):
            return self._keys

        def getInstance(self, key):
            return type("Instance", (), {"definition": type("Definition", (), {"relations": []})()})()

    class Stack:
        def __init__(self, values):
            self._values = values

        def getTop(self):
            return Top(set(self._values) - {"extruder_nr"})

        def getProperty(self, key, property_name):
            if property_name == "limit_to_extruder":
                return None
            if property_name == "value":
                return self._values[key]
            raise AssertionError((key, property_name))

    class Parent:
        def __init__(self, is_group, stack = None):
            self._is_group = is_group
            self._stack = stack

        def callDecoration(self, name):
            if name == "isGroup":
                return self._is_group
            if name == "getStack":
                return self._stack
            raise AssertionError(name)

    class Node:
        def __init__(self, name, parent, values):
            self._name = name
            self._parent = parent
            self._stack = Stack(values)

        def getParent(self):
            return self._parent

        def getMeshData(self):
            return Mesh()

        def getWorldTransformation(self):
            return Transform(numpy.identity(4, dtype = numpy.float32))

        def getName(self):
            return self._name

        def callDecoration(self, name):
            if name == "packTexture":
                return None
            if name == "getStack":
                return self._stack
            raise AssertionError(name)

    grouped_parent = Parent(True, Stack({"speed": 50, "extruder_nr": 0}))
    root_parent = Parent(False)
    grouped = Node("grouped", grouped_parent, {"flow": 95, "extruder_nr": 0})
    ungrouped = Node("plain", root_parent, {"temperature": 210, "extruder_nr": 0})
    message = NativeMessage()

    _cura_native_core.append_slice_object_messages(message, [[grouped], [ungrouped]], object())

    grouped_list_settings = {setting.name: setting.value for setting in message.object_lists[0].settings}
    grouped_object_settings = {setting.name: setting.value for setting in message.object_lists[0].objects[0].settings}
    ungrouped_object_settings = {setting.name: setting.value for setting in message.object_lists[1].objects[0].settings}

    assert grouped_list_settings["speed"] == b"50"
    assert grouped_object_settings["flow"] == b"95"
    assert "speed" not in grouped_object_settings
    assert ungrouped_object_settings["temperature"] == b"210"


def test_native_prepare_slice_message_owns_slice_prep_orchestration(monkeypatch):
    yield_calls = []

    monkeypatch.setattr(Job, "yieldThread", staticmethod(lambda: yield_calls.append(True)))

    class Metadata:
        def __init__(self, values):
            self._values = values

        def getMetaDataEntry(self, key, fallback = ""):
            return self._values.get(key, fallback)

    class GlobalStack:
        extruderList = []
        material = Metadata({"base_file": "mat.xml", "material": "PLA", "name": "Generic PLA", "brand": "Generic"})
        quality = Metadata({"name": "Fast"})
        qualityChanges = Metadata({})

        def getAllKeys(self):
            return [
                "machine_start_gcode",
                "material_bed_temperature",
                "material_print_temperature",
                "material_bed_temp_prepend",
                "material_print_temp_prepend",
                "speed_travel",
            ]

        def getProperty(self, key, property_name):
            if property_name == "limit_to_extruder":
                return -1
            assert property_name == "value"
            return {
                "machine_start_gcode": "G28",
                "material_bed_temperature": 60,
                "material_print_temperature": 205,
                "material_bed_temp_prepend": True,
                "material_print_temp_prepend": True,
                "speed_travel": 150,
            }[key]

        def getMetaDataEntry(self, key, fallback = ""):
            assert key == "nozzle_offsetting_for_disallowed_areas"
            return False

    class BackendPlugin:
        def getId(self):
            return "backend"

        def usePlugin(self):
            return True

        def getSupportedSlots(self):
            return ["postprocess"]

        def getAddress(self):
            return "127.0.0.1"

        def getPort(self):
            return 12345

        def getPluginId(self):
            return "NativeBackend"

        def getVersion(self):
            return "1.0.0"

    class Mesh:
        def getVertices(self):
            return numpy.array([[1.0, 2.0, 3.0]], dtype = numpy.float32)

        def getIndices(self):
            return None

        def getUVCoordinates(self):
            return numpy.array([[0.25, 0.75]], dtype = numpy.float32)

    class Transform:
        def __init__(self, data):
            self._data = data

        def getTransposed(self):
            return Transform(self._data.transpose())

        def getData(self):
            return self._data

    class Parent:
        def callDecoration(self, name):
            if name == "isGroup":
                return False
            raise AssertionError(name)

    class Node:
        def __init__(self):
            self._parent = Parent()

        def getParent(self):
            return self._parent

        def getMeshData(self):
            return Mesh()

        def getWorldTransformation(self):
            data = numpy.identity(4, dtype = numpy.float32)
            data[:3, 3] = [10.0, 20.0, 30.0]
            return Transform(data)

        def getName(self):
            return "part"

        def getAllChildren(self):
            return []

        def callDecoration(self, name):
            return {
                "getLayerData": None,
                "isSliceable": True,
                "isNonPrintingMesh": False,
                "getBuildPlateNumber": 0,
                "getPaintedExtruders": None,
                "getActiveExtruderPosition": 0,
                "isAntiOverhangMesh": False,
                "packTexture": b"texture",
                "getStack": None,
            }[name]

    class Iterator:
        def __init__(self, root):
            self._root = root

        def __iter__(self):
            return iter(self._root)

    message = NativeMessage()

    result = _cura_native_core.prepare_slice_message(
        message,
        [Node()],
        0,
        False,
        GlobalStack(),
        [],
        0,
        [BackendPlugin()],
        object(),
        Iterator,
        Iterator,
    )

    assert result == {
        "status": "finished",
        "disabled_extruders": [],
        "initial_group_count": 1,
        "filtered_group_count": 1,
    }
    assert hasattr(message, "global_settings")
    assert len(message.engine_plugins) == 1
    obj = message.object_lists[0].objects[0]
    assert obj.name == "part"
    assert numpy.array_equal(obj.vertices, numpy.array([[11.0, -33.0, 22.0]], dtype = numpy.float32))
    assert numpy.array_equal(obj.uv_coordinates, numpy.array([0.25, 0.75], dtype = numpy.float32))
    assert obj.texture == b"texture"
    assert yield_calls


def test_native_run_start_slice_job_owns_preflight_and_metadata():
    class Metadata:
        def __init__(self, values):
            self._values = values

        def getMetaDataEntry(self, key, fallback = ""):
            return self._values.get(key, fallback)

    class GlobalStack:
        extruderList = []
        material = Metadata({"base_file": "mat.xml", "material": "PLA", "name": "Generic PLA", "brand": "Generic"})
        quality = Metadata({"name": "Fast"})
        qualityChanges = Metadata({})

        def getAllKeys(self):
            return [
                "machine_start_gcode",
                "material_bed_temperature",
                "material_print_temperature",
                "material_bed_temp_prepend",
                "material_print_temp_prepend",
                "speed_travel",
            ]

        def getProperty(self, key, property_name):
            if property_name == "limit_to_extruder":
                return -1
            assert property_name == "value"
            return {
                "print_sequence": "all_at_once",
                "machine_start_gcode": "G28",
                "material_bed_temperature": 60,
                "material_print_temperature": 205,
                "material_bed_temp_prepend": True,
                "material_print_temp_prepend": True,
                "speed_travel": 150,
            }[key]

        def getMetaDataEntry(self, key, fallback = ""):
            assert key == "nozzle_offsetting_for_disallowed_areas"
            return False

    class BackendPlugin:
        def getId(self):
            return "backend"

        def usePlugin(self):
            return True

        def getSupportedSlots(self):
            return ["postprocess"]

        def getAddress(self):
            return "127.0.0.1"

        def getPort(self):
            return 12345

        def getPluginId(self):
            return "NativeBackend"

        def getVersion(self):
            return "1.0.0"

    class Mesh:
        def getVertices(self):
            return numpy.array([[1.0, 2.0, 3.0]], dtype = numpy.float32)

        def getIndices(self):
            return None

        def getUVCoordinates(self):
            return numpy.array([[0.25, 0.75]], dtype = numpy.float32)

    class Transform:
        def __init__(self, data):
            self._data = data

        def getTransposed(self):
            return Transform(self._data.transpose())

        def getData(self):
            return self._data

    class Parent:
        def callDecoration(self, name):
            if name == "isGroup":
                return False
            raise AssertionError(name)

    class Node:
        def __init__(self):
            self._parent = Parent()

        def getParent(self):
            return self._parent

        def getMeshData(self):
            return Mesh()

        def getWorldTransformation(self):
            data = numpy.identity(4, dtype = numpy.float32)
            data[:3, 3] = [10.0, 20.0, 30.0]
            return Transform(data)

        def getName(self):
            return "part"

        def callDecoration(self, name):
            return {
                "getLayerData": None,
                "isSliceable": True,
                "isNonPrintingMesh": False,
                "getBuildPlateNumber": 0,
                "getPaintedExtruders": None,
                "getActiveExtruderPosition": 0,
                "isAntiOverhangMesh": False,
                "packTexture": b"texture",
                "getStack": None,
            }[name]

    class Root:
        def __init__(self, children):
            self._children = children

        def getAllChildren(self):
            return list(self._children)

        def callDecoration(self, name):
            if name == "isSliceable":
                return False
            if name == "isGroup":
                return False
            if name == "isNonPrintingMesh":
                return False
            if name == "getLayerData":
                return None
            if name == "getBuildPlateNumber":
                return 0
            raise AssertionError(name)

    scene = MagicMock()
    scene.getRoot.return_value = Root([Node()])
    controller = MagicMock()
    controller.getScene.return_value = scene
    application = MagicMock()
    application.getController.return_value = controller
    application.getGlobalContainerStack.return_value = GlobalStack()
    application.getBuildVolume.return_value.hasErrors.return_value = False
    application.getMachineErrorChecker.return_value.needToWaitForResult = False
    application.getMachineErrorChecker.return_value.hasError = False
    application.getMachineManager.return_value.variantBuildplateCompatible = True
    application.getMachineManager.return_value.variantBuildplateUsable = True
    application.getExtruderManager.return_value.getActiveExtruderStacks.return_value = []
    application.getExtruderManager.return_value.getInitialExtruderNr.return_value = 0
    application.getBackendPlugins.return_value = [BackendPlugin()]
    application.getCuraAPI.return_value.account = None

    message = NativeMessage()
    with patch("cura.CuraApplication.CuraApplication.getInstance", return_value = application):
        job = StartSliceJob(message)
        job.setBuildPlate(0)
        _cura_native_core.run_start_slice_job(job)

    assert job.getResult() == StartJobResult.Finished
    assert isinstance(message.sentry_id, str)
    assert message.cura_version
    assert len(message.engine_plugins) == 1
    assert message.object_lists[0].objects[0].name == "part"


def test_native_run_start_slice_job_returns_cleanly_when_cancelled_during_machine_wait():
    class FakeChecker:
        @property
        def needToWaitForResult(self):
            return True

        hasError = False

    class FakeJob:
        def __init__(self):
            self._result = None
            self._build_plate_number = 0
            self._scene = MagicMock()
            self._slice_message = NativeMessage()

        def isCancelled(self):
            return True

        def setResult(self, result):
            self._result = result

    application = MagicMock()
    application.getController.return_value.getScene.return_value = MagicMock()
    application.getGlobalContainerStack.return_value = object()
    application.getBuildVolume.return_value.hasErrors.return_value = False
    application.getMachineErrorChecker.return_value = FakeChecker()

    job = FakeJob()
    with patch("cura.CuraApplication.CuraApplication.getInstance", return_value = application):
        _cura_native_core.run_start_slice_job(job)

    assert job._result is None


def test_native_start_slice_job_helpers_manage_wrapper_state():
    scene = object()
    slice_message = object()
    application = MagicMock()
    application.getController.return_value.getScene.return_value = scene

    with patch("plugins.CuraEngineBackend.StartSliceJob.Job.__init__", return_value = None), \
            patch("plugins.CuraEngineBackend.StartSliceJob.Job.cancel") as native_cancel, \
            patch("plugins.CuraEngineBackend.StartSliceJob.CuraApplication.getInstance", return_value = application):
        job = StartSliceJob(slice_message)
        assert job.getSliceMessage() is slice_message
        assert job.getAssociatedDisabledExtruders() == []
        assert job.getBuildPlate() is None

        job.setBuildPlate(6)
        assert job.getBuildPlate() == 6

        job.cancel()
        native_cancel.assert_called_once_with(job)
        assert job.isCancelled() is True

        job.setIsCancelled(False)
        assert job.isCancelled() is False


def test_native_start_slice_job_run_profiles_native_entry():
    observed = []

    @contextmanager
    def fake_measure(name, **kwargs):
        observed.append((name, kwargs))
        yield

    job = type("StartSliceJobShell", (), {})()
    job.getBuildPlate = MagicMock(return_value = 3)

    with patch("cura.PerformanceProfiler.measure", side_effect = fake_measure), \
            patch.object(_cura_native_core, "run_start_slice_job", return_value = None) as native_run:
        _cura_native_core.start_slice_job_run(job)

    assert observed == [("slicing_prep.start_slice_job.run", {"build_plate": 3})]
    native_run.assert_called_once_with(job)


def test_native_start_slice_completion_ignores_cancelled_jobs():
    class FakeSignal:
        def __init__(self):
            self.emit = MagicMock()

    class FakeBackend:
        def __init__(self, job):
            self._error_message = None
            self._start_slice_job = job
            self._socket = MagicMock()
            self._last_socket_error = None
            self._time_start_process = None
            self._time_send_message = None
            self.backendError = FakeSignal()
            self._invokeSlice = MagicMock()
            self.state_changes = []

        def setState(self, state):
            self.state_changes.append(state)

    class FakeJob:
        def isCancelled(self):
            return True

        def getError(self):
            return None

        def getResult(self):
            return None

    backend = FakeBackend(FakeJob())

    _cura_native_core.handle_start_slice_job_completion(backend, backend._start_slice_job)

    assert backend._start_slice_job is None
    assert backend.state_changes == []
    backend.backendError.emit.assert_not_called()


def test_native_start_slice_completion_handles_success_send_path():
    class FakeSignal:
        def __init__(self):
            self.emit = MagicMock()

    class FakeSocket:
        def __init__(self):
            self.sendMessage = MagicMock(return_value = True)

    class FakeBackend:
        def __init__(self, job):
            self._error_message = None
            self._start_slice_job = job
            self._socket = FakeSocket()
            self._last_socket_error = None
            self._time_start_process = 10.0
            self._time_send_message = None
            self.backendError = FakeSignal()
            self._invokeSlice = MagicMock()
            self.state_changes = []

        def setState(self, state):
            self.state_changes.append(state)

    class FakeJob:
        def __init__(self):
            self._slice_message = object()

        def isCancelled(self):
            return False

        def getError(self):
            return None

        def getResult(self):
            return StartJobResult.Finished

        def getSliceMessage(self):
            return self._slice_message

    application = MagicMock()
    application.platformActivity = False
    application.getUseExternalBackend.return_value = False

    job = FakeJob()
    backend = FakeBackend(job)
    with patch("cura.CuraApplication.CuraApplication.getInstance", return_value = application):
        _cura_native_core.handle_start_slice_job_completion(backend, job)

    assert backend._start_slice_job is None
    assert backend._socket.sendMessage.call_count == 1
    assert backend.state_changes[-1] == 2
    assert isinstance(backend._time_send_message, float)
    backend.backendError.emit.assert_not_called()


def test_native_start_slice_completion_reschedules_nothing_to_slice_without_ui():
    class FakeSignal:
        def __init__(self):
            self.emit = MagicMock()

    class FakeBackend:
        def __init__(self, job):
            self._error_message = None
            self._start_slice_job = job
            self._socket = MagicMock()
            self._last_socket_error = None
            self._time_start_process = None
            self._time_send_message = None
            self.backendError = FakeSignal()
            self._invokeSlice = MagicMock()
            self.state_changes = []

        def setState(self, state):
            self.state_changes.append(state)

    class FakeJob:
        def isCancelled(self):
            return False

        def getError(self):
            return None

        def getResult(self):
            return StartJobResult.NothingToSlice

    application = MagicMock()
    application.platformActivity = False

    job = FakeJob()
    backend = FakeBackend(job)
    with patch("cura.CuraApplication.CuraApplication.getInstance", return_value = application):
        _cura_native_core.handle_start_slice_job_completion(backend, job)

    assert backend._start_slice_job is None
    assert backend.state_changes[-1] == 1
    backend._invokeSlice.assert_called_once_with()
    backend.backendError.emit.assert_not_called()


def test_native_start_slice_completion_stops_non_ui_build_plate_error():
    class FakeSignal:
        def __init__(self):
            self.emit = MagicMock()

    class FakeBackend:
        def __init__(self, job):
            self._error_message = None
            self._start_slice_job = job
            self._socket = MagicMock()
            self._last_socket_error = None
            self._time_start_process = None
            self._time_send_message = None
            self.backendError = FakeSignal()
            self._invokeSlice = MagicMock()
            self.state_changes = []

        def setState(self, state):
            self.state_changes.append(state)

    class FakeJob:
        def isCancelled(self):
            return False

        def getError(self):
            return None

        def getResult(self):
            return StartJobResult.BuildPlateError

    application = MagicMock()
    application.platformActivity = False

    job = FakeJob()
    backend = FakeBackend(job)
    with patch("cura.CuraApplication.CuraApplication.getInstance", return_value = application):
        _cura_native_core.handle_start_slice_job_completion(backend, job)

    assert backend._start_slice_job is None
    assert backend.state_changes[-1] == 1
    backend._socket.sendMessage.assert_not_called()
    backend.backendError.emit.assert_not_called()


def test_native_start_backend_slice_bootstraps_start_slice_job_from_backend_shell():
    class Iterator:
        def __init__(self, root):
            self._root = root

        def __iter__(self):
            return iter(self._root)

    class SliceNode:
        def callDecoration(self, name):
            if name == "isSliceable":
                return True
            if name == "isGroup":
                return False
            if name == "isNonPrintingMesh":
                return False
            if name == "getBuildPlateNumber":
                return 0
            if name == "isBlockSlicing":
                return False
            if name == "getGCodeList":
                return None
            if name == "getLayerData":
                return None
            raise AssertionError(name)

    class FakeScene:
        def getRoot(self):
            return [SliceNode()]

    class FakeSignal:
        def __init__(self):
            self.emit = MagicMock()

    class FakeSocket:
        def __init__(self):
            self.message = object()

        def createMessage(self, message_type):
            assert message_type == "cura.proto.Slice"
            return self.message

    class FakeStartSliceJobShell:
        instances = []

        def __init__(self, slice_message):
            self.slice_message = slice_message
            self.build_plate = None
            self.started = False
            self.finished = MagicMock()
            FakeStartSliceJobShell.instances.append(self)

        def setBuildPlate(self, build_plate):
            self.build_plate = build_plate

        def start(self):
            self.started = True

    backend = type("BackendShell", (), {})()
    backend._init_done = True
    backend._immediate_slice_after_init = False
    backend._build_plates_to_be_sliced = [0]
    backend._process_layers_job = None
    backend._scene = FakeScene()
    backend._stored_layer_data = ["stale"]
    backend._stored_optimized_layer_data = {}
    backend._process = object()
    backend._socket = FakeSocket()
    backend._engine_is_fresh = True
    backend._slicing = False
    backend._start_slice_job = None
    backend._start_slice_job_build_plate = None
    backend._time_start_process = None
    backend._use_timer = True
    backend._is_disabled = False
    backend._change_timer = MagicMock()
    backend._machine_error_checker = MagicMock()
    backend._machine_error_checker.needToWaitForResult = False
    backend.processingProgress = FakeSignal()
    backend.backendStateChange = FakeSignal()
    backend.slicingStarted = FakeSignal()
    backend.startPlugins = MagicMock()
    backend._createSnapshot = MagicMock()
    backend.stopSlicing = MagicMock()
    backend._onStartSliceCompleted = MagicMock()
    backend.enableTimer = MagicMock()
    backend.disableTimer = MagicMock()
    backend.setState = MagicMock()

    application = MagicMock()
    application.getPreferences.return_value.getValue.return_value = True
    application.getMultiBuildPlateModel.return_value.activeBuildPlate = 0
    application.getPrintInformation.return_value = MagicMock()

    with patch("cura.CuraApplication.CuraApplication.getInstance", return_value = application), \
            patch("UM.Scene.Iterator.DepthFirstIterator.DepthFirstIterator", Iterator), \
            patch("plugins.CuraEngineBackend.StartSliceJob.StartSliceJob", FakeStartSliceJobShell):
        _cura_native_core.start_backend_slice(backend)

    assert backend._build_plates_to_be_sliced == []
    assert backend._slicing is True
    assert backend._start_slice_job is FakeStartSliceJobShell.instances[0]
    assert backend._start_slice_job_build_plate == 0
    assert backend._stored_optimized_layer_data[0] == []
    assert backend._scene.gcode_dict[0] == []
    assert FakeStartSliceJobShell.instances[0].slice_message is backend._socket.message
    assert FakeStartSliceJobShell.instances[0].build_plate == 0
    assert FakeStartSliceJobShell.instances[0].started is True
    FakeStartSliceJobShell.instances[0].finished.connect.assert_called_once_with(backend._onStartSliceCompleted)
    backend.startPlugins.assert_called_once_with()
    backend._createSnapshot.assert_called_once_with()
    backend.stopSlicing.assert_called_once_with()
    backend.processingProgress.emit.assert_called_with(0.0)
    backend.slicingStarted.emit.assert_called_once_with()


def test_native_determine_backend_auto_slicing_disables_timer_and_tracks_gcode_lists():
    class Iterator:
        def __init__(self, root):
            self._root = root

        def __iter__(self):
            return iter(self._root)

    class GCodeNode:
        def callDecoration(self, name):
            if name == "isSliceable":
                return False
            if name == "isGroup":
                return False
            if name == "isNonPrintingMesh":
                return False
            if name == "isBlockSlicing":
                return True
            if name == "getGCodeList":
                return ["G1 X1 Y1"]
            if name == "getBuildPlateNumber":
                return 1
            raise AssertionError(name)

    backend = type("BackendShell", (), {})()
    backend._scene = type("Scene", (), {"getRoot": lambda self: [GCodeNode()]})()
    backend._use_timer = True
    backend._is_disabled = False
    backend.enableTimer = MagicMock()
    backend.disableTimer = MagicMock()
    backend.setState = MagicMock()

    application = MagicMock()
    application.getPreferences.return_value.getValue.return_value = True

    with patch("cura.CuraApplication.CuraApplication.getInstance", return_value = application), \
            patch("UM.Scene.Iterator.DepthFirstIterator.DepthFirstIterator", Iterator):
        result = _cura_native_core.determine_backend_auto_slicing(backend)

    assert result is False
    assert backend._is_disabled is True
    assert backend._scene.gcode_dict == {1: ["G1 X1 Y1"]}
    backend.disableTimer.assert_called_once_with()


def test_native_backend_on_scene_changed_queues_plate_clears_layers_and_starts_timer():
    class Iterator:
        def __init__(self, root):
            self._root = root

        def __iter__(self):
            return iter(self._root)

    class Parent:
        def __init__(self):
            self.removeChild = MagicMock()

    class GroupNode:
        def __init__(self, parent):
            self._parent = parent

        def callDecoration(self, name):
            if name == "isSliceable":
                return True
            if name == "isBlockSlicing":
                return False
            if name == "getLayerData":
                return object()
            if name == "getBuildPlateNumber":
                return 0
            if name == "isGroup":
                return True
            if name == "isNonPrintingMesh":
                return False
            raise AssertionError(name)

        def getParent(self):
            return self._parent

    class FakeScene:
        def __init__(self, node):
            self._node = node
            self.gcode_dict = {"old": ["data"]}

        def getRoot(self):
            return ["root"] if False else [self._node]

    class FakeSignal:
        def __init__(self):
            self.emit = MagicMock()

    parent = Parent()
    source = GroupNode(parent)
    scene = FakeScene(source)
    backend = type("BackendShell", (), {})()
    backend._scene = scene
    backend._tool_active = False
    backend._postponed_scene_change_sources = []
    backend._build_plates_to_be_sliced = []
    backend._last_num_objects = {}
    backend._stored_optimized_layer_data = {"keep": True}
    backend._use_timer = True
    backend._machine_error_checker = MagicMock()
    backend._machine_error_checker.needToWaitForResult = False
    backend._change_timer = MagicMock()
    backend.printDurationMessage = FakeSignal()
    backend.processingProgress = FakeSignal()
    backend.stopSlicing = MagicMock()

    with patch("UM.Scene.Iterator.DepthFirstIterator.DepthFirstIterator", Iterator):
        _cura_native_core.backend_on_scene_changed(backend, source)

    assert backend._build_plates_to_be_sliced == [0]
    assert scene.gcode_dict == {}
    backend.stopSlicing.assert_called_once_with()
    backend.printDurationMessage.emit.assert_called_once_with(0, {}, [])
    backend.processingProgress.emit.assert_called_once_with(0.0)
    parent.removeChild.assert_called_once_with(source)
    backend._change_timer.start.assert_called_once_with()


def test_native_backend_print_estimates_emit_native_materials_and_unused_extruders():
    class FakeSignal:
        def __init__(self):
            self.emit = MagicMock()

    class FakeDefinition:
        def __init__(self, name):
            self._name = name

        def getName(self):
            return self._name

    class FakeExtruder:
        def __init__(self, name, enabled):
            self.definition = FakeDefinition(name)
            self.isEnabled = enabled

    class FakeEstimate:
        def __init__(self, material_amount):
            self.material_amount = material_amount

    class FakeMessage:
        class MessageType:
            WARNING = "warning"

        def __init__(self, **kwargs):
            self.kwargs = kwargs
            self.actionTriggered = MagicMock()
            self.addAction = MagicMock()
            self.show = MagicMock()

    class EstimateMessage:
        def __init__(self):
            self._estimates = [FakeEstimate(float("nan")), FakeEstimate(12.5)]
            self.time_inset_0 = 1.0
            self.time_inset_x = 2.0
            self.time_skin = 3.0
            self.time_infill = 4.0
            self.time_support_infill = 5.0
            self.time_support_interface = 6.0
            self.time_support = 7.0
            self.time_skirt = 8.0
            self.time_prime_tower = 9.0
            self.time_travel = 10.0
            self.time_retract = 11.0
            self.time_none = 12.0

        def repeatedMessageCount(self, name):
            assert name == "materialEstimates"
            return len(self._estimates)

        def getRepeatedMessage(self, name, index):
            assert name == "materialEstimates"
            return self._estimates[index]

    backend = type("BackendShell", (), {})()
    backend._global_container_stack = type("Stack", (), {
        "extruderList": [FakeExtruder("AA 0.4", True), FakeExtruder("BB 0.4", True)]
    })()
    backend._unused_extruders = []
    backend._start_slice_job_build_plate = 0
    backend.printDurationMessage = FakeSignal()
    backend._onMessageActionTriggered = MagicMock()
    estimate_message = EstimateMessage()

    with patch("UM.Message.Message", FakeMessage):
        _cura_native_core.handle_backend_print_time_material_estimates(backend, estimate_message)

    assert backend._unused_extruders == [0]
    backend.printDurationMessage.emit.assert_called_once()
    build_plate, times, material_amounts = backend.printDurationMessage.emit.call_args.args
    assert build_plate == 0
    assert times["prime_tower"] == 9.0
    assert material_amounts == [0.0, 12.5]


def test_native_backend_active_view_change_starts_layer_job_natively():
    class FakeSignal:
        def __init__(self):
            self.connect = MagicMock()

    class FakeProcessSlicedLayersJob:
        def __init__(self, layers):
            self.layers = layers
            self.finished = FakeSignal()
            self.started = False
            self.build_plate = None

        def setBuildPlate(self, build_plate):
            self.build_plate = build_plate

        def start(self):
            self.started = True

    backend = type("BackendShell", (), {})()
    backend._stored_optimized_layer_data = {0: ["layer"]}
    backend._slicing = False
    backend._process_layers_job = None
    backend._build_plates_to_be_sliced = []
    backend._onProcessLayersFinished = MagicMock()
    backend._layer_view_active = False

    application = MagicMock()
    application.getController.return_value.getActiveView.return_value.getPluginId.return_value = "SimulationView"
    application.getMultiBuildPlateModel.return_value.activeBuildPlate = 0

    with patch("cura.CuraApplication.CuraApplication.getInstance", return_value = application), \
            patch.object(CuraEngineBackendModule, "ProcessSlicedLayersJob", FakeProcessSlicedLayersJob):
        _cura_native_core.backend_on_active_view_changed(backend)

    assert backend._layer_view_active is True
    assert isinstance(backend._process_layers_job, FakeProcessSlicedLayersJob)
    assert backend._process_layers_job.layers == ["layer"]
    assert backend._process_layers_job.build_plate == 0
    assert backend._process_layers_job.started is True
    backend._process_layers_job.finished.connect.assert_called_once_with(backend._onProcessLayersFinished)


def test_native_backend_small_control_handlers_update_runtime_state():
    class FakeMessage:
        def __init__(self):
            self.hide = MagicMock()

    backend = type("BackendShell", (), {})()
    backend.markSliceAll = MagicMock()
    backend.slice = MagicMock()
    backend.needsSlicing = MagicMock()
    backend._onChanged = MagicMock()
    backend._use_timer = True
    backend._change_timer = MagicMock()
    backend._unused_extruders = [1, 3]
    backend._required_extruders = [2]

    message = FakeMessage()
    application = MagicMock()

    with patch("cura.CuraApplication.CuraApplication.getInstance", return_value = application):
        _cura_native_core.backend_force_slice(backend)
        _cura_native_core.backend_on_setting_changed(backend, object(), "value")
        _cura_native_core.backend_on_setting_changed(backend, object(), "validationState")
        _cura_native_core.backend_on_message_action_triggered(backend, message, "disable_extruders")
        _cura_native_core.backend_on_message_action_triggered(backend, message, "enable_extruders")

    backend.markSliceAll.assert_called_once_with()
    backend.slice.assert_called_once_with()
    backend.needsSlicing.assert_called_once_with()
    backend._onChanged.assert_called_once_with()
    backend._change_timer.stop.assert_called_once_with()
    assert message.hide.call_count == 2
    machine_manager = application.getMachineManager.return_value
    assert machine_manager.setExtruderEnabled.call_args_list[0].args == (1, False)
    assert machine_manager.setExtruderEnabled.call_args_list[1].args == (3, False)
    assert machine_manager.setExtruderEnabled.call_args_list[2].args == (2, True)


def test_native_backend_snapshot_helpers_manage_runtime_state():
    backend = type("BackendShell", (), {"_snapshot": "stale"})()
    snapshot = object()
    application = type("App", (), {"isVisible": True})()

    with patch("cura.CuraApplication.CuraApplication.getInstance", return_value = application), \
            patch("cura.Snapshot.Snapshot.snapshot", return_value = snapshot) as snapshot_call, \
            patch("UM.Logger.Logger.log") as logger_log:
        _cura_native_core.backend_create_snapshot(backend)
        result = _cura_native_core.backend_get_latest_snapshot(backend)

    assert result is snapshot
    snapshot_call.assert_called_once_with(300, 300)
    logger_log.assert_called_once_with("i", "Creating thumbnail image (just before slice)...")


def test_native_backend_create_snapshot_skips_when_renderer_is_hidden():
    backend = type("BackendShell", (), {"_snapshot": "stale"})()
    application = type("App", (), {"isVisible": False})()

    with patch("cura.CuraApplication.CuraApplication.getInstance", return_value = application), \
            patch("cura.Snapshot.Snapshot.snapshot") as snapshot_call, \
            patch("UM.Logger.Logger.log") as logger_log:
        _cura_native_core.backend_create_snapshot(backend)

    assert backend._snapshot is None
    snapshot_call.assert_not_called()
    logger_log.assert_called_once_with("w", "Can't create snapshot when renderer not initialized.")


def test_native_backend_create_snapshot_logs_and_recovers_from_snapshot_errors():
    backend = type("BackendShell", (), {"_snapshot": "stale"})()
    application = type("App", (), {"isVisible": True})()

    with patch("cura.CuraApplication.CuraApplication.getInstance", return_value = application), \
            patch("cura.Snapshot.Snapshot.snapshot", side_effect = RuntimeError("boom")) as snapshot_call, \
            patch("UM.Logger.Logger.log") as logger_log:
        _cura_native_core.backend_create_snapshot(backend)

    assert backend._snapshot is None
    snapshot_call.assert_called_once_with(300, 300)
    assert logger_log.call_args_list[0].args == ("i", "Creating thumbnail image (just before slice)...")
    assert ("w", "Exception: Failed to create snapshot image") in [call.args for call in logger_log.call_args_list]


def test_native_backend_report_error_opens_issue_tracker_url():
    backend = type("BackendShell", (), {})()

    with patch("PyQt6.QtGui.QDesktopServices.openUrl") as open_url:
        _cura_native_core.backend_report_error(backend, "message", "action")

    open_url.assert_called_once()
    assert open_url.call_args.args[0].toString() == "https://github.com/Ultimaker/Cura/issues/new/choose"


def test_native_backend_slicing_finished_replaces_tokens_and_starts_layer_job():
    class Iterator:
        def __init__(self, root):
            self._root = root

        def __iter__(self):
            return iter(self._root)

    class SliceNode:
        def callDecoration(self, name):
            if name == "isSliceable":
                return True
            if name == "isGroup":
                return False
            if name == "isNonPrintingMesh":
                return False
            if name == "getBuildPlateNumber":
                return 0
            raise AssertionError(name)

    class FakeScene:
        def __init__(self):
            self.gcode_dict = {
                0: [
                    "time={print_time}",
                    "amount={filament_amount}",
                    "weight={filament_weight}",
                    "cost={filament_cost}",
                    "job={jobname}",
                ]
            }

        def getRoot(self):
            return [SliceNode()]

    class FakeSignal:
        def __init__(self):
            self.emit = MagicMock()

    backend = type("BackendShell", (), {})()
    backend._scene = FakeScene()
    backend._start_slice_job_build_plate = 0
    backend._layer_view_active = True
    backend._process_layers_job = None
    backend._build_plates_to_be_sliced = []
    backend._stored_optimized_layer_data = {0: ["layer"]}
    backend._time_start_process = 10.0
    backend._time_end_slice = None
    backend._slicing = True
    backend.enableTimer = MagicMock()
    backend._invokeSlice = MagicMock()
    backend.stopPlugins = MagicMock()
    backend.processingProgress = FakeSignal()
    backend.state_changes = []
    backend._onProcessLayersFinished = MagicMock()

    def set_state(state):
        backend.state_changes.append(state)

    backend.setState = set_state
    application = MagicMock()
    print_information = MagicMock()
    print_information.currentPrintTime.getDisplayString.return_value = "PT1H"
    print_information.materialLengths = "123"
    print_information.materialWeights = "45"
    print_information.materialCosts = "6.7"
    print_information.jobName = "Demo"
    application.getPrintInformation.return_value = print_information
    application.getMultiBuildPlateModel.return_value.activeBuildPlate = 0

    class FakeLayerSignal:
        def __init__(self):
            self.connect = MagicMock()

    class FakeProcessSlicedLayersJob:
        def __init__(self, layers):
            self.layers = layers
            self.finished = FakeLayerSignal()
            self.started = False
            self.build_plate = None

        def setBuildPlate(self, build_plate):
            self.build_plate = build_plate

        def start(self):
            self.started = True

    with patch("cura.CuraApplication.CuraApplication.getInstance", return_value = application), \
            patch("UM.Scene.Iterator.DepthFirstIterator.DepthFirstIterator", Iterator), \
            patch.object(CuraEngineBackendModule, "ProcessSlicedLayersJob", FakeProcessSlicedLayersJob):
        _cura_native_core.handle_backend_slicing_finished(backend, MagicMock())

    assert backend.state_changes[-1] == 3
    assert backend._slicing is False
    assert backend._start_slice_job_build_plate is None
    assert isinstance(backend._time_end_slice, float)
    assert backend._scene.gcode_dict[0] == [
        "time=PT1H",
        "amount=123",
        "weight=45",
        "cost=6.7",
        "job=Demo",
    ]
    backend.stopPlugins.assert_called_once_with()
    assert isinstance(backend._process_layers_job, FakeProcessSlicedLayersJob)
    assert backend._process_layers_job.build_plate == 0
    assert backend._process_layers_job.started is True
    backend._process_layers_job.finished.connect.assert_called_once_with(backend._onProcessLayersFinished)
    backend.enableTimer.assert_not_called()
    backend._invokeSlice.assert_not_called()


def test_native_backend_slicing_finished_reschedules_pending_build_plate():
    class Iterator:
        def __init__(self, root):
            self._root = root

        def __iter__(self):
            return iter(self._root)

    class SliceNode:
        def callDecoration(self, name):
            if name == "isSliceable":
                return True
            if name == "isGroup":
                return False
            if name == "isNonPrintingMesh":
                return False
            if name == "getBuildPlateNumber":
                return 0
            raise AssertionError(name)

    class FakeScene:
        def __init__(self):
            self.gcode_dict = {0: ["ok"]}

        def getRoot(self):
            return [SliceNode()]

    class FakeSignal:
        def __init__(self):
            self.emit = MagicMock()

    backend = type("BackendShell", (), {})()
    backend._scene = FakeScene()
    backend._start_slice_job_build_plate = 0
    backend._layer_view_active = False
    backend._process_layers_job = None
    backend._build_plates_to_be_sliced = [1]
    backend._time_start_process = None
    backend._time_end_slice = None
    backend._slicing = True
    backend.enableTimer = MagicMock()
    backend._invokeSlice = MagicMock()
    backend.stopPlugins = MagicMock()
    backend.processingProgress = FakeSignal()
    backend.setState = MagicMock()
    application = MagicMock()
    application.getPrintInformation.return_value.currentPrintTime.getDisplayString.return_value = "PT1H"
    application.getPrintInformation.return_value.materialLengths = "1"
    application.getPrintInformation.return_value.materialWeights = "2"
    application.getPrintInformation.return_value.materialCosts = "3"
    application.getPrintInformation.return_value.jobName = "Job"
    application.getMultiBuildPlateModel.return_value.activeBuildPlate = 0

    with patch("cura.CuraApplication.CuraApplication.getInstance", return_value = application), \
            patch("UM.Scene.Iterator.DepthFirstIterator.DepthFirstIterator", Iterator):
        _cura_native_core.handle_backend_slicing_finished(backend, MagicMock())

    backend.enableTimer.assert_called_once_with()
    backend._invokeSlice.assert_called_once_with()
    assert backend._process_layers_job is None


def test_native_backend_process_layers_finished_clears_cache_and_invokes_slice():
    class FakeJob:
        def getBuildPlate(self):
            return 2

    backend = type("BackendShell", (), {})()
    backend._stored_optimized_layer_data = {2: ["layer"], 3: ["keep"]}
    backend._process_layers_job = object()
    backend._invokeSlice = MagicMock()

    _cura_native_core.backend_on_process_layers_finished(backend, FakeJob())

    assert 2 not in backend._stored_optimized_layer_data
    assert backend._stored_optimized_layer_data[3] == ["keep"]
    assert backend._process_layers_job is None
    backend._invokeSlice.assert_called_once_with()


def test_native_backend_layer_message_handlers_update_state():
    class FakeSignal:
        def __init__(self):
            self.emit = MagicMock()

    class FakeMessage:
        def __init__(self, amount = None):
            self.amount = amount

    backend = type("BackendShell", (), {})()
    backend._stored_layer_data = []
    backend._stored_optimized_layer_data = {}
    backend._start_slice_job_build_plate = 3
    backend.processingProgress = FakeSignal()
    backend.setState = MagicMock()

    layer_message = FakeMessage()
    optimized_message = FakeMessage()
    progress_message = FakeMessage(0.25)

    _cura_native_core.backend_store_layer_message(backend, layer_message)
    _cura_native_core.backend_store_optimized_layer_message(backend, optimized_message)
    _cura_native_core.backend_handle_progress_message(backend, progress_message)

    from UM.Backend.Backend import BackendState

    assert backend._stored_layer_data == [layer_message]
    assert backend._stored_optimized_layer_data == {3: [optimized_message]}
    backend.processingProgress.emit.assert_called_once_with(0.25)
    backend.setState.assert_called_once_with(BackendState.Processing)


def test_native_process_sliced_layers_job_builds_preview_data_in_native_code():
    class FakeProgressMessage:
        def __init__(self):
            self.show = MagicMock()
            self.hide = MagicMock()
            self._progress = 0

        def setProgress(self, progress):
            self._progress = progress

        def getProgress(self):
            return self._progress

    class FakeView:
        def __init__(self):
            self.resetLayerData = MagicMock()

        def getPluginId(self):
            return "SimulationView"

    class FakeSignal:
        def __init__(self):
            self.connect = MagicMock()

    class FakeController:
        def __init__(self, view):
            self._view = view
            self.activeViewChanged = FakeSignal()

        def getActiveView(self):
            return self._view

        def getScene(self):
            return object()

    class FakeBuildVolume:
        pass

    class FakePreferences:
        def getValue(self, key):
            assert key == "view/force_layer_view_compatibility_mode"
            return False

    class FakeMaterial:
        def __init__(self, color_code):
            self._color_code = color_code

        def getMetaDataEntry(self, key, default = None):
            assert key == "color_code"
            return self._color_code or default

    class FakeGlobalStack:
        def __init__(self):
            self.material = FakeMaterial("#112233")

        def getProperty(self, key, property_name):
            assert property_name == "value"
            return {
                "machine_center_is_zero": False,
                "machine_width": 200.0,
                "machine_depth": 200.0,
            }[key]

    class FakeApplication:
        def __init__(self, controller, build_volume):
            self._controller = controller
            self._build_volume = build_volume
            self._global_stack = FakeGlobalStack()
            self._preferences = FakePreferences()

        def getController(self):
            return self._controller

        def getBuildVolume(self):
            return self._build_volume

        def getGlobalContainerStack(self):
            return self._global_stack

        def getPreferences(self):
            return self._preferences

    class FakeManager:
        def getActiveExtruderStacks(self):
            return []

    class FakeMeshData:
        pass

    class FakeLayerData:
        last_kwargs = None

        def __init__(self, **kwargs):
            self.kwargs = kwargs
            FakeLayerData.last_kwargs = kwargs

    class FakeLayerDataBuilder:
        last_instance = None

        def __init__(self):
            self._layers = {}
            self._element_counts = {}
            self.build_args = None
            FakeLayerDataBuilder.last_instance = self

        def addLayer(self, number):
            raise AssertionError("run_process_sliced_layers_job should not call LayerDataBuilder.addLayer")

        def getLayer(self, number):
            raise AssertionError("run_process_sliced_layers_job should not call LayerDataBuilder.getLayer")

        def getLayers(self):
            raise AssertionError("build_layer_data should read LayerDataBuilder._layers directly")

        def setLayerHeight(self, number, height):
            raise AssertionError("run_process_sliced_layers_job should not call LayerDataBuilder.setLayerHeight")

        def setLayerThickness(self, number, thickness):
            raise AssertionError("run_process_sliced_layers_job should not call LayerDataBuilder.setLayerThickness")

        def build(self, material_color_map, line_type_brightness):
            self.build_args = (material_color_map, line_type_brightness)
            return _cura_native_core.build_layer_data(self, material_color_map, line_type_brightness)

    class FakeLayerPolygon:
        last_instance = None

        def __init__(self, extruder, line_types, points, line_widths, line_thicknesses, line_feedrates):
            self.extruder = extruder
            self.types = line_types
            self.data = points
            self.lineWidths = line_widths
            self.lineThicknesses = line_thicknesses
            self.lineFeedrates = line_feedrates
            self.cache_built = False
            self._colors = numpy.array(
                [
                    [0.2, 0.4, 0.6, 1.0],
                    [0.7, 0.1, 0.3, 1.0],
                ],
                dtype = numpy.float32,
            )
            FakeLayerPolygon.last_instance = self

        def buildCache(self):
            self.cache_built = True

        def getColors(self):
            return self._colors

    class FakeLayerDataDecorator:
        def __init__(self):
            self.layer_data = None

        def setLayerData(self, layer_data):
            self.layer_data = layer_data

    class FakeNode:
        last_instance = None

        def __init__(self, no_setting_override = False):
            self.no_setting_override = no_setting_override
            self.decorators = []
            self.mesh = None
            self.parent = None
            self.position = None
            FakeNode.last_instance = self

        def addDecorator(self, decorator):
            self.decorators.append(decorator)

        def setMeshData(self, mesh):
            self.mesh = mesh

        def setParent(self, parent):
            self.parent = parent

        def setPosition(self, position):
            self.position = position

    class FakeBuildPlateDecorator:
        def __init__(self, build_plate):
            self.build_plate = build_plate

    class FakeVector:
        def __init__(self, x, y, z):
            self.x = x
            self.y = y
            self.z = z

    class FakePolygonMessage:
        def __init__(self):
            self.extruder = 0
            self.line_type = b"\x01\x02"
            self.points = numpy.array([1.0, 2.0, 3.0, 4.0, 5.0, 6.0], dtype = numpy.float32).tobytes()
            self.point_type = 0
            self.line_width = numpy.array([0.4, 0.5], dtype = numpy.float32).tobytes()
            self.line_thickness = numpy.array([0.2, 0.3], dtype = numpy.float32).tobytes()
            self.line_feedrate = numpy.array([25.0, 26.0], dtype = numpy.float32).tobytes()

    class FakeLayerMessage:
        def __init__(self):
            self.id = 0
            self.height = 200.0
            self.thickness = 200.0
            self._polygon = FakePolygonMessage()

        def repeatedMessageCount(self, name):
            assert name == "path_segment"
            return 1

        def getRepeatedMessage(self, name, index):
            assert name == "path_segment"
            assert index == 0
            return self._polygon

    view = FakeView()
    controller = FakeController(view)
    build_volume = FakeBuildVolume()
    application = FakeApplication(controller, build_volume)
    job = type("JobShell", (), {})()
    job._layers = [FakeLayerMessage()]
    job._onActiveViewChanged = MagicMock()
    progress_message = FakeProgressMessage()
    with patch("plugins.CuraEngineBackend.ProcessSlicedLayersJob.Application.getInstance", return_value = application), \
            patch("plugins.CuraEngineBackend.ProcessSlicedLayersJob.Message", return_value = progress_message), \
            patch.object(ProcessSlicedLayersJobModule.catalog, "i18nc", return_value = "Processing Layers"):
        _cura_native_core.process_sliced_layers_job_initialize(job, job._layers)
    _cura_native_core.process_sliced_layers_job_set_build_plate(job, 0)

    with patch("UM.Application.Application.getInstance", return_value = application), \
            patch("UM.Mesh.MeshData.MeshData", FakeMeshData), \
            patch("cura.Scene.CuraSceneNode.CuraSceneNode", FakeNode), \
            patch("cura.Scene.BuildPlateDecorator.BuildPlateDecorator", FakeBuildPlateDecorator), \
            patch("cura.LayerDataBuilder.LayerDataBuilder", FakeLayerDataBuilder), \
            patch("cura.LayerData.LayerData", FakeLayerData), \
            patch("cura.LayerPolygon.LayerPolygon", FakeLayerPolygon), \
            patch("cura.LayerDataDecorator.LayerDataDecorator", FakeLayerDataDecorator), \
            patch("cura.Settings.ExtruderManager.ExtruderManager.getInstance", return_value = FakeManager()), \
            patch("UM.View.GL.OpenGLContext.OpenGLContext.isLegacyOpenGL", return_value = False), \
            patch("UM.Math.Vector.Vector", FakeVector), \
            patch("UM.Job.Job.yieldThread"), \
            patch("gc.collect"):
        _cura_native_core.run_process_sliced_layers_job(job)

    view.resetLayerData.assert_called_once_with()
    controller.activeViewChanged.connect.assert_called_once_with(job._onActiveViewChanged)
    assert job._layers is None
    assert progress_message.getProgress() == 100
    progress_message.show.assert_called_once_with()
    progress_message.hide.assert_called_once_with()
    assert isinstance(FakeNode.last_instance.parent, FakeBuildVolume)
    assert isinstance(FakeNode.last_instance.position, FakeVector)
    assert FakeNode.last_instance.position.x == -100.0
    assert FakeNode.last_instance.position.z == 100.0
    assert isinstance(FakeLayerPolygon.last_instance.data, numpy.ndarray)
    assert FakeLayerPolygon.last_instance.data.shape == (3, 3)
    assert FakeLayerPolygon.last_instance.data.dtype == numpy.float32
    assert FakeLayerPolygon.last_instance.cache_built is True
    layer_data_kwargs = FakeLayerData.last_kwargs
    assert layer_data_kwargs is not None
    assert numpy.allclose(layer_data_kwargs["attributes"]["colors"]["value"][0], [0x11 / 255.0, 0x22 / 255.0, 0x33 / 255.0, 1.0])
    assert numpy.allclose(layer_data_kwargs["colors"][0], [0.2, 0.4, 0.6, 1.0])
    assert numpy.allclose(layer_data_kwargs["vertices"], [[1.0, 0.2, -2.0], [3.0, 0.2, -4.0], [3.0, 0.2, -4.0], [5.0, 0.2, -6.0]])


def test_native_process_sliced_layers_job_active_view_handler_is_native():
    class FakeMessage:
        def __init__(self, progress):
            self._progress = progress
            self.show = MagicMock()
            self.hide = MagicMock()

        def getProgress(self):
            return self._progress

    class FakeView:
        def __init__(self, plugin_id):
            self._plugin_id = plugin_id

        def getPluginId(self):
            return self._plugin_id

    class FakeController:
        def __init__(self, view):
            self._view = view

        def getActiveView(self):
            return self._view

    class FakeApplication:
        def __init__(self, controller):
            self._controller = controller

        def getController(self):
            return self._controller

    running_job = type("JobShell", (), {})()
    running_job.isRunning = MagicMock(return_value = True)
    running_progress = FakeMessage(50)
    running_application = MagicMock()
    running_application.getController.return_value.getScene.return_value = object()
    with patch("plugins.CuraEngineBackend.ProcessSlicedLayersJob.Application.getInstance", return_value = running_application), \
            patch("plugins.CuraEngineBackend.ProcessSlicedLayersJob.Message", return_value = running_progress), \
            patch.object(ProcessSlicedLayersJobModule.catalog, "i18nc", return_value = "Processing Layers"):
        _cura_native_core.process_sliced_layers_job_initialize(running_job, [])

    with patch("UM.Application.Application.getInstance", return_value = FakeApplication(FakeController(FakeView("SimulationView")))):
        _cura_native_core.process_sliced_layers_job_on_active_view_changed(running_job)

    running_progress.show.assert_called_once_with()

    hidden_job = type("JobShell", (), {})()
    hidden_job.isRunning = MagicMock(return_value = True)
    hidden_progress = FakeMessage(10)
    hidden_application = MagicMock()
    hidden_application.getController.return_value.getScene.return_value = object()
    with patch("plugins.CuraEngineBackend.ProcessSlicedLayersJob.Application.getInstance", return_value = hidden_application), \
            patch("plugins.CuraEngineBackend.ProcessSlicedLayersJob.Message", return_value = hidden_progress), \
            patch.object(ProcessSlicedLayersJobModule.catalog, "i18nc", return_value = "Processing Layers"):
        _cura_native_core.process_sliced_layers_job_initialize(hidden_job, [])

    with patch("UM.Application.Application.getInstance", return_value = FakeApplication(FakeController(FakeView("SolidView")))):
        _cura_native_core.process_sliced_layers_job_on_active_view_changed(hidden_job)

    hidden_progress.hide.assert_called_once_with()


def test_native_process_sliced_layers_job_state_helpers_round_trip():
    class FakeProgressMessage:
        def __init__(self):
            self._progress = 0

        def setProgress(self, value):
            self._progress = value

        def getProgress(self):
            return self._progress

    job = type("JobShell", (), {})()
    scene = object()
    layers = [object()]
    progress_message = FakeProgressMessage()

    application = MagicMock()
    application.getController.return_value.getScene.return_value = scene
    with patch("plugins.CuraEngineBackend.ProcessSlicedLayersJob.Application.getInstance", return_value = application), \
            patch("plugins.CuraEngineBackend.ProcessSlicedLayersJob.Message", return_value = progress_message), \
            patch.object(ProcessSlicedLayersJobModule.catalog, "i18nc", return_value = "Processing Layers"):
        _cura_native_core.process_sliced_layers_job_initialize(job, layers)

    assert job._layers is layers
    assert job._scene is scene
    assert _cura_native_core.process_sliced_layers_job_get_build_plate(job) is None

    _cura_native_core.process_sliced_layers_job_set_build_plate(job, 7)
    assert _cura_native_core.process_sliced_layers_job_get_build_plate(job) == 7

    _cura_native_core.process_sliced_layers_job_abort(job)


def test_native_process_sliced_layers_job_run_profiles_native_entry():
    observed = []

    @contextmanager
    def fake_measure(name, **kwargs):
        observed.append((name, kwargs))
        yield

    job = type("ProcessSlicedLayersJobShell", (), {})()
    job.getBuildPlate = MagicMock(return_value = 9)

    with patch("cura.PerformanceProfiler.measure", side_effect = fake_measure), \
            patch.object(_cura_native_core, "run_process_sliced_layers_job", return_value = None) as native_run:
        _cura_native_core.process_sliced_layers_job_run(job)

    assert observed == [("preview.process_sliced_layers_job", {"build_plate": 9})]
    native_run.assert_called_once_with(job)


def test_native_layer_data_builder_helpers_manage_layer_shell_state():
    builder = LayerDataBuilder()

    assert builder.getLayer(3) is None

    builder.addLayer(3)
    first_layer = builder.getLayer(3)
    assert first_layer is not None
    assert builder.getLayers() == {3: first_layer}

    builder.addLayer(3)
    assert builder.getLayer(3) is first_layer

    builder.setLayerHeight(3, 1.25)
    builder.setLayerThickness(3, 0.4)

    assert first_layer.height == 1.25
    assert first_layer.thickness == 0.4


def test_native_layer_and_builder_initializers_manage_preview_shell_state():
    layer = Layer(4)

    assert layer._id == 4
    assert layer.height == 0.0
    assert layer.thickness == 0.0
    assert layer.polygons == []
    assert layer.elementCount == 0

    with patch("cura.LayerDataBuilder.MeshBuilder.__init__", return_value = None):
        builder = LayerDataBuilder()

    assert builder.getLayers() == {}
    assert builder.getElementCounts() == {}


def test_native_layer_data_builder_profiled_build_reports_layer_count():
    observed = []

    @contextmanager
    def fake_measure(name, **kwargs):
        observed.append((name, kwargs))
        yield

    builder = type("LayerDataBuilderShell", (), {"_layers": {0: object(), 1: object()}})()
    material_color_map = numpy.array([[0.1, 0.2, 0.3, 1.0]], dtype = numpy.float32)

    with patch("cura.PerformanceProfiler.measure", side_effect = fake_measure), \
            patch.object(_cura_native_core, "build_layer_data", return_value = {"layer_data": True}) as native_build:
        result = _cura_native_core.layer_data_builder_profiled_build(builder, material_color_map, 0.5)

    assert result == {"layer_data": True}
    assert observed == [("preview.layer_data_builder.build", {"layer_count": 2})]
    native_build.assert_called_once_with(builder, material_color_map, 0.5)


def test_native_objects_model_profiled_update_profiles_native_entry():
    observed = []

    @contextmanager
    def fake_measure(name, **kwargs):
        observed.append((name, kwargs))
        yield

    model = type("ObjectsModelShell", (), {})()

    with patch("cura.PerformanceProfiler.measure", side_effect = fake_measure), \
            patch.object(_cura_native_core, "objects_model_update", return_value = None) as native_update:
        result = _cura_native_core.objects_model_profiled_update(model)

    assert result is None
    assert observed == [("scene.objects_model.update", {})]
    native_update.assert_called_once_with(model)


def test_native_layer_data_accessors_manage_preview_storage():
    sentinel_layer = object()
    layer_data = LayerData(layers = {3: sentinel_layer}, element_counts = {3: 8})

    assert layer_data.getLayer(3) is sentinel_layer
    assert layer_data.getLayer(9) is None
    assert layer_data.getLayers() == {3: sentinel_layer}
    assert layer_data.getElementCounts() == {3: 8}


def test_native_layer_line_mesh_counts_use_cached_polygon_spans():
    class FakePolygon:
        def __init__(self, vertex_begin, vertex_end, index_begin, index_end):
            self._vertex_begin = vertex_begin
            self._vertex_end = vertex_end
            self._index_begin = index_begin
            self._index_end = index_end

        def lineMeshVertexCount(self):
            raise AssertionError("native layer_line_mesh_vertex_count should use cached spans directly")

        def lineMeshElementCount(self):
            raise AssertionError("native layer_line_mesh_element_count should use cached spans directly")

    layer = type("LayerShell", (), {"polygons": [FakePolygon(2, 7, 1, 4), FakePolygon(10, 13, 8, 10)]})()

    assert _cura_native_core.layer_line_mesh_vertex_count(layer) == 8
    assert _cura_native_core.layer_line_mesh_element_count(layer) == 5


def test_native_build_layer_data_packs_preview_mesh_attributes():
    class FakeLayerData:
        last_kwargs = None

        def __init__(self, **kwargs):
            self.kwargs = kwargs
            FakeLayerData.last_kwargs = kwargs

    class FakePolygon:
        def __init__(self):
            self.extruder = 0
            self.types = numpy.array([[1], [8]], dtype = numpy.int32)
            self.data = numpy.array(
                [
                    [0.0, 0.2, 0.0],
                    [1.0, 0.2, 0.0],
                    [2.0, 0.2, 0.0],
                ],
                dtype = numpy.float32,
            )
            self.lineWidths = numpy.array([[0.4], [0.1]], dtype = numpy.float32)
            self.lineThicknesses = numpy.array([[0.2], [0.0]], dtype = numpy.float32)
            self.lineFeedrates = numpy.array([[30.0], [10.0]], dtype = numpy.float32)
            self._colors = numpy.array(
                [
                    [0.8, 0.6, 0.4, 1.0],
                    [0.1, 0.2, 0.3, 1.0],
                ],
                dtype = numpy.float32,
            )

        def getColors(self):
            raise AssertionError("build_layer_data should read LayerPolygon._colors directly")

    class FakeLayer:
        def __init__(self):
            self.polygons = [FakePolygon()]
            self._element_count = 0

    class FakeBuilder:
        def __init__(self):
            self._layers = {4: FakeLayer()}
            self._element_counts = {}

        def getLayers(self):
            raise AssertionError("build_layer_data should read LayerDataBuilder._layers directly")

    builder = FakeBuilder()
    material_color_map = numpy.array([[0.9, 0.8, 0.7, 1.0]], dtype = numpy.float32)

    with patch("cura.LayerData.LayerData", FakeLayerData):
        result = _cura_native_core.build_layer_data(builder, material_color_map, 0.5)

    assert isinstance(result, FakeLayerData)
    assert builder._element_counts == {4: 4}
    assert builder._layers[4]._element_count == 4
    assert numpy.allclose(FakeLayerData.last_kwargs["vertices"], [[0.0, 0.2, 0.0], [1.0, 0.2, 0.0], [1.0, 0.2, 0.0], [2.0, 0.2, 0.0]])
    assert numpy.allclose(FakeLayerData.last_kwargs["indices"], [0, 1, 2, 3])
    assert numpy.allclose(FakeLayerData.last_kwargs["colors"][0], [0.4, 0.3, 0.2, 1.0])
    assert numpy.allclose(FakeLayerData.last_kwargs["attributes"]["colors"]["value"][0], [0.9, 0.8, 0.7, 1.0])
    assert numpy.allclose(FakeLayerData.last_kwargs["attributes"]["colors"]["value"][2], [0.05, 0.1, 0.15, 1.0])


def test_native_build_layer_data_normalizes_material_color_map_without_python_prestep():
    class FakeLayerData:
        last_kwargs = None

        def __init__(self, **kwargs):
            FakeLayerData.last_kwargs = kwargs

    class FakePolygon:
        def __init__(self):
            self.extruder = 0
            self.types = numpy.array([[1], [8]], dtype = numpy.int32)
            self.data = numpy.array(
                [
                    [0.0, 0.2, 0.0],
                    [1.0, 0.2, 0.0],
                    [2.0, 0.2, 0.0],
                ],
                dtype = numpy.float32,
            )
            self.lineWidths = numpy.array([[0.4], [0.1]], dtype = numpy.float32)
            self.lineThicknesses = numpy.array([[0.2], [0.0]], dtype = numpy.float32)
            self.lineFeedrates = numpy.array([[30.0], [10.0]], dtype = numpy.float32)
            self._colors = numpy.array(
                [
                    [0.8, 0.6, 0.4, 1.0],
                    [0.1, 0.2, 0.3, 1.0],
                ],
                dtype = numpy.float32,
            )

        def getColors(self):
            raise AssertionError("build_layer_data should read LayerPolygon._colors directly")

    class FakeLayer:
        def __init__(self):
            self.polygons = [FakePolygon()]
            self._element_count = 0

    class FakeBuilder:
        def __init__(self):
            self._layers = {4: FakeLayer()}
            self._element_counts = {}

        def getLayers(self):
            raise AssertionError("build_layer_data should read LayerDataBuilder._layers directly")

    builder = FakeBuilder()
    source = numpy.array(
        [
            [0.1, 0.2, 0.3, 1.0, 9.0, 9.0, 9.0, 9.0],
            [0.9, 0.8, 0.7, 1.0, 8.0, 8.0, 8.0, 8.0],
        ],
        dtype = numpy.float64,
    )[:, ::2]
    assert source.flags.c_contiguous is False
    assert source.dtype == numpy.float64

    with patch("cura.LayerData.LayerData", FakeLayerData):
        _cura_native_core.build_layer_data(builder, source, 0.5)

    assert FakeLayerData.last_kwargs is not None
    colors = FakeLayerData.last_kwargs["attributes"]["colors"]["value"]
    assert colors.dtype == numpy.float32
    assert colors.flags.c_contiguous
    assert numpy.allclose(colors[0], [0.1, 0.3, 9.0, 9.0])


def test_native_layer_polygon_helpers_and_preview_mesh_builds_in_native_code():
    class FakeMeshData:
        last_kwargs = None

        def __init__(self, **kwargs):
            self.kwargs = kwargs
            FakeMeshData.last_kwargs = kwargs

    class FakePolygon:
        def __init__(self):
            self.types = numpy.array([[3], [8]], dtype = numpy.int32)
            self.data = numpy.array(
                [
                    [0.0, 0.2, 0.0],
                    [1.0, 0.2, 0.0],
                    [2.0, 0.2, 0.0],
                ],
                dtype = numpy.float32,
            )
            self.lineWidths = numpy.array([[0.4], [0.1]], dtype = numpy.float32)
            self._jump_mask = numpy.array([[False], [True]], dtype = numpy.bool_)
            self._color_map = numpy.array(
                [[0.0, 0.0, 0.0, 1.0]] * 15,
                dtype = numpy.float32,
            )
            self._color_map[3] = [0.2, 0.4, 0.6, 1.0]
            self._color_map[8] = [0.9, 0.1, 0.2, 1.0]
            self._is_infill_or_skin_type_map = numpy.array([0, 0, 0, 1, 0, 0, 1, 1, 0, 0, 1, 0], dtype = numpy.bool_)
            self._vertex_begin = 0
            self._vertex_end = 0
            self._index_begin = 0
            self._index_end = 0

        @property
        def jumpMask(self):
            return self._jump_mask

        @property
        def meshLineCount(self):
            return 1

        @property
        def jumpCount(self):
            return 1

    class FakeLayer:
        def __init__(self):
            self.polygons = [FakePolygon()]

    polygon = FakePolygon()
    layer = FakeLayer()

    _cura_native_core.layer_polygon_build_cache(polygon)
    line_lengths = _cura_native_core.layer_polygon_line_lengths(polygon)
    normals = _cura_native_core.layer_polygon_get_normals(polygon)

    with patch("UM.Mesh.MeshData.MeshData", FakeMeshData):
        mesh = _cura_native_core.build_preview_layer_mesh_or_jumps(layer, True)
        jump_mesh = _cura_native_core.build_preview_layer_mesh_or_jumps(layer, False)

    assert polygon._vertex_end == 4
    assert polygon._index_end == 2
    assert numpy.allclose(line_lengths, [1.0, 1.0])
    assert numpy.allclose(normals, [[0.0, 0.0, 1.0], [0.0, 0.0, 1.0]])
    assert isinstance(mesh, FakeMeshData)
    assert isinstance(jump_mesh, FakeMeshData)
    assert numpy.allclose(FakeMeshData.last_kwargs["vertices"], [[1.0, 0.21, -0.05], [2.0, 0.21, -0.05], [1.0, 0.21, 0.05], [2.0, 0.21, 0.05]])
    assert numpy.allclose(FakeMeshData.last_kwargs["indices"], [[0, 3, 2], [0, 1, 3]])
    assert numpy.allclose(FakeMeshData.last_kwargs["colors"][0], [0.9, 0.1, 0.2, 1.0])


def test_native_layer_mesh_entry_helpers_delegate_to_preview_builder_logic():
    class FakeMeshData:
        def __init__(self, **kwargs):
            self.kwargs = kwargs

    class FakePolygon:
        def __init__(self):
            self.types = numpy.array([[3], [8]], dtype = numpy.int32)
            self.data = numpy.array(
                [
                    [0.0, 0.2, 0.0],
                    [1.0, 0.2, 0.0],
                    [2.0, 0.2, 0.0],
                ],
                dtype = numpy.float32,
            )
            self.lineWidths = numpy.array([[0.4], [0.1]], dtype = numpy.float32)
            self._jump_mask = numpy.array([[False], [True]], dtype = numpy.bool_)
            self._color_map = numpy.array([[0.0, 0.0, 0.0, 1.0]] * 15, dtype = numpy.float32)
            self._color_map[3] = [0.2, 0.4, 0.6, 1.0]
            self._color_map[8] = [0.9, 0.1, 0.2, 1.0]
            self._is_infill_or_skin_type_map = numpy.array([0, 0, 0, 1, 0, 0, 1, 1, 0, 0, 1, 0], dtype = numpy.bool_)
            self._vertex_begin = 0
            self._vertex_end = 0
            self._index_begin = 0
            self._index_end = 0

        @property
        def jumpMask(self):
            return self._jump_mask

        @property
        def meshLineCount(self):
            return 1

        @property
        def jumpCount(self):
            return 1

    layer = type("LayerShell", (), {"polygons": [FakePolygon()]})()

    with patch("UM.Mesh.MeshData.MeshData", FakeMeshData):
        assert isinstance(_cura_native_core.layer_create_mesh(layer), FakeMeshData)
        assert isinstance(_cura_native_core.layer_create_jumps(layer), FakeMeshData)
        assert isinstance(_cura_native_core.layer_create_mesh_or_jumps_compat(layer, True), FakeMeshData)


def test_native_layer_polygon_initialize_owns_preview_state_derivation(monkeypatch):
    color_map = numpy.array(
        [[float(index), float(index) + 0.1, float(index) + 0.2, 1.0] for index in range(15)],
        dtype = numpy.float32,
    )
    monkeypatch.setattr("cura.LayerPolygon.LayerPolygon.getColorMap", classmethod(lambda cls: color_map))

    polygon = object.__new__(LayerPolygon)
    polygon._extruder = 3
    polygon._types = numpy.array([[1], [99], [8]], dtype = numpy.uint8)
    polygon._data = numpy.array(
        [
            [0.0, 0.0, 0.0],
            [1.0, 0.0, 0.0],
            [2.0, 0.0, 0.0],
            [3.0, 0.0, 0.0],
        ],
        dtype = numpy.float32,
    )
    polygon._line_widths = numpy.array([[0.4], [0.5], [0.6]], dtype = numpy.float32)
    polygon._line_thicknesses = numpy.array([[0.2], [0.3], [0.4]], dtype = numpy.float32)
    polygon._line_feedrates = numpy.array([[25.0], [20.0], [15.0]], dtype = numpy.float32)

    _cura_native_core.layer_polygon_initialize(polygon)

    assert numpy.array_equal(polygon.types, numpy.array([[1], [0], [8]], dtype = numpy.int32))
    assert numpy.array_equal(polygon.jumpMask, numpy.array([[False], [True], [True]], dtype = numpy.bool_))
    assert polygon.meshLineCount == 1
    assert polygon.jumpCount == 2
    assert numpy.array_equal(polygon.getColors(), numpy.array([
        [1.0, 1.1, 1.2, 1.0],
        [0.0, 0.1, 0.2, 1.0],
        [8.0, 8.1, 8.2, 1.0],
    ], dtype = numpy.float32))
    assert numpy.array_equal(
        polygon.mapLineTypeToColor(numpy.array([[1], [8]], dtype = numpy.int32)),
        numpy.array([
            [[1.0, 1.1, 1.2, 1.0]],
            [[8.0, 8.1, 8.2, 1.0]],
        ], dtype = numpy.float32),
    )
    assert numpy.array_equal(
        polygon.isInfillOrSkinType(numpy.array([[1], [3], [8]], dtype = numpy.int32)),
        numpy.array([[False], [True], [False]], dtype = numpy.bool_),
    )
    assert polygon._build_cache_line_mesh_mask is None
    assert polygon._build_cache_needed_points is None
    assert polygon._vertex_begin == 0
    assert polygon._vertex_end == 0
    assert polygon._index_begin == 0
    assert polygon._index_end == 0
    assert polygon.lineMeshVertexCount() == 0
    assert polygon.lineMeshElementCount() == 0


def test_native_layer_polygon_get_color_map_builds_and_caches_theme_palette():
    color_names = [
        "layerview_none",
        "layerview_inset_0",
        "layerview_inset_x",
        "layerview_skin",
        "layerview_support",
        "layerview_skirt",
        "layerview_infill",
        "layerview_support_infill",
        "layerview_move_combing",
        "layerview_move_retraction",
        "layerview_support_interface",
        "layerview_prime_tower",
        "layerview_move_while_retracting",
        "layerview_move_while_unretracting",
        "layerview_move_retraction",
    ]

    class FakeColor:
        def __init__(self, rgba):
            self._rgba = rgba

        def getRgbF(self):
            return self._rgba

    class FakeTheme:
        def __init__(self):
            self.calls = []

        def getColor(self, name):
            self.calls.append(name)
            index = len(self.calls) - 1
            return FakeColor((index / 10.0, index / 10.0 + 0.1, index / 10.0 + 0.2, 1.0))

    class FakeApplication:
        def __init__(self, theme):
            self._theme = theme

        def getTheme(self):
            return self._theme

    old_color_map = getattr(LayerPolygon, "_LayerPolygon__color_map", None)
    LayerPolygon._LayerPolygon__color_map = None
    theme = FakeTheme()

    try:
        with patch("UM.Qt.QtApplication.QtApplication.getInstance", return_value = FakeApplication(theme)):
            color_map = LayerPolygon.getColorMap()
            cached_color_map = LayerPolygon.getColorMap()
    finally:
        LayerPolygon._LayerPolygon__color_map = old_color_map

    assert cached_color_map is color_map
    assert theme.calls == color_names
    assert color_map.dtype == numpy.float32
    assert color_map.shape == (15, 4)
    assert numpy.allclose(color_map[0], [0.0, 0.1, 0.2, 1.0])
    assert numpy.allclose(color_map[14], [1.4, 1.5, 1.6, 1.0])


def test_native_layer_line_mesh_counters_sum_polygon_cache_ranges():
    class FakePolygon:
        def __init__(self, vertex_begin, vertex_end, index_begin, index_end):
            self._vertex_begin = vertex_begin
            self._vertex_end = vertex_end
            self._index_begin = index_begin
            self._index_end = index_end

        def lineMeshVertexCount(self):
            return self._vertex_end - self._vertex_begin

        def lineMeshElementCount(self):
            return self._index_end - self._index_begin

    layer = type("Layer", (), {
        "polygons": [
            FakePolygon(0, 3, 0, 2),
            FakePolygon(10, 14, 20, 25),
        ]
    })()

    assert _cura_native_core.layer_line_mesh_vertex_count(layer) == 7
    assert _cura_native_core.layer_line_mesh_element_count(layer) == 7


def test_native_backend_lifecycle_helpers_manage_plugins_timer_and_stack_wiring():
    class FakeSignal:
        def __init__(self):
            self.connect = MagicMock()
            self.disconnect = MagicMock()
            self.emit = MagicMock()

    class FakePlugin:
        def __init__(self, port, running):
            self._port = port
            self._running = running
            self.setAvailablePort = MagicMock()
            self.start = MagicMock()
            self.stop = MagicMock()

        def getPort(self):
            return self._port

        def isRunning(self):
            return self._running

    class FakeExtruder:
        def __init__(self):
            self.propertyChanged = FakeSignal()
            self.containersChanged = FakeSignal()

    class FakeStack:
        def __init__(self):
            self.propertyChanged = FakeSignal()
            self.containersChanged = FakeSignal()
            self.extruderList = [FakeExtruder()]

    plugin_a = FakePlugin(0, True)
    plugin_b = FakePlugin(1234, False)
    backend_plugins = [plugin_a, plugin_b]
    old_stack = FakeStack()
    new_stack = FakeStack()
    backend = type("BackendShell", (), {})()
    backend._global_container_stack = old_stack
    backend._onSettingChanged = MagicMock()
    backend._onChanged = MagicMock()
    backend.stopPlugins = MagicMock()
    backend.disableTimer = MagicMock()
    backend._use_timer = False
    backend._change_timer = type("Timer", (), {"timeout": FakeSignal(), "start": MagicMock()})()
    backend.slice = MagicMock()
    backend.determineAutoSlicing = MagicMock(return_value = True)
    backend._postponed_scene_change_sources = ["a", "b"]
    backend._onSceneChanged = MagicMock()
    backend._engine_is_fresh = True

    application = MagicMock()
    application.getBackendPlugins.return_value = backend_plugins
    application.getMachineManager.return_value.activeMachine = new_stack
    application.getPreferences.return_value.getValue.return_value = True

    with patch("cura.CuraApplication.CuraApplication.getInstance", return_value = application):
        _cura_native_core.backend_start_plugins(backend)
        _cura_native_core.backend_stop_plugins(backend)
        _cura_native_core.backend_enable_timer(backend)
        _cura_native_core.backend_tickle(backend)
        _cura_native_core.backend_disable_timer(backend)
        _cura_native_core.backend_on_tool_operation_started(backend)
        _cura_native_core.backend_on_tool_operation_stopped(backend)
        _cura_native_core.backend_on_global_stack_changed(backend)
        _cura_native_core.backend_on_preferences_changed(backend, "general/auto_slice")

    plugin_a.setAvailablePort.assert_called_once_with()
    plugin_a.start.assert_called_once_with()
    plugin_b.start.assert_called_once_with()
    plugin_a.stop.assert_called()
    backend._change_timer.timeout.connect.assert_called_once_with(backend.slice)
    backend._change_timer.start.assert_called()
    backend._change_timer.timeout.disconnect.assert_called_once_with(backend.slice)
    backend._onSceneChanged.assert_any_call("a")
    backend._onSceneChanged.assert_any_call("b")
    old_stack.propertyChanged.disconnect.assert_called_once_with(backend._onSettingChanged)
    new_stack.propertyChanged.connect.assert_called_once_with(backend._onSettingChanged)
    backend._onChanged.assert_called()
    assert backend._global_container_stack is new_stack


def test_native_backend_slice_time_stats_helpers_round_trip_and_reset():
    backend = type("BackendShell", (), {})()
    backend._time_start_process = 1.5
    backend._time_send_message = 2.5
    backend._time_end_slice = 3.5

    snapshot = _cura_native_core.backend_reset_and_return_slice_time_stats(backend)

    assert snapshot == {
        "time_start_process": 1.5,
        "time_send_message": 2.5,
        "time_end_slice": 3.5,
    }
    assert backend._time_start_process is None
    assert backend._time_send_message is None
    assert backend._time_end_slice is None

    backend._time_start_process = "stale"
    backend._time_send_message = "stale"
    backend._time_end_slice = "stale"
    _cura_native_core.backend_reset_slice_time_stats(backend)
    assert backend._time_start_process is None
    assert backend._time_send_message is None
    assert backend._time_end_slice is None


def test_native_um3_output_device_plugin_can_add_manual_device_returns_priority():
    plugin = type("PluginShell", (), {})()

    result = _cura_native_core.um3_output_device_plugin_can_add_manual_device(plugin, "10.0.0.8")

    assert result == UM3OutputDevicePluginModule.ManualDeviceAdditionAttempt.PRIORITY


def test_native_backend_create_socket_resolves_protocol_and_listens():
    class FakeSignal:
        def __init__(self):
            self.connect = MagicMock()
            self.disconnect = MagicMock()

    class FakeSocket:
        def __init__(self):
            self.stateChanged = FakeSignal()
            self.messageReceived = FakeSignal()
            self.error = FakeSignal()
            self.registered_protocol = None
            self.listen_calls = []

        def registerAllMessageTypes(self, protocol_file):
            self.registered_protocol = protocol_file
            return True

        def getLastError(self):
            return "no-error"

        def listen(self, host, port):
            self.listen_calls.append((host, port))

        def getState(self):
            return Arcus.SocketState.Closed

        def close(self):
            pass

    backend = type("BackendShell", (), {})()
    backend._socket = None
    backend._port = 49674
    backend._engine_is_fresh = False
    backend._onSocketStateChanged = MagicMock()
    backend._onMessageReceived = MagicMock()
    backend._onSocketError = MagicMock()
    backend.getPluginId = MagicMock(return_value = "CuraEngineBackend")

    application = MagicMock()
    application.getUseExternalBackend.return_value = False
    plugin_registry = MagicMock()
    plugin_registry.getPluginPath.return_value = "C:/plugins/CuraEngineBackend"

    with patch("cura.CuraApplication.CuraApplication.getInstance", return_value = application), \
            patch("UM.PluginRegistry.PluginRegistry.getInstance", return_value = plugin_registry), \
            patch("UM.Backend.SignalSocket.SignalSocket", FakeSocket):
        _cura_native_core.backend_create_socket(backend)

    assert isinstance(backend._socket, FakeSocket)
    backend._socket.stateChanged.connect.assert_called_once_with(backend._onSocketStateChanged)
    backend._socket.messageReceived.connect.assert_called_once_with(backend._onMessageReceived)
    backend._socket.error.connect.assert_called_once_with(backend._onSocketError)
    assert backend._socket.listen_calls == [("127.0.0.1", 49674)]
    assert backend._engine_is_fresh is True


def test_native_backend_stop_slicing_resets_socket_and_aborts_layer_job():
    backend = type("BackendShell", (), {})()
    backend._slicing = True
    process_layers_job = MagicMock()
    backend._process_layers_job = process_layers_job
    backend._error_message = MagicMock()
    backend._terminate = MagicMock()
    backend._createSocket = MagicMock()
    backend.setState = MagicMock()

    from UM.Backend.Backend import BackendState

    _cura_native_core.backend_stop_slicing(backend)

    backend.setState.assert_called_once_with(BackendState.NotStarted)
    backend._terminate.assert_called_once_with()
    backend._createSocket.assert_called_once_with()
    process_layers_job.abort.assert_called_once_with()
    assert backend._process_layers_job is None
    backend._error_message.hide.assert_called_once_with()


def test_native_backend_socket_error_restarts_and_clears_bind_failed_cancel():
    backend = type("BackendShell", (), {})()
    backend._port = 49674
    backend._start_slice_job = MagicMock()
    backend._terminate = MagicMock()
    backend._createSocket = MagicMock()
    backend._last_socket_error = None

    application = MagicMock()
    application.isShuttingDown.return_value = False
    error = MagicMock()
    error.getErrorCode.return_value = Arcus.ErrorCode.BindFailedError

    with patch("cura.CuraApplication.CuraApplication.getInstance", return_value = application):
        _cura_native_core.backend_on_socket_error(backend, error)

    assert backend._port == 49675
    assert backend._last_socket_error is error
    backend._terminate.assert_called_once_with()
    backend._createSocket.assert_called_once_with()
    backend._start_slice_job.setIsCancelled.assert_called_once_with(False)


def test_native_backend_connected_replays_changed_after_restart():
    backend = type("BackendShell", (), {})()
    backend._restart = True
    backend._onChanged = MagicMock()

    _cura_native_core.backend_on_connected(backend)

    assert backend._restart is False
    backend._onChanged.assert_called_once_with()


def test_native_backend_bootstrap_engine_location_moves_path_discovery_native():
    backend = type("BackendShell", (), {})()
    preferences = MagicMock()
    application = MagicMock()
    application.getPreferences.return_value = preferences

    expected_engine = "/opt/cura/bin/CuraEngine.exe"
    normalize = lambda path: str(path).replace("\\", "/")

    with patch("cura.CuraApplication.CuraApplication.getInstance", return_value = application), \
            patch("cura.CuraApplication.CuraApplication.getInstallPrefix", return_value = "/opt/cura"), \
            patch("UM.Platform.Platform.isWindows", return_value = True), \
            patch("UM.Platform.Platform.isLinux", return_value = False), \
            patch.object(__import__("sys"), "executable", "/opt/cura/cura"), \
            patch("os.path.abspath", side_effect = normalize), \
            patch("os.path.isfile", side_effect = lambda path: normalize(path) == expected_engine):
        _cura_native_core.backend_bootstrap_engine_location(backend)

    assert backend._default_engine_location == expected_engine
    preferences.addPreference.assert_called_once_with("backend/location", expected_engine)


def test_native_backend_initialize_and_engine_command_move_startup_shell_native():
    class FakeSignal:
        def __init__(self):
            self.connect = MagicMock()

    controller = type("Controller", (), {
        "activeViewChanged": FakeSignal(),
        "toolOperationStarted": FakeSignal(),
        "toolOperationStopped": FakeSignal(),
    })()
    multi_build_plate_model = type("BuildPlateModel", (), {"activeBuildPlateChanged": FakeSignal()})()
    machine_manager = type("MachineManager", (), {"globalContainerChanged": FakeSignal()})()
    machine_error_checker = type("MachineErrorChecker", (), {"errorCheckFinished": FakeSignal()})()
    extruder_manager = type("ExtruderManagerShell", (), {"extrudersChanged": FakeSignal()})()

    backend = type("BackendShell", (), {})()
    backend._onActiveViewChanged = MagicMock()
    backend._onGlobalStackChanged = MagicMock()
    backend._extruderChanged = MagicMock()
    backend._onBackendQuit = MagicMock()
    backend._onBackendConnected = MagicMock()
    backend._onToolOperationStarted = MagicMock()
    backend._onToolOperationStopped = MagicMock()
    backend._onStackErrorCheckFinished = MagicMock()
    backend.backendQuit = FakeSignal()
    backend.backendConnected = FakeSignal()
    backend.slice = MagicMock()
    backend._immediate_slice_after_init = True
    backend._init_done = False
    backend._default_engine_location = "CuraEngine.exe"
    backend._port = 49674

    application = MagicMock()
    application.getMultiBuildPlateModel.return_value = multi_build_plate_model
    application.getController.return_value = controller
    application.getMachineManager.return_value = machine_manager
    application.getMachineErrorChecker.return_value = machine_error_checker
    application.getPreferences.return_value.getValue.return_value = "C:/custom/CuraEngine.exe"

    with patch("cura.CuraApplication.CuraApplication.getInstance", return_value = application), \
            patch("cura.Settings.ExtruderManager.ExtruderManager.getInstance", return_value = extruder_manager), \
            patch("cura.ApplicationMetadata.IsEnterpriseVersion", False), \
            patch.object(__import__("sys"), "argv", ["cura", "--debug"]):
        _cura_native_core.backend_initialize(backend)
        command = _cura_native_core.backend_get_engine_command(backend)

    controller.activeViewChanged.connect.assert_called_once_with(backend._onActiveViewChanged)
    multi_build_plate_model.activeBuildPlateChanged.connect.assert_called_once_with(backend._onActiveViewChanged)
    machine_manager.globalContainerChanged.connect.assert_called_once_with(backend._onGlobalStackChanged)
    extruder_manager.extrudersChanged.connect.assert_called_once_with(backend._extruderChanged)
    backend.backendQuit.connect.assert_called_once_with(backend._onBackendQuit)
    backend.backendConnected.connect.assert_called_once_with(backend._onBackendConnected)
    controller.toolOperationStarted.connect.assert_called_once_with(backend._onToolOperationStarted)
    controller.toolOperationStopped.connect.assert_called_once_with(backend._onToolOperationStopped)
    machine_error_checker.errorCheckFinished.connect.assert_called_once_with(backend._onStackErrorCheckFinished)
    backend._onGlobalStackChanged.assert_called_once_with()
    backend.slice.assert_called_once_with()
    assert backend._multi_build_plate_model is multi_build_plate_model
    assert backend._machine_error_checker is machine_error_checker
    assert backend._init_done is True
    assert command == ["C:/custom/CuraEngine.exe", "connect", "127.0.0.1:49674", "", "-vvv"]


def test_native_backend_start_engine_owns_process_launch_flow():
    backend = type("BackendShell", (), {})()
    backend.getEngineCommand = MagicMock(return_value = [])
    backend._createSocket = MagicMock()

    _cura_native_core.backend_start_engine(backend)

    backend._createSocket.assert_called_once_with()

    backend = type("BackendShell", (), {})()
    backend.getEngineCommand = MagicMock(return_value = ["CuraEngine.exe", "connect", "127.0.0.1:49674", ""])
    backend._flushBackendLog = MagicMock()
    backend._ensureOldProcessIsTerminated = MagicMock()
    fake_process = MagicMock()
    backend._runEngineProcess = MagicMock(return_value = fake_process)
    backend._beginThreads = MagicMock()
    backend._process = None

    _cura_native_core.backend_start_engine(backend)

    backend._flushBackendLog.assert_called_once_with()
    backend._ensureOldProcessIsTerminated.assert_called_once_with()
    backend._runEngineProcess.assert_called_once_with(["CuraEngine.exe", "connect", "127.0.0.1:49674", ""])
    backend._beginThreads.assert_called_once_with()
    assert backend._process is fake_process


def test_native_backend_process_helpers_launch_and_manage_log_threads():
    class FakeThread:
        records = []

        def __init__(self, target = None, args = ()):
            self.target = target
            self.args = args
            self.daemon = False
            self.started = False
            FakeThread.records.append(self)

        def start(self):
            self.started = True

    fake_process = type("Process", (), {"stdout": object(), "stderr": object()})()
    backend = type("BackendShell", (), {})()
    backend._process = fake_process
    backend._backendLog = MagicMock()
    backend._storeOutputToLogThread = MagicMock()
    backend._storeStderrToLogThread = MagicMock()
    backend.getEngineCommand = MagicMock(return_value = ["CuraEngine.exe", "connect"])

    with patch("threading.Thread", FakeThread):
        _cura_native_core.backend_begin_log_threads(backend)

    assert len(FakeThread.records) == 2
    assert FakeThread.records[0].target is backend._storeOutputToLogThread
    assert FakeThread.records[0].args == (fake_process.stdout,)
    assert FakeThread.records[0].daemon is True
    assert FakeThread.records[0].started is True
    assert FakeThread.records[1].target is backend._storeStderrToLogThread
    assert FakeThread.records[1].args == (fake_process.stderr,)
    assert FakeThread.records[1].daemon is True
    assert FakeThread.records[1].started is True
    assert backend._backendLog.call_count == 1
    assert b"Calling engine with:" in backend._backendLog.call_args.args[0]

    backend = type("BackendShell", (), {})()
    backend._process = MagicMock()
    backend._process.terminate = MagicMock()
    backend._process.wait = MagicMock(return_value = 7)

    _cura_native_core.backend_ensure_old_process_terminated(backend)

    backend._process.terminate.assert_called_once_with()
    backend._process.wait.assert_called_once_with()


def test_native_backend_ensure_old_process_terminated_ignores_wait_race():
    backend = type("BackendShell", (), {})()
    backend._process = MagicMock()
    backend._process.terminate = MagicMock()
    backend._process.wait = MagicMock(side_effect = RuntimeError("already exiting"))

    _cura_native_core.backend_ensure_old_process_terminated(backend)

    backend._process.terminate.assert_called_once_with()
    backend._process.wait.assert_called_once_with()


def test_native_backend_run_process_and_log_helpers_are_native_owned():
    fake_process = MagicMock()
    backend = type("BackendShell", (), {})()

    with patch("subprocess.Popen", return_value = fake_process):
        process = _cura_native_core.backend_run_engine_process(backend, ["CuraEngine.exe", "connect"])

    assert process is fake_process

    backend = type("BackendShell", (), {})()
    backend._backend_log = []
    _cura_native_core.backend_log_line(backend, b"hello world\n")
    _cura_native_core.backend_log_line(backend, bytes([0xe9]))
    assert backend._backend_log == [b"hello world\n", bytes([0xe9])]

    class FakeHandle:
        def __init__(self, lines):
            self._lines = iter(lines)

        def readline(self):
            return next(self._lines)

    class FakeSignal:
        def __init__(self):
            self.emit = MagicMock()

    backend = type("BackendShell", (), {})()
    backend._backendLog = MagicMock()
    backend.backendQuit = FakeSignal()

    _cura_native_core.backend_store_output_log_thread(backend, FakeHandle([b"first\n", b""]), True)
    _cura_native_core.backend_store_output_log_thread(backend, FakeHandle([b"err\n", b""]), False)

    assert backend._backendLog.call_args_list[0].args == (b"first\n",)
    assert backend._backendLog.call_args_list[1].args == (b"err\n",)
    backend.backendQuit.emit.assert_called_once_with()


def test_native_backend_terminate_and_quit_cleanup_process_state():
    class FakeSignal:
        def __init__(self):
            self.emit = MagicMock()

    class FakeProcess:
        def __init__(self):
            self.terminate = MagicMock()
            self.wait = MagicMock(return_value = 7)

    backend = type("BackendShell", (), {})()
    backend._slicing = True
    backend._stored_layer_data = ["layer"]
    backend._stored_optimized_layer_data = {3: ["optimized"]}
    backend._start_slice_job_build_plate = 3
    backend._start_slice_job = MagicMock()
    backend.stopPlugins = MagicMock()
    backend.slicingCancelled = FakeSignal()
    backend.processingProgress = FakeSignal()
    backend._process = FakeProcess()
    backend._restart = False
    backend._slicing_error_message = MagicMock()
    backend.setState = MagicMock()
    backend.stopSlicing = MagicMock()

    application = MagicMock()
    application.getUseExternalBackend.return_value = False

    from UM.Backend.Backend import BackendState

    with patch("cura.CuraApplication.CuraApplication.getInstance", return_value = application):
        _cura_native_core.backend_terminate(backend)
        backend._process = FakeProcess()
        _cura_native_core.backend_on_quit(backend)

    backend._start_slice_job.cancel.assert_called_once_with()
    backend.stopPlugins.assert_called()
    backend.slicingCancelled.emit.assert_called_once_with()
    backend.processingProgress.emit.assert_called_once_with(0)
    backend.setState.assert_called_once_with(BackendState.Error)
    backend.stopSlicing.assert_called_once_with()
    backend._slicing_error_message.show.assert_called_once_with()
    assert backend._stored_layer_data == []
    assert 3 not in backend._stored_optimized_layer_data
    assert backend._process is None


def test_native_backend_on_quit_accepts_large_process_exit_codes():
    class FakeProcess:
        def wait(self):
            return 2 ** 32 - 1

    backend = type("BackendShell", (), {})()
    backend._restart = False
    backend._process = FakeProcess()
    backend._slicing_error_message = MagicMock()
    backend.setState = MagicMock()
    backend.stopSlicing = MagicMock()

    from UM.Backend.Backend import BackendState

    _cura_native_core.backend_on_quit(backend)

    backend._slicing_error_message.show.assert_called_once_with()
    backend.setState.assert_called_once_with(BackendState.Error)
    backend.stopSlicing.assert_called_once_with()
    assert backend._process is None


def test_native_backend_terminate_ignores_wait_race_during_shutdown():
    class FakeSignal:
        def __init__(self):
            self.emit = MagicMock()

    class FakeProcess:
        def __init__(self):
            self.terminate = MagicMock()
            self.wait = MagicMock(side_effect = RuntimeError("already exiting"))

    backend = type("BackendShell", (), {})()
    backend._slicing = False
    backend._stored_layer_data = []
    backend._stored_optimized_layer_data = {}
    backend._start_slice_job_build_plate = 0
    backend._start_slice_job = None
    backend.stopPlugins = MagicMock()
    backend.slicingCancelled = FakeSignal()
    backend.processingProgress = FakeSignal()
    backend._process = FakeProcess()

    application = MagicMock()
    application.getUseExternalBackend.return_value = False

    with patch("cura.CuraApplication.CuraApplication.getInstance", return_value = application):
        _cura_native_core.backend_terminate(backend)

    backend._process.terminate.assert_called_once_with()
    backend._process.wait.assert_called_once_with()


def test_native_local_cluster_manager_helpers_drive_discovery_and_manual_device_flow():
    local_manager = type("LocalManagerShell", (), {})()
    zero_conf_client = MagicMock()
    local_manager._zero_conf_client = zero_conf_client
    local_manager._getStoredManualAddresses = MagicMock(return_value = ["10.0.0.8", "10.0.0.9"])
    local_manager.addManualDevice = MagicMock()
    local_manager._discovered_devices = {
        "one": MagicMock(ipAddress = "10.0.0.8"),
        "two": MagicMock(ipAddress = "10.0.0.9"),
    }
    local_manager._onDiscoveredDeviceRemoved = MagicMock()
    local_manager.stop = MagicMock()
    local_manager.start = MagicMock()
    local_manager._connectToActiveMachine = MagicMock()

    _cura_native_core.local_cluster_output_device_manager_start(local_manager)
    _cura_native_core.local_cluster_output_device_manager_stop(local_manager)
    _cura_native_core.local_cluster_output_device_manager_start_discovery(local_manager)
    _cura_native_core.local_cluster_output_device_manager_refresh_connections(local_manager)

    zero_conf_client.start.assert_called_once_with()
    local_manager.addManualDevice.assert_any_call("10.0.0.8")
    local_manager.addManualDevice.assert_any_call("10.0.0.9")
    zero_conf_client.stop.assert_called_once_with()
    local_manager._onDiscoveredDeviceRemoved.assert_any_call("one")
    local_manager._onDiscoveredDeviceRemoved.assert_any_call("two")
    local_manager.stop.assert_called_once_with()
    local_manager.start.assert_called_once_with()
    local_manager._connectToActiveMachine.assert_called_once_with()
    assert _cura_native_core.local_cluster_output_device_manager_get_discovered_devices(local_manager) is local_manager._discovered_devices


def test_native_local_cluster_manager_add_remove_and_associate_helpers():
    local_manager = type("LocalManagerShell", (), {})()
    local_manager._onCheckManualDeviceResponse = MagicMock()
    callback = MagicMock()
    status = MagicMock()

    class FakeClusterApiClient:
        last_instance = None

        def __init__(self, address, on_error):
            self.address = address
            self.on_error = on_error
            self.system_callback = None
            FakeClusterApiClient.last_instance = self

        def getSystem(self, callback_fn):
            self.system_callback = callback_fn

    with patch.object(LocalClusterOutputDeviceManagerModule, "ClusterApiClient", FakeClusterApiClient):
        _cura_native_core.local_cluster_output_device_manager_add_manual_device(local_manager, "10.0.0.8", callback)

    assert FakeClusterApiClient.last_instance.address == "10.0.0.8"
    FakeClusterApiClient.last_instance.system_callback(status)
    assert local_manager._onCheckManualDeviceResponse.call_args.args[:2] == ("10.0.0.8", status)
    assert local_manager._onCheckManualDeviceResponse.call_args.kwargs["callback"] is callback

    discovered_device = MagicMock()
    discovered_device.ipAddress = "10.0.0.8"
    local_manager._discovered_devices = {"manual:10.0.0.8": discovered_device}
    local_manager._onDiscoveredDeviceRemoved = MagicMock()
    local_manager._getStoredManualAddresses = MagicMock(return_value = ["10.0.0.8"])
    local_manager._removeStoredManualAddress = MagicMock()
    _cura_native_core.local_cluster_output_device_manager_remove_manual_device(local_manager, "missing", "10.0.0.8")
    local_manager._onDiscoveredDeviceRemoved.assert_called_once_with("manual:10.0.0.8")
    local_manager._removeStoredManualAddress.assert_called_once_with("10.0.0.8")

    active_machine = MagicMock()
    definition = MagicMock()
    definition.getName.return_value = "UltiMaker S5"
    class FakeContainerRegistry:
        def __init__(self):
            self.called_with_id = None

        def findContainers(self, *, id):
            self.called_with_id = id
            return [definition]

    container_registry = FakeContainerRegistry()
    application = MagicMock()
    application.getGlobalContainerStack.return_value = active_machine
    application.getContainerRegistry.return_value = container_registry
    device = MagicMock()
    device.printerType = "ultimaker_s5"
    local_manager._connectToOutputDevice = MagicMock()
    local_manager._connectToActiveMachine = MagicMock()

    with patch("cura.CuraApplication.CuraApplication.getInstance", return_value = application):
        _cura_native_core.local_cluster_output_device_manager_associate_active_machine_with_printer_device(local_manager, device)

    local_manager._connectToOutputDevice.assert_called_once_with(device, active_machine)
    local_manager._connectToActiveMachine.assert_called_once_with()
    assert container_registry.called_with_id == "ultimaker_s5"
    application.getMachineManager.return_value.switchPrinterType.assert_called_once_with("UltiMaker S5")


def test_native_local_cluster_manager_discovery_bookkeeping_moves_to_native():
    class FakeSignal:
        def __init__(self):
            self.emit = MagicMock()

    class FakeDiscoveredPrintersModel:
        def __init__(self):
            self.discoveredPrintersByAddress = {}
            self.addDiscoveredPrinter = MagicMock(side_effect = self._add)
            self.updateDiscoveredPrinter = MagicMock()
            self.removeDiscoveredPrinter = MagicMock(side_effect = self._remove)

        def _add(self, ip_address, key, name, create_callback, machine_type, device):
            self.discoveredPrintersByAddress[ip_address] = {"key": key, "name": name, "machine_type": machine_type, "device": device}

        def _remove(self, ip_address):
            self.discoveredPrintersByAddress.pop(ip_address, None)

    class FakeLocalClusterOutputDevice:
        def __init__(self, key, address, properties):
            self.key = key
            self.address = address
            self.ipAddress = address
            self._properties = properties
            self.printerType = properties[b"printer_type"].decode("utf-8")
            self.name = properties[b"name"].decode("utf-8")
            self.closed = False

        def getName(self):
            return self.name

        def getId(self):
            return self.key

        def close(self):
            self.closed = True

    discovered_printers_model = FakeDiscoveredPrintersModel()
    preferences = MagicMock()
    preferences.getValue.return_value = ""
    application = MagicMock()
    application.getDiscoveredPrintersModel.return_value = discovered_printers_model
    application.getContainerRegistry.return_value.findContainersMetadata.return_value = [
        {"id": "ultimaker_s5", "bom_numbers": ["S5"]},
        {"id": "ultimaker_s7", "bom_numbers": ["S7"]},
    ]
    application.getPreferences.return_value = preferences
    application.callLater = MagicMock()

    local_manager = type("LocalManagerShell", (), {})()
    local_manager.MANUAL_DEVICES_PREFERENCE_KEY = LocalClusterOutputDeviceManagerModule.LocalClusterOutputDeviceManager.MANUAL_DEVICES_PREFERENCE_KEY
    local_manager._discovered_devices = {}
    local_manager.discoveredDevicesChanged = FakeSignal()
    local_manager._connectToActiveMachine = MagicMock()
    local_manager._createMachineFromDiscoveredDevice = MagicMock()

    properties = {
        b"name": b"Office S5",
        b"address": b"10.0.0.8",
        b"machine": b"S5-ABC",
        b"firmware_version": b"7.0.0",
        b"cluster_size": b"1",
    }

    with patch("cura.CuraApplication.CuraApplication.getInstance", return_value = application), \
            patch.object(LocalClusterOutputDeviceManagerModule, "LocalClusterOutputDevice", FakeLocalClusterOutputDevice):
        printer_types = _cura_native_core.local_cluster_output_device_manager_get_printer_type_identifiers()
        _cura_native_core.local_cluster_output_device_manager_on_device_discovered(local_manager, "printer-1", "10.0.0.8", properties)
        _cura_native_core.local_cluster_output_device_manager_on_device_discovered(local_manager, "printer-1", "10.0.0.8", properties.copy())
        _cura_native_core.local_cluster_output_device_manager_on_discovered_device_removed(local_manager, "printer-1")

        status = MagicMock()
        status.name = "Manual S5"
        status.hardware = {"typeid": "S5-XYZ"}
        status.firmware = "7.1.0"
        callback = MagicMock()
        _cura_native_core.local_cluster_output_device_manager_on_check_manual_device_response(local_manager, "10.0.0.9", status, callback)

    assert printer_types == {"S5": "ultimaker_s5", "S7": "ultimaker_s7"}
    assert properties[b"printer_type"] == b"ultimaker_s5"
    assert discovered_printers_model.addDiscoveredPrinter.call_count == 2
    assert discovered_printers_model.addDiscoveredPrinter.call_args_list[0].args[:3] == ("10.0.0.8", "printer-1", "Office S5")
    assert discovered_printers_model.addDiscoveredPrinter.call_args_list[1].args[:3] == ("10.0.0.9", "manual:10.0.0.9", "Manual S5")
    discovered_printers_model.updateDiscoveredPrinter.assert_called_once_with("10.0.0.8", "Office S5", "ultimaker_s5")
    discovered_printers_model.removeDiscoveredPrinter.assert_any_call("10.0.0.8")
    assert "manual:10.0.0.9" in local_manager._discovered_devices
    preferences.addPreference.assert_called_with(local_manager.MANUAL_DEVICES_PREFERENCE_KEY, "")
    preferences.setValue.assert_called_with(local_manager.MANUAL_DEVICES_PREFERENCE_KEY, ",10.0.0.9")
    application.callLater.assert_called_once_with(callback, True, "10.0.0.9")
    assert local_manager.discoveredDevicesChanged.emit.call_count == 4
    assert local_manager._connectToActiveMachine.call_count == 3


def test_native_zero_conf_client_start_stop_and_queue_helpers():
    class FakeQueue:
        def __init__(self):
            self.items = []

        def put(self, item):
            self.items.append(item)

        def get(self):
            return self.items.pop(0)

        def empty(self):
            return len(self.items) == 0

    class FakeEvent:
        def __init__(self):
            self.set_count = 0
            self.clear_count = 0
            self.wait_calls = []

        def set(self):
            self.set_count += 1

        def clear(self):
            self.clear_count += 1

        def wait(self, timeout = None):
            self.wait_calls.append(timeout)

    class FakeThread:
        last_instance = None

        def __init__(self, target = None, daemon = None, name = None):
            self.target = target
            self.daemon = daemon
            self.name = name
            self.started = False
            FakeThread.last_instance = self

        def start(self):
            self.started = True

    class FakeZeroconf:
        def __init__(self):
            self.closed = False

        def close(self):
            self.closed = True

    class FakeServiceBrowser:
        last_instance = None

        def __init__(self, zeroconf, service_name, handlers):
            self.zeroconf = zeroconf
            self.service_name = service_name
            self.handlers = handlers
            self.cancelled = False
            FakeServiceBrowser.last_instance = self

        def cancel(self):
            self.cancelled = True

    client = type("ZeroConfShell", (), {})()
    client.ZERO_CONF_NAME = ZeroConfClientModule.ZeroConfClient.ZERO_CONF_NAME
    client._handleOnServiceChangedRequests = MagicMock()
    client._queueService = MagicMock()

    with patch.object(ZeroConfClientModule, "Queue", FakeQueue), \
            patch.object(ZeroConfClientModule, "Event", FakeEvent), \
            patch.object(ZeroConfClientModule, "Thread", FakeThread), \
            patch.object(ZeroConfClientModule, "Zeroconf", FakeZeroconf), \
            patch.object(ZeroConfClientModule, "ServiceBrowser", FakeServiceBrowser):
        _cura_native_core.zero_conf_client_start(client)
        _cura_native_core.zero_conf_client_queue_service(client, "zeroconf", "_ultimaker._tcp.local.", "office-s5", "added")
        _cura_native_core.zero_conf_client_stop(client)

    assert isinstance(client._service_changed_request_queue, FakeQueue)
    assert isinstance(client._service_changed_request_event, FakeEvent)
    assert isinstance(client._service_changed_request_thread, FakeThread)
    assert FakeThread.last_instance.target is client._handleOnServiceChangedRequests
    assert FakeThread.last_instance.daemon is True
    assert FakeThread.last_instance.name == "ZeroConfServiceChangedThread"
    assert FakeThread.last_instance.started is True
    assert FakeServiceBrowser.last_instance.service_name == ZeroConfClientModule.ZeroConfClient.ZERO_CONF_NAME
    assert FakeServiceBrowser.last_instance.handlers == [client._queueService]
    assert client._service_changed_request_event.set_count == 1
    assert client._service_changed_request_queue.items == [("zeroconf", "_ultimaker._tcp.local.", "office-s5", "added")]
    assert client._zero_conf is None
    assert client._zero_conf_browser is None
    assert FakeServiceBrowser.last_instance.cancelled is True


def test_native_zero_conf_client_service_callbacks_and_reschedule_move_to_native():
    class FakeStateChange:
        Added = "added"
        Removed = "removed"

    class FakeSignal:
        def __init__(self):
            self.emit = MagicMock()

    class FakeInfo:
        def __init__(self, service_type, name, properties):
            self.service_type = service_type
            self.name = name
            self.properties = properties
            self.server = "server.local."
            self.addresses = []

        def update_record(self, zeroconf, timestamp, record):
            pass

    class FakeCache:
        def __init__(self, records_by_name):
            self.records_by_name = records_by_name

        def entries_with_name(self, name):
            return list(self.records_by_name.get(name, []))

    class FakeZeroconf:
        def __init__(self, new_info = None):
            self.cache = FakeCache({
                "office-s5._ultimaker._tcp.local.": ["cached-record"],
                "server.local.": ["server-record"],
            })
            self._new_info = new_info

        def get_service_info(self, service_type, name):
            return self._new_info

    class FakeResolvedInfo:
        def __init__(self):
            self.properties = {b"type": b"printer", b"name": b"Office S5"}
            self.addresses = [bytes([10, 0, 0, 8])]
            self.server = "server.local."

    class FakeNoAddressInfo:
        def __init__(self):
            self.properties = {}
            self.addresses = []
            self.server = "server.local."

    class FakeQueue:
        def __init__(self, initial = None):
            self.items = list(initial or [])

        def put(self, item):
            self.items.append(item)

        def get(self):
            return self.items.pop(0)

        def empty(self):
            return len(self.items) == 0

    class FakeEvent:
        def __init__(self):
            self.wait_calls = []
            self.clear_count = 0

        def wait(self, timeout = None):
            self.wait_calls.append(timeout)

        def clear(self):
            self.clear_count += 1

    resolved_client = type("ZeroConfShell", (), {})()
    resolved_client.addedNetworkCluster = FakeSignal()
    resolved_client.removedNetworkCluster = FakeSignal()
    resolved_client._warn_once_no_address_services = set()

    with patch.object(ZeroConfClientModule, "ServiceStateChange", FakeStateChange), \
            patch.object(ZeroConfClientModule, "ServiceInfo", FakeInfo):
        resolved_zeroconf = FakeZeroconf(new_info = FakeResolvedInfo())
        assert _cura_native_core.zero_conf_client_on_service_added(resolved_client, resolved_zeroconf, "_ultimaker._tcp.local.", "office-s5._ultimaker._tcp.local.") is True
        assert _cura_native_core.zero_conf_client_on_service_changed(resolved_client, resolved_zeroconf, "_ultimaker._tcp.local.", "office-s5._ultimaker._tcp.local.", FakeStateChange.Added) is True
        assert _cura_native_core.zero_conf_client_on_service_removed(resolved_client, "office-s5._ultimaker._tcp.local.") is True

    resolved_client.addedNetworkCluster.emit.assert_called_with("office-s5._ultimaker._tcp.local.", "10.0.0.8", {b"type": b"printer", b"name": b"Office S5"})
    resolved_client.removedNetworkCluster.emit.assert_called_once_with("office-s5._ultimaker._tcp.local.")

    retry_client = type("ZeroConfShell", (), {})()
    retry_client._warn_once_no_address_services = set()
    retry_client.addedNetworkCluster = FakeSignal()
    retry_client.removedNetworkCluster = FakeSignal()
    retry_client._service_changed_request_queue = FakeQueue([
        ("zeroconf", "_ultimaker._tcp.local.", "office-s7._ultimaker._tcp.local.", FakeStateChange.Added)
    ])
    retry_client._service_changed_request_event = FakeEvent()

    application = MagicMock()
    application.isShuttingDown.side_effect = [False, True]

    with patch.object(ZeroConfClientModule, "ServiceStateChange", FakeStateChange), \
            patch.object(ZeroConfClientModule, "ServiceInfo", FakeInfo), \
            patch("cura.CuraApplication.CuraApplication.getInstance", return_value = application):
        retry_zeroconf = FakeZeroconf(new_info = FakeNoAddressInfo())
        retry_client._service_changed_request_queue.items[0] = (retry_zeroconf, "_ultimaker._tcp.local.", "office-s7._ultimaker._tcp.local.", FakeStateChange.Added)
        _cura_native_core.zero_conf_client_handle_on_service_changed_requests(retry_client)

    assert retry_client._service_changed_request_queue.items == [
        (retry_zeroconf, "_ultimaker._tcp.local.", "office-s7._ultimaker._tcp.local.", FakeStateChange.Added)
    ]
    assert "office-s7._ultimaker._tcp.local." in retry_client._warn_once_no_address_services
    assert retry_client._service_changed_request_event.wait_calls == [5.0, 5.0]
    assert retry_client._service_changed_request_event.clear_count == 1


def test_native_cloud_output_device_manager_helpers_manage_running_and_sync_state():
    class FakeSignal:
        def __init__(self):
            self.connect = MagicMock()
            self.disconnect = MagicMock()

    class FakeRegistry:
        def __init__(self, machines):
            self._machines = list(machines)

        def findContainerStacks(self, *, type):
            assert type == "machine"
            return list(self._machines)

    account = MagicMock()
    account.isLoggedIn = True
    account.syncRequested = FakeSignal()
    application = MagicMock()
    application.getContainerRegistry.return_value = FakeRegistry([])
    application.getDiscoveredCloudPrintersModel.return_value = MagicMock()
    application.getOutputDeviceManager.return_value.getOutputDeviceIds.return_value = []
    application.getMachineManager.return_value.activeMachine = None
    application.getGlobalContainerStack.return_value = None
    manager = type("CloudManagerShell", (), {})()
    manager._running = False
    manager._syncing = False
    manager._account = account
    manager._api = MagicMock()
    manager._onGetRemoteClustersFinished = MagicMock()
    manager._onGetRemoteClusterFailed = MagicMock()
    manager._getRemoteClusters = MagicMock()
    manager._remote_clusters = {}
    manager._abstract_clusters = {}
    manager._um_cloud_printers = {}
    manager._removed_printers_message = None
    manager._removed_printers_message_callback = None
    manager.discoveredDevicesChanged = type("SignalShell", (), {"emit": MagicMock()})()
    manager.SYNC_SERVICE_NAME = CloudOutputDeviceManagerModule.CloudOutputDeviceManager.SYNC_SERVICE_NAME

    with patch("cura.CuraApplication.CuraApplication.getInstance", return_value = application):
        _cura_native_core.cloud_output_device_manager_start(manager)

    assert manager._running is True
    account.syncRequested.connect.assert_called_once_with(manager._getRemoteClusters)
    assert manager._syncing is True
    account.setSyncState.assert_called_with(manager.SYNC_SERVICE_NAME, CloudOutputDeviceManagerModule.SyncState.SYNCING)
    manager._api.getClusters.assert_called_once_with(manager._onGetRemoteClustersFinished, manager._onGetRemoteClusterFailed)

    with patch("cura.CuraApplication.CuraApplication.getInstance", return_value = application):
        _cura_native_core.cloud_output_device_manager_stop(manager)

    assert manager._running is False

    manager._api.reset_mock()
    account.syncRequested.connect.reset_mock()
    manager._syncing = False

    with patch("cura.CuraApplication.CuraApplication.getInstance", return_value = application):
        _cura_native_core.cloud_output_device_manager_on_login_state_changed(manager, True)
        _cura_native_core.cloud_output_device_manager_on_login_state_changed(manager, False)

    assert manager._api.getClusters.call_count == 1


def test_native_cloud_output_device_manager_connect_helpers_own_machine_activation():
    class FakeCatalog:
        def i18nc(self, _context, text):
            return text

    class FakeOutputDeviceManager:
        def __init__(self):
            self.ids = {"cluster-2", "ABSTRACT_ultimaker_s5"}
            self.added = []
            self.removed = []

        def getOutputDeviceIds(self):
            return list(self.ids)

        def addOutputDevice(self, device):
            self.ids.add(device.key)
            self.added.append(device.key)

        def removeOutputDevice(self, device_id):
            self.ids.discard(device_id)
            self.removed.append(device_id)

    class FakeMachine:
        def __init__(self):
            self.name = "Active S5"
            self._metadata = {
                "um_cloud_cluster_id": "cluster-1",
                "um_network_key": "",
                "is_abstract_machine": False,
            }
            self.definition = type("Definition", (), {"getId": lambda self: "ultimaker_s5"})()
            self.connection_types = []

        def setName(self, value):
            self.name = value

        def getMetaDataEntry(self, key, default = None):
            return self._metadata.get(key, default)

        def setMetaDataEntry(self, key, value):
            self._metadata[key] = value

        def addConfiguredConnectionType(self, value):
            self.connection_types.append(value)

    class FakeDevice:
        def __init__(self, key, printer_type = "ultimaker_s5"):
            self.key = key
            self.name = f"Cloud {key}"
            self.printerType = printer_type
            self.printerTypeName = printer_type
            self.firmwareVersion = "7.0.0"
            self.clusterSize = 1
            self.clusterData = type("ClusterData", (), {"host_guid": f"host-{key}"})()
            self.connectionType = type("ConnectionType", (), {"value": "cloud"})()
            self.connected = False

        def isConnected(self):
            return self.connected

        def connect(self):
            self.connected = True

        def matchesNetworkKey(self, network_key):
            return network_key.startswith("manual:")

    active_machine = FakeMachine()
    matching_device = FakeDevice("cluster-1")
    stale_device = FakeDevice("cluster-2")
    abstract_device = FakeDevice("ABSTRACT_ultimaker_s5")
    abstract_device.printerType = "ultimaker_s5"
    output_device_manager = FakeOutputDeviceManager()
    application = MagicMock()
    application.getGlobalContainerStack.return_value = active_machine
    application.getOutputDeviceManager.return_value = output_device_manager

    manager = type("CloudManagerShell", (), {})()
    manager._remote_clusters = {
        "cluster-1": matching_device,
        "cluster-2": stale_device,
    }
    manager._abstract_clusters = {
        "ultimaker_s5": abstract_device,
    }
    manager.i18n_catalog = FakeCatalog()

    with patch("cura.CuraApplication.CuraApplication.getInstance", return_value = application):
        _cura_native_core.cloud_output_device_manager_connect_to_active_machine(manager)

    assert matching_device.connected is True
    assert active_machine._metadata["um_cloud_cluster_id"] == "cluster-1"
    assert active_machine._metadata["host_guid"] == "host-cluster-1"
    assert output_device_manager.added == ["cluster-1"]
    assert output_device_manager.removed == ["cluster-2", "ABSTRACT_ultimaker_s5"]


def test_native_cloud_output_device_manager_finished_sync_reconciles_devices_and_account_state():
    class FakeSignal:
        def __init__(self):
            self.connect = MagicMock()
            self.disconnect = MagicMock()
            self.emit = MagicMock()

    class FakeCatalog:
        def i18nc(self, _context, text):
            return text

    class FakeStack:
        def __init__(self, name, definition_name, metadata):
            self.name = name
            self.definition = type("Definition", (), {
                "name": definition_name,
                "getId": lambda self: "ultimaker_s5",
            })()
            self._metadata = dict(metadata)
            self.connection_types = []

        def getMetaDataEntry(self, key, default = None):
            return self._metadata.get(key, default)

        def setMetaDataEntry(self, key, value):
            self._metadata[key] = value

        def setName(self, value):
            self.name = value

        def addConfiguredConnectionType(self, value):
            self.connection_types.append(value)

    class FakeRegistry:
        def __init__(self, machines):
            self._machines = list(machines)

        def findContainerStacks(self, *, type):
            assert type == "machine"
            return list(self._machines)

    class FakeOutputDeviceManager:
        def __init__(self):
            self.ids = ["offline-device", "cluster-2"]
            self.removed = []
            self.added = []

        def getOutputDeviceIds(self):
            return list(self.ids)

        def removeOutputDevice(self, device_id):
            if device_id in self.ids:
                self.ids.remove(device_id)
            self.removed.append(device_id)

        def addOutputDevice(self, device):
            if device.key not in self.ids:
                self.ids.append(device.key)
            self.added.append(device.key)

    class FakeMachineManager:
        def __init__(self, active_machine):
            self.activeMachine = active_machine

        def getMachine(self, printer_type, metadata):
            if printer_type != "ultimaker_s5":
                return None
            if metadata.get("um_cloud_cluster_id") == "cluster-1":
                return cluster_stack
            if metadata.get("host_guid") == "host-guid-1":
                return cluster_stack
            return None

    class FakeCloudOutputDevice:
        def __init__(self, _api, cluster):
            self.key = cluster.cluster_id
            self.name = cluster.friendly_name
            self.printerType = cluster.printer_type
            self.printerTypeName = cluster.printer_type
            self.firmwareVersion = "7.0.0"
            self.clusterSize = 1
            self.clusterData = cluster
            self.connectionType = type("ConnectionType", (), {"value": "cloud"})()
            self.connected = False
            self.closed = False

        def getId(self):
            return self.key

        def isConnected(self):
            return self.connected

        def connect(self):
            self.connected = True

        def close(self):
            self.closed = True

        def matchesNetworkKey(self, network_key):
            return network_key.startswith(self.clusterData.host_name)

    class FakeAbstractCloudOutputDevice:
        def __init__(self, _api, printer_type, _request_write, _refresh):
            self.key = f"ABSTRACT_{printer_type}"
            self.printerType = printer_type
            self.connectionType = type("ConnectionType", (), {"value": "cloud"})()
            self.connected = False

        def isConnected(self):
            return self.connected

        def connect(self):
            self.connected = True

    class FakeRemovedMessage:
        instances = []

        def __init__(self, reported_device_ids, device_names):
            self.reported_device_ids = reported_device_ids
            self.device_names = device_names
            self.actionTriggered = FakeSignal()
            self.show = MagicMock()
            self.hide = MagicMock()
            FakeRemovedMessage.instances.append(self)

    cluster_stack = FakeStack("Cloud S5", "Ultimaker S5", {
        "um_cloud_cluster_id": "cluster-1",
        "um_linked_to_account": "false",
    })
    removed_stack = FakeStack("Removed S3", "Ultimaker S3", {
        "um_cloud_cluster_id": "cluster-2",
        "um_linked_to_account": "true",
    })
    old_removed_message = type("OldRemovedMessage", (), {
        "actionTriggered": FakeSignal(),
        "hide": MagicMock(),
    })()
    offline_device = type("OfflineDevice", (), {"key": "offline-device", "close": MagicMock()})()
    removed_device = type("RemovedDevice", (), {"key": "cluster-2", "close": MagicMock()})()
    output_device_manager = FakeOutputDeviceManager()
    machine_manager = FakeMachineManager(cluster_stack)

    application = MagicMock()
    application.getContainerRegistry.return_value = FakeRegistry([cluster_stack, removed_stack])
    application.getOutputDeviceManager.return_value = output_device_manager
    application.getMachineManager.return_value = machine_manager
    application.getGlobalContainerStack.return_value = cluster_stack
    application.getDiscoveredCloudPrintersModel.return_value = MagicMock()

    manager = type("CloudManagerShell", (), {})()
    manager._remote_clusters = {
        "offline-device": offline_device,
        "cluster-2": removed_device,
    }
    manager._abstract_clusters = {}
    manager._um_cloud_printers = {}
    manager._removed_printers_message = old_removed_message
    manager._removed_printers_message_callback = MagicMock()
    manager._account = MagicMock()
    manager._account.isLoggedIn = True
    manager._syncing = True
    manager.discoveredDevicesChanged = FakeSignal()
    manager.i18n_catalog = FakeCatalog()
    manager._api = MagicMock()
    manager._requestWrite = MagicMock()
    manager.refreshConnections = MagicMock()
    manager.SYNC_SERVICE_NAME = CloudOutputDeviceManagerModule.CloudOutputDeviceManager.SYNC_SERVICE_NAME

    cluster = CloudOutputDeviceManagerModule.CloudClusterResponse(
        cluster_id = "cluster-1",
        host_guid = "host-guid-1",
        host_name = "cluster-one",
        is_online = True,
        status = "active",
        display_status = "active",
        friendly_name = "Cloud S5",
        printer_type = "ultimaker_s5",
        capabilities = ["monitoring", "queue"],
    )

    with patch("cura.CuraApplication.CuraApplication.getInstance", return_value = application), \
            patch.object(CloudOutputDeviceManagerModule.CuraApplication, "getInstance", return_value = application), \
            patch("cura.Settings.CuraContainerRegistry.CuraContainerRegistry.getInstance", return_value = application.getContainerRegistry.return_value), \
            patch.object(CloudOutputDeviceManagerModule, "CloudOutputDevice", FakeCloudOutputDevice), \
            patch.object(CloudOutputDeviceManagerModule, "AbstractCloudOutputDevice", FakeAbstractCloudOutputDevice), \
            patch("plugins.UM3NetworkPrinting.src.Messages.RemovedPrintersMessage.RemovedPrintersMessage", FakeRemovedMessage):
        _cura_native_core.cloud_output_device_manager_on_get_remote_clusters_finished(manager, [cluster])

    assert manager._syncing is False
    manager._account.setSyncState.assert_called_with(manager.SYNC_SERVICE_NAME, CloudOutputDeviceManagerModule.SyncState.SUCCESS)
    assert cluster_stack.getMetaDataEntry("host_guid") == "host-guid-1"
    assert cluster_stack.getMetaDataEntry("um_linked_to_account") is True
    assert cluster_stack.getMetaDataEntry("capabilities") == "monitoring,queue"
    assert removed_stack.getMetaDataEntry("um_linked_to_account") is False
    offline_device.close.assert_called_once_with()
    assert output_device_manager.removed == ["offline-device", "cluster-2"]
    assert output_device_manager.added == ["cluster-1"]
    manager.discoveredDevicesChanged.emit.assert_called_once_with()
    old_removed_message.actionTriggered.disconnect.assert_called_once_with(manager._removed_printers_message_callback)
    old_removed_message.hide.assert_called_once_with()
    assert set(manager.reported_device_ids) == {"cluster-2"}
    assert set(manager._remote_clusters.keys()) == {"cluster-1"}
    assert set(manager._um_cloud_printers.keys()) == {"cluster-1", "cluster-2"}
    assert set(manager._abstract_clusters.keys()) == {"ultimaker_s5"}
    assert len(FakeRemovedMessage.instances) == 1
    assert FakeRemovedMessage.instances[0].device_names == "<li>Removed S3 (Ultimaker S3)</li>"
    assert callable(manager._removed_printers_message_callback)
    FakeRemovedMessage.instances[0].actionTriggered.connect.assert_called_once_with(manager._removed_printers_message_callback)
    FakeRemovedMessage.instances[0].show.assert_called_once_with()


def test_native_cloud_output_device_manager_removed_printers_action_owns_confirmation():
    from PyQt6.QtWidgets import QMessageBox

    class FakeCatalog:
        def i18nc(self, _context, text):
            return text

        def i18ncp(self, _context, singular, plural, count):
            return singular.format(count) if count == 1 else plural.format(count)

    class FakeStack:
        def __init__(self, machine_id):
            self._machine_id = machine_id

        def getId(self):
            return self._machine_id

    class FakeRegistry:
        def __init__(self, machines):
            self._machines = list(machines)

        def findContainerStacks(self, *, type):
            assert type == "machine"
            return list(self._machines)

    class FakeMachineManager:
        def __init__(self):
            self.active = []
            self.removed = []

        def setActiveMachine(self, machine_id):
            self.active.append(machine_id)

        def removeMachine(self, machine_id):
            self.removed.append(machine_id)

    removed_message = type("RemovedMessage", (), {"hide": MagicMock()})()
    machine_manager = FakeMachineManager()
    application = MagicMock()
    application.getMachineManager.return_value = machine_manager
    application.getContainerRegistry.return_value = FakeRegistry([FakeStack("machine-1"), FakeStack("machine-2")])

    manager = type("CloudManagerShell", (), {})()
    manager.reported_device_ids = ["cluster-1", "cluster-2"]
    manager._um_cloud_printers = {
        "cluster-1": FakeStack("machine-1"),
        "cluster-2": FakeStack("machine-2"),
    }
    manager.i18n_catalog = FakeCatalog()

    with patch("cura.CuraApplication.CuraApplication.getInstance", return_value = application), \
            patch("PyQt6.QtWidgets.QMessageBox.question", return_value = QMessageBox.StandardButton.Yes) as question:
        _cura_native_core.cloud_output_device_manager_on_removed_printers_message_action_triggered(
            manager, removed_message, "remove_printers_action")

    question.assert_called_once()
    assert machine_manager.active == ["machine-1", "machine-2"]
    assert machine_manager.removed == ["machine-1", "machine-2"]
    removed_message.hide.assert_called_once_with()


def test_native_cloud_output_device_manager_create_machine_stacks_ignores_missing_host_guid_match():
    class FakeCatalog:
        def i18nc(self, _context, text):
            return text

    class FakeStack:
        def __init__(self, name, metadata):
            self.name = name
            self._metadata = dict(metadata)
            self.connection_types = []

        def getMetaDataEntry(self, key, default = None):
            return self._metadata.get(key, default)

        def setMetaDataEntry(self, key, value):
            self._metadata[key] = value

        def setName(self, value):
            self.name = value

        def addConfiguredConnectionType(self, value):
            self.connection_types.append(value)

        def getId(self):
            return self.name

    class FakeCloudOutputDevice:
        def __init__(self, _api, cluster):
            self.key = cluster.cluster_id
            self.name = cluster.friendly_name
            self.printerType = cluster.printer_type
            self.printerTypeName = cluster.printer_type
            self.firmwareVersion = "7.0.0"
            self.clusterSize = 1
            self.clusterData = cluster
            self.connectionType = type("ConnectionType", (), {"value": "cloud"})()

        def getId(self):
            return self.key

    class FakeAbstractCloudOutputDevice:
        def __init__(self, _api, printer_type, _request_write, _refresh):
            self.key = f"ABSTRACT_{printer_type}"
            self.printerType = printer_type
            self.connectionType = type("ConnectionType", (), {"value": "cloud"})()

    class FakeMessage:
        instances = []

        def __init__(self, num_printers_found):
            self.num_printers_found = num_printers_found
            self.show = MagicMock()
            self.updateProgressText = MagicMock()
            self.finalize = MagicMock()
            FakeMessage.instances.append(self)

    class FakeCloudPrintersModel:
        def __init__(self):
            self.payloads = []

        def addDiscoveredCloudPrinters(self, payload):
            self.payloads.append(payload)

    class FakeMachineManager:
        def __init__(self):
            self.activeMachine = None
            self.activated = []

        def getMachine(self, printer_type, metadata):
            assert printer_type == "ultimaker_s5"
            if metadata.get("host_guid") == "host-guid-1":
                return None
            return None

        def setActiveMachine(self, machine_id):
            self.activeMachine = machine_id
            self.activated.append(machine_id)

    existing_stack = FakeStack("Existing Cloud S5", {
        "um_cloud_cluster_id": "old-cluster",
        "host_guid": "host-guid-1",
    })
    created_machine = FakeStack("Created Cloud S5", {})
    machine_manager = FakeMachineManager()
    discovered_cloud_printers_model = FakeCloudPrintersModel()

    application = MagicMock()
    application.getMachineManager.return_value = machine_manager
    application.getDiscoveredCloudPrintersModel.return_value = discovered_cloud_printers_model
    application.processEvents = MagicMock()

    manager = type("CloudManagerShell", (), {})()
    manager._remote_clusters = {}
    manager._abstract_clusters = {}
    manager._um_cloud_printers = {"old-cluster": existing_stack}
    manager._api = MagicMock()
    manager._requestWrite = MagicMock()
    manager.refreshConnections = MagicMock()
    manager.i18n_catalog = FakeCatalog()

    cluster = CloudOutputDeviceManagerModule.CloudClusterResponse(
        cluster_id = "cluster-1",
        host_guid = "host-guid-1",
        host_name = "cluster-one",
        is_online = True,
        status = "active",
        display_status = "active",
        friendly_name = "Cloud S5",
        printer_type = "ultimaker_s5",
        capabilities = ["monitoring"],
    )

    with patch("cura.CuraApplication.CuraApplication.getInstance", return_value = application), \
            patch.object(CloudOutputDeviceManagerModule, "CloudOutputDevice", FakeCloudOutputDevice), \
            patch.object(CloudOutputDeviceManagerModule, "AbstractCloudOutputDevice", FakeAbstractCloudOutputDevice), \
            patch.object(CloudOutputDeviceManagerModule, "NewPrinterDetectedMessage", FakeMessage), \
            patch("cura.Settings.CuraStackBuilder.CuraStackBuilder.createAbstractMachine", return_value = object()), \
            patch("cura.Settings.CuraStackBuilder.CuraStackBuilder.createMachine", return_value = created_machine):
        _cura_native_core.cloud_output_device_manager_create_machine_stacks(manager, [cluster])

    assert discovered_cloud_printers_model.payloads == [[{
        "key": "cluster-1",
        "name": "Cloud S5",
        "machine_type": "ultimaker_s5",
        "firmware_version": "7.0.0",
    }]]
    assert set(manager._remote_clusters.keys()) == {"cluster-1"}
    assert machine_manager.activated == ["Cloud S5"]
    assert created_machine.name == "Cloud S5"
    assert created_machine.getMetaDataEntry("um_cloud_cluster_id") == "cluster-1"
    assert created_machine.getMetaDataEntry("host_guid") == "host-guid-1"
    assert len(FakeMessage.instances) == 1
    FakeMessage.instances[0].show.assert_called_once_with()
    FakeMessage.instances[0].finalize.assert_called_once()


def test_native_cloud_output_device_manager_failed_sync_sets_error_state():
    manager = type("CloudManagerShell", (), {})()
    manager._syncing = True
    manager._account = MagicMock()
    manager.SYNC_SERVICE_NAME = CloudOutputDeviceManagerModule.CloudOutputDeviceManager.SYNC_SERVICE_NAME

    _cura_native_core.cloud_output_device_manager_on_get_remote_cluster_failed(manager, MagicMock(), MagicMock())

    assert manager._syncing is False
    manager._account.setSyncState.assert_called_once_with(manager.SYNC_SERVICE_NAME, CloudOutputDeviceManagerModule.SyncState.ERROR)


def test_native_backend_gcode_handlers_and_slice_uuid_update_native_state():
    backend = type("BackendShell", (), {})()
    backend._scene = type("Scene", (), {"gcode_dict": {0: []}})()
    backend._start_slice_job_build_plate = 0
    layer_message = type("LayerMessage", (), {"data": b"G1 X1 Y1"})()
    prefix_message = type("PrefixMessage", (), {"data": b";HEADER"})()
    uuid_message = type("UUIDMessage", (), {"slice_uuid": "abc-123"})()
    application = MagicMock()
    print_information = MagicMock()
    application.getPrintInformation.return_value = print_information

    _cura_native_core.backend_append_gcode_layer(backend, layer_message)
    _cura_native_core.backend_prepend_gcode_prefix(backend, prefix_message)
    with patch("cura.CuraApplication.CuraApplication.getInstance", return_value = application):
        _cura_native_core.backend_store_slice_uuid(backend, uuid_message)

    assert backend._scene.gcode_dict[0] == [";HEADER", "G1 X1 Y1"]
    assert print_information.slice_uuid == "abc-123"


def test_native_replacement_token_builder_collects_stack_values_and_metadata():
    class Metadata:
        def __init__(self, values):
            self._values = values

        def getMetaDataEntry(self, key, fallback = None):
            return self._values.get(key, fallback)

    class Container:
        def __init__(self, values = None):
            self._values = values or {}

        def hasProperty(self, key, property_name):
            return key in self._values and property_name in self._values[key]

        def getProperty(self, key, property_name):
            return self._values[key][property_name]

    class Stack:
        material = Metadata({
            "base_file": "mat.xml",
            "material": "PLA",
            "name": "Generic PLA",
            "brand": "Generic",
        })
        quality = Metadata({"name": "Fine"})
        qualityChanges = Metadata({})
        _containers = [
            Container(),
            Container(),
            Container(),
            Container(),
            Container(),
            Container(),
            Container(),
            Container({
                "material_bed_temperature": {"value": 60},
                "material_print_temperature": {"value": 205},
                "speed_travel": {"value": 150},
            }),
        ]

        def getAllKeys(self):
            return ["material_bed_temperature", "material_print_temperature", "speed_travel"]

        def getProperty(self, key, property_name):
            raise RuntimeError("stack.getProperty should not be used")

    tokens = _cura_native_core.build_replacement_tokens(Stack(), 2)

    assert tokens["material_id"] == "mat.xml"
    assert tokens["material_type"] == "PLA"
    assert tokens["material_name"] == "Generic PLA"
    assert tokens["material_brand"] == "Generic"
    assert tokens["quality_name"] == "Fine"
    assert tokens["quality_changes_name"] is None
    assert tokens["print_bed_temperature"] == 60
    assert tokens["print_temperature"] == 205
    assert tokens["travel_speed"] == 150
    assert tokens["initial_extruder_nr"] == 2
    assert tokens["day"] in {"Sun", "Mon", "Tue", "Wed", "Thu", "Fri", "Sat"}


def test_native_extruder_settings_cache_builds_global_and_active_entries():
    class Metadata:
        def __init__(self, values):
            self._values = values

        def getMetaDataEntry(self, key, fallback = ""):
            return self._values.get(key, fallback)

    class Stack:
        material = Metadata({})
        quality = Metadata({})
        qualityChanges = Metadata({})

        def __init__(self, extruder_nr, travel_speed):
            self._extruder_nr = extruder_nr
            self._travel_speed = travel_speed

        def getAllKeys(self):
            return ["material_bed_temperature", "material_print_temperature", "speed_travel"]

        def getProperty(self, key, property_name):
            assert property_name == "value"
            if key == "extruder_nr":
                return self._extruder_nr
            return {
                "material_bed_temperature": 60,
                "material_print_temperature": 205,
                "speed_travel": self._travel_speed,
            }[key]

    cache = _cura_native_core.build_extruder_settings_cache(Stack(-1, 150), [Stack(0, 100), Stack(1, 120)], 0)

    assert set(cache) == {"-1", "0", "1"}
    assert cache["-1"]["travel_speed"] == 150
    assert cache["0"]["travel_speed"] == 100
    assert cache["1"]["travel_speed"] == 120


def test_native_extruder_settings_cache_keeps_local_extruder_numbers_for_real_stack_objects():
    class Metadata:
        def __init__(self, values):
            self._values = values

        def getMetaDataEntry(self, key, fallback = ""):
            return self._values.get(key, fallback)

    class Container:
        def __init__(self, values = None):
            self._values = values or {}

        def hasProperty(self, key, property_name):
            return key in self._values and property_name in self._values[key]

        def getProperty(self, key, property_name):
            return self._values[key][property_name]

    class GlobalStack:
        material = Metadata({})
        quality = Metadata({})
        qualityChanges = Metadata({})

        def __init__(self, travel_speed):
            self._containers = [
                Container({
                    "material_bed_temperature": {"value": 60},
                    "material_print_temperature": {"value": 205},
                    "speed_travel": {"value": travel_speed},
                }),
            ]
            self._extruders = {}

        def getAllKeys(self):
            return ["material_bed_temperature", "material_print_temperature", "speed_travel"]

    class ExtruderStack:
        material = Metadata({})
        quality = Metadata({})
        qualityChanges = Metadata({})

        def __init__(self, position, travel_speed, global_stack):
            self._position = position
            self._next_stack = global_stack
            self._containers = [
                Container({
                    "speed_travel": {"value": travel_speed, "settable_per_extruder": True},
                }),
                Container({
                    "extruder_nr": {"value": position},
                }),
            ]

        def getAllKeys(self):
            return ["material_bed_temperature", "material_print_temperature", "speed_travel"]

        def getMetaDataEntry(self, key, fallback = None):
            if key == "position":
                return str(self._position)
            return fallback

    global_stack = GlobalStack(150)
    extruder_0 = ExtruderStack(0, 100, global_stack)
    extruder_1 = ExtruderStack(1, 120, global_stack)
    global_stack._extruders = {"0": extruder_0, "1": extruder_1}

    cache = _cura_native_core.build_extruder_settings_cache(global_stack, [extruder_0, extruder_1], 0)

    assert set(cache) == {"-1", "0", "1"}
    assert cache["0"]["travel_speed"] == 100
    assert cache["1"]["travel_speed"] == 120


def test_native_extruder_settings_cache_includes_disabled_global_extruders():
    class Metadata:
        def __init__(self, values):
            self._values = values

        def getMetaDataEntry(self, key, fallback = ""):
            return self._values.get(key, fallback)

    class Stack:
        material = Metadata({})
        quality = Metadata({})
        qualityChanges = Metadata({})

        def __init__(self, extruder_nr, travel_speed):
            self._extruder_nr = extruder_nr
            self._travel_speed = travel_speed

        def getAllKeys(self):
            return ["material_bed_temperature", "material_print_temperature", "speed_travel"]

        def getProperty(self, key, property_name):
            assert property_name == "value"
            if key == "extruder_nr":
                return self._extruder_nr
            return {
                "material_bed_temperature": 60,
                "material_print_temperature": 205,
                "speed_travel": self._travel_speed,
            }[key]

    active_extruder = Stack(0, 100)
    disabled_extruder = Stack(1, 120)
    global_stack = Stack(-1, 150)
    global_stack.extruderList = [active_extruder, disabled_extruder]

    cache = _cura_native_core.build_extruder_settings_cache(global_stack, [active_extruder], 0)

    assert set(cache) == {"-1", "0", "1"}
    assert cache["1"]["travel_speed"] == 120


def test_native_enabled_extruder_material_compatibility_checks_enabled_only():
    class Material:
        def __init__(self, compatible):
            self._compatible = compatible

        def getMetaDataEntry(self, key):
            assert key == "compatible"
            return self._compatible

    class Extruder:
        def __init__(self, enabled, compatible):
            self.isEnabled = enabled
            self._material = Material(compatible)

        def findContainer(self, query):
            assert query == {"type": "material"}
            return self._material

    class Stack:
        extruderList = [
            Extruder(False, False),
            Extruder(True, True),
        ]

    assert _cura_native_core.enabled_extruder_materials_compatible(Stack()) is True

    Stack.extruderList = [Extruder(True, False)]
    assert _cura_native_core.enabled_extruder_materials_compatible(Stack()) is False


def test_native_global_settings_start_gcode_update_matches_prepend_rules():
    class GlobalStack:
        def getMetaDataEntry(self, key, fallback):
            assert key == "nozzle_offsetting_for_disallowed_areas"
            return False

    settings = {
        "machine_start_gcode": "; comment with {material_bed_temperature}\nM104 S{material_print_temperature}",
        "material_bed_temp_prepend": True,
        "material_print_temp_prepend": True,
    }

    _cura_native_core.update_global_settings_for_start_gcode(settings, GlobalStack())

    assert settings["material_bed_temp_prepend"] is True
    assert settings["material_print_temp_prepend"] is False
    assert settings["nozzle_offsetting_for_disallowed_areas"] is False


def test_native_global_settings_start_gcode_update_strips_crlf_comments():
    class GlobalStack:
        def getMetaDataEntry(self, key, fallback):
            assert key == "nozzle_offsetting_for_disallowed_areas"
            return True

    settings = {
        "machine_start_gcode": "; comment with {material_bed_temperature}\r\nG28",
        "material_bed_temp_prepend": True,
        "material_print_temp_prepend": False,
    }

    _cura_native_core.update_global_settings_for_start_gcode(settings, GlobalStack())

    assert settings["material_bed_temp_prepend"] is True


def test_native_global_settings_start_gcode_update_requires_string_gcode():
    class GlobalStack:
        def getMetaDataEntry(self, key, fallback):
            return True

    settings = {
        "machine_start_gcode": None,
        "material_bed_temp_prepend": True,
        "material_print_temp_prepend": False,
    }

    with pytest.raises(TypeError):
        _cura_native_core.update_global_settings_for_start_gcode(settings, GlobalStack())


def test_native_slice_object_group_filter_rejects_disabled_extruders():
    class SliceNode:
        def __init__(self, active_extruder, painted_extruders = None, anti_overhang = False):
            self._active_extruder = active_extruder
            self._painted_extruders = painted_extruders
            self._anti_overhang = anti_overhang

        def getParent(self):
            return None

        def callDecoration(self, name):
            if name == "isAntiOverhangMesh":
                return self._anti_overhang
            if name == "getPaintedExtruders":
                return self._painted_extruders
            if name == "getActiveExtruderPosition":
                return self._active_extruder
            raise AssertionError(name)

    enabled = SliceNode(0)
    disabled = SliceNode(1)
    painted_disabled = SliceNode(0, [1])
    anti_overhang_disabled = SliceNode(1, anti_overhang = True)
    groups = [[enabled], [disabled], [painted_disabled], [anti_overhang_disabled]]

    result = _cura_native_core.filter_slice_object_groups(groups, [True, False])

    assert result["groups"] == [[enabled], [anti_overhang_disabled]]
    assert result["disabled_extruders"] == [1]


def test_native_slice_object_group_filter_reads_global_stack_extruders():
    class SliceNode:
        def getParent(self):
            return None

        def callDecoration(self, name):
            if name == "isAntiOverhangMesh":
                return False
            if name == "getPaintedExtruders":
                return None
            if name == "getActiveExtruderPosition":
                return 1
            raise AssertionError(name)

    class Extruder:
        def __init__(self, enabled):
            self.isEnabled = enabled

    class GlobalStack:
        extruderList = [Extruder(True), Extruder(False)]

    result = _cura_native_core.filter_slice_object_groups([[SliceNode()]], GlobalStack())

    assert result["groups"] == []
    assert result["disabled_extruders"] == [1]


def test_native_slice_object_group_filter_reads_sparse_global_stack_extruder_positions():
    class SliceNode:
        def getParent(self):
            return None

        def callDecoration(self, name):
            if name == "isAntiOverhangMesh":
                return False
            if name == "getPaintedExtruders":
                return None
            if name == "getActiveExtruderPosition":
                return 2
            raise AssertionError(name)

    class Extruder:
        def __init__(self, position, enabled):
            self._position = position
            self.isEnabled = enabled

        def getMetaDataEntry(self, key, default = None):
            assert key == "position"
            return str(self._position)

    class GlobalStack:
        extruderList = [Extruder(0, True), Extruder(2, False)]

    result = _cura_native_core.filter_slice_object_groups([[SliceNode()]], GlobalStack())

    assert result["groups"] == []
    assert result["disabled_extruders"] == [1]


def test_native_slice_object_group_filter_checks_mesh_group_extruder_overrides():
    class Top:
        def getAllKeys(self):
            return ["wall_extruder_nr"]

    class Stack:
        def getTop(self):
            return Top()

        def getProperty(self, key, property_name):
            assert property_name == "value"
            return {
                "wall_0_extruder_nr": 2,
                "wall_x_extruder_nr": 0,
            }[key]

    class Parent:
        def callDecoration(self, name):
            if name == "isGroup":
                return True
            if name == "getStack":
                return Stack()
            raise AssertionError(name)

    class SliceNode:
        def __init__(self):
            self._parent = Parent()

        def getParent(self):
            return self._parent

        def callDecoration(self, name):
            if name == "isAntiOverhangMesh":
                return False
            if name == "getPaintedExtruders":
                return None
            if name == "getActiveExtruderPosition":
                return 0
            raise AssertionError(name)

    class Extruder:
        def __init__(self, position, enabled):
            self._position = position
            self.isEnabled = enabled

        def getMetaDataEntry(self, key, default = None):
            assert key == "position"
            return str(self._position)

    class GlobalStack:
        extruderList = [Extruder(0, True), Extruder(2, False)]

    result = _cura_native_core.filter_slice_object_groups([[SliceNode()]], GlobalStack())

    assert result["groups"] == []
    assert result["disabled_extruders"] == [1]


def test_native_slice_object_group_filter_checks_support_and_adhesion_mesh_group_overrides():
    class Top:
        def getAllKeys(self):
            return ["support_extruder_nr", "adhesion_extruder_nr"]

    class Stack:
        def getTop(self):
            return Top()

        def getProperty(self, key, property_name):
            assert property_name == "value"
            return {
                "support_infill_extruder_nr": 2,
                "support_extruder_nr_layer_0": 0,
                "support_interface_extruder_nr": 0,
                "support_roof_extruder_nr": 0,
                "support_bottom_extruder_nr": 0,
                "skirt_brim_extruder_nr": 0,
                "raft_base_extruder_nr": 0,
                "raft_interface_extruder_nr": 0,
                "raft_surface_extruder_nr": 0,
            }[key]

    class Parent:
        def callDecoration(self, name):
            if name == "isGroup":
                return True
            if name == "getStack":
                return Stack()
            raise AssertionError(name)

    class SliceNode:
        def __init__(self):
            self._parent = Parent()

        def getParent(self):
            return self._parent

        def callDecoration(self, name):
            if name == "isAntiOverhangMesh":
                return False
            if name == "getPaintedExtruders":
                return None
            if name == "getActiveExtruderPosition":
                return 0
            raise AssertionError(name)

    class Extruder:
        def __init__(self, position, enabled):
            self._position = position
            self.isEnabled = enabled

        def getMetaDataEntry(self, key, default = None):
            assert key == "position"
            return str(self._position)

    class GlobalStack:
        extruderList = [Extruder(0, True), Extruder(2, False)]

    result = _cura_native_core.filter_slice_object_groups([[SliceNode()]], GlobalStack())

    assert result["groups"] == []
    assert result["disabled_extruders"] == [1]


def test_native_slice_object_group_filter_accepts_string_extruder_positions():
    class SliceNode:
        def __init__(self, active_extruder, painted_extruders = None):
            self._active_extruder = active_extruder
            self._painted_extruders = painted_extruders

        def getParent(self):
            return None

        def callDecoration(self, name):
            if name == "isAntiOverhangMesh":
                return False
            if name == "getPaintedExtruders":
                return self._painted_extruders
            if name == "getActiveExtruderPosition":
                return self._active_extruder
            raise AssertionError(name)

    active_disabled = SliceNode("1")
    painted_disabled = SliceNode("0", ["1"])

    result = _cura_native_core.filter_slice_object_groups([[active_disabled], [painted_disabled]], [True, False])

    assert result["groups"] == []
    assert result["disabled_extruders"] == [1]


def test_native_slice_object_group_filter_requires_stack_extruder_enabled_attribute():
    class SliceNode:
        def getParent(self):
            return None

        def callDecoration(self, name):
            if name == "isAntiOverhangMesh":
                return False
            if name == "getPaintedExtruders":
                return None
            if name == "getActiveExtruderPosition":
                return 0
            raise AssertionError(name)

    class BrokenExtruder:
        pass

    class GlobalStack:
        extruderList = [BrokenExtruder()]

    with pytest.raises(AttributeError):
        _cura_native_core.filter_slice_object_groups([[SliceNode()]], GlobalStack())


def test_native_slice_object_group_filter_propagates_extruder_errors():
    class BrokenNode:
        def getParent(self):
            return None

        def callDecoration(self, name):
            if name == "isAntiOverhangMesh":
                return False
            if name == "getPaintedExtruders":
                return None
            if name == "getActiveExtruderPosition":
                raise RuntimeError("active extruder failed")
            raise AssertionError(name)

    with pytest.raises(RuntimeError, match = "active extruder failed"):
        _cura_native_core.filter_slice_object_groups([[BrokenNode()]], [True])


def test_native_remove_build_plate_layer_data_removes_first_matching_node():
    class Parent:
        def __init__(self):
            self.removed = []

        def removeChild(self, node):
            self.removed.append(node)

    class LayerNode:
        def __init__(self, parent, layer_data, build_plate):
            self._parent = parent
            self._layer_data = layer_data
            self._build_plate = build_plate

        def callDecoration(self, name):
            if name == "getLayerData":
                return self._layer_data
            if name == "getBuildPlateNumber":
                return self._build_plate
            raise AssertionError(name)

        def getParent(self):
            return self._parent

    parent = Parent()
    skipped = LayerNode(parent, "layer", 1)
    removed = LayerNode(parent, "layer", 0)
    later = LayerNode(parent, "layer", 0)

    assert _cura_native_core.remove_build_plate_layer_data([skipped, removed, later], 0) is True
    assert parent.removed == [removed]


def test_native_remove_build_plate_layer_data_reports_no_match():
    class LayerNode:
        def callDecoration(self, name):
            if name == "getLayerData":
                return None
            if name == "getBuildPlateNumber":
                return 0
            raise AssertionError(name)

    assert _cura_native_core.remove_build_plate_layer_data([LayerNode()], 0) is False


def test_native_build_slice_object_groups_filters_all_at_once_scene():
    class Mesh:
        def __init__(self, vertices):
            self._vertices = vertices

        def getVertices(self):
            return self._vertices

    class SliceNode:
        def __init__(self, name, build_plate, sliceable = True, non_printing = False, outside = False, vertices = object()):
            self.name = name
            self._build_plate = build_plate
            self._sliceable = sliceable
            self._non_printing = non_printing
            self._outside_buildarea = outside
            self._mesh = Mesh(vertices) if vertices is not None else None

        def getParent(self):
            return None

        def callDecoration(self, name):
            if name == "isSliceable":
                return self._sliceable
            if name == "isNonPrintingMesh":
                return self._non_printing
            if name == "getBuildPlateNumber":
                return self._build_plate
            raise AssertionError(name)

        def getMeshData(self):
            return self._mesh

    class DepthIterator:
        def __init__(self, root):
            self._root = root

        def __iter__(self):
            return iter(self._root)

    class OneAtATimeIterator:
        def __init__(self, root):
            self._root = root

        def __iter__(self):
            return iter([node for node in self._root if not node._non_printing])

    printable = SliceNode("printable", 0)
    modifier = SliceNode("modifier", 0, non_printing = True)
    outside = SliceNode("outside", 0, outside = True)
    other_plate = SliceNode("other", 1)

    groups = _cura_native_core.build_slice_object_groups([printable, modifier, outside, other_plate], 0, False, DepthIterator, DepthIterator)

    assert groups == [[printable, modifier]]


def test_native_build_slice_object_groups_separates_mesh_groups():
    class Mesh:
        def getVertices(self):
            return object()

    class Parent:
        def __init__(self, is_group):
            self._is_group = is_group

        def callDecoration(self, name):
            if name == "isGroup":
                return self._is_group
            raise AssertionError(name)

    class SliceNode:
        def __init__(self, name, parent):
            self.name = name
            self._parent = parent
            self._mesh = Mesh()

        def getParent(self):
            return self._parent

        def callDecoration(self, name):
            if name == "isSliceable":
                return True
            if name == "isNonPrintingMesh":
                return False
            if name == "getBuildPlateNumber":
                return 0
            raise AssertionError(name)

        def getMeshData(self):
            return self._mesh

    class DepthIterator:
        def __init__(self, root):
            self._root = root

        def __iter__(self):
            return iter(self._root)

    parent_a = Parent(True)
    parent_b = Parent(True)
    root_parent = Parent(False)
    grouped_a = SliceNode("a", parent_a)
    grouped_b = SliceNode("b", parent_b)
    plain = SliceNode("plain", root_parent)

    groups = _cura_native_core.build_slice_object_groups([grouped_a, grouped_b, plain], 0, False, DepthIterator, DepthIterator)

    assert groups == [[grouped_a], [grouped_b], [plain]]


def test_native_build_slice_object_groups_skips_modifier_only_mesh_groups():
    class Mesh:
        def getVertices(self):
            return object()

    class Parent:
        def __init__(self, is_group):
            self._is_group = is_group

        def callDecoration(self, name):
            if name == "isGroup":
                return self._is_group
            raise AssertionError(name)

    class SliceNode:
        def __init__(self, name, parent, non_printing = False):
            self.name = name
            self._parent = parent
            self._non_printing = non_printing
            self._mesh = Mesh()

        def getParent(self):
            return self._parent

        def callDecoration(self, name):
            if name == "isSliceable":
                return True
            if name == "isNonPrintingMesh":
                return self._non_printing
            if name == "getBuildPlateNumber":
                return 0
            raise AssertionError(name)

        def getMeshData(self):
            return self._mesh

    class DepthIterator:
        def __init__(self, root):
            self._root = root

        def __iter__(self):
            return iter(self._root)

    printable_parent = Parent(True)
    modifier_parent = Parent(True)
    printable = SliceNode("printable", printable_parent)
    modifier = SliceNode("modifier", modifier_parent, non_printing = True)

    groups = _cura_native_core.build_slice_object_groups([printable, modifier], 0, False, DepthIterator, DepthIterator)

    assert groups == [[printable]]


def test_native_build_slice_object_groups_skips_unsliceable_before_mesh_lookup():
    class UnsliceableNode:
        def callDecoration(self, name):
            if name == "isSliceable":
                return False
            raise AssertionError(name)

        def getMeshData(self):
            raise RuntimeError("mesh should not be read")

    class Iterator:
        def __init__(self, root):
            self._root = root

        def __iter__(self):
            return iter(self._root)

    assert _cura_native_core.build_slice_object_groups([UnsliceableNode()], 0, False, Iterator, Iterator) == []


def test_native_build_slice_object_groups_skips_falsey_mesh_data_before_vertices():
    class FalseyMesh:
        def __bool__(self):
            return False

        def getVertices(self):
            raise RuntimeError("vertices should not be read")

    class SliceNode:
        def callDecoration(self, name):
            if name == "isSliceable":
                return True
            if name == "isNonPrintingMesh":
                return False
            if name == "getBuildPlateNumber":
                return 0
            raise AssertionError(name)

        def getMeshData(self):
            return FalseyMesh()

    class Iterator:
        def __init__(self, root):
            self._root = root

        def __iter__(self):
            return iter(self._root)

    assert _cura_native_core.build_slice_object_groups([SliceNode()], 0, False, Iterator, Iterator) == []


def test_native_build_slice_object_groups_registry_skips_meshes_without_vertices():
    class Mesh:
        def getVertices(self):
            return None

        def getIndices(self):
            return None

    class SceneRoot:
        def __init__(self):
            self._scene = None

        def getParent(self):
            return None

        def callDecoration(self, name):
            if name == "isSliceable":
                return False
            if name == "isGroup":
                return False
            if name == "isNonPrintingMesh":
                return False
            if name == "getBuildPlateNumber":
                return None
            raise AssertionError(name)

    class SliceNode:
        def __init__(self, parent):
            self._parent = parent

        def getParent(self):
            return self._parent

        def getMeshData(self):
            return Mesh()

        def callDecoration(self, name):
            if name == "isSliceable":
                return True
            if name == "isGroup":
                return False
            if name == "isNonPrintingMesh":
                return False
            if name == "getBuildPlateNumber":
                return 0
            raise AssertionError(name)

    class Scene:
        def __init__(self, root, nodes):
            self._root = root
            self._nodes = nodes

        def getRoot(self):
            return self._root

    class Iterator:
        def __init__(self, root):
            self._root = root

        def __iter__(self):
            return iter([])

    scene_root = SceneRoot()
    printable = SliceNode(scene_root)
    scene = Scene(scene_root, [scene_root, printable])
    scene_root._scene = scene

    with patch("UM.Scene.Iterator.DepthFirstIterator.DepthFirstIterator", side_effect = lambda root: iter(scene._nodes)):
        groups = _cura_native_core.build_slice_object_groups(scene_root, 0, False, Iterator, Iterator)

    assert groups == []


def test_native_build_slice_object_groups_registry_skips_unsliceable_helper_meshes():
    class PrintableMesh:
        def getVertices(self):
            return numpy.array([[1.0, 2.0, 3.0]], dtype = numpy.float32)

        def getIndices(self):
            return None

    class SceneRoot:
        def __init__(self):
            self._scene = None

        def getParent(self):
            return None

        def callDecoration(self, name):
            if name == "isSliceable":
                return False
            if name == "isGroup":
                return False
            if name == "isNonPrintingMesh":
                return False
            if name == "getBuildPlateNumber":
                return None
            raise AssertionError(name)

    class HelperNode:
        def __init__(self, parent):
            self._parent = parent

        def getParent(self):
            return self._parent

        def getMeshData(self):
            raise AssertionError("unsliceable helper mesh should not be queried")

        def callDecoration(self, name):
            if name == "isSliceable":
                return False
            if name == "isGroup":
                return False
            if name == "isNonPrintingMesh":
                return False
            if name == "getBuildPlateNumber":
                return 0
            raise AssertionError(name)

    class SliceNode:
        def __init__(self, parent):
            self._parent = parent

        def getParent(self):
            return self._parent

        def getMeshData(self):
            return PrintableMesh()

        def callDecoration(self, name):
            if name == "isSliceable":
                return True
            if name == "isGroup":
                return False
            if name == "isNonPrintingMesh":
                return False
            if name == "getBuildPlateNumber":
                return 0
            raise AssertionError(name)

    class Scene:
        def __init__(self, root, nodes):
            self._root = root
            self._nodes = nodes

        def getRoot(self):
            return self._root

    class Iterator:
        def __init__(self, root):
            self._root = root

        def __iter__(self):
            return iter([])

    scene_root = SceneRoot()
    helper = HelperNode(scene_root)
    printable = SliceNode(scene_root)
    scene = Scene(scene_root, [scene_root, helper, printable])
    scene_root._scene = scene

    with patch("UM.Scene.Iterator.DepthFirstIterator.DepthFirstIterator", side_effect = lambda root: iter(scene._nodes)):
        groups = _cura_native_core.build_slice_object_groups(scene_root, 0, False, Iterator, Iterator)

    assert groups == [[printable]]


def test_native_build_slice_object_groups_registry_does_not_require_indices():
    class VerticesOnlyMesh:
        def getVertices(self):
            return numpy.array([[1.0, 2.0, 3.0]], dtype = numpy.float32)

        def getIndices(self):
            raise AssertionError("printable mesh indices should not be queried")

    class SceneRoot:
        def __init__(self):
            self._scene = None

        def getParent(self):
            return None

        def callDecoration(self, name):
            if name == "isSliceable":
                return False
            if name == "isGroup":
                return False
            if name == "isNonPrintingMesh":
                return False
            if name == "getBuildPlateNumber":
                return None
            raise AssertionError(name)

    class SliceNode:
        def __init__(self, parent):
            self._parent = parent

        def getParent(self):
            return self._parent

        def getMeshData(self):
            return VerticesOnlyMesh()

        def callDecoration(self, name):
            if name == "isSliceable":
                return True
            if name == "isGroup":
                return False
            if name == "isNonPrintingMesh":
                return False
            if name == "getBuildPlateNumber":
                return 0
            raise AssertionError(name)

    class Scene:
        def __init__(self, root, nodes):
            self._root = root
            self._nodes = nodes

        def getRoot(self):
            return self._root

    class Iterator:
        def __init__(self, root):
            self._root = root

        def __iter__(self):
            return iter([])

    scene_root = SceneRoot()
    printable = SliceNode(scene_root)
    scene = Scene(scene_root, [scene_root, printable])
    scene_root._scene = scene

    with patch("UM.Scene.Iterator.DepthFirstIterator.DepthFirstIterator", side_effect = lambda root: iter(scene._nodes)):
        groups = _cura_native_core.build_slice_object_groups(scene_root, 0, False, Iterator, Iterator)

    assert groups == [[printable]]


def test_native_build_slice_object_groups_registry_one_at_a_time_skips_invalid_build_plate_values():
    class Mesh:
        def getVertices(self):
            return numpy.array([[1.0, 2.0, 3.0]], dtype = numpy.float32)

        def getIndices(self):
            return None

    class SceneRoot:
        def __init__(self):
            self._scene = None
            self._one_at_a_time_nodes = []

        def getParent(self):
            return None

        def callDecoration(self, name):
            if name == "isSliceable":
                return False
            if name == "isGroup":
                return False
            if name == "isNonPrintingMesh":
                return False
            if name == "getBuildPlateNumber":
                return None
            raise AssertionError(name)

    class SliceNode:
        def __init__(self, parent):
            self._parent = parent

        def getParent(self):
            return self._parent

        def getMeshData(self):
            return Mesh()

        def callDecoration(self, name):
            if name == "isSliceable":
                return True
            if name == "isGroup":
                return False
            if name == "isNonPrintingMesh":
                return False
            if name == "getBuildPlateNumber":
                return "0"
            raise AssertionError(name)

    class Scene:
        def __init__(self, root, nodes):
            self._root = root
            self._nodes = nodes

        def getRoot(self):
            return self._root

    class DummyDepthIterator:
        def __init__(self, root):
            self._root = root

        def __iter__(self):
            return iter([])

    class OneAtATimeIterator:
        def __init__(self, root):
            self._root = root

        def __iter__(self):
            return iter(self._root._one_at_a_time_nodes)

    scene_root = SceneRoot()
    printable = SliceNode(scene_root)
    scene = Scene(scene_root, [scene_root, printable])
    scene_root._scene = scene
    scene_root._one_at_a_time_nodes = [printable]

    with patch("UM.Scene.Iterator.DepthFirstIterator.DepthFirstIterator", side_effect = lambda root: iter(scene._nodes)):
        assert _cura_native_core.build_slice_object_groups(scene_root, 0, True, DummyDepthIterator, OneAtATimeIterator) == []


def test_native_build_slice_object_groups_builds_one_at_a_time_groups():
    class Mesh:
        def getVertices(self):
            return object()

    class SliceNode:
        def __init__(self, name, build_plate, children = None, non_printing = False):
            self.name = name
            self._build_plate = build_plate
            self._children = children or []
            self._non_printing = non_printing

        def callDecoration(self, name):
            if name == "isNonPrintingMesh":
                return self._non_printing
            if name == "getBuildPlateNumber":
                return self._build_plate
            raise AssertionError(name)

        def getMeshData(self):
            return Mesh()

        def getAllChildren(self):
            return list(self._children)

    class DepthIterator:
        def __init__(self, root):
            self._root = root

        def __iter__(self):
            return iter(self._root)

    class OneAtATimeIterator:
        def __init__(self, root):
            self._root = root

        def __iter__(self):
            return iter([node for node in self._root if not node._non_printing])

    child = SliceNode("child", 0)
    parent = SliceNode("parent", 0, [child])
    modifier = SliceNode("modifier", 0, non_printing = True)

    groups = _cura_native_core.build_slice_object_groups([modifier, parent], 0, True, DepthIterator, OneAtATimeIterator)

    assert groups == [[child, parent, modifier]]


def test_native_build_slice_object_groups_registry_includes_nested_group_descendants():
    class Mesh:
        def getVertices(self):
            return numpy.array([[1.0, 2.0, 3.0]], dtype = numpy.float32)

        def getIndices(self):
            return None

    class SceneRoot:
        def __init__(self):
            self._scene = None
            self._one_at_a_time_nodes = []

        def getParent(self):
            return None

        def callDecoration(self, name):
            if name == "isSliceable":
                return False
            if name == "isGroup":
                return False
            if name == "isNonPrintingMesh":
                return False
            if name == "getBuildPlateNumber":
                return None
            raise AssertionError(name)

    class SliceNode:
        def __init__(self, name, parent, mesh = None, non_printing = False):
            self.name = name
            self._parent = parent
            self._mesh = mesh
            self._non_printing = non_printing

        def getParent(self):
            return self._parent

        def getMeshData(self):
            return self._mesh

        def callDecoration(self, name):
            if name == "isSliceable":
                return self._mesh is not None
            if name == "isGroup":
                return False
            if name == "isNonPrintingMesh":
                return self._non_printing
            if name == "getBuildPlateNumber":
                return 0
            raise AssertionError(name)

    class Scene:
        def __init__(self, root, nodes):
            self._root = root
            self._nodes = nodes

        def getRoot(self):
            return self._root

    class DummyDepthIterator:
        def __init__(self, root):
            self._root = root

        def __iter__(self):
            return iter([])

    class OneAtATimeIterator:
        def __init__(self, root):
            self._root = root

        def __iter__(self):
            return iter(self._root._one_at_a_time_nodes)

    scene_root = SceneRoot()
    parent = SliceNode("parent", scene_root, mesh = Mesh())
    intermediate = SliceNode("intermediate", parent, mesh = None)
    grandchild = SliceNode("grandchild", intermediate, mesh = Mesh())
    modifier = SliceNode("modifier", scene_root, mesh = Mesh(), non_printing = True)
    scene = Scene(scene_root, [scene_root, parent, intermediate, grandchild, modifier])
    scene_root._scene = scene
    scene_root._one_at_a_time_nodes = [parent]

    with patch("UM.Scene.Iterator.DepthFirstIterator.DepthFirstIterator", side_effect = lambda root: iter(scene._nodes)):
        groups = _cura_native_core.build_slice_object_groups(scene_root, 0, True, DummyDepthIterator, OneAtATimeIterator)

    assert groups == [[grandchild, parent, modifier]]


def test_native_slicing_vertex_payload_builder_matches_python_transform():
    vertices = numpy.array([[1.0, 2.0, 3.0], [4.0, 5.0, 6.0]], dtype = numpy.float32)
    rot_scale = numpy.identity(3, dtype = numpy.float32)
    translate = numpy.array([10.0, 20.0, 30.0], dtype = numpy.float32)
    indices = numpy.array([[1, 0]], dtype = numpy.int32)
    expected = vertices.dot(rot_scale)
    expected += translate
    expected[:, [1, 2]] = expected[:, [2, 1]]
    expected[:, 1] *= -1
    expected = numpy.take(expected, indices.flatten(), axis = 0)

    result = _cura_native_core.build_slicing_vertices(vertices, rot_scale, translate, indices)

    assert numpy.array_equal(result, expected)
    assert result.dtype == numpy.float32
    assert result.flags.c_contiguous
    assert result.shape == expected.shape
    assert result.nbytes == expected.shape[0] * 3 * 4


def test_native_slicing_vertex_payload_builder_rejects_invalid_indices():
    vertices = numpy.array([[1.0, 2.0, 3.0]], dtype = numpy.float32)

    with pytest.raises(IndexError):
        _cura_native_core.build_slicing_vertices(vertices, numpy.identity(3), numpy.zeros(3), numpy.array([2]))


def test_native_slicing_vertex_payload_builder_rejects_invalid_shapes():
    with pytest.raises(ValueError, match = "invalid slicing vertex inputs"):
        _cura_native_core.build_slicing_vertices(numpy.zeros((1, 4), dtype = numpy.float32), numpy.identity(3), numpy.zeros(3))

    with pytest.raises(ValueError, match = "invalid slicing vertex inputs"):
        _cura_native_core.build_slicing_vertices(numpy.zeros((1, 3), dtype = numpy.float32), numpy.identity(4), numpy.zeros(3))

    with pytest.raises(ValueError, match = "invalid slicing vertex inputs"):
        _cura_native_core.build_slicing_vertices(numpy.zeros((1, 3), dtype = numpy.float32), numpy.identity(3), numpy.zeros(4))


def test_native_ui_visibility_preset_order_matches_qml_contract():
    heavy = SettingVisibilityPreset(preset_id = "heavy", name = "Heavy", weight = 20)
    light_b = SettingVisibilityPreset(preset_id = "b", name = "B", weight = 10)
    light_a = SettingVisibilityPreset(preset_id = "a", name = "A", weight = 10)

    items = [heavy, light_b, light_a]
    sorted_items = _cura_native_core.sort_visibility_presets(items)
    assert [item.presetId for item in sorted_items] == ["a", "b", "heavy"]
    assert sorted_items == [light_a, light_b, heavy]


def test_native_network_discovery_state_schedules_and_starts_once():
    application = MagicMock()
    deferred_callback = MagicMock()
    local_start = MagicMock()
    cloud_start = MagicMock()

    state = _cura_native_core.create_network_discovery_state()

    assert _cura_native_core.request_network_discovery_start(state, application, deferred_callback) is True
    assert _cura_native_core.request_network_discovery_start(state, application, deferred_callback) is False
    application.callLater.assert_called_once_with(deferred_callback)

    assert _cura_native_core.run_network_discovery_deferred_start(state, local_start, cloud_start) is True
    assert _cura_native_core.run_network_discovery_deferred_start(state, local_start, cloud_start) is False
    local_start.assert_called_once_with()
    cloud_start.assert_called_once_with()


def test_native_network_discovery_state_restarts_and_resets():
    application = MagicMock()
    deferred_callback = MagicMock()
    local_start_discovery = MagicMock()
    local_start = MagicMock()
    cloud_start = MagicMock()
    local_stop = MagicMock()
    cloud_stop = MagicMock()

    state = _cura_native_core.create_network_discovery_state()

    assert _cura_native_core.start_network_discovery_now(state, local_start_discovery, local_start, cloud_start) is True
    local_start.assert_called_once_with()
    cloud_start.assert_called_once_with()
    local_start_discovery.assert_not_called()

    assert _cura_native_core.start_network_discovery_now(state, local_start_discovery, local_start, cloud_start) is True
    local_start_discovery.assert_called_once_with()

    _cura_native_core.stop_network_discovery(state, local_stop, cloud_stop)
    local_stop.assert_called_once_with()
    cloud_stop.assert_called_once_with()

    assert _cura_native_core.request_network_discovery_start(state, application, deferred_callback) is True
    application.callLater.assert_called_once_with(deferred_callback)


def test_native_plugin_api_event_bridge_and_wrapper_handles_are_real_surfaces():
    descriptor = _cura_native_core.plugin_api_descriptor()
    event = _cura_native_core.bridge_event("marketplace.packageChanged", {"node": 42})
    wrapper = _cura_native_core.wrap_native_handle("marketplace_package", 42)

    assert descriptor["abi"] == "cura.native.plugin.v1"
    assert descriptor["legacy_python_plugins_supported"] is True
    assert descriptor["new_surface_registration"] == "native_only"
    assert descriptor["new_surface_python_translation"] == "marketplace_translation"
    assert descriptor["capabilities"] == ("plugin_api_descriptor", "bridge_event", "wrap_native_handle")
    assert event["thread_affinity"] == "python_qt_main_thread"
    assert event["payload"] == {"node": 42}
    assert wrapper == {"kind": "marketplace_package", "id": 42, "owner": "native_core"}

    with pytest.raises(ValueError, match = "Marketplace plugin translation"):
        _cura_native_core.bridge_event("third_party.selectionChanged", {"node": 7})

    with pytest.raises(ValueError, match = "Marketplace plugin translation"):
        _cura_native_core.wrap_native_handle("third_party_scene_node", 7)


def test_native_plugin_entry_helpers_build_bundled_registration_maps():
    app = object()
    backend = object()
    um3_output_device = object()
    um3_action = object()
    usb_manager = object()

    with patch("plugins.CuraEngineBackend.CuraEngineBackend.CuraEngineBackend", return_value = backend) as backend_class, \
            patch("plugins.UM3NetworkPrinting.src.UM3OutputDevicePlugin.UM3OutputDevicePlugin", return_value = um3_output_device) as um3_class, \
            patch("plugins.UM3NetworkPrinting.src.UltimakerNetworkedPrinterAction.UltimakerNetworkedPrinterAction", return_value = um3_action) as um3_action_class, \
            patch("plugins.USBPrinting.USBPrinterOutputDeviceManager.USBPrinterOutputDeviceManager", return_value = usb_manager) as usb_class:
        assert _cura_native_core.plugin_entry_empty_metadata() == {}
        assert _cura_native_core.plugin_entry_register_cura_engine_backend(app) == {"backend": backend}
        assert _cura_native_core.plugin_entry_register_um3_network_printing(app) == {"output_device": um3_output_device, "machine_action": um3_action}
        assert _cura_native_core.plugin_entry_register_usb_printing(app) == {"output_device": usb_manager}

    backend_class.assert_called_once_with()
    um3_class.assert_called_once_with()
    um3_action_class.assert_called_once_with()
    usb_class.assert_called_once_with(app)


def test_native_stage_view_and_post_processing_entry_helpers_match_python_contracts():
    app = object()
    stage = object()
    view = object()
    extension = object()

    with patch.object(PrepareStagePluginModule.i18n_catalog, "i18nc", return_value = "Prepare") as prepare_translate, \
            patch.object(SolidViewPluginModule.i18n_catalog, "i18nc", return_value = "Solid view") as solid_translate, \
            patch("plugins.PrepareStage.PrepareStage.PrepareStage", return_value = stage) as stage_class, \
            patch("plugins.SolidView.SolidView.SolidView", return_value = view) as view_class, \
            patch("plugins.PostProcessingPlugin.PostProcessingPlugin.PostProcessingPlugin", return_value = extension) as extension_class:
        assert _cura_native_core.plugin_entry_prepare_stage_metadata() == {"stage": {"name": "Prepare", "weight": 10}}
        assert _cura_native_core.plugin_entry_register_prepare_stage(app) == {"stage": stage}
        assert _cura_native_core.plugin_entry_solid_view_metadata() == {"view": {"name": "Solid view", "weight": 0, "visible": False}}
        assert _cura_native_core.plugin_entry_register_solid_view(app) == {"view": view}
        assert _cura_native_core.plugin_entry_register_post_processing_plugin(app) == {"extension": extension}

    prepare_translate.assert_called_once_with("@item:inmenu", "Prepare")
    solid_translate.assert_called_once_with("@item:inmenu", "Solid view")
    stage_class.assert_called_once_with()
    view_class.assert_called_once_with()
    extension_class.assert_called_once_with()


def test_native_profile_reader_writer_and_gcode_entry_helpers_match_python_contracts():
    app = object()
    profile_reader = object()
    profile_writer = object()
    mesh_writer = object()

    with patch.object(CuraProfileReaderPluginModule.catalog, "i18nc", return_value = "Cura Profile") as reader_translate, \
            patch.object(CuraProfileWriterPluginModule.catalog, "i18nc", return_value = "Cura Profile") as writer_translate, \
            patch.object(GCodeWriterPluginModule.catalog, "i18nc", return_value = "G-code File") as gcode_translate, \
            patch("plugins.CuraProfileReader.CuraProfileReader.CuraProfileReader", return_value = profile_reader) as reader_class, \
            patch("plugins.CuraProfileWriter.CuraProfileWriter.CuraProfileWriter", return_value = profile_writer) as writer_class, \
            patch("plugins.GCodeWriter.GCodeWriter.GCodeWriter", return_value = mesh_writer) as mesh_writer_class:
        assert _cura_native_core.plugin_entry_profile_reader_metadata() == {"profile_reader": [{"extension": "curaprofile", "description": "Cura Profile"}]}
        assert _cura_native_core.plugin_entry_register_cura_profile_reader(app) == {"profile_reader": profile_reader}
        assert _cura_native_core.plugin_entry_profile_writer_metadata() == {"profile_writer": [{"extension": "curaprofile", "description": "Cura Profile"}]}
        assert _cura_native_core.plugin_entry_register_cura_profile_writer(app) == {"profile_writer": profile_writer}
        metadata = _cura_native_core.plugin_entry_gcode_writer_metadata()
        assert metadata["mesh_writer"]["output"][0]["extension"] == "gcode"
        assert metadata["mesh_writer"]["output"][0]["description"] == "G-code File"
        assert metadata["mesh_writer"]["output"][0]["mime_type"] == "text/x-gcode"
        assert metadata["mesh_writer"]["output"][0]["mode"] == GCodeWriterPluginModule.GCodeWriter.GCodeWriter.OutputMode.TextMode
        assert _cura_native_core.plugin_entry_register_gcode_writer(app) == {"mesh_writer": mesh_writer}

    reader_translate.assert_called_once_with("@item:inlistbox", "Cura Profile")
    writer_translate.assert_called_once_with("@item:inlistbox", "Cura Profile")
    gcode_translate.assert_called_once_with("@item:inlistbox", "G-code File")
    reader_class.assert_called_once_with()
    writer_class.assert_called_once_with()
    mesh_writer_class.assert_called_once_with()


def test_native_preview_monitor_and_xray_entry_helpers_match_python_contracts():
    app = object()
    preview_stage = object()
    monitor_stage = object()
    xray_view = object()

    with patch.object(PreviewStagePluginModule.i18n_catalog, "i18nc", return_value = "Preview") as preview_translate, \
            patch.object(MonitorStagePluginModule.i18n_catalog, "i18nc", return_value = "Monitor") as monitor_translate, \
            patch.object(XRayViewPluginModule.catalog, "i18nc", return_value = "X-Ray view") as xray_translate, \
            patch("plugins.PreviewStage.PreviewStage.PreviewStage", return_value = preview_stage) as preview_class, \
            patch("plugins.MonitorStage.MonitorStage.MonitorStage", return_value = monitor_stage) as monitor_class, \
            patch("plugins.XRayView.XRayView.XRayView", return_value = xray_view) as xray_class:
        assert _cura_native_core.plugin_entry_preview_stage_metadata() == {"stage": {"name": "Preview", "weight": 20}}
        assert _cura_native_core.plugin_entry_register_preview_stage(app) == {"stage": preview_stage}
        assert _cura_native_core.plugin_entry_monitor_stage_metadata() == {"stage": {"name": "Monitor", "weight": 30}}
        assert _cura_native_core.plugin_entry_register_monitor_stage(app) == {"stage": monitor_stage}
        assert _cura_native_core.plugin_entry_xray_view_metadata() == {"view": {"name": "X-Ray view", "weight": 1}}
        assert _cura_native_core.plugin_entry_register_xray_view(app) == {"view": xray_view}

    preview_translate.assert_called_once_with("@item:inmenu", "Preview")
    monitor_translate.assert_called_once_with("@item:inmenu", "Monitor")
    xray_translate.assert_called_once_with("@item:inlistbox", "X-Ray view")
    preview_class.assert_called_once_with(app)
    monitor_class.assert_called_once_with()
    xray_class.assert_called_once_with()


def test_native_cura_drive_firmware_update_checker_and_sentry_logger_entry_helpers_match_python_contracts():
    app = object()
    drive_extension = object()
    firmware_checker = object()
    sentry_logger = object()
    fake_drive_extension_class = MagicMock(return_value = drive_extension)
    fake_firmware_checker_class = MagicMock(return_value = firmware_checker)
    fake_sentry_logger_class = MagicMock(return_value = sentry_logger)
    fake_drive_module = type(sys)("plugins.CuraDrive.src.DrivePluginExtension")
    fake_drive_module.DrivePluginExtension = fake_drive_extension_class
    fake_firmware_module = type(sys)("plugins.FirmwareUpdateChecker.FirmwareUpdateChecker")
    fake_firmware_module.FirmwareUpdateChecker = fake_firmware_checker_class
    fake_sentry_logger_module = type(sys)("plugins.SentryLogger.SentryLogger")
    fake_sentry_logger_module.SentryLogger = fake_sentry_logger_class

    with patch.dict(sys.modules, {
        "plugins.CuraDrive.src.DrivePluginExtension": fake_drive_module,
        "plugins.FirmwareUpdateChecker.FirmwareUpdateChecker": fake_firmware_module,
        "plugins.SentryLogger.SentryLogger": fake_sentry_logger_module,
    }):
        assert _cura_native_core.plugin_entry_empty_metadata() == {}
        assert CuraDrivePluginModule.getMetaData() == {}
        assert FirmwareUpdateCheckerPluginModule.getMetaData() == {}
        assert SentryLoggerPluginModule.getMetaData() == {}
        assert _cura_native_core.plugin_entry_register_cura_drive(app) == {"extension": drive_extension}
        assert _cura_native_core.plugin_entry_register_firmware_update_checker(app) == {"extension": firmware_checker}

        with patch.object(SentryLoggerPluginModule, "has_sentry", False):
            assert _cura_native_core.plugin_entry_register_sentry_logger(app) == {}

        with patch.object(SentryLoggerPluginModule, "has_sentry", True):
            assert _cura_native_core.plugin_entry_register_sentry_logger(app) == {"logger": sentry_logger}

    fake_drive_extension_class.assert_called_once_with()
    fake_firmware_checker_class.assert_called_once_with()
    fake_sentry_logger_class.assert_called_once_with()


def test_native_marketplace_removable_drive_and_3dconnexion_entry_helpers_match_python_contracts():
    app = MagicMock()
    sync = object()
    marketplace = object()
    windows_plugin = object()
    osx_plugin = object()
    linux_plugin = object()
    navlib_tool = object()
    fake_sync_class = MagicMock(return_value = sync)
    fake_marketplace_class = MagicMock(return_value = marketplace)
    fake_windows_plugin_class = MagicMock(return_value = windows_plugin)
    fake_osx_plugin_class = MagicMock(return_value = osx_plugin)
    fake_linux_plugin_class = MagicMock(return_value = linux_plugin)
    fake_navlib_class = MagicMock(return_value = navlib_tool)
    fake_sync_module = type(sys)("plugins.Marketplace.CloudSync.SyncOrchestrator")
    fake_sync_module.SyncOrchestrator = fake_sync_class
    fake_marketplace_module = type(sys)("plugins.Marketplace.Marketplace")
    fake_marketplace_module.Marketplace = fake_marketplace_class
    fake_windows_module = type(sys)("plugins.RemovableDriveOutputDevice.WindowsRemovableDrivePlugin")
    fake_windows_module.WindowsRemovableDrivePlugin = fake_windows_plugin_class
    fake_osx_module = type(sys)("plugins.RemovableDriveOutputDevice.OSXRemovableDrivePlugin")
    fake_osx_module.OSXRemovableDrivePlugin = fake_osx_plugin_class
    fake_linux_module = type(sys)("plugins.RemovableDriveOutputDevice.LinuxRemovableDrivePlugin")
    fake_linux_module.LinuxRemovableDrivePlugin = fake_linux_plugin_class
    fake_navlib_module = type(sys)("plugins.3DConnexion.NavlibClient")
    fake_navlib_module.NavlibClient = fake_navlib_class
    scene = object()
    renderer = object()
    app.getController.return_value.getScene.return_value = scene
    app.getRenderer.return_value = renderer

    with patch.dict(sys.modules, {
        "plugins.Marketplace.CloudSync.SyncOrchestrator": fake_sync_module,
        "plugins.Marketplace.Marketplace": fake_marketplace_module,
        "plugins.RemovableDriveOutputDevice.WindowsRemovableDrivePlugin": fake_windows_module,
        "plugins.RemovableDriveOutputDevice.OSXRemovableDrivePlugin": fake_osx_module,
        "plugins.RemovableDriveOutputDevice.LinuxRemovableDrivePlugin": fake_linux_module,
        "plugins.3DConnexion.NavlibClient": fake_navlib_module,
    }):
        assert MarketplacePluginModule.getMetaData() == {}
        assert MarketplacePluginModule.register(app) == {"extension": [sync, marketplace]}

        with patch("UM.Platform.Platform.isWindows", return_value = True), \
                patch("UM.Platform.Platform.isOSX", return_value = False), \
                patch("UM.Platform.Platform.isLinux", return_value = False):
            assert RemovableDriveOutputDevicePluginModule.getMetaData() == {}
            assert _cura_native_core.plugin_entry_register_removable_drive_output_device(app) == {"output_device": windows_plugin}

        with patch("UM.Platform.Platform.isWindows", return_value = False), \
                patch("UM.Platform.Platform.isOSX", return_value = True), \
                patch("UM.Platform.Platform.isLinux", return_value = False):
            assert _cura_native_core.plugin_entry_register_removable_drive_output_device(app) == {"output_device": osx_plugin}

        with patch("UM.Platform.Platform.isWindows", return_value = False), \
                patch("UM.Platform.Platform.isOSX", return_value = False), \
                patch("UM.Platform.Platform.isLinux", return_value = True):
            assert _cura_native_core.plugin_entry_register_removable_drive_output_device(app) == {"output_device": linux_plugin}

        with patch("UM.Platform.Platform.isWindows", return_value = False), \
                patch("UM.Platform.Platform.isOSX", return_value = False), \
                patch("UM.Platform.Platform.isLinux", return_value = False), \
                patch("UM.Logger.Logger.log") as removable_logger:
            assert _cura_native_core.plugin_entry_register_removable_drive_output_device(app) == {}
            removable_logger.assert_called_once_with("e", "Unsupported system, thus no removable device hotplugging support available.")

        assert ThreeDConnexionPluginModule.getMetaData() == {"tool": {"visible": False}}
        with patch("UM.Logger.Logger.warning") as warning_logger:
            assert _cura_native_core.plugin_entry_register_3dconnexion(app) == {"tool": navlib_tool}
            warning_logger.assert_not_called()

        with patch("UM.Logger.Logger.warning") as warning_logger:
            fake_navlib_class.side_effect = RuntimeError("navlib boom")
            assert _cura_native_core.plugin_entry_register_3dconnexion(app) == {}
            warning_logger.assert_called_once_with("Unable to load 3Dconnexion library: navlib boom")

    fake_sync_class.assert_called_once_with(app)
    fake_marketplace_class.assert_called_once_with()
    fake_windows_plugin_class.assert_called_once_with()
    fake_osx_plugin_class.assert_called_once_with()
    fake_linux_plugin_class.assert_called_once_with()
    fake_navlib_class.assert_any_call(scene, renderer)


def test_native_digital_library_simulation_view_and_3mf_writer_entry_helpers_match_python_contracts():
    app = object()
    controller = object()
    file_provider = object()
    output_device = object()
    simulation_view = MagicMock()
    simulation_view.getProxy = object()
    mesh_writer = object()
    workspace_writer = object()
    writer_binary_mode = object()
    workspace_binary_mode = object()
    settings_export_group_class = object()
    proxy_class = object()
    fake_controller_class = MagicMock(return_value = controller)
    fake_file_provider_class = MagicMock(return_value = file_provider)
    fake_output_device_class = MagicMock(return_value = output_device)
    fake_simulation_view_class = MagicMock(return_value = simulation_view)
    fake_mesh_writer_class = MagicMock(return_value = mesh_writer)
    fake_workspace_writer_class = MagicMock(return_value = workspace_writer)
    fake_mesh_writer_class.OutputMode = type("OutputMode", (), {"BinaryMode": writer_binary_mode})
    fake_workspace_writer_class.OutputMode = type("OutputMode", (), {"BinaryMode": workspace_binary_mode})
    fake_controller_module = type(sys)("plugins.DigitalLibrary.src.DigitalFactoryController")
    fake_controller_module.DigitalFactoryController = fake_controller_class
    fake_file_provider_module = type(sys)("plugins.DigitalLibrary.src.DigitalFactoryFileProvider")
    fake_file_provider_module.DigitalFactoryFileProvider = fake_file_provider_class
    fake_output_device_module = type(sys)("plugins.DigitalLibrary.src.DigitalFactoryOutputDevicePlugin")
    fake_output_device_module.DigitalFactoryOutputDevicePlugin = fake_output_device_class
    fake_simulation_view_module = type(sys)("plugins.SimulationView.SimulationView")
    fake_simulation_view_module.SimulationView = fake_simulation_view_class
    fake_simulation_proxy_module = type(sys)("plugins.SimulationView.SimulationViewProxy")
    fake_simulation_proxy_module.SimulationViewProxy = proxy_class
    fake_three_mf_writer_module = type(sys)("plugins.3MFWriter.ThreeMFWriter")
    fake_three_mf_writer_module.ThreeMFWriter = fake_mesh_writer_class
    fake_three_mf_workspace_writer_module = type(sys)("plugins.3MFWriter.ThreeMFWorkspaceWriter")
    fake_three_mf_workspace_writer_module.ThreeMFWorkspaceWriter = fake_workspace_writer_class
    fake_settings_export_group_module = type(sys)("plugins.3MFWriter.SettingsExportGroup")
    fake_settings_export_group_module.SettingsExportGroup = settings_export_group_class

    with patch.dict(sys.modules, {
        "plugins.DigitalLibrary.src.DigitalFactoryController": fake_controller_module,
        "plugins.DigitalLibrary.src.DigitalFactoryFileProvider": fake_file_provider_module,
        "plugins.DigitalLibrary.src.DigitalFactoryOutputDevicePlugin": fake_output_device_module,
        "plugins.SimulationView.SimulationView": fake_simulation_view_module,
        "plugins.SimulationView.SimulationViewProxy": fake_simulation_proxy_module,
        "plugins.3MFWriter.ThreeMFWriter": fake_three_mf_writer_module,
        "plugins.3MFWriter.ThreeMFWorkspaceWriter": fake_three_mf_workspace_writer_module,
        "plugins.3MFWriter.SettingsExportGroup": fake_settings_export_group_module,
        "3MFWriter.ThreeMFWriter": fake_three_mf_writer_module,
    }), \
            patch.object(SimulationViewPluginModule.catalog, "i18nc", return_value = "Layer view") as simulation_translate, \
            patch.object(ThreeMFWriterPluginModule.i18n_catalog, "i18nc", side_effect = ["3MF file", "Cura Project 3MF file", "Universal Cura Project"]) as three_mf_translate, \
            patch("PyQt6.QtQml.qmlRegisterSingletonType") as register_singleton_type, \
            patch("PyQt6.QtQml.qmlRegisterType") as register_type, \
            patch.object(ThreeMFWriterPluginModule, "threemf_writer_was_imported", True):
        assert DigitalLibraryPluginModule.getMetaData() == {}
        assert _cura_native_core.plugin_entry_register_digital_library(app) == {"file_provider": file_provider, "output_device": output_device}
        assert SimulationViewPluginModule.getMetaData() == {"view": {"name": "Layer view", "weight": 0}}
        assert _cura_native_core.plugin_entry_register_simulation_view(app) == {"view": simulation_view}
        metadata = _cura_native_core.plugin_entry_3mf_writer_metadata()
        assert metadata["mesh_writer"]["output"][0]["extension"] == "3mf"
        assert metadata["mesh_writer"]["output"][0]["description"] == "3MF file"
        assert metadata["mesh_writer"]["output"][0]["mode"] is writer_binary_mode
        assert metadata["workspace_writer"]["output"][0]["description"] == "Cura Project 3MF file"
        assert metadata["workspace_writer"]["output"][1]["description"] == "Universal Cura Project"
        assert metadata["workspace_writer"]["output"][0]["mode"] is workspace_binary_mode
        assert _cura_native_core.plugin_entry_register_3mf_writer(app) == {"mesh_writer": mesh_writer, "workspace_writer": workspace_writer}

    fake_controller_class.assert_called_once_with(app)
    fake_file_provider_class.assert_called_once_with(controller)
    fake_output_device_class.assert_called_once_with(controller)
    simulation_translate.assert_called_once_with("@item:inlistbox", "Layer view")
    register_singleton_type.assert_called_once_with(proxy_class, "UM", 1, 0, simulation_view.getProxy, "SimulationView")
    assert three_mf_translate.call_count == 3
    register_type.assert_called_once_with(settings_export_group_class, "ThreeMFWriter", 1, 0, "SettingsExportGroup")
    fake_simulation_view_class.assert_called_once_with()
    fake_mesh_writer_class.assert_called_once_with()
    fake_workspace_writer_class.assert_called_once_with()

    with patch.object(ThreeMFWriterPluginModule, "threemf_writer_was_imported", False):
        assert _cura_native_core.plugin_entry_3mf_writer_metadata() == {}


def _block_repo_style_plugin_modules(*module_names):
    return {module_name: None for module_name in module_names}


def test_native_entry_helpers_support_plugin_registry_module_names():
    app = object()
    drive_extension = object()
    backend = object()
    um3_output_device = object()
    um3_action = object()
    usb_manager = object()
    mesh_writer = object()
    workspace_writer = object()
    writer_binary_mode = object()
    workspace_binary_mode = object()
    settings_export_group_class = object()
    fake_drive_extension_class = MagicMock(return_value = drive_extension)
    fake_backend_class = MagicMock(return_value = backend)
    fake_um3_output_device_class = MagicMock(return_value = um3_output_device)
    fake_um3_action_class = MagicMock(return_value = um3_action)
    fake_usb_manager_class = MagicMock(return_value = usb_manager)
    fake_mesh_writer_class = MagicMock(return_value = mesh_writer)
    fake_workspace_writer_class = MagicMock(return_value = workspace_writer)
    fake_mesh_writer_class.OutputMode = type("OutputMode", (), {"BinaryMode": writer_binary_mode})
    fake_workspace_writer_class.OutputMode = type("OutputMode", (), {"BinaryMode": workspace_binary_mode})

    fake_drive_root_module = type(sys)("CuraDrive")
    fake_drive_root_module.__path__ = []
    fake_drive_src_module = type(sys)("CuraDrive.src")
    fake_drive_src_module.__path__ = []
    fake_drive_module = type(sys)("CuraDrive.src.DrivePluginExtension")
    fake_drive_module.DrivePluginExtension = fake_drive_extension_class

    fake_backend_root_module = type(sys)("CuraEngineBackend")
    fake_backend_root_module.__path__ = []
    fake_backend_module = type(sys)("CuraEngineBackend.CuraEngineBackend")
    fake_backend_module.CuraEngineBackend = fake_backend_class

    fake_um3_root_module = type(sys)("UM3NetworkPrinting")
    fake_um3_root_module.__path__ = []
    fake_um3_src_module = type(sys)("UM3NetworkPrinting.src")
    fake_um3_src_module.__path__ = []
    fake_um3_output_device_module = type(sys)("UM3NetworkPrinting.src.UM3OutputDevicePlugin")
    fake_um3_output_device_module.UM3OutputDevicePlugin = fake_um3_output_device_class
    fake_um3_action_module = type(sys)("UM3NetworkPrinting.src.UltimakerNetworkedPrinterAction")
    fake_um3_action_module.UltimakerNetworkedPrinterAction = fake_um3_action_class

    fake_usb_root_module = type(sys)("USBPrinting")
    fake_usb_root_module.__path__ = []
    fake_usb_module = type(sys)("USBPrinting.USBPrinterOutputDeviceManager")
    fake_usb_module.USBPrinterOutputDeviceManager = fake_usb_manager_class

    fake_three_mf_root_module = type(sys)("3MFWriter")
    fake_three_mf_root_module.__path__ = []
    fake_three_mf_root_module.threemf_writer_was_imported = True
    fake_three_mf_root_module.i18n_catalog = MagicMock()
    fake_three_mf_root_module.i18n_catalog.i18nc.side_effect = ["3MF file", "Cura Project 3MF file", "Universal Cura Project"]
    fake_three_mf_writer_module = type(sys)("3MFWriter.ThreeMFWriter")
    fake_three_mf_writer_module.ThreeMFWriter = fake_mesh_writer_class
    fake_three_mf_workspace_writer_module = type(sys)("3MFWriter.ThreeMFWorkspaceWriter")
    fake_three_mf_workspace_writer_module.ThreeMFWorkspaceWriter = fake_workspace_writer_class
    fake_settings_export_group_module = type(sys)("3MFWriter.SettingsExportGroup")
    fake_settings_export_group_module.SettingsExportGroup = settings_export_group_class

    with patch.dict(sys.modules, {
        "CuraDrive": fake_drive_root_module,
        "CuraDrive.src": fake_drive_src_module,
        "CuraDrive.src.DrivePluginExtension": fake_drive_module,
        "CuraEngineBackend": fake_backend_root_module,
        "CuraEngineBackend.CuraEngineBackend": fake_backend_module,
        "UM3NetworkPrinting": fake_um3_root_module,
        "UM3NetworkPrinting.src": fake_um3_src_module,
        "UM3NetworkPrinting.src.UM3OutputDevicePlugin": fake_um3_output_device_module,
        "UM3NetworkPrinting.src.UltimakerNetworkedPrinterAction": fake_um3_action_module,
        "USBPrinting": fake_usb_root_module,
        "USBPrinting.USBPrinterOutputDeviceManager": fake_usb_module,
        "3MFWriter": fake_three_mf_root_module,
        "3MFWriter.ThreeMFWriter": fake_three_mf_writer_module,
        "3MFWriter.ThreeMFWorkspaceWriter": fake_three_mf_workspace_writer_module,
        "3MFWriter.SettingsExportGroup": fake_settings_export_group_module,
        "VersionUpgrade21to22": VersionUpgrade21to22PluginModule,
        **_block_repo_style_plugin_modules(
            "plugins.CuraDrive.src.DrivePluginExtension",
            "plugins.CuraEngineBackend.CuraEngineBackend",
            "plugins.UM3NetworkPrinting.src.UM3OutputDevicePlugin",
            "plugins.UM3NetworkPrinting.src.UltimakerNetworkedPrinterAction",
            "plugins.USBPrinting.USBPrinterOutputDeviceManager",
            "plugins.3MFWriter",
            "plugins.3MFWriter.ThreeMFWriter",
            "plugins.3MFWriter.ThreeMFWorkspaceWriter",
            "plugins.3MFWriter.SettingsExportGroup",
            "plugins.VersionUpgrade.VersionUpgrade21to22",
        ),
    }), patch("PyQt6.QtQml.qmlRegisterType") as register_type:
        assert _cura_native_core.plugin_entry_register_cura_drive(app) == {"extension": drive_extension}
        assert _cura_native_core.plugin_entry_register_cura_engine_backend(app) == {"backend": backend}
        assert _cura_native_core.plugin_entry_register_um3_network_printing(app) == {"output_device": um3_output_device, "machine_action": um3_action}
        assert _cura_native_core.plugin_entry_register_usb_printing(app) == {"output_device": usb_manager}

        metadata = _cura_native_core.plugin_entry_3mf_writer_metadata()
        assert metadata["mesh_writer"]["output"][0]["description"] == "3MF file"
        assert metadata["mesh_writer"]["output"][0]["mode"] is writer_binary_mode
        assert metadata["workspace_writer"]["output"][0]["description"] == "Cura Project 3MF file"
        assert metadata["workspace_writer"]["output"][1]["description"] == "Universal Cura Project"
        assert metadata["workspace_writer"]["output"][0]["mode"] is workspace_binary_mode
        assert _cura_native_core.plugin_entry_register_3mf_writer(app) == {"mesh_writer": mesh_writer, "workspace_writer": workspace_writer}

        version_upgrade_metadata = _cura_native_core.plugin_entry_version_upgrade_21_to_22_metadata()
        assert version_upgrade_metadata["sources"]["user"]["location"] == {"./user"}
        assert _cura_native_core.plugin_entry_register_version_upgrade_21_to_22(app) == {"version_upgrade": VersionUpgrade21to22PluginModule.upgrade}

    fake_drive_extension_class.assert_called_once_with()
    fake_backend_class.assert_called_once_with()
    fake_um3_output_device_class.assert_called_once_with()
    fake_um3_action_class.assert_called_once_with()
    fake_usb_manager_class.assert_called_once_with(app)
    fake_mesh_writer_class.assert_called_once_with()
    fake_workspace_writer_class.assert_called_once_with()
    register_type.assert_called_once_with(settings_export_group_class, "ThreeMFWriter", 1, 0, "SettingsExportGroup")


def test_native_runtime_helpers_support_plugin_registry_module_names():
    class FakeProgressMessage:
        pass

    scene = object()
    layers = [object()]
    progress_message = FakeProgressMessage()
    application = MagicMock()
    application.getController.return_value.getScene.return_value = scene

    fake_backend_root_module = type(sys)("CuraEngineBackend")
    fake_backend_root_module.__path__ = []
    fake_process_layers_module = type(sys)("CuraEngineBackend.ProcessSlicedLayersJob")
    fake_process_layers_module.Application = type("Application", (), {"getInstance": MagicMock(return_value = application)})
    fake_process_layers_module.Message = MagicMock(return_value = progress_message)
    fake_process_layers_module.catalog = MagicMock()
    fake_process_layers_module.catalog.i18nc.return_value = "Processing Layers"

    with patch.dict(sys.modules, {
        "CuraEngineBackend": fake_backend_root_module,
        "CuraEngineBackend.ProcessSlicedLayersJob": fake_process_layers_module,
        **_block_repo_style_plugin_modules("plugins.CuraEngineBackend.ProcessSlicedLayersJob"),
    }):
        job = type("JobShell", (), {})()
        _cura_native_core.process_sliced_layers_job_initialize(job, layers)

    assert job._layers is layers
    assert job._scene is scene
    fake_process_layers_module.Application.getInstance.assert_called_once_with()
    fake_process_layers_module.Message.assert_called_once()
    fake_process_layers_module.catalog.i18nc.assert_called_once_with("@info:status", "Processing Layers")


def test_native_version_upgrade_21_to_22_entry_helpers_match_python_contracts():
    app = object()
    metadata = _cura_native_core.plugin_entry_version_upgrade_21_to_22_metadata()

    assert metadata["version_upgrade"][("profile", 1000000)][0] == "quality"
    assert metadata["version_upgrade"][("machine_instance", 1000000)][0] == "machine_stack"
    assert metadata["version_upgrade"][("preferences", 2000000)][0] == "preferences"
    assert metadata["sources"]["profile"]["location"] == {"./profiles", "./instance_profiles"}
    assert metadata["sources"]["machine_instance"]["location"] == {"./machine_instances"}
    assert metadata["sources"]["preferences"]["location"] == {"."}
    assert metadata["sources"]["user"]["location"] == {"./user"}
    assert _cura_native_core.plugin_entry_register_version_upgrade_21_to_22(app) == {"version_upgrade": VersionUpgrade21to22PluginModule.upgrade}


def test_native_version_upgrade_22_to_27_entry_helpers_match_python_contracts():
    app = object()

    metadata_22_to_24 = _cura_native_core.plugin_entry_version_upgrade_22_to_24_metadata()
    assert metadata_22_to_24["version_upgrade"][("machine_instance", 2000000)][0] == "machine_stack"
    assert metadata_22_to_24["version_upgrade"][("extruder_train", 2000000)][0] == "extruder_train"
    assert metadata_22_to_24["version_upgrade"][("preferences", 3000000)][0] == "preferences"
    assert metadata_22_to_24["version_upgrade"][("quality", 2000000)][0] == "quality_changes"
    assert metadata_22_to_24["sources"]["machine_stack"]["location"] == {"./machine_instances"}
    assert metadata_22_to_24["sources"]["extruder_train"]["location"] == {"./extruders"}
    assert _cura_native_core.plugin_entry_register_version_upgrade_22_to_24(app) == {"version_upgrade": VersionUpgrade22to24PluginModule.upgrade}

    metadata_25_to_26 = _cura_native_core.plugin_entry_version_upgrade_25_to_26_metadata()
    assert metadata_25_to_26["version_upgrade"][("preferences", 4000000)][0] == "preferences"
    assert metadata_25_to_26["version_upgrade"][("quality_changes", 2000000)][0] == "quality_changes"
    assert metadata_25_to_26["version_upgrade"][("user", 2000000)][0] == "user"
    assert metadata_25_to_26["version_upgrade"][("definition_changes", 2000000)][0] == "definition_changes"
    assert metadata_25_to_26["version_upgrade"][("machine_stack", 3000000)][0] == "machine_stack"
    assert metadata_25_to_26["sources"]["quality_changes"]["location"] == {"./quality"}
    assert metadata_25_to_26["sources"]["preferences"]["location"] == {"."}
    assert metadata_25_to_26["sources"]["user"]["location"] == {"./user"}
    assert metadata_25_to_26["sources"]["definition_changes"]["location"] == {"./machine_instances"}
    assert metadata_25_to_26["sources"]["machine_stack"]["location"] == {"./machine_instances"}
    assert _cura_native_core.plugin_entry_register_version_upgrade_25_to_26(app) == {"version_upgrade": VersionUpgrade25to26PluginModule.upgrade}

    metadata_26_to_27 = _cura_native_core.plugin_entry_version_upgrade_26_to_27_metadata()
    assert metadata_26_to_27["version_upgrade"][("machine_stack", 3000001)][0] == "machine_stack"
    assert metadata_26_to_27["version_upgrade"][("extruder_train", 3000000)][0] == "extruder_train"
    assert metadata_26_to_27["version_upgrade"][("preferences", 4000001)][0] == "preferences"
    assert metadata_26_to_27["version_upgrade"][("quality_changes", 2000001)][0] == "quality_changes"
    assert metadata_26_to_27["version_upgrade"][("user", 2000001)][0] == "user"
    assert metadata_26_to_27["version_upgrade"][("definition_changes", 2000001)][0] == "definition_changes"
    assert metadata_26_to_27["version_upgrade"][("variant", 2000000)][0] == "variant"
    assert metadata_26_to_27["sources"]["machine_stack"]["location"] == {"./machine_instances"}
    assert metadata_26_to_27["sources"]["extruder_train"]["location"] == {"./extruders"}
    assert metadata_26_to_27["sources"]["preferences"]["location"] == {"."}
    assert metadata_26_to_27["sources"]["quality_changes"]["location"] == {"./quality"}
    assert metadata_26_to_27["sources"]["user"]["location"] == {"./user"}
    assert metadata_26_to_27["sources"]["definition_changes"]["location"] == {"./definition_changes"}
    assert metadata_26_to_27["sources"]["variant"]["location"] == {"./variants"}
    assert _cura_native_core.plugin_entry_register_version_upgrade_26_to_27(app) == {"version_upgrade": VersionUpgrade26to27PluginModule.upgrade}


def test_native_version_upgrade_27_to_33_entry_helpers_match_python_contracts():
    app = object()

    metadata_27_to_30 = _cura_native_core.plugin_entry_version_upgrade_27_to_30_metadata()
    assert metadata_27_to_30["version_upgrade"][("preferences", 4000002)][0] == "preferences"
    assert metadata_27_to_30["version_upgrade"][("machine_stack", 3000002)][0] == "machine_stack"
    assert metadata_27_to_30["version_upgrade"][("extruder_train", 3000002)][0] == "extruder_train"
    assert metadata_27_to_30["version_upgrade"][("quality_changes", 2000002)][0] == "quality_changes"
    assert metadata_27_to_30["version_upgrade"][("user", 2000002)][0] == "user"
    assert metadata_27_to_30["version_upgrade"][("definition_changes", 2000002)][0] == "definition_changes"
    assert metadata_27_to_30["version_upgrade"][("variant", 2000002)][0] == "variant"
    assert metadata_27_to_30["sources"]["preferences"]["location"] == {"."}
    assert metadata_27_to_30["sources"]["machine_stack"]["location"] == {"./machine_instances"}
    assert metadata_27_to_30["sources"]["extruder_train"]["location"] == {"./extruders"}
    assert metadata_27_to_30["sources"]["quality_changes"]["location"] == {"./quality"}
    assert metadata_27_to_30["sources"]["user"]["location"] == {"./user"}
    assert metadata_27_to_30["sources"]["definition_changes"]["location"] == {"./definition_changes"}
    assert metadata_27_to_30["sources"]["variant"]["location"] == {"./variants"}
    assert _cura_native_core.plugin_entry_register_version_upgrade_27_to_30(app) == {"version_upgrade": VersionUpgrade27to30PluginModule.upgrade}

    metadata_30_to_31 = _cura_native_core.plugin_entry_version_upgrade_30_to_31_metadata()
    assert metadata_30_to_31["version_upgrade"][("preferences", 5000003)][0] == "preferences"
    assert metadata_30_to_31["version_upgrade"][("machine_stack", 3000003)][0] == "machine_stack"
    assert metadata_30_to_31["version_upgrade"][("extruder_train", 3000003)][0] == "extruder_train"
    assert metadata_30_to_31["version_upgrade"][("quality_changes", 2000003)][0] == "quality_changes"
    assert metadata_30_to_31["version_upgrade"][("user", 2000003)][0] == "user"
    assert metadata_30_to_31["version_upgrade"][("definition_changes", 2000003)][0] == "definition_changes"
    assert metadata_30_to_31["version_upgrade"][("variant", 2000003)][0] == "variant"
    assert metadata_30_to_31["sources"]["preferences"]["location"] == {"."}
    assert metadata_30_to_31["sources"]["machine_stack"]["location"] == {"./machine_instances"}
    assert metadata_30_to_31["sources"]["extruder_train"]["location"] == {"./extruders"}
    assert metadata_30_to_31["sources"]["quality"]["location"] == {"./quality"}
    assert metadata_30_to_31["sources"]["quality_changes"]["location"] == {"./quality"}
    assert metadata_30_to_31["sources"]["user"]["location"] == {"./user"}
    assert metadata_30_to_31["sources"]["definition_changes"]["location"] == {"./definition_changes"}
    assert metadata_30_to_31["sources"]["variant"]["location"] == {"./variants"}
    assert _cura_native_core.plugin_entry_register_version_upgrade_30_to_31(app) == {"version_upgrade": VersionUpgrade30to31PluginModule.upgrade}

    metadata_32_to_33 = _cura_native_core.plugin_entry_version_upgrade_32_to_33_metadata()
    assert metadata_32_to_33["version_upgrade"][("preferences", 5000004)][0] == "preferences"
    assert metadata_32_to_33["version_upgrade"][("machine_stack", 3000004)][0] == "machine_stack"
    assert metadata_32_to_33["version_upgrade"][("extruder_train", 3000004)][0] == "extruder_train"
    assert metadata_32_to_33["version_upgrade"][("definition_changes", 2000004)][0] == "definition_changes"
    assert metadata_32_to_33["version_upgrade"][("quality_changes", 2000004)][0] == "quality_changes"
    assert metadata_32_to_33["version_upgrade"][("user", 2000004)][0] == "user"
    assert metadata_32_to_33["version_upgrade"][("variant", 2000004)][0] == "variant"
    assert metadata_32_to_33["sources"]["preferences"]["location"] == {"."}
    assert metadata_32_to_33["sources"]["machine_stack"]["location"] == {"./machine_instances"}
    assert metadata_32_to_33["sources"]["extruder_train"]["location"] == {"./extruders"}
    assert metadata_32_to_33["sources"]["definition_changes"]["location"] == {"./definition_changes"}
    assert metadata_32_to_33["sources"]["quality_changes"]["location"] == {"./quality"}
    assert metadata_32_to_33["sources"]["user"]["location"] == {"./user", "./materials/*"}
    assert metadata_32_to_33["sources"]["variant"]["location"] == {"./variants"}
    assert _cura_native_core.plugin_entry_register_version_upgrade_32_to_33(app) == {"version_upgrade": VersionUpgrade32to33PluginModule.upgrade}


def test_native_version_upgrade_33_to_40_entry_helpers_match_python_contracts():
    app = object()

    metadata_33_to_34 = _cura_native_core.plugin_entry_version_upgrade_33_to_34_metadata()
    assert metadata_33_to_34["version_upgrade"][("definition_changes", 3000004)][0] == "definition_changes"
    assert metadata_33_to_34["version_upgrade"][("quality_changes", 3000004)][0] == "quality_changes"
    assert metadata_33_to_34["version_upgrade"][("quality", 3000004)][0] == "quality"
    assert metadata_33_to_34["version_upgrade"][("user", 3000004)][0] == "user"
    assert metadata_33_to_34["sources"]["definition_changes"]["location"] == {"./definition_changes"}
    assert metadata_33_to_34["sources"]["quality_changes"]["location"] == {"./quality_changes"}
    assert metadata_33_to_34["sources"]["quality"]["location"] == {"./quality"}
    assert metadata_33_to_34["sources"]["user"]["location"] == {"./user"}
    assert _cura_native_core.plugin_entry_register_version_upgrade_33_to_34(app) == {"version_upgrade": VersionUpgrade33to34PluginModule.upgrade}

    metadata_34_to_35 = _cura_native_core.plugin_entry_version_upgrade_34_to_35_metadata()
    assert metadata_34_to_35["version_upgrade"][("preferences", 6000000)][0] == "preferences"
    assert metadata_34_to_35["version_upgrade"][("preferences", 6000004)][0] == "preferences"
    assert metadata_34_to_35["version_upgrade"][("definition_changes", 4000004)][0] == "definition_changes"
    assert metadata_34_to_35["version_upgrade"][("quality_changes", 4000004)][0] == "quality_changes"
    assert metadata_34_to_35["version_upgrade"][("quality", 4000004)][0] == "quality"
    assert metadata_34_to_35["version_upgrade"][("user", 4000004)][0] == "user"
    assert metadata_34_to_35["version_upgrade"][("machine_stack", 4000004)][0] == "machine_stack"
    assert metadata_34_to_35["version_upgrade"][("extruder_train", 4000004)][0] == "extruder_train"
    assert metadata_34_to_35["sources"]["preferences"]["location"] == {"."}
    assert metadata_34_to_35["sources"]["machine_stack"]["location"] == {"./machine_instances"}
    assert metadata_34_to_35["sources"]["extruder_train"]["location"] == {"./extruders"}
    assert metadata_34_to_35["sources"]["definition_changes"]["location"] == {"./definition_changes"}
    assert metadata_34_to_35["sources"]["quality_changes"]["location"] == {"./quality_changes"}
    assert metadata_34_to_35["sources"]["quality"]["location"] == {"./quality"}
    assert metadata_34_to_35["sources"]["user"]["location"] == {"./user"}
    assert _cura_native_core.plugin_entry_register_version_upgrade_34_to_35(app) == {"version_upgrade": VersionUpgrade34to35PluginModule.upgrade}

    metadata_35_to_40 = _cura_native_core.plugin_entry_version_upgrade_35_to_40_metadata()
    assert metadata_35_to_40["version_upgrade"][("preferences", 6000005)][0] == "preferences"
    assert metadata_35_to_40["version_upgrade"][("definition_changes", 4000005)][0] == "definition_changes"
    assert metadata_35_to_40["version_upgrade"][("quality_changes", 4000005)][0] == "quality_changes"
    assert metadata_35_to_40["version_upgrade"][("quality", 4000005)][0] == "quality"
    assert metadata_35_to_40["version_upgrade"][("user", 4000005)][0] == "user"
    assert metadata_35_to_40["version_upgrade"][("machine_stack", 4000005)][0] == "machine_stack"
    assert metadata_35_to_40["version_upgrade"][("extruder_train", 4000005)][0] == "extruder_train"
    assert metadata_35_to_40["sources"]["preferences"]["location"] == {"."}
    assert metadata_35_to_40["sources"]["machine_stack"]["location"] == {"./machine_instances"}
    assert metadata_35_to_40["sources"]["extruder_train"]["location"] == {"./extruders"}
    assert metadata_35_to_40["sources"]["definition_changes"]["location"] == {"./definition_changes"}
    assert metadata_35_to_40["sources"]["quality_changes"]["location"] == {"./quality_changes"}
    assert metadata_35_to_40["sources"]["quality"]["location"] == {"./quality"}
    assert metadata_35_to_40["sources"]["user"]["location"] == {"./user"}
    assert _cura_native_core.plugin_entry_register_version_upgrade_35_to_40(app) == {"version_upgrade": VersionUpgrade35to40PluginModule.upgrade}


def test_native_version_upgrade_40_to_43_entry_helpers_match_python_contracts():
    app = object()

    metadata_40_to_41 = _cura_native_core.plugin_entry_version_upgrade_40_to_41_metadata()
    assert metadata_40_to_41["version_upgrade"][("preferences", 6000006)][0] == "preferences"
    assert metadata_40_to_41["version_upgrade"][("machine_stack", 4000006)][0] == "machine_stack"
    assert metadata_40_to_41["version_upgrade"][("extruder_train", 4000006)][0] == "extruder_train"
    assert metadata_40_to_41["version_upgrade"][("definition_changes", 4000006)][0] == "definition_changes"
    assert metadata_40_to_41["version_upgrade"][("quality_changes", 4000006)][0] == "quality_changes"
    assert metadata_40_to_41["version_upgrade"][("quality", 4000006)][0] == "quality"
    assert metadata_40_to_41["version_upgrade"][("user", 4000006)][0] == "user"
    assert metadata_40_to_41["sources"]["preferences"]["location"] == {"."}
    assert metadata_40_to_41["sources"]["machine_stack"]["location"] == {"./machine_instances"}
    assert metadata_40_to_41["sources"]["extruder_train"]["location"] == {"./extruders"}
    assert metadata_40_to_41["sources"]["definition_changes"]["location"] == {"./definition_changes"}
    assert metadata_40_to_41["sources"]["quality_changes"]["location"] == {"./quality_changes"}
    assert metadata_40_to_41["sources"]["quality"]["location"] == {"./quality"}
    assert metadata_40_to_41["sources"]["user"]["location"] == {"./user"}
    assert _cura_native_core.plugin_entry_register_version_upgrade_40_to_41(app) == {"version_upgrade": VersionUpgrade40to41PluginModule.upgrade}

    metadata_41_to_42 = _cura_native_core.plugin_entry_version_upgrade_41_to_42_metadata()
    assert metadata_41_to_42["version_upgrade"][("preferences", 6000007)][0] == "preferences"
    assert metadata_41_to_42["version_upgrade"][("machine_stack", 4000007)][0] == "machine_stack"
    assert metadata_41_to_42["version_upgrade"][("extruder_train", 4000007)][0] == "extruder_train"
    assert metadata_41_to_42["version_upgrade"][("definition_changes", 4000007)][0] == "definition_changes"
    assert metadata_41_to_42["version_upgrade"][("quality_changes", 4000007)][0] == "quality_changes"
    assert metadata_41_to_42["version_upgrade"][("quality", 4000007)][0] == "quality"
    assert metadata_41_to_42["version_upgrade"][("user", 4000007)][0] == "user"
    assert metadata_41_to_42["sources"]["preferences"]["location"] == {"."}
    assert metadata_41_to_42["sources"]["machine_stack"]["location"] == {"./machine_instances"}
    assert metadata_41_to_42["sources"]["extruder_train"]["location"] == {"./extruders"}
    assert metadata_41_to_42["sources"]["definition_changes"]["location"] == {"./definition_changes"}
    assert metadata_41_to_42["sources"]["quality_changes"]["location"] == {"./quality_changes"}
    assert metadata_41_to_42["sources"]["quality"]["location"] == {"./quality"}
    assert metadata_41_to_42["sources"]["user"]["location"] == {"./user"}
    assert _cura_native_core.plugin_entry_register_version_upgrade_41_to_42(app) == {"version_upgrade": VersionUpgrade41to42PluginModule.upgrade}

    metadata_42_to_43 = _cura_native_core.plugin_entry_version_upgrade_42_to_43_metadata()
    assert metadata_42_to_43["version_upgrade"][("preferences", 6000008)][0] == "preferences"
    assert metadata_42_to_43["version_upgrade"][("machine_stack", 4000008)][0] == "machine_stack"
    assert metadata_42_to_43["version_upgrade"][("extruder_train", 4000008)][0] == "extruder_train"
    assert metadata_42_to_43["version_upgrade"][("definition_changes", 4000008)][0] == "definition_changes"
    assert metadata_42_to_43["version_upgrade"][("quality_changes", 4000008)][0] == "quality_changes"
    assert metadata_42_to_43["version_upgrade"][("quality", 4000008)][0] == "quality"
    assert metadata_42_to_43["version_upgrade"][("user", 4000008)][0] == "user"
    assert metadata_42_to_43["sources"]["preferences"]["location"] == {"."}
    assert metadata_42_to_43["sources"]["machine_stack"]["location"] == {"./machine_instances"}
    assert metadata_42_to_43["sources"]["extruder_train"]["location"] == {"./extruders"}
    assert metadata_42_to_43["sources"]["definition_changes"]["location"] == {"./definition_changes"}
    assert metadata_42_to_43["sources"]["quality_changes"]["location"] == {"./quality_changes"}
    assert metadata_42_to_43["sources"]["quality"]["location"] == {"./quality"}
    assert metadata_42_to_43["sources"]["user"]["location"] == {"./user"}
    assert _cura_native_core.plugin_entry_register_version_upgrade_42_to_43(app) == {"version_upgrade": VersionUpgrade42to43PluginModule.upgrade}


def test_native_version_upgrade_43_to_46_entry_helpers_match_python_contracts():
    app = object()

    metadata_43_to_44 = _cura_native_core.plugin_entry_version_upgrade_43_to_44_metadata()
    assert metadata_43_to_44["version_upgrade"][("preferences", 6000009)][0] == "preferences"
    assert metadata_43_to_44["version_upgrade"][("machine_stack", 4000009)][0] == "machine_stack"
    assert metadata_43_to_44["version_upgrade"][("extruder_train", 4000009)][0] == "extruder_train"
    assert metadata_43_to_44["version_upgrade"][("definition_changes", 4000009)][0] == "definition_changes"
    assert metadata_43_to_44["version_upgrade"][("quality_changes", 4000009)][0] == "quality_changes"
    assert metadata_43_to_44["version_upgrade"][("quality", 4000009)][0] == "quality"
    assert metadata_43_to_44["version_upgrade"][("user", 4000009)][0] == "user"
    assert metadata_43_to_44["sources"]["preferences"]["location"] == {"."}
    assert metadata_43_to_44["sources"]["machine_stack"]["location"] == {"./machine_instances"}
    assert metadata_43_to_44["sources"]["extruder_train"]["location"] == {"./extruders"}
    assert metadata_43_to_44["sources"]["definition_changes"]["location"] == {"./definition_changes"}
    assert metadata_43_to_44["sources"]["quality_changes"]["location"] == {"./quality_changes"}
    assert metadata_43_to_44["sources"]["quality"]["location"] == {"./quality"}
    assert metadata_43_to_44["sources"]["user"]["location"] == {"./user"}
    assert _cura_native_core.plugin_entry_register_version_upgrade_43_to_44(app) == {"version_upgrade": VersionUpgrade43to44PluginModule.upgrade}

    metadata_44_to_45 = _cura_native_core.plugin_entry_version_upgrade_44_to_45_metadata()
    assert metadata_44_to_45["version_upgrade"][("preferences", 6000010)][0] == "preferences"
    assert metadata_44_to_45["version_upgrade"][("machine_stack", 4000010)][0] == "machine_stack"
    assert metadata_44_to_45["version_upgrade"][("extruder_train", 4000010)][0] == "extruder_train"
    assert metadata_44_to_45["version_upgrade"][("definition_changes", 4000010)][0] == "definition_changes"
    assert metadata_44_to_45["version_upgrade"][("quality_changes", 4000010)][0] == "quality_changes"
    assert metadata_44_to_45["version_upgrade"][("quality", 4000010)][0] == "quality"
    assert metadata_44_to_45["version_upgrade"][("user", 4000010)][0] == "user"
    assert metadata_44_to_45["sources"]["preferences"]["location"] == {"."}
    assert metadata_44_to_45["sources"]["machine_stack"]["location"] == {"./machine_instances"}
    assert metadata_44_to_45["sources"]["extruder_train"]["location"] == {"./extruders"}
    assert metadata_44_to_45["sources"]["definition_changes"]["location"] == {"./definition_changes"}
    assert metadata_44_to_45["sources"]["quality_changes"]["location"] == {"./quality_changes"}
    assert metadata_44_to_45["sources"]["quality"]["location"] == {"./quality"}
    assert metadata_44_to_45["sources"]["user"]["location"] == {"./user"}
    assert _cura_native_core.plugin_entry_register_version_upgrade_44_to_45(app) == {"version_upgrade": VersionUpgrade44to45PluginModule.upgrade}

    metadata_45_to_46 = _cura_native_core.plugin_entry_version_upgrade_45_to_46_metadata()
    assert metadata_45_to_46["version_upgrade"][("preferences", 6000011)][0] == "preferences"
    assert metadata_45_to_46["version_upgrade"][("machine_stack", 4000011)][0] == "machine_stack"
    assert metadata_45_to_46["version_upgrade"][("extruder_train", 4000011)][0] == "extruder_train"
    assert metadata_45_to_46["version_upgrade"][("definition_changes", 4000011)][0] == "definition_changes"
    assert metadata_45_to_46["version_upgrade"][("quality_changes", 4000011)][0] == "quality_changes"
    assert metadata_45_to_46["version_upgrade"][("quality", 4000011)][0] == "quality"
    assert metadata_45_to_46["version_upgrade"][("user", 4000011)][0] == "user"
    assert metadata_45_to_46["version_upgrade"][("preferences", 6000012)][0] == "preferences"
    assert metadata_45_to_46["version_upgrade"][("machine_stack", 4000012)][0] == "machine_stack"
    assert metadata_45_to_46["version_upgrade"][("extruder_train", 4000012)][0] == "extruder_train"
    assert metadata_45_to_46["version_upgrade"][("definition_changes", 4000012)][0] == "definition_changes"
    assert metadata_45_to_46["version_upgrade"][("quality_changes", 4000012)][0] == "quality_changes"
    assert metadata_45_to_46["version_upgrade"][("quality", 4000012)][0] == "quality"
    assert metadata_45_to_46["version_upgrade"][("user", 4000012)][0] == "user"
    assert metadata_45_to_46["sources"]["preferences"]["location"] == {"."}
    assert metadata_45_to_46["sources"]["machine_stack"]["location"] == {"./machine_instances"}
    assert metadata_45_to_46["sources"]["extruder_train"]["location"] == {"./extruders"}
    assert metadata_45_to_46["sources"]["definition_changes"]["location"] == {"./definition_changes"}
    assert metadata_45_to_46["sources"]["quality_changes"]["location"] == {"./quality_changes"}
    assert metadata_45_to_46["sources"]["quality"]["location"] == {"./quality"}
    assert metadata_45_to_46["sources"]["user"]["location"] == {"./user"}
    assert _cura_native_core.plugin_entry_register_version_upgrade_45_to_46(app) == {"version_upgrade": VersionUpgrade45to46PluginModule.upgrade}


def test_native_version_upgrade_460_to_48_entry_helpers_match_python_contracts():
    app = object()

    metadata_460_to_462 = _cura_native_core.plugin_entry_version_upgrade_460_to_462_metadata()
    assert metadata_460_to_462["version_upgrade"][("preferences", 6000013)][0] == "preferences"
    assert metadata_460_to_462["version_upgrade"][("machine_stack", 4000013)][0] == "machine_stack"
    assert metadata_460_to_462["version_upgrade"][("extruder_train", 4000013)][0] == "extruder_train"
    assert metadata_460_to_462["version_upgrade"][("definition_changes", 4000013)][0] == "definition_changes"
    assert metadata_460_to_462["version_upgrade"][("quality_changes", 4000013)][0] == "quality_changes"
    assert metadata_460_to_462["version_upgrade"][("quality", 4000013)][0] == "quality"
    assert metadata_460_to_462["version_upgrade"][("user", 4000013)][0] == "user"
    assert metadata_460_to_462["sources"]["preferences"]["location"] == {"."}
    assert metadata_460_to_462["sources"]["machine_stack"]["location"] == {"./machine_instances"}
    assert metadata_460_to_462["sources"]["extruder_train"]["location"] == {"./extruders"}
    assert metadata_460_to_462["sources"]["definition_changes"]["location"] == {"./definition_changes"}
    assert metadata_460_to_462["sources"]["quality_changes"]["location"] == {"./quality_changes"}
    assert metadata_460_to_462["sources"]["quality"]["location"] == {"./quality"}
    assert metadata_460_to_462["sources"]["user"]["location"] == {"./user"}
    assert _cura_native_core.plugin_entry_register_version_upgrade_460_to_462(app) == {"version_upgrade": VersionUpgrade460to462PluginModule.upgrade}

    metadata_462_to_47 = _cura_native_core.plugin_entry_version_upgrade_462_to_47_metadata()
    assert metadata_462_to_47["version_upgrade"][("preferences", 6000014)][0] == "preferences"
    assert metadata_462_to_47["version_upgrade"][("machine_stack", 4000014)][0] == "machine_stack"
    assert metadata_462_to_47["version_upgrade"][("extruder_train", 4000014)][0] == "extruder_train"
    assert metadata_462_to_47["version_upgrade"][("definition_changes", 4000014)][0] == "definition_changes"
    assert metadata_462_to_47["version_upgrade"][("quality_changes", 4000014)][0] == "quality_changes"
    assert metadata_462_to_47["version_upgrade"][("quality", 4000014)][0] == "quality"
    assert metadata_462_to_47["version_upgrade"][("user", 4000014)][0] == "user"
    assert metadata_462_to_47["sources"]["preferences"]["location"] == {"."}
    assert metadata_462_to_47["sources"]["machine_stack"]["location"] == {"./machine_instances"}
    assert metadata_462_to_47["sources"]["extruder_train"]["location"] == {"./extruders"}
    assert metadata_462_to_47["sources"]["definition_changes"]["location"] == {"./definition_changes"}
    assert metadata_462_to_47["sources"]["quality_changes"]["location"] == {"./quality_changes"}
    assert metadata_462_to_47["sources"]["quality"]["location"] == {"./quality"}
    assert metadata_462_to_47["sources"]["user"]["location"] == {"./user"}
    assert _cura_native_core.plugin_entry_register_version_upgrade_462_to_47(app) == {"version_upgrade": VersionUpgrade462to47PluginModule.upgrade}

    metadata_47_to_48 = _cura_native_core.plugin_entry_version_upgrade_47_to_48_metadata()
    assert metadata_47_to_48["version_upgrade"][("preferences", 6000015)][0] == "preferences"
    assert metadata_47_to_48["version_upgrade"][("machine_stack", 4000015)][0] == "machine_stack"
    assert metadata_47_to_48["version_upgrade"][("extruder_train", 4000015)][0] == "extruder_train"
    assert metadata_47_to_48["version_upgrade"][("definition_changes", 4000015)][0] == "definition_changes"
    assert metadata_47_to_48["version_upgrade"][("quality_changes", 4000015)][0] == "quality_changes"
    assert metadata_47_to_48["version_upgrade"][("quality", 4000015)][0] == "quality"
    assert metadata_47_to_48["version_upgrade"][("user", 4000015)][0] == "user"
    assert metadata_47_to_48["sources"]["preferences"]["location"] == {"."}
    assert metadata_47_to_48["sources"]["machine_stack"]["location"] == {"./machine_instances"}
    assert metadata_47_to_48["sources"]["extruder_train"]["location"] == {"./extruders"}
    assert metadata_47_to_48["sources"]["definition_changes"]["location"] == {"./definition_changes"}
    assert metadata_47_to_48["sources"]["quality_changes"]["location"] == {"./quality_changes"}
    assert metadata_47_to_48["sources"]["quality"]["location"] == {"./quality"}
    assert metadata_47_to_48["sources"]["user"]["location"] == {"./user"}
    assert _cura_native_core.plugin_entry_register_version_upgrade_47_to_48(app) == {"version_upgrade": VersionUpgrade47to48PluginModule.upgrade}


def test_native_version_upgrade_48_to_412_entry_helpers_match_python_contracts():
    app = object()

    metadata_48_to_49 = _cura_native_core.plugin_entry_version_upgrade_48_to_49_metadata()
    assert metadata_48_to_49["version_upgrade"][("preferences", 6000016)][0] == "preferences"
    assert metadata_48_to_49["version_upgrade"][("machine_stack", 4000016)][0] == "machine_stack"
    assert metadata_48_to_49["version_upgrade"][("extruder_train", 4000016)][0] == "extruder_train"
    assert metadata_48_to_49["version_upgrade"][("setting_visibility", 1000000)][0] == "setting_visibility"
    assert metadata_48_to_49["sources"]["preferences"]["location"] == {"."}
    assert metadata_48_to_49["sources"]["machine_stack"]["location"] == {"./machine_instances"}
    assert metadata_48_to_49["sources"]["extruder_train"]["location"] == {"./extruders"}
    assert metadata_48_to_49["sources"]["setting_visibility"]["location"] == {"./setting_visibility"}
    assert _cura_native_core.plugin_entry_register_version_upgrade_48_to_49(app) == {"version_upgrade": VersionUpgrade48to49PluginModule.upgrade}

    metadata_49_to_410 = _cura_native_core.plugin_entry_version_upgrade_49_to_410_metadata()
    assert metadata_49_to_410["version_upgrade"][("machine_stack", 5000016)][0] == "machine_stack"
    assert metadata_49_to_410["version_upgrade"][("extruder_train", 5000016)][0] == "extruder_train"
    assert metadata_49_to_410["version_upgrade"][("definition_changes", 4000016)][0] == "definition_changes"
    assert metadata_49_to_410["version_upgrade"][("quality_changes", 4000016)][0] == "quality_changes"
    assert metadata_49_to_410["version_upgrade"][("quality", 4000016)][0] == "quality"
    assert metadata_49_to_410["version_upgrade"][("user", 4000016)][0] == "user"
    assert metadata_49_to_410["version_upgrade"][("preferences", 7000016)][0] == "preferences"
    assert metadata_49_to_410["sources"]["machine_stack"]["location"] == {"./machine_instances"}
    assert metadata_49_to_410["sources"]["extruder_train"]["location"] == {"./extruders"}
    assert metadata_49_to_410["sources"]["definition_changes"]["location"] == {"./definition_changes"}
    assert metadata_49_to_410["sources"]["quality_changes"]["location"] == {"./quality_changes"}
    assert metadata_49_to_410["sources"]["quality"]["location"] == {"./quality"}
    assert metadata_49_to_410["sources"]["user"]["location"] == {"./user"}
    assert "preferences" not in metadata_49_to_410["sources"]
    assert _cura_native_core.plugin_entry_register_version_upgrade_49_to_410(app) == {"version_upgrade": VersionUpgrade49to410PluginModule.upgrade}

    metadata_411_to_412 = _cura_native_core.plugin_entry_version_upgrade_411_to_412_metadata()
    assert metadata_411_to_412["version_upgrade"][("machine_stack", 5000017)][0] == "machine_stack"
    assert metadata_411_to_412["version_upgrade"][("extruder_train", 5000017)][0] == "extruder_train"
    assert metadata_411_to_412["version_upgrade"][("definition_changes", 4000017)][0] == "definition_changes"
    assert metadata_411_to_412["version_upgrade"][("quality_changes", 4000017)][0] == "quality_changes"
    assert metadata_411_to_412["version_upgrade"][("quality", 4000017)][0] == "quality"
    assert metadata_411_to_412["version_upgrade"][("user", 4000017)][0] == "user"
    assert metadata_411_to_412["version_upgrade"][("preferences", 7000017)][0] == "preferences"
    assert metadata_411_to_412["sources"]["machine_stack"]["location"] == {"./machine_instances"}
    assert metadata_411_to_412["sources"]["extruder_train"]["location"] == {"./extruders"}
    assert metadata_411_to_412["sources"]["definition_changes"]["location"] == {"./definition_changes"}
    assert metadata_411_to_412["sources"]["quality_changes"]["location"] == {"./quality_changes"}
    assert metadata_411_to_412["sources"]["quality"]["location"] == {"./quality"}
    assert metadata_411_to_412["sources"]["user"]["location"] == {"./user"}
    assert "preferences" not in metadata_411_to_412["sources"]
    assert _cura_native_core.plugin_entry_register_version_upgrade_411_to_412(app) == {"version_upgrade": VersionUpgrade411to412PluginModule.upgrade}


def test_native_version_upgrade_413_to_54_entry_helpers_match_python_contracts():
    app = object()

    metadata_413_to_50 = _cura_native_core.plugin_entry_version_upgrade_413_to_50_metadata()
    assert metadata_413_to_50["version_upgrade"][("preferences", 7000019)][0] == "preferences"
    assert metadata_413_to_50["version_upgrade"][("machine_stack", 5000019)][0] == "machine_stack"
    assert metadata_413_to_50["version_upgrade"][("extruder_train", 5000019)][0] == "extruder_train"
    assert metadata_413_to_50["version_upgrade"][("definition_changes", 4000019)][0] == "definition_changes"
    assert metadata_413_to_50["version_upgrade"][("quality_changes", 4000019)][0] == "quality_changes"
    assert metadata_413_to_50["version_upgrade"][("quality", 4000019)][0] == "quality"
    assert metadata_413_to_50["version_upgrade"][("user", 4000019)][0] == "user"
    assert metadata_413_to_50["sources"]["preferences"]["location"] == {"."}
    assert metadata_413_to_50["sources"]["machine_stack"]["location"] == {"./machine_instances"}
    assert metadata_413_to_50["sources"]["extruder_train"]["location"] == {"./extruders"}
    assert metadata_413_to_50["sources"]["definition_changes"]["location"] == {"./definition_changes"}
    assert metadata_413_to_50["sources"]["quality_changes"]["location"] == {"./quality_changes"}
    assert metadata_413_to_50["sources"]["quality"]["location"] == {"./quality"}
    assert metadata_413_to_50["sources"]["user"]["location"] == {"./user"}
    assert _cura_native_core.plugin_entry_register_version_upgrade_413_to_50(app) == {"version_upgrade": VersionUpgrade413to50PluginModule.upgrade}

    metadata_52_to_53 = _cura_native_core.plugin_entry_version_upgrade_52_to_53_metadata()
    assert metadata_52_to_53["version_upgrade"][("preferences", 7000020)][0] == "preferences"
    assert metadata_52_to_53["version_upgrade"][("machine_stack", 5000020)][0] == "machine_stack"
    assert metadata_52_to_53["version_upgrade"][("extruder_train", 5000020)][0] == "extruder_train"
    assert metadata_52_to_53["version_upgrade"][("definition_changes", 4000020)][0] == "definition_changes"
    assert metadata_52_to_53["version_upgrade"][("quality_changes", 4000020)][0] == "quality_changes"
    assert metadata_52_to_53["version_upgrade"][("quality", 4000020)][0] == "quality"
    assert metadata_52_to_53["version_upgrade"][("user", 4000020)][0] == "user"
    assert metadata_52_to_53["version_upgrade"][("intent", 4000020)][0] == "intent"
    assert metadata_52_to_53["sources"]["preferences"]["location"] == {"."}
    assert metadata_52_to_53["sources"]["machine_stack"]["location"] == {"./machine_instances"}
    assert metadata_52_to_53["sources"]["extruder_train"]["location"] == {"./extruders"}
    assert metadata_52_to_53["sources"]["definition_changes"]["location"] == {"./definition_changes"}
    assert metadata_52_to_53["sources"]["quality_changes"]["location"] == {"./quality_changes"}
    assert metadata_52_to_53["sources"]["quality"]["location"] == {"./quality"}
    assert metadata_52_to_53["sources"]["user"]["location"] == {"./user"}
    assert "intent" not in metadata_52_to_53["sources"]
    assert _cura_native_core.plugin_entry_register_version_upgrade_52_to_53(app) == {"version_upgrade": VersionUpgrade52to53PluginModule.upgrade}

    metadata_53_to_54 = _cura_native_core.plugin_entry_version_upgrade_53_to_54_metadata()
    assert metadata_53_to_54["version_upgrade"][("preferences", 7000021)][0] == "preferences"
    assert metadata_53_to_54["version_upgrade"][("machine_stack", 5000021)][0] == "machine_stack"
    assert metadata_53_to_54["version_upgrade"][("extruder_train", 5000021)][0] == "extruder_train"
    assert metadata_53_to_54["version_upgrade"][("definition_changes", 4000021)][0] == "definition_changes"
    assert metadata_53_to_54["version_upgrade"][("quality_changes", 4000021)][0] == "quality_changes"
    assert metadata_53_to_54["version_upgrade"][("quality", 4000021)][0] == "quality"
    assert metadata_53_to_54["version_upgrade"][("user", 4000021)][0] == "user"
    assert metadata_53_to_54["version_upgrade"][("intent", 4000021)][0] == "intent"
    assert metadata_53_to_54["sources"]["preferences"]["location"] == {"."}
    assert metadata_53_to_54["sources"]["machine_stack"]["location"] == {"./machine_instances"}
    assert metadata_53_to_54["sources"]["extruder_train"]["location"] == {"./extruders"}
    assert metadata_53_to_54["sources"]["definition_changes"]["location"] == {"./definition_changes"}
    assert metadata_53_to_54["sources"]["quality_changes"]["location"] == {"./quality_changes"}
    assert metadata_53_to_54["sources"]["quality"]["location"] == {"./quality"}
    assert metadata_53_to_54["sources"]["user"]["location"] == {"./user"}
    assert "intent" not in metadata_53_to_54["sources"]
    assert _cura_native_core.plugin_entry_register_version_upgrade_53_to_54(app) == {"version_upgrade": VersionUpgrade53to54PluginModule.upgrade}


def test_native_version_upgrade_54_to_59_entry_helpers_match_python_contracts():
    app = object()

    metadata_54_to_55 = _cura_native_core.plugin_entry_version_upgrade_54_to_55_metadata()
    assert metadata_54_to_55["version_upgrade"][("machine_stack", 5000022)][0] == "machine_stack"
    assert metadata_54_to_55["version_upgrade"][("extruder_train", 5000022)][0] == "extruder_train"
    assert metadata_54_to_55["sources"]["machine_stack"]["location"] == {"./machine_instances"}
    assert metadata_54_to_55["sources"]["extruder_train"]["location"] == {"./extruders"}
    assert _cura_native_core.plugin_entry_register_version_upgrade_54_to_55(app) == {"version_upgrade": VersionUpgrade54to55PluginModule.upgrade}

    metadata_56_to_57 = _cura_native_core.plugin_entry_version_upgrade_56_to_57_metadata()
    assert metadata_56_to_57["version_upgrade"][("preferences", 7000022)][0] == "preferences"
    assert metadata_56_to_57["version_upgrade"][("machine_stack", 6000022)][0] == "machine_stack"
    assert metadata_56_to_57["version_upgrade"][("extruder_train", 6000022)][0] == "extruder_train"
    assert metadata_56_to_57["version_upgrade"][("definition_changes", 4000022)][0] == "definition_changes"
    assert metadata_56_to_57["version_upgrade"][("quality_changes", 4000022)][0] == "quality_changes"
    assert metadata_56_to_57["version_upgrade"][("quality", 4000022)][0] == "quality"
    assert metadata_56_to_57["version_upgrade"][("user", 4000022)][0] == "user"
    assert metadata_56_to_57["version_upgrade"][("intent", 4000022)][0] == "intent"
    assert metadata_56_to_57["sources"]["preferences"]["location"] == {"."}
    assert metadata_56_to_57["sources"]["machine_stack"]["location"] == {"./machine_instances"}
    assert metadata_56_to_57["sources"]["extruder_train"]["location"] == {"./extruders"}
    assert metadata_56_to_57["sources"]["definition_changes"]["location"] == {"./definition_changes"}
    assert metadata_56_to_57["sources"]["quality_changes"]["location"] == {"./quality_changes"}
    assert metadata_56_to_57["sources"]["quality"]["location"] == {"./quality"}
    assert metadata_56_to_57["sources"]["user"]["location"] == {"./user"}
    assert "intent" not in metadata_56_to_57["sources"]
    assert _cura_native_core.plugin_entry_register_version_upgrade_56_to_57(app) == {"version_upgrade": VersionUpgrade56to57PluginModule.upgrade}

    metadata_58_to_59 = _cura_native_core.plugin_entry_version_upgrade_58_to_59_metadata()
    assert metadata_58_to_59["version_upgrade"][("preferences", 7000023)][0] == "preferences"
    assert metadata_58_to_59["version_upgrade"][("machine_stack", 6000023)][0] == "machine_stack"
    assert metadata_58_to_59["version_upgrade"][("extruder_train", 6000023)][0] == "extruder_train"
    assert metadata_58_to_59["version_upgrade"][("definition_changes", 4000023)][0] == "definition_changes"
    assert metadata_58_to_59["version_upgrade"][("quality_changes", 4000023)][0] == "quality_changes"
    assert metadata_58_to_59["version_upgrade"][("quality", 4000023)][0] == "quality"
    assert metadata_58_to_59["version_upgrade"][("user", 4000023)][0] == "user"
    assert metadata_58_to_59["version_upgrade"][("intent", 4000023)][0] == "intent"
    assert metadata_58_to_59["sources"]["preferences"]["location"] == {"."}
    assert metadata_58_to_59["sources"]["machine_stack"]["location"] == {"./machine_instances"}
    assert metadata_58_to_59["sources"]["extruder_train"]["location"] == {"./extruders"}
    assert metadata_58_to_59["sources"]["definition_changes"]["location"] == {"./definition_changes"}
    assert metadata_58_to_59["sources"]["quality_changes"]["location"] == {"./quality_changes"}
    assert metadata_58_to_59["sources"]["quality"]["location"] == {"./quality"}
    assert metadata_58_to_59["sources"]["user"]["location"] == {"./user"}
    assert "intent" not in metadata_58_to_59["sources"]
    assert _cura_native_core.plugin_entry_register_version_upgrade_58_to_59(app) == {"version_upgrade": VersionUpgrade58to59PluginModule.upgrade}


def test_native_version_upgrade_59_to_513_entry_helpers_match_python_contracts():
    app = object()

    metadata_59_to_510 = _cura_native_core.plugin_entry_version_upgrade_59_to_510_metadata()
    assert metadata_59_to_510["version_upgrade"][("preferences", 7000024)][0] == "preferences"
    assert metadata_59_to_510["version_upgrade"][("machine_stack", 6000024)][0] == "machine_stack"
    assert metadata_59_to_510["version_upgrade"][("extruder_train", 6000024)][0] == "extruder_train"
    assert metadata_59_to_510["version_upgrade"][("definition_changes", 4000024)][0] == "definition_changes"
    assert metadata_59_to_510["version_upgrade"][("quality_changes", 4000024)][0] == "quality_changes"
    assert metadata_59_to_510["version_upgrade"][("quality", 4000024)][0] == "quality"
    assert metadata_59_to_510["version_upgrade"][("user", 4000024)][0] == "user"
    assert metadata_59_to_510["version_upgrade"][("intent", 4000024)][0] == "intent"
    assert metadata_59_to_510["sources"]["preferences"]["location"] == {"."}
    assert metadata_59_to_510["sources"]["machine_stack"]["location"] == {"./machine_instances"}
    assert metadata_59_to_510["sources"]["extruder_train"]["location"] == {"./extruders"}
    assert metadata_59_to_510["sources"]["definition_changes"]["location"] == {"./definition_changes"}
    assert metadata_59_to_510["sources"]["quality_changes"]["location"] == {"./quality_changes"}
    assert metadata_59_to_510["sources"]["quality"]["location"] == {"./quality"}
    assert metadata_59_to_510["sources"]["user"]["location"] == {"./user"}
    assert "intent" not in metadata_59_to_510["sources"]
    assert _cura_native_core.plugin_entry_register_version_upgrade_59_to_510(app) == {"version_upgrade": VersionUpgrade59to510PluginModule.upgrade}

    metadata_511_to_512 = _cura_native_core.plugin_entry_version_upgrade_511_to_512_metadata()
    assert metadata_511_to_512["version_upgrade"][("preferences", 7000025)][0] == "preferences"
    assert metadata_511_to_512["version_upgrade"][("machine_stack", 6000025)][0] == "machine_stack"
    assert metadata_511_to_512["version_upgrade"][("extruder_train", 6000025)][0] == "extruder_train"
    assert metadata_511_to_512["version_upgrade"][("definition_changes", 4000025)][0] == "definition_changes"
    assert metadata_511_to_512["version_upgrade"][("quality_changes", 4000025)][0] == "quality_changes"
    assert metadata_511_to_512["version_upgrade"][("quality", 4000025)][0] == "quality"
    assert metadata_511_to_512["version_upgrade"][("user", 4000025)][0] == "user"
    assert metadata_511_to_512["version_upgrade"][("intent", 4000025)][0] == "intent"
    assert metadata_511_to_512["sources"]["preferences"]["location"] == {"."}
    assert metadata_511_to_512["sources"]["machine_stack"]["location"] == {"./machine_instances"}
    assert metadata_511_to_512["sources"]["extruder_train"]["location"] == {"./extruders"}
    assert metadata_511_to_512["sources"]["definition_changes"]["location"] == {"./definition_changes"}
    assert metadata_511_to_512["sources"]["quality_changes"]["location"] == {"./quality_changes"}
    assert metadata_511_to_512["sources"]["quality"]["location"] == {"./quality"}
    assert metadata_511_to_512["sources"]["user"]["location"] == {"./user"}
    assert "intent" not in metadata_511_to_512["sources"]
    assert _cura_native_core.plugin_entry_register_version_upgrade_511_to_512(app) == {"version_upgrade": VersionUpgrade511to512PluginModule.upgrade}

    metadata_512_to_513 = _cura_native_core.plugin_entry_version_upgrade_512_to_513_metadata()
    assert metadata_512_to_513["version_upgrade"][("preferences", 7000026)][0] == "preferences"
    assert metadata_512_to_513["version_upgrade"][("machine_stack", 6000026)][0] == "machine_stack"
    assert metadata_512_to_513["version_upgrade"][("extruder_train", 6000026)][0] == "extruder_train"
    assert metadata_512_to_513["version_upgrade"][("definition_changes", 4000026)][0] == "definition_changes"
    assert metadata_512_to_513["version_upgrade"][("quality_changes", 4000026)][0] == "quality_changes"
    assert metadata_512_to_513["version_upgrade"][("quality", 4000026)][0] == "quality"
    assert metadata_512_to_513["version_upgrade"][("user", 4000026)][0] == "user"
    assert metadata_512_to_513["version_upgrade"][("intent", 4000026)][0] == "intent"
    assert metadata_512_to_513["sources"]["preferences"]["location"] == {"."}
    assert metadata_512_to_513["sources"]["machine_stack"]["location"] == {"./machine_instances"}
    assert metadata_512_to_513["sources"]["extruder_train"]["location"] == {"./extruders"}
    assert metadata_512_to_513["sources"]["definition_changes"]["location"] == {"./definition_changes"}
    assert metadata_512_to_513["sources"]["quality_changes"]["location"] == {"./quality_changes"}
    assert metadata_512_to_513["sources"]["quality"]["location"] == {"./quality"}
    assert metadata_512_to_513["sources"]["user"]["location"] == {"./user"}
    assert "intent" not in metadata_512_to_513["sources"]
    assert _cura_native_core.plugin_entry_register_version_upgrade_512_to_513(app) == {"version_upgrade": VersionUpgrade512to513PluginModule.upgrade}


def test_native_amf_x3d_and_image_reader_entry_helpers_match_python_contracts():
    app = object()
    amf_reader = object()
    x3d_reader = object()
    image_reader = object()

    with patch.object(AMFReaderPluginModule.i18n_catalog, "i18nc", return_value = "AMF File") as amf_translate, \
            patch.object(X3DReaderPluginModule.catalog, "i18nc", return_value = "X3D File") as x3d_translate, \
            patch.object(ImageReaderPluginModule.i18n_catalog, "i18nc", side_effect = ["JPG Image", "JPEG Image", "PNG Image", "BMP Image", "GIF Image"]) as image_translate, \
            patch("plugins.AMFReader.AMFReader.AMFReader", return_value = amf_reader) as amf_class, \
            patch("plugins.X3DReader.X3DReader.X3DReader", return_value = x3d_reader) as x3d_class, \
            patch("plugins.ImageReader.ImageReader.ImageReader", return_value = image_reader) as image_class:
        assert _cura_native_core.plugin_entry_amf_reader_metadata() == {"mesh_reader": [{"extension": "amf", "description": "AMF File"}]}
        assert _cura_native_core.plugin_entry_register_amf_reader(app) == {"mesh_reader": amf_reader}
        assert _cura_native_core.plugin_entry_x3d_reader_metadata() == {"mesh_reader": [{"extension": "x3d", "description": "X3D File"}]}
        assert _cura_native_core.plugin_entry_register_x3d_reader(app) == {"mesh_reader": x3d_reader}
        metadata = _cura_native_core.plugin_entry_image_reader_metadata()
        assert [item["extension"] for item in metadata["mesh_reader"]] == ["jpg", "jpeg", "png", "bmp", "gif"]
        assert [item["description"] for item in metadata["mesh_reader"]] == ["JPG Image", "JPEG Image", "PNG Image", "BMP Image", "GIF Image"]
        assert _cura_native_core.plugin_entry_register_image_reader(app) == {"mesh_reader": image_reader}

    amf_translate.assert_called_once_with("@item:inlistbox", "AMF File")
    x3d_translate.assert_called_once_with("@item:inlistbox", "X3D File")
    assert image_translate.call_count == 5
    amf_class.assert_called_once_with()
    x3d_class.assert_called_once_with()
    image_class.assert_called_once_with()


def test_native_gcode_reader_and_gzip_entry_helpers_match_python_contracts():
    app = MagicMock()
    gcode_reader = object()
    gcode_gz_reader = object()
    gcode_gz_writer = object()
    fake_gcode_reader_class = MagicMock(return_value = gcode_reader)
    fake_gcode_gz_reader_class = MagicMock(return_value = gcode_gz_reader)
    fake_gcode_gz_writer_class = MagicMock(return_value = gcode_gz_writer)
    binary_mode = object()
    fake_gcode_gz_writer_class.OutputMode = type("OutputMode", (), {"BinaryMode": binary_mode})
    fake_gcode_reader_module = type(sys)("plugins.GCodeReader.GCodeReader")
    fake_gcode_reader_module.GCodeReader = fake_gcode_reader_class
    fake_gcode_gz_reader_module = type(sys)("plugins.GCodeGzReader.GCodeGzReader")
    fake_gcode_gz_reader_module.GCodeGzReader = fake_gcode_gz_reader_class
    fake_gcode_gz_writer_module = type(sys)("plugins.GCodeGzWriter.GCodeGzWriter")
    fake_gcode_gz_writer_module.GCodeGzWriter = fake_gcode_gz_writer_class

    with patch.object(GCodeReaderPluginModule.i18n_catalog, "i18nc", side_effect = ["G-code File", "G File"]) as gcode_translate, \
            patch.object(GCodeGzReaderPluginModule.i18n_catalog, "i18nc", return_value = "Compressed G-code File") as gcode_gz_reader_translate, \
            patch.object(GCodeGzReaderPluginModule.Platform, "isOSX", return_value = False) as is_osx, \
            patch.object(GCodeGzWriterPluginModule.catalog, "i18nc", return_value = "Compressed G-code File") as gcode_gz_writer_translate, \
            patch.dict(sys.modules, {
                "plugins.GCodeReader.GCodeReader": fake_gcode_reader_module,
                "plugins.GCodeGzReader.GCodeGzReader": fake_gcode_gz_reader_module,
                "plugins.GCodeGzWriter.GCodeGzWriter": fake_gcode_gz_writer_module,
            }):
        assert _cura_native_core.plugin_entry_gcode_reader_metadata() == {
            "mesh_reader": [
                {"extension": "gcode", "description": "G-code File"},
                {"extension": "g", "description": "G File"},
            ]
        }
        assert _cura_native_core.plugin_entry_register_gcode_reader(app) == {"mesh_reader": gcode_reader}
        assert _cura_native_core.plugin_entry_gcode_gz_reader_metadata() == {"mesh_reader": [{"extension": "gcode.gz", "description": "Compressed G-code File"}]}
        assert _cura_native_core.plugin_entry_register_gcode_gz_reader(app) == {"mesh_reader": gcode_gz_reader}
        metadata = _cura_native_core.plugin_entry_gcode_gz_writer_metadata()
        assert metadata["mesh_writer"]["output"][0]["extension"] == "gcode.gz"
        assert metadata["mesh_writer"]["output"][0]["description"] == "Compressed G-code File"
        assert metadata["mesh_writer"]["output"][0]["mime_type"] == "application/gzip"
        assert metadata["mesh_writer"]["output"][0]["mode"] is binary_mode
        assert metadata["mesh_writer"]["output"][0]["hide_in_file_dialog"] is True
        assert _cura_native_core.plugin_entry_register_gcode_gz_writer(app) == {"mesh_writer": gcode_gz_writer}

    assert gcode_translate.call_count == 2
    gcode_gz_reader_translate.assert_called_once_with("@item:inlistbox", "Compressed G-code File")
    is_osx.assert_called_once_with()
    gcode_gz_writer_translate.assert_called_once_with("@item:inlistbox", "Compressed G-code File")
    assert [entry.args[0] for entry in app.addNonSliceableExtension.call_args_list[:3]] == [".gcode", ".g", ".gz"]
    fake_gcode_reader_class.assert_called_once_with()
    fake_gcode_gz_reader_class.assert_called_once_with()
    fake_gcode_gz_writer_class.assert_called_once_with()


def test_native_makerbot_and_ufp_entry_helpers_match_python_contracts():
    app = MagicMock()
    makerbot_writer = object()
    ufp_reader = object()
    ufp_writer = object()
    fake_makerbot_writer_class = MagicMock(return_value = makerbot_writer)
    fake_ufp_reader_class = MagicMock(return_value = ufp_reader)
    fake_ufp_writer_class = MagicMock(return_value = ufp_writer)
    makerbot_binary_mode = object()
    fake_makerbot_writer_class.OutputMode = type("OutputMode", (), {"BinaryMode": makerbot_binary_mode})
    fake_makerbot_writer_module = type(sys)("plugins.MakerbotWriter.MakerbotWriter")
    fake_makerbot_writer_module.MakerbotWriter = fake_makerbot_writer_class
    fake_ufp_reader_module = type(sys)("plugins.UFPReader.UFPReader")
    fake_ufp_reader_module.UFPReader = fake_ufp_reader_class
    fake_ufp_writer_module = type(sys)("plugins.UFPWriter.UFPWriter")
    fake_ufp_writer_module.UFPWriter = fake_ufp_writer_class

    with patch.object(MakerbotWriterPluginModule.catalog, "i18nc", side_effect = ["Makerbot Printfile", "Makerbot Sketch Printfile", "Makerbot Replicator+ Printfile"]) as makerbot_translate, \
            patch.object(UFPReaderPluginModule.i18n_catalog, "i18nc", return_value = "UltiMaker Format Package") as ufp_reader_translate, \
            patch.object(UFPWriterPluginModule.i18n_catalog, "i18nc", return_value = "UltiMaker Format Package") as ufp_writer_translate, \
            patch.dict(sys.modules, {
                "plugins.MakerbotWriter.MakerbotWriter": fake_makerbot_writer_module,
                "UFPReader.UFPReader": fake_ufp_reader_module,
                "plugins.UFPReader.UFPReader": fake_ufp_reader_module,
                "UFPWriter.UFPWriter": fake_ufp_writer_module,
                "plugins.UFPWriter.UFPWriter": fake_ufp_writer_module,
            }):
        metadata = _cura_native_core.plugin_entry_makerbot_writer_metadata()
        assert [item["description"] for item in metadata["mesh_writer"]["output"]] == [
            "Makerbot Printfile",
            "Makerbot Sketch Printfile",
            "Makerbot Replicator+ Printfile",
        ]
        assert all(item["extension"] == "makerbot" for item in metadata["mesh_writer"]["output"])
        assert all(item["mode"] is makerbot_binary_mode for item in metadata["mesh_writer"]["output"])
        assert _cura_native_core.plugin_entry_register_makerbot_writer(app) == {"mesh_writer": makerbot_writer}
        assert _cura_native_core.plugin_entry_ufp_reader_metadata() == {"mesh_reader": [{"mime_type": "application/x-ufp", "extension": "ufp", "description": "UltiMaker Format Package"}]}
        assert _cura_native_core.plugin_entry_register_ufp_reader(app) == {"mesh_reader": ufp_reader}
        metadata = _cura_native_core.plugin_entry_ufp_writer_metadata()
        assert metadata["mesh_writer"]["output"][0]["mime_type"] == "application/x-ufp"
        assert metadata["mesh_writer"]["output"][0]["mode"] == UFPWriterPluginModule.MeshWriter.OutputMode.BinaryMode
        assert metadata["mesh_writer"]["output"][0]["extension"] == "ufp"
        assert metadata["mesh_writer"]["output"][0]["description"] == "UltiMaker Format Package"
        assert _cura_native_core.plugin_entry_register_ufp_writer(app) == {"mesh_writer": ufp_writer}

    assert makerbot_translate.call_count == 3
    ufp_reader_translate.assert_called_once_with("@item:inlistbox", "UltiMaker Format Package")
    ufp_writer_translate.assert_called_once_with("@item:inlistbox", "UltiMaker Format Package")
    fake_makerbot_writer_class.assert_called_once_with()
    fake_ufp_reader_class.assert_called_once_with()
    fake_ufp_writer_class.assert_called_once_with()
    assert [entry.args[0] for entry in app.addNonSliceableExtension.call_args_list[-1:]] == [".ufp"]


def test_native_machine_settings_action_model_checker_and_slice_info_entry_helpers_match_python_contracts():
    app = MagicMock()
    machine_action = object()
    model_checker = object()
    slice_info = object()
    fake_machine_settings_action_class = MagicMock(return_value = machine_action)
    fake_model_checker_class = MagicMock(return_value = model_checker)
    fake_slice_info_class = MagicMock(return_value = slice_info)
    fake_machine_settings_action_module = type(sys)("plugins.MachineSettingsAction.MachineSettingsAction")
    fake_machine_settings_action_module.MachineSettingsAction = fake_machine_settings_action_class
    fake_model_checker_module = type(sys)("plugins.ModelChecker.ModelChecker")
    fake_model_checker_module.ModelChecker = fake_model_checker_class
    fake_slice_info_module = type(sys)("plugins.SliceInfoPlugin.SliceInfo")
    fake_slice_info_module.SliceInfo = fake_slice_info_class

    with patch.dict(sys.modules, {
        "plugins.MachineSettingsAction.MachineSettingsAction": fake_machine_settings_action_module,
        "plugins.ModelChecker.ModelChecker": fake_model_checker_module,
        "plugins.SliceInfoPlugin.SliceInfo": fake_slice_info_module,
    }):
        assert _cura_native_core.plugin_entry_empty_metadata() == {}
        assert MachineSettingsActionPluginModule.getMetaData() == {}
        assert ModelCheckerPluginModule.getMetaData() == {}
        assert SliceInfoPluginModule.getMetaData() == {}
        assert _cura_native_core.plugin_entry_register_machine_settings_action(app) == {"machine_action": machine_action}
        assert _cura_native_core.plugin_entry_register_model_checker(app) == {"extension": model_checker}
        assert _cura_native_core.plugin_entry_register_slice_info_plugin(app) == {"extension": slice_info}

    fake_machine_settings_action_class.assert_called_once_with()
    fake_model_checker_class.assert_called_once_with()
    fake_slice_info_class.assert_called_once_with()


def test_native_firmware_updater_ultimaker_machine_actions_and_legacy_profile_reader_entry_helpers_match_python_contracts():
    app = MagicMock()
    firmware_action = object()
    bed_level_action = object()
    umo_upgrade_action = object()
    legacy_profile_reader = object()
    fake_firmware_updater_class = MagicMock(return_value = firmware_action)
    fake_bed_level_class = MagicMock(return_value = bed_level_action)
    fake_umo_upgrade_class = MagicMock(return_value = umo_upgrade_action)
    fake_legacy_profile_reader_class = MagicMock(return_value = legacy_profile_reader)
    fake_firmware_updater_module = type(sys)("plugins.FirmwareUpdater.FirmwareUpdaterMachineAction")
    fake_firmware_updater_module.FirmwareUpdaterMachineAction = fake_firmware_updater_class
    fake_bed_level_module = type(sys)("plugins.UltimakerMachineActions.BedLevelMachineAction")
    fake_bed_level_module.BedLevelMachineAction = fake_bed_level_class
    fake_umo_upgrade_module = type(sys)("plugins.UltimakerMachineActions.UMOUpgradeSelection")
    fake_umo_upgrade_module.UMOUpgradeSelection = fake_umo_upgrade_class
    fake_legacy_profile_reader_module = type(sys)("plugins.LegacyProfileReader.LegacyProfileReader")
    fake_legacy_profile_reader_module.LegacyProfileReader = fake_legacy_profile_reader_class

    with patch.object(LegacyProfileReaderPluginModule.catalog, "i18nc", return_value = "Cura 15.04 profiles") as legacy_profile_translate, \
            patch.dict(sys.modules, {
                "plugins.FirmwareUpdater.FirmwareUpdaterMachineAction": fake_firmware_updater_module,
                "plugins.UltimakerMachineActions.BedLevelMachineAction": fake_bed_level_module,
                "plugins.UltimakerMachineActions.UMOUpgradeSelection": fake_umo_upgrade_module,
                "plugins.LegacyProfileReader.LegacyProfileReader": fake_legacy_profile_reader_module,
            }):
        assert _cura_native_core.plugin_entry_empty_metadata() == {}
        assert FirmwareUpdaterPluginModule.getMetaData() == {}
        assert UltimakerMachineActionsPluginModule.getMetaData() == {}
        assert _cura_native_core.plugin_entry_register_firmware_updater(app) == {"machine_action": [firmware_action]}
        assert _cura_native_core.plugin_entry_register_ultimaker_machine_actions(app) == {"machine_action": [bed_level_action, umo_upgrade_action]}
        assert _cura_native_core.plugin_entry_legacy_profile_reader_metadata() == {"profile_reader": [{"extension": "ini", "description": "Cura 15.04 profiles"}]}
        assert _cura_native_core.plugin_entry_register_legacy_profile_reader(app) == {"profile_reader": legacy_profile_reader}

    legacy_profile_translate.assert_called_once_with("@item:inlistbox", "Cura 15.04 profiles")
    fake_firmware_updater_class.assert_called_once_with()
    fake_bed_level_class.assert_called_once_with()
    fake_umo_upgrade_class.assert_called_once_with()
    fake_legacy_profile_reader_class.assert_called_once_with()


def test_native_per_object_settings_paint_and_support_eraser_entry_helpers_match_python_contracts():
    app = MagicMock()
    per_object_tool = object()
    paint_tool = object()
    paint_view = object()
    support_eraser_tool = object()
    brush_enum = object()
    paint_enum = object()
    fake_per_object_tool_class = MagicMock(return_value = per_object_tool)
    fake_paint_tool_class = MagicMock(return_value = paint_tool)
    fake_paint_tool_class.Brush = brush_enum
    fake_paint_tool_class.Paint = paint_enum
    fake_paint_view_class = MagicMock(return_value = paint_view)
    fake_support_eraser_class = MagicMock(return_value = support_eraser_tool)
    fake_visibility_handler_class = object()
    fake_per_object_tool_module = type(sys)("plugins.PerObjectSettingsTool.PerObjectSettingsTool")
    fake_per_object_tool_module.PerObjectSettingsTool = fake_per_object_tool_class
    fake_visibility_handler_module = type(sys)("plugins.PerObjectSettingsTool.PerObjectSettingVisibilityHandler")
    fake_visibility_handler_module.PerObjectSettingVisibilityHandler = fake_visibility_handler_class
    fake_paint_tool_module = type(sys)("plugins.PaintTool.PaintTool")
    fake_paint_tool_module.PaintTool = fake_paint_tool_class
    fake_paint_view_module = type(sys)("plugins.PaintTool.PaintView")
    fake_paint_view_module.PaintView = fake_paint_view_class
    fake_support_eraser_module = type(sys)("plugins.SupportEraser.SupportEraser")
    fake_support_eraser_module.SupportEraser = fake_support_eraser_class

    with patch.object(PerObjectSettingsToolPluginModule.i18n_catalog, "i18nc", side_effect = ["Per Model Settings", "Configure Per Model Settings"]) as per_object_translate, \
            patch.object(PaintToolPluginModule.i18n_catalog, "i18nc", side_effect = ["Paint", "Paint Model", "Paint view"]) as paint_translate, \
            patch.object(SupportEraserPluginModule.i18n_catalog, "i18nc", side_effect = ["Support Blocker", "Create a volume in which supports are not printed."]) as support_translate, \
            patch.object(PerObjectSettingsToolPluginModule, "qmlRegisterType") as register_type, \
            patch.object(PaintToolPluginModule, "qmlRegisterUncreatableType") as register_uncreatable_type, \
            patch.dict(sys.modules, {
                "plugins.PerObjectSettingsTool.PerObjectSettingsTool": fake_per_object_tool_module,
                "plugins.PerObjectSettingsTool.PerObjectSettingVisibilityHandler": fake_visibility_handler_module,
                "plugins.PaintTool.PaintTool": fake_paint_tool_module,
                "plugins.PaintTool.PaintView": fake_paint_view_module,
                "plugins.SupportEraser.SupportEraser": fake_support_eraser_module,
            }):
        assert _cura_native_core.plugin_entry_per_object_settings_tool_metadata() == {
            "tool": {
                "name": "Per Model Settings",
                "description": "Configure Per Model Settings",
                "icon": "MeshType",
                "tool_panel": "PerObjectSettingsPanel.qml",
                "weight": 3,
            }
        }
        assert _cura_native_core.plugin_entry_register_per_object_settings_tool(app) == {"tool": per_object_tool}
        assert _cura_native_core.plugin_entry_paint_tool_metadata() == {
            "tool": {
                "name": "Paint",
                "description": "Paint Model",
                "icon": "Brush",
                "tool_panel": "PaintTool.qml",
                "weight": 0,
            },
            "view": {
                "name": "Paint view",
                "weight": 0,
                "visible": False,
            },
        }
        assert _cura_native_core.plugin_entry_register_paint_tool(app) == {"tool": paint_tool, "view": paint_view}
        assert _cura_native_core.plugin_entry_support_eraser_metadata() == {
            "tool": {
                "name": "Support Blocker",
                "description": "Create a volume in which supports are not printed.",
                "icon": "SupportBlocker",
                "weight": 4,
            }
        }
        assert _cura_native_core.plugin_entry_register_support_eraser(app) == {"tool": support_eraser_tool}

    assert per_object_translate.call_count == 2
    register_type.assert_called_once_with(fake_visibility_handler_class, "Cura", 1, 0, "PerObjectSettingVisibilityHandler")
    fake_per_object_tool_class.assert_called_once_with()
    assert paint_translate.call_count == 3
    assert register_uncreatable_type.call_args_list[0].args == (brush_enum, "Cura", 1, 0, "This is an enumeration class", "PaintToolBrush")
    assert register_uncreatable_type.call_args_list[1].args == (paint_enum, "Cura", 1, 0, "This is an enumeration class", "PaintToolState")
    fake_paint_view_class.assert_called_once_with()
    fake_paint_tool_class.assert_called_once_with(paint_view)
    assert support_translate.call_count == 2
    fake_support_eraser_class.assert_called_once_with()


def test_native_trimesh_gcode_profile_and_3mf_reader_entry_helpers_match_python_contracts():
    app = MagicMock()
    trimesh_reader = object()
    gcode_profile_reader = object()
    three_mf_reader = object()
    three_mf_workspace_reader = object()
    fake_trimesh_reader_class = MagicMock(return_value = trimesh_reader)
    fake_gcode_profile_reader_class = MagicMock(return_value = gcode_profile_reader)
    fake_three_mf_reader_class = MagicMock(return_value = three_mf_reader)
    fake_three_mf_workspace_reader_class = MagicMock(return_value = three_mf_workspace_reader)
    fake_trimesh_reader_module = type(sys)("plugins.TrimeshReader.TrimeshReader")
    fake_trimesh_reader_module.TrimeshReader = fake_trimesh_reader_class
    fake_gcode_profile_reader_module = type(sys)("plugins.GCodeProfileReader.GCodeProfileReader")
    fake_gcode_profile_reader_module.GCodeProfileReader = fake_gcode_profile_reader_class
    fake_three_mf_reader_module = type(sys)("plugins.3MFReader.ThreeMFReader")
    fake_three_mf_reader_module.ThreeMFReader = fake_three_mf_reader_class
    fake_three_mf_workspace_reader_module = type(sys)("plugins.3MFReader.ThreeMFWorkspaceReader")
    fake_three_mf_workspace_reader_module.ThreeMFWorkspaceReader = fake_three_mf_workspace_reader_class

    with patch.object(TrimeshReaderPluginModule.i18n_catalog, "i18nc", side_effect = [
            "Open Compressed Triangle Mesh",
            "COLLADA Digital Asset Exchange",
            "glTF Binary",
            "glTF Embedded JSON",
            "Stanford Triangle Format",
            "Compressed COLLADA Digital Asset Exchange",
        ]) as trimesh_translate, \
            patch.object(GCodeProfileReaderPluginModule.catalog, "i18nc", return_value = "G-code File") as gcode_profile_translate, \
            patch.object(ThreeMFReaderPluginModule.catalog, "i18nc", return_value = "3MF File") as three_mf_translate, \
            patch.dict(sys.modules, {
                "plugins.TrimeshReader.TrimeshReader": fake_trimesh_reader_module,
                "plugins.GCodeProfileReader.GCodeProfileReader": fake_gcode_profile_reader_module,
                "3MFReader.ThreeMFReader": fake_three_mf_reader_module,
                "plugins.3MFReader.ThreeMFReader": fake_three_mf_reader_module,
                "plugins.3MFReader.ThreeMFWorkspaceReader": fake_three_mf_workspace_reader_module,
            }):
        assert [entry["extension"] for entry in _cura_native_core.plugin_entry_trimesh_reader_metadata()["mesh_reader"]] == ["ctm", "dae", "glb", "gltf", "ply", "zae"]
        assert _cura_native_core.plugin_entry_register_trimesh_reader(app) == {"mesh_reader": trimesh_reader}
        assert _cura_native_core.plugin_entry_gcode_profile_reader_metadata() == {"profile_reader": [{"extension": "gcode", "description": "G-code File"}]}
        assert _cura_native_core.plugin_entry_register_gcode_profile_reader(app) == {"profile_reader": gcode_profile_reader}
        assert _cura_native_core.plugin_entry_3mf_reader_metadata() == {
            "mesh_reader": [{"extension": "3mf", "description": "3MF File"}],
            "workspace_reader": [{"extension": "3mf", "description": "3MF File"}],
        }
        assert _cura_native_core.plugin_entry_register_3mf_reader(app) == {
            "mesh_reader": three_mf_reader,
            "workspace_reader": three_mf_workspace_reader,
        }

    assert trimesh_translate.call_count == 6
    gcode_profile_translate.assert_called_once_with("@item:inlistbox", "G-code File")
    three_mf_translate.assert_called_once_with("@item:inlistbox", "3MF File")
    fake_trimesh_reader_class.assert_called_once_with()
    fake_gcode_profile_reader_class.assert_called_once_with()
    fake_three_mf_reader_class.assert_called_once_with()
    fake_three_mf_workspace_reader_class.assert_called_once_with()
