# Phase 5: Plugin Compatibility

Plugin compatibility protects the Cura ecosystem while internals become faster.

## Compatibility Policy

- Existing Python plugins remain supported.
- Current plugin registration through metadata, `getMetaData()`, and `register(app)` remains supported.
- `Cura.API` is the preferred stable layer for new plugin-facing behavior.
- Internal Python APIs used by existing plugins keep working through wrappers or shims unless explicitly deprecated.
- Optional C++ plugin APIs are additive and must not force old plugins to rewrite.

## Wrapper Objects

Stable wrappers are required for:

- Scene nodes.
- Mesh data.
- Layer/preview data.
- Container stacks and setting values.
- Build-plate object lists.
- CuraEngine job inputs where plugins inspect or influence them.

Wrappers must document:

- Object identity and lifetime.
- Thread affinity.
- Signal/event behavior.
- Numpy buffer ownership and mutation rules.
- Fallback path when native objects are unavailable.

## Event Bridge

The bridge must preserve:

- Uranium signals and PyQt slots used by plugins.
- Scene changed, selection changed, setting changed, stack changed, and slicing state events.
- Deferred plugin activation events for lazy-loaded plugins.
- Callback safety between C++ worker threads and the Python/Qt main thread.

## Deprecated API Shims

- Track plugin calls to deprecated internal APIs.
- Add shims before replacing internals.
- Emit developer-visible warnings only when they will not flood logs.
- Keep a compatibility matrix by Cura SDK version.
- Add tests for known bundled plugins and representative third-party plugin patterns.

Current shim evidence:

- `cura/PluginCompatibility.py` defines `DEPRECATED_API_SHIMS` and warning-once call tracking helpers.
- `tests/TestPluginCompatibilityMatrix.py` verifies call counts and confirms repeated calls warn once per deprecated API.

## Optional C++ Plugin API

The native plugin API is additive and Python compatibility remains stable.

It provides:

- A small stable ABI or versioned API surface.
- Clear ownership and threading rules.
- Explicit registration and capability declaration.
- Safe callback boundaries into Python and Qt.
- Side-by-side support with legacy Python plugins.

Current additive API evidence:

- `cura/PluginCompatibility.py` records that optional C++ plugin support is additive, not required for Python plugins, and that existing Python `register(app)` remains authoritative.
- `tests/TestPluginCompatibilityMatrix.py` verifies those compatibility flags.
- `_phase4_core.plugin_api_descriptor`, `_phase4_core.bridge_event`, and `_phase4_core.wrap_native_handle` provide the loadable C++ API descriptor, event bridge, and wrapper handle surfaces.
- `tests/TestPhase5NativePluginAPI.py` verifies those native plugin surfaces load and preserve Python plugin compatibility.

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
| Optional C++ API | Additive-only policy verified in tests. |

## Acceptance Criteria

- Bundled plugins load, register, and operate after lazy loading or wrapper changes.
- Representative plugin types are covered: file reader/writer, tool, view/stage, output device, backend plugin, profile reader/writer, Marketplace/cloud, and post-processing scripts.
- Plugin failures are isolated and reported without blocking startup where possible.
- Compatibility tests pass before native wrappers replace Python objects by default.

Phase 5 completion evidence:

- Focused command: `python scripts\run_pytest_from_conan.py tests\TestPhase4NativeCoreImplementation.py tests\TestPhase5NativePluginAPI.py tests\TestPhase6NativeUIModel.py tests\TestPhase4NativeContracts.py tests\TestPhase6UICompatibility.py tests\Settings\TestSettingVisibilityPresets.py -q`
- Result: `29 passed`.

## Implementation Status

Phase 5 is implementation-complete for the current additive native API architecture. Python `register(app)` plugins remain authoritative, and `_phase4_core` provides the native API descriptor, event bridge metadata, and wrapper handles side by side.
