# Cura+Plus Performance Plan

Cura+Plus is a performance-focused fork plan for de-Pythoning Cura: C++ must own startup, loading, scene, mesh, settings, preview, slicing-prep, communication, and payload work for speed and performance. Python is allowed only to support Marketplace/third-party Python plugins or translate between those plugins and native C++ APIs.

The guiding rule is simple: measure before rewriting. Phase 1 must establish repeatable startup, loading, interaction, preview, and slicing-prep baselines before later phases can claim a performance win.

## Goals

- Reduce cold and warm startup time.
- Reduce the amount of printer, profile, plugin, and network data loaded before the user can work.
- Improve expensive interaction paths such as scene updates, mesh analysis, preview data packing, and CuraEngine job preparation.
- Keep existing Python plugin APIs stable only as Marketplace/third-party plugin translation surfaces.
- Remove Python from production helper, middleman, communication, payload, data transformation, cache, UI-model, and optimization paths.
- Make completed native-core work C++ owned end to end. A Python wrapper, Python oracle, Python-built payload, or Python object bridge is not sufficient for completion unless it exists solely to translate Marketplace plugin calls into native C++.

## Phase Map

| Phase | Document | Outcome |
| --- | --- | --- |
| 0 | [Research Sources](00-research-sources.md) | Source-backed facts and risks. |
| 1 | [Measure First](01-measure-first.md) | Opt-in profiler hooks, baseline runner, startup, mesh-load, preview, slicing-prep reports, and repeat summaries. |
| 2 | [Loading Speed](02-loading-speed.md) | Partially complete; Python cache/deferral work must be redone in C++ unless it is Marketplace-plugin translation. |
| 3 | [C++ Hot Paths](03-cpp-hot-paths.md) | Incomplete under the de-Python requirement; convex-hull rounding/projection/dedup is C++ owned, but production still enters through Python wrapper/scene shell code. |
| 4 | [Native Cores](04-native-cores.md) | Incomplete under the de-Python requirement; current native cores are still driven through Python wrappers and Python payloads. |
| 5 | [Plugin Compatibility](05-plugin-compatibility.md) | Partially complete for legacy compatibility tests, incomplete for native-primary/plugin-translation architecture. |
| 6 | [UI And Uranium Shell](06-ui-and-uranium-shell.md) | Incomplete; QML/UI model behavior still relies on Python shell objects outside Marketplace-plugin translation. |
| Tracker | [Checklists](checklists.md) | Living gates for research, phases, compatibility, and regressions. |

## Current Branch Status

