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


PLUGIN_COMPATIBILITY_CASES: Dict[str, PluginCompatibilityCase] = {
    "file_reader": PluginCompatibilityCase("file_reader", "TrimeshReader", ("mesh_reader",), "mesh reader metadata and register(app)"),
    "file_writer": PluginCompatibilityCase("file_writer", "GCodeWriter", ("mesh_writer",), "mesh writer metadata and register(app)"),
    "tool_view_stage": PluginCompatibilityCase("tool_view_stage", "PrepareStage", ("stage",), "stage registration and QML component ownership"),
    "output_device": PluginCompatibilityCase("output_device", "USBPrinting", ("output_device",), "output-device registration remains Python/plugin owned"),
    "backend": PluginCompatibilityCase("backend", "CuraEngineBackend", ("backend",), "backend plugin registration remains Python/plugin owned"),
    "profile_reader": PluginCompatibilityCase("profile_reader", "CuraProfileReader", ("profile_reader",), "profile reader metadata and lookup"),
    "profile_writer": PluginCompatibilityCase("profile_writer", "CuraProfileWriter", ("profile_writer",), "profile writer metadata and lookup"),
    "marketplace_cloud": PluginCompatibilityCase("marketplace_cloud", "Marketplace", ("extension",), "Marketplace/cloud extension registration remains additive"),
    "post_processing": PluginCompatibilityCase("post_processing", "PostProcessingPlugin", ("extension",), "post-processing extension registration remains Python/plugin owned")
}


DEPRECATED_API_SHIMS: Dict[str, str] = {
    "cura.Native.convex_hull.project_unique_rounded_xz_python": "Fallback oracle for native helper debugging and compatibility tests"
}


NATIVE_PLUGIN_API = {
    "status": "native_primary",
    "required_for_python_plugins": False,
    "legacy_python_plugins_supported": True,
    "registration_surface": "native API is primary for new plugin surfaces; existing Python register(app) remains supported for legacy plugins"
}

_deprecated_api_calls: Dict[str, int] = {}


def record_deprecated_api_call(api_name: str) -> None:
    _deprecated_api_calls[api_name] = _deprecated_api_calls.get(api_name, 0) + 1
    if _deprecated_api_calls[api_name] == 1:
        warnings.warn(f"Deprecated Cura plugin API used: {api_name}", DeprecationWarning, stacklevel = 2)


def deprecated_api_call_count(api_name: str) -> int:
    return _deprecated_api_calls.get(api_name, 0)


def reset_deprecated_api_tracking() -> None:
    _deprecated_api_calls.clear()
