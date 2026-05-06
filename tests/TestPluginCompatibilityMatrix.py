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


def test_marketplace_is_the_only_new_surface_python_translation_case():
    translation_cases = [case.plugin_id for case in PLUGIN_COMPATIBILITY_CASES.values() if case.python_surface_scope == "marketplace_translation"]

    assert translation_cases == ["Marketplace"]


def test_representative_bundled_plugin_metadata_contracts():
    for module_name, metadata_key in (
        ("plugins.AMFReader", "mesh_reader"),
        ("plugins.GCodeReader", "mesh_reader"),
        ("plugins.GCodeGzReader", "mesh_reader"),
        ("plugins.GCodeGzWriter", "mesh_writer"),
        ("plugins.GCodeProfileReader", "profile_reader"),
        ("plugins.ImageReader", "mesh_reader"),
        ("plugins.MakerbotWriter", "mesh_writer"),
        ("plugins.GCodeWriter", "mesh_writer"),
        ("plugins.PrepareStage", "stage"),
        ("plugins.PreviewStage", "stage"),
        ("plugins.MonitorStage", "stage"),
        ("plugins.PerObjectSettingsTool", "tool"),
        ("plugins.PaintTool", "tool"),
        ("plugins.SolidView", "view"),
        ("plugins.SupportEraser", "tool"),
        ("plugins.XRayView", "view"),
        ("plugins.CuraProfileReader", "profile_reader"),
        ("plugins.CuraProfileWriter", "profile_writer"),
        ("plugins.X3DReader", "mesh_reader"),
    ):
        metadata = importlib.import_module(module_name).getMetaData()
        assert metadata_key in metadata


def test_file_reader_writer_profile_backend_and_output_registration(monkeypatch):
    _assert_registers(monkeypatch, "plugins.AMFReader", "AMFReader.AMFReader", ("mesh_reader",))
    _assert_registers(monkeypatch, "plugins.ImageReader", "ImageReader.ImageReader", ("mesh_reader",))
    _assert_registers(monkeypatch, "plugins.MakerbotWriter", "MakerbotWriter.MakerbotWriter", ("mesh_writer",))
    _assert_registers(monkeypatch, "plugins.GCodeWriter", "GCodeWriter.GCodeWriter", ("mesh_writer",))
    _assert_registers(monkeypatch, "plugins.CuraProfileReader", "CuraProfileReader.CuraProfileReader", ("profile_reader",))
    _assert_registers(monkeypatch, "plugins.CuraProfileWriter", "CuraProfileWriter.CuraProfileWriter", ("profile_writer",))
    _assert_registers(monkeypatch, "plugins.X3DReader", "X3DReader.X3DReader", ("mesh_reader",))
    _assert_registers(monkeypatch, "plugins.CuraEngineBackend", "CuraEngineBackend.CuraEngineBackend", ("backend",))
    _assert_registers(monkeypatch, "plugins.USBPrinting", "USBPrinterOutputDeviceManager.USBPrinterOutputDeviceManager", ("output_device",))


def test_gcode_reader_and_gzip_plugin_registration_preserves_public_contract(monkeypatch):
    gcode_reader_module = importlib.import_module("plugins.GCodeReader")
    gcode_gz_reader_module = importlib.import_module("plugins.GCodeGzReader")
    gcode_gz_writer_module = importlib.import_module("plugins.GCodeGzWriter")
    app = _Sentinel()

    monkeypatch.setattr(gcode_reader_module._cura_native_core, "plugin_entry_register_gcode_reader", lambda current_app: {"mesh_reader": current_app})
    monkeypatch.setattr(gcode_gz_reader_module._cura_native_core, "plugin_entry_register_gcode_gz_reader", lambda current_app: {"mesh_reader": current_app})
    monkeypatch.setattr(gcode_gz_writer_module._cura_native_core, "plugin_entry_register_gcode_gz_writer", lambda current_app: {"mesh_writer": current_app})

    assert gcode_reader_module.register(app) == {"mesh_reader": app}
    assert gcode_gz_reader_module.register(app) == {"mesh_reader": app}
    assert gcode_gz_writer_module.register(app) == {"mesh_writer": app}


