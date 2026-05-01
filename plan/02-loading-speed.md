# Phase 2: Loading Speed

Phase 2 targets startup and loading wins that do not require replacing Uranium or changing plugin APIs.

## Goals

- Make Cura usable sooner if Phase 1 measurements confirm startup loading as a bottleneck; to measure.
- Load only active and immediately visible data on startup when that preserves current behavior.
- Defer measured-expensive printer/profile/plugin/network work until the user reaches the relevant workflow; to measure.
- Cache parsed data where Phase 1 shows parse or deserialize cost and invalidation is clear; to measure.

## Active-Printer-First Loading

- Load the active global stack and active extruder stacks first.
- Load only metadata required for the printer selector, add-printer flow, and active profile display.
- Defer full machine/material/quality/intent expansion until a user opens a selection UI or changes a printer/material/profile.
- Preserve existing `ContainerTree` behavior by extending its current lazy `MachineNode` and `ContainerNode.container` patterns.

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
- Safe fallback to source files.
- Timing comparison against uncached loading.
- No change to resolved setting values.

## Acceptance Criteria

- Cold and warm startup compare favorably against Phase 1 baselines, with corpus, run count, and variance recorded.
- Active printer, active material, active quality, and first slice still resolve identical settings.
- Add-printer, material selection, quality selection, Marketplace, cloud, backup, and plugin screens still load their deferred data correctly.
- Existing plugin registration behavior is preserved once plugins are activated.
- Cache corruption or invalidation failure falls back to source files without blocking startup permanently.
