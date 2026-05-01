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

- [ ] Define benchmark corpus.
- [ ] Record CuraEngine source/executable path for slicing-prep runs.
- [ ] Add startup phase timers.
- [ ] Add import-time profiling.
- [ ] Add plugin discovery/import/register timers.
- [ ] Add metadata/container loading timers.
- [ ] Add scene/mesh/projection timers.
- [ ] Add preview/layer-data timers.
- [ ] Add CuraEngine job-prep timers.
- [ ] Produce cold startup baseline.
- [ ] Produce warm startup baseline.
- [ ] Produce mesh load baseline.
- [ ] Produce preview baseline.
- [ ] Produce slicing-prep baseline.

## Phase 2: Loading Speed

- [ ] Active-printer-first startup design implemented after Phase 1 proves the relevant loading metric.
- [ ] Full unused printer definitions deferred after Phase 1 proves the relevant definition-loading metric.
- [ ] Marketplace/cloud plugins deferred until needed after Phase 1 proves plugin startup cost.
- [ ] Network discovery moved off startup critical path after Phase 1 proves network discovery cost.
- [ ] Parsed definition/profile/material cache implemented after Phase 1 proves parse or deserialize cost.
- [ ] Cache invalidation tested.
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
