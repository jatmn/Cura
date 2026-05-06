import importlib
from contextlib import ExitStack
from unittest.mock import ANY, MagicMock, patch

import numpy

from UM.Mesh.MeshBuilder import MeshBuilder
from UM.Scene.SceneNode import SceneNode

from cura.Native.NativeContracts import (
    CONVEX_HULL_CONTRACT,
    NATIVE_OWNERSHIP_CONTRACTS,
    SCENE_REGISTRY_CONTRACT,
    SETTINGS_RESOLVER_CORPUS,
    SLICE_PAYLOAD_CORPUS,
)
from cura.Native import _convex_hull_core
from cura import Layer as LayerModule
from cura import LayerData as LayerDataModule
from cura import LayerDataBuilder as LayerDataBuilderModule
from cura import LayerPolygon as LayerPolygonModule
import cura.Scene.ConvexHullDecorator as ConvexHullDecoratorModule
from cura.Machines.Models import SettingVisibilityPresetsModel as SettingVisibilityPresetsModelModule
from cura.UI import ObjectsModel as ObjectsModelModule
from cura.Scene.ConvexHullDecorator import ConvexHullDecorator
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
import plugins.PostProcessingPlugin as PostProcessingPluginModule
import plugins.PrepareStage as PrepareStagePluginModule
import plugins.PreviewStage as PreviewStagePluginModule
import plugins.SentryLogger as SentryLoggerPluginModule
import plugins.SliceInfoPlugin as SliceInfoPluginModule
from plugins.CuraEngineBackend import CuraEngineBackend as CuraEngineBackendModule
from plugins.CuraEngineBackend import ProcessSlicedLayersJob as ProcessSlicedLayersJobModule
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
from plugins.UM3NetworkPrinting.src.Cloud import CloudOutputDeviceManager as CloudOutputDeviceManagerModule
from plugins.UM3NetworkPrinting.src.Network import LocalClusterOutputDeviceManager as LocalClusterOutputDeviceManagerModule
from plugins.UM3NetworkPrinting.src.Network import ZeroConfClient as ZeroConfClientModule
from plugins.UM3NetworkPrinting.src import UM3OutputDevicePlugin as UM3OutputDevicePluginModule
from plugins.CuraEngineBackend.StartSliceJob import StartJobResult, StartSliceJob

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


class _FakeArcusMessage:
    def __init__(self):
        self.repeated = {}

    def addRepeatedMessage(self, name):
        message = _FakeArcusMessage()
        self.repeated.setdefault(name, []).append(message)
        return message

    def getMessage(self, name):
        if not hasattr(self, name):
            setattr(self, name, _FakeArcusMessage())
        return getattr(self, name)


def test_convex_hull_native_ownership_contract_is_explicit():
    contract = NATIVE_OWNERSHIP_CONTRACTS["convex_hull.project_unique_rounded_xz"]

    assert contract == CONVEX_HULL_CONTRACT
    assert contract.native_entry == "cura.Native._convex_hull_core.project_unique_rounded_xz"
    assert contract.supported_dtypes == ("float32", "float64")
    assert contract.mutates_input is False
    assert contract.returns_new_buffer is True
    assert contract.plugin_translation_only is False
    assert "native-owned handles" in contract.ownership_contract
    assert "Python-owned" not in contract.ownership_contract


def test_convex_hull_helper_leaves_scene_shell_state_untouched():
    node = SceneNode()
    builder = MeshBuilder()
    builder.addCube(10, 10, 10)
    mesh_data = builder.build()
    node.setMeshData(mesh_data)
    application = MagicMock()
    build_volume = MagicMock()
    build_volume.raftThicknessChanged.connect = MagicMock()
    application.getBuildVolume.return_value = build_volume
    application.callLater = MagicMock()
    application.globalContainerStackChanged.connect = MagicMock()
    application.getGlobalContainerStack.return_value = None
    controller = MagicMock()
    scene = MagicMock()
    scene.getRoot.return_value = SceneNode()
    controller.getScene.return_value = scene
    application.getController.return_value = controller
    with patch("cura.CuraApplication.CuraApplication.getInstance", return_value = application), \
            patch("UM.Application.Application.getInstance", return_value = application):
        decorator = ConvexHullDecorator()
        node.addDecorator(decorator)
    vertices = mesh_data.getConvexHullTransformedVertices(node.getWorldTransformation()).copy()
    original_vertices = vertices.copy()

    result = _convex_hull_core.project_unique_rounded_xz(vertices)

    assert node.getMeshData() is not None
    assert decorator.getNode() is not None
    assert numpy.array_equal(vertices, original_vertices)
    assert not numpy.shares_memory(vertices, result)
    assert result.shape[1] == 2


def test_scene_registry_native_ownership_contract_is_explicit():
    contract = NATIVE_OWNERSHIP_CONTRACTS["scene.registry.handles"]

    assert contract == SCENE_REGISTRY_CONTRACT
    assert contract.plugin_translation_only is False
    assert contract.mutates_input is False
    assert contract.returns_new_buffer is False
    assert "stable native node handles" in contract.output_contract
    assert "C++ owns stable scene and mesh identity" in contract.ownership_contract
    assert "compatibility shells" in contract.ownership_contract


def test_settings_resolver_comparison_corpus_names_python_golden_surfaces():
    assert SETTINGS_RESOLVER_CORPUS.corpus_id == "settings.resolver.property_lookup"
    assert "GlobalStack" in SETTINGS_RESOLVER_CORPUS.python_surface
    assert "ExtruderStack" in SETTINGS_RESOLVER_CORPUS.python_surface
    assert "PerObjectContainerStack" in SETTINGS_RESOLVER_CORPUS.python_surface
    assert "formula functions" in SETTINGS_RESOLVER_CORPUS.parity_inputs
    assert "TestGlobalStack.py" in SETTINGS_RESOLVER_CORPUS.golden_test


def test_slice_payload_golden_contract_covers_start_slice_job_payload():
    assert SLICE_PAYLOAD_CORPUS.corpus_id == "curaengine.slice_payload"
    assert "StartSliceJob" in SLICE_PAYLOAD_CORPUS.python_surface
    assert "engine plugins" in SLICE_PAYLOAD_CORPUS.parity_inputs
    assert "object ids" in SLICE_PAYLOAD_CORPUS.parity_inputs
    assert "per-object settings" in SLICE_PAYLOAD_CORPUS.parity_inputs


def test_start_slice_job_backend_plugin_payload_matches_golden():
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

        def getAllKeys(self):
            return [
                "machine_start_gcode",
                "material_bed_temperature",
                "material_print_temperature",
                "material_bed_temp_prepend",
                "material_print_temp_prepend",
                "speed_travel",
            ]

        def getMetaDataEntry(self, key, fallback = ""):
            assert key == "nozzle_offsetting_for_disallowed_areas"
            return False

    root = SceneNode()
    node = SceneNode()
    node.setName("cube")
    builder = MeshBuilder()
    builder.addCube(10, 10, 10)
    node.setMeshData(builder.build())
    root.addChild(node)
    node.callDecoration = MagicMock(side_effect=lambda name, *args, **kwargs: {
        "isSliceable": True,
        "isNonPrintingMesh": False,
        "isAntiOverhangMesh": False,
        "getBuildPlateNumber": 0,
        "getActiveExtruderPosition": 0,
        "packTexture": None,
    }.get(name))
    root.callDecoration = MagicMock(return_value=None)

    scene = MagicMock()
    scene.getRoot.return_value = root
    controller = MagicMock()
    controller.getScene.return_value = scene
    stack = GlobalStack()
    app = MagicMock()
    app.getController.return_value = controller
    app.getGlobalContainerStack.return_value = stack
    app.getExtruderManager.return_value.getActiveExtruderStacks.return_value = []
    app.getExtruderManager.return_value.getInitialExtruderNr.return_value = 0
    app.getBuildVolume.return_value.hasErrors.return_value = False
    app.getMachineErrorChecker.return_value.needToWaitForResult = False
    app.getMachineErrorChecker.return_value.hasError = False
    app.getMachineManager.return_value.variantBuildplateCompatible = True
    app.getMachineManager.return_value.variantBuildplateUsable = True
    app.getCuraAPI.return_value.account = None

    disabled_plugin = MagicMock()
    disabled_plugin.getId.return_value = "b-disabled"
    disabled_plugin.usePlugin.return_value = False
    enabled_plugin = MagicMock()
    enabled_plugin.getId.return_value = "a-enabled"
    enabled_plugin.usePlugin.return_value = True
    enabled_plugin.getSupportedSlots.return_value = ("postprocess",)
    enabled_plugin.getAddress.return_value = "127.0.0.1"
    enabled_plugin.getPort.return_value = 12345
    enabled_plugin.getPluginId.return_value = "GoldenBackend"
    enabled_plugin.getVersion.return_value = "1.2.3"
    app.getBackendPlugins.return_value = [disabled_plugin, enabled_plugin]

    slice_message = _FakeArcusMessage()
    with patch("plugins.CuraEngineBackend.StartSliceJob.CuraApplication.getInstance", return_value=app), \
            patch("plugins.CuraEngineBackend.StartSliceJob.Job.yieldThread"):
        job = StartSliceJob(slice_message)
        job.setBuildPlate(0)

        job._runMeasured()

    assert job.getResult() == StartJobResult.Finished
    assert len(slice_message.repeated["engine_plugins"]) == 1
    plugin_message = slice_message.repeated["engine_plugins"][0]
    assert plugin_message.id == "postprocess"
    assert plugin_message.address == "127.0.0.1"
    assert plugin_message.port == 12345
    assert plugin_message.plugin_name == "GoldenBackend"
    assert plugin_message.plugin_version == "1.2.3"
    object_message = slice_message.repeated["object_lists"][0].repeated["objects"][0]
    assert object_message.id == id(node)
    assert object_message.vertices.dtype == numpy.float32
    assert object_message.vertices.flags.c_contiguous
    assert object_message.vertices.shape[1] == 3
    assert object_message.vertices.nbytes == object_message.vertices.shape[0] * 3 * 4


def test_start_slice_job_run_measured_is_a_native_handoff():
    application = MagicMock()
    controller = MagicMock()
    scene = MagicMock()
    controller.getScene.return_value = scene
    application.getController.return_value = controller

    with patch("plugins.CuraEngineBackend.StartSliceJob.CuraApplication.getInstance", return_value=application), \
            patch("plugins.CuraEngineBackend.StartSliceJob._cura_native_core.run_start_slice_job") as native_run:
        job = StartSliceJob(_FakeArcusMessage())
        job.setBuildPlate(0)
        job._runMeasured()

    native_run.assert_called_once_with(job)


def test_start_slice_job_run_is_a_native_handoff():
    job = object.__new__(StartSliceJob)

    with patch("plugins.CuraEngineBackend.StartSliceJob._cura_native_core.start_slice_job_run") as native_run:
        StartSliceJob.run(job)

    native_run.assert_called_once_with(job)


def test_start_slice_job_state_helpers_are_native_handoffs():
    job = object.__new__(StartSliceJob)
    slice_message = object()

    with patch("plugins.CuraEngineBackend.StartSliceJob.Job.__init__", return_value = None), \
            patch("plugins.CuraEngineBackend.StartSliceJob._cura_native_core.start_slice_job_initialize") as native_initialize, \
            patch("plugins.CuraEngineBackend.StartSliceJob._cura_native_core.start_slice_job_get_slice_message", return_value = slice_message) as native_get_slice_message, \
            patch("plugins.CuraEngineBackend.StartSliceJob._cura_native_core.start_slice_job_get_associated_disabled_extruders", return_value = [1, 2]) as native_get_disabled, \
            patch("plugins.CuraEngineBackend.StartSliceJob._cura_native_core.start_slice_job_set_build_plate") as native_set_build_plate, \
            patch("plugins.CuraEngineBackend.StartSliceJob._cura_native_core.start_slice_job_get_build_plate", return_value = 5) as native_get_build_plate, \
            patch("plugins.CuraEngineBackend.StartSliceJob._cura_native_core.start_slice_job_cancel") as native_cancel, \
            patch("plugins.CuraEngineBackend.StartSliceJob._cura_native_core.start_slice_job_is_cancelled", return_value = True) as native_is_cancelled, \
            patch("plugins.CuraEngineBackend.StartSliceJob._cura_native_core.start_slice_job_set_is_cancelled") as native_set_cancelled:
        StartSliceJob.__init__(job, slice_message)
        assert StartSliceJob.getSliceMessage(job) is slice_message
        assert StartSliceJob.getAssociatedDisabledExtruders(job) == [1, 2]
        StartSliceJob.setBuildPlate(job, 5)
        assert StartSliceJob.getBuildPlate(job) == 5
        StartSliceJob.cancel(job)
        assert StartSliceJob.isCancelled(job) is True
        StartSliceJob.setIsCancelled(job, False)

    native_initialize.assert_called_once_with(job, slice_message)
    native_get_slice_message.assert_called_once_with(job)
    native_get_disabled.assert_called_once_with(job)
    native_set_build_plate.assert_called_once_with(job, 5)
    native_get_build_plate.assert_called_once_with(job)
    native_cancel.assert_called_once_with(job)
    native_is_cancelled.assert_called_once_with(job)
    native_set_cancelled.assert_called_once_with(job, False)


def test_cura_engine_backend_start_slice_completion_is_a_native_handoff():
    backend = type("BackendShell", (), {})()
    job = object()

    with patch.object(CuraEngineBackendModule._cura_native_core, "handle_start_slice_job_completion") as native_complete:
        CuraEngineBackendModule.CuraEngineBackend._onStartSliceCompleted(backend, job)

    native_complete.assert_called_once_with(backend, job)


def test_cura_engine_backend_slice_is_a_native_handoff():
    backend = type("BackendShell", (), {})()

    with patch.object(CuraEngineBackendModule._cura_native_core, "start_backend_slice") as native_slice:
        CuraEngineBackendModule.CuraEngineBackend.slice(backend)

    native_slice.assert_called_once_with(backend)


def test_cura_engine_backend_auto_slice_state_is_a_native_handoff():
    backend = type("BackendShell", (), {})()

    with patch.object(CuraEngineBackendModule._cura_native_core, "determine_backend_auto_slicing", return_value=True) as native_auto:
        result = CuraEngineBackendModule.CuraEngineBackend.determineAutoSlicing(backend)

    native_auto.assert_called_once_with(backend)
    assert result is True


def test_cura_engine_backend_scene_change_is_a_native_handoff():
    backend = type("BackendShell", (), {})()
    source = object()

    with patch.object(CuraEngineBackendModule._cura_native_core, "backend_on_scene_changed") as native_scene_change:
        CuraEngineBackendModule.CuraEngineBackend._onSceneChanged(backend, source)

    native_scene_change.assert_called_once_with(backend, source)


def test_cura_engine_backend_small_control_handlers_are_native_handoffs():
    backend = type("BackendShell", (), {})()
    instance = object()
    message = object()

    with patch.object(CuraEngineBackendModule._cura_native_core, "backend_force_slice") as native_force_slice, \
            patch.object(CuraEngineBackendModule._cura_native_core, "backend_on_setting_changed") as native_setting_changed, \
            patch.object(CuraEngineBackendModule._cura_native_core, "backend_on_message_action_triggered") as native_message_action:
        CuraEngineBackendModule.CuraEngineBackend.forceSlice(backend)
        CuraEngineBackendModule.CuraEngineBackend._onSettingChanged(backend, instance, "value")
        CuraEngineBackendModule.CuraEngineBackend._onMessageActionTriggered(backend, message, "disable_extruders")

    native_force_slice.assert_called_once_with(backend)
    native_setting_changed.assert_called_once_with(backend, instance, "value")
    native_message_action.assert_called_once_with(backend, message, "disable_extruders")


def test_cura_engine_backend_slice_time_helpers_are_native_handoffs():
    backend = type("BackendShell", (), {})()

    with patch.object(CuraEngineBackendModule._cura_native_core, "backend_reset_slice_time_stats") as native_reset, \
            patch.object(CuraEngineBackendModule._cura_native_core, "backend_reset_and_return_slice_time_stats", return_value = {"time_start_process": 1.0}) as native_snapshot:
        CuraEngineBackendModule.CuraEngineBackend._resetLastSliceTimeStats(backend)
        result = CuraEngineBackendModule.CuraEngineBackend.resetAndReturnLastSliceTimeStats(backend)

    assert result == {"time_start_process": 1.0}
    native_reset.assert_called_once_with(backend)
    native_snapshot.assert_called_once_with(backend)


def test_cura_engine_backend_snapshot_and_error_helpers_are_native_handoffs():
    backend = type("BackendShell", (), {})()

    with patch.object(CuraEngineBackendModule._cura_native_core, "backend_create_snapshot") as native_create_snapshot, \
            patch.object(CuraEngineBackendModule._cura_native_core, "backend_get_latest_snapshot", return_value = "snapshot") as native_get_snapshot, \
            patch.object(CuraEngineBackendModule._cura_native_core, "backend_report_error") as native_report_error:
        CuraEngineBackendModule.CuraEngineBackend._createSnapshot(backend)
        result = CuraEngineBackendModule.CuraEngineBackend.getLatestSnapshot(backend)
        CuraEngineBackendModule.CuraEngineBackend._reportBackendError(backend, "message", "action")

    assert result == "snapshot"
    native_create_snapshot.assert_called_once_with(backend)
    native_get_snapshot.assert_called_once_with(backend)
    native_report_error.assert_called_once_with(backend, "message", "action")


def test_cura_engine_backend_slicing_finished_is_a_native_handoff():
    backend = type("BackendShell", (), {})()
    message = object()

    with patch.object(CuraEngineBackendModule._cura_native_core, "handle_backend_slicing_finished") as native_finished:
        CuraEngineBackendModule.CuraEngineBackend._onSlicingFinishedMessage(backend, message)

    native_finished.assert_called_once_with(backend, message)


