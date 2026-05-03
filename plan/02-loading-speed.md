# Phase 2: Loading Speed

Phase 2 targets startup and loading wins. Under the de-Python requirement, completed loading work must be C++ owned unless it is solely Marketplace plugin translation.

## Goals

- Make Cura usable sooner where Phase 1 measurements confirm startup loading as a bottleneck.
- Load active and immediately visible data on startup before optional expansion when that preserves current behavior.
- Defer measured-expensive printer/profile/plugin/network work until the user reaches the relevant workflow, then implement the actual loading/cache path in C++ unless it is Marketplace plugin translation.
- Cache parsed data in C++ where invalidation is clear and resolved values are preserved.

## Active-Printer-First Loading

- Load the active global stack and active extruder stacks first.
- Load only metadata required for the printer selector, add-printer flow, and active profile display.
- Defer full machine/material/quality/intent expansion until a user opens a selection UI or changes a printer/material/profile.
- Preserve existing `ContainerTree` behavior by extending its current lazy `MachineNode` and `ContainerNode.container` patterns.
- Keep unused printer `MachineNode` expansion lazy after startup; first-use access still builds the existing tree and preserves current quality/material lookup behavior.

## Lazy Definitions And Profiles

- Keep a compact metadata index for definitions, extruders, variants, materials, qualities, quality changes, intents, and empty containers.
- Parse full definition/settings bodies only on first value access, profile edit, profile export, slicing, or UI expansion.
- Cache flattened definition inheritance separately from instance profile values.
- Invalidate caches by file path, modification time, setting version, resource type, and profile id.

## Lazy Plugins

- Keep required startup plugins eager: backend, logging/crash reporting, file readers/writers required for basic model/project work, and core tools/stages.
- Defer Marketplace/cloud plugins until Marketplace, account, backup, cloud, or package UI is opened.
- Defer optional output-device plugins until output devices are needed.
- Record plugin metadata without importing plugin Python modules when possible.
- Keep plugin API behavior unchanged once a deferred plugin is activated.

## Async Network Discovery

- Move network printer discovery, cloud printer refresh, Marketplace package refresh, and firmware/update checks off the startup critical path.
- Use visible loading states in existing UI models rather than blocking startup.
- Prevent network failures from delaying first usable UI.

## Parsed Data Caches

Candidate caches:

- Definition JSON metadata and flattened inherited setting trees.
- `.inst.cfg` metadata and settings sections.
- Material XML metadata and setting overrides.
- Plugin metadata from `plugin.json` and `getMetaData()`.
- Settings search/filter indexes for UI panels.

Cache acceptance requires:

- Versioned cache format.
- Clear invalidation.
- Safe native fallback to source files.
- Timing comparison against uncached loading.
- No change to resolved setting values.

## Acceptance Criteria

- Cold and warm startup compare favorably against Phase 1 baselines, with corpus, run count, and variance recorded.
- Active printer, active material, active quality, and first slice still resolve identical settings.
- Add-printer, material selection, quality selection, Marketplace, cloud, backup, and plugin screens still load their deferred data correctly.
- Existing plugin registration behavior is preserved once plugins are activated.
- Cache corruption or invalidation failure falls back to source files without blocking startup permanently.

## Phase 2 Implementation Audit

The current Phase 2 loading-speed changes are useful measurement and migration evidence, but they still do not fully meet the loading-scope de-Python requirement:

