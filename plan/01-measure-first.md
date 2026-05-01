# Phase 1: Measure First

Phase 1 creates the measurement system and baseline dataset. No rewrite, lazy-load, or C++ work should be accepted until this phase can show where time is actually going.

## Goals

- Measure cold and warm startup from process launch to first usable UI.
- Separate Python import time from application initialization and GUI startup.
- Break plugin loading into discovery, metadata read, import, register, trust checks, and activation.
- Measure definition/profile/material metadata loading and full container deserialization.
- Measure scene updates, mesh loading, convex hull calculation, preview rendering, preview data packing, and CuraEngine job preparation.
- Produce repeatable reports that later phases can compare against.

## Startup And Loading Probes

Add timing markers around these areas:

- `cura_app.py`: process start, environment setup, crash/Sentry setup, `CuraApplication` import, app construction, `app.run()`.
- `CuraApplication.__init__`: constructor wall time and major dependency metadata setup.
- `CuraApplication.initialize()`: resource paths, setting definitions/functions, resource/storage type registration, empty containers, version-upgrade setup.
- `CuraApplication._loadPlugins()`: Cura plugin type registration, plugin location setup, preloaded plugins, and Uranium `loadPlugins()`.
- Uranium `PluginRegistry`: plugin scan, metadata parse, Python import, `register(app)`, enable/disable decision, trust checks.
- `CuraContainerRegistry.loadAllMetadata()`: resource scan, metadata parse, metadata index build, invalid quality cleanup.
- `ContainerTree`, `MachineNode`, `VariantNode`, `MaterialNode`, and `QualityNode`: lazy expansion time and query fanout.
- `CuraApplication.run()`: machine error checker, machine manager, container manager, build volume, models, API, output devices, file providers, QML engine, and first window.

## Runtime Performance Probes

Add targeted timings for:

- Mesh reader plugin execution, including `TrimeshReader`, 3MF/Savitar paths, mesh normalization, and conversion to `MeshData`.
- Scene insertion and decoration after mesh load.
- `CuraSceneNode` bounding box calculation.
- `ConvexHullDecorator` projected hull generation and cache invalidation.
- `ObjectsModel._update()` and other scene-driven model updates.
- `PreviewPass.render()` and simulation view layer rendering.
- `ProcessSlicedLayersJob` and `LayerDataBuilder.build()`.
- `Nest2DArrange`, `GridArrange`, and collision checks.
- `CuraEngineBackend.slice()` and `StartSliceJob.run()`, including settings expansion, object grouping, vertex transforms, UV/texture payloads, and Arcus message send.

## Baseline Dataset

Use a fixed benchmark corpus:

- Empty startup with no user-added printer.
- Startup with one common active printer and default material/profile.
- Startup with existing user config containing multiple printers and Marketplace plugins.
- Add-printer flow with a common UltiMaker printer and one generic printer.
- Load small, medium, and large STL/3MF models.
- Load a project with multiple models, grouped models, support/cutting/infill meshes, and painted extruders.
- Slice a simple model, a large model, and a multi-extruder project.
- Open preview/simulation for a small and large sliced result.

## Local Test Setup

- A sibling CuraEngine checkout is available at `../CuraEngine`.
- Record whether each slicing-prep run uses the packaged/conan CuraEngine, a local sibling build, or a custom executable path.
- Keep Cura-side job-prep timings separate from CuraEngine process execution timings so local engine changes do not blur GUI/backend-prep measurements.

## Report Format

Each run should record:

- Git branch and commit.
- OS, CPU, RAM, Python version, Qt/PyQt version, and build/package mode.
- Cold or warm run.
- User config profile used.
- CuraEngine source and executable path used, if slicing is part of the run.
- Command and environment variables.
- Wall time, CPU time where available, memory peak where available, and event-loop blocking spans.
- JSON or CSV timing output plus a human-readable Markdown summary.

## Acceptance Criteria

- Baseline report exists for cold startup, warm startup, mesh load, preview, and slicing-prep scenarios.
- Every later optimization can point to a specific Phase 1 timing bucket.
- Unknown claims remain marked `to measure`.
- Profiling overhead is measured or disabled for final comparison runs.
- Measurement output can be compared across runs without manual log scraping.

## Current Evidence