def test_cura_engine_backend_gcode_handlers_are_native_handoffs():
    backend = type("BackendShell", (), {})()
    message = object()

    with patch.object(CuraEngineBackendModule._cura_native_core, "backend_append_gcode_layer") as native_layer, \
            patch.object(CuraEngineBackendModule._cura_native_core, "backend_prepend_gcode_prefix") as native_prefix, \
            patch.object(CuraEngineBackendModule._cura_native_core, "backend_store_slice_uuid") as native_uuid:
        CuraEngineBackendModule.CuraEngineBackend._onGCodeLayerMessage(backend, message)
        CuraEngineBackendModule.CuraEngineBackend._onGCodePrefixMessage(backend, message)
        CuraEngineBackendModule.CuraEngineBackend._onSliceUUIDMessage(backend, message)

    native_layer.assert_called_once_with(backend, message)
    native_prefix.assert_called_once_with(backend, message)
    native_uuid.assert_called_once_with(backend, message)


def test_cura_engine_backend_print_estimates_and_layer_jobs_are_native_handoffs():
    backend = type("BackendShell", (), {})()
    message = object()
    job = object()

    with patch.object(CuraEngineBackendModule._cura_native_core, "handle_backend_print_time_material_estimates") as native_estimates, \
            patch.object(CuraEngineBackendModule._cura_native_core, "start_backend_process_sliced_layers_job") as native_start_layers, \
            patch.object(CuraEngineBackendModule._cura_native_core, "backend_on_active_view_changed") as native_active_view, \
            patch.object(CuraEngineBackendModule._cura_native_core, "backend_on_process_layers_finished") as native_layers_finished:
        CuraEngineBackendModule.CuraEngineBackend._onPrintTimeMaterialEstimates(backend, message)
        CuraEngineBackendModule.CuraEngineBackend._startProcessSlicedLayersJob(backend, 3)
        CuraEngineBackendModule.CuraEngineBackend._onActiveViewChanged(backend)
        CuraEngineBackendModule.CuraEngineBackend._onProcessLayersFinished(backend, job)

    native_estimates.assert_called_once_with(backend, message)
    native_start_layers.assert_called_once_with(backend, 3)
    native_active_view.assert_called_once_with(backend)
    native_layers_finished.assert_called_once_with(backend, job)


def test_cura_engine_backend_layer_message_handlers_are_native_handoffs():
    backend = type("BackendShell", (), {})()
    layer_message = object()
    optimized_message = object()
    progress_message = object()

    with patch.object(CuraEngineBackendModule._cura_native_core, "backend_store_layer_message") as native_layer, \
            patch.object(CuraEngineBackendModule._cura_native_core, "backend_store_optimized_layer_message") as native_optimized, \
            patch.object(CuraEngineBackendModule._cura_native_core, "backend_handle_progress_message") as native_progress:
        CuraEngineBackendModule.CuraEngineBackend._onLayerMessage(backend, layer_message)
        CuraEngineBackendModule.CuraEngineBackend._onOptimizedLayerMessage(backend, optimized_message)
        CuraEngineBackendModule.CuraEngineBackend._onProgressMessage(backend, progress_message)

    native_layer.assert_called_once_with(backend, layer_message)
    native_optimized.assert_called_once_with(backend, optimized_message)
    native_progress.assert_called_once_with(backend, progress_message)


def test_process_sliced_layers_job_is_a_native_handoff():
    job = type("JobShell", (), {})()

    with patch.object(ProcessSlicedLayersJobModule._cura_native_core, "run_process_sliced_layers_job") as native_run, \
            patch.object(ProcessSlicedLayersJobModule._cura_native_core, "process_sliced_layers_job_on_active_view_changed") as native_active_view:
        ProcessSlicedLayersJobModule.ProcessSlicedLayersJob._runMeasured(job)
        ProcessSlicedLayersJobModule.ProcessSlicedLayersJob._onActiveViewChanged(job)

    native_run.assert_called_once_with(job)
    native_active_view.assert_called_once_with(job)


def test_process_sliced_layers_job_run_is_a_native_handoff():
    job = type("JobShell", (), {})()

    with patch.object(ProcessSlicedLayersJobModule._cura_native_core, "process_sliced_layers_job_run") as native_run:
        ProcessSlicedLayersJobModule.ProcessSlicedLayersJob.run(job)

    native_run.assert_called_once_with(job)


def test_process_sliced_layers_job_state_helpers_are_native_handoffs():
    job = object.__new__(ProcessSlicedLayersJobModule.ProcessSlicedLayersJob)
    layers = [object()]

    with patch.object(ProcessSlicedLayersJobModule.Job, "__init__", return_value = None), \
            patch.object(ProcessSlicedLayersJobModule._cura_native_core, "process_sliced_layers_job_initialize") as native_initialize, \
            patch.object(ProcessSlicedLayersJobModule._cura_native_core, "process_sliced_layers_job_abort") as native_abort, \
            patch.object(ProcessSlicedLayersJobModule._cura_native_core, "process_sliced_layers_job_set_build_plate") as native_set_build_plate, \
            patch.object(ProcessSlicedLayersJobModule._cura_native_core, "process_sliced_layers_job_get_build_plate", return_value = 4) as native_get_build_plate:
        ProcessSlicedLayersJobModule.ProcessSlicedLayersJob.__init__(job, layers)
        ProcessSlicedLayersJobModule.ProcessSlicedLayersJob.abort(job)
        ProcessSlicedLayersJobModule.ProcessSlicedLayersJob.setBuildPlate(job, 4)
        result = ProcessSlicedLayersJobModule.ProcessSlicedLayersJob.getBuildPlate(job)

    assert result == 4
    native_initialize.assert_called_once_with(job, layers)
    native_abort.assert_called_once_with(job)
    native_set_build_plate.assert_called_once_with(job, 4)
    native_get_build_plate.assert_called_once_with(job)


def test_layer_data_builder_layer_management_is_a_native_handoff():
    builder = object.__new__(LayerDataBuilderModule.LayerDataBuilder)
    sentinel_layer = object()
    sentinel_layers = {4: sentinel_layer}
    sentinel_counts = {4: 12}

    with patch.object(LayerDataBuilderModule._cura_native_core, "layer_data_builder_add_layer") as native_add, \
            patch.object(LayerDataBuilderModule._cura_native_core, "layer_data_builder_get_layer", return_value = sentinel_layer) as native_get, \
            patch.object(LayerDataBuilderModule._cura_native_core, "layer_data_builder_get_layers", return_value = sentinel_layers) as native_get_layers, \
            patch.object(LayerDataBuilderModule._cura_native_core, "layer_data_builder_get_element_counts", return_value = sentinel_counts) as native_get_counts:
        LayerDataBuilderModule.LayerDataBuilder.addLayer(builder, 4)
        result = LayerDataBuilderModule.LayerDataBuilder.getLayer(builder, 4)
        assert LayerDataBuilderModule.LayerDataBuilder.getLayers(builder) is sentinel_layers
        assert LayerDataBuilderModule.LayerDataBuilder.getElementCounts(builder) is sentinel_counts

    assert result is sentinel_layer
    native_add.assert_called_once_with(builder, 4)
    native_get.assert_called_once_with(builder, 4)
    native_get_layers.assert_called_once_with(builder)
    native_get_counts.assert_called_once_with(builder)


def test_layer_data_builder_dimension_updates_are_native_handoffs():
    builder = object.__new__(LayerDataBuilderModule.LayerDataBuilder)

    with patch.object(LayerDataBuilderModule._cura_native_core, "layer_data_builder_set_layer_height") as native_height, \
            patch.object(LayerDataBuilderModule._cura_native_core, "layer_data_builder_set_layer_thickness") as native_thickness:
        LayerDataBuilderModule.LayerDataBuilder.setLayerHeight(builder, 5, 0.2)
        LayerDataBuilderModule.LayerDataBuilder.setLayerThickness(builder, 5, 0.4)

    native_height.assert_called_once_with(builder, 5, 0.2)
    native_thickness.assert_called_once_with(builder, 5, 0.4)


def test_layer_data_accessors_are_native_handoffs():
    layer_data = LayerDataModule.LayerData(layers = {}, element_counts = {})
    sentinel_layer = object()
    sentinel_layers = {3: sentinel_layer}
    sentinel_counts = {3: 8}

    with patch.object(LayerDataModule._cura_native_core, "layer_data_get_layer", return_value = sentinel_layer) as native_get_layer, \
            patch.object(LayerDataModule._cura_native_core, "layer_data_get_layers", return_value = sentinel_layers) as native_get_layers, \
            patch.object(LayerDataModule._cura_native_core, "layer_data_get_element_counts", return_value = sentinel_counts) as native_get_counts:
        assert LayerDataModule.LayerData.getLayer(layer_data, 3) is sentinel_layer
        assert LayerDataModule.LayerData.getLayers(layer_data) is sentinel_layers
        assert LayerDataModule.LayerData.getElementCounts(layer_data) is sentinel_counts

    native_get_layer.assert_called_once_with(layer_data, 3)
    native_get_layers.assert_called_once_with(layer_data)
    native_get_counts.assert_called_once_with(layer_data)


def test_layer_data_builder_build_is_a_native_handoff():
    builder = object.__new__(LayerDataBuilderModule.LayerDataBuilder)
    builder._layers = {0: object()}
    material_color_map = numpy.array([[0.1, 0.2, 0.3, 1.0]], dtype=numpy.float32)

    with patch.object(LayerDataBuilderModule._cura_native_core, "layer_data_builder_profiled_build", return_value={"layer_data": True}) as native_build:
        result = LayerDataBuilderModule.LayerDataBuilder.build(builder, material_color_map, 0.5)

    assert result == {"layer_data": True}
    native_build.assert_called_once_with(builder, material_color_map, 0.5)


def test_layer_data_builder_build_measured_is_a_native_handoff():
    builder = object.__new__(LayerDataBuilderModule.LayerDataBuilder)
    builder._layers = {0: object()}
    material_color_map = numpy.array([[0.1, 0.2, 0.3, 1.0]], dtype=numpy.float32)

    with patch.object(LayerDataBuilderModule._cura_native_core, "build_layer_data", return_value={"layer_data": True}) as native_build:
        result = LayerDataBuilderModule.LayerDataBuilder._buildMeasured(builder, material_color_map, 0.5)

    assert result == {"layer_data": True}
    native_build.assert_called_once_with(builder, material_color_map, 0.5)


def test_layer_data_builder_passes_non_contiguous_color_map_straight_to_native():
    builder = object.__new__(LayerDataBuilderModule.LayerDataBuilder)
    builder._layers = {0: object()}
    material_color_map = numpy.arange(16, dtype=numpy.float64).reshape((2, 8))[:, ::2]

    with patch.object(LayerDataBuilderModule._cura_native_core, "build_layer_data", return_value={"layer_data": True}) as native_build:
        result = LayerDataBuilderModule.LayerDataBuilder.build(builder, material_color_map, 0.5)

    assert result == {"layer_data": True}
    native_build.assert_called_once_with(builder, material_color_map, 0.5)
    assert material_color_map.flags.c_contiguous is False
    assert material_color_map.dtype == numpy.float64


def test_layer_preview_mesh_methods_are_native_handoffs():
    layer = object.__new__(LayerModule.Layer)
    sentinel_polygons = [object()]

    with patch.object(LayerModule._cura_native_core, "layer_get_height", return_value = 0.25) as native_get_height, \
            patch.object(LayerModule._cura_native_core, "layer_get_thickness", return_value = 0.4) as native_get_thickness, \
            patch.object(LayerModule._cura_native_core, "layer_get_polygons", return_value = sentinel_polygons) as native_get_polygons, \
            patch.object(LayerModule._cura_native_core, "layer_get_element_count", return_value = 17) as native_get_element_count, \
            patch.object(LayerModule._cura_native_core, "layer_set_height") as native_height, \
            patch.object(LayerModule._cura_native_core, "layer_set_thickness") as native_thickness, \
            patch.object(LayerModule._cura_native_core, "layer_line_mesh_vertex_count", return_value=11) as native_vertices, \
            patch.object(LayerModule._cura_native_core, "layer_line_mesh_element_count", return_value=13) as native_elements, \
            patch.object(LayerModule._cura_native_core, "layer_create_mesh", return_value={"mesh": True}) as native_create_mesh, \
            patch.object(LayerModule._cura_native_core, "layer_create_jumps", return_value={"jumps": True}) as native_create_jumps, \
            patch.object(LayerModule._cura_native_core, "build_preview_layer_mesh_or_jumps", return_value={"shell": True}) as native_build, \
            patch.object(LayerModule._cura_native_core, "layer_create_mesh_or_jumps_compat", return_value={"compat": True}) as native_build_compat:
        assert LayerModule.Layer.height.fget(layer) == 0.25
        assert LayerModule.Layer.thickness.fget(layer) == 0.4
        assert LayerModule.Layer.polygons.fget(layer) is sentinel_polygons
        assert LayerModule.Layer.elementCount.fget(layer) == 17
        LayerModule.Layer.setHeight(layer, 0.25)
        LayerModule.Layer.setThickness(layer, 0.4)
        assert LayerModule.Layer.lineMeshVertexCount(layer) == 11
        assert LayerModule.Layer.lineMeshElementCount(layer) == 13
        assert LayerModule.Layer.createMesh(layer) == {"mesh": True}
        assert LayerModule.Layer.createJumps(layer) == {"jumps": True}
        assert LayerModule.Layer.createMeshOrJumps(layer, True) == {"shell": True}
        assert LayerModule.Layer._createMeshOrJumpsPython(layer, False) == {"compat": True}

    native_get_height.assert_called_once_with(layer)
    native_get_thickness.assert_called_once_with(layer)
    native_get_polygons.assert_called_once_with(layer)
    native_get_element_count.assert_called_once_with(layer)
    native_height.assert_called_once_with(layer, 0.25)
    native_thickness.assert_called_once_with(layer, 0.4)
    native_vertices.assert_called_once_with(layer)
    native_elements.assert_called_once_with(layer)
    native_create_mesh.assert_called_once_with(layer)
    native_create_jumps.assert_called_once_with(layer)
    native_build.assert_called_once_with(layer, True)
    native_build_compat.assert_called_once_with(layer, False)


def test_layer_preview_constructors_and_color_map_are_native_handoffs():
    with patch.object(LayerModule._cura_native_core, "layer_initialize") as native_layer_initialize:
        layer = LayerModule.Layer(7)

    native_layer_initialize.assert_called_once_with(layer, 7)

    with patch.object(LayerDataBuilderModule.MeshBuilder, "__init__", return_value = None), \
            patch.object(LayerDataBuilderModule._cura_native_core, "layer_data_builder_initialize") as native_builder_initialize:
        builder = LayerDataBuilderModule.LayerDataBuilder()

    native_builder_initialize.assert_called_once_with(builder)

    with patch.object(LayerPolygonModule._cura_native_core, "layer_polygon_get_color_map", return_value = "colors") as native_color_map:
        result = LayerPolygonModule.LayerPolygon.getColorMap()

    assert result == "colors"
    native_color_map.assert_called_once_with(LayerPolygonModule.LayerPolygon)


def test_layer_build_is_a_native_handoff():
    layer = object.__new__(LayerModule.Layer)
    vertices = object()
    colors = object()
    line_dimensions = object()
    feedrates = object()
    extruders = object()
    line_types = object()
    indices = object()

    with patch.object(LayerModule._cura_native_core, "layer_build", return_value=(11, 13)) as native_build:
        result = LayerModule.Layer.build(layer, 3, 5, vertices, colors, line_dimensions, feedrates, extruders, line_types, indices)

    assert result == (11, 13)
    native_build.assert_called_once_with(layer, 3, 5, vertices, colors, line_dimensions, feedrates, extruders, line_types, indices)


