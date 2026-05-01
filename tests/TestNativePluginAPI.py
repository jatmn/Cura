from cura.Native.native_core import bridge_event, native_core_available, plugin_api_descriptor, wrap_native_handle


def test_native_plugin_api_is_loadable_with_legacy_python_support():
    assert native_core_available() is True

    descriptor = plugin_api_descriptor()

    assert descriptor["abi"] == "cura.native.plugin.v1"
    assert descriptor["registration"] == "side_by_side"
    assert descriptor["python_plugins_required"] is False
    assert descriptor["legacy_python_plugins_supported"] is True


def test_native_event_bridge_enforces_python_qt_thread_boundary():
    event = bridge_event("slicingStateChanged", {"state": "started"})

    assert event["event"] == "slicingStateChanged"
    assert event["thread_affinity"] == "python_qt_main_thread"
    assert event["payload"] == {"state": "started"}
    assert event["handled"] is True


def test_native_backed_plugin_wrapper_handles_preserve_identity_token():
    wrapper = wrap_native_handle("mesh", "mesh-123")

    assert wrapper["kind"] == "mesh"
    assert wrapper["id"] == "mesh-123"
    assert wrapper["owner"] == "native_core"
