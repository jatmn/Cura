# Copyright (c) 2026 UltiMaker
# Cura is released under the terms of the LGPLv3 or higher.

from dataclasses import dataclass
from typing import Dict, Tuple


@dataclass(frozen = True)
class PythonSurface:
    path: str
    classification: str
    owner: str
    python_work: Tuple[str, ...]
    native_task: str
    completion_gate: str


PRODUCTION_PYTHON_SURFACES: Dict[str, PythonSurface] = {
    "container_tree": PythonSurface(
        path = "cura/Machines/ContainerTree.py",
        classification = "migration_candidate",
        owner = "loading",
        python_work = ("compatibility signal wiring", "QualityChangesGroup QObject bridge"),
        native_task = "native.container_tree",
        completion_gate = "C++ owns active-printer-first lookup, lazy machine caching, native metadata snapshot queries, machine/variant/material/quality tree loading for runtime callers, membership/startup behavior, material-change traversal without Python tree walks, and quality-changes group construction without importing Python QualityChangesGroup; the remaining Python work is compatibility signal wiring only"
    ),
    "um3_network_discovery": PythonSurface(
        path = "plugins/UM3NetworkPrinting/src/UM3OutputDevicePlugin.py",
        classification = "migration_candidate",
        owner = "output_device",
        python_work = ("plugin compatibility shell",),
        native_task = "native.network_discovery",
        completion_gate = "C++ owns deferred startup, restart/idempotence, ZeroConf browser lifecycle, manual/local discovery transport, public local/cloud manager lifecycle/orchestration, local discovered-device/manual-address bookkeeping, cloud sync/account reconciliation, cloud machine-stack creation/update, cloud output-device activation, removed-printer confirmation/removal handling, and bundled UM3 plugin manager fan-out; the remaining migration work is removing the plugin compatibility shell from Python"
    ),
    "convex_hull_scene_entry": PythonSurface(
        path = "cura/Scene/ConvexHullDecorator.py",
        classification = "migration_candidate",
        owner = "scene",
        python_work = ("QObject decorator shell", "cache invalidation"),
        native_task = "native.convex_hull_scene_entry",
        completion_gate = "C++ owns production convex-hull scene entry, group traversal, mesh extraction, hull computation, offset, adhesion margin, and head/fans Minkowski; the remaining migration work is removing the Python decorator/runtime shell outside Marketplace translation"
    ),
    "start_slice_job": PythonSurface(
        path = "plugins/CuraEngineBackend/StartSliceJob.py",
        classification = "migration_candidate",
        owner = "slicing",
        python_work = ("Job shell", "performance timing"),
        native_task = "native.start_slice_job_entry",
        completion_gate = "C++ owns CuraEngine job preflight, payload construction, and crash/account metadata assignment; the remaining migration work is removing the Python Job entry shell outside Marketplace translation"
    ),
    "curaengine_backend": PythonSurface(
        path = "plugins/CuraEngineBackend/CuraEngineBackend.py",
        classification = "migration_candidate",
        owner = "slicing",
        python_work = ("QObject backend shell", "snapshot/error UI hooks"),
        native_task = "native.curaengine_backend_shell",
        completion_gate = "C++ owns backend engine-path bootstrap, initialization signal wiring, engine command construction, backend process launch/log threads, slice scheduling, slice-job completion handling, engine send pipeline, socket/protocol bootstrap, reconnect handling, gcode/UUID bookkeeping, slicing-finished post-processing, backend lifecycle control, backend plugin lifecycle, timer control, and stack rewiring end to end; the remaining migration work is removing the Python QObject/runtime shell outside Marketplace translation"
    ),
    "process_sliced_layers_job": PythonSurface(
        path = "plugins/CuraEngineBackend/ProcessSlicedLayersJob.py",
        classification = "migration_candidate",
        owner = "preview",
        python_work = ("Job shell", "progress message shell"),
        native_task = "native.process_sliced_layers_job_entry",
        completion_gate = "C++ owns optimized-layer decoding, preview job execution, and SimulationView progress/update handling for the ProcessSlicedLayersJob entry point; the remaining migration work is removing the Python Job/progress shell outside Marketplace translation"
    ),
    "preview_layer_data_builder": PythonSurface(
        path = "cura/LayerDataBuilder.py",
        classification = "migration_candidate",
        owner = "preview",
        python_work = ("MeshBuilder shell", "layer registry shell"),
        native_task = "native.preview_layer_data_builder_entry",
        completion_gate = "C++ owns LayerDataBuilder.build(), preview layer-data packing, element counts, and render-data attribute output; the remaining migration work is removing the Python builder/runtime shell outside Marketplace translation"
    ),
    "preview_layer_mesh": PythonSurface(
        path = "cura/Layer.py",
        classification = "migration_candidate",
        owner = "preview",
        python_work = ("Layer data shell", "property storage"),
        native_task = "native.preview_layer_mesh_entry",
        completion_gate = "C++ owns per-layer preview mesh and jump-mesh construction plus runtime line-mesh counting without Python Layer builders; the remaining migration work is removing the Python Layer runtime shell outside Marketplace translation"
    ),
    "preview_layer_polygon": PythonSurface(
        path = "cura/LayerPolygon.py",
        classification = "migration_candidate",
        owner = "preview",
        python_work = ("polygon state shell", "theme color-map access"),
        native_task = "native.preview_layer_polygon_entry",
        completion_gate = "C++ owns polygon cache preparation, preview mesh expansion, jump filtering, normals, and line statistics without Python LayerPolygon helpers; the remaining migration work is removing the Python LayerPolygon runtime shell outside Marketplace translation"
    ),
    "setting_visibility_model": PythonSurface(
        path = "cura/Machines/Models/SettingVisibilityPresetsModel.py",
        classification = "migration_candidate",
        owner = "ui",
        python_work = ("QObject model shell",),
        native_task = "native.setting_visibility_model",
        completion_gate = "C++/Qt model owns model initialization, preset storage, population, ordering, preference synchronization, and active preset state with only the QObject/QML shell left in Python"
    ),
    "objects_model": PythonSurface(
        path = "cura/UI/ObjectsModel.py",
        classification = "migration_candidate",
        owner = "ui",
        python_work = ("ListModel/QML shell", "SceneNode role exposure"),
        native_task = "native.objects_model",
        completion_gate = "C++ owns ObjectsModel role registration, update scheduling, scene iteration, selection/preference lookup, indexing, ordering, summaries, and node extraction; the remaining blocker is replacing the Python ListModel/SceneNode role shell with a native Qt model outside Marketplace translation"
    ),
    "marketplace": PythonSurface(
        path = "plugins/Marketplace/Marketplace.py",
        classification = "marketplace_translation",
        owner = "marketplace",
        python_work = ("Marketplace package UI", "update check translation"),
        native_task = "",
        completion_gate = "Allowed Python surface remains scoped to Marketplace plugin support"
    ),
    "marketplace_cloud": PythonSurface(
        path = "plugins/Marketplace/CloudSync/CloudPackageChecker.py",
        classification = "marketplace_translation",
        owner = "marketplace",
        python_work = ("Marketplace account package sync", "cloud package translation"),
        native_task = "",
        completion_gate = "Allowed Python surface remains scoped to Marketplace plugin support"
    ),
}


COMPLETED_NATIVE_SURFACES: Dict[str, Tuple[str, ...]] = {
    "convex_hull_helper": (
        "tools/native_core/convex_hull_core.cpp",
        "tests/TestConvexHullNativeCore.py",
        "cura/Scene/ConvexHullDecorator.py",
    ),
    "convex_hull_scene_entry": (
        "tools/native_core/cura_native_core.cpp",
        "cura/Scene/ConvexHullDecorator.py",
        "tests/TestConvexHullDecorator.py",
    ),
    "parsed_cache_metadata": (
        "tools/native_core/cura_native_core.cpp",
        "tests/TestParsedDataCache.py",
    ),
    "objects_model_entries": (
        "tools/native_core/cura_native_core.cpp",
        "cura/UI/ObjectsModel.py",
        "tests/TestObjectsModel.py",
    ),
    "setting_visibility_model_core": (
        "tools/native_core/cura_native_core.cpp",
        "cura/Machines/Models/SettingVisibilityPresetsModel.py",
        "cura/Settings/SettingVisibilityPreset.py",
        "tests/TestNativeUIModel.py",
    ),
}