- `plugins/UM3NetworkPrinting/src/UM3OutputDevicePlugin.py` plus `_cura_native_core`: deferred-start scheduling/idempotence, native-owned `network_discovery.deferred_start` timing, ZeroConf/local discovery transport, public local/cloud manager lifecycle/orchestration, local discovered-device/manual-address bookkeeping, cloud sync/account reconciliation, cloud machine-stack creation/update, and cloud output-device activation now route through `_cura_native_core`. The remaining noncompliance is the bundled plugin shell plus the removed-printer confirmation flow in `CloudOutputDeviceManager.py`, not the startup/discovery path itself.
- `plugins/Marketplace/Marketplace.py`: automatic Marketplace update checks are deferred out of Marketplace construction and measured with `marketplace.deferred_update_check`. This is classified as Marketplace plugin translation in `cura/PluginCompatibility.py` and covered by `tests/TestPluginCompatibilityMatrix.py`.
- `plugins/Marketplace/CloudSync/CloudPackageChecker.py`: initial logged-in account package sync is deferred out of `initializationFinished` handling and measured with `marketplace_cloud.deferred_package_check`. This is classified as Marketplace plugin translation in `cura/PluginCompatibility.py` and covered by `tests/TestPluginCompatibilityMatrix.py`.
- `cura/Machines/ContainerTree.py` plus `tools/native_core/tree_nodes.cpp`: active current-quality lookup, machine-definition membership, cached-node startup laziness, runtime machine-node cloning, material-change traversal, and quality-group assembly now route through `cura.Native._container_registry`, and `getCurrentQualityChangesGroups()` now returns native `QualityChangesNode` objects without importing Python `cura.Machines.QualityChangesGroup`.
- `tools/native_core/container_registry_wrapper.cpp`: runtime machine-tree metadata scans now execute from a native snapshot of `ContainerRegistry.metadata`, updated from add/remove/metadata-change signals. The implementation still preserves the provider-backed Python `findContainersMetadata(id=...)` lazy-load fallback for IDs that are not yet present in the snapshot, but the repeated runtime filtering path no longer walks the Python query helpers.
- `_cura_native_core.parsed_cache_get_or_parse`: native-owned parsed-data cache implementation for definition/profile/material-style parsed data, keyed by source path, source modification time, resource type, setting version, and profile id, with safe fallback to source parsing on corruption or stale metadata. The previous Python `cura/Settings/ParsedDataCache.py` helper was removed.
- `tests/TestParsedDataCache.py`: cache hit, stale source invalidation, schema-version invalidation, corrupted-cache fallback, disabled-cache behavior, incomplete metadata fallback, and invalidation metadata coverage for the native cache implementation.
- `tests/TestDeferredLoading.py`: compatibility coverage for deferred Marketplace update checks, deferred cloud package checks, and deferred/idempotent UM3 network discovery activation.
- `tests/TestNativeBoundaryContracts.py` plus `tests/TestCuraNativeCoreImplementation.py`: native handoff and implementation coverage for UM3 cloud-manager startup, machine creation/update, metadata assignment, and output-device connection behavior.
- `tests/Machines/TestContainerTree.py`: coverage that metadata membership checks and startup-finished handling do not load unused printer machine nodes.
- `scripts/run_performance_baseline.py`: repeated-run report output and summary statistics for run count and variance evidence.

## Current Evidence

- Focused compatibility and cache tests passed locally with `python scripts\run_pytest_from_conan.py tests\TestPerformanceProfiler.py tests\TestDeferredLoading.py tests\TestParsedDataCache.py -q`.
- Local startup reports in `build/performance-phase1/` include the deferred buckets `marketplace.deferred_update_check` and `network_discovery.deferred_start`.
- Focused Phase 2 regression coverage passed locally with `python scripts\run_pytest_from_conan.py tests\TestPerformanceProfiler.py tests\TestDeferredLoading.py tests\TestParsedDataCache.py tests\Machines\TestContainerTree.py -q`.
- Native ContainerTree ownership regressions passed locally with `python scripts\run_pytest_from_conan.py tests\TestNativeContainerTree.py tests\Machines\TestContainerTree.py tests\TestIntentManager.py tests\Settings\TestCuraStackBuilder.py tests\Settings\TestCuraContainerRegistry.py -q`.
- Three-run local evidence for the current branch is in `build/performance-phase2-lazy-tree/summary.md` and records run count and standard deviation for cold startup, warm startup, mesh-load, preview, and slicing-prep.
- The current three-run corpus uses `resources\meshes\arjun300_platform.stl` as the mesh/project input and the packaged Conan CuraEngine executable discovered by the runtime.

Full active-printer-first settings resolver loading is not claimed complete in this branch. That work still needs a separate settings/container registry startup-order change plus resolved-setting parity tests before it can be checked off.

Phase 2 is still not fully implementation-complete for the loading-speed scope under the de-Python/C++ optimization requirement. Marketplace deferrals remain classified as Marketplace translation, and parsed-cache orchestration plus UM3 discovery startup are native-owned, but the active-printer-first `ContainerTree` runtime path still crosses into production Python through the `QualityChangesGroup` bridge. That quality-changes path must be moved out of Python before the Phase 2 de-Python gate can be checked off.
