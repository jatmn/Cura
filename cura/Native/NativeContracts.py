# Copyright (c) 2026 UltiMaker
# Cura is released under the terms of the LGPLv3 or higher.

from dataclasses import dataclass
from typing import Dict, Tuple


@dataclass(frozen = True)
class NativeWrapperContract:
    helper_id: str
    phase1_metric: str
    python_wrapper: str
    python_fallback: str
    fallback_environment: str
    input_contract: str
    output_contract: str
    identity_contract: str
    thread_affinity: str
    plugin_visible_api: bool
    mutates_input: bool
    returns_new_array: bool
    supported_dtypes: Tuple[str, ...]


@dataclass(frozen = True)
class NativeComparisonCorpus:
    corpus_id: str
    python_surface: str
    native_candidate: str
    golden_test: str
    parity_inputs: Tuple[str, ...]


CONVEX_HULL_CONTRACT = NativeWrapperContract(
    helper_id = "convex_hull.project_unique_rounded_xz",
    phase1_metric = "scene.convex_hull.compute_2d",
    python_wrapper = "cura.Native.convex_hull.project_unique_rounded_xz",
    python_fallback = "cura.Native.convex_hull.project_unique_rounded_xz_python",
    fallback_environment = "CURA_CONVEX_HULL_DISABLE_NATIVE",
    input_contract = "(n, 3) transformed mesh vertices as a numpy array",
    output_contract = "(m, 2) rounded, X/Z-projected unique points as a new contiguous numpy array",
    identity_contract = "SceneNode, MeshData, ConvexHullDecorator, and Polygon identities remain Python-owned",
    thread_affinity = "pure compute helper; Qt objects, signals, and SceneNode mutation stay on the Python/Qt main thread",
    plugin_visible_api = False,
    mutates_input = False,
    returns_new_array = True,
    supported_dtypes = ("float32", "float64")
)


NATIVE_WRAPPER_CONTRACTS: Dict[str, NativeWrapperContract] = {
    CONVEX_HULL_CONTRACT.helper_id: CONVEX_HULL_CONTRACT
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
