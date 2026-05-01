import numpy
import pytest

from cura.Native import _cura_native_core
from cura.Settings.SettingVisibilityPreset import SettingVisibilityPreset


def test_cura_native_core_module_is_built_and_loaded():
    assert _cura_native_core is not None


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


def test_native_scene_graph_and_build_plate_index_core():
    entries = [
        {"id": 1, "parent": None, "build_plate": 0, "visible": True},
        {"id": 2, "parent": 1, "build_plate": 0, "visible": True},
        {"id": 3, "parent": 1, "build_plate": 1, "visible": True},
        {"id": 4, "parent": None, "build_plate": 0, "visible": False},
    ]

    graph = _cura_native_core.build_scene_graph(entries)

    assert graph["node_count"] == 4
    assert graph["root_ids"] == [1, 4]
    assert graph["children"][1] == [2, 3]
    assert graph["build_plates"][0] == [1, 2, 4]
    assert _cura_native_core.filter_build_plate(entries, 0) == [1, 2]


def test_native_build_plate_filter_propagates_visibility_errors():
    class BrokenBool:
        def __bool__(self):
            raise RuntimeError("visibility failed")

    with pytest.raises(RuntimeError, match = "visibility failed"):
        _cura_native_core.filter_build_plate([{"id": 1, "build_plate": 0, "visible": BrokenBool()}], 0)


def test_native_preview_data_model_summary():
    summary = _cura_native_core.summarize_preview_layers([
        {"layer_nr": 0, "segments": [(0, 0), (1, 1)]},
        {"layer_nr": 1, "segments": [(2, 2)]},
    ])

    assert summary == {"layer_count": 2, "segment_count": 3}


def test_native_preview_summary_propagates_segment_length_errors():
    class BrokenSegments:
        def __len__(self):
            raise RuntimeError("segments failed")

    with pytest.raises(RuntimeError, match = "segments failed"):
        _cura_native_core.summarize_preview_layers([{"segments": BrokenSegments()}])


def test_native_settings_resolver_uses_cura_stack_order():
    stacks = [
        {"type": "definition", "settings": {"speed": {"value": 50}}},
        {"type": "quality", "settings": {"speed": {"value": 60}}},
        {"type": "user", "settings": {"speed": {"value": 70}}},
    ]

    assert _cura_native_core.resolve_setting(stacks, "speed", "value") == 70
    assert _cura_native_core.resolve_setting(stacks, "missing", "value") is None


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


def test_native_plugin_api_event_bridge_and_wrapper_handles_are_real_surfaces():
    descriptor = _cura_native_core.plugin_api_descriptor()
    event = _cura_native_core.bridge_event("third_party.selectionChanged", {"node": 42})
    wrapper = _cura_native_core.wrap_native_handle("third_party_scene_node", 42)

    assert descriptor["abi"] == "cura.native.plugin.v1"
    assert descriptor["legacy_python_plugins_supported"] is True
    assert event["thread_affinity"] == "python_qt_main_thread"
    assert event["payload"] == {"node": 42}
    assert wrapper == {"kind": "third_party_scene_node", "id": 42, "owner": "native_core"}
