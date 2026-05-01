# Phase 4: Native Cores

Phase 4 moves heavier internal data storage to C++ after smaller helper work proves the boundaries. Python remains the plugin and scripting surface.

## Native Data Core Targets

- Scene graph data core for node hierarchy, transforms, visibility flags, and build-plate assignment.
- Mesh metadata and geometry storage.
- Build-plate object lists and filtered scene indexes.
- Preview data model for sliced layers and render attributes.
- Settings/profile resolver.
- CuraEngine slicing job builder.

## Python Wrapper Contract

Python wrappers must preserve:

- Existing method names used by Cura and plugins.
- Stable Python object identity where code uses `id()`, object equality, or stored references.
- Signal and event behavior expected by Qt/QML and Uranium.
- Numpy buffer access for mesh and preview arrays.
- Existing plugin-visible object types unless a compatibility shim is active.

## Native Settings Resolver

The native resolver is high risk and should be planned separately from low-risk loading work.

Required behavior:

- Fixed stack order: `user`, `quality_changes`, `intent`, `quality`, `material`, `variant`, `definition_changes`, `definition`.
- `GlobalStack` behavior for unknown definitions, `resolve`, recursion guards, `limit_to_extruder`, and normal fallback.
- `ExtruderStack` behavior for non-`settable_per_extruder` delegation and targeted extruder lookup.
- Cura formula operators such as `extruderValue`, `extruderValues`, `resolveOrValue`, and `valueFromContainer`.
- Per-object settings and CuraEngine fallback rules.
- Version-upgrade and metadata validation behavior.

Required tests:

- Golden comparison against Python `getProperty()` for representative global/extruder/per-object stacks.
- Full corpus metadata comparison against current Cura registry metadata.
- Formula-focused cases for cross-extruder and container-index operators.
- Mismatch reports that include machine, extruder, variant, material, quality, intent, user changes, key, property, and context.

## Native Slicing Job Builder

The native slicing job builder may replace parts of `StartSliceJob` only after settings and scene data contracts are stable.

Required behavior:

- Match Python validation outcomes.
- Match object grouping for all-at-once and one-at-a-time printing.
- Match mesh vertex transforms, indexed vertex flattening, UVs, textures, per-object settings, backend plugin metadata, and Arcus/protobuf field values.
- Preserve snapshot and backend lifecycle ownership in Python unless separately redesigned.

## Acceptance Criteria

- Each native core has a Python compatibility wrapper.
- Golden tests prove behavior against current Python output.
- Plugin compatibility tests pass before wrappers become default.
- Performance wins are measured against Phase 1 baselines and Phase 2 loading baselines.
