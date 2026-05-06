# Copyright (c) 2026 UltiMaker
# Cura is released under the terms of the LGPLv3 or higher.

from dataclasses import dataclass
from typing import Dict, Tuple
import warnings


@dataclass(frozen = True)
class PluginCompatibilityCase:
    category: str
    plugin_id: str
    expected_registration: Tuple[str, ...]
    compatibility_surface: str
    python_surface_scope: str
    production_owner: str
    allowed_python_reason: str
    native_replacement_required: bool


PLUGIN_COMPATIBILITY_CASES: Dict[str, PluginCompatibilityCase] = {
    "file_reader": PluginCompatibilityCase("file_reader", "TrimeshReader", ("mesh_reader",), "mesh reader metadata and register(app)", "third_party_plugin_translation", "plugin", "third-party reader compatibility", False),
    "file_writer": PluginCompatibilityCase("file_writer", "GCodeWriter", ("mesh_writer",), "mesh writer metadata and register(app)", "third_party_plugin_translation", "plugin", "third-party writer compatibility", False),
    "tool_view_stage": PluginCompatibilityCase("tool_view_stage", "PrepareStage", ("stage",), "stage registration and QML component ownership", "third_party_plugin_translation", "plugin", "third-party tool/view/stage compatibility", False),
    "output_device": PluginCompatibilityCase("output_device", "USBPrinting", ("output_device",), "output-device registration remains Python/plugin owned", "third_party_plugin_translation", "plugin", "third-party output-device compatibility", False),
    "backend": PluginCompatibilityCase("backend", "CuraEngineBackend", ("backend",), "backend plugin registration remains Python/plugin owned", "migration_candidate", "mixed", "legacy backend registration compatibility while slice payloads move native", True),
    "profile_reader": PluginCompatibilityCase("profile_reader", "CuraProfileReader", ("profile_reader",), "profile reader metadata and lookup", "third_party_plugin_translation", "plugin", "third-party profile reader compatibility", False),
    "profile_writer": PluginCompatibilityCase("profile_writer", "CuraProfileWriter", ("profile_writer",), "profile writer metadata and lookup", "third_party_plugin_translation", "plugin", "third-party profile writer compatibility", False),
    "marketplace_cloud": PluginCompatibilityCase("marketplace_cloud", "Marketplace", ("extension",), "Marketplace/cloud extension registration remains additive", "marketplace_translation", "plugin", "Marketplace package and account compatibility", False),
    "post_processing": PluginCompatibilityCase("post_processing", "PostProcessingPlugin", ("extension",), "post-processing extension registration remains Python/plugin owned", "third_party_plugin_translation", "plugin", "third-party post-processing compatibility", False)
}


DEPRECATED_API_SHIMS: Dict[str, str] = {}


NATIVE_PLUGIN_API = {
    "status": "native_primary",
    "required_for_python_plugins": False,
    "legacy_python_plugins_supported": True,
    "new_surface_registration": "native_only",
    "new_surface_python_translation": "marketplace_translation",
    "legacy_python_surface_scope": ("marketplace_translation", "third_party_plugin_translation"),
    "descriptor_loader": "cura.Native._cura_native_core.plugin_api_descriptor",
    "registration_surface": "native API is primary for new plugin surfaces; Python translation remains Marketplace-only for new surfaces; existing Python register(app) remains supported for legacy plugins"
}

_deprecated_api_calls: Dict[str, int] = {}


def record_deprecated_api_call(api_name: str) -> None:
    if api_name not in DEPRECATED_API_SHIMS:
        raise KeyError(f"Deprecated Cura plugin API is not classified: {api_name}")
    _deprecated_api_calls[api_name] = _deprecated_api_calls.get(api_name, 0) + 1
    if _deprecated_api_calls[api_name] == 1:
        warnings.warn(f"Deprecated Cura plugin API used: {api_name}", DeprecationWarning, stacklevel = 2)


def deprecated_api_call_count(api_name: str) -> int:
    return _deprecated_api_calls.get(api_name, 0)


def reset_deprecated_api_tracking() -> None:
    _deprecated_api_calls.clear()
