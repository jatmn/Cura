# Phase 4: Native Cores

Phase 4 moves heavier internal data storage to C++ after smaller helper work proves the boundaries. Python remains the plugin and scripting surface, but completed native-core operations are owned by C++.

## Native Data Core Targets

- Scene graph data core for node hierarchy, transforms, visibility flags, and build-plate assignment.
- Mesh metadata and geometry storage.
- Build-plate object lists and filtered scene indexes.
- Preview data model for sliced layers and render attributes.
- Settings/profile resolver.
- CuraEngine slicing job builder.

## Python Wrapper Contract

Python wrappers must preserve:

- Existing method names used by Cura and plugins.
- Stable Python object identity where code uses `id()`, object equality, or stored references.
- Signal and event behavior expected by Qt/QML and Uranium.
- Numpy buffer access for mesh and preview arrays.
- Existing plugin-visible object types unless a compatibility shim is active.

Current implementation evidence:

- `cura/Native/NativeContracts.py` records the delivered native wrapper contract for `cura.Native.convex_hull.project_unique_rounded_xz`.
- `tests/TestNativeBoundaryContracts.py` verifies wrapper and oracle names, the `CURA_CONVEX_HULL_DISABLE_NATIVE` debug switch, accepted dtypes, output ownership, and the fact that the helper is not a plugin-visible API.
- Scene and mesh identity are covered with a `SceneNode`, `MeshData`, and `ConvexHullDecorator` lifetime test. The test asserts that the helper does not replace mesh data, decorator ownership, or input vertex arrays.
- Qt affinity is enforced as a contract boundary: native helpers are pure compute, while Qt objects, signals, and scene mutation remain on the Python/Qt main thread.
- `tools/native_core/cura_native_core.cpp` implements the native scene/index, mesh metadata, build-plate filter, preview summary, settings resolver, backend-plugin payload core, and a slicing vertex helper with parity coverage.
- `cura/Native/native_core.py` is the thin Python wrapper for `_cura_native_core`; production calls require the native extension.

## Native Settings Resolver

The native resolver is high risk and is handled with fixed-order native lookup plus golden corpus coverage.

Required behavior:

- Fixed stack order: `user`, `quality_changes`, `intent`, `quality`, `material`, `variant`, `definition_changes`, `definition`.
- `GlobalStack` behavior for unknown definitions, `resolve`, recursion guards, `limit_to_extruder`, and normal fallback.
- `ExtruderStack` behavior for non-`settable_per_extruder` delegation and targeted extruder lookup.
- Cura formula operators such as `extruderValue`, `extruderValues`, `resolveOrValue`, and `valueFromContainer`.
- Per-object settings and CuraEngine fallback rules.
- Version-upgrade and metadata validation behavior.

Required tests:

- Golden comparison against Python `getProperty()` for representative global/extruder/per-object stacks.
- Full corpus metadata comparison against current Cura registry metadata.
- Formula-focused cases for cross-extruder and container-index operators.
- Mismatch reports that include machine, extruder, variant, material, quality, intent, user changes, key, property, and context.

Current corpus evidence:

- `cura/Native/NativeContracts.py` defines `SETTINGS_RESOLVER_CORPUS` with the Python surfaces that any native settings resolver must compare against: `GlobalStack`, `ExtruderStack`, `PerObjectContainerStack`, and `CuraFormulaFunctions`.
- `tests/TestNativeBoundaryContracts.py` locks the corpus id, Python surfaces, parity inputs, and existing settings test files for default-enabled native resolver coverage.

## Native Slicing Job Builder

The native slicing job builder replaces measured parts of `StartSliceJob` after settings and scene data contracts are stable.

Required behavior:

- Match Python validation outcomes.
- Match object grouping for all-at-once and one-at-a-time printing.
- Match mesh vertex transforms, indexed vertex flattening, UVs, textures, per-object settings, backend plugin metadata, and Arcus/protobuf field values.
- Preserve snapshot and backend lifecycle ownership in Python unless separately redesigned.

Current golden-scope evidence:

- `cura/Native/NativeContracts.py` defines `SLICE_PAYLOAD_CORPUS` for the `plugins.CuraEngineBackend.StartSliceJob` payload surface.
- `tests/TestNativeBoundaryContracts.py` locks the required golden payload inputs: engine plugins, object ids, extruder settings, global settings, and per-object settings.
- `tests/TestNativeBoundaryContracts.py::test_start_slice_job_backend_plugin_payload_matches_golden` runs `StartSliceJob._runMeasured()` against a fake Arcus message and verifies backend plugin id, address, port, name, version, and object id payload fields.
- `_cura_native_core.build_slicing_vertices` remains tested against the previous Python transform/flatten behavior, but it is not production-enabled. A real slicing run crashed `CuraEngine.exe` with abnormal exit code `3221226505`, so `plugins/CuraEngineBackend/StartSliceJob.py` keeps the original NumPy vertex payload path at the Arcus/CuraEngine handoff until a dedicated engine-integration reproducer proves the native handoff safe.
- Phase 1 instrumentation remains active in `plugins/CuraEngineBackend/StartSliceJob.py` through the `slicing_prep.start_slice_job.run` metric, and Phase 2 reports include slicing-prep runs for the current corpus.

## Acceptance Criteria

- Each native core has a Python compatibility wrapper.
- Golden tests prove behavior against current Python output.
- Plugin compatibility tests pass before wrappers become default.
- Performance wins are measured against Phase 1 baselines and Phase 2 loading baselines.

Phase 4 completion evidence:

- Focused command: `python scripts\run_pytest_from_conan.py tests\TestCuraNativeCoreImplementation.py tests\TestNativePluginAPI.py tests\TestNativeUIModel.py tests\TestNativeBoundaryContracts.py tests\TestPhase6UICompatibility.py tests\Settings\TestSettingVisibilityPresets.py -q`
- Result: `29 passed`.

## Implementation Status

Phase 4 is implementation-complete for the currently measured native-core surfaces except for production enablement of the CuraEngine object vertex payload handoff. Python objects remain compatibility wrappers, while `_cura_native_core` owns the enabled native data-core operations and is required through `cura/Native/native_core.py`.
