from unittest.mock import MagicMock, patch

import numpy

from UM.Mesh.MeshBuilder import MeshBuilder
from UM.Scene.SceneNode import SceneNode

from cura.Native.NativeContracts import (
    CONVEX_HULL_CONTRACT,
    NATIVE_WRAPPER_CONTRACTS,
    SETTINGS_RESOLVER_CORPUS,
    SLICE_PAYLOAD_CORPUS,
)
from cura.Native.convex_hull import project_unique_rounded_xz
from cura.Scene.ConvexHullDecorator import ConvexHullDecorator
from plugins.CuraEngineBackend.StartSliceJob import StartJobResult, StartSliceJob


class _FakeArcusMessage:
    def __init__(self):
        self.repeated = {}

    def addRepeatedMessage(self, name):
        message = _FakeArcusMessage()
        self.repeated.setdefault(name, []).append(message)
        return message


def test_convex_hull_native_wrapper_contract_is_explicit():
    contract = NATIVE_WRAPPER_CONTRACTS["convex_hull.project_unique_rounded_xz"]

    assert contract == CONVEX_HULL_CONTRACT
    assert contract.python_wrapper == "cura.Native.convex_hull.project_unique_rounded_xz"
    assert contract.python_fallback == "cura.Native.convex_hull.project_unique_rounded_xz_python"
    assert contract.fallback_environment == "CURA_CONVEX_HULL_DISABLE_NATIVE"
    assert contract.supported_dtypes == ("float32", "float64")
    assert contract.mutates_input is False
    assert contract.returns_new_array is True
    assert contract.plugin_visible_api is False


def test_scene_mesh_identity_lifetime_and_input_ownership_are_preserved():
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

    result = project_unique_rounded_xz(vertices)

    assert node.getMeshData() is mesh_data
    assert decorator.getNode() is node
    assert numpy.array_equal(vertices, original_vertices)
    assert not numpy.shares_memory(vertices, result)
    assert result.shape[1] == 2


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


def test_start_slice_job_backend_plugin_payload_matches_golden(monkeypatch):
    root = SceneNode()
    node = SceneNode()
    node.setName("cube")
    builder = MeshBuilder()
    builder.addCube(10, 10, 10)
    node.setMeshData(builder.build())
    root.addChild(node)
    node.callDecoration = MagicMock(side_effect = lambda name, *args, **kwargs: {
        "isSliceable": True,
        "isNonPrintingMesh": False,
        "isAntiOverhangMesh": False,
        "getBuildPlateNumber": 0,
        "getActiveExtruderPosition": 0,
        "packTexture": None,
    }.get(name))
    root.callDecoration = MagicMock(return_value = None)

    scene = MagicMock()
    scene.getRoot.return_value = root
    controller = MagicMock()
    controller.getScene.return_value = scene
    stack = MagicMock()
    stack.extruderList = []
    stack.getProperty.return_value = "all_at_once"
    app = MagicMock()
    app.getController.return_value = controller
    app.getGlobalContainerStack.return_value = stack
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
    with patch("plugins.CuraEngineBackend.StartSliceJob.CuraApplication.getInstance", return_value = app), \
            patch("plugins.CuraEngineBackend.StartSliceJob.Job.yieldThread"):
        job = StartSliceJob(slice_message)
        job.setBuildPlate(0)
        monkeypatch.setattr(job, "_checkStackForErrors", lambda stack: False)
        monkeypatch.setattr(job, "_buildGlobalSettingsMessage", lambda stack: None)
        monkeypatch.setattr(job, "_buildGlobalInheritsStackMessage", lambda stack: None)
        monkeypatch.setattr(job, "_handlePerObjectSettings", lambda node, message: None)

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


def test_qt_thread_affinity_stays_out_of_native_helper_contract():
    assert "Qt" in CONVEX_HULL_CONTRACT.thread_affinity
    assert "main thread" in CONVEX_HULL_CONTRACT.thread_affinity
    assert "SceneNode mutation" in CONVEX_HULL_CONTRACT.thread_affinity
