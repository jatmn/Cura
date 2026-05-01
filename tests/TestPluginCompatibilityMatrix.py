import importlib
import warnings

from cura.PluginCompatibility import (
    DEPRECATED_API_SHIMS,
    NATIVE_PLUGIN_API,
    PLUGIN_COMPATIBILITY_CASES,
    deprecated_api_call_count,
    record_deprecated_api_call,
    reset_deprecated_api_tracking,
)


class _Sentinel:
    pass


def _assert_registers(monkeypatch, module_name, patch_path, expected_keys):
    module = importlib.import_module(module_name)
    sentinel = _Sentinel()
    target = module
    parts = patch_path.split(".")
    for part in parts[:-1]:
        target = getattr(target, part)
    monkeypatch.setattr(target, parts[-1], lambda *args, **kwargs: sentinel)

    registered = module.register(_Sentinel())

    assert set(registered) == set(expected_keys)
    for key in expected_keys:
        assert registered[key] is sentinel


def test_phase5_contract_matrix_covers_all_required_plugin_families():
    assert set(PLUGIN_COMPATIBILITY_CASES) == {
        "file_reader",
        "file_writer",
        "tool_view_stage",
        "output_device",
        "backend",
        "profile_reader",
        "profile_writer",
        "marketplace_cloud",
        "post_processing",
    }
    for case in PLUGIN_COMPATIBILITY_CASES.values():
        assert case.plugin_id
        assert case.expected_registration
        assert case.compatibility_surface
        assert case.python_surface_scope in {"third_party_plugin_translation", "marketplace_translation", "migration_candidate"}
        assert case.production_owner in {"plugin", "mixed"}
        assert case.allowed_python_reason


def test_phase5_classification_distinguishes_legacy_marketplace_and_migration_work():
    assert PLUGIN_COMPATIBILITY_CASES["marketplace_cloud"].python_surface_scope == "marketplace_translation"
    assert PLUGIN_COMPATIBILITY_CASES["backend"].native_replacement_required is True
    for key in ("file_reader", "file_writer", "tool_view_stage", "output_device", "profile_reader", "profile_writer"):
        assert PLUGIN_COMPATIBILITY_CASES[key].python_surface_scope == "third_party_plugin_translation"
        assert PLUGIN_COMPATIBILITY_CASES[key].native_replacement_required is False


def test_representative_bundled_plugin_metadata_contracts():
    for module_name, metadata_key in (
        ("plugins.TrimeshReader", "mesh_reader"),
        ("plugins.GCodeWriter", "mesh_writer"),
        ("plugins.PrepareStage", "stage"),
        ("plugins.SolidView", "view"),
        ("plugins.CuraProfileReader", "profile_reader"),
        ("plugins.CuraProfileWriter", "profile_writer"),
    ):
        metadata = importlib.import_module(module_name).getMetaData()
        assert metadata_key in metadata


def test_file_reader_writer_profile_backend_and_output_registration(monkeypatch):
    _assert_registers(monkeypatch, "plugins.TrimeshReader", "TrimeshReader.TrimeshReader", ("mesh_reader",))
    _assert_registers(monkeypatch, "plugins.GCodeWriter", "GCodeWriter.GCodeWriter", ("mesh_writer",))
    _assert_registers(monkeypatch, "plugins.CuraProfileReader", "CuraProfileReader.CuraProfileReader", ("profile_reader",))
    _assert_registers(monkeypatch, "plugins.CuraProfileWriter", "CuraProfileWriter.CuraProfileWriter", ("profile_writer",))
    _assert_registers(monkeypatch, "plugins.CuraEngineBackend", "CuraEngineBackend.CuraEngineBackend", ("backend",))
    _assert_registers(monkeypatch, "plugins.USBPrinting", "USBPrinterOutputDeviceManager.USBPrinterOutputDeviceManager", ("output_device",))


def test_tool_view_stage_and_post_processing_registration(monkeypatch):
    _assert_registers(monkeypatch, "plugins.PrepareStage", "PrepareStage.PrepareStage", ("stage",))
    _assert_registers(monkeypatch, "plugins.SolidView", "SolidView.SolidView", ("view",))
    _assert_registers(monkeypatch, "plugins.PostProcessingPlugin", "PostProcessingPlugin.PostProcessingPlugin", ("extension",))


def test_marketplace_cloud_registration_keeps_extension_list(monkeypatch):
    module = importlib.import_module("plugins.Marketplace")
    sync = _Sentinel()
    marketplace = _Sentinel()
    monkeypatch.setattr(module, "SyncOrchestrator", lambda app: sync)
    monkeypatch.setattr(module, "Marketplace", lambda: marketplace)

    registered = module.register(_Sentinel())

    assert set(registered) == {"extension"}
    assert registered["extension"] == [sync, marketplace]


def test_deprecated_api_shim_tracking_warns_once_per_api():
    reset_deprecated_api_tracking()
    api_name = "cura.API.marketplaceCompatibilityShim"
    DEPRECATED_API_SHIMS[api_name] = "Marketplace compatibility shim"

    try:
        with warnings.catch_warnings(record = True) as caught:
            warnings.simplefilter("always")
            record_deprecated_api_call(api_name)
            record_deprecated_api_call(api_name)
    finally:
        DEPRECATED_API_SHIMS.pop(api_name)

    assert deprecated_api_call_count(api_name) == 2
    assert len(caught) == 1
    assert issubclass(caught[0].category, DeprecationWarning)


def test_deprecated_api_shim_tracking_rejects_unclassified_shims():
    reset_deprecated_api_tracking()

    try:
        record_deprecated_api_call("cura.API.unclassifiedInternalShim")
        assert False, "unclassified shim should fail"
    except KeyError:
        pass


def test_native_plugin_api_is_primary_with_legacy_python_plugin_support():
    assert NATIVE_PLUGIN_API["status"] == "native_primary"
    assert NATIVE_PLUGIN_API["required_for_python_plugins"] is False
    assert NATIVE_PLUGIN_API["legacy_python_plugins_supported"] is True
    assert "native API is primary" in NATIVE_PLUGIN_API["registration_surface"]
    assert "Python register(app) remains supported" in NATIVE_PLUGIN_API["registration_surface"]