def test_layer_polygon_preview_helpers_are_native_handoffs():
    polygon = object.__new__(LayerPolygonModule.LayerPolygon)
    line_types = numpy.array([[1], [8]], dtype=numpy.int32)
    sentinel_colors = numpy.array([[1.0, 0.0, 0.0, 1.0]], dtype=numpy.float32)
    sentinel_flags = numpy.array([[True], [False]], dtype=numpy.bool_)
    sentinel_types = numpy.array([[1], [8]], dtype=numpy.int32)
    sentinel_points = numpy.array([[0.0, 0.0, 0.0]], dtype=numpy.float32)
    sentinel_line_widths = numpy.array([[0.4]], dtype=numpy.float32)
    sentinel_line_thicknesses = numpy.array([[0.2]], dtype=numpy.float32)
    sentinel_line_feedrates = numpy.array([[20.0]], dtype=numpy.float32)
    sentinel_jump_mask = numpy.array([[False]], dtype=numpy.bool_)

    with patch.object(LayerPolygonModule._cura_native_core, "layer_polygon_build_cache") as native_cache, \
            patch.object(LayerPolygonModule._cura_native_core, "layer_polygon_get_extruder", return_value = 2) as native_extruder, \
            patch.object(LayerPolygonModule._cura_native_core, "layer_polygon_get_types", return_value = sentinel_types) as native_types, \
            patch.object(LayerPolygonModule._cura_native_core, "layer_polygon_get_data", return_value = sentinel_points) as native_data, \
            patch.object(LayerPolygonModule._cura_native_core, "layer_polygon_get_element_count", return_value = 10) as native_element_count, \
            patch.object(LayerPolygonModule._cura_native_core, "layer_polygon_get_line_widths", return_value = sentinel_line_widths) as native_line_widths, \
            patch.object(LayerPolygonModule._cura_native_core, "layer_polygon_get_line_thicknesses", return_value = sentinel_line_thicknesses) as native_line_thicknesses, \
            patch.object(LayerPolygonModule._cura_native_core, "layer_polygon_get_line_feedrates", return_value = sentinel_line_feedrates) as native_line_feedrates, \
            patch.object(LayerPolygonModule._cura_native_core, "layer_polygon_get_jump_mask", return_value = sentinel_jump_mask) as native_jump_mask, \
            patch.object(LayerPolygonModule._cura_native_core, "layer_polygon_get_mesh_line_count", return_value = 7) as native_mesh_line_count, \
            patch.object(LayerPolygonModule._cura_native_core, "layer_polygon_get_jump_count", return_value = 3) as native_jump_count, \
            patch.object(LayerPolygonModule._cura_native_core, "layer_polygon_get_colors", return_value = sentinel_colors) as native_colors, \
            patch.object(LayerPolygonModule._cura_native_core, "layer_polygon_map_line_type_to_color", return_value=numpy.array([[0.5, 0.5, 0.5, 1.0]], dtype=numpy.float32)) as native_map, \
            patch.object(LayerPolygonModule._cura_native_core, "layer_polygon_is_infill_or_skin_type", return_value=sentinel_flags) as native_flags, \
            patch.object(LayerPolygonModule._cura_native_core, "layer_polygon_line_mesh_vertex_count", return_value=7) as native_vertices, \
            patch.object(LayerPolygonModule._cura_native_core, "layer_polygon_line_mesh_element_count", return_value=5) as native_elements, \
            patch.object(LayerPolygonModule._cura_native_core, "layer_polygon_line_lengths", return_value=numpy.array([1.5], dtype=numpy.float32)) as native_lengths, \
            patch.object(LayerPolygonModule._cura_native_core, "layer_polygon_get_normals", return_value=numpy.array([[0.0, 0.0, 1.0]], dtype=numpy.float32)) as native_normals:
        LayerPolygonModule.LayerPolygon.buildCache(polygon)
        assert LayerPolygonModule.LayerPolygon.extruder.fget(polygon) == 2
        assert numpy.array_equal(LayerPolygonModule.LayerPolygon.types.fget(polygon), sentinel_types)
        assert numpy.array_equal(LayerPolygonModule.LayerPolygon.data.fget(polygon), sentinel_points)
        assert LayerPolygonModule.LayerPolygon.elementCount.fget(polygon) == 10
        assert numpy.array_equal(LayerPolygonModule.LayerPolygon.lineWidths.fget(polygon), sentinel_line_widths)
        assert numpy.array_equal(LayerPolygonModule.LayerPolygon.lineThicknesses.fget(polygon), sentinel_line_thicknesses)
        assert numpy.array_equal(LayerPolygonModule.LayerPolygon.lineFeedrates.fget(polygon), sentinel_line_feedrates)
        assert numpy.array_equal(LayerPolygonModule.LayerPolygon.jumpMask.fget(polygon), sentinel_jump_mask)
        assert LayerPolygonModule.LayerPolygon.meshLineCount.fget(polygon) == 7
        assert LayerPolygonModule.LayerPolygon.jumpCount.fget(polygon) == 3
        assert numpy.array_equal(LayerPolygonModule.LayerPolygon.getColors(polygon), sentinel_colors)
        assert numpy.array_equal(LayerPolygonModule.LayerPolygon.mapLineTypeToColor(polygon, line_types), numpy.array([[0.5, 0.5, 0.5, 1.0]], dtype=numpy.float32))
        assert numpy.array_equal(LayerPolygonModule.LayerPolygon.isInfillOrSkinType(polygon, line_types), sentinel_flags)
        assert LayerPolygonModule.LayerPolygon.lineMeshVertexCount(polygon) == 7
        assert LayerPolygonModule.LayerPolygon.lineMeshElementCount(polygon) == 5
        assert numpy.array_equal(LayerPolygonModule.LayerPolygon.lineLengths.fget(polygon), numpy.array([1.5], dtype=numpy.float32))
        assert numpy.array_equal(LayerPolygonModule.LayerPolygon.getNormals(polygon), numpy.array([[0.0, 0.0, 1.0]], dtype=numpy.float32))

    native_cache.assert_called_once_with(polygon)
    native_extruder.assert_called_once_with(polygon)
    native_types.assert_called_once_with(polygon)
    native_data.assert_called_once_with(polygon)
    native_element_count.assert_called_once_with(polygon)
    native_line_widths.assert_called_once_with(polygon)
    native_line_thicknesses.assert_called_once_with(polygon)
    native_line_feedrates.assert_called_once_with(polygon)
    native_jump_mask.assert_called_once_with(polygon)
    native_mesh_line_count.assert_called_once_with(polygon)
    native_jump_count.assert_called_once_with(polygon)
    native_colors.assert_called_once_with(polygon)
    native_map.assert_called_once_with(polygon, line_types)
    native_flags.assert_called_once_with(polygon, line_types)
    native_vertices.assert_called_once_with(polygon)
    native_elements.assert_called_once_with(polygon)
    native_lengths.assert_called_once_with(polygon)
    native_normals.assert_called_once_with(polygon)


def test_layer_polygon_build_is_a_native_handoff():
    polygon = object.__new__(LayerPolygonModule.LayerPolygon)
    vertices = object()
    colors = object()
    line_dimensions = object()
    feedrates = object()
    extruders = object()
    line_types = object()
    indices = object()

    with patch.object(LayerPolygonModule._cura_native_core, "layer_polygon_build") as native_build:
        LayerPolygonModule.LayerPolygon.build(polygon, 3, 5, vertices, colors, line_dimensions, feedrates, extruders, line_types, indices)

    native_build.assert_called_once_with(polygon, 3, 5, vertices, colors, line_dimensions, feedrates, extruders, line_types, indices)


def test_layer_polygon_constructor_is_a_native_handoff():
    line_types = numpy.array([[1], [8]], dtype=numpy.uint8)
    points = numpy.array([[0.0, 0.0, 0.0], [1.0, 0.0, 0.0]], dtype=numpy.float32)
    line_widths = numpy.array([[0.4], [0.1]], dtype=numpy.float32)
    line_thicknesses = numpy.array([[0.2], [0.05]], dtype=numpy.float32)
    line_feedrates = numpy.array([[25.0], [10.0]], dtype=numpy.float32)

    with patch.object(LayerPolygonModule._cura_native_core, "layer_polygon_initialize") as native_initialize:
        polygon = LayerPolygonModule.LayerPolygon(2, line_types, points, line_widths, line_thicknesses, line_feedrates)

    assert polygon.extruder == 2
    native_initialize.assert_called_once_with(polygon)


def test_setting_visibility_model_shell_is_native_handoff():
    preferences = MagicMock()
    preferences.preferenceChanged.connect = MagicMock()

    with patch.object(SettingVisibilityPresetsModelModule._cura_native_core, "setting_visibility_model_initialize") as native_initialize:
        model = SettingVisibilityPresetsModelModule.SettingVisibilityPresetsModel(preferences)

    native_initialize.assert_called_once_with(model, preferences)
    preferences.preferenceChanged.connect.assert_not_called()

    shell = type("SettingVisibilityShell", (), {})()
    with patch.object(SettingVisibilityPresetsModelModule._cura_native_core, "setting_visibility_model_get_preset_by_id", return_value = "preset") as native_get_preset, \
            patch.object(SettingVisibilityPresetsModelModule._cura_native_core, "setting_visibility_model_get_items", return_value = ["item"]) as native_get_items, \
            patch.object(SettingVisibilityPresetsModelModule._cura_native_core, "setting_visibility_model_get_active_preset", return_value = "basic") as native_get_active, \
            patch.object(SettingVisibilityPresetsModelModule._cura_native_core, "setting_visibility_model_set_active_preset") as native_set_active, \
            patch.object(SettingVisibilityPresetsModelModule._cura_native_core, "setting_visibility_model_on_preferences_changed") as native_preferences_changed:
        assert SettingVisibilityPresetsModelModule.SettingVisibilityPresetsModel.getVisibilityPresetById(shell, "basic") == "preset"
        assert SettingVisibilityPresetsModelModule.SettingVisibilityPresetsModel.items.fget(shell) == ["item"]
        assert SettingVisibilityPresetsModelModule.SettingVisibilityPresetsModel.activePreset.fget(shell) == "basic"
        SettingVisibilityPresetsModelModule.SettingVisibilityPresetsModel.setActivePreset(shell, "basic")
        SettingVisibilityPresetsModelModule.SettingVisibilityPresetsModel._onPreferencesChanged(shell, "general/visible_settings")

    native_get_preset.assert_called_once_with(shell, "basic")
    native_get_items.assert_called_once_with(shell)
    native_get_active.assert_called_once_with(shell)
    native_set_active.assert_called_once_with(shell, "basic")
    native_preferences_changed.assert_called_once_with(shell, "general/visible_settings")


def test_objects_model_shell_is_native_handoff():
    with patch.object(ObjectsModelModule.ListModel, "__init__", return_value=None), \
            patch.object(ObjectsModelModule._cura_native_core, "objects_model_initialize") as native_initialize:
        created = ObjectsModelModule.ObjectsModel()

    native_initialize.assert_called_once_with(created)

    shell = type("ObjectsModelShell", (), {})()
    with ExitStack() as stack:
        native_set_build_plate = stack.enter_context(patch.object(ObjectsModelModule._cura_native_core, "objects_model_set_active_build_plate"))
        native_get_nodes = stack.enter_context(patch.object(ObjectsModelModule._cura_native_core, "objects_model_get_nodes", return_value=["node"]))
        native_scene_changed = stack.enter_context(patch.object(ObjectsModelModule._cura_native_core, "objects_model_on_scene_changed"))
        native_schedule = stack.enter_context(patch.object(ObjectsModelModule._cura_native_core, "objects_model_schedule_update"))
        native_update = stack.enter_context(patch.object(ObjectsModelModule._cura_native_core, "objects_model_update"))

        ObjectsModelModule.ObjectsModel.setActiveBuildPlate(shell, 3)
        assert ObjectsModelModule.ObjectsModel.getNodes(shell) == ["node"]
        ObjectsModelModule.ObjectsModel._updateSceneDelayed(shell, object())
        ObjectsModelModule.ObjectsModel._updateDelayed(shell)
        ObjectsModelModule.ObjectsModel._updateMeasured(shell)

    native_set_build_plate.assert_called_once_with(shell, 3)
    native_get_nodes.assert_called_once_with(shell)
    native_scene_changed.assert_called_once_with(shell, ANY)
    native_schedule.assert_called_once_with(shell)
    native_update.assert_called_once_with(shell)


def test_objects_model_profiled_update_is_a_native_handoff():
    shell = type("ObjectsModelShell", (), {})()

    with patch.object(ObjectsModelModule._cura_native_core, "objects_model_profiled_update") as native_profiled_update:
        ObjectsModelModule.ObjectsModel._update(shell)

    native_profiled_update.assert_called_once_with(shell)


def test_convex_hull_decorator_setup_shell_is_native_handoff():
    with patch.object(ConvexHullDecoratorModule.SceneNodeDecorator, "__init__", return_value = None), \
            patch.object(ConvexHullDecoratorModule._cura_native_core, "convex_hull_decorator_initialize") as native_initialize:
        created = ConvexHullDecoratorModule.ConvexHullDecorator()

    native_initialize.assert_called_once_with(created)

    shell = type("ConvexHullShell", (), {})()
    node = object()
    with ExitStack() as stack:
        native_create_timer = stack.enter_context(patch.object(ConvexHullDecoratorModule._cura_native_core, "convex_hull_decorator_create_timer"))
        native_set_node = stack.enter_context(patch.object(ConvexHullDecoratorModule._cura_native_core, "convex_hull_decorator_set_node"))
        native_recompute_delayed = stack.enter_context(patch.object(ConvexHullDecoratorModule._cura_native_core, "convex_hull_decorator_recompute_delayed"))
        native_recompute = stack.enter_context(patch.object(ConvexHullDecoratorModule._cura_native_core, "convex_hull_decorator_recompute"))
        native_on_changed = stack.enter_context(patch.object(ConvexHullDecoratorModule._cura_native_core, "convex_hull_decorator_on_changed"))
        native_setting_changed = stack.enter_context(patch.object(ConvexHullDecoratorModule._cura_native_core, "convex_hull_decorator_on_setting_value_changed"))
        native_global_stack_changed = stack.enter_context(patch.object(ConvexHullDecoratorModule._cura_native_core, "convex_hull_decorator_on_global_stack_changed"))
        native_get_setting_property = stack.enter_context(patch.object(ConvexHullDecoratorModule._cura_native_core, "convex_hull_decorator_get_setting_property", return_value = "value"))
        native_has_group_parent = stack.enter_context(patch.object(ConvexHullDecoratorModule._cura_native_core, "convex_hull_decorator_has_group_as_parent", return_value = True))
        native_is_descendant = stack.enter_context(patch.object(ConvexHullDecoratorModule._cura_native_core, "convex_hull_decorator_is_descendant", return_value = True))
        native_is_singular = stack.enter_context(patch.object(ConvexHullDecoratorModule._cura_native_core, "convex_hull_decorator_is_singular_one_at_a_time_node", return_value = False))
        native_get_adhesion = stack.enter_context(patch.object(ConvexHullDecoratorModule._cura_native_core, "convex_hull_decorator_get_adhesion_area", return_value = "adhesion"))
        native_get_head_full = stack.enter_context(patch.object(ConvexHullDecoratorModule._cura_native_core, "convex_hull_decorator_get_head_full", return_value = "head_full"))
        native_compute_2d = stack.enter_context(patch.object(ConvexHullDecoratorModule._cura_native_core, "convex_hull_decorator_compute_2d", return_value = "offset"))
        native_get_convex_hull = stack.enter_context(patch.object(ConvexHullDecoratorModule._cura_native_core, "convex_hull_decorator_get_convex_hull", return_value = "convex"))
        native_get_convex_hull_head = stack.enter_context(patch.object(ConvexHullDecoratorModule._cura_native_core, "convex_hull_decorator_get_convex_hull_head", return_value = "head"))
        native_get_convex_hull_boundary = stack.enter_context(patch.object(ConvexHullDecoratorModule._cura_native_core, "convex_hull_decorator_get_convex_hull_boundary", return_value = "boundary"))
        native_get_printing_area = stack.enter_context(patch.object(ConvexHullDecoratorModule._cura_native_core, "convex_hull_decorator_get_printing_area", return_value = "printing_area"))
        native_get_head_and_fans = stack.enter_context(patch.object(ConvexHullDecoratorModule._cura_native_core, "convex_hull_decorator_get_head_and_fans", return_value = "head_and_fans"))
        native_compute_head_min = stack.enter_context(patch.object(ConvexHullDecoratorModule._cura_native_core, "convex_hull_decorator_compute_head_min", return_value = "head_min"))
        native_compute_head_full = stack.enter_context(patch.object(ConvexHullDecoratorModule._cura_native_core, "convex_hull_decorator_compute_head_full", return_value = "head_full_helper"))
        native_add_adhesion_margin = stack.enter_context(patch.object(ConvexHullDecoratorModule._cura_native_core, "convex_hull_decorator_add_adhesion_margin", return_value = "adhesion_margin"))
        native_offset_hull = stack.enter_context(patch.object(ConvexHullDecoratorModule._cura_native_core, "convex_hull_decorator_offset_hull", return_value = "offset_hull"))
        poly = object()
        ConvexHullDecoratorModule.ConvexHullDecorator.createRecomputeConvexHullTimer(shell)
        ConvexHullDecoratorModule.ConvexHullDecorator.setNode(shell, node)
        ConvexHullDecoratorModule.ConvexHullDecorator.recomputeConvexHullDelayed(shell)
        ConvexHullDecoratorModule.ConvexHullDecorator.recomputeConvexHull(shell)
        ConvexHullDecoratorModule.ConvexHullDecorator._onChanged(shell)
        ConvexHullDecoratorModule.ConvexHullDecorator._onSettingValueChanged(shell, "speed", "value")
        ConvexHullDecoratorModule.ConvexHullDecorator._onGlobalStackChanged(shell)
        assert ConvexHullDecoratorModule.ConvexHullDecorator._getSettingProperty(shell, "speed", "value") == "value"
        assert ConvexHullDecoratorModule.ConvexHullDecorator.hasGroupAsParent(node) is True
        assert ConvexHullDecoratorModule.ConvexHullDecorator._ConvexHullDecorator__isDescendant(shell, "root", node) is True
        assert ConvexHullDecoratorModule.ConvexHullDecorator._isSingularOneAtATimeNode(shell) is False
        assert ConvexHullDecoratorModule.ConvexHullDecorator.getAdhesionArea(shell) == "adhesion"
        assert ConvexHullDecoratorModule.ConvexHullDecorator.getConvexHullHeadFull(shell) == "head_full"
        assert ConvexHullDecoratorModule.ConvexHullDecorator._compute2DConvexHull(shell) == "offset"
        assert ConvexHullDecoratorModule.ConvexHullDecorator.getConvexHull(shell) == "convex"
        assert ConvexHullDecoratorModule.ConvexHullDecorator.getConvexHullHead(shell) == "head"
        assert ConvexHullDecoratorModule.ConvexHullDecorator.getConvexHullBoundary(shell) == "boundary"
        assert ConvexHullDecoratorModule.ConvexHullDecorator.getPrintingArea(shell) == "printing_area"
        assert ConvexHullDecoratorModule.ConvexHullDecorator._getHeadAndFans(shell) == "head_and_fans"
        assert ConvexHullDecoratorModule.ConvexHullDecorator._compute2DConvexHeadMin(shell) == "head_min"
        assert ConvexHullDecoratorModule.ConvexHullDecorator._compute2DConvexHeadFull(shell) == "head_full_helper"
        assert ConvexHullDecoratorModule.ConvexHullDecorator._add2DAdhesionMargin(shell, poly) == "adhesion_margin"
        assert ConvexHullDecoratorModule.ConvexHullDecorator._offsetHull(shell, poly) == "offset_hull"

    native_create_timer.assert_called_once_with(shell)
    native_set_node.assert_called_once_with(shell, node)
    native_recompute_delayed.assert_called_once_with(shell)
    native_recompute.assert_called_once_with(shell)
    native_on_changed.assert_called_once_with(shell)
    native_setting_changed.assert_called_once_with(shell, "speed", "value")
    native_global_stack_changed.assert_called_once_with(shell)
    native_get_setting_property.assert_called_once_with(shell, "speed", "value")
    native_has_group_parent.assert_called_once_with(node)
    native_is_descendant.assert_called_once_with("root", node)
    native_is_singular.assert_called_once_with(shell)
    native_get_adhesion.assert_called_once_with(shell)
    native_get_head_full.assert_called_once_with(shell)
    native_compute_2d.assert_called_once_with(shell)
    native_get_convex_hull.assert_called_once_with(shell)
    native_get_convex_hull_head.assert_called_once_with(shell)
    native_get_convex_hull_boundary.assert_called_once_with(shell)
    native_get_printing_area.assert_called_once_with(shell)
    native_get_head_and_fans.assert_called_once_with(shell)
    native_compute_head_min.assert_called_once_with(shell)
    native_compute_head_full.assert_called_once_with(shell)
    native_add_adhesion_margin.assert_called_once_with(shell, poly)
    native_offset_hull.assert_called_once_with(shell, poly)