- Phase 0 documentation and research gates are complete.
- Phase 1 measurement infrastructure and local baseline evidence are complete for the current corpus. Local startup reports exist in `build/performance-phase1/`; the completed three-run corpus evidence is in `build/performance-phase2-lazy-tree/`.
- Phase 2 has measured deferral/cache work. Parsed-cache ownership and the UM3 discovery startup/runtime path are now native-owned through `_cura_native_core`, including local ZeroConf/manual discovery transport, cloud sync/account reconciliation, cloud machine-stack creation/update, and cloud output-device activation. `ContainerTree` runtime loading is now native-owned for active-printer-first callers through native machine mapping/cache, native metadata snapshot queries, native quality-group assembly, and native quality-changes group construction that no longer imports Python `QualityChangesGroup`.
- Phase 3 is not complete under the de-Python requirement. `_convex_hull_core` now performs rounding, X/Z projection, and duplicate removal, and the shipped Python oracle/debug switch was removed, but production still enters the helper through Python wrapper/scene shell code.
- Phase 4 is not complete under the de-Python requirement. `_cura_native_core` exists and the `cura/Native/native_core.py` wrapper has been removed, but audited production callers still pass Python dict/list/object payloads directly for several native helper surfaces; `_cura_native_core.prepare_slice_message`, `_cura_native_core.run_start_slice_job`, `_cura_native_core.handle_start_slice_job_completion`, `_cura_native_core.start_backend_slice`, the native backend scheduling helpers, the native print/material estimate handler, the native sliced-layer job orchestration helpers, the native `run_process_sliced_layers_job` helper, the native `process_sliced_layers_job_on_active_view_changed` helper, the native `build_layer_data` helper, the native `build_preview_layer_mesh_or_jumps` helper, the native `layer_polygon_*` preview helpers, the native backend init/engine-command/socket/process/bootstrap helpers, and the native G-code/slicing-finished helpers now own native slice-message payload construction, preflight validation, crash/account metadata, backend queueing, completion/send routing, backend initialization wiring, engine-command construction, engine-path bootstrap, backend process launch/log threads, socket creation/reconnect handling, end-of-slice token replacement, print/material estimate handling, preview-job kickoff/completion routing, `LayerDataBuilder.build()`, `Layer` preview mesh/jump generation, `LayerPolygon` cache/stat math, and the `ProcessSlicedLayersJob` entry path. The remaining Phase 4 gap is the wrapper-contract/Python-object payload boundary, not `CuraEngineBackend.py` runtime ownership. Execution is now ordered as native scene ownership first, then native settings resolution, then slice-payload closure, then native thread/event ownership, and finally native preview data ownership.
- Phase 5 is only compatibility-test complete. It is not complete as a native-primary architecture because `_cura_native_core.bridge_event` and wrapper handles still describe Python/Qt main-thread bridging instead of limiting Python to Marketplace plugin translation.
- Phase 6 is not complete under the de-Python requirement. `SettingVisibilityPresetsModel` still remains a Python `QObject` and only delegates ordering to C++; the UI model shell is still Python outside Marketplace-plugin translation.
- Full active-printer-first settings resolver loading is not complete under the de-Python requirement until settings resolution, container loading, and related payload/data paths are owned by C++ end to end.
- Windows Conan launcher support was tightened so benchmark and normal launches use the generated Python/Conan DLL roots instead of accidentally resolving incompatible system Python DLLs.
- [Native Requirement Findings](native-requirement-findings.md) records where earlier plan language and implementation names treated native work as optional sidecar helpers instead of C++-owned functionality.
- The stricter Python minimum policy is documented but not yet complete as an implementation requirement. The tracker keeps open gates for auditing remaining production Python, classifying compatibility-only Python, and moving measured non-plugin behavior to C++.

## Native Implementation Audit

The branch now delivers two C++ extension modules from `tools/native_core/`:

- `_convex_hull_core` in `convex_hull_core.cpp` for convex-hull hot-path preparation.
- `_cura_native_core` in `cura_native_core.cpp` for native scene/index, mesh metadata, preview summary, settings lookup, backend plugin payload, slicing vertex payload, plugin API/event bridge, wrapper-handle, and UI model ordering surfaces.

Both modules are built through `tools/native_core/CMakeLists.txt` and the existing Conan build hook in `conanfile.py`.

## Python Minimum Policy

Python usage is intentionally limited to Marketplace plugin support:

- Allowed in production: Marketplace/third-party Python plugin loading and a translation layer that adapts those plugin calls to native C++ APIs.
- Not allowed in production: Python helper code, middleman communication, payload construction, cache logic, algorithmic behavior, UI-model logic, settings resolution, scene/mesh/preview/slicing work, or Python wrappers for native code unless the wrapper exists only for Marketplace plugin translation.
- Test or benchmark Python may exist only outside the shipped production path and must not be used to claim implementation completion.
- A completed item must be native-owned end to end. If Python prepares inputs, transforms data, builds payloads, owns object identity, bridges internal events, or handles fallback behavior, the item remains incomplete or must be redone.

This policy is a target state. Documentation alignment alone does not make the requirement complete; completion requires source-level audit evidence, migration tasks, tests, and measurements in the tracker.

## Completion Audit

The tracker uses strict completion semantics:

- A checked item means the named work itself is complete and has evidence in source, tests, generated reports, or linked documentation.
- An unchecked item means the named work is not complete, even if supporting infrastructure exists.
- Future or unimplemented work is not marked complete. If a narrower implementation landed, it is tracked as its own completed item.

## Non-Goals

- Do not mark Uranium/UI work complete until non-plugin Python shell behavior has been removed or replaced by C++.
- Do not force existing Python plugins to rewrite.
- Do not keep Python UI/data glue as a completed implementation unless it is solely translating Marketplace plugin behavior.
- Do not accept C++ rewrites without golden comparison tests against current Python behavior.

## Performance Rule

Each implementation phase must record:

- Baseline measurement before the change.
- New measurement after the change.
- Dataset, hardware, OS, branch, and command used.
- Compatibility tests run.
- Known regressions or measurement noise.

Unknown performance claims remain tracked until Phase 1 data proves them.
