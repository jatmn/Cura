# Copyright (c) 2026 UltiMaker
# Cura is released under the terms of the LGPLv3 or higher.

from dataclasses import dataclass
from typing import Dict, Tuple


@dataclass(frozen = True)
class NativeOwnershipContract:
    contract_id: str
    phase1_metric: str
    native_entry: str
    input_contract: str
    output_contract: str
    ownership_contract: str
    thread_contract: str
    plugin_translation_only: bool
    mutates_input: bool
    returns_new_buffer: bool
    supported_dtypes: Tuple[str, ...]


@dataclass(frozen = True)
class NativeComparisonCorpus:
    corpus_id: str
    python_surface: str
    native_candidate: str
    golden_test: str
    parity_inputs: Tuple[str, ...]


CONVEX_HULL_CONTRACT = NativeOwnershipContract(
    contract_id = "convex_hull.project_unique_rounded_xz",
    phase1_metric = "scene.convex_hull.compute_2d",
    native_entry = "cura.Native._convex_hull_core.project_unique_rounded_xz",
    input_contract = "(n, 3) transformed mesh vertices as a numpy array",
    output_contract = "(m, 2) rounded, X/Z-projected unique points as a new contiguous numpy array",
    ownership_contract = "This compute entry does not define SceneNode or MeshData identity. Scene and mesh lifetime must move to native-owned handles outside Marketplace translation; this helper only consumes raw vertex buffers.",
    thread_contract = "Compute-only native entry. It may run away from the UI thread, but callers that touch Qt objects, scene mutation, or signal delivery must satisfy native-owned thread-affinity rules before and after invocation.",
    plugin_translation_only = False,
    mutates_input = False,
    returns_new_buffer = True,
    supported_dtypes = ("float32", "float64")
)

SCENE_REGISTRY_CONTRACT = NativeOwnershipContract(
    contract_id = "scene.registry.handles",
    phase1_metric = "scene.objects_model.update",
    native_entry = "cura.Native._cura_native_core.build_scene_graph / scene_node_handle / scene_mesh_handle",
    input_contract = "production Scene plus live SceneNode and MeshData objects",
    output_contract = "stable native node handles, stable native mesh handles, native build-plate indexes, and cached mesh metadata",
    ownership_contract = "C++ owns stable scene and mesh identity through native handle registries. Python SceneNode and MeshData objects remain compatibility shells, not the production identity source.",
    thread_contract = "Registry sync executes on the caller thread; any Qt scene mutation or signal delivery around the sync must still obey native-owned thread-affinity rules.",
    plugin_translation_only = False,
    mutates_input = False,
    returns_new_buffer = False,
    supported_dtypes = ()
)


NATIVE_OWNERSHIP_CONTRACTS: Dict[str, NativeOwnershipContract] = {
    CONVEX_HULL_CONTRACT.contract_id: CONVEX_HULL_CONTRACT,
    SCENE_REGISTRY_CONTRACT.contract_id: SCENE_REGISTRY_CONTRACT,
}

SETTINGS_RESOLVER_CORPUS = NativeComparisonCorpus(
    corpus_id = "settings.resolver.property_lookup",
    python_surface = "GlobalStack/ExtruderStack/PerObjectContainerStack getProperty and CuraFormulaFunctions helpers",
    native_candidate = "native settings resolver core",
    golden_test = "tests/Settings/TestGlobalStack.py tests/Settings/TestExtruderStack.py tests/Settings/TestSettingOverrideDecorator.py",
    parity_inputs = ("global stack", "extruder stack", "per-object overrides", "formula functions")
)

SLICE_PAYLOAD_CORPUS = NativeComparisonCorpus(
    corpus_id = "curaengine.slice_payload",
    python_surface = "plugins.CuraEngineBackend.StartSliceJob message construction",
    native_candidate = "native slice payload core",
    golden_test = "tests/TestNativeBoundaryContracts.py::test_slice_payload_golden_contract_covers_start_slice_job_payload",
    parity_inputs = ("engine plugins", "object ids", "extruder settings", "global settings", "per-object settings")
)