def test_convex_hull_decorator_profiled_compute_2d_is_a_native_handoff():
    shell = type("ConvexHullShell", (), {})()

    with patch.object(ConvexHullDecoratorModule._cura_native_core, "convex_hull_decorator_profiled_compute_2d", return_value = "offset") as native_profiled_compute:
        result = ConvexHullDecoratorModule.ConvexHullDecorator._compute2DConvexHull(shell)

    assert result == "offset"
    native_profiled_compute.assert_called_once_with(shell)


def test_convex_hull_decorator_cache_reset_is_a_native_handoff():
    shell = type("ConvexHullShell", (), {})()

    with patch.object(ConvexHullDecoratorModule._cura_native_core, "convex_hull_decorator_init_cache") as native_cache_reset:
        ConvexHullDecoratorModule.ConvexHullDecorator._init2DConvexHullCache(shell)

    native_cache_reset.assert_called_once_with(shell)


def test_cura_engine_backend_lifecycle_helpers_are_native_handoffs():
    backend = type("BackendShell", (), {})()

    with ExitStack() as stack:
        native_initialize = stack.enter_context(patch.object(CuraEngineBackendModule._cura_native_core, "backend_initialize"))
        native_close = stack.enter_context(patch.object(CuraEngineBackendModule._cura_native_core, "backend_close"))
        native_get_command = stack.enter_context(patch.object(CuraEngineBackendModule._cura_native_core, "backend_get_engine_command", return_value=["engine"]))
        native_start_engine = stack.enter_context(patch.object(CuraEngineBackendModule._cura_native_core, "backend_start_engine"))
        native_begin_threads = stack.enter_context(patch.object(CuraEngineBackendModule._cura_native_core, "backend_begin_log_threads"))
        native_terminate_old = stack.enter_context(patch.object(CuraEngineBackendModule._cura_native_core, "backend_ensure_old_process_terminated"))
        native_flush_log = stack.enter_context(patch.object(CuraEngineBackendModule._cura_native_core, "backend_flush_backend_log"))
        native_run_process = stack.enter_context(patch.object(CuraEngineBackendModule._cura_native_core, "backend_run_engine_process", return_value=object()))
        native_store_thread = stack.enter_context(patch.object(CuraEngineBackendModule._cura_native_core, "backend_store_output_log_thread"))
        native_log_line = stack.enter_context(patch.object(CuraEngineBackendModule._cura_native_core, "backend_log_line"))
        native_start_plugins = stack.enter_context(patch.object(CuraEngineBackendModule._cura_native_core, "backend_start_plugins"))
        native_stop_plugins = stack.enter_context(patch.object(CuraEngineBackendModule._cura_native_core, "backend_stop_plugins"))
        native_stop_slicing = stack.enter_context(patch.object(CuraEngineBackendModule._cura_native_core, "backend_stop_slicing"))
        native_terminate = stack.enter_context(patch.object(CuraEngineBackendModule._cura_native_core, "backend_terminate"))
        native_create_socket = stack.enter_context(patch.object(CuraEngineBackendModule._cura_native_core, "backend_create_socket"))
        native_socket_error = stack.enter_context(patch.object(CuraEngineBackendModule._cura_native_core, "backend_on_socket_error"))
        native_connected = stack.enter_context(patch.object(CuraEngineBackendModule._cura_native_core, "backend_on_connected"))
        native_tool_start = stack.enter_context(patch.object(CuraEngineBackendModule._cura_native_core, "backend_on_tool_operation_started"))
        native_tool_stop = stack.enter_context(patch.object(CuraEngineBackendModule._cura_native_core, "backend_on_tool_operation_stopped"))
        native_quit = stack.enter_context(patch.object(CuraEngineBackendModule._cura_native_core, "backend_on_quit"))
        native_global_stack = stack.enter_context(patch.object(CuraEngineBackendModule._cura_native_core, "backend_on_global_stack_changed"))
        native_enable_timer = stack.enter_context(patch.object(CuraEngineBackendModule._cura_native_core, "backend_enable_timer"))
        native_disable_timer = stack.enter_context(patch.object(CuraEngineBackendModule._cura_native_core, "backend_disable_timer"))
        native_preferences = stack.enter_context(patch.object(CuraEngineBackendModule._cura_native_core, "backend_on_preferences_changed"))
        native_tickle = stack.enter_context(patch.object(CuraEngineBackendModule._cura_native_core, "backend_tickle"))
        CuraEngineBackendModule.CuraEngineBackend.initialize(backend)
        CuraEngineBackendModule.CuraEngineBackend.close(backend)
        assert CuraEngineBackendModule.CuraEngineBackend.getEngineCommand(backend) == ["engine"]
        CuraEngineBackendModule.CuraEngineBackend.startEngine(backend)
        CuraEngineBackendModule.CuraEngineBackend._beginThreads(backend)
        CuraEngineBackendModule.CuraEngineBackend._ensureOldProcessIsTerminated(backend)
        CuraEngineBackendModule.CuraEngineBackend._flushBackendLog(backend)
        CuraEngineBackendModule.CuraEngineBackend._runEngineProcess(backend, ["engine"])
        CuraEngineBackendModule.CuraEngineBackend._storeOutputToLogThread(backend, object())
        CuraEngineBackendModule.CuraEngineBackend._storeStderrToLogThread(backend, object())
        CuraEngineBackendModule.CuraEngineBackend._backendLog(backend, b"log")
        CuraEngineBackendModule.CuraEngineBackend.startPlugins(backend)
        CuraEngineBackendModule.CuraEngineBackend.stopPlugins(backend)
        CuraEngineBackendModule.CuraEngineBackend.stopSlicing(backend)
        CuraEngineBackendModule.CuraEngineBackend._terminate(backend)
        CuraEngineBackendModule.CuraEngineBackend._createSocket(backend)
        CuraEngineBackendModule.CuraEngineBackend._onSocketError(backend, object())
        CuraEngineBackendModule.CuraEngineBackend._onBackendConnected(backend)
        CuraEngineBackendModule.CuraEngineBackend._onToolOperationStarted(backend, object())
        CuraEngineBackendModule.CuraEngineBackend._onToolOperationStopped(backend, object())
        CuraEngineBackendModule.CuraEngineBackend._onBackendQuit(backend)
        CuraEngineBackendModule.CuraEngineBackend._onGlobalStackChanged(backend)
        CuraEngineBackendModule.CuraEngineBackend.enableTimer(backend)
        CuraEngineBackendModule.CuraEngineBackend.disableTimer(backend)
        CuraEngineBackendModule.CuraEngineBackend._onPreferencesChanged(backend, "general/auto_slice")
        CuraEngineBackendModule.CuraEngineBackend.tickle(backend)

    native_initialize.assert_called_once_with(backend)
    native_close.assert_called_once_with(backend)
    native_get_command.assert_called_once_with(backend)
    native_start_engine.assert_called_once_with(backend)
    native_begin_threads.assert_called_once_with(backend)
    native_terminate_old.assert_called_once_with(backend)
    native_flush_log.assert_called_once_with(backend)
    native_run_process.assert_called_once_with(backend, ["engine"])
    assert native_store_thread.call_args_list[0].args == (backend, ANY, True)
    assert native_store_thread.call_args_list[1].args == (backend, ANY, False)
    native_log_line.assert_called_once_with(backend, b"log")
    native_start_plugins.assert_called_once_with(backend)
    native_stop_plugins.assert_called_once_with(backend)
    native_stop_slicing.assert_called_once_with(backend)
    native_terminate.assert_called_once_with(backend)
    native_create_socket.assert_called_once_with(backend, None)
    native_socket_error.assert_called_once_with(backend, ANY)
    native_connected.assert_called_once_with(backend)
    native_tool_start.assert_called_once_with(backend)
    native_tool_stop.assert_called_once_with(backend)
    native_quit.assert_called_once_with(backend)
    native_global_stack.assert_called_once_with(backend)
    native_enable_timer.assert_called_once_with(backend)
    native_disable_timer.assert_called_once_with(backend)
    native_preferences.assert_called_once_with(backend, "general/auto_slice")
    native_tickle.assert_called_once_with(backend)


def test_um3_manager_public_entrypoints_are_native_handoffs():
    local_manager = object.__new__(LocalClusterOutputDeviceManagerModule.LocalClusterOutputDeviceManager)
    cloud_manager = object.__new__(CloudOutputDeviceManagerModule.CloudOutputDeviceManager)
    callback = MagicMock()
    device = MagicMock()
    status = MagicMock()
    properties = {b"machine": b"S5"}

    with ExitStack() as stack:
        native_local_start = stack.enter_context(patch.object(LocalClusterOutputDeviceManagerModule._cura_native_core, "local_cluster_output_device_manager_start"))
        native_local_stop = stack.enter_context(patch.object(LocalClusterOutputDeviceManagerModule._cura_native_core, "local_cluster_output_device_manager_stop"))
        native_local_restart = stack.enter_context(patch.object(LocalClusterOutputDeviceManagerModule._cura_native_core, "local_cluster_output_device_manager_start_discovery"))
        native_local_add = stack.enter_context(patch.object(LocalClusterOutputDeviceManagerModule._cura_native_core, "local_cluster_output_device_manager_add_manual_device"))
        native_local_remove = stack.enter_context(patch.object(LocalClusterOutputDeviceManagerModule._cura_native_core, "local_cluster_output_device_manager_remove_manual_device"))
        native_local_refresh = stack.enter_context(patch.object(LocalClusterOutputDeviceManagerModule._cura_native_core, "local_cluster_output_device_manager_refresh_connections"))
        native_local_get = stack.enter_context(patch.object(LocalClusterOutputDeviceManagerModule._cura_native_core, "local_cluster_output_device_manager_get_discovered_devices", return_value={"device": object()}))
        native_local_get_stored = stack.enter_context(patch.object(LocalClusterOutputDeviceManagerModule._cura_native_core, "local_cluster_output_device_manager_get_stored_manual_addresses", return_value=["10.0.0.8"]))
        native_local_store = stack.enter_context(patch.object(LocalClusterOutputDeviceManagerModule._cura_native_core, "local_cluster_output_device_manager_store_manual_address"))
        native_local_remove_stored = stack.enter_context(patch.object(LocalClusterOutputDeviceManagerModule._cura_native_core, "local_cluster_output_device_manager_remove_stored_manual_address"))
        native_local_types = stack.enter_context(patch.object(LocalClusterOutputDeviceManagerModule._cura_native_core, "local_cluster_output_device_manager_get_printer_type_identifiers", return_value={"S5": "ultimaker_s5"}))
        native_local_discovered = stack.enter_context(patch.object(LocalClusterOutputDeviceManagerModule._cura_native_core, "local_cluster_output_device_manager_on_device_discovered"))
        native_local_removed = stack.enter_context(patch.object(LocalClusterOutputDeviceManagerModule._cura_native_core, "local_cluster_output_device_manager_on_discovered_device_removed"))
        native_local_manual_response = stack.enter_context(patch.object(LocalClusterOutputDeviceManagerModule._cura_native_core, "local_cluster_output_device_manager_on_check_manual_device_response"))
        native_local_associate = stack.enter_context(patch.object(LocalClusterOutputDeviceManagerModule._cura_native_core, "local_cluster_output_device_manager_associate_active_machine_with_printer_device"))
        native_cloud_start = stack.enter_context(patch.object(CloudOutputDeviceManagerModule._cura_native_core, "cloud_output_device_manager_start"))
        native_cloud_stop = stack.enter_context(patch.object(CloudOutputDeviceManagerModule._cura_native_core, "cloud_output_device_manager_stop"))
        native_cloud_refresh = stack.enter_context(patch.object(CloudOutputDeviceManagerModule._cura_native_core, "cloud_output_device_manager_refresh_connections"))
        native_cloud_login = stack.enter_context(patch.object(CloudOutputDeviceManagerModule._cura_native_core, "cloud_output_device_manager_on_login_state_changed"))
        native_cloud_clusters = stack.enter_context(patch.object(CloudOutputDeviceManagerModule._cura_native_core, "cloud_output_device_manager_get_remote_clusters"))
        native_cloud_create_stacks = stack.enter_context(patch.object(CloudOutputDeviceManagerModule._cura_native_core, "cloud_output_device_manager_create_machine_stacks"))
        native_cloud_update_outdated = stack.enter_context(patch.object(CloudOutputDeviceManagerModule._cura_native_core, "cloud_output_device_manager_update_outdated_machine"))
        native_cloud_create_machine = stack.enter_context(patch.object(CloudOutputDeviceManagerModule._cura_native_core, "cloud_output_device_manager_create_machine_from_discovered_device", return_value=True))
        native_cloud_connect_active = stack.enter_context(patch.object(CloudOutputDeviceManagerModule._cura_native_core, "cloud_output_device_manager_connect_to_active_machine"))
        native_cloud_set_metadata = stack.enter_context(patch.object(CloudOutputDeviceManagerModule._cura_native_core, "cloud_output_device_manager_set_output_device_metadata"))
        native_cloud_connect_abstract = stack.enter_context(patch.object(CloudOutputDeviceManagerModule._cura_native_core, "cloud_output_device_manager_connect_to_abstract_output_device"))
        native_cloud_connect_device = stack.enter_context(patch.object(CloudOutputDeviceManagerModule._cura_native_core, "cloud_output_device_manager_connect_to_output_device"))
        native_cloud_finished = stack.enter_context(patch.object(CloudOutputDeviceManagerModule._cura_native_core, "cloud_output_device_manager_on_get_remote_clusters_finished"))
        native_cloud_failed = stack.enter_context(patch.object(CloudOutputDeviceManagerModule._cura_native_core, "cloud_output_device_manager_on_get_remote_cluster_failed"))
        native_cloud_update_online = stack.enter_context(patch.object(CloudOutputDeviceManagerModule._cura_native_core, "cloud_output_device_manager_update_online_printers"))
        native_cloud_removed_from_account = stack.enter_context(patch.object(CloudOutputDeviceManagerModule._cura_native_core, "cloud_output_device_manager_devices_removed_from_account"))
        native_cloud_removed = stack.enter_context(patch.object(CloudOutputDeviceManagerModule._cura_native_core, "cloud_output_device_manager_on_discovered_device_removed"))

        LocalClusterOutputDeviceManagerModule.LocalClusterOutputDeviceManager.start(local_manager)
        LocalClusterOutputDeviceManagerModule.LocalClusterOutputDeviceManager.stop(local_manager)
        LocalClusterOutputDeviceManagerModule.LocalClusterOutputDeviceManager.startDiscovery(local_manager)
        LocalClusterOutputDeviceManagerModule.LocalClusterOutputDeviceManager.addManualDevice(local_manager, "10.0.0.8", callback)
        LocalClusterOutputDeviceManagerModule.LocalClusterOutputDeviceManager.removeManualDevice(local_manager, "device-id", "10.0.0.8")
        LocalClusterOutputDeviceManagerModule.LocalClusterOutputDeviceManager.refreshConnections(local_manager)
        assert LocalClusterOutputDeviceManagerModule.LocalClusterOutputDeviceManager.getDiscoveredDevices(local_manager) == {"device": ANY}
        assert LocalClusterOutputDeviceManagerModule.LocalClusterOutputDeviceManager._getStoredManualAddresses(local_manager) == ["10.0.0.8"]
        LocalClusterOutputDeviceManagerModule.LocalClusterOutputDeviceManager._storeManualAddress(local_manager, "10.0.0.8")
        LocalClusterOutputDeviceManagerModule.LocalClusterOutputDeviceManager._removeStoredManualAddress(local_manager, "10.0.0.8")
        assert LocalClusterOutputDeviceManagerModule.LocalClusterOutputDeviceManager._getPrinterTypeIdentifiers() == {"S5": "ultimaker_s5"}
        LocalClusterOutputDeviceManagerModule.LocalClusterOutputDeviceManager._onDeviceDiscovered(local_manager, "id", "10.0.0.8", properties)
        LocalClusterOutputDeviceManagerModule.LocalClusterOutputDeviceManager._onDiscoveredDeviceRemoved(local_manager, "id")
        LocalClusterOutputDeviceManagerModule.LocalClusterOutputDeviceManager._onCheckManualDeviceResponse(local_manager, "10.0.0.8", status, callback)
        LocalClusterOutputDeviceManagerModule.LocalClusterOutputDeviceManager.associateActiveMachineWithPrinterDevice(local_manager, device)

        CloudOutputDeviceManagerModule.CloudOutputDeviceManager.start(cloud_manager)
        CloudOutputDeviceManagerModule.CloudOutputDeviceManager.stop(cloud_manager)
        CloudOutputDeviceManagerModule.CloudOutputDeviceManager.refreshConnections(cloud_manager)
        CloudOutputDeviceManagerModule.CloudOutputDeviceManager._onLoginStateChanged(cloud_manager, True)
        CloudOutputDeviceManagerModule.CloudOutputDeviceManager._getRemoteClusters(cloud_manager)
        CloudOutputDeviceManagerModule.CloudOutputDeviceManager._createMachineStacksForDiscoveredClusters(cloud_manager, [object()])
        CloudOutputDeviceManagerModule.CloudOutputDeviceManager._updateOutdatedMachine(cloud_manager, object(), object())
        assert CloudOutputDeviceManagerModule.CloudOutputDeviceManager._createMachineFromDiscoveredDevice(cloud_manager, "cluster-1", True) is True
        CloudOutputDeviceManagerModule.CloudOutputDeviceManager._connectToActiveMachine(cloud_manager)
        CloudOutputDeviceManagerModule.CloudOutputDeviceManager._setOutputDeviceMetadata(cloud_manager, device, object())
        CloudOutputDeviceManagerModule.CloudOutputDeviceManager._connectToAbstractOutputDevice(cloud_manager, device, object())
        CloudOutputDeviceManagerModule.CloudOutputDeviceManager._connectToOutputDevice(cloud_manager, device, object())
        CloudOutputDeviceManagerModule.CloudOutputDeviceManager._onGetRemoteClustersFinished(cloud_manager, [object()])
        CloudOutputDeviceManagerModule.CloudOutputDeviceManager._onGetRemoteClusterFailed(cloud_manager, MagicMock(), MagicMock())
        CloudOutputDeviceManagerModule.CloudOutputDeviceManager._updateOnlinePrinters({"cluster": object()})
        CloudOutputDeviceManagerModule.CloudOutputDeviceManager._devicesRemovedFromAccount(cloud_manager, {"cluster"})
        CloudOutputDeviceManagerModule.CloudOutputDeviceManager._onDiscoveredDeviceRemoved(cloud_manager, "cluster")

    native_local_start.assert_called_once_with(local_manager)
    native_local_stop.assert_called_once_with(local_manager)
    native_local_restart.assert_called_once_with(local_manager)
    native_local_add.assert_called_once_with(local_manager, "10.0.0.8", callback)
    native_local_remove.assert_called_once_with(local_manager, "device-id", "10.0.0.8")
    native_local_refresh.assert_called_once_with(local_manager)
    native_local_get.assert_called_once_with(local_manager)
    native_local_get_stored.assert_called_once_with(local_manager)
    native_local_store.assert_called_once_with(local_manager, "10.0.0.8")
    native_local_remove_stored.assert_called_once_with(local_manager, "10.0.0.8")
    native_local_types.assert_called_once_with()
    native_local_discovered.assert_called_once_with(local_manager, "id", "10.0.0.8", properties)
    native_local_removed.assert_called_once_with(local_manager, "id")
    native_local_manual_response.assert_called_once_with(local_manager, "10.0.0.8", status, callback)
    native_local_associate.assert_called_once_with(local_manager, device)
    native_cloud_start.assert_called_once_with(cloud_manager)
    native_cloud_stop.assert_called_once_with(cloud_manager)
    native_cloud_refresh.assert_called_once_with(cloud_manager)
    native_cloud_login.assert_called_once_with(cloud_manager, True)
    native_cloud_clusters.assert_called_once_with(cloud_manager)
    native_cloud_create_stacks.assert_called_once_with(cloud_manager, [ANY])
    native_cloud_update_outdated.assert_called_once_with(cloud_manager, ANY, ANY)
    native_cloud_create_machine.assert_called_once_with(cloud_manager, "cluster-1", True)
    native_cloud_connect_active.assert_called_once_with(cloud_manager)
    native_cloud_set_metadata.assert_called_once_with(cloud_manager, device, ANY)
    native_cloud_connect_abstract.assert_called_once_with(cloud_manager, device, ANY)
    native_cloud_connect_device.assert_called_once_with(cloud_manager, device, ANY)
    native_cloud_finished.assert_called_once_with(cloud_manager, [ANY])
    native_cloud_failed.assert_called_once_with(cloud_manager, ANY, ANY)
    native_cloud_update_online.assert_called_once_with({"cluster": ANY})
    native_cloud_removed_from_account.assert_called_once_with(cloud_manager, {"cluster"})
    native_cloud_removed.assert_called_once_with(cloud_manager, "cluster")


