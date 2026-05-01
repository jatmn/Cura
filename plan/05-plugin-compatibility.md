# Phase 5: Plugin Compatibility

Plugin compatibility protects the Cura ecosystem while internals move to C++ ownership. Python is allowed only for Marketplace/third-party plugin execution and translation into native C++ APIs.

## Compatibility Policy

- Existing Python plugins remain supported through Marketplace/third-party plugin translation only.
- Current plugin registration through metadata, `getMetaData()`, and `register(app)` remains supported only as a legacy plugin ingestion path.
- `Cura.API` should become a translation facade over native C++ APIs.
- Internal Python APIs used by existing plugins must be classified as Marketplace translation shims or deprecated.
- Native plugin APIs are primary for all new surfaces and must not use Python as an internal middleman.
- New Marketplace-facing features may expose Python compatibility adapters, but their core data, indexing, communication, payload, and compute behavior must live in C++.

## Wrapper Objects

Native handles and Marketplace translation adapters are required for:

- Scene nodes.
- Mesh data.
- Layer/preview data.
- Container stacks and setting values.
- Build-plate object lists.
- CuraEngine job inputs where plugins inspect or influence them.

Wrappers must document:

- Native object identity and lifetime.
- Thread affinity.
- Signal/event behavior without Python as an internal middleman.
- Numpy buffer ownership and mutation rules.
- Native-module availability requirements. Production behavior for completed native surfaces must not fall back to Python.

## Event Bridge

The bridge must be limited to Marketplace plugin translation and preserve:

- Uranium signals and PyQt slots used by plugins.
- Scene changed, selection changed, setting changed, stack changed, and slicing state events.
- Deferred plugin activation events for lazy-loaded plugins.
- Callback safety when a Marketplace Python plugin must be called. Internal C++ events must not route through Python/Qt as a middleman.

## Deprecated API Shims

- Track plugin calls to deprecated internal APIs.
- Add shims before replacing internals.
- Emit developer-visible warnings only when they will not flood logs.
- Keep a compatibility matrix by Cura SDK version.
- Add tests for known bundled plugins and representative third-party plugin patterns.

Current shim evidence and gap:

- `cura/PluginCompatibility.py` defines `DEPRECATED_API_SHIMS` and warning-once call tracking helpers.
- `tests/TestPluginCompatibilityMatrix.py` verifies call counts and confirms repeated calls warn once per deprecated API.
- This proves broad Python shim tracking, not compliance. Required rework: classify every shim as Marketplace plugin translation or remove/migrate it.

## Native Plugin API

The native plugin API is primary for new native surfaces. Python compatibility remains only as a Marketplace/third-party plugin translation layer.

It provides:

- A small stable ABI or versioned API surface.
- Clear ownership and threading rules.
- Explicit registration and capability declaration.
- Safe callback boundaries only when native code intentionally calls a Marketplace Python plugin.
- Side-by-side support with legacy Python plugins through translation adapters.
- A clear split between native-owned application behavior and Python-only compatibility adapters.

Current additive API evidence and gap:

- `cura/PluginCompatibility.py` records that native plugin support is additive for legacy compatibility: existing Python `register(app)` plugins keep working, while new native API surfaces are exposed by the C++ core.
- `tests/TestPluginCompatibilityMatrix.py` verifies those compatibility flags.
- `_cura_native_core.plugin_api_descriptor`, `_cura_native_core.bridge_event`, and `_cura_native_core.wrap_native_handle` provide the loadable C++ API descriptor, event bridge, and wrapper handle surfaces.
- `tests/TestNativePluginAPI.py` verifies those native plugin surfaces load and preserve Python plugin compatibility.
- This is not complete under the de-Python requirement because the event bridge and wrapper handles are Python-module-returned Python dictionaries, and `bridge_event` explicitly reports `python_qt_main_thread`.

## Compatibility Matrix

The current executable matrix is defined in `cura/PluginCompatibility.py` and covered by `tests/TestPluginCompatibilityMatrix.py`.

| Family | Representative coverage |
| --- | --- |
| Bundled registration | Metadata and `register(app)` smoke checks for representative bundled modules. |
| File reader/writer | `plugins.TrimeshReader` and `plugins.GCodeWriter`. |
| Tool/view/stage | `plugins.PrepareStage`, `plugins.SolidView`, and the post-processing extension surface. |
| Output device | `plugins.USBPrinting`. |
| Backend | `plugins.CuraEngineBackend`. |
| Profile reader/writer | `plugins.CuraProfileReader` and `plugins.CuraProfileWriter`. |
| Marketplace/cloud | `plugins.Marketplace` extension list with sync and marketplace objects. |
| Deprecated APIs | Warning-once tracking for known compatibility shims. |
| Native API | Incomplete: native-primary policy exists, but Python event/wrapper bridges remain internal middlemen. |

## Acceptance Criteria

- Bundled plugins are classified as Marketplace/third-party translation or migrated to C++.
- Representative plugin types are covered: file reader/writer, tool, view/stage, output device, backend plugin, profile reader/writer, Marketplace/cloud, and post-processing scripts.
- Plugin failures are isolated and reported without blocking startup where possible, except when a required native module for completed core behavior is missing.
- Compatibility tests pass before native wrappers replace Python objects by default.
- Python is not used for internal helper, communication, payload, or wrapper behavior except Marketplace plugin translation.

Phase 5 completion evidence:

- Focused command: `python scripts\run_pytest_from_conan.py tests\TestCuraNativeCoreImplementation.py tests\TestNativePluginAPI.py tests\TestNativeUIModel.py tests\TestNativeBoundaryContracts.py tests\TestPhase6UICompatibility.py tests\Settings\TestSettingVisibilityPresets.py -q`
- Result: `29 passed`.

## Implementation Status

Phase 5 is incomplete under the de-Python/C++ optimization requirement. Existing tests prove legacy Python plugin compatibility, but the architecture still uses Python shim tracking, Python event bridge metadata, and Python dictionary wrapper handles beyond a strict Marketplace plugin translation layer.
