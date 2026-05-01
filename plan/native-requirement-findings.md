# Native Requirement Findings

This audit records places where the previous plan or implementation did not meet the requirement that Cura+Plus be powered by C++ with Python helpers and compatibility wrappers.

## Findings

- The top-level plan framed C++ as conditional hot-path optimization instead of the owning runtime architecture.
- The convex-hull work was implemented and documented as a Python wrapper with an optional native helper, then overclaimed as a completed C++ port milestone.
- The native data-core work exposed narrow helper functions while the checklist described broader full native cores.
- The plugin API plan described the C++ API as optional/additive while Python `register(app)` remained authoritative.
- The UI/Uranium work ported one measured ordering operation while keeping most UI model behavior in Python.
- Implementation files and directories used phase labels that described chronology rather than responsibility.
- The Python native wrappers contained full fallback implementations for core operations, so Python silently became active when the native module was missing.
- The native CuraEngine object vertex payload helper was treated as production-ready because parity tests passed, but a real slicing run crashed `CuraEngine.exe` at the engine boundary.

## Completed Corrections

- Renamed native implementation paths to responsibility-based names: `tools/native_core`, `convex_hull_core.cpp`, and `cura_native_core.cpp`.
- Renamed extension modules to `_convex_hull_core` and `_cura_native_core`.
- Renamed canonical Python imports to `cura.Native.native_core`.
- Renamed phase-labeled tests to domain names.
- Updated the Conan build hook to build `tools/native_core` into `build/native-core`.
- Tightened `cura.Native.native_core` so production wrapper calls require the C++ extension instead of running Python fallback core logic.
- Tightened `cura.Native.convex_hull.project_unique_rounded_xz` so a missing native extension fails loudly. The Python implementation remains only as an explicit oracle/helper for parity checks and benchmarks.
- Quarantined the CuraEngine object vertex payload handoff by restoring the original NumPy path in `plugins/CuraEngineBackend/StartSliceJob.py`. The C++ helper remains available for parity testing and future engine-integration work, but it is no longer claimed as production-enabled.

## Remaining Scope

- Legacy Python plugin compatibility remains intentionally supported.
- Native CuraEngine object vertex payload production enablement remains open until an engine-level reproducer covers the Arcus/protobuf/CuraEngine ownership boundary.
- Python QObjects and QML-facing wrappers remain compatibility glue. Additional UI/Uranium migration should be tracked as future native-core work unless and until the behavior itself is moved to C++.
- Existing phase documents still describe the chronological plan. They should not be read as implementation module naming guidance.