def test_um3_output_device_plugin_shell_entrypoints_are_native_handoffs():
    plugin = type("PluginShell", (), {})()

    with patch.object(UM3OutputDevicePluginModule.OutputDevicePlugin, "__init__", return_value=None), \
            patch.object(UM3OutputDevicePluginModule._cura_native_core, "um3_output_device_plugin_initialize") as native_initialize:
        created = UM3OutputDevicePluginModule.UM3OutputDevicePlugin()

    native_initialize.assert_called_once_with(created)

    with ExitStack() as stack:
        native_start = stack.enter_context(patch.object(UM3OutputDevicePluginModule._cura_native_core, "um3_output_device_plugin_start"))
        native_deferred = stack.enter_context(patch.object(UM3OutputDevicePluginModule._cura_native_core, "um3_output_device_plugin_run_deferred_start"))
        native_stop = stack.enter_context(patch.object(UM3OutputDevicePluginModule._cura_native_core, "um3_output_device_plugin_stop"))
        native_start_discovery = stack.enter_context(patch.object(UM3OutputDevicePluginModule._cura_native_core, "um3_output_device_plugin_start_discovery"))
        native_refresh = stack.enter_context(patch.object(UM3OutputDevicePluginModule._cura_native_core, "um3_output_device_plugin_refresh_connections"))
        native_can_add_manual = stack.enter_context(patch.object(UM3OutputDevicePluginModule._cura_native_core, "um3_output_device_plugin_can_add_manual_device", return_value = "priority"))
        native_add_manual = stack.enter_context(patch.object(UM3OutputDevicePluginModule._cura_native_core, "um3_output_device_plugin_add_manual_device"))
        native_remove_manual = stack.enter_context(patch.object(UM3OutputDevicePluginModule._cura_native_core, "um3_output_device_plugin_remove_manual_device"))
        native_get_discovered = stack.enter_context(patch.object(UM3OutputDevicePluginModule._cura_native_core, "um3_output_device_plugin_get_discovered_devices", return_value={"device": object()}))
        native_associate = stack.enter_context(patch.object(UM3OutputDevicePluginModule._cura_native_core, "um3_output_device_plugin_associate_active_machine_with_printer_device"))

        UM3OutputDevicePluginModule.UM3OutputDevicePlugin.start(plugin)
        UM3OutputDevicePluginModule.UM3OutputDevicePlugin._startDiscoveryAfterStartup(plugin)
        UM3OutputDevicePluginModule.UM3OutputDevicePlugin.stop(plugin)
        UM3OutputDevicePluginModule.UM3OutputDevicePlugin.startDiscovery(plugin)
        UM3OutputDevicePluginModule.UM3OutputDevicePlugin.refreshConnections(plugin)
        assert UM3OutputDevicePluginModule.UM3OutputDevicePlugin.canAddManualDevice(plugin, "10.0.0.8") == "priority"
        UM3OutputDevicePluginModule.UM3OutputDevicePlugin.addManualDevice(plugin, "10.0.0.8", MagicMock())
        UM3OutputDevicePluginModule.UM3OutputDevicePlugin.removeManualDevice(plugin, "device-id", "10.0.0.8")
        assert UM3OutputDevicePluginModule.UM3OutputDevicePlugin.getDiscoveredDevices(plugin) == {"device": ANY}
        UM3OutputDevicePluginModule.UM3OutputDevicePlugin.associateActiveMachineWithPrinterDevice(plugin, object())

    native_start.assert_called_once_with(plugin)
    native_deferred.assert_called_once_with(plugin)
    native_stop.assert_called_once_with(plugin)
    native_start_discovery.assert_called_once_with(plugin)
    native_refresh.assert_called_once_with(plugin)
    native_can_add_manual.assert_called_once_with(plugin, "10.0.0.8")
    assert native_add_manual.call_args.args[:2] == (plugin, "10.0.0.8")
    native_remove_manual.assert_called_once_with(plugin, "device-id", "10.0.0.8")
    native_get_discovered.assert_called_once_with(plugin)
    native_associate.assert_called_once_with(plugin, ANY)


def test_bundled_plugin_entry_modules_route_metadata_and_registration_through_native_helpers():
    app = object()

    with ExitStack() as stack:
        metadata = stack.enter_context(patch.object(CuraEngineBackendPluginModule._cura_native_core, "plugin_entry_empty_metadata", return_value = {"native": "meta"}))
        backend_register = stack.enter_context(patch.object(CuraEngineBackendPluginModule._cura_native_core, "plugin_entry_register_cura_engine_backend", return_value = {"backend": object()}))
        um3_register = stack.enter_context(patch.object(UM3NetworkPrintingPluginModule._cura_native_core, "plugin_entry_register_um3_network_printing", return_value = {"output_device": object(), "machine_action": object()}))
        usb_register = stack.enter_context(patch.object(USBPrintingPluginModule._cura_native_core, "plugin_entry_register_usb_printing", return_value = {"output_device": object()}))

        assert CuraEngineBackendPluginModule.getMetaData() == {"native": "meta"}
        assert CuraEngineBackendPluginModule.register(app) == {"backend": ANY}
        assert UM3NetworkPrintingPluginModule.getMetaData() == {"native": "meta"}
        assert UM3NetworkPrintingPluginModule.register(app) == {"output_device": ANY, "machine_action": ANY}
        assert USBPrintingPluginModule.getMetaData() == {"native": "meta"}
        assert USBPrintingPluginModule.register(app) == {"output_device": ANY}

    assert metadata.call_count == 3
    backend_register.assert_called_once_with(app)
    um3_register.assert_called_once_with(app)
    usb_register.assert_called_once_with(app)


def test_extension_and_logger_entry_modules_route_through_native_helpers():
    app = object()

    with ExitStack() as stack:
        empty_metadata = stack.enter_context(patch.object(CuraDrivePluginModule._cura_native_core, "plugin_entry_empty_metadata", return_value = {}))
        drive_register = stack.enter_context(patch.object(CuraDrivePluginModule._cura_native_core, "plugin_entry_register_cura_drive", return_value = {"extension": object()}))
        firmware_register = stack.enter_context(patch.object(FirmwareUpdateCheckerPluginModule._cura_native_core, "plugin_entry_register_firmware_update_checker", return_value = {"extension": object()}))
        sentry_register = stack.enter_context(patch.object(SentryLoggerPluginModule._cura_native_core, "plugin_entry_register_sentry_logger", return_value = {"logger": object()}))

        assert CuraDrivePluginModule.getMetaData() == {}
        assert CuraDrivePluginModule.register(app) == {"extension": ANY}
        assert FirmwareUpdateCheckerPluginModule.getMetaData() == {}
        assert FirmwareUpdateCheckerPluginModule.register(app) == {"extension": ANY}
        assert SentryLoggerPluginModule.getMetaData() == {}
        assert SentryLoggerPluginModule.register(app) == {"logger": ANY}

    assert empty_metadata.call_count == 3
    drive_register.assert_called_once_with(app)
    firmware_register.assert_called_once_with(app)
    sentry_register.assert_called_once_with(app)


def test_marketplace_removable_drive_and_3dconnexion_entry_modules_route_through_native_helpers():
    app = object()

    with ExitStack() as stack:
        empty_metadata = stack.enter_context(patch.object(MarketplacePluginModule._cura_native_core, "plugin_entry_empty_metadata", return_value = {}))
        marketplace_register = stack.enter_context(patch.object(MarketplacePluginModule._cura_native_core, "plugin_entry_register_marketplace", return_value = {"extension": [object(), object()]}))
        removable_register = stack.enter_context(patch.object(RemovableDriveOutputDevicePluginModule._cura_native_core, "plugin_entry_register_removable_drive_output_device", return_value = {"output_device": object()}))
        three_d_metadata = stack.enter_context(patch.object(ThreeDConnexionPluginModule._cura_native_core, "plugin_entry_3dconnexion_metadata", return_value = {"tool": {"visible": False}}))
        three_d_register = stack.enter_context(patch.object(ThreeDConnexionPluginModule._cura_native_core, "plugin_entry_register_3dconnexion", return_value = {"tool": object()}))

        assert MarketplacePluginModule.getMetaData() == {}
        assert MarketplacePluginModule.register(app) == {"extension": ANY}
        assert RemovableDriveOutputDevicePluginModule.getMetaData() == {}
        assert RemovableDriveOutputDevicePluginModule.register(app) == {"output_device": ANY}
        assert ThreeDConnexionPluginModule.getMetaData() == {"tool": {"visible": False}}
        assert ThreeDConnexionPluginModule.register(app) == {"tool": ANY}

    assert empty_metadata.call_count == 2
    marketplace_register.assert_called_once_with(app)
    removable_register.assert_called_once_with(app)
    three_d_metadata.assert_called_once_with()
    three_d_register.assert_called_once_with(app)


def test_digital_library_simulation_view_and_3mf_writer_entry_modules_route_through_native_helpers():
    app = object()

    with ExitStack() as stack:
        empty_metadata = stack.enter_context(patch.object(DigitalLibraryPluginModule._cura_native_core, "plugin_entry_empty_metadata", return_value = {}))
        digital_library_register = stack.enter_context(patch.object(DigitalLibraryPluginModule._cura_native_core, "plugin_entry_register_digital_library", return_value = {"file_provider": object(), "output_device": object()}))
        simulation_metadata = stack.enter_context(patch.object(SimulationViewPluginModule._cura_native_core, "plugin_entry_simulation_view_metadata", return_value = {"view": {"name": "Layer view", "weight": 0}}))
        simulation_register = stack.enter_context(patch.object(SimulationViewPluginModule._cura_native_core, "plugin_entry_register_simulation_view", return_value = {"view": object()}))
        three_mf_metadata = stack.enter_context(patch.object(ThreeMFWriterPluginModule._cura_native_core, "plugin_entry_3mf_writer_metadata", return_value = {"mesh_writer": {"output": [{"extension": "3mf"}]}, "workspace_writer": {"output": [{"extension": "3mf"}]}}))
        three_mf_register = stack.enter_context(patch.object(ThreeMFWriterPluginModule._cura_native_core, "plugin_entry_register_3mf_writer", return_value = {"mesh_writer": object(), "workspace_writer": object()}))

        assert DigitalLibraryPluginModule.getMetaData() == {}
        assert DigitalLibraryPluginModule.register(app) == {"file_provider": ANY, "output_device": ANY}
        assert SimulationViewPluginModule.getMetaData() == {"view": {"name": "Layer view", "weight": 0}}
        assert SimulationViewPluginModule.register(app) == {"view": ANY}
        assert ThreeMFWriterPluginModule.getMetaData() == {"mesh_writer": {"output": [{"extension": "3mf"}]}, "workspace_writer": {"output": [{"extension": "3mf"}]}}
        assert ThreeMFWriterPluginModule.register(app) == {"mesh_writer": ANY, "workspace_writer": ANY}

    assert empty_metadata.call_count == 1
    digital_library_register.assert_called_once_with(app)
    simulation_metadata.assert_called_once_with()
    simulation_register.assert_called_once_with(app)
    three_mf_metadata.assert_called_once_with()
    three_mf_register.assert_called_once_with(app)


def test_version_upgrade_21_to_22_entry_module_routes_through_native_helpers():
    app = object()

    with ExitStack() as stack:
        metadata = stack.enter_context(patch.object(VersionUpgrade21to22PluginModule._cura_native_core, "plugin_entry_version_upgrade_21_to_22_metadata", return_value = {"version_upgrade": {"profile": "quality"}, "sources": {"profile": {"location": {"./profiles"}}}}))
        register = stack.enter_context(patch.object(VersionUpgrade21to22PluginModule._cura_native_core, "plugin_entry_register_version_upgrade_21_to_22", return_value = {"version_upgrade": object()}))

        assert VersionUpgrade21to22PluginModule.getMetaData() == {"version_upgrade": {"profile": "quality"}, "sources": {"profile": {"location": {"./profiles"}}}}
        assert VersionUpgrade21to22PluginModule.register(app) == {"version_upgrade": ANY}

    metadata.assert_called_once_with()
    register.assert_called_once_with(app)


def test_version_upgrade_22_to_27_entry_modules_route_through_native_helpers():
    app = object()

    with ExitStack() as stack:
        metadata_22_to_24 = stack.enter_context(patch.object(VersionUpgrade22to24PluginModule._cura_native_core, "plugin_entry_version_upgrade_22_to_24_metadata", return_value = {"version_upgrade": {"machine_instance": "machine_stack"}, "sources": {"machine_stack": {"location": {"./machine_instances"}}}}))
        register_22_to_24 = stack.enter_context(patch.object(VersionUpgrade22to24PluginModule._cura_native_core, "plugin_entry_register_version_upgrade_22_to_24", return_value = {"version_upgrade": object()}))
        metadata_25_to_26 = stack.enter_context(patch.object(VersionUpgrade25to26PluginModule._cura_native_core, "plugin_entry_version_upgrade_25_to_26_metadata", return_value = {"version_upgrade": {"preferences": "preferences"}, "sources": {"preferences": {"location": {"."}}}}))
        register_25_to_26 = stack.enter_context(patch.object(VersionUpgrade25to26PluginModule._cura_native_core, "plugin_entry_register_version_upgrade_25_to_26", return_value = {"version_upgrade": object()}))
        metadata_26_to_27 = stack.enter_context(patch.object(VersionUpgrade26to27PluginModule._cura_native_core, "plugin_entry_version_upgrade_26_to_27_metadata", return_value = {"version_upgrade": {"machine_stack": "machine_stack"}, "sources": {"machine_stack": {"location": {"./machine_instances"}}}}))
        register_26_to_27 = stack.enter_context(patch.object(VersionUpgrade26to27PluginModule._cura_native_core, "plugin_entry_register_version_upgrade_26_to_27", return_value = {"version_upgrade": object()}))

        assert VersionUpgrade22to24PluginModule.getMetaData() == {"version_upgrade": {"machine_instance": "machine_stack"}, "sources": {"machine_stack": {"location": {"./machine_instances"}}}}
        assert VersionUpgrade22to24PluginModule.register(app) == {"version_upgrade": ANY}
        assert VersionUpgrade25to26PluginModule.getMetaData() == {"version_upgrade": {"preferences": "preferences"}, "sources": {"preferences": {"location": {"."}}}}
        assert VersionUpgrade25to26PluginModule.register(app) == {"version_upgrade": ANY}
        assert VersionUpgrade26to27PluginModule.getMetaData() == {"version_upgrade": {"machine_stack": "machine_stack"}, "sources": {"machine_stack": {"location": {"./machine_instances"}}}}
        assert VersionUpgrade26to27PluginModule.register(app) == {"version_upgrade": ANY}

    metadata_22_to_24.assert_called_once_with()
    register_22_to_24.assert_called_once_with(app)
    metadata_25_to_26.assert_called_once_with()
    register_25_to_26.assert_called_once_with(app)
    metadata_26_to_27.assert_called_once_with()
    register_26_to_27.assert_called_once_with(app)


