import pytest

from cura.Native import _cura_native_core


def test_native_plugin_api_is_loadable_with_legacy_python_support():
    assert _cura_native_core is not None

    descriptor = _cura_native_core.plugin_api_descriptor()

    assert descriptor["abi"] == "cura.native.plugin.v1"
    assert descriptor["registration"] == "side_by_side"
    assert descriptor["python_plugins_required"] is False
    assert descriptor["legacy_python_plugins_supported"] is True


def test_native_event_bridge_is_limited_to_plugin_translation():
    event = _cura_native_core.bridge_event("marketplace.packageChanged", {"state": "started"})

    assert event["event"] == "marketplace.packageChanged"
    assert event["thread_affinity"] == "python_qt_main_thread"
    assert event["payload"] == {"state": "started"}
    assert event["handled"] is True

    with pytest.raises(ValueError, match = "plugin translation"):
        _cura_native_core.bridge_event("slicingStateChanged", {"state": "started"})


def test_native_backed_plugin_wrapper_handles_are_translation_scoped():
    wrapper = _cura_native_core.wrap_native_handle("third_party_mesh", "mesh-123")

    assert wrapper["kind"] == "third_party_mesh"
    assert wrapper["id"] == "mesh-123"
    assert wrapper["owner"] == "native_core"

    with pytest.raises(ValueError, match = "plugin translation"):
        _cura_native_core.wrap_native_handle("mesh", "mesh-123")
