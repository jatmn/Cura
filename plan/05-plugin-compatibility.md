# Phase 5: Plugin Compatibility

Plugin compatibility protects the Cura ecosystem while internals become faster.

## Compatibility Policy

- Existing Python plugins remain supported.
- Current plugin registration through metadata, `getMetaData()`, and `register(app)` remains supported.
- `Cura.API` is the preferred stable layer for new plugin-facing behavior.
- Internal Python APIs used by existing plugins should keep working through wrappers or shims unless explicitly deprecated.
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

## Optional C++ Plugin API

The optional native plugin API should be introduced only after Python compatibility is stable.

It should provide:

- A small stable ABI or versioned API surface.
- Clear ownership and threading rules.
- Explicit registration and capability declaration.
- Safe callback boundaries into Python and Qt.
- Side-by-side support with legacy Python plugins.

## Acceptance Criteria

- Bundled plugins load, register, and operate after lazy loading or wrapper changes.
- Representative plugin types are covered: file reader/writer, tool, view/stage, output device, backend plugin, profile reader/writer, Marketplace/cloud, and post-processing scripts.
- Plugin failures are isolated and reported without blocking startup where possible.
- Compatibility tests pass before native wrappers replace Python objects by default.
