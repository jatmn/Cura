# Cura+Plus Performance Plan

Cura+Plus is a performance-focused fork plan for making Cura start faster, load data more selectively, and move proven hot paths into C++ while preserving the Python plugin ecosystem.

The guiding rule is simple: measure before rewriting. Phase 1 must establish repeatable startup, loading, interaction, preview, and slicing-prep baselines before later phases can claim a performance win.

## Goals

- Reduce cold and warm startup time.
- Reduce the amount of printer, profile, plugin, and network data loaded before the user can work.
- Improve expensive interaction paths such as scene updates, mesh analysis, preview data packing, and CuraEngine job preparation.
- Keep existing Python plugin APIs stable unless a compatibility layer and tests are already in place.
- Use C++ only where measurement proves a hot path and where Python-facing behavior can be preserved.

## Phase Map

| Phase | Document | Outcome |
| --- | --- | --- |
| 0 | [Research Sources](00-research-sources.md) | Source-backed facts and risks. |
| 1 | [Measure First](01-measure-first.md) | Opt-in profiler hooks, baseline runner, startup, mesh-load, preview, slicing-prep reports, and repeat summaries. |
| 2 | [Loading Speed](02-loading-speed.md) | Deferred Marketplace/cloud/network startup work, parsed-data cache helper, lazy unused printer tree startup behavior, and compatibility tests. |
| 3 | [C++ Hot Paths](03-cpp-hot-paths.md) | Native convex-hull preparation helper for a measured scene hot path. |
| 4 | [Native Cores](04-native-cores.md) | Native data cores behind Python wrappers. |
| 5 | [Plugin Compatibility](05-plugin-compatibility.md) | Compatibility contract, shims, bridge, and optional C++ plugin API. |
| 6 | [UI And Uranium Shell](06-ui-and-uranium-shell.md) | Late-stage UI model migration and long-term shell reduction. |
| Tracker | [Checklists](checklists.md) | Living gates for research, phases, compatibility, and regressions. |

## Current Branch Status

- Phase 0 documentation and research gates are complete.
- Phase 1 measurement infrastructure and local baseline evidence are complete for the current corpus. Local startup reports exist in `build/performance-phase1/`; the completed three-run corpus evidence is in `build/performance-phase2-lazy-tree/`.
- Phase 2 implemented behavior-preserving deferrals for Marketplace update checks, Marketplace cloud package sync, and UM3 network discovery startup, plus a parsed-data cache helper, lazy unused printer tree startup behavior, focused compatibility tests, and three-run timing evidence.
- Phase 3 implemented the first native helper for the measured `scene.convex_hull.compute_2d` bucket. The helper keeps the Python wrapper/fallback surface, preserves convex-hull golden behavior, documents numpy ownership/copy behavior, and records a local helper benchmark in `build/performance-phase3/`.
- Phase 4 implements `_phase4_core`, a C++ native data-core extension built by the existing native CMake/Conan path. It provides scene graph/build-plate indexes, mesh metadata, preview summaries, fixed-order settings lookup, CuraEngine backend-plugin payload construction, and CuraEngine object vertex transform/flatten payload construction behind Python wrappers.
- Phase 5 exposes the same C++ extension as the additive native plugin API surface. It provides a loadable ABI descriptor, Python/Qt main-thread event bridge metadata, and native-backed compatibility wrapper handles while preserving existing Python `register(app)` plugin behavior.
- Phase 6 migrates the measured `startup.run.setting_visibility_presets_model` ordering path to the native-backed C++ core while preserving the Python `QObject`, QML properties, signals, slot, and child item objects. Post-migration cold/warm startup measurements with three runs are in `build/performance-phase6-ui-native/`.
- Full active-printer-first settings resolver loading is covered by the Phase 2 ContainerTree behavior and Phase 4 fixed-order settings resolver core.
- Windows Conan launcher support was tightened so benchmark and normal launches use the generated Python/Conan DLL roots instead of accidentally resolving incompatible system Python DLLs.

## Native Implementation Audit

The branch now delivers two C++ extension modules from `tools/phase3_native/`:

- `_phase3_helper` in `phase3_helper.cpp` for convex-hull hot-path preparation.
- `_phase4_core` in `phase4_core.cpp` for native scene/index, mesh metadata, preview summary, settings lookup, slicing payload, plugin API/event bridge, wrapper-handle, and UI model ordering surfaces.

Both modules are built through `tools/phase3_native/CMakeLists.txt` and the existing Conan build hook in `conanfile.py`.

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
