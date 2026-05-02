#define PY_SSIZE_T_CLEAN
#include <Python.h>

#define NPY_NO_DEPRECATED_API NPY_1_20_API_VERSION
#include <numpy/arrayobject.h>

#include <algorithm>
#include <array>
#include <cctype>
#include <chrono>
#include <cmath>
#include <ctime>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <limits>
#include <map>
#include <regex>
#include <set>
#include <sstream>
#include <stdexcept>
#include <string>
#include <thread>
#include <unordered_set>
#include <vector>

namespace
{
struct PresetEntry
{
    Py_ssize_t index = 0;
    long weight = 0;
    std::string preset_id;
    PyObject* object = nullptr;
};

struct PluginEntry
{
    std::string id;
    int use = 0;
    PyObject* slots = nullptr;
    PyObject* address = nullptr;
    long port = 0;
    PyObject* plugin_name = nullptr;
    PyObject* plugin_version = nullptr;
};

struct ObjectModelEntry
{
    PyObject* node = nullptr;
    std::string name;
    bool is_group = false;
    bool is_sliceable = false;
    bool parent_is_group = false;
    bool filter_current_plate = false;
    PyObject* build_plate_object = Py_None;
    long build_plate = 0;
    long active_build_plate = 0;
    bool selected = false;
    bool outside_build_area = false;
    PyObject* stack = nullptr;
    bool anti_overhang = false;
    bool support_mesh = false;
    bool cutting_mesh = false;
    bool infill_mesh = false;
    PyObject* extruder_position = Py_None;
    long print_order = 0;
    long discovery_index = 0;
    long model_order = 0;
};

struct ObjectNameInfo
{
    std::map<long, ObjectModelEntry*> indexed;
    std::vector<ObjectModelEntry*> rename;
    bool is_group = false;
};

struct NetworkDiscoveryState
{
    bool start_requested = false;
    bool started = false;
};

constexpr const char* NETWORK_DISCOVERY_STATE_CAPSULE = "cura.native.NetworkDiscoveryState";

PyObject* call_node_method(PyObject* node, const char* method);
PyObject* call_node_decoration(PyObject* node, const char* decoration);
PyObject* call_iterator_class(PyObject* iterator_class, PyObject* root);
PyObject* sort_visibility_presets_fast(PyObject* sequence);
PyObject* build_objects_model_entries_from_nodes(PyObject*, PyObject* args);
PyObject* build_extruder_settings_cache(PyObject*, PyObject* args);
PyObject* update_global_settings_for_start_gcode(PyObject*, PyObject* args);

// Shared Python helpers and cross-cutting utilities.
#include "cura_native_core/cura_native_core_shared.inc"

// Preview-layer array builders and mesh helpers.
#include "cura_native_core/cura_native_core_preview_buffers.inc"

// Generic data conversion, JSON, cache, and numeric helpers.
#include "cura_native_core/cura_native_core_data_utils.inc"

// Scene traversal, settings resolution, and slice-message preparation.
#include "cura_native_core/cura_native_core_scene_settings.inc"

// Backend slice orchestration and state updates.
#include "cura_native_core/cura_native_core_backend_control.inc"

// Layer preview mesh generation.
#include "cura_native_core/cura_native_core_preview_mesh.inc"

// Backend lifecycle, sockets, engine startup, and timers.
#include "cura_native_core/cura_native_core_backend_runtime.inc"

// Sliced-layer processing jobs, g-code assembly, and start-slice flow.
#include "cura_native_core/cura_native_core_slice_jobs.inc"

// Object-model generation and visibility preset handling.
#include "cura_native_core/cura_native_core_objects_visibility.inc"

// Network discovery, device managers, and bridge helpers.
#include "cura_native_core/cura_native_core_network_devices.inc"

// Convex hull and adhesion-margin geometry helpers.
#include "cura_native_core/cura_native_core_geometry.inc"

// Python method table and module metadata.
#include "cura_native_core/cura_native_core_methods.inc"

}

PyMODINIT_FUNC PyInit__cura_native_core()
{
    import_array();
    return PyModule_Create(&module);
}