def test_version_upgrade_27_to_33_entry_modules_route_through_native_helpers():
    app = object()

    with ExitStack() as stack:
        metadata_27_to_30 = stack.enter_context(patch.object(VersionUpgrade27to30PluginModule._cura_native_core, "plugin_entry_version_upgrade_27_to_30_metadata", return_value = {"version_upgrade": {"preferences": "preferences"}, "sources": {"preferences": {"location": {"."}}}}))
        register_27_to_30 = stack.enter_context(patch.object(VersionUpgrade27to30PluginModule._cura_native_core, "plugin_entry_register_version_upgrade_27_to_30", return_value = {"version_upgrade": object()}))
        metadata_30_to_31 = stack.enter_context(patch.object(VersionUpgrade30to31PluginModule._cura_native_core, "plugin_entry_version_upgrade_30_to_31_metadata", return_value = {"version_upgrade": {"machine_stack": "machine_stack"}, "sources": {"machine_stack": {"location": {"./machine_instances"}}}}))
        register_30_to_31 = stack.enter_context(patch.object(VersionUpgrade30to31PluginModule._cura_native_core, "plugin_entry_register_version_upgrade_30_to_31", return_value = {"version_upgrade": object()}))
        metadata_32_to_33 = stack.enter_context(patch.object(VersionUpgrade32to33PluginModule._cura_native_core, "plugin_entry_version_upgrade_32_to_33_metadata", return_value = {"version_upgrade": {"quality_changes": "quality_changes"}, "sources": {"quality_changes": {"location": {"./quality"}}}}))
        register_32_to_33 = stack.enter_context(patch.object(VersionUpgrade32to33PluginModule._cura_native_core, "plugin_entry_register_version_upgrade_32_to_33", return_value = {"version_upgrade": object()}))

        assert VersionUpgrade27to30PluginModule.getMetaData() == {"version_upgrade": {"preferences": "preferences"}, "sources": {"preferences": {"location": {"."}}}}
        assert VersionUpgrade27to30PluginModule.register(app) == {"version_upgrade": ANY}
        assert VersionUpgrade30to31PluginModule.getMetaData() == {"version_upgrade": {"machine_stack": "machine_stack"}, "sources": {"machine_stack": {"location": {"./machine_instances"}}}}
        assert VersionUpgrade30to31PluginModule.register(app) == {"version_upgrade": ANY}
        assert VersionUpgrade32to33PluginModule.getMetaData() == {"version_upgrade": {"quality_changes": "quality_changes"}, "sources": {"quality_changes": {"location": {"./quality"}}}}
        assert VersionUpgrade32to33PluginModule.register(app) == {"version_upgrade": ANY}

    metadata_27_to_30.assert_called_once_with()
    register_27_to_30.assert_called_once_with(app)
    metadata_30_to_31.assert_called_once_with()
    register_30_to_31.assert_called_once_with(app)
    metadata_32_to_33.assert_called_once_with()
    register_32_to_33.assert_called_once_with(app)


def test_version_upgrade_33_to_40_entry_modules_route_through_native_helpers():
    app = object()

    with ExitStack() as stack:
        metadata_33_to_34 = stack.enter_context(patch.object(VersionUpgrade33to34PluginModule._cura_native_core, "plugin_entry_version_upgrade_33_to_34_metadata", return_value = {"version_upgrade": {"quality": "quality"}, "sources": {"quality": {"location": {"./quality"}}}}))
        register_33_to_34 = stack.enter_context(patch.object(VersionUpgrade33to34PluginModule._cura_native_core, "plugin_entry_register_version_upgrade_33_to_34", return_value = {"version_upgrade": object()}))
        metadata_34_to_35 = stack.enter_context(patch.object(VersionUpgrade34to35PluginModule._cura_native_core, "plugin_entry_version_upgrade_34_to_35_metadata", return_value = {"version_upgrade": {"preferences": "preferences"}, "sources": {"preferences": {"location": {"."}}}}))
        register_34_to_35 = stack.enter_context(patch.object(VersionUpgrade34to35PluginModule._cura_native_core, "plugin_entry_register_version_upgrade_34_to_35", return_value = {"version_upgrade": object()}))
        metadata_35_to_40 = stack.enter_context(patch.object(VersionUpgrade35to40PluginModule._cura_native_core, "plugin_entry_version_upgrade_35_to_40_metadata", return_value = {"version_upgrade": {"machine_stack": "machine_stack"}, "sources": {"machine_stack": {"location": {"./machine_instances"}}}}))
        register_35_to_40 = stack.enter_context(patch.object(VersionUpgrade35to40PluginModule._cura_native_core, "plugin_entry_register_version_upgrade_35_to_40", return_value = {"version_upgrade": object()}))

        assert VersionUpgrade33to34PluginModule.getMetaData() == {"version_upgrade": {"quality": "quality"}, "sources": {"quality": {"location": {"./quality"}}}}
        assert VersionUpgrade33to34PluginModule.register(app) == {"version_upgrade": ANY}
        assert VersionUpgrade34to35PluginModule.getMetaData() == {"version_upgrade": {"preferences": "preferences"}, "sources": {"preferences": {"location": {"."}}}}
        assert VersionUpgrade34to35PluginModule.register(app) == {"version_upgrade": ANY}
        assert VersionUpgrade35to40PluginModule.getMetaData() == {"version_upgrade": {"machine_stack": "machine_stack"}, "sources": {"machine_stack": {"location": {"./machine_instances"}}}}
        assert VersionUpgrade35to40PluginModule.register(app) == {"version_upgrade": ANY}

    metadata_33_to_34.assert_called_once_with()
    register_33_to_34.assert_called_once_with(app)
    metadata_34_to_35.assert_called_once_with()
    register_34_to_35.assert_called_once_with(app)
    metadata_35_to_40.assert_called_once_with()
    register_35_to_40.assert_called_once_with(app)


def test_version_upgrade_40_to_43_entry_modules_route_through_native_helpers():
    app = object()

    with ExitStack() as stack:
        metadata_40_to_41 = stack.enter_context(patch.object(VersionUpgrade40to41PluginModule._cura_native_core, "plugin_entry_version_upgrade_40_to_41_metadata", return_value = {"version_upgrade": {"preferences": "preferences"}, "sources": {"preferences": {"location": {"."}}}}))
        register_40_to_41 = stack.enter_context(patch.object(VersionUpgrade40to41PluginModule._cura_native_core, "plugin_entry_register_version_upgrade_40_to_41", return_value = {"version_upgrade": object()}))
        metadata_41_to_42 = stack.enter_context(patch.object(VersionUpgrade41to42PluginModule._cura_native_core, "plugin_entry_version_upgrade_41_to_42_metadata", return_value = {"version_upgrade": {"machine_stack": "machine_stack"}, "sources": {"machine_stack": {"location": {"./machine_instances"}}}}))
        register_41_to_42 = stack.enter_context(patch.object(VersionUpgrade41to42PluginModule._cura_native_core, "plugin_entry_register_version_upgrade_41_to_42", return_value = {"version_upgrade": object()}))
        metadata_42_to_43 = stack.enter_context(patch.object(VersionUpgrade42to43PluginModule._cura_native_core, "plugin_entry_version_upgrade_42_to_43_metadata", return_value = {"version_upgrade": {"quality_changes": "quality_changes"}, "sources": {"quality_changes": {"location": {"./quality_changes"}}}}))
        register_42_to_43 = stack.enter_context(patch.object(VersionUpgrade42to43PluginModule._cura_native_core, "plugin_entry_register_version_upgrade_42_to_43", return_value = {"version_upgrade": object()}))

        assert VersionUpgrade40to41PluginModule.getMetaData() == {"version_upgrade": {"preferences": "preferences"}, "sources": {"preferences": {"location": {"."}}}}
        assert VersionUpgrade40to41PluginModule.register(app) == {"version_upgrade": ANY}
        assert VersionUpgrade41to42PluginModule.getMetaData() == {"version_upgrade": {"machine_stack": "machine_stack"}, "sources": {"machine_stack": {"location": {"./machine_instances"}}}}
        assert VersionUpgrade41to42PluginModule.register(app) == {"version_upgrade": ANY}
        assert VersionUpgrade42to43PluginModule.getMetaData() == {"version_upgrade": {"quality_changes": "quality_changes"}, "sources": {"quality_changes": {"location": {"./quality_changes"}}}}
        assert VersionUpgrade42to43PluginModule.register(app) == {"version_upgrade": ANY}

    metadata_40_to_41.assert_called_once_with()
    register_40_to_41.assert_called_once_with(app)
    metadata_41_to_42.assert_called_once_with()
    register_41_to_42.assert_called_once_with(app)
    metadata_42_to_43.assert_called_once_with()
    register_42_to_43.assert_called_once_with(app)


def test_version_upgrade_43_to_46_entry_modules_route_through_native_helpers():
    app = object()

    with ExitStack() as stack:
        metadata_43_to_44 = stack.enter_context(patch.object(VersionUpgrade43to44PluginModule._cura_native_core, "plugin_entry_version_upgrade_43_to_44_metadata", return_value = {"version_upgrade": {"preferences": "preferences"}, "sources": {"preferences": {"location": {"."}}}}))
        register_43_to_44 = stack.enter_context(patch.object(VersionUpgrade43to44PluginModule._cura_native_core, "plugin_entry_register_version_upgrade_43_to_44", return_value = {"version_upgrade": object()}))
        metadata_44_to_45 = stack.enter_context(patch.object(VersionUpgrade44to45PluginModule._cura_native_core, "plugin_entry_version_upgrade_44_to_45_metadata", return_value = {"version_upgrade": {"machine_stack": "machine_stack"}, "sources": {"machine_stack": {"location": {"./machine_instances"}}}}))
        register_44_to_45 = stack.enter_context(patch.object(VersionUpgrade44to45PluginModule._cura_native_core, "plugin_entry_register_version_upgrade_44_to_45", return_value = {"version_upgrade": object()}))
        metadata_45_to_46 = stack.enter_context(patch.object(VersionUpgrade45to46PluginModule._cura_native_core, "plugin_entry_version_upgrade_45_to_46_metadata", return_value = {"version_upgrade": {"quality_changes": "quality_changes"}, "sources": {"quality_changes": {"location": {"./quality_changes"}}}}))
        register_45_to_46 = stack.enter_context(patch.object(VersionUpgrade45to46PluginModule._cura_native_core, "plugin_entry_register_version_upgrade_45_to_46", return_value = {"version_upgrade": object()}))

        assert VersionUpgrade43to44PluginModule.getMetaData() == {"version_upgrade": {"preferences": "preferences"}, "sources": {"preferences": {"location": {"."}}}}
        assert VersionUpgrade43to44PluginModule.register(app) == {"version_upgrade": ANY}
        assert VersionUpgrade44to45PluginModule.getMetaData() == {"version_upgrade": {"machine_stack": "machine_stack"}, "sources": {"machine_stack": {"location": {"./machine_instances"}}}}
        assert VersionUpgrade44to45PluginModule.register(app) == {"version_upgrade": ANY}
        assert VersionUpgrade45to46PluginModule.getMetaData() == {"version_upgrade": {"quality_changes": "quality_changes"}, "sources": {"quality_changes": {"location": {"./quality_changes"}}}}
        assert VersionUpgrade45to46PluginModule.register(app) == {"version_upgrade": ANY}

    metadata_43_to_44.assert_called_once_with()
    register_43_to_44.assert_called_once_with(app)
    metadata_44_to_45.assert_called_once_with()
    register_44_to_45.assert_called_once_with(app)
    metadata_45_to_46.assert_called_once_with()
    register_45_to_46.assert_called_once_with(app)


def test_version_upgrade_460_to_48_entry_modules_route_through_native_helpers():
    app = object()

    with ExitStack() as stack:
        metadata_460_to_462 = stack.enter_context(patch.object(VersionUpgrade460to462PluginModule._cura_native_core, "plugin_entry_version_upgrade_460_to_462_metadata", return_value = {"version_upgrade": {"preferences": "preferences"}, "sources": {"preferences": {"location": {"."}}}}))
        register_460_to_462 = stack.enter_context(patch.object(VersionUpgrade460to462PluginModule._cura_native_core, "plugin_entry_register_version_upgrade_460_to_462", return_value = {"version_upgrade": object()}))
        metadata_462_to_47 = stack.enter_context(patch.object(VersionUpgrade462to47PluginModule._cura_native_core, "plugin_entry_version_upgrade_462_to_47_metadata", return_value = {"version_upgrade": {"machine_stack": "machine_stack"}, "sources": {"machine_stack": {"location": {"./machine_instances"}}}}))
        register_462_to_47 = stack.enter_context(patch.object(VersionUpgrade462to47PluginModule._cura_native_core, "plugin_entry_register_version_upgrade_462_to_47", return_value = {"version_upgrade": object()}))
        metadata_47_to_48 = stack.enter_context(patch.object(VersionUpgrade47to48PluginModule._cura_native_core, "plugin_entry_version_upgrade_47_to_48_metadata", return_value = {"version_upgrade": {"quality_changes": "quality_changes"}, "sources": {"quality_changes": {"location": {"./quality_changes"}}}}))
        register_47_to_48 = stack.enter_context(patch.object(VersionUpgrade47to48PluginModule._cura_native_core, "plugin_entry_register_version_upgrade_47_to_48", return_value = {"version_upgrade": object()}))

        assert VersionUpgrade460to462PluginModule.getMetaData() == {"version_upgrade": {"preferences": "preferences"}, "sources": {"preferences": {"location": {"."}}}}
        assert VersionUpgrade460to462PluginModule.register(app) == {"version_upgrade": ANY}
        assert VersionUpgrade462to47PluginModule.getMetaData() == {"version_upgrade": {"machine_stack": "machine_stack"}, "sources": {"machine_stack": {"location": {"./machine_instances"}}}}
        assert VersionUpgrade462to47PluginModule.register(app) == {"version_upgrade": ANY}
        assert VersionUpgrade47to48PluginModule.getMetaData() == {"version_upgrade": {"quality_changes": "quality_changes"}, "sources": {"quality_changes": {"location": {"./quality_changes"}}}}
        assert VersionUpgrade47to48PluginModule.register(app) == {"version_upgrade": ANY}

    metadata_460_to_462.assert_called_once_with()
    register_460_to_462.assert_called_once_with(app)
    metadata_462_to_47.assert_called_once_with()
    register_462_to_47.assert_called_once_with(app)
    metadata_47_to_48.assert_called_once_with()
    register_47_to_48.assert_called_once_with(app)


def test_version_upgrade_48_to_412_entry_modules_route_through_native_helpers():
    app = object()

    with ExitStack() as stack:
        metadata_48_to_49 = stack.enter_context(patch.object(VersionUpgrade48to49PluginModule._cura_native_core, "plugin_entry_version_upgrade_48_to_49_metadata", return_value = {"version_upgrade": {"preferences": "preferences"}, "sources": {"preferences": {"location": {"."}}}}))
        register_48_to_49 = stack.enter_context(patch.object(VersionUpgrade48to49PluginModule._cura_native_core, "plugin_entry_register_version_upgrade_48_to_49", return_value = {"version_upgrade": object()}))
        metadata_49_to_410 = stack.enter_context(patch.object(VersionUpgrade49to410PluginModule._cura_native_core, "plugin_entry_version_upgrade_49_to_410_metadata", return_value = {"version_upgrade": {"machine_stack": "machine_stack"}, "sources": {"machine_stack": {"location": {"./machine_instances"}}}}))
        register_49_to_410 = stack.enter_context(patch.object(VersionUpgrade49to410PluginModule._cura_native_core, "plugin_entry_register_version_upgrade_49_to_410", return_value = {"version_upgrade": object()}))
        metadata_411_to_412 = stack.enter_context(patch.object(VersionUpgrade411to412PluginModule._cura_native_core, "plugin_entry_version_upgrade_411_to_412_metadata", return_value = {"version_upgrade": {"quality_changes": "quality_changes"}, "sources": {"quality_changes": {"location": {"./quality_changes"}}}}))
        register_411_to_412 = stack.enter_context(patch.object(VersionUpgrade411to412PluginModule._cura_native_core, "plugin_entry_register_version_upgrade_411_to_412", return_value = {"version_upgrade": object()}))

        assert VersionUpgrade48to49PluginModule.getMetaData() == {"version_upgrade": {"preferences": "preferences"}, "sources": {"preferences": {"location": {"."}}}}
        assert VersionUpgrade48to49PluginModule.register(app) == {"version_upgrade": ANY}
        assert VersionUpgrade49to410PluginModule.getMetaData() == {"version_upgrade": {"machine_stack": "machine_stack"}, "sources": {"machine_stack": {"location": {"./machine_instances"}}}}
        assert VersionUpgrade49to410PluginModule.register(app) == {"version_upgrade": ANY}
        assert VersionUpgrade411to412PluginModule.getMetaData() == {"version_upgrade": {"quality_changes": "quality_changes"}, "sources": {"quality_changes": {"location": {"./quality_changes"}}}}
        assert VersionUpgrade411to412PluginModule.register(app) == {"version_upgrade": ANY}

    metadata_48_to_49.assert_called_once_with()
    register_48_to_49.assert_called_once_with(app)
    metadata_49_to_410.assert_called_once_with()
    register_49_to_410.assert_called_once_with(app)
    metadata_411_to_412.assert_called_once_with()
    register_411_to_412.assert_called_once_with(app)