def test_makerbot_and_ufp_plugin_registration_preserves_public_contract(monkeypatch):
    makerbot_module = importlib.import_module("plugins.MakerbotWriter")
    ufp_reader_module = importlib.import_module("plugins.UFPReader")
    ufp_writer_module = importlib.import_module("plugins.UFPWriter")
    app = _Sentinel()

    monkeypatch.setattr(makerbot_module._cura_native_core, "plugin_entry_register_makerbot_writer", lambda current_app: {"mesh_writer": current_app})
    monkeypatch.setattr(ufp_reader_module._cura_native_core, "plugin_entry_register_ufp_reader", lambda current_app: {"mesh_reader": current_app})
    monkeypatch.setattr(ufp_writer_module._cura_native_core, "plugin_entry_register_ufp_writer", lambda current_app: {"mesh_writer": current_app})

    assert makerbot_module.register(app) == {"mesh_writer": app}
    assert ufp_reader_module.register(app) == {"mesh_reader": app}
    assert ufp_writer_module.register(app) == {"mesh_writer": app}


def test_machine_settings_action_model_checker_and_slice_info_registration_preserves_public_contract(monkeypatch):
    machine_settings_action_module = importlib.import_module("plugins.MachineSettingsAction")
    model_checker_module = importlib.import_module("plugins.ModelChecker")
    slice_info_module = importlib.import_module("plugins.SliceInfoPlugin")
    app = _Sentinel()

    monkeypatch.setattr(machine_settings_action_module._cura_native_core, "plugin_entry_register_machine_settings_action", lambda current_app: {"machine_action": current_app})
    monkeypatch.setattr(model_checker_module._cura_native_core, "plugin_entry_register_model_checker", lambda current_app: {"extension": current_app})
    monkeypatch.setattr(slice_info_module._cura_native_core, "plugin_entry_register_slice_info_plugin", lambda current_app: {"extension": current_app})

    assert machine_settings_action_module.register(app) == {"machine_action": app}
    assert model_checker_module.register(app) == {"extension": app}
    assert slice_info_module.register(app) == {"extension": app}


def test_firmware_updater_ultimaker_machine_actions_and_legacy_profile_reader_registration_preserves_public_contract(monkeypatch):
    firmware_updater_module = importlib.import_module("plugins.FirmwareUpdater")
    ultimaker_machine_actions_module = importlib.import_module("plugins.UltimakerMachineActions")
    legacy_profile_reader_module = importlib.import_module("plugins.LegacyProfileReader")
    app = _Sentinel()

    monkeypatch.setattr(firmware_updater_module._cura_native_core, "plugin_entry_register_firmware_updater", lambda current_app: {"machine_action": [current_app]})
    monkeypatch.setattr(ultimaker_machine_actions_module._cura_native_core, "plugin_entry_register_ultimaker_machine_actions", lambda current_app: {"machine_action": [current_app, current_app]})
    monkeypatch.setattr(legacy_profile_reader_module._cura_native_core, "plugin_entry_register_legacy_profile_reader", lambda current_app: {"profile_reader": current_app})

    assert firmware_updater_module.register(app) == {"machine_action": [app]}
    assert ultimaker_machine_actions_module.register(app) == {"machine_action": [app, app]}
    assert legacy_profile_reader_module.register(app) == {"profile_reader": app}


def test_per_object_settings_paint_and_support_eraser_registration_preserves_public_contract(monkeypatch):
    per_object_settings_module = importlib.import_module("plugins.PerObjectSettingsTool")
    paint_module = importlib.import_module("plugins.PaintTool")
    support_eraser_module = importlib.import_module("plugins.SupportEraser")
    app = _Sentinel()

    monkeypatch.setattr(per_object_settings_module._cura_native_core, "plugin_entry_register_per_object_settings_tool", lambda current_app: {"tool": current_app})
    monkeypatch.setattr(paint_module._cura_native_core, "plugin_entry_register_paint_tool", lambda current_app: {"tool": current_app, "view": current_app})
    monkeypatch.setattr(support_eraser_module._cura_native_core, "plugin_entry_register_support_eraser", lambda current_app: {"tool": current_app})

    assert per_object_settings_module.register(app) == {"tool": app}
    assert paint_module.register(app) == {"tool": app, "view": app}
    assert support_eraser_module.register(app) == {"tool": app}


