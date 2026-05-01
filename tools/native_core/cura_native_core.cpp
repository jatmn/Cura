#define PY_SSIZE_T_CLEAN
#include <Python.h>

#define NPY_NO_DEPRECATED_API NPY_1_20_API_VERSION
#include <numpy/arrayobject.h>

#include <algorithm>
#include <limits>
#include <string>
#include <vector>

namespace
{
struct PresetEntry
{
    Py_ssize_t index = 0;
    long weight = 0;
    std::string preset_id;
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

PyObject* get_item(PyObject* object, const char* key)
{
    return PyDict_Check(object) ? PyDict_GetItemString(object, key) : nullptr;
}

std::string as_string(PyObject* object)
{
    if (object == nullptr)
    {
        return {};
    }
    PyObject* str = PyObject_Str(object);
    if (str == nullptr)
    {
        PyErr_Clear();
        return {};
    }
    const char* data = PyUnicode_AsUTF8(str);
    std::string result = data != nullptr ? data : "";
    Py_DECREF(str);
    return result;
}

long as_long(PyObject* object, long fallback = 0)
{
    if (object == nullptr)
    {
        return fallback;
    }
    const long result = PyLong_AsLong(object);
    if (PyErr_Occurred())
    {
        PyErr_Clear();
        return fallback;
    }
    return result;
}

int as_bool(PyObject* object, int fallback = 0)
{
    if (object == nullptr)
    {
        return fallback;
    }
    const int result = PyObject_IsTrue(object);
    if (result < 0)
    {
        return -1;
    }
    return result;
}

PyObject* mesh_metadata(PyObject*, PyObject* args)
{
    PyObject* vertices = nullptr;
    if (!PyArg_ParseTuple(args, "O:mesh_metadata", &vertices))
    {
        return nullptr;
    }

    PyArrayObject* input = reinterpret_cast<PyArrayObject*>(PyArray_FROM_OTF(vertices, NPY_DOUBLE, NPY_ARRAY_IN_ARRAY));
    if (input == nullptr)
    {
        return nullptr;
    }
    if (PyArray_NDIM(input) != 2 || PyArray_DIM(input, 1) < 3)
    {
        Py_DECREF(input);
        PyErr_SetString(PyExc_ValueError, "vertices must be a two-dimensional array with at least three columns");
        return nullptr;
    }

    const npy_intp rows = PyArray_DIM(input, 0);
    const npy_intp columns = PyArray_DIM(input, 1);
    const auto* data = static_cast<const double*>(PyArray_DATA(input));
    double min_values[3] = {std::numeric_limits<double>::infinity(), std::numeric_limits<double>::infinity(), std::numeric_limits<double>::infinity()};
    double max_values[3] = {-std::numeric_limits<double>::infinity(), -std::numeric_limits<double>::infinity(), -std::numeric_limits<double>::infinity()};
    for (npy_intp row = 0; row < rows; ++row)
    {
        for (npy_intp column = 0; column < 3; ++column)
        {
            const double value = data[row * columns + column];
            min_values[column] = std::min(min_values[column], value);
            max_values[column] = std::max(max_values[column], value);
        }
    }
    if (rows == 0)
    {
        min_values[0] = min_values[1] = min_values[2] = 0.0;
        max_values[0] = max_values[1] = max_values[2] = 0.0;
    }

    PyObject* result = PyDict_New();
    PyObject* vertex_count = PyLong_FromSsize_t(rows);
    PyObject* bounds_min = Py_BuildValue("[ddd]", min_values[0], min_values[1], min_values[2]);
    PyObject* bounds_max = Py_BuildValue("[ddd]", max_values[0], max_values[1], max_values[2]);
    PyDict_SetItemString(result, "vertex_count", vertex_count);
    PyDict_SetItemString(result, "bounds_min", bounds_min);
    PyDict_SetItemString(result, "bounds_max", bounds_max);
    Py_DECREF(vertex_count);
    Py_DECREF(bounds_min);
    Py_DECREF(bounds_max);
    Py_DECREF(input);
    return result;
}

PyObject* build_scene_graph(PyObject*, PyObject* args)
{
    PyObject* entries = nullptr;
    if (!PyArg_ParseTuple(args, "O:build_scene_graph", &entries))
    {
        return nullptr;
    }
    PyObject* sequence = PySequence_Fast(entries, "entries must be a sequence");
    if (sequence == nullptr)
    {
        return nullptr;
    }

    PyObject* children = PyDict_New();
    PyObject* roots = PyList_New(0);
    PyObject* build_plates = PyDict_New();
    const Py_ssize_t size = PySequence_Fast_GET_SIZE(sequence);
    for (Py_ssize_t index = 0; index < size; ++index)
    {
        PyObject* entry = PySequence_Fast_GET_ITEM(sequence, index);
        PyObject* id = get_item(entry, "id");
        PyObject* parent = get_item(entry, "parent");
        PyObject* build_plate = get_item(entry, "build_plate");
        if (id == nullptr)
        {
            continue;
        }
        if (parent == nullptr || parent == Py_None)
        {
            PyList_Append(roots, id);
        }
        else
        {
            PyObject* child_list = PyDict_GetItem(children, parent);
            if (child_list == nullptr)
            {
                child_list = PyList_New(0);
                PyDict_SetItem(children, parent, child_list);
                Py_DECREF(child_list);
            }
            PyList_Append(child_list, id);
        }
        if (build_plate != nullptr)
        {
            PyObject* plate_list = PyDict_GetItem(build_plates, build_plate);
            if (plate_list == nullptr)
            {
                plate_list = PyList_New(0);
                PyDict_SetItem(build_plates, build_plate, plate_list);
                Py_DECREF(plate_list);
            }
            PyList_Append(plate_list, id);
        }
    }

    PyObject* result = PyDict_New();
    PyObject* node_count = PyLong_FromSsize_t(size);
    PyDict_SetItemString(result, "node_count", node_count);
    PyDict_SetItemString(result, "root_ids", roots);
    PyDict_SetItemString(result, "children", children);
    PyDict_SetItemString(result, "build_plates", build_plates);
    Py_DECREF(node_count);
    Py_DECREF(roots);
    Py_DECREF(children);
    Py_DECREF(build_plates);
    Py_DECREF(sequence);
    return result;
}

PyObject* filter_build_plate(PyObject*, PyObject* args)
{
    PyObject* entries = nullptr;
    long plate = 0;
    if (!PyArg_ParseTuple(args, "Ol:filter_build_plate", &entries, &plate))
    {
        return nullptr;
    }
    PyObject* sequence = PySequence_Fast(entries, "entries must be a sequence");
    if (sequence == nullptr)
    {
        return nullptr;
    }
    PyObject* result = PyList_New(0);
    const Py_ssize_t size = PySequence_Fast_GET_SIZE(sequence);
    for (Py_ssize_t index = 0; index < size; ++index)
    {
        PyObject* entry = PySequence_Fast_GET_ITEM(sequence, index);
        PyObject* visible = get_item(entry, "visible");
        const int is_visible = as_bool(visible, 1);
        if (is_visible < 0)
        {
            Py_DECREF(result);
            Py_DECREF(sequence);
            return nullptr;
        }
        if (as_long(get_item(entry, "build_plate"), -1) == plate && is_visible)
        {
            PyObject* id = get_item(entry, "id");
            if (id != nullptr)
            {
                PyList_Append(result, id);
            }
        }
    }
    Py_DECREF(sequence);
    return result;
}

PyObject* summarize_preview_layers(PyObject*, PyObject* args)
{
    PyObject* layers = nullptr;
    if (!PyArg_ParseTuple(args, "O:summarize_preview_layers", &layers))
    {
        return nullptr;
    }
    PyObject* sequence = PySequence_Fast(layers, "layers must be a sequence");
    if (sequence == nullptr)
    {
        return nullptr;
    }
    Py_ssize_t segment_count = 0;
    const Py_ssize_t size = PySequence_Fast_GET_SIZE(sequence);
    for (Py_ssize_t index = 0; index < size; ++index)
    {
        PyObject* layer = PySequence_Fast_GET_ITEM(sequence, index);
        PyObject* segments = get_item(layer, "segments");
        if (segments != nullptr)
        {
            const Py_ssize_t length = PyObject_Length(segments);
            if (length < 0)
            {
                Py_DECREF(sequence);
                return nullptr;
            }
            if (length > 0)
            {
                segment_count += length;
            }
        }
    }
    Py_DECREF(sequence);
    return Py_BuildValue("{s:n,s:n}", "layer_count", size, "segment_count", segment_count);
}

PyObject* resolve_setting(PyObject*, PyObject* args)
{
    PyObject* stacks = nullptr;
    const char* key = nullptr;
    const char* property = nullptr;
    if (!PyArg_ParseTuple(args, "Oss:resolve_setting", &stacks, &key, &property))
    {
        return nullptr;
    }
    PyObject* sequence = PySequence_Fast(stacks, "stacks must be a sequence");
    if (sequence == nullptr)
    {
        return nullptr;
    }
    const std::vector<std::string> order = {"user", "quality_changes", "intent", "quality", "material", "variant", "definition_changes", "definition"};
    for (const std::string& stack_type : order)
    {
        const Py_ssize_t size = PySequence_Fast_GET_SIZE(sequence);
        for (Py_ssize_t index = 0; index < size; ++index)
        {
            PyObject* stack = PySequence_Fast_GET_ITEM(sequence, index);
            if (as_string(get_item(stack, "type")) != stack_type)
            {
                continue;
            }
            PyObject* settings = get_item(stack, "settings");
            PyObject* setting = settings != nullptr && PyDict_Check(settings) ? PyDict_GetItemString(settings, key) : nullptr;
            PyObject* value = setting != nullptr && PyDict_Check(setting) ? PyDict_GetItemString(setting, property) : nullptr;
            if (value != nullptr)
            {
                Py_INCREF(value);
                Py_DECREF(sequence);
                return value;
            }
        }
    }
    Py_DECREF(sequence);
    Py_RETURN_NONE;
}

PyObject* build_backend_plugin_payload(PyObject*, PyObject* args)
{
    PyObject* entries = nullptr;
    if (!PyArg_ParseTuple(args, "O:build_backend_plugin_payload", &entries))
    {
        return nullptr;
    }
    PyObject* sequence = PySequence_Fast(entries, "entries must be a sequence");
    if (sequence == nullptr)
    {
        return nullptr;
    }

    std::vector<PluginEntry> plugins;
    const Py_ssize_t size = PySequence_Fast_GET_SIZE(sequence);
    plugins.reserve(static_cast<std::size_t>(size));
    for (Py_ssize_t index = 0; index < size; ++index)
    {
        PyObject* entry = PySequence_Fast_GET_ITEM(sequence, index);
        PluginEntry plugin;
        plugin.id = as_string(get_item(entry, "id"));
        plugin.use = as_bool(get_item(entry, "use"));
        if (plugin.use < 0)
        {
            Py_DECREF(sequence);
            return nullptr;
        }
        plugin.slots = get_item(entry, "slots");
        plugin.address = get_item(entry, "address");
        plugin.port = as_long(get_item(entry, "port"));
        plugin.plugin_name = get_item(entry, "plugin_name");
        plugin.plugin_version = get_item(entry, "plugin_version");
        plugins.push_back(plugin);
    }
    std::sort(plugins.begin(), plugins.end(), [](const PluginEntry& left, const PluginEntry& right) { return left.id < right.id; });

    PyObject* result = PyList_New(0);
    for (const PluginEntry& plugin : plugins)
    {
        if (!plugin.use || plugin.slots == nullptr)
        {
            continue;
        }
        PyObject* slots = PySequence_Fast(plugin.slots, "slots must be a sequence");
        if (slots == nullptr)
        {
            Py_DECREF(result);
            Py_DECREF(sequence);
            return nullptr;
        }
        const Py_ssize_t slot_count = PySequence_Fast_GET_SIZE(slots);
        for (Py_ssize_t slot_index = 0; slot_index < slot_count; ++slot_index)
        {
            PyObject* payload = PyDict_New();
            PyObject* port = PyLong_FromLong(plugin.port);
            PyDict_SetItemString(payload, "id", PySequence_Fast_GET_ITEM(slots, slot_index));
            PyDict_SetItemString(payload, "address", plugin.address != nullptr ? plugin.address : Py_None);
            PyDict_SetItemString(payload, "port", port);
            PyDict_SetItemString(payload, "plugin_name", plugin.plugin_name != nullptr ? plugin.plugin_name : Py_None);
            PyDict_SetItemString(payload, "plugin_version", plugin.plugin_version != nullptr ? plugin.plugin_version : Py_None);
            Py_DECREF(port);
            PyList_Append(result, payload);
            Py_DECREF(payload);
        }
        Py_DECREF(slots);
    }
    Py_DECREF(sequence);
    return result;
}

PyObject* build_slicing_vertices(PyObject*, PyObject* args)
{
    PyObject* vertices = nullptr;
    PyObject* rot_scale = nullptr;
    PyObject* translate = nullptr;
    PyObject* indices = Py_None;
    if (!PyArg_ParseTuple(args, "OOO|O:build_slicing_vertices", &vertices, &rot_scale, &translate, &indices))
    {
        return nullptr;
    }

    PyArrayObject* vertex_array = reinterpret_cast<PyArrayObject*>(PyArray_FROM_OTF(vertices, NPY_FLOAT, NPY_ARRAY_IN_ARRAY | NPY_ARRAY_FORCECAST));
    PyArrayObject* rot_array = reinterpret_cast<PyArrayObject*>(PyArray_FROM_OTF(rot_scale, NPY_FLOAT, NPY_ARRAY_IN_ARRAY | NPY_ARRAY_FORCECAST));
    PyArrayObject* translate_array = reinterpret_cast<PyArrayObject*>(PyArray_FROM_OTF(translate, NPY_FLOAT, NPY_ARRAY_IN_ARRAY | NPY_ARRAY_FORCECAST));
    PyArrayObject* index_array = nullptr;
    if (indices != Py_None)
    {
        index_array = reinterpret_cast<PyArrayObject*>(PyArray_FROM_OTF(indices, NPY_INTP, NPY_ARRAY_IN_ARRAY));
    }
    if (vertex_array == nullptr || rot_array == nullptr || translate_array == nullptr || (indices != Py_None && index_array == nullptr))
    {
        Py_XDECREF(vertex_array);
        Py_XDECREF(rot_array);
        Py_XDECREF(translate_array);
        Py_XDECREF(index_array);
        return nullptr;
    }
    if (PyArray_NDIM(vertex_array) != 2 || PyArray_DIM(vertex_array, 1) != 3 ||
        PyArray_NDIM(rot_array) != 2 || PyArray_DIM(rot_array, 0) != 3 || PyArray_DIM(rot_array, 1) != 3 ||
        PyArray_SIZE(translate_array) != 3)
    {
        Py_DECREF(vertex_array);
        Py_DECREF(rot_array);
        Py_DECREF(translate_array);
        Py_XDECREF(index_array);
        PyErr_SetString(PyExc_ValueError, "invalid slicing vertex inputs");
        return nullptr;
    }

    const npy_intp output_rows = index_array != nullptr ? PyArray_SIZE(index_array) : PyArray_DIM(vertex_array, 0);
    npy_intp output_shape[2] = {output_rows, 3};
    PyObject* result = PyArray_SimpleNew(2, output_shape, NPY_FLOAT);
    if (result == nullptr)
    {
        Py_DECREF(vertex_array);
        Py_DECREF(rot_array);
        Py_DECREF(translate_array);
        Py_XDECREF(index_array);
        return nullptr;
    }

    const auto* vertex_data = static_cast<const float*>(PyArray_DATA(vertex_array));
    const auto* rot_data = static_cast<const float*>(PyArray_DATA(rot_array));
    const auto* translate_data = static_cast<const float*>(PyArray_DATA(translate_array));
    const auto* index_data = index_array != nullptr ? static_cast<const npy_intp*>(PyArray_DATA(index_array)) : nullptr;
    auto* output_data = static_cast<float*>(PyArray_DATA(reinterpret_cast<PyArrayObject*>(result)));
    const npy_intp vertex_columns = PyArray_DIM(vertex_array, 1);
    for (npy_intp row = 0; row < output_rows; ++row)
    {
        const npy_intp source_row = index_data != nullptr ? index_data[row] : row;
        if (source_row < 0 || source_row >= PyArray_DIM(vertex_array, 0))
        {
            Py_DECREF(result);
            Py_DECREF(vertex_array);
            Py_DECREF(rot_array);
            Py_DECREF(translate_array);
            Py_XDECREF(index_array);
            PyErr_SetString(PyExc_IndexError, "slicing vertex index out of range");
            return nullptr;
        }
        const float* source = vertex_data + source_row * vertex_columns;
        const float transformed_x = source[0] * rot_data[0] + source[1] * rot_data[3] + source[2] * rot_data[6] + translate_data[0];
        const float transformed_y = source[0] * rot_data[1] + source[1] * rot_data[4] + source[2] * rot_data[7] + translate_data[1];
        const float transformed_z = source[0] * rot_data[2] + source[1] * rot_data[5] + source[2] * rot_data[8] + translate_data[2];
        output_data[row * 3] = transformed_x;
        output_data[row * 3 + 1] = -transformed_z;
        output_data[row * 3 + 2] = transformed_y;
    }

    Py_DECREF(vertex_array);
    Py_DECREF(rot_array);
    Py_DECREF(translate_array);
    Py_XDECREF(index_array);
    return result;
}

PyObject* sort_visibility_presets(PyObject*, PyObject* args)
{
    PyObject* entries = nullptr;
    if (!PyArg_ParseTuple(args, "O:sort_visibility_presets", &entries))
    {
        return nullptr;
    }
    PyObject* sequence = PySequence_Fast(entries, "entries must be a sequence");
    if (sequence == nullptr)
    {
        return nullptr;
    }
    std::vector<PresetEntry> presets;
    const Py_ssize_t size = PySequence_Fast_GET_SIZE(sequence);
    presets.reserve(static_cast<std::size_t>(size));
    for (Py_ssize_t index = 0; index < size; ++index)
    {
        PyObject* entry = PySequence_Fast_GET_ITEM(sequence, index);
        presets.push_back({as_long(get_item(entry, "index"), index), as_long(get_item(entry, "weight")), as_string(get_item(entry, "preset_id"))});
    }
    std::sort(presets.begin(), presets.end(), [](const PresetEntry& left, const PresetEntry& right) {
        return left.weight == right.weight ? left.preset_id < right.preset_id : left.weight < right.weight;
    });
    PyObject* result = PyList_New(0);
    for (const PresetEntry& preset : presets)
    {
        PyObject* index = PyLong_FromSsize_t(preset.index);
        PyList_Append(result, index);
        Py_DECREF(index);
    }
    Py_DECREF(sequence);
    return result;
}

PyObject* plugin_api_descriptor(PyObject*, PyObject*)
{
    return Py_BuildValue("{s:s,s:O,s:O,s:s}",
                         "abi", "cura.native.plugin.v1",
                         "python_plugins_required", Py_False,
                         "legacy_python_plugins_supported", Py_True,
                         "registration", "side_by_side");
}

PyObject* bridge_event(PyObject*, PyObject* args)
{
    const char* name = nullptr;
    PyObject* payload = Py_None;
    if (!PyArg_ParseTuple(args, "s|O:bridge_event", &name, &payload))
    {
        return nullptr;
    }
    return Py_BuildValue("{s:s,s:s,s:O,s:O}", "event", name, "thread_affinity", "python_qt_main_thread", "payload", payload, "handled", Py_True);
}

PyObject* wrap_native_handle(PyObject*, PyObject* args)
{
    const char* kind = nullptr;
    PyObject* identifier = nullptr;
    if (!PyArg_ParseTuple(args, "sO:wrap_native_handle", &kind, &identifier))
    {
        return nullptr;
    }
    return Py_BuildValue("{s:s,s:O,s:s}", "kind", kind, "id", identifier, "owner", "native_core");
}

PyMethodDef methods[] = {
    {"mesh_metadata", mesh_metadata, METH_VARARGS, "Return native mesh metadata for a vertex array."},
    {"build_scene_graph", build_scene_graph, METH_VARARGS, "Build native scene hierarchy and build-plate indexes."},
    {"filter_build_plate", filter_build_plate, METH_VARARGS, "Filter visible node ids for a build plate."},
    {"summarize_preview_layers", summarize_preview_layers, METH_VARARGS, "Summarize preview layer data."},
    {"resolve_setting", resolve_setting, METH_VARARGS, "Resolve a setting from fixed Cura stack precedence."},
    {"build_backend_plugin_payload", build_backend_plugin_payload, METH_VARARGS, "Build sorted CuraEngine backend plugin payloads."},
    {"build_slicing_vertices", build_slicing_vertices, METH_VARARGS, "Build transformed and flattened CuraEngine object vertices."},
    {"sort_visibility_presets", sort_visibility_presets, METH_VARARGS, "Sort UI visibility presets by native model order."},
    {"plugin_api_descriptor", plugin_api_descriptor, METH_NOARGS, "Return the native plugin API descriptor."},
    {"bridge_event", bridge_event, METH_VARARGS, "Bridge a native event to the Python/Qt thread boundary."},
    {"wrap_native_handle", wrap_native_handle, METH_VARARGS, "Return a native-backed compatibility wrapper handle."},
    {nullptr, nullptr, 0, nullptr}
};

PyModuleDef module = {
    PyModuleDef_HEAD_INIT,
    "_cura_native_core",
    "Cura native data core",
    -1,
    methods
};
}

PyMODINIT_FUNC PyInit__cura_native_core()
{
    import_array();
    return PyModule_Create(&module);
}
