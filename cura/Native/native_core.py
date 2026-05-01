# Copyright (c) 2026 UltiMaker
# Cura is released under the terms of the LGPLv3 or higher.

from typing import Any, Dict, List, Sequence

import numpy

try:
    from cura.Native import _cura_native_core
except ImportError:
    _cura_native_core = None


def native_core_available() -> bool:
    return _cura_native_core is not None


def _require_native_core() -> Any:
    if _cura_native_core is None:
        raise RuntimeError("Cura native core extension is required for this operation")
    return _cura_native_core


def mesh_metadata(vertices: numpy.ndarray) -> Dict[str, Any]:
    return _require_native_core().mesh_metadata(vertices)


def build_scene_graph(entries: Sequence[Dict[str, Any]]) -> Dict[str, Any]:
    return _require_native_core().build_scene_graph(entries)


def filter_build_plate(entries: Sequence[Dict[str, Any]], plate: int) -> List[Any]:
    return _require_native_core().filter_build_plate(entries, plate)


def summarize_preview_layers(layers: Sequence[Dict[str, Any]]) -> Dict[str, int]:
    return _require_native_core().summarize_preview_layers(layers)


def resolve_setting(stacks: Sequence[Dict[str, Any]], key: str, property_name: str) -> Any:
    return _require_native_core().resolve_setting(stacks, key, property_name)


def build_backend_plugin_payload(plugin_entries: Sequence[Dict[str, Any]]) -> List[Dict[str, Any]]:
    return _require_native_core().build_backend_plugin_payload(plugin_entries)


def build_slicing_vertices(vertices: numpy.ndarray, rot_scale: numpy.ndarray, translate: numpy.ndarray, indices: Any = None) -> numpy.ndarray:
    return _require_native_core().build_slicing_vertices(vertices, rot_scale, translate, indices)


def parsed_cache_key(source_path: str, resource_type: str, setting_version: Any = None, profile_id: Any = None) -> str:
    return _require_native_core().parsed_cache_key(source_path, resource_type, setting_version, profile_id)


def parsed_cache_validate_payload(payload: Dict[str, Any], source_path: str, source_mtime_ns: int, schema_version: int,
                                  resource_type: str, setting_version: Any = None, profile_id: Any = None) -> Any:
    return _require_native_core().parsed_cache_validate_payload(payload, source_path, source_mtime_ns, schema_version,
                                                               resource_type, setting_version, profile_id)


def parsed_cache_build_payload(data: Dict[str, Any], source_path: str, source_mtime_ns: int, schema_version: int,
                               resource_type: str, setting_version: Any = None, profile_id: Any = None) -> Dict[str, Any]:
    return _require_native_core().parsed_cache_build_payload(data, source_path, source_mtime_ns, schema_version,
                                                            resource_type, setting_version, profile_id)


def sort_visibility_presets(items: Sequence[Any]) -> List[Any]:
    entries = [
        {"index": index, "weight": int(item.weight), "preset_id": item.presetId}
        for index, item in enumerate(items)
    ]
    order = _require_native_core().sort_visibility_presets(entries)
    return [items[index] for index in order]


def plugin_api_descriptor() -> Dict[str, Any]:
    return _require_native_core().plugin_api_descriptor()


def bridge_event(event_name: str, payload: Any = None) -> Dict[str, Any]:
    return _require_native_core().bridge_event(event_name, payload)


def wrap_native_handle(kind: str, identifier: Any) -> Dict[str, Any]:
    return _require_native_core().wrap_native_handle(kind, identifier)