def test_trimesh_gcode_profile_and_3mf_reader_registration_preserves_public_contract(monkeypatch):
    trimesh_reader_module = importlib.import_module("plugins.TrimeshReader")
    gcode_profile_reader_module = importlib.import_module("plugins.GCodeProfileReader")
    three_mf_reader_module = importlib.import_module("plugins.3MFReader")
    app = _Sentinel()

    monkeypatch.setattr(trimesh_reader_module._cura_native_core, "plugin_entry_register_trimesh_reader", lambda current_app: {"mesh_reader": current_app})
    monkeypatch.setattr(gcode_profile_reader_module._cura_native_core, "plugin_entry_register_gcode_profile_reader", lambda current_app: {"profile_reader": current_app})
    monkeypatch.setattr(three_mf_reader_module._cura_native_core, "plugin_entry_register_3mf_reader", lambda current_app: {"mesh_reader": current_app, "workspace_reader": current_app})

    assert trimesh_reader_module.register(app) == {"mesh_reader": app}
    assert gcode_profile_reader_module.register(app) == {"profile_reader": app}
    assert three_mf_reader_module.register(app) == {"mesh_reader": app, "workspace_reader": app}


def test_um3_network_plugin_registration_preserves_output_device_and_machine_action(monkeypatch):
    module = importlib.import_module("plugins.UM3NetworkPrinting")
    output_device = _Sentinel()
    machine_action = _Sentinel()
    monkeypatch.setattr(module.UM3OutputDevicePlugin, "UM3OutputDevicePlugin", lambda: output_device)
    monkeypatch.setattr(module.UltimakerNetworkedPrinterAction, "UltimakerNetworkedPrinterAction", lambda: machine_action)

    registered = module.register(_Sentinel())

    assert registered == {"output_device": output_device, "machine_action": machine_action}


def test_tool_view_stage_and_post_processing_registration(monkeypatch):
    _assert_registers(monkeypatch, "plugins.PrepareStage", "PrepareStage.PrepareStage", ("stage",))
    _assert_registers(monkeypatch, "plugins.PreviewStage", "PreviewStage.PreviewStage", ("stage",))
    _assert_registers(monkeypatch, "plugins.MonitorStage", "MonitorStage.MonitorStage", ("stage",))
    _assert_registers(monkeypatch, "plugins.SolidView", "SolidView.SolidView", ("view",))
    _assert_registers(monkeypatch, "plugins.XRayView", "XRayView.XRayView", ("view",))
    _assert_registers(monkeypatch, "plugins.PostProcessingPlugin", "PostProcessingPlugin.PostProcessingPlugin", ("extension",))


def test_marketplace_cloud_registration_keeps_extension_list(monkeypatch):
    module = importlib.import_module("plugins.Marketplace")
    sync = _Sentinel()
    marketplace = _Sentinel()
    monkeypatch.setattr(module._cura_native_core, "plugin_entry_register_marketplace", lambda app: {"extension": [sync, marketplace]})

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
    assert NATIVE_PLUGIN_API["new_surface_registration"] == "native_only"
    assert NATIVE_PLUGIN_API["new_surface_python_translation"] == "marketplace_translation"
    assert NATIVE_PLUGIN_API["legacy_python_surface_scope"] == ("marketplace_translation", "third_party_plugin_translation")
    assert NATIVE_PLUGIN_API["descriptor_loader"] == "cura.Native._cura_native_core.plugin_api_descriptor"
    assert "native API is primary" in NATIVE_PLUGIN_API["registration_surface"]
    assert "Marketplace-only" in NATIVE_PLUGIN_API["registration_surface"]
    assert "Python register(app) remains supported" in NATIVE_PLUGIN_API["registration_surface"]
