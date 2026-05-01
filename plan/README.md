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
| 1 | [Measure First](01-measure-first.md) | Opt-in profiler hooks, baseline runner, startup reports, and corpus manifest support. |
| 2 | [Loading Speed](02-loading-speed.md) | Deferred Marketplace/cloud/network startup work, parsed-data cache helper, and compatibility tests; broader lazy loading remains gated by measurements. |
| 3 | [C++ Hot Paths](03-cpp-hot-paths.md) | Small C++ helpers for measured isolated bottlenecks. |
| 4 | [Native Cores](04-native-cores.md) | Native data cores behind Python wrappers. |
| 5 | [Plugin Compatibility](05-plugin-compatibility.md) | Compatibility contract, shims, bridge, and optional C++ plugin API. |
| 6 | [UI And Uranium Shell](06-ui-and-uranium-shell.md) | Late-stage UI model migration and long-term shell reduction. |
| Tracker | [Checklists](checklists.md) | Living gates for research, phases, compatibility, and regressions. |

## Current Branch Status

- Phase 0 documentation and research gates are complete.
- Phase 1 measurement infrastructure is implemented, but Phase 1 is not fully complete until mesh-load, preview, and slicing-prep baselines are captured with real corpus files. Local cold and warm startup reports were generated in `build/performance-phase1/`.
- Phase 2 is partially implemented. Completed work includes low-risk deferrals for Marketplace update checks, Marketplace cloud package sync, and UM3 network discovery startup, plus a parsed-data cache helper and focused compatibility tests.
- Active-printer-first loading, full lazy definition/profile expansion, and native/C++ rewrites are intentionally not enabled yet because they still need complete measurement evidence and parity tests.
- Windows Conan launcher support was tightened so benchmark and normal launches use the generated Python/Conan DLL roots instead of accidentally resolving incompatible system Python DLLs.

## Completion Audit

The tracker uses strict completion semantics:

- A checked item means the named work itself is complete and has evidence in source, tests, generated reports, or linked documentation.
- An unchecked item means the named work is not complete, even if supporting infrastructure exists.
- Deferred, gated, or intentionally skipped work is not marked complete. If a narrower implementation landed, it is tracked as its own completed item.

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

Unknown performance claims stay marked as `to measure` until Phase 1 data proves them.
