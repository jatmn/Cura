# Copyright (c) 2026 UltiMaker
# Cura is released under the terms of the LGPLv3 or higher.

from typing import Any, Dict, Iterable, List, Sequence

import numpy

try:
    from cura.Native import _phase4_core
except ImportError:
    _phase4_core = None


def native_core_available() -> bool:
    return _phase4_core is not None


def mesh_metadata(vertices: numpy.ndarray) -> Dict[str, Any]:
    if native_core_available():
        return _phase4_core.mesh_metadata(vertices)
    array = numpy.asarray(vertices, dtype = numpy.float64)
    if array.ndim != 2 or array.shape[1] < 3:
        raise ValueError("vertices must be a two-dimensional array with at least three columns")
    if len(array) == 0:
        bounds_min = bounds_max = [0.0, 0.0, 0.0]
    else:
        bounds_min = array[:, :3].min(axis = 0).tolist()
        bounds_max = array[:, :3].max(axis = 0).tolist()
    return {"vertex_count": len(array), "bounds_min": bounds_min, "bounds_max": bounds_max}


def build_scene_graph(entries: Sequence[Dict[str, Any]]) -> Dict[str, Any]:
    if native_core_available():
        return _phase4_core.build_scene_graph(entries)
    children: Dict[Any, List[Any]] = {}
    roots = []
    build_plates: Dict[Any, List[Any]] = {}
    for entry in entries:
        node_id = entry["id"]
        parent = entry.get("parent")
        if parent is None:
            roots.append(node_id)
        else:
            children.setdefault(parent, []).append(node_id)
        if "build_plate" in entry:
            build_plates.setdefault(entry["build_plate"], []).append(node_id)
    return {"node_count": len(entries), "root_ids": roots, "children": children, "build_plates": build_plates}


def filter_build_plate(entries: Sequence[Dict[str, Any]], plate: int) -> List[Any]:
    if native_core_available():
        return _phase4_core.filter_build_plate(entries, plate)
    return [entry["id"] for entry in entries if entry.get("build_plate") == plate and entry.get("visible", True)]


def summarize_preview_layers(layers: Sequence[Dict[str, Any]]) -> Dict[str, int]:
    if native_core_available():
        return _phase4_core.summarize_preview_layers(layers)
    return {"layer_count": len(layers), "segment_count": sum(len(layer.get("segments", ())) for layer in layers)}


def resolve_setting(stacks: Sequence[Dict[str, Any]], key: str, property_name: str) -> Any:
    if native_core_available():
        return _phase4_core.resolve_setting(stacks, key, property_name)
    for stack_type in ("user", "quality_changes", "intent", "quality", "material", "variant", "definition_changes", "definition"):
        for stack in stacks:
            if stack.get("type") != stack_type:
                continue
            value = stack.get("settings", {}).get(key, {}).get(property_name)
            if value is not None:
                return value
    return None


def build_backend_plugin_payload(plugin_entries: Sequence[Dict[str, Any]]) -> List[Dict[str, Any]]:
    if native_core_available():
        return _phase4_core.build_backend_plugin_payload(plugin_entries)
    payload = []
    for plugin in sorted(plugin_entries, key = lambda entry: entry["id"]):
        if not plugin["use"]:
            continue
        for slot in plugin["slots"]:
            payload.append({
                "id": slot,
                "address": plugin["address"],
                "port": plugin["port"],
                "plugin_name": plugin["plugin_name"],
                "plugin_version": plugin["plugin_version"],
            })
    return payload


def build_slicing_vertices(vertices: numpy.ndarray, rot_scale: numpy.ndarray, translate: numpy.ndarray, indices: Any = None) -> numpy.ndarray:
    if native_core_available():
        return _phase4_core.build_slicing_vertices(vertices, rot_scale, translate, indices)
    transformed = numpy.asarray(vertices, dtype = numpy.float64).dot(numpy.asarray(rot_scale, dtype = numpy.float64))
    transformed += numpy.asarray(translate, dtype = numpy.float64)
    transformed[:, [1, 2]] = transformed[:, [2, 1]]
    transformed[:, 1] *= -1
    if indices is not None:
        return numpy.take(transformed, numpy.asarray(indices).flatten(), axis = 0)
    return numpy.array(transformed)


def sort_visibility_presets(items: Sequence[Any]) -> List[Any]:
    entries = [
        {"index": index, "weight": int(item.weight), "preset_id": item.presetId}
        for index, item in enumerate(items)
    ]
    if native_core_available():
        order = _phase4_core.sort_visibility_presets(entries)
    else:
        order = [entry["index"] for entry in sorted(entries, key = lambda entry: (entry["weight"], entry["preset_id"]))]
    return [items[index] for index in order]


def plugin_api_descriptor() -> Dict[str, Any]:
    if native_core_available():
        return _phase4_core.plugin_api_descriptor()
    return {
        "abi": "cura.native.plugin.v1",
        "python_plugins_required": False,
        "legacy_python_plugins_supported": True,
        "registration": "side_by_side",
    }


def bridge_event(event_name: str, payload: Any = None) -> Dict[str, Any]:
    if native_core_available():
        return _phase4_core.bridge_event(event_name, payload)
    return {"event": event_name, "thread_affinity": "python_qt_main_thread", "payload": payload, "handled": True}


def wrap_native_handle(kind: str, identifier: Any) -> Dict[str, Any]:
    if native_core_available():
        return _phase4_core.wrap_native_handle(kind, identifier)
    return {"kind": kind, "id": identifier, "owner": "native_core"}