def test_version_upgrade_413_to_54_entry_modules_route_through_native_helpers():
    app = object()

    with ExitStack() as stack:
        metadata_413_to_50 = stack.enter_context(patch.object(VersionUpgrade413to50PluginModule._cura_native_core, "plugin_entry_version_upgrade_413_to_50_metadata", return_value = {"version_upgrade": {"preferences": "preferences"}, "sources": {"preferences": {"location": {"."}}}}))
        register_413_to_50 = stack.enter_context(patch.object(VersionUpgrade413to50PluginModule._cura_native_core, "plugin_entry_register_version_upgrade_413_to_50", return_value = {"version_upgrade": object()}))
        metadata_52_to_53 = stack.enter_context(patch.object(VersionUpgrade52to53PluginModule._cura_native_core, "plugin_entry_version_upgrade_52_to_53_metadata", return_value = {"version_upgrade": {"intent": "intent"}, "sources": {"machine_stack": {"location": {"./machine_instances"}}}}))
        register_52_to_53 = stack.enter_context(patch.object(VersionUpgrade52to53PluginModule._cura_native_core, "plugin_entry_register_version_upgrade_52_to_53", return_value = {"version_upgrade": object()}))
        metadata_53_to_54 = stack.enter_context(patch.object(VersionUpgrade53to54PluginModule._cura_native_core, "plugin_entry_version_upgrade_53_to_54_metadata", return_value = {"version_upgrade": {"intent": "intent"}, "sources": {"quality": {"location": {"./quality"}}}}))
        register_53_to_54 = stack.enter_context(patch.object(VersionUpgrade53to54PluginModule._cura_native_core, "plugin_entry_register_version_upgrade_53_to_54", return_value = {"version_upgrade": object()}))

        assert VersionUpgrade413to50PluginModule.getMetaData() == {"version_upgrade": {"preferences": "preferences"}, "sources": {"preferences": {"location": {"."}}}}
        assert VersionUpgrade413to50PluginModule.register(app) == {"version_upgrade": ANY}
        assert VersionUpgrade52to53PluginModule.getMetaData() == {"version_upgrade": {"intent": "intent"}, "sources": {"machine_stack": {"location": {"./machine_instances"}}}}
        assert VersionUpgrade52to53PluginModule.register(app) == {"version_upgrade": ANY}
        assert VersionUpgrade53to54PluginModule.getMetaData() == {"version_upgrade": {"intent": "intent"}, "sources": {"quality": {"location": {"./quality"}}}}
        assert VersionUpgrade53to54PluginModule.register(app) == {"version_upgrade": ANY}

    metadata_413_to_50.assert_called_once_with()
    register_413_to_50.assert_called_once_with(app)
    metadata_52_to_53.assert_called_once_with()
    register_52_to_53.assert_called_once_with(app)
    metadata_53_to_54.assert_called_once_with()
    register_53_to_54.assert_called_once_with(app)


def test_version_upgrade_54_to_59_entry_modules_route_through_native_helpers():
    app = object()

    with ExitStack() as stack:
        metadata_54_to_55 = stack.enter_context(patch.object(VersionUpgrade54to55PluginModule._cura_native_core, "plugin_entry_version_upgrade_54_to_55_metadata", return_value = {"version_upgrade": {"machine_stack": "machine_stack"}, "sources": {"machine_stack": {"location": {"./machine_instances"}}}}))
        register_54_to_55 = stack.enter_context(patch.object(VersionUpgrade54to55PluginModule._cura_native_core, "plugin_entry_register_version_upgrade_54_to_55", return_value = {"version_upgrade": object()}))
        metadata_56_to_57 = stack.enter_context(patch.object(VersionUpgrade56to57PluginModule._cura_native_core, "plugin_entry_version_upgrade_56_to_57_metadata", return_value = {"version_upgrade": {"intent": "intent"}, "sources": {"preferences": {"location": {"."}}}}))
        register_56_to_57 = stack.enter_context(patch.object(VersionUpgrade56to57PluginModule._cura_native_core, "plugin_entry_register_version_upgrade_56_to_57", return_value = {"version_upgrade": object()}))
        metadata_58_to_59 = stack.enter_context(patch.object(VersionUpgrade58to59PluginModule._cura_native_core, "plugin_entry_version_upgrade_58_to_59_metadata", return_value = {"version_upgrade": {"intent": "intent"}, "sources": {"quality": {"location": {"./quality"}}}}))
        register_58_to_59 = stack.enter_context(patch.object(VersionUpgrade58to59PluginModule._cura_native_core, "plugin_entry_register_version_upgrade_58_to_59", return_value = {"version_upgrade": object()}))

        assert VersionUpgrade54to55PluginModule.getMetaData() == {"version_upgrade": {"machine_stack": "machine_stack"}, "sources": {"machine_stack": {"location": {"./machine_instances"}}}}
        assert VersionUpgrade54to55PluginModule.register(app) == {"version_upgrade": ANY}
        assert VersionUpgrade56to57PluginModule.getMetaData() == {"version_upgrade": {"intent": "intent"}, "sources": {"preferences": {"location": {"."}}}}
        assert VersionUpgrade56to57PluginModule.register(app) == {"version_upgrade": ANY}
        assert VersionUpgrade58to59PluginModule.getMetaData() == {"version_upgrade": {"intent": "intent"}, "sources": {"quality": {"location": {"./quality"}}}}
        assert VersionUpgrade58to59PluginModule.register(app) == {"version_upgrade": ANY}

    metadata_54_to_55.assert_called_once_with()
    register_54_to_55.assert_called_once_with(app)
    metadata_56_to_57.assert_called_once_with()
    register_56_to_57.assert_called_once_with(app)
    metadata_58_to_59.assert_called_once_with()
    register_58_to_59.assert_called_once_with(app)


def test_version_upgrade_59_to_513_entry_modules_route_through_native_helpers():
    app = object()

    with ExitStack() as stack:
        metadata_59_to_510 = stack.enter_context(patch.object(VersionUpgrade59to510PluginModule._cura_native_core, "plugin_entry_version_upgrade_59_to_510_metadata", return_value = {"version_upgrade": {"intent": "intent"}, "sources": {"preferences": {"location": {"."}}}}))
        register_59_to_510 = stack.enter_context(patch.object(VersionUpgrade59to510PluginModule._cura_native_core, "plugin_entry_register_version_upgrade_59_to_510", return_value = {"version_upgrade": object()}))
        metadata_511_to_512 = stack.enter_context(patch.object(VersionUpgrade511to512PluginModule._cura_native_core, "plugin_entry_version_upgrade_511_to_512_metadata", return_value = {"version_upgrade": {"intent": "intent"}, "sources": {"quality": {"location": {"./quality"}}}}))
        register_511_to_512 = stack.enter_context(patch.object(VersionUpgrade511to512PluginModule._cura_native_core, "plugin_entry_register_version_upgrade_511_to_512", return_value = {"version_upgrade": object()}))
        metadata_512_to_513 = stack.enter_context(patch.object(VersionUpgrade512to513PluginModule._cura_native_core, "plugin_entry_version_upgrade_512_to_513_metadata", return_value = {"version_upgrade": {"intent": "intent"}, "sources": {"machine_stack": {"location": {"./machine_instances"}}}}))
        register_512_to_513 = stack.enter_context(patch.object(VersionUpgrade512to513PluginModule._cura_native_core, "plugin_entry_register_version_upgrade_512_to_513", return_value = {"version_upgrade": object()}))

        assert VersionUpgrade59to510PluginModule.getMetaData() == {"version_upgrade": {"intent": "intent"}, "sources": {"preferences": {"location": {"."}}}}
        assert VersionUpgrade59to510PluginModule.register(app) == {"version_upgrade": ANY}
        assert VersionUpgrade511to512PluginModule.getMetaData() == {"version_upgrade": {"intent": "intent"}, "sources": {"quality": {"location": {"./quality"}}}}
        assert VersionUpgrade511to512PluginModule.register(app) == {"version_upgrade": ANY}
        assert VersionUpgrade512to513PluginModule.getMetaData() == {"version_upgrade": {"intent": "intent"}, "sources": {"machine_stack": {"location": {"./machine_instances"}}}}
        assert VersionUpgrade512to513PluginModule.register(app) == {"version_upgrade": ANY}

    metadata_59_to_510.assert_called_once_with()
    register_59_to_510.assert_called_once_with(app)
    metadata_511_to_512.assert_called_once_with()
    register_511_to_512.assert_called_once_with(app)
    metadata_512_to_513.assert_called_once_with()
    register_512_to_513.assert_called_once_with(app)


def test_stage_view_and_post_processing_entry_modules_route_through_native_helpers():
    app = object()

    with ExitStack() as stack:
        prepare_metadata = stack.enter_context(patch.object(PrepareStagePluginModule._cura_native_core, "plugin_entry_prepare_stage_metadata", return_value = {"stage": {"name": "Prepare", "weight": 10}}))
        prepare_register = stack.enter_context(patch.object(PrepareStagePluginModule._cura_native_core, "plugin_entry_register_prepare_stage", return_value = {"stage": object()}))
        solid_metadata = stack.enter_context(patch.object(SolidViewPluginModule._cura_native_core, "plugin_entry_solid_view_metadata", return_value = {"view": {"name": "Solid view", "weight": 0, "visible": False}}))
        solid_register = stack.enter_context(patch.object(SolidViewPluginModule._cura_native_core, "plugin_entry_register_solid_view", return_value = {"view": object()}))
        post_metadata = stack.enter_context(patch.object(PostProcessingPluginModule._cura_native_core, "plugin_entry_empty_metadata", return_value = {}))
        post_register = stack.enter_context(patch.object(PostProcessingPluginModule._cura_native_core, "plugin_entry_register_post_processing_plugin", return_value = {"extension": object()}))

        assert PrepareStagePluginModule.getMetaData() == {"stage": {"name": "Prepare", "weight": 10}}
        assert PrepareStagePluginModule.register(app) == {"stage": ANY}
        assert SolidViewPluginModule.getMetaData() == {"view": {"name": "Solid view", "weight": 0, "visible": False}}
        assert SolidViewPluginModule.register(app) == {"view": ANY}
        assert PostProcessingPluginModule.getMetaData() == {}
        assert PostProcessingPluginModule.register(app) == {"extension": ANY}

    prepare_metadata.assert_called_once_with()
    prepare_register.assert_called_once_with(app)
    solid_metadata.assert_called_once_with()
    solid_register.assert_called_once_with(app)
    post_metadata.assert_called_once_with()
    post_register.assert_called_once_with(app)


def test_profile_reader_writer_and_gcode_entry_modules_route_through_native_helpers():
    app = object()

    with ExitStack() as stack:
        reader_metadata = stack.enter_context(patch.object(CuraProfileReaderPluginModule._cura_native_core, "plugin_entry_profile_reader_metadata", return_value = {"profile_reader": [{"extension": "curaprofile", "description": "Cura Profile"}]}))
        reader_register = stack.enter_context(patch.object(CuraProfileReaderPluginModule._cura_native_core, "plugin_entry_register_cura_profile_reader", return_value = {"profile_reader": object()}))
        writer_metadata = stack.enter_context(patch.object(CuraProfileWriterPluginModule._cura_native_core, "plugin_entry_profile_writer_metadata", return_value = {"profile_writer": [{"extension": "curaprofile", "description": "Cura Profile"}]}))
        writer_register = stack.enter_context(patch.object(CuraProfileWriterPluginModule._cura_native_core, "plugin_entry_register_cura_profile_writer", return_value = {"profile_writer": object()}))
        gcode_metadata = stack.enter_context(patch.object(GCodeWriterPluginModule._cura_native_core, "plugin_entry_gcode_writer_metadata", return_value = {"mesh_writer": {"output": [{"extension": "gcode", "description": "G-code File", "mime_type": "text/x-gcode", "mode": ANY}]}}))
        gcode_register = stack.enter_context(patch.object(GCodeWriterPluginModule._cura_native_core, "plugin_entry_register_gcode_writer", return_value = {"mesh_writer": object()}))

        assert CuraProfileReaderPluginModule.getMetaData() == {"profile_reader": [{"extension": "curaprofile", "description": "Cura Profile"}]}
        assert CuraProfileReaderPluginModule.register(app) == {"profile_reader": ANY}
        assert CuraProfileWriterPluginModule.getMetaData() == {"profile_writer": [{"extension": "curaprofile", "description": "Cura Profile"}]}
        assert CuraProfileWriterPluginModule.register(app) == {"profile_writer": ANY}
        assert GCodeWriterPluginModule.getMetaData() == {"mesh_writer": {"output": [{"extension": "gcode", "description": "G-code File", "mime_type": "text/x-gcode", "mode": ANY}]}}
        assert GCodeWriterPluginModule.register(app) == {"mesh_writer": ANY}

    reader_metadata.assert_called_once_with()
    reader_register.assert_called_once_with(app)
    writer_metadata.assert_called_once_with()
    writer_register.assert_called_once_with(app)
    gcode_metadata.assert_called_once_with()
    gcode_register.assert_called_once_with(app)


def test_preview_monitor_and_xray_entry_modules_route_through_native_helpers():
    app = object()

    with ExitStack() as stack:
        preview_metadata = stack.enter_context(patch.object(PreviewStagePluginModule._cura_native_core, "plugin_entry_preview_stage_metadata", return_value = {"stage": {"name": "Preview", "weight": 20}}))
        preview_register = stack.enter_context(patch.object(PreviewStagePluginModule._cura_native_core, "plugin_entry_register_preview_stage", return_value = {"stage": object()}))
        monitor_metadata = stack.enter_context(patch.object(MonitorStagePluginModule._cura_native_core, "plugin_entry_monitor_stage_metadata", return_value = {"stage": {"name": "Monitor", "weight": 30}}))
        monitor_register = stack.enter_context(patch.object(MonitorStagePluginModule._cura_native_core, "plugin_entry_register_monitor_stage", return_value = {"stage": object()}))
        xray_metadata = stack.enter_context(patch.object(XRayViewPluginModule._cura_native_core, "plugin_entry_xray_view_metadata", return_value = {"view": {"name": "X-Ray view", "weight": 1}}))
        xray_register = stack.enter_context(patch.object(XRayViewPluginModule._cura_native_core, "plugin_entry_register_xray_view", return_value = {"view": object()}))

        assert PreviewStagePluginModule.getMetaData() == {"stage": {"name": "Preview", "weight": 20}}
        assert PreviewStagePluginModule.register(app) == {"stage": ANY}
        assert MonitorStagePluginModule.getMetaData() == {"stage": {"name": "Monitor", "weight": 30}}
        assert MonitorStagePluginModule.register(app) == {"stage": ANY}
        assert XRayViewPluginModule.getMetaData() == {"view": {"name": "X-Ray view", "weight": 1}}
        assert XRayViewPluginModule.register(app) == {"view": ANY}

    preview_metadata.assert_called_once_with()
    preview_register.assert_called_once_with(app)
    monitor_metadata.assert_called_once_with()
    monitor_register.assert_called_once_with(app)
    xray_metadata.assert_called_once_with()
    xray_register.assert_called_once_with(app)


def test_amf_x3d_and_image_reader_entry_modules_route_through_native_helpers():
    app = object()

    with ExitStack() as stack:
        amf_metadata = stack.enter_context(patch.object(AMFReaderPluginModule._cura_native_core, "plugin_entry_amf_reader_metadata", return_value = {"mesh_reader": [{"extension": "amf", "description": "AMF File"}]}))
        amf_register = stack.enter_context(patch.object(AMFReaderPluginModule._cura_native_core, "plugin_entry_register_amf_reader", return_value = {"mesh_reader": object()}))
        x3d_metadata = stack.enter_context(patch.object(X3DReaderPluginModule._cura_native_core, "plugin_entry_x3d_reader_metadata", return_value = {"mesh_reader": [{"extension": "x3d", "description": "X3D File"}]}))
        x3d_register = stack.enter_context(patch.object(X3DReaderPluginModule._cura_native_core, "plugin_entry_register_x3d_reader", return_value = {"mesh_reader": object()}))
        image_metadata = stack.enter_context(patch.object(ImageReaderPluginModule._cura_native_core, "plugin_entry_image_reader_metadata", return_value = {"mesh_reader": [{"extension": "jpg", "description": "JPG Image"}]}))
        image_register = stack.enter_context(patch.object(ImageReaderPluginModule._cura_native_core, "plugin_entry_register_image_reader", return_value = {"mesh_reader": object()}))

        assert AMFReaderPluginModule.getMetaData() == {"mesh_reader": [{"extension": "amf", "description": "AMF File"}]}
        assert AMFReaderPluginModule.register(app) == {"mesh_reader": ANY}
        assert X3DReaderPluginModule.getMetaData() == {"mesh_reader": [{"extension": "x3d", "description": "X3D File"}]}
        assert X3DReaderPluginModule.register(app) == {"mesh_reader": ANY}
        assert ImageReaderPluginModule.getMetaData() == {"mesh_reader": [{"extension": "jpg", "description": "JPG Image"}]}
        assert ImageReaderPluginModule.register(app) == {"mesh_reader": ANY}

    amf_metadata.assert_called_once_with()
    amf_register.assert_called_once_with(app)
    x3d_metadata.assert_called_once_with()
    x3d_register.assert_called_once_with(app)
    image_metadata.assert_called_once_with()
    image_register.assert_called_once_with(app)


