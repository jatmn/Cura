# Phase 6: UI And Uranium Shell

UI migration is late-stage work. Cura+Plus should first measure loading and data internals, then move only UI-heavy models that remain measured bottlenecks.

## UI Model Candidates

Move only measured hotspots such as:

- Settings panel model and filtering/indexing.
- Object list model.
- Preview view model.
- Printer manager and printer selector models.
- Add-printer dialog data model.
- Material/quality selection models.

## Constraints

- Keep QML/Qt where possible.
- Keep Python plugin injection points working.
- Do not replace the whole UI early.
- Do not move UI code that mostly waits on data loading; fix the data path first.
- Preserve existing QML roles, signals, and property names unless a compatibility layer is already present.

## Uranium Shell Reduction

The long-term target is that Python/Uranium becomes primarily:

- Plugin host.
- Scripting layer.
- Compatibility layer.
- Light UI glue.

C++ may own:

- Scene graph data.
- Settings resolver.
- Mesh data and metadata.
- Preview data.
- Slicing job preparation.
- Definition/profile cache.

## Acceptance Criteria

- UI model migration is backed by Phase 1 and post-Phase-2 measurements.
- QML behavior, roles, and signals remain compatible.
- Plugin UI contributions still load and update.
- Startup and interaction latency compare favorably against the relevant baseline, with corpus, run count, and variance recorded; to measure.
