# Phase 6: UI And Uranium Shell

UI migration is late-stage work. Cura+Plus measures loading and data internals, then moves UI-heavy models that remain measured bottlenecks into C++ while keeping Python only as the compatibility shell required by QML and plugins.

## UI Model Candidates

Move only measured hotspots such as:

- Settings panel model and filtering/indexing.
- Object list model.
- Preview view model.
- Printer manager and printer selector models.
- Add-printer dialog data model.
- Material/quality selection models.

Current measured hotspot:

- `startup.run.setting_visibility_presets_model` is the Phase 6 UI-model hotspot for the current corpus.
- Phase 2 reports in `build/performance-phase2-lazy-tree/` record this metric across cold startup, warm startup, mesh-load, preview, and slicing-prep runs. Observed local runs are in the roughly 167-193 ms range.
- `scene.objects_model.update` remains measured as a compatibility surface and is covered by the ObjectsModel wrapper contract, but the Phase 2 reports show it is far smaller than the setting visibility model in the current corpus.

## Constraints

- Keep QML/Qt where possible.
- Keep Python plugin injection points working for legacy and Marketplace compatibility.
- Do not replace the whole UI early.
- Do not move UI code that mostly waits on data loading; fix the data path first.
- Preserve existing QML roles, signals, and property names unless a compatibility layer is already present.
- Do not add new Python UI-model logic for measured indexing, ordering, filtering, or data transformation once a native boundary exists.

Current compatibility contract:

- `cura/UI/UICompatibilityContracts.py` documents `SettingVisibilityPresetsModel` properties, signals, and slot used by QML: `items`, `activePreset`, `setActivePreset(str)`, `onItemsChanged`, and `activePresetChanged`.
- The same file documents `ObjectsModel` QML roles and the Python `SceneNode` object role used by plugin-facing code.
- `tests/TestPhase6UICompatibility.py` verifies the PyQt metaobject properties/signals and checks the ObjectsModel compatibility wrapper contract.

## Uranium Shell Reduction

The long-term target is that Python/Uranium becomes only:

- Marketplace and third-party plugin host.
- Scripting layer for plugin-authored behavior.
- Legacy compatibility layer.
- Thin QML/Qt glue pending native-backed migration.

C++ owns optimized application operations for:

- Scene graph data.
- Settings resolver.
- Mesh data and metadata.
- Preview data.
- Slicing job preparation.
- Definition/profile cache.
- UI model indexing, ordering, filtering, and summary generation.

Current plugin UI evidence:

- `tests/TestPhase6UICompatibility.py` verifies that `PostProcessingPlugin._createView()` still loads `PostProcessingPlugin.qml`, passes the plugin as the QML manager, finds `postProcessingSaveAreaButton`, and registers that button through `CuraApplication.addAdditionalComponent("saveButton", ...)`.
- The failure path is also covered: when the QML component cannot be created, no additional component is registered.
- `SettingVisibilityPresetsModel._populate` delegates preset ordering to `cura.Native.native_core.sort_visibility_presets`, which uses `_cura_native_core.sort_visibility_presets` when the native module is loaded.
- `tests/TestNativeUIModel.py` verifies the native-backed model ordering path.

## Acceptance Criteria

- UI model migration is backed by Phase 1 and post-Phase-2 measurements.
- QML behavior, roles, and signals remain compatible.
- Plugin UI contributions still load and update.
- Startup and interaction latency compare against the relevant baseline, with corpus, run count, and variance recorded.

Phase 6 completion evidence:

- Measurement evidence: `build/performance-phase2-lazy-tree/*-run*.md` includes `startup.run.setting_visibility_presets_model` and `scene.objects_model.update` across the repeated corpus.
- Post-migration measurement evidence: `build/performance-phase6-ui-native/summary.md` and `*-run*.md` include three cold-startup and warm-startup runs. `startup.run.setting_visibility_presets_model` records 168.3 ms, 175.1 ms, and 188.8 ms for cold startup and 172.5 ms, 185.8 ms, and 168.3 ms for warm startup.
- Focused command: `python scripts\run_pytest_from_conan.py tests\TestCuraNativeCoreImplementation.py tests\TestNativePluginAPI.py tests\TestNativeUIModel.py tests\TestNativeBoundaryContracts.py tests\TestPhase6UICompatibility.py tests\Settings\TestSettingVisibilityPresets.py -q`
- Result: `29 passed`.

## Implementation Status

Phase 6 is implementation-complete for the measured `SettingVisibilityPresetsModel` native-backed migration. The QML-facing Python `QObject` remains only as the compatibility wrapper, while the measured ordering operation is handled by `_cura_native_core`.