- Measurement infrastructure and runner support are implemented, including automated mesh-load, preview, and slicing-prep workflow harnesses.
- Local cold and warm startup reports exist in `build/performance-phase1/`:
  - `cold-startup.json`, `cold-startup.csv`, and `cold-startup.md`.
  - `warm-startup.json`, `warm-startup.csv`, and `warm-startup.md`.
- Completed local three-run evidence exists in `build/performance-phase2-lazy-tree/` for cold startup, warm startup, mesh-load, preview, and slicing-prep using `resources\meshes\arjun300_platform.stl` for the mesh/project corpus:
  - `summary.json` and `summary.md`.
  - `*-run01.json`, `*-run02.json`, and `*-run03.json` plus matching `.csv` and `.md` reports.
- The completed manifest records `repeat: 3`, the Windows 11 host, Python 3.14.3 launcher, sibling CuraEngine checkout presence, and the local mesh/project corpus path.
- On the current Windows setup, startup reports showed roughly 9.2 seconds from process launch to first usable UI for the default user config profile. The largest recorded buckets were Python imports, Qt application startup, Uranium plugin loading, metadata scan/indexing, GUI/QML startup, and machine error checking.
- The latest three-run summary for the lazy unused-printer-tree branch recorded:
  - cold startup: mean 8938.8 ms, std dev 157.8 ms.
  - warm startup: mean 8922.1 ms, std dev 22.9 ms.
  - mesh-load: mean 15863.1 ms, std dev 799.7 ms.
  - preview: mean 18584.1 ms, std dev 123.1 ms.
  - slicing-prep: mean 25524.4 ms, std dev 178.9 ms.
- Peak RSS currently records `0 KB` on Windows because the optional `resource` module is not available there.
- The startup benchmark path uses `CURA_PERF_EXIT_ON_STARTUP=1`; after the first usable UI marker is written, Cura exits immediately to avoid teardown crashes or background UI state changing the startup report.
- The mesh-load, preview, and slicing-prep paths use `CURA_PERF_SCENARIO` in `CuraApplication` to wait for the loaded file, trigger preview or slicing-prep behavior, write profiler reports, and exit automatically. Scenario watchdog timeouts exit non-zero.

## Phase 1 Implementation

The Phase 1 measurement system is implemented by:

- `cura/PerformanceProfiler.py`: opt-in structured timing, import-time profiling, JSON/CSV/Markdown report output, command/environment capture, CuraEngine source/executable capture, and peak RSS where the platform exposes it.
- `cura_app.py`: process-start, environment setup, crash/Sentry setup, `CuraApplication` import, app construction, and `app.run()` buckets.
- `cura/CuraApplication.py`: constructor, initialization, plugin wrapper phases, GUI startup, QML engine, file providers, output devices, and first usable UI marker.
- `cura/Settings/CuraContainerRegistry.py`: metadata scan/index, invalid quality cleanup, and full container deserialization buckets.
- `plugins/TrimeshReader/TrimeshReader.py`, `cura/Scene/CuraSceneNode.py`, `cura/Scene/ConvexHullDecorator.py`, `cura/UI/ObjectsModel.py`, `cura/Arranging/GridArrange.py`, and `cura/Arranging/Nest2DArrange.py`: mesh, scene update, AABB, convex hull, cache invalidation, and arrange buckets.
- `cura/PreviewPass.py`, `cura/LayerDataBuilder.py`, and `plugins/CuraEngineBackend/ProcessSlicedLayersJob.py`: preview render, preview data packing, and sliced-layer processing buckets.
- `plugins/CuraEngineBackend/StartSliceJob.py`: Cura-side slicing-prep job bucket kept separate from CuraEngine process execution.
- `scripts/run_performance_baseline.py`: repeatable baseline runner, benchmark-corpus manifest writer, repeated-run output naming, and summary statistics.
- `run-cura-from-conan.py`: Windows Conan launcher support for benchmark runs, including safer command quoting and constrained DLL search paths so generated Python/PyQt DLLs are used instead of incompatible system Python DLLs.

Enable profiling with `CURA_PERF_ENABLE=1`. Set `CURA_PERF_OUTPUT` to choose the JSON path; sibling `.csv` and `.md` files are written beside it. Baseline runs should use `scripts/run_performance_baseline.py`, record the exact corpus files, and keep any missing local scenario data marked `to measure` in the generated manifest.
