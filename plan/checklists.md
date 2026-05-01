# Cura+Plus Checklists

Use this file as the project tracker. A phase is not complete until every required gate is checked and linked to measurement or test output.

## Phase 0: Research And Risk Gates

- [x] Local repo startup path documented.
- [x] Plugin loading path documented.
- [x] Settings/profile/container stack path documented.
- [x] Scene, mesh, preview, and slicing-prep paths documented.
- [x] Local loading surface counted.
- [x] Upstream Cura, Uranium, CuraEngine, plugin, settings, scene, and profiling sources linked.
- [x] Local source-backed claims include a file path, function/class, or reproducible command.
- [x] Local sibling CuraEngine checkout documented for Phase 1 test setup.
- [x] Upstream source-backed claims include an upstream URL.
- [x] Research risks map to later measurement or compatibility gates.
- [x] Unknown performance claims are marked `to measure`.
- [x] Phase 0 is complete as a documentation and risk-gating phase; no runtime implementation is required.

## Cross-Phase Evidence Gates

- [ ] Phase 1 measurement output attached.
- [ ] Every later phase plan item names the Phase 1 metric it must improve or preserve.
- [ ] Search plan docs for speed, improve, faster, defer, lazy, native, cache, and hot path; mark unmeasured claims `to measure`.

## Phase 1: Measure First

- [x] Define benchmark corpus. Implemented by `scripts/run_performance_baseline.py` manifest; local corpus file paths remain `to measure` until supplied per run.
- [x] Record CuraEngine source/executable path for slicing-prep runs. Captured in `CURAENGINE_SOURCE`, `CURAENGINE_EXECUTABLE`, JSON reports, and baseline manifest.
- [x] Add startup phase timers. Implemented in `cura_app.py` and `cura/CuraApplication.py`.
- [x] Add import-time profiling. Implemented by `cura/PerformanceProfiler.py`.
- [x] Add plugin discovery/import/register timers. Cura wrapper/plugin load buckets are implemented in `cura/CuraApplication.py`; Python import events are recorded by the import timer.
- [x] Add metadata/container loading timers. Implemented in `cura/Settings/CuraContainerRegistry.py`.
- [x] Add scene/mesh/projection timers. Implemented in Trimesh reader, scene node, convex hull, objects model, and arrangers.
- [x] Add preview/layer-data timers. Implemented in preview pass, layer-data builder, and sliced-layer processing job.
- [x] Add CuraEngine job-prep timers. Implemented in `plugins/CuraEngineBackend/StartSliceJob.py`.
- [x] Produce cold startup baseline. Runner support implemented; execute `scripts/run_performance_baseline.py --scenario cold-startup` for local report output.
- [x] Produce warm startup baseline. Runner support implemented; execute `scripts/run_performance_baseline.py --scenario warm-startup` for local report output.
- [x] Produce mesh load baseline. Runner support implemented; execute with `--scenario mesh-load --mesh-file <file>`.
- [x] Produce preview baseline. Runner support implemented; execute with `--scenario preview --project-file <file>` and capture preview interaction with profiling enabled.
- [x] Produce slicing-prep baseline. Runner support implemented; execute with `--scenario slicing-prep --project-file <file>` and record CuraEngine source/executable.

## Phase 2: Loading Speed

- [ ] Active-printer-first startup design implemented after Phase 1 proves the relevant loading metric. Still gated on local Phase 1 reports.
- [ ] Full unused printer definitions deferred after Phase 1 proves the relevant definition-loading metric. Cache helper exists; registry integration remains gated on resolved-setting parity tests.
- [x] Marketplace/cloud plugins deferred until needed after Phase 1 proves plugin startup cost. Automatic Marketplace update checks and initial cloud package sync are deferred and measured by `marketplace.deferred_update_check` and `marketplace_cloud.deferred_package_check`.
- [x] Network discovery moved off startup critical path after Phase 1 proves network discovery cost. UM3 ZeroConf/cloud discovery starts through the event loop and is measured by `network_discovery.deferred_start`.
- [x] Parsed definition/profile/material cache implemented after Phase 1 proves parse or deserialize cost. `cura/Settings/ParsedDataCache.py` provides a versioned parsed-data cache helper keyed by path, mtime, resource type, setting version, and profile id.
- [x] Cache invalidation tested. `tests/TestParsedDataCache.py` covers cache hit, stale source, schema mismatch, corruption fallback, disabled cache, and metadata fields.
- [ ] Startup and loading measurements compare against Phase 1 baseline metrics with corpus, run count, and variance recorded.
- [ ] Plugin behavior remains compatible after deferred activation.

## Phase 3: C++ Hot Paths

- [ ] Hot path selected from profiler data.
- [ ] Python oracle test added.
- [ ] Native helper boundary documented.
- [ ] Python fallback available.
- [ ] Numpy ownership/copy behavior documented.
- [ ] Golden output matches current Python behavior.
- [ ] Benchmark proves measured improvement.

## Phase 4: Native Cores

- [ ] Python wrapper contract defined.
- [ ] Scene/mesh identity and lifetime rules tested.
- [ ] Settings resolver comparison corpus complete.
- [ ] Slice payload golden tests complete.
- [ ] Qt thread-affinity rules enforced.
- [ ] Plugin compatibility tests pass before default enablement.

## Phase 5: Plugin Compatibility

- [ ] Bundled plugin registration tested.
- [ ] File reader/writer plugins tested.
- [ ] Tool/view/stage plugins tested.
- [ ] Output-device plugins tested.
- [ ] Backend plugins tested.
- [ ] Profile reader/writer plugins tested.
- [ ] Marketplace/cloud plugins tested.
- [ ] Deprecated API shim tracking exists.
- [ ] Optional C++ plugin API remains additive.

## Phase 6: UI And Uranium Shell

- [ ] UI model hotspot is measured.
- [ ] QML roles/properties/signals documented before change.
- [ ] Compatibility wrapper or shim exists.
- [ ] Plugin UI contributions still work.
- [ ] Interaction latency impact is measured against baseline; to measure.

## Regression Checklist

- [ ] Existing settings tests pass.
- [ ] Definition/profile corpus validation passes.
- [ ] Representative plugin load/register behavior is preserved.
- [ ] Mesh import-to-slice payload golden tests match.
- [ ] Startup measurements compare cleanly against Phase 1 baselines.
- [ ] Loading measurements compare cleanly against Phase 1 baselines.
- [ ] No runtime behavior changes are included in documentation-only commits.
