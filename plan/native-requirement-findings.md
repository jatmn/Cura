# Native Requirement Findings

This audit records places where the previous plan or implementation did not meet the requirement that Cura+Plus be powered by C++ with Python limited to Marketplace/third-party plugin support and translation.

## Findings

- The top-level plan framed C++ as conditional hot-path optimization instead of the owning runtime architecture.
- The convex-hull work was implemented and documented as a Python wrapper with an optional native helper, then overclaimed as a completed C++ port milestone.
- The native data-core work exposed narrow helper functions while the checklist described broader full native cores.
- The plugin API plan described the C++ API as optional/additive while Python `register(app)` remained authoritative.
- The UI/Uranium work ported one measured ordering operation while keeping most UI model behavior in Python.
- The plan allowed Python to read as a broad ongoing runtime instead of a minimum compatibility layer for Marketplace/plugins, QML glue, parity tests, and tooling.
- The revised requirement is stricter: Python should not be helper code, middleman communication, payload construction, QML glue, or production wrapper code unless it solely translates Marketplace plugin behavior.
- Implementation files and directories used phase labels that described chronology rather than responsibility.
- The Python native wrappers contained full fallback implementations for core operations, so Python silently became active when the native module was missing.
- The native CuraEngine object vertex payload helper was initially treated as production-ready while emitting `float64` arrays, which did not match CuraEngine's three-float vertex byte contract.
- Current native helpers still consume Python dict/list/object payloads through Python extension-module calls. This is not C++ ownership end to end.
- `plugins/CuraEngineBackend/CuraEngineBackend.py` no longer owns engine path/bootstrap behavior in Python: `_cura_native_core.backend_bootstrap_engine_location` now resolves the CuraEngine executable path and default backend preference, completing the runtime move after `_cura_native_core.run_start_slice_job`, `_cura_native_core.handle_start_slice_job_completion`, `_cura_native_core.start_backend_slice`, the native backend scheduling helpers, the native print/material estimate handler, the native sliced-layer job orchestration helpers, the native `build_layer_data` helper, the native `build_preview_layer_mesh_or_jumps` helper, the native `layer_polygon_*` preview helpers, the native `run_process_sliced_layers_job` helper, the native `process_sliced_layers_job_on_active_view_changed` helper, the native backend init/engine-command/socket/process helpers, and the native G-code/slicing-finished helpers took over the rest of the `StartSliceJob.py`/`CuraEngineBackend.py` production slicing path.
- `plugins/UM3NetworkPrinting/src/Network/LocalClusterOutputDeviceManager.py` no longer owns discovered-device bookkeeping, manual-address persistence, or manual-device confirmation flow in Python: `_cura_native_core` now owns the local manager's discovered-printer updates/removals, printer-type mapping, and manual-address storage path, leaving the remaining UM3 noncompliance in the bundled plugin shell and removed-printer confirmation UI.
- `plugins/UM3NetworkPrinting/src/Network/ZeroConfClient.py` no longer owns the ZeroConf browser lifecycle, service-change queue thread, or added/removed service resolution in Python: `_cura_native_core` now owns the local discovery transport path, leaving the remaining UM3 noncompliance in the bundled plugin shell and removed-printer confirmation UI.
- `plugins/UM3NetworkPrinting/src/Cloud/CloudOutputDeviceManager.py` no longer owns the remote-cluster sync-finished decision tree, online/offline reconciliation, account-removal handling, machine-stack creation/update, output-device metadata assignment, or output-device activation in Python: `_cura_native_core` now owns the cloud sync/account-reconciliation path, machine creation/update, and output-device connection path, leaving the remaining noncompliance in the removed-printer confirmation UI flow.
- `cura/Native/convex_hull.py` previously performed Python/numpy rounding and exposed a shipped Python oracle/debug path; that surface has been removed, and rounding/projection/deduplication now live in `_convex_hull_core`.
- Scene/index ownership used to rely on Python object identity and Python-built traversal payloads even when `_cura_native_core` helpers existed; `_cura_native_core` now owns stable scene-node/mesh handles, native build-plate indexes, cached mesh metadata, and the `ObjectsModel` scene traversal input through a native scene registry.
- `cura/Machines/Models/SettingVisibilityPresetsModel.py` remains a Python `QObject` and uses Python as the production middleman for C++ sorting.

## Completed Implementation Corrections

- Renamed native implementation paths to responsibility-based names: `tools/native_core`, `convex_hull_core.cpp`, and `cura_native_core.cpp`.
- Renamed extension modules to `_convex_hull_core` and `_cura_native_core`.
- Removed the `cura.Native.native_core` wrapper module; production code now imports the compiled native modules directly.
- Renamed phase-labeled tests to domain names.
- Updated the Conan build hook to build `tools/native_core` into `build/native-core`.
- Removed native wrapper fallback logic instead of retaining a production Python middleman for `_cura_native_core`.
- Removed `cura.Native.convex_hull`, removed the shipped Python oracle/debug switch, and moved rounding/projection/deduplication into the C++ helper. Benchmarks keep any comparison reference local to the benchmark script.
- Moved `ObjectsModel` node fact collection, filtering, duplicate-name indexing/renaming, ordering, extruder normalization, and per-object summary construction into `_cura_native_core.build_objects_model_entries_from_nodes`; the remaining Python `ObjectsModel` shell is still a migration candidate until the Qt/QML model itself is native-owned.
- Corrected the CuraEngine object vertex payload helper to emit `float32` arrays and re-enabled it in `plugins/CuraEngineBackend/StartSliceJob.py`.
- Moved UM3 cloud machine-stack creation/update, output-device metadata assignment, and active-machine/output-device connection flow from `CloudOutputDeviceManager.py` into `_cura_native_core`.

## Completed Documentation Corrections

- Added an explicit Python minimum policy to the top-level plan: production C++ is required end to end; Python remains only for Marketplace/third-party plugin support and translation.
- Tightened plugin and UI plan language so Python support is documented as Marketplace translation, not as production helper, payload, QML glue, or wrapper behavior.
- Audited completed checklist items and reopened items whose evidence still depends on Python wrappers, Python payloads, Python object identity, Python/QML bridge behavior, or Python helper/cache code.

## Remaining Scope

- Legacy Python plugin compatibility remains intentionally supported.
- Python QObjects and QML-facing wrappers are no longer considered acceptable completed work unless they exist solely for Marketplace plugin translation.
- Existing phase documents still describe the chronological plan. They should not be read as implementation module naming guidance.
- Future production Python additions need an explicit Marketplace plugin translation justification.
- The stricter Python minimum policy is not yet complete as an implementation requirement. It needs a production Python inventory, source-level classifications, migration tasks for all non-plugin Python helper/middleman/payload work, fallback-prevention tests, and fresh measurements after each migration.
