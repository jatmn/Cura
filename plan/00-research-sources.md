# Research Sources

This file records the source-backed facts behind the Cura+Plus plan. It is intentionally biased toward evidence that affects startup speed, loading speed, and measurable performance.

## Local Code Facts

- Startup begins in `cura_app.py`, which prepares paths/environment, imports `CuraApplication`, constructs the app, and runs it (`cura_app.py`).
- `cura/CuraApplication.py` imports PyQt, numpy, Uranium modules, and many Cura UI/model classes at module import time before `CuraApplication.__init__` timing begins. This makes Python import profiling a required Phase 1 item (`cura/CuraApplication.py` imports and `CuraApplication.__init__`).
- Plugin loading is registered in `CuraApplication._loadPlugins()`, where Cura adds plugin types such as `profile_reader`, `profile_writer`, and `backend_plugin`, then delegates discovery/import/register work to Uranium `PluginRegistry.loadPlugins()` (`cura/CuraApplication.py`).
- The local loading surface is large: 705 definition JSON files, 542 extruder JSON files, 5,915 quality cfg files, 281 material files, and 44 plugin directories. Counts were verified on 2026-04-30 with:
  - `Get-ChildItem resources\definitions -Filter *.def.json -File | Measure-Object`
  - `Get-ChildItem resources\extruders -Filter *.def.json -File | Measure-Object`
  - `Get-ChildItem resources\quality -Filter *.cfg -Recurse | Measure-Object`
  - `Get-ChildItem resources\materials -File -Recurse | Measure-Object`
  - `Get-ChildItem plugins -Directory | Measure-Object`
- `CuraContainerRegistry` extends Uranium container loading and metadata validation, then installs Cura-specific database handlers for variant, quality, and intent metadata (`cura/Settings/CuraContainerRegistry.py`).
- `ContainerTree` and `ContainerNode.container` already show metadata-first and lazy-load patterns, which makes lazy profile/definition work an optimization candidate; to measure (`cura/Machines/ContainerTree.py`, `cura/Machines/ContainerNode.py`).
- Cura settings stacks are ordered `user`, `quality_changes`, `intent`, `quality`, `material`, `variant`, `definition_changes`, `definition` in `_ContainerIndexes.IndexTypeMap` (`cura/Settings/CuraContainerStack.py`).
- `GlobalStack` and `ExtruderStack` add Cura-specific behavior for `resolve`, cross-extruder lookup, `settable_per_extruder`, and `limit_to_extruder` (`cura/Settings/GlobalStack.py`, `cura/Settings/ExtruderStack.py`).
- Scene and mesh work is centered on `CuraSceneNode`, decorators, numpy-backed mesh arrays, convex hull caching, render batches, and `StartSliceJob` serialization (`cura/Scene/CuraSceneNode.py`, `cura/Scene/ConvexHullDecorator.py`, `cura/Scene/ConvexHullNode.py`, `plugins/CuraEngineBackend/StartSliceJob.py`).
- The dependency set already includes C++/Python integration precedents such as `pyArcus`, `pySavitar`, `pynest2d`, `pybind11`, and CuraEngine (`conandata.yml`).
- A local sibling CuraEngine checkout exists at `../CuraEngine`, which can be used for Phase 1 testing and comparison setup. This is a convenience fact, not a measured performance claim.

## Upstream Sources

- [Ultimaker/Cura README](https://github.com/Ultimaker/Cura): Cura is a Python/QML GUI built on Uranium.
- [Cura SDK Versions](https://github.com/Ultimaker/Cura/wiki/SDK-Versions): Cura exposes a plugin-facing SDK layer known as `Cura.API`; compatibility must be treated as a first-class constraint.
- [Cura Profiling](https://github.com/Ultimaker/Cura/wiki/Profiling): Cura already has a flame graph profiler and `UM.FlameProfiler` hooks for signals, PyQt slots, decorators, and manual timing scopes.
- [Cura Scene Graph](https://github.com/Ultimaker/Cura/wiki/Cura-Scene-Graph): Cura's 3D scene is a scene graph built from `SceneNode` objects.
- [Profiles & Settings](https://github.com/Ultimaker/Cura/wiki/Profiles-%26-Settings): Cura uses stacked profiles for settings resolution.
- [Container Stacks](https://github.com/Ultimaker/Cura/wiki/Container-Stacks): active machine/extruder configuration depends on ordered container stacks where higher profiles override lower profiles.
- [Getting A Setting Value](https://github.com/Ultimaker/Cura/wiki/Getting-A-Setting-Value): setting value resolution has special cases including per-object settings and engine-side fallback behavior.
- [Definition Files Explained](https://github.com/Ultimaker/Cura/wiki/Definition-Files-Explained): machine and extruder definition files provide base settings and overrides.
- [Plugins And Packages](https://github.com/Ultimaker/Cura/wiki/Plugins-And-Packages): Cura plugins extend behavior through Python code and Marketplace packages.
- [Uranium Creating Plugins](https://github.com/Ultimaker/Uranium/wiki/Creating-plugins): Uranium plugins use metadata plus `getMetaData()` and `register(app)` functions.
- [CuraEngine developer portal](https://ultimaker.github.io/CuraEngine/): CuraEngine is the back-end slicer and has its own documented slicing pipeline, settings, and scene concepts.
- [Ultimaker/CuraEngine](https://github.com/Ultimaker/CuraEngine): CuraEngine is a C++ console application for G-code generation and part of the Cura project.
- [Ultimaker/libArcus](https://github.com/Ultimaker/libArcus): libArcus defines the protobuf socket protocol used by Cura components.

## Risks Proven By Research

- Import-time work may be hidden by current boot timing because `cura_app.py` imports `CuraApplication`, and `cura/CuraApplication.py` imports PyQt, numpy, Uranium, Cura UI/model, scene, and settings modules before `CuraApplication.__init__`.
- Plugin cost is split between Cura registration and Uranium discovery/import/registration, so both layers need timing.
- Lazy loading must preserve existing metadata queries, stack construction, and plugin-visible behavior.
- A native settings resolver is high risk because Python behavior includes stack precedence, formulas, cross-extruder lookup, context, versioning, and per-object exceptions.
- Native scene or mesh cores must preserve Python object identity, numpy buffer behavior, Qt thread affinity, and transform conventions.
- CuraEngine job preparation mixes validation, settings expansion, object grouping, coordinate conversion, mesh flattening, UV/texture handling, and backend plugin metadata.

## Open Measurement Items

- Exact cold-start and warm-start time by phase.
- Import-time cost by module.
- Plugin discovery vs import vs registration cost.
- Metadata scan and container deserialize cost.
- Active-printer-only loading impact; to measure.
- Mesh load, mesh normalization, bounds, convex hull, and arrange costs by model size.
- Layer preview data packing cost by sliced layer/path volume.
- CuraEngine `StartSliceJob` cost by object count, vertex count, extruder count, and setting count.