def test_gcode_reader_and_gzip_entry_modules_route_through_native_helpers():
    app = object()

    with ExitStack() as stack:
        gcode_metadata = stack.enter_context(patch.object(GCodeReaderPluginModule._cura_native_core, "plugin_entry_gcode_reader_metadata", return_value = {"mesh_reader": [{"extension": "gcode", "description": "G-code File"}]}))
        gcode_register = stack.enter_context(patch.object(GCodeReaderPluginModule._cura_native_core, "plugin_entry_register_gcode_reader", return_value = {"mesh_reader": object()}))
        gcode_gz_reader_metadata = stack.enter_context(patch.object(GCodeGzReaderPluginModule._cura_native_core, "plugin_entry_gcode_gz_reader_metadata", return_value = {"mesh_reader": [{"extension": "gcode.gz", "description": "Compressed G-code File"}]}))
        gcode_gz_reader_register = stack.enter_context(patch.object(GCodeGzReaderPluginModule._cura_native_core, "plugin_entry_register_gcode_gz_reader", return_value = {"mesh_reader": object()}))
        gcode_gz_writer_metadata = stack.enter_context(patch.object(GCodeGzWriterPluginModule._cura_native_core, "plugin_entry_gcode_gz_writer_metadata", return_value = {"mesh_writer": {"output": [{"extension": "gcode.gz", "description": "Compressed G-code File", "mime_type": "application/gzip", "mode": ANY, "hide_in_file_dialog": True}]}}))
        gcode_gz_writer_register = stack.enter_context(patch.object(GCodeGzWriterPluginModule._cura_native_core, "plugin_entry_register_gcode_gz_writer", return_value = {"mesh_writer": object()}))

        assert GCodeReaderPluginModule.getMetaData() == {"mesh_reader": [{"extension": "gcode", "description": "G-code File"}]}
        assert GCodeReaderPluginModule.register(app) == {"mesh_reader": ANY}
        assert GCodeGzReaderPluginModule.getMetaData() == {"mesh_reader": [{"extension": "gcode.gz", "description": "Compressed G-code File"}]}
        assert GCodeGzReaderPluginModule.register(app) == {"mesh_reader": ANY}
        assert GCodeGzWriterPluginModule.getMetaData() == {"mesh_writer": {"output": [{"extension": "gcode.gz", "description": "Compressed G-code File", "mime_type": "application/gzip", "mode": ANY, "hide_in_file_dialog": True}]}}
        assert GCodeGzWriterPluginModule.register(app) == {"mesh_writer": ANY}

    gcode_metadata.assert_called_once_with()
    gcode_register.assert_called_once_with(app)
    gcode_gz_reader_metadata.assert_called_once_with()
    gcode_gz_reader_register.assert_called_once_with(app)
    gcode_gz_writer_metadata.assert_called_once_with()
    gcode_gz_writer_register.assert_called_once_with(app)


def test_makerbot_and_ufp_entry_modules_route_through_native_helpers():
    app = object()

    with ExitStack() as stack:
        makerbot_metadata = stack.enter_context(patch.object(MakerbotWriterPluginModule._cura_native_core, "plugin_entry_makerbot_writer_metadata", return_value = {"mesh_writer": {"output": [{"extension": "makerbot", "description": "Makerbot Printfile", "mime_type": "application/x-makerbot", "mode": ANY}]}}))
        makerbot_register = stack.enter_context(patch.object(MakerbotWriterPluginModule._cura_native_core, "plugin_entry_register_makerbot_writer", return_value = {"mesh_writer": object()}))
        ufp_reader_metadata = stack.enter_context(patch.object(UFPReaderPluginModule._cura_native_core, "plugin_entry_ufp_reader_metadata", return_value = {"mesh_reader": [{"mime_type": "application/x-ufp", "extension": "ufp", "description": "UltiMaker Format Package"}]}))
        ufp_reader_register = stack.enter_context(patch.object(UFPReaderPluginModule._cura_native_core, "plugin_entry_register_ufp_reader", return_value = {"mesh_reader": object()}))
        ufp_writer_metadata = stack.enter_context(patch.object(UFPWriterPluginModule._cura_native_core, "plugin_entry_ufp_writer_metadata", return_value = {"mesh_writer": {"output": [{"mime_type": "application/x-ufp", "mode": ANY, "extension": "ufp", "description": "UltiMaker Format Package"}]}}))
        ufp_writer_register = stack.enter_context(patch.object(UFPWriterPluginModule._cura_native_core, "plugin_entry_register_ufp_writer", return_value = {"mesh_writer": object()}))

        assert MakerbotWriterPluginModule.getMetaData() == {"mesh_writer": {"output": [{"extension": "makerbot", "description": "Makerbot Printfile", "mime_type": "application/x-makerbot", "mode": ANY}]}}
        assert MakerbotWriterPluginModule.register(app) == {"mesh_writer": ANY}
        assert UFPReaderPluginModule.getMetaData() == {"mesh_reader": [{"mime_type": "application/x-ufp", "extension": "ufp", "description": "UltiMaker Format Package"}]}
        assert UFPReaderPluginModule.register(app) == {"mesh_reader": ANY}
        assert UFPWriterPluginModule.getMetaData() == {"mesh_writer": {"output": [{"mime_type": "application/x-ufp", "mode": ANY, "extension": "ufp", "description": "UltiMaker Format Package"}]}}
        assert UFPWriterPluginModule.register(app) == {"mesh_writer": ANY}

    makerbot_metadata.assert_called_once_with()
    makerbot_register.assert_called_once_with(app)
    ufp_reader_metadata.assert_called_once_with()
    ufp_reader_register.assert_called_once_with(app)
    ufp_writer_metadata.assert_called_once_with()
    ufp_writer_register.assert_called_once_with(app)


def test_machine_settings_action_model_checker_and_slice_info_entry_modules_route_through_native_helpers():
    app = object()

    with ExitStack() as stack:
        empty_metadata = stack.enter_context(patch.object(MachineSettingsActionPluginModule._cura_native_core, "plugin_entry_empty_metadata", return_value = {}))
        machine_settings_action_register = stack.enter_context(patch.object(MachineSettingsActionPluginModule._cura_native_core, "plugin_entry_register_machine_settings_action", return_value = {"machine_action": object()}))
        model_checker_register = stack.enter_context(patch.object(ModelCheckerPluginModule._cura_native_core, "plugin_entry_register_model_checker", return_value = {"extension": object()}))
        slice_info_register = stack.enter_context(patch.object(SliceInfoPluginModule._cura_native_core, "plugin_entry_register_slice_info_plugin", return_value = {"extension": object()}))

        assert MachineSettingsActionPluginModule.getMetaData() == {}
        assert MachineSettingsActionPluginModule.register(app) == {"machine_action": ANY}
        assert ModelCheckerPluginModule.getMetaData() == {}
        assert ModelCheckerPluginModule.register(app) == {"extension": ANY}
        assert SliceInfoPluginModule.getMetaData() == {}
        assert SliceInfoPluginModule.register(app) == {"extension": ANY}

    assert empty_metadata.call_count == 3
    machine_settings_action_register.assert_called_once_with(app)
    model_checker_register.assert_called_once_with(app)
    slice_info_register.assert_called_once_with(app)


def test_firmware_updater_ultimaker_machine_actions_and_legacy_profile_reader_entry_modules_route_through_native_helpers():
    app = object()

    with ExitStack() as stack:
        empty_metadata = stack.enter_context(patch.object(FirmwareUpdaterPluginModule._cura_native_core, "plugin_entry_empty_metadata", return_value = {}))
        firmware_updater_register = stack.enter_context(patch.object(FirmwareUpdaterPluginModule._cura_native_core, "plugin_entry_register_firmware_updater", return_value = {"machine_action": [object()]}))
        ultimaker_machine_actions_register = stack.enter_context(patch.object(UltimakerMachineActionsPluginModule._cura_native_core, "plugin_entry_register_ultimaker_machine_actions", return_value = {"machine_action": [object(), object()]}))
        legacy_profile_reader_metadata = stack.enter_context(patch.object(LegacyProfileReaderPluginModule._cura_native_core, "plugin_entry_legacy_profile_reader_metadata", return_value = {"profile_reader": [{"extension": "ini", "description": "Cura 15.04 profiles"}]}))
        legacy_profile_reader_register = stack.enter_context(patch.object(LegacyProfileReaderPluginModule._cura_native_core, "plugin_entry_register_legacy_profile_reader", return_value = {"profile_reader": object()}))

        assert FirmwareUpdaterPluginModule.getMetaData() == {}
        assert FirmwareUpdaterPluginModule.register(app) == {"machine_action": ANY}
        assert UltimakerMachineActionsPluginModule.getMetaData() == {}
        assert UltimakerMachineActionsPluginModule.register(app) == {"machine_action": ANY}
        assert LegacyProfileReaderPluginModule.getMetaData() == {"profile_reader": [{"extension": "ini", "description": "Cura 15.04 profiles"}]}
        assert LegacyProfileReaderPluginModule.register(app) == {"profile_reader": ANY}

    assert empty_metadata.call_count == 2
    firmware_updater_register.assert_called_once_with(app)
    ultimaker_machine_actions_register.assert_called_once_with(app)
    legacy_profile_reader_metadata.assert_called_once_with()
    legacy_profile_reader_register.assert_called_once_with(app)


def test_per_object_settings_paint_and_support_eraser_entry_modules_route_through_native_helpers():
    app = object()

    with ExitStack() as stack:
        per_object_settings_metadata = stack.enter_context(patch.object(PerObjectSettingsToolPluginModule._cura_native_core, "plugin_entry_per_object_settings_tool_metadata", return_value = {"tool": {"name": "Per Model Settings", "description": "Configure Per Model Settings", "icon": "MeshType", "tool_panel": "PerObjectSettingsPanel.qml", "weight": 3}}))
        per_object_settings_register = stack.enter_context(patch.object(PerObjectSettingsToolPluginModule._cura_native_core, "plugin_entry_register_per_object_settings_tool", return_value = {"tool": object()}))
        paint_metadata = stack.enter_context(patch.object(PaintToolPluginModule._cura_native_core, "plugin_entry_paint_tool_metadata", return_value = {"tool": {"name": "Paint", "description": "Paint Model", "icon": "Brush", "tool_panel": "PaintTool.qml", "weight": 0}, "view": {"name": "Paint view", "weight": 0, "visible": False}}))
        paint_register = stack.enter_context(patch.object(PaintToolPluginModule._cura_native_core, "plugin_entry_register_paint_tool", return_value = {"tool": object(), "view": object()}))
        support_eraser_metadata = stack.enter_context(patch.object(SupportEraserPluginModule._cura_native_core, "plugin_entry_support_eraser_metadata", return_value = {"tool": {"name": "Support Blocker", "description": "Create a volume in which supports are not printed.", "icon": "SupportBlocker", "weight": 4}}))
        support_eraser_register = stack.enter_context(patch.object(SupportEraserPluginModule._cura_native_core, "plugin_entry_register_support_eraser", return_value = {"tool": object()}))

        assert PerObjectSettingsToolPluginModule.getMetaData() == {"tool": {"name": "Per Model Settings", "description": "Configure Per Model Settings", "icon": "MeshType", "tool_panel": "PerObjectSettingsPanel.qml", "weight": 3}}
        assert PerObjectSettingsToolPluginModule.register(app) == {"tool": ANY}
        assert PaintToolPluginModule.getMetaData() == {"tool": {"name": "Paint", "description": "Paint Model", "icon": "Brush", "tool_panel": "PaintTool.qml", "weight": 0}, "view": {"name": "Paint view", "weight": 0, "visible": False}}
        assert PaintToolPluginModule.register(app) == {"tool": ANY, "view": ANY}
        assert SupportEraserPluginModule.getMetaData() == {"tool": {"name": "Support Blocker", "description": "Create a volume in which supports are not printed.", "icon": "SupportBlocker", "weight": 4}}
        assert SupportEraserPluginModule.register(app) == {"tool": ANY}

    per_object_settings_metadata.assert_called_once_with()
    per_object_settings_register.assert_called_once_with(app)
    paint_metadata.assert_called_once_with()
    paint_register.assert_called_once_with(app)
    support_eraser_metadata.assert_called_once_with()
    support_eraser_register.assert_called_once_with(app)


def test_trimesh_gcode_profile_and_3mf_reader_entry_modules_route_through_native_helpers():
    app = object()

    with ExitStack() as stack:
        trimesh_metadata = stack.enter_context(patch.object(TrimeshReaderPluginModule._cura_native_core, "plugin_entry_trimesh_reader_metadata", return_value = {"mesh_reader": [{"extension": "ctm", "description": "Open Compressed Triangle Mesh"}]}))
        trimesh_register = stack.enter_context(patch.object(TrimeshReaderPluginModule._cura_native_core, "plugin_entry_register_trimesh_reader", return_value = {"mesh_reader": object()}))
        gcode_profile_metadata = stack.enter_context(patch.object(GCodeProfileReaderPluginModule._cura_native_core, "plugin_entry_gcode_profile_reader_metadata", return_value = {"profile_reader": [{"extension": "gcode", "description": "G-code File"}]}))
        gcode_profile_register = stack.enter_context(patch.object(GCodeProfileReaderPluginModule._cura_native_core, "plugin_entry_register_gcode_profile_reader", return_value = {"profile_reader": object()}))
        three_mf_metadata = stack.enter_context(patch.object(ThreeMFReaderPluginModule._cura_native_core, "plugin_entry_3mf_reader_metadata", return_value = {"mesh_reader": [{"extension": "3mf", "description": "3MF File"}], "workspace_reader": [{"extension": "3mf", "description": "3MF File"}]}))
        three_mf_register = stack.enter_context(patch.object(ThreeMFReaderPluginModule._cura_native_core, "plugin_entry_register_3mf_reader", return_value = {"mesh_reader": object(), "workspace_reader": object()}))

        assert TrimeshReaderPluginModule.getMetaData() == {"mesh_reader": [{"extension": "ctm", "description": "Open Compressed Triangle Mesh"}]}
        assert TrimeshReaderPluginModule.register(app) == {"mesh_reader": ANY}
        assert GCodeProfileReaderPluginModule.getMetaData() == {"profile_reader": [{"extension": "gcode", "description": "G-code File"}]}
        assert GCodeProfileReaderPluginModule.register(app) == {"profile_reader": ANY}
        assert ThreeMFReaderPluginModule.getMetaData() == {"mesh_reader": [{"extension": "3mf", "description": "3MF File"}], "workspace_reader": [{"extension": "3mf", "description": "3MF File"}]}
        assert ThreeMFReaderPluginModule.register(app) == {"mesh_reader": ANY, "workspace_reader": ANY}

    trimesh_metadata.assert_called_once_with()
    trimesh_register.assert_called_once_with(app)
    gcode_profile_metadata.assert_called_once_with()
    gcode_profile_register.assert_called_once_with(app)
    three_mf_metadata.assert_called_once_with()
    three_mf_register.assert_called_once_with(app)


def test_zero_conf_client_entrypoints_are_native_handoffs():
    zero_conf_client = object.__new__(ZeroConfClientModule.ZeroConfClient)
    zeroconf = MagicMock()
    service_type = "_ultimaker._tcp.local."
    name = "office-s5._ultimaker._tcp.local."
    state_change = MagicMock()

    with patch.object(ZeroConfClientModule._cura_native_core, "zero_conf_client_start") as native_start, \
            patch.object(ZeroConfClientModule._cura_native_core, "zero_conf_client_stop") as native_stop, \
            patch.object(ZeroConfClientModule._cura_native_core, "zero_conf_client_queue_service") as native_queue, \
            patch.object(ZeroConfClientModule._cura_native_core, "zero_conf_client_handle_on_service_changed_requests") as native_handle, \
            patch.object(ZeroConfClientModule._cura_native_core, "zero_conf_client_on_service_changed", return_value=True) as native_changed, \
            patch.object(ZeroConfClientModule._cura_native_core, "zero_conf_client_on_service_added", return_value=True) as native_added, \
            patch.object(ZeroConfClientModule._cura_native_core, "zero_conf_client_on_service_removed", return_value=True) as native_removed:
        ZeroConfClientModule.ZeroConfClient.start(zero_conf_client)
        ZeroConfClientModule.ZeroConfClient.stop(zero_conf_client)
        ZeroConfClientModule.ZeroConfClient._queueService(zero_conf_client, zeroconf, service_type, name, state_change)
        ZeroConfClientModule.ZeroConfClient._handleOnServiceChangedRequests(zero_conf_client)
        assert ZeroConfClientModule.ZeroConfClient._onServiceChanged(zero_conf_client, zeroconf, service_type, name, state_change) is True
        assert ZeroConfClientModule.ZeroConfClient._onServiceAdded(zero_conf_client, zeroconf, service_type, name) is True
        assert ZeroConfClientModule.ZeroConfClient._onServiceRemoved(zero_conf_client, name) is True

    native_start.assert_called_once_with(zero_conf_client)
    native_stop.assert_called_once_with(zero_conf_client)
    native_queue.assert_called_once_with(zero_conf_client, zeroconf, service_type, name, state_change)
    native_handle.assert_called_once_with(zero_conf_client)
    native_changed.assert_called_once_with(zero_conf_client, zeroconf, service_type, name, state_change)
    native_added.assert_called_once_with(zero_conf_client, zeroconf, service_type, name)
    native_removed.assert_called_once_with(zero_conf_client, name)


def test_native_contract_requires_native_thread_affinity_rules():
    assert "UI thread" in CONVEX_HULL_CONTRACT.thread_contract
    assert "native-owned thread-affinity rules" in CONVEX_HULL_CONTRACT.thread_contract
    assert "Python/Qt main thread" not in CONVEX_HULL_CONTRACT.thread_contract
