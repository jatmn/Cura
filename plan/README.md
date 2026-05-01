# Cura+Plus Performance Plan

Cura+Plus is a performance-focused fork plan for making Cura start faster, load data more selectively, and make C++ the owning runtime for measured application work while preserving the Python plugin ecosystem only where compatibility requires it.

The guiding rule is simple: measure before rewriting. Phase 1 must establish repeatable startup, loading, interaction, preview, and slicing-prep baselines before later phases can claim a performance win.

## Goals

- Reduce cold and warm startup time.
- Reduce the amount of printer, profile, plugin, and network data loaded before the user can work.
- Improve expensive interaction paths such as scene updates, mesh analysis, preview data packing, and CuraEngine job preparation.
- Keep existing Python plugin APIs stable for legacy and Marketplace plugin compatibility unless a compatibility layer and tests are already in place.
- Treat Python as a compatibility edge, not the optimization runtime. Python may remain for Marketplace/plugin hosting, legacy plugin shims, QML/Qt glue that has not yet been migrated, test oracle code, packaging/build scripts, and thin wrappers.
- Make completed native-core work C++ owned. Completed native work must not silently fall back to Python core behavior; missing native modules should fail loudly outside explicit parity/debug runs.

## Phase Map

| Phase | Document | Outcome |
| --- | --- | --- |
| 0 | [Research Sources](00-research-sources.md) | Source-backed facts and risks. |
| 1 | [Measure First](01-measure-first.md) | Opt-in profiler hooks, baseline runner, startup, mesh-load, preview, slicing-prep reports, and repeat summaries. |
| 2 | [Loading Speed](02-loading-speed.md) | Deferred Marketplace/cloud/network startup work, parsed-data cache helper, lazy unused printer tree startup behavior, and compatibility tests. |
| 3 | [C++ Hot Paths](03-cpp-hot-paths.md) | Native convex-hull preparation helper for a measured scene hot path. |
| 4 | [Native Cores](04-native-cores.md) | Native data cores behind Python wrappers. |
| 5 | [Plugin Compatibility](05-plugin-compatibility.md) | Compatibility contract, shims, bridge, and native plugin API. |
| 6 | [UI And Uranium Shell](06-ui-and-uranium-shell.md) | Late-stage UI model migration and long-term shell reduction. |
| Tracker | [Checklists](checklists.md) | Living gates for research, phases, compatibility, and regressions. |

## Current Branch Status

- Phase 0 documentation and research gates are complete.
- Phase 1 measurement infrastructure and local baseline evidence are complete for the current corpus. Local startup reports exist in `build/performance-phase1/`; the completed three-run corpus evidence is in `build/performance-phase2-lazy-tree/`.
- Phase 2 implemented behavior-preserving deferrals for Marketplace update checks, Marketplace cloud package sync, and UM3 network discovery startup, plus a parsed-data cache helper, lazy unused printer tree startup behavior, focused compatibility tests, and three-run timing evidence.
- Phase 3 implemented the first native core for the measured `scene.convex_hull.compute_2d` bucket. The Python wrapper preserves the call surface, the C++ extension owns production compute, and the Python implementation remains only as a parity oracle/debug path.
- Phase 4 implements `_cura_native_core`, a C++ native data-core extension built by the existing native CMake/Conan path. It provides scene graph/build-plate indexes, mesh metadata, preview summaries, fixed-order settings lookup, CuraEngine backend-plugin payload construction, and CuraEngine object vertex transform/flatten payload construction behind Python wrappers.
- Phase 5 exposes the same C++ extension as the native plugin API surface. It provides a loadable ABI descriptor, Python/Qt main-thread event bridge metadata, and native-backed compatibility wrapper handles while preserving existing Python `register(app)` plugin behavior for legacy plugins.
- Phase 6 migrates the measured `startup.run.setting_visibility_presets_model` ordering path to the native-backed C++ core while preserving the Python `QObject`, QML properties, signals, slot, and child item objects. Post-migration cold/warm startup measurements with three runs are in `build/performance-phase6-ui-native/`.
- Full active-printer-first settings resolver loading is covered by the Phase 2 ContainerTree behavior and Phase 4 fixed-order settings resolver core.
- Windows Conan launcher support was tightened so benchmark and normal launches use the generated Python/Conan DLL roots instead of accidentally resolving incompatible system Python DLLs.
- [Native Requirement Findings](native-requirement-findings.md) records where earlier plan language and implementation names treated native work as optional sidecar helpers instead of C++-owned functionality.
- The stricter Python minimum policy is documented but not yet complete as an implementation requirement. The tracker keeps open gates for auditing remaining production Python, classifying compatibility-only Python, and moving measured non-plugin behavior to C++.

## Native Implementation Audit

The branch now delivers two C++ extension modules from `tools/native_core/`:

- `_convex_hull_core` in `convex_hull_core.cpp` for convex-hull hot-path preparation.
- `_cura_native_core` in `cura_native_core.cpp` for native scene/index, mesh metadata, preview summary, settings lookup, backend plugin payload, slicing vertex payload, plugin API/event bridge, wrapper-handle, and UI model ordering surfaces.

Both modules are built through `tools/native_core/CMakeLists.txt` and the existing Conan build hook in `conanfile.py`.

## Python Minimum Policy

Python usage is intentionally limited to compatibility and tooling boundaries:

- Allowed: existing Marketplace and third-party Python plugins, legacy `register(app)` support, compatibility wrappers, QML/Qt object glue pending migration, explicit parity oracles, benchmark/debug switches, build and packaging scripts, and tests.
- Not allowed for new production optimization work: Python implementations of measured scene, mesh, settings, preview, slicing-prep, cache, or UI-model behavior once a native boundary exists.
- Any new Python added to production code must name the compatibility reason it serves. If the reason is performance, data ownership, or algorithmic behavior, the default target is C++.
- Fallbacks may exist only as explicit debug/parity paths. Production calls must require the native module for completed native surfaces.

This policy is a target state. Documentation alignment alone does not make the requirement complete; completion requires source-level audit evidence, migration tasks, tests, and measurements in the tracker.

## Completion Audit

The tracker uses strict completion semantics:

- A checked item means the named work itself is complete and has evidence in source, tests, generated reports, or linked documentation.
- An unchecked item means the named work is not complete, even if supporting infrastructure exists.
- Future or unimplemented work is not marked complete. If a narrower implementation landed, it is tracked as its own completed item.

## Non-Goals

- Do not port Uranium all at once.
- Do not force existing Python plugins to rewrite.
- Do not replace the whole UI before data-core performance work is proven.
- Do not accept C++ rewrites without golden comparison tests against current Python behavior.

## Performance Rule

Each implementation phase must record:

- Baseline measurement before the change.
- New measurement after the change.
- Dataset, hardware, OS, branch, and command used.
- Compatibility tests run.
- Known regressions or measurement noise.

Unknown performance claims remain tracked until Phase 1 data proves them.
