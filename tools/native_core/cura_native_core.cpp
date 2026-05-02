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
PyObject* build_extruder_settings_cache(PyObject*, PyObject* args);
PyObject* update_global_settings_for_start_gcode(PyObject*, PyObject* args);

int yield_python_thread()
{
    PyObject* job_module = PyImport_ImportModule("UM.Job");
    PyObject* job_class = job_module != nullptr ? PyObject_GetAttrString(job_module, "Job") : nullptr;
    PyObject* yield_result = job_class != nullptr ? PyObject_CallMethod(job_class, "yieldThread", nullptr) : nullptr;
    if (yield_result == nullptr)
    {
        Py_XDECREF(job_class);
        Py_XDECREF(job_module);
        return -1;
    }
    Py_DECREF(yield_result);
    Py_DECREF(job_class);
    Py_DECREF(job_module);
    return 0;
}

void destroy_network_discovery_state(PyObject* capsule)
{
    void* pointer = PyCapsule_GetPointer(capsule, NETWORK_DISCOVERY_STATE_CAPSULE);
    if (pointer == nullptr)
    {
        PyErr_Clear();
        return;
    }
    delete static_cast<NetworkDiscoveryState*>(pointer);
}

NetworkDiscoveryState* get_network_discovery_state(PyObject* capsule)
{
    return static_cast<NetworkDiscoveryState*>(PyCapsule_GetPointer(capsule, NETWORK_DISCOVERY_STATE_CAPSULE));
}

int call_python_noargs(PyObject* callable)
{
    PyObject* result = PyObject_CallNoArgs(callable);
    if (result == nullptr)
    {
        return -1;
    }
    Py_DECREF(result);
    return 0;
}

int exit_measure_context(PyObject* context_manager, PyObject* type, PyObject* value, PyObject* traceback)
{
    if (context_manager == nullptr)
    {
        return 0;
    }
    PyObject* result = PyObject_CallMethod(context_manager, "__exit__", "OOO", type, value, traceback);
    if (result == nullptr)
    {
        return -1;
    }
    Py_DECREF(result);
    return 0;
}

int run_network_discovery_start(NetworkDiscoveryState* state, PyObject* local_start, PyObject* cloud_start)
{
    if (state->started || !state->start_requested)
    {
        return 0;
    }

    state->started = true;

    PyObject* profiler_module = PyImport_ImportModule("cura.PerformanceProfiler");
    if (profiler_module == nullptr)
    {
        return -1;
    }
    PyObject* measure = PyObject_GetAttrString(profiler_module, "measure");
    Py_DECREF(profiler_module);
    if (measure == nullptr)
    {
        return -1;
    }

    PyObject* context_manager = PyObject_CallFunction(measure, "s", "network_discovery.deferred_start");
    Py_DECREF(measure);
    if (context_manager == nullptr)
    {
        return -1;
    }

    PyObject* enter_result = PyObject_CallMethod(context_manager, "__enter__", nullptr);
    if (enter_result == nullptr)
    {
        Py_DECREF(context_manager);
        return -1;
    }
    Py_DECREF(enter_result);

    if (call_python_noargs(local_start) != 0 || call_python_noargs(cloud_start) != 0)
    {
        PyObject* type = nullptr;
        PyObject* value = nullptr;
        PyObject* traceback = nullptr;
        PyErr_Fetch(&type, &value, &traceback);
        exit_measure_context(context_manager,
                             type != nullptr ? type : Py_None,
                             value != nullptr ? value : Py_None,
                             traceback != nullptr ? traceback : Py_None);
        Py_DECREF(context_manager);
        PyErr_Restore(type, value, traceback);
        return -1;
    }

    const int exit_result = exit_measure_context(context_manager, Py_None, Py_None, Py_None);
    Py_DECREF(context_manager);
    return exit_result;
}

PyObject* import_attr(const char* module_name, const char* attr_name)
{
    PyObject* module = PyImport_ImportModule(module_name);
    if (module == nullptr)
    {
        return nullptr;
    }
    PyObject* attribute = PyObject_GetAttrString(module, attr_name);
    Py_DECREF(module);
    return attribute;
}

int call_logger_log(const char* level, const char* message)
{
    PyObject* logger = import_attr("UM.Logger", "Logger");
    if (logger == nullptr)
    {
        return -1;
    }
    PyObject* result = PyObject_CallMethod(logger, "log", "ss", level, message);
    Py_DECREF(logger);
    if (result == nullptr)
    {
        return -1;
    }
    Py_DECREF(result);
    return 0;
}

int call_logger_log(const char* level, const char* message, PyObject* arg0)
{
    PyObject* logger = import_attr("UM.Logger", "Logger");
    if (logger == nullptr)
    {
        return -1;
    }
    PyObject* result = PyObject_CallMethod(logger, "log", "ssO", level, message, arg0);
    Py_DECREF(logger);
    if (result == nullptr)
    {
        return -1;
    }
    Py_DECREF(result);
    return 0;
}

int call_logger_log(const char* level, const char* message, PyObject* arg0, PyObject* arg1)
{
    PyObject* logger = import_attr("UM.Logger", "Logger");
    if (logger == nullptr)
    {
        return -1;
    }
    PyObject* result = PyObject_CallMethod(logger, "log", "ssOO", level, message, arg0, arg1);
    Py_DECREF(logger);
    if (result == nullptr)
    {
        return -1;
    }
    Py_DECREF(result);
    return 0;
}

PyObject* get_start_job_result_value(const char* result_name)
{
    PyObject* result_type = import_attr("plugins.CuraEngineBackend.StartSliceJob", "StartJobResult");
    if (result_type == nullptr)
    {
        return nullptr;
    }
    PyObject* result_value = PyObject_GetAttrString(result_type, result_name);
    Py_DECREF(result_type);
    return result_value;
}

int set_start_job_result(PyObject* job, const char* result_name)
{
    PyObject* result_value = get_start_job_result_value(result_name);
    if (result_value == nullptr)
    {
        return -1;
    }
    PyObject* result = PyObject_CallMethod(job, "setResult", "O", result_value);
    Py_DECREF(result_value);
    if (result == nullptr)
    {
        return -1;
    }
    Py_DECREF(result);
    return 0;
}

PyObject* get_backend_state_value(const char* state_name)
{
    PyObject* backend_state_type = import_attr("UM.Backend.Backend", "BackendState");
    if (backend_state_type == nullptr)
    {
        return nullptr;
    }
    PyObject* state_value = PyObject_GetAttrString(backend_state_type, state_name);
    Py_DECREF(backend_state_type);
    return state_value;
}

int set_backend_state(PyObject* backend, const char* state_name)
{
    PyObject* state_value = get_backend_state_value(state_name);
    if (state_value == nullptr)
    {
        return -1;
    }
    PyObject* result = PyObject_CallMethod(backend, "setState", "O", state_value);
    Py_DECREF(state_value);
    if (result == nullptr)
    {
        return -1;
    }
    Py_DECREF(result);
    return 0;
}

int emit_signal_with_arg(PyObject* signal, PyObject* argument)
{
    PyObject* result = PyObject_CallMethod(signal, "emit", "O", argument);
    if (result == nullptr)
    {
        return -1;
    }
    Py_DECREF(result);
    return 0;
}

int emit_backend_error(PyObject* backend, PyObject* job)
{
    PyObject* signal = PyObject_GetAttrString(backend, "backendError");
    if (signal == nullptr)
    {
        return -1;
    }
    const int result = emit_signal_with_arg(signal, job);
    Py_DECREF(signal);
    return result;
}

PyObject* create_catalog_text(const char* context, const char* text)
{
    PyObject* catalog = import_attr("plugins.CuraEngineBackend.CuraEngineBackend", "catalog");
    if (catalog == nullptr)
    {
        return nullptr;
    }
    PyObject* result = PyObject_CallMethod(catalog, "i18nc", "ss", context, text);
    Py_DECREF(catalog);
    return result;
}

PyObject* format_text_positional(PyObject* template_text, const char* value)
{
    if (template_text == nullptr)
    {
        return nullptr;
    }
    return PyObject_CallMethod(template_text, "format", "s", value);
}

PyObject* format_text_named(PyObject* template_text, const char* key, const char* value)
{
    if (template_text == nullptr)
    {
        return nullptr;
    }
    PyObject* format_method = PyObject_GetAttrString(template_text, "format");
    PyObject* args = format_method != nullptr ? PyTuple_New(0) : nullptr;
    PyObject* kwargs = args != nullptr ? PyDict_New() : nullptr;
    PyObject* text_value = kwargs != nullptr ? PyUnicode_FromString(value) : nullptr;
    if (format_method == nullptr || args == nullptr || kwargs == nullptr || text_value == nullptr ||
        PyDict_SetItemString(kwargs, key, text_value) < 0)
    {
        Py_XDECREF(format_method);
        Py_XDECREF(args);
        Py_XDECREF(kwargs);
        Py_XDECREF(text_value);
        return nullptr;
    }
    Py_DECREF(text_value);
    PyObject* result = PyObject_Call(format_method, args, kwargs);
    Py_DECREF(format_method);
    Py_DECREF(args);
    Py_DECREF(kwargs);
    return result;
}

PyObject* create_warning_message(PyObject* text, PyObject* title)
{
    PyObject* message_type_container = import_attr("UM.Message", "Message");
    if (message_type_container == nullptr)
    {
        return nullptr;
    }
    PyObject* message_type = PyObject_GetAttrString(message_type_container, "MessageType");
    PyObject* warning_type = message_type != nullptr ? PyObject_GetAttrString(message_type, "WARNING") : nullptr;
    if (warning_type == nullptr)
    {
        Py_XDECREF(message_type);
        Py_DECREF(message_type_container);
        return nullptr;
    }
    PyObject* args = PyTuple_New(0);
    PyObject* kwargs = args != nullptr ? PyDict_New() : nullptr;
    if (args == nullptr || kwargs == nullptr ||
        PyDict_SetItemString(kwargs, "text", text) < 0 ||
        PyDict_SetItemString(kwargs, "title", title) < 0 ||
        PyDict_SetItemString(kwargs, "message_type", warning_type) < 0)
    {
        Py_XDECREF(args);
        Py_XDECREF(kwargs);
        Py_DECREF(warning_type);
        Py_XDECREF(message_type);
        Py_DECREF(message_type_container);
        return nullptr;
    }
    PyObject* message = PyObject_Call(message_type_container, args, kwargs);
    Py_DECREF(args);
    Py_DECREF(kwargs);
    Py_DECREF(warning_type);
    Py_XDECREF(message_type);
    Py_DECREF(message_type_container);
    return message;
}

int show_backend_message(PyObject* backend, PyObject* message)
{
    if (PyObject_SetAttrString(backend, "_error_message", message) != 0)
    {
        return -1;
    }
    PyObject* result = PyObject_CallMethod(message, "show", nullptr);
    if (result == nullptr)
    {
        return -1;
    }
    Py_DECREF(result);
    return 0;
}

int add_message_action(PyObject* message, const char* action_id, PyObject* name, const char* icon, PyObject* description)
{
    PyObject* result = PyObject_CallMethod(message, "addAction", "sOsO", action_id, name, icon, description);
    if (result == nullptr)
    {
        return -1;
    }
    Py_DECREF(result);
    return 0;
}

int connect_message_action(PyObject* message, PyObject* callback)
{
    PyObject* action_triggered = PyObject_GetAttrString(message, "actionTriggered");
    if (action_triggered == nullptr)
    {
        return -1;
    }
    PyObject* result = PyObject_CallMethod(action_triggered, "connect", "O", callback);
    Py_DECREF(action_triggered);
    if (result == nullptr)
    {
        return -1;
    }
    Py_DECREF(result);
    return 0;
}

int start_process_sliced_layers_job_internal(PyObject* backend, PyObject* build_plate_number)
{
    PyObject* stored_optimized_layer_data = PyObject_GetAttrString(backend, "_stored_optimized_layer_data");
    PyObject* layers = stored_optimized_layer_data != nullptr ? PyObject_GetItem(stored_optimized_layer_data, build_plate_number) : nullptr;
    Py_XDECREF(stored_optimized_layer_data);
    if (layers == nullptr)
    {
        return -1;
    }

    PyObject* process_layers_job_type = import_attr("plugins.CuraEngineBackend.CuraEngineBackend", "ProcessSlicedLayersJob");
    PyObject* process_layers_job = process_layers_job_type != nullptr ? PyObject_CallFunctionObjArgs(process_layers_job_type, layers, nullptr) : nullptr;
    Py_DECREF(layers);
    Py_XDECREF(process_layers_job_type);
    if (process_layers_job == nullptr)
    {
        return -1;
    }

    if (PyObject_SetAttrString(backend, "_process_layers_job", process_layers_job) != 0)
    {
        Py_DECREF(process_layers_job);
        return -1;
    }

    PyObject* set_build_plate_result = PyObject_CallMethod(process_layers_job, "setBuildPlate", "O", build_plate_number);
    PyObject* finished_signal = PyObject_GetAttrString(process_layers_job, "finished");
    PyObject* callback = PyObject_GetAttrString(backend, "_onProcessLayersFinished");
    PyObject* connect_result = (finished_signal != nullptr && callback != nullptr) ? PyObject_CallMethod(finished_signal, "connect", "O", callback) : nullptr;
    PyObject* start_result = connect_result != nullptr ? PyObject_CallMethod(process_layers_job, "start", nullptr) : nullptr;
    Py_XDECREF(set_build_plate_result);
    Py_XDECREF(finished_signal);
    Py_XDECREF(callback);
    Py_XDECREF(connect_result);
    Py_DECREF(process_layers_job);
    if (set_build_plate_result == nullptr || connect_result == nullptr || start_result == nullptr)
    {
        Py_XDECREF(start_result);
        PyObject_SetAttrString(backend, "_process_layers_job", Py_None);
        return -1;
    }
    Py_DECREF(start_result);
    return 0;
}

int hide_process_layers_progress_message(PyObject* job)
{
    PyObject* progress_message = PyObject_GetAttrString(job, "_progress_message");
    if (progress_message == nullptr || progress_message == Py_None)
    {
        Py_XDECREF(progress_message);
        return 0;
    }
    PyObject* hide_result = PyObject_CallMethod(progress_message, "hide", nullptr);
    Py_DECREF(progress_message);
    if (hide_result == nullptr)
    {
        return -1;
    }
    Py_DECREF(hide_result);
    return 0;
}

int show_process_layers_progress_message(PyObject* job)
{
    PyObject* progress_message = PyObject_GetAttrString(job, "_progress_message");
    if (progress_message == nullptr || progress_message == Py_None)
    {
        Py_XDECREF(progress_message);
        return 0;
    }
    PyObject* show_result = PyObject_CallMethod(progress_message, "show", nullptr);
    Py_DECREF(progress_message);
    if (show_result == nullptr)
    {
        return -1;
    }
    Py_DECREF(show_result);
    return 0;
}

int set_process_layers_progress(PyObject* job, double progress)
{
    PyObject* progress_message = PyObject_GetAttrString(job, "_progress_message");
    if (progress_message == nullptr || progress_message == Py_None)
    {
        Py_XDECREF(progress_message);
        return 0;
    }
    PyObject* result = PyObject_CallMethod(progress_message, "setProgress", "d", progress);
    Py_DECREF(progress_message);
    if (result == nullptr)
    {
        return -1;
    }
    Py_DECREF(result);
    return 0;
}

int process_layers_abort_requested(PyObject* job, bool* abort_requested)
{
    PyObject* abort_object = PyObject_GetAttrString(job, "_abort_requested");
    const int is_abort_requested = abort_object != nullptr ? PyObject_IsTrue(abort_object) : -1;
    Py_XDECREF(abort_object);
    if (is_abort_requested < 0)
    {
        return -1;
    }
    *abort_requested = is_abort_requested != 0;
    return 0;
}

PyObject* create_float32_array_from_buffer(PyObject* buffer_source, npy_intp row_count, npy_intp column_count)
{
    Py_buffer view;
    if (PyObject_GetBuffer(buffer_source, &view, PyBUF_CONTIG_RO) != 0)
    {
        return nullptr;
    }
    const Py_ssize_t expected_size = static_cast<Py_ssize_t>(row_count * column_count * static_cast<npy_intp>(sizeof(float)));
    if (view.len != expected_size)
    {
        PyErr_SetString(PyExc_ValueError, "buffer size does not match expected float32 array shape");
        PyBuffer_Release(&view);
        return nullptr;
    }
    npy_intp dims[2] = { row_count, column_count };
    PyObject* array = PyArray_SimpleNew(2, dims, NPY_FLOAT32);
    if (array == nullptr)
    {
        PyBuffer_Release(&view);
        return nullptr;
    }
    std::memcpy(PyArray_DATA(reinterpret_cast<PyArrayObject*>(array)), view.buf, static_cast<size_t>(view.len));
    PyBuffer_Release(&view);
    return array;
}

PyObject* create_uint8_array_from_buffer(PyObject* buffer_source, npy_intp row_count)
{
    Py_buffer view;
    if (PyObject_GetBuffer(buffer_source, &view, PyBUF_CONTIG_RO) != 0)
    {
        return nullptr;
    }
    if (view.len != row_count)
    {
        PyErr_SetString(PyExc_ValueError, "buffer size does not match expected uint8 array shape");
        PyBuffer_Release(&view);
        return nullptr;
    }
    npy_intp dims[2] = { row_count, 1 };
    PyObject* array = PyArray_SimpleNew(2, dims, NPY_UINT8);
    if (array == nullptr)
    {
        PyBuffer_Release(&view);
        return nullptr;
    }
    std::memcpy(PyArray_DATA(reinterpret_cast<PyArrayObject*>(array)), view.buf, static_cast<size_t>(view.len));
    PyBuffer_Release(&view);
    return array;
}

PyObject* create_points_array_from_buffer(PyObject* buffer_source, long point_type, double layer_height)
{
    Py_buffer view;
    if (PyObject_GetBuffer(buffer_source, &view, PyBUF_CONTIG_RO) != 0)
    {
        return nullptr;
    }
    if ((view.len % static_cast<Py_ssize_t>(sizeof(float))) != 0)
    {
        PyErr_SetString(PyExc_ValueError, "points buffer is not a multiple of float32");
        PyBuffer_Release(&view);
        return nullptr;
    }

    const Py_ssize_t float_count = view.len / static_cast<Py_ssize_t>(sizeof(float));
    const Py_ssize_t stride = point_type == 0 ? 2 : 3;
    if (stride <= 0 || (float_count % stride) != 0)
    {
        PyErr_SetString(PyExc_ValueError, "points buffer size does not match the polygon point type");
        PyBuffer_Release(&view);
        return nullptr;
    }

    const npy_intp point_count = static_cast<npy_intp>(float_count / stride);
    npy_intp dims[2] = { point_count, 3 };
    PyObject* array = PyArray_SimpleNew(2, dims, NPY_FLOAT32);
    if (array == nullptr)
    {
        PyBuffer_Release(&view);
        return nullptr;
    }

    auto* output = reinterpret_cast<float*>(PyArray_DATA(reinterpret_cast<PyArrayObject*>(array)));
    const auto* input = reinterpret_cast<const float*>(view.buf);
    for (npy_intp point_index = 0; point_index < point_count; ++point_index)
    {
        if (point_type == 0)
        {
            output[point_index * 3] = input[point_index * 2];
            output[point_index * 3 + 1] = static_cast<float>(layer_height / 1000.0);
            output[point_index * 3 + 2] = -input[point_index * 2 + 1];
        }
        else
        {
            output[point_index * 3] = input[point_index * 3];
            output[point_index * 3 + 1] = input[point_index * 3 + 2];
            output[point_index * 3 + 2] = -input[point_index * 3 + 1];
        }
    }
    PyBuffer_Release(&view);
    return array;
}

int append_polygon_to_layer(PyObject* layer_object, PyObject* polygon_object)
{
    PyObject* polygons = PyObject_GetAttrString(layer_object, "polygons");
    PyObject* append_result = polygons != nullptr ? PyObject_CallMethod(polygons, "append", "O", polygon_object) : nullptr;
    Py_XDECREF(polygons);
    if (append_result == nullptr)
    {
        return -1;
    }
    Py_DECREF(append_result);
    return 0;
}

bool parse_html_color_component(const std::string& color_code, size_t offset, float* value)
{
    if (offset + 2 > color_code.size())
    {
        return false;
    }
    const int high = std::isdigit(static_cast<unsigned char>(color_code[offset]))
        ? color_code[offset] - '0'
        : std::tolower(static_cast<unsigned char>(color_code[offset])) - 'a' + 10;
    const int low = std::isdigit(static_cast<unsigned char>(color_code[offset + 1]))
        ? color_code[offset + 1] - '0'
        : std::tolower(static_cast<unsigned char>(color_code[offset + 1])) - 'a' + 10;
    if (high < 0 || high > 15 || low < 0 || low > 15)
    {
        return false;
    }
    *value = static_cast<float>((high * 16 + low) / 255.0);
    return true;
}

std::array<float, 4> color_code_to_rgba(const std::string& color_code)
{
    if (color_code.size() != 7 || color_code[0] != '#')
    {
        return {0.0f, 0.0f, 0.0f, 1.0f};
    }
    std::array<float, 4> rgba = {0.0f, 0.0f, 0.0f, 1.0f};
    if (!parse_html_color_component(color_code, 1, &rgba[0]) ||
        !parse_html_color_component(color_code, 3, &rgba[1]) ||
        !parse_html_color_component(color_code, 5, &rgba[2]))
    {
        return {0.0f, 0.0f, 0.0f, 1.0f};
    }
    return rgba;
}

constexpr int kMoveUnretractedType = 8;
constexpr int kMoveRetractedType = 9;
constexpr int kMoveWhileRetractingType = 12;
constexpr int kMoveWhileUnretractingType = 13;

bool is_move_line_type(int line_type)
{
    return line_type == kMoveUnretractedType ||
        line_type == kMoveRetractedType ||
        line_type == kMoveWhileRetractingType ||
        line_type == kMoveWhileUnretractingType;
}

PyObject* build_layer_data_internal(PyObject* builder, PyObject* material_color_map, double line_type_brightness)
{
    PyObject* layers_mapping = PyObject_CallMethod(builder, "getLayers", nullptr);
    PyObject* layer_keys = layers_mapping != nullptr ? PyMapping_Keys(layers_mapping) : nullptr;
    if (layers_mapping == nullptr || layer_keys == nullptr || PyList_Sort(layer_keys) != 0)
    {
        Py_XDECREF(layer_keys);
        Py_XDECREF(layers_mapping);
        return nullptr;
    }

    PyObject* material_color_array = PyArray_FROM_OTF(material_color_map, NPY_FLOAT32, NPY_ARRAY_IN_ARRAY);
    if (material_color_array == nullptr ||
        PyArray_NDIM(reinterpret_cast<PyArrayObject*>(material_color_array)) != 2 ||
        PyArray_DIMS(reinterpret_cast<PyArrayObject*>(material_color_array))[1] != 4)
    {
        if (material_color_array != nullptr && !PyErr_Occurred())
        {
            PyErr_SetString(PyExc_ValueError, "material_color_map must be a float32 array with shape (n, 4)");
        }
        Py_XDECREF(material_color_array);
        Py_DECREF(layer_keys);
        Py_DECREF(layers_mapping);
        return nullptr;
    }

    npy_intp vertex_count = 0;
    npy_intp index_count = 0;
    const Py_ssize_t layer_count = PyList_GET_SIZE(layer_keys);
    for (Py_ssize_t layer_index = 0; layer_index < layer_count; ++layer_index)
    {
        PyObject* layer_key = PyList_GET_ITEM(layer_keys, layer_index);
        PyObject* layer_object = PyObject_GetItem(layers_mapping, layer_key);
        PyObject* polygons = layer_object != nullptr ? PyObject_GetAttrString(layer_object, "polygons") : nullptr;
        PyObject* polygon_sequence = polygons != nullptr ? PySequence_Fast(polygons, "layer polygons must be a sequence") : nullptr;
        Py_XDECREF(polygons);
        if (layer_object == nullptr || polygon_sequence == nullptr)
        {
            Py_XDECREF(polygon_sequence);
            Py_XDECREF(layer_object);
            Py_DECREF(material_color_array);
            Py_DECREF(layer_keys);
            Py_DECREF(layers_mapping);
            return nullptr;
        }

        const Py_ssize_t polygon_count = PySequence_Fast_GET_SIZE(polygon_sequence);
        for (Py_ssize_t polygon_index = 0; polygon_index < polygon_count; ++polygon_index)
        {
            PyObject* polygon = PySequence_Fast_GET_ITEM(polygon_sequence, polygon_index);
            PyObject* types_object = PyObject_GetAttrString(polygon, "types");
            PyObject* types_array = types_object != nullptr ? PyArray_FROM_OTF(types_object, NPY_INT32, NPY_ARRAY_IN_ARRAY) : nullptr;
            Py_XDECREF(types_object);
            if (types_array == nullptr)
            {
                Py_DECREF(polygon_sequence);
                Py_DECREF(layer_object);
                Py_DECREF(material_color_array);
                Py_DECREF(layer_keys);
                Py_DECREF(layers_mapping);
                return nullptr;
            }

            const npy_intp type_count = PyArray_SIZE(reinterpret_cast<PyArrayObject*>(types_array));
            const auto* types_data = reinterpret_cast<const int32_t*>(PyArray_DATA(reinterpret_cast<PyArrayObject*>(types_array)));
            if (type_count > 0)
            {
                vertex_count += type_count + 1;
                index_count += type_count;
            }
            for (npy_intp type_index = 1; type_index < type_count; ++type_index)
            {
                if (types_data[type_index] != types_data[type_index - 1])
                {
                    ++vertex_count;
                }
            }
            Py_DECREF(types_array);
        }

        Py_DECREF(polygon_sequence);
        Py_DECREF(layer_object);
    }

    npy_intp vertex_dims[2] = { vertex_count, 3 };
    npy_intp line_dimension_dims[2] = { vertex_count, 2 };
    npy_intp color_dims[2] = { vertex_count, 4 };
    npy_intp index_dims[1] = { index_count * 2 };
    npy_intp scalar_dims[1] = { vertex_count };
    PyObject* vertices = PyArray_SimpleNew(2, vertex_dims, NPY_FLOAT32);
    PyObject* line_dimensions = PyArray_SimpleNew(2, line_dimension_dims, NPY_FLOAT32);
    PyObject* colors = PyArray_SimpleNew(2, color_dims, NPY_FLOAT32);
    PyObject* indices = PyArray_SimpleNew(1, index_dims, NPY_INT32);
    PyObject* feedrates = PyArray_SimpleNew(1, scalar_dims, NPY_FLOAT32);
    PyObject* extruders = PyArray_SimpleNew(1, scalar_dims, NPY_FLOAT32);
    PyObject* line_types = PyArray_SimpleNew(1, scalar_dims, NPY_FLOAT32);
    PyObject* material_colors = PyArray_ZEROS(2, color_dims, NPY_FLOAT32, 0);
    PyObject* element_counts = PyDict_New();
    if (vertices == nullptr || line_dimensions == nullptr || colors == nullptr || indices == nullptr ||
        feedrates == nullptr || extruders == nullptr || line_types == nullptr || material_colors == nullptr ||
        element_counts == nullptr)
    {
        Py_XDECREF(vertices);
        Py_XDECREF(line_dimensions);
        Py_XDECREF(colors);
        Py_XDECREF(indices);
        Py_XDECREF(feedrates);
        Py_XDECREF(extruders);
        Py_XDECREF(line_types);
        Py_XDECREF(material_colors);
        Py_XDECREF(element_counts);
        Py_DECREF(material_color_array);
        Py_DECREF(layer_keys);
        Py_DECREF(layers_mapping);
        return nullptr;
    }

    auto* vertices_data = reinterpret_cast<float*>(PyArray_DATA(reinterpret_cast<PyArrayObject*>(vertices)));
    auto* line_dimensions_data = reinterpret_cast<float*>(PyArray_DATA(reinterpret_cast<PyArrayObject*>(line_dimensions)));
    auto* colors_data = reinterpret_cast<float*>(PyArray_DATA(reinterpret_cast<PyArrayObject*>(colors)));
    auto* indices_data = reinterpret_cast<int32_t*>(PyArray_DATA(reinterpret_cast<PyArrayObject*>(indices)));
    auto* feedrates_data = reinterpret_cast<float*>(PyArray_DATA(reinterpret_cast<PyArrayObject*>(feedrates)));
    auto* extruders_data = reinterpret_cast<float*>(PyArray_DATA(reinterpret_cast<PyArrayObject*>(extruders)));
    auto* line_types_data = reinterpret_cast<float*>(PyArray_DATA(reinterpret_cast<PyArrayObject*>(line_types)));
    auto* material_colors_data = reinterpret_cast<float*>(PyArray_DATA(reinterpret_cast<PyArrayObject*>(material_colors)));
    const auto* material_color_data = reinterpret_cast<const float*>(PyArray_DATA(reinterpret_cast<PyArrayObject*>(material_color_array)));
    const npy_intp material_color_rows = PyArray_DIMS(reinterpret_cast<PyArrayObject*>(material_color_array))[0];

    npy_intp current_vertex = 0;
    npy_intp current_index = 0;
    for (Py_ssize_t layer_index = 0; layer_index < layer_count; ++layer_index)
    {
        PyObject* layer_key = PyList_GET_ITEM(layer_keys, layer_index);
        PyObject* layer_object = PyObject_GetItem(layers_mapping, layer_key);
        PyObject* polygons = layer_object != nullptr ? PyObject_GetAttrString(layer_object, "polygons") : nullptr;
        PyObject* polygon_sequence = polygons != nullptr ? PySequence_Fast(polygons, "layer polygons must be a sequence") : nullptr;
        Py_XDECREF(polygons);
        if (layer_object == nullptr || polygon_sequence == nullptr)
        {
            Py_XDECREF(polygon_sequence);
            Py_XDECREF(layer_object);
            Py_DECREF(element_counts);
            Py_DECREF(material_colors);
            Py_DECREF(line_types);
            Py_DECREF(extruders);
            Py_DECREF(feedrates);
            Py_DECREF(indices);
            Py_DECREF(colors);
            Py_DECREF(line_dimensions);
            Py_DECREF(vertices);
            Py_DECREF(material_color_array);
            Py_DECREF(layer_keys);
            Py_DECREF(layers_mapping);
            return nullptr;
        }

        long layer_element_count = 0;
        const Py_ssize_t polygon_count = PySequence_Fast_GET_SIZE(polygon_sequence);
        for (Py_ssize_t polygon_index = 0; polygon_index < polygon_count; ++polygon_index)
        {
            PyObject* polygon = PySequence_Fast_GET_ITEM(polygon_sequence, polygon_index);
            PyObject* types_object = PyObject_GetAttrString(polygon, "types");
            PyObject* points_object = PyObject_GetAttrString(polygon, "data");
            PyObject* line_widths_object = PyObject_GetAttrString(polygon, "lineWidths");
            PyObject* line_thicknesses_object = PyObject_GetAttrString(polygon, "lineThicknesses");
            PyObject* line_feedrates_object = PyObject_GetAttrString(polygon, "lineFeedrates");
            PyObject* extruder_object = PyObject_GetAttrString(polygon, "extruder");
            PyObject* colors_object = PyObject_CallMethod(polygon, "getColors", nullptr);
            PyObject* types_array = types_object != nullptr ? PyArray_FROM_OTF(types_object, NPY_INT32, NPY_ARRAY_IN_ARRAY) : nullptr;
            PyObject* points_array = points_object != nullptr ? PyArray_FROM_OTF(points_object, NPY_FLOAT32, NPY_ARRAY_IN_ARRAY) : nullptr;
            PyObject* line_widths_array = line_widths_object != nullptr ? PyArray_FROM_OTF(line_widths_object, NPY_FLOAT32, NPY_ARRAY_IN_ARRAY) : nullptr;
            PyObject* line_thicknesses_array = line_thicknesses_object != nullptr ? PyArray_FROM_OTF(line_thicknesses_object, NPY_FLOAT32, NPY_ARRAY_IN_ARRAY) : nullptr;
            PyObject* line_feedrates_array = line_feedrates_object != nullptr ? PyArray_FROM_OTF(line_feedrates_object, NPY_FLOAT32, NPY_ARRAY_IN_ARRAY) : nullptr;
            PyObject* colors_array = colors_object != nullptr ? PyArray_FROM_OTF(colors_object, NPY_FLOAT32, NPY_ARRAY_IN_ARRAY) : nullptr;
            Py_XDECREF(types_object);
            Py_XDECREF(points_object);
            Py_XDECREF(line_widths_object);
            Py_XDECREF(line_thicknesses_object);
            Py_XDECREF(line_feedrates_object);
            Py_XDECREF(colors_object);
            const long extruder = extruder_object != nullptr ? PyLong_AsLong(extruder_object) : 0;
            Py_XDECREF(extruder_object);
            if (types_array == nullptr || points_array == nullptr || line_widths_array == nullptr ||
                line_thicknesses_array == nullptr || line_feedrates_array == nullptr || colors_array == nullptr ||
                PyErr_Occurred())
            {
                Py_XDECREF(types_array);
                Py_XDECREF(points_array);
                Py_XDECREF(line_widths_array);
                Py_XDECREF(line_thicknesses_array);
                Py_XDECREF(line_feedrates_array);
                Py_XDECREF(colors_array);
                Py_DECREF(polygon_sequence);
                Py_DECREF(layer_object);
                Py_DECREF(element_counts);
                Py_DECREF(material_colors);
                Py_DECREF(line_types);
                Py_DECREF(extruders);
                Py_DECREF(feedrates);
                Py_DECREF(indices);
                Py_DECREF(colors);
                Py_DECREF(line_dimensions);
                Py_DECREF(vertices);
                Py_DECREF(material_color_array);
                Py_DECREF(layer_keys);
                Py_DECREF(layers_mapping);
                return nullptr;
            }

            const npy_intp type_count = PyArray_SIZE(reinterpret_cast<PyArrayObject*>(types_array));
            const npy_intp point_count = PyArray_SIZE(reinterpret_cast<PyArrayObject*>(points_array)) / 3;
            const npy_intp line_width_count = PyArray_SIZE(reinterpret_cast<PyArrayObject*>(line_widths_array));
            const npy_intp line_thickness_count = PyArray_SIZE(reinterpret_cast<PyArrayObject*>(line_thicknesses_array));
            const npy_intp line_feedrate_count = PyArray_SIZE(reinterpret_cast<PyArrayObject*>(line_feedrates_array));
            const npy_intp color_count = PyArray_SIZE(reinterpret_cast<PyArrayObject*>(colors_array)) / 4;
            if (point_count < type_count + 1 || line_width_count != type_count || line_thickness_count != type_count ||
                line_feedrate_count != type_count || color_count != type_count)
            {
                PyErr_SetString(PyExc_ValueError, "LayerPolygon arrays are inconsistent");
                Py_DECREF(types_array);
                Py_DECREF(points_array);
                Py_DECREF(line_widths_array);
                Py_DECREF(line_thicknesses_array);
                Py_DECREF(line_feedrates_array);
                Py_DECREF(colors_array);
                Py_DECREF(polygon_sequence);
                Py_DECREF(layer_object);
                Py_DECREF(element_counts);
                Py_DECREF(material_colors);
                Py_DECREF(line_types);
                Py_DECREF(extruders);
                Py_DECREF(feedrates);
                Py_DECREF(indices);
                Py_DECREF(colors);
                Py_DECREF(line_dimensions);
                Py_DECREF(vertices);
                Py_DECREF(material_color_array);
                Py_DECREF(layer_keys);
                Py_DECREF(layers_mapping);
                return nullptr;
            }

            const auto* types_data = reinterpret_cast<const int32_t*>(PyArray_DATA(reinterpret_cast<PyArrayObject*>(types_array)));
            const auto* points_data = reinterpret_cast<const float*>(PyArray_DATA(reinterpret_cast<PyArrayObject*>(points_array)));
            const auto* line_widths_data = reinterpret_cast<const float*>(PyArray_DATA(reinterpret_cast<PyArrayObject*>(line_widths_array)));
            const auto* line_thicknesses_data = reinterpret_cast<const float*>(PyArray_DATA(reinterpret_cast<PyArrayObject*>(line_thicknesses_array)));
            const auto* line_feedrates_data = reinterpret_cast<const float*>(PyArray_DATA(reinterpret_cast<PyArrayObject*>(line_feedrates_array)));
            const auto* polygon_colors_data = reinterpret_cast<const float*>(PyArray_DATA(reinterpret_cast<PyArrayObject*>(colors_array)));

            for (npy_intp type_index = 0; type_index < type_count; ++type_index)
            {
                const int line_type = types_data[type_index];
                const float* color = polygon_colors_data + type_index * 4;
                const float line_width = line_widths_data[type_index];
                const float line_thickness = line_thicknesses_data[type_index];
                const float line_feedrate = line_feedrates_data[type_index];

                npy_intp start_vertex = current_vertex > 0 ? current_vertex - 1 : 0;
                if (type_index == 0 || line_type != types_data[type_index - 1])
                {
                    start_vertex = current_vertex;
                    const float* point = points_data + type_index * 3;
                    vertices_data[current_vertex * 3] = point[0];
                    vertices_data[current_vertex * 3 + 1] = point[1];
                    vertices_data[current_vertex * 3 + 2] = point[2];
                    line_dimensions_data[current_vertex * 2] = line_width;
                    line_dimensions_data[current_vertex * 2 + 1] = line_thickness;
                    colors_data[current_vertex * 4] = color[0] * static_cast<float>(line_type_brightness);
                    colors_data[current_vertex * 4 + 1] = color[1] * static_cast<float>(line_type_brightness);
                    colors_data[current_vertex * 4 + 2] = color[2] * static_cast<float>(line_type_brightness);
                    colors_data[current_vertex * 4 + 3] = color[3];
                    feedrates_data[current_vertex] = line_feedrate;
                    extruders_data[current_vertex] = static_cast<float>(extruder);
                    line_types_data[current_vertex] = static_cast<float>(line_type);
                    ++current_vertex;
                }

                const float* end_point = points_data + (type_index + 1) * 3;
                vertices_data[current_vertex * 3] = end_point[0];
                vertices_data[current_vertex * 3 + 1] = end_point[1];
                vertices_data[current_vertex * 3 + 2] = end_point[2];
                line_dimensions_data[current_vertex * 2] = line_width;
                line_dimensions_data[current_vertex * 2 + 1] = line_thickness;
                colors_data[current_vertex * 4] = color[0] * static_cast<float>(line_type_brightness);
                colors_data[current_vertex * 4 + 1] = color[1] * static_cast<float>(line_type_brightness);
                colors_data[current_vertex * 4 + 2] = color[2] * static_cast<float>(line_type_brightness);
                colors_data[current_vertex * 4 + 3] = color[3];
                feedrates_data[current_vertex] = line_feedrate;
                extruders_data[current_vertex] = static_cast<float>(extruder);
                line_types_data[current_vertex] = static_cast<float>(line_type);
                indices_data[current_index * 2] = static_cast<int32_t>(start_vertex);
                indices_data[current_index * 2 + 1] = static_cast<int32_t>(current_vertex);
                ++current_vertex;
                ++current_index;
            }

            layer_element_count += static_cast<long>(type_count * 2);
            Py_DECREF(types_array);
            Py_DECREF(points_array);
            Py_DECREF(line_widths_array);
            Py_DECREF(line_thicknesses_array);
            Py_DECREF(line_feedrates_array);
            Py_DECREF(colors_array);
        }

        PyObject* layer_element_count_object = PyLong_FromLong(layer_element_count);
        if (layer_element_count_object == nullptr || PyDict_SetItem(element_counts, layer_key, layer_element_count_object) != 0 ||
            PyObject_SetAttrString(layer_object, "_element_count", layer_element_count_object) != 0)
        {
            Py_XDECREF(layer_element_count_object);
            Py_DECREF(polygon_sequence);
            Py_DECREF(layer_object);
            Py_DECREF(element_counts);
            Py_DECREF(material_colors);
            Py_DECREF(line_types);
            Py_DECREF(extruders);
            Py_DECREF(feedrates);
            Py_DECREF(indices);
            Py_DECREF(colors);
            Py_DECREF(line_dimensions);
            Py_DECREF(vertices);
            Py_DECREF(material_color_array);
            Py_DECREF(layer_keys);
            Py_DECREF(layers_mapping);
            return nullptr;
        }
        Py_DECREF(layer_element_count_object);
        Py_DECREF(polygon_sequence);
        Py_DECREF(layer_object);
    }

    if (PyObject_SetAttrString(builder, "_element_counts", element_counts) != 0)
    {
        Py_DECREF(element_counts);
        Py_DECREF(material_colors);
        Py_DECREF(line_types);
        Py_DECREF(extruders);
        Py_DECREF(feedrates);
        Py_DECREF(indices);
        Py_DECREF(colors);
        Py_DECREF(line_dimensions);
        Py_DECREF(vertices);
        Py_DECREF(material_color_array);
        Py_DECREF(layer_keys);
        Py_DECREF(layers_mapping);
        return nullptr;
    }

    for (npy_intp vertex_index = 0; vertex_index < vertex_count; ++vertex_index)
    {
        const long extruder = static_cast<long>(extruders_data[vertex_index]);
        if (extruder >= 0 && extruder < material_color_rows)
        {
            std::memcpy(material_colors_data + vertex_index * 4, material_color_data + extruder * 4, sizeof(float) * 4);
        }
        const int line_type = static_cast<int>(line_types_data[vertex_index]);
        if (is_move_line_type(line_type))
        {
            std::memcpy(material_colors_data + vertex_index * 4, colors_data + vertex_index * 4, sizeof(float) * 4);
        }
    }

    auto set_attribute = [](PyObject* attributes, const char* key, PyObject* value, const char* opengl_name, const char* opengl_type) -> int
    {
        PyObject* attribute = PyDict_New();
        PyObject* opengl_name_value = PyUnicode_FromString(opengl_name);
        PyObject* opengl_type_value = PyUnicode_FromString(opengl_type);
        if (attribute == nullptr)
        {
            Py_XDECREF(opengl_name_value);
            Py_XDECREF(opengl_type_value);
            return -1;
        }
        const int result =
            opengl_name_value != nullptr &&
            opengl_type_value != nullptr &&
            PyDict_SetItemString(attribute, "value", value) == 0 &&
            PyDict_SetItemString(attribute, "opengl_name", opengl_name_value) == 0 &&
            PyDict_SetItemString(attribute, "opengl_type", opengl_type_value) == 0 &&
            PyDict_SetItemString(attributes, key, attribute) == 0
            ? 0
            : -1;
        Py_XDECREF(opengl_name_value);
        Py_XDECREF(opengl_type_value);
        Py_DECREF(attribute);
        return result;
    };

    PyObject* attributes = PyDict_New();
    if (attributes == nullptr ||
        set_attribute(attributes, "line_dimensions", line_dimensions, "a_line_dim", "vector2f") != 0 ||
        set_attribute(attributes, "extruders", extruders, "a_extruder", "float") != 0 ||
        set_attribute(attributes, "colors", material_colors, "a_material_color", "vector4f") != 0 ||
        set_attribute(attributes, "line_types", line_types, "a_line_type", "float") != 0 ||
        set_attribute(attributes, "feedrates", feedrates, "a_feedrate", "float") != 0)
    {
        Py_XDECREF(attributes);
        Py_DECREF(element_counts);
        Py_DECREF(material_colors);
        Py_DECREF(line_types);
        Py_DECREF(extruders);
        Py_DECREF(feedrates);
        Py_DECREF(indices);
        Py_DECREF(colors);
        Py_DECREF(line_dimensions);
        Py_DECREF(vertices);
        Py_DECREF(material_color_array);
        Py_DECREF(layer_keys);
        Py_DECREF(layers_mapping);
        return nullptr;
    }

    PyObject* layer_data_type = import_attr("cura.LayerData", "LayerData");
    PyObject* layer_data_kwargs = PyDict_New();
    PyObject* layer_data = nullptr;
    if (layer_data_type == nullptr || layer_data_kwargs == nullptr ||
        PyDict_SetItemString(layer_data_kwargs, "vertices", vertices) != 0 ||
        PyDict_SetItemString(layer_data_kwargs, "indices", indices) != 0 ||
        PyDict_SetItemString(layer_data_kwargs, "colors", colors) != 0 ||
        PyDict_SetItemString(layer_data_kwargs, "layers", layers_mapping) != 0 ||
        PyDict_SetItemString(layer_data_kwargs, "element_counts", element_counts) != 0 ||
        PyDict_SetItemString(layer_data_kwargs, "attributes", attributes) != 0)
    {
        Py_XDECREF(layer_data_type);
        Py_XDECREF(layer_data_kwargs);
        Py_DECREF(attributes);
        Py_DECREF(element_counts);
        Py_DECREF(material_colors);
        Py_DECREF(line_types);
        Py_DECREF(extruders);
        Py_DECREF(feedrates);
        Py_DECREF(indices);
        Py_DECREF(colors);
        Py_DECREF(line_dimensions);
        Py_DECREF(vertices);
        Py_DECREF(material_color_array);
        Py_DECREF(layer_keys);
        Py_DECREF(layers_mapping);
        return nullptr;
    }

    PyObject* empty_args = PyTuple_New(0);
    layer_data = empty_args != nullptr ? PyObject_Call(layer_data_type, empty_args, layer_data_kwargs) : nullptr;
    Py_XDECREF(empty_args);
    Py_DECREF(layer_data_type);
    Py_DECREF(layer_data_kwargs);
    Py_DECREF(attributes);
    Py_DECREF(element_counts);
    Py_DECREF(material_colors);
    Py_DECREF(line_types);
    Py_DECREF(extruders);
    Py_DECREF(feedrates);
    Py_DECREF(indices);
    Py_DECREF(colors);
    Py_DECREF(line_dimensions);
    Py_DECREF(vertices);
    Py_DECREF(material_color_array);
    Py_DECREF(layer_keys);
    Py_DECREF(layers_mapping);
    return layer_data;
}

PyObject* build_mesh_data_object(PyObject* vertices, PyObject* colors, PyObject* indices)
{
    PyObject* mesh_data_type = import_attr("UM.Mesh.MeshData", "MeshData");
    PyObject* mesh_kwargs = PyDict_New();
    PyObject* mesh = nullptr;
    if (mesh_data_type == nullptr || mesh_kwargs == nullptr ||
        PyDict_SetItemString(mesh_kwargs, "vertices", vertices) != 0 ||
        PyDict_SetItemString(mesh_kwargs, "colors", colors) != 0 ||
        PyDict_SetItemString(mesh_kwargs, "indices", indices) != 0)
    {
        Py_XDECREF(mesh_data_type);
        Py_XDECREF(mesh_kwargs);
        return nullptr;
    }

    PyObject* empty_args = PyTuple_New(0);
    mesh = empty_args != nullptr ? PyObject_Call(mesh_data_type, empty_args, mesh_kwargs) : nullptr;
    Py_XDECREF(empty_args);
    Py_DECREF(mesh_data_type);
    Py_DECREF(mesh_kwargs);
    return mesh;
}

int layer_polygon_build_cache_internal(PyObject* polygon)
{
    PyObject* types_object = PyObject_GetAttrString(polygon, "types");
    PyObject* types_array = types_object != nullptr ? PyArray_FROM_OTF(types_object, NPY_INT32, NPY_ARRAY_IN_ARRAY) : nullptr;
    Py_XDECREF(types_object);
    if (types_array == nullptr)
    {
        return -1;
    }

    const npy_intp type_count = PyArray_SIZE(reinterpret_cast<PyArrayObject*>(types_array));
    npy_intp line_mask_dims[2] = { type_count, 1 };
    npy_intp needed_points_dims[2] = { type_count, 2 };
    PyObject* line_mesh_mask = PyArray_SimpleNew(2, line_mask_dims, NPY_BOOL);
    PyObject* needed_points = PyArray_SimpleNew(2, needed_points_dims, NPY_BOOL);
    if (line_mesh_mask == nullptr || needed_points == nullptr)
    {
        Py_XDECREF(line_mesh_mask);
        Py_XDECREF(needed_points);
        Py_DECREF(types_array);
        return -1;
    }

    auto* line_mesh_mask_data = reinterpret_cast<npy_bool*>(PyArray_DATA(reinterpret_cast<PyArrayObject*>(line_mesh_mask)));
    auto* needed_points_data = reinterpret_cast<npy_bool*>(PyArray_DATA(reinterpret_cast<PyArrayObject*>(needed_points)));
    const auto* types_data = reinterpret_cast<const int32_t*>(PyArray_DATA(reinterpret_cast<PyArrayObject*>(types_array)));

    npy_intp needed_point_count = 0;
    for (npy_intp type_index = 0; type_index < type_count; ++type_index)
    {
        line_mesh_mask_data[type_index] = 1;
        const bool include_start = type_index == 0 || types_data[type_index] != types_data[type_index - 1];
        needed_points_data[type_index * 2] = include_start ? 1 : 0;
        needed_points_data[type_index * 2 + 1] = 1;
        needed_point_count += include_start ? 2 : 1;
    }

    PyObject* index_begin = PyLong_FromLong(0);
    PyObject* index_end = PyLong_FromLong(static_cast<long>(type_count));
    PyObject* vertex_begin = PyLong_FromLong(0);
    PyObject* vertex_end = PyLong_FromLong(static_cast<long>(needed_point_count));
    const int result =
        index_begin != nullptr &&
        index_end != nullptr &&
        vertex_begin != nullptr &&
        vertex_end != nullptr &&
        PyObject_SetAttrString(polygon, "_build_cache_line_mesh_mask", line_mesh_mask) == 0 &&
        PyObject_SetAttrString(polygon, "_build_cache_needed_points", needed_points) == 0 &&
        PyObject_SetAttrString(polygon, "_index_begin", index_begin) == 0 &&
        PyObject_SetAttrString(polygon, "_index_end", index_end) == 0 &&
        PyObject_SetAttrString(polygon, "_vertex_begin", vertex_begin) == 0 &&
        PyObject_SetAttrString(polygon, "_vertex_end", vertex_end) == 0
        ? 0
        : -1;

    Py_XDECREF(index_begin);
    Py_XDECREF(index_end);
    Py_XDECREF(vertex_begin);
    Py_XDECREF(vertex_end);
    Py_DECREF(line_mesh_mask);
    Py_DECREF(needed_points);
    Py_DECREF(types_array);
    return result;
}

PyObject* layer_polygon_line_lengths_internal(PyObject* polygon)
{
    PyObject* data_object = PyObject_GetAttrString(polygon, "data");
    PyObject* data_array = data_object != nullptr ? PyArray_FROM_OTF(data_object, NPY_FLOAT32, NPY_ARRAY_IN_ARRAY) : nullptr;
    Py_XDECREF(data_object);
    if (data_array == nullptr)
    {
        return nullptr;
    }

    const auto* data = reinterpret_cast<const float*>(PyArray_DATA(reinterpret_cast<PyArrayObject*>(data_array)));
    const npy_intp point_count = PyArray_NDIM(reinterpret_cast<PyArrayObject*>(data_array)) == 2
        ? PyArray_DIMS(reinterpret_cast<PyArrayObject*>(data_array))[0]
        : 0;
    npy_intp result_dims[1] = { std::max<npy_intp>(0, point_count - 1) };
    PyObject* result = PyArray_SimpleNew(1, result_dims, NPY_FLOAT32);
    if (result == nullptr)
    {
        Py_DECREF(data_array);
        return nullptr;
    }

    auto* result_data = reinterpret_cast<float*>(PyArray_DATA(reinterpret_cast<PyArrayObject*>(result)));
    for (npy_intp point_index = 0; point_index < point_count - 1; ++point_index)
    {
        const float dx = data[(point_index + 1) * 3] - data[point_index * 3];
        const float dy = data[(point_index + 1) * 3 + 1] - data[point_index * 3 + 1];
        const float dz = data[(point_index + 1) * 3 + 2] - data[point_index * 3 + 2];
        result_data[point_index] = std::sqrt(dx * dx + dy * dy + dz * dz);
    }

    Py_DECREF(data_array);
    return result;
}

PyObject* layer_polygon_normals_internal(PyObject* polygon)
{
    PyObject* data_object = PyObject_GetAttrString(polygon, "data");
    PyObject* data_array = data_object != nullptr ? PyArray_FROM_OTF(data_object, NPY_FLOAT32, NPY_ARRAY_IN_ARRAY) : nullptr;
    Py_XDECREF(data_object);
    if (data_array == nullptr)
    {
        return nullptr;
    }

    const auto* data = reinterpret_cast<const float*>(PyArray_DATA(reinterpret_cast<PyArrayObject*>(data_array)));
    const npy_intp point_count = PyArray_NDIM(reinterpret_cast<PyArrayObject*>(data_array)) == 2
        ? PyArray_DIMS(reinterpret_cast<PyArrayObject*>(data_array))[0]
        : 0;
    npy_intp result_dims[2] = { std::max<npy_intp>(0, point_count - 1), 3 };
    PyObject* result = PyArray_SimpleNew(2, result_dims, NPY_FLOAT32);
    if (result == nullptr)
    {
        Py_DECREF(data_array);
        return nullptr;
    }

    auto* result_data = reinterpret_cast<float*>(PyArray_DATA(reinterpret_cast<PyArrayObject*>(result)));
    for (npy_intp point_index = 0; point_index < point_count - 1; ++point_index)
    {
        const float dx = data[(point_index + 1) * 3] - data[point_index * 3];
        const float dz = data[(point_index + 1) * 3 + 2] - data[point_index * 3 + 2];
        const float length = std::sqrt(dx * dx + dz * dz);
        const float nx = length > 0.0f ? -dz / length : 0.0f;
        const float nz = length > 0.0f ? dx / length : 0.0f;
        result_data[point_index * 3] = nx;
        result_data[point_index * 3 + 1] = 0.0f;
        result_data[point_index * 3 + 2] = nz;
    }

    Py_DECREF(data_array);
    return result;
}

std::string join_labels(const std::set<std::string>& labels)
{
    std::ostringstream output;
    bool first = true;
    for (const auto& label : labels)
    {
        if (!first)
        {
            output << ", ";
        }
        output << label;
        first = false;
    }
    return output.str();
}

void sleep_for_error_checker()
{
    Py_BEGIN_ALLOW_THREADS
    std::this_thread::sleep_for(std::chrono::milliseconds(100));
    Py_END_ALLOW_THREADS
}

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

int object_equals_long(PyObject* object, long value)
{
    PyObject* expected = PyLong_FromLong(value);
    if (expected == nullptr)
    {
        return -1;
    }
    const int result = PyObject_RichCompareBool(object, expected, Py_EQ);
    Py_DECREF(expected);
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

bool starts_with(const std::string& value, const std::string& prefix)
{
    return value.rfind(prefix, 0) == 0;
}

std::string trim_ascii(const std::string& value)
{
    std::size_t first = 0;
    while (first < value.size() && std::isspace(static_cast<unsigned char>(value[first])))
    {
        ++first;
    }
    std::size_t last = value.size();
    while (last > first && std::isspace(static_cast<unsigned char>(value[last - 1])))
    {
        --last;
    }
    return value.substr(first, last - first);
}

std::string lowercase_ascii(std::string value)
{
    std::transform(value.begin(), value.end(), value.begin(), [](unsigned char character) {
        return static_cast<char>(std::tolower(character));
    });
    return value;
}

int hex_value(char value)
{
    if (value >= '0' && value <= '9')
    {
        return value - '0';
    }
    if (value >= 'a' && value <= 'f')
    {
        return value - 'a' + 10;
    }
    if (value >= 'A' && value <= 'F')
    {
        return value - 'A' + 10;
    }
    return -1;
}

std::string url_decode_plus(const std::string& value)
{
    std::string result;
    result.reserve(value.size());
    for (std::size_t index = 0; index < value.size(); ++index)
    {
        if (value[index] == '+')
        {
            result.push_back(' ');
        }
        else if (value[index] == '%' && index + 2 < value.size())
        {
            const int high = hex_value(value[index + 1]);
            const int low = hex_value(value[index + 2]);
            if (high >= 0 && low >= 0)
            {
                result.push_back(static_cast<char>((high << 4) | low));
                index += 2;
            }
            else
            {
                result.push_back(value[index]);
            }
        }
        else
        {
            result.push_back(value[index]);
        }
    }
    return result;
}

template<typename T>
T round_one_decimal(T value)
{
    return static_cast<T>(std::nearbyint(static_cast<double>(value) * 10.0) / 10.0);
}

struct ConvexHullKey
{
    std::uint64_t x = 0;
    std::uint64_t z = 0;

    bool operator==(const ConvexHullKey& other) const
    {
        return x == other.x && z == other.z;
    }
};

struct ConvexHullKeyHash
{
    std::size_t operator()(const ConvexHullKey& key) const
    {
        return std::hash<std::uint64_t>{}(key.x) ^ (std::hash<std::uint64_t>{}(key.z) << 1);
    }
};

template<typename T>
ConvexHullKey make_hull_key(T x, T z)
{
    ConvexHullKey key;
    std::memcpy(&key.x, &x, sizeof(T));
    std::memcpy(&key.z, &z, sizeof(T));
    return key;
}

template<typename T>
PyObject* project_unique_rounded_xz_typed(PyArrayObject* input)
{
    const npy_intp rows = PyArray_DIM(input, 0);
    const npy_intp columns = PyArray_DIM(input, 1);
    const auto* data = static_cast<const T*>(PyArray_DATA(input));

    std::vector<T> output;
    output.reserve(static_cast<std::size_t>(rows) * 2);
    std::unordered_set<ConvexHullKey, ConvexHullKeyHash> seen;
    seen.reserve(static_cast<std::size_t>(rows));

    for (npy_intp row = 0; row < rows; ++row)
    {
        const T x = round_one_decimal(data[row * columns]);
        const T z = round_one_decimal(data[row * columns + 2]);
        if (seen.insert(make_hull_key(x, z)).second)
        {
            output.push_back(x);
            output.push_back(z);
        }
    }

    npy_intp shape[2] = {static_cast<npy_intp>(output.size() / 2), 2};
    PyObject* result = PyArray_SimpleNew(2, shape, PyArray_TYPE(input));
    if (result == nullptr)
    {
        return nullptr;
    }

    if (!output.empty())
    {
        std::memcpy(PyArray_DATA(reinterpret_cast<PyArrayObject*>(result)), output.data(), output.size() * sizeof(T));
    }
    return result;
}

template<typename T>
T cross(const T* origin, const T* left, const T* right)
{
    return (left[0] - origin[0]) * (right[1] - origin[1]) - (left[1] - origin[1]) * (right[0] - origin[0]);
}

template<typename T>
PyObject* numpy_from_points(const std::vector<std::array<T, 2>>& points, int numpy_type);

template<typename T>
PyObject* convex_hull_2d_typed(PyArrayObject* input, bool round_points)
{
    const npy_intp rows = PyArray_DIM(input, 0);
    const npy_intp columns = PyArray_DIM(input, 1);
    const auto* data = static_cast<const T*>(PyArray_DATA(input));
    std::vector<std::array<T, 2>> points;
    points.reserve(static_cast<std::size_t>(rows));
    std::unordered_set<ConvexHullKey, ConvexHullKeyHash> seen;
    seen.reserve(static_cast<std::size_t>(rows));
    for (npy_intp row = 0; row < rows; ++row)
    {
        T x = data[row * columns];
        T z = data[row * columns + 1];
        if (round_points)
        {
            x = round_one_decimal(x);
            z = round_one_decimal(z);
        }
        if (seen.insert(make_hull_key(x, z)).second)
        {
            points.push_back({x, z});
        }
    }
    if (points.size() < 3)
    {
        return numpy_from_points(points, PyArray_TYPE(input));
    }

    std::sort(points.begin(), points.end(), [](const auto& left, const auto& right) {
        return left[0] == right[0] ? left[1] < right[1] : left[0] < right[0];
    });

    std::vector<std::array<T, 2>> hull;
    hull.reserve(points.size() * 2);
    for (const auto& point : points)
    {
        while (hull.size() >= 2 && cross(hull[hull.size() - 2].data(), hull[hull.size() - 1].data(), point.data()) <= 0)
        {
            hull.pop_back();
        }
        hull.push_back(point);
    }
    const std::size_t lower_size = hull.size();
    for (auto iterator = points.rbegin() + 1; iterator != points.rend(); ++iterator)
    {
        while (hull.size() > lower_size && cross(hull[hull.size() - 2].data(), hull[hull.size() - 1].data(), iterator->data()) <= 0)
        {
            hull.pop_back();
        }
        hull.push_back(*iterator);
    }
    if (!hull.empty())
    {
        hull.pop_back();
    }
    std::reverse(hull.begin(), hull.end());
    const auto start = std::max_element(hull.begin(), hull.end(), [](const auto& left, const auto& right) {
        return left[0] == right[0] ? left[1] > right[1] : left[0] < right[0];
    });
    std::rotate(hull.begin(), start, hull.end());

    npy_intp shape[2] = {static_cast<npy_intp>(hull.size()), 2};
    PyObject* result = PyArray_SimpleNew(2, shape, PyArray_TYPE(input));
    if (result == nullptr)
    {
        return nullptr;
    }
    auto* output_data = static_cast<T*>(PyArray_DATA(reinterpret_cast<PyArrayObject*>(result)));
    for (std::size_t index = 0; index < hull.size(); ++index)
    {
        output_data[index * 2] = hull[index][0];
        output_data[index * 2 + 1] = hull[index][1];
    }
    return result;
}

template<typename T>
PyObject* project_convex_hull_rounded_xz_typed(PyArrayObject* input)
{
    PyObject* projected = project_unique_rounded_xz_typed<T>(input);
    if (projected == nullptr)
    {
        return nullptr;
    }
    PyObject* result = convex_hull_2d_typed<T>(reinterpret_cast<PyArrayObject*>(projected), false);
    Py_DECREF(projected);
    return result;
}

PyObject* project_convex_hull_rounded_xz(PyArrayObject* input)
{
    if (PyArray_TYPE(input) == NPY_FLOAT32)
    {
        return project_convex_hull_rounded_xz_typed<float>(input);
    }
    if (PyArray_TYPE(input) == NPY_FLOAT64)
    {
        return project_convex_hull_rounded_xz_typed<double>(input);
    }
    PyErr_SetString(PyExc_TypeError, "vertices must use float32 or float64 dtype");
    return nullptr;
}

PyObject* convex_hull_2d(PyArrayObject* input, bool round_points)
{
    if (PyArray_TYPE(input) == NPY_FLOAT32)
    {
        return convex_hull_2d_typed<float>(input, round_points);
    }
    if (PyArray_TYPE(input) == NPY_FLOAT64)
    {
        return convex_hull_2d_typed<double>(input, round_points);
    }
    PyErr_SetString(PyExc_TypeError, "points must use float32 or float64 dtype");
    return nullptr;
}

template<typename T>
std::vector<std::array<T, 2>> minkowski_hull_rectangle(const std::vector<std::array<T, 2>>& points, T half_size)
{
    if (points.empty())
    {
        return {};
    }
    std::vector<std::array<T, 2>> result;
    result.reserve(points.size() * 4);
    for (const auto& point : points)
    {
        result.push_back({point[0] - half_size, point[1] - half_size});
        result.push_back({point[0] + half_size, point[1] - half_size});
        result.push_back({point[0] + half_size, point[1] + half_size});
        result.push_back({point[0] - half_size, point[1] + half_size});
    }
    return result;
}

template<typename T>
std::vector<std::array<T, 2>> minkowski_hull_circle(const std::vector<std::array<T, 2>>& points, T radius)
{
    if (points.empty())
    {
        return {};
    }
    constexpr std::size_t segments = 32;
    constexpr double pi = 3.14159265358979323846;
    std::vector<std::array<T, 2>> result;
    result.reserve(points.size() * segments);
    for (const auto& point : points)
    {
        for (std::size_t segment = 0; segment < segments; ++segment)
        {
            const double angle = 2.0 * pi * static_cast<double>(segment) / static_cast<double>(segments);
            result.push_back({
                point[0] + static_cast<T>(std::cos(angle) * radius),
                point[1] + static_cast<T>(std::sin(angle) * radius)
            });
        }
    }
    return result;
}

template<typename T>
PyObject* numpy_from_points(const std::vector<std::array<T, 2>>& points, int numpy_type)
{
    if (points.empty())
    {
        npy_intp shape[2] = {0, 2};
        return PyArray_SimpleNew(2, shape, numpy_type);
    }
    npy_intp shape[2] = {static_cast<npy_intp>(points.size()), 2};
    PyObject* result = PyArray_SimpleNew(2, shape, numpy_type);
    if (result == nullptr)
    {
        return nullptr;
    }
    auto* data = static_cast<T*>(PyArray_DATA(reinterpret_cast<PyArrayObject*>(result)));
    for (std::size_t index = 0; index < points.size(); ++index)
    {
        data[index * 2] = points[index][0];
        data[index * 2 + 1] = points[index][1];
    }
    return result;
}

double get_dict_double(PyObject* dict, const char* key, double fallback = 0.0)
{
    PyObject* value = get_item(dict, key);
    if (value == nullptr)
    {
        return fallback;
    }
    if (PyFloat_Check(value))
    {
        return PyFloat_AsDouble(value);
    }
    if (PyLong_Check(value))
    {
        return static_cast<double>(PyLong_AsLong(value));
    }
    return fallback;
}

int get_dict_bool(PyObject* dict, const char* key, int fallback = 0)
{
    PyObject* value = get_item(dict, key);
    if (value == nullptr)
    {
        return fallback;
    }
    const int result = PyObject_IsTrue(value);
    if (result < 0)
    {
        return fallback;
    }
    return result;
}

std::string get_dict_string(PyObject* dict, const char* key, const std::string& fallback = "")
{
    PyObject* value = get_item(dict, key);
    if (value == nullptr || value == Py_None)
    {
        return fallback;
    }
    PyObject* str = PyObject_Str(value);
    if (str == nullptr)
    {
        return fallback;
    }
    const char* data = PyUnicode_AsUTF8(str);
    std::string result = data != nullptr ? data : fallback;
    Py_DECREF(str);
    return result;
}

std::string visibility_preset_id_from_path(const std::string& path_text)
{
    std::filesystem::path path = std::filesystem::u8path(path_text);
    std::string filename = path.filename().u8string();
    const std::size_t extension = filename.find_last_of('.');
    if (extension != std::string::npos)
    {
        filename = filename.substr(0, extension);
    }
    return url_decode_plus(filename);
}

bool is_plugin_translation_name(const std::string& value)
{
    return starts_with(value, "marketplace.") || starts_with(value, "third_party.");
}

bool is_plugin_translation_kind(const std::string& value)
{
    return starts_with(value, "marketplace_") || starts_with(value, "third_party_");
}

std::string object_to_string(PyObject* object)
{
    PyObject* text = PyObject_Str(object);
    if (text == nullptr)
    {
        throw std::runtime_error("could not convert object to string");
    }
    const char* data = PyUnicode_AsUTF8(text);
    if (data == nullptr)
    {
        Py_DECREF(text);
        throw std::runtime_error("could not encode object string");
    }
    std::string result(data);
    Py_DECREF(text);
    return result;
}

void fnv_update(std::uint64_t& hash, const std::string& value)
{
    for (const unsigned char character : value)
    {
        hash ^= character;
        hash *= 1099511628211ULL;
    }
    hash ^= 0;
    hash *= 1099511628211ULL;
}

std::string parsed_cache_key_string(const std::string& source_path, const std::string& resource_type,
                                    PyObject* setting_version, PyObject* profile_id)
{
    std::uint64_t hash = 14695981039346656037ULL;
    fnv_update(hash, source_path);
    fnv_update(hash, resource_type);
    fnv_update(hash, object_to_string(setting_version));
    fnv_update(hash, object_to_string(profile_id));
    std::ostringstream stream;
    stream << std::hex << std::setw(16) << std::setfill('0') << hash;
    return stream.str();
}

PyObject* none_for_optional(PyObject* object)
{
    return object == nullptr ? Py_None : object;
}

PyObject* parsed_cache_key(PyObject*, PyObject* args)
{
    const char* source_path = nullptr;
    const char* resource_type = nullptr;
    PyObject* setting_version = Py_None;
    PyObject* profile_id = Py_None;
    if (!PyArg_ParseTuple(args, "ss|OO:parsed_cache_key", &source_path, &resource_type, &setting_version, &profile_id))
    {
        return nullptr;
    }

    try
    {
        return PyUnicode_FromString(parsed_cache_key_string(source_path, resource_type, setting_version, profile_id).c_str());
    }
    catch (const std::exception& error)
    {
        PyErr_SetString(PyExc_RuntimeError, error.what());
        return nullptr;
    }
}

PyObject* parsed_cache_validate_payload(PyObject*, PyObject* args)
{
    PyObject* payload = nullptr;
    const char* source_path = nullptr;
    long long source_mtime_ns = 0;
    long schema_version = 0;
    const char* resource_type = nullptr;
    PyObject* setting_version = Py_None;
    PyObject* profile_id = Py_None;
    if (!PyArg_ParseTuple(args, "OsLls|OO:parsed_cache_validate_payload", &payload, &source_path, &source_mtime_ns,
                          &schema_version, &resource_type, &setting_version, &profile_id))
    {
        return nullptr;
    }
    if (!PyDict_Check(payload))
    {
        Py_RETURN_NONE;
    }
    PyObject* metadata = PyDict_GetItemString(payload, "metadata");
    PyObject* data = PyDict_GetItemString(payload, "data");
    if (!PyDict_Check(metadata) || !PyDict_Check(data))
    {
        Py_RETURN_NONE;
    }

    PyObject* expected_schema = PyLong_FromLong(schema_version);
    PyObject* expected_path = PyUnicode_FromString(source_path);
    PyObject* expected_mtime = PyLong_FromLongLong(source_mtime_ns);
    PyObject* expected_type = PyUnicode_FromString(resource_type);
    PyObject* actual_schema = PyDict_GetItemString(metadata, "schema_version");
    PyObject* actual_path = PyDict_GetItemString(metadata, "source_path");
    PyObject* actual_mtime = PyDict_GetItemString(metadata, "source_mtime_ns");
    PyObject* actual_type = PyDict_GetItemString(metadata, "resource_type");
    const bool has_required_metadata = actual_schema != nullptr && actual_path != nullptr && actual_mtime != nullptr && actual_type != nullptr;
    const bool valid = has_required_metadata &&
        PyObject_RichCompareBool(actual_schema, expected_schema, Py_EQ) == 1 &&
        PyObject_RichCompareBool(actual_path, expected_path, Py_EQ) == 1 &&
        PyObject_RichCompareBool(actual_mtime, expected_mtime, Py_EQ) == 1 &&
        PyObject_RichCompareBool(actual_type, expected_type, Py_EQ) == 1 &&
        PyObject_RichCompareBool(none_for_optional(PyDict_GetItemString(metadata, "setting_version")), setting_version, Py_EQ) == 1 &&
        PyObject_RichCompareBool(none_for_optional(PyDict_GetItemString(metadata, "profile_id")), profile_id, Py_EQ) == 1;
    Py_DECREF(expected_schema);
    Py_DECREF(expected_path);
    Py_DECREF(expected_mtime);
    Py_DECREF(expected_type);
    if (!valid)
    {
        if (PyErr_Occurred())
        {
            PyErr_Clear();
        }
        Py_RETURN_NONE;
    }
    Py_INCREF(data);
    return data;
}

PyObject* parsed_cache_build_payload(PyObject*, PyObject* args)
{
    PyObject* data = nullptr;
    const char* source_path = nullptr;
    long long source_mtime_ns = 0;
    long schema_version = 0;
    const char* resource_type = nullptr;
    PyObject* setting_version = Py_None;
    PyObject* profile_id = Py_None;
    if (!PyArg_ParseTuple(args, "OsLls|OO:parsed_cache_build_payload", &data, &source_path, &source_mtime_ns,
                          &schema_version, &resource_type, &setting_version, &profile_id))
    {
        return nullptr;
    }
    PyObject* metadata = Py_BuildValue("{s:l,s:s,s:L,s:s,s:O,s:O}",
                                       "schema_version", schema_version,
                                       "source_path", source_path,
                                       "source_mtime_ns", source_mtime_ns,
                                       "resource_type", resource_type,
                                       "setting_version", setting_version,
                                       "profile_id", profile_id);
    if (metadata == nullptr)
    {
        return nullptr;
    }
    PyObject* payload = Py_BuildValue("{s:O,s:O}", "metadata", metadata, "data", data);
    Py_DECREF(metadata);
    return payload;
}

void append_utf8(std::string& output, unsigned int codepoint)
{
    if (codepoint <= 0x7F)
    {
        output.push_back(static_cast<char>(codepoint));
    }
    else if (codepoint <= 0x7FF)
    {
        output.push_back(static_cast<char>(0xC0 | (codepoint >> 6)));
        output.push_back(static_cast<char>(0x80 | (codepoint & 0x3F)));
    }
    else if (codepoint <= 0xFFFF)
    {
        output.push_back(static_cast<char>(0xE0 | (codepoint >> 12)));
        output.push_back(static_cast<char>(0x80 | ((codepoint >> 6) & 0x3F)));
        output.push_back(static_cast<char>(0x80 | (codepoint & 0x3F)));
    }
    else
    {
        output.push_back(static_cast<char>(0xF0 | (codepoint >> 18)));
        output.push_back(static_cast<char>(0x80 | ((codepoint >> 12) & 0x3F)));
        output.push_back(static_cast<char>(0x80 | ((codepoint >> 6) & 0x3F)));
        output.push_back(static_cast<char>(0x80 | (codepoint & 0x3F)));
    }
}

bool append_json_string(std::string& output, const char* value, Py_ssize_t length)
{
    output.push_back('"');
    for (Py_ssize_t index = 0; index < length; ++index)
    {
        const unsigned char character = static_cast<unsigned char>(value[index]);
        switch (character)
        {
        case '"':
            output += "\\\"";
            break;
        case '\\':
            output += "\\\\";
            break;
        case '\b':
            output += "\\b";
            break;
        case '\f':
            output += "\\f";
            break;
        case '\n':
            output += "\\n";
            break;
        case '\r':
            output += "\\r";
            break;
        case '\t':
            output += "\\t";
            break;
        default:
            if (character < 0x20)
            {
                static const char* digits = "0123456789abcdef";
                output += "\\u00";
                output.push_back(digits[character >> 4]);
                output.push_back(digits[character & 0x0F]);
            }
            else
            {
                output.push_back(static_cast<char>(character));
            }
        }
    }
    output.push_back('"');
    return true;
}

bool append_json_value(std::string& output, PyObject* value);

bool append_json_sequence(std::string& output, PyObject* value)
{
    PyObject* sequence = PySequence_Fast(value, "cache JSON arrays must be sequences");
    if (sequence == nullptr)
    {
        return false;
    }
    output.push_back('[');
    const Py_ssize_t size = PySequence_Fast_GET_SIZE(sequence);
    for (Py_ssize_t index = 0; index < size; ++index)
    {
        if (index > 0)
        {
            output.push_back(',');
        }
        if (!append_json_value(output, PySequence_Fast_GET_ITEM(sequence, index)))
        {
            Py_DECREF(sequence);
            return false;
        }
    }
    Py_DECREF(sequence);
    output.push_back(']');
    return true;
}

bool append_json_dict(std::string& output, PyObject* value)
{
    output.push_back('{');
    PyObject* key = nullptr;
    PyObject* item = nullptr;
    Py_ssize_t position = 0;
    bool first = true;
    while (PyDict_Next(value, &position, &key, &item))
    {
        if (!PyUnicode_Check(key))
        {
            PyErr_SetString(PyExc_TypeError, "cache JSON object keys must be strings");
            return false;
        }
        Py_ssize_t key_length = 0;
        const char* key_text = PyUnicode_AsUTF8AndSize(key, &key_length);
        if (key_text == nullptr)
        {
            return false;
        }
        if (!first)
        {
            output.push_back(',');
        }
        first = false;
        append_json_string(output, key_text, key_length);
        output.push_back(':');
        if (!append_json_value(output, item))
        {
            return false;
        }
    }
    output.push_back('}');
    return true;
}

bool append_json_value(std::string& output, PyObject* value)
{
    if (value == Py_None)
    {
        output += "null";
        return true;
    }
    if (PyBool_Check(value))
    {
        output += value == Py_True ? "true" : "false";
        return true;
    }
    if (PyLong_Check(value))
    {
        PyObject* text = PyObject_Str(value);
        if (text == nullptr)
        {
            return false;
        }
        const char* data = PyUnicode_AsUTF8(text);
        if (data == nullptr)
        {
            Py_DECREF(text);
            return false;
        }
        output += data;
        Py_DECREF(text);
        return true;
    }
    if (PyFloat_Check(value))
    {
        const double number = PyFloat_AS_DOUBLE(value);
        if (!std::isfinite(number))
        {
            PyErr_SetString(PyExc_ValueError, "cache JSON floats must be finite");
            return false;
        }
        std::ostringstream stream;
        stream << std::setprecision(17) << number;
        std::string text = stream.str();
        if (text.find_first_of(".eE") == std::string::npos)
        {
            text += ".0";
        }
        output += text;
        return true;
    }
    if (PyUnicode_Check(value))
    {
        Py_ssize_t length = 0;
        const char* data = PyUnicode_AsUTF8AndSize(value, &length);
        return data != nullptr && append_json_string(output, data, length);
    }
    if (PyDict_Check(value))
    {
        return append_json_dict(output, value);
    }
    if (PyList_Check(value) || PyTuple_Check(value))
    {
        return append_json_sequence(output, value);
    }
    PyErr_SetString(PyExc_TypeError, "cache payload contains a value that cannot be serialized as native JSON");
    return false;
}

class JsonParser
{
public:
    explicit JsonParser(const std::string& input) : text(input) {}

    PyObject* parse()
    {
        skip_whitespace();
        PyObject* result = parse_value();
        if (result == nullptr)
        {
            return nullptr;
        }
        skip_whitespace();
        if (position != text.size())
        {
            Py_DECREF(result);
            PyErr_SetString(PyExc_ValueError, "trailing data in cache JSON");
            return nullptr;
        }
        return result;
    }

private:
    const std::string& text;
    std::size_t position = 0;

    void skip_whitespace()
    {
        while (position < text.size() && std::isspace(static_cast<unsigned char>(text[position])))
        {
            ++position;
        }
    }

    bool consume(char expected)
    {
        skip_whitespace();
        if (position < text.size() && text[position] == expected)
        {
            ++position;
            return true;
        }
        return false;
    }

    bool consume_literal(const char* literal)
    {
        const std::size_t length = std::strlen(literal);
        if (text.compare(position, length, literal) == 0)
        {
            position += length;
            return true;
        }
        return false;
    }

    PyObject* parse_value()
    {
        skip_whitespace();
        if (position >= text.size())
        {
            PyErr_SetString(PyExc_ValueError, "unexpected end of cache JSON");
            return nullptr;
        }
        switch (text[position])
        {
        case '{':
            return parse_object();
        case '[':
            return parse_array();
        case '"':
            return parse_string_object();
        case 't':
            if (consume_literal("true"))
            {
                Py_RETURN_TRUE;
            }
            break;
        case 'f':
            if (consume_literal("false"))
            {
                Py_RETURN_FALSE;
            }
            break;
        case 'n':
            if (consume_literal("null"))
            {
                Py_RETURN_NONE;
            }
            break;
        default:
            if (text[position] == '-' || std::isdigit(static_cast<unsigned char>(text[position])))
            {
                return parse_number();
            }
        }
        PyErr_SetString(PyExc_ValueError, "invalid cache JSON value");
        return nullptr;
    }

    PyObject* parse_object()
    {
        if (!consume('{'))
        {
            PyErr_SetString(PyExc_ValueError, "expected cache JSON object");
            return nullptr;
        }
        PyObject* result = PyDict_New();
        if (result == nullptr)
        {
            return nullptr;
        }
        if (consume('}'))
        {
            return result;
        }
        while (true)
        {
            std::string key;
            if (!parse_string(key))
            {
                Py_DECREF(result);
                return nullptr;
            }
            if (!consume(':'))
            {
                Py_DECREF(result);
                PyErr_SetString(PyExc_ValueError, "expected ':' in cache JSON object");
                return nullptr;
            }
            PyObject* value = parse_value();
            if (value == nullptr)
            {
                Py_DECREF(result);
                return nullptr;
            }
            PyObject* key_object = PyUnicode_FromStringAndSize(key.data(), static_cast<Py_ssize_t>(key.size()));
            if (key_object == nullptr)
            {
                Py_DECREF(value);
                Py_DECREF(result);
                return nullptr;
            }
            const int set_result = PyDict_SetItem(result, key_object, value);
            Py_DECREF(key_object);
            Py_DECREF(value);
            if (set_result < 0)
            {
                Py_DECREF(result);
                return nullptr;
            }
            if (consume('}'))
            {
                return result;
            }
            if (!consume(','))
            {
                Py_DECREF(result);
                PyErr_SetString(PyExc_ValueError, "expected ',' in cache JSON object");
                return nullptr;
            }
        }
    }

    PyObject* parse_array()
    {
        if (!consume('['))
        {
            PyErr_SetString(PyExc_ValueError, "expected cache JSON array");
            return nullptr;
        }
        PyObject* result = PyList_New(0);
        if (result == nullptr)
        {
            return nullptr;
        }
        if (consume(']'))
        {
            return result;
        }
        while (true)
        {
            PyObject* value = parse_value();
            if (value == nullptr)
            {
                Py_DECREF(result);
                return nullptr;
            }
            const int append_result = PyList_Append(result, value);
            Py_DECREF(value);
            if (append_result < 0)
            {
                Py_DECREF(result);
                return nullptr;
            }
            if (consume(']'))
            {
                return result;
            }
            if (!consume(','))
            {
                Py_DECREF(result);
                PyErr_SetString(PyExc_ValueError, "expected ',' in cache JSON array");
                return nullptr;
            }
        }
    }

    PyObject* parse_string_object()
    {
        std::string value;
        if (!parse_string(value))
        {
            return nullptr;
        }
        return PyUnicode_FromStringAndSize(value.data(), static_cast<Py_ssize_t>(value.size()));
    }

    bool parse_string(std::string& result)
    {
        skip_whitespace();
        if (position >= text.size() || text[position] != '"')
        {
            PyErr_SetString(PyExc_ValueError, "expected cache JSON string");
            return false;
        }
        ++position;
        while (position < text.size())
        {
            const unsigned char character = static_cast<unsigned char>(text[position++]);
            if (character == '"')
            {
                return true;
            }
            if (character == '\\')
            {
                if (position >= text.size())
                {
                    PyErr_SetString(PyExc_ValueError, "unterminated cache JSON escape");
                    return false;
                }
                const char escape = text[position++];
                switch (escape)
                {
                case '"':
                case '\\':
                case '/':
                    result.push_back(escape);
                    break;
                case 'b':
                    result.push_back('\b');
                    break;
                case 'f':
                    result.push_back('\f');
                    break;
                case 'n':
                    result.push_back('\n');
                    break;
                case 'r':
                    result.push_back('\r');
                    break;
                case 't':
                    result.push_back('\t');
                    break;
                case 'u':
                    if (!parse_unicode_escape(result))
                    {
                        return false;
                    }
                    break;
                default:
                    PyErr_SetString(PyExc_ValueError, "invalid cache JSON escape");
                    return false;
                }
            }
            else
            {
                if (character < 0x20)
                {
                    PyErr_SetString(PyExc_ValueError, "invalid cache JSON control character");
                    return false;
                }
                result.push_back(static_cast<char>(character));
            }
        }
        PyErr_SetString(PyExc_ValueError, "unterminated cache JSON string");
        return false;
    }

    bool parse_unicode_escape(std::string& result)
    {
        unsigned int codepoint = 0;
        if (!parse_four_hex_digits(codepoint))
        {
            return false;
        }

        if (codepoint >= 0xD800 && codepoint <= 0xDBFF)
        {
            if (position + 6 > text.size() || text[position] != '\\' || text[position + 1] != 'u')
            {
                PyErr_SetString(PyExc_ValueError, "missing low surrogate in cache JSON unicode escape");
                return false;
            }
            position += 2;
            unsigned int low_surrogate = 0;
            if (!parse_four_hex_digits(low_surrogate))
            {
                return false;
            }
            if (low_surrogate < 0xDC00 || low_surrogate > 0xDFFF)
            {
                PyErr_SetString(PyExc_ValueError, "invalid low surrogate in cache JSON unicode escape");
                return false;
            }
            codepoint = 0x10000 + ((codepoint - 0xD800) << 10) + (low_surrogate - 0xDC00);
        }
        else if (codepoint >= 0xDC00 && codepoint <= 0xDFFF)
        {
            PyErr_SetString(PyExc_ValueError, "unexpected low surrogate in cache JSON unicode escape");
            return false;
        }

        append_utf8(result, codepoint);
        return true;
    }

    bool parse_four_hex_digits(unsigned int& codepoint)
    {
        if (position + 4 > text.size())
        {
            PyErr_SetString(PyExc_ValueError, "invalid cache JSON unicode escape");
            return false;
        }
        codepoint = 0;
        for (int index = 0; index < 4; ++index)
        {
            const char digit = text[position++];
            codepoint <<= 4;
            if (digit >= '0' && digit <= '9')
            {
                codepoint += digit - '0';
            }
            else if (digit >= 'a' && digit <= 'f')
            {
                codepoint += digit - 'a' + 10;
            }
            else if (digit >= 'A' && digit <= 'F')
            {
                codepoint += digit - 'A' + 10;
            }
            else
            {
                PyErr_SetString(PyExc_ValueError, "invalid cache JSON unicode escape");
                return false;
            }
        }
        return true;
    }

    PyObject* parse_number()
    {
        const std::size_t start = position;
        if (text[position] == '-')
        {
            ++position;
        }
        if (position >= text.size() || !std::isdigit(static_cast<unsigned char>(text[position])))
        {
            PyErr_SetString(PyExc_ValueError, "invalid cache JSON number");
            return nullptr;
        }
        if (text[position] == '0')
        {
            ++position;
            if (position < text.size() && std::isdigit(static_cast<unsigned char>(text[position])))
            {
                PyErr_SetString(PyExc_ValueError, "invalid cache JSON number");
                return nullptr;
            }
        }
        else
        {
            while (position < text.size() && std::isdigit(static_cast<unsigned char>(text[position])))
            {
                ++position;
            }
        }
        bool is_float = false;
        if (position < text.size() && text[position] == '.')
        {
            is_float = true;
            ++position;
            if (position >= text.size() || !std::isdigit(static_cast<unsigned char>(text[position])))
            {
                PyErr_SetString(PyExc_ValueError, "invalid cache JSON number");
                return nullptr;
            }
            while (position < text.size() && std::isdigit(static_cast<unsigned char>(text[position])))
            {
                ++position;
            }
        }
        if (position < text.size() && (text[position] == 'e' || text[position] == 'E'))
        {
            is_float = true;
            ++position;
            if (position < text.size() && (text[position] == '+' || text[position] == '-'))
            {
                ++position;
            }
            if (position >= text.size() || !std::isdigit(static_cast<unsigned char>(text[position])))
            {
                PyErr_SetString(PyExc_ValueError, "invalid cache JSON number");
                return nullptr;
            }
            while (position < text.size() && std::isdigit(static_cast<unsigned char>(text[position])))
            {
                ++position;
            }
        }
        const std::string number = text.substr(start, position - start);
        try
        {
            return is_float ? PyFloat_FromDouble(std::stod(number)) : PyLong_FromString(const_cast<char*>(number.c_str()), nullptr, 10);
        }
        catch (const std::exception&)
        {
            PyErr_SetString(PyExc_ValueError, "invalid cache JSON number");
            return nullptr;
        }
    }
};

PyObject* json_load_file(const std::filesystem::path& path)
{
    std::ifstream input(path, std::ios::binary);
    if (!input)
    {
        Py_RETURN_NONE;
    }
    std::ostringstream buffer;
    buffer << input.rdbuf();
    const std::string payload = buffer.str();
    JsonParser parser(payload);
    PyObject* result = parser.parse();
    if (result == nullptr)
    {
        PyErr_Clear();
        Py_RETURN_NONE;
    }
    return result;
}

bool json_write_file(const std::filesystem::path& path, PyObject* payload)
{
    std::string data;
    if (!append_json_value(data, payload))
    {
        return false;
    }
    std::filesystem::create_directories(path.parent_path());
    std::ofstream output(path, std::ios::binary);
    if (!output)
    {
        PyErr_SetFromErrno(PyExc_OSError);
        return false;
    }
    output << data;
    return true;
}

long long source_mtime_ns(PyObject* source_path)
{
    PyObject* stat = PyObject_CallMethod(source_path, "stat", nullptr);
    if (stat == nullptr)
    {
        throw std::runtime_error("could not stat cache source path");
    }
    PyObject* mtime = PyObject_GetAttrString(stat, "st_mtime_ns");
    Py_DECREF(stat);
    if (mtime == nullptr)
    {
        throw std::runtime_error("could not read source mtime");
    }
    const long long result = PyLong_AsLongLong(mtime);
    Py_DECREF(mtime);
    if (PyErr_Occurred())
    {
        throw std::runtime_error("invalid source mtime");
    }
    return result;
}

PyObject* parsed_cache_get_or_parse(PyObject*, PyObject* args)
{
    const char* cache_dir = nullptr;
    const char* cache_name = nullptr;
    PyObject* source_path = nullptr;
    long schema_version = 0;
    const char* resource_type = nullptr;
    PyObject* setting_version = Py_None;
    PyObject* profile_id = Py_None;
    PyObject* parser = nullptr;
    int enabled = 1;
    if (!PyArg_ParseTuple(args, "ssOlsOOOp:parsed_cache_get_or_parse", &cache_dir, &cache_name, &source_path,
                          &schema_version, &resource_type, &setting_version, &profile_id, &parser, &enabled))
    {
        return nullptr;
    }
    if (!PyCallable_Check(parser))
    {
        PyErr_SetString(PyExc_TypeError, "parser must be callable");
        return nullptr;
    }
    if (!enabled)
    {
        return PyObject_CallFunctionObjArgs(parser, source_path, nullptr);
    }

    try
    {
        const std::string source = object_to_string(source_path);
        const long long mtime_ns = source_mtime_ns(source_path);
        const std::string key = parsed_cache_key_string(source, resource_type, setting_version, profile_id);
        const std::filesystem::path cache_path = std::filesystem::path(cache_dir) / cache_name / (key + ".json");

        PyObject* cached_payload = json_load_file(cache_path);
        if (cached_payload == nullptr)
        {
            return nullptr;
        }
        if (cached_payload != Py_None)
        {
            PyObject* validate_args = Py_BuildValue("OsLlsOO", cached_payload, source.c_str(), mtime_ns,
                                                    schema_version, resource_type, setting_version, profile_id);
            PyObject* cached_data = validate_args != nullptr ? parsed_cache_validate_payload(nullptr, validate_args) : nullptr;
            Py_XDECREF(validate_args);
            Py_DECREF(cached_payload);
            if (cached_data == nullptr)
            {
                return nullptr;
            }
            if (cached_data != Py_None)
            {
                return cached_data;
            }
            Py_DECREF(cached_data);
        }
        else
        {
            Py_DECREF(cached_payload);
        }

        PyObject* parsed = PyObject_CallFunctionObjArgs(parser, source_path, nullptr);
        if (parsed == nullptr)
        {
            return nullptr;
        }
        PyObject* payload_args = Py_BuildValue("OsLlsOO", parsed, source.c_str(), mtime_ns,
                                               schema_version, resource_type, setting_version, profile_id);
        PyObject* payload = payload_args != nullptr ? parsed_cache_build_payload(nullptr, payload_args) : nullptr;
        Py_XDECREF(payload_args);
        if (payload == nullptr)
        {
            Py_DECREF(parsed);
            return nullptr;
        }
        const bool wrote = json_write_file(cache_path, payload);
        Py_DECREF(payload);
        if (!wrote)
        {
            Py_DECREF(parsed);
            return nullptr;
        }
        return parsed;
    }
    catch (const std::exception& error)
    {
        PyErr_SetString(PyExc_RuntimeError, error.what());
        return nullptr;
    }
}

PyObject* parsed_cache_invalidate(PyObject*, PyObject* args)
{
    const char* cache_dir = nullptr;
    const char* cache_name = nullptr;
    PyObject* source_path = nullptr;
    const char* resource_type = nullptr;
    PyObject* setting_version = Py_None;
    PyObject* profile_id = Py_None;
    if (!PyArg_ParseTuple(args, "ssOs|OO:parsed_cache_invalidate", &cache_dir, &cache_name, &source_path,
                          &resource_type, &setting_version, &profile_id))
    {
        return nullptr;
    }
    try
    {
        const std::string key = parsed_cache_key_string(object_to_string(source_path), resource_type, setting_version, profile_id);
        const std::filesystem::path cache_path = std::filesystem::path(cache_dir) / cache_name / (key + ".json");
        std::error_code error;
        std::filesystem::remove(cache_path, error);
        Py_RETURN_NONE;
    }
    catch (const std::exception& error)
    {
        PyErr_SetString(PyExc_RuntimeError, error.what());
        return nullptr;
    }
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
    PyObject* plugin_objects = nullptr;
    if (!PyArg_ParseTuple(args, "O:build_backend_plugin_payload", &plugin_objects))
    {
        return nullptr;
    }
    PyObject* sequence = PySequence_Fast(plugin_objects, "backend plugins must be a sequence");
    if (sequence == nullptr)
    {
        return nullptr;
    }

    std::vector<PluginEntry> plugins;
    auto cleanup_plugins = [&plugins]() {
        for (PluginEntry& plugin : plugins)
        {
            Py_XDECREF(plugin.slots);
            Py_XDECREF(plugin.address);
            Py_XDECREF(plugin.plugin_name);
            Py_XDECREF(plugin.plugin_version);
        }
    };
    const Py_ssize_t size = PySequence_Fast_GET_SIZE(sequence);
    plugins.reserve(static_cast<std::size_t>(size));
    for (Py_ssize_t index = 0; index < size; ++index)
    {
        PyObject* plugin_object = PySequence_Fast_GET_ITEM(sequence, index);
        PluginEntry plugin;
        PyObject* id = PyObject_CallMethod(plugin_object, "getId", nullptr);
        PyObject* use = id != nullptr ? PyObject_CallMethod(plugin_object, "usePlugin", nullptr) : nullptr;
        if (id == nullptr || use == nullptr)
        {
            Py_XDECREF(id);
            Py_XDECREF(use);
            cleanup_plugins();
            Py_DECREF(sequence);
            return nullptr;
        }
        plugin.id = as_string(id);
        plugin.use = as_bool(use);
        Py_DECREF(id);
        Py_DECREF(use);
        if (plugin.use < 0)
        {
            cleanup_plugins();
            Py_DECREF(sequence);
            return nullptr;
        }
        plugin.slots = PyObject_CallMethod(plugin_object, "getSupportedSlots", nullptr);
        plugin.address = PyObject_CallMethod(plugin_object, "getAddress", nullptr);
        PyObject* port = PyObject_CallMethod(plugin_object, "getPort", nullptr);
        plugin.plugin_name = PyObject_CallMethod(plugin_object, "getPluginId", nullptr);
        plugin.plugin_version = PyObject_CallMethod(plugin_object, "getVersion", nullptr);
        if (plugin.slots == nullptr || plugin.address == nullptr || port == nullptr || plugin.plugin_name == nullptr || plugin.plugin_version == nullptr)
        {
            Py_XDECREF(port);
            Py_XDECREF(plugin.slots);
            Py_XDECREF(plugin.address);
            Py_XDECREF(plugin.plugin_name);
            Py_XDECREF(plugin.plugin_version);
            cleanup_plugins();
            Py_DECREF(sequence);
            return nullptr;
        }
        plugin.port = as_long(port);
        Py_DECREF(port);
        plugins.push_back(plugin);
    }
    std::sort(plugins.begin(), plugins.end(), [](const PluginEntry& left, const PluginEntry& right) { return left.id < right.id; });

    PyObject* result = PyList_New(0);
    if (result == nullptr)
    {
        cleanup_plugins();
        Py_DECREF(sequence);
        return nullptr;
    }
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
            cleanup_plugins();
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
    cleanup_plugins();
    Py_DECREF(sequence);
    return result;
}

PyObject* append_backend_plugin_messages(PyObject*, PyObject* args)
{
    PyObject* slice_message = nullptr;
    PyObject* plugin_objects = nullptr;
    if (!PyArg_ParseTuple(args, "OO:append_backend_plugin_messages", &slice_message, &plugin_objects))
    {
        return nullptr;
    }

    PyObject* payload_args = Py_BuildValue("(O)", plugin_objects);
    PyObject* payloads = payload_args != nullptr ? build_backend_plugin_payload(nullptr, payload_args) : nullptr;
    Py_XDECREF(payload_args);
    if (payloads == nullptr)
    {
        return nullptr;
    }
    PyObject* sequence = PySequence_Fast(payloads, "backend plugin payloads must be a sequence");
    Py_DECREF(payloads);
    if (sequence == nullptr)
    {
        return nullptr;
    }

    const Py_ssize_t size = PySequence_Fast_GET_SIZE(sequence);
    for (Py_ssize_t index = 0; index < size; ++index)
    {
        PyObject* payload = PySequence_Fast_GET_ITEM(sequence, index);
        PyObject* plugin_message = PyObject_CallMethod(slice_message, "addRepeatedMessage", "s", "engine_plugins");
        if (plugin_message == nullptr)
        {
            Py_DECREF(sequence);
            return nullptr;
        }
        if (PyObject_SetAttrString(plugin_message, "id", get_item(payload, "id")) < 0 ||
            PyObject_SetAttrString(plugin_message, "address", get_item(payload, "address")) < 0 ||
            PyObject_SetAttrString(plugin_message, "port", get_item(payload, "port")) < 0 ||
            PyObject_SetAttrString(plugin_message, "plugin_name", get_item(payload, "plugin_name")) < 0 ||
            PyObject_SetAttrString(plugin_message, "plugin_version", get_item(payload, "plugin_version")) < 0)
        {
            Py_DECREF(plugin_message);
            Py_DECREF(sequence);
            return nullptr;
        }
        Py_DECREF(plugin_message);
    }
    Py_DECREF(sequence);
    Py_RETURN_NONE;
}

PyObject* object_to_utf8_bytes(PyObject* object)
{
    PyObject* text = PyObject_Str(object);
    if (text == nullptr)
    {
        return nullptr;
    }
    PyObject* bytes = PyUnicode_AsEncodedString(text, "utf-8", "strict");
    Py_DECREF(text);
    return bytes;
}

int append_setting_message(PyObject* settings_message, PyObject* name, PyObject* value)
{
    PyObject* setting = PyObject_CallMethod(settings_message, "addRepeatedMessage", "s", "settings");
    if (setting == nullptr)
    {
        return -1;
    }
    PyObject* bytes = object_to_utf8_bytes(value);
    if (bytes == nullptr)
    {
        Py_DECREF(setting);
        return -1;
    }
    const int result = PyObject_SetAttrString(setting, "name", name) < 0 ||
        PyObject_SetAttrString(setting, "value", bytes) < 0 ? -1 : 0;
    Py_DECREF(bytes);
    Py_DECREF(setting);
    return result;
}

int rounded_long_from_object(PyObject* object, long& result)
{
    PyObject* number = PyNumber_Float(object);
    if (number == nullptr)
    {
        return -1;
    }
    const double value = PyFloat_AsDouble(number);
    Py_DECREF(number);
    if (PyErr_Occurred())
    {
        return -1;
    }
    if (!std::isfinite(value))
    {
        PyErr_SetString(PyExc_ValueError, "cannot convert non-finite limit_to_extruder to integer");
        return -1;
    }
    result = static_cast<long>(std::nearbyint(value));
    return 0;
}

PyObject* append_global_settings_message(PyObject*, PyObject* args)
{
    PyObject* slice_message = nullptr;
    PyObject* settings = nullptr;
    if (!PyArg_ParseTuple(args, "OO:append_global_settings_message", &slice_message, &settings))
    {
        return nullptr;
    }
    if (!PyDict_Check(settings))
    {
        PyErr_SetString(PyExc_TypeError, "settings must be a dict");
        return nullptr;
    }

    PyObject* global_settings = PyObject_CallMethod(slice_message, "getMessage", "s", "global_settings");
    if (global_settings == nullptr)
    {
        return nullptr;
    }

    PyObject* key = nullptr;
    PyObject* value = nullptr;
    Py_ssize_t position = 0;
    while (PyDict_Next(settings, &position, &key, &value))
    {
        if (append_setting_message(global_settings, key, value) < 0)
        {
            Py_DECREF(global_settings);
            return nullptr;
        }
    }

    Py_DECREF(global_settings);
    Py_RETURN_NONE;
}

PyObject* append_global_inherits_stack_message(PyObject*, PyObject* args)
{
    PyObject* slice_message = nullptr;
    PyObject* stack = nullptr;
    if (!PyArg_ParseTuple(args, "OO:append_global_inherits_stack_message", &slice_message, &stack))
    {
        return nullptr;
    }

    PyObject* keys = PyObject_CallMethod(stack, "getAllKeys", nullptr);
    PyObject* key_sequence = keys != nullptr ? PySequence_Fast(keys, "stack keys must be a sequence") : nullptr;
    Py_XDECREF(keys);
    if (key_sequence == nullptr)
    {
        return nullptr;
    }

    const Py_ssize_t count = PySequence_Fast_GET_SIZE(key_sequence);
    for (Py_ssize_t index = 0; index < count; ++index)
    {
        PyObject* key = PySequence_Fast_GET_ITEM(key_sequence, index);
        PyObject* limit = PyObject_CallMethod(stack, "getProperty", "Os", key, "limit_to_extruder");
        if (limit == nullptr)
        {
            Py_DECREF(key_sequence);
            return nullptr;
        }
        long extruder_position = 0;
        const int rounded = rounded_long_from_object(limit, extruder_position);
        Py_DECREF(limit);
        if (rounded < 0)
        {
            Py_DECREF(key_sequence);
            return nullptr;
        }
        if (extruder_position >= 0)
        {
            PyObject* setting_extruder = PyObject_CallMethod(slice_message, "addRepeatedMessage", "s", "limit_to_extruder");
            PyObject* extruder = setting_extruder != nullptr ? PyLong_FromLong(extruder_position) : nullptr;
            if (setting_extruder == nullptr || extruder == nullptr ||
                PyObject_SetAttrString(setting_extruder, "name", key) < 0 ||
                PyObject_SetAttrString(setting_extruder, "extruder", extruder) < 0)
            {
                Py_XDECREF(extruder);
                Py_XDECREF(setting_extruder);
                Py_DECREF(key_sequence);
                return nullptr;
            }
            Py_DECREF(extruder);
            Py_DECREF(setting_extruder);
        }
    }

    Py_DECREF(key_sequence);
    Py_RETURN_NONE;
}

PyObject* append_extruder_settings_message(PyObject*, PyObject* args)
{
    PyObject* slice_message = nullptr;
    PyObject* stack = nullptr;
    PyObject* settings = nullptr;
    if (!PyArg_ParseTuple(args, "OOO:append_extruder_settings_message", &slice_message, &stack, &settings))
    {
        return nullptr;
    }
    if (!PyDict_Check(settings))
    {
        PyErr_SetString(PyExc_TypeError, "settings must be a dict");
        return nullptr;
    }

    PyObject* message = PyObject_CallMethod(slice_message, "addRepeatedMessage", "s", "extruders");
    PyObject* position = message != nullptr ? PyObject_CallMethod(stack, "getMetaDataEntry", "s", "position") : nullptr;
    PyObject* position_long = position != nullptr ? PyNumber_Long(position) : nullptr;
    Py_XDECREF(position);
    if (message == nullptr || position_long == nullptr ||
        PyObject_SetAttrString(message, "id", position_long) < 0)
    {
        Py_XDECREF(position_long);
        Py_XDECREF(message);
        return nullptr;
    }
    Py_DECREF(position_long);

    PyObject* next_stack = PyObject_CallMethod(stack, "getNextStack", nullptr);
    PyObject* global_definition = next_stack != nullptr ? PyObject_CallMethod(next_stack, "getBottom", nullptr) : nullptr;
    Py_XDECREF(next_stack);
    PyObject* own_definition = global_definition != nullptr ? PyObject_CallMethod(stack, "getBottom", nullptr) : nullptr;
    if (global_definition == nullptr || own_definition == nullptr)
    {
        Py_XDECREF(global_definition);
        Py_XDECREF(own_definition);
        Py_DECREF(message);
        return nullptr;
    }

    PyObject* settings_message = PyObject_CallMethod(message, "getMessage", "s", "settings");
    if (settings_message == nullptr)
    {
        Py_DECREF(global_definition);
        Py_DECREF(own_definition);
        Py_DECREF(message);
        return nullptr;
    }

    PyObject* key = nullptr;
    PyObject* value = nullptr;
    Py_ssize_t dict_position = 0;
    while (PyDict_Next(settings, &dict_position, &key, &value))
    {
        PyObject* global_settable = PyObject_CallMethod(global_definition, "getProperty", "Os", key, "settable_per_extruder");
        if (global_settable == nullptr)
        {
            Py_DECREF(settings_message);
            Py_DECREF(global_definition);
            Py_DECREF(own_definition);
            Py_DECREF(message);
            return nullptr;
        }
        const int global_enabled = PyObject_IsTrue(global_settable);
        Py_DECREF(global_settable);
        if (global_enabled < 0)
        {
            Py_DECREF(settings_message);
            Py_DECREF(global_definition);
            Py_DECREF(own_definition);
            Py_DECREF(message);
            return nullptr;
        }
        if (!global_enabled)
        {
            PyObject* own_settable = PyObject_CallMethod(own_definition, "getProperty", "Os", key, "settable_per_extruder");
            const int own_enabled = own_settable != nullptr ? PyObject_IsTrue(own_settable) : -1;
            Py_XDECREF(own_settable);
            if (own_enabled < 0)
            {
                Py_DECREF(settings_message);
                Py_DECREF(global_definition);
                Py_DECREF(own_definition);
                Py_DECREF(message);
                return nullptr;
            }
            if (!own_enabled)
            {
                continue;
            }
        }
        if (append_setting_message(settings_message, key, value) < 0)
        {
            Py_DECREF(settings_message);
            Py_DECREF(global_definition);
            Py_DECREF(own_definition);
            Py_DECREF(message);
            return nullptr;
        }
    }

    Py_DECREF(settings_message);
    Py_DECREF(global_definition);
    Py_DECREF(own_definition);
    Py_DECREF(message);
    Py_RETURN_NONE;
}

PyObject* append_all_extruder_settings_messages(PyObject*, PyObject* args)
{
    PyObject* slice_message = nullptr;
    PyObject* global_stack = nullptr;
    PyObject* settings_cache = nullptr;
    if (!PyArg_ParseTuple(args, "OOO:append_all_extruder_settings_messages", &slice_message, &global_stack, &settings_cache))
    {
        return nullptr;
    }
    if (!PyDict_Check(settings_cache))
    {
        PyErr_SetString(PyExc_TypeError, "settings cache must be a dict");
        return nullptr;
    }

    PyObject* extruder_list = PyObject_GetAttrString(global_stack, "extruderList");
    PyObject* sequence = extruder_list != nullptr ? PySequence_Fast(extruder_list, "extruderList must be a sequence") : nullptr;
    Py_XDECREF(extruder_list);
    if (sequence == nullptr)
    {
        return nullptr;
    }

    const Py_ssize_t count = PySequence_Fast_GET_SIZE(sequence);
    for (Py_ssize_t index = 0; index < count; ++index)
    {
        PyObject* extruder_stack = PySequence_Fast_GET_ITEM(sequence, index);
        PyObject* extruder_nr = PyObject_CallMethod(extruder_stack, "getProperty", "ss", "extruder_nr", "value");
        PyObject* cache_key = extruder_nr != nullptr ? PyObject_Str(extruder_nr) : nullptr;
        Py_XDECREF(extruder_nr);
        PyObject* cached_settings = cache_key != nullptr ? PyDict_GetItemWithError(settings_cache, cache_key) : nullptr;
        if (cache_key == nullptr || (cached_settings == nullptr && PyErr_Occurred()))
        {
            Py_XDECREF(cache_key);
            Py_DECREF(sequence);
            return nullptr;
        }
        if (cached_settings == nullptr)
        {
            PyErr_SetObject(PyExc_KeyError, cache_key);
            Py_DECREF(cache_key);
            Py_DECREF(sequence);
            return nullptr;
        }
        PyObject* settings = PyDict_Copy(cached_settings);
        Py_DECREF(cache_key);
        if (settings == nullptr)
        {
            Py_DECREF(sequence);
            return nullptr;
        }

        PyObject* material = PyObject_GetAttrString(extruder_stack, "material");
        PyObject* material_guid = material != nullptr ? PyObject_CallMethod(material, "getMetaDataEntry", "ss", "GUID", "") : nullptr;
        Py_XDECREF(material);
        if (material_guid == nullptr || PyDict_SetItemString(settings, "material_guid", material_guid) < 0)
        {
            Py_XDECREF(material_guid);
            Py_DECREF(settings);
            Py_DECREF(sequence);
            return nullptr;
        }
        Py_DECREF(material_guid);

        PyObject* append_args = PyTuple_Pack(3, slice_message, extruder_stack, settings);
        PyObject* append_result = append_args != nullptr ? append_extruder_settings_message(nullptr, append_args) : nullptr;
        Py_XDECREF(append_args);
        Py_DECREF(settings);
        if (append_result == nullptr)
        {
            Py_DECREF(sequence);
            return nullptr;
        }
        Py_DECREF(append_result);
    }

    Py_DECREF(sequence);
    Py_RETURN_NONE;
}

int add_setting_relations(PyObject* relations_set, PyObject* relations, PyObject* requires_target_type)
{
    PyObject* sequence = PySequence_Fast(relations, "relations must be a sequence");
    if (sequence == nullptr)
    {
        return -1;
    }
    const Py_ssize_t count = PySequence_Fast_GET_SIZE(sequence);
    for (Py_ssize_t index = 0; index < count; ++index)
    {
        PyObject* relation = PySequence_Fast_GET_ITEM(sequence, index);
        PyObject* role = PyObject_GetAttrString(relation, "role");
        if (role == nullptr)
        {
            Py_DECREF(sequence);
            return -1;
        }
        const bool is_value_role = PyUnicode_Check(role) && PyUnicode_CompareWithASCIIString(role, "value") == 0;
        const bool is_limit_role = PyUnicode_Check(role) && PyUnicode_CompareWithASCIIString(role, "limit_to_extruder") == 0;
        Py_DECREF(role);
        if (!is_value_role && !is_limit_role)
        {
            continue;
        }

        PyObject* type = PyObject_GetAttrString(relation, "type");
        if (type == nullptr)
        {
            Py_DECREF(sequence);
            return -1;
        }
        const int is_requires_target = PyObject_RichCompareBool(type, requires_target_type, Py_EQ);
        Py_DECREF(type);
        if (is_requires_target < 0)
        {
            Py_DECREF(sequence);
            return -1;
        }
        if (is_requires_target)
        {
            continue;
        }

        PyObject* target = PyObject_GetAttrString(relation, "target");
        PyObject* target_key = target != nullptr ? PyObject_GetAttrString(target, "key") : nullptr;
        PyObject* target_relations = target != nullptr ? PyObject_GetAttrString(target, "relations") : nullptr;
        Py_XDECREF(target);
        if (target_key == nullptr || target_relations == nullptr)
        {
            Py_XDECREF(target_key);
            Py_XDECREF(target_relations);
            Py_DECREF(sequence);
            return -1;
        }
        const int add_key_result = PySet_Add(relations_set, target_key);
        Py_DECREF(target_key);
        if (add_key_result < 0 || add_setting_relations(relations_set, target_relations, requires_target_type) < 0)
        {
            Py_DECREF(target_relations);
            Py_DECREF(sequence);
            return -1;
        }
        Py_DECREF(target_relations);
    }
    Py_DECREF(sequence);
    return 0;
}

PyObject* check_stack_for_errors(PyObject*, PyObject* args)
{
    PyObject* stack = nullptr;
    PyObject* invalid_states = nullptr;
    PyObject* requires_target_type = nullptr;
    PyObject* validator_getter = nullptr;
    if (!PyArg_ParseTuple(args, "OOOO:check_stack_for_errors", &stack, &invalid_states, &requires_target_type, &validator_getter))
    {
        return nullptr;
    }

    PyObject* top = PyObject_CallMethod(stack, "getTop", nullptr);
    PyObject* changed_keys_source = top != nullptr ? PyObject_CallMethod(top, "getAllKeys", nullptr) : nullptr;
    PyObject* changed_keys = changed_keys_source != nullptr ? PySet_New(changed_keys_source) : nullptr;
    if (top == nullptr || changed_keys_source == nullptr || changed_keys == nullptr)
    {
        Py_XDECREF(top);
        Py_XDECREF(changed_keys_source);
        Py_XDECREF(changed_keys);
        return nullptr;
    }

    PyObject* source_iterator = PyObject_GetIter(changed_keys_source);
    Py_DECREF(changed_keys_source);
    if (source_iterator == nullptr)
    {
        Py_DECREF(changed_keys);
        Py_DECREF(top);
        return nullptr;
    }
    PyObject* key = nullptr;
    while ((key = PyIter_Next(source_iterator)) != nullptr)
    {
        PyObject* instance = PyObject_CallMethod(top, "getInstance", "O", key);
        if (instance == nullptr)
        {
            Py_DECREF(key);
            Py_DECREF(source_iterator);
            Py_DECREF(changed_keys);
            Py_DECREF(top);
            return nullptr;
        }
        if (instance != Py_None)
        {
            PyObject* definition = PyObject_GetAttrString(instance, "definition");
            PyObject* relations = definition != nullptr ? PyObject_GetAttrString(definition, "relations") : nullptr;
            Py_XDECREF(definition);
            if (relations == nullptr || add_setting_relations(changed_keys, relations, requires_target_type) < 0)
            {
                Py_XDECREF(relations);
                Py_DECREF(instance);
                Py_DECREF(key);
                Py_DECREF(source_iterator);
                Py_DECREF(changed_keys);
                Py_DECREF(top);
                return nullptr;
            }
            Py_DECREF(relations);
        }
        Py_DECREF(instance);
        Py_DECREF(key);
    }
    Py_DECREF(source_iterator);
    Py_DECREF(top);
    if (PyErr_Occurred())
    {
        Py_DECREF(changed_keys);
        return nullptr;
    }

    PyObject* invalid_sequence = PySequence_Fast(invalid_states, "invalid states must be a sequence");
    if (invalid_sequence == nullptr)
    {
        Py_DECREF(changed_keys);
        return nullptr;
    }
    PyObject* changed_iterator = PyObject_GetIter(changed_keys);
    Py_DECREF(changed_keys);
    if (changed_iterator == nullptr)
    {
        Py_DECREF(invalid_sequence);
        return nullptr;
    }

    while ((key = PyIter_Next(changed_iterator)) != nullptr)
    {
        PyObject* enabled = PyObject_CallMethod(stack, "getProperty", "Os", key, "enabled");
        if (enabled == nullptr)
        {
            Py_DECREF(key);
            Py_DECREF(changed_iterator);
            Py_DECREF(invalid_sequence);
            return nullptr;
        }
        const int is_enabled = PyObject_IsTrue(enabled);
        Py_DECREF(enabled);
        if (is_enabled < 0)
        {
            Py_DECREF(key);
            Py_DECREF(changed_iterator);
            Py_DECREF(invalid_sequence);
            return nullptr;
        }
        if (!is_enabled)
        {
            Py_DECREF(key);
            continue;
        }

        PyObject* validation_state = PyObject_CallMethod(stack, "getProperty", "Os", key, "validationState");
        if (validation_state == nullptr)
        {
            Py_DECREF(key);
            Py_DECREF(changed_iterator);
            Py_DECREF(invalid_sequence);
            return nullptr;
        }
        if (validation_state == Py_None)
        {
            Py_DECREF(validation_state);
            PyObject* definition = PyObject_CallMethod(stack, "getSettingDefinition", "O", key);
            PyObject* definition_type = definition != nullptr ? PyObject_GetAttrString(definition, "type") : nullptr;
            Py_XDECREF(definition);
            PyObject* validator_type = definition_type != nullptr ? PyObject_CallFunctionObjArgs(validator_getter, definition_type, nullptr) : nullptr;
            Py_XDECREF(definition_type);
            if (validator_type == nullptr)
            {
                Py_DECREF(key);
                Py_DECREF(changed_iterator);
                Py_DECREF(invalid_sequence);
                return nullptr;
            }
            const int has_validator = PyObject_IsTrue(validator_type);
            if (has_validator < 0)
            {
                Py_DECREF(validator_type);
                Py_DECREF(key);
                Py_DECREF(changed_iterator);
                Py_DECREF(invalid_sequence);
                return nullptr;
            }
            if (has_validator)
            {
                PyObject* validator = PyObject_CallFunctionObjArgs(validator_type, key, nullptr);
                validation_state = validator != nullptr ? PyObject_CallFunctionObjArgs(validator, stack, nullptr) : nullptr;
                Py_XDECREF(validator);
                Py_DECREF(validator_type);
                if (validation_state == nullptr)
                {
                    Py_DECREF(key);
                    Py_DECREF(changed_iterator);
                    Py_DECREF(invalid_sequence);
                    return nullptr;
                }
            }
            else
            {
                Py_DECREF(validator_type);
                Py_INCREF(Py_None);
                validation_state = Py_None;
            }
        }

        const Py_ssize_t invalid_count = PySequence_Fast_GET_SIZE(invalid_sequence);
        for (Py_ssize_t invalid_index = 0; invalid_index < invalid_count; ++invalid_index)
        {
            const int is_invalid = PyObject_RichCompareBool(validation_state, PySequence_Fast_GET_ITEM(invalid_sequence, invalid_index), Py_EQ);
            if (is_invalid < 0)
            {
                Py_DECREF(validation_state);
                Py_DECREF(key);
                Py_DECREF(changed_iterator);
                Py_DECREF(invalid_sequence);
                return nullptr;
            }
            if (is_invalid)
            {
                PyObject* result = PyTuple_Pack(2, key, validation_state);
                Py_DECREF(validation_state);
                Py_DECREF(key);
                Py_DECREF(changed_iterator);
                Py_DECREF(invalid_sequence);
                return result;
            }
        }
        Py_DECREF(validation_state);
        Py_DECREF(key);
    }
    Py_DECREF(changed_iterator);
    Py_DECREF(invalid_sequence);
    if (PyErr_Occurred())
    {
        return nullptr;
    }
    Py_RETURN_NONE;
}

PyObject* check_scene_nodes_for_setting_errors(PyObject*, PyObject* args)
{
    PyObject* root = nullptr;
    PyObject* depth_first_iterator_class = nullptr;
    PyObject* node_type = nullptr;
    PyObject* invalid_states = nullptr;
    PyObject* requires_target_type = nullptr;
    PyObject* validator_getter = nullptr;
    if (!PyArg_ParseTuple(args, "OOOOOO:check_scene_nodes_for_setting_errors", &root, &depth_first_iterator_class, &node_type,
                          &invalid_states, &requires_target_type, &validator_getter))
    {
        return nullptr;
    }

    PyObject* iterator = call_iterator_class(depth_first_iterator_class, root);
    if (iterator == nullptr)
    {
        return nullptr;
    }

    PyObject* node = nullptr;
    while ((node = PyIter_Next(iterator)) != nullptr)
    {
        const int is_cura_node = PyObject_IsInstance(node, node_type);
        if (is_cura_node < 0)
        {
            Py_DECREF(node);
            Py_DECREF(iterator);
            return nullptr;
        }
        if (!is_cura_node)
        {
            Py_DECREF(node);
            continue;
        }
        PyObject* selectable = PyObject_CallMethod(node, "isSelectable", nullptr);
        const int is_selectable = selectable != nullptr ? PyObject_IsTrue(selectable) : -1;
        Py_XDECREF(selectable);
        if (is_selectable < 0)
        {
            Py_DECREF(node);
            Py_DECREF(iterator);
            return nullptr;
        }
        if (!is_selectable)
        {
            Py_DECREF(node);
            continue;
        }

        PyObject* stack = call_node_decoration(node, "getStack");
        Py_DECREF(node);
        if (stack == nullptr)
        {
            Py_DECREF(iterator);
            return nullptr;
        }
        PyObject* check_args = PyTuple_Pack(4, stack, invalid_states, requires_target_type, validator_getter);
        Py_DECREF(stack);
        PyObject* check_result = check_args != nullptr ? check_stack_for_errors(nullptr, check_args) : nullptr;
        Py_XDECREF(check_args);
        if (check_result == nullptr)
        {
            Py_DECREF(iterator);
            return nullptr;
        }
        if (check_result != Py_None)
        {
            Py_DECREF(iterator);
            return check_result;
        }
        Py_DECREF(check_result);
    }
    Py_DECREF(iterator);
    if (PyErr_Occurred())
    {
        return nullptr;
    }
    Py_RETURN_NONE;
}

PyObject* append_per_object_settings_message(PyObject*, PyObject* args)
{
    PyObject* message = nullptr;
    PyObject* node = nullptr;
    PyObject* requires_target_type = nullptr;
    if (!PyArg_ParseTuple(args, "OOO:append_per_object_settings_message", &message, &node, &requires_target_type))
    {
        return nullptr;
    }

    PyObject* stack = call_node_decoration(node, "getStack");
    if (stack == nullptr)
    {
        return nullptr;
    }
    const int has_stack = PyObject_IsTrue(stack);
    if (has_stack < 0)
    {
        Py_DECREF(stack);
        return nullptr;
    }
    if (!has_stack)
    {
        Py_DECREF(stack);
        Py_RETURN_NONE;
    }

    PyObject* top = PyObject_CallMethod(stack, "getTop", nullptr);
    PyObject* changed_keys_source = top != nullptr ? PyObject_CallMethod(top, "getAllKeys", nullptr) : nullptr;
    PyObject* changed_keys = changed_keys_source != nullptr ? PySet_New(changed_keys_source) : nullptr;
    if (changed_keys_source == nullptr || changed_keys == nullptr)
    {
        Py_XDECREF(changed_keys_source);
        Py_XDECREF(changed_keys);
        Py_XDECREF(top);
        Py_DECREF(stack);
        return nullptr;
    }

    PyObject* source_iterator = PyObject_GetIter(changed_keys_source);
    Py_DECREF(changed_keys_source);
    if (source_iterator == nullptr)
    {
        Py_DECREF(changed_keys);
        Py_DECREF(top);
        Py_DECREF(stack);
        return nullptr;
    }
    PyObject* key = nullptr;
    while ((key = PyIter_Next(source_iterator)) != nullptr)
    {
        PyObject* instance = PyObject_CallMethod(top, "getInstance", "O", key);
        Py_DECREF(key);
        PyObject* definition = instance != nullptr ? PyObject_GetAttrString(instance, "definition") : nullptr;
        Py_XDECREF(instance);
        PyObject* relations = definition != nullptr ? PyObject_GetAttrString(definition, "relations") : nullptr;
        Py_XDECREF(definition);
        if (relations == nullptr || add_setting_relations(changed_keys, relations, requires_target_type) < 0)
        {
            Py_XDECREF(relations);
            Py_DECREF(source_iterator);
            Py_DECREF(changed_keys);
            Py_DECREF(top);
            Py_DECREF(stack);
            return nullptr;
        }
        Py_DECREF(relations);
    }
    Py_DECREF(source_iterator);
    Py_DECREF(top);
    if (PyErr_Occurred())
    {
        Py_DECREF(changed_keys);
        Py_DECREF(stack);
        return nullptr;
    }

    PyObject* extruder_key = PyUnicode_FromString("extruder_nr");
    if (extruder_key == nullptr || PySet_Add(changed_keys, extruder_key) < 0)
    {
        Py_XDECREF(extruder_key);
        Py_DECREF(changed_keys);
        Py_DECREF(stack);
        return nullptr;
    }
    Py_DECREF(extruder_key);

    PyObject* changed_iterator = PyObject_GetIter(changed_keys);
    if (changed_iterator == nullptr)
    {
        Py_DECREF(changed_keys);
        Py_DECREF(stack);
        return nullptr;
    }
    while ((key = PyIter_Next(changed_iterator)) != nullptr)
    {
        PyObject* limit = PyObject_CallMethod(stack, "getProperty", "Os", key, "limit_to_extruder");
        long extruder = 0;
        const int rounded = limit != nullptr ? rounded_long_from_object(limit, extruder) : -1;
        Py_XDECREF(limit);
        if (rounded < 0)
        {
            Py_DECREF(key);
            Py_DECREF(changed_iterator);
            Py_DECREF(changed_keys);
            Py_DECREF(stack);
            return nullptr;
        }
        PyObject* value = PyObject_CallMethod(stack, "getProperty", "Os", key, "value");
        if (value == nullptr)
        {
            Py_DECREF(key);
            Py_DECREF(changed_iterator);
            Py_DECREF(changed_keys);
            Py_DECREF(stack);
            return nullptr;
        }
        const int append_result = append_setting_message(message, key, value);
        Py_DECREF(value);
        Py_DECREF(key);
        if (append_result < 0)
        {
            Py_DECREF(changed_iterator);
            Py_DECREF(changed_keys);
            Py_DECREF(stack);
            return nullptr;
        }
    }
    Py_DECREF(changed_iterator);
    Py_DECREF(changed_keys);
    Py_DECREF(stack);
    if (PyErr_Occurred())
    {
        return nullptr;
    }
    Py_RETURN_NONE;
}

int record_disabled_extruder(std::vector<long>& disabled_extruders, long extruder)
{
    if (std::find(disabled_extruders.begin(), disabled_extruders.end(), extruder) == disabled_extruders.end())
    {
        disabled_extruders.push_back(extruder);
    }
    return 0;
}

int check_slice_node_extruders(PyObject* node, const std::vector<int>& extruders_enabled, std::vector<long>& disabled_extruders)
{
    PyObject* anti_overhang = call_node_decoration(node, "isAntiOverhangMesh");
    if (anti_overhang == nullptr)
    {
        return -1;
    }
    const int anti_overhang_value = as_bool(anti_overhang);
    Py_DECREF(anti_overhang);
    if (anti_overhang_value < 0)
    {
        return -1;
    }
    if (anti_overhang_value)
    {
        return 0;
    }

    PyObject* painted_extruders = call_node_decoration(node, "getPaintedExtruders");
    if (painted_extruders == nullptr)
    {
        return -1;
    }
    const int has_painted_extruders = as_bool(painted_extruders);
    if (has_painted_extruders < 0)
    {
        Py_DECREF(painted_extruders);
        return -1;
    }

    PyObject* used_extruders = nullptr;
    if (has_painted_extruders)
    {
        used_extruders = PySequence_Fast(painted_extruders, "painted extruders must be a sequence");
        Py_DECREF(painted_extruders);
        if (used_extruders == nullptr)
        {
            return -1;
        }
    }
    else
    {
        Py_DECREF(painted_extruders);
        PyObject* active_extruder = call_node_decoration(node, "getActiveExtruderPosition");
        if (active_extruder == nullptr)
        {
            return -1;
        }
        used_extruders = PyTuple_Pack(1, active_extruder);
        Py_DECREF(active_extruder);
        if (used_extruders == nullptr)
        {
            return -1;
        }
    }

    const Py_ssize_t extruder_count = static_cast<Py_ssize_t>(extruders_enabled.size());
    const Py_ssize_t used_count = PySequence_Fast_GET_SIZE(used_extruders);
    int has_disabled_extruder = 0;
    for (Py_ssize_t index = 0; index < used_count; ++index)
    {
        PyObject* used_object = PySequence_Fast_GET_ITEM(used_extruders, index);
        const long used_extruder = PyLong_AsLong(used_object);
        if (PyErr_Occurred())
        {
            Py_DECREF(used_extruders);
            return -1;
        }
        if (used_extruder >= extruder_count)
        {
            continue;
        }
        const Py_ssize_t enabled_index = used_extruder >= 0 ? static_cast<Py_ssize_t>(used_extruder) : extruder_count + static_cast<Py_ssize_t>(used_extruder);
        if (enabled_index < 0)
        {
            Py_DECREF(used_extruders);
            PyErr_SetString(PyExc_IndexError, "extruder index out of range");
            return -1;
        }
        if (!extruders_enabled[static_cast<std::size_t>(enabled_index)])
        {
            record_disabled_extruder(disabled_extruders, used_extruder);
            has_disabled_extruder = 1;
        }
    }

    Py_DECREF(used_extruders);
    return has_disabled_extruder;
}

PyObject* filter_slice_object_groups(PyObject*, PyObject* args)
{
    PyObject* object_groups = nullptr;
    PyObject* extruders_source = nullptr;
    if (!PyArg_ParseTuple(args, "OO:filter_slice_object_groups", &object_groups, &extruders_source))
    {
        return nullptr;
    }

    PyObject* groups_sequence = PySequence_Fast(object_groups, "object groups must be a sequence");
    if (groups_sequence == nullptr)
    {
        return nullptr;
    }
    bool extruders_from_global_stack = true;
    PyObject* extruder_list = PyObject_GetAttrString(extruders_source, "extruderList");
    if (extruder_list == nullptr)
    {
        if (!PyErr_ExceptionMatches(PyExc_AttributeError))
        {
            Py_DECREF(groups_sequence);
            return nullptr;
        }
        PyErr_Clear();
        extruders_from_global_stack = false;
        Py_INCREF(extruders_source);
        extruder_list = extruders_source;
    }
    PyObject* extruders_sequence = PySequence_Fast(extruder_list, "extruders enabled must be a sequence");
    Py_DECREF(extruder_list);
    if (extruders_sequence == nullptr)
    {
        Py_DECREF(groups_sequence);
        return nullptr;
    }

    std::vector<int> extruders_enabled;
    const Py_ssize_t extruder_count = PySequence_Fast_GET_SIZE(extruders_sequence);
    extruders_enabled.reserve(static_cast<std::size_t>(extruder_count));
    for (Py_ssize_t index = 0; index < extruder_count; ++index)
    {
        PyObject* extruder = PySequence_Fast_GET_ITEM(extruders_sequence, index);
        PyObject* enabled_object = PyObject_GetAttrString(extruder, "isEnabled");
        if (enabled_object == nullptr)
        {
            if (!PyErr_ExceptionMatches(PyExc_AttributeError))
            {
                Py_DECREF(extruders_sequence);
                Py_DECREF(groups_sequence);
                return nullptr;
            }
            if (extruders_from_global_stack)
            {
                Py_DECREF(extruders_sequence);
                Py_DECREF(groups_sequence);
                return nullptr;
            }
            PyErr_Clear();
            enabled_object = extruder;
            Py_INCREF(enabled_object);
        }
        const int enabled = PyObject_IsTrue(enabled_object);
        Py_DECREF(enabled_object);
        if (enabled < 0)
        {
            Py_DECREF(extruders_sequence);
            Py_DECREF(groups_sequence);
            return nullptr;
        }
        extruders_enabled.push_back(enabled);
    }
    Py_DECREF(extruders_sequence);

    PyObject* filtered_groups = PyList_New(0);
    if (filtered_groups == nullptr)
    {
        Py_DECREF(groups_sequence);
        return nullptr;
    }

    std::vector<long> disabled_extruders;
    const Py_ssize_t group_count = PySequence_Fast_GET_SIZE(groups_sequence);
    for (Py_ssize_t group_index = 0; group_index < group_count; ++group_index)
    {
        PyObject* group = PySequence_Fast_GET_ITEM(groups_sequence, group_index);
        PyObject* group_sequence = PySequence_Fast(group, "object group must be a sequence");
        if (group_sequence == nullptr)
        {
            Py_DECREF(filtered_groups);
            Py_DECREF(groups_sequence);
            return nullptr;
        }
        int skip_group = 0;
        const Py_ssize_t node_count = PySequence_Fast_GET_SIZE(group_sequence);
        for (Py_ssize_t node_index = 0; node_index < node_count; ++node_index)
        {
            PyObject* node = PySequence_Fast_GET_ITEM(group_sequence, node_index);
            const int node_has_disabled_extruder = check_slice_node_extruders(node, extruders_enabled, disabled_extruders);
            if (node_has_disabled_extruder < 0)
            {
                Py_DECREF(group_sequence);
                Py_DECREF(filtered_groups);
                Py_DECREF(groups_sequence);
                return nullptr;
            }
            if (node_has_disabled_extruder)
            {
                skip_group = 1;
            }
        }
        Py_DECREF(group_sequence);
        if (!skip_group)
        {
            if (PyList_Append(filtered_groups, group) < 0)
            {
                Py_DECREF(filtered_groups);
                Py_DECREF(groups_sequence);
                return nullptr;
            }
        }
    }
    Py_DECREF(groups_sequence);

    std::sort(disabled_extruders.begin(), disabled_extruders.end());
    PyObject* disabled_list = PyList_New(static_cast<Py_ssize_t>(disabled_extruders.size()));
    if (disabled_list == nullptr)
    {
        Py_DECREF(filtered_groups);
        return nullptr;
    }
    for (Py_ssize_t index = 0; index < static_cast<Py_ssize_t>(disabled_extruders.size()); ++index)
    {
        PyObject* value = PyLong_FromLong(disabled_extruders[static_cast<std::size_t>(index)]);
        if (value == nullptr)
        {
            Py_DECREF(disabled_list);
            Py_DECREF(filtered_groups);
            return nullptr;
        }
        PyList_SET_ITEM(disabled_list, index, value);
    }

    PyObject* result = PyDict_New();
    if (result == nullptr ||
        PyDict_SetItemString(result, "groups", filtered_groups) < 0 ||
        PyDict_SetItemString(result, "disabled_extruders", disabled_list) < 0)
    {
        Py_XDECREF(result);
        Py_DECREF(disabled_list);
        Py_DECREF(filtered_groups);
        return nullptr;
    }
    Py_DECREF(disabled_list);
    Py_DECREF(filtered_groups);
    return result;
}

PyObject* remove_build_plate_layer_data(PyObject*, PyObject* args)
{
    PyObject* nodes = nullptr;
    long build_plate = 0;
    if (!PyArg_ParseTuple(args, "Ol:remove_build_plate_layer_data", &nodes, &build_plate))
    {
        return nullptr;
    }

    PyObject* iterator = PyObject_GetIter(nodes);
    if (iterator == nullptr)
    {
        return nullptr;
    }

    PyObject* node = nullptr;
    while ((node = PyIter_Next(iterator)) != nullptr)
    {
        PyObject* layer_data = call_node_decoration(node, "getLayerData");
        if (layer_data == nullptr)
        {
            Py_DECREF(node);
            Py_DECREF(iterator);
            return nullptr;
        }
        const int has_layer_data = as_bool(layer_data);
        Py_DECREF(layer_data);
        if (has_layer_data < 0)
        {
            Py_DECREF(node);
            Py_DECREF(iterator);
            return nullptr;
        }
        if (!has_layer_data)
        {
            Py_DECREF(node);
            continue;
        }

        PyObject* node_build_plate = call_node_decoration(node, "getBuildPlateNumber");
        if (node_build_plate == nullptr)
        {
            Py_DECREF(node);
            Py_DECREF(iterator);
            return nullptr;
        }
        const int matches_build_plate = object_equals_long(node_build_plate, build_plate);
        Py_DECREF(node_build_plate);
        if (matches_build_plate < 0)
        {
            Py_DECREF(node);
            Py_DECREF(iterator);
            return nullptr;
        }
        if (!matches_build_plate)
        {
            Py_DECREF(node);
            continue;
        }

        PyObject* parent = call_node_method(node, "getParent");
        if (parent == nullptr)
        {
            Py_DECREF(node);
            Py_DECREF(iterator);
            return nullptr;
        }
        PyObject* removed = PyObject_CallMethod(parent, "removeChild", "O", node);
        Py_DECREF(parent);
        Py_DECREF(node);
        Py_DECREF(iterator);
        if (removed == nullptr)
        {
            return nullptr;
        }
        Py_DECREF(removed);
        Py_RETURN_TRUE;
    }

    Py_DECREF(iterator);
    if (PyErr_Occurred())
    {
        return nullptr;
    }
    Py_RETURN_FALSE;
}

int node_has_mesh_vertices(PyObject* node)
{
    PyObject* mesh_data = call_node_method(node, "getMeshData");
    if (mesh_data == nullptr)
    {
        return -1;
    }
    if (mesh_data == Py_None)
    {
        Py_DECREF(mesh_data);
        return 0;
    }
    const int has_mesh_data = as_bool(mesh_data);
    if (has_mesh_data < 0)
    {
        Py_DECREF(mesh_data);
        return -1;
    }
    if (!has_mesh_data)
    {
        Py_DECREF(mesh_data);
        return 0;
    }
    PyObject* vertices = PyObject_CallMethod(mesh_data, "getVertices", nullptr);
    Py_DECREF(mesh_data);
    if (vertices == nullptr)
    {
        return -1;
    }
    const int has_vertices = vertices != Py_None;
    Py_DECREF(vertices);
    return has_vertices;
}

int append_node_if_mesh(PyObject* list, PyObject* node)
{
    const int has_vertices = node_has_mesh_vertices(node);
    if (has_vertices < 0)
    {
        return -1;
    }
    if (has_vertices && PyList_Append(list, node) < 0)
    {
        return -1;
    }
    return has_vertices;
}

int node_build_plate_matches(PyObject* node, long build_plate, bool none_matches)
{
    PyObject* node_build_plate = call_node_decoration(node, "getBuildPlateNumber");
    if (node_build_plate == nullptr)
    {
        return -1;
    }
    if (none_matches && node_build_plate == Py_None)
    {
        Py_DECREF(node_build_plate);
        return 1;
    }
    const int matches = object_equals_long(node_build_plate, build_plate);
    Py_DECREF(node_build_plate);
    return matches;
}

PyObject* call_iterator_class(PyObject* iterator_class, PyObject* root)
{
    PyObject* iterable = PyObject_CallFunctionObjArgs(iterator_class, root, nullptr);
    if (iterable == nullptr)
    {
        return nullptr;
    }
    PyObject* iterator = PyObject_GetIter(iterable);
    Py_DECREF(iterable);
    return iterator;
}

PyObject* build_slice_object_groups(PyObject*, PyObject* args)
{
    PyObject* root = nullptr;
    long build_plate = 0;
    int one_at_a_time = 0;
    PyObject* depth_first_iterator_class = nullptr;
    PyObject* one_at_a_time_iterator_class = nullptr;
    if (!PyArg_ParseTuple(args, "OlpOO:build_slice_object_groups", &root, &build_plate, &one_at_a_time,
                          &depth_first_iterator_class, &one_at_a_time_iterator_class))
    {
        return nullptr;
    }

    PyObject* object_groups = PyList_New(0);
    if (object_groups == nullptr)
    {
        return nullptr;
    }

    if (one_at_a_time)
    {
        PyObject* modifier_mesh_nodes = PyList_New(0);
        if (modifier_mesh_nodes == nullptr)
        {
            Py_DECREF(object_groups);
            return nullptr;
        }
        PyObject* depth_iterator = call_iterator_class(depth_first_iterator_class, root);
        if (depth_iterator == nullptr)
        {
            Py_DECREF(modifier_mesh_nodes);
            Py_DECREF(object_groups);
            return nullptr;
        }
        PyObject* node = nullptr;
        while ((node = PyIter_Next(depth_iterator)) != nullptr)
        {
            PyObject* non_printing = call_node_decoration(node, "isNonPrintingMesh");
            if (non_printing == nullptr)
            {
                Py_DECREF(node);
                Py_DECREF(depth_iterator);
                Py_DECREF(modifier_mesh_nodes);
                Py_DECREF(object_groups);
                return nullptr;
            }
            const int non_printing_value = as_bool(non_printing);
            Py_DECREF(non_printing);
            const int plate_matches = non_printing_value >= 0 ? node_build_plate_matches(node, build_plate, false) : -1;
            if (non_printing_value < 0 || plate_matches < 0)
            {
                Py_DECREF(node);
                Py_DECREF(depth_iterator);
                Py_DECREF(modifier_mesh_nodes);
                Py_DECREF(object_groups);
                return nullptr;
            }
            if (non_printing_value && plate_matches && PyList_Append(modifier_mesh_nodes, node) < 0)
            {
                Py_DECREF(node);
                Py_DECREF(depth_iterator);
                Py_DECREF(modifier_mesh_nodes);
                Py_DECREF(object_groups);
                return nullptr;
            }
            Py_DECREF(node);
        }
        Py_DECREF(depth_iterator);
        if (PyErr_Occurred())
        {
            Py_DECREF(modifier_mesh_nodes);
            Py_DECREF(object_groups);
            return nullptr;
        }

        PyObject* one_iterator = call_iterator_class(one_at_a_time_iterator_class, root);
        if (one_iterator == nullptr)
        {
            Py_DECREF(modifier_mesh_nodes);
            Py_DECREF(object_groups);
            return nullptr;
        }
        while ((node = PyIter_Next(one_iterator)) != nullptr)
        {
            const int plate_matches = node_build_plate_matches(node, build_plate, true);
            if (plate_matches < 0)
            {
                Py_DECREF(node);
                Py_DECREF(one_iterator);
                Py_DECREF(modifier_mesh_nodes);
                Py_DECREF(object_groups);
                return nullptr;
            }
            if (!plate_matches)
            {
                Py_DECREF(node);
                continue;
            }

            PyObject* group = PyList_New(0);
            PyObject* children = group != nullptr ? call_node_method(node, "getAllChildren") : nullptr;
            PyObject* children_sequence = children != nullptr ? PySequence_Fast(children, "children must be a sequence") : nullptr;
            Py_XDECREF(children);
            if (group == nullptr || children_sequence == nullptr)
            {
                Py_XDECREF(group);
                Py_DECREF(node);
                Py_DECREF(one_iterator);
                Py_DECREF(modifier_mesh_nodes);
                Py_DECREF(object_groups);
                return nullptr;
            }

            const Py_ssize_t child_count = PySequence_Fast_GET_SIZE(children_sequence);
            for (Py_ssize_t child_index = 0; child_index < child_count; ++child_index)
            {
                if (append_node_if_mesh(group, PySequence_Fast_GET_ITEM(children_sequence, child_index)) < 0)
                {
                    Py_DECREF(children_sequence);
                    Py_DECREF(group);
                    Py_DECREF(node);
                    Py_DECREF(one_iterator);
                    Py_DECREF(modifier_mesh_nodes);
                    Py_DECREF(object_groups);
                    return nullptr;
                }
            }
            Py_DECREF(children_sequence);
            if (append_node_if_mesh(group, node) < 0)
            {
                Py_DECREF(group);
                Py_DECREF(node);
                Py_DECREF(one_iterator);
                Py_DECREF(modifier_mesh_nodes);
                Py_DECREF(object_groups);
                return nullptr;
            }

            if (PyList_GET_SIZE(group) > 0)
            {
                PyObject* combined = PySequence_Concat(group, modifier_mesh_nodes);
                if (combined == nullptr || PyList_Append(object_groups, combined) < 0)
                {
                    Py_XDECREF(combined);
                    Py_DECREF(group);
                    Py_DECREF(node);
                    Py_DECREF(one_iterator);
                    Py_DECREF(modifier_mesh_nodes);
                    Py_DECREF(object_groups);
                    return nullptr;
                }
                Py_DECREF(combined);
            }
            Py_DECREF(group);
            Py_DECREF(node);
        }
        Py_DECREF(one_iterator);
        Py_DECREF(modifier_mesh_nodes);
        if (PyErr_Occurred())
        {
            Py_DECREF(object_groups);
            return nullptr;
        }
        return object_groups;
    }

    PyObject* group = PyList_New(0);
    PyObject* depth_iterator = group != nullptr ? call_iterator_class(depth_first_iterator_class, root) : nullptr;
    if (group == nullptr || depth_iterator == nullptr)
    {
        Py_XDECREF(group);
        Py_DECREF(object_groups);
        return nullptr;
    }

    int has_printing_mesh = 0;
    PyObject* node = nullptr;
    while ((node = PyIter_Next(depth_iterator)) != nullptr)
    {
        PyObject* is_sliceable = call_node_decoration(node, "isSliceable");
        const int is_sliceable_value = is_sliceable != nullptr ? as_bool(is_sliceable) : -1;
        Py_XDECREF(is_sliceable);
        if (is_sliceable_value < 0)
        {
            Py_DECREF(node);
            Py_DECREF(depth_iterator);
            Py_DECREF(group);
            Py_DECREF(object_groups);
            return nullptr;
        }
        if (!is_sliceable_value)
        {
            Py_DECREF(node);
            continue;
        }
        const int has_vertices = node_has_mesh_vertices(node);
        if (has_vertices < 0)
        {
            Py_DECREF(node);
            Py_DECREF(depth_iterator);
            Py_DECREF(group);
            Py_DECREF(object_groups);
            return nullptr;
        }
        if (!has_vertices)
        {
            Py_DECREF(node);
            continue;
        }

        PyObject* non_printing = call_node_decoration(node, "isNonPrintingMesh");
        const int non_printing_value = non_printing != nullptr ? as_bool(non_printing) : -1;
        Py_XDECREF(non_printing);
        const int plate_matches = non_printing_value >= 0 ? node_build_plate_matches(node, build_plate, false) : -1;
        if (non_printing_value < 0 || plate_matches < 0)
        {
            Py_DECREF(node);
            Py_DECREF(depth_iterator);
            Py_DECREF(group);
            Py_DECREF(object_groups);
            return nullptr;
        }
        if (!plate_matches)
        {
            Py_DECREF(node);
            continue;
        }

        PyObject* outside = PyObject_GetAttrString(node, "_outside_buildarea");
        if (outside == nullptr)
        {
            if (!PyErr_ExceptionMatches(PyExc_AttributeError))
            {
                Py_DECREF(node);
                Py_DECREF(depth_iterator);
                Py_DECREF(group);
                Py_DECREF(object_groups);
                return nullptr;
            }
            PyErr_Clear();
            outside = PyBool_FromLong(0);
        }
        const int outside_value = outside != nullptr ? as_bool(outside) : -1;
        Py_XDECREF(outside);
        if (outside_value < 0)
        {
            Py_DECREF(node);
            Py_DECREF(depth_iterator);
            Py_DECREF(group);
            Py_DECREF(object_groups);
            return nullptr;
        }
        if (outside_value && !non_printing_value)
        {
            Py_DECREF(node);
            continue;
        }

        if (PyList_Append(group, node) < 0)
        {
            Py_DECREF(node);
            Py_DECREF(depth_iterator);
            Py_DECREF(group);
            Py_DECREF(object_groups);
            return nullptr;
        }
        if (!non_printing_value)
        {
            has_printing_mesh = 1;
        }
        Py_DECREF(node);
    }
    Py_DECREF(depth_iterator);
    if (PyErr_Occurred())
    {
        Py_DECREF(group);
        Py_DECREF(object_groups);
        return nullptr;
    }
    if (has_printing_mesh && PyList_GET_SIZE(group) > 0 && PyList_Append(object_groups, group) < 0)
    {
        Py_DECREF(group);
        Py_DECREF(object_groups);
        return nullptr;
    }
    Py_DECREF(group);
    return object_groups;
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

PyObject* build_slicing_vertices_for_node(PyObject* node, PyObject* mesh_data)
{
    PyObject* transform = call_node_method(node, "getWorldTransformation");
    PyObject* transposed = transform != nullptr ? PyObject_CallMethod(transform, "getTransposed", nullptr) : nullptr;
    PyObject* transposed_data = transposed != nullptr ? PyObject_CallMethod(transposed, "getData", nullptr) : nullptr;
    PyObject* transform_data = transform != nullptr ? PyObject_CallMethod(transform, "getData", nullptr) : nullptr;
    Py_XDECREF(transposed);
    Py_XDECREF(transform);
    if (transposed_data == nullptr || transform_data == nullptr)
    {
        Py_XDECREF(transposed_data);
        Py_XDECREF(transform_data);
        return nullptr;
    }

    PyArrayObject* transposed_array = reinterpret_cast<PyArrayObject*>(PyArray_FROM_OTF(transposed_data, NPY_FLOAT, NPY_ARRAY_IN_ARRAY | NPY_ARRAY_FORCECAST));
    PyArrayObject* transform_array = reinterpret_cast<PyArrayObject*>(PyArray_FROM_OTF(transform_data, NPY_FLOAT, NPY_ARRAY_IN_ARRAY | NPY_ARRAY_FORCECAST));
    Py_DECREF(transposed_data);
    Py_DECREF(transform_data);
    if (transposed_array == nullptr || transform_array == nullptr)
    {
        Py_XDECREF(transposed_array);
        Py_XDECREF(transform_array);
        return nullptr;
    }
    if (PyArray_NDIM(transposed_array) != 2 || PyArray_DIM(transposed_array, 0) < 3 || PyArray_DIM(transposed_array, 1) < 3 ||
        PyArray_NDIM(transform_array) != 2 || PyArray_DIM(transform_array, 0) < 3 || PyArray_DIM(transform_array, 1) < 4)
    {
        Py_DECREF(transposed_array);
        Py_DECREF(transform_array);
        PyErr_SetString(PyExc_ValueError, "invalid node transformation matrix");
        return nullptr;
    }

    npy_intp rot_shape[2] = {3, 3};
    PyObject* rot_scale = PyArray_SimpleNew(2, rot_shape, NPY_FLOAT);
    npy_intp translate_shape[1] = {3};
    PyObject* translate = PyArray_SimpleNew(1, translate_shape, NPY_FLOAT);
    if (rot_scale == nullptr || translate == nullptr)
    {
        Py_XDECREF(rot_scale);
        Py_XDECREF(translate);
        Py_DECREF(transposed_array);
        Py_DECREF(transform_array);
        return nullptr;
    }
    auto* rot_data = static_cast<float*>(PyArray_DATA(reinterpret_cast<PyArrayObject*>(rot_scale)));
    auto* translate_data = static_cast<float*>(PyArray_DATA(reinterpret_cast<PyArrayObject*>(translate)));
    for (npy_intp row = 0; row < 3; ++row)
    {
        for (npy_intp column = 0; column < 3; ++column)
        {
            rot_data[row * 3 + column] = *static_cast<float*>(PyArray_GETPTR2(transposed_array, row, column));
        }
        translate_data[row] = *static_cast<float*>(PyArray_GETPTR2(transform_array, row, 3));
    }
    Py_DECREF(transposed_array);
    Py_DECREF(transform_array);

    PyObject* vertices = PyObject_CallMethod(mesh_data, "getVertices", nullptr);
    PyObject* indices = vertices != nullptr ? PyObject_CallMethod(mesh_data, "getIndices", nullptr) : nullptr;
    if (vertices == nullptr || indices == nullptr)
    {
        Py_XDECREF(vertices);
        Py_XDECREF(indices);
        Py_DECREF(rot_scale);
        Py_DECREF(translate);
        return nullptr;
    }
    PyObject* args = PyTuple_Pack(4, vertices, rot_scale, translate, indices);
    Py_DECREF(vertices);
    Py_DECREF(rot_scale);
    Py_DECREF(translate);
    Py_DECREF(indices);
    if (args == nullptr)
    {
        return nullptr;
    }
    PyObject* result = build_slicing_vertices(nullptr, args);
    Py_DECREF(args);
    return result;
}

PyObject* append_slice_object_messages(PyObject*, PyObject* args)
{
    PyObject* slice_message = nullptr;
    PyObject* object_groups = nullptr;
    PyObject* requires_target_type = nullptr;
    if (!PyArg_ParseTuple(args, "OOO:append_slice_object_messages", &slice_message, &object_groups, &requires_target_type))
    {
        return nullptr;
    }

    PyObject* groups_sequence = PySequence_Fast(object_groups, "object groups must be a sequence");
    if (groups_sequence == nullptr)
    {
        return nullptr;
    }
    const Py_ssize_t group_count = PySequence_Fast_GET_SIZE(groups_sequence);
    for (Py_ssize_t group_index = 0; group_index < group_count; ++group_index)
    {
        PyObject* group = PySequence_Fast_GET_ITEM(groups_sequence, group_index);
        PyObject* group_sequence = PySequence_Fast(group, "object group must be a sequence");
        if (group_sequence == nullptr)
        {
            Py_DECREF(groups_sequence);
            return nullptr;
        }
        PyObject* group_message = PyObject_CallMethod(slice_message, "addRepeatedMessage", "s", "object_lists");
        if (group_message == nullptr)
        {
            Py_DECREF(group_sequence);
            Py_DECREF(groups_sequence);
            return nullptr;
        }

        if (PySequence_Fast_GET_SIZE(group_sequence) > 0)
        {
            PyObject* first = PySequence_Fast_GET_ITEM(group_sequence, 0);
            PyObject* parent = call_node_method(first, "getParent");
            if (parent == nullptr)
            {
                Py_DECREF(group_message);
                Py_DECREF(group_sequence);
                Py_DECREF(groups_sequence);
                return nullptr;
            }
            if (parent != Py_None)
            {
                PyObject* parent_is_group = call_node_decoration(parent, "isGroup");
                const int parent_is_group_value = parent_is_group != nullptr ? as_bool(parent_is_group) : -1;
                Py_XDECREF(parent_is_group);
                if (parent_is_group_value < 0)
                {
                    Py_DECREF(parent);
                    Py_DECREF(group_message);
                    Py_DECREF(group_sequence);
                    Py_DECREF(groups_sequence);
                    return nullptr;
                }
                if (parent_is_group_value)
                {
                    PyObject* parent_settings_args = PyTuple_Pack(3, group_message, parent, requires_target_type);
                    PyObject* parent_settings_result = parent_settings_args != nullptr ? append_per_object_settings_message(nullptr, parent_settings_args) : nullptr;
                    Py_XDECREF(parent_settings_args);
                    if (parent_settings_result == nullptr)
                    {
                        Py_DECREF(parent);
                        Py_DECREF(group_message);
                        Py_DECREF(group_sequence);
                        Py_DECREF(groups_sequence);
                        return nullptr;
                    }
                    Py_DECREF(parent_settings_result);
                }
            }
            Py_DECREF(parent);
        }

        const Py_ssize_t object_count = PySequence_Fast_GET_SIZE(group_sequence);
        for (Py_ssize_t object_index = 0; object_index < object_count; ++object_index)
        {
            PyObject* object = PySequence_Fast_GET_ITEM(group_sequence, object_index);
            PyObject* mesh_data = call_node_method(object, "getMeshData");
            if (mesh_data == nullptr)
            {
                Py_DECREF(group_message);
                Py_DECREF(group_sequence);
                Py_DECREF(groups_sequence);
                return nullptr;
            }
            if (mesh_data == Py_None)
            {
                Py_DECREF(mesh_data);
                continue;
            }

            PyObject* object_message = PyObject_CallMethod(group_message, "addRepeatedMessage", "s", "objects");
            PyObject* object_id = object_message != nullptr ? PyLong_FromVoidPtr(object) : nullptr;
            PyObject* name = object_message != nullptr ? call_node_method(object, "getName") : nullptr;
            PyObject* vertices = object_message != nullptr ? build_slicing_vertices_for_node(object, mesh_data) : nullptr;
            if (object_message == nullptr || object_id == nullptr || name == nullptr || vertices == nullptr ||
                PyObject_SetAttrString(object_message, "id", object_id) < 0 ||
                PyObject_SetAttrString(object_message, "name", name) < 0 ||
                PyObject_SetAttrString(object_message, "vertices", vertices) < 0)
            {
                Py_XDECREF(object_message);
                Py_XDECREF(object_id);
                Py_XDECREF(name);
                Py_XDECREF(vertices);
                Py_DECREF(mesh_data);
                Py_DECREF(group_message);
                Py_DECREF(group_sequence);
                Py_DECREF(groups_sequence);
                return nullptr;
            }
            Py_DECREF(object_id);
            Py_DECREF(name);
            Py_DECREF(vertices);

            PyObject* uv_coordinates = PyObject_CallMethod(mesh_data, "getUVCoordinates", nullptr);
            if (uv_coordinates == nullptr)
            {
                Py_DECREF(object_message);
                Py_DECREF(mesh_data);
                Py_DECREF(group_message);
                Py_DECREF(group_sequence);
                Py_DECREF(groups_sequence);
                return nullptr;
            }
            if (uv_coordinates != Py_None)
            {
                PyObject* flattened = PyObject_CallMethod(uv_coordinates, "flatten", nullptr);
                if (flattened == nullptr || PyObject_SetAttrString(object_message, "uv_coordinates", flattened) < 0)
                {
                    Py_XDECREF(flattened);
                    Py_DECREF(uv_coordinates);
                    Py_DECREF(object_message);
                    Py_DECREF(mesh_data);
                    Py_DECREF(group_message);
                    Py_DECREF(group_sequence);
                    Py_DECREF(groups_sequence);
                    return nullptr;
                }
                Py_DECREF(flattened);
            }
            Py_DECREF(uv_coordinates);

            PyObject* texture = call_node_decoration(object, "packTexture");
            if (texture == nullptr)
            {
                Py_DECREF(object_message);
                Py_DECREF(mesh_data);
                Py_DECREF(group_message);
                Py_DECREF(group_sequence);
                Py_DECREF(groups_sequence);
                return nullptr;
            }
            if (texture != Py_None && PyObject_SetAttrString(object_message, "texture", texture) < 0)
            {
                Py_DECREF(texture);
                Py_DECREF(object_message);
                Py_DECREF(mesh_data);
                Py_DECREF(group_message);
                Py_DECREF(group_sequence);
                Py_DECREF(groups_sequence);
                return nullptr;
            }
            Py_DECREF(texture);

            PyObject* per_object_args = PyTuple_Pack(3, object_message, object, requires_target_type);
            PyObject* per_object_result = per_object_args != nullptr ? append_per_object_settings_message(nullptr, per_object_args) : nullptr;
            Py_XDECREF(per_object_args);
            if (per_object_result == nullptr)
            {
                Py_DECREF(object_message);
                Py_DECREF(mesh_data);
                Py_DECREF(group_message);
                Py_DECREF(group_sequence);
                Py_DECREF(groups_sequence);
                return nullptr;
            }
            Py_DECREF(per_object_result);
            Py_DECREF(object_message);
            Py_DECREF(mesh_data);
        }
        Py_DECREF(group_message);
        Py_DECREF(group_sequence);
    }
    Py_DECREF(groups_sequence);
    Py_RETURN_NONE;
}

PyObject* build_prepare_slice_message_result(const char* status, PyObject* disabled_extruders,
                                             Py_ssize_t initial_group_count, Py_ssize_t filtered_group_count)
{
    PyObject* result = PyDict_New();
    PyObject* status_text = PyUnicode_FromString(status);
    PyObject* initial_count = PyLong_FromSsize_t(initial_group_count);
    PyObject* filtered_count = PyLong_FromSsize_t(filtered_group_count);
    PyObject* disabled = disabled_extruders;
    if (disabled == nullptr)
    {
        disabled = PyList_New(0);
    }
    else
    {
        Py_INCREF(disabled);
    }
    if (result == nullptr || status_text == nullptr || initial_count == nullptr || filtered_count == nullptr || disabled == nullptr ||
        PyDict_SetItemString(result, "status", status_text) < 0 ||
        PyDict_SetItemString(result, "disabled_extruders", disabled) < 0 ||
        PyDict_SetItemString(result, "initial_group_count", initial_count) < 0 ||
        PyDict_SetItemString(result, "filtered_group_count", filtered_count) < 0)
    {
        Py_XDECREF(result);
        Py_XDECREF(status_text);
        Py_XDECREF(initial_count);
        Py_XDECREF(filtered_count);
        Py_XDECREF(disabled);
        return nullptr;
    }
    Py_DECREF(status_text);
    Py_DECREF(initial_count);
    Py_DECREF(filtered_count);
    Py_DECREF(disabled);
    return result;
}

PyObject* prepare_slice_message(PyObject*, PyObject* args)
{
    PyObject* slice_message = nullptr;
    PyObject* scene_root = nullptr;
    long build_plate = 0;
    int one_at_a_time = 0;
    PyObject* global_stack = nullptr;
    PyObject* active_extruder_stacks = nullptr;
    PyObject* initial_extruder_nr = nullptr;
    PyObject* backend_plugins = nullptr;
    PyObject* requires_target_type = nullptr;
    PyObject* depth_first_iterator_class = nullptr;
    PyObject* one_at_a_time_iterator_class = nullptr;
    if (!PyArg_ParseTuple(args, "OOlpOOOOOOO:prepare_slice_message", &slice_message, &scene_root, &build_plate, &one_at_a_time,
                          &global_stack, &active_extruder_stacks, &initial_extruder_nr, &backend_plugins,
                          &requires_target_type, &depth_first_iterator_class, &one_at_a_time_iterator_class))
    {
        return nullptr;
    }

    PyObject* build_plate_number = PyLong_FromLong(build_plate);
    if (build_plate_number == nullptr)
    {
        return nullptr;
    }

    PyObject* layer_iterator = call_iterator_class(depth_first_iterator_class, scene_root);
    PyObject* remove_args = layer_iterator != nullptr ? PyTuple_Pack(2, layer_iterator, build_plate_number) : nullptr;
    PyObject* remove_result = remove_args != nullptr ? remove_build_plate_layer_data(nullptr, remove_args) : nullptr;
    Py_XDECREF(remove_args);
    Py_XDECREF(layer_iterator);
    if (remove_result == nullptr)
    {
        Py_DECREF(build_plate_number);
        return nullptr;
    }
    Py_DECREF(remove_result);
    if (yield_python_thread() < 0)
    {
        Py_DECREF(build_plate_number);
        return nullptr;
    }

    PyObject* one_at_a_time_flag = one_at_a_time ? Py_True : Py_False;
    PyObject* group_args = PyTuple_Pack(5, scene_root, build_plate_number, one_at_a_time_flag, depth_first_iterator_class, one_at_a_time_iterator_class);
    PyObject* object_groups = group_args != nullptr ? build_slice_object_groups(nullptr, group_args) : nullptr;
    Py_XDECREF(group_args);
    if (object_groups == nullptr)
    {
        Py_DECREF(build_plate_number);
        return nullptr;
    }
    if (yield_python_thread() < 0)
    {
        Py_DECREF(object_groups);
        Py_DECREF(build_plate_number);
        return nullptr;
    }

    const Py_ssize_t initial_group_count = PySequence_Size(object_groups);
    if (initial_group_count < 0)
    {
        Py_DECREF(object_groups);
        Py_DECREF(build_plate_number);
        return nullptr;
    }

    PyObject* filter_args = PyTuple_Pack(2, object_groups, global_stack);
    PyObject* filter_result = filter_args != nullptr ? filter_slice_object_groups(nullptr, filter_args) : nullptr;
    Py_XDECREF(filter_args);
    if (filter_result == nullptr)
    {
        Py_DECREF(object_groups);
        Py_DECREF(build_plate_number);
        return nullptr;
    }
    if (yield_python_thread() < 0)
    {
        Py_DECREF(filter_result);
        Py_DECREF(object_groups);
        Py_DECREF(build_plate_number);
        return nullptr;
    }

    PyObject* filtered_groups = PyDict_GetItemString(filter_result, "groups");
    PyObject* disabled_extruders = PyDict_GetItemString(filter_result, "disabled_extruders");
    if (filtered_groups == nullptr || disabled_extruders == nullptr)
    {
        PyErr_SetString(PyExc_KeyError, "slice object group filter result is missing required keys");
        Py_DECREF(filter_result);
        Py_DECREF(object_groups);
        Py_DECREF(build_plate_number);
        return nullptr;
    }

    const Py_ssize_t filtered_group_count = PySequence_Size(filtered_groups);
    if (filtered_group_count < 0)
    {
        Py_DECREF(filter_result);
        Py_DECREF(object_groups);
        Py_DECREF(build_plate_number);
        return nullptr;
    }

    const Py_ssize_t disabled_count = PySequence_Size(disabled_extruders);
    if (disabled_count < 0)
    {
        Py_DECREF(filter_result);
        Py_DECREF(object_groups);
        Py_DECREF(build_plate_number);
        return nullptr;
    }
    if (disabled_count > 0)
    {
        PyObject* result = build_prepare_slice_message_result("disabled_extruders", disabled_extruders, initial_group_count, filtered_group_count);
        Py_DECREF(filter_result);
        Py_DECREF(object_groups);
        Py_DECREF(build_plate_number);
        return result;
    }

    if (filtered_group_count == 0)
    {
        PyObject* result = build_prepare_slice_message_result("nothing_to_slice", disabled_extruders, initial_group_count, filtered_group_count);
        Py_DECREF(filter_result);
        Py_DECREF(object_groups);
        Py_DECREF(build_plate_number);
        return result;
    }

    PyObject* cache_args = PyTuple_Pack(3, global_stack, active_extruder_stacks, initial_extruder_nr);
    PyObject* settings_cache = cache_args != nullptr ? build_extruder_settings_cache(nullptr, cache_args) : nullptr;
    Py_XDECREF(cache_args);
    if (settings_cache == nullptr)
    {
        Py_DECREF(filter_result);
        Py_DECREF(object_groups);
        Py_DECREF(build_plate_number);
        return nullptr;
    }
    if (yield_python_thread() < 0)
    {
        Py_DECREF(settings_cache);
        Py_DECREF(filter_result);
        Py_DECREF(object_groups);
        Py_DECREF(build_plate_number);
        return nullptr;
    }

    PyObject* global_cache_key = PyUnicode_FromString("-1");
    PyObject* global_settings_source = global_cache_key != nullptr ? PyDict_GetItemWithError(settings_cache, global_cache_key) : nullptr;
    if (global_cache_key == nullptr || (global_settings_source == nullptr && PyErr_Occurred()))
    {
        Py_XDECREF(global_cache_key);
        Py_DECREF(settings_cache);
        Py_DECREF(filter_result);
        Py_DECREF(object_groups);
        Py_DECREF(build_plate_number);
        return nullptr;
    }
    if (global_settings_source == nullptr)
    {
        PyErr_SetString(PyExc_KeyError, "global settings cache is missing '-1'");
        Py_DECREF(global_cache_key);
        Py_DECREF(settings_cache);
        Py_DECREF(filter_result);
        Py_DECREF(object_groups);
        Py_DECREF(build_plate_number);
        return nullptr;
    }

    PyObject* global_settings = PyDict_Copy(global_settings_source);
    Py_DECREF(global_cache_key);
    if (global_settings == nullptr)
    {
        Py_DECREF(settings_cache);
        Py_DECREF(filter_result);
        Py_DECREF(object_groups);
        Py_DECREF(build_plate_number);
        return nullptr;
    }

    PyObject* update_global_args = PyTuple_Pack(2, global_settings, global_stack);
    PyObject* update_global_result = update_global_args != nullptr ? update_global_settings_for_start_gcode(nullptr, update_global_args) : nullptr;
    Py_XDECREF(update_global_args);
    if (update_global_result == nullptr)
    {
        Py_DECREF(global_settings);
        Py_DECREF(settings_cache);
        Py_DECREF(filter_result);
        Py_DECREF(object_groups);
        Py_DECREF(build_plate_number);
        return nullptr;
    }
    Py_DECREF(update_global_result);

    PyObject* append_global_args = PyTuple_Pack(2, slice_message, global_settings);
    PyObject* append_global_result = append_global_args != nullptr ? append_global_settings_message(nullptr, append_global_args) : nullptr;
    Py_XDECREF(append_global_args);
    Py_DECREF(global_settings);
    if (append_global_result == nullptr)
    {
        Py_DECREF(settings_cache);
        Py_DECREF(filter_result);
        Py_DECREF(object_groups);
        Py_DECREF(build_plate_number);
        return nullptr;
    }
    Py_DECREF(append_global_result);

    PyObject* inherits_args = PyTuple_Pack(2, slice_message, global_stack);
    PyObject* inherits_result = inherits_args != nullptr ? append_global_inherits_stack_message(nullptr, inherits_args) : nullptr;
    Py_XDECREF(inherits_args);
    if (inherits_result == nullptr)
    {
        Py_DECREF(settings_cache);
        Py_DECREF(filter_result);
        Py_DECREF(object_groups);
        Py_DECREF(build_plate_number);
        return nullptr;
    }
    Py_DECREF(inherits_result);

    PyObject* extruder_list = PyObject_GetAttrString(global_stack, "extruderList");
    const int has_extruders = extruder_list != nullptr ? as_bool(extruder_list) : -1;
    Py_XDECREF(extruder_list);
    if (has_extruders < 0)
    {
        Py_DECREF(settings_cache);
        Py_DECREF(filter_result);
        Py_DECREF(object_groups);
        Py_DECREF(build_plate_number);
        return nullptr;
    }
    if (has_extruders)
    {
        PyObject* extruder_args = PyTuple_Pack(3, slice_message, global_stack, settings_cache);
        PyObject* extruder_result = extruder_args != nullptr ? append_all_extruder_settings_messages(nullptr, extruder_args) : nullptr;
        Py_XDECREF(extruder_args);
        if (extruder_result == nullptr)
        {
            Py_DECREF(settings_cache);
            Py_DECREF(filter_result);
            Py_DECREF(object_groups);
            Py_DECREF(build_plate_number);
            return nullptr;
        }
        Py_DECREF(extruder_result);
        if (yield_python_thread() < 0)
        {
            Py_DECREF(settings_cache);
            Py_DECREF(filter_result);
            Py_DECREF(object_groups);
            Py_DECREF(build_plate_number);
            return nullptr;
        }
    }

    PyObject* backend_args = PyTuple_Pack(2, slice_message, backend_plugins);
    PyObject* backend_result = backend_args != nullptr ? append_backend_plugin_messages(nullptr, backend_args) : nullptr;
    Py_XDECREF(backend_args);
    if (backend_result == nullptr)
    {
        Py_DECREF(settings_cache);
        Py_DECREF(filter_result);
        Py_DECREF(object_groups);
        Py_DECREF(build_plate_number);
        return nullptr;
    }
    Py_DECREF(backend_result);
    if (yield_python_thread() < 0)
    {
        Py_DECREF(settings_cache);
        Py_DECREF(filter_result);
        Py_DECREF(object_groups);
        Py_DECREF(build_plate_number);
        return nullptr;
    }

    PyObject* object_message_args = PyTuple_Pack(3, slice_message, filtered_groups, requires_target_type);
    PyObject* object_message_result = object_message_args != nullptr ? append_slice_object_messages(nullptr, object_message_args) : nullptr;
    Py_XDECREF(object_message_args);
    if (object_message_result == nullptr)
    {
        Py_DECREF(settings_cache);
        Py_DECREF(filter_result);
        Py_DECREF(object_groups);
        Py_DECREF(build_plate_number);
        return nullptr;
    }
    Py_DECREF(object_message_result);

    PyObject* result = build_prepare_slice_message_result("finished", disabled_extruders, initial_group_count, filtered_group_count);
    Py_DECREF(settings_cache);
    Py_DECREF(filter_result);
    Py_DECREF(object_groups);
    Py_DECREF(build_plate_number);
    return result;
}

int set_metadata_entry(PyObject* result, PyObject* container, const char* output_key, const char* metadata_key, const char* fallback = "")
{
    PyObject* value = PyObject_CallMethod(container, "getMetaDataEntry", "ss", metadata_key, fallback);
    if (value == nullptr)
    {
        return -1;
    }
    const int status = PyDict_SetItemString(result, output_key, value);
    Py_DECREF(value);
    return status;
}

int set_metadata_entry_no_fallback(PyObject* result, PyObject* container, const char* output_key, const char* metadata_key)
{
    PyObject* value = PyObject_CallMethod(container, "getMetaDataEntry", "s", metadata_key);
    if (value == nullptr)
    {
        return -1;
    }
    const int status = PyDict_SetItemString(result, output_key, value);
    Py_DECREF(value);
    return status;
}

int copy_existing_setting(PyObject* result, const char* target, const char* source)
{
    PyObject* value = PyDict_GetItemString(result, source);
    if (value == nullptr)
    {
        PyErr_Format(PyExc_KeyError, "missing replacement token source setting '%s'", source);
        return -1;
    }
    return PyDict_SetItemString(result, target, value);
}

PyObject* formatted_local_time(const char* format)
{
    std::time_t now = std::time(nullptr);
    std::tm local_time{};
#ifdef _WIN32
    localtime_s(&local_time, &now);
#else
    localtime_r(&now, &local_time);
#endif
    char buffer[64] = {};
    if (std::strftime(buffer, sizeof(buffer), format, &local_time) == 0)
    {
        PyErr_SetString(PyExc_RuntimeError, "could not format local time");
        return nullptr;
    }
    return PyUnicode_FromString(buffer);
}

PyObject* formatted_local_day()
{
    std::time_t now = std::time(nullptr);
    std::tm local_time{};
#ifdef _WIN32
    localtime_s(&local_time, &now);
#else
    localtime_r(&now, &local_time);
#endif
    static const char* days[] = {"Sun", "Mon", "Tue", "Wed", "Thu", "Fri", "Sat"};
    return PyUnicode_FromString(days[local_time.tm_wday]);
}

PyObject* build_replacement_tokens(PyObject*, PyObject* args)
{
    PyObject* stack = nullptr;
    PyObject* initial_extruder_nr = nullptr;
    if (!PyArg_ParseTuple(args, "OO:build_replacement_tokens", &stack, &initial_extruder_nr))
    {
        return nullptr;
    }

    PyObject* result = PyDict_New();
    if (result == nullptr)
    {
        return nullptr;
    }

    PyObject* keys = PyObject_CallMethod(stack, "getAllKeys", nullptr);
    PyObject* keys_sequence = keys != nullptr ? PySequence_Fast(keys, "stack keys must be a sequence") : nullptr;
    Py_XDECREF(keys);
    if (keys_sequence == nullptr)
    {
        Py_DECREF(result);
        return nullptr;
    }
    const Py_ssize_t key_count = PySequence_Fast_GET_SIZE(keys_sequence);
    for (Py_ssize_t index = 0; index < key_count; ++index)
    {
        PyObject* key = PySequence_Fast_GET_ITEM(keys_sequence, index);
        PyObject* value = PyObject_CallMethod(stack, "getProperty", "Os", key, "value");
        if (value == nullptr || PyDict_SetItem(result, key, value) < 0)
        {
            Py_XDECREF(value);
            Py_DECREF(keys_sequence);
            Py_DECREF(result);
            return nullptr;
        }
        Py_DECREF(value);
    }
    Py_DECREF(keys_sequence);

    PyObject* material = PyObject_GetAttrString(stack, "material");
    PyObject* quality = material != nullptr ? PyObject_GetAttrString(stack, "quality") : nullptr;
    PyObject* quality_changes = material != nullptr ? PyObject_GetAttrString(stack, "qualityChanges") : nullptr;
    if (material == nullptr || quality == nullptr || quality_changes == nullptr ||
        set_metadata_entry(result, material, "material_id", "base_file") < 0 ||
        set_metadata_entry(result, material, "material_type", "material") < 0 ||
        set_metadata_entry(result, material, "material_name", "name") < 0 ||
        set_metadata_entry(result, material, "material_brand", "brand") < 0 ||
        set_metadata_entry(result, quality, "quality_name", "name") < 0 ||
        set_metadata_entry_no_fallback(result, quality_changes, "quality_changes_name", "name") < 0)
    {
        Py_XDECREF(material);
        Py_XDECREF(quality);
        Py_XDECREF(quality_changes);
        Py_DECREF(result);
        return nullptr;
    }
    Py_DECREF(material);
    Py_DECREF(quality);
    Py_DECREF(quality_changes);

    if (copy_existing_setting(result, "print_bed_temperature", "material_bed_temperature") < 0 ||
        copy_existing_setting(result, "print_temperature", "material_print_temperature") < 0 ||
        copy_existing_setting(result, "travel_speed", "speed_travel") < 0)
    {
        Py_DECREF(result);
        return nullptr;
    }

    PyObject* time_value = formatted_local_time("%H:%M:%S");
    PyObject* date_value = time_value != nullptr ? formatted_local_time("%d-%m-%Y") : nullptr;
    PyObject* day_value = date_value != nullptr ? formatted_local_day() : nullptr;
    if (time_value == nullptr || date_value == nullptr || day_value == nullptr ||
        PyDict_SetItemString(result, "time", time_value) < 0 ||
        PyDict_SetItemString(result, "date", date_value) < 0 ||
        PyDict_SetItemString(result, "day", day_value) < 0 ||
        PyDict_SetItemString(result, "initial_extruder_nr", initial_extruder_nr) < 0)
    {
        Py_XDECREF(time_value);
        Py_XDECREF(date_value);
        Py_XDECREF(day_value);
        Py_DECREF(result);
        return nullptr;
    }
    Py_DECREF(time_value);
    Py_DECREF(date_value);
    Py_DECREF(day_value);

    return result;
}

PyObject* build_replacement_tokens_for_stack(PyObject* stack, PyObject* initial_extruder_nr)
{
    PyObject* args = PyTuple_Pack(2, stack, initial_extruder_nr);
    if (args == nullptr)
    {
        return nullptr;
    }
    PyObject* result = build_replacement_tokens(nullptr, args);
    Py_DECREF(args);
    return result;
}

PyObject* build_extruder_settings_cache(PyObject*, PyObject* args)
{
    PyObject* global_stack = nullptr;
    PyObject* active_extruder_stacks = nullptr;
    PyObject* initial_extruder_nr = nullptr;
    if (!PyArg_ParseTuple(args, "OOO:build_extruder_settings_cache", &global_stack, &active_extruder_stacks, &initial_extruder_nr))
    {
        return nullptr;
    }

    PyObject* result = PyDict_New();
    if (result == nullptr)
    {
        return nullptr;
    }

    PyObject* global_tokens = build_replacement_tokens_for_stack(global_stack, initial_extruder_nr);
    if (global_tokens == nullptr || PyDict_SetItemString(result, "-1", global_tokens) < 0)
    {
        Py_XDECREF(global_tokens);
        Py_DECREF(result);
        return nullptr;
    }
    Py_DECREF(global_tokens);

    PyObject* sequence = PySequence_Fast(active_extruder_stacks, "active extruder stacks must be a sequence");
    if (sequence == nullptr)
    {
        Py_DECREF(result);
        return nullptr;
    }
    const Py_ssize_t count = PySequence_Fast_GET_SIZE(sequence);
    for (Py_ssize_t index = 0; index < count; ++index)
    {
        PyObject* extruder_stack = PySequence_Fast_GET_ITEM(sequence, index);
        PyObject* extruder_nr = PyObject_CallMethod(extruder_stack, "getProperty", "ss", "extruder_nr", "value");
        PyObject* key = extruder_nr != nullptr ? PyObject_Str(extruder_nr) : nullptr;
        PyObject* tokens = key != nullptr ? build_replacement_tokens_for_stack(extruder_stack, initial_extruder_nr) : nullptr;
        Py_XDECREF(extruder_nr);
        if (key == nullptr || tokens == nullptr || PyDict_SetItem(result, key, tokens) < 0)
        {
            Py_XDECREF(key);
            Py_XDECREF(tokens);
            Py_DECREF(sequence);
            Py_DECREF(result);
            return nullptr;
        }
        Py_DECREF(key);
        Py_DECREF(tokens);
    }
    Py_DECREF(sequence);
    return result;
}

PyObject* enabled_extruder_materials_compatible(PyObject*, PyObject* args)
{
    PyObject* stack = nullptr;
    if (!PyArg_ParseTuple(args, "O:enabled_extruder_materials_compatible", &stack))
    {
        return nullptr;
    }

    PyObject* extruder_list = PyObject_GetAttrString(stack, "extruderList");
    PyObject* sequence = extruder_list != nullptr ? PySequence_Fast(extruder_list, "extruderList must be a sequence") : nullptr;
    Py_XDECREF(extruder_list);
    if (sequence == nullptr)
    {
        return nullptr;
    }

    PyObject* material_query = Py_BuildValue("{s:s}", "type", "material");
    if (material_query == nullptr)
    {
        Py_DECREF(sequence);
        return nullptr;
    }

    const Py_ssize_t count = PySequence_Fast_GET_SIZE(sequence);
    for (Py_ssize_t index = 0; index < count; ++index)
    {
        PyObject* extruder_stack = PySequence_Fast_GET_ITEM(sequence, index);
        PyObject* enabled = PyObject_GetAttrString(extruder_stack, "isEnabled");
        if (enabled == nullptr)
        {
            Py_DECREF(material_query);
            Py_DECREF(sequence);
            return nullptr;
        }
        const int is_enabled = PyObject_IsTrue(enabled);
        Py_DECREF(enabled);
        if (is_enabled < 0)
        {
            Py_DECREF(material_query);
            Py_DECREF(sequence);
            return nullptr;
        }
        if (!is_enabled)
        {
            continue;
        }

        PyObject* material = PyObject_CallMethod(extruder_stack, "findContainer", "O", material_query);
        if (material == nullptr)
        {
            Py_DECREF(material_query);
            Py_DECREF(sequence);
            return nullptr;
        }
        const int has_material = PyObject_IsTrue(material);
        if (has_material < 0)
        {
            Py_DECREF(material);
            Py_DECREF(material_query);
            Py_DECREF(sequence);
            return nullptr;
        }
        if (has_material)
        {
            PyObject* compatible = PyObject_CallMethod(material, "getMetaDataEntry", "s", "compatible");
            if (compatible == nullptr)
            {
                Py_DECREF(material);
                Py_DECREF(material_query);
                Py_DECREF(sequence);
                return nullptr;
            }
            const int explicitly_false = PyObject_RichCompareBool(compatible, Py_False, Py_EQ);
            Py_DECREF(compatible);
            if (explicitly_false < 0)
            {
                Py_DECREF(material);
                Py_DECREF(material_query);
                Py_DECREF(sequence);
                return nullptr;
            }
            if (explicitly_false)
            {
                Py_DECREF(material);
                Py_DECREF(material_query);
                Py_DECREF(sequence);
                Py_RETURN_FALSE;
            }
        }
        Py_DECREF(material);
    }

    Py_DECREF(material_query);
    Py_DECREF(sequence);
    Py_RETURN_TRUE;
}

int ensure_scene_gcode_dict(PyObject* scene)
{
    if (PyObject_HasAttrString(scene, "gcode_dict"))
    {
        return 0;
    }
    PyObject* gcode_dict = PyDict_New();
    if (gcode_dict == nullptr)
    {
        return -1;
    }
    const int result = PyObject_SetAttrString(scene, "gcode_dict", gcode_dict);
    Py_DECREF(gcode_dict);
    return result;
}

PyObject* get_scene_depth_first_iterator(PyObject* scene)
{
    PyObject* root = PyObject_CallMethod(scene, "getRoot", nullptr);
    PyObject* iterator_class = import_attr("UM.Scene.Iterator.DepthFirstIterator", "DepthFirstIterator");
    PyObject* iterator = (root != nullptr && iterator_class != nullptr) ? call_iterator_class(iterator_class, root) : nullptr;
    Py_XDECREF(iterator_class);
    Py_XDECREF(root);
    return iterator;
}

PyObject* build_num_objects_per_plate(PyObject* scene)
{
    PyObject* iterator = get_scene_depth_first_iterator(scene);
    if (iterator == nullptr)
    {
        return nullptr;
    }

    std::map<long, long> counts;
    PyObject* node = nullptr;
    while ((node = PyIter_Next(iterator)) != nullptr)
    {
        PyObject* is_sliceable = call_node_decoration(node, "isSliceable");
        const int sliceable = is_sliceable != nullptr ? PyObject_IsTrue(is_sliceable) : -1;
        Py_XDECREF(is_sliceable);
        if (sliceable < 0)
        {
            Py_DECREF(node);
            Py_DECREF(iterator);
            return nullptr;
        }
        if (!sliceable)
        {
            Py_DECREF(node);
            continue;
        }

        PyObject* build_plate_number = call_node_decoration(node, "getBuildPlateNumber");
        if (build_plate_number == nullptr)
        {
            Py_DECREF(node);
            Py_DECREF(iterator);
            return nullptr;
        }
        if (build_plate_number != Py_None)
        {
            const long build_plate = PyLong_AsLong(build_plate_number);
            if (PyErr_Occurred())
            {
                Py_DECREF(build_plate_number);
                Py_DECREF(node);
                Py_DECREF(iterator);
                return nullptr;
            }
            counts[build_plate] += 1;
        }
        Py_DECREF(build_plate_number);
        Py_DECREF(node);
    }
    Py_DECREF(iterator);
    if (PyErr_Occurred())
    {
        return nullptr;
    }

    PyObject* result = PyDict_New();
    if (result == nullptr)
    {
        return nullptr;
    }
    for (const auto& [build_plate, count] : counts)
    {
        PyObject* key = PyLong_FromLong(build_plate);
        PyObject* value = PyLong_FromLong(count);
        if (key == nullptr || value == nullptr || PyDict_SetItem(result, key, value) != 0)
        {
            Py_XDECREF(key);
            Py_XDECREF(value);
            Py_DECREF(result);
            return nullptr;
        }
        Py_DECREF(key);
        Py_DECREF(value);
    }
    return result;
}

int backend_has_slicable_object_internal(PyObject* backend, int* has_slicable)
{
    PyObject* scene = PyObject_GetAttrString(backend, "_scene");
    if (scene == nullptr)
    {
        return -1;
    }
    PyObject* iterator = get_scene_depth_first_iterator(scene);
    Py_DECREF(scene);
    if (iterator == nullptr)
    {
        return -1;
    }

    *has_slicable = 0;
    PyObject* node = nullptr;
    while ((node = PyIter_Next(iterator)) != nullptr)
    {
        PyObject* is_sliceable = call_node_decoration(node, "isSliceable");
        const int sliceable = is_sliceable != nullptr ? PyObject_IsTrue(is_sliceable) : -1;
        Py_XDECREF(is_sliceable);
        Py_DECREF(node);
        if (sliceable < 0)
        {
            Py_DECREF(iterator);
            return -1;
        }
        if (sliceable)
        {
            *has_slicable = 1;
            break;
        }
    }
    Py_DECREF(iterator);
    return PyErr_Occurred() ? -1 : 0;
}

int backend_clear_layer_data_internal(PyObject* backend, PyObject* build_plate_numbers)
{
    PyObject* scene = PyObject_GetAttrString(backend, "_scene");
    if (scene == nullptr)
    {
        return -1;
    }
    if (ensure_scene_gcode_dict(scene) != 0)
    {
        Py_DECREF(scene);
        return -1;
    }
    PyObject* empty_gcode_dict = PyDict_New();
    if (empty_gcode_dict == nullptr || PyObject_SetAttrString(scene, "gcode_dict", empty_gcode_dict) != 0)
    {
        Py_XDECREF(empty_gcode_dict);
        Py_DECREF(scene);
        return -1;
    }
    Py_DECREF(empty_gcode_dict);

    PyObject* iterator = get_scene_depth_first_iterator(scene);
    Py_DECREF(scene);
    if (iterator == nullptr)
    {
        return -1;
    }

    PyObject* node = nullptr;
    while ((node = PyIter_Next(iterator)) != nullptr)
    {
        PyObject* layer_data = call_node_decoration(node, "getLayerData");
        if (layer_data == nullptr)
        {
            Py_DECREF(node);
            Py_DECREF(iterator);
            return -1;
        }
        const int has_layer_data = PyObject_IsTrue(layer_data);
        Py_DECREF(layer_data);
        if (has_layer_data < 0)
        {
            Py_DECREF(node);
            Py_DECREF(iterator);
            return -1;
        }
        if (!has_layer_data)
        {
            Py_DECREF(node);
            continue;
        }

        int should_remove = 1;
        if (build_plate_numbers != nullptr)
        {
            PyObject* build_plate_number = call_node_decoration(node, "getBuildPlateNumber");
            if (build_plate_number == nullptr)
            {
                Py_DECREF(node);
                Py_DECREF(iterator);
                return -1;
            }
            should_remove = PySequence_Contains(build_plate_numbers, build_plate_number);
            Py_DECREF(build_plate_number);
            if (should_remove < 0)
            {
                Py_DECREF(node);
                Py_DECREF(iterator);
                return -1;
            }
        }
        if (!should_remove)
        {
            Py_DECREF(node);
            continue;
        }

        PyObject* parent = call_node_method(node, "getParent");
        PyObject* removed = parent != nullptr ? PyObject_CallMethod(parent, "removeChild", "O", node) : nullptr;
        Py_XDECREF(parent);
        if (removed == nullptr)
        {
            Py_DECREF(node);
            Py_DECREF(iterator);
            return -1;
        }
        Py_DECREF(removed);
        Py_DECREF(node);
    }
    Py_DECREF(iterator);
    return PyErr_Occurred() ? -1 : 0;
}

int backend_mark_slice_all_internal(PyObject* backend)
{
    PyObject* cura_application_class = import_attr("cura.CuraApplication", "CuraApplication");
    if (cura_application_class == nullptr)
    {
        return -1;
    }
    PyObject* application = PyObject_CallMethod(cura_application_class, "getInstance", nullptr);
    Py_DECREF(cura_application_class);
    if (application == nullptr)
    {
        return -1;
    }
    PyObject* multi_build_plate_model = PyObject_CallMethod(application, "getMultiBuildPlateModel", nullptr);
    Py_DECREF(application);
    if (multi_build_plate_model == nullptr)
    {
        return -1;
    }
    PyObject* max_build_plate_value = PyObject_GetAttrString(multi_build_plate_model, "maxBuildPlate");
    Py_DECREF(multi_build_plate_model);
    if (max_build_plate_value == nullptr)
    {
        return -1;
    }
    const long max_build_plate = PyLong_AsLong(max_build_plate_value);
    Py_DECREF(max_build_plate_value);
    if (PyErr_Occurred())
    {
        return -1;
    }

    PyObject* queue = PyObject_GetAttrString(backend, "_build_plates_to_be_sliced");
    if (queue == nullptr)
    {
        return -1;
    }
    for (long build_plate = 0; build_plate <= max_build_plate; ++build_plate)
    {
        PyObject* build_plate_value = PyLong_FromLong(build_plate);
        if (build_plate_value == nullptr)
        {
            Py_DECREF(queue);
            return -1;
        }
        const int contains = PySequence_Contains(queue, build_plate_value);
        if (contains < 0)
        {
            Py_DECREF(build_plate_value);
            Py_DECREF(queue);
            return -1;
        }
        if (!contains && PyList_Append(queue, build_plate_value) != 0)
        {
            Py_DECREF(build_plate_value);
            Py_DECREF(queue);
            return -1;
        }
        Py_DECREF(build_plate_value);
    }
    Py_DECREF(queue);
    return 0;
}

int backend_invoke_slice_internal(PyObject* backend)
{
    PyObject* use_timer = PyObject_GetAttrString(backend, "_use_timer");
    const int timer_enabled = use_timer != nullptr ? PyObject_IsTrue(use_timer) : -1;
    Py_XDECREF(use_timer);
    if (timer_enabled < 0)
    {
        return -1;
    }
    if (!timer_enabled)
    {
        return 0;
    }

    PyObject* machine_error_checker = PyObject_GetAttrString(backend, "_machine_error_checker");
    if (machine_error_checker == nullptr)
    {
        return -1;
    }
    PyObject* change_timer = PyObject_GetAttrString(backend, "_change_timer");
    if (change_timer == nullptr)
    {
        Py_DECREF(machine_error_checker);
        return -1;
    }

    if (machine_error_checker == Py_None)
    {
        Py_DECREF(machine_error_checker);
        PyObject* result = PyObject_CallMethod(change_timer, "stop", nullptr);
        Py_DECREF(change_timer);
        if (result == nullptr)
        {
            return -1;
        }
        Py_DECREF(result);
        return 0;
    }

    PyObject* need_to_wait = PyObject_GetAttrString(machine_error_checker, "needToWaitForResult");
    Py_DECREF(machine_error_checker);
    const int should_wait = need_to_wait != nullptr ? PyObject_IsTrue(need_to_wait) : -1;
    Py_XDECREF(need_to_wait);
    if (should_wait < 0)
    {
        Py_DECREF(change_timer);
        return -1;
    }
    PyObject* result = PyObject_CallMethod(change_timer, should_wait ? "stop" : "start", nullptr);
    Py_DECREF(change_timer);
    if (result == nullptr)
    {
        return -1;
    }
    Py_DECREF(result);
    return 0;
}

int backend_determine_auto_slicing_internal(PyObject* backend, int* timer_enabled)
{
    int enable_timer = 1;
    int is_disabled = 0;

    PyObject* cura_application_class = import_attr("cura.CuraApplication", "CuraApplication");
    if (cura_application_class == nullptr)
    {
        return -1;
    }
    PyObject* application = PyObject_CallMethod(cura_application_class, "getInstance", nullptr);
    Py_DECREF(cura_application_class);
    if (application == nullptr)
    {
        return -1;
    }
    PyObject* preferences = PyObject_CallMethod(application, "getPreferences", nullptr);
    if (preferences == nullptr)
    {
        Py_DECREF(application);
        return -1;
    }
    PyObject* auto_slice = PyObject_CallMethod(preferences, "getValue", "s", "general/auto_slice");
    Py_DECREF(preferences);
    if (auto_slice == nullptr)
    {
        Py_DECREF(application);
        return -1;
    }
    const int auto_slice_enabled = PyObject_IsTrue(auto_slice);
    Py_DECREF(auto_slice);
    if (auto_slice_enabled < 0)
    {
        Py_DECREF(application);
        return -1;
    }
    if (!auto_slice_enabled)
    {
        enable_timer = 0;
    }

    PyObject* scene = PyObject_GetAttrString(backend, "_scene");
    if (scene == nullptr)
    {
        Py_DECREF(application);
        return -1;
    }
    if (ensure_scene_gcode_dict(scene) != 0)
    {
        Py_DECREF(scene);
        Py_DECREF(application);
        return -1;
    }
    PyObject* gcode_dict = PyObject_GetAttrString(scene, "gcode_dict");
    PyObject* iterator = get_scene_depth_first_iterator(scene);
    Py_DECREF(scene);
    if (gcode_dict == nullptr || iterator == nullptr)
    {
        Py_XDECREF(gcode_dict);
        Py_XDECREF(iterator);
        Py_DECREF(application);
        return -1;
    }

    PyObject* node = nullptr;
    while ((node = PyIter_Next(iterator)) != nullptr)
    {
        PyObject* block_slicing = call_node_decoration(node, "isBlockSlicing");
        const int blocks_slicing = block_slicing != nullptr ? PyObject_IsTrue(block_slicing) : -1;
        Py_XDECREF(block_slicing);
        if (blocks_slicing < 0)
        {
            Py_DECREF(node);
            Py_DECREF(iterator);
            Py_DECREF(gcode_dict);
            Py_DECREF(application);
            return -1;
        }
        if (blocks_slicing)
        {
            enable_timer = 0;
            is_disabled = 1;
            if (set_backend_state(backend, "Disabled") != 0)
            {
                Py_DECREF(node);
                Py_DECREF(iterator);
                Py_DECREF(gcode_dict);
                Py_DECREF(application);
                return -1;
            }
        }

        PyObject* gcode_list = call_node_decoration(node, "getGCodeList");
        if (gcode_list == nullptr)
        {
            Py_DECREF(node);
            Py_DECREF(iterator);
            Py_DECREF(gcode_dict);
            Py_DECREF(application);
            return -1;
        }
        if (gcode_list != Py_None)
        {
            PyObject* build_plate_number = call_node_decoration(node, "getBuildPlateNumber");
            if (build_plate_number == nullptr || PyDict_SetItem(gcode_dict, build_plate_number, gcode_list) != 0)
            {
                Py_XDECREF(build_plate_number);
                Py_DECREF(gcode_list);
                Py_DECREF(node);
                Py_DECREF(iterator);
                Py_DECREF(gcode_dict);
                Py_DECREF(application);
                return -1;
            }
            Py_DECREF(build_plate_number);
        }
        Py_DECREF(gcode_list);
        Py_DECREF(node);
    }
    Py_DECREF(iterator);
    Py_DECREF(gcode_dict);
    Py_DECREF(application);
    if (PyErr_Occurred())
    {
        return -1;
    }

    PyObject* disabled_value = is_disabled ? Py_True : Py_False;
    if (PyObject_SetAttrString(backend, "_is_disabled", disabled_value) != 0)
    {
        return -1;
    }

    PyObject* current_use_timer = PyObject_GetAttrString(backend, "_use_timer");
    const int current_timer_enabled = current_use_timer != nullptr ? PyObject_IsTrue(current_use_timer) : -1;
    Py_XDECREF(current_use_timer);
    if (current_timer_enabled < 0)
    {
        return -1;
    }
    if (current_timer_enabled == enable_timer)
    {
        *timer_enabled = current_timer_enabled;
        return 0;
    }

    PyObject* result = nullptr;
    if (enable_timer)
    {
        if (set_backend_state(backend, "NotStarted") != 0)
        {
            return -1;
        }
        result = PyObject_CallMethod(backend, "enableTimer", nullptr);
    }
    else
    {
        result = PyObject_CallMethod(backend, "disableTimer", nullptr);
    }
    if (result == nullptr)
    {
        return -1;
    }
    Py_DECREF(result);
    *timer_enabled = enable_timer;
    return 0;
}

int backend_needs_slicing_internal(PyObject* backend)
{
    int has_slicable = 0;
    if (backend_has_slicable_object_internal(backend, &has_slicable) != 0)
    {
        return -1;
    }
    if (!has_slicable)
    {
        return 0;
    }

    int timer_enabled = 0;
    if (backend_determine_auto_slicing_internal(backend, &timer_enabled) != 0)
    {
        return -1;
    }

    PyObject* stop_result = PyObject_CallMethod(backend, "stopSlicing", nullptr);
    if (stop_result == nullptr)
    {
        return -1;
    }
    Py_DECREF(stop_result);

    if (backend_mark_slice_all_internal(backend) != 0)
    {
        return -1;
    }

    PyObject* processing_progress = PyObject_GetAttrString(backend, "processingProgress");
    PyObject* emit_result = processing_progress != nullptr ? PyObject_CallMethod(processing_progress, "emit", "d", 0.0) : nullptr;
    Py_XDECREF(processing_progress);
    if (emit_result == nullptr)
    {
        return -1;
    }
    Py_DECREF(emit_result);

    if (!timer_enabled && backend_clear_layer_data_internal(backend, nullptr) != 0)
    {
        return -1;
    }
    return 0;
}

PyObject* count_backend_objects_per_build_plate(PyObject*, PyObject* args)
{
    PyObject* backend = nullptr;
    if (!PyArg_ParseTuple(args, "O:count_backend_objects_per_build_plate", &backend))
    {
        return nullptr;
    }
    PyObject* scene = PyObject_GetAttrString(backend, "_scene");
    if (scene == nullptr)
    {
        return nullptr;
    }
    PyObject* result = build_num_objects_per_plate(scene);
    Py_DECREF(scene);
    return result;
}

PyObject* backend_has_slicable_object(PyObject*, PyObject* args)
{
    PyObject* backend = nullptr;
    if (!PyArg_ParseTuple(args, "O:backend_has_slicable_object", &backend))
    {
        return nullptr;
    }
    int has_slicable = 0;
    if (backend_has_slicable_object_internal(backend, &has_slicable) != 0)
    {
        return nullptr;
    }
    if (has_slicable)
    {
        Py_RETURN_TRUE;
    }
    Py_RETURN_FALSE;
}

PyObject* backend_clear_layer_data(PyObject*, PyObject* args)
{
    PyObject* backend = nullptr;
    PyObject* build_plate_numbers = Py_None;
    if (!PyArg_ParseTuple(args, "O|O:backend_clear_layer_data", &backend, &build_plate_numbers))
    {
        return nullptr;
    }
    if (build_plate_numbers == Py_None)
    {
        build_plate_numbers = nullptr;
    }
    if (backend_clear_layer_data_internal(backend, build_plate_numbers) != 0)
    {
        return nullptr;
    }
    Py_RETURN_NONE;
}

PyObject* backend_mark_slice_all(PyObject*, PyObject* args)
{
    PyObject* backend = nullptr;
    if (!PyArg_ParseTuple(args, "O:backend_mark_slice_all", &backend))
    {
        return nullptr;
    }
    if (backend_mark_slice_all_internal(backend) != 0)
    {
        return nullptr;
    }
    Py_RETURN_NONE;
}

PyObject* determine_backend_auto_slicing(PyObject*, PyObject* args)
{
    PyObject* backend = nullptr;
    if (!PyArg_ParseTuple(args, "O:determine_backend_auto_slicing", &backend))
    {
        return nullptr;
    }
    int timer_enabled = 0;
    if (backend_determine_auto_slicing_internal(backend, &timer_enabled) != 0)
    {
        return nullptr;
    }
    if (timer_enabled)
    {
        Py_RETURN_TRUE;
    }
    Py_RETURN_FALSE;
}

PyObject* backend_invoke_slice(PyObject*, PyObject* args)
{
    PyObject* backend = nullptr;
    if (!PyArg_ParseTuple(args, "O:backend_invoke_slice", &backend))
    {
        return nullptr;
    }
    if (backend_invoke_slice_internal(backend) != 0)
    {
        return nullptr;
    }
    Py_RETURN_NONE;
}

PyObject* backend_needs_slicing(PyObject*, PyObject* args)
{
    PyObject* backend = nullptr;
    if (!PyArg_ParseTuple(args, "O:backend_needs_slicing", &backend))
    {
        return nullptr;
    }
    if (backend_needs_slicing_internal(backend) != 0)
    {
        return nullptr;
    }
    Py_RETURN_NONE;
}

PyObject* backend_on_changed(PyObject*, PyObject* args)
{
    PyObject* backend = nullptr;
    if (!PyArg_ParseTuple(args, "O:backend_on_changed", &backend))
    {
        return nullptr;
    }
    if (backend_needs_slicing_internal(backend) != 0 || backend_invoke_slice_internal(backend) != 0)
    {
        return nullptr;
    }
    Py_RETURN_NONE;
}

PyObject* backend_on_stack_error_check_finished(PyObject*, PyObject* args)
{
    PyObject* backend = nullptr;
    if (!PyArg_ParseTuple(args, "O:backend_on_stack_error_check_finished", &backend))
    {
        return nullptr;
    }
    int timer_enabled = 0;
    if (backend_determine_auto_slicing_internal(backend, &timer_enabled) != 0)
    {
        return nullptr;
    }
    PyObject* is_disabled = PyObject_GetAttrString(backend, "_is_disabled");
    const int disabled = is_disabled != nullptr ? PyObject_IsTrue(is_disabled) : -1;
    Py_XDECREF(is_disabled);
    if (disabled < 0)
    {
        return nullptr;
    }
    if (disabled)
    {
        Py_RETURN_NONE;
    }

    PyObject* slicing = PyObject_GetAttrString(backend, "_slicing");
    const int is_slicing = slicing != nullptr ? PyObject_IsTrue(slicing) : -1;
    Py_XDECREF(slicing);
    if (is_slicing < 0)
    {
        return nullptr;
    }
    PyObject* queue = PyObject_GetAttrString(backend, "_build_plates_to_be_sliced");
    const int has_queue = queue != nullptr ? PyObject_IsTrue(queue) : -1;
    Py_XDECREF(queue);
    if (has_queue < 0)
    {
        return nullptr;
    }
    if (!is_slicing && has_queue)
    {
        if (backend_needs_slicing_internal(backend) != 0 || backend_needs_slicing_internal(backend) != 0 || backend_invoke_slice_internal(backend) != 0)
        {
            return nullptr;
        }
    }
    Py_RETURN_NONE;
}

PyObject* backend_on_extruder_changed(PyObject*, PyObject* args)
{
    PyObject* backend = nullptr;
    if (!PyArg_ParseTuple(args, "O:backend_on_extruder_changed", &backend))
    {
        return nullptr;
    }
    PyObject* multi_build_plate_model = PyObject_GetAttrString(backend, "_multi_build_plate_model");
    if (multi_build_plate_model == nullptr)
    {
        return nullptr;
    }
    if (multi_build_plate_model == Py_None)
    {
        Py_DECREF(multi_build_plate_model);
        if (call_logger_log("w", "CuraEngineBackend does not have multi_build_plate_model assigned!") != 0)
        {
            return nullptr;
        }
        Py_RETURN_NONE;
    }
    PyObject* max_build_plate_value = PyObject_GetAttrString(multi_build_plate_model, "maxBuildPlate");
    Py_DECREF(multi_build_plate_model);
    if (max_build_plate_value == nullptr)
    {
        return nullptr;
    }
    const long max_build_plate = PyLong_AsLong(max_build_plate_value);
    Py_DECREF(max_build_plate_value);
    if (PyErr_Occurred())
    {
        return nullptr;
    }

    PyObject* queue = PyObject_GetAttrString(backend, "_build_plates_to_be_sliced");
    if (queue == nullptr)
    {
        return nullptr;
    }
    for (long build_plate = 0; build_plate <= max_build_plate; ++build_plate)
    {
        PyObject* build_plate_value = PyLong_FromLong(build_plate);
        if (build_plate_value == nullptr)
        {
            Py_DECREF(queue);
            return nullptr;
        }
        const int contains = PySequence_Contains(queue, build_plate_value);
        if (contains < 0)
        {
            Py_DECREF(build_plate_value);
            Py_DECREF(queue);
            return nullptr;
        }
        if (!contains && PyList_Append(queue, build_plate_value) != 0)
        {
            Py_DECREF(build_plate_value);
            Py_DECREF(queue);
            return nullptr;
        }
        Py_DECREF(build_plate_value);
    }
    Py_DECREF(queue);
    if (backend_invoke_slice_internal(backend) != 0)
    {
        return nullptr;
    }
    Py_RETURN_NONE;
}

PyObject* backend_on_scene_changed(PyObject*, PyObject* args)
{
    PyObject* backend = nullptr;
    PyObject* source = nullptr;
    if (!PyArg_ParseTuple(args, "OO:backend_on_scene_changed", &backend, &source))
    {
        return nullptr;
    }

    PyObject* scene = PyObject_GetAttrString(backend, "_scene");
    if (scene == nullptr)
    {
        return nullptr;
    }
    PyObject* scene_root = PyObject_CallMethod(scene, "getRoot", nullptr);
    if (scene_root == nullptr)
    {
        Py_DECREF(scene);
        return nullptr;
    }
    const bool is_root = source == scene_root;

    if (!is_root)
    {
        PyObject* is_sliceable = call_node_decoration(source, "isSliceable");
        const int sliceable = is_sliceable != nullptr ? PyObject_IsTrue(is_sliceable) : -1;
        Py_XDECREF(is_sliceable);
        if (sliceable < 0)
        {
            Py_DECREF(scene_root);
            Py_DECREF(scene);
            return nullptr;
        }
        if (!sliceable)
        {
            Py_DECREF(scene_root);
            Py_DECREF(scene);
            Py_RETURN_NONE;
        }
    }

    PyObject* block_slicing = call_node_decoration(source, "isBlockSlicing");
    PyObject* layer_data = block_slicing != nullptr ? call_node_decoration(source, "getLayerData") : nullptr;
    const int blocks_slicing = block_slicing != nullptr ? PyObject_IsTrue(block_slicing) : -1;
    const int has_layer_data = layer_data != nullptr ? PyObject_IsTrue(layer_data) : -1;
    Py_XDECREF(block_slicing);
    Py_XDECREF(layer_data);
    if (blocks_slicing < 0 || has_layer_data < 0)
    {
        Py_DECREF(scene_root);
        Py_DECREF(scene);
        return nullptr;
    }
    if (blocks_slicing && has_layer_data)
    {
        PyObject* empty_dict = PyDict_New();
        if (empty_dict == nullptr || PyObject_SetAttrString(backend, "_stored_optimized_layer_data", empty_dict) != 0)
        {
            Py_XDECREF(empty_dict);
            Py_DECREF(scene_root);
            Py_DECREF(scene);
            return nullptr;
        }
        Py_DECREF(empty_dict);
    }

    PyObject* source_build_plate_number = call_node_decoration(source, "getBuildPlateNumber");
    if (source_build_plate_number == nullptr)
    {
        Py_DECREF(scene_root);
        Py_DECREF(scene);
        return nullptr;
    }

    std::set<long> changed_plates;
    if (is_root)
    {
        PyObject* num_objects = build_num_objects_per_plate(scene);
        PyObject* last_num_objects = PyObject_GetAttrString(backend, "_last_num_objects");
        if (num_objects == nullptr || last_num_objects == nullptr)
        {
            Py_XDECREF(num_objects);
            Py_XDECREF(last_num_objects);
            Py_DECREF(source_build_plate_number);
            Py_DECREF(scene_root);
            Py_DECREF(scene);
            return nullptr;
        }
        std::map<long, long> previous_counts;
        PyObject* key = nullptr;
        PyObject* value = nullptr;
        Py_ssize_t position = 0;
        while (PyDict_Next(last_num_objects, &position, &key, &value))
        {
            const long build_plate = PyLong_AsLong(key);
            const long count = PyLong_AsLong(value);
            if (PyErr_Occurred())
            {
                Py_DECREF(num_objects);
                Py_DECREF(last_num_objects);
                Py_DECREF(source_build_plate_number);
                Py_DECREF(scene_root);
                Py_DECREF(scene);
                return nullptr;
            }
            previous_counts[build_plate] = count;
            changed_plates.insert(build_plate);
        }
        std::map<long, long> current_counts;
        position = 0;
        while (PyDict_Next(num_objects, &position, &key, &value))
        {
            const long build_plate = PyLong_AsLong(key);
            const long count = PyLong_AsLong(value);
            if (PyErr_Occurred())
            {
                Py_DECREF(num_objects);
                Py_DECREF(last_num_objects);
                Py_DECREF(source_build_plate_number);
                Py_DECREF(scene_root);
                Py_DECREF(scene);
                return nullptr;
            }
            current_counts[build_plate] = count;
            changed_plates.insert(build_plate);
        }
        for (auto it = changed_plates.begin(); it != changed_plates.end();)
        {
            const long build_plate = *it;
            const auto previous = previous_counts.find(build_plate);
            const auto current = current_counts.find(build_plate);
            const bool changed = previous == previous_counts.end() || current == current_counts.end() || previous->second != current->second;
            if (!changed)
            {
                it = changed_plates.erase(it);
                continue;
            }
            PyObject* build_plate_key = PyLong_FromLong(build_plate);
            PyObject* build_plate_value = PyLong_FromLong(current != current_counts.end() ? current->second : 0);
            if (build_plate_key == nullptr || build_plate_value == nullptr || PyDict_SetItem(last_num_objects, build_plate_key, build_plate_value) != 0)
            {
                Py_XDECREF(build_plate_key);
                Py_XDECREF(build_plate_value);
                Py_DECREF(num_objects);
                Py_DECREF(last_num_objects);
                Py_DECREF(source_build_plate_number);
                Py_DECREF(scene_root);
                Py_DECREF(scene);
                return nullptr;
            }
            Py_DECREF(build_plate_key);
            Py_DECREF(build_plate_value);
            ++it;
        }
        Py_DECREF(num_objects);
        Py_DECREF(last_num_objects);
    }
    else
    {
        PyObject* is_group = call_node_decoration(source, "isGroup");
        const int group = is_group != nullptr ? PyObject_IsTrue(is_group) : -1;
        Py_XDECREF(is_group);
        if (group < 0)
        {
            Py_DECREF(source_build_plate_number);
            Py_DECREF(scene_root);
            Py_DECREF(scene);
            return nullptr;
        }
        if (!group)
        {
            PyObject* mesh_data = call_node_method(source, "getMeshData");
            if (mesh_data == nullptr)
            {
                Py_DECREF(source_build_plate_number);
                Py_DECREF(scene_root);
                Py_DECREF(scene);
                return nullptr;
            }
            if (mesh_data == Py_None)
            {
                Py_DECREF(mesh_data);
                Py_DECREF(source_build_plate_number);
                Py_DECREF(scene_root);
                Py_DECREF(scene);
                Py_RETURN_NONE;
            }
            PyObject* vertices = PyObject_CallMethod(mesh_data, "getVertices", nullptr);
            Py_DECREF(mesh_data);
            if (vertices == nullptr)
            {
                Py_DECREF(source_build_plate_number);
                Py_DECREF(scene_root);
                Py_DECREF(scene);
                return nullptr;
            }
            if (vertices == Py_None)
            {
                Py_DECREF(vertices);
                Py_DECREF(source_build_plate_number);
                Py_DECREF(scene_root);
                Py_DECREF(scene);
                Py_RETURN_NONE;
            }
            Py_DECREF(vertices);
        }
        if (source_build_plate_number != Py_None)
        {
            const long build_plate = PyLong_AsLong(source_build_plate_number);
            if (PyErr_Occurred())
            {
                Py_DECREF(source_build_plate_number);
                Py_DECREF(scene_root);
                Py_DECREF(scene);
                return nullptr;
            }
            changed_plates.insert(build_plate);
        }
    }

    Py_DECREF(scene_root);
    Py_DECREF(scene);
    if (changed_plates.empty())
    {
        Py_DECREF(source_build_plate_number);
        Py_RETURN_NONE;
    }

    PyObject* tool_active = PyObject_GetAttrString(backend, "_tool_active");
    const int is_tool_active = tool_active != nullptr ? PyObject_IsTrue(tool_active) : -1;
    Py_XDECREF(tool_active);
    if (is_tool_active < 0)
    {
        Py_DECREF(source_build_plate_number);
        return nullptr;
    }
    if (is_tool_active)
    {
        PyObject* postponed = PyObject_GetAttrString(backend, "_postponed_scene_change_sources");
        if (postponed == nullptr)
        {
            Py_DECREF(source_build_plate_number);
            return nullptr;
        }
        const int contains = PySequence_Contains(postponed, source);
        if (contains < 0)
        {
            Py_DECREF(postponed);
            Py_DECREF(source_build_plate_number);
            return nullptr;
        }
        if (!contains && PyList_Append(postponed, source) != 0)
        {
            Py_DECREF(postponed);
            Py_DECREF(source_build_plate_number);
            return nullptr;
        }
        Py_DECREF(postponed);
        Py_DECREF(source_build_plate_number);
        Py_RETURN_NONE;
    }

    PyObject* stop_result = PyObject_CallMethod(backend, "stopSlicing", nullptr);
    if (stop_result == nullptr)
    {
        Py_DECREF(source_build_plate_number);
        return nullptr;
    }
    Py_DECREF(stop_result);

    PyObject* queue = PyObject_GetAttrString(backend, "_build_plates_to_be_sliced");
    PyObject* print_duration_message = PyObject_GetAttrString(backend, "printDurationMessage");
    if (queue == nullptr || print_duration_message == nullptr)
    {
        Py_XDECREF(queue);
        Py_XDECREF(print_duration_message);
        Py_DECREF(source_build_plate_number);
        return nullptr;
    }
    for (const long build_plate : changed_plates)
    {
        PyObject* build_plate_value = PyLong_FromLong(build_plate);
        PyObject* empty_dict = PyDict_New();
        PyObject* empty_list = PyList_New(0);
        if (build_plate_value == nullptr || empty_dict == nullptr || empty_list == nullptr)
        {
            Py_XDECREF(build_plate_value);
            Py_XDECREF(empty_dict);
            Py_XDECREF(empty_list);
            Py_DECREF(queue);
            Py_DECREF(print_duration_message);
            Py_DECREF(source_build_plate_number);
            return nullptr;
        }
        const int contains = PySequence_Contains(queue, build_plate_value);
        if (contains < 0)
        {
            Py_DECREF(build_plate_value);
            Py_DECREF(empty_dict);
            Py_DECREF(empty_list);
            Py_DECREF(queue);
            Py_DECREF(print_duration_message);
            Py_DECREF(source_build_plate_number);
            return nullptr;
        }
        if (!contains && PyList_Append(queue, build_plate_value) != 0)
        {
            Py_DECREF(build_plate_value);
            Py_DECREF(empty_dict);
            Py_DECREF(empty_list);
            Py_DECREF(queue);
            Py_DECREF(print_duration_message);
            Py_DECREF(source_build_plate_number);
            return nullptr;
        }
        PyObject* emit_result = PyObject_CallMethod(print_duration_message, "emit", "OOO", source_build_plate_number, empty_dict, empty_list);
        Py_DECREF(build_plate_value);
        Py_DECREF(empty_dict);
        Py_DECREF(empty_list);
        if (emit_result == nullptr)
        {
            Py_DECREF(queue);
            Py_DECREF(print_duration_message);
            Py_DECREF(source_build_plate_number);
            return nullptr;
        }
        Py_DECREF(emit_result);
    }
    Py_DECREF(queue);
    Py_DECREF(print_duration_message);

    PyObject* processing_progress = PyObject_GetAttrString(backend, "processingProgress");
    PyObject* progress_result = processing_progress != nullptr ? PyObject_CallMethod(processing_progress, "emit", "d", 0.0) : nullptr;
    Py_XDECREF(processing_progress);
    if (progress_result == nullptr)
    {
        Py_DECREF(source_build_plate_number);
        return nullptr;
    }
    Py_DECREF(progress_result);

    PyObject* changed_sequence = PyList_New(static_cast<Py_ssize_t>(changed_plates.size()));
    if (changed_sequence == nullptr)
    {
        Py_DECREF(source_build_plate_number);
        return nullptr;
    }
    Py_ssize_t changed_index = 0;
    for (const long build_plate : changed_plates)
    {
        PyObject* build_plate_value = PyLong_FromLong(build_plate);
        if (build_plate_value == nullptr)
        {
            Py_DECREF(changed_sequence);
            Py_DECREF(source_build_plate_number);
            return nullptr;
        }
        PyList_SET_ITEM(changed_sequence, changed_index++, build_plate_value);
    }
    if (backend_clear_layer_data_internal(backend, changed_sequence) != 0)
    {
        Py_DECREF(changed_sequence);
        Py_DECREF(source_build_plate_number);
        return nullptr;
    }
    Py_DECREF(changed_sequence);
    Py_DECREF(source_build_plate_number);
    if (backend_invoke_slice_internal(backend) != 0)
    {
        return nullptr;
    }
    Py_RETURN_NONE;
}

PyObject* start_backend_slice(PyObject*, PyObject* args)
{
    PyObject* backend = nullptr;
    if (!PyArg_ParseTuple(args, "O:start_backend_slice", &backend))
    {
        return nullptr;
    }

    PyObject* init_done = PyObject_GetAttrString(backend, "_init_done");
    const int initialized = init_done != nullptr ? PyObject_IsTrue(init_done) : -1;
    Py_XDECREF(init_done);
    if (initialized < 0)
    {
        return nullptr;
    }
    if (!initialized)
    {
        if (PyObject_SetAttrString(backend, "_immediate_slice_after_init", Py_True) != 0)
        {
            return nullptr;
        }
        Py_RETURN_NONE;
    }
    if (PyObject_SetAttrString(backend, "_immediate_slice_after_init", Py_False) != 0)
    {
        return nullptr;
    }

    PyObject* snapshot_result = PyObject_CallMethod(backend, "_createSnapshot", nullptr);
    if (snapshot_result == nullptr)
    {
        return nullptr;
    }
    Py_DECREF(snapshot_result);

    PyObject* start_plugins_result = PyObject_CallMethod(backend, "startPlugins", nullptr);
    if (start_plugins_result == nullptr)
    {
        return nullptr;
    }
    Py_DECREF(start_plugins_result);

    if (call_logger_log("i", "Starting to slice...") != 0)
    {
        return nullptr;
    }
    const double start_time = std::chrono::duration<double>(std::chrono::system_clock::now().time_since_epoch()).count();
    PyObject* start_time_value = PyFloat_FromDouble(start_time);
    if (start_time_value == nullptr || PyObject_SetAttrString(backend, "_time_start_process", start_time_value) != 0)
    {
        Py_XDECREF(start_time_value);
        return nullptr;
    }
    Py_DECREF(start_time_value);

    PyObject* queue = PyObject_GetAttrString(backend, "_build_plates_to_be_sliced");
    const int has_queue = queue != nullptr ? PyObject_IsTrue(queue) : -1;
    if (has_queue < 0)
    {
        Py_XDECREF(queue);
        return nullptr;
    }
    if (!has_queue)
    {
        Py_DECREF(queue);
        PyObject* processing_progress = PyObject_GetAttrString(backend, "processingProgress");
        PyObject* progress_result = processing_progress != nullptr ? PyObject_CallMethod(processing_progress, "emit", "d", 1.0) : nullptr;
        Py_XDECREF(processing_progress);
        if (progress_result == nullptr || call_logger_log("w", "Slice unnecessary, nothing has changed that needs reslicing.") != 0 ||
            set_backend_state(backend, "Done") != 0)
        {
            Py_XDECREF(progress_result);
            return nullptr;
        }
        Py_DECREF(progress_result);
        Py_RETURN_NONE;
    }

    PyObject* process_layers_job = PyObject_GetAttrString(backend, "_process_layers_job");
    const int layers_busy = process_layers_job != nullptr && process_layers_job != Py_None ? PyObject_IsTrue(process_layers_job) : 0;
    Py_XDECREF(process_layers_job);
    if (layers_busy < 0)
    {
        Py_DECREF(queue);
        return nullptr;
    }
    if (layers_busy)
    {
        Py_DECREF(queue);
        if (call_logger_log("d", "Process layers job still busy, trying later.") != 0)
        {
            return nullptr;
        }
        Py_RETURN_NONE;
    }

    PyObject* scene = PyObject_GetAttrString(backend, "_scene");
    if (scene == nullptr)
    {
        Py_DECREF(queue);
        return nullptr;
    }
    if (ensure_scene_gcode_dict(scene) != 0)
    {
        Py_DECREF(scene);
        Py_DECREF(queue);
        return nullptr;
    }

    PyObject* cura_application_class = import_attr("cura.CuraApplication", "CuraApplication");
    if (cura_application_class == nullptr)
    {
        Py_DECREF(scene);
        Py_DECREF(queue);
        return nullptr;
    }
    PyObject* application = PyObject_CallMethod(cura_application_class, "getInstance", nullptr);
    Py_DECREF(cura_application_class);
    if (application == nullptr)
    {
        Py_DECREF(scene);
        Py_DECREF(queue);
        return nullptr;
    }
    PyObject* multi_build_plate_model = PyObject_CallMethod(application, "getMultiBuildPlateModel", nullptr);
    PyObject* active_build_plate_value = multi_build_plate_model != nullptr ? PyObject_GetAttrString(multi_build_plate_model, "activeBuildPlate") : nullptr;
    Py_XDECREF(multi_build_plate_model);
    if (active_build_plate_value == nullptr)
    {
        Py_DECREF(application);
        Py_DECREF(scene);
        Py_DECREF(queue);
        return nullptr;
    }
    const long active_build_plate = PyLong_AsLong(active_build_plate_value);
    Py_DECREF(active_build_plate_value);
    if (PyErr_Occurred())
    {
        Py_DECREF(application);
        Py_DECREF(scene);
        Py_DECREF(queue);
        return nullptr;
    }

    PyObject* build_plate_to_slice = PyList_GetItem(queue, 0);
    if (build_plate_to_slice == nullptr)
    {
        Py_DECREF(application);
        Py_DECREF(scene);
        Py_DECREF(queue);
        return nullptr;
    }
    Py_INCREF(build_plate_to_slice);
    if (PySequence_DelItem(queue, 0) != 0)
    {
        Py_DECREF(build_plate_to_slice);
        Py_DECREF(application);
        Py_DECREF(scene);
        Py_DECREF(queue);
        return nullptr;
    }
    if (call_logger_log("d", "Going to slice build plate [%s]!", build_plate_to_slice) != 0)
    {
        Py_DECREF(build_plate_to_slice);
        Py_DECREF(application);
        Py_DECREF(scene);
        Py_DECREF(queue);
        return nullptr;
    }

    PyObject* num_objects = build_num_objects_per_plate(scene);
    if (num_objects == nullptr)
    {
        Py_DECREF(build_plate_to_slice);
        Py_DECREF(application);
        Py_DECREF(scene);
        Py_DECREF(queue);
        return nullptr;
    }

    PyObject* empty_layer_list = PyList_New(0);
    if (empty_layer_list == nullptr || PyObject_SetAttrString(backend, "_stored_layer_data", empty_layer_list) != 0)
    {
        Py_XDECREF(empty_layer_list);
        Py_DECREF(num_objects);
        Py_DECREF(build_plate_to_slice);
        Py_DECREF(application);
        Py_DECREF(scene);
        Py_DECREF(queue);
        return nullptr;
    }
    Py_DECREF(empty_layer_list);

    const int has_plate_objects = PyDict_Contains(num_objects, build_plate_to_slice);
    PyObject* object_count = has_plate_objects == 1 ? PyDict_GetItem(num_objects, build_plate_to_slice) : nullptr;
    const long object_count_value = object_count != nullptr ? PyLong_AsLong(object_count) : 0;
    if (has_plate_objects < 0 || (object_count != nullptr && PyErr_Occurred()))
    {
        Py_DECREF(num_objects);
        Py_DECREF(build_plate_to_slice);
        Py_DECREF(application);
        Py_DECREF(scene);
        Py_DECREF(queue);
        return nullptr;
    }
    if (!has_plate_objects || object_count_value == 0)
    {
        PyObject* gcode_dict = PyObject_GetAttrString(scene, "gcode_dict");
        PyObject* empty_gcode_list = PyList_New(0);
        if (gcode_dict == nullptr || empty_gcode_list == nullptr || PyDict_SetItem(gcode_dict, build_plate_to_slice, empty_gcode_list) != 0 ||
            call_logger_log("d", "Build plate %s has no objects to be sliced, skipping", build_plate_to_slice) != 0)
        {
            Py_XDECREF(gcode_dict);
            Py_XDECREF(empty_gcode_list);
            Py_DECREF(num_objects);
            Py_DECREF(build_plate_to_slice);
            Py_DECREF(application);
            Py_DECREF(scene);
            Py_DECREF(queue);
            return nullptr;
        }
        Py_DECREF(gcode_dict);
        Py_DECREF(empty_gcode_list);
        Py_DECREF(num_objects);
        const int queue_has_more = PyObject_IsTrue(queue);
        Py_DECREF(queue);
        Py_DECREF(scene);
        Py_DECREF(application);
        Py_DECREF(build_plate_to_slice);
        if (queue_has_more < 0)
        {
            return nullptr;
        }
        if (queue_has_more)
        {
            return start_backend_slice(nullptr, args);
        }
        Py_RETURN_NONE;
    }
    Py_DECREF(num_objects);

    PyObject* stored_optimized_layer_data = PyObject_GetAttrString(backend, "_stored_optimized_layer_data");
    PyObject* empty_optimized_layers = PyList_New(0);
    if (stored_optimized_layer_data == nullptr || empty_optimized_layers == nullptr ||
        PyDict_SetItem(stored_optimized_layer_data, build_plate_to_slice, empty_optimized_layers) != 0)
    {
        Py_XDECREF(stored_optimized_layer_data);
        Py_XDECREF(empty_optimized_layers);
        Py_DECREF(build_plate_to_slice);
        Py_DECREF(application);
        Py_DECREF(scene);
        Py_DECREF(queue);
        return nullptr;
    }
    Py_DECREF(stored_optimized_layer_data);
    Py_DECREF(empty_optimized_layers);

    PyObject* print_information = PyObject_CallMethod(application, "getPrintInformation", nullptr);
    const int has_print_information = print_information != nullptr && print_information != Py_None ? PyObject_IsTrue(print_information) : 0;
    if (has_print_information < 0)
    {
        Py_XDECREF(print_information);
        Py_DECREF(build_plate_to_slice);
        Py_DECREF(application);
        Py_DECREF(scene);
        Py_DECREF(queue);
        return nullptr;
    }
    const long build_plate_number = PyLong_AsLong(build_plate_to_slice);
    if (PyErr_Occurred())
    {
        Py_XDECREF(print_information);
        Py_DECREF(build_plate_to_slice);
        Py_DECREF(application);
        Py_DECREF(scene);
        Py_DECREF(queue);
        return nullptr;
    }
    if (has_print_information && build_plate_number == active_build_plate)
    {
        PyObject* zero_result = PyObject_CallMethod(print_information, "setToZeroPrintInformation", "l", build_plate_number);
        if (zero_result == nullptr)
        {
            Py_DECREF(print_information);
            Py_DECREF(build_plate_to_slice);
            Py_DECREF(application);
            Py_DECREF(scene);
            Py_DECREF(queue);
            return nullptr;
        }
        Py_DECREF(zero_result);
    }
    Py_XDECREF(print_information);

    PyObject* process = PyObject_GetAttrString(backend, "_process");
    const bool has_process = process != nullptr && process != Py_None;
    Py_XDECREF(process);
    if (!has_process)
    {
        PyObject* create_socket_result = PyObject_CallMethod(backend, "_createSocket", nullptr);
        if (create_socket_result == nullptr)
        {
            Py_DECREF(build_plate_to_slice);
            Py_DECREF(application);
            Py_DECREF(scene);
            Py_DECREF(queue);
            return nullptr;
        }
        Py_DECREF(create_socket_result);
    }
    PyObject* stop_result = PyObject_CallMethod(backend, "stopSlicing", nullptr);
    if (stop_result == nullptr)
    {
        Py_DECREF(build_plate_to_slice);
        Py_DECREF(application);
        Py_DECREF(scene);
        Py_DECREF(queue);
        return nullptr;
    }
    Py_DECREF(stop_result);
    if (PyObject_SetAttrString(backend, "_engine_is_fresh", Py_False) != 0)
    {
        Py_DECREF(build_plate_to_slice);
        Py_DECREF(application);
        Py_DECREF(scene);
        Py_DECREF(queue);
        return nullptr;
    }

    PyObject* processing_progress = PyObject_GetAttrString(backend, "processingProgress");
    PyObject* progress_result = processing_progress != nullptr ? PyObject_CallMethod(processing_progress, "emit", "d", 0.0) : nullptr;
    Py_XDECREF(processing_progress);
    if (progress_result == nullptr)
    {
        Py_DECREF(build_plate_to_slice);
        Py_DECREF(application);
        Py_DECREF(scene);
        Py_DECREF(queue);
        return nullptr;
    }
    Py_DECREF(progress_result);

    PyObject* backend_state_change = PyObject_GetAttrString(backend, "backendStateChange");
    PyObject* not_started_state = get_backend_state_value("NotStarted");
    PyObject* backend_state_result = (backend_state_change != nullptr && not_started_state != nullptr)
        ? PyObject_CallMethod(backend_state_change, "emit", "O", not_started_state)
        : nullptr;
    Py_XDECREF(backend_state_change);
    Py_XDECREF(not_started_state);
    if (backend_state_result == nullptr)
    {
        Py_DECREF(build_plate_to_slice);
        Py_DECREF(application);
        Py_DECREF(scene);
        Py_DECREF(queue);
        return nullptr;
    }
    Py_DECREF(backend_state_result);

    PyObject* gcode_dict = PyObject_GetAttrString(scene, "gcode_dict");
    PyObject* empty_gcode_list = PyList_New(0);
    if (gcode_dict == nullptr || empty_gcode_list == nullptr || PyDict_SetItem(gcode_dict, build_plate_to_slice, empty_gcode_list) != 0)
    {
        Py_XDECREF(gcode_dict);
        Py_XDECREF(empty_gcode_list);
        Py_DECREF(build_plate_to_slice);
        Py_DECREF(application);
        Py_DECREF(scene);
        Py_DECREF(queue);
        return nullptr;
    }
    Py_DECREF(gcode_dict);
    Py_DECREF(empty_gcode_list);
    if (PyObject_SetAttrString(backend, "_slicing", Py_True) != 0)
    {
        Py_DECREF(build_plate_to_slice);
        Py_DECREF(application);
        Py_DECREF(scene);
        Py_DECREF(queue);
        return nullptr;
    }

    PyObject* slicing_started = PyObject_GetAttrString(backend, "slicingStarted");
    PyObject* started_result = slicing_started != nullptr ? PyObject_CallMethod(slicing_started, "emit", nullptr) : nullptr;
    Py_XDECREF(slicing_started);
    if (started_result == nullptr)
    {
        Py_DECREF(build_plate_to_slice);
        Py_DECREF(application);
        Py_DECREF(scene);
        Py_DECREF(queue);
        return nullptr;
    }
    Py_DECREF(started_result);

    int timer_enabled = 0;
    if (backend_determine_auto_slicing_internal(backend, &timer_enabled) != 0)
    {
        Py_DECREF(build_plate_to_slice);
        Py_DECREF(application);
        Py_DECREF(scene);
        Py_DECREF(queue);
        return nullptr;
    }

    PyObject* socket = PyObject_GetAttrString(backend, "_socket");
    PyObject* slice_message = socket != nullptr ? PyObject_CallMethod(socket, "createMessage", "s", "cura.proto.Slice") : nullptr;
    Py_XDECREF(socket);
    if (slice_message == nullptr)
    {
        Py_DECREF(build_plate_to_slice);
        Py_DECREF(application);
        Py_DECREF(scene);
        Py_DECREF(queue);
        return nullptr;
    }

    PyObject* start_slice_job_class = import_attr("plugins.CuraEngineBackend.StartSliceJob", "StartSliceJob");
    PyObject* start_slice_job = start_slice_job_class != nullptr ? PyObject_CallFunctionObjArgs(start_slice_job_class, slice_message, nullptr) : nullptr;
    Py_XDECREF(start_slice_job_class);
    Py_DECREF(slice_message);
    if (start_slice_job == nullptr)
    {
        Py_DECREF(build_plate_to_slice);
        Py_DECREF(application);
        Py_DECREF(scene);
        Py_DECREF(queue);
        return nullptr;
    }
    if (PyObject_SetAttrString(backend, "_start_slice_job", start_slice_job) != 0 ||
        PyObject_SetAttrString(backend, "_start_slice_job_build_plate", build_plate_to_slice) != 0)
    {
        Py_DECREF(start_slice_job);
        Py_DECREF(build_plate_to_slice);
        Py_DECREF(application);
        Py_DECREF(scene);
        Py_DECREF(queue);
        return nullptr;
    }
    PyObject* set_plate_result = PyObject_CallMethod(start_slice_job, "setBuildPlate", "O", build_plate_to_slice);
    PyObject* start_result = set_plate_result != nullptr ? PyObject_CallMethod(start_slice_job, "start", nullptr) : nullptr;
    PyObject* finished_signal = start_result != nullptr ? PyObject_GetAttrString(start_slice_job, "finished") : nullptr;
    PyObject* completion_handler = finished_signal != nullptr ? PyObject_GetAttrString(backend, "_onStartSliceCompleted") : nullptr;
    PyObject* connect_result = (finished_signal != nullptr && completion_handler != nullptr) ? PyObject_CallMethod(finished_signal, "connect", "O", completion_handler) : nullptr;
    Py_XDECREF(set_plate_result);
    Py_XDECREF(start_result);
    Py_XDECREF(finished_signal);
    Py_XDECREF(completion_handler);
    Py_DECREF(start_slice_job);
    Py_DECREF(build_plate_to_slice);
    Py_DECREF(application);
    Py_DECREF(scene);
    Py_DECREF(queue);
    if (connect_result == nullptr)
    {
        return nullptr;
    }
    Py_DECREF(connect_result);
    Py_RETURN_NONE;
}

PyObject* handle_backend_print_time_material_estimates(PyObject*, PyObject* args)
{
    PyObject* backend = nullptr;
    PyObject* message = nullptr;
    if (!PyArg_ParseTuple(args, "OO:handle_backend_print_time_material_estimates", &backend, &message))
    {
        return nullptr;
    }

    PyObject* material_amounts = PyList_New(0);
    PyObject* unused_extruders = PyList_New(0);
    PyObject* global_stack = PyObject_GetAttrString(backend, "_global_container_stack");
    PyObject* extruder_list = global_stack != nullptr ? PyObject_GetAttrString(global_stack, "extruderList") : nullptr;
    PyObject* extruder_sequence = extruder_list != nullptr ? PySequence_Fast(extruder_list, "extruderList must be a sequence") : nullptr;
    Py_XDECREF(extruder_list);
    if (material_amounts == nullptr || unused_extruders == nullptr || global_stack == nullptr || extruder_sequence == nullptr)
    {
        Py_XDECREF(material_amounts);
        Py_XDECREF(unused_extruders);
        Py_XDECREF(global_stack);
        Py_XDECREF(extruder_sequence);
        return nullptr;
    }

    PyObject* repeated_count = PyObject_CallMethod(message, "repeatedMessageCount", "s", "materialEstimates");
    const Py_ssize_t count = repeated_count != nullptr ? PyLong_AsSsize_t(repeated_count) : -1;
    Py_XDECREF(repeated_count);
    if (count < 0)
    {
        Py_DECREF(material_amounts);
        Py_DECREF(unused_extruders);
        Py_DECREF(global_stack);
        Py_DECREF(extruder_sequence);
        return nullptr;
    }

    for (Py_ssize_t index = 0; index < count; ++index)
    {
        PyObject* estimate = PyObject_CallMethod(message, "getRepeatedMessage", "sn", "materialEstimates", index);
        PyObject* material_amount = estimate != nullptr ? PyObject_GetAttrString(estimate, "material_amount") : nullptr;
        const double material_use = material_amount != nullptr ? PyFloat_AsDouble(material_amount) : 0.0;
        const bool missing_material = material_amount != nullptr && std::isnan(material_use);
        Py_XDECREF(material_amount);
        Py_XDECREF(estimate);
        if (estimate == nullptr || PyErr_Occurred())
        {
            Py_DECREF(material_amounts);
            Py_DECREF(unused_extruders);
            Py_DECREF(global_stack);
            Py_DECREF(extruder_sequence);
            return nullptr;
        }

        PyObject* amount_value = PyFloat_FromDouble(missing_material ? 0.0 : material_use);
        if (amount_value == nullptr || PyList_Append(material_amounts, amount_value) != 0)
        {
            Py_XDECREF(amount_value);
            Py_DECREF(material_amounts);
            Py_DECREF(unused_extruders);
            Py_DECREF(global_stack);
            Py_DECREF(extruder_sequence);
            return nullptr;
        }
        Py_DECREF(amount_value);

        if (missing_material)
        {
            if (index < 0 || index >= PySequence_Fast_GET_SIZE(extruder_sequence))
            {
                Py_DECREF(material_amounts);
                Py_DECREF(unused_extruders);
                Py_DECREF(global_stack);
                Py_DECREF(extruder_sequence);
                return nullptr;
            }
            PyObject* extruder = PySequence_Fast_GET_ITEM(extruder_sequence, index);
            PyObject* is_enabled = PyObject_GetAttrString(extruder, "isEnabled");
            const int enabled = is_enabled != nullptr ? PyObject_IsTrue(is_enabled) : -1;
            Py_XDECREF(is_enabled);
            if (enabled < 0)
            {
                Py_DECREF(material_amounts);
                Py_DECREF(unused_extruders);
                Py_DECREF(global_stack);
                Py_DECREF(extruder_sequence);
                return nullptr;
            }
            if (enabled)
            {
                PyObject* index_value = PyLong_FromSsize_t(index);
                if (index_value == nullptr || PyList_Append(unused_extruders, index_value) != 0)
                {
                    Py_XDECREF(index_value);
                    Py_DECREF(material_amounts);
                    Py_DECREF(unused_extruders);
                    Py_DECREF(global_stack);
                    Py_DECREF(extruder_sequence);
                    return nullptr;
                }
                Py_DECREF(index_value);
            }
        }
    }

    if (PyObject_SetAttrString(backend, "_unused_extruders", unused_extruders) != 0)
    {
        Py_DECREF(material_amounts);
        Py_DECREF(unused_extruders);
        Py_DECREF(global_stack);
        Py_DECREF(extruder_sequence);
        return nullptr;
    }

    const int has_unused_extruders = PyObject_IsTrue(unused_extruders);
    if (has_unused_extruders < 0)
    {
        Py_DECREF(material_amounts);
        Py_DECREF(unused_extruders);
        Py_DECREF(global_stack);
        Py_DECREF(extruder_sequence);
        return nullptr;
    }
    if (has_unused_extruders)
    {
        std::ostringstream html_list;
        const Py_ssize_t unused_count = PySequence_Fast_GET_SIZE(unused_extruders);
        for (Py_ssize_t index = 0; index < unused_count; ++index)
        {
            const long extruder_index = PyLong_AsLong(PyList_GET_ITEM(unused_extruders, index));
            if (PyErr_Occurred() || extruder_index < 0 || extruder_index >= PySequence_Fast_GET_SIZE(extruder_sequence))
            {
                Py_DECREF(material_amounts);
                Py_DECREF(unused_extruders);
                Py_DECREF(global_stack);
                Py_DECREF(extruder_sequence);
                return nullptr;
            }
            PyObject* extruder = PySequence_Fast_GET_ITEM(extruder_sequence, extruder_index);
            PyObject* definition = PyObject_GetAttrString(extruder, "definition");
            PyObject* name = definition != nullptr ? PyObject_CallMethod(definition, "getName", nullptr) : nullptr;
            Py_XDECREF(definition);
            if (name == nullptr)
            {
                Py_DECREF(material_amounts);
                Py_DECREF(unused_extruders);
                Py_DECREF(global_stack);
                Py_DECREF(extruder_sequence);
                return nullptr;
            }
            html_list << "<li>" << as_string(name) << "</li>";
            Py_DECREF(name);
        }

        const std::string template_text =
            "<html>At least one extruder remains unused in this print:<ul><b>" + html_list.str() +
            "</b></ul><br/>This can sometimes become a problem, for example when the bed temperature is adjusted for the material present in the unused extruder. "
            "It might be desirable to disable these unused extruders.</html>";
        PyObject* text = create_catalog_text("@message", template_text.c_str());
        PyObject* title = create_catalog_text("@message:title", "Unused Extruder(s)");
        PyObject* warning_message = (text != nullptr && title != nullptr) ? create_warning_message(text, title) : nullptr;
        Py_XDECREF(text);
        Py_XDECREF(title);
        if (warning_message == nullptr)
        {
            Py_DECREF(material_amounts);
            Py_DECREF(unused_extruders);
            Py_DECREF(global_stack);
            Py_DECREF(extruder_sequence);
            return nullptr;
        }
        PyObject* action_name = create_catalog_text("@button", "Disable unused extruder(s)");
        PyObject* action_description = create_catalog_text("@label", "Automatically disable the unused extruder(s)");
        PyObject* action_callback = PyObject_GetAttrString(backend, "_onMessageActionTriggered");
        PyObject* show_result =
            (action_name != nullptr && action_description != nullptr && action_callback != nullptr &&
             add_message_action(warning_message, "disable_extruders", action_name, "", action_description) == 0 &&
             connect_message_action(warning_message, action_callback) == 0)
                ? PyObject_CallMethod(warning_message, "show", nullptr)
                : nullptr;
        Py_XDECREF(action_name);
        Py_XDECREF(action_description);
        Py_XDECREF(action_callback);
        Py_DECREF(warning_message);
        if (show_result == nullptr)
        {
            Py_DECREF(material_amounts);
            Py_DECREF(unused_extruders);
            Py_DECREF(global_stack);
            Py_DECREF(extruder_sequence);
            return nullptr;
        }
        Py_DECREF(show_result);
    }

    PyObject* times = PyDict_New();
    const std::pair<const char*, const char*> time_fields[] = {
        {"inset_0", "time_inset_0"},
        {"inset_x", "time_inset_x"},
        {"skin", "time_skin"},
        {"infill", "time_infill"},
        {"support_infill", "time_support_infill"},
        {"support_interface", "time_support_interface"},
        {"support", "time_support"},
        {"skirt", "time_skirt"},
        {"prime_tower", "time_prime_tower"},
        {"travel", "time_travel"},
        {"retract", "time_retract"},
        {"none", "time_none"},
    };
    if (times == nullptr)
    {
        Py_DECREF(material_amounts);
        Py_DECREF(unused_extruders);
        Py_DECREF(global_stack);
        Py_DECREF(extruder_sequence);
        return nullptr;
    }
    for (const auto& field : time_fields)
    {
        PyObject* value = PyObject_GetAttrString(message, field.second);
        if (value == nullptr || PyDict_SetItemString(times, field.first, value) != 0)
        {
            Py_XDECREF(value);
            Py_DECREF(times);
            Py_DECREF(material_amounts);
            Py_DECREF(unused_extruders);
            Py_DECREF(global_stack);
            Py_DECREF(extruder_sequence);
            return nullptr;
        }
        Py_DECREF(value);
    }

    PyObject* print_duration_message = PyObject_GetAttrString(backend, "printDurationMessage");
    PyObject* start_slice_job_build_plate = PyObject_GetAttrString(backend, "_start_slice_job_build_plate");
    PyObject* emit_result =
        (print_duration_message != nullptr && start_slice_job_build_plate != nullptr)
            ? PyObject_CallMethod(print_duration_message, "emit", "OOO", start_slice_job_build_plate, times, material_amounts)
            : nullptr;
    Py_XDECREF(print_duration_message);
    Py_XDECREF(start_slice_job_build_plate);
    Py_DECREF(times);
    Py_DECREF(material_amounts);
    Py_DECREF(unused_extruders);
    Py_DECREF(global_stack);
    Py_DECREF(extruder_sequence);
    if (emit_result == nullptr)
    {
        return nullptr;
    }
    Py_DECREF(emit_result);
    Py_RETURN_NONE;
}

PyObject* start_backend_process_sliced_layers_job(PyObject*, PyObject* args)
{
    PyObject* backend = nullptr;
    PyObject* build_plate_number = nullptr;
    if (!PyArg_ParseTuple(args, "OO:start_backend_process_sliced_layers_job", &backend, &build_plate_number))
    {
        return nullptr;
    }
    if (start_process_sliced_layers_job_internal(backend, build_plate_number) != 0)
    {
        return nullptr;
    }
    Py_RETURN_NONE;
}

PyObject* build_preview_layer_mesh_or_jumps_internal(PyObject* layer, bool make_mesh)
{
    PyObject* polygons_object = PyObject_GetAttrString(layer, "polygons");
    PyObject* polygon_sequence = polygons_object != nullptr ? PySequence_Fast(polygons_object, "layer polygons must be a sequence") : nullptr;
    Py_XDECREF(polygons_object);
    if (polygon_sequence == nullptr)
    {
        return nullptr;
    }

    const Py_ssize_t polygon_count = PySequence_Fast_GET_SIZE(polygon_sequence);
    npy_intp line_count = 0;
    for (Py_ssize_t polygon_index = 0; polygon_index < polygon_count; ++polygon_index)
    {
        PyObject* polygon = PySequence_Fast_GET_ITEM(polygon_sequence, polygon_index);
        PyObject* count_object = PyObject_GetAttrString(polygon, make_mesh ? "meshLineCount" : "jumpCount");
        const long count = count_object != nullptr ? PyLong_AsLong(count_object) : 0;
        Py_XDECREF(count_object);
        if (PyErr_Occurred())
        {
            Py_DECREF(polygon_sequence);
            return nullptr;
        }
        line_count += count;
    }

    npy_intp vertex_dims[2] = { line_count * 4, 3 };
    npy_intp color_dims[2] = { line_count * 4, 4 };
    npy_intp index_dims[2] = { line_count * 2, 3 };
    PyObject* vertices = PyArray_SimpleNew(2, vertex_dims, NPY_FLOAT32);
    PyObject* colors = PyArray_SimpleNew(2, color_dims, NPY_FLOAT32);
    PyObject* indices = PyArray_SimpleNew(2, index_dims, NPY_INT32);
    if (vertices == nullptr || colors == nullptr || indices == nullptr)
    {
        Py_XDECREF(vertices);
        Py_XDECREF(colors);
        Py_XDECREF(indices);
        Py_DECREF(polygon_sequence);
        return nullptr;
    }

    auto* vertices_data = reinterpret_cast<float*>(PyArray_DATA(reinterpret_cast<PyArrayObject*>(vertices)));
    auto* colors_data = reinterpret_cast<float*>(PyArray_DATA(reinterpret_cast<PyArrayObject*>(colors)));
    auto* indices_data = reinterpret_cast<int32_t*>(PyArray_DATA(reinterpret_cast<PyArrayObject*>(indices)));

    npy_intp current_line = 0;
    for (Py_ssize_t polygon_index = 0; polygon_index < polygon_count; ++polygon_index)
    {
        PyObject* polygon = PySequence_Fast_GET_ITEM(polygon_sequence, polygon_index);
        PyObject* data_object = PyObject_GetAttrString(polygon, "data");
        PyObject* types_object = PyObject_GetAttrString(polygon, "types");
        PyObject* widths_object = PyObject_GetAttrString(polygon, "lineWidths");
        PyObject* jump_mask_object = PyObject_GetAttrString(polygon, "jumpMask");
        PyObject* color_map_object = PyObject_GetAttrString(polygon, "_color_map");
        PyObject* infill_skin_map_object = PyObject_GetAttrString(polygon, "_is_infill_or_skin_type_map");
        PyObject* data_array = data_object != nullptr ? PyArray_FROM_OTF(data_object, NPY_FLOAT32, NPY_ARRAY_IN_ARRAY) : nullptr;
        PyObject* types_array = types_object != nullptr ? PyArray_FROM_OTF(types_object, NPY_INT32, NPY_ARRAY_IN_ARRAY) : nullptr;
        PyObject* widths_array = widths_object != nullptr ? PyArray_FROM_OTF(widths_object, NPY_FLOAT32, NPY_ARRAY_IN_ARRAY) : nullptr;
        PyObject* jump_mask_array = jump_mask_object != nullptr ? PyArray_FROM_OTF(jump_mask_object, NPY_BOOL, NPY_ARRAY_IN_ARRAY) : nullptr;
        PyObject* color_map_array = color_map_object != nullptr ? PyArray_FROM_OTF(color_map_object, NPY_FLOAT32, NPY_ARRAY_IN_ARRAY) : nullptr;
        PyObject* infill_skin_map_array = infill_skin_map_object != nullptr ? PyArray_FROM_OTF(infill_skin_map_object, NPY_BOOL, NPY_ARRAY_IN_ARRAY) : nullptr;
        Py_XDECREF(data_object);
        Py_XDECREF(types_object);
        Py_XDECREF(widths_object);
        Py_XDECREF(jump_mask_object);
        Py_XDECREF(color_map_object);
        Py_XDECREF(infill_skin_map_object);
        if (data_array == nullptr || types_array == nullptr || widths_array == nullptr ||
            jump_mask_array == nullptr || color_map_array == nullptr || infill_skin_map_array == nullptr)
        {
            Py_XDECREF(data_array);
            Py_XDECREF(types_array);
            Py_XDECREF(widths_array);
            Py_XDECREF(jump_mask_array);
            Py_XDECREF(color_map_array);
            Py_XDECREF(infill_skin_map_array);
            Py_DECREF(vertices);
            Py_DECREF(colors);
            Py_DECREF(indices);
            Py_DECREF(polygon_sequence);
            return nullptr;
        }

        const auto* point_data = reinterpret_cast<const float*>(PyArray_DATA(reinterpret_cast<PyArrayObject*>(data_array)));
        const auto* type_data = reinterpret_cast<const int32_t*>(PyArray_DATA(reinterpret_cast<PyArrayObject*>(types_array)));
        const auto* width_data = reinterpret_cast<const float*>(PyArray_DATA(reinterpret_cast<PyArrayObject*>(widths_array)));
        const auto* jump_mask_data = reinterpret_cast<const npy_bool*>(PyArray_DATA(reinterpret_cast<PyArrayObject*>(jump_mask_array)));
        const auto* color_map_data = reinterpret_cast<const float*>(PyArray_DATA(reinterpret_cast<PyArrayObject*>(color_map_array)));
        const auto* infill_skin_map_data = reinterpret_cast<const npy_bool*>(PyArray_DATA(reinterpret_cast<PyArrayObject*>(infill_skin_map_array)));
        const npy_intp type_count = PyArray_SIZE(reinterpret_cast<PyArrayObject*>(types_array));

        for (npy_intp type_index = 0; type_index < type_count; ++type_index)
        {
            const bool is_jump = jump_mask_data[type_index] != 0;
            if ((make_mesh && is_jump) || (!make_mesh && !is_jump))
            {
                continue;
            }

            const int line_type = type_data[type_index];
            const float line_width = width_data[type_index];
            const float* start_point = point_data + type_index * 3;
            const float* end_point = point_data + (type_index + 1) * 3;
            const float dx = end_point[0] - start_point[0];
            const float dz = end_point[2] - start_point[2];
            const float length = std::sqrt(dx * dx + dz * dz);
            const float nx = length > 0.0f ? (-dz / length) * (line_width / 2.0f) : 0.0f;
            const float nz = length > 0.0f ? (dx / length) * (line_width / 2.0f) : 0.0f;
            float start_y = start_point[1];
            float end_y = end_point[1];
            if (make_mesh)
            {
                if (line_type >= 0 && static_cast<npy_intp>(line_type) < PyArray_SIZE(reinterpret_cast<PyArrayObject*>(infill_skin_map_array)) &&
                    infill_skin_map_data[line_type] != 0)
                {
                    start_y -= 0.01f;
                    end_y -= 0.01f;
                }
            }
            else
            {
                start_y += 0.01f;
                end_y += 0.01f;
            }

            const npy_intp vertex_offset = current_line * 4;
            vertices_data[(vertex_offset + 0) * 3] = start_point[0] - nx;
            vertices_data[(vertex_offset + 0) * 3 + 1] = start_y;
            vertices_data[(vertex_offset + 0) * 3 + 2] = start_point[2] - nz;
            vertices_data[(vertex_offset + 1) * 3] = end_point[0] - nx;
            vertices_data[(vertex_offset + 1) * 3 + 1] = end_y;
            vertices_data[(vertex_offset + 1) * 3 + 2] = end_point[2] - nz;
            vertices_data[(vertex_offset + 2) * 3] = start_point[0] + nx;
            vertices_data[(vertex_offset + 2) * 3 + 1] = start_y;
            vertices_data[(vertex_offset + 2) * 3 + 2] = start_point[2] + nz;
            vertices_data[(vertex_offset + 3) * 3] = end_point[0] + nx;
            vertices_data[(vertex_offset + 3) * 3 + 1] = end_y;
            vertices_data[(vertex_offset + 3) * 3 + 2] = end_point[2] + nz;

            const float* color = color_map_data + line_type * 4;
            for (int vertex_index = 0; vertex_index < 4; ++vertex_index)
            {
                std::memcpy(colors_data + (vertex_offset + vertex_index) * 4, color, sizeof(float) * 4);
            }

            const npy_intp index_offset = current_line * 2;
            indices_data[(index_offset + 0) * 3] = static_cast<int32_t>(vertex_offset + 0);
            indices_data[(index_offset + 0) * 3 + 1] = static_cast<int32_t>(vertex_offset + 3);
            indices_data[(index_offset + 0) * 3 + 2] = static_cast<int32_t>(vertex_offset + 2);
            indices_data[(index_offset + 1) * 3] = static_cast<int32_t>(vertex_offset + 0);
            indices_data[(index_offset + 1) * 3 + 1] = static_cast<int32_t>(vertex_offset + 1);
            indices_data[(index_offset + 1) * 3 + 2] = static_cast<int32_t>(vertex_offset + 3);
            ++current_line;
        }

        Py_DECREF(data_array);
        Py_DECREF(types_array);
        Py_DECREF(widths_array);
        Py_DECREF(jump_mask_array);
        Py_DECREF(color_map_array);
        Py_DECREF(infill_skin_map_array);
    }

    Py_DECREF(polygon_sequence);
    PyObject* mesh = build_mesh_data_object(vertices, colors, indices);
    Py_DECREF(vertices);
    Py_DECREF(colors);
    Py_DECREF(indices);
    return mesh;
}

PyObject* layer_polygon_build_cache(PyObject*, PyObject* args)
{
    PyObject* polygon = nullptr;
    if (!PyArg_ParseTuple(args, "O:layer_polygon_build_cache", &polygon))
    {
        return nullptr;
    }
    if (layer_polygon_build_cache_internal(polygon) != 0)
    {
        return nullptr;
    }
    Py_RETURN_NONE;
}

PyObject* layer_polygon_line_lengths(PyObject*, PyObject* args)
{
    PyObject* polygon = nullptr;
    if (!PyArg_ParseTuple(args, "O:layer_polygon_line_lengths", &polygon))
    {
        return nullptr;
    }
    return layer_polygon_line_lengths_internal(polygon);
}

PyObject* layer_polygon_get_normals(PyObject*, PyObject* args)
{
    PyObject* polygon = nullptr;
    if (!PyArg_ParseTuple(args, "O:layer_polygon_get_normals", &polygon))
    {
        return nullptr;
    }
    return layer_polygon_normals_internal(polygon);
}

PyObject* layer_line_mesh_vertex_count(PyObject*, PyObject* args)
{
    PyObject* layer = nullptr;
    if (!PyArg_ParseTuple(args, "O:layer_line_mesh_vertex_count", &layer))
    {
        return nullptr;
    }

    PyObject* polygons_object = PyObject_GetAttrString(layer, "polygons");
    PyObject* polygon_sequence = polygons_object != nullptr ? PySequence_Fast(polygons_object, "layer polygons must be a sequence") : nullptr;
    Py_XDECREF(polygons_object);
    if (polygon_sequence == nullptr)
    {
        return nullptr;
    }

    long total = 0;
    const Py_ssize_t polygon_count = PySequence_Fast_GET_SIZE(polygon_sequence);
    for (Py_ssize_t polygon_index = 0; polygon_index < polygon_count; ++polygon_index)
    {
        PyObject* polygon = PySequence_Fast_GET_ITEM(polygon_sequence, polygon_index);
        PyObject* begin_object = PyObject_GetAttrString(polygon, "_vertex_begin");
        PyObject* end_object = PyObject_GetAttrString(polygon, "_vertex_end");
        if (begin_object != nullptr && end_object != nullptr && PyLong_Check(begin_object) != 0 && PyLong_Check(end_object) != 0)
        {
            const long begin = PyLong_AsLong(begin_object);
            const long end = PyLong_AsLong(end_object);
            Py_DECREF(begin_object);
            Py_DECREF(end_object);
            if (PyErr_Occurred())
            {
                Py_DECREF(polygon_sequence);
                return nullptr;
            }
            total += end - begin;
            continue;
        }
        PyErr_Clear();
        Py_XDECREF(begin_object);
        Py_XDECREF(end_object);

        PyObject* count_object = PyObject_CallMethod(polygon, "lineMeshVertexCount", nullptr);
        const long count = count_object != nullptr ? PyLong_AsLong(count_object) : 0;
        Py_XDECREF(count_object);
        if (PyErr_Occurred())
        {
            Py_DECREF(polygon_sequence);
            return nullptr;
        }
        total += count;
    }

    Py_DECREF(polygon_sequence);
    return PyLong_FromLong(total);
}

PyObject* layer_line_mesh_element_count(PyObject*, PyObject* args)
{
    PyObject* layer = nullptr;
    if (!PyArg_ParseTuple(args, "O:layer_line_mesh_element_count", &layer))
    {
        return nullptr;
    }

    PyObject* polygons_object = PyObject_GetAttrString(layer, "polygons");
    PyObject* polygon_sequence = polygons_object != nullptr ? PySequence_Fast(polygons_object, "layer polygons must be a sequence") : nullptr;
    Py_XDECREF(polygons_object);
    if (polygon_sequence == nullptr)
    {
        return nullptr;
    }

    long total = 0;
    const Py_ssize_t polygon_count = PySequence_Fast_GET_SIZE(polygon_sequence);
    for (Py_ssize_t polygon_index = 0; polygon_index < polygon_count; ++polygon_index)
    {
        PyObject* polygon = PySequence_Fast_GET_ITEM(polygon_sequence, polygon_index);
        PyObject* begin_object = PyObject_GetAttrString(polygon, "_index_begin");
        PyObject* end_object = PyObject_GetAttrString(polygon, "_index_end");
        if (begin_object != nullptr && end_object != nullptr && PyLong_Check(begin_object) != 0 && PyLong_Check(end_object) != 0)
        {
            const long begin = PyLong_AsLong(begin_object);
            const long end = PyLong_AsLong(end_object);
            Py_DECREF(begin_object);
            Py_DECREF(end_object);
            if (PyErr_Occurred())
            {
                Py_DECREF(polygon_sequence);
                return nullptr;
            }
            total += end - begin;
            continue;
        }
        PyErr_Clear();
        Py_XDECREF(begin_object);
        Py_XDECREF(end_object);

        PyObject* count_object = PyObject_CallMethod(polygon, "lineMeshElementCount", nullptr);
        const long count = count_object != nullptr ? PyLong_AsLong(count_object) : 0;
        Py_XDECREF(count_object);
        if (PyErr_Occurred())
        {
            Py_DECREF(polygon_sequence);
            return nullptr;
        }
        total += count;
    }

    Py_DECREF(polygon_sequence);
    return PyLong_FromLong(total);
}

PyObject* build_preview_layer_mesh_or_jumps(PyObject*, PyObject* args)
{
    PyObject* layer = nullptr;
    int make_mesh = 0;
    if (!PyArg_ParseTuple(args, "Op:build_preview_layer_mesh_or_jumps", &layer, &make_mesh))
    {
        return nullptr;
    }
    return build_preview_layer_mesh_or_jumps_internal(layer, make_mesh != 0);
}

PyObject* build_layer_data(PyObject*, PyObject* args)
{
    PyObject* builder = nullptr;
    PyObject* material_color_map = nullptr;
    double line_type_brightness = 1.0;
    if (!PyArg_ParseTuple(args, "OO|d:build_layer_data", &builder, &material_color_map, &line_type_brightness))
    {
        return nullptr;
    }
    return build_layer_data_internal(builder, material_color_map, line_type_brightness);
}

PyObject* backend_on_active_view_changed(PyObject*, PyObject* args)
{
    PyObject* backend = nullptr;
    if (!PyArg_ParseTuple(args, "O:backend_on_active_view_changed", &backend))
    {
        return nullptr;
    }

    PyObject* application_type = import_attr("cura.CuraApplication", "CuraApplication");
    PyObject* application = application_type != nullptr ? PyObject_CallMethod(application_type, "getInstance", nullptr) : nullptr;
    Py_XDECREF(application_type);
    if (application == nullptr)
    {
        return nullptr;
    }
    PyObject* controller = PyObject_CallMethod(application, "getController", nullptr);
    PyObject* view = controller != nullptr ? PyObject_CallMethod(controller, "getActiveView", nullptr) : nullptr;
    Py_XDECREF(controller);
    if (view == nullptr)
    {
        Py_DECREF(application);
        return nullptr;
    }
    const int has_view = PyObject_IsTrue(view);
    if (has_view < 0)
    {
        Py_DECREF(view);
        Py_DECREF(application);
        return nullptr;
    }
    if (!has_view)
    {
        Py_DECREF(view);
        Py_DECREF(application);
        Py_RETURN_NONE;
    }

    PyObject* plugin_id = PyObject_CallMethod(view, "getPluginId", nullptr);
    PyObject* simulation_view = PyUnicode_FromString("SimulationView");
    const int is_simulation_view = (plugin_id != nullptr && simulation_view != nullptr) ? PyObject_RichCompareBool(plugin_id, simulation_view, Py_EQ) : -1;
    Py_XDECREF(plugin_id);
    Py_XDECREF(simulation_view);
    if (is_simulation_view < 0)
    {
        Py_DECREF(view);
        Py_DECREF(application);
        return nullptr;
    }
    if (is_simulation_view)
    {
        if (PyObject_SetAttrString(backend, "_layer_view_active", Py_True) != 0)
        {
            Py_DECREF(view);
            Py_DECREF(application);
            return nullptr;
        }

        PyObject* multi_build_plate_model = PyObject_CallMethod(application, "getMultiBuildPlateModel", nullptr);
        PyObject* active_build_plate = multi_build_plate_model != nullptr ? PyObject_GetAttrString(multi_build_plate_model, "activeBuildPlate") : nullptr;
        Py_XDECREF(multi_build_plate_model);
        PyObject* stored_optimized_layer_data = PyObject_GetAttrString(backend, "_stored_optimized_layer_data");
        PyObject* slicing = PyObject_GetAttrString(backend, "_slicing");
        PyObject* process_layers_job = PyObject_GetAttrString(backend, "_process_layers_job");
        PyObject* queue = PyObject_GetAttrString(backend, "_build_plates_to_be_sliced");
        const int has_active_build_plate_data =
            (stored_optimized_layer_data != nullptr && active_build_plate != nullptr) ? PyMapping_HasKey(stored_optimized_layer_data, active_build_plate) : -1;
        const int is_slicing = slicing != nullptr ? PyObject_IsTrue(slicing) : -1;
        const bool has_process_layers_job = process_layers_job != nullptr && process_layers_job != Py_None;
        const int queued = (queue != nullptr && active_build_plate != nullptr) ? PySequence_Contains(queue, active_build_plate) : -1;
        Py_XDECREF(stored_optimized_layer_data);
        Py_XDECREF(slicing);
        Py_XDECREF(process_layers_job);
        Py_XDECREF(queue);
        if (has_active_build_plate_data < 0 || is_slicing < 0 || queued < 0)
        {
            Py_XDECREF(active_build_plate);
            Py_DECREF(view);
            Py_DECREF(application);
            return nullptr;
        }
        if (has_active_build_plate_data && !is_slicing && !has_process_layers_job && !queued)
        {
            if (start_process_sliced_layers_job_internal(backend, active_build_plate) != 0)
            {
                Py_DECREF(active_build_plate);
                Py_DECREF(view);
                Py_DECREF(application);
                return nullptr;
            }
        }
        Py_XDECREF(active_build_plate);
    }
    else if (PyObject_SetAttrString(backend, "_layer_view_active", Py_False) != 0)
    {
        Py_DECREF(view);
        Py_DECREF(application);
        return nullptr;
    }

    Py_DECREF(view);
    Py_DECREF(application);
    Py_RETURN_NONE;
}

PyObject* backend_on_process_layers_finished(PyObject*, PyObject* args)
{
    PyObject* backend = nullptr;
    PyObject* job = nullptr;
    if (!PyArg_ParseTuple(args, "OO:backend_on_process_layers_finished", &backend, &job))
    {
        return nullptr;
    }

    PyObject* build_plate = PyObject_CallMethod(job, "getBuildPlate", nullptr);
    PyObject* stored_optimized_layer_data = PyObject_GetAttrString(backend, "_stored_optimized_layer_data");
    if (build_plate == nullptr || stored_optimized_layer_data == nullptr)
    {
        Py_XDECREF(build_plate);
        Py_XDECREF(stored_optimized_layer_data);
        return nullptr;
    }

    const int contains = PyMapping_HasKey(stored_optimized_layer_data, build_plate);
    if (contains < 0)
    {
        Py_DECREF(build_plate);
        Py_DECREF(stored_optimized_layer_data);
        return nullptr;
    }
    if (contains)
    {
        if (PyObject_DelItem(stored_optimized_layer_data, build_plate) != 0)
        {
            Py_DECREF(build_plate);
            Py_DECREF(stored_optimized_layer_data);
            return nullptr;
        }
    }
    else if (call_logger_log("w", "The optimized layer data was already deleted for buildplate %s", build_plate) != 0)
    {
        Py_DECREF(build_plate);
        Py_DECREF(stored_optimized_layer_data);
        return nullptr;
    }
    Py_DECREF(build_plate);
    Py_DECREF(stored_optimized_layer_data);

    if (PyObject_SetAttrString(backend, "_process_layers_job", Py_None) != 0 ||
        call_logger_log("d", "See if there is more to slice(2)...") != 0)
    {
        return nullptr;
    }
    PyObject* invoke_result = PyObject_CallMethod(backend, "_invokeSlice", nullptr);
    if (invoke_result == nullptr)
    {
        return nullptr;
    }
    Py_DECREF(invoke_result);
    Py_RETURN_NONE;
}

int backend_socket_is_opening(PyObject* socket)
{
    PyObject* socket_state = import_attr("pyArcus", "SocketState");
    PyObject* opening_state = socket_state != nullptr ? PyObject_GetAttrString(socket_state, "Opening") : nullptr;
    PyObject* current_state = PyObject_CallMethod(socket, "getState", nullptr);
    int matches = -1;
    if (opening_state != nullptr && current_state != nullptr)
    {
        matches = PyObject_RichCompareBool(current_state, opening_state, Py_EQ);
    }
    Py_XDECREF(socket_state);
    Py_XDECREF(opening_state);
    Py_XDECREF(current_state);
    return matches;
}

int backend_cleanup_existing_socket(PyObject* backend, PyObject* socket)
{
    PyObject* on_state_changed = PyObject_GetAttrString(backend, "_onSocketStateChanged");
    PyObject* on_message_received = PyObject_GetAttrString(backend, "_onMessageReceived");
    PyObject* on_socket_error = PyObject_GetAttrString(backend, "_onSocketError");
    PyObject* state_changed = socket != nullptr ? PyObject_GetAttrString(socket, "stateChanged") : nullptr;
    PyObject* message_received = socket != nullptr ? PyObject_GetAttrString(socket, "messageReceived") : nullptr;
    PyObject* error_signal = socket != nullptr ? PyObject_GetAttrString(socket, "error") : nullptr;
    if (on_state_changed == nullptr || on_message_received == nullptr || on_socket_error == nullptr ||
        state_changed == nullptr || message_received == nullptr || error_signal == nullptr)
    {
        Py_XDECREF(on_state_changed);
        Py_XDECREF(on_message_received);
        Py_XDECREF(on_socket_error);
        Py_XDECREF(state_changed);
        Py_XDECREF(message_received);
        Py_XDECREF(error_signal);
        return -1;
    }

    PyObject* disconnect_state_result = PyObject_CallMethod(state_changed, "disconnect", "O", on_state_changed);
    PyObject* disconnect_message_result = PyObject_CallMethod(message_received, "disconnect", "O", on_message_received);
    PyObject* disconnect_error_result = PyObject_CallMethod(error_signal, "disconnect", "O", on_socket_error);
    Py_DECREF(on_state_changed);
    Py_DECREF(on_message_received);
    Py_DECREF(on_socket_error);
    Py_DECREF(state_changed);
    Py_DECREF(message_received);
    Py_DECREF(error_signal);
    if (disconnect_state_result == nullptr || disconnect_message_result == nullptr || disconnect_error_result == nullptr)
    {
        Py_XDECREF(disconnect_state_result);
        Py_XDECREF(disconnect_message_result);
        Py_XDECREF(disconnect_error_result);
        return -1;
    }
    Py_DECREF(disconnect_state_result);
    Py_DECREF(disconnect_message_result);
    Py_DECREF(disconnect_error_result);

    while (true)
    {
        const int opening = backend_socket_is_opening(socket);
        if (opening < 0)
        {
            return -1;
        }
        if (opening == 0)
        {
            break;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(100));
    }

    PyObject* close_result = PyObject_CallMethod(socket, "close", nullptr);
    if (close_result == nullptr)
    {
        return -1;
    }
    Py_DECREF(close_result);
    return 0;
}

PyObject* resolve_backend_protocol_file(PyObject* backend, PyObject* protocol_file_object)
{
    if (protocol_file_object != nullptr && protocol_file_object != Py_None)
    {
        Py_INCREF(protocol_file_object);
        return protocol_file_object;
    }

    PyObject* plugin_id = PyObject_CallMethod(backend, "getPluginId", nullptr);
    const int has_plugin_id = plugin_id != nullptr ? PyObject_IsTrue(plugin_id) : -1;
    if (plugin_id == nullptr || has_plugin_id <= 0)
    {
        Py_XDECREF(plugin_id);
        if (has_plugin_id < 0)
        {
            return nullptr;
        }
        if (call_logger_log("e", "Can't create socket before CuraEngineBackend plug-in is registered.") != 0)
        {
            return nullptr;
        }
        Py_RETURN_NONE;
    }

    PyObject* plugin_registry_class = import_attr("UM.PluginRegistry", "PluginRegistry");
    PyObject* plugin_registry = plugin_registry_class != nullptr ? PyObject_CallMethod(plugin_registry_class, "getInstance", nullptr) : nullptr;
    PyObject* plugin_path = plugin_registry != nullptr ? PyObject_CallMethod(plugin_registry, "getPluginPath", "O", plugin_id) : nullptr;
    Py_XDECREF(plugin_registry_class);
    Py_XDECREF(plugin_registry);
    if (plugin_path == nullptr)
    {
        Py_DECREF(plugin_id);
        return nullptr;
    }
    const int has_plugin_path = PyObject_IsTrue(plugin_path);
    if (has_plugin_path <= 0)
    {
        Py_DECREF(plugin_id);
        Py_DECREF(plugin_path);
        if (has_plugin_path < 0)
        {
            return nullptr;
        }
        if (call_logger_log("e", "Could not get plugin path for plugin %s", plugin_id) != 0)
        {
            return nullptr;
        }
        Py_RETURN_NONE;
    }

    PyObject* os_path = import_attr("os", "path");
    PyObject* joined_path = os_path != nullptr ? PyObject_CallMethod(os_path, "join", "Os", plugin_path, "Cura.proto") : nullptr;
    PyObject* absolute_path = joined_path != nullptr ? PyObject_CallMethod(os_path, "abspath", "O", joined_path) : nullptr;
    Py_XDECREF(os_path);
    Py_DECREF(plugin_id);
    Py_DECREF(plugin_path);
    Py_XDECREF(joined_path);
    return absolute_path;
}

PyObject* backend_create_socket(PyObject*, PyObject* args)
{
    PyObject* backend = nullptr;
    PyObject* protocol_file_object = Py_None;
    if (!PyArg_ParseTuple(args, "O|O:backend_create_socket", &backend, &protocol_file_object))
    {
        return nullptr;
    }

    PyObject* protocol_file = resolve_backend_protocol_file(backend, protocol_file_object);
    if (protocol_file == nullptr)
    {
        return nullptr;
    }
    if (protocol_file == Py_None)
    {
        return protocol_file;
    }

    PyObject* socket = PyObject_GetAttrString(backend, "_socket");
    const int has_socket = socket != nullptr ? PyObject_IsTrue(socket) : -1;
    if (socket == nullptr || has_socket < 0)
    {
        Py_XDECREF(socket);
        Py_DECREF(protocol_file);
        return nullptr;
    }
    if (has_socket > 0)
    {
        if (call_logger_log("d", "Previous socket existed. Closing that first.") != 0 ||
            backend_cleanup_existing_socket(backend, socket) != 0)
        {
            Py_DECREF(socket);
            Py_DECREF(protocol_file);
            return nullptr;
        }
    }
    Py_DECREF(socket);

    PyObject* signal_socket_type = import_attr("UM.Backend.SignalSocket", "SignalSocket");
    PyObject* new_socket = signal_socket_type != nullptr ? PyObject_CallNoArgs(signal_socket_type) : nullptr;
    Py_XDECREF(signal_socket_type);
    if (new_socket == nullptr)
    {
        Py_DECREF(protocol_file);
        return nullptr;
    }
    if (PyObject_SetAttrString(backend, "_socket", new_socket) != 0)
    {
        Py_DECREF(new_socket);
        Py_DECREF(protocol_file);
        return nullptr;
    }

    PyObject* on_state_changed = PyObject_GetAttrString(backend, "_onSocketStateChanged");
    PyObject* on_message_received = PyObject_GetAttrString(backend, "_onMessageReceived");
    PyObject* on_socket_error = PyObject_GetAttrString(backend, "_onSocketError");
    PyObject* state_changed = PyObject_GetAttrString(new_socket, "stateChanged");
    PyObject* message_received = PyObject_GetAttrString(new_socket, "messageReceived");
    PyObject* error_signal = PyObject_GetAttrString(new_socket, "error");
    PyObject* connect_state_result = state_changed != nullptr && on_state_changed != nullptr ? PyObject_CallMethod(state_changed, "connect", "O", on_state_changed) : nullptr;
    PyObject* connect_message_result = message_received != nullptr && on_message_received != nullptr ? PyObject_CallMethod(message_received, "connect", "O", on_message_received) : nullptr;
    PyObject* connect_error_result = error_signal != nullptr && on_socket_error != nullptr ? PyObject_CallMethod(error_signal, "connect", "O", on_socket_error) : nullptr;
    Py_XDECREF(on_state_changed);
    Py_XDECREF(on_message_received);
    Py_XDECREF(on_socket_error);
    Py_XDECREF(state_changed);
    Py_XDECREF(message_received);
    Py_XDECREF(error_signal);
    if (connect_state_result == nullptr || connect_message_result == nullptr || connect_error_result == nullptr)
    {
        Py_XDECREF(connect_state_result);
        Py_XDECREF(connect_message_result);
        Py_XDECREF(connect_error_result);
        Py_DECREF(new_socket);
        Py_DECREF(protocol_file);
        return nullptr;
    }
    Py_DECREF(connect_state_result);
    Py_DECREF(connect_message_result);
    Py_DECREF(connect_error_result);

#ifdef _WIN32
    PyObject* slash = PyUnicode_FromString("\\");
    PyObject* forward_slash = PyUnicode_FromString("/");
    PyObject* normalized_protocol_file = (slash != nullptr && forward_slash != nullptr && PyUnicode_Check(protocol_file) != 0)
        ? PyUnicode_Replace(protocol_file, slash, forward_slash, -1)
        : nullptr;
    Py_XDECREF(slash);
    Py_XDECREF(forward_slash);
    if (normalized_protocol_file == nullptr)
    {
        Py_DECREF(new_socket);
        Py_DECREF(protocol_file);
        return nullptr;
    }
    PyObject* encoded_protocol_file = PyUnicode_AsEncodedString(normalized_protocol_file, Py_FileSystemDefaultEncoding, nullptr);
    Py_DECREF(normalized_protocol_file);
    if (encoded_protocol_file == nullptr)
    {
        Py_DECREF(new_socket);
        Py_DECREF(protocol_file);
        return nullptr;
    }
    Py_DECREF(protocol_file);
    protocol_file = encoded_protocol_file;
#endif

    PyObject* register_result = PyObject_CallMethod(new_socket, "registerAllMessageTypes", "O", protocol_file);
    Py_DECREF(protocol_file);
    if (register_result == nullptr)
    {
        Py_DECREF(new_socket);
        return nullptr;
    }
    const int registered = PyObject_IsTrue(register_result);
    Py_DECREF(register_result);
    if (registered < 0)
    {
        Py_DECREF(new_socket);
        return nullptr;
    }
    if (registered == 0)
    {
        PyObject* last_error = PyObject_CallMethod(new_socket, "getLastError", nullptr);
        const int logged = last_error != nullptr ? call_logger_log("e", "Could not register Uranium protocol messages: %s", last_error) : -1;
        Py_XDECREF(last_error);
        if (logged != 0)
        {
            Py_DECREF(new_socket);
            return nullptr;
        }
    }

    PyObject* app_class = import_attr("cura.CuraApplication", "CuraApplication");
    PyObject* app = app_class != nullptr ? PyObject_CallMethod(app_class, "getInstance", nullptr) : nullptr;
    PyObject* use_external_backend = app != nullptr ? PyObject_CallMethod(app, "getUseExternalBackend", nullptr) : nullptr;
    const int external_backend = use_external_backend != nullptr ? PyObject_IsTrue(use_external_backend) : -1;
    Py_XDECREF(app_class);
    Py_XDECREF(app);
    Py_XDECREF(use_external_backend);
    if (external_backend < 0)
    {
        Py_DECREF(new_socket);
        return nullptr;
    }

    PyObject* port = PyObject_GetAttrString(backend, "_port");
    if (port == nullptr)
    {
        Py_DECREF(new_socket);
        return nullptr;
    }
    if (external_backend != 0 && call_logger_log("i", "Listening for backend connections on %s", port) != 0)
    {
        Py_DECREF(port);
        Py_DECREF(new_socket);
        return nullptr;
    }
    const long port_number = PyLong_AsLong(port);
    Py_DECREF(port);
    if (PyErr_Occurred())
    {
        Py_DECREF(new_socket);
        return nullptr;
    }

    PyObject* listen_result = PyObject_CallMethod(new_socket, "listen", "sl", "127.0.0.1", port_number);
    if (listen_result == nullptr)
    {
        Py_DECREF(new_socket);
        return nullptr;
    }
    Py_DECREF(listen_result);

    if (PyObject_SetAttrString(backend, "_engine_is_fresh", Py_True) != 0)
    {
        Py_DECREF(new_socket);
        return nullptr;
    }

    Py_DECREF(new_socket);
    Py_RETURN_NONE;
}

PyObject* backend_stop_slicing(PyObject*, PyObject* args)
{
    PyObject* backend = nullptr;
    if (!PyArg_ParseTuple(args, "O:backend_stop_slicing", &backend))
    {
        return nullptr;
    }

    PyObject* backend_state = import_attr("UM.Backend.Backend", "BackendState");
    PyObject* not_started_state = backend_state != nullptr ? PyObject_GetAttrString(backend_state, "NotStarted") : nullptr;
    PyObject* set_state_result = not_started_state != nullptr ? PyObject_CallMethod(backend, "setState", "O", not_started_state) : nullptr;
    Py_XDECREF(backend_state);
    Py_XDECREF(not_started_state);
    if (set_state_result == nullptr)
    {
        return nullptr;
    }
    Py_DECREF(set_state_result);

    PyObject* slicing_object = PyObject_GetAttrString(backend, "_slicing");
    const int slicing = slicing_object != nullptr ? PyObject_IsTrue(slicing_object) : -1;
    Py_XDECREF(slicing_object);
    if (slicing < 0)
    {
        return nullptr;
    }
    if (slicing != 0)
    {
        PyObject* terminate_result = PyObject_CallMethod(backend, "_terminate", nullptr);
        PyObject* create_socket_result = terminate_result != nullptr ? PyObject_CallMethod(backend, "_createSocket", nullptr) : nullptr;
        Py_XDECREF(terminate_result);
        if (create_socket_result == nullptr)
        {
            Py_XDECREF(create_socket_result);
            return nullptr;
        }
        Py_DECREF(create_socket_result);
    }

    PyObject* process_layers_job = PyObject_GetAttrString(backend, "_process_layers_job");
    if (process_layers_job == nullptr)
    {
        return nullptr;
    }
    if (process_layers_job != Py_None)
    {
        if (call_logger_log("i", "Aborting process layers job...") != 0)
        {
            Py_DECREF(process_layers_job);
            return nullptr;
        }
        PyObject* abort_result = PyObject_CallMethod(process_layers_job, "abort", nullptr);
        Py_DECREF(process_layers_job);
        if (abort_result == nullptr)
        {
            return nullptr;
        }
        Py_DECREF(abort_result);
        if (PyObject_SetAttrString(backend, "_process_layers_job", Py_None) != 0)
        {
            return nullptr;
        }
    }
    else
    {
        Py_DECREF(process_layers_job);
    }

    PyObject* error_message = PyObject_GetAttrString(backend, "_error_message");
    const int has_error_message = error_message != nullptr ? PyObject_IsTrue(error_message) : -1;
    if (error_message == nullptr || has_error_message < 0)
    {
        Py_XDECREF(error_message);
        return nullptr;
    }
    if (has_error_message != 0)
    {
        PyObject* hide_result = PyObject_CallMethod(error_message, "hide", nullptr);
        Py_DECREF(error_message);
        if (hide_result == nullptr)
        {
            return nullptr;
        }
        Py_DECREF(hide_result);
    }
    else
    {
        Py_DECREF(error_message);
    }

    Py_RETURN_NONE;
}

PyObject* backend_on_socket_error(PyObject*, PyObject* args)
{
    PyObject* backend = nullptr;
    PyObject* error = nullptr;
    if (!PyArg_ParseTuple(args, "OO:backend_on_socket_error", &backend, &error))
    {
        return nullptr;
    }

    PyObject* app_class = import_attr("cura.CuraApplication", "CuraApplication");
    PyObject* app = app_class != nullptr ? PyObject_CallMethod(app_class, "getInstance", nullptr) : nullptr;
    PyObject* shutting_down = app != nullptr ? PyObject_CallMethod(app, "isShuttingDown", nullptr) : nullptr;
    const int is_shutting_down = shutting_down != nullptr ? PyObject_IsTrue(shutting_down) : -1;
    Py_XDECREF(app_class);
    Py_XDECREF(app);
    Py_XDECREF(shutting_down);
    if (is_shutting_down < 0)
    {
        return nullptr;
    }
    if (is_shutting_down != 0)
    {
        Py_RETURN_NONE;
    }

    PyObject* error_code = PyObject_CallMethod(error, "getErrorCode", nullptr);
    PyObject* error_code_type = import_attr("pyArcus", "ErrorCode");
    PyObject* bind_failed = error_code_type != nullptr ? PyObject_GetAttrString(error_code_type, "BindFailedError") : nullptr;
    PyObject* connection_reset = error_code_type != nullptr ? PyObject_GetAttrString(error_code_type, "ConnectionResetError") : nullptr;
    PyObject* debug_error = error_code_type != nullptr ? PyObject_GetAttrString(error_code_type, "Debug") : nullptr;
    PyObject* message_too_big = error_code_type != nullptr ? PyObject_GetAttrString(error_code_type, "MessageTooBigError") : nullptr;
    if (error_code == nullptr || error_code_type == nullptr || bind_failed == nullptr ||
        connection_reset == nullptr || debug_error == nullptr || message_too_big == nullptr)
    {
        Py_XDECREF(error_code);
        Py_XDECREF(error_code_type);
        Py_XDECREF(bind_failed);
        Py_XDECREF(connection_reset);
        Py_XDECREF(debug_error);
        Py_XDECREF(message_too_big);
        return nullptr;
    }

    const int is_bind_failed = PyObject_RichCompareBool(error_code, bind_failed, Py_EQ);
    const int is_connection_reset = PyObject_RichCompareBool(error_code, connection_reset, Py_EQ);
    const int is_debug = PyObject_RichCompareBool(error_code, debug_error, Py_EQ);
    const int is_message_too_big = PyObject_RichCompareBool(error_code, message_too_big, Py_EQ);
    Py_DECREF(error_code_type);
    Py_DECREF(bind_failed);
    Py_DECREF(connection_reset);
    Py_DECREF(debug_error);
    Py_DECREF(message_too_big);
    if (is_bind_failed < 0 || is_connection_reset < 0 || is_debug < 0 || is_message_too_big < 0)
    {
        Py_DECREF(error_code);
        return nullptr;
    }

    if (is_bind_failed != 0)
    {
        PyObject* port = PyObject_GetAttrString(backend, "_port");
        const long current_port = port != nullptr ? PyLong_AsLong(port) : -1;
        Py_XDECREF(port);
        if (current_port < 0 && PyErr_Occurred())
        {
            Py_DECREF(error_code);
            return nullptr;
        }
        PyObject* new_port = PyLong_FromLong(current_port + 1);
        if (new_port == nullptr || PyObject_SetAttrString(backend, "_port", new_port) != 0 ||
            call_logger_log("d", "Socket was unable to bind to port, increasing port number to %s", new_port) != 0)
        {
            Py_XDECREF(new_port);
            Py_DECREF(error_code);
            return nullptr;
        }
        Py_DECREF(new_port);
    }
    else if (is_connection_reset != 0)
    {
        if (call_logger_log("i", "Backend crashed or closed.") != 0)
        {
            Py_DECREF(error_code);
            return nullptr;
        }
    }
    else if (is_debug != 0)
    {
        const int log_result = call_logger_log("d", "Socket debug: %s", error);
        Py_DECREF(error_code);
        if (log_result != 0)
        {
            return nullptr;
        }
        Py_RETURN_NONE;
    }
    else if (is_message_too_big != 0)
    {
        if (call_logger_log("w", "Message was too big to be sent: %s", error) != 0)
        {
            Py_DECREF(error_code);
            return nullptr;
        }
    }
    else if (call_logger_log("w", "Unhandled socket error %s", error_code) != 0)
    {
        Py_DECREF(error_code);
        return nullptr;
    }

    if (PyObject_SetAttrString(backend, "_last_socket_error", error) != 0)
    {
        Py_DECREF(error_code);
        return nullptr;
    }

    PyObject* terminate_result = PyObject_CallMethod(backend, "_terminate", nullptr);
    PyObject* create_socket_result = terminate_result != nullptr ? PyObject_CallMethod(backend, "_createSocket", nullptr) : nullptr;
    Py_XDECREF(terminate_result);
    if (create_socket_result == nullptr)
    {
        Py_XDECREF(create_socket_result);
        Py_DECREF(error_code);
        return nullptr;
    }
    Py_DECREF(create_socket_result);

    if (is_bind_failed == 0 && is_connection_reset == 0 && is_debug == 0 &&
        call_logger_log("w", "A socket error caused the connection to be reset") != 0)
    {
        Py_DECREF(error_code);
        return nullptr;
    }

    if (is_bind_failed != 0)
    {
        PyObject* start_slice_job = PyObject_GetAttrString(backend, "_start_slice_job");
        if (start_slice_job == nullptr)
        {
            Py_DECREF(error_code);
            return nullptr;
        }
        if (start_slice_job != Py_None)
        {
            PyObject* set_cancelled_result = PyObject_CallMethod(start_slice_job, "setIsCancelled", "O", Py_False);
            Py_DECREF(start_slice_job);
            if (set_cancelled_result == nullptr)
            {
                Py_DECREF(error_code);
                return nullptr;
            }
            Py_DECREF(set_cancelled_result);
        }
        else
        {
            Py_DECREF(start_slice_job);
        }
    }

    Py_DECREF(error_code);
    Py_RETURN_NONE;
}

PyObject* backend_on_connected(PyObject*, PyObject* args)
{
    PyObject* backend = nullptr;
    if (!PyArg_ParseTuple(args, "O:backend_on_connected", &backend))
    {
        return nullptr;
    }

    PyObject* restart_object = PyObject_GetAttrString(backend, "_restart");
    const int restart = restart_object != nullptr ? PyObject_IsTrue(restart_object) : -1;
    Py_XDECREF(restart_object);
    if (restart < 0)
    {
        return nullptr;
    }
    if (restart != 0)
    {
        if (PyObject_SetAttrString(backend, "_restart", Py_False) != 0)
        {
            return nullptr;
        }
        PyObject* changed_result = PyObject_CallMethod(backend, "_onChanged", nullptr);
        if (changed_result == nullptr)
        {
            return nullptr;
        }
        Py_DECREF(changed_result);
    }

    Py_RETURN_NONE;
}

PyObject* backend_initialize(PyObject*, PyObject* args)
{
    PyObject* backend = nullptr;
    if (!PyArg_ParseTuple(args, "O:backend_initialize", &backend))
    {
        return nullptr;
    }

    PyObject* app_class = import_attr("cura.CuraApplication", "CuraApplication");
    PyObject* application = app_class != nullptr ? PyObject_CallMethod(app_class, "getInstance", nullptr) : nullptr;
    Py_XDECREF(app_class);
    if (application == nullptr)
    {
        return nullptr;
    }

    PyObject* multi_build_plate_model = PyObject_CallMethod(application, "getMultiBuildPlateModel", nullptr);
    if (multi_build_plate_model == nullptr || PyObject_SetAttrString(backend, "_multi_build_plate_model", multi_build_plate_model) != 0)
    {
        Py_XDECREF(multi_build_plate_model);
        Py_DECREF(application);
        return nullptr;
    }

    PyObject* controller = PyObject_CallMethod(application, "getController", nullptr);
    PyObject* active_view_changed = controller != nullptr ? PyObject_GetAttrString(controller, "activeViewChanged") : nullptr;
    PyObject* on_active_view_changed = PyObject_GetAttrString(backend, "_onActiveViewChanged");
    PyObject* connect_active_view = (active_view_changed != nullptr && on_active_view_changed != nullptr)
        ? PyObject_CallMethod(active_view_changed, "connect", "O", on_active_view_changed)
        : nullptr;
    Py_XDECREF(active_view_changed);
    Py_XDECREF(on_active_view_changed);
    if (controller == nullptr || connect_active_view == nullptr)
    {
        Py_XDECREF(connect_active_view);
        Py_DECREF(controller);
        Py_DECREF(multi_build_plate_model);
        Py_DECREF(application);
        return nullptr;
    }
    Py_DECREF(connect_active_view);

    const int has_multi_build_plate_model = PyObject_IsTrue(multi_build_plate_model);
    if (has_multi_build_plate_model < 0)
    {
        Py_DECREF(controller);
        Py_DECREF(multi_build_plate_model);
        Py_DECREF(application);
        return nullptr;
    }
    if (has_multi_build_plate_model != 0)
    {
        PyObject* active_build_plate_changed = PyObject_GetAttrString(multi_build_plate_model, "activeBuildPlateChanged");
        PyObject* active_build_plate_handler = PyObject_GetAttrString(backend, "_onActiveViewChanged");
        PyObject* connect_build_plate = (active_build_plate_changed != nullptr && active_build_plate_handler != nullptr)
            ? PyObject_CallMethod(active_build_plate_changed, "connect", "O", active_build_plate_handler)
            : nullptr;
        Py_XDECREF(active_build_plate_changed);
        Py_XDECREF(active_build_plate_handler);
        if (connect_build_plate == nullptr)
        {
            Py_DECREF(controller);
            Py_DECREF(multi_build_plate_model);
            Py_DECREF(application);
            return nullptr;
        }
        Py_DECREF(connect_build_plate);
    }

    PyObject* machine_manager = PyObject_CallMethod(application, "getMachineManager", nullptr);
    PyObject* global_container_changed = machine_manager != nullptr ? PyObject_GetAttrString(machine_manager, "globalContainerChanged") : nullptr;
    PyObject* on_global_stack_changed = PyObject_GetAttrString(backend, "_onGlobalStackChanged");
    PyObject* connect_global_stack = (global_container_changed != nullptr && on_global_stack_changed != nullptr)
        ? PyObject_CallMethod(global_container_changed, "connect", "O", on_global_stack_changed)
        : nullptr;
    Py_XDECREF(global_container_changed);
    Py_XDECREF(on_global_stack_changed);
    if (machine_manager == nullptr || connect_global_stack == nullptr)
    {
        Py_XDECREF(connect_global_stack);
        Py_DECREF(machine_manager);
        Py_DECREF(controller);
        Py_DECREF(multi_build_plate_model);
        Py_DECREF(application);
        return nullptr;
    }
    Py_DECREF(connect_global_stack);
    Py_DECREF(machine_manager);

    PyObject* global_stack_result = PyObject_CallMethod(backend, "_onGlobalStackChanged", nullptr);
    if (global_stack_result == nullptr)
    {
        Py_DECREF(controller);
        Py_DECREF(multi_build_plate_model);
        Py_DECREF(application);
        return nullptr;
    }
    Py_DECREF(global_stack_result);

    PyObject* extruder_manager_class = import_attr("cura.Settings.ExtruderManager", "ExtruderManager");
    PyObject* extruder_manager = extruder_manager_class != nullptr ? PyObject_CallMethod(extruder_manager_class, "getInstance", nullptr) : nullptr;
    PyObject* extruders_changed = extruder_manager != nullptr ? PyObject_GetAttrString(extruder_manager, "extrudersChanged") : nullptr;
    PyObject* on_extruder_changed = PyObject_GetAttrString(backend, "_extruderChanged");
    PyObject* connect_extruders = (extruders_changed != nullptr && on_extruder_changed != nullptr)
        ? PyObject_CallMethod(extruders_changed, "connect", "O", on_extruder_changed)
        : nullptr;
    Py_XDECREF(extruder_manager_class);
    Py_XDECREF(extruder_manager);
    Py_XDECREF(extruders_changed);
    Py_XDECREF(on_extruder_changed);
    if (connect_extruders == nullptr)
    {
        Py_DECREF(controller);
        Py_DECREF(multi_build_plate_model);
        Py_DECREF(application);
        return nullptr;
    }
    Py_DECREF(connect_extruders);

    PyObject* backend_quit = PyObject_GetAttrString(backend, "backendQuit");
    PyObject* on_backend_quit = PyObject_GetAttrString(backend, "_onBackendQuit");
    PyObject* connect_backend_quit = (backend_quit != nullptr && on_backend_quit != nullptr)
        ? PyObject_CallMethod(backend_quit, "connect", "O", on_backend_quit)
        : nullptr;
    Py_XDECREF(backend_quit);
    Py_XDECREF(on_backend_quit);
    if (connect_backend_quit == nullptr)
    {
        Py_DECREF(controller);
        Py_DECREF(multi_build_plate_model);
        Py_DECREF(application);
        return nullptr;
    }
    Py_DECREF(connect_backend_quit);

    PyObject* backend_connected = PyObject_GetAttrString(backend, "backendConnected");
    PyObject* on_backend_connected = PyObject_GetAttrString(backend, "_onBackendConnected");
    PyObject* connect_backend_connected = (backend_connected != nullptr && on_backend_connected != nullptr)
        ? PyObject_CallMethod(backend_connected, "connect", "O", on_backend_connected)
        : nullptr;
    Py_XDECREF(backend_connected);
    Py_XDECREF(on_backend_connected);
    if (connect_backend_connected == nullptr)
    {
        Py_DECREF(controller);
        Py_DECREF(multi_build_plate_model);
        Py_DECREF(application);
        return nullptr;
    }
    Py_DECREF(connect_backend_connected);

    PyObject* tool_operation_started = PyObject_GetAttrString(controller, "toolOperationStarted");
    PyObject* on_tool_started = PyObject_GetAttrString(backend, "_onToolOperationStarted");
    PyObject* connect_tool_started = (tool_operation_started != nullptr && on_tool_started != nullptr)
        ? PyObject_CallMethod(tool_operation_started, "connect", "O", on_tool_started)
        : nullptr;
    Py_XDECREF(tool_operation_started);
    Py_XDECREF(on_tool_started);
    if (connect_tool_started == nullptr)
    {
        Py_DECREF(controller);
        Py_DECREF(multi_build_plate_model);
        Py_DECREF(application);
        return nullptr;
    }
    Py_DECREF(connect_tool_started);

    PyObject* tool_operation_stopped = PyObject_GetAttrString(controller, "toolOperationStopped");
    PyObject* on_tool_stopped = PyObject_GetAttrString(backend, "_onToolOperationStopped");
    PyObject* connect_tool_stopped = (tool_operation_stopped != nullptr && on_tool_stopped != nullptr)
        ? PyObject_CallMethod(tool_operation_stopped, "connect", "O", on_tool_stopped)
        : nullptr;
    Py_XDECREF(tool_operation_stopped);
    Py_XDECREF(on_tool_stopped);
    Py_DECREF(controller);
    if (connect_tool_stopped == nullptr)
    {
        Py_DECREF(multi_build_plate_model);
        Py_DECREF(application);
        return nullptr;
    }
    Py_DECREF(connect_tool_stopped);

    PyObject* machine_error_checker = PyObject_CallMethod(application, "getMachineErrorChecker", nullptr);
    PyObject* error_check_finished = machine_error_checker != nullptr ? PyObject_GetAttrString(machine_error_checker, "errorCheckFinished") : nullptr;
    PyObject* on_stack_error_check_finished = PyObject_GetAttrString(backend, "_onStackErrorCheckFinished");
    PyObject* connect_error_check = (error_check_finished != nullptr && on_stack_error_check_finished != nullptr)
        ? PyObject_CallMethod(error_check_finished, "connect", "O", on_stack_error_check_finished)
        : nullptr;
    Py_XDECREF(error_check_finished);
    Py_XDECREF(on_stack_error_check_finished);
    if (machine_error_checker == nullptr || connect_error_check == nullptr ||
        PyObject_SetAttrString(backend, "_machine_error_checker", machine_error_checker) != 0)
    {
        Py_XDECREF(connect_error_check);
        Py_XDECREF(machine_error_checker);
        Py_DECREF(multi_build_plate_model);
        Py_DECREF(application);
        return nullptr;
    }
    Py_DECREF(connect_error_check);
    Py_DECREF(machine_error_checker);
    Py_DECREF(multi_build_plate_model);
    Py_DECREF(application);

    if (PyObject_SetAttrString(backend, "_init_done", Py_True) != 0)
    {
        return nullptr;
    }

    PyObject* immediate_slice_after_init = PyObject_GetAttrString(backend, "_immediate_slice_after_init");
    const int slice_immediately = immediate_slice_after_init != nullptr ? PyObject_IsTrue(immediate_slice_after_init) : -1;
    Py_XDECREF(immediate_slice_after_init);
    if (slice_immediately < 0)
    {
        return nullptr;
    }
    if (slice_immediately != 0)
    {
        PyObject* slice_result = PyObject_CallMethod(backend, "slice", nullptr);
        if (slice_result == nullptr)
        {
            return nullptr;
        }
        Py_DECREF(slice_result);
    }

    Py_RETURN_NONE;
}

PyObject* backend_close(PyObject*, PyObject* args)
{
    PyObject* backend = nullptr;
    if (!PyArg_ParseTuple(args, "O:backend_close", &backend))
    {
        return nullptr;
    }

    PyObject* terminate_result = PyObject_CallMethod(backend, "_terminate", nullptr);
    if (terminate_result == nullptr)
    {
        return nullptr;
    }
    Py_DECREF(terminate_result);
    Py_RETURN_NONE;
}

PyObject* backend_bootstrap_engine_location(PyObject*, PyObject* args)
{
    PyObject* backend = nullptr;
    if (!PyArg_ParseTuple(args, "O:backend_bootstrap_engine_location", &backend))
    {
        return nullptr;
    }

    PyObject* platform_class = import_attr("UM.Platform", "Platform");
    PyObject* is_windows_result = platform_class != nullptr ? PyObject_CallMethod(platform_class, "isWindows", nullptr) : nullptr;
    const int is_windows = is_windows_result != nullptr ? PyObject_IsTrue(is_windows_result) : -1;
    Py_XDECREF(platform_class);
    Py_XDECREF(is_windows_result);
    if (is_windows < 0)
    {
        return nullptr;
    }

    PyObject* executable_name = PyUnicode_FromString(is_windows != 0 ? "CuraEngine.exe" : "CuraEngine");
    if (executable_name == nullptr || PyObject_SetAttrString(backend, "_default_engine_location", executable_name) != 0)
    {
        Py_XDECREF(executable_name);
        return nullptr;
    }

    PyObject* os_module = PyImport_ImportModule("os");
    PyObject* os_path = os_module != nullptr ? PyObject_GetAttrString(os_module, "path") : nullptr;
    PyObject* sys_module = PyImport_ImportModule("sys");
    PyObject* sys_executable = sys_module != nullptr ? PyObject_GetAttrString(sys_module, "executable") : nullptr;
    PyObject* executable_dir = (os_path != nullptr && sys_executable != nullptr) ? PyObject_CallMethod(os_path, "dirname", "O", sys_executable) : nullptr;
    PyObject* resources_dir = executable_dir != nullptr ? PyObject_CallMethod(os_path, "join", "Oss", executable_dir, "..", "Resources") : nullptr;
    PyObject* resources_dir_abs = (os_path != nullptr && resources_dir != nullptr) ? PyObject_CallMethod(os_path, "abspath", "O", resources_dir) : nullptr;
    PyObject* executable_dir_abs = (os_path != nullptr && executable_dir != nullptr) ? PyObject_CallMethod(os_path, "abspath", "O", executable_dir) : nullptr;
    PyObject* executable_bin_dir = executable_dir != nullptr ? PyObject_CallMethod(os_path, "join", "Os", executable_dir, "bin") : nullptr;
    PyObject* executable_bin_dir_abs = (os_path != nullptr && executable_bin_dir != nullptr) ? PyObject_CallMethod(os_path, "abspath", "O", executable_bin_dir) : nullptr;
    PyObject* executable_parent_dir = executable_dir != nullptr ? PyObject_CallMethod(os_path, "join", "Os", executable_dir, "..") : nullptr;
    PyObject* executable_parent_dir_abs = (os_path != nullptr && executable_parent_dir != nullptr) ? PyObject_CallMethod(os_path, "abspath", "O", executable_parent_dir) : nullptr;
    PyObject* cura_application_class = import_attr("cura.CuraApplication", "CuraApplication");
    PyObject* install_prefix = cura_application_class != nullptr ? PyObject_CallMethod(cura_application_class, "getInstallPrefix", nullptr) : nullptr;
    PyObject* install_prefix_bin = (os_path != nullptr && install_prefix != nullptr) ? PyObject_CallMethod(os_path, "join", "Os", install_prefix, "bin") : nullptr;
    PyObject* executable_abs = (os_path != nullptr && sys_executable != nullptr) ? PyObject_CallMethod(os_path, "abspath", "O", sys_executable) : nullptr;
    PyObject* executable_abs_dir = (os_path != nullptr && executable_abs != nullptr) ? PyObject_CallMethod(os_path, "dirname", "O", executable_abs) : nullptr;
    Py_XDECREF(cura_application_class);
    Py_XDECREF(install_prefix);
    Py_XDECREF(resources_dir);
    Py_XDECREF(executable_bin_dir);
    Py_XDECREF(executable_parent_dir);
    Py_XDECREF(executable_abs);
    Py_XDECREF(executable_dir);
    Py_XDECREF(sys_executable);
    Py_XDECREF(sys_module);
    if (os_module == nullptr || os_path == nullptr || resources_dir_abs == nullptr || executable_dir_abs == nullptr ||
        executable_bin_dir_abs == nullptr || executable_parent_dir_abs == nullptr || install_prefix_bin == nullptr ||
        executable_abs_dir == nullptr)
    {
        Py_XDECREF(os_module);
        Py_XDECREF(os_path);
        Py_XDECREF(resources_dir_abs);
        Py_XDECREF(executable_dir_abs);
        Py_XDECREF(executable_bin_dir_abs);
        Py_XDECREF(executable_parent_dir_abs);
        Py_XDECREF(install_prefix_bin);
        Py_XDECREF(executable_abs_dir);
        Py_DECREF(executable_name);
        return nullptr;
    }

    PyObject* search_path = PyList_New(0);
    if (search_path == nullptr ||
        PyList_Append(search_path, resources_dir_abs) != 0 ||
        PyList_Append(search_path, executable_dir_abs) != 0 ||
        PyList_Append(search_path, executable_bin_dir_abs) != 0 ||
        PyList_Append(search_path, executable_parent_dir_abs) != 0 ||
        PyList_Append(search_path, install_prefix_bin) != 0 ||
        PyList_Append(search_path, executable_abs_dir) != 0)
    {
        Py_XDECREF(search_path);
        Py_DECREF(os_module);
        Py_DECREF(os_path);
        Py_DECREF(resources_dir_abs);
        Py_DECREF(executable_dir_abs);
        Py_DECREF(executable_bin_dir_abs);
        Py_DECREF(executable_parent_dir_abs);
        Py_DECREF(install_prefix_bin);
        Py_DECREF(executable_abs_dir);
        Py_DECREF(executable_name);
        return nullptr;
    }

    Py_ssize_t search_path_count = PyList_GET_SIZE(search_path);
    for (Py_ssize_t index = 0; index < search_path_count; ++index)
    {
        PyObject* path_entry = PyList_GET_ITEM(search_path, index);
        PyObject* engine_path = PyObject_CallMethod(os_path, "join", "OO", path_entry, executable_name);
        PyObject* file_exists = engine_path != nullptr ? PyObject_CallMethod(os_path, "isfile", "O", engine_path) : nullptr;
        const int exists = file_exists != nullptr ? PyObject_IsTrue(file_exists) : -1;
        Py_XDECREF(file_exists);
        if (exists < 0)
        {
            Py_XDECREF(engine_path);
            Py_DECREF(search_path);
            Py_DECREF(os_module);
            Py_DECREF(os_path);
            Py_DECREF(resources_dir_abs);
            Py_DECREF(executable_dir_abs);
            Py_DECREF(executable_bin_dir_abs);
            Py_DECREF(executable_parent_dir_abs);
            Py_DECREF(install_prefix_bin);
            Py_DECREF(executable_abs_dir);
            Py_DECREF(executable_name);
            return nullptr;
        }
        if (exists != 0)
        {
            if (PyObject_SetAttrString(backend, "_default_engine_location", engine_path) != 0)
            {
                Py_DECREF(engine_path);
                Py_DECREF(search_path);
                Py_DECREF(os_module);
                Py_DECREF(os_path);
                Py_DECREF(resources_dir_abs);
                Py_DECREF(executable_dir_abs);
                Py_DECREF(executable_bin_dir_abs);
                Py_DECREF(executable_parent_dir_abs);
                Py_DECREF(install_prefix_bin);
                Py_DECREF(executable_abs_dir);
                Py_DECREF(executable_name);
                return nullptr;
            }
            Py_DECREF(engine_path);
            break;
        }
        Py_XDECREF(engine_path);
    }
    Py_DECREF(search_path);
    Py_DECREF(resources_dir_abs);
    Py_DECREF(executable_dir_abs);
    Py_DECREF(executable_bin_dir_abs);
    Py_DECREF(executable_parent_dir_abs);
    Py_DECREF(install_prefix_bin);
    Py_DECREF(executable_abs_dir);

    PyObject* default_engine_location = PyObject_GetAttrString(backend, "_default_engine_location");
    const int has_default_engine_location = default_engine_location != nullptr ? PyObject_IsTrue(default_engine_location) : -1;
    if (default_engine_location == nullptr || has_default_engine_location < 0)
    {
        Py_XDECREF(default_engine_location);
        Py_DECREF(os_module);
        Py_DECREF(os_path);
        Py_DECREF(executable_name);
        return nullptr;
    }

    if (has_default_engine_location == 0)
    {
        PyObject* is_linux_result = import_attr("UM.Platform", "Platform");
        PyObject* linux_state = is_linux_result != nullptr ? PyObject_CallMethod(is_linux_result, "isLinux", nullptr) : nullptr;
        const int is_linux = linux_state != nullptr ? PyObject_IsTrue(linux_state) : -1;
        Py_XDECREF(is_linux_result);
        Py_XDECREF(linux_state);
        if (is_linux < 0)
        {
            Py_DECREF(default_engine_location);
            Py_DECREF(os_module);
            Py_DECREF(os_path);
            Py_DECREF(executable_name);
            return nullptr;
        }
        if (is_linux != 0)
        {
            PyObject* getenv_result = PyObject_CallMethod(os_module, "getenv", "s", "PATH");
            const int has_path = getenv_result != nullptr ? PyObject_IsTrue(getenv_result) : -1;
            if (getenv_result == nullptr || has_path < 0)
            {
                Py_XDECREF(getenv_result);
                Py_DECREF(default_engine_location);
                Py_DECREF(os_module);
                Py_DECREF(os_path);
                Py_DECREF(executable_name);
                return nullptr;
            }
            if (has_path == 0)
            {
                Py_DECREF(getenv_result);
                Py_DECREF(default_engine_location);
                Py_DECREF(os_module);
                Py_DECREF(os_path);
                Py_DECREF(executable_name);
                PyErr_SetString(PyExc_OSError, "There is something wrong with your Linux installation.");
                return nullptr;
            }

            PyObject* os_pathsep = PyObject_GetAttrString(os_module, "pathsep");
            PyObject* path_dirs = os_pathsep != nullptr ? PyObject_CallMethod(getenv_result, "split", "O", os_pathsep) : nullptr;
            Py_DECREF(getenv_result);
            Py_XDECREF(os_pathsep);
            if (path_dirs == nullptr)
            {
                Py_DECREF(default_engine_location);
                Py_DECREF(os_module);
                Py_DECREF(os_path);
                Py_DECREF(executable_name);
                return nullptr;
            }

            Py_ssize_t path_dir_count = PySequence_Size(path_dirs);
            if (path_dir_count < 0)
            {
                Py_DECREF(path_dirs);
                Py_DECREF(default_engine_location);
                Py_DECREF(os_module);
                Py_DECREF(os_path);
                Py_DECREF(executable_name);
                return nullptr;
            }
            for (Py_ssize_t index = 0; index < path_dir_count; ++index)
            {
                PyObject* path_dir = PySequence_GetItem(path_dirs, index);
                PyObject* exec_path = path_dir != nullptr ? PyObject_CallMethod(os_path, "join", "OO", path_dir, executable_name) : nullptr;
                PyObject* path_exists = exec_path != nullptr ? PyObject_CallMethod(os_path, "exists", "O", exec_path) : nullptr;
                const int exists = path_exists != nullptr ? PyObject_IsTrue(path_exists) : -1;
                Py_XDECREF(path_exists);
                Py_XDECREF(path_dir);
                if (exists < 0)
                {
                    Py_XDECREF(exec_path);
                    Py_DECREF(path_dirs);
                    Py_DECREF(default_engine_location);
                    Py_DECREF(os_module);
                    Py_DECREF(os_path);
                    Py_DECREF(executable_name);
                    return nullptr;
                }
                if (exists != 0)
                {
                    if (PyObject_SetAttrString(backend, "_default_engine_location", exec_path) != 0)
                    {
                        Py_DECREF(exec_path);
                        Py_DECREF(path_dirs);
                        Py_DECREF(default_engine_location);
                        Py_DECREF(os_module);
                        Py_DECREF(os_path);
                        Py_DECREF(executable_name);
                        return nullptr;
                    }
                    Py_DECREF(exec_path);
                    break;
                }
                Py_XDECREF(exec_path);
            }
            Py_DECREF(path_dirs);

            Py_DECREF(default_engine_location);
            default_engine_location = PyObject_GetAttrString(backend, "_default_engine_location");
            const int refreshed_has_location = default_engine_location != nullptr ? PyObject_IsTrue(default_engine_location) : -1;
            if (default_engine_location == nullptr || refreshed_has_location < 0)
            {
                Py_XDECREF(default_engine_location);
                Py_DECREF(os_module);
                Py_DECREF(os_path);
                Py_DECREF(executable_name);
                return nullptr;
            }
        }
    }

    if (PyObject_IsTrue(default_engine_location) == 0)
    {
        Py_DECREF(default_engine_location);
        Py_DECREF(os_module);
        Py_DECREF(os_path);
        Py_DECREF(executable_name);
        PyErr_SetString(PyExc_EnvironmentError, "Could not find CuraEngine");
        return nullptr;
    }

    if (call_logger_log("i", "Found CuraEngine at: %s", default_engine_location) != 0)
    {
        Py_DECREF(default_engine_location);
        Py_DECREF(os_module);
        Py_DECREF(os_path);
        Py_DECREF(executable_name);
        return nullptr;
    }

    PyObject* abs_engine_location = PyObject_CallMethod(os_path, "abspath", "O", default_engine_location);
    if (abs_engine_location == nullptr || PyObject_SetAttrString(backend, "_default_engine_location", abs_engine_location) != 0)
    {
        Py_XDECREF(abs_engine_location);
        Py_DECREF(default_engine_location);
        Py_DECREF(os_module);
        Py_DECREF(os_path);
        Py_DECREF(executable_name);
        return nullptr;
    }
    Py_DECREF(default_engine_location);

    PyObject* cura_application_class_for_instance = import_attr("cura.CuraApplication", "CuraApplication");
    PyObject* application = cura_application_class_for_instance != nullptr ? PyObject_CallMethod(cura_application_class_for_instance, "getInstance", nullptr) : nullptr;
    PyObject* preferences = application != nullptr ? PyObject_CallMethod(application, "getPreferences", nullptr) : nullptr;
    PyObject* add_preference_result = (preferences != nullptr && abs_engine_location != nullptr)
        ? PyObject_CallMethod(preferences, "addPreference", "sO", "backend/location", abs_engine_location)
        : nullptr;
    Py_XDECREF(cura_application_class_for_instance);
    Py_XDECREF(application);
    Py_XDECREF(preferences);
    Py_DECREF(os_module);
    Py_DECREF(os_path);
    Py_DECREF(executable_name);
    Py_DECREF(abs_engine_location);
    if (add_preference_result == nullptr)
    {
        return nullptr;
    }
    Py_DECREF(add_preference_result);
    Py_RETURN_NONE;
}

PyObject* backend_get_engine_command(PyObject*, PyObject* args)
{
    PyObject* backend = nullptr;
    if (!PyArg_ParseTuple(args, "O:backend_get_engine_command", &backend))
    {
        return nullptr;
    }

    PyObject* application_metadata = PyImport_ImportModule("cura.ApplicationMetadata");
    PyObject* is_enterprise_version = application_metadata != nullptr ? PyObject_GetAttrString(application_metadata, "IsEnterpriseVersion") : nullptr;
    const int enterprise_version = is_enterprise_version != nullptr ? PyObject_IsTrue(is_enterprise_version) : -1;
    Py_XDECREF(application_metadata);
    Py_XDECREF(is_enterprise_version);
    if (enterprise_version < 0)
    {
        return nullptr;
    }

    PyObject* command = PyList_New(0);
    if (command == nullptr)
    {
        return nullptr;
    }

    PyObject* first_command = nullptr;
    if (enterprise_version != 0)
    {
        first_command = PyObject_GetAttrString(backend, "_default_engine_location");
    }
    else
    {
        PyObject* app_class = import_attr("cura.CuraApplication", "CuraApplication");
        PyObject* application = app_class != nullptr ? PyObject_CallMethod(app_class, "getInstance", nullptr) : nullptr;
        PyObject* preferences = application != nullptr ? PyObject_CallMethod(application, "getPreferences", nullptr) : nullptr;
        first_command = preferences != nullptr ? PyObject_CallMethod(preferences, "getValue", "s", "backend/location") : nullptr;
        Py_XDECREF(app_class);
        Py_XDECREF(application);
        Py_XDECREF(preferences);
    }
    if (first_command == nullptr || PyList_Append(command, first_command) != 0)
    {
        Py_XDECREF(first_command);
        Py_DECREF(command);
        return nullptr;
    }
    Py_DECREF(first_command);

    PyObject* connect_literal = PyUnicode_FromString("connect");
    if (connect_literal == nullptr || PyList_Append(command, connect_literal) != 0)
    {
        Py_XDECREF(connect_literal);
        Py_DECREF(command);
        return nullptr;
    }
    Py_DECREF(connect_literal);

    PyObject* port_object = PyObject_GetAttrString(backend, "_port");
    const long port = port_object != nullptr ? PyLong_AsLong(port_object) : -1;
    Py_XDECREF(port_object);
    if (port < 0 && PyErr_Occurred())
    {
        Py_DECREF(command);
        return nullptr;
    }
    PyObject* connect_target = PyUnicode_FromFormat("127.0.0.1:%ld", port);
    PyObject* empty_literal = PyUnicode_FromString("");
    if (connect_target == nullptr || empty_literal == nullptr ||
        PyList_Append(command, connect_target) != 0 || PyList_Append(command, empty_literal) != 0)
    {
        Py_XDECREF(connect_target);
        Py_XDECREF(empty_literal);
        Py_DECREF(command);
        return nullptr;
    }
    Py_DECREF(connect_target);
    Py_DECREF(empty_literal);

    PyObject* sys_module = PyImport_ImportModule("sys");
    PyObject* argv = sys_module != nullptr ? PyObject_GetAttrString(sys_module, "argv") : nullptr;
    PyObject* debug_flag = PyUnicode_FromString("--debug");
    const int has_debug_flag = (argv != nullptr && debug_flag != nullptr) ? PySequence_Contains(argv, debug_flag) : -1;
    Py_XDECREF(sys_module);
    Py_XDECREF(argv);
    Py_XDECREF(debug_flag);
    if (has_debug_flag < 0)
    {
        Py_DECREF(command);
        return nullptr;
    }
    if (has_debug_flag != 0)
    {
        PyObject* verbose_literal = PyUnicode_FromString("-vvv");
        if (verbose_literal == nullptr || PyList_Append(command, verbose_literal) != 0)
        {
            Py_XDECREF(verbose_literal);
            Py_DECREF(command);
            return nullptr;
        }
        Py_DECREF(verbose_literal);
    }

    return command;
}

PyObject* backend_log_line(PyObject*, PyObject* args)
{
    PyObject* backend = nullptr;
    PyObject* line = nullptr;
    if (!PyArg_ParseTuple(args, "OO:backend_log_line", &backend, &line))
    {
        return nullptr;
    }

    if (PyBytes_Check(line) == 0)
    {
        PyErr_SetString(PyExc_TypeError, "backend log line must be bytes");
        return nullptr;
    }

    char* buffer = nullptr;
    Py_ssize_t length = 0;
    if (PyBytes_AsStringAndSize(line, &buffer, &length) != 0)
    {
        return nullptr;
    }

    PyObject* line_unicode = PyUnicode_DecodeUTF8(buffer, length, nullptr);
    if (line_unicode == nullptr)
    {
        PyErr_Clear();
        line_unicode = PyUnicode_DecodeLatin1(buffer, length, nullptr);
        if (line_unicode == nullptr)
        {
            return nullptr;
        }
    }

    PyObject* stripped_line = PyObject_CallMethod(line_unicode, "strip", nullptr);
    Py_DECREF(line_unicode);
    if (stripped_line == nullptr)
    {
        return nullptr;
    }

    PyObject* prefixed_line = PyUnicode_FromFormat("[Backend] %S", stripped_line);
    Py_DECREF(stripped_line);
    if (prefixed_line == nullptr)
    {
        return nullptr;
    }
    const int log_result = call_logger_log("d", "%s", prefixed_line);
    Py_DECREF(prefixed_line);
    if (log_result != 0)
    {
        return nullptr;
    }

    PyObject* backend_log = PyObject_GetAttrString(backend, "_backend_log");
    PyObject* append_result = backend_log != nullptr ? PyObject_CallMethod(backend_log, "append", "O", line) : nullptr;
    Py_XDECREF(backend_log);
    if (append_result == nullptr)
    {
        return nullptr;
    }
    Py_DECREF(append_result);
    Py_RETURN_NONE;
}

PyObject* backend_flush_backend_log(PyObject*, PyObject* args)
{
    PyObject* backend = nullptr;
    if (!PyArg_ParseTuple(args, "O:backend_flush_backend_log", &backend))
    {
        return nullptr;
    }

    PyObject* max_lines = PyObject_GetAttrString(backend, "_backend_log_max_lines");
    const int has_max_lines = max_lines != nullptr ? PyObject_IsTrue(max_lines) : -1;
    Py_XDECREF(max_lines);
    if (has_max_lines < 0)
    {
        return nullptr;
    }
    if (has_max_lines == 0)
    {
        PyObject* empty_log = PyList_New(0);
        if (empty_log == nullptr || PyObject_SetAttrString(backend, "_backend_log", empty_log) != 0)
        {
            Py_XDECREF(empty_log);
            return nullptr;
        }
        Py_DECREF(empty_log);
    }

    Py_RETURN_NONE;
}

PyObject* backend_ensure_old_process_terminated(PyObject*, PyObject* args)
{
    PyObject* backend = nullptr;
    if (!PyArg_ParseTuple(args, "O:backend_ensure_old_process_terminated", &backend))
    {
        return nullptr;
    }

    PyObject* process = PyObject_GetAttrString(backend, "_process");
    const int has_process = process != nullptr ? PyObject_IsTrue(process) : -1;
    if (process == nullptr || has_process < 0)
    {
        Py_XDECREF(process);
        if (has_process < 0)
        {
            return nullptr;
        }
        Py_RETURN_NONE;
    }
    if (has_process != 0)
    {
        PyObject* terminate_result = PyObject_CallMethod(process, "terminate", nullptr);
        if (terminate_result == nullptr)
        {
            if (!PyErr_ExceptionMatches(PyExc_PermissionError))
            {
                Py_DECREF(process);
                return nullptr;
            }
            PyErr_Clear();
            if (call_logger_log("e", "Unable to kill running engine. Access is denied.") != 0)
            {
                Py_DECREF(process);
                return nullptr;
            }
            Py_DECREF(process);
            Py_RETURN_NONE;
        }
        Py_DECREF(terminate_result);

        PyObject* wait_result = PyObject_CallMethod(process, "wait", nullptr);
        if (wait_result == nullptr)
        {
            PyErr_Clear();
            Py_DECREF(process);
            Py_RETURN_NONE;
        }
        const int logged = call_logger_log("d", "Engine process is killed. Received return code %s", wait_result);
        Py_DECREF(wait_result);
        if (logged != 0)
        {
            Py_DECREF(process);
            return nullptr;
        }
    }
    Py_DECREF(process);
    Py_RETURN_NONE;
}

PyObject* backend_run_engine_process(PyObject*, PyObject* args)
{
    PyObject* backend = nullptr;
    PyObject* command_list = nullptr;
    if (!PyArg_ParseTuple(args, "OO:backend_run_engine_process", &backend, &command_list))
    {
        return nullptr;
    }

    PyObject* subprocess_module = PyImport_ImportModule("subprocess");
    PyObject* sys_module = PyImport_ImportModule("sys");
    if (subprocess_module == nullptr || sys_module == nullptr)
    {
        Py_XDECREF(subprocess_module);
        Py_XDECREF(sys_module);
        return nullptr;
    }

    PyObject* kwargs = PyDict_New();
    PyObject* stdin_none = Py_NewRef(Py_None);
    PyObject* pipe = PyObject_GetAttrString(subprocess_module, "PIPE");
    if (kwargs == nullptr || stdin_none == nullptr || pipe == nullptr ||
        PyDict_SetItemString(kwargs, "stdin", stdin_none) != 0 ||
        PyDict_SetItemString(kwargs, "stdout", pipe) != 0 ||
        PyDict_SetItemString(kwargs, "stderr", pipe) != 0)
    {
        Py_XDECREF(kwargs);
        Py_XDECREF(stdin_none);
        Py_XDECREF(pipe);
        Py_DECREF(subprocess_module);
        Py_DECREF(sys_module);
        return nullptr;
    }
    Py_DECREF(stdin_none);
    Py_DECREF(pipe);

    PyObject* platform_name = PyObject_GetAttrString(sys_module, "platform");
    const int is_windows = platform_name != nullptr ? PyUnicode_CompareWithASCIIString(platform_name, "win32") == 0 : 0;
    Py_XDECREF(platform_name);
    Py_DECREF(sys_module);
    if (PyErr_Occurred())
    {
        Py_DECREF(kwargs);
        Py_DECREF(subprocess_module);
        return nullptr;
    }

    if (is_windows)
    {
        PyObject* startupinfo_type = PyObject_GetAttrString(subprocess_module, "STARTUPINFO");
        PyObject* startupinfo = startupinfo_type != nullptr ? PyObject_CallNoArgs(startupinfo_type) : nullptr;
        PyObject* use_show_window = PyObject_GetAttrString(subprocess_module, "STARTF_USESHOWWINDOW");
        PyObject* sw_hide = PyObject_GetAttrString(subprocess_module, "SW_HIDE");
        PyObject* dw_flags = startupinfo != nullptr ? PyObject_GetAttrString(startupinfo, "dwFlags") : nullptr;
        long flags = dw_flags != nullptr ? PyLong_AsLong(dw_flags) : 0;
        long hide_value = sw_hide != nullptr ? PyLong_AsLong(sw_hide) : 0;
        long show_window_flag = use_show_window != nullptr ? PyLong_AsLong(use_show_window) : 0;
        Py_XDECREF(startupinfo_type);
        Py_XDECREF(use_show_window);
        Py_XDECREF(sw_hide);
        Py_XDECREF(dw_flags);
        if (startupinfo == nullptr || PyErr_Occurred())
        {
            Py_XDECREF(startupinfo);
            Py_DECREF(kwargs);
            Py_DECREF(subprocess_module);
            return nullptr;
        }
        PyObject* new_flags = PyLong_FromLong(flags | show_window_flag);
        PyObject* new_show_window = PyLong_FromLong(hide_value);
        if (new_flags == nullptr || new_show_window == nullptr ||
            PyObject_SetAttrString(startupinfo, "dwFlags", new_flags) != 0 ||
            PyObject_SetAttrString(startupinfo, "wShowWindow", new_show_window) != 0 ||
            PyDict_SetItemString(kwargs, "startupinfo", startupinfo) != 0)
        {
            Py_XDECREF(new_flags);
            Py_XDECREF(new_show_window);
            Py_DECREF(startupinfo);
            Py_DECREF(kwargs);
            Py_DECREF(subprocess_module);
            return nullptr;
        }
        Py_DECREF(new_flags);
        Py_DECREF(new_show_window);
        Py_DECREF(startupinfo);
    }

    PyObject* popen = PyObject_GetAttrString(subprocess_module, "Popen");
    Py_DECREF(subprocess_module);
    PyObject* empty_args = PyTuple_Pack(1, command_list);
    PyObject* process = (popen != nullptr && empty_args != nullptr) ? PyObject_Call(popen, empty_args, kwargs) : nullptr;
    Py_XDECREF(popen);
    Py_XDECREF(empty_args);
    Py_DECREF(kwargs);
    if (process != nullptr)
    {
        return process;
    }

    if (PyErr_ExceptionMatches(PyExc_PermissionError))
    {
        PyErr_Clear();
        if (call_logger_log("e", "Couldn't start back-end: No permission to execute process.") != 0)
        {
            return nullptr;
        }
    }
    else if (PyErr_ExceptionMatches(PyExc_FileNotFoundError))
    {
        PyErr_Clear();
        PyObject* first_command = PySequence_GetItem(command_list, 0);
        if (first_command == nullptr || call_logger_log("e", "Unable to find backend executable: %s", first_command) != 0)
        {
            Py_XDECREF(first_command);
            return nullptr;
        }
        Py_DECREF(first_command);
    }
    else if (PyErr_ExceptionMatches(PyExc_BlockingIOError))
    {
        PyErr_Clear();
        if (call_logger_log("e", "Couldn't start back-end: Resource is temporarily unavailable") != 0)
        {
            return nullptr;
        }
    }
    else if (PyErr_ExceptionMatches(PyExc_OSError))
    {
        PyObject *exc_type = nullptr, *exc_value = nullptr, *exc_tb = nullptr;
        PyErr_Fetch(&exc_type, &exc_value, &exc_tb);
        PyErr_NormalizeException(&exc_type, &exc_value, &exc_tb);
        if (exc_value == nullptr || call_logger_log("e", "Couldn't start back-end: Operating system is blocking it (antivirus?): %s", exc_value) != 0)
        {
            Py_XDECREF(exc_type);
            Py_XDECREF(exc_value);
            Py_XDECREF(exc_tb);
            return nullptr;
        }
        Py_XDECREF(exc_type);
        Py_XDECREF(exc_value);
        Py_XDECREF(exc_tb);
    }
    else
    {
        return nullptr;
    }

    Py_RETURN_NONE;
}

PyObject* backend_store_output_log_thread(PyObject*, PyObject* args)
{
    PyObject* backend = nullptr;
    PyObject* handle = nullptr;
    PyObject* emit_quit_object = nullptr;
    if (!PyArg_ParseTuple(args, "OOO:backend_store_output_log_thread", &backend, &handle, &emit_quit_object))
    {
        return nullptr;
    }

    const int emit_quit = PyObject_IsTrue(emit_quit_object);
    if (emit_quit < 0)
    {
        return nullptr;
    }

    while (true)
    {
        PyObject* line = PyObject_CallMethod(handle, "readline", nullptr);
        if (line == nullptr)
        {
            PyErr_Clear();
            if (call_logger_log("w", emit_quit != 0 ? "Exception handling stdout log from backend." : "Exception handling stderr log from backend.") != 0)
            {
                return nullptr;
            }
            continue;
        }

        const int is_empty = (PyBytes_Check(line) != 0) ? (PyBytes_GET_SIZE(line) == 0) : 0;
        if (is_empty)
        {
            if (emit_quit != 0)
            {
                PyObject* backend_quit = PyObject_GetAttrString(backend, "backendQuit");
                PyObject* emit_result = backend_quit != nullptr ? PyObject_CallMethod(backend_quit, "emit", nullptr) : nullptr;
                Py_XDECREF(backend_quit);
                if (emit_result == nullptr)
                {
                    Py_DECREF(line);
                    return nullptr;
                }
                Py_DECREF(emit_result);
            }
            Py_DECREF(line);
            break;
        }

        PyObject* log_result = PyObject_CallMethod(backend, "_backendLog", "O", line);
        Py_DECREF(line);
        if (log_result == nullptr)
        {
            return nullptr;
        }
        Py_DECREF(log_result);
    }

    Py_RETURN_NONE;
}

PyObject* backend_begin_log_threads(PyObject*, PyObject* args)
{
    PyObject* backend = nullptr;
    if (!PyArg_ParseTuple(args, "O:backend_begin_log_threads", &backend))
    {
        return nullptr;
    }

    PyObject* command = PyObject_CallMethod(backend, "getEngineCommand", nullptr);
    PyObject* command_text = command != nullptr ? PyObject_Str(command) : nullptr;
    PyObject* log_line = command_text != nullptr ? PyUnicode_FromFormat("Calling engine with: %S\n", command_text) : nullptr;
    PyObject* log_line_bytes = log_line != nullptr ? PyUnicode_AsUTF8String(log_line) : nullptr;
    PyObject* log_result = log_line_bytes != nullptr ? PyObject_CallMethod(backend, "_backendLog", "O", log_line_bytes) : nullptr;
    Py_XDECREF(command);
    Py_XDECREF(command_text);
    Py_XDECREF(log_line);
    Py_XDECREF(log_line_bytes);
    if (log_result == nullptr)
    {
        return nullptr;
    }
    Py_DECREF(log_result);

    PyObject* process = PyObject_GetAttrString(backend, "_process");
    PyObject* stdout_handle = process != nullptr ? PyObject_GetAttrString(process, "stdout") : nullptr;
    PyObject* stderr_handle = process != nullptr ? PyObject_GetAttrString(process, "stderr") : nullptr;
    Py_XDECREF(process);
    if (stdout_handle == nullptr || stderr_handle == nullptr)
    {
        Py_XDECREF(stdout_handle);
        Py_XDECREF(stderr_handle);
        return nullptr;
    }

    PyObject* threading_module = PyImport_ImportModule("threading");
    PyObject* thread_type = threading_module != nullptr ? PyObject_GetAttrString(threading_module, "Thread") : nullptr;
    Py_DECREF(threading_module);
    if (thread_type == nullptr)
    {
        Py_DECREF(stdout_handle);
        Py_DECREF(stderr_handle);
        return nullptr;
    }

    PyObject* stdout_target = PyObject_GetAttrString(backend, "_storeOutputToLogThread");
    PyObject* stdout_args = PyTuple_Pack(1, stdout_handle);
    PyObject* stdout_kwargs = Py_BuildValue("{s:O,s:O}", "target", stdout_target, "args", stdout_args);
    PyObject* stdout_ctor_args = PyTuple_New(0);
    PyObject* stdout_thread = (stdout_kwargs != nullptr && stdout_ctor_args != nullptr) ? PyObject_Call(thread_type, stdout_ctor_args, stdout_kwargs) : nullptr;
    Py_XDECREF(stdout_target);
    Py_XDECREF(stdout_args);
    Py_XDECREF(stdout_kwargs);
    Py_XDECREF(stdout_ctor_args);
    if (stdout_thread == nullptr)
    {
        Py_DECREF(thread_type);
        Py_DECREF(stdout_handle);
        Py_DECREF(stderr_handle);
        return nullptr;
    }
    if (PyObject_SetAttrString(stdout_thread, "daemon", Py_True) != 0)
    {
        Py_DECREF(stdout_thread);
        Py_DECREF(thread_type);
        Py_DECREF(stdout_handle);
        Py_DECREF(stderr_handle);
        return nullptr;
    }
    PyObject* stdout_start = PyObject_CallMethod(stdout_thread, "start", nullptr);
    Py_DECREF(stdout_thread);
    if (stdout_start == nullptr)
    {
        Py_DECREF(thread_type);
        Py_DECREF(stdout_handle);
        Py_DECREF(stderr_handle);
        return nullptr;
    }
    Py_DECREF(stdout_start);

    PyObject* stderr_target = PyObject_GetAttrString(backend, "_storeStderrToLogThread");
    PyObject* stderr_args = PyTuple_Pack(1, stderr_handle);
    PyObject* stderr_kwargs = Py_BuildValue("{s:O,s:O}", "target", stderr_target, "args", stderr_args);
    PyObject* stderr_ctor_args = PyTuple_New(0);
    PyObject* stderr_thread = (stderr_kwargs != nullptr && stderr_ctor_args != nullptr) ? PyObject_Call(thread_type, stderr_ctor_args, stderr_kwargs) : nullptr;
    Py_XDECREF(stderr_target);
    Py_XDECREF(stderr_args);
    Py_XDECREF(stderr_kwargs);
    Py_XDECREF(stderr_ctor_args);
    Py_DECREF(thread_type);
    Py_DECREF(stdout_handle);
    Py_DECREF(stderr_handle);
    if (stderr_thread == nullptr)
    {
        return nullptr;
    }
    if (PyObject_SetAttrString(stderr_thread, "daemon", Py_True) != 0)
    {
        Py_DECREF(stderr_thread);
        return nullptr;
    }
    PyObject* stderr_start = PyObject_CallMethod(stderr_thread, "start", nullptr);
    Py_DECREF(stderr_thread);
    if (stderr_start == nullptr)
    {
        return nullptr;
    }
    Py_DECREF(stderr_start);

    Py_RETURN_NONE;
}

PyObject* backend_start_engine(PyObject*, PyObject* args)
{
    PyObject* backend = nullptr;
    if (!PyArg_ParseTuple(args, "O:backend_start_engine", &backend))
    {
        return nullptr;
    }

    PyObject* command = PyObject_CallMethod(backend, "getEngineCommand", nullptr);
    const int has_command = command != nullptr ? PyObject_IsTrue(command) : -1;
    if (command == nullptr || has_command < 0)
    {
        Py_XDECREF(command);
        return nullptr;
    }
    if (has_command == 0)
    {
        Py_DECREF(command);
        PyObject* create_socket_result = PyObject_CallMethod(backend, "_createSocket", nullptr);
        if (create_socket_result == nullptr)
        {
            return nullptr;
        }
        Py_DECREF(create_socket_result);
        Py_RETURN_NONE;
    }

    PyObject* flush_result = PyObject_CallMethod(backend, "_flushBackendLog", nullptr);
    if (flush_result == nullptr)
    {
        Py_DECREF(command);
        return nullptr;
    }
    Py_DECREF(flush_result);

    PyObject* terminate_old_result = PyObject_CallMethod(backend, "_ensureOldProcessIsTerminated", nullptr);
    if (terminate_old_result == nullptr)
    {
        Py_DECREF(command);
        return nullptr;
    }
    Py_DECREF(terminate_old_result);

    PyObject* process = PyObject_CallMethod(backend, "_runEngineProcess", "O", command);
    if (process == nullptr)
    {
        Py_DECREF(command);
        return nullptr;
    }
    if (process == Py_None)
    {
        Py_DECREF(process);
        Py_DECREF(command);
        Py_RETURN_NONE;
    }
    if (PyObject_SetAttrString(backend, "_process", process) != 0)
    {
        Py_DECREF(process);
        Py_DECREF(command);
        return nullptr;
    }
    Py_DECREF(process);

    PyObject* first_command = PySequence_GetItem(command, 0);
    const int started_log = first_command != nullptr ? call_logger_log("i", "Started engine process: %s", first_command) : -1;
    Py_XDECREF(first_command);
    Py_DECREF(command);
    if (started_log != 0)
    {
        return nullptr;
    }

    PyObject* begin_threads_result = PyObject_CallMethod(backend, "_beginThreads", nullptr);
    if (begin_threads_result == nullptr)
    {
        return nullptr;
    }
    Py_DECREF(begin_threads_result);
    Py_RETURN_NONE;
}

PyObject* backend_start_plugins(PyObject*, PyObject* args)
{
    PyObject* backend = nullptr;
    if (!PyArg_ParseTuple(args, "O:backend_start_plugins", &backend))
    {
        return nullptr;
    }

    PyObject* app_class = import_attr("cura.CuraApplication", "CuraApplication");
    PyObject* app = app_class != nullptr ? PyObject_CallMethod(app_class, "getInstance", nullptr) : nullptr;
    PyObject* backend_plugins = app != nullptr ? PyObject_CallMethod(app, "getBackendPlugins", nullptr) : nullptr;
    Py_XDECREF(app_class);
    Py_XDECREF(app);
    if (backend_plugins == nullptr)
    {
        return nullptr;
    }

    PyObject* stop_result = PyObject_CallMethod(backend, "stopPlugins", nullptr);
    if (stop_result == nullptr)
    {
        Py_DECREF(backend_plugins);
        return nullptr;
    }
    Py_DECREF(stop_result);

    PyObject* plugin_sequence = PySequence_Fast(backend_plugins, "backend plugins must be a sequence");
    Py_DECREF(backend_plugins);
    if (plugin_sequence == nullptr)
    {
        return nullptr;
    }

    const Py_ssize_t plugin_count = PySequence_Fast_GET_SIZE(plugin_sequence);
    for (Py_ssize_t plugin_index = 0; plugin_index < plugin_count; ++plugin_index)
    {
        PyObject* backend_plugin = PySequence_Fast_GET_ITEM(plugin_sequence, plugin_index);
        PyObject* port_object = PyObject_CallMethod(backend_plugin, "getPort", nullptr);
        const long port = port_object != nullptr ? PyLong_AsLong(port_object) : 0;
        Py_XDECREF(port_object);
        if (port < 1)
        {
            PyObject* set_port_result = PyObject_CallMethod(backend_plugin, "setAvailablePort", nullptr);
            if (set_port_result == nullptr)
            {
                Py_DECREF(plugin_sequence);
                return nullptr;
            }
            Py_DECREF(set_port_result);
        }
        PyObject* start_result = PyObject_CallMethod(backend_plugin, "start", nullptr);
        if (start_result == nullptr)
        {
            Py_DECREF(plugin_sequence);
            return nullptr;
        }
        Py_DECREF(start_result);
    }

    Py_DECREF(plugin_sequence);
    Py_RETURN_NONE;
}

PyObject* backend_stop_plugins(PyObject*, PyObject* args)
{
    PyObject* backend = nullptr;
    if (!PyArg_ParseTuple(args, "O:backend_stop_plugins", &backend))
    {
        return nullptr;
    }

    PyObject* app_class = import_attr("cura.CuraApplication", "CuraApplication");
    PyObject* app = app_class != nullptr ? PyObject_CallMethod(app_class, "getInstance", nullptr) : nullptr;
    PyObject* backend_plugins = app != nullptr ? PyObject_CallMethod(app, "getBackendPlugins", nullptr) : nullptr;
    Py_XDECREF(app_class);
    Py_XDECREF(app);
    if (backend_plugins == nullptr)
    {
        return nullptr;
    }

    PyObject* plugin_sequence = PySequence_Fast(backend_plugins, "backend plugins must be a sequence");
    Py_DECREF(backend_plugins);
    if (plugin_sequence == nullptr)
    {
        return nullptr;
    }

    const Py_ssize_t plugin_count = PySequence_Fast_GET_SIZE(plugin_sequence);
    for (Py_ssize_t plugin_index = 0; plugin_index < plugin_count; ++plugin_index)
    {
        PyObject* backend_plugin = PySequence_Fast_GET_ITEM(plugin_sequence, plugin_index);
        PyObject* is_running_object = PyObject_CallMethod(backend_plugin, "isRunning", nullptr);
        const int is_running = is_running_object != nullptr ? PyObject_IsTrue(is_running_object) : 0;
        Py_XDECREF(is_running_object);
        if (is_running < 0)
        {
            Py_DECREF(plugin_sequence);
            return nullptr;
        }
        if (is_running != 0)
        {
            PyObject* stop_result = PyObject_CallMethod(backend_plugin, "stop", nullptr);
            if (stop_result == nullptr)
            {
                Py_DECREF(plugin_sequence);
                return nullptr;
            }
            Py_DECREF(stop_result);
        }
    }

    Py_DECREF(plugin_sequence);
    Py_RETURN_NONE;
}

PyObject* backend_terminate(PyObject*, PyObject* args)
{
    PyObject* backend = nullptr;
    if (!PyArg_ParseTuple(args, "O:backend_terminate", &backend))
    {
        return nullptr;
    }

    if (PyObject_SetAttrString(backend, "_slicing", Py_False) != 0)
    {
        return nullptr;
    }

    PyObject* empty_layers = PyList_New(0);
    if (empty_layers == nullptr || PyObject_SetAttrString(backend, "_stored_layer_data", empty_layers) != 0)
    {
        Py_XDECREF(empty_layers);
        return nullptr;
    }
    Py_DECREF(empty_layers);

    PyObject* optimized_layers = PyObject_GetAttrString(backend, "_stored_optimized_layer_data");
    PyObject* start_slice_job_build_plate = PyObject_GetAttrString(backend, "_start_slice_job_build_plate");
    if (optimized_layers == nullptr || start_slice_job_build_plate == nullptr)
    {
        Py_XDECREF(optimized_layers);
        Py_XDECREF(start_slice_job_build_plate);
        return nullptr;
    }
    if (PyDict_Check(optimized_layers) != 0 && PyDict_Contains(optimized_layers, start_slice_job_build_plate) == 1)
    {
        PyDict_DelItem(optimized_layers, start_slice_job_build_plate);
    }
    Py_DECREF(optimized_layers);

    PyObject* start_slice_job = PyObject_GetAttrString(backend, "_start_slice_job");
    if (start_slice_job == nullptr)
    {
        Py_DECREF(start_slice_job_build_plate);
        return nullptr;
    }
    if (start_slice_job != Py_None)
    {
        PyObject* cancel_result = PyObject_CallMethod(start_slice_job, "cancel", nullptr);
        if (cancel_result == nullptr)
        {
            Py_DECREF(start_slice_job);
            Py_DECREF(start_slice_job_build_plate);
            return nullptr;
        }
        Py_DECREF(cancel_result);
    }
    Py_DECREF(start_slice_job);
    Py_DECREF(start_slice_job_build_plate);

    PyObject* stop_plugins_result = PyObject_CallMethod(backend, "stopPlugins", nullptr);
    if (stop_plugins_result == nullptr)
    {
        return nullptr;
    }
    Py_DECREF(stop_plugins_result);

    PyObject* slicing_cancelled = PyObject_GetAttrString(backend, "slicingCancelled");
    PyObject* processing_progress = PyObject_GetAttrString(backend, "processingProgress");
    PyObject* cancel_emit = slicing_cancelled != nullptr ? PyObject_CallMethod(slicing_cancelled, "emit", nullptr) : nullptr;
    PyObject* progress_emit = processing_progress != nullptr ? PyObject_CallMethod(processing_progress, "emit", "i", 0) : nullptr;
    Py_XDECREF(slicing_cancelled);
    Py_XDECREF(processing_progress);
    if (cancel_emit == nullptr || progress_emit == nullptr)
    {
        Py_XDECREF(cancel_emit);
        Py_XDECREF(progress_emit);
        return nullptr;
    }
    Py_DECREF(cancel_emit);
    Py_DECREF(progress_emit);

    PyObject* app_class = import_attr("cura.CuraApplication", "CuraApplication");
    PyObject* app = app_class != nullptr ? PyObject_CallMethod(app_class, "getInstance", nullptr) : nullptr;
    Py_XDECREF(app_class);
    if (app == nullptr)
    {
        return nullptr;
    }

    PyObject* external_backend_result = PyObject_CallMethod(app, "getUseExternalBackend", nullptr);
    const int use_external_backend = external_backend_result != nullptr ? PyObject_IsTrue(external_backend_result) : -1;
    Py_XDECREF(external_backend_result);
    Py_DECREF(app);
    if (use_external_backend < 0)
    {
        return nullptr;
    }
    if (use_external_backend != 0)
    {
        Py_RETURN_NONE;
    }

    PyObject* process = PyObject_GetAttrString(backend, "_process");
    if (process == nullptr)
    {
        return nullptr;
    }
    if (process != Py_None)
    {
        PyObject* terminate_result = PyObject_CallMethod(process, "terminate", nullptr);
        if (terminate_result != nullptr)
        {
            Py_DECREF(terminate_result);
            PyObject* wait_result = PyObject_CallMethod(process, "wait", nullptr);
            if (wait_result == nullptr)
            {
                PyErr_Clear();
                Py_DECREF(process);
                Py_RETURN_NONE;
            }
            Py_DECREF(wait_result);
            if (PyObject_SetAttrString(backend, "_process", Py_None) != 0)
            {
                Py_DECREF(process);
                return nullptr;
            }
        }
        else
        {
            PyErr_Clear();
        }
    }
    Py_DECREF(process);
    Py_RETURN_NONE;
}

PyObject* backend_on_tool_operation_started(PyObject*, PyObject* args)
{
    PyObject* backend = nullptr;
    if (!PyArg_ParseTuple(args, "O:backend_on_tool_operation_started", &backend))
    {
        return nullptr;
    }

    if (PyObject_SetAttrString(backend, "_tool_active", Py_True) != 0)
    {
        return nullptr;
    }
    PyObject* disable_timer_result = PyObject_CallMethod(backend, "disableTimer", nullptr);
    if (disable_timer_result == nullptr)
    {
        return nullptr;
    }
    Py_DECREF(disable_timer_result);

    PyObject* engine_is_fresh = PyObject_GetAttrString(backend, "_engine_is_fresh");
    const int is_fresh = engine_is_fresh != nullptr ? PyObject_IsTrue(engine_is_fresh) : -1;
    Py_XDECREF(engine_is_fresh);
    if (is_fresh < 0)
    {
        return nullptr;
    }
    if (is_fresh == 0)
    {
        PyObject* terminate_result = PyObject_CallMethod(backend, "_terminate", nullptr);
        PyObject* create_socket_result = terminate_result != nullptr ? PyObject_CallMethod(backend, "_createSocket", nullptr) : nullptr;
        Py_XDECREF(terminate_result);
        if (create_socket_result == nullptr)
        {
            return nullptr;
        }
        Py_DECREF(create_socket_result);
    }

    Py_RETURN_NONE;
}

PyObject* backend_on_tool_operation_stopped(PyObject*, PyObject* args)
{
    PyObject* backend = nullptr;
    if (!PyArg_ParseTuple(args, "O:backend_on_tool_operation_stopped", &backend))
    {
        return nullptr;
    }

    if (PyObject_SetAttrString(backend, "_tool_active", Py_False) != 0)
    {
        return nullptr;
    }
    PyObject* determine_result = PyObject_CallMethod(backend, "determineAutoSlicing", nullptr);
    if (determine_result == nullptr)
    {
        return nullptr;
    }
    Py_DECREF(determine_result);

    PyObject* postponed_sources = PyObject_GetAttrString(backend, "_postponed_scene_change_sources");
    if (postponed_sources == nullptr)
    {
        return nullptr;
    }
    while (PyList_GET_SIZE(postponed_sources) > 0)
    {
        PyObject* source = PyList_GetItem(postponed_sources, 0);
        Py_INCREF(source);
        if (PySequence_DelItem(postponed_sources, 0) != 0)
        {
            Py_DECREF(source);
            Py_DECREF(postponed_sources);
            return nullptr;
        }
        PyObject* scene_change_result = PyObject_CallMethod(backend, "_onSceneChanged", "O", source);
        Py_DECREF(source);
        if (scene_change_result == nullptr)
        {
            Py_DECREF(postponed_sources);
            return nullptr;
        }
        Py_DECREF(scene_change_result);
    }
    Py_DECREF(postponed_sources);
    Py_RETURN_NONE;
}

PyObject* backend_on_quit(PyObject*, PyObject* args)
{
    PyObject* backend = nullptr;
    if (!PyArg_ParseTuple(args, "O:backend_on_quit", &backend))
    {
        return nullptr;
    }

    PyObject* restart_object = PyObject_GetAttrString(backend, "_restart");
    const int restart = restart_object != nullptr ? PyObject_IsTrue(restart_object) : -1;
    Py_XDECREF(restart_object);
    if (restart < 0)
    {
        return nullptr;
    }
    if (restart != 0)
    {
        Py_RETURN_NONE;
    }

    PyObject* process = PyObject_GetAttrString(backend, "_process");
    if (process == nullptr)
    {
        return nullptr;
    }
    if (process == Py_None)
    {
        Py_DECREF(process);
        Py_RETURN_NONE;
    }

    PyObject* return_code_object = PyObject_CallMethod(process, "wait", nullptr);
    if (return_code_object == nullptr)
    {
        Py_DECREF(process);
        return nullptr;
    }
    const long return_code = PyLong_AsLong(return_code_object);
    Py_DECREF(return_code_object);
    if (PyErr_Occurred())
    {
        Py_DECREF(process);
        return nullptr;
    }

    if (return_code != 0)
    {
        PyObject* slicing_error_message = PyObject_GetAttrString(backend, "_slicing_error_message");
        PyObject* show_result = slicing_error_message != nullptr ? PyObject_CallMethod(slicing_error_message, "show", nullptr) : nullptr;
        Py_XDECREF(slicing_error_message);
        if (show_result == nullptr)
        {
            Py_DECREF(process);
            return nullptr;
        }
        Py_DECREF(show_result);

        PyObject* backend_state = import_attr("UM.Backend.Backend", "BackendState");
        PyObject* error_state = backend_state != nullptr ? PyObject_GetAttrString(backend_state, "Error") : nullptr;
        PyObject* set_state_result = error_state != nullptr ? PyObject_CallMethod(backend, "setState", "O", error_state) : nullptr;
        Py_XDECREF(backend_state);
        Py_XDECREF(error_state);
        if (set_state_result == nullptr)
        {
            Py_DECREF(process);
            return nullptr;
        }
        Py_DECREF(set_state_result);

        PyObject* stop_slicing_result = PyObject_CallMethod(backend, "stopSlicing", nullptr);
        if (stop_slicing_result == nullptr)
        {
            Py_DECREF(process);
            return nullptr;
        }
        Py_DECREF(stop_slicing_result);
    }
    else
    {
        PyObject* stop_plugins_result = PyObject_CallMethod(backend, "stopPlugins", nullptr);
        if (stop_plugins_result == nullptr)
        {
            Py_DECREF(process);
            return nullptr;
        }
        Py_DECREF(stop_plugins_result);
    }

    Py_DECREF(process);
    if (PyObject_SetAttrString(backend, "_process", Py_None) != 0)
    {
        return nullptr;
    }
    Py_RETURN_NONE;
}

PyObject* backend_on_global_stack_changed(PyObject*, PyObject* args)
{
    PyObject* backend = nullptr;
    if (!PyArg_ParseTuple(args, "O:backend_on_global_stack_changed", &backend))
    {
        return nullptr;
    }

    PyObject* on_setting_changed = PyObject_GetAttrString(backend, "_onSettingChanged");
    PyObject* on_changed = PyObject_GetAttrString(backend, "_onChanged");
    PyObject* global_container_stack = PyObject_GetAttrString(backend, "_global_container_stack");
    if (on_setting_changed == nullptr || on_changed == nullptr || global_container_stack == nullptr)
    {
        Py_XDECREF(on_setting_changed);
        Py_XDECREF(on_changed);
        Py_XDECREF(global_container_stack);
        return nullptr;
    }

    if (global_container_stack != Py_None)
    {
        PyObject* property_changed = PyObject_GetAttrString(global_container_stack, "propertyChanged");
        PyObject* containers_changed = PyObject_GetAttrString(global_container_stack, "containersChanged");
        PyObject* disconnect_property_result = property_changed != nullptr ? PyObject_CallMethod(property_changed, "disconnect", "O", on_setting_changed) : nullptr;
        PyObject* disconnect_containers_result = containers_changed != nullptr ? PyObject_CallMethod(containers_changed, "disconnect", "O", on_changed) : nullptr;
        Py_XDECREF(property_changed);
        Py_XDECREF(containers_changed);
        if (disconnect_property_result == nullptr || disconnect_containers_result == nullptr)
        {
            Py_XDECREF(disconnect_property_result);
            Py_XDECREF(disconnect_containers_result);
            Py_DECREF(on_setting_changed);
            Py_DECREF(on_changed);
            Py_DECREF(global_container_stack);
            return nullptr;
        }
        Py_DECREF(disconnect_property_result);
        Py_DECREF(disconnect_containers_result);

        PyObject* extruder_list = PyObject_GetAttrString(global_container_stack, "extruderList");
        PyObject* extruder_sequence = extruder_list != nullptr ? PySequence_Fast(extruder_list, "extruderList must be a sequence") : nullptr;
        Py_XDECREF(extruder_list);
        if (extruder_sequence == nullptr)
        {
            Py_DECREF(on_setting_changed);
            Py_DECREF(on_changed);
            Py_DECREF(global_container_stack);
            return nullptr;
        }
        const Py_ssize_t extruder_count = PySequence_Fast_GET_SIZE(extruder_sequence);
        for (Py_ssize_t extruder_index = 0; extruder_index < extruder_count; ++extruder_index)
        {
            PyObject* extruder = PySequence_Fast_GET_ITEM(extruder_sequence, extruder_index);
            PyObject* property_changed = PyObject_GetAttrString(extruder, "propertyChanged");
            PyObject* containers_changed = PyObject_GetAttrString(extruder, "containersChanged");
            PyObject* disconnect_property_result = property_changed != nullptr ? PyObject_CallMethod(property_changed, "disconnect", "O", on_setting_changed) : nullptr;
            PyObject* disconnect_containers_result = containers_changed != nullptr ? PyObject_CallMethod(containers_changed, "disconnect", "O", on_changed) : nullptr;
            Py_XDECREF(property_changed);
            Py_XDECREF(containers_changed);
            if (disconnect_property_result == nullptr || disconnect_containers_result == nullptr)
            {
                Py_XDECREF(disconnect_property_result);
                Py_XDECREF(disconnect_containers_result);
                Py_DECREF(extruder_sequence);
                Py_DECREF(on_setting_changed);
                Py_DECREF(on_changed);
                Py_DECREF(global_container_stack);
                return nullptr;
            }
            Py_DECREF(disconnect_property_result);
            Py_DECREF(disconnect_containers_result);
        }
        Py_DECREF(extruder_sequence);
    }
    Py_DECREF(global_container_stack);

    PyObject* app_class = import_attr("cura.CuraApplication", "CuraApplication");
    PyObject* app = app_class != nullptr ? PyObject_CallMethod(app_class, "getInstance", nullptr) : nullptr;
    PyObject* machine_manager = app != nullptr ? PyObject_CallMethod(app, "getMachineManager", nullptr) : nullptr;
    PyObject* active_machine = machine_manager != nullptr ? PyObject_GetAttrString(machine_manager, "activeMachine") : nullptr;
    Py_XDECREF(app_class);
    Py_XDECREF(app);
    Py_XDECREF(machine_manager);
    if (active_machine == nullptr)
    {
        Py_DECREF(on_setting_changed);
        Py_DECREF(on_changed);
        return nullptr;
    }
    if (PyObject_SetAttrString(backend, "_global_container_stack", active_machine) != 0)
    {
        Py_DECREF(active_machine);
        Py_DECREF(on_setting_changed);
        Py_DECREF(on_changed);
        return nullptr;
    }

    if (active_machine != Py_None)
    {
        PyObject* property_changed = PyObject_GetAttrString(active_machine, "propertyChanged");
        PyObject* containers_changed = PyObject_GetAttrString(active_machine, "containersChanged");
        PyObject* connect_property_result = property_changed != nullptr ? PyObject_CallMethod(property_changed, "connect", "O", on_setting_changed) : nullptr;
        PyObject* connect_containers_result = containers_changed != nullptr ? PyObject_CallMethod(containers_changed, "connect", "O", on_changed) : nullptr;
        Py_XDECREF(property_changed);
        Py_XDECREF(containers_changed);
        if (connect_property_result == nullptr || connect_containers_result == nullptr)
        {
            Py_XDECREF(connect_property_result);
            Py_XDECREF(connect_containers_result);
            Py_DECREF(active_machine);
            Py_DECREF(on_setting_changed);
            Py_DECREF(on_changed);
            return nullptr;
        }
        Py_DECREF(connect_property_result);
        Py_DECREF(connect_containers_result);

        PyObject* extruder_list = PyObject_GetAttrString(active_machine, "extruderList");
        PyObject* extruder_sequence = extruder_list != nullptr ? PySequence_Fast(extruder_list, "extruderList must be a sequence") : nullptr;
        Py_XDECREF(extruder_list);
        if (extruder_sequence == nullptr)
        {
            Py_DECREF(active_machine);
            Py_DECREF(on_setting_changed);
            Py_DECREF(on_changed);
            return nullptr;
        }
        const Py_ssize_t extruder_count = PySequence_Fast_GET_SIZE(extruder_sequence);
        for (Py_ssize_t extruder_index = 0; extruder_index < extruder_count; ++extruder_index)
        {
            PyObject* extruder = PySequence_Fast_GET_ITEM(extruder_sequence, extruder_index);
            PyObject* property_changed = PyObject_GetAttrString(extruder, "propertyChanged");
            PyObject* containers_changed = PyObject_GetAttrString(extruder, "containersChanged");
            PyObject* connect_property_result = property_changed != nullptr ? PyObject_CallMethod(property_changed, "connect", "O", on_setting_changed) : nullptr;
            PyObject* connect_containers_result = containers_changed != nullptr ? PyObject_CallMethod(containers_changed, "connect", "O", on_changed) : nullptr;
            Py_XDECREF(property_changed);
            Py_XDECREF(containers_changed);
            if (connect_property_result == nullptr || connect_containers_result == nullptr)
            {
                Py_XDECREF(connect_property_result);
                Py_XDECREF(connect_containers_result);
                Py_DECREF(extruder_sequence);
                Py_DECREF(active_machine);
                Py_DECREF(on_setting_changed);
                Py_DECREF(on_changed);
                return nullptr;
            }
            Py_DECREF(connect_property_result);
            Py_DECREF(connect_containers_result);
        }
        Py_DECREF(extruder_sequence);

        PyObject* changed_result = PyObject_CallNoArgs(on_changed);
        if (changed_result == nullptr)
        {
            Py_DECREF(active_machine);
            Py_DECREF(on_setting_changed);
            Py_DECREF(on_changed);
            return nullptr;
        }
        Py_DECREF(changed_result);
    }

    Py_DECREF(active_machine);
    Py_DECREF(on_setting_changed);
    Py_DECREF(on_changed);
    Py_RETURN_NONE;
}

PyObject* backend_enable_timer(PyObject*, PyObject* args)
{
    PyObject* backend = nullptr;
    if (!PyArg_ParseTuple(args, "O:backend_enable_timer", &backend))
    {
        return nullptr;
    }

    PyObject* use_timer = PyObject_GetAttrString(backend, "_use_timer");
    const int timer_enabled = use_timer != nullptr ? PyObject_IsTrue(use_timer) : -1;
    Py_XDECREF(use_timer);
    if (timer_enabled < 0)
    {
        return nullptr;
    }
    if (timer_enabled == 0)
    {
        PyObject* change_timer = PyObject_GetAttrString(backend, "_change_timer");
        PyObject* timeout = change_timer != nullptr ? PyObject_GetAttrString(change_timer, "timeout") : nullptr;
        PyObject* slice_method = PyObject_GetAttrString(backend, "slice");
        PyObject* connect_result = timeout != nullptr && slice_method != nullptr ? PyObject_CallMethod(timeout, "connect", "O", slice_method) : nullptr;
        Py_XDECREF(change_timer);
        Py_XDECREF(timeout);
        Py_XDECREF(slice_method);
        if (connect_result == nullptr)
        {
            return nullptr;
        }
        Py_DECREF(connect_result);
        if (PyObject_SetAttrString(backend, "_use_timer", Py_True) != 0)
        {
            return nullptr;
        }
    }

    Py_RETURN_NONE;
}

PyObject* backend_disable_timer(PyObject*, PyObject* args)
{
    PyObject* backend = nullptr;
    if (!PyArg_ParseTuple(args, "O:backend_disable_timer", &backend))
    {
        return nullptr;
    }

    PyObject* use_timer = PyObject_GetAttrString(backend, "_use_timer");
    const int timer_enabled = use_timer != nullptr ? PyObject_IsTrue(use_timer) : -1;
    Py_XDECREF(use_timer);
    if (timer_enabled < 0)
    {
        return nullptr;
    }
    if (timer_enabled != 0)
    {
        if (PyObject_SetAttrString(backend, "_use_timer", Py_False) != 0)
        {
            return nullptr;
        }
        PyObject* change_timer = PyObject_GetAttrString(backend, "_change_timer");
        PyObject* timeout = change_timer != nullptr ? PyObject_GetAttrString(change_timer, "timeout") : nullptr;
        PyObject* slice_method = PyObject_GetAttrString(backend, "slice");
        PyObject* disconnect_result = timeout != nullptr && slice_method != nullptr ? PyObject_CallMethod(timeout, "disconnect", "O", slice_method) : nullptr;
        Py_XDECREF(change_timer);
        Py_XDECREF(timeout);
        Py_XDECREF(slice_method);
        if (disconnect_result == nullptr)
        {
            return nullptr;
        }
        Py_DECREF(disconnect_result);
    }

    Py_RETURN_NONE;
}

PyObject* backend_on_preferences_changed(PyObject*, PyObject* args)
{
    PyObject* backend = nullptr;
    const char* preference = nullptr;
    if (!PyArg_ParseTuple(args, "Os:backend_on_preferences_changed", &backend, &preference))
    {
        return nullptr;
    }

    const std::string preference_name(preference);
    if (preference_name != "general/auto_slice" &&
        preference_name != "info/send_engine_crash" &&
        preference_name != "info/anonymous_engine_crash_report")
    {
        Py_RETURN_NONE;
    }

    if (preference_name == "general/auto_slice")
    {
        PyObject* auto_slice_result = PyObject_CallMethod(backend, "determineAutoSlicing", nullptr);
        const int auto_slice = auto_slice_result != nullptr ? PyObject_IsTrue(auto_slice_result) : -1;
        Py_XDECREF(auto_slice_result);
        if (auto_slice < 0)
        {
            return nullptr;
        }
        if (auto_slice != 0)
        {
            PyObject* change_timer = PyObject_GetAttrString(backend, "_change_timer");
            PyObject* start_result = change_timer != nullptr ? PyObject_CallMethod(change_timer, "start", nullptr) : nullptr;
            Py_XDECREF(change_timer);
            if (start_result == nullptr)
            {
                return nullptr;
            }
            Py_DECREF(start_result);
        }
    }
    else if (preference_name == "info/send_engine_crash")
    {
        PyObject* app_class = import_attr("cura.CuraApplication", "CuraApplication");
        PyObject* app = app_class != nullptr ? PyObject_CallMethod(app_class, "getInstance", nullptr) : nullptr;
        PyObject* preferences = app != nullptr ? PyObject_CallMethod(app, "getPreferences", nullptr) : nullptr;
        PyObject* enabled_value = preferences != nullptr ? PyObject_CallMethod(preferences, "getValue", "s", "info/send_engine_crash") : nullptr;
        const int enabled = enabled_value != nullptr ? PyObject_IsTrue(enabled_value) : -1;
        Py_XDECREF(app_class);
        Py_XDECREF(app);
        Py_XDECREF(preferences);
        Py_XDECREF(enabled_value);
        if (enabled < 0)
        {
            return nullptr;
        }

        PyObject* os_module = PyImport_ImportModule("os");
        PyObject* env_mapping = os_module != nullptr ? PyObject_GetAttrString(os_module, "environ") : nullptr;
        Py_XDECREF(os_module);
        PyObject* sentry_value = PyUnicode_FromString(enabled != 0 ? "1" : "0");
        PyObject* env_key = PyUnicode_FromString("USE_SENTRY");
        const int set_result = env_mapping != nullptr && sentry_value != nullptr && env_key != nullptr ? PyObject_SetItem(env_mapping, env_key, sentry_value) : -1;
        Py_XDECREF(env_mapping);
        Py_XDECREF(sentry_value);
        Py_XDECREF(env_key);
        if (set_result != 0)
        {
            return nullptr;
        }
    }

    Py_RETURN_NONE;
}

PyObject* backend_tickle(PyObject*, PyObject* args)
{
    PyObject* backend = nullptr;
    if (!PyArg_ParseTuple(args, "O:backend_tickle", &backend))
    {
        return nullptr;
    }

    PyObject* use_timer = PyObject_GetAttrString(backend, "_use_timer");
    const int timer_enabled = use_timer != nullptr ? PyObject_IsTrue(use_timer) : -1;
    Py_XDECREF(use_timer);
    if (timer_enabled < 0)
    {
        return nullptr;
    }
    if (timer_enabled != 0)
    {
        PyObject* change_timer = PyObject_GetAttrString(backend, "_change_timer");
        PyObject* start_result = change_timer != nullptr ? PyObject_CallMethod(change_timer, "start", nullptr) : nullptr;
        Py_XDECREF(change_timer);
        if (start_result == nullptr)
        {
            return nullptr;
        }
        Py_DECREF(start_result);
    }

    Py_RETURN_NONE;
}

PyObject* run_process_sliced_layers_job(PyObject*, PyObject* args)
{
    PyObject* job = nullptr;
    if (!PyArg_ParseTuple(args, "O:run_process_sliced_layers_job", &job))
    {
        return nullptr;
    }

    const auto start_time = std::chrono::steady_clock::now();
    PyObject* build_plate_number = PyObject_GetAttrString(job, "_build_plate_number");
    if (build_plate_number == nullptr || call_logger_log("d", "Processing new layer for build plate %s...", build_plate_number) != 0)
    {
        Py_XDECREF(build_plate_number);
        return nullptr;
    }

    PyObject* application_type = import_attr("UM.Application", "Application");
    PyObject* application = application_type != nullptr ? PyObject_CallMethod(application_type, "getInstance", nullptr) : nullptr;
    Py_XDECREF(application_type);
    PyObject* controller = application != nullptr ? PyObject_CallMethod(application, "getController", nullptr) : nullptr;
    PyObject* view = controller != nullptr ? PyObject_CallMethod(controller, "getActiveView", nullptr) : nullptr;
    if (application == nullptr || controller == nullptr || view == nullptr)
    {
        Py_XDECREF(view);
        Py_XDECREF(controller);
        Py_XDECREF(application);
        Py_DECREF(build_plate_number);
        return nullptr;
    }

    PyObject* plugin_id = PyObject_CallMethod(view, "getPluginId", nullptr);
    PyObject* simulation_view = PyUnicode_FromString("SimulationView");
    const int is_simulation_view = (plugin_id != nullptr && simulation_view != nullptr) ? PyObject_RichCompareBool(plugin_id, simulation_view, Py_EQ) : -1;
    Py_XDECREF(plugin_id);
    Py_XDECREF(simulation_view);
    if (is_simulation_view < 0)
    {
        Py_DECREF(view);
        Py_DECREF(controller);
        Py_DECREF(application);
        Py_DECREF(build_plate_number);
        return nullptr;
    }
    if (is_simulation_view)
    {
        PyObject* reset_result = PyObject_CallMethod(view, "resetLayerData", nullptr);
        if (reset_result == nullptr || show_process_layers_progress_message(job) != 0 || yield_python_thread() != 0)
        {
            Py_XDECREF(reset_result);
            Py_DECREF(view);
            Py_DECREF(controller);
            Py_DECREF(application);
            Py_DECREF(build_plate_number);
            return nullptr;
        }
        Py_DECREF(reset_result);
        bool abort_requested = false;
        if (process_layers_abort_requested(job, &abort_requested) != 0)
        {
            Py_DECREF(view);
            Py_DECREF(controller);
            Py_DECREF(application);
            Py_DECREF(build_plate_number);
            return nullptr;
        }
        if (abort_requested)
        {
            if (hide_process_layers_progress_message(job) != 0)
            {
                Py_DECREF(view);
                Py_DECREF(controller);
                Py_DECREF(application);
                Py_DECREF(build_plate_number);
                return nullptr;
            }
            Py_DECREF(view);
            Py_DECREF(controller);
            Py_DECREF(application);
            Py_DECREF(build_plate_number);
            Py_RETURN_NONE;
        }
    }

    PyObject* active_view_changed = PyObject_GetAttrString(controller, "activeViewChanged");
    PyObject* callback = PyObject_GetAttrString(job, "_onActiveViewChanged");
    PyObject* connect_result = (active_view_changed != nullptr && callback != nullptr) ? PyObject_CallMethod(active_view_changed, "connect", "O", callback) : nullptr;
    Py_XDECREF(active_view_changed);
    Py_XDECREF(callback);
    if (connect_result == nullptr)
    {
        Py_DECREF(view);
        Py_DECREF(controller);
        Py_DECREF(application);
        Py_DECREF(build_plate_number);
        return nullptr;
    }
    Py_DECREF(connect_result);
    Py_DECREF(view);
    Py_DECREF(controller);

    PyObject* cura_scene_node_type = import_attr("cura.Scene.CuraSceneNode", "CuraSceneNode");
    PyObject* build_plate_decorator_type = import_attr("cura.Scene.BuildPlateDecorator", "BuildPlateDecorator");
    PyObject* kwargs = PyDict_New();
    PyObject* new_node = nullptr;
    PyObject* decorator = nullptr;
    if (cura_scene_node_type == nullptr || build_plate_decorator_type == nullptr || kwargs == nullptr ||
        PyDict_SetItemString(kwargs, "no_setting_override", Py_True) != 0)
    {
        Py_XDECREF(cura_scene_node_type);
        Py_XDECREF(build_plate_decorator_type);
        Py_XDECREF(kwargs);
        Py_DECREF(application);
        Py_DECREF(build_plate_number);
        return nullptr;
    }
    PyObject* new_node_args = PyTuple_New(0);
    new_node = (new_node_args != nullptr) ? PyObject_Call(cura_scene_node_type, new_node_args, kwargs) : nullptr;
    Py_XDECREF(new_node_args);
    decorator = new_node != nullptr ? PyObject_CallFunctionObjArgs(build_plate_decorator_type, build_plate_number, nullptr) : nullptr;
    Py_DECREF(cura_scene_node_type);
    Py_DECREF(build_plate_decorator_type);
    Py_DECREF(kwargs);
    if (new_node == nullptr || decorator == nullptr)
    {
        Py_XDECREF(new_node);
        Py_XDECREF(decorator);
        Py_DECREF(application);
        Py_DECREF(build_plate_number);
        return nullptr;
    }
    PyObject* add_decorator_result = PyObject_CallMethod(new_node, "addDecorator", "O", decorator);
    Py_DECREF(decorator);
    if (add_decorator_result == nullptr)
    {
        Py_DECREF(new_node);
        Py_DECREF(application);
        Py_DECREF(build_plate_number);
        return nullptr;
    }
    Py_DECREF(add_decorator_result);

    PyObject* gc_module = PyImport_ImportModule("gc");
    PyObject* collect_result = gc_module != nullptr ? PyObject_CallMethod(gc_module, "collect", nullptr) : nullptr;
    Py_XDECREF(gc_module);
    if (collect_result == nullptr)
    {
        Py_DECREF(new_node);
        Py_DECREF(application);
        Py_DECREF(build_plate_number);
        return nullptr;
    }
    Py_DECREF(collect_result);

    PyObject* mesh_type = import_attr("UM.Mesh.MeshData", "MeshData");
    PyObject* mesh = mesh_type != nullptr ? PyObject_CallObject(mesh_type, nullptr) : nullptr;
    Py_XDECREF(mesh_type);
    PyObject* layer_data_builder_type = import_attr("cura.LayerDataBuilder", "LayerDataBuilder");
    PyObject* layer_data = layer_data_builder_type != nullptr ? PyObject_CallObject(layer_data_builder_type, nullptr) : nullptr;
    Py_XDECREF(layer_data_builder_type);
    PyObject* layers = PyObject_GetAttrString(job, "_layers");
    PyObject* layer_sequence = layers != nullptr ? PySequence_Fast(layers, "_layers must be a sequence") : nullptr;
    if (mesh == nullptr || layer_data == nullptr || layer_sequence == nullptr)
    {
        Py_XDECREF(mesh);
        Py_XDECREF(layer_data);
        Py_XDECREF(layer_sequence);
        Py_XDECREF(layers);
        Py_DECREF(new_node);
        Py_DECREF(application);
        Py_DECREF(build_plate_number);
        return nullptr;
    }

    const Py_ssize_t layer_count = PySequence_Fast_GET_SIZE(layer_sequence);
    long min_layer_number = std::numeric_limits<long>::max();
    long negative_layers = 0;
    for (Py_ssize_t layer_index = 0; layer_index < layer_count; ++layer_index)
    {
        PyObject* layer = PySequence_Fast_GET_ITEM(layer_sequence, layer_index);
        PyObject* segment_count_object = PyObject_CallMethod(layer, "repeatedMessageCount", "s", "path_segment");
        const long segment_count = segment_count_object != nullptr ? PyLong_AsLong(segment_count_object) : -1;
        Py_XDECREF(segment_count_object);
        if (segment_count < 0)
        {
            Py_DECREF(mesh);
            Py_DECREF(layer_data);
            Py_DECREF(layer_sequence);
            Py_DECREF(layers);
            Py_DECREF(new_node);
            Py_DECREF(application);
            Py_DECREF(build_plate_number);
            return nullptr;
        }
        if (segment_count > 0)
        {
            PyObject* id_object = PyObject_GetAttrString(layer, "id");
            const long layer_id = id_object != nullptr ? PyLong_AsLong(id_object) : 0;
            Py_XDECREF(id_object);
            if (PyErr_Occurred())
            {
                Py_DECREF(mesh);
                Py_DECREF(layer_data);
                Py_DECREF(layer_sequence);
                Py_DECREF(layers);
                Py_DECREF(new_node);
                Py_DECREF(application);
                Py_DECREF(build_plate_number);
                return nullptr;
            }
            min_layer_number = std::min(min_layer_number, layer_id);
            if (layer_id < 0)
            {
                ++negative_layers;
            }
        }
    }

    PyObject* layer_polygon_type = import_attr("cura.LayerPolygon", "LayerPolygon");
    if (layer_polygon_type == nullptr)
    {
        Py_DECREF(mesh);
        Py_DECREF(layer_data);
        Py_DECREF(layer_sequence);
        Py_DECREF(layers);
        Py_DECREF(new_node);
        Py_DECREF(application);
        Py_DECREF(build_plate_number);
        return nullptr;
    }

    long current_layer = 0;
    for (Py_ssize_t layer_index = 0; layer_index < layer_count; ++layer_index)
    {
        PyObject* layer = PySequence_Fast_GET_ITEM(layer_sequence, layer_index);
        PyObject* id_object = PyObject_GetAttrString(layer, "id");
        const long layer_id = id_object != nullptr ? PyLong_AsLong(id_object) : 0;
        Py_XDECREF(id_object);
        if (PyErr_Occurred())
        {
            Py_DECREF(layer_polygon_type);
            Py_DECREF(mesh);
            Py_DECREF(layer_data);
            Py_DECREF(layer_sequence);
            Py_DECREF(layers);
            Py_DECREF(new_node);
            Py_DECREF(application);
            Py_DECREF(build_plate_number);
            return nullptr;
        }
        if (layer_id < min_layer_number)
        {
            continue;
        }

        long abs_layer_number = layer_id - min_layer_number;
        if (layer_id >= 0 && negative_layers != 0)
        {
            abs_layer_number += (min_layer_number + negative_layers);
        }
        PyObject* abs_layer_number_object = PyLong_FromLong(abs_layer_number);
        PyObject* add_layer_result = abs_layer_number_object != nullptr ? PyObject_CallMethod(layer_data, "addLayer", "O", abs_layer_number_object) : nullptr;
        PyObject* this_layer = add_layer_result != nullptr ? PyObject_CallMethod(layer_data, "getLayer", "O", abs_layer_number_object) : nullptr;
        PyObject* height_object = PyObject_GetAttrString(layer, "height");
        PyObject* thickness_object = PyObject_GetAttrString(layer, "thickness");
        PyObject* set_height_result = (abs_layer_number_object != nullptr && height_object != nullptr) ? PyObject_CallMethod(layer_data, "setLayerHeight", "OO", abs_layer_number_object, height_object) : nullptr;
        PyObject* set_thickness_result = (abs_layer_number_object != nullptr && thickness_object != nullptr) ? PyObject_CallMethod(layer_data, "setLayerThickness", "OO", abs_layer_number_object, thickness_object) : nullptr;
        const double layer_height = height_object != nullptr ? PyFloat_AsDouble(height_object) : 0.0;
        Py_XDECREF(add_layer_result);
        Py_XDECREF(height_object);
        Py_XDECREF(thickness_object);
        Py_XDECREF(set_height_result);
        Py_XDECREF(set_thickness_result);
        Py_XDECREF(abs_layer_number_object);
        if (this_layer == nullptr || PyErr_Occurred())
        {
            Py_XDECREF(this_layer);
            Py_DECREF(layer_polygon_type);
            Py_DECREF(mesh);
            Py_DECREF(layer_data);
            Py_DECREF(layer_sequence);
            Py_DECREF(layers);
            Py_DECREF(new_node);
            Py_DECREF(application);
            Py_DECREF(build_plate_number);
            return nullptr;
        }

        PyObject* segment_count_object = PyObject_CallMethod(layer, "repeatedMessageCount", "s", "path_segment");
        const long segment_count = segment_count_object != nullptr ? PyLong_AsLong(segment_count_object) : -1;
        Py_XDECREF(segment_count_object);
        if (segment_count < 0)
        {
            Py_DECREF(this_layer);
            Py_DECREF(layer_polygon_type);
            Py_DECREF(mesh);
            Py_DECREF(layer_data);
            Py_DECREF(layer_sequence);
            Py_DECREF(layers);
            Py_DECREF(new_node);
            Py_DECREF(application);
            Py_DECREF(build_plate_number);
            return nullptr;
        }

        for (long segment_index = 0; segment_index < segment_count; ++segment_index)
        {
            PyObject* polygon = PyObject_CallMethod(layer, "getRepeatedMessage", "sl", "path_segment", segment_index);
            if (polygon == nullptr)
            {
                Py_DECREF(this_layer);
                Py_DECREF(layer_polygon_type);
                Py_DECREF(mesh);
                Py_DECREF(layer_data);
                Py_DECREF(layer_sequence);
                Py_DECREF(layers);
                Py_DECREF(new_node);
                Py_DECREF(application);
                Py_DECREF(build_plate_number);
                return nullptr;
            }

            PyObject* extruder = PyObject_GetAttrString(polygon, "extruder");
            PyObject* line_type_buffer = PyObject_GetAttrString(polygon, "line_type");
            PyObject* points_buffer = PyObject_GetAttrString(polygon, "points");
            PyObject* line_width_buffer = PyObject_GetAttrString(polygon, "line_width");
            PyObject* line_thickness_buffer = PyObject_GetAttrString(polygon, "line_thickness");
            PyObject* line_feedrate_buffer = PyObject_GetAttrString(polygon, "line_feedrate");
            PyObject* point_type_object = PyObject_GetAttrString(polygon, "point_type");
            const long point_type = point_type_object != nullptr ? PyLong_AsLong(point_type_object) : -1;
            Py_XDECREF(point_type_object);
            if (extruder == nullptr || line_type_buffer == nullptr || points_buffer == nullptr || line_width_buffer == nullptr ||
                line_thickness_buffer == nullptr || line_feedrate_buffer == nullptr || PyErr_Occurred())
            {
                Py_XDECREF(extruder);
                Py_XDECREF(line_type_buffer);
                Py_XDECREF(points_buffer);
                Py_XDECREF(line_width_buffer);
                Py_XDECREF(line_thickness_buffer);
                Py_XDECREF(line_feedrate_buffer);
                Py_DECREF(polygon);
                Py_DECREF(this_layer);
                Py_DECREF(layer_polygon_type);
                Py_DECREF(mesh);
                Py_DECREF(layer_data);
                Py_DECREF(layer_sequence);
                Py_DECREF(layers);
                Py_DECREF(new_node);
                Py_DECREF(application);
                Py_DECREF(build_plate_number);
                return nullptr;
            }

            Py_buffer line_type_view;
            if (PyObject_GetBuffer(line_type_buffer, &line_type_view, PyBUF_CONTIG_RO) != 0)
            {
                Py_DECREF(extruder);
                Py_DECREF(line_type_buffer);
                Py_DECREF(points_buffer);
                Py_DECREF(line_width_buffer);
                Py_DECREF(line_thickness_buffer);
                Py_DECREF(line_feedrate_buffer);
                Py_DECREF(polygon);
                Py_DECREF(this_layer);
                Py_DECREF(layer_polygon_type);
                Py_DECREF(mesh);
                Py_DECREF(layer_data);
                Py_DECREF(layer_sequence);
                Py_DECREF(layers);
                Py_DECREF(new_node);
                Py_DECREF(application);
                Py_DECREF(build_plate_number);
                return nullptr;
            }
            const npy_intp line_type_count = static_cast<npy_intp>(line_type_view.len);
            PyBuffer_Release(&line_type_view);
            PyObject* line_types = create_uint8_array_from_buffer(line_type_buffer, line_type_count);

            Py_buffer line_width_view;
            if (PyObject_GetBuffer(line_width_buffer, &line_width_view, PyBUF_CONTIG_RO) != 0)
            {
                Py_DECREF(extruder);
                Py_DECREF(line_type_buffer);
                Py_DECREF(points_buffer);
                Py_DECREF(line_width_buffer);
                Py_DECREF(line_thickness_buffer);
                Py_DECREF(line_feedrate_buffer);
                Py_DECREF(polygon);
                Py_DECREF(this_layer);
                Py_DECREF(layer_polygon_type);
                Py_DECREF(mesh);
                Py_DECREF(layer_data);
                Py_DECREF(layer_sequence);
                Py_DECREF(layers);
                Py_DECREF(new_node);
                Py_DECREF(application);
                Py_DECREF(build_plate_number);
                return nullptr;
            }
            const npy_intp line_width_count = static_cast<npy_intp>(line_width_view.len / static_cast<Py_ssize_t>(sizeof(float)));
            PyBuffer_Release(&line_width_view);
            PyObject* line_widths = create_float32_array_from_buffer(line_width_buffer, line_width_count, 1);
            PyObject* line_thicknesses = create_float32_array_from_buffer(line_thickness_buffer, line_width_count, 1);
            PyObject* line_feedrates = create_float32_array_from_buffer(line_feedrate_buffer, line_width_count, 1);
            PyObject* new_points = create_points_array_from_buffer(points_buffer, point_type, layer_height);
            Py_DECREF(line_type_buffer);
            Py_DECREF(points_buffer);
            Py_DECREF(line_width_buffer);
            Py_DECREF(line_thickness_buffer);
            Py_DECREF(line_feedrate_buffer);
            if (line_types == nullptr || line_widths == nullptr || line_thicknesses == nullptr || line_feedrates == nullptr || new_points == nullptr)
            {
                Py_DECREF(extruder);
                Py_XDECREF(line_types);
                Py_XDECREF(line_widths);
                Py_XDECREF(line_thicknesses);
                Py_XDECREF(line_feedrates);
                Py_XDECREF(new_points);
                Py_DECREF(polygon);
                Py_DECREF(this_layer);
                Py_DECREF(layer_polygon_type);
                Py_DECREF(mesh);
                Py_DECREF(layer_data);
                Py_DECREF(layer_sequence);
                Py_DECREF(layers);
                Py_DECREF(new_node);
                Py_DECREF(application);
                Py_DECREF(build_plate_number);
                return nullptr;
            }

            PyObject* layer_polygon = PyObject_CallFunctionObjArgs(layer_polygon_type, extruder, line_types, new_points, line_widths, line_thicknesses, line_feedrates, nullptr);
            Py_DECREF(extruder);
            Py_DECREF(line_types);
            Py_DECREF(new_points);
            Py_DECREF(line_widths);
            Py_DECREF(line_thicknesses);
            Py_DECREF(line_feedrates);
            Py_DECREF(polygon);
            if (layer_polygon == nullptr)
            {
                Py_DECREF(this_layer);
                Py_DECREF(layer_polygon_type);
                Py_DECREF(mesh);
                Py_DECREF(layer_data);
                Py_DECREF(layer_sequence);
                Py_DECREF(layers);
                Py_DECREF(new_node);
                Py_DECREF(application);
                Py_DECREF(build_plate_number);
                return nullptr;
            }

            PyObject* build_cache_result = PyObject_CallMethod(layer_polygon, "buildCache", nullptr);
            const int append_result = build_cache_result != nullptr ? append_polygon_to_layer(this_layer, layer_polygon) : -1;
            Py_XDECREF(build_cache_result);
            Py_DECREF(layer_polygon);
            if (append_result != 0 || yield_python_thread() != 0)
            {
                Py_DECREF(this_layer);
                Py_DECREF(layer_polygon_type);
                Py_DECREF(mesh);
                Py_DECREF(layer_data);
                Py_DECREF(layer_sequence);
                Py_DECREF(layers);
                Py_DECREF(new_node);
                Py_DECREF(application);
                Py_DECREF(build_plate_number);
                return nullptr;
            }
        }
        Py_DECREF(this_layer);
        if (yield_python_thread() != 0)
        {
            Py_DECREF(layer_polygon_type);
            Py_DECREF(mesh);
            Py_DECREF(layer_data);
            Py_DECREF(layer_sequence);
            Py_DECREF(layers);
            Py_DECREF(new_node);
            Py_DECREF(application);
            Py_DECREF(build_plate_number);
            return nullptr;
        }

        ++current_layer;
        const double progress = layer_count > 0 ? (static_cast<double>(current_layer) / static_cast<double>(layer_count)) * 99.0 : 99.0;
        bool abort_requested = false;
        if (process_layers_abort_requested(job, &abort_requested) != 0)
        {
            Py_DECREF(layer_polygon_type);
            Py_DECREF(mesh);
            Py_DECREF(layer_data);
            Py_DECREF(layer_sequence);
            Py_DECREF(layers);
            Py_DECREF(new_node);
            Py_DECREF(application);
            Py_DECREF(build_plate_number);
            return nullptr;
        }
        if (abort_requested)
        {
            Py_DECREF(layer_polygon_type);
            Py_DECREF(mesh);
            Py_DECREF(layer_data);
            Py_DECREF(layer_sequence);
            Py_DECREF(layers);
            Py_DECREF(new_node);
            Py_DECREF(application);
            Py_DECREF(build_plate_number);
            if (hide_process_layers_progress_message(job) != 0)
            {
                return nullptr;
            }
            Py_RETURN_NONE;
        }
        if (set_process_layers_progress(job, progress) != 0)
        {
            Py_DECREF(layer_polygon_type);
            Py_DECREF(mesh);
            Py_DECREF(layer_data);
            Py_DECREF(layer_sequence);
            Py_DECREF(layers);
            Py_DECREF(new_node);
            Py_DECREF(application);
            Py_DECREF(build_plate_number);
            return nullptr;
        }
    }
    Py_DECREF(layer_polygon_type);

    PyObject* global_container_stack = PyObject_CallMethod(application, "getGlobalContainerStack", nullptr);
    PyObject* extruder_manager_type = import_attr("cura.Settings.ExtruderManager", "ExtruderManager");
    PyObject* extruder_manager = extruder_manager_type != nullptr ? PyObject_CallMethod(extruder_manager_type, "getInstance", nullptr) : nullptr;
    Py_XDECREF(extruder_manager_type);
    PyObject* active_extruders = extruder_manager != nullptr ? PyObject_CallMethod(extruder_manager, "getActiveExtruderStacks", nullptr) : nullptr;
    Py_XDECREF(extruder_manager);
    PyObject* extruder_sequence = active_extruders != nullptr ? PySequence_Fast(active_extruders, "active extruders must be a sequence") : nullptr;
    Py_XDECREF(active_extruders);
    if (global_container_stack == nullptr || extruder_sequence == nullptr)
    {
        Py_XDECREF(global_container_stack);
        Py_XDECREF(extruder_sequence);
        Py_DECREF(mesh);
        Py_DECREF(layer_data);
        Py_DECREF(layer_sequence);
        Py_DECREF(layers);
        Py_DECREF(new_node);
        Py_DECREF(application);
        Py_DECREF(build_plate_number);
        return nullptr;
    }

    const Py_ssize_t extruder_count = PySequence_Fast_GET_SIZE(extruder_sequence);
    npy_intp color_dims[2] = { std::max<Py_ssize_t>(1, extruder_count), 4 };
    PyObject* material_color_map = PyArray_ZEROS(2, color_dims, NPY_FLOAT32, 0);
    if (material_color_map == nullptr)
    {
        Py_DECREF(global_container_stack);
        Py_DECREF(extruder_sequence);
        Py_DECREF(mesh);
        Py_DECREF(layer_data);
        Py_DECREF(layer_sequence);
        Py_DECREF(layers);
        Py_DECREF(new_node);
        Py_DECREF(application);
        Py_DECREF(build_plate_number);
        return nullptr;
    }
    auto* colors = reinterpret_cast<float*>(PyArray_DATA(reinterpret_cast<PyArrayObject*>(material_color_map)));

    PyObject* extruders_model_type = import_attr("cura.Machines.Models.ExtrudersModel", "ExtrudersModel");
    PyObject* default_colors = extruders_model_type != nullptr ? PyObject_GetAttrString(extruders_model_type, "defaultColors") : nullptr;
    Py_XDECREF(extruders_model_type);

    if (extruder_count > 0)
    {
        for (Py_ssize_t extruder_index = 0; extruder_index < extruder_count; ++extruder_index)
        {
            PyObject* extruder = PySequence_Fast_GET_ITEM(extruder_sequence, extruder_index);
            PyObject* position_value = PyObject_CallMethod(extruder, "getMetaDataEntry", "ss", "position", "0");
            const long position = position_value != nullptr ? PyLong_AsLong(position_value) : 0;
            Py_XDECREF(position_value);
            if (PyErr_Occurred() || position < 0 || position >= color_dims[0])
            {
                Py_XDECREF(default_colors);
                Py_DECREF(material_color_map);
                Py_DECREF(global_container_stack);
                Py_DECREF(extruder_sequence);
                Py_DECREF(mesh);
                Py_DECREF(layer_data);
                Py_DECREF(layer_sequence);
                Py_DECREF(layers);
                Py_DECREF(new_node);
                Py_DECREF(application);
                Py_DECREF(build_plate_number);
                return nullptr;
            }
            std::string default_color = "#e0e000";
            if (default_colors != nullptr && PySequence_Check(default_colors) && position < PySequence_Size(default_colors))
            {
                PyObject* default_color_value = PySequence_GetItem(default_colors, position);
                if (default_color_value != nullptr)
                {
                    default_color = as_string(default_color_value);
                    Py_DECREF(default_color_value);
                }
            }
            PyObject* material = PyObject_GetAttrString(extruder, "material");
            PyObject* color_code_value = material != nullptr ? PyObject_CallMethod(material, "getMetaDataEntry", "ss", "color_code", default_color.c_str()) : nullptr;
            Py_XDECREF(material);
            const std::array<float, 4> rgba = color_code_value != nullptr ? color_code_to_rgba(as_string(color_code_value)) : std::array<float, 4>{0.0f, 0.0f, 0.0f, 1.0f};
            Py_XDECREF(color_code_value);
            colors[position * 4] = rgba[0];
            colors[position * 4 + 1] = rgba[1];
            colors[position * 4 + 2] = rgba[2];
            colors[position * 4 + 3] = rgba[3];
        }
    }
    else
    {
        PyObject* material = global_container_stack != Py_None ? PyObject_GetAttrString(global_container_stack, "material") : nullptr;
        PyObject* color_code_value = material != nullptr ? PyObject_CallMethod(material, "getMetaDataEntry", "ss", "color_code", "#e0e000") : nullptr;
        Py_XDECREF(material);
        const std::array<float, 4> rgba = color_code_value != nullptr ? color_code_to_rgba(as_string(color_code_value)) : std::array<float, 4>{0.0f, 0.0f, 0.0f, 1.0f};
        Py_XDECREF(color_code_value);
        colors[0] = rgba[0];
        colors[1] = rgba[1];
        colors[2] = rgba[2];
        colors[3] = rgba[3];
    }
    Py_XDECREF(default_colors);
    Py_DECREF(global_container_stack);
    Py_DECREF(extruder_sequence);

    PyObject* open_gl_context_type = import_attr("UM.View.GL.OpenGLContext", "OpenGLContext");
    PyObject* is_legacy_result = open_gl_context_type != nullptr ? PyObject_CallMethod(open_gl_context_type, "isLegacyOpenGL", nullptr) : nullptr;
    Py_XDECREF(open_gl_context_type);
    const int is_legacy = is_legacy_result != nullptr ? PyObject_IsTrue(is_legacy_result) : -1;
    Py_XDECREF(is_legacy_result);
    PyObject* preferences = PyObject_CallMethod(application, "getPreferences", nullptr);
    PyObject* compatibility_mode = preferences != nullptr ? PyObject_CallMethod(preferences, "getValue", "s", "view/force_layer_view_compatibility_mode") : nullptr;
    Py_XDECREF(preferences);
    const int compatibility_mode_enabled = compatibility_mode != nullptr ? PyObject_IsTrue(compatibility_mode) : -1;
    Py_XDECREF(compatibility_mode);
    if (is_legacy < 0 || compatibility_mode_enabled < 0)
    {
        Py_DECREF(material_color_map);
        Py_DECREF(mesh);
        Py_DECREF(layer_data);
        Py_DECREF(layer_sequence);
        Py_DECREF(layers);
        Py_DECREF(new_node);
        Py_DECREF(application);
        Py_DECREF(build_plate_number);
        return nullptr;
    }
    const double line_type_brightness = (is_legacy || compatibility_mode_enabled) ? 0.5 : 1.0;
    PyObject* layer_mesh = PyObject_CallMethod(layer_data, "build", "Od", material_color_map, line_type_brightness);
    Py_DECREF(material_color_map);
    if (layer_mesh == nullptr)
    {
        Py_DECREF(mesh);
        Py_DECREF(layer_data);
        Py_DECREF(layer_sequence);
        Py_DECREF(layers);
        Py_DECREF(new_node);
        Py_DECREF(application);
        Py_DECREF(build_plate_number);
        return nullptr;
    }

    bool abort_requested = false;
    if (process_layers_abort_requested(job, &abort_requested) != 0)
    {
        Py_DECREF(layer_mesh);
        Py_DECREF(mesh);
        Py_DECREF(layer_data);
        Py_DECREF(layer_sequence);
        Py_DECREF(layers);
        Py_DECREF(new_node);
        Py_DECREF(application);
        Py_DECREF(build_plate_number);
        return nullptr;
    }
    if (abort_requested)
    {
        Py_DECREF(layer_mesh);
        Py_DECREF(mesh);
        Py_DECREF(layer_data);
        Py_DECREF(layer_sequence);
        Py_DECREF(layers);
        Py_DECREF(new_node);
        Py_DECREF(application);
        Py_DECREF(build_plate_number);
        if (hide_process_layers_progress_message(job) != 0)
        {
            return nullptr;
        }
        Py_RETURN_NONE;
    }

    PyObject* layer_data_decorator_type = import_attr("cura.LayerDataDecorator", "LayerDataDecorator");
    PyObject* layer_data_decorator = layer_data_decorator_type != nullptr ? PyObject_CallObject(layer_data_decorator_type, nullptr) : nullptr;
    Py_XDECREF(layer_data_decorator_type);
    PyObject* set_layer_data_result = layer_data_decorator != nullptr ? PyObject_CallMethod(layer_data_decorator, "setLayerData", "O", layer_mesh) : nullptr;
    Py_DECREF(layer_mesh);
    PyObject* add_layer_decorator_result = set_layer_data_result != nullptr ? PyObject_CallMethod(new_node, "addDecorator", "O", layer_data_decorator) : nullptr;
    Py_XDECREF(set_layer_data_result);
    Py_XDECREF(layer_data_decorator);
    PyObject* set_mesh_result = add_layer_decorator_result != nullptr ? PyObject_CallMethod(new_node, "setMeshData", "O", mesh) : nullptr;
    Py_DECREF(mesh);
    Py_XDECREF(add_layer_decorator_result);
    if (set_mesh_result == nullptr)
    {
        Py_DECREF(layer_data);
        Py_DECREF(layer_sequence);
        Py_DECREF(layers);
        Py_DECREF(new_node);
        Py_DECREF(application);
        Py_DECREF(build_plate_number);
        return nullptr;
    }
    Py_DECREF(set_mesh_result);

    PyObject* build_volume = PyObject_CallMethod(application, "getBuildVolume", nullptr);
    PyObject* set_parent_result = build_volume != nullptr ? PyObject_CallMethod(new_node, "setParent", "O", build_volume) : nullptr;
    Py_XDECREF(build_volume);
    if (set_parent_result == nullptr)
    {
        Py_DECREF(layer_data);
        Py_DECREF(layer_sequence);
        Py_DECREF(layers);
        Py_DECREF(new_node);
        Py_DECREF(application);
        Py_DECREF(build_plate_number);
        return nullptr;
    }
    Py_DECREF(set_parent_result);

    PyObject* settings = PyObject_CallMethod(application, "getGlobalContainerStack", nullptr);
    PyObject* center_is_zero = settings != nullptr ? PyObject_CallMethod(settings, "getProperty", "ss", "machine_center_is_zero", "value") : nullptr;
    const int machine_center_is_zero = center_is_zero != nullptr ? PyObject_IsTrue(center_is_zero) : -1;
    Py_XDECREF(center_is_zero);
    if (machine_center_is_zero < 0)
    {
        Py_XDECREF(settings);
        Py_DECREF(layer_data);
        Py_DECREF(layer_sequence);
        Py_DECREF(layers);
        Py_DECREF(new_node);
        Py_DECREF(application);
        Py_DECREF(build_plate_number);
        return nullptr;
    }
    if (!machine_center_is_zero)
    {
        PyObject* machine_width = PyObject_CallMethod(settings, "getProperty", "ss", "machine_width", "value");
        PyObject* machine_depth = PyObject_CallMethod(settings, "getProperty", "ss", "machine_depth", "value");
        const double width = machine_width != nullptr ? PyFloat_AsDouble(machine_width) : 0.0;
        const double depth = machine_depth != nullptr ? PyFloat_AsDouble(machine_depth) : 0.0;
        Py_XDECREF(machine_width);
        Py_XDECREF(machine_depth);
        if (PyErr_Occurred())
        {
            Py_XDECREF(settings);
            Py_DECREF(layer_data);
            Py_DECREF(layer_sequence);
            Py_DECREF(layers);
            Py_DECREF(new_node);
            Py_DECREF(application);
            Py_DECREF(build_plate_number);
            return nullptr;
        }
        PyObject* vector_type = import_attr("UM.Math.Vector", "Vector");
        PyObject* position = vector_type != nullptr ? PyObject_CallFunction(vector_type, "ddd", -width / 2.0, 0.0, depth / 2.0) : nullptr;
        Py_XDECREF(vector_type);
        PyObject* set_position_result = position != nullptr ? PyObject_CallMethod(new_node, "setPosition", "O", position) : nullptr;
        Py_XDECREF(position);
        if (set_position_result == nullptr)
        {
            Py_XDECREF(settings);
            Py_DECREF(layer_data);
            Py_DECREF(layer_sequence);
            Py_DECREF(layers);
            Py_DECREF(new_node);
            Py_DECREF(application);
            Py_DECREF(build_plate_number);
            return nullptr;
        }
        Py_DECREF(set_position_result);
    }
    Py_XDECREF(settings);

    if (set_process_layers_progress(job, 100.0) != 0 || hide_process_layers_progress_message(job) != 0 ||
        PyObject_SetAttrString(job, "_layers", Py_None) != 0)
    {
        Py_DECREF(layer_data);
        Py_DECREF(layer_sequence);
        Py_DECREF(layers);
        Py_DECREF(new_node);
        Py_DECREF(application);
        Py_DECREF(build_plate_number);
        return nullptr;
    }

    const auto duration = std::chrono::duration<double>(std::chrono::steady_clock::now() - start_time).count();
    PyObject* duration_value = PyFloat_FromDouble(duration);
    if (duration_value == nullptr || call_logger_log("d", "Processing layers took %s seconds", duration_value) != 0)
    {
        Py_XDECREF(duration_value);
        Py_DECREF(layer_data);
        Py_DECREF(layer_sequence);
        Py_DECREF(layers);
        Py_DECREF(new_node);
        Py_DECREF(application);
        Py_DECREF(build_plate_number);
        return nullptr;
    }
    Py_DECREF(duration_value);

    Py_DECREF(layer_data);
    Py_DECREF(layer_sequence);
    Py_DECREF(layers);
    Py_DECREF(new_node);
    Py_DECREF(application);
    Py_DECREF(build_plate_number);
    Py_RETURN_NONE;
}

PyObject* process_sliced_layers_job_on_active_view_changed(PyObject*, PyObject* args)
{
    PyObject* job = nullptr;
    if (!PyArg_ParseTuple(args, "O:process_sliced_layers_job_on_active_view_changed", &job))
    {
        return nullptr;
    }

    PyObject* is_running_result = PyObject_CallMethod(job, "isRunning", nullptr);
    const int is_running = is_running_result != nullptr ? PyObject_IsTrue(is_running_result) : -1;
    Py_XDECREF(is_running_result);
    if (is_running < 0)
    {
        return nullptr;
    }
    if (!is_running)
    {
        Py_RETURN_NONE;
    }

    PyObject* application_type = import_attr("UM.Application", "Application");
    PyObject* application = application_type != nullptr ? PyObject_CallMethod(application_type, "getInstance", nullptr) : nullptr;
    Py_XDECREF(application_type);
    PyObject* controller = application != nullptr ? PyObject_CallMethod(application, "getController", nullptr) : nullptr;
    PyObject* view = controller != nullptr ? PyObject_CallMethod(controller, "getActiveView", nullptr) : nullptr;
    Py_XDECREF(controller);
    if (application == nullptr || view == nullptr)
    {
        Py_XDECREF(view);
        Py_XDECREF(application);
        return nullptr;
    }

    PyObject* plugin_id = PyObject_CallMethod(view, "getPluginId", nullptr);
    PyObject* simulation_view = PyUnicode_FromString("SimulationView");
    const int is_simulation_view = (plugin_id != nullptr && simulation_view != nullptr) ? PyObject_RichCompareBool(plugin_id, simulation_view, Py_EQ) : -1;
    Py_XDECREF(plugin_id);
    Py_XDECREF(simulation_view);
    Py_DECREF(view);
    Py_DECREF(application);
    if (is_simulation_view < 0)
    {
        return nullptr;
    }
    if (is_simulation_view)
    {
        PyObject* progress_message = PyObject_GetAttrString(job, "_progress_message");
        if (progress_message != nullptr && progress_message != Py_None)
        {
            PyObject* progress = PyObject_CallMethod(progress_message, "getProgress", nullptr);
            const double progress_value = progress != nullptr ? PyFloat_AsDouble(progress) : 100.0;
            Py_XDECREF(progress);
            if (PyErr_Occurred())
            {
                Py_DECREF(progress_message);
                return nullptr;
            }
            if (progress_value != 100.0)
            {
                PyObject* show_result = PyObject_CallMethod(progress_message, "show", nullptr);
                if (show_result == nullptr)
                {
                    Py_DECREF(progress_message);
                    return nullptr;
                }
                Py_DECREF(show_result);
            }
            Py_DECREF(progress_message);
        }
    }
    else if (hide_process_layers_progress_message(job) != 0)
    {
        return nullptr;
    }
    Py_RETURN_NONE;
}

PyObject* backend_append_gcode_layer(PyObject*, PyObject* args)
{
    PyObject* backend = nullptr;
    PyObject* message = nullptr;
    if (!PyArg_ParseTuple(args, "OO:backend_append_gcode_layer", &backend, &message))
    {
        return nullptr;
    }

    PyObject* scene = PyObject_GetAttrString(backend, "_scene");
    PyObject* build_plate_number = PyObject_GetAttrString(backend, "_start_slice_job_build_plate");
    if (scene == nullptr || build_plate_number == nullptr)
    {
        Py_XDECREF(scene);
        Py_XDECREF(build_plate_number);
        return nullptr;
    }
    PyObject* gcode_dict = PyObject_GetAttrString(scene, "gcode_dict");
    PyObject* gcode_list = (gcode_dict != nullptr && PyDict_Check(gcode_dict))
        ? PyDict_GetItemWithError(gcode_dict, build_plate_number)
        : nullptr;
    if (gcode_list == nullptr && PyErr_Occurred())
    {
        Py_XDECREF(gcode_dict);
        Py_DECREF(build_plate_number);
        Py_DECREF(scene);
        return nullptr;
    }
    if (gcode_list != nullptr)
    {
        PyObject* data = PyObject_GetAttrString(message, "data");
        PyObject* decoded = data != nullptr ? PyObject_CallMethod(data, "decode", "ss", "utf-8", "replace") : nullptr;
        Py_XDECREF(data);
        if (decoded == nullptr)
        {
            Py_XDECREF(gcode_dict);
            Py_DECREF(build_plate_number);
            Py_DECREF(scene);
            return nullptr;
        }
        if (PyList_Append(gcode_list, decoded) != 0)
        {
            Py_DECREF(decoded);
            Py_XDECREF(gcode_dict);
            Py_DECREF(build_plate_number);
            Py_DECREF(scene);
            return nullptr;
        }
        Py_DECREF(decoded);
    }
    Py_XDECREF(gcode_dict);
    Py_DECREF(build_plate_number);
    Py_DECREF(scene);
    Py_RETURN_NONE;
}

PyObject* backend_prepend_gcode_prefix(PyObject*, PyObject* args)
{
    PyObject* backend = nullptr;
    PyObject* message = nullptr;
    if (!PyArg_ParseTuple(args, "OO:backend_prepend_gcode_prefix", &backend, &message))
    {
        return nullptr;
    }

    PyObject* scene = PyObject_GetAttrString(backend, "_scene");
    PyObject* build_plate_number = PyObject_GetAttrString(backend, "_start_slice_job_build_plate");
    if (scene == nullptr || build_plate_number == nullptr)
    {
        Py_XDECREF(scene);
        Py_XDECREF(build_plate_number);
        return nullptr;
    }
    PyObject* gcode_dict = PyObject_GetAttrString(scene, "gcode_dict");
    PyObject* gcode_list = (gcode_dict != nullptr && PyDict_Check(gcode_dict))
        ? PyDict_GetItemWithError(gcode_dict, build_plate_number)
        : nullptr;
    if (gcode_list == nullptr && PyErr_Occurred())
    {
        Py_XDECREF(gcode_dict);
        Py_DECREF(build_plate_number);
        Py_DECREF(scene);
        return nullptr;
    }
    if (gcode_list != nullptr)
    {
        PyObject* data = PyObject_GetAttrString(message, "data");
        PyObject* decoded = data != nullptr ? PyObject_CallMethod(data, "decode", "ss", "utf-8", "replace") : nullptr;
        Py_XDECREF(data);
        if (decoded == nullptr)
        {
            Py_XDECREF(gcode_dict);
            Py_DECREF(build_plate_number);
            Py_DECREF(scene);
            return nullptr;
        }
        PyObject* insert_result = PyObject_CallMethod(gcode_list, "insert", "iO", 0, decoded);
        Py_DECREF(decoded);
        if (insert_result == nullptr)
        {
            Py_XDECREF(gcode_dict);
            Py_DECREF(build_plate_number);
            Py_DECREF(scene);
            return nullptr;
        }
        Py_DECREF(insert_result);
    }
    Py_XDECREF(gcode_dict);
    Py_DECREF(build_plate_number);
    Py_DECREF(scene);
    Py_RETURN_NONE;
}

PyObject* backend_store_slice_uuid(PyObject*, PyObject* args)
{
    PyObject* backend = nullptr;
    PyObject* message = nullptr;
    if (!PyArg_ParseTuple(args, "OO:backend_store_slice_uuid", &backend, &message))
    {
        return nullptr;
    }

    PyObject* cura_application_class = import_attr("cura.CuraApplication", "CuraApplication");
    if (cura_application_class == nullptr)
    {
        return nullptr;
    }
    PyObject* application = PyObject_CallMethod(cura_application_class, "getInstance", nullptr);
    Py_DECREF(cura_application_class);
    if (application == nullptr)
    {
        return nullptr;
    }
    PyObject* print_information = PyObject_CallMethod(application, "getPrintInformation", nullptr);
    Py_DECREF(application);
    if (print_information == nullptr)
    {
        return nullptr;
    }
    PyObject* slice_uuid = PyObject_GetAttrString(message, "slice_uuid");
    if (slice_uuid == nullptr || PyObject_SetAttrString(print_information, "slice_uuid", slice_uuid) != 0)
    {
        Py_XDECREF(slice_uuid);
        Py_DECREF(print_information);
        return nullptr;
    }
    Py_DECREF(slice_uuid);
    Py_DECREF(print_information);
    Py_RETURN_NONE;
}

PyObject* handle_backend_slicing_finished(PyObject*, PyObject* args)
{
    PyObject* backend = nullptr;
    PyObject* message = nullptr;
    if (!PyArg_ParseTuple(args, "OO:handle_backend_slicing_finished", &backend, &message))
    {
        return nullptr;
    }

    PyObject* stop_plugins_result = PyObject_CallMethod(backend, "stopPlugins", nullptr);
    if (stop_plugins_result == nullptr)
    {
        return nullptr;
    }
    Py_DECREF(stop_plugins_result);
    if (set_backend_state(backend, "Done") != 0)
    {
        return nullptr;
    }

    PyObject* processing_progress = PyObject_GetAttrString(backend, "processingProgress");
    PyObject* progress_result = processing_progress != nullptr ? PyObject_CallMethod(processing_progress, "emit", "d", 1.0) : nullptr;
    Py_XDECREF(processing_progress);
    if (progress_result == nullptr)
    {
        return nullptr;
    }
    Py_DECREF(progress_result);

    const double end_time = std::chrono::duration<double>(std::chrono::system_clock::now().time_since_epoch()).count();
    PyObject* end_time_value = PyFloat_FromDouble(end_time);
    if (end_time_value == nullptr || PyObject_SetAttrString(backend, "_time_end_slice", end_time_value) != 0)
    {
        Py_XDECREF(end_time_value);
        return nullptr;
    }
    Py_DECREF(end_time_value);

    PyObject* scene = PyObject_GetAttrString(backend, "_scene");
    PyObject* build_plate_number = PyObject_GetAttrString(backend, "_start_slice_job_build_plate");
    if (scene == nullptr || build_plate_number == nullptr)
    {
        Py_XDECREF(scene);
        Py_XDECREF(build_plate_number);
        return nullptr;
    }
    PyObject* gcode_dict = PyObject_GetAttrString(scene, "gcode_dict");
    PyObject* gcode_list = (gcode_dict != nullptr && PyDict_Check(gcode_dict))
        ? PyDict_GetItemWithError(gcode_dict, build_plate_number)
        : nullptr;
    if (gcode_list == nullptr && PyErr_Occurred())
    {
        Py_XDECREF(gcode_dict);
        Py_DECREF(build_plate_number);
        Py_DECREF(scene);
        return nullptr;
    }
    PyObject* gcode_sequence = gcode_list != nullptr ? PySequence_Fast(gcode_list, "gcode list must be a sequence") : nullptr;
    if (gcode_list != nullptr && gcode_sequence == nullptr)
    {
        Py_XDECREF(gcode_dict);
        Py_DECREF(build_plate_number);
        Py_DECREF(scene);
        return nullptr;
    }

    PyObject* cura_application_class = import_attr("cura.CuraApplication", "CuraApplication");
    if (cura_application_class == nullptr)
    {
        Py_XDECREF(gcode_sequence);
        Py_XDECREF(gcode_dict);
        Py_DECREF(build_plate_number);
        Py_DECREF(scene);
        return nullptr;
    }
    PyObject* application = PyObject_CallMethod(cura_application_class, "getInstance", nullptr);
    Py_DECREF(cura_application_class);
    if (application == nullptr)
    {
        Py_XDECREF(gcode_sequence);
        Py_XDECREF(gcode_dict);
        Py_DECREF(build_plate_number);
        Py_DECREF(scene);
        return nullptr;
    }
    PyObject* print_information = PyObject_CallMethod(application, "getPrintInformation", nullptr);
    if (print_information == nullptr)
    {
        Py_DECREF(application);
        Py_XDECREF(gcode_sequence);
        Py_XDECREF(gcode_dict);
        Py_DECREF(build_plate_number);
        Py_DECREF(scene);
        return nullptr;
    }

    PyObject* current_print_time = PyObject_GetAttrString(print_information, "currentPrintTime");
    PyObject* duration_format = import_attr("UM.Qt.Duration", "DurationFormat");
    PyObject* format_enum = duration_format != nullptr ? PyObject_GetAttrString(duration_format, "Format") : nullptr;
    PyObject* iso8601 = format_enum != nullptr ? PyObject_GetAttrString(format_enum, "ISO8601") : nullptr;
    PyObject* display_string = (current_print_time != nullptr && iso8601 != nullptr)
        ? PyObject_CallMethod(current_print_time, "getDisplayString", "O", iso8601)
        : nullptr;
    Py_XDECREF(current_print_time);
    Py_XDECREF(iso8601);
    Py_XDECREF(format_enum);
    Py_XDECREF(duration_format);
    if (display_string == nullptr)
    {
        Py_DECREF(print_information);
        Py_DECREF(application);
        Py_XDECREF(gcode_sequence);
        Py_XDECREF(gcode_dict);
        Py_DECREF(build_plate_number);
        Py_DECREF(scene);
        return nullptr;
    }
    PyObject* print_time_text = PyObject_Str(display_string);
    Py_DECREF(display_string);
    PyObject* filament_amount = PyObject_GetAttrString(print_information, "materialLengths");
    PyObject* filament_weight = PyObject_GetAttrString(print_information, "materialWeights");
    PyObject* filament_cost = PyObject_GetAttrString(print_information, "materialCosts");
    PyObject* job_name = PyObject_GetAttrString(print_information, "jobName");
    PyObject* filament_amount_text = filament_amount != nullptr ? PyObject_Str(filament_amount) : nullptr;
    PyObject* filament_weight_text = filament_weight != nullptr ? PyObject_Str(filament_weight) : nullptr;
    PyObject* filament_cost_text = filament_cost != nullptr ? PyObject_Str(filament_cost) : nullptr;
    PyObject* job_name_text = job_name != nullptr ? PyObject_Str(job_name) : nullptr;
    Py_XDECREF(filament_amount);
    Py_XDECREF(filament_weight);
    Py_XDECREF(filament_cost);
    Py_XDECREF(job_name);
    if (print_time_text == nullptr || filament_amount_text == nullptr || filament_weight_text == nullptr ||
        filament_cost_text == nullptr || job_name_text == nullptr)
    {
        Py_XDECREF(print_time_text);
        Py_XDECREF(filament_amount_text);
        Py_XDECREF(filament_weight_text);
        Py_XDECREF(filament_cost_text);
        Py_XDECREF(job_name_text);
        Py_DECREF(print_information);
        Py_DECREF(application);
        Py_XDECREF(gcode_sequence);
        Py_XDECREF(gcode_dict);
        Py_DECREF(build_plate_number);
        Py_DECREF(scene);
        return nullptr;
    }

    if (gcode_sequence != nullptr)
    {
        const Py_ssize_t count = PySequence_Fast_GET_SIZE(gcode_sequence);
        for (Py_ssize_t index = 0; index < count; ++index)
        {
            PyObject* line = PySequence_Fast_GET_ITEM(gcode_sequence, index);
            PyObject* replaced = PyObject_CallMethod(line, "replace", "sO", "{print_time}", print_time_text);
            PyObject* replaced_amount = replaced != nullptr ? PyObject_CallMethod(replaced, "replace", "sO", "{filament_amount}", filament_amount_text) : nullptr;
            PyObject* replaced_weight = replaced_amount != nullptr ? PyObject_CallMethod(replaced_amount, "replace", "sO", "{filament_weight}", filament_weight_text) : nullptr;
            PyObject* replaced_cost = replaced_weight != nullptr ? PyObject_CallMethod(replaced_weight, "replace", "sO", "{filament_cost}", filament_cost_text) : nullptr;
            PyObject* final_line = replaced_cost != nullptr ? PyObject_CallMethod(replaced_cost, "replace", "sO", "{jobname}", job_name_text) : nullptr;
            Py_XDECREF(replaced);
            Py_XDECREF(replaced_amount);
            Py_XDECREF(replaced_weight);
            Py_XDECREF(replaced_cost);
            if (final_line == nullptr || PyList_SetItem(gcode_list, index, final_line) != 0)
            {
                Py_XDECREF(final_line);
                Py_DECREF(job_name_text);
                Py_DECREF(filament_cost_text);
                Py_DECREF(filament_weight_text);
                Py_DECREF(filament_amount_text);
                Py_DECREF(print_time_text);
                Py_DECREF(print_information);
                Py_DECREF(application);
                Py_XDECREF(gcode_sequence);
                Py_XDECREF(gcode_dict);
                Py_DECREF(build_plate_number);
                Py_DECREF(scene);
                return nullptr;
            }
        }
    }

    Py_DECREF(job_name_text);
    Py_DECREF(filament_cost_text);
    Py_DECREF(filament_weight_text);
    Py_DECREF(filament_amount_text);
    Py_DECREF(print_time_text);
    Py_DECREF(print_information);

    if (PyObject_SetAttrString(backend, "_slicing", Py_False) != 0)
    {
        Py_DECREF(application);
        Py_XDECREF(gcode_sequence);
        Py_XDECREF(gcode_dict);
        Py_DECREF(build_plate_number);
        Py_DECREF(scene);
        return nullptr;
    }

    PyObject* time_start_process = PyObject_GetAttrString(backend, "_time_start_process");
    const int has_time_start = time_start_process != nullptr ? PyObject_IsTrue(time_start_process) : -1;
    const double start_time = (time_start_process != nullptr && has_time_start > 0) ? PyFloat_AsDouble(time_start_process) : 0.0;
    if (has_time_start < 0 || (has_time_start > 0 && PyErr_Occurred()))
    {
        Py_XDECREF(time_start_process);
        Py_DECREF(application);
        Py_XDECREF(gcode_sequence);
        Py_XDECREF(gcode_dict);
        Py_DECREF(build_plate_number);
        Py_DECREF(scene);
        return nullptr;
    }
    Py_XDECREF(time_start_process);
    if (has_time_start > 0)
    {
        PyObject* duration = PyFloat_FromDouble(end_time - start_time);
        if (duration == nullptr || call_logger_log("d", "Slicing took %s seconds", duration) != 0)
        {
            Py_XDECREF(duration);
            Py_DECREF(application);
            Py_XDECREF(gcode_sequence);
            Py_XDECREF(gcode_dict);
            Py_DECREF(build_plate_number);
            Py_DECREF(scene);
            return nullptr;
        }
        Py_DECREF(duration);
    }

    PyObject* num_objects = build_num_objects_per_plate(scene);
    if (num_objects == nullptr || call_logger_log("d", "Number of models per buildplate: %s", num_objects) != 0)
    {
        Py_XDECREF(num_objects);
        Py_DECREF(application);
        Py_XDECREF(gcode_sequence);
        Py_XDECREF(gcode_dict);
        Py_DECREF(build_plate_number);
        Py_DECREF(scene);
        return nullptr;
    }
    Py_DECREF(num_objects);

    PyObject* multi_build_plate_model = PyObject_CallMethod(application, "getMultiBuildPlateModel", nullptr);
    PyObject* active_build_plate = multi_build_plate_model != nullptr ? PyObject_GetAttrString(multi_build_plate_model, "activeBuildPlate") : nullptr;
    Py_XDECREF(multi_build_plate_model);
    PyObject* layer_view_active = PyObject_GetAttrString(backend, "_layer_view_active");
    PyObject* process_layers_job = PyObject_GetAttrString(backend, "_process_layers_job");
    PyObject* queue = PyObject_GetAttrString(backend, "_build_plates_to_be_sliced");
    const int view_active = layer_view_active != nullptr ? PyObject_IsTrue(layer_view_active) : -1;
    int layers_idle = 1;
    if (process_layers_job != nullptr && process_layers_job != Py_None)
    {
        PyObject* running = PyObject_CallMethod(process_layers_job, "isRunning", nullptr);
        const int is_running = running != nullptr ? PyObject_IsTrue(running) : -1;
        Py_XDECREF(running);
        if (is_running < 0)
        {
            Py_XDECREF(active_build_plate);
            Py_XDECREF(queue);
            Py_DECREF(application);
            Py_XDECREF(gcode_sequence);
            Py_XDECREF(gcode_dict);
            Py_DECREF(build_plate_number);
            Py_DECREF(scene);
            return nullptr;
        }
        layers_idle = !is_running;
    }
    const int plate_matches = (active_build_plate != nullptr && build_plate_number != nullptr) ? PyObject_RichCompareBool(active_build_plate, build_plate_number, Py_EQ) : -1;
    const int queued = (queue != nullptr && active_build_plate != nullptr) ? PySequence_Contains(queue, active_build_plate) : -1;
    Py_XDECREF(layer_view_active);
    Py_XDECREF(process_layers_job);
    if (view_active < 0 || layers_idle < 0 || plate_matches < 0 || queued < 0)
    {
        Py_XDECREF(active_build_plate);
        Py_XDECREF(queue);
        Py_DECREF(application);
        Py_XDECREF(gcode_sequence);
        Py_XDECREF(gcode_dict);
        Py_DECREF(build_plate_number);
        Py_DECREF(scene);
        return nullptr;
    }
    if (view_active && layers_idle && plate_matches && !queued)
    {
        if (start_process_sliced_layers_job_internal(backend, active_build_plate) != 0)
        {
            Py_XDECREF(active_build_plate);
            Py_XDECREF(queue);
            Py_DECREF(application);
            Py_XDECREF(gcode_sequence);
            Py_XDECREF(gcode_dict);
            Py_DECREF(build_plate_number);
            Py_DECREF(scene);
            return nullptr;
        }
    }
    if (PyObject_SetAttrString(backend, "_start_slice_job_build_plate", Py_None) != 0)
    {
        Py_XDECREF(active_build_plate);
        Py_XDECREF(queue);
        Py_DECREF(application);
        Py_XDECREF(gcode_sequence);
        Py_XDECREF(gcode_dict);
        Py_DECREF(build_plate_number);
        Py_DECREF(scene);
        return nullptr;
    }

    if (call_logger_log("d", "See if there is more to slice...") != 0)
    {
        Py_XDECREF(active_build_plate);
        Py_XDECREF(queue);
        Py_DECREF(application);
        Py_XDECREF(gcode_sequence);
        Py_XDECREF(gcode_dict);
        Py_DECREF(build_plate_number);
        Py_DECREF(scene);
        return nullptr;
    }
    const int has_queue = queue != nullptr ? PyObject_IsTrue(queue) : -1;
    if (has_queue < 0)
    {
        Py_XDECREF(active_build_plate);
        Py_XDECREF(queue);
        Py_DECREF(application);
        Py_XDECREF(gcode_sequence);
        Py_XDECREF(gcode_dict);
        Py_DECREF(build_plate_number);
        Py_DECREF(scene);
        return nullptr;
    }
    if (has_queue)
    {
        PyObject* enable_timer_result = PyObject_CallMethod(backend, "enableTimer", nullptr);
        PyObject* invoke_result = enable_timer_result != nullptr ? PyObject_CallMethod(backend, "_invokeSlice", nullptr) : nullptr;
        Py_XDECREF(enable_timer_result);
        if (invoke_result == nullptr)
        {
            Py_XDECREF(active_build_plate);
            Py_XDECREF(queue);
            Py_DECREF(application);
            Py_XDECREF(gcode_sequence);
            Py_XDECREF(gcode_dict);
            Py_DECREF(build_plate_number);
            Py_DECREF(scene);
            return nullptr;
        }
        Py_DECREF(invoke_result);
    }
    Py_XDECREF(active_build_plate);
    Py_XDECREF(queue);
    Py_DECREF(application);
    Py_XDECREF(gcode_sequence);
    Py_XDECREF(gcode_dict);
    Py_DECREF(build_plate_number);
    Py_DECREF(scene);
    Py_RETURN_NONE;
}

PyObject* run_start_slice_job(PyObject*, PyObject* args)
{
    PyObject* job = nullptr;
    if (!PyArg_ParseTuple(args, "O:run_start_slice_job", &job))
    {
        return nullptr;
    }

    PyObject* build_plate_number = PyObject_GetAttrString(job, "_build_plate_number");
    if (build_plate_number == nullptr)
    {
        return nullptr;
    }
    if (build_plate_number == Py_None)
    {
        Py_DECREF(build_plate_number);
        if (set_start_job_result(job, "Error") != 0)
        {
            return nullptr;
        }
        Py_RETURN_NONE;
    }
    const long build_plate = PyLong_AsLong(build_plate_number);
    if (PyErr_Occurred())
    {
        Py_DECREF(build_plate_number);
        return nullptr;
    }

    PyObject* scene = PyObject_GetAttrString(job, "_scene");
    PyObject* slice_message = PyObject_GetAttrString(job, "_slice_message");
    if (scene == nullptr || slice_message == nullptr)
    {
        Py_XDECREF(scene);
        Py_XDECREF(slice_message);
        Py_DECREF(build_plate_number);
        return nullptr;
    }

    PyObject* cura_application_class = import_attr("cura.CuraApplication", "CuraApplication");
    if (cura_application_class == nullptr)
    {
        Py_DECREF(scene);
        Py_DECREF(slice_message);
        Py_DECREF(build_plate_number);
        return nullptr;
    }
    PyObject* application = PyObject_CallMethod(cura_application_class, "getInstance", nullptr);
    Py_DECREF(cura_application_class);
    if (application == nullptr)
    {
        Py_DECREF(scene);
        Py_DECREF(slice_message);
        Py_DECREF(build_plate_number);
        return nullptr;
    }

    PyObject* stack = PyObject_CallMethod(application, "getGlobalContainerStack", nullptr);
    if (stack == nullptr)
    {
        Py_DECREF(application);
        Py_DECREF(scene);
        Py_DECREF(slice_message);
        Py_DECREF(build_plate_number);
        return nullptr;
    }
    if (stack == Py_None)
    {
        Py_DECREF(stack);
        Py_DECREF(application);
        Py_DECREF(scene);
        Py_DECREF(slice_message);
        Py_DECREF(build_plate_number);
        if (set_start_job_result(job, "Error") != 0)
        {
            return nullptr;
        }
        Py_RETURN_NONE;
    }

    PyObject* build_volume = PyObject_CallMethod(application, "getBuildVolume", nullptr);
    PyObject* build_volume_errors = build_volume != nullptr ? PyObject_CallMethod(build_volume, "hasErrors", nullptr) : nullptr;
    const int has_build_plate_errors = build_volume_errors != nullptr ? PyObject_IsTrue(build_volume_errors) : -1;
    Py_XDECREF(build_volume_errors);
    Py_XDECREF(build_volume);
    if (has_build_plate_errors < 0)
    {
        Py_DECREF(stack);
        Py_DECREF(application);
        Py_DECREF(scene);
        Py_DECREF(slice_message);
        Py_DECREF(build_plate_number);
        return nullptr;
    }
    if (has_build_plate_errors)
    {
        Py_DECREF(stack);
        Py_DECREF(application);
        Py_DECREF(scene);
        Py_DECREF(slice_message);
        Py_DECREF(build_plate_number);
        if (set_start_job_result(job, "BuildPlateError") != 0)
        {
            return nullptr;
        }
        Py_RETURN_NONE;
    }

    PyObject* machine_error_checker = PyObject_CallMethod(application, "getMachineErrorChecker", nullptr);
    if (machine_error_checker == nullptr)
    {
        Py_DECREF(stack);
        Py_DECREF(application);
        Py_DECREF(scene);
        Py_DECREF(slice_message);
        Py_DECREF(build_plate_number);
        return nullptr;
    }
    while (true)
    {
        PyObject* need_to_wait = PyObject_GetAttrString(machine_error_checker, "needToWaitForResult");
        if (need_to_wait == nullptr)
        {
            Py_DECREF(machine_error_checker);
            Py_DECREF(stack);
            Py_DECREF(application);
            Py_DECREF(scene);
            Py_DECREF(slice_message);
            Py_DECREF(build_plate_number);
            return nullptr;
        }
        const int should_wait = PyObject_IsTrue(need_to_wait);
        Py_DECREF(need_to_wait);
        if (should_wait < 0)
        {
            Py_DECREF(machine_error_checker);
            Py_DECREF(stack);
            Py_DECREF(application);
            Py_DECREF(scene);
            Py_DECREF(slice_message);
            Py_DECREF(build_plate_number);
            return nullptr;
        }
        if (!should_wait)
        {
            break;
        }
        sleep_for_error_checker();
    }

    PyObject* has_error = PyObject_GetAttrString(machine_error_checker, "hasError");
    const int machine_has_error = has_error != nullptr ? PyObject_IsTrue(has_error) : -1;
    Py_XDECREF(has_error);
    Py_DECREF(machine_error_checker);
    if (machine_has_error < 0)
    {
        Py_DECREF(stack);
        Py_DECREF(application);
        Py_DECREF(scene);
        Py_DECREF(slice_message);
        Py_DECREF(build_plate_number);
        return nullptr;
    }
    if (machine_has_error)
    {
        Py_DECREF(stack);
        Py_DECREF(application);
        Py_DECREF(scene);
        Py_DECREF(slice_message);
        Py_DECREF(build_plate_number);
        if (set_start_job_result(job, "SettingError") != 0)
        {
            return nullptr;
        }
        Py_RETURN_NONE;
    }

    PyObject* machine_manager = PyObject_CallMethod(application, "getMachineManager", nullptr);
    if (machine_manager == nullptr)
    {
        Py_DECREF(stack);
        Py_DECREF(application);
        Py_DECREF(scene);
        Py_DECREF(slice_message);
        Py_DECREF(build_plate_number);
        return nullptr;
    }
    PyObject* compatible = PyObject_GetAttrString(machine_manager, "variantBuildplateCompatible");
    PyObject* usable = PyObject_GetAttrString(machine_manager, "variantBuildplateUsable");
    const int variant_compatible = compatible != nullptr ? PyObject_IsTrue(compatible) : -1;
    const int variant_usable = usable != nullptr ? PyObject_IsTrue(usable) : -1;
    Py_XDECREF(compatible);
    Py_XDECREF(usable);
    if (variant_compatible < 0 || variant_usable < 0)
    {
        Py_DECREF(machine_manager);
        Py_DECREF(stack);
        Py_DECREF(application);
        Py_DECREF(scene);
        Py_DECREF(slice_message);
        Py_DECREF(build_plate_number);
        return nullptr;
    }
    if (!variant_compatible && !variant_usable)
    {
        Py_DECREF(machine_manager);
        Py_DECREF(stack);
        Py_DECREF(application);
        Py_DECREF(scene);
        Py_DECREF(slice_message);
        Py_DECREF(build_plate_number);
        if (set_start_job_result(job, "MaterialIncompatible") != 0)
        {
            return nullptr;
        }
        Py_RETURN_NONE;
    }
    Py_DECREF(machine_manager);

    PyObject* compatibility_args = PyTuple_Pack(1, stack);
    PyObject* compatibility_result = compatibility_args != nullptr ? enabled_extruder_materials_compatible(nullptr, compatibility_args) : nullptr;
    Py_XDECREF(compatibility_args);
    const int materials_compatible = compatibility_result != nullptr ? PyObject_IsTrue(compatibility_result) : -1;
    Py_XDECREF(compatibility_result);
    if (materials_compatible < 0)
    {
        Py_DECREF(stack);
        Py_DECREF(application);
        Py_DECREF(scene);
        Py_DECREF(slice_message);
        Py_DECREF(build_plate_number);
        return nullptr;
    }
    if (!materials_compatible)
    {
        Py_DECREF(stack);
        Py_DECREF(application);
        Py_DECREF(scene);
        Py_DECREF(slice_message);
        Py_DECREF(build_plate_number);
        if (set_start_job_result(job, "MaterialIncompatible") != 0)
        {
            return nullptr;
        }
        Py_RETURN_NONE;
    }

    PyObject* scene_root = PyObject_CallMethod(scene, "getRoot", nullptr);
    if (scene_root == nullptr)
    {
        Py_DECREF(stack);
        Py_DECREF(application);
        Py_DECREF(scene);
        Py_DECREF(slice_message);
        Py_DECREF(build_plate_number);
        return nullptr;
    }

    PyObject* depth_first_iterator_class = import_attr("UM.Scene.Iterator.DepthFirstIterator", "DepthFirstIterator");
    PyObject* cura_scene_node_type = import_attr("cura.Scene.CuraSceneNode", "CuraSceneNode");
    PyObject* validator_state_type = import_attr("UM.Settings.Validator", "ValidatorState");
    PyObject* relation_type = import_attr("UM.Settings.SettingRelation", "RelationType");
    PyObject* setting_definition = import_attr("UM.Settings.SettingDefinition", "SettingDefinition");
    if (depth_first_iterator_class == nullptr || cura_scene_node_type == nullptr || validator_state_type == nullptr ||
        relation_type == nullptr || setting_definition == nullptr)
    {
        Py_XDECREF(depth_first_iterator_class);
        Py_XDECREF(cura_scene_node_type);
        Py_XDECREF(validator_state_type);
        Py_XDECREF(relation_type);
        Py_XDECREF(setting_definition);
        Py_DECREF(scene_root);
        Py_DECREF(stack);
        Py_DECREF(application);
        Py_DECREF(scene);
        Py_DECREF(slice_message);
        Py_DECREF(build_plate_number);
        return nullptr;
    }

    PyObject* validator_exception = PyObject_GetAttrString(validator_state_type, "Exception");
    PyObject* validator_maximum_error = PyObject_GetAttrString(validator_state_type, "MaximumError");
    PyObject* validator_minimum_error = PyObject_GetAttrString(validator_state_type, "MinimumError");
    PyObject* validator_invalid = PyObject_GetAttrString(validator_state_type, "Invalid");
    PyObject* invalid_states = (validator_exception != nullptr && validator_maximum_error != nullptr &&
                                validator_minimum_error != nullptr && validator_invalid != nullptr)
        ? PyTuple_Pack(4, validator_exception, validator_maximum_error, validator_minimum_error, validator_invalid)
        : nullptr;
    PyObject* requires_target = PyObject_GetAttrString(relation_type, "RequiresTarget");
    PyObject* validator_getter = PyObject_GetAttrString(setting_definition, "getValidatorForType");
    Py_XDECREF(validator_exception);
    Py_XDECREF(validator_maximum_error);
    Py_XDECREF(validator_minimum_error);
    Py_XDECREF(validator_invalid);
    Py_DECREF(validator_state_type);
    Py_DECREF(relation_type);
    Py_DECREF(setting_definition);
    if (invalid_states == nullptr || requires_target == nullptr || validator_getter == nullptr)
    {
        Py_XDECREF(invalid_states);
        Py_XDECREF(requires_target);
        Py_XDECREF(validator_getter);
        Py_DECREF(depth_first_iterator_class);
        Py_DECREF(cura_scene_node_type);
        Py_DECREF(scene_root);
        Py_DECREF(stack);
        Py_DECREF(application);
        Py_DECREF(scene);
        Py_DECREF(slice_message);
        Py_DECREF(build_plate_number);
        return nullptr;
    }

    PyObject* object_error_args = PyTuple_Pack(
        6,
        scene_root,
        depth_first_iterator_class,
        cura_scene_node_type,
        invalid_states,
        requires_target,
        validator_getter);
    PyObject* object_setting_error = object_error_args != nullptr ? check_scene_nodes_for_setting_errors(nullptr, object_error_args) : nullptr;
    Py_XDECREF(object_error_args);
    Py_DECREF(invalid_states);
    Py_DECREF(validator_getter);
    Py_DECREF(cura_scene_node_type);
    if (object_setting_error == nullptr)
    {
        Py_DECREF(requires_target);
        Py_DECREF(depth_first_iterator_class);
        Py_DECREF(scene_root);
        Py_DECREF(stack);
        Py_DECREF(application);
        Py_DECREF(scene);
        Py_DECREF(slice_message);
        Py_DECREF(build_plate_number);
        return nullptr;
    }
    if (object_setting_error != Py_None)
    {
        PyObject* changed_setting_key = PyTuple_GetItem(object_setting_error, 0);
        PyObject* validation_state = PyTuple_GetItem(object_setting_error, 1);
        if (changed_setting_key == nullptr || validation_state == nullptr ||
            call_logger_log("w", "Setting %s is not valid, but %s. Aborting slicing.", changed_setting_key, validation_state) != 0)
        {
            Py_DECREF(object_setting_error);
            Py_DECREF(requires_target);
            Py_DECREF(depth_first_iterator_class);
            Py_DECREF(scene_root);
            Py_DECREF(stack);
            Py_DECREF(application);
            Py_DECREF(scene);
            Py_DECREF(slice_message);
            Py_DECREF(build_plate_number);
            return nullptr;
        }
        Py_DECREF(object_setting_error);
        Py_DECREF(requires_target);
        Py_DECREF(depth_first_iterator_class);
        Py_DECREF(scene_root);
        Py_DECREF(stack);
        Py_DECREF(application);
        Py_DECREF(scene);
        Py_DECREF(slice_message);
        Py_DECREF(build_plate_number);
        if (set_start_job_result(job, "ObjectSettingError") != 0)
        {
            return nullptr;
        }
        Py_RETURN_NONE;
    }
    Py_DECREF(object_setting_error);

    PyObject* current_stack = PyObject_CallMethod(application, "getGlobalContainerStack", nullptr);
    if (current_stack == nullptr)
    {
        Py_DECREF(requires_target);
        Py_DECREF(depth_first_iterator_class);
        Py_DECREF(scene_root);
        Py_DECREF(stack);
        Py_DECREF(application);
        Py_DECREF(scene);
        Py_DECREF(slice_message);
        Py_DECREF(build_plate_number);
        return nullptr;
    }
    if (current_stack == Py_None)
    {
        Py_DECREF(current_stack);
        Py_DECREF(requires_target);
        Py_DECREF(depth_first_iterator_class);
        Py_DECREF(scene_root);
        Py_DECREF(stack);
        Py_DECREF(application);
        Py_DECREF(scene);
        Py_DECREF(slice_message);
        Py_DECREF(build_plate_number);
        if (set_start_job_result(job, "Error") != 0)
        {
            return nullptr;
        }
        Py_RETURN_NONE;
    }

    PyObject* print_sequence = PyObject_CallMethod(current_stack, "getProperty", "ss", "print_sequence", "value");
    PyObject* one_at_a_time_value = PyUnicode_FromString("one_at_a_time");
    if (print_sequence == nullptr || one_at_a_time_value == nullptr)
    {
        Py_XDECREF(print_sequence);
        Py_XDECREF(one_at_a_time_value);
        Py_DECREF(current_stack);
        Py_DECREF(requires_target);
        Py_DECREF(depth_first_iterator_class);
        Py_DECREF(scene_root);
        Py_DECREF(stack);
        Py_DECREF(application);
        Py_DECREF(scene);
        Py_DECREF(slice_message);
        Py_DECREF(build_plate_number);
        return nullptr;
    }
    const int one_at_a_time = PyObject_RichCompareBool(print_sequence, one_at_a_time_value, Py_EQ);
    Py_DECREF(print_sequence);
    Py_DECREF(one_at_a_time_value);
    if (one_at_a_time < 0)
    {
        Py_DECREF(current_stack);
        Py_DECREF(requires_target);
        Py_DECREF(depth_first_iterator_class);
        Py_DECREF(scene_root);
        Py_DECREF(stack);
        Py_DECREF(application);
        Py_DECREF(scene);
        Py_DECREF(slice_message);
        Py_DECREF(build_plate_number);
        return nullptr;
    }

    PyObject* extruder_manager = PyObject_CallMethod(application, "getExtruderManager", nullptr);
    PyObject* active_extruder_stacks = extruder_manager != nullptr ? PyObject_CallMethod(extruder_manager, "getActiveExtruderStacks", nullptr) : nullptr;
    PyObject* initial_extruder_nr = extruder_manager != nullptr ? PyObject_CallMethod(extruder_manager, "getInitialExtruderNr", nullptr) : nullptr;
    Py_XDECREF(extruder_manager);
    PyObject* backend_plugins = PyObject_CallMethod(application, "getBackendPlugins", nullptr);
    PyObject* one_at_a_time_iterator_class = import_attr("cura.OneAtATimeIterator", "OneAtATimeIterator");
    if (active_extruder_stacks == nullptr || initial_extruder_nr == nullptr || backend_plugins == nullptr || one_at_a_time_iterator_class == nullptr)
    {
        Py_XDECREF(active_extruder_stacks);
        Py_XDECREF(initial_extruder_nr);
        Py_XDECREF(backend_plugins);
        Py_XDECREF(one_at_a_time_iterator_class);
        Py_DECREF(current_stack);
        Py_DECREF(requires_target);
        Py_DECREF(depth_first_iterator_class);
        Py_DECREF(scene_root);
        Py_DECREF(stack);
        Py_DECREF(application);
        Py_DECREF(scene);
        Py_DECREF(slice_message);
        Py_DECREF(build_plate_number);
        return nullptr;
    }

    PyObject* prepare_args = PyTuple_Pack(
        11,
        slice_message,
        scene_root,
        build_plate_number,
        one_at_a_time ? Py_True : Py_False,
        current_stack,
        active_extruder_stacks,
        initial_extruder_nr,
        backend_plugins,
        requires_target,
        depth_first_iterator_class,
        one_at_a_time_iterator_class);
    PyObject* prepare_result = prepare_args != nullptr ? prepare_slice_message(nullptr, prepare_args) : nullptr;
    Py_XDECREF(prepare_args);
    Py_DECREF(one_at_a_time_iterator_class);
    Py_DECREF(backend_plugins);
    Py_DECREF(initial_extruder_nr);
    Py_DECREF(active_extruder_stacks);
    Py_DECREF(current_stack);
    Py_DECREF(requires_target);
    Py_DECREF(depth_first_iterator_class);
    Py_DECREF(scene_root);
    Py_DECREF(stack);
    if (prepare_result == nullptr)
    {
        Py_DECREF(application);
        Py_DECREF(scene);
        Py_DECREF(slice_message);
        Py_DECREF(build_plate_number);
        return nullptr;
    }

    if (one_at_a_time)
    {
        PyObject* initial_group_count = PyDict_GetItemString(prepare_result, "initial_group_count");
        const long initial_group_value = initial_group_count != nullptr ? PyLong_AsLong(initial_group_count) : -1;
        if (initial_group_count == nullptr || (initial_group_value < 0 && PyErr_Occurred()))
        {
            Py_DECREF(prepare_result);
            Py_DECREF(application);
            Py_DECREF(scene);
            Py_DECREF(slice_message);
            Py_DECREF(build_plate_number);
            return nullptr;
        }
        if (initial_group_value == 0 && call_logger_log("w", "No objects suitable for one at a time found, or no correct order found") != 0)
        {
            Py_DECREF(prepare_result);
            Py_DECREF(application);
            Py_DECREF(scene);
            Py_DECREF(slice_message);
            Py_DECREF(build_plate_number);
            return nullptr;
        }
    }

    PyObject* disabled_extruders = PyDict_GetItemString(prepare_result, "disabled_extruders");
    if (disabled_extruders == nullptr)
    {
        PyErr_SetString(PyExc_KeyError, "prepare slice message result is missing 'disabled_extruders'");
        Py_DECREF(prepare_result);
        Py_DECREF(application);
        Py_DECREF(scene);
        Py_DECREF(slice_message);
        Py_DECREF(build_plate_number);
        return nullptr;
    }
    const Py_ssize_t disabled_count = PySequence_Size(disabled_extruders);
    if (disabled_count < 0)
    {
        Py_DECREF(prepare_result);
        Py_DECREF(application);
        Py_DECREF(scene);
        Py_DECREF(slice_message);
        Py_DECREF(build_plate_number);
        return nullptr;
    }
    if (disabled_count > 0)
    {
        if (PyObject_SetAttrString(job, "_associated_disabled_extruders", disabled_extruders) != 0)
        {
            Py_DECREF(prepare_result);
            Py_DECREF(application);
            Py_DECREF(scene);
            Py_DECREF(slice_message);
            Py_DECREF(build_plate_number);
            return nullptr;
        }
        Py_DECREF(prepare_result);
        Py_DECREF(application);
        Py_DECREF(scene);
        Py_DECREF(slice_message);
        Py_DECREF(build_plate_number);
        if (set_start_job_result(job, "ObjectsWithDisabledExtruder") != 0)
        {
            return nullptr;
        }
        Py_RETURN_NONE;
    }

    PyObject* status = PyDict_GetItemString(prepare_result, "status");
    PyObject* nothing_to_slice = PyUnicode_FromString("nothing_to_slice");
    if (status == nullptr || nothing_to_slice == nullptr)
    {
        Py_XDECREF(nothing_to_slice);
        Py_DECREF(prepare_result);
        Py_DECREF(application);
        Py_DECREF(scene);
        Py_DECREF(slice_message);
        Py_DECREF(build_plate_number);
        return nullptr;
    }
    const int is_nothing_to_slice = PyObject_RichCompareBool(status, nothing_to_slice, Py_EQ);
    Py_DECREF(nothing_to_slice);
    if (is_nothing_to_slice < 0)
    {
        Py_DECREF(prepare_result);
        Py_DECREF(application);
        Py_DECREF(scene);
        Py_DECREF(slice_message);
        Py_DECREF(build_plate_number);
        return nullptr;
    }
    if (is_nothing_to_slice)
    {
        Py_DECREF(prepare_result);
        Py_DECREF(application);
        Py_DECREF(scene);
        Py_DECREF(slice_message);
        Py_DECREF(build_plate_number);
        if (set_start_job_result(job, "NothingToSlice") != 0)
        {
            return nullptr;
        }
        Py_RETURN_NONE;
    }
    Py_DECREF(prepare_result);

    PyObject* uuid_module = PyImport_ImportModule("uuid");
    PyObject* getnode_result = uuid_module != nullptr ? PyObject_CallMethod(uuid_module, "getnode", nullptr) : nullptr;
    Py_XDECREF(uuid_module);
    if (getnode_result == nullptr)
    {
        Py_DECREF(application);
        Py_DECREF(scene);
        Py_DECREF(slice_message);
        Py_DECREF(build_plate_number);
        return nullptr;
    }
    unsigned long long user_id = PyLong_AsUnsignedLongLong(getnode_result);
    Py_DECREF(getnode_result);
    if (PyErr_Occurred())
    {
        Py_DECREF(application);
        Py_DECREF(scene);
        Py_DECREF(slice_message);
        Py_DECREF(build_plate_number);
        return nullptr;
    }
    user_id %= 1ULL << 16;
    PyObject* sentry_id = PyUnicode_FromFormat("%llu", user_id);
    PyObject* cura_version = import_attr("cura.CuraVersion", "CuraVersion");
    if (sentry_id == nullptr || cura_version == nullptr ||
        PyObject_SetAttrString(slice_message, "sentry_id", sentry_id) != 0 ||
        PyObject_SetAttrString(slice_message, "cura_version", cura_version) != 0)
    {
        Py_XDECREF(sentry_id);
        Py_XDECREF(cura_version);
        Py_DECREF(application);
        Py_DECREF(scene);
        Py_DECREF(slice_message);
        Py_DECREF(build_plate_number);
        return nullptr;
    }
    Py_DECREF(sentry_id);
    Py_DECREF(cura_version);

    PyObject* cura_api = PyObject_CallMethod(application, "getCuraAPI", nullptr);
    PyObject* account = cura_api != nullptr ? PyObject_GetAttrString(cura_api, "account") : nullptr;
    Py_XDECREF(cura_api);
    if (account == nullptr)
    {
        Py_DECREF(application);
        Py_DECREF(scene);
        Py_DECREF(slice_message);
        Py_DECREF(build_plate_number);
        return nullptr;
    }
    const int has_account = PyObject_IsTrue(account);
    if (has_account < 0)
    {
        Py_DECREF(account);
        Py_DECREF(application);
        Py_DECREF(scene);
        Py_DECREF(slice_message);
        Py_DECREF(build_plate_number);
        return nullptr;
    }
    if (has_account)
    {
        PyObject* is_logged_in = PyObject_GetAttrString(account, "isLoggedIn");
        PyObject* preferences = PyObject_CallMethod(application, "getPreferences", nullptr);
        PyObject* anonymous_pref = preferences != nullptr ? PyObject_CallMethod(preferences, "getValue", "s", "info/anonymous_engine_crash_report") : nullptr;
        const int logged_in = is_logged_in != nullptr ? PyObject_IsTrue(is_logged_in) : -1;
        const int anonymous_reports = anonymous_pref != nullptr ? PyObject_IsTrue(anonymous_pref) : -1;
        Py_XDECREF(is_logged_in);
        Py_XDECREF(anonymous_pref);
        Py_XDECREF(preferences);
        if (logged_in < 0 || anonymous_reports < 0)
        {
            Py_DECREF(account);
            Py_DECREF(application);
            Py_DECREF(scene);
            Py_DECREF(slice_message);
            Py_DECREF(build_plate_number);
            return nullptr;
        }
        if (logged_in && !anonymous_reports)
        {
            PyObject* print_information = PyObject_CallMethod(application, "getPrintInformation", nullptr);
            PyObject* project_name = print_information != nullptr ? PyObject_GetAttrString(print_information, "baseName") : nullptr;
            PyObject* user_name = PyObject_GetAttrString(account, "userName");
            Py_XDECREF(print_information);
            if (project_name == nullptr || user_name == nullptr ||
                PyObject_SetAttrString(slice_message, "project_name", project_name) != 0 ||
                PyObject_SetAttrString(slice_message, "user_name", user_name) != 0)
            {
                Py_XDECREF(project_name);
                Py_XDECREF(user_name);
                Py_DECREF(account);
                Py_DECREF(application);
                Py_DECREF(scene);
                Py_DECREF(slice_message);
                Py_DECREF(build_plate_number);
                return nullptr;
            }
            Py_DECREF(project_name);
            Py_DECREF(user_name);
        }
    }
    Py_DECREF(account);
    Py_DECREF(application);
    Py_DECREF(scene);
    Py_DECREF(slice_message);
    Py_DECREF(build_plate_number);

    if (set_start_job_result(job, "Finished") != 0)
    {
        return nullptr;
    }
    Py_RETURN_NONE;
}

PyObject* handle_start_slice_job_completion(PyObject*, PyObject* args)
{
    PyObject* backend = nullptr;
    PyObject* job = nullptr;
    if (!PyArg_ParseTuple(args, "OO:handle_start_slice_job_completion", &backend, &job))
    {
        return nullptr;
    }

    PyObject* error_message = PyObject_GetAttrString(backend, "_error_message");
    if (error_message == nullptr)
    {
        return nullptr;
    }
    const int has_error_message = PyObject_IsTrue(error_message);
    if (has_error_message < 0)
    {
        Py_DECREF(error_message);
        return nullptr;
    }
    if (has_error_message)
    {
        PyObject* hide_result = PyObject_CallMethod(error_message, "hide", nullptr);
        if (hide_result == nullptr)
        {
            Py_DECREF(error_message);
            return nullptr;
        }
        Py_DECREF(hide_result);
    }
    Py_DECREF(error_message);

    PyObject* active_job = PyObject_GetAttrString(backend, "_start_slice_job");
    if (active_job == nullptr)
    {
        return nullptr;
    }
    const int same_job = PyObject_RichCompareBool(active_job, job, Py_EQ);
    Py_DECREF(active_job);
    if (same_job < 0)
    {
        return nullptr;
    }
    if (same_job && PyObject_SetAttrString(backend, "_start_slice_job", Py_None) != 0)
    {
        return nullptr;
    }

    PyObject* cancelled = PyObject_CallMethod(job, "isCancelled", nullptr);
    PyObject* job_error = PyObject_CallMethod(job, "getError", nullptr);
    PyObject* job_result = PyObject_CallMethod(job, "getResult", nullptr);
    PyObject* error_result = get_start_job_result_value("Error");
    if (cancelled == nullptr || job_error == nullptr || job_result == nullptr || error_result == nullptr)
    {
        Py_XDECREF(cancelled);
        Py_XDECREF(job_error);
        Py_XDECREF(job_result);
        Py_XDECREF(error_result);
        return nullptr;
    }
    const int is_cancelled = PyObject_IsTrue(cancelled);
    const int has_job_error = PyObject_IsTrue(job_error);
    const int is_error_result = PyObject_RichCompareBool(job_result, error_result, Py_EQ);
    Py_DECREF(cancelled);
    Py_DECREF(job_error);
    Py_DECREF(error_result);
    if (is_cancelled < 0 || has_job_error < 0 || is_error_result < 0)
    {
        Py_DECREF(job_result);
        return nullptr;
    }
    if (is_cancelled || has_job_error || is_error_result)
    {
        Py_DECREF(job_result);
        if (set_backend_state(backend, "Error") != 0 || emit_backend_error(backend, job) != 0)
        {
            return nullptr;
        }
        Py_RETURN_NONE;
    }

    PyObject* cura_application_type = import_attr("cura.CuraApplication", "CuraApplication");
    PyObject* application = cura_application_type != nullptr ? PyObject_CallMethod(cura_application_type, "getInstance", nullptr) : nullptr;
    Py_XDECREF(cura_application_type);
    if (application == nullptr)
    {
        Py_DECREF(job_result);
        return nullptr;
    }
    PyObject* platform_activity = PyObject_GetAttrString(application, "platformActivity");
    if (platform_activity == nullptr)
    {
        Py_DECREF(application);
        Py_DECREF(job_result);
        return nullptr;
    }
    const int has_platform_activity = PyObject_IsTrue(platform_activity);
    Py_DECREF(platform_activity);
    if (has_platform_activity < 0)
    {
        Py_DECREF(application);
        Py_DECREF(job_result);
        return nullptr;
    }

    auto result_matches = [&](const char* name) -> int {
        PyObject* expected = get_start_job_result_value(name);
        if (expected == nullptr)
        {
            return -1;
        }
        const int match = PyObject_RichCompareBool(job_result, expected, Py_EQ);
        Py_DECREF(expected);
        return match;
    };

    int match = result_matches("MaterialIncompatible");
    if (match < 0)
    {
        Py_DECREF(application);
        Py_DECREF(job_result);
        return nullptr;
    }
    if (match == 1)
    {
        Py_DECREF(job_result);
        if (has_platform_activity)
        {
            PyObject* text = create_catalog_text("@info:status",
                "Unable to slice with the current material as it is incompatible with the selected machine or configuration.");
            PyObject* title = create_catalog_text("@info:title", "Unable to slice");
            PyObject* message = (text != nullptr && title != nullptr) ? create_warning_message(text, title) : nullptr;
            Py_XDECREF(text);
            Py_XDECREF(title);
            if (message == nullptr)
            {
                Py_DECREF(application);
                return nullptr;
            }
            const int result = show_backend_message(backend, message);
            Py_DECREF(message);
            if (result != 0 || set_backend_state(backend, "Error") != 0 || emit_backend_error(backend, job) != 0)
            {
                Py_DECREF(application);
                return nullptr;
            }
        }
        else if (set_backend_state(backend, "NotStarted") != 0)
        {
            Py_DECREF(application);
            return nullptr;
        }
        Py_DECREF(application);
        Py_RETURN_NONE;
    }

    match = result_matches("SettingError");
    if (match < 0)
    {
        Py_DECREF(application);
        Py_DECREF(job_result);
        return nullptr;
    }
    if (match == 1)
    {
        Py_DECREF(job_result);
        if (has_platform_activity)
        {
            PyObject* global_stack = PyObject_GetAttrString(backend, "_global_container_stack");
            if (global_stack == nullptr)
            {
                Py_DECREF(application);
                return nullptr;
            }
            const int has_global_stack = PyObject_IsTrue(global_stack);
            if (has_global_stack < 0)
            {
                Py_DECREF(global_stack);
                Py_DECREF(application);
                return nullptr;
            }
            if (!has_global_stack)
            {
                Py_DECREF(global_stack);
                Py_DECREF(application);
                if (call_logger_log("w", "Global container stack not assigned to CuraEngineBackend!") != 0)
                {
                    return nullptr;
                }
                Py_RETURN_NONE;
            }

            PyObject* extruder_manager_class = import_attr("cura.Settings.ExtruderManager", "ExtruderManager");
            PyObject* extruder_manager = extruder_manager_class != nullptr ? PyObject_CallMethod(extruder_manager_class, "getInstance", nullptr) : nullptr;
            Py_XDECREF(extruder_manager_class);
            PyObject* extruders = extruder_manager != nullptr ? PyObject_CallMethod(extruder_manager, "getActiveExtruderStacks", nullptr) : nullptr;
            Py_XDECREF(extruder_manager);
            PyObject* extruder_sequence = extruders != nullptr ? PySequence_Fast(extruders, "active extruder stacks must be a sequence") : nullptr;
            Py_XDECREF(extruders);
            if (extruder_sequence == nullptr)
            {
                Py_DECREF(global_stack);
                Py_DECREF(application);
                return nullptr;
            }

            std::vector<std::string> error_keys;
            const Py_ssize_t extruder_count = PySequence_Fast_GET_SIZE(extruder_sequence);
            for (Py_ssize_t index = 0; index < extruder_count; ++index)
            {
                PyObject* extruder = PySequence_Fast_GET_ITEM(extruder_sequence, index);
                PyObject* keys = PyObject_CallMethod(extruder, "getErrorKeys", nullptr);
                PyObject* keys_sequence = keys != nullptr ? PySequence_Fast(keys, "error keys must be a sequence") : nullptr;
                Py_XDECREF(keys);
                if (keys_sequence == nullptr)
                {
                    Py_DECREF(extruder_sequence);
                    Py_DECREF(global_stack);
                    Py_DECREF(application);
                    return nullptr;
                }
                const Py_ssize_t key_count = PySequence_Fast_GET_SIZE(keys_sequence);
                for (Py_ssize_t key_index = 0; key_index < key_count; ++key_index)
                {
                    error_keys.push_back(as_string(PySequence_Fast_GET_ITEM(keys_sequence, key_index)));
                }
                Py_DECREF(keys_sequence);
            }
            if (extruder_count == 0)
            {
                PyObject* keys = PyObject_CallMethod(global_stack, "getErrorKeys", nullptr);
                PyObject* keys_sequence = keys != nullptr ? PySequence_Fast(keys, "error keys must be a sequence") : nullptr;
                Py_XDECREF(keys);
                if (keys_sequence == nullptr)
                {
                    Py_DECREF(extruder_sequence);
                    Py_DECREF(global_stack);
                    Py_DECREF(application);
                    return nullptr;
                }
                const Py_ssize_t key_count = PySequence_Fast_GET_SIZE(keys_sequence);
                for (Py_ssize_t key_index = 0; key_index < key_count; ++key_index)
                {
                    error_keys.push_back(as_string(PySequence_Fast_GET_ITEM(keys_sequence, key_index)));
                }
                Py_DECREF(keys_sequence);
            }

            std::set<std::string> labels;
            for (const std::string& key : error_keys)
            {
                PyObject* definitions = nullptr;
                for (Py_ssize_t index = -1; index < extruder_count; ++index)
                {
                    PyObject* stack = index < 0 ? global_stack : PySequence_Fast_GET_ITEM(extruder_sequence, index);
                    PyObject* bottom = PyObject_CallMethod(stack, "getBottom", nullptr);
                    definitions = bottom != nullptr ? PyObject_CallMethod(bottom, "findDefinitions", "s", key.c_str()) : nullptr;
                    Py_XDECREF(bottom);
                    if (definitions == nullptr)
                    {
                        Py_DECREF(extruder_sequence);
                        Py_DECREF(global_stack);
                        Py_DECREF(application);
                        return nullptr;
                    }
                    const int has_definitions = PyObject_IsTrue(definitions);
                    if (has_definitions < 0)
                    {
                        Py_DECREF(definitions);
                        Py_DECREF(extruder_sequence);
                        Py_DECREF(global_stack);
                        Py_DECREF(application);
                        return nullptr;
                    }
                    if (has_definitions)
                    {
                        break;
                    }
                    Py_DECREF(definitions);
                    definitions = nullptr;
                }
                if (definitions == nullptr)
                {
                    std::string log_text = "When checking settings for errors, unable to find definition for key: " + key;
                    if (call_logger_log("w", log_text.c_str()) != 0)
                    {
                        Py_DECREF(extruder_sequence);
                        Py_DECREF(global_stack);
                        Py_DECREF(application);
                        return nullptr;
                    }
                    continue;
                }
                PyObject* definition = PySequence_GetItem(definitions, 0);
                PyObject* label = definition != nullptr ? PyObject_GetAttrString(definition, "label") : nullptr;
                if (label == nullptr)
                {
                    Py_XDECREF(definition);
                    Py_DECREF(definitions);
                    Py_DECREF(extruder_sequence);
                    Py_DECREF(global_stack);
                    Py_DECREF(application);
                    return nullptr;
                }
                labels.insert(as_string(label));
                Py_DECREF(label);
                Py_XDECREF(definition);
                Py_DECREF(definitions);
            }
            Py_DECREF(extruder_sequence);
            Py_DECREF(global_stack);

            const std::string label_text = join_labels(labels);
            PyObject* text_template = create_catalog_text("@info:status",
                "Unable to slice with the current settings. The following settings have errors: {0}");
            PyObject* text = text_template != nullptr ? format_text_positional(text_template, label_text.c_str()) : nullptr;
            Py_XDECREF(text_template);
            PyObject* title = create_catalog_text("@info:title", "Unable to slice");
            PyObject* message = (text != nullptr && title != nullptr) ? create_warning_message(text, title) : nullptr;
            Py_XDECREF(text);
            Py_XDECREF(title);
            if (message == nullptr)
            {
                Py_DECREF(application);
                return nullptr;
            }
            const int result = show_backend_message(backend, message);
            Py_DECREF(message);
            if (result != 0 || call_logger_log("w", ("Unable to slice with the current settings. The following settings have errors: " + label_text).c_str()) != 0 ||
                set_backend_state(backend, "Error") != 0 || emit_backend_error(backend, job) != 0)
            {
                Py_DECREF(application);
                return nullptr;
            }
        }
        else if (set_backend_state(backend, "NotStarted") != 0)
        {
            Py_DECREF(application);
            return nullptr;
        }
        Py_DECREF(application);
        Py_RETURN_NONE;
    }

    match = result_matches("ObjectSettingError");
    if (match < 0)
    {
        Py_DECREF(application);
        Py_DECREF(job_result);
        return nullptr;
    }
    if (match == 1)
    {
        Py_DECREF(job_result);
        std::set<std::string> labels;
        PyObject* controller = PyObject_CallMethod(application, "getController", nullptr);
        PyObject* scene = controller != nullptr ? PyObject_CallMethod(controller, "getScene", nullptr) : nullptr;
        PyObject* root = scene != nullptr ? PyObject_CallMethod(scene, "getRoot", nullptr) : nullptr;
        Py_XDECREF(scene);
        Py_XDECREF(controller);
        PyObject* iterator_class = import_attr("UM.Scene.Iterator.DepthFirstIterator", "DepthFirstIterator");
        PyObject* iterator = (iterator_class != nullptr && root != nullptr) ? call_iterator_class(iterator_class, root) : nullptr;
        Py_XDECREF(iterator_class);
        Py_XDECREF(root);
        if (iterator == nullptr)
        {
            Py_DECREF(application);
            return nullptr;
        }
        PyObject* global_stack = PyObject_GetAttrString(backend, "_global_container_stack");
        if (global_stack == nullptr)
        {
            Py_DECREF(iterator);
            Py_DECREF(application);
            return nullptr;
        }
        while (PyObject* node = PyIter_Next(iterator))
        {
            PyObject* stack = call_node_decoration(node, "getStack");
            Py_DECREF(node);
            if (stack == nullptr)
            {
                Py_DECREF(global_stack);
                Py_DECREF(iterator);
                Py_DECREF(application);
                return nullptr;
            }
            const int has_stack = PyObject_IsTrue(stack);
            if (has_stack < 0)
            {
                Py_DECREF(stack);
                Py_DECREF(global_stack);
                Py_DECREF(iterator);
                Py_DECREF(application);
                return nullptr;
            }
            if (!has_stack)
            {
                Py_DECREF(stack);
                continue;
            }
            PyObject* keys = PyObject_CallMethod(stack, "getErrorKeys", nullptr);
            PyObject* key_sequence = keys != nullptr ? PySequence_Fast(keys, "error keys must be a sequence") : nullptr;
            Py_XDECREF(keys);
            if (key_sequence == nullptr)
            {
                Py_DECREF(stack);
                Py_DECREF(global_stack);
                Py_DECREF(iterator);
                Py_DECREF(application);
                return nullptr;
            }
            const Py_ssize_t key_count = PySequence_Fast_GET_SIZE(key_sequence);
            for (Py_ssize_t key_index = 0; key_index < key_count; ++key_index)
            {
                const std::string key = as_string(PySequence_Fast_GET_ITEM(key_sequence, key_index));
                const int has_global_stack = PyObject_IsTrue(global_stack);
                if (has_global_stack < 0)
                {
                    Py_DECREF(key_sequence);
                    Py_DECREF(stack);
                    Py_DECREF(global_stack);
                    Py_DECREF(iterator);
                    Py_DECREF(application);
                    return nullptr;
                }
                if (!has_global_stack)
                {
                    Py_DECREF(key_sequence);
                    Py_DECREF(stack);
                    Py_DECREF(global_stack);
                    Py_DECREF(iterator);
                    Py_DECREF(application);
                    if (call_logger_log("e", "CuraEngineBackend does not have global_container_stack assigned.") != 0)
                    {
                        return nullptr;
                    }
                    Py_RETURN_NONE;
                }
                PyObject* bottom = PyObject_CallMethod(global_stack, "getBottom", nullptr);
                PyObject* definitions = bottom != nullptr ? PyObject_CallMethod(bottom, "findDefinitions", "s", key.c_str()) : nullptr;
                Py_XDECREF(bottom);
                if (definitions == nullptr)
                {
                    Py_DECREF(key_sequence);
                    Py_DECREF(stack);
                    Py_DECREF(global_stack);
                    Py_DECREF(iterator);
                    Py_DECREF(application);
                    return nullptr;
                }
                const int has_definitions = PyObject_IsTrue(definitions);
                if (has_definitions < 0)
                {
                    Py_DECREF(definitions);
                    Py_DECREF(key_sequence);
                    Py_DECREF(stack);
                    Py_DECREF(global_stack);
                    Py_DECREF(iterator);
                    Py_DECREF(application);
                    return nullptr;
                }
                if (!has_definitions)
                {
                    Py_DECREF(definitions);
                    std::string log_text = "When checking settings for errors, unable to find definition for key " + key + " in per-object stack.";
                    if (call_logger_log("e", log_text.c_str()) != 0)
                    {
                        Py_DECREF(key_sequence);
                        Py_DECREF(stack);
                        Py_DECREF(global_stack);
                        Py_DECREF(iterator);
                        Py_DECREF(application);
                        return nullptr;
                    }
                    continue;
                }
                PyObject* definition = PySequence_GetItem(definitions, 0);
                PyObject* label = definition != nullptr ? PyObject_GetAttrString(definition, "label") : nullptr;
                if (label == nullptr)
                {
                    Py_XDECREF(definition);
                    Py_DECREF(definitions);
                    Py_DECREF(key_sequence);
                    Py_DECREF(stack);
                    Py_DECREF(global_stack);
                    Py_DECREF(iterator);
                    Py_DECREF(application);
                    return nullptr;
                }
                labels.insert(as_string(label));
                Py_DECREF(label);
                Py_XDECREF(definition);
                Py_DECREF(definitions);
            }
            Py_DECREF(key_sequence);
            Py_DECREF(stack);
        }
        Py_DECREF(iterator);
        Py_DECREF(global_stack);
        if (PyErr_Occurred())
        {
            Py_DECREF(application);
            return nullptr;
        }

        const std::string label_text = join_labels(labels);
        PyObject* text_template = create_catalog_text("@info:status",
            "Unable to slice due to some per-model settings. The following settings have errors on one or more models: {error_labels}");
        PyObject* text = text_template != nullptr ? format_text_named(text_template, "error_labels", label_text.c_str()) : nullptr;
        Py_XDECREF(text_template);
        PyObject* title = create_catalog_text("@info:title", "Unable to slice");
        PyObject* message = (text != nullptr && title != nullptr) ? create_warning_message(text, title) : nullptr;
        Py_XDECREF(text);
        Py_XDECREF(title);
        if (message == nullptr)
        {
            Py_DECREF(application);
            return nullptr;
        }
        const int result = show_backend_message(backend, message);
        Py_DECREF(message);
        if (result != 0 || call_logger_log("w", ("Unable to slice due to per-object settings. The following settings have errors on one or more models: " + label_text).c_str()) != 0 ||
            set_backend_state(backend, "Error") != 0 || emit_backend_error(backend, job) != 0)
        {
            Py_DECREF(application);
            return nullptr;
        }
        Py_DECREF(application);
        Py_RETURN_NONE;
    }

    match = result_matches("BuildPlateError");
    if (match < 0)
    {
        Py_DECREF(application);
        Py_DECREF(job_result);
        return nullptr;
    }
    if (match == 1)
    {
        Py_DECREF(job_result);
        if (has_platform_activity)
        {
            PyObject* text = create_catalog_text("@info:status", "Unable to slice because the prime tower or prime position(s) are invalid.");
            PyObject* title = create_catalog_text("@info:title", "Unable to slice");
            PyObject* message = (text != nullptr && title != nullptr) ? create_warning_message(text, title) : nullptr;
            Py_XDECREF(text);
            Py_XDECREF(title);
            if (message == nullptr)
            {
                Py_DECREF(application);
                return nullptr;
            }
            const int result = show_backend_message(backend, message);
            Py_DECREF(message);
            if (result != 0 || set_backend_state(backend, "Error") != 0 || emit_backend_error(backend, job) != 0)
            {
                Py_DECREF(application);
                return nullptr;
            }
            Py_DECREF(application);
            Py_RETURN_NONE;
        }
        if (set_backend_state(backend, "NotStarted") != 0)
        {
            Py_DECREF(application);
            return nullptr;
        }
        Py_DECREF(application);
        Py_RETURN_NONE;
    }

    match = result_matches("ObjectsWithDisabledExtruder");
    if (match < 0)
    {
        Py_DECREF(application);
        Py_DECREF(job_result);
        return nullptr;
    }
    if (match == 1)
    {
        Py_DECREF(job_result);
        PyObject* required_extruders = PyObject_CallMethod(job, "getAssociatedDisabledExtruders", nullptr);
        if (required_extruders == nullptr || PyObject_SetAttrString(backend, "_required_extruders", required_extruders) != 0)
        {
            Py_XDECREF(required_extruders);
            Py_DECREF(application);
            return nullptr;
        }
        PyObject* sequence = PySequence_Fast(required_extruders, "disabled extruders must be a sequence");
        Py_DECREF(required_extruders);
        PyObject* global_stack = PyObject_GetAttrString(backend, "_global_container_stack");
        PyObject* extruder_list = global_stack != nullptr ? PyObject_GetAttrString(global_stack, "extruderList") : nullptr;
        PyObject* extruder_sequence = extruder_list != nullptr ? PySequence_Fast(extruder_list, "extruderList must be a sequence") : nullptr;
        Py_XDECREF(extruder_list);
        Py_XDECREF(global_stack);
        if (sequence == nullptr || extruder_sequence == nullptr)
        {
            Py_XDECREF(sequence);
            Py_XDECREF(extruder_sequence);
            Py_DECREF(application);
            return nullptr;
        }
        std::ostringstream html_list;
        const Py_ssize_t count = PySequence_Fast_GET_SIZE(sequence);
        for (Py_ssize_t index = 0; index < count; ++index)
        {
            const long extruder_index = PyLong_AsLong(PySequence_Fast_GET_ITEM(sequence, index));
            if (PyErr_Occurred() || extruder_index < 0 || extruder_index >= PySequence_Fast_GET_SIZE(extruder_sequence))
            {
                Py_DECREF(sequence);
                Py_DECREF(extruder_sequence);
                Py_DECREF(application);
                return nullptr;
            }
            PyObject* extruder = PySequence_Fast_GET_ITEM(extruder_sequence, extruder_index);
            PyObject* definition = PyObject_GetAttrString(extruder, "definition");
            PyObject* name = definition != nullptr ? PyObject_CallMethod(definition, "getName", nullptr) : nullptr;
            if (name == nullptr)
            {
                Py_XDECREF(definition);
                Py_DECREF(sequence);
                Py_DECREF(extruder_sequence);
                Py_DECREF(application);
                return nullptr;
            }
            html_list << "<li>" << as_string(name) << "</li>";
            Py_DECREF(name);
            Py_XDECREF(definition);
        }
        Py_DECREF(sequence);
        Py_DECREF(extruder_sequence);

        const std::string text_template = "<html>Unable to slice because there are objects associated with at least one disabled extruder:<ul><b>" + html_list.str() + "</b></ul></html>";
        PyObject* text = create_catalog_text("@message", text_template.c_str());
        PyObject* title = create_catalog_text("@info:title", "Unable to slice");
        PyObject* message = (text != nullptr && title != nullptr) ? create_warning_message(text, title) : nullptr;
        Py_XDECREF(text);
        Py_XDECREF(title);
        if (message == nullptr)
        {
            Py_DECREF(application);
            return nullptr;
        }
        PyObject* action_name = create_catalog_text("@button", "Enable required extruder(s)");
        PyObject* action_description = create_catalog_text("@label", "Automatically enable the required extruder(s)");
        PyObject* action_callback = PyObject_GetAttrString(backend, "_onMessageActionTriggered");
        if (action_name == nullptr || action_description == nullptr || action_callback == nullptr ||
            add_message_action(message, "enable_extruders", action_name, "", action_description) != 0 ||
            connect_message_action(message, action_callback) != 0)
        {
            Py_XDECREF(action_name);
            Py_XDECREF(action_description);
            Py_XDECREF(action_callback);
            Py_DECREF(message);
            Py_DECREF(application);
            return nullptr;
        }
        Py_DECREF(action_name);
        Py_DECREF(action_description);
        Py_DECREF(action_callback);
        const int result = show_backend_message(backend, message);
        Py_DECREF(message);
        if (result != 0 || set_backend_state(backend, "Error") != 0 || emit_backend_error(backend, job) != 0)
        {
            Py_DECREF(application);
            return nullptr;
        }
        Py_DECREF(application);
        Py_RETURN_NONE;
    }

    match = result_matches("NothingToSlice");
    if (match < 0)
    {
        Py_DECREF(application);
        Py_DECREF(job_result);
        return nullptr;
    }
    if (match == 1)
    {
        Py_DECREF(job_result);
        if (has_platform_activity)
        {
            PyObject* text = create_catalog_text("@info:status",
                "Please review settings and check if your models:\n- Fit within the build volume\n- Are not all set as modifier meshes");
            PyObject* title = create_catalog_text("@info:title", "Unable to slice");
            PyObject* message = (text != nullptr && title != nullptr) ? create_warning_message(text, title) : nullptr;
            Py_XDECREF(text);
            Py_XDECREF(title);
            if (message == nullptr)
            {
                Py_DECREF(application);
                return nullptr;
            }
            const int result = show_backend_message(backend, message);
            Py_DECREF(message);
            if (result != 0 || set_backend_state(backend, "Error") != 0 || emit_backend_error(backend, job) != 0)
            {
                Py_DECREF(application);
                return nullptr;
            }
        }
        else if (set_backend_state(backend, "NotStarted") != 0)
        {
            Py_DECREF(application);
            return nullptr;
        }
        PyObject* invoke_result = PyObject_CallMethod(backend, "_invokeSlice", nullptr);
        if (invoke_result == nullptr)
        {
            Py_DECREF(application);
            return nullptr;
        }
        Py_DECREF(invoke_result);
        Py_DECREF(application);
        Py_RETURN_NONE;
    }

    PyObject* socket = PyObject_GetAttrString(backend, "_socket");
    PyObject* slice_message = PyObject_CallMethod(job, "getSliceMessage", nullptr);
    PyObject* send_result = (socket != nullptr && slice_message != nullptr) ? PyObject_CallMethod(socket, "sendMessage", "O", slice_message) : nullptr;
    Py_XDECREF(socket);
    Py_XDECREF(slice_message);
    if (send_result == nullptr)
    {
        Py_DECREF(application);
        Py_DECREF(job_result);
        return nullptr;
    }
    const int immediate_success = PyObject_IsTrue(send_result);
    Py_DECREF(send_result);
    if (immediate_success < 0)
    {
        Py_DECREF(application);
        Py_DECREF(job_result);
        return nullptr;
    }

    PyObject* use_external_backend = PyObject_CallMethod(application, "getUseExternalBackend", nullptr);
    const int external_backend = use_external_backend != nullptr ? PyObject_IsTrue(use_external_backend) : -1;
    Py_XDECREF(use_external_backend);
    if (external_backend < 0)
    {
        Py_DECREF(application);
        Py_DECREF(job_result);
        return nullptr;
    }
    if (!external_backend && !immediate_success)
    {
        const char* error_text = "Unable to send the model data to the engine. Please try again, or contact support.";
        PyObject* last_socket_error = PyObject_GetAttrString(backend, "_last_socket_error");
        const int has_socket_error = last_socket_error != nullptr ? PyObject_IsTrue(last_socket_error) : 0;
        if (last_socket_error != nullptr && has_socket_error > 0)
        {
            PyObject* error_code = PyObject_CallMethod(last_socket_error, "getErrorCode", nullptr);
            PyObject* arcus_module = PyImport_ImportModule("pyArcus");
            PyObject* error_code_type = arcus_module != nullptr ? PyObject_GetAttrString(arcus_module, "ErrorCode") : nullptr;
            PyObject* message_too_big = error_code_type != nullptr ? PyObject_GetAttrString(error_code_type, "MessageTooBigError") : nullptr;
            const int is_message_too_big = (error_code != nullptr && message_too_big != nullptr) ? PyObject_RichCompareBool(error_code, message_too_big, Py_EQ) : -1;
            Py_XDECREF(error_code);
            Py_XDECREF(message_too_big);
            Py_XDECREF(error_code_type);
            Py_XDECREF(arcus_module);
            if (is_message_too_big < 0)
            {
                Py_XDECREF(last_socket_error);
                Py_DECREF(application);
                Py_DECREF(job_result);
                return nullptr;
            }
            if (is_message_too_big)
            {
                error_text = "Unable to send the model data to the engine. Please try to use a less detailed model, or reduce the number of instances.";
            }
        }
        Py_XDECREF(last_socket_error);

        PyObject* text = create_catalog_text("@info:status", error_text);
        PyObject* title = create_catalog_text("@info:title", "Unable to slice");
        PyObject* message = (text != nullptr && title != nullptr) ? create_warning_message(text, title) : nullptr;
        Py_XDECREF(text);
        Py_XDECREF(title);
        if (message == nullptr)
        {
            Py_DECREF(application);
            Py_DECREF(job_result);
            return nullptr;
        }
        const int result = show_backend_message(backend, message);
        Py_DECREF(message);
        if (result != 0 || set_backend_state(backend, "Error") != 0 || emit_backend_error(backend, job) != 0)
        {
            Py_DECREF(application);
            Py_DECREF(job_result);
            return nullptr;
        }
        Py_DECREF(application);
        Py_DECREF(job_result);
        Py_RETURN_NONE;
    }

    if (set_backend_state(backend, "Processing") != 0)
    {
        Py_DECREF(application);
        Py_DECREF(job_result);
        return nullptr;
    }

    const double current_time = std::chrono::duration<double>(std::chrono::system_clock::now().time_since_epoch()).count();
    PyObject* time_value = PyFloat_FromDouble(current_time);
    if (time_value == nullptr || PyObject_SetAttrString(backend, "_time_send_message", time_value) != 0)
    {
        Py_XDECREF(time_value);
        Py_DECREF(application);
        Py_DECREF(job_result);
        return nullptr;
    }
    Py_DECREF(time_value);

    PyObject* time_start_process = PyObject_GetAttrString(backend, "_time_start_process");
    const int has_time_start = time_start_process != nullptr ? PyObject_IsTrue(time_start_process) : -1;
    const double start_time = (time_start_process != nullptr && has_time_start > 0) ? PyFloat_AsDouble(time_start_process) : 0.0;
    if (has_time_start < 0 || (has_time_start > 0 && PyErr_Occurred()))
    {
        Py_XDECREF(time_start_process);
        Py_DECREF(application);
        Py_DECREF(job_result);
        return nullptr;
    }
    Py_XDECREF(time_start_process);
    if (has_time_start > 0)
    {
        PyObject* duration = PyFloat_FromDouble(current_time - start_time);
        if (duration == nullptr || call_logger_log("d", "Sending slice message took %s seconds", duration) != 0)
        {
            Py_XDECREF(duration);
            Py_DECREF(application);
            Py_DECREF(job_result);
            return nullptr;
        }
        Py_DECREF(duration);
    }

    Py_DECREF(application);
    Py_DECREF(job_result);
    Py_RETURN_NONE;
}

int dict_truth_value(PyObject* dict, const char* key)
{
    PyObject* value = PyDict_GetItemString(dict, key);
    if (value == nullptr)
    {
        PyErr_Format(PyExc_KeyError, "missing setting '%s'", key);
        return -1;
    }
    return PyObject_IsTrue(value);
}

std::string dict_utf8_string(PyObject* dict, const char* key)
{
    PyObject* value = PyDict_GetItemString(dict, key);
    if (value == nullptr)
    {
        PyErr_Format(PyExc_KeyError, "missing setting '%s'", key);
        return {};
    }
    if (!PyUnicode_Check(value))
    {
        PyErr_Format(PyExc_TypeError, "setting '%s' must be a string", key);
        return {};
    }
    PyObject* bytes = PyUnicode_AsUTF8String(value);
    if (bytes == nullptr)
    {
        return {};
    }
    char* data = nullptr;
    Py_ssize_t size = 0;
    if (PyBytes_AsStringAndSize(bytes, &data, &size) < 0)
    {
        Py_DECREF(bytes);
        return {};
    }
    std::string result(data, static_cast<std::size_t>(size));
    Py_DECREF(bytes);
    return result;
}

PyObject* update_global_settings_for_start_gcode(PyObject*, PyObject* args)
{
    PyObject* settings = nullptr;
    PyObject* global_stack = nullptr;
    if (!PyArg_ParseTuple(args, "OO:update_global_settings_for_start_gcode", &settings, &global_stack))
    {
        return nullptr;
    }
    if (!PyDict_Check(settings))
    {
        PyErr_SetString(PyExc_TypeError, "settings must be a dict");
        return nullptr;
    }

    std::string start_gcode = dict_utf8_string(settings, "machine_start_gcode");
    if (PyErr_Occurred())
    {
        return nullptr;
    }
    start_gcode = std::regex_replace(start_gcode, std::regex(";[^\\n]+(\\n|$)"), "\n");

    const int bed_prepend = dict_truth_value(settings, "material_bed_temp_prepend");
    if (bed_prepend < 0)
    {
        return nullptr;
    }
    if (bed_prepend)
    {
        const bool found = std::regex_search(start_gcode, std::regex("\\{(material_bed_temperature|material_bed_temperature_layer_0)(,\\s?\\w+)?\\}"));
        PyObject* value = found ? Py_False : Py_True;
        if (PyDict_SetItemString(settings, "material_bed_temp_prepend", value) < 0)
        {
            return nullptr;
        }
    }

    const int print_prepend = dict_truth_value(settings, "material_print_temp_prepend");
    if (print_prepend < 0)
    {
        return nullptr;
    }
    if (print_prepend)
    {
        const bool found = std::regex_search(
            start_gcode,
            std::regex("\\{(material_print_temperature|material_print_temperature_layer_0|default_material_print_temperature|material_initial_print_temperature|material_final_print_temperature|material_standby_temperature|print_temperature)(,\\s?\\w+)?\\}"));
        PyObject* value = found ? Py_False : Py_True;
        if (PyDict_SetItemString(settings, "material_print_temp_prepend", value) < 0)
        {
            return nullptr;
        }
    }

    PyObject* offsetting = PyObject_CallMethod(global_stack, "getMetaDataEntry", "sO", "nozzle_offsetting_for_disallowed_areas", Py_True);
    if (offsetting == nullptr)
    {
        return nullptr;
    }
    const int set_result = PyDict_SetItemString(settings, "nozzle_offsetting_for_disallowed_areas", offsetting);
    Py_DECREF(offsetting);
    if (set_result < 0)
    {
        return nullptr;
    }
    Py_RETURN_NONE;
}

bool parse_numbered_name(const std::string& name, std::string& original_name, long& index)
{
    if (name.size() < 4 || name.back() != ')')
    {
        original_name = name;
        index = 0;
        return false;
    }
    const std::size_t open = name.rfind('(');
    if (open == std::string::npos || open == 0 || open + 1 >= name.size() - 1)
    {
        original_name = name;
        index = 0;
        return false;
    }
    const std::string digits = name.substr(open + 1, name.size() - open - 2);
    if (!std::all_of(digits.begin(), digits.end(), [](char value) { return value >= '0' && value <= '9'; }))
    {
        original_name = name;
        index = 0;
        return false;
    }
    try
    {
        original_name = name.substr(0, open);
        index = std::stol(digits);
        return true;
    }
    catch (const std::exception&)
    {
        original_name = name;
        index = 0;
        return false;
    }
}

bool parse_long_digits(const std::string& digits, long& value)
{
    if (digits.empty() || !std::all_of(digits.begin(), digits.end(), [](char character) { return character >= '0' && character <= '9'; }))
    {
        return false;
    }
    try
    {
        value = std::stol(digits);
        return true;
    }
    catch (const std::exception&)
    {
        return false;
    }
}

long support_settings_count(PyObject* stack)
{
    PyObject* top = PyObject_CallMethod(stack, "getTop", nullptr);
    if (top == nullptr)
    {
        return -1;
    }
    PyObject* keys = PyObject_CallMethod(top, "getAllKeys", nullptr);
    if (keys == nullptr)
    {
        Py_DECREF(top);
        return -1;
    }
    PyObject* sequence = PySequence_Fast(keys, "setting keys must be a sequence");
    Py_DECREF(keys);
    if (sequence == nullptr)
    {
        Py_DECREF(top);
        return -1;
    }
    long count = 0;
    const Py_ssize_t size = PySequence_Fast_GET_SIZE(sequence);
    for (Py_ssize_t index = 0; index < size; ++index)
    {
        PyObject* key = PySequence_Fast_GET_ITEM(sequence, index);
        PyObject* instance = PyObject_CallMethod(top, "getInstance", "O", key);
        if (instance == nullptr)
        {
            Py_DECREF(sequence);
            Py_DECREF(top);
            return -1;
        }
        PyObject* definition = PyObject_GetAttrString(instance, "definition");
        Py_DECREF(instance);
        if (definition == nullptr)
        {
            Py_DECREF(sequence);
            Py_DECREF(top);
            return -1;
        }
        PyObject* is_ancestor = PyObject_CallMethod(definition, "isAncestor", "s", "support");
        Py_DECREF(definition);
        if (is_ancestor == nullptr)
        {
            Py_DECREF(sequence);
            Py_DECREF(top);
            return -1;
        }
        const int result = PyObject_IsTrue(is_ancestor);
        Py_DECREF(is_ancestor);
        if (result < 0)
        {
            Py_DECREF(sequence);
            Py_DECREF(top);
            return -1;
        }
        if (result)
        {
            ++count;
        }
    }
    Py_DECREF(sequence);
    Py_DECREF(top);
    return count;
}

PyObject* build_objects_model_entries_from_raw(PyObject* entries, const char* group_prefix, int user_defined_print_order,
                                               PyObject* print_order_initializer)
{
    PyObject* sequence = PySequence_Fast(entries, "entries must be a sequence");
    if (sequence == nullptr)
    {
        return nullptr;
    }

    std::vector<ObjectModelEntry> handled;
    std::map<std::string, ObjectNameInfo> names;
    std::vector<std::string> name_order;
    const Py_ssize_t size = PySequence_Fast_GET_SIZE(sequence);
    handled.reserve(static_cast<std::size_t>(size));
    for (Py_ssize_t index = 0; index < size; ++index)
    {
        PyObject* item = PySequence_Fast_GET_ITEM(sequence, index);
        ObjectModelEntry entry;
        entry.node = get_item(item, "node");
        entry.name = as_string(get_item(item, "name"));
        const int is_group = as_bool(get_item(item, "is_group"));
        const int is_sliceable = as_bool(get_item(item, "is_sliceable"));
        const int parent_is_group = as_bool(get_item(item, "parent_is_group"));
        const int filter_current_plate = as_bool(get_item(item, "filter_current_build_plate"));
        if (is_group < 0 || is_sliceable < 0 || parent_is_group < 0 || filter_current_plate < 0)
        {
            Py_DECREF(sequence);
            return nullptr;
        }
        entry.is_group = is_group == 1;
        entry.is_sliceable = is_sliceable == 1;
        entry.parent_is_group = parent_is_group == 1;
        entry.filter_current_plate = filter_current_plate == 1;
        entry.build_plate_object = none_for_optional(get_item(item, "buildplate_number"));
        entry.build_plate = as_long(entry.build_plate_object);
        entry.active_build_plate = as_long(get_item(item, "active_buildplate_number"));
        const int selected = as_bool(get_item(item, "selected"));
        const int outside_build_area = as_bool(get_item(item, "outside_build_area"));
        if (selected < 0 || outside_build_area < 0)
        {
            Py_DECREF(sequence);
            return nullptr;
        }
        entry.selected = selected == 1;
        entry.outside_build_area = outside_build_area == 1;
        entry.stack = none_for_optional(get_item(item, "stack"));
        const int anti_overhang = as_bool(get_item(item, "anti_overhang"));
        const int support_mesh = as_bool(get_item(item, "support_mesh"));
        const int cutting_mesh = as_bool(get_item(item, "cutting_mesh"));
        const int infill_mesh = as_bool(get_item(item, "infill_mesh"));
        if (anti_overhang < 0 || support_mesh < 0 || cutting_mesh < 0 || infill_mesh < 0)
        {
            Py_DECREF(sequence);
            return nullptr;
        }
        entry.anti_overhang = anti_overhang == 1;
        entry.support_mesh = support_mesh == 1;
        entry.cutting_mesh = cutting_mesh == 1;
        entry.infill_mesh = infill_mesh == 1;
        entry.extruder_position = none_for_optional(get_item(item, "extruder_position"));
        entry.print_order = as_long(get_item(item, "print_order"));
        entry.discovery_index = as_long(get_item(item, "discovery_index"), index);
        int build_plate_matches = 0;
        if (entry.build_plate_object != Py_None)
        {
            build_plate_matches = object_equals_long(entry.build_plate_object, entry.active_build_plate);
            if (build_plate_matches < 0)
            {
                Py_DECREF(sequence);
                return nullptr;
            }
        }
        if (entry.node == nullptr || (!entry.is_sliceable && !entry.is_group) || entry.parent_is_group ||
            (entry.filter_current_plate && !build_plate_matches))
        {
            continue;
        }

        bool name_handled_as_group = false;
        bool force_rename = false;
        std::string original_name;
        long name_index = 0;
        if (entry.is_group)
        {
            original_name = group_prefix;
            if (starts_with(entry.name, group_prefix))
            {
                const std::size_t marker = entry.name.rfind('#');
                if (marker != std::string::npos && parse_long_digits(entry.name.substr(marker + 1), name_index))
                {
                    name_handled_as_group = true;
                }
            }
            else if (entry.name.empty())
            {
                force_rename = true;
                name_handled_as_group = true;
            }
        }
        if (!entry.is_group || !name_handled_as_group)
        {
            parse_numbered_name(entry.name, original_name, name_index);
        }
        handled.push_back(entry);
        ObjectModelEntry* stored = &handled.back();
        if (names.find(original_name) == names.end())
        {
            name_order.push_back(original_name);
            names[original_name].is_group = entry.is_group;
        }
        ObjectNameInfo& info = names[original_name];
        if (!force_rename && info.indexed.find(name_index) == info.indexed.end())
        {
            info.indexed[name_index] = stored;
        }
        else
        {
            info.rename.push_back(stored);
        }
    }

    std::vector<ObjectModelEntry*> all_nodes;
    long model_order = 0;
    for (const std::string& ordered_name : name_order)
    {
        ObjectNameInfo& name_info = names[ordered_name];
        for (auto& indexed_pair : name_info.indexed)
        {
            indexed_pair.second->model_order = model_order++;
            all_nodes.push_back(indexed_pair.second);
        }
        long current_index = 0;
        for (ObjectModelEntry* entry : name_info.rename)
        {
            ++current_index;
            while (name_info.indexed.find(current_index) != name_info.indexed.end())
            {
                ++current_index;
            }
            entry->name = name_info.is_group ? ordered_name + "#" + std::to_string(current_index) :
                ordered_name + "(" + std::to_string(current_index) + ")";
            PyObject* rename_result = PyObject_CallMethod(entry->node, "setName", "s", entry->name.c_str());
            if (rename_result == nullptr)
            {
                Py_DECREF(sequence);
                return nullptr;
            }
            Py_DECREF(rename_result);
            entry->model_order = model_order++;
            all_nodes.push_back(entry);
        }
    }

    if (user_defined_print_order && print_order_initializer != Py_None)
    {
        PyObject* handled_nodes = PyList_New(0);
        if (handled_nodes == nullptr)
        {
            Py_DECREF(sequence);
            return nullptr;
        }
        std::vector<ObjectModelEntry*> initialization_nodes = all_nodes;
        std::sort(initialization_nodes.begin(), initialization_nodes.end(), [](const auto* left, const auto* right) {
            return left->model_order < right->model_order;
        });
        for (const ObjectModelEntry* entry : initialization_nodes)
        {
            if (PyList_Append(handled_nodes, entry->node) < 0)
            {
                Py_DECREF(handled_nodes);
                Py_DECREF(sequence);
                return nullptr;
            }
        }
        PyObject* initialized = PyObject_CallFunctionObjArgs(print_order_initializer, handled_nodes, nullptr);
        Py_DECREF(handled_nodes);
        if (initialized == nullptr)
        {
            Py_DECREF(sequence);
            return nullptr;
        }
        Py_DECREF(initialized);
        for (ObjectModelEntry* entry : all_nodes)
        {
            PyObject* print_order = PyObject_GetAttrString(entry->node, "printOrder");
            if (print_order == nullptr)
            {
                Py_DECREF(sequence);
                return nullptr;
            }
            entry->print_order = as_long(print_order);
            Py_DECREF(print_order);
        }
    }

    std::sort(all_nodes.begin(), all_nodes.end(), [user_defined_print_order](const auto* left, const auto* right) {
        if (!user_defined_print_order)
        {
            return left->name < right->name;
        }
        return left->print_order == right->print_order ? left->model_order < right->model_order : left->print_order < right->print_order;
    });

    PyObject* result = PyList_New(0);
    for (ObjectModelEntry* entry : all_nodes)
    {
        std::string mesh_type;
        long settings_count = 0;
        if (entry->stack != Py_None)
        {
            PyObject* top = PyObject_CallMethod(entry->stack, "getTop", nullptr);
            if (top == nullptr)
            {
                Py_DECREF(result);
                Py_DECREF(sequence);
                return nullptr;
            }
            PyObject* count = PyObject_CallMethod(top, "getNumInstances", nullptr);
            Py_DECREF(top);
            if (count == nullptr)
            {
                Py_DECREF(result);
                Py_DECREF(sequence);
                return nullptr;
            }
            settings_count = PyLong_AsLong(count);
            Py_DECREF(count);
            if (PyErr_Occurred())
            {
                Py_DECREF(result);
                Py_DECREF(sequence);
                return nullptr;
            }
            if (entry->anti_overhang)
            {
                mesh_type = "anti_overhang_mesh";
                settings_count = 0;
            }
            else if (entry->support_mesh)
            {
                mesh_type = "support_mesh";
                settings_count -= 1;
                if (settings_count > 0)
                {
                    settings_count = support_settings_count(entry->stack);
                    if (settings_count < 0)
                    {
                        Py_DECREF(result);
                        Py_DECREF(sequence);
                        return nullptr;
                    }
                }
            }
            else if (entry->cutting_mesh)
            {
                mesh_type = "cutting_mesh";
                settings_count -= 1;
            }
            else if (entry->infill_mesh)
            {
                mesh_type = "infill_mesh";
                settings_count -= 1;
            }
        }

        long extruder_number = entry->extruder_position == Py_None ? -1 : as_long(entry->extruder_position, -1);
        if (entry->anti_overhang || entry->is_group)
        {
            extruder_number = -1;
        }
        const std::string display_name = user_defined_print_order ? std::to_string(entry->print_order) + ". " + entry->name : entry->name;
        PyObject* row = PyDict_New();
        PyObject* name = PyUnicode_FromString(display_name.c_str());
        PyObject* selected = PyBool_FromLong(entry->selected);
        PyObject* outside = PyBool_FromLong(entry->outside_build_area);
        PyObject* build_plate = entry->build_plate_object;
        Py_INCREF(build_plate);
        PyObject* extruder = PyLong_FromLong(extruder_number);
        PyObject* settings = PyLong_FromLong(settings_count);
        PyObject* mesh = PyUnicode_FromString(mesh_type.c_str());
        if (row == nullptr || name == nullptr || selected == nullptr || outside == nullptr || build_plate == nullptr ||
            extruder == nullptr || settings == nullptr || mesh == nullptr)
        {
            Py_XDECREF(row);
            Py_XDECREF(name);
            Py_XDECREF(selected);
            Py_XDECREF(outside);
            Py_XDECREF(build_plate);
            Py_XDECREF(extruder);
            Py_XDECREF(settings);
            Py_XDECREF(mesh);
            Py_DECREF(result);
            Py_DECREF(sequence);
            return nullptr;
        }
        PyDict_SetItemString(row, "name", name);
        PyDict_SetItemString(row, "selected", selected);
        PyDict_SetItemString(row, "outside_build_area", outside);
        PyDict_SetItemString(row, "buildplate_number", build_plate);
        PyDict_SetItemString(row, "extruder_number", extruder);
        PyDict_SetItemString(row, "per_object_settings_count", settings);
        PyDict_SetItemString(row, "mesh_type", mesh);
        PyDict_SetItemString(row, "node", entry->node);
        Py_DECREF(name);
        Py_DECREF(selected);
        Py_DECREF(outside);
        Py_DECREF(build_plate);
        Py_DECREF(extruder);
        Py_DECREF(settings);
        Py_DECREF(mesh);
        PyList_Append(result, row);
        Py_DECREF(row);
    }
    Py_DECREF(sequence);
    return result;
}

PyObject* call_node_method(PyObject* node, const char* method)
{
    return PyObject_CallMethod(node, method, nullptr);
}

PyObject* call_node_decoration(PyObject* node, const char* decoration)
{
    return PyObject_CallMethod(node, "callDecoration", "s", decoration);
}

int set_dict_item_steals(PyObject* dict, const char* key, PyObject* value)
{
    if (value == nullptr)
    {
        return -1;
    }
    const int result = PyDict_SetItemString(dict, key, value);
    Py_DECREF(value);
    return result;
}

PyObject* build_objects_model_entries_from_nodes(PyObject*, PyObject* args)
{
    PyObject* nodes = nullptr;
    const char* group_prefix = nullptr;
    long active_build_plate = 0;
    int filter_current_build_plate = 0;
    int user_defined_print_order = 0;
    PyObject* selection_checker = nullptr;
    PyObject* print_order_initializer = Py_None;
    if (!PyArg_ParseTuple(args, "OslppO|O:build_objects_model_entries_from_nodes", &nodes, &group_prefix, &active_build_plate,
                          &filter_current_build_plate, &user_defined_print_order, &selection_checker, &print_order_initializer))
    {
        return nullptr;
    }
    PyObject* sequence = PySequence_Fast(nodes, "nodes must be a sequence");
    if (sequence == nullptr)
    {
        return nullptr;
    }
    PyObject* raw_entries = PyList_New(0);
    if (raw_entries == nullptr)
    {
        Py_DECREF(sequence);
        return nullptr;
    }

    const Py_ssize_t size = PySequence_Fast_GET_SIZE(sequence);
    for (Py_ssize_t index = 0; index < size; ++index)
    {
        PyObject* node = PySequence_Fast_GET_ITEM(sequence, index);
        PyObject* parent = call_node_method(node, "getParent");
        if (parent == nullptr)
        {
            Py_DECREF(raw_entries);
            Py_DECREF(sequence);
            return nullptr;
        }
        PyObject* is_group = call_node_decoration(node, "isGroup");
        if (is_group == nullptr)
        {
            Py_DECREF(parent);
            Py_DECREF(raw_entries);
            Py_DECREF(sequence);
            return nullptr;
        }
        PyObject* is_sliceable = call_node_decoration(node, "isSliceable");
        if (is_sliceable == nullptr)
        {
            Py_DECREF(parent);
            Py_DECREF(is_group);
            Py_DECREF(raw_entries);
            Py_DECREF(sequence);
            return nullptr;
        }
        PyObject* parent_is_group = (parent != Py_None) ? call_node_decoration(parent, "isGroup") : PyBool_FromLong(0);
        if (parent_is_group == nullptr)
        {
            Py_DECREF(parent);
            Py_DECREF(is_group);
            Py_DECREF(is_sliceable);
            Py_DECREF(raw_entries);
            Py_DECREF(sequence);
            return nullptr;
        }
        const int is_group_value = as_bool(is_group);
        const int is_sliceable_value = as_bool(is_sliceable);
        const int parent_is_group_value = as_bool(parent_is_group);
        if (is_group_value < 0 || is_sliceable_value < 0 || parent_is_group_value < 0)
        {
            Py_DECREF(parent);
            Py_DECREF(is_group);
            Py_DECREF(is_sliceable);
            Py_DECREF(parent_is_group);
            Py_DECREF(raw_entries);
            Py_DECREF(sequence);
            return nullptr;
        }
        if ((!is_sliceable_value && !is_group_value) || parent_is_group_value)
        {
            Py_DECREF(parent);
            Py_DECREF(is_group);
            Py_DECREF(is_sliceable);
            Py_DECREF(parent_is_group);
            continue;
        }
        PyObject* build_plate = call_node_decoration(node, "getBuildPlateNumber");
        if (build_plate == nullptr)
        {
            Py_DECREF(parent);
            Py_DECREF(is_group);
            Py_DECREF(is_sliceable);
            Py_DECREF(parent_is_group);
            Py_DECREF(raw_entries);
            Py_DECREF(sequence);
            return nullptr;
        }
        int build_plate_matches = 0;
        if (build_plate != Py_None)
        {
            build_plate_matches = object_equals_long(build_plate, active_build_plate);
            if (build_plate_matches < 0)
            {
                Py_DECREF(parent);
                Py_DECREF(is_group);
                Py_DECREF(is_sliceable);
                Py_DECREF(parent_is_group);
                Py_DECREF(build_plate);
                Py_DECREF(raw_entries);
                Py_DECREF(sequence);
                return nullptr;
            }
        }
        if (filter_current_build_plate && !build_plate_matches)
        {
            Py_DECREF(parent);
            Py_DECREF(is_group);
            Py_DECREF(is_sliceable);
            Py_DECREF(parent_is_group);
            Py_DECREF(build_plate);
            continue;
        }
        PyObject* selected = PyObject_CallFunctionObjArgs(selection_checker, node, nullptr);
        if (selected == nullptr)
        {
            Py_DECREF(parent);
            Py_DECREF(is_group);
            Py_DECREF(is_sliceable);
            Py_DECREF(parent_is_group);
            Py_DECREF(build_plate);
            Py_DECREF(raw_entries);
            Py_DECREF(sequence);
            return nullptr;
        }
        PyObject* outside_method = PyObject_GetAttrString(node, "isOutsideBuildArea");
        PyObject* outside = nullptr;
        if (outside_method == nullptr)
        {
            if (!PyErr_ExceptionMatches(PyExc_AttributeError))
            {
                Py_DECREF(parent);
                Py_DECREF(is_group);
                Py_DECREF(is_sliceable);
                Py_DECREF(parent_is_group);
                Py_DECREF(build_plate);
                Py_DECREF(selected);
                Py_DECREF(raw_entries);
                Py_DECREF(sequence);
                return nullptr;
            }
            PyErr_Clear();
            outside = PyBool_FromLong(0);
        }
        else
        {
            outside = PyObject_CallFunctionObjArgs(outside_method, nullptr);
            Py_DECREF(outside_method);
        }
        if (outside == nullptr)
        {
            Py_DECREF(parent);
            Py_DECREF(is_group);
            Py_DECREF(is_sliceable);
            Py_DECREF(parent_is_group);
            Py_DECREF(build_plate);
            Py_DECREF(selected);
            Py_DECREF(raw_entries);
            Py_DECREF(sequence);
            return nullptr;
        }
        PyObject* raw = PyDict_New();
        if (raw == nullptr)
        {
            Py_XDECREF(raw);
            Py_XDECREF(parent);
            Py_XDECREF(is_group);
            Py_XDECREF(is_sliceable);
            Py_XDECREF(selected);
            Py_XDECREF(outside);
            Py_XDECREF(parent_is_group);
            Py_XDECREF(build_plate);
            Py_DECREF(raw_entries);
            Py_DECREF(sequence);
            return nullptr;
        }
        if (PyDict_SetItemString(raw, "node", node) < 0 ||
            set_dict_item_steals(raw, "name", call_node_method(node, "getName")) < 0 ||
            set_dict_item_steals(raw, "is_group", is_group) < 0 ||
            set_dict_item_steals(raw, "is_sliceable", is_sliceable) < 0 ||
            set_dict_item_steals(raw, "parent_is_group", parent_is_group) < 0 ||
            set_dict_item_steals(raw, "filter_current_build_plate", PyBool_FromLong(filter_current_build_plate)) < 0 ||
            set_dict_item_steals(raw, "buildplate_number", build_plate) < 0 ||
            set_dict_item_steals(raw, "active_buildplate_number", PyLong_FromLong(active_build_plate)) < 0 ||
            set_dict_item_steals(raw, "selected", selected) < 0 ||
            set_dict_item_steals(raw, "outside_build_area", outside) < 0 ||
            set_dict_item_steals(raw, "stack", call_node_decoration(node, "getStack")) < 0 ||
            set_dict_item_steals(raw, "anti_overhang", call_node_decoration(node, "isAntiOverhangMesh")) < 0 ||
            set_dict_item_steals(raw, "support_mesh", call_node_decoration(node, "isSupportMesh")) < 0 ||
            set_dict_item_steals(raw, "cutting_mesh", call_node_decoration(node, "isCuttingMesh")) < 0 ||
            set_dict_item_steals(raw, "infill_mesh", call_node_decoration(node, "isInfillMesh")) < 0 ||
            set_dict_item_steals(raw, "extruder_position", call_node_decoration(node, "getActiveExtruderPosition")) < 0 ||
            set_dict_item_steals(raw, "print_order", PyLong_FromLong(0)) < 0 ||
            set_dict_item_steals(raw, "discovery_index", PyLong_FromSsize_t(index)) < 0)
        {
            Py_DECREF(raw);
            Py_DECREF(parent);
            Py_DECREF(raw_entries);
            Py_DECREF(sequence);
            return nullptr;
        }
        Py_DECREF(parent);
        if (PyList_Append(raw_entries, raw) < 0)
        {
            Py_DECREF(raw);
            Py_DECREF(raw_entries);
            Py_DECREF(sequence);
            return nullptr;
        }
        Py_DECREF(raw);
    }

    PyObject* result = build_objects_model_entries_from_raw(raw_entries, group_prefix, user_defined_print_order, print_order_initializer);
    Py_DECREF(raw_entries);
    Py_DECREF(sequence);
    return result;
}

PyObject* sort_visibility_presets_fast(PyObject* sequence)
{
    std::vector<PresetEntry> presets;
    const Py_ssize_t size = PySequence_Fast_GET_SIZE(sequence);
    presets.reserve(static_cast<std::size_t>(size));
    for (Py_ssize_t index = 0; index < size; ++index)
    {
        PyObject* preset = PySequence_Fast_GET_ITEM(sequence, index);
        PyObject* weight = PyObject_GetAttrString(preset, "weight");
        if (weight == nullptr)
        {
            return nullptr;
        }
        const long weight_value = PyLong_AsLong(weight);
        Py_DECREF(weight);
        if (PyErr_Occurred())
        {
            return nullptr;
        }
        PyObject* preset_id = PyObject_GetAttrString(preset, "presetId");
        if (preset_id == nullptr)
        {
            return nullptr;
        }
        Py_ssize_t preset_id_size = 0;
        const char* preset_id_text = PyUnicode_AsUTF8AndSize(preset_id, &preset_id_size);
        if (preset_id_text == nullptr)
        {
            Py_DECREF(preset_id);
            return nullptr;
        }
        presets.push_back({index, weight_value, std::string(preset_id_text, static_cast<std::size_t>(preset_id_size)), preset});
        Py_DECREF(preset_id);
    }
    std::sort(presets.begin(), presets.end(), [](const PresetEntry& left, const PresetEntry& right) {
        return left.weight == right.weight ? left.preset_id < right.preset_id : left.weight < right.weight;
    });
    PyObject* result = PyList_New(0);
    if (result == nullptr)
    {
        return nullptr;
    }
    for (const PresetEntry& preset : presets)
    {
        if (PyList_Append(result, preset.object) < 0)
        {
            Py_DECREF(result);
            return nullptr;
        }
    }
    return result;
}

PyObject* sort_visibility_presets(PyObject*, PyObject* args)
{
    PyObject* presets_object = nullptr;
    if (!PyArg_ParseTuple(args, "O:sort_visibility_presets", &presets_object))
    {
        return nullptr;
    }
    PyObject* sequence = PySequence_Fast(presets_object, "presets must be a sequence");
    if (sequence == nullptr)
    {
        return nullptr;
    }
    PyObject* result = sort_visibility_presets_fast(sequence);
    Py_DECREF(sequence);
    return result;
}

enum class VisibilityPresetLoadResult
{
    Loaded,
    Skipped,
    Invalid
};

VisibilityPresetLoadResult apply_native_visibility_preset_file(PyObject* preset, PyObject* file_path)
{
    PyObject* path_text_object = PyOS_FSPath(file_path);
    if (path_text_object == nullptr)
    {
        return VisibilityPresetLoadResult::Invalid;
    }
    Py_ssize_t path_size = 0;
    const char* path_data = PyUnicode_AsUTF8AndSize(path_text_object, &path_size);
    if (path_data == nullptr)
    {
        Py_DECREF(path_text_object);
        return VisibilityPresetLoadResult::Invalid;
    }
    const std::string path_text(path_data, static_cast<std::size_t>(path_size));
    Py_DECREF(path_text_object);

    std::filesystem::path source_path = std::filesystem::u8path(path_text);
    std::ifstream input(source_path);
    if (!input.is_open())
    {
        return VisibilityPresetLoadResult::Skipped;
    }

    std::string current_section;
    std::string name;
    std::string weight_text;
    bool has_name = false;
    bool has_weight = false;
    bool parse_error = false;
    std::set<std::string> seen_sections;
    std::map<std::string, std::set<std::string>> seen_options;
    std::vector<std::string> settings;
    std::string line;
    while (std::getline(input, line))
    {
        if (!line.empty() && line.back() == '\r')
        {
            line.pop_back();
        }
        const std::string stripped = trim_ascii(line);
        if (stripped.empty() || stripped[0] == '#' || stripped[0] == ';')
        {
            continue;
        }
        if (stripped.front() == '[' && stripped.back() == ']')
        {
            current_section = trim_ascii(stripped.substr(1, stripped.size() - 2));
            if (!seen_sections.insert(current_section).second)
            {
                parse_error = true;
                break;
            }
            if (current_section != "general")
            {
                settings.push_back(current_section);
            }
            continue;
        }
        if (stripped.front() == '[' || stripped.back() == ']')
        {
            parse_error = true;
            break;
        }
        if (current_section.empty())
        {
            parse_error = true;
            break;
        }

        const std::size_t delimiter = stripped.find_first_of("=:");
        std::string key = delimiter == std::string::npos ? stripped : trim_ascii(stripped.substr(0, delimiter));
        std::string value = delimiter == std::string::npos ? "" : trim_ascii(stripped.substr(delimiter + 1));
        key = lowercase_ascii(key);
        if (current_section == "general")
        {
            if (!seen_options[current_section].insert(key).second)
            {
                parse_error = true;
                break;
            }
            if (key == "name")
            {
                name = value;
                has_name = true;
            }
            else if (key == "weight")
            {
                weight_text = value;
                has_weight = true;
            }
        }
        else if (!key.empty())
        {
            if (!seen_options[current_section].insert(key).second)
            {
                parse_error = true;
                break;
            }
            settings.push_back(key);
        }
    }

    if (parse_error || !has_name || !has_weight)
    {
        if (parse_error)
        {
            PyErr_SetString(PyExc_ValueError, "invalid setting visibility preset file");
        }
        return parse_error ? VisibilityPresetLoadResult::Invalid : VisibilityPresetLoadResult::Skipped;
    }

    long weight = 0;
    try
    {
        std::size_t parsed = 0;
        weight = std::stol(weight_text, &parsed, 10);
        if (parsed != weight_text.size())
        {
            PyErr_SetString(PyExc_ValueError, "invalid setting visibility preset weight");
            return VisibilityPresetLoadResult::Invalid;
        }
    }
    catch (const std::exception&)
    {
        PyErr_SetString(PyExc_ValueError, "invalid setting visibility preset weight");
        return VisibilityPresetLoadResult::Invalid;
    }

    PyObject* settings_list = PyList_New(0);
    if (settings_list == nullptr)
    {
        return VisibilityPresetLoadResult::Invalid;
    }
    for (const std::string& setting : settings)
    {
        PyObject* setting_object = PyUnicode_FromStringAndSize(setting.data(), static_cast<Py_ssize_t>(setting.size()));
        if (setting_object == nullptr)
        {
            Py_DECREF(settings_list);
            return VisibilityPresetLoadResult::Invalid;
        }
        if (PyList_Append(settings_list, setting_object) < 0)
        {
            Py_DECREF(setting_object);
            Py_DECREF(settings_list);
            return VisibilityPresetLoadResult::Invalid;
        }
        Py_DECREF(setting_object);
    }

    const std::string preset_id = visibility_preset_id_from_path(path_text);
    PyObject* settings_result = PyObject_CallMethod(preset, "setSettings", "O", settings_list);
    Py_DECREF(settings_list);
    if (settings_result == nullptr)
    {
        return VisibilityPresetLoadResult::Invalid;
    }
    Py_DECREF(settings_result);
    PyObject* id_result = PyObject_CallMethod(preset, "setId", "s#", preset_id.data(), static_cast<Py_ssize_t>(preset_id.size()));
    if (id_result == nullptr)
    {
        return VisibilityPresetLoadResult::Invalid;
    }
    Py_DECREF(id_result);
    PyObject* name_result = PyObject_CallMethod(preset, "setName", "s#", name.data(), static_cast<Py_ssize_t>(name.size()));
    if (name_result == nullptr)
    {
        return VisibilityPresetLoadResult::Invalid;
    }
    Py_DECREF(name_result);
    PyObject* weight_result = PyObject_CallMethod(preset, "setWeight", "l", weight);
    if (weight_result == nullptr)
    {
        return VisibilityPresetLoadResult::Invalid;
    }
    Py_DECREF(weight_result);
    return VisibilityPresetLoadResult::Loaded;
}

PyObject* build_visibility_presets(PyObject*, PyObject* args)
{
    PyObject* resource_paths_object = nullptr;
    PyObject* preset_class = nullptr;
    PyObject* custom_preset = nullptr;
    PyObject* all_setting_keys = nullptr;
    if (!PyArg_ParseTuple(args, "OOOO:build_visibility_presets", &resource_paths_object, &preset_class, &custom_preset, &all_setting_keys))
    {
        return nullptr;
    }

    PyObject* resource_paths = PySequence_Fast(resource_paths_object, "resource paths must be a sequence");
    if (resource_paths == nullptr)
    {
        return nullptr;
    }

    PyObject* items = PyList_New(0);
    if (items == nullptr)
    {
        Py_DECREF(resource_paths);
        return nullptr;
    }
    if (PyList_Append(items, custom_preset) < 0)
    {
        Py_DECREF(items);
        Py_DECREF(resource_paths);
        return nullptr;
    }

    const Py_ssize_t path_count = PySequence_Fast_GET_SIZE(resource_paths);
    for (Py_ssize_t index = 0; index < path_count; ++index)
    {
        PyObject* file_path = PySequence_Fast_GET_ITEM(resource_paths, index);
        PyObject* preset = PyObject_CallNoArgs(preset_class);
        if (preset == nullptr)
        {
            Py_DECREF(items);
            Py_DECREF(resource_paths);
            return nullptr;
        }
        const VisibilityPresetLoadResult loaded = apply_native_visibility_preset_file(preset, file_path);
        if (loaded != VisibilityPresetLoadResult::Loaded)
        {
            PyErr_Clear();
        }
        if (PyList_Append(items, preset) < 0)
        {
            Py_DECREF(preset);
            Py_DECREF(items);
            Py_DECREF(resource_paths);
            return nullptr;
        }
        Py_DECREF(preset);
    }
    Py_DECREF(resource_paths);

    PyObject* all_preset = PyObject_CallFunction(preset_class, "ssi", "all", "All", 9001);
    if (all_preset == nullptr)
    {
        Py_DECREF(items);
        return nullptr;
    }
    PyObject* all_settings = PySequence_List(all_setting_keys);
    if (all_settings == nullptr)
    {
        Py_DECREF(all_preset);
        Py_DECREF(items);
        return nullptr;
    }
    PyObject* set_result = PyObject_CallMethod(all_preset, "setSettings", "O", all_settings);
    Py_DECREF(all_settings);
    if (set_result == nullptr)
    {
        Py_DECREF(all_preset);
        Py_DECREF(items);
        return nullptr;
    }
    Py_DECREF(set_result);
    if (PyList_Append(items, all_preset) < 0)
    {
        Py_DECREF(all_preset);
        Py_DECREF(items);
        return nullptr;
    }
    Py_DECREF(all_preset);

    PyObject* sequence = PySequence_Fast(items, "items must be a sequence");
    Py_DECREF(items);
    if (sequence == nullptr)
    {
        return nullptr;
    }
    PyObject* sorted_items = sort_visibility_presets_fast(sequence);
    Py_DECREF(sequence);
    return sorted_items;
}

PyObject* load_visibility_preset_from_file(PyObject*, PyObject* args)
{
    PyObject* preset = nullptr;
    PyObject* file_path = nullptr;
    if (!PyArg_ParseTuple(args, "OO:load_visibility_preset_from_file", &preset, &file_path))
    {
        return nullptr;
    }
    const VisibilityPresetLoadResult loaded = apply_native_visibility_preset_file(preset, file_path);
    if (loaded == VisibilityPresetLoadResult::Invalid && PyErr_Occurred())
    {
        return nullptr;
    }
    if (loaded == VisibilityPresetLoadResult::Loaded)
    {
        Py_RETURN_TRUE;
    }
    Py_RETURN_FALSE;
}

PyObject* find_visibility_preset_by_id(PyObject*, PyObject* args)
{
    PyObject* items_object = nullptr;
    PyObject* preset_id = nullptr;
    if (!PyArg_ParseTuple(args, "OO:find_visibility_preset_by_id", &items_object, &preset_id))
    {
        return nullptr;
    }
    PyObject* items = PySequence_Fast(items_object, "items must be a sequence");
    if (items == nullptr)
    {
        return nullptr;
    }
    const Py_ssize_t size = PySequence_Fast_GET_SIZE(items);
    for (Py_ssize_t index = 0; index < size; ++index)
    {
        PyObject* item = PySequence_Fast_GET_ITEM(items, index);
        PyObject* item_id = PyObject_GetAttrString(item, "presetId");
        if (item_id == nullptr)
        {
            Py_DECREF(items);
            return nullptr;
        }
        const int matches = PyObject_RichCompareBool(item_id, preset_id, Py_EQ);
        Py_DECREF(item_id);
        if (matches < 0)
        {
            Py_DECREF(items);
            return nullptr;
        }
        if (matches)
        {
            Py_INCREF(item);
            Py_DECREF(items);
            return item;
        }
    }
    Py_DECREF(items);
    Py_RETURN_NONE;
}

PyObject* find_visibility_preset_matching_settings(PyObject*, PyObject* args)
{
    PyObject* items_object = nullptr;
    PyObject* visibility_text = nullptr;
    if (!PyArg_ParseTuple(args, "OO:find_visibility_preset_matching_settings", &items_object, &visibility_text))
    {
        return nullptr;
    }

    PyObject* items = PySequence_Fast(items_object, "items must be a sequence");
    if (items == nullptr)
    {
        return nullptr;
    }
    PyObject* delimiter = PyUnicode_FromString(";");
    if (delimiter == nullptr)
    {
        Py_DECREF(items);
        return nullptr;
    }
    PyObject* parts = PyUnicode_Split(visibility_text, delimiter, -1);
    Py_DECREF(delimiter);
    if (parts == nullptr)
    {
        Py_DECREF(items);
        return nullptr;
    }
    PyObject* visibility_set = PySet_New(parts);
    Py_DECREF(parts);
    if (visibility_set == nullptr)
    {
        Py_DECREF(items);
        return nullptr;
    }
    PyObject* custom_id = PyUnicode_FromString("custom");
    if (custom_id == nullptr)
    {
        Py_DECREF(visibility_set);
        Py_DECREF(items);
        return nullptr;
    }

    const Py_ssize_t size = PySequence_Fast_GET_SIZE(items);
    for (Py_ssize_t index = 0; index < size; ++index)
    {
        PyObject* item = PySequence_Fast_GET_ITEM(items, index);
        PyObject* item_id = PyObject_GetAttrString(item, "presetId");
        if (item_id == nullptr)
        {
            Py_DECREF(custom_id);
            Py_DECREF(visibility_set);
            Py_DECREF(items);
            return nullptr;
        }
        const int is_custom = PyObject_RichCompareBool(item_id, custom_id, Py_EQ);
        Py_DECREF(item_id);
        if (is_custom < 0)
        {
            Py_DECREF(custom_id);
            Py_DECREF(visibility_set);
            Py_DECREF(items);
            return nullptr;
        }
        if (is_custom)
        {
            continue;
        }

        PyObject* settings = PyObject_GetAttrString(item, "settings");
        if (settings == nullptr)
        {
            Py_DECREF(custom_id);
            Py_DECREF(visibility_set);
            Py_DECREF(items);
            return nullptr;
        }
        PyObject* settings_set = PySet_New(settings);
        Py_DECREF(settings);
        if (settings_set == nullptr)
        {
            Py_DECREF(custom_id);
            Py_DECREF(visibility_set);
            Py_DECREF(items);
            return nullptr;
        }
        const int matches = PyObject_RichCompareBool(settings_set, visibility_set, Py_EQ);
        Py_DECREF(settings_set);
        if (matches < 0)
        {
            Py_DECREF(custom_id);
            Py_DECREF(visibility_set);
            Py_DECREF(items);
            return nullptr;
        }
        if (matches)
        {
            Py_INCREF(item);
            Py_DECREF(custom_id);
            Py_DECREF(visibility_set);
            Py_DECREF(items);
            return item;
        }
    }
    Py_DECREF(custom_id);
    Py_DECREF(visibility_set);
    Py_DECREF(items);
    Py_RETURN_NONE;
}

PyObject* visibility_preset_settings_string(PyObject*, PyObject* args)
{
    PyObject* preset = nullptr;
    if (!PyArg_ParseTuple(args, "O:visibility_preset_settings_string", &preset))
    {
        return nullptr;
    }
    PyObject* settings = PyObject_GetAttrString(preset, "settings");
    if (settings == nullptr)
    {
        return nullptr;
    }
    PyObject* delimiter = PyUnicode_FromString(";");
    if (delimiter == nullptr)
    {
        Py_DECREF(settings);
        return nullptr;
    }
    PyObject* joined = PyUnicode_Join(delimiter, settings);
    Py_DECREF(delimiter);
    Py_DECREF(settings);
    return joined;
}

PyObject* create_network_discovery_state(PyObject*, PyObject*)
{
    auto* state = new NetworkDiscoveryState();
    return PyCapsule_New(state, NETWORK_DISCOVERY_STATE_CAPSULE, destroy_network_discovery_state);
}

PyObject* request_network_discovery_start(PyObject*, PyObject* args)
{
    PyObject* capsule = nullptr;
    PyObject* application = nullptr;
    PyObject* callback = nullptr;
    if (!PyArg_ParseTuple(args, "OOO:request_network_discovery_start", &capsule, &application, &callback))
    {
        return nullptr;
    }
    if (!PyCallable_Check(callback))
    {
        PyErr_SetString(PyExc_TypeError, "network discovery callback must be callable");
        return nullptr;
    }

    NetworkDiscoveryState* state = get_network_discovery_state(capsule);
    if (state == nullptr)
    {
        return nullptr;
    }

    if (!state->start_requested)
    {
        state->start_requested = true;
        PyObject* result = PyObject_CallMethod(application, "callLater", "O", callback);
        if (result == nullptr)
        {
            state->start_requested = false;
            return nullptr;
        }
        Py_DECREF(result);
        Py_RETURN_TRUE;
    }

    Py_RETURN_FALSE;
}

PyObject* run_network_discovery_deferred_start(PyObject*, PyObject* args)
{
    PyObject* capsule = nullptr;
    PyObject* local_start = nullptr;
    PyObject* cloud_start = nullptr;
    if (!PyArg_ParseTuple(args, "OOO:run_network_discovery_deferred_start", &capsule, &local_start, &cloud_start))
    {
        return nullptr;
    }
    if (!PyCallable_Check(local_start) || !PyCallable_Check(cloud_start))
    {
        PyErr_SetString(PyExc_TypeError, "network discovery start callables must be callable");
        return nullptr;
    }

    NetworkDiscoveryState* state = get_network_discovery_state(capsule);
    if (state == nullptr)
    {
        return nullptr;
    }

    const bool should_start = !state->started && state->start_requested;
    if (run_network_discovery_start(state, local_start, cloud_start) != 0)
    {
        return nullptr;
    }

    if (should_start)
    {
        Py_RETURN_TRUE;
    }
    Py_RETURN_FALSE;
}

PyObject* stop_network_discovery(PyObject*, PyObject* args)
{
    PyObject* capsule = nullptr;
    PyObject* local_stop = nullptr;
    PyObject* cloud_stop = nullptr;
    if (!PyArg_ParseTuple(args, "OOO:stop_network_discovery", &capsule, &local_stop, &cloud_stop))
    {
        return nullptr;
    }
    if (!PyCallable_Check(local_stop) || !PyCallable_Check(cloud_stop))
    {
        PyErr_SetString(PyExc_TypeError, "network discovery stop callables must be callable");
        return nullptr;
    }

    NetworkDiscoveryState* state = get_network_discovery_state(capsule);
    if (state == nullptr)
    {
        return nullptr;
    }

    state->start_requested = false;
    state->started = false;

    if (call_python_noargs(local_stop) != 0 || call_python_noargs(cloud_stop) != 0)
    {
        return nullptr;
    }

    Py_RETURN_NONE;
}

PyObject* start_network_discovery_now(PyObject*, PyObject* args)
{
    PyObject* capsule = nullptr;
    PyObject* local_start_discovery = nullptr;
    PyObject* local_start = nullptr;
    PyObject* cloud_start = nullptr;
    if (!PyArg_ParseTuple(args, "OOOO:start_network_discovery_now", &capsule, &local_start_discovery, &local_start, &cloud_start))
    {
        return nullptr;
    }
    if (!PyCallable_Check(local_start_discovery) || !PyCallable_Check(local_start) || !PyCallable_Check(cloud_start))
    {
        PyErr_SetString(PyExc_TypeError, "network discovery callables must be callable");
        return nullptr;
    }

    NetworkDiscoveryState* state = get_network_discovery_state(capsule);
    if (state == nullptr)
    {
        return nullptr;
    }

    if (state->started)
    {
        if (call_python_noargs(local_start_discovery) != 0)
        {
            return nullptr;
        }
        Py_RETURN_TRUE;
    }

    state->start_requested = true;
    if (run_network_discovery_start(state, local_start, cloud_start) != 0)
    {
        return nullptr;
    }
    Py_RETURN_TRUE;
}

PyObject* zero_conf_client_module_attr(const char* attr_name)
{
    return import_attr("plugins.UM3NetworkPrinting.src.Network.ZeroConfClient", attr_name);
}

int zero_conf_client_info_has_addresses(PyObject* info, PyObject** addresses_out)
{
    *addresses_out = nullptr;
    if (PyObject_HasAttrString(info, "addresses") == 0)
    {
        return 0;
    }
    PyObject* addresses = PyObject_GetAttrString(info, "addresses");
    if (addresses == nullptr)
    {
        return -1;
    }
    const int has_addresses = PyObject_IsTrue(addresses);
    if (has_addresses <= 0)
    {
        Py_DECREF(addresses);
        return has_addresses < 0 ? -1 : 0;
    }
    *addresses_out = addresses;
    return 1;
}

PyObject* zero_conf_client_address_to_text(PyObject* address_object)
{
    std::string address_text;
    if (PyBytes_Check(address_object) != 0)
    {
        char* buffer = nullptr;
        Py_ssize_t length = 0;
        if (PyBytes_AsStringAndSize(address_object, &buffer, &length) != 0)
        {
            return nullptr;
        }
        for (Py_ssize_t index = 0; index < length; ++index)
        {
            if (index > 0)
            {
                address_text += '.';
            }
            address_text += std::to_string(static_cast<unsigned char>(buffer[index]));
        }
    }
    else
    {
        PyObject* octets = PySequence_Fast(address_object, "address octets must be a sequence");
        if (octets == nullptr)
        {
            return nullptr;
        }
        const Py_ssize_t octet_count = PySequence_Fast_GET_SIZE(octets);
        for (Py_ssize_t index = 0; index < octet_count; ++index)
        {
            PyObject* octet = PySequence_Fast_GET_ITEM(octets, index);
            long value = PyLong_AsLong(octet);
            if (PyErr_Occurred())
            {
                Py_DECREF(octets);
                return nullptr;
            }
            if (index > 0)
            {
                address_text += '.';
            }
            address_text += std::to_string(value);
        }
        Py_DECREF(octets);
    }
    return PyUnicode_FromStringAndSize(address_text.data(), static_cast<Py_ssize_t>(address_text.size()));
}

int zero_conf_client_on_service_added_impl(PyObject* client, PyObject* zero_conf, PyObject* service_type, PyObject* name)
{
    PyObject* service_info_type = zero_conf_client_module_attr("ServiceInfo");
    PyObject* info_args = PyTuple_Pack(2, service_type, name);
    PyObject* empty_properties = PyDict_New();
    PyObject* info_kwargs = empty_properties != nullptr ? Py_BuildValue("{s:O}", "properties", empty_properties) : nullptr;
    PyObject* info = (service_info_type != nullptr && info_args != nullptr && info_kwargs != nullptr)
        ? PyObject_Call(service_info_type, info_args, info_kwargs)
        : nullptr;
    Py_XDECREF(service_info_type);
    Py_XDECREF(info_args);
    Py_XDECREF(info_kwargs);
    Py_XDECREF(empty_properties);
    if (info == nullptr)
    {
        return -1;
    }

    PyObject* zero_conf_cache = PyObject_GetAttrString(zero_conf, "cache");
    PyObject* lower_name = name != nullptr ? PyObject_CallMethod(name, "lower", nullptr) : nullptr;
    PyObject* cache_records = (zero_conf_cache != nullptr && lower_name != nullptr)
        ? PyObject_CallMethod(zero_conf_cache, "entries_with_name", "O", lower_name)
        : nullptr;
    Py_XDECREF(lower_name);
    if (zero_conf_cache == nullptr || cache_records == nullptr)
    {
        Py_XDECREF(zero_conf_cache);
        Py_XDECREF(cache_records);
        Py_DECREF(info);
        return -1;
    }
    PyObject* record_sequence = PySequence_Fast(cache_records, "zeroconf cache records must be a sequence");
    Py_DECREF(cache_records);
    if (record_sequence == nullptr)
    {
        Py_DECREF(zero_conf_cache);
        Py_DECREF(info);
        return -1;
    }

    PyObject* time_module = PyImport_ImportModule("time");
    PyObject* timestamp = time_module != nullptr ? PyObject_CallMethod(time_module, "time", nullptr) : nullptr;
    Py_XDECREF(time_module);
    if (timestamp == nullptr)
    {
        Py_DECREF(record_sequence);
        Py_DECREF(zero_conf_cache);
        Py_DECREF(info);
        return -1;
    }

    const Py_ssize_t record_count = PySequence_Fast_GET_SIZE(record_sequence);
    for (Py_ssize_t index = 0; index < record_count; ++index)
    {
        PyObject* record = PySequence_Fast_GET_ITEM(record_sequence, index);
        PyObject* update_result = PyObject_CallMethod(info, "update_record", "OOO", zero_conf, timestamp, record);
        if (update_result == nullptr)
        {
            Py_DECREF(timestamp);
            Py_DECREF(record_sequence);
            Py_DECREF(zero_conf_cache);
            Py_DECREF(info);
            return -1;
        }
        Py_DECREF(update_result);
    }
    Py_DECREF(record_sequence);

    PyObject* server = PyObject_GetAttrString(info, "server");
    PyObject* server_records = (zero_conf_cache != nullptr && server != nullptr)
        ? PyObject_CallMethod(zero_conf_cache, "entries_with_name", "O", server)
        : nullptr;
    Py_XDECREF(server);
    Py_DECREF(zero_conf_cache);
    if (server_records == nullptr)
    {
        Py_DECREF(timestamp);
        Py_DECREF(info);
        return -1;
    }
    PyObject* server_record_sequence = PySequence_Fast(server_records, "zeroconf server records must be a sequence");
    Py_DECREF(server_records);
    if (server_record_sequence == nullptr)
    {
        Py_DECREF(timestamp);
        Py_DECREF(info);
        return -1;
    }

    const Py_ssize_t server_record_count = PySequence_Fast_GET_SIZE(server_record_sequence);
    for (Py_ssize_t index = 0; index < server_record_count; ++index)
    {
        PyObject* record = PySequence_Fast_GET_ITEM(server_record_sequence, index);
        PyObject* update_result = PyObject_CallMethod(info, "update_record", "OOO", zero_conf, timestamp, record);
        if (update_result == nullptr)
        {
            Py_DECREF(timestamp);
            Py_DECREF(server_record_sequence);
            Py_DECREF(info);
            return -1;
        }
        Py_DECREF(update_result);

        PyObject* addresses = nullptr;
        const int has_addresses = zero_conf_client_info_has_addresses(info, &addresses);
        Py_XDECREF(addresses);
        if (has_addresses < 0)
        {
            Py_DECREF(timestamp);
            Py_DECREF(server_record_sequence);
            Py_DECREF(info);
            return -1;
        }
        if (has_addresses != 0)
        {
            break;
        }
    }
    Py_DECREF(server_record_sequence);
    Py_DECREF(timestamp);

    PyObject* addresses = nullptr;
    int has_addresses = zero_conf_client_info_has_addresses(info, &addresses);
    if (has_addresses < 0)
    {
        Py_DECREF(info);
        return -1;
    }
    if (has_addresses == 0)
    {
        PyObject* new_info = PyObject_CallMethod(zero_conf, "get_service_info", "OO", service_type, name);
        if (new_info == nullptr)
        {
            Py_DECREF(info);
            return -1;
        }
        if (new_info != Py_None)
        {
            Py_DECREF(info);
            info = new_info;
        }
        else
        {
            Py_DECREF(new_info);
        }
        has_addresses = zero_conf_client_info_has_addresses(info, &addresses);
        if (has_addresses < 0)
        {
            Py_DECREF(info);
            return -1;
        }
    }

    if (has_addresses != 0)
    {
        PyObject* properties = PyObject_GetAttrString(info, "properties");
        PyObject* type_key = PyBytes_FromString("type");
        PyObject* type_of_device = (properties != nullptr && type_key != nullptr) ? PyObject_CallMethod(properties, "get", "OO", type_key, Py_None) : nullptr;
        Py_XDECREF(type_key);
        if (properties == nullptr || type_of_device == nullptr)
        {
            Py_XDECREF(properties);
            Py_XDECREF(type_of_device);
            Py_DECREF(addresses);
            Py_DECREF(info);
            return -1;
        }
        const int has_type = PyObject_IsTrue(type_of_device);
        if (has_type < 0)
        {
            Py_DECREF(type_of_device);
            Py_DECREF(properties);
            Py_DECREF(addresses);
            Py_DECREF(info);
            return -1;
        }
        if (has_type != 0)
        {
            PyObject* printer_literal = PyBytes_FromString("printer");
            const int is_printer = printer_literal != nullptr ? PyObject_RichCompareBool(type_of_device, printer_literal, Py_EQ) : -1;
            Py_XDECREF(printer_literal);
            if (is_printer < 0)
            {
                Py_DECREF(type_of_device);
                Py_DECREF(properties);
                Py_DECREF(addresses);
                Py_DECREF(info);
                return -1;
            }
            if (is_printer != 0)
            {
                PyObject* first_address = PySequence_GetItem(addresses, 0);
                PyObject* address_text = first_address != nullptr ? zero_conf_client_address_to_text(first_address) : nullptr;
                PyObject* added_signal = PyObject_GetAttrString(client, "addedNetworkCluster");
                PyObject* name_text = PyObject_Str(name);
                PyObject* emit_result = (added_signal != nullptr && name_text != nullptr && address_text != nullptr)
                    ? PyObject_CallMethod(added_signal, "emit", "OOO", name_text, address_text, properties)
                    : nullptr;
                Py_XDECREF(first_address);
                Py_XDECREF(address_text);
                Py_XDECREF(added_signal);
                Py_XDECREF(name_text);
                if (emit_result == nullptr)
                {
                    Py_DECREF(type_of_device);
                    Py_DECREF(properties);
                    Py_DECREF(addresses);
                    Py_DECREF(info);
                    return -1;
                }
                Py_DECREF(emit_result);
            }
            else
            {
                if (call_logger_log("w", "The type of the found device is '%s', not 'printer'.", type_of_device) != 0)
                {
                    Py_DECREF(type_of_device);
                    Py_DECREF(properties);
                    Py_DECREF(addresses);
                    Py_DECREF(info);
                    return -1;
                }
            }
        }
        Py_DECREF(type_of_device);
        Py_DECREF(properties);
        Py_DECREF(addresses);
        Py_DECREF(info);
        return 1;
    }

    PyObject* warned_services = PyObject_GetAttrString(client, "_warn_once_no_address_services");
    const int warned = warned_services != nullptr ? PySet_Contains(warned_services, name) : -1;
    if (warned_services == nullptr || warned < 0)
    {
        Py_XDECREF(warned_services);
        Py_XDECREF(addresses);
        Py_DECREF(info);
        return -1;
    }
    if (warned == 0)
    {
        if (PySet_Add(warned_services, name) != 0 || call_logger_log("w", "Could not get information about '%s'.", name) != 0)
        {
            Py_DECREF(warned_services);
            Py_XDECREF(addresses);
            Py_DECREF(info);
            return -1;
        }
    }
    Py_DECREF(warned_services);
    Py_XDECREF(addresses);
    Py_DECREF(info);
    return 0;
}

int zero_conf_client_on_service_removed_impl(PyObject* client, PyObject* name)
{
    if (call_logger_log("d", "ZeroConf service removed: %s", name) != 0)
    {
        return -1;
    }
    PyObject* removed_signal = PyObject_GetAttrString(client, "removedNetworkCluster");
    PyObject* name_text = PyObject_Str(name);
    PyObject* emit_result = (removed_signal != nullptr && name_text != nullptr)
        ? PyObject_CallMethod(removed_signal, "emit", "O", name_text)
        : nullptr;
    Py_XDECREF(removed_signal);
    Py_XDECREF(name_text);
    if (emit_result == nullptr)
    {
        return -1;
    }
    Py_DECREF(emit_result);
    return 1;
}

int zero_conf_client_on_service_changed_impl(PyObject* client, PyObject* zero_conf, PyObject* service_type, PyObject* name, PyObject* state_change)
{
    PyObject* state_change_type = zero_conf_client_module_attr("ServiceStateChange");
    PyObject* added_state = state_change_type != nullptr ? PyObject_GetAttrString(state_change_type, "Added") : nullptr;
    PyObject* removed_state = state_change_type != nullptr ? PyObject_GetAttrString(state_change_type, "Removed") : nullptr;
    const int is_added = added_state != nullptr ? PyObject_RichCompareBool(state_change, added_state, Py_EQ) : -1;
    const int is_removed = removed_state != nullptr ? PyObject_RichCompareBool(state_change, removed_state, Py_EQ) : -1;
    Py_XDECREF(state_change_type);
    Py_XDECREF(added_state);
    Py_XDECREF(removed_state);
    if (is_added < 0 || is_removed < 0)
    {
        return -1;
    }
    if (is_added != 0)
    {
        return zero_conf_client_on_service_added_impl(client, zero_conf, service_type, name);
    }
    if (is_removed != 0)
    {
        return zero_conf_client_on_service_removed_impl(client, name);
    }
    return 1;
}

PyObject* zero_conf_client_start(PyObject*, PyObject* args)
{
    PyObject* client = nullptr;
    if (!PyArg_ParseTuple(args, "O:zero_conf_client_start", &client))
    {
        return nullptr;
    }

    PyObject* queue_type = zero_conf_client_module_attr("Queue");
    PyObject* event_type = zero_conf_client_module_attr("Event");
    PyObject* request_queue = queue_type != nullptr ? PyObject_CallNoArgs(queue_type) : nullptr;
    PyObject* request_event = event_type != nullptr ? PyObject_CallNoArgs(event_type) : nullptr;
    Py_XDECREF(queue_type);
    Py_XDECREF(event_type);
    if (request_queue == nullptr || request_event == nullptr ||
        PyObject_SetAttrString(client, "_service_changed_request_queue", request_queue) != 0 ||
        PyObject_SetAttrString(client, "_service_changed_request_event", request_event) != 0)
    {
        Py_XDECREF(request_queue);
        Py_XDECREF(request_event);
        return nullptr;
    }
    Py_DECREF(request_queue);
    Py_DECREF(request_event);

    PyObject* zeroconf_type = zero_conf_client_module_attr("Zeroconf");
    PyObject* zero_conf = zeroconf_type != nullptr ? PyObject_CallNoArgs(zeroconf_type) : nullptr;
    Py_XDECREF(zeroconf_type);
    if (zero_conf == nullptr)
    {
        if (PyErr_ExceptionMatches(PyExc_OSError))
        {
            PyErr_Clear();
            if (call_logger_log("e", "Failed to create zeroconf instance.") != 0)
            {
                return nullptr;
            }
            Py_RETURN_NONE;
        }
        return nullptr;
    }
    if (PyObject_SetAttrString(client, "_zero_conf", zero_conf) != 0)
    {
        Py_DECREF(zero_conf);
        return nullptr;
    }

    PyObject* thread_type = zero_conf_client_module_attr("Thread");
    PyObject* handle_requests = PyObject_GetAttrString(client, "_handleOnServiceChangedRequests");
    PyObject* thread_ctor_args = PyTuple_New(0);
    PyObject* thread_kwargs = (handle_requests != nullptr) ? Py_BuildValue("{s:O,s:O,s:s}", "target", handle_requests, "daemon", Py_True, "name", "ZeroConfServiceChangedThread") : nullptr;
    PyObject* request_thread = (thread_type != nullptr && thread_ctor_args != nullptr && thread_kwargs != nullptr)
        ? PyObject_Call(thread_type, thread_ctor_args, thread_kwargs)
        : nullptr;
    Py_XDECREF(thread_type);
    Py_XDECREF(handle_requests);
    Py_XDECREF(thread_ctor_args);
    Py_XDECREF(thread_kwargs);
    if (request_thread == nullptr)
    {
        Py_DECREF(zero_conf);
        return nullptr;
    }
    if (PyObject_SetAttrString(client, "_service_changed_request_thread", request_thread) != 0)
    {
        Py_DECREF(request_thread);
        Py_DECREF(zero_conf);
        return nullptr;
    }
    PyObject* thread_start_result = PyObject_CallMethod(request_thread, "start", nullptr);
    Py_DECREF(request_thread);
    if (thread_start_result == nullptr)
    {
        Py_DECREF(zero_conf);
        return nullptr;
    }
    Py_DECREF(thread_start_result);

    PyObject* browser_type = zero_conf_client_module_attr("ServiceBrowser");
    PyObject* zero_conf_name = PyObject_GetAttrString(client, "ZERO_CONF_NAME");
    PyObject* queue_service = PyObject_GetAttrString(client, "_queueService");
    PyObject* handlers = PyList_New(0);
    if (browser_type == nullptr || zero_conf_name == nullptr || queue_service == nullptr || handlers == nullptr ||
        PyList_Append(handlers, queue_service) != 0)
    {
        Py_XDECREF(browser_type);
        Py_XDECREF(zero_conf_name);
        Py_XDECREF(queue_service);
        Py_XDECREF(handlers);
        Py_DECREF(zero_conf);
        return nullptr;
    }
    PyObject* browser_args = PyTuple_Pack(3, zero_conf, zero_conf_name, handlers);
    PyObject* zero_conf_browser = browser_args != nullptr ? PyObject_CallObject(browser_type, browser_args) : nullptr;
    Py_XDECREF(browser_type);
    Py_XDECREF(zero_conf_name);
    Py_XDECREF(queue_service);
    Py_XDECREF(handlers);
    Py_XDECREF(browser_args);
    if (zero_conf_browser == nullptr || PyObject_SetAttrString(client, "_zero_conf_browser", zero_conf_browser) != 0)
    {
        Py_XDECREF(zero_conf_browser);
        Py_DECREF(zero_conf);
        return nullptr;
    }
    Py_DECREF(zero_conf_browser);
    Py_DECREF(zero_conf);
    Py_RETURN_NONE;
}

PyObject* zero_conf_client_stop(PyObject*, PyObject* args)
{
    PyObject* client = nullptr;
    if (!PyArg_ParseTuple(args, "O:zero_conf_client_stop", &client))
    {
        return nullptr;
    }

    PyObject* zero_conf = PyObject_GetAttrString(client, "_zero_conf");
    if (zero_conf != nullptr && zero_conf != Py_None)
    {
        PyObject* close_result = PyObject_CallMethod(zero_conf, "close", nullptr);
        if (close_result == nullptr)
        {
            Py_DECREF(zero_conf);
            return nullptr;
        }
        Py_DECREF(close_result);
        if (PyObject_SetAttrString(client, "_zero_conf", Py_None) != 0)
        {
            Py_DECREF(zero_conf);
            return nullptr;
        }
    }
    Py_XDECREF(zero_conf);

    PyObject* zero_conf_browser = PyObject_GetAttrString(client, "_zero_conf_browser");
    if (zero_conf_browser != nullptr && zero_conf_browser != Py_None)
    {
        PyObject* cancel_result = PyObject_CallMethod(zero_conf_browser, "cancel", nullptr);
        if (cancel_result == nullptr)
        {
            Py_DECREF(zero_conf_browser);
            return nullptr;
        }
        Py_DECREF(cancel_result);
        if (PyObject_SetAttrString(client, "_zero_conf_browser", Py_None) != 0)
        {
            Py_DECREF(zero_conf_browser);
            return nullptr;
        }
    }
    Py_XDECREF(zero_conf_browser);
    Py_RETURN_NONE;
}

PyObject* zero_conf_client_queue_service(PyObject*, PyObject* args)
{
    PyObject* client = nullptr;
    PyObject* zeroconf = nullptr;
    PyObject* service_type = nullptr;
    PyObject* name = nullptr;
    PyObject* state_change = nullptr;
    if (!PyArg_ParseTuple(args, "OOOOO:zero_conf_client_queue_service", &client, &zeroconf, &service_type, &name, &state_change))
    {
        return nullptr;
    }

    PyObject* request_queue = PyObject_GetAttrString(client, "_service_changed_request_queue");
    PyObject* request_event = PyObject_GetAttrString(client, "_service_changed_request_event");
    const int has_queue = request_queue != nullptr ? PyObject_IsTrue(request_queue) : -1;
    const int has_event = request_event != nullptr ? PyObject_IsTrue(request_event) : -1;
    if (request_queue == nullptr || request_event == nullptr || has_queue < 0 || has_event < 0)
    {
        Py_XDECREF(request_queue);
        Py_XDECREF(request_event);
        return nullptr;
    }
    if (has_queue == 0 || has_event == 0)
    {
        Py_DECREF(request_queue);
        Py_DECREF(request_event);
        Py_RETURN_NONE;
    }

    PyObject* item = PyTuple_Pack(4, zeroconf, service_type, name, state_change);
    PyObject* put_result = item != nullptr ? PyObject_CallMethod(request_queue, "put", "(O)", item) : nullptr;
    PyObject* set_result = request_event != nullptr ? PyObject_CallMethod(request_event, "set", nullptr) : nullptr;
    Py_XDECREF(item);
    Py_DECREF(request_queue);
    Py_DECREF(request_event);
    if (put_result == nullptr || set_result == nullptr)
    {
        Py_XDECREF(put_result);
        Py_XDECREF(set_result);
        return nullptr;
    }
    Py_DECREF(put_result);
    Py_DECREF(set_result);
    Py_RETURN_NONE;
}

PyObject* zero_conf_client_handle_on_service_changed_requests(PyObject*, PyObject* args)
{
    PyObject* client = nullptr;
    if (!PyArg_ParseTuple(args, "O:zero_conf_client_handle_on_service_changed_requests", &client))
    {
        return nullptr;
    }

    PyObject* request_queue = PyObject_GetAttrString(client, "_service_changed_request_queue");
    PyObject* request_event = PyObject_GetAttrString(client, "_service_changed_request_event");
    const int has_queue = request_queue != nullptr ? PyObject_IsTrue(request_queue) : -1;
    const int has_event = request_event != nullptr ? PyObject_IsTrue(request_event) : -1;
    if (request_queue == nullptr || request_event == nullptr || has_queue < 0 || has_event < 0)
    {
        Py_XDECREF(request_queue);
        Py_XDECREF(request_event);
        return nullptr;
    }
    if (has_queue == 0 || has_event == 0)
    {
        Py_DECREF(request_queue);
        Py_DECREF(request_event);
        Py_RETURN_NONE;
    }

    while (true)
    {
        PyObject* wait_result = PyObject_CallMethod(request_event, "wait", "d", 5.0);
        if (wait_result == nullptr)
        {
            Py_DECREF(request_queue);
            Py_DECREF(request_event);
            return nullptr;
        }
        Py_DECREF(wait_result);

        PyObject* app_class = import_attr("cura.CuraApplication", "CuraApplication");
        PyObject* application = app_class != nullptr ? PyObject_CallMethod(app_class, "getInstance", nullptr) : nullptr;
        PyObject* shutting_down_result = application != nullptr ? PyObject_CallMethod(application, "isShuttingDown", nullptr) : nullptr;
        const int shutting_down = shutting_down_result != nullptr ? PyObject_IsTrue(shutting_down_result) : -1;
        Py_XDECREF(app_class);
        Py_XDECREF(application);
        Py_XDECREF(shutting_down_result);
        if (shutting_down < 0)
        {
            Py_DECREF(request_queue);
            Py_DECREF(request_event);
            return nullptr;
        }
        if (shutting_down != 0)
        {
            Py_DECREF(request_queue);
            Py_DECREF(request_event);
            Py_RETURN_NONE;
        }

        PyObject* clear_result = PyObject_CallMethod(request_event, "clear", nullptr);
        if (clear_result == nullptr)
        {
            Py_DECREF(request_queue);
            Py_DECREF(request_event);
            return nullptr;
        }
        Py_DECREF(clear_result);

        PyObject* reschedule_requests = PyList_New(0);
        if (reschedule_requests == nullptr)
        {
            Py_DECREF(request_queue);
            Py_DECREF(request_event);
            return nullptr;
        }

        while (true)
        {
            PyObject* empty_result = PyObject_CallMethod(request_queue, "empty", nullptr);
            const int is_empty = empty_result != nullptr ? PyObject_IsTrue(empty_result) : -1;
            Py_XDECREF(empty_result);
            if (is_empty < 0)
            {
                Py_DECREF(reschedule_requests);
                Py_DECREF(request_queue);
                Py_DECREF(request_event);
                return nullptr;
            }
            if (is_empty != 0)
            {
                break;
            }

            PyObject* request = PyObject_CallMethod(request_queue, "get", nullptr);
            PyObject* request_parts = request != nullptr ? PySequence_Fast(request, "service change request must be a sequence") : nullptr;
            if (request == nullptr || request_parts == nullptr || PySequence_Fast_GET_SIZE(request_parts) < 4)
            {
                Py_XDECREF(request);
                Py_XDECREF(request_parts);
                Py_DECREF(reschedule_requests);
                Py_DECREF(request_queue);
                Py_DECREF(request_event);
                return nullptr;
            }

            PyObject* zeroconf = PySequence_Fast_GET_ITEM(request_parts, 0);
            PyObject* service_type = PySequence_Fast_GET_ITEM(request_parts, 1);
            PyObject* name = PySequence_Fast_GET_ITEM(request_parts, 2);
            PyObject* state_change = PySequence_Fast_GET_ITEM(request_parts, 3);
            const int change_result = zero_conf_client_on_service_changed_impl(client, zeroconf, service_type, name, state_change);
            if (change_result < 0)
            {
                PyErr_Clear();
                if (call_logger_log("e", "Failed to get service info for [%s] [%s], the request will be rescheduled", service_type, name) != 0 ||
                    PyList_Append(reschedule_requests, request) != 0)
                {
                    Py_DECREF(request_parts);
                    Py_DECREF(request);
                    Py_DECREF(reschedule_requests);
                    Py_DECREF(request_queue);
                    Py_DECREF(request_event);
                    return nullptr;
                }
            }
            else if (change_result == 0 && PyList_Append(reschedule_requests, request) != 0)
            {
                Py_DECREF(request_parts);
                Py_DECREF(request);
                Py_DECREF(reschedule_requests);
                Py_DECREF(request_queue);
                Py_DECREF(request_event);
                return nullptr;
            }
            Py_DECREF(request_parts);
            Py_DECREF(request);
        }

        const Py_ssize_t reschedule_count = PyList_GET_SIZE(reschedule_requests);
        for (Py_ssize_t index = 0; index < reschedule_count; ++index)
        {
            PyObject* request = PyList_GET_ITEM(reschedule_requests, index);
            PyObject* put_result = PyObject_CallMethod(request_queue, "put", "(O)", request);
            if (put_result == nullptr)
            {
                Py_DECREF(reschedule_requests);
                Py_DECREF(request_queue);
                Py_DECREF(request_event);
                return nullptr;
            }
            Py_DECREF(put_result);
        }
        Py_DECREF(reschedule_requests);
    }
}

PyObject* zero_conf_client_on_service_changed(PyObject*, PyObject* args)
{
    PyObject* client = nullptr;
    PyObject* zero_conf = nullptr;
    PyObject* service_type = nullptr;
    PyObject* name = nullptr;
    PyObject* state_change = nullptr;
    if (!PyArg_ParseTuple(args, "OOOOO:zero_conf_client_on_service_changed", &client, &zero_conf, &service_type, &name, &state_change))
    {
        return nullptr;
    }

    const int result = zero_conf_client_on_service_changed_impl(client, zero_conf, service_type, name, state_change);
    if (result < 0)
    {
        return nullptr;
    }
    if (result == 0)
    {
        Py_RETURN_FALSE;
    }
    Py_RETURN_TRUE;
}

PyObject* zero_conf_client_on_service_added(PyObject*, PyObject* args)
{
    PyObject* client = nullptr;
    PyObject* zero_conf = nullptr;
    PyObject* service_type = nullptr;
    PyObject* name = nullptr;
    if (!PyArg_ParseTuple(args, "OOOO:zero_conf_client_on_service_added", &client, &zero_conf, &service_type, &name))
    {
        return nullptr;
    }

    const int result = zero_conf_client_on_service_added_impl(client, zero_conf, service_type, name);
    if (result < 0)
    {
        return nullptr;
    }
    if (result == 0)
    {
        Py_RETURN_FALSE;
    }
    Py_RETURN_TRUE;
}

PyObject* zero_conf_client_on_service_removed(PyObject*, PyObject* args)
{
    PyObject* client = nullptr;
    PyObject* name = nullptr;
    if (!PyArg_ParseTuple(args, "OO:zero_conf_client_on_service_removed", &client, &name))
    {
        return nullptr;
    }

    const int result = zero_conf_client_on_service_removed_impl(client, name);
    if (result < 0)
    {
        return nullptr;
    }
    Py_RETURN_TRUE;
}

PyObject* local_cluster_output_device_manager_get_stored_manual_addresses_impl(PyObject* manager)
{
    PyObject* app_class = import_attr("cura.CuraApplication", "CuraApplication");
    PyObject* application = app_class != nullptr ? PyObject_CallMethod(app_class, "getInstance", nullptr) : nullptr;
    PyObject* preferences = application != nullptr ? PyObject_CallMethod(application, "getPreferences", nullptr) : nullptr;
    PyObject* key = PyObject_GetAttrString(manager, "MANUAL_DEVICES_PREFERENCE_KEY");
    PyObject* empty_text = PyUnicode_FromString("");
    PyObject* add_preference_result = (preferences != nullptr && key != nullptr && empty_text != nullptr)
        ? PyObject_CallMethod(preferences, "addPreference", "OO", key, empty_text)
        : nullptr;
    PyObject* manual_instances = (preferences != nullptr && key != nullptr)
        ? PyObject_CallMethod(preferences, "getValue", "O", key)
        : nullptr;
    PyObject* split_result = manual_instances != nullptr ? PyObject_CallMethod(manual_instances, "split", "s", ",") : nullptr;
    Py_XDECREF(app_class);
    Py_XDECREF(application);
    Py_XDECREF(preferences);
    Py_XDECREF(key);
    Py_XDECREF(empty_text);
    Py_XDECREF(add_preference_result);
    Py_XDECREF(manual_instances);
    return split_result;
}

PyObject* local_cluster_output_device_manager_get_printer_type_identifiers_impl()
{
    PyObject* app_class = import_attr("cura.CuraApplication", "CuraApplication");
    PyObject* application = app_class != nullptr ? PyObject_CallMethod(app_class, "getInstance", nullptr) : nullptr;
    PyObject* container_registry = application != nullptr ? PyObject_CallMethod(application, "getContainerRegistry", nullptr) : nullptr;
    Py_XDECREF(app_class);
    Py_XDECREF(application);
    if (container_registry == nullptr)
    {
        Py_XDECREF(container_registry);
        return nullptr;
    }

    PyObject* find_method = PyObject_GetAttrString(container_registry, "findContainersMetadata");
    PyObject* call_args = PyTuple_New(0);
    PyObject* call_kwargs = Py_BuildValue("{s:s,s:s}", "type", "machine", "manufacturer", "Ultimaker B.V.");
    PyObject* ultimaker_machines = (find_method != nullptr && call_args != nullptr && call_kwargs != nullptr)
        ? PyObject_Call(find_method, call_args, call_kwargs)
        : nullptr;
    Py_XDECREF(find_method);
    Py_XDECREF(call_args);
    Py_XDECREF(call_kwargs);
    Py_DECREF(container_registry);
    if (ultimaker_machines == nullptr)
    {
        return nullptr;
    }

    PyObject* machine_sequence = PySequence_Fast(ultimaker_machines, "Ultimaker machine metadata must be a sequence");
    Py_DECREF(ultimaker_machines);
    if (machine_sequence == nullptr)
    {
        return nullptr;
    }

    PyObject* found_machine_type_identifiers = PyDict_New();
    if (found_machine_type_identifiers == nullptr)
    {
        Py_DECREF(machine_sequence);
        return nullptr;
    }

    const Py_ssize_t machine_count = PySequence_Fast_GET_SIZE(machine_sequence);
    for (Py_ssize_t index = 0; index < machine_count; ++index)
    {
        PyObject* machine = PySequence_Fast_GET_ITEM(machine_sequence, index);
        PyObject* machine_type = PyObject_CallMethod(machine, "get", "sO", "id", Py_None);
        PyObject* machine_bom_numbers = PyObject_CallMethod(machine, "get", "sO", "bom_numbers", Py_None);
        const int has_machine_type = machine_type != nullptr ? PyObject_IsTrue(machine_type) : -1;
        const int has_bom_numbers = machine_bom_numbers != nullptr ? PyObject_IsTrue(machine_bom_numbers) : -1;
        if (machine_type == nullptr || machine_bom_numbers == nullptr || has_machine_type < 0 || has_bom_numbers < 0)
        {
            Py_XDECREF(machine_type);
            Py_XDECREF(machine_bom_numbers);
            Py_DECREF(found_machine_type_identifiers);
            Py_DECREF(machine_sequence);
            return nullptr;
        }
        if (has_machine_type != 0 && has_bom_numbers != 0)
        {
            PyObject* bom_sequence = PySequence_Fast(machine_bom_numbers, "bom_numbers must be a sequence");
            if (bom_sequence == nullptr)
            {
                Py_DECREF(machine_type);
                Py_DECREF(machine_bom_numbers);
                Py_DECREF(found_machine_type_identifiers);
                Py_DECREF(machine_sequence);
                return nullptr;
            }
            const Py_ssize_t bom_count = PySequence_Fast_GET_SIZE(bom_sequence);
            for (Py_ssize_t bom_index = 0; bom_index < bom_count; ++bom_index)
            {
                PyObject* bom_number = PySequence_Fast_GET_ITEM(bom_sequence, bom_index);
                PyObject* bom_text = PyObject_Str(bom_number);
                if (bom_text == nullptr || PyDict_SetItem(found_machine_type_identifiers, bom_text, machine_type) != 0)
                {
                    Py_XDECREF(bom_text);
                    Py_DECREF(bom_sequence);
                    Py_DECREF(machine_type);
                    Py_DECREF(machine_bom_numbers);
                    Py_DECREF(found_machine_type_identifiers);
                    Py_DECREF(machine_sequence);
                    return nullptr;
                }
                Py_DECREF(bom_text);
            }
            Py_DECREF(bom_sequence);
        }
        Py_DECREF(machine_type);
        Py_DECREF(machine_bom_numbers);
    }
    Py_DECREF(machine_sequence);
    return found_machine_type_identifiers;
}

int local_cluster_output_device_manager_on_device_discovered_impl(PyObject* manager, PyObject* key, PyObject* address, PyObject* properties)
{
    PyObject* machine_key = PyBytes_FromString("machine");
    PyObject* empty_bytes = PyBytes_FromString("");
    PyObject* machine_identifier = (properties != nullptr && machine_key != nullptr && empty_bytes != nullptr)
        ? PyObject_CallMethod(properties, "get", "OO", machine_key, empty_bytes)
        : nullptr;
    PyObject* machine_identifier_text = machine_identifier != nullptr ? PyObject_CallMethod(machine_identifier, "decode", "s", "utf-8") : nullptr;
    PyObject* printer_type_identifiers = local_cluster_output_device_manager_get_printer_type_identifiers_impl();
    PyObject* printer_type_key = PyBytes_FromString("printer_type");
    PyObject* unknown_printer_type = PyBytes_FromString("Unknown");
    if (machine_key == nullptr || empty_bytes == nullptr || machine_identifier == nullptr || machine_identifier_text == nullptr ||
        printer_type_identifiers == nullptr || printer_type_key == nullptr || unknown_printer_type == nullptr ||
        PyDict_SetItem(properties, printer_type_key, unknown_printer_type) != 0)
    {
        Py_XDECREF(machine_key);
        Py_XDECREF(empty_bytes);
        Py_XDECREF(machine_identifier);
        Py_XDECREF(machine_identifier_text);
        Py_XDECREF(printer_type_identifiers);
        Py_XDECREF(printer_type_key);
        Py_XDECREF(unknown_printer_type);
        return -1;
    }
    Py_DECREF(machine_key);
    Py_DECREF(empty_bytes);
    Py_DECREF(machine_identifier);
    Py_DECREF(unknown_printer_type);

    PyObject* printer_type_items = PyMapping_Items(printer_type_identifiers);
    Py_DECREF(printer_type_identifiers);
    if (printer_type_items == nullptr)
    {
        Py_DECREF(machine_identifier_text);
        Py_DECREF(printer_type_key);
        return -1;
    }
    PyObject* printer_type_sequence = PySequence_Fast(printer_type_items, "printer type identifiers must be a sequence");
    Py_DECREF(printer_type_items);
    if (printer_type_sequence == nullptr)
    {
        Py_DECREF(machine_identifier_text);
        Py_DECREF(printer_type_key);
        return -1;
    }

    const Py_ssize_t item_count = PySequence_Fast_GET_SIZE(printer_type_sequence);
    for (Py_ssize_t index = 0; index < item_count; ++index)
    {
        PyObject* item = PySequence_Fast_GET_ITEM(printer_type_sequence, index);
        PyObject* bom = PySequence_GetItem(item, 0);
        PyObject* printer_type = PySequence_GetItem(item, 1);
        PyObject* match_result = (machine_identifier_text != nullptr && bom != nullptr)
            ? PyObject_CallMethod(machine_identifier_text, "startswith", "O", bom)
            : nullptr;
        int startswith = -1;
        if (match_result != nullptr)
        {
            startswith = PyObject_IsTrue(match_result);
        }
        Py_XDECREF(match_result);
        if (bom == nullptr || printer_type == nullptr || startswith < 0)
        {
            Py_XDECREF(bom);
            Py_XDECREF(printer_type);
            Py_DECREF(printer_type_sequence);
            Py_DECREF(machine_identifier_text);
            Py_DECREF(printer_type_key);
            return -1;
        }
        if (startswith != 0)
        {
            PyObject* printer_type_bytes = PyObject_CallMethod(printer_type, "encode", "s", "utf8");
            if (printer_type_bytes == nullptr || PyDict_SetItem(properties, printer_type_key, printer_type_bytes) != 0)
            {
                Py_XDECREF(printer_type_bytes);
                Py_DECREF(bom);
                Py_DECREF(printer_type);
                Py_DECREF(printer_type_sequence);
                Py_DECREF(machine_identifier_text);
                Py_DECREF(printer_type_key);
                return -1;
            }
            Py_DECREF(printer_type_bytes);
            Py_DECREF(bom);
            Py_DECREF(printer_type);
            break;
        }
        Py_DECREF(bom);
        Py_DECREF(printer_type);
    }
    Py_DECREF(printer_type_sequence);
    Py_DECREF(machine_identifier_text);
    Py_DECREF(printer_type_key);

    PyObject* local_cluster_output_device_class = import_attr("plugins.UM3NetworkPrinting.src.Network.LocalClusterOutputDeviceManager", "LocalClusterOutputDevice");
    PyObject* device = local_cluster_output_device_class != nullptr
        ? PyObject_CallFunctionObjArgs(local_cluster_output_device_class, key, address, properties, nullptr)
        : nullptr;
    Py_XDECREF(local_cluster_output_device_class);
    if (device == nullptr)
    {
        return -1;
    }

    PyObject* app_class = import_attr("cura.CuraApplication", "CuraApplication");
    PyObject* application = app_class != nullptr ? PyObject_CallMethod(app_class, "getInstance", nullptr) : nullptr;
    PyObject* discovered_printers_model = application != nullptr ? PyObject_CallMethod(application, "getDiscoveredPrintersModel", nullptr) : nullptr;
    PyObject* discovered_by_address = discovered_printers_model != nullptr ? PyObject_GetAttrString(discovered_printers_model, "discoveredPrintersByAddress") : nullptr;
    const int has_address = (discovered_by_address != nullptr) ? PySequence_Contains(discovered_by_address, address) : -1;
    Py_XDECREF(app_class);
    Py_XDECREF(application);
    Py_XDECREF(discovered_by_address);
    if (discovered_printers_model == nullptr || has_address < 0)
    {
        Py_XDECREF(discovered_printers_model);
        Py_DECREF(device);
        return -1;
    }

    PyObject* device_name = PyObject_CallMethod(device, "getName", nullptr);
    PyObject* device_printer_type = PyObject_GetAttrString(device, "printerType");
    if (device_name == nullptr || device_printer_type == nullptr)
    {
        Py_XDECREF(device_name);
        Py_XDECREF(device_printer_type);
        Py_DECREF(discovered_printers_model);
        Py_DECREF(device);
        return -1;
    }

    PyObject* model_result = nullptr;
    if (has_address != 0)
    {
        model_result = PyObject_CallMethod(discovered_printers_model, "updateDiscoveredPrinter", "OOO", address, device_name, device_printer_type);
    }
    else
    {
        PyObject* device_id = PyObject_CallMethod(device, "getId", nullptr);
        PyObject* create_callback = PyObject_GetAttrString(manager, "_createMachineFromDiscoveredDevice");
        if (device_id == nullptr || create_callback == nullptr)
        {
            Py_XDECREF(device_id);
            Py_XDECREF(create_callback);
            Py_DECREF(device_name);
            Py_DECREF(device_printer_type);
            Py_DECREF(discovered_printers_model);
            Py_DECREF(device);
            return -1;
        }
        model_result = PyObject_CallMethod(
            discovered_printers_model,
            "addDiscoveredPrinter",
            "OOOOOO",
            address,
            device_id,
            device_name,
            create_callback,
            device_printer_type,
            device);
        Py_DECREF(device_id);
        Py_DECREF(create_callback);
    }
    Py_DECREF(device_name);
    Py_DECREF(device_printer_type);
    Py_DECREF(discovered_printers_model);
    if (model_result == nullptr)
    {
        Py_DECREF(device);
        return -1;
    }
    Py_DECREF(model_result);

    PyObject* discovered_devices = PyObject_GetAttrString(manager, "_discovered_devices");
    PyObject* device_id = PyObject_CallMethod(device, "getId", nullptr);
    if (discovered_devices == nullptr || device_id == nullptr || PyObject_SetItem(discovered_devices, device_id, device) != 0)
    {
        Py_XDECREF(discovered_devices);
        Py_XDECREF(device_id);
        Py_DECREF(device);
        return -1;
    }
    Py_DECREF(discovered_devices);
    Py_DECREF(device_id);

    PyObject* discovered_devices_changed = PyObject_GetAttrString(manager, "discoveredDevicesChanged");
    PyObject* emit_result = discovered_devices_changed != nullptr ? PyObject_CallMethod(discovered_devices_changed, "emit", nullptr) : nullptr;
    Py_XDECREF(discovered_devices_changed);
    if (emit_result == nullptr)
    {
        Py_DECREF(device);
        return -1;
    }
    Py_DECREF(emit_result);

    PyObject* connect_result = PyObject_CallMethod(manager, "_connectToActiveMachine", nullptr);
    Py_DECREF(device);
    if (connect_result == nullptr)
    {
        return -1;
    }
    Py_DECREF(connect_result);
    return 0;
}

PyObject* local_cluster_output_device_manager_get_stored_manual_addresses(PyObject*, PyObject* args)
{
    PyObject* manager = nullptr;
    if (!PyArg_ParseTuple(args, "O:local_cluster_output_device_manager_get_stored_manual_addresses", &manager))
    {
        return nullptr;
    }
    return local_cluster_output_device_manager_get_stored_manual_addresses_impl(manager);
}

PyObject* local_cluster_output_device_manager_store_manual_address(PyObject*, PyObject* args)
{
    PyObject* manager = nullptr;
    PyObject* address = nullptr;
    if (!PyArg_ParseTuple(args, "OO:local_cluster_output_device_manager_store_manual_address", &manager, &address))
    {
        return nullptr;
    }

    PyObject* stored_addresses = local_cluster_output_device_manager_get_stored_manual_addresses_impl(manager);
    if (stored_addresses == nullptr)
    {
        return nullptr;
    }
    const int has_address = PySequence_Contains(stored_addresses, address);
    if (has_address < 0)
    {
        Py_DECREF(stored_addresses);
        return nullptr;
    }
    if (has_address != 0)
    {
        Py_DECREF(stored_addresses);
        Py_RETURN_NONE;
    }
    if (PyList_Append(stored_addresses, address) != 0)
    {
        Py_DECREF(stored_addresses);
        return nullptr;
    }

    PyObject* delimiter = PyUnicode_FromString(",");
    PyObject* joined_value = delimiter != nullptr ? PyUnicode_Join(delimiter, stored_addresses) : nullptr;
    Py_DECREF(stored_addresses);
    Py_XDECREF(delimiter);
    if (joined_value == nullptr)
    {
        return nullptr;
    }

    PyObject* app_class = import_attr("cura.CuraApplication", "CuraApplication");
    PyObject* application = app_class != nullptr ? PyObject_CallMethod(app_class, "getInstance", nullptr) : nullptr;
    PyObject* preferences = application != nullptr ? PyObject_CallMethod(application, "getPreferences", nullptr) : nullptr;
    PyObject* key = PyObject_GetAttrString(manager, "MANUAL_DEVICES_PREFERENCE_KEY");
    PyObject* set_result = (preferences != nullptr && key != nullptr) ? PyObject_CallMethod(preferences, "setValue", "OO", key, joined_value) : nullptr;
    Py_XDECREF(app_class);
    Py_XDECREF(application);
    Py_XDECREF(preferences);
    Py_XDECREF(key);
    Py_DECREF(joined_value);
    if (set_result == nullptr)
    {
        return nullptr;
    }
    Py_DECREF(set_result);
    Py_RETURN_NONE;
}

PyObject* local_cluster_output_device_manager_remove_stored_manual_address(PyObject*, PyObject* args)
{
    PyObject* manager = nullptr;
    PyObject* address = nullptr;
    if (!PyArg_ParseTuple(args, "OO:local_cluster_output_device_manager_remove_stored_manual_address", &manager, &address))
    {
        return nullptr;
    }

    PyObject* stored_addresses = local_cluster_output_device_manager_get_stored_manual_addresses_impl(manager);
    if (stored_addresses == nullptr)
    {
        return nullptr;
    }

    Py_ssize_t remove_index = -1;
    const Py_ssize_t address_count = PySequence_Size(stored_addresses);
    if (address_count < 0)
    {
        Py_DECREF(stored_addresses);
        return nullptr;
    }
    for (Py_ssize_t index = 0; index < address_count; ++index)
    {
        PyObject* current = PySequence_GetItem(stored_addresses, index);
        const int matches = current != nullptr ? PyObject_RichCompareBool(current, address, Py_EQ) : -1;
        Py_XDECREF(current);
        if (matches < 0)
        {
            Py_DECREF(stored_addresses);
            return nullptr;
        }
        if (matches != 0)
        {
            remove_index = index;
            break;
        }
    }

    if (remove_index < 0)
    {
        Py_DECREF(stored_addresses);
        if (call_logger_log("w", "Could not remove address from stored_addresses, it was not there") != 0)
        {
            return nullptr;
        }
        Py_RETURN_NONE;
    }
    if (PySequence_DelItem(stored_addresses, remove_index) != 0)
    {
        Py_DECREF(stored_addresses);
        return nullptr;
    }

    PyObject* delimiter = PyUnicode_FromString(",");
    PyObject* joined_value = delimiter != nullptr ? PyUnicode_Join(delimiter, stored_addresses) : nullptr;
    Py_DECREF(stored_addresses);
    Py_XDECREF(delimiter);
    if (joined_value == nullptr)
    {
        return nullptr;
    }

    PyObject* app_class = import_attr("cura.CuraApplication", "CuraApplication");
    PyObject* application = app_class != nullptr ? PyObject_CallMethod(app_class, "getInstance", nullptr) : nullptr;
    PyObject* preferences = application != nullptr ? PyObject_CallMethod(application, "getPreferences", nullptr) : nullptr;
    PyObject* key = PyObject_GetAttrString(manager, "MANUAL_DEVICES_PREFERENCE_KEY");
    PyObject* set_result = (preferences != nullptr && key != nullptr) ? PyObject_CallMethod(preferences, "setValue", "OO", key, joined_value) : nullptr;
    Py_XDECREF(app_class);
    Py_XDECREF(application);
    Py_XDECREF(preferences);
    Py_XDECREF(key);
    Py_DECREF(joined_value);
    if (set_result == nullptr)
    {
        return nullptr;
    }
    Py_DECREF(set_result);
    Py_RETURN_NONE;
}

PyObject* local_cluster_output_device_manager_get_printer_type_identifiers(PyObject*, PyObject* args)
{
    if (!PyArg_ParseTuple(args, ":local_cluster_output_device_manager_get_printer_type_identifiers"))
    {
        return nullptr;
    }
    return local_cluster_output_device_manager_get_printer_type_identifiers_impl();
}

PyObject* local_cluster_output_device_manager_on_device_discovered(PyObject*, PyObject* args)
{
    PyObject* manager = nullptr;
    PyObject* key = nullptr;
    PyObject* address = nullptr;
    PyObject* properties = nullptr;
    if (!PyArg_ParseTuple(args, "OOOO:local_cluster_output_device_manager_on_device_discovered", &manager, &key, &address, &properties))
    {
        return nullptr;
    }
    if (local_cluster_output_device_manager_on_device_discovered_impl(manager, key, address, properties) != 0)
    {
        return nullptr;
    }
    Py_RETURN_NONE;
}

PyObject* local_cluster_output_device_manager_on_discovered_device_removed(PyObject*, PyObject* args)
{
    PyObject* manager = nullptr;
    PyObject* device_id = nullptr;
    if (!PyArg_ParseTuple(args, "OO:local_cluster_output_device_manager_on_discovered_device_removed", &manager, &device_id))
    {
        return nullptr;
    }

    PyObject* discovered_devices = PyObject_GetAttrString(manager, "_discovered_devices");
    PyObject* device = discovered_devices != nullptr ? PyObject_CallMethod(discovered_devices, "pop", "OO", device_id, Py_None) : nullptr;
    Py_XDECREF(discovered_devices);
    if (device == nullptr)
    {
        return nullptr;
    }
    if (device == Py_None)
    {
        Py_DECREF(device);
        Py_RETURN_NONE;
    }

    PyObject* close_result = PyObject_CallMethod(device, "close", nullptr);
    PyObject* device_address = PyObject_GetAttrString(device, "address");
    Py_DECREF(device);
    if (close_result == nullptr || device_address == nullptr)
    {
        Py_XDECREF(close_result);
        Py_XDECREF(device_address);
        return nullptr;
    }
    Py_DECREF(close_result);

    PyObject* app_class = import_attr("cura.CuraApplication", "CuraApplication");
    PyObject* application = app_class != nullptr ? PyObject_CallMethod(app_class, "getInstance", nullptr) : nullptr;
    PyObject* discovered_printers_model = application != nullptr ? PyObject_CallMethod(application, "getDiscoveredPrintersModel", nullptr) : nullptr;
    PyObject* remove_result = discovered_printers_model != nullptr ? PyObject_CallMethod(discovered_printers_model, "removeDiscoveredPrinter", "O", device_address) : nullptr;
    Py_XDECREF(app_class);
    Py_XDECREF(application);
    Py_XDECREF(discovered_printers_model);
    Py_DECREF(device_address);
    if (remove_result == nullptr)
    {
        return nullptr;
    }
    Py_DECREF(remove_result);

    PyObject* discovered_devices_changed = PyObject_GetAttrString(manager, "discoveredDevicesChanged");
    PyObject* emit_result = discovered_devices_changed != nullptr ? PyObject_CallMethod(discovered_devices_changed, "emit", nullptr) : nullptr;
    Py_XDECREF(discovered_devices_changed);
    if (emit_result == nullptr)
    {
        return nullptr;
    }
    Py_DECREF(emit_result);
    Py_RETURN_NONE;
}

PyObject* local_cluster_output_device_manager_on_check_manual_device_response(PyObject*, PyObject* args)
{
    PyObject* manager = nullptr;
    PyObject* address = nullptr;
    PyObject* status = nullptr;
    PyObject* callback = Py_None;
    if (!PyArg_ParseTuple(args, "OOO|O:local_cluster_output_device_manager_on_check_manual_device_response", &manager, &address, &status, &callback))
    {
        return nullptr;
    }

    PyObject* properties = PyDict_New();
    PyObject* name_key = PyBytes_FromString("name");
    PyObject* address_key = PyBytes_FromString("address");
    PyObject* machine_key = PyBytes_FromString("machine");
    PyObject* manual_key = PyBytes_FromString("manual");
    PyObject* firmware_key = PyBytes_FromString("firmware_version");
    PyObject* cluster_size_key = PyBytes_FromString("cluster_size");
    PyObject* manual_true = PyBytes_FromString("true");
    PyObject* cluster_size_one = PyBytes_FromString("1");
    PyObject* status_name = PyObject_GetAttrString(status, "name");
    PyObject* status_name_bytes = status_name != nullptr ? PyObject_CallMethod(status_name, "encode", "s", "utf-8") : nullptr;
    PyObject* address_bytes = address != nullptr ? PyObject_CallMethod(address, "encode", "s", "utf-8") : nullptr;
    PyObject* hardware = PyObject_GetAttrString(status, "hardware");
    PyObject* empty_type_id = PyUnicode_FromString("");
    PyObject* type_id = (hardware != nullptr && empty_type_id != nullptr) ? PyObject_CallMethod(hardware, "get", "sO", "typeid", empty_type_id) : nullptr;
    PyObject* type_id_text = type_id != nullptr ? PyObject_Str(type_id) : nullptr;
    PyObject* type_id_bytes = type_id_text != nullptr ? PyObject_CallMethod(type_id_text, "encode", "s", "utf-8") : nullptr;
    PyObject* firmware = PyObject_GetAttrString(status, "firmware");
    PyObject* firmware_bytes = firmware != nullptr ? PyObject_CallMethod(firmware, "encode", "s", "utf-8") : nullptr;
    if (properties == nullptr || name_key == nullptr || address_key == nullptr || machine_key == nullptr || manual_key == nullptr ||
        firmware_key == nullptr || cluster_size_key == nullptr || manual_true == nullptr || cluster_size_one == nullptr ||
        status_name_bytes == nullptr || address_bytes == nullptr || type_id_bytes == nullptr || firmware_bytes == nullptr ||
        PyDict_SetItem(properties, name_key, status_name_bytes) != 0 ||
        PyDict_SetItem(properties, address_key, address_bytes) != 0 ||
        PyDict_SetItem(properties, machine_key, type_id_bytes) != 0 ||
        PyDict_SetItem(properties, manual_key, manual_true) != 0 ||
        PyDict_SetItem(properties, firmware_key, firmware_bytes) != 0 ||
        PyDict_SetItem(properties, cluster_size_key, cluster_size_one) != 0)
    {
        Py_XDECREF(properties);
        Py_XDECREF(name_key);
        Py_XDECREF(address_key);
        Py_XDECREF(machine_key);
        Py_XDECREF(manual_key);
        Py_XDECREF(firmware_key);
        Py_XDECREF(cluster_size_key);
        Py_XDECREF(manual_true);
        Py_XDECREF(cluster_size_one);
        Py_XDECREF(status_name);
        Py_XDECREF(status_name_bytes);
        Py_XDECREF(address_bytes);
        Py_XDECREF(hardware);
        Py_XDECREF(empty_type_id);
        Py_XDECREF(type_id);
        Py_XDECREF(type_id_text);
        Py_XDECREF(type_id_bytes);
        Py_XDECREF(firmware);
        Py_XDECREF(firmware_bytes);
        return nullptr;
    }
    Py_DECREF(name_key);
    Py_DECREF(address_key);
    Py_DECREF(machine_key);
    Py_DECREF(manual_key);
    Py_DECREF(firmware_key);
    Py_DECREF(cluster_size_key);
    Py_DECREF(manual_true);
    Py_DECREF(cluster_size_one);
    Py_XDECREF(status_name);
    Py_DECREF(status_name_bytes);
    Py_DECREF(address_bytes);
    Py_XDECREF(hardware);
    Py_XDECREF(empty_type_id);
    Py_XDECREF(type_id);
    Py_XDECREF(type_id_text);
    Py_DECREF(type_id_bytes);
    Py_XDECREF(firmware);
    Py_DECREF(firmware_bytes);

    PyObject* manual_device_id = PyUnicode_FromFormat("manual:%S", address);
    if (manual_device_id == nullptr || local_cluster_output_device_manager_on_device_discovered_impl(manager, manual_device_id, address, properties) != 0)
    {
        Py_XDECREF(manual_device_id);
        Py_DECREF(properties);
        return nullptr;
    }
    Py_DECREF(manual_device_id);
    Py_DECREF(properties);

    PyObject* store_args = PyTuple_Pack(2, manager, address);
    PyObject* store_result = store_args != nullptr ? local_cluster_output_device_manager_store_manual_address(nullptr, store_args) : nullptr;
    Py_XDECREF(store_args);
    if (store_result == nullptr)
    {
        return nullptr;
    }
    Py_DECREF(store_result);

    if (callback != Py_None)
    {
        PyObject* app_class = import_attr("cura.CuraApplication", "CuraApplication");
        PyObject* application = app_class != nullptr ? PyObject_CallMethod(app_class, "getInstance", nullptr) : nullptr;
        PyObject* call_later_result = application != nullptr ? PyObject_CallMethod(application, "callLater", "OOO", callback, Py_True, address) : nullptr;
        Py_XDECREF(app_class);
        Py_XDECREF(application);
        if (call_later_result == nullptr)
        {
            return nullptr;
        }
        Py_DECREF(call_later_result);
    }

    Py_RETURN_NONE;
}

PyObject* local_cluster_output_device_manager_start(PyObject*, PyObject* args)
{
    PyObject* manager = nullptr;
    if (!PyArg_ParseTuple(args, "O:local_cluster_output_device_manager_start", &manager))
    {
        return nullptr;
    }

    PyObject* zero_conf_client = PyObject_GetAttrString(manager, "_zero_conf_client");
    PyObject* start_result = zero_conf_client != nullptr ? PyObject_CallMethod(zero_conf_client, "start", nullptr) : nullptr;
    Py_XDECREF(zero_conf_client);
    if (start_result == nullptr)
    {
        return nullptr;
    }
    Py_DECREF(start_result);

    PyObject* stored_addresses = PyObject_CallMethod(manager, "_getStoredManualAddresses", nullptr);
    PyObject* address_sequence = stored_addresses != nullptr ? PySequence_Fast(stored_addresses, "stored manual addresses must be a sequence") : nullptr;
    Py_XDECREF(stored_addresses);
    if (address_sequence == nullptr)
    {
        return nullptr;
    }

    const Py_ssize_t address_count = PySequence_Fast_GET_SIZE(address_sequence);
    for (Py_ssize_t index = 0; index < address_count; ++index)
    {
        PyObject* address = PySequence_Fast_GET_ITEM(address_sequence, index);
        PyObject* add_result = PyObject_CallMethod(manager, "addManualDevice", "O", address);
        if (add_result == nullptr)
        {
            Py_DECREF(address_sequence);
            return nullptr;
        }
        Py_DECREF(add_result);
    }
    Py_DECREF(address_sequence);
    Py_RETURN_NONE;
}

PyObject* local_cluster_output_device_manager_stop(PyObject*, PyObject* args)
{
    PyObject* manager = nullptr;
    if (!PyArg_ParseTuple(args, "O:local_cluster_output_device_manager_stop", &manager))
    {
        return nullptr;
    }

    PyObject* zero_conf_client = PyObject_GetAttrString(manager, "_zero_conf_client");
    PyObject* stop_result = zero_conf_client != nullptr ? PyObject_CallMethod(zero_conf_client, "stop", nullptr) : nullptr;
    Py_XDECREF(zero_conf_client);
    if (stop_result == nullptr)
    {
        return nullptr;
    }
    Py_DECREF(stop_result);

    PyObject* discovered_devices = PyObject_GetAttrString(manager, "_discovered_devices");
    PyObject* keys = discovered_devices != nullptr ? PyObject_CallMethod(discovered_devices, "keys", nullptr) : nullptr;
    PyObject* key_list = keys != nullptr ? PySequence_List(keys) : nullptr;
    Py_XDECREF(keys);
    Py_XDECREF(discovered_devices);
    if (key_list == nullptr)
    {
        return nullptr;
    }

    const Py_ssize_t key_count = PyList_GET_SIZE(key_list);
    for (Py_ssize_t index = 0; index < key_count; ++index)
    {
        PyObject* instance_name = PyList_GET_ITEM(key_list, index);
        PyObject* remove_result = PyObject_CallMethod(manager, "_onDiscoveredDeviceRemoved", "O", instance_name);
        if (remove_result == nullptr)
        {
            Py_DECREF(key_list);
            return nullptr;
        }
        Py_DECREF(remove_result);
    }
    Py_DECREF(key_list);
    Py_RETURN_NONE;
}

PyObject* local_cluster_output_device_manager_start_discovery(PyObject*, PyObject* args)
{
    PyObject* manager = nullptr;
    if (!PyArg_ParseTuple(args, "O:local_cluster_output_device_manager_start_discovery", &manager))
    {
        return nullptr;
    }

    PyObject* stop_result = PyObject_CallMethod(manager, "stop", nullptr);
    PyObject* start_result = stop_result != nullptr ? PyObject_CallMethod(manager, "start", nullptr) : nullptr;
    Py_XDECREF(stop_result);
    if (start_result == nullptr)
    {
        Py_XDECREF(start_result);
        return nullptr;
    }
    Py_DECREF(start_result);
    Py_RETURN_NONE;
}

PyObject* local_cluster_output_device_manager_add_manual_device(PyObject*, PyObject* args)
{
    PyObject* manager = nullptr;
    PyObject* address = nullptr;
    PyObject* callback = Py_None;
    if (!PyArg_ParseTuple(args, "OO|O:local_cluster_output_device_manager_add_manual_device", &manager, &address, &callback))
    {
        return nullptr;
    }

    PyObject* cluster_api_client_class = import_attr("plugins.UM3NetworkPrinting.src.Network.LocalClusterOutputDeviceManager", "ClusterApiClient");
    PyObject* partial = import_attr("functools", "partial");
    PyObject* logger_class = import_attr("UM.Logger", "Logger");
    PyObject* logger_log = logger_class != nullptr ? PyObject_GetAttrString(logger_class, "log") : nullptr;
    PyObject* error_level = PyUnicode_FromString("e");
    PyObject* error_format = PyUnicode_FromString("%s");
    PyObject* error_handler = (partial != nullptr && logger_log != nullptr && error_level != nullptr && error_format != nullptr)
        ? PyObject_CallFunctionObjArgs(partial, logger_log, error_level, error_format, nullptr)
        : nullptr;
    Py_XDECREF(logger_class);
    Py_XDECREF(logger_log);
    Py_XDECREF(error_level);
    Py_XDECREF(error_format);
    if (cluster_api_client_class == nullptr || partial == nullptr || error_handler == nullptr)
    {
        Py_XDECREF(cluster_api_client_class);
        Py_XDECREF(partial);
        Py_XDECREF(error_handler);
        return nullptr;
    }

    PyObject* api_client = PyObject_CallFunctionObjArgs(cluster_api_client_class, address, error_handler, nullptr);
    Py_DECREF(cluster_api_client_class);
    Py_DECREF(error_handler);
    if (api_client == nullptr)
    {
        Py_DECREF(partial);
        return nullptr;
    }

    PyObject* response_handler_method = PyObject_GetAttrString(manager, "_onCheckManualDeviceResponse");
    PyObject* partial_args = (response_handler_method != nullptr) ? PyTuple_Pack(2, response_handler_method, address) : nullptr;
    PyObject* partial_kwargs = PyDict_New();
    if (partial_kwargs == nullptr || (callback != Py_None && PyDict_SetItemString(partial_kwargs, "callback", callback) != 0) ||
        (callback == Py_None && PyDict_SetItemString(partial_kwargs, "callback", Py_None) != 0))
    {
        Py_XDECREF(response_handler_method);
        Py_XDECREF(partial_args);
        Py_XDECREF(partial_kwargs);
        Py_DECREF(api_client);
        Py_DECREF(partial);
        return nullptr;
    }
    PyObject* response_handler = partial_args != nullptr ? PyObject_Call(partial, partial_args, partial_kwargs) : nullptr;
    Py_DECREF(partial);
    Py_XDECREF(response_handler_method);
    Py_XDECREF(partial_args);
    Py_XDECREF(partial_kwargs);
    if (response_handler == nullptr)
    {
        Py_DECREF(api_client);
        return nullptr;
    }

    PyObject* get_system_result = PyObject_CallMethod(api_client, "getSystem", "O", response_handler);
    Py_DECREF(api_client);
    Py_DECREF(response_handler);
    if (get_system_result == nullptr)
    {
        return nullptr;
    }
    Py_DECREF(get_system_result);
    Py_RETURN_NONE;
}

PyObject* local_cluster_output_device_manager_remove_manual_device(PyObject*, PyObject* args)
{
    PyObject* manager = nullptr;
    PyObject* device_id = nullptr;
    PyObject* address = Py_None;
    if (!PyArg_ParseTuple(args, "OO|O:local_cluster_output_device_manager_remove_manual_device", &manager, &device_id, &address))
    {
        return nullptr;
    }

    PyObject* discovered_devices = PyObject_GetAttrString(manager, "_discovered_devices");
    if (discovered_devices == nullptr)
    {
        return nullptr;
    }

    int contains_device = PyDict_Check(discovered_devices) != 0 ? PyDict_Contains(discovered_devices, device_id) : PySequence_Contains(discovered_devices, device_id);
    if (contains_device < 0)
    {
        Py_DECREF(discovered_devices);
        return nullptr;
    }

    if (contains_device == 0 && address != Py_None)
    {
        PyObject* manual_device_id = PyUnicode_FromFormat("manual:%S", address);
        if (manual_device_id == nullptr)
        {
            Py_DECREF(discovered_devices);
            return nullptr;
        }
        device_id = manual_device_id;
        contains_device = PyDict_Check(discovered_devices) != 0 ? PyDict_Contains(discovered_devices, device_id) : PySequence_Contains(discovered_devices, device_id);
        if (contains_device < 0)
        {
            Py_DECREF(device_id);
            Py_DECREF(discovered_devices);
            return nullptr;
        }
    }
    else
    {
        Py_INCREF(device_id);
    }

    if (contains_device != 0)
    {
        if (address == Py_None)
        {
            PyObject* device = PyObject_GetItem(discovered_devices, device_id);
            PyObject* ip_address = device != nullptr ? PyObject_GetAttrString(device, "ipAddress") : nullptr;
            Py_XDECREF(device);
            if (ip_address == nullptr)
            {
                Py_DECREF(device_id);
                Py_DECREF(discovered_devices);
                return nullptr;
            }
            address = ip_address;
        }
        else
        {
            Py_INCREF(address);
        }

        PyObject* remove_result = PyObject_CallMethod(manager, "_onDiscoveredDeviceRemoved", "O", device_id);
        if (remove_result == nullptr)
        {
            Py_DECREF(address);
            Py_DECREF(device_id);
            Py_DECREF(discovered_devices);
            return nullptr;
        }
        Py_DECREF(remove_result);
    }
    else if (address != Py_None)
    {
        Py_INCREF(address);
    }

    Py_DECREF(device_id);
    Py_DECREF(discovered_devices);

    if (address != Py_None)
    {
        PyObject* stored_addresses = PyObject_CallMethod(manager, "_getStoredManualAddresses", nullptr);
        if (stored_addresses == nullptr)
        {
            Py_DECREF(address);
            return nullptr;
        }
        const int has_stored_address = PySequence_Contains(stored_addresses, address);
        Py_DECREF(stored_addresses);
        if (has_stored_address < 0)
        {
            Py_DECREF(address);
            return nullptr;
        }
        if (has_stored_address != 0)
        {
            PyObject* remove_address_result = PyObject_CallMethod(manager, "_removeStoredManualAddress", "O", address);
            Py_DECREF(address);
            if (remove_address_result == nullptr)
            {
                return nullptr;
            }
            Py_DECREF(remove_address_result);
        }
        else
        {
            Py_DECREF(address);
        }
    }

    Py_RETURN_NONE;
}

PyObject* local_cluster_output_device_manager_refresh_connections(PyObject*, PyObject* args)
{
    PyObject* manager = nullptr;
    if (!PyArg_ParseTuple(args, "O:local_cluster_output_device_manager_refresh_connections", &manager))
    {
        return nullptr;
    }

    PyObject* refresh_result = PyObject_CallMethod(manager, "_connectToActiveMachine", nullptr);
    if (refresh_result == nullptr)
    {
        return nullptr;
    }
    Py_DECREF(refresh_result);
    Py_RETURN_NONE;
}

PyObject* local_cluster_output_device_manager_get_discovered_devices(PyObject*, PyObject* args)
{
    PyObject* manager = nullptr;
    if (!PyArg_ParseTuple(args, "O:local_cluster_output_device_manager_get_discovered_devices", &manager))
    {
        return nullptr;
    }

    return PyObject_GetAttrString(manager, "_discovered_devices");
}

PyObject* local_cluster_output_device_manager_associate_active_machine_with_printer_device(PyObject*, PyObject* args)
{
    PyObject* manager = nullptr;
    PyObject* device = nullptr;
    if (!PyArg_ParseTuple(args, "OO:local_cluster_output_device_manager_associate_active_machine_with_printer_device", &manager, &device))
    {
        return nullptr;
    }

    PyObject* app_class = import_attr("cura.CuraApplication", "CuraApplication");
    PyObject* application = app_class != nullptr ? PyObject_CallMethod(app_class, "getInstance", nullptr) : nullptr;
    Py_XDECREF(app_class);
    if (application == nullptr)
    {
        return nullptr;
    }

    PyObject* active_machine = PyObject_CallMethod(application, "getGlobalContainerStack", nullptr);
    const int has_active_machine = active_machine != nullptr ? PyObject_IsTrue(active_machine) : -1;
    if (active_machine == nullptr || has_active_machine < 0)
    {
        Py_XDECREF(active_machine);
        Py_DECREF(application);
        return nullptr;
    }
    if (has_active_machine == 0)
    {
        Py_DECREF(active_machine);
        Py_DECREF(application);
        Py_RETURN_NONE;
    }

    PyObject* connect_device_result = PyObject_CallMethod(manager, "_connectToOutputDevice", "OO", device, active_machine);
    Py_DECREF(active_machine);
    if (connect_device_result == nullptr)
    {
        Py_DECREF(application);
        return nullptr;
    }
    Py_DECREF(connect_device_result);

    PyObject* reconnect_result = PyObject_CallMethod(manager, "_connectToActiveMachine", nullptr);
    if (reconnect_result == nullptr)
    {
        Py_DECREF(application);
        return nullptr;
    }
    Py_DECREF(reconnect_result);

    PyObject* container_registry = PyObject_CallMethod(application, "getContainerRegistry", nullptr);
    PyObject* printer_type = PyObject_GetAttrString(device, "printerType");
    PyObject* definitions = nullptr;
    if (container_registry != nullptr && printer_type != nullptr)
    {
        PyObject* empty_args = PyTuple_New(0);
        PyObject* kwargs = PyDict_New();
        PyObject* find_containers = PyObject_GetAttrString(container_registry, "findContainers");
        if (empty_args == nullptr || kwargs == nullptr || PyDict_SetItemString(kwargs, "id", printer_type) != 0)
        {
            Py_XDECREF(empty_args);
            Py_XDECREF(kwargs);
            Py_XDECREF(find_containers);
            Py_XDECREF(container_registry);
            Py_XDECREF(printer_type);
            Py_DECREF(application);
            return nullptr;
        }
        definitions = find_containers != nullptr ? PyObject_Call(find_containers, empty_args, kwargs) : nullptr;
        Py_XDECREF(find_containers);
        Py_DECREF(empty_args);
        Py_DECREF(kwargs);
    }
    Py_XDECREF(container_registry);
    Py_XDECREF(printer_type);
    if (definitions == nullptr)
    {
        Py_DECREF(application);
        return nullptr;
    }

    const int has_definitions = PyObject_IsTrue(definitions);
    if (has_definitions < 0)
    {
        Py_DECREF(definitions);
        Py_DECREF(application);
        return nullptr;
    }
    if (has_definitions == 0)
    {
        Py_DECREF(definitions);
        Py_DECREF(application);
        Py_RETURN_NONE;
    }

    PyObject* first_definition = PySequence_GetItem(definitions, 0);
    Py_DECREF(definitions);
    PyObject* definition_name = first_definition != nullptr ? PyObject_CallMethod(first_definition, "getName", nullptr) : nullptr;
    Py_XDECREF(first_definition);
    PyObject* machine_manager = PyObject_CallMethod(application, "getMachineManager", nullptr);
    PyObject* switch_result = (machine_manager != nullptr && definition_name != nullptr)
        ? PyObject_CallMethod(machine_manager, "switchPrinterType", "O", definition_name)
        : nullptr;
    Py_XDECREF(machine_manager);
    Py_XDECREF(definition_name);
    Py_DECREF(application);
    if (switch_result == nullptr)
    {
        return nullptr;
    }
    Py_DECREF(switch_result);
    Py_RETURN_NONE;
}

PyObject* cloud_output_device_manager_get_application_instance()
{
    PyObject* app_class = import_attr("cura.CuraApplication", "CuraApplication");
    PyObject* application = app_class != nullptr ? PyObject_CallMethod(app_class, "getInstance", nullptr) : nullptr;
    Py_XDECREF(app_class);
    return application;
}

PyObject* cloud_output_device_manager_find_machine_stacks(PyObject* registry)
{
    if (registry == nullptr)
    {
        return nullptr;
    }

    PyObject* empty_args = PyTuple_New(0);
    PyObject* kwargs = PyDict_New();
    PyObject* machine_type = PyUnicode_FromString("machine");
    PyObject* find_stacks = PyObject_GetAttrString(registry, "findContainerStacks");
    PyObject* result = nullptr;
    if (empty_args != nullptr && kwargs != nullptr && machine_type != nullptr && find_stacks != nullptr &&
        PyDict_SetItemString(kwargs, "type", machine_type) == 0)
    {
        result = PyObject_Call(find_stacks, empty_args, kwargs);
    }
    Py_XDECREF(find_stacks);
    Py_XDECREF(machine_type);
    Py_XDECREF(empty_args);
    Py_XDECREF(kwargs);
    return result;
}

int cloud_output_device_manager_parse_bool(PyObject* value)
{
    PyObject* parse_bool = import_attr("UM.Util", "parseBool");
    PyObject* result = parse_bool != nullptr ? PyObject_CallFunctionObjArgs(parse_bool, value, nullptr) : nullptr;
    Py_XDECREF(parse_bool);
    if (result == nullptr)
    {
        return -1;
    }
    const int truth = PyObject_IsTrue(result);
    Py_DECREF(result);
    return truth;
}

int cloud_output_device_manager_set_sync_state(PyObject* manager, const char* state_name)
{
    PyObject* account = PyObject_GetAttrString(manager, "_account");
    PyObject* sync_service_name = PyObject_GetAttrString(manager, "SYNC_SERVICE_NAME");
    PyObject* sync_state_class = import_attr("cura.API.Account", "SyncState");
    PyObject* state = sync_state_class != nullptr ? PyObject_GetAttrString(sync_state_class, state_name) : nullptr;
    PyObject* result = (account != nullptr && sync_service_name != nullptr && state != nullptr)
        ? PyObject_CallMethod(account, "setSyncState", "OO", sync_service_name, state)
        : nullptr;
    Py_XDECREF(account);
    Py_XDECREF(sync_service_name);
    Py_XDECREF(sync_state_class);
    Py_XDECREF(state);
    if (result == nullptr)
    {
        return -1;
    }
    Py_DECREF(result);
    return 0;
}

PyObject* cloud_output_device_manager_build_um_cloud_printers(PyObject* manager)
{
    PyObject* application = cloud_output_device_manager_get_application_instance();
    PyObject* container_registry = application != nullptr ? PyObject_CallMethod(application, "getContainerRegistry", nullptr) : nullptr;
    PyObject* machine_stacks = cloud_output_device_manager_find_machine_stacks(container_registry);
    Py_XDECREF(container_registry);
    Py_XDECREF(application);
    if (machine_stacks == nullptr)
    {
        return nullptr;
    }

    PyObject* sequence = PySequence_Fast(machine_stacks, "machine stacks must be a sequence");
    Py_DECREF(machine_stacks);
    if (sequence == nullptr)
    {
        return nullptr;
    }

    PyObject* result = PyDict_New();
    if (result == nullptr)
    {
        Py_DECREF(sequence);
        return nullptr;
    }

    const Py_ssize_t count = PySequence_Fast_GET_SIZE(sequence);
    for (Py_ssize_t index = 0; index < count; ++index)
    {
        PyObject* machine = PySequence_Fast_GET_ITEM(sequence, index);
        PyObject* cluster_id = PyObject_CallMethod(machine, "getMetaDataEntry", "sO", "um_cloud_cluster_id", Py_None);
        const int has_cluster_id = cluster_id != nullptr ? (cluster_id != Py_None && PyObject_IsTrue(cluster_id)) : -1;
        if (cluster_id == nullptr || has_cluster_id < 0)
        {
            Py_XDECREF(cluster_id);
            Py_DECREF(result);
            Py_DECREF(sequence);
            return nullptr;
        }
        if (has_cluster_id != 0 && PyDict_SetItem(result, cluster_id, machine) != 0)
        {
            Py_DECREF(cluster_id);
            Py_DECREF(result);
            Py_DECREF(sequence);
            return nullptr;
        }
        Py_DECREF(cluster_id);
    }

    Py_DECREF(sequence);
    return result;
}

int cloud_output_device_manager_update_online_printers_impl(PyObject* printer_responses)
{
    PyObject* application = cloud_output_device_manager_get_application_instance();
    PyObject* registry = application != nullptr ? PyObject_CallMethod(application, "getContainerRegistry", nullptr) : nullptr;
    Py_XDECREF(application);
    PyObject* machine_stacks = cloud_output_device_manager_find_machine_stacks(registry);
    Py_XDECREF(registry);
    if (machine_stacks == nullptr)
    {
        return -1;
    }

    PyObject* sequence = PySequence_Fast(machine_stacks, "machine stacks must be a sequence");
    Py_DECREF(machine_stacks);
    if (sequence == nullptr)
    {
        return -1;
    }

    const Py_ssize_t count = PySequence_Fast_GET_SIZE(sequence);
    for (Py_ssize_t index = 0; index < count; ++index)
    {
        PyObject* container_stack = PySequence_Fast_GET_ITEM(sequence, index);
        PyObject* cluster_id = PyObject_CallMethod(container_stack, "getMetaDataEntry", "ss", "um_cloud_cluster_id", "");
        if (cluster_id == nullptr)
        {
            Py_DECREF(sequence);
            return -1;
        }
        PyObject* response = PyDict_GetItemWithError(printer_responses, cluster_id);
        if (response == nullptr && PyErr_Occurred())
        {
            Py_DECREF(cluster_id);
            Py_DECREF(sequence);
            return -1;
        }
        if (response != nullptr)
        {
            PyObject* is_online = PyObject_GetAttrString(response, "is_online");
            PyObject* set_result = is_online != nullptr ? PyObject_CallMethod(container_stack, "setMetaDataEntry", "sO", "is_online", is_online) : nullptr;
            Py_XDECREF(is_online);
            if (set_result == nullptr)
            {
                Py_DECREF(cluster_id);
                Py_DECREF(sequence);
                return -1;
            }
            Py_DECREF(set_result);
        }
        Py_DECREF(cluster_id);
    }

    Py_DECREF(sequence);
    return 0;
}

int cloud_output_device_manager_on_discovered_device_removed_impl(PyObject* manager, PyObject* device_id)
{
    PyObject* remote_clusters = PyObject_GetAttrString(manager, "_remote_clusters");
    if (remote_clusters == nullptr)
    {
        return -1;
    }

    PyObject* device = PyDict_GetItemWithError(remote_clusters, device_id);
    if (device == nullptr && PyErr_Occurred())
    {
        Py_DECREF(remote_clusters);
        return -1;
    }
    if (device == nullptr)
    {
        Py_DECREF(remote_clusters);
        return 0;
    }

    Py_INCREF(device);
    if (PyDict_DelItem(remote_clusters, device_id) != 0)
    {
        Py_DECREF(device);
        Py_DECREF(remote_clusters);
        return -1;
    }
    Py_DECREF(remote_clusters);

    PyObject* close_result = PyObject_CallMethod(device, "close", nullptr);
    if (close_result == nullptr)
    {
        Py_DECREF(device);
        return -1;
    }
    Py_DECREF(close_result);

    PyObject* application = cloud_output_device_manager_get_application_instance();
    PyObject* output_device_manager = application != nullptr ? PyObject_CallMethod(application, "getOutputDeviceManager", nullptr) : nullptr;
    Py_XDECREF(application);
    PyObject* output_device_ids = output_device_manager != nullptr ? PyObject_CallMethod(output_device_manager, "getOutputDeviceIds", nullptr) : nullptr;
    PyObject* device_key = PyObject_GetAttrString(device, "key");
    const int contains = (output_device_ids != nullptr && device_key != nullptr) ? PySequence_Contains(output_device_ids, device_key) : -1;
    if (output_device_manager == nullptr || output_device_ids == nullptr || device_key == nullptr || contains < 0)
    {
        Py_XDECREF(output_device_manager);
        Py_XDECREF(output_device_ids);
        Py_XDECREF(device_key);
        Py_DECREF(device);
        return -1;
    }
    if (contains != 0)
    {
        PyObject* remove_result = PyObject_CallMethod(output_device_manager, "removeOutputDevice", "O", device_key);
        if (remove_result == nullptr)
        {
            Py_DECREF(output_device_manager);
            Py_DECREF(output_device_ids);
            Py_DECREF(device_key);
            Py_DECREF(device);
            return -1;
        }
        Py_DECREF(remove_result);
    }
    Py_DECREF(output_device_manager);
    Py_DECREF(output_device_ids);
    Py_DECREF(device_key);
    Py_DECREF(device);
    return 0;
}

int cloud_output_device_manager_devices_removed_from_account_impl(PyObject* manager, PyObject* removed_device_ids)
{
    PyObject* account = PyObject_GetAttrString(manager, "_account");
    PyObject* is_logged_in = account != nullptr ? PyObject_GetAttrString(account, "isLoggedIn") : nullptr;
    const int logged_in = is_logged_in != nullptr ? PyObject_IsTrue(is_logged_in) : -1;
    Py_XDECREF(is_logged_in);
    Py_XDECREF(account);
    if (logged_in < 0)
    {
        return -1;
    }
    if (logged_in == 0)
    {
        return 0;
    }

    PyObject* um_cloud_printers = PyObject_GetAttrString(manager, "_um_cloud_printers");
    PyObject* remote_clusters = PyObject_GetAttrString(manager, "_remote_clusters");
    if (um_cloud_printers == nullptr || remote_clusters == nullptr)
    {
        Py_XDECREF(um_cloud_printers);
        Py_XDECREF(remote_clusters);
        return -1;
    }

    PyObject* ignored_device_ids = PySet_New(nullptr);
    PyObject* removed_ids_sequence = PySequence_Fast(removed_device_ids, "removed device ids must be a sequence");
    if (ignored_device_ids == nullptr || removed_ids_sequence == nullptr)
    {
        Py_XDECREF(ignored_device_ids);
        Py_XDECREF(removed_ids_sequence);
        Py_DECREF(um_cloud_printers);
        Py_DECREF(remote_clusters);
        return -1;
    }

    const Py_ssize_t removed_count = PySequence_Fast_GET_SIZE(removed_ids_sequence);
    for (Py_ssize_t index = 0; index < removed_count; ++index)
    {
        PyObject* device_id = PySequence_Fast_GET_ITEM(removed_ids_sequence, index);
        PyObject* global_stack = PyDict_GetItemWithError(um_cloud_printers, device_id);
        if (global_stack == nullptr && PyErr_Occurred())
        {
            Py_DECREF(ignored_device_ids);
            Py_DECREF(removed_ids_sequence);
            Py_DECREF(um_cloud_printers);
            Py_DECREF(remote_clusters);
            return -1;
        }
        if (global_stack == nullptr)
        {
            continue;
        }
        PyObject* linked_to_account = PyObject_CallMethod(global_stack, "getMetaDataEntry", "ss", "um_linked_to_account", "true");
        const int is_linked = linked_to_account != nullptr ? cloud_output_device_manager_parse_bool(linked_to_account) : -1;
        Py_XDECREF(linked_to_account);
        if (is_linked < 0)
        {
            Py_DECREF(ignored_device_ids);
            Py_DECREF(removed_ids_sequence);
            Py_DECREF(um_cloud_printers);
            Py_DECREF(remote_clusters);
            return -1;
        }
        if (is_linked == 0 && PySet_Add(ignored_device_ids, device_id) != 0)
        {
            Py_DECREF(ignored_device_ids);
            Py_DECREF(removed_ids_sequence);
            Py_DECREF(um_cloud_printers);
            Py_DECREF(remote_clusters);
            return -1;
        }
    }

    PyObject* reported_device_ids = PyNumber_Subtract(removed_device_ids, ignored_device_ids);
    Py_DECREF(ignored_device_ids);
    if (reported_device_ids == nullptr || PyObject_SetAttrString(manager, "reported_device_ids", reported_device_ids) != 0)
    {
        Py_XDECREF(reported_device_ids);
        Py_DECREF(removed_ids_sequence);
        Py_DECREF(um_cloud_printers);
        Py_DECREF(remote_clusters);
        return -1;
    }

    const int has_reported = PyObject_IsTrue(reported_device_ids);
    if (has_reported < 0)
    {
        Py_DECREF(reported_device_ids);
        Py_DECREF(removed_ids_sequence);
        Py_DECREF(um_cloud_printers);
        Py_DECREF(remote_clusters);
        return -1;
    }
    if (has_reported == 0)
    {
        Py_DECREF(reported_device_ids);
        Py_DECREF(removed_ids_sequence);
        Py_DECREF(um_cloud_printers);
        Py_DECREF(remote_clusters);
        return 0;
    }

    PyObject* application = cloud_output_device_manager_get_application_instance();
    PyObject* output_device_manager = application != nullptr ? PyObject_CallMethod(application, "getOutputDeviceManager", nullptr) : nullptr;
    PyObject* output_device_ids = output_device_manager != nullptr ? PyObject_CallMethod(output_device_manager, "getOutputDeviceIds", nullptr) : nullptr;
    if (application == nullptr || output_device_manager == nullptr || output_device_ids == nullptr)
    {
        Py_XDECREF(application);
        Py_XDECREF(output_device_manager);
        Py_XDECREF(output_device_ids);
        Py_DECREF(reported_device_ids);
        Py_DECREF(removed_ids_sequence);
        Py_DECREF(um_cloud_printers);
        Py_DECREF(remote_clusters);
        return -1;
    }

    for (Py_ssize_t index = 0; index < removed_count; ++index)
    {
        PyObject* device_id = PySequence_Fast_GET_ITEM(removed_ids_sequence, index);
        PyObject* global_stack = PyDict_GetItemWithError(um_cloud_printers, device_id);
        if (global_stack == nullptr && PyErr_Occurred())
        {
            Py_DECREF(application);
            Py_DECREF(output_device_manager);
            Py_DECREF(output_device_ids);
            Py_DECREF(reported_device_ids);
            Py_DECREF(removed_ids_sequence);
            Py_DECREF(um_cloud_printers);
            Py_DECREF(remote_clusters);
            return -1;
        }
        if (global_stack == nullptr)
        {
            continue;
        }
        const int has_output_device = PySequence_Contains(output_device_ids, device_id);
        if (has_output_device < 0)
        {
            Py_DECREF(application);
            Py_DECREF(output_device_manager);
            Py_DECREF(output_device_ids);
            Py_DECREF(reported_device_ids);
            Py_DECREF(removed_ids_sequence);
            Py_DECREF(um_cloud_printers);
            Py_DECREF(remote_clusters);
            return -1;
        }
        if (has_output_device != 0)
        {
            PyObject* remove_result = PyObject_CallMethod(output_device_manager, "removeOutputDevice", "O", device_id);
            if (remove_result == nullptr)
            {
                Py_DECREF(application);
                Py_DECREF(output_device_manager);
                Py_DECREF(output_device_ids);
                Py_DECREF(reported_device_ids);
                Py_DECREF(removed_ids_sequence);
                Py_DECREF(um_cloud_printers);
                Py_DECREF(remote_clusters);
                return -1;
            }
            Py_DECREF(remove_result);
        }

        if (PyDict_Contains(remote_clusters, device_id) < 0)
        {
            Py_DECREF(application);
            Py_DECREF(output_device_manager);
            Py_DECREF(output_device_ids);
            Py_DECREF(reported_device_ids);
            Py_DECREF(removed_ids_sequence);
            Py_DECREF(um_cloud_printers);
            Py_DECREF(remote_clusters);
            return -1;
        }
        if (PyDict_Contains(remote_clusters, device_id) != 0 && PyDict_DelItem(remote_clusters, device_id) != 0)
        {
            Py_DECREF(application);
            Py_DECREF(output_device_manager);
            Py_DECREF(output_device_ids);
            Py_DECREF(reported_device_ids);
            Py_DECREF(removed_ids_sequence);
            Py_DECREF(um_cloud_printers);
            Py_DECREF(remote_clusters);
            return -1;
        }

        PyObject* set_result = PyObject_CallMethod(global_stack, "setMetaDataEntry", "sO", "um_linked_to_account", Py_False);
        if (set_result == nullptr)
        {
            Py_DECREF(application);
            Py_DECREF(output_device_manager);
            Py_DECREF(output_device_ids);
            Py_DECREF(reported_device_ids);
            Py_DECREF(removed_ids_sequence);
            Py_DECREF(um_cloud_printers);
            Py_DECREF(remote_clusters);
            return -1;
        }
        Py_DECREF(set_result);
    }

    Py_DECREF(application);
    Py_DECREF(output_device_manager);
    Py_DECREF(output_device_ids);
    Py_DECREF(removed_ids_sequence);
    Py_DECREF(remote_clusters);

    PyObject* reported_sequence = PySequence_Fast(reported_device_ids, "reported device ids must be a sequence");
    if (reported_sequence == nullptr)
    {
        Py_DECREF(reported_device_ids);
        Py_DECREF(um_cloud_printers);
        return -1;
    }

    PyObject* device_names = PyUnicode_FromString("");
    if (device_names == nullptr)
    {
        Py_DECREF(reported_sequence);
        Py_DECREF(reported_device_ids);
        Py_DECREF(um_cloud_printers);
        return -1;
    }

    const Py_ssize_t reported_count = PySequence_Fast_GET_SIZE(reported_sequence);
    for (Py_ssize_t index = 0; index < reported_count; ++index)
    {
        PyObject* device_id = PySequence_Fast_GET_ITEM(reported_sequence, index);
        PyObject* global_stack = PyDict_GetItemWithError(um_cloud_printers, device_id);
        if (global_stack == nullptr && PyErr_Occurred())
        {
            Py_DECREF(device_names);
            Py_DECREF(reported_sequence);
            Py_DECREF(reported_device_ids);
            Py_DECREF(um_cloud_printers);
            return -1;
        }
        if (global_stack == nullptr)
        {
            continue;
        }
        PyObject* printer_name = PyObject_GetAttrString(global_stack, "name");
        PyObject* definition = PyObject_GetAttrString(global_stack, "definition");
        PyObject* definition_name = definition != nullptr ? PyObject_GetAttrString(definition, "name") : nullptr;
        PyObject* list_item = (printer_name != nullptr && definition_name != nullptr)
            ? PyUnicode_FromFormat("<li>%U (%U)</li>", printer_name, definition_name)
            : nullptr;
        Py_XDECREF(printer_name);
        Py_XDECREF(definition);
        Py_XDECREF(definition_name);
        if (list_item == nullptr)
        {
            Py_DECREF(device_names);
            Py_DECREF(reported_sequence);
            Py_DECREF(reported_device_ids);
            Py_DECREF(um_cloud_printers);
            return -1;
        }
        PyObject* joined = PyUnicode_Concat(device_names, list_item);
        Py_DECREF(list_item);
        if (joined == nullptr)
        {
            Py_DECREF(device_names);
            Py_DECREF(reported_sequence);
            Py_DECREF(reported_device_ids);
            Py_DECREF(um_cloud_printers);
            return -1;
        }
        Py_DECREF(device_names);
        device_names = joined;
    }

    Py_DECREF(reported_sequence);
    Py_DECREF(um_cloud_printers);

    PyObject* removed_message_class = import_attr("plugins.UM3NetworkPrinting.src.Cloud.CloudOutputDeviceManager", "RemovedPrintersMessage");
    PyObject* removed_message = (removed_message_class != nullptr && device_names != nullptr)
        ? PyObject_CallFunctionObjArgs(removed_message_class, reported_device_ids, device_names, nullptr)
        : nullptr;
    Py_XDECREF(removed_message_class);
    Py_DECREF(device_names);
    if (removed_message == nullptr || PyObject_SetAttrString(manager, "_removed_printers_message", removed_message) != 0)
    {
        Py_XDECREF(removed_message);
        Py_DECREF(reported_device_ids);
        return -1;
    }

    PyObject* action_triggered = PyObject_GetAttrString(removed_message, "actionTriggered");
    PyObject* callback = PyObject_GetAttrString(manager, "_onRemovedPrintersMessageActionTriggered");
    PyObject* connect_result = (action_triggered != nullptr && callback != nullptr)
        ? PyObject_CallMethod(action_triggered, "connect", "O", callback)
        : nullptr;
    Py_XDECREF(action_triggered);
    Py_XDECREF(callback);
    if (connect_result == nullptr)
    {
        Py_DECREF(removed_message);
        Py_DECREF(reported_device_ids);
        return -1;
    }
    Py_DECREF(connect_result);

    PyObject* show_result = PyObject_CallMethod(removed_message, "show", nullptr);
    Py_DECREF(removed_message);
    Py_DECREF(reported_device_ids);
    if (show_result == nullptr)
    {
        return -1;
    }
    Py_DECREF(show_result);
    return 0;
}

PyObject* cloud_output_device_manager_start(PyObject*, PyObject* args)
{
    PyObject* manager = nullptr;
    if (!PyArg_ParseTuple(args, "O:cloud_output_device_manager_start", &manager))
    {
        return nullptr;
    }

    PyObject* running = PyObject_GetAttrString(manager, "_running");
    const int is_running = running != nullptr ? PyObject_IsTrue(running) : -1;
    Py_XDECREF(running);
    if (is_running < 0)
    {
        return nullptr;
    }
    if (is_running != 0)
    {
        Py_RETURN_NONE;
    }

    PyObject* account = PyObject_GetAttrString(manager, "_account");
    PyObject* is_logged_in = account != nullptr ? PyObject_GetAttrString(account, "isLoggedIn") : nullptr;
    const int logged_in = is_logged_in != nullptr ? PyObject_IsTrue(is_logged_in) : -1;
    Py_XDECREF(is_logged_in);
    if (account == nullptr || logged_in < 0)
    {
        Py_XDECREF(account);
        return nullptr;
    }
    if (logged_in == 0)
    {
        Py_DECREF(account);
        Py_RETURN_NONE;
    }

    if (PyObject_SetAttrString(manager, "_running", Py_True) != 0)
    {
        Py_DECREF(account);
        return nullptr;
    }

    PyObject* get_clusters_result = PyObject_CallMethod(manager, "_getRemoteClusters", nullptr);
    if (get_clusters_result == nullptr)
    {
        Py_DECREF(account);
        return nullptr;
    }
    Py_DECREF(get_clusters_result);

    PyObject* sync_requested = PyObject_GetAttrString(account, "syncRequested");
    PyObject* get_remote_clusters = PyObject_GetAttrString(manager, "_getRemoteClusters");
    PyObject* connect_result = (sync_requested != nullptr && get_remote_clusters != nullptr)
        ? PyObject_CallMethod(sync_requested, "connect", "O", get_remote_clusters)
        : nullptr;
    Py_XDECREF(sync_requested);
    Py_XDECREF(get_remote_clusters);
    Py_DECREF(account);
    if (connect_result == nullptr)
    {
        return nullptr;
    }
    Py_DECREF(connect_result);
    Py_RETURN_NONE;
}

PyObject* cloud_output_device_manager_stop(PyObject*, PyObject* args)
{
    PyObject* manager = nullptr;
    if (!PyArg_ParseTuple(args, "O:cloud_output_device_manager_stop", &manager))
    {
        return nullptr;
    }

    PyObject* running = PyObject_GetAttrString(manager, "_running");
    const int is_running = running != nullptr ? PyObject_IsTrue(running) : -1;
    Py_XDECREF(running);
    if (is_running < 0)
    {
        return nullptr;
    }
    if (is_running == 0)
    {
        Py_RETURN_NONE;
    }

    if (PyObject_SetAttrString(manager, "_running", Py_False) != 0)
    {
        return nullptr;
    }
    PyObject* empty_clusters = PyList_New(0);
    PyObject* finish_result = empty_clusters != nullptr ? PyObject_CallMethod(manager, "_onGetRemoteClustersFinished", "O", empty_clusters) : nullptr;
    Py_XDECREF(empty_clusters);
    if (finish_result == nullptr)
    {
        return nullptr;
    }
    Py_DECREF(finish_result);
    Py_RETURN_NONE;
}

PyObject* cloud_output_device_manager_refresh_connections(PyObject*, PyObject* args)
{
    PyObject* manager = nullptr;
    if (!PyArg_ParseTuple(args, "O:cloud_output_device_manager_refresh_connections", &manager))
    {
        return nullptr;
    }

    PyObject* refresh_result = PyObject_CallMethod(manager, "_connectToActiveMachine", nullptr);
    if (refresh_result == nullptr)
    {
        return nullptr;
    }
    Py_DECREF(refresh_result);
    Py_RETURN_NONE;
}

PyObject* cloud_output_device_manager_on_login_state_changed(PyObject*, PyObject* args)
{
    PyObject* manager = nullptr;
    PyObject* is_logged_in = nullptr;
    if (!PyArg_ParseTuple(args, "OO:cloud_output_device_manager_on_login_state_changed", &manager, &is_logged_in))
    {
        return nullptr;
    }

    const int logged_in = PyObject_IsTrue(is_logged_in);
    if (logged_in < 0)
    {
        return nullptr;
    }

    PyObject* result = PyObject_CallMethod(manager, logged_in != 0 ? "start" : "stop", nullptr);
    if (result == nullptr)
    {
        return nullptr;
    }
    Py_DECREF(result);
    Py_RETURN_NONE;
}

PyObject* cloud_output_device_manager_get_remote_clusters(PyObject*, PyObject* args)
{
    PyObject* manager = nullptr;
    if (!PyArg_ParseTuple(args, "O:cloud_output_device_manager_get_remote_clusters", &manager))
    {
        return nullptr;
    }

    PyObject* syncing = PyObject_GetAttrString(manager, "_syncing");
    const int is_syncing = syncing != nullptr ? PyObject_IsTrue(syncing) : -1;
    Py_XDECREF(syncing);
    if (is_syncing < 0)
    {
        return nullptr;
    }
    if (is_syncing != 0)
    {
        Py_RETURN_NONE;
    }

    if (PyObject_SetAttrString(manager, "_syncing", Py_True) != 0)
    {
        return nullptr;
    }

    PyObject* account = PyObject_GetAttrString(manager, "_account");
    PyObject* api = PyObject_GetAttrString(manager, "_api");
    PyObject* sync_service_name = PyObject_GetAttrString(manager, "SYNC_SERVICE_NAME");
    PyObject* sync_state_class = import_attr("cura.API.Account", "SyncState");
    PyObject* syncing_state = sync_state_class != nullptr ? PyObject_GetAttrString(sync_state_class, "SYNCING") : nullptr;
    PyObject* set_sync_state_result = (account != nullptr && sync_service_name != nullptr && syncing_state != nullptr)
        ? PyObject_CallMethod(account, "setSyncState", "OO", sync_service_name, syncing_state)
        : nullptr;
    Py_XDECREF(sync_state_class);
    Py_XDECREF(syncing_state);
    Py_XDECREF(sync_service_name);
    if (account == nullptr || api == nullptr || set_sync_state_result == nullptr)
    {
        Py_XDECREF(account);
        Py_XDECREF(api);
        Py_XDECREF(set_sync_state_result);
        return nullptr;
    }
    Py_DECREF(set_sync_state_result);

    PyObject* on_finished = PyObject_GetAttrString(manager, "_onGetRemoteClustersFinished");
    PyObject* on_failed = PyObject_GetAttrString(manager, "_onGetRemoteClusterFailed");
    PyObject* get_clusters_result = (on_finished != nullptr && on_failed != nullptr)
        ? PyObject_CallMethod(api, "getClusters", "OO", on_finished, on_failed)
        : nullptr;
    Py_XDECREF(account);
    Py_XDECREF(api);
    Py_XDECREF(on_finished);
    Py_XDECREF(on_failed);
    if (get_clusters_result == nullptr)
    {
        return nullptr;
    }
    Py_DECREF(get_clusters_result);
    Py_RETURN_NONE;
}

PyObject* cloud_output_device_manager_update_online_printers(PyObject*, PyObject* args)
{
    PyObject* printer_responses = nullptr;
    if (!PyArg_ParseTuple(args, "O:cloud_output_device_manager_update_online_printers", &printer_responses))
    {
        return nullptr;
    }

    if (cloud_output_device_manager_update_online_printers_impl(printer_responses) != 0)
    {
        return nullptr;
    }
    Py_RETURN_NONE;
}

PyObject* cloud_output_device_manager_on_discovered_device_removed(PyObject*, PyObject* args)
{
    PyObject* manager = nullptr;
    PyObject* device_id = nullptr;
    if (!PyArg_ParseTuple(args, "OO:cloud_output_device_manager_on_discovered_device_removed", &manager, &device_id))
    {
        return nullptr;
    }

    if (cloud_output_device_manager_on_discovered_device_removed_impl(manager, device_id) != 0)
    {
        return nullptr;
    }
    Py_RETURN_NONE;
}

PyObject* cloud_output_device_manager_devices_removed_from_account(PyObject*, PyObject* args)
{
    PyObject* manager = nullptr;
    PyObject* removed_device_ids = nullptr;
    if (!PyArg_ParseTuple(args, "OO:cloud_output_device_manager_devices_removed_from_account", &manager, &removed_device_ids))
    {
        return nullptr;
    }

    if (cloud_output_device_manager_devices_removed_from_account_impl(manager, removed_device_ids) != 0)
    {
        return nullptr;
    }
    Py_RETURN_NONE;
}

PyObject* cloud_output_device_manager_on_get_remote_cluster_failed(PyObject*, PyObject* args)
{
    PyObject* manager = nullptr;
    PyObject* reply = nullptr;
    PyObject* error = nullptr;
    if (!PyArg_ParseTuple(args, "OOO:cloud_output_device_manager_on_get_remote_cluster_failed", &manager, &reply, &error))
    {
        return nullptr;
    }
    (void) reply;
    (void) error;

    if (PyObject_SetAttrString(manager, "_syncing", Py_False) != 0)
    {
        return nullptr;
    }
    if (cloud_output_device_manager_set_sync_state(manager, "ERROR") != 0)
    {
        return nullptr;
    }
    Py_RETURN_NONE;
}

PyObject* cloud_output_device_manager_on_get_remote_clusters_finished(PyObject*, PyObject* args)
{
    PyObject* manager = nullptr;
    PyObject* clusters = nullptr;
    if (!PyArg_ParseTuple(args, "OO:cloud_output_device_manager_on_get_remote_clusters_finished", &manager, &clusters))
    {
        return nullptr;
    }

    PyObject* remote_clusters = PyObject_GetAttrString(manager, "_remote_clusters");
    PyObject* um_cloud_printers = cloud_output_device_manager_build_um_cloud_printers(manager);
    if (remote_clusters == nullptr || um_cloud_printers == nullptr || PyObject_SetAttrString(manager, "_um_cloud_printers", um_cloud_printers) != 0)
    {
        Py_XDECREF(remote_clusters);
        Py_XDECREF(um_cloud_printers);
        return nullptr;
    }

    PyObject* cluster_sequence = PySequence_Fast(clusters, "clusters must be a sequence");
    PyObject* new_clusters = PyList_New(0);
    PyObject* all_clusters = PyDict_New();
    PyObject* online_clusters = PyDict_New();
    if (cluster_sequence == nullptr || new_clusters == nullptr || all_clusters == nullptr || online_clusters == nullptr)
    {
        Py_XDECREF(cluster_sequence);
        Py_XDECREF(new_clusters);
        Py_XDECREF(all_clusters);
        Py_XDECREF(online_clusters);
        Py_DECREF(remote_clusters);
        Py_DECREF(um_cloud_printers);
        return nullptr;
    }

    const Py_ssize_t cluster_count = PySequence_Fast_GET_SIZE(cluster_sequence);
    for (Py_ssize_t index = 0; index < cluster_count; ++index)
    {
        PyObject* cluster = PySequence_Fast_GET_ITEM(cluster_sequence, index);
        PyObject* device_id = PyObject_GetAttrString(cluster, "cluster_id");
        PyObject* host_guid = PyObject_GetAttrString(cluster, "host_guid");
        PyObject* is_online = PyObject_GetAttrString(cluster, "is_online");
        if (device_id == nullptr || host_guid == nullptr || is_online == nullptr)
        {
            Py_XDECREF(device_id);
            Py_XDECREF(host_guid);
            Py_XDECREF(is_online);
            Py_DECREF(cluster_sequence);
            Py_DECREF(new_clusters);
            Py_DECREF(all_clusters);
            Py_DECREF(online_clusters);
            Py_DECREF(remote_clusters);
            Py_DECREF(um_cloud_printers);
            return nullptr;
        }
        if (PyDict_SetItem(all_clusters, device_id, cluster) != 0)
        {
            Py_DECREF(device_id);
            Py_DECREF(host_guid);
            Py_DECREF(is_online);
            Py_DECREF(cluster_sequence);
            Py_DECREF(new_clusters);
            Py_DECREF(all_clusters);
            Py_DECREF(online_clusters);
            Py_DECREF(remote_clusters);
            Py_DECREF(um_cloud_printers);
            return nullptr;
        }
        const int online = PyObject_IsTrue(is_online);
        Py_DECREF(is_online);
        if (online < 0)
        {
            Py_DECREF(device_id);
            Py_DECREF(host_guid);
            Py_DECREF(cluster_sequence);
            Py_DECREF(new_clusters);
            Py_DECREF(all_clusters);
            Py_DECREF(online_clusters);
            Py_DECREF(remote_clusters);
            Py_DECREF(um_cloud_printers);
            return nullptr;
        }
        if (online != 0 && PyDict_SetItem(online_clusters, device_id, cluster) != 0)
        {
            Py_DECREF(device_id);
            Py_DECREF(host_guid);
            Py_DECREF(cluster_sequence);
            Py_DECREF(new_clusters);
            Py_DECREF(all_clusters);
            Py_DECREF(online_clusters);
            Py_DECREF(remote_clusters);
            Py_DECREF(um_cloud_printers);
            return nullptr;
        }

        const int known_remote_cluster = PyDict_Contains(remote_clusters, device_id);
        if (known_remote_cluster < 0)
        {
            Py_DECREF(device_id);
            Py_DECREF(host_guid);
            Py_DECREF(cluster_sequence);
            Py_DECREF(new_clusters);
            Py_DECREF(all_clusters);
            Py_DECREF(online_clusters);
            Py_DECREF(remote_clusters);
            Py_DECREF(um_cloud_printers);
            return nullptr;
        }
        if (known_remote_cluster == 0 && PyList_Append(new_clusters, cluster) != 0)
        {
            Py_DECREF(device_id);
            Py_DECREF(host_guid);
            Py_DECREF(cluster_sequence);
            Py_DECREF(new_clusters);
            Py_DECREF(all_clusters);
            Py_DECREF(online_clusters);
            Py_DECREF(remote_clusters);
            Py_DECREF(um_cloud_printers);
            return nullptr;
        }

        PyObject* machine = PyDict_GetItemWithError(um_cloud_printers, device_id);
        if (machine == nullptr && PyErr_Occurred())
        {
            Py_DECREF(device_id);
            Py_DECREF(host_guid);
            Py_DECREF(cluster_sequence);
            Py_DECREF(new_clusters);
            Py_DECREF(all_clusters);
            Py_DECREF(online_clusters);
            Py_DECREF(remote_clusters);
            Py_DECREF(um_cloud_printers);
            return nullptr;
        }
        if (machine != nullptr)
        {
            PyObject* stored_host_guid = PyObject_CallMethod(machine, "getMetaDataEntry", "sO", "host_guid", Py_None);
            const int has_host_guid = stored_host_guid != nullptr ? (stored_host_guid != Py_None && PyObject_IsTrue(stored_host_guid)) : -1;
            if (stored_host_guid == nullptr || has_host_guid < 0)
            {
                Py_XDECREF(stored_host_guid);
                Py_DECREF(device_id);
                Py_DECREF(host_guid);
                Py_DECREF(cluster_sequence);
                Py_DECREF(new_clusters);
                Py_DECREF(all_clusters);
                Py_DECREF(online_clusters);
                Py_DECREF(remote_clusters);
                Py_DECREF(um_cloud_printers);
                return nullptr;
            }
            if (has_host_guid == 0)
            {
                PyObject* set_result = PyObject_CallMethod(machine, "setMetaDataEntry", "sO", "host_guid", host_guid);
                if (set_result == nullptr)
                {
                    Py_DECREF(stored_host_guid);
                    Py_DECREF(device_id);
                    Py_DECREF(host_guid);
                    Py_DECREF(cluster_sequence);
                    Py_DECREF(new_clusters);
                    Py_DECREF(all_clusters);
                    Py_DECREF(online_clusters);
                    Py_DECREF(remote_clusters);
                    Py_DECREF(um_cloud_printers);
                    return nullptr;
                }
                Py_DECREF(set_result);
            }
            Py_DECREF(stored_host_guid);

            PyObject* linked = PyObject_CallMethod(machine, "getMetaDataEntry", "ss", "um_linked_to_account", "true");
            const int is_linked = linked != nullptr ? cloud_output_device_manager_parse_bool(linked) : -1;
            Py_XDECREF(linked);
            if (is_linked < 0)
            {
                Py_DECREF(device_id);
                Py_DECREF(host_guid);
                Py_DECREF(cluster_sequence);
                Py_DECREF(new_clusters);
                Py_DECREF(all_clusters);
                Py_DECREF(online_clusters);
                Py_DECREF(remote_clusters);
                Py_DECREF(um_cloud_printers);
                return nullptr;
            }
            if (is_linked == 0)
            {
                PyObject* set_result = PyObject_CallMethod(machine, "setMetaDataEntry", "sO", "um_linked_to_account", Py_True);
                if (set_result == nullptr)
                {
                    Py_DECREF(device_id);
                    Py_DECREF(host_guid);
                    Py_DECREF(cluster_sequence);
                    Py_DECREF(new_clusters);
                    Py_DECREF(all_clusters);
                    Py_DECREF(online_clusters);
                    Py_DECREF(remote_clusters);
                    Py_DECREF(um_cloud_printers);
                    return nullptr;
                }
                Py_DECREF(set_result);
            }

            PyObject* capabilities = PyObject_CallMethod(machine, "getMetaDataEntry", "sO", "capabilities", Py_None);
            const int has_capabilities = capabilities != nullptr ? (capabilities != Py_None && PyObject_IsTrue(capabilities)) : -1;
            if (capabilities == nullptr || has_capabilities < 0)
            {
                Py_XDECREF(capabilities);
                Py_DECREF(device_id);
                Py_DECREF(host_guid);
                Py_DECREF(cluster_sequence);
                Py_DECREF(new_clusters);
                Py_DECREF(all_clusters);
                Py_DECREF(online_clusters);
                Py_DECREF(remote_clusters);
                Py_DECREF(um_cloud_printers);
                return nullptr;
            }
            if (has_capabilities == 0)
            {
                PyObject* capability_list = PyObject_GetAttrString(cluster, "capabilities");
                PyObject* separator = PyUnicode_FromString(",");
                PyObject* joined_capabilities = (capability_list != nullptr && separator != nullptr) ? PyUnicode_Join(separator, capability_list) : nullptr;
                PyObject* set_result = joined_capabilities != nullptr ? PyObject_CallMethod(machine, "setMetaDataEntry", "sO", "capabilities", joined_capabilities) : nullptr;
                Py_XDECREF(capability_list);
                Py_XDECREF(separator);
                Py_XDECREF(joined_capabilities);
                if (set_result == nullptr)
                {
                    Py_DECREF(capabilities);
                    Py_DECREF(device_id);
                    Py_DECREF(host_guid);
                    Py_DECREF(cluster_sequence);
                    Py_DECREF(new_clusters);
                    Py_DECREF(all_clusters);
                    Py_DECREF(online_clusters);
                    Py_DECREF(remote_clusters);
                    Py_DECREF(um_cloud_printers);
                    return nullptr;
                }
                Py_DECREF(set_result);
            }
            Py_DECREF(capabilities);
        }

        Py_DECREF(device_id);
        Py_DECREF(host_guid);
    }

    PyObject* create_result = PyObject_CallMethod(manager, "_createMachineStacksForDiscoveredClusters", "O", new_clusters);
    if (create_result == nullptr)
    {
        Py_DECREF(cluster_sequence);
        Py_DECREF(new_clusters);
        Py_DECREF(all_clusters);
        Py_DECREF(online_clusters);
        Py_DECREF(remote_clusters);
        Py_DECREF(um_cloud_printers);
        return nullptr;
    }
    Py_DECREF(create_result);

    if (cloud_output_device_manager_update_online_printers_impl(all_clusters) != 0)
    {
        Py_DECREF(cluster_sequence);
        Py_DECREF(new_clusters);
        Py_DECREF(all_clusters);
        Py_DECREF(online_clusters);
        Py_DECREF(remote_clusters);
        Py_DECREF(um_cloud_printers);
        return nullptr;
    }

    PyObject* removed_printers_message = PyObject_GetAttrString(manager, "_removed_printers_message");
    const int has_removed_message = removed_printers_message != nullptr ? PyObject_IsTrue(removed_printers_message) : -1;
    if (removed_printers_message == nullptr || has_removed_message < 0)
    {
        Py_XDECREF(removed_printers_message);
        Py_DECREF(cluster_sequence);
        Py_DECREF(new_clusters);
        Py_DECREF(all_clusters);
        Py_DECREF(online_clusters);
        Py_DECREF(remote_clusters);
        Py_DECREF(um_cloud_printers);
        return nullptr;
    }
    if (has_removed_message != 0)
    {
        PyObject* action_triggered = PyObject_GetAttrString(removed_printers_message, "actionTriggered");
        PyObject* callback = PyObject_GetAttrString(manager, "_onRemovedPrintersMessageActionTriggered");
        PyObject* disconnect_result = (action_triggered != nullptr && callback != nullptr)
            ? PyObject_CallMethod(action_triggered, "disconnect", "O", callback)
            : nullptr;
        Py_XDECREF(action_triggered);
        Py_XDECREF(callback);
        if (disconnect_result == nullptr)
        {
            Py_DECREF(removed_printers_message);
            Py_DECREF(cluster_sequence);
            Py_DECREF(new_clusters);
            Py_DECREF(all_clusters);
            Py_DECREF(online_clusters);
            Py_DECREF(remote_clusters);
            Py_DECREF(um_cloud_printers);
            return nullptr;
        }
        Py_DECREF(disconnect_result);
        PyObject* hide_result = PyObject_CallMethod(removed_printers_message, "hide", nullptr);
        if (hide_result == nullptr)
        {
            Py_DECREF(removed_printers_message);
            Py_DECREF(cluster_sequence);
            Py_DECREF(new_clusters);
            Py_DECREF(all_clusters);
            Py_DECREF(online_clusters);
            Py_DECREF(remote_clusters);
            Py_DECREF(um_cloud_printers);
            return nullptr;
        }
        Py_DECREF(hide_result);
    }
    Py_DECREF(removed_printers_message);

    PyObject* offline_device_keys = PySet_New(nullptr);
    PyObject* removed_device_keys = PySet_New(nullptr);
    if (offline_device_keys == nullptr || removed_device_keys == nullptr)
    {
        Py_XDECREF(offline_device_keys);
        Py_XDECREF(removed_device_keys);
        Py_DECREF(cluster_sequence);
        Py_DECREF(new_clusters);
        Py_DECREF(all_clusters);
        Py_DECREF(online_clusters);
        Py_DECREF(remote_clusters);
        Py_DECREF(um_cloud_printers);
        return nullptr;
    }

    PyObject* remote_keys = PyMapping_Keys(remote_clusters);
    PyObject* remote_key_sequence = remote_keys != nullptr ? PySequence_Fast(remote_keys, "remote keys must be a sequence") : nullptr;
    Py_XDECREF(remote_keys);
    if (remote_key_sequence == nullptr)
    {
        Py_DECREF(offline_device_keys);
        Py_DECREF(removed_device_keys);
        Py_DECREF(cluster_sequence);
        Py_DECREF(new_clusters);
        Py_DECREF(all_clusters);
        Py_DECREF(online_clusters);
        Py_DECREF(remote_clusters);
        Py_DECREF(um_cloud_printers);
        return nullptr;
    }
    const Py_ssize_t remote_key_count = PySequence_Fast_GET_SIZE(remote_key_sequence);
    for (Py_ssize_t index = 0; index < remote_key_count; ++index)
    {
        PyObject* device_id = PySequence_Fast_GET_ITEM(remote_key_sequence, index);
        const int is_online = PyDict_Contains(online_clusters, device_id);
        if (is_online < 0)
        {
            Py_DECREF(remote_key_sequence);
            Py_DECREF(offline_device_keys);
            Py_DECREF(removed_device_keys);
            Py_DECREF(cluster_sequence);
            Py_DECREF(new_clusters);
            Py_DECREF(all_clusters);
            Py_DECREF(online_clusters);
            Py_DECREF(remote_clusters);
            Py_DECREF(um_cloud_printers);
            return nullptr;
        }
        if (is_online == 0 && PySet_Add(offline_device_keys, device_id) != 0)
        {
            Py_DECREF(remote_key_sequence);
            Py_DECREF(offline_device_keys);
            Py_DECREF(removed_device_keys);
            Py_DECREF(cluster_sequence);
            Py_DECREF(new_clusters);
            Py_DECREF(all_clusters);
            Py_DECREF(online_clusters);
            Py_DECREF(remote_clusters);
            Py_DECREF(um_cloud_printers);
            return nullptr;
        }
    }
    Py_DECREF(remote_key_sequence);

    PyObject* printer_keys = PyMapping_Keys(um_cloud_printers);
    PyObject* printer_key_sequence = printer_keys != nullptr ? PySequence_Fast(printer_keys, "cloud printer keys must be a sequence") : nullptr;
    Py_XDECREF(printer_keys);
    if (printer_key_sequence == nullptr)
    {
        Py_DECREF(offline_device_keys);
        Py_DECREF(removed_device_keys);
        Py_DECREF(cluster_sequence);
        Py_DECREF(new_clusters);
        Py_DECREF(all_clusters);
        Py_DECREF(online_clusters);
        Py_DECREF(remote_clusters);
        Py_DECREF(um_cloud_printers);
        return nullptr;
    }
    const Py_ssize_t printer_key_count = PySequence_Fast_GET_SIZE(printer_key_sequence);
    for (Py_ssize_t index = 0; index < printer_key_count; ++index)
    {
        PyObject* device_id = PySequence_Fast_GET_ITEM(printer_key_sequence, index);
        const int exists_in_account = PyDict_Contains(all_clusters, device_id);
        if (exists_in_account < 0)
        {
            Py_DECREF(printer_key_sequence);
            Py_DECREF(offline_device_keys);
            Py_DECREF(removed_device_keys);
            Py_DECREF(cluster_sequence);
            Py_DECREF(new_clusters);
            Py_DECREF(all_clusters);
            Py_DECREF(online_clusters);
            Py_DECREF(remote_clusters);
            Py_DECREF(um_cloud_printers);
            return nullptr;
        }
        if (exists_in_account == 0 && PySet_Add(removed_device_keys, device_id) != 0)
        {
            Py_DECREF(printer_key_sequence);
            Py_DECREF(offline_device_keys);
            Py_DECREF(removed_device_keys);
            Py_DECREF(cluster_sequence);
            Py_DECREF(new_clusters);
            Py_DECREF(all_clusters);
            Py_DECREF(online_clusters);
            Py_DECREF(remote_clusters);
            Py_DECREF(um_cloud_printers);
            return nullptr;
        }
    }
    Py_DECREF(printer_key_sequence);

    PyObject* offline_sequence = PySequence_Fast(offline_device_keys, "offline device ids must be a sequence");
    if (offline_sequence == nullptr)
    {
        Py_DECREF(offline_device_keys);
        Py_DECREF(removed_device_keys);
        Py_DECREF(cluster_sequence);
        Py_DECREF(new_clusters);
        Py_DECREF(all_clusters);
        Py_DECREF(online_clusters);
        Py_DECREF(remote_clusters);
        Py_DECREF(um_cloud_printers);
        return nullptr;
    }
    const Py_ssize_t offline_count = PySequence_Fast_GET_SIZE(offline_sequence);
    for (Py_ssize_t index = 0; index < offline_count; ++index)
    {
        PyObject* device_id = PySequence_Fast_GET_ITEM(offline_sequence, index);
        if (cloud_output_device_manager_on_discovered_device_removed_impl(manager, device_id) != 0)
        {
            Py_DECREF(offline_sequence);
            Py_DECREF(offline_device_keys);
            Py_DECREF(removed_device_keys);
            Py_DECREF(cluster_sequence);
            Py_DECREF(new_clusters);
            Py_DECREF(all_clusters);
            Py_DECREF(online_clusters);
            Py_DECREF(remote_clusters);
            Py_DECREF(um_cloud_printers);
            return nullptr;
        }
    }
    Py_DECREF(offline_sequence);

    const int has_removed_devices = PyObject_IsTrue(removed_device_keys);
    if (has_removed_devices < 0)
    {
        Py_DECREF(offline_device_keys);
        Py_DECREF(removed_device_keys);
        Py_DECREF(cluster_sequence);
        Py_DECREF(new_clusters);
        Py_DECREF(all_clusters);
        Py_DECREF(online_clusters);
        Py_DECREF(remote_clusters);
        Py_DECREF(um_cloud_printers);
        return nullptr;
    }
    if (has_removed_devices != 0 && cloud_output_device_manager_devices_removed_from_account_impl(manager, removed_device_keys) != 0)
    {
        Py_DECREF(offline_device_keys);
        Py_DECREF(removed_device_keys);
        Py_DECREF(cluster_sequence);
        Py_DECREF(new_clusters);
        Py_DECREF(all_clusters);
        Py_DECREF(online_clusters);
        Py_DECREF(remote_clusters);
        Py_DECREF(um_cloud_printers);
        return nullptr;
    }

    const int has_new_clusters = PyObject_IsTrue(new_clusters);
    const int has_offline_devices = PyObject_IsTrue(offline_device_keys);
    if (has_new_clusters < 0 || has_offline_devices < 0)
    {
        Py_DECREF(offline_device_keys);
        Py_DECREF(removed_device_keys);
        Py_DECREF(cluster_sequence);
        Py_DECREF(new_clusters);
        Py_DECREF(all_clusters);
        Py_DECREF(online_clusters);
        Py_DECREF(remote_clusters);
        Py_DECREF(um_cloud_printers);
        return nullptr;
    }
    if (has_new_clusters != 0 || has_offline_devices != 0 || has_removed_devices != 0)
    {
        PyObject* signal = PyObject_GetAttrString(manager, "discoveredDevicesChanged");
        PyObject* emit_result = signal != nullptr ? PyObject_CallMethod(signal, "emit", nullptr) : nullptr;
        Py_XDECREF(signal);
        if (emit_result == nullptr)
        {
            Py_DECREF(offline_device_keys);
            Py_DECREF(removed_device_keys);
            Py_DECREF(cluster_sequence);
            Py_DECREF(new_clusters);
            Py_DECREF(all_clusters);
            Py_DECREF(online_clusters);
            Py_DECREF(remote_clusters);
            Py_DECREF(um_cloud_printers);
            return nullptr;
        }
        Py_DECREF(emit_result);
    }

    if (has_offline_devices != 0)
    {
        PyObject* reconnect_result = PyObject_CallMethod(manager, "_connectToActiveMachine", nullptr);
        if (reconnect_result == nullptr)
        {
            Py_DECREF(offline_device_keys);
            Py_DECREF(removed_device_keys);
            Py_DECREF(cluster_sequence);
            Py_DECREF(new_clusters);
            Py_DECREF(all_clusters);
            Py_DECREF(online_clusters);
            Py_DECREF(remote_clusters);
            Py_DECREF(um_cloud_printers);
            return nullptr;
        }
        Py_DECREF(reconnect_result);
    }

    Py_DECREF(offline_device_keys);
    Py_DECREF(removed_device_keys);
    Py_DECREF(cluster_sequence);
    Py_DECREF(new_clusters);
    Py_DECREF(all_clusters);
    Py_DECREF(online_clusters);
    Py_DECREF(remote_clusters);
    Py_DECREF(um_cloud_printers);

    if (PyObject_SetAttrString(manager, "_syncing", Py_False) != 0)
    {
        return nullptr;
    }
    if (cloud_output_device_manager_set_sync_state(manager, "SUCCESS") != 0)
    {
        return nullptr;
    }
    if (call_logger_log("d", "Synced cloud printers with account.") != 0)
    {
        return nullptr;
    }
    Py_RETURN_NONE;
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
    if (!is_plugin_translation_name(name))
    {
        PyErr_SetString(PyExc_ValueError, "native event bridge is limited to Marketplace or third-party plugin translation events");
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
    if (!is_plugin_translation_kind(kind))
    {
        PyErr_SetString(PyExc_ValueError, "native handle wrappers are limited to Marketplace or third-party plugin translation");
        return nullptr;
    }
    return Py_BuildValue("{s:s,s:O,s:s}", "kind", kind, "id", identifier, "owner", "native_core");
}

PyObject* extract_polygon_points(PyObject* polygon)
{
    if (polygon == nullptr || polygon == Py_None)
    {
        return nullptr;
    }
    PyObject* points = PyObject_CallMethod(polygon, "getPoints", nullptr);
    if (points == nullptr || points == Py_None)
    {
        Py_XDECREF(points);
        return nullptr;
    }
    PyObject* array = PyArray_FROM_OTF(points, NPY_DOUBLE, NPY_ARRAY_IN_ARRAY);
    Py_DECREF(points);
    return array;
}

int collect_mesh_points(PyObject* node, std::vector<double>& output)
{
    PyObject* mesh_data = call_node_method(node, "getMeshData");
    if (mesh_data == nullptr || mesh_data == Py_None)
    {
        Py_XDECREF(mesh_data);
        return 0;
    }
    PyObject* transform = call_node_method(node, "getWorldTransformation");
    if (transform == nullptr)
    {
        Py_DECREF(mesh_data);
        return 0;
    }
    PyObject* vertices = PyObject_CallMethod(mesh_data, "getConvexHullTransformedVertices", "O", transform);
    Py_DECREF(transform);
    Py_DECREF(mesh_data);
    if (vertices == nullptr || vertices == Py_None)
    {
        Py_XDECREF(vertices);
        return 0;
    }
    PyObject* array = PyArray_FROM_OTF(vertices, NPY_DOUBLE, NPY_ARRAY_IN_ARRAY);
    Py_DECREF(vertices);
    if (array == nullptr)
    {
        return 0;
    }
    PyArrayObject* arr = reinterpret_cast<PyArrayObject*>(array);
    const npy_intp rows = PyArray_DIM(arr, 0);
    const npy_intp columns = PyArray_DIM(arr, 1);
    const double* data = static_cast<const double*>(PyArray_DATA(arr));
    for (npy_intp row = 0; row < rows; ++row)
    {
        output.push_back(data[row * columns]);
        output.push_back(data[row * columns + 2]);
    }
    Py_DECREF(array);
    return 0;
}

int collect_node_points_recursive(PyObject* node, std::vector<double>& output, PyObject* convex_hull_node_type)
{
    // Check ConvexHullNode decorator on this node
    if (convex_hull_node_type != nullptr && convex_hull_node_type != Py_None)
    {
        PyObject* decorator = PyObject_CallMethod(node, "getDecorator", "O", convex_hull_node_type);
        if (decorator != nullptr && decorator != Py_None)
        {
            PyObject* hull = PyObject_CallMethod(decorator, "getHull", nullptr);
            Py_DECREF(decorator);
            if (hull != nullptr && hull != Py_None)
            {
                PyObject* points_array = extract_polygon_points(hull);
                Py_DECREF(hull);
                if (points_array != nullptr)
                {
                    PyArrayObject* arr = reinterpret_cast<PyArrayObject*>(points_array);
                    const npy_intp rows = PyArray_DIM(arr, 0);
                    const npy_intp columns = PyArray_DIM(arr, 1);
                    const double* data = static_cast<const double*>(PyArray_DATA(arr));
                    for (npy_intp row = 0; row < rows; ++row)
                    {
                        output.push_back(data[row * columns]);
                        output.push_back(data[row * columns + 1]);
                    }
                    Py_DECREF(points_array);
                    return 0;
                }
                return -1;
            }
            Py_XDECREF(hull);
        }
        Py_XDECREF(decorator);
    }

    // Check if this node is a group
    PyObject* is_group = call_node_decoration(node, "isGroup");
    int group_flag = 0;
    if (is_group != nullptr)
    {
        group_flag = PyObject_IsTrue(is_group);
        Py_DECREF(is_group);
    }

    if (group_flag)
    {
        PyObject* children = call_node_method(node, "getChildren");
        if (children == nullptr || children == Py_None)
        {
            Py_XDECREF(children);
            return 0;
        }
        PyObject* sequence = PySequence_Fast(children, "children must be a sequence");
        Py_DECREF(children);
        if (sequence == nullptr)
        {
            return -1;
        }
        const Py_ssize_t size = PySequence_Fast_GET_SIZE(sequence);
        for (Py_ssize_t index = 0; index < size; ++index)
        {
            PyObject* child = PySequence_Fast_GET_ITEM(sequence, index);
            PyObject* child_hull = PyObject_CallMethod(child, "callDecoration", "s", "_compute2DConvexHull");
            if (child_hull == nullptr)
            {
                Py_DECREF(sequence);
                return -1;
            }
            if (child_hull != Py_None)
            {
                PyObject* points_array = extract_polygon_points(child_hull);
                Py_DECREF(child_hull);
                if (points_array != nullptr)
                {
                    PyArrayObject* arr = reinterpret_cast<PyArrayObject*>(points_array);
                    const npy_intp rows = PyArray_DIM(arr, 0);
                    const npy_intp columns = PyArray_DIM(arr, 1);
                    const double* data = static_cast<const double*>(PyArray_DATA(arr));
                    for (npy_intp row = 0; row < rows; ++row)
                    {
                        output.push_back(data[row * columns]);
                        output.push_back(data[row * columns + 1]);
                    }
                    Py_DECREF(points_array);
                }
            }
            else
            {
                Py_DECREF(child_hull);
            }
        }
        Py_DECREF(sequence);
        return 0;
    }

    // Leaf node: extract mesh points
    return collect_mesh_points(node, output);
}

bool get_point_axis(PyObject* point, const char* axis, double& value)
{
    PyObject* item = PyObject_GetAttrString(point, axis);
    if (item == nullptr || item == Py_None)
    {
        Py_XDECREF(item);
        return false;
    }
    value = PyFloat_AsDouble(item);
    Py_DECREF(item);
    if (PyErr_Occurred())
    {
        return false;
    }
    return true;
}

bool get_node_bounding_center(PyObject* node, double& center_x, double& center_z)
{
    PyObject* bounding_box = PyObject_CallMethod(node, "getBoundingBox", nullptr);
    if (bounding_box == nullptr || bounding_box == Py_None)
    {
        Py_XDECREF(bounding_box);
        return false;
    }
    PyObject* center = PyObject_GetAttrString(bounding_box, "center");
    Py_DECREF(bounding_box);
    if (center == nullptr || center == Py_None)
    {
        Py_XDECREF(center);
        return false;
    }
    const bool ok = get_point_axis(center, "x", center_x) && get_point_axis(center, "z", center_z);
    Py_DECREF(center);
    return ok;
}

PyObject* add_bounding_boxes(PyObject* left, PyObject* right)
{
    if (left == nullptr || left == Py_None)
    {
        Py_XINCREF(right);
        return right;
    }
    return PyNumber_Add(left, right);
}

bool compute_all_at_once_shrinkage_center(PyObject* root, double& center_x, double& center_z)
{
    if (root == nullptr || root == Py_None)
    {
        return false;
    }
    PyObject* children = PyObject_CallMethod(root, "getChildren", nullptr);
    if (children == nullptr || children == Py_None)
    {
        Py_XDECREF(children);
        return false;
    }
    PyObject* sequence = PySequence_Fast(children, "children must be a sequence");
    Py_DECREF(children);
    if (sequence == nullptr)
    {
        return false;
    }

    PyObject* accumulated = nullptr;
    const Py_ssize_t size = PySequence_Fast_GET_SIZE(sequence);
    for (Py_ssize_t index = 0; index < size; ++index)
    {
        PyObject* printed_node = PySequence_Fast_GET_ITEM(sequence, index);
        PyObject* is_sliceable = call_node_decoration(printed_node, "isSliceable");
        PyObject* is_group = call_node_decoration(printed_node, "isGroup");
        const bool include_node = (is_sliceable != nullptr && PyObject_IsTrue(is_sliceable)) || (is_group != nullptr && PyObject_IsTrue(is_group));
        Py_XDECREF(is_sliceable);
        Py_XDECREF(is_group);
        if (!include_node)
        {
            continue;
        }
        PyObject* bounding_box = PyObject_CallMethod(printed_node, "getBoundingBox", nullptr);
        if (bounding_box == nullptr || bounding_box == Py_None)
        {
            Py_XDECREF(bounding_box);
            continue;
        }
        PyObject* next = add_bounding_boxes(accumulated, bounding_box);
        Py_DECREF(bounding_box);
        Py_XDECREF(accumulated);
        accumulated = next;
        if (accumulated == nullptr)
        {
            Py_DECREF(sequence);
            return false;
        }
    }
    Py_DECREF(sequence);
    if (accumulated == nullptr)
    {
        return false;
    }
    PyObject* center = PyObject_GetAttrString(accumulated, "center");
    Py_DECREF(accumulated);
    if (center == nullptr || center == Py_None)
    {
        Py_XDECREF(center);
        return false;
    }
    const bool ok = get_point_axis(center, "x", center_x) && get_point_axis(center, "z", center_z);
    Py_DECREF(center);
    return ok;
}

bool compute_one_at_a_time_shrinkage_center(PyObject* node, PyObject* root, double& center_x, double& center_z)
{
    if (node == nullptr || node == Py_None)
    {
        return false;
    }
    PyObject* ancestor = node;
    Py_INCREF(ancestor);
    while (true)
    {
        PyObject* parent = PyObject_CallMethod(ancestor, "getParent", nullptr);
        if (parent == nullptr)
        {
            Py_DECREF(ancestor);
            return false;
        }
        if (parent == Py_None || parent == root)
        {
            Py_DECREF(parent);
            break;
        }
        Py_DECREF(ancestor);
        ancestor = parent;
    }
    const bool ok = get_node_bounding_center(ancestor, center_x, center_z);
    Py_DECREF(ancestor);
    return ok;
}

PyObject* translated_head_polygon_points(PyObject* head_polygon, double offset_x, double offset_y)
{
    PyObject* head_array = PyArray_FROM_OTF(head_polygon, NPY_DOUBLE, NPY_ARRAY_IN_ARRAY);
    if (head_array == nullptr)
    {
        return nullptr;
    }
    PyArrayObject* arr = reinterpret_cast<PyArrayObject*>(head_array);
    if (PyArray_NDIM(arr) != 2 || PyArray_DIM(arr, 1) < 2)
    {
        Py_DECREF(head_array);
        PyErr_SetString(PyExc_ValueError, "head/fans polygon must be an Nx2 coordinate array");
        return nullptr;
    }
    PyObject* translated = PyArray_NewCopy(arr, NPY_CORDER);
    Py_DECREF(head_array);
    if (translated == nullptr)
    {
        return nullptr;
    }
    PyArrayObject* translated_arr = reinterpret_cast<PyArrayObject*>(translated);
    const npy_intp rows = PyArray_DIM(translated_arr, 0);
    const npy_intp columns = PyArray_DIM(translated_arr, 1);
    auto* data = static_cast<double*>(PyArray_DATA(translated_arr));
    for (npy_intp row = 0; row < rows; ++row)
    {
        data[row * columns] -= offset_x;
        data[row * columns + 1] -= offset_y;
    }
    return translated;
}

PyArrayObject* apply_offset_to_hull_array(PyArrayObject* hull_array, PyObject* settings)
{
    bool hull_array_is_new_reference = false;
    double shrinkage_xy = get_dict_double(settings, "shrinkage_xy", 100.0);
    double total_scale = 1.0;
    if (shrinkage_xy > 0)
    {
        total_scale = shrinkage_xy / 100.0;
    }
    if (total_scale != 1.0)
    {
        PyObject* double_array = PyArray_FROM_OTF(reinterpret_cast<PyObject*>(hull_array), NPY_DOUBLE, NPY_ARRAY_IN_ARRAY);
        if (double_array == nullptr)
        {
            return nullptr;
        }
        PyObject* copied_array = PyArray_NewCopy(reinterpret_cast<PyArrayObject*>(double_array), NPY_CORDER);
        Py_DECREF(double_array);
        if (copied_array == nullptr)
        {
            return nullptr;
        }
        hull_array = reinterpret_cast<PyArrayObject*>(copied_array);
        hull_array_is_new_reference = true;
        double center_x = get_dict_double(settings, "shrinkage_center_x", 0.0);
        double center_z = get_dict_double(settings, "shrinkage_center_z", 0.0);
        const npy_intp rows = PyArray_DIM(hull_array, 0);
        auto* data = static_cast<double*>(PyArray_DATA(hull_array));
        for (npy_intp row = 0; row < rows; ++row)
        {
            data[row * 2] = center_x + (data[row * 2] - center_x) * total_scale;
            data[row * 2 + 1] = center_z + (data[row * 2 + 1] - center_z) * total_scale;
        }
    }

    double xy_offset = get_dict_double(settings, "xy_offset", 0.0);
    double mold_enabled = get_dict_bool(settings, "mold_enabled", 0);
    double mold_width = get_dict_double(settings, "mold_width", 0.0);
    if ((xy_offset != 0.0 || mold_enabled) && PyArray_DIM(hull_array, 0) > 0)
    {
        if (PyArray_TYPE(hull_array) != NPY_FLOAT64 || !PyArray_IS_C_CONTIGUOUS(hull_array))
        {
            PyObject* double_array = PyArray_FROM_OTF(reinterpret_cast<PyObject*>(hull_array), NPY_DOUBLE, NPY_ARRAY_IN_ARRAY);
            if (double_array == nullptr)
            {
                return nullptr;
            }
            PyObject* copied_array = PyArray_NewCopy(reinterpret_cast<PyArrayObject*>(double_array), NPY_CORDER);
            Py_DECREF(double_array);
            if (copied_array == nullptr)
            {
                return nullptr;
            }
            if (hull_array_is_new_reference)
            {
                Py_DECREF(hull_array);
            }
            hull_array = reinterpret_cast<PyArrayObject*>(copied_array);
            hull_array_is_new_reference = true;
        }
        const npy_intp rows = PyArray_DIM(hull_array, 0);
        std::vector<std::array<double, 2>> hull_points;
        hull_points.reserve(static_cast<std::size_t>(rows));
        const auto* data = static_cast<const double*>(PyArray_DATA(hull_array));
        for (npy_intp row = 0; row < rows; ++row)
        {
            hull_points.push_back({data[row * 2], data[row * 2 + 1]});
        }

        const double hull_offset = xy_offset + (mold_enabled ? mold_width : 0.0);
        if (hull_offset > 0.0)
        {
            auto expanded = minkowski_hull_rectangle(hull_points, hull_offset);
            hull_points = std::move(expanded);
        }

        if (hull_points.size() >= 3)
        {
            npy_intp shape[2] = {static_cast<npy_intp>(hull_points.size()), 2};
            PyObject* expanded_array = PyArray_SimpleNew(2, shape, NPY_FLOAT64);
            if (expanded_array != nullptr)
            {
                auto* out = static_cast<double*>(PyArray_DATA(reinterpret_cast<PyArrayObject*>(expanded_array)));
                for (std::size_t i = 0; i < hull_points.size(); ++i)
                {
                    out[i * 2] = hull_points[i][0];
                    out[i * 2 + 1] = hull_points[i][1];
                }
                PyArrayObject* result = reinterpret_cast<PyArrayObject*>(convex_hull_2d(reinterpret_cast<PyArrayObject*>(expanded_array), false));
                Py_DECREF(expanded_array);
                if (result != nullptr)
                {
                    if (hull_array_is_new_reference)
                    {
                        Py_DECREF(hull_array);
                    }
                    hull_array = result;
                    hull_array_is_new_reference = true;
                }
            }
        }
    }
    if (!hull_array_is_new_reference)
    {
        Py_INCREF(hull_array);
    }
    return hull_array;
}

PyArrayObject* apply_adhesion_margin_to_hull_array(PyArrayObject* hull_array, PyObject* settings)
{
    bool hull_array_is_new_reference = false;
    std::string adhesion_type = get_dict_string(settings, "adhesion_type", "none");
    double max_length_available = 0.0;
    double machine_width = get_dict_double(settings, "machine_width", 0.0);
    double machine_depth = get_dict_double(settings, "machine_depth", 0.0);
    if (machine_width > 0 && machine_depth > 0)
    {
        max_length_available = 0.5 * std::min(machine_width, machine_depth);
    }

    double margin = 0.0;
    if (adhesion_type == "raft")
    {
        margin = std::min(max_length_available, std::max(0.0, get_dict_double(settings, "raft_margin", 0.0)));
    }
    else if (adhesion_type == "brim")
    {
        margin = std::min(max_length_available, std::max(0.0, get_dict_double(settings, "brim_line_count", 0.0) * get_dict_double(settings, "skirt_brim_line_width", 0.0)));
    }
    else if (adhesion_type == "none")
    {
        margin = 0.0;
    }
    else if (adhesion_type == "skirt")
    {
        margin = std::min(max_length_available, std::max(0.0, get_dict_double(settings, "skirt_gap", 0.0) + get_dict_double(settings, "skirt_line_count", 0.0) * get_dict_double(settings, "skirt_brim_line_width", 0.0)));
    }
    else
    {
        PyErr_SetString(PyExc_RuntimeError, "Unknown bed adhesion type. Did you forget to update the convex hull calculations for your new bed adhesion type?");
        return nullptr;
    }

    if (margin > 0.0 && PyArray_DIM(hull_array, 0) > 0)
    {
        if (PyArray_TYPE(hull_array) != NPY_FLOAT64 || !PyArray_IS_C_CONTIGUOUS(hull_array))
        {
            PyObject* double_array = PyArray_FROM_OTF(reinterpret_cast<PyObject*>(hull_array), NPY_DOUBLE, NPY_ARRAY_IN_ARRAY);
            if (double_array == nullptr)
            {
                return nullptr;
            }
            PyObject* copied_array = PyArray_NewCopy(reinterpret_cast<PyArrayObject*>(double_array), NPY_CORDER);
            Py_DECREF(double_array);
            if (copied_array == nullptr)
            {
                return nullptr;
            }
            if (hull_array_is_new_reference)
            {
                Py_DECREF(hull_array);
            }
            hull_array = reinterpret_cast<PyArrayObject*>(copied_array);
            hull_array_is_new_reference = true;
        }
        const npy_intp rows = PyArray_DIM(hull_array, 0);
        std::vector<std::array<double, 2>> hull_points;
        hull_points.reserve(static_cast<std::size_t>(rows));
        const auto* data = static_cast<const double*>(PyArray_DATA(hull_array));
        for (npy_intp row = 0; row < rows; ++row)
        {
            hull_points.push_back({data[row * 2], data[row * 2 + 1]});
        }
        auto expanded = minkowski_hull_circle(hull_points, margin);
        npy_intp shape[2] = {static_cast<npy_intp>(expanded.size()), 2};
        PyObject* expanded_array = PyArray_SimpleNew(2, shape, NPY_FLOAT64);
        if (expanded_array != nullptr)
        {
            auto* out = static_cast<double*>(PyArray_DATA(reinterpret_cast<PyArrayObject*>(expanded_array)));
            for (std::size_t i = 0; i < expanded.size(); ++i)
            {
                out[i * 2] = expanded[i][0];
                out[i * 2 + 1] = expanded[i][1];
            }
            PyArrayObject* result = reinterpret_cast<PyArrayObject*>(convex_hull_2d(reinterpret_cast<PyArrayObject*>(expanded_array), false));
            Py_DECREF(expanded_array);
            if (result != nullptr)
            {
                if (hull_array_is_new_reference)
                {
                    Py_DECREF(hull_array);
                }
                hull_array = result;
                hull_array_is_new_reference = true;
            }
        }
    }
    if (!hull_array_is_new_reference)
    {
        Py_INCREF(hull_array);
    }
    return hull_array;
}

PyArrayObject* apply_head_fans_to_hull_array(PyArrayObject* hull_array, PyObject* settings)
{
    bool hull_array_is_new_reference = false;
    if (PyArray_DIM(hull_array, 0) == 0)
    {
        Py_INCREF(hull_array);
        return hull_array;
    }

    PyObject* head_polygon = get_item(settings, "head_with_fans_polygon");
    if (head_polygon == nullptr || head_polygon == Py_None)
    {
        Py_INCREF(hull_array);
        return hull_array;
    }

    PyObject* head_array = PyArray_FROM_OTF(head_polygon, NPY_DOUBLE, NPY_ARRAY_IN_ARRAY);
    if (head_array == nullptr)
    {
        Py_INCREF(hull_array);
        return hull_array;
    }

    PyArrayObject* head_arr = reinterpret_cast<PyArrayObject*>(head_array);
    const npy_intp head_rows = PyArray_DIM(head_arr, 0);
    const npy_intp head_cols = PyArray_DIM(head_arr, 1);
    if (head_rows > 0 && head_cols >= 2)
    {
        const auto* head_data = static_cast<const double*>(PyArray_DATA(head_arr));
        std::vector<std::array<double, 2>> head_points;
        head_points.reserve(static_cast<std::size_t>(head_rows));
        for (npy_intp row = 0; row < head_rows; ++row)
        {
            head_points.push_back({head_data[row * head_cols], head_data[row * head_cols + 1]});
        }
        const npy_intp rows = PyArray_DIM(hull_array, 0);
        std::vector<std::array<double, 2>> hull_points;
        hull_points.reserve(static_cast<std::size_t>(rows));
        const auto* data = static_cast<const double*>(PyArray_DATA(hull_array));
        for (npy_intp row = 0; row < rows; ++row)
        {
            hull_points.push_back({data[row * 2], data[row * 2 + 1]});
        }

        std::vector<std::array<double, 2>> minkowski;
        for (const auto& hp : hull_points)
        {
            for (const auto& mp : head_points)
            {
                minkowski.push_back({hp[0] + mp[0], hp[1] + mp[1]});
            }
        }
        if (minkowski.size() >= 3)
        {
            npy_intp shape[2] = {static_cast<npy_intp>(minkowski.size()), 2};
            PyObject* minkowski_array = PyArray_SimpleNew(2, shape, NPY_FLOAT64);
            if (minkowski_array != nullptr)
            {
                auto* out = static_cast<double*>(PyArray_DATA(reinterpret_cast<PyArrayObject*>(minkowski_array)));
                for (std::size_t i = 0; i < minkowski.size(); ++i)
                {
                    out[i * 2] = minkowski[i][0];
                    out[i * 2 + 1] = minkowski[i][1];
                }
                PyArrayObject* result = reinterpret_cast<PyArrayObject*>(convex_hull_2d(reinterpret_cast<PyArrayObject*>(minkowski_array), false));
                Py_DECREF(minkowski_array);
                if (result != nullptr)
                {
                    hull_array = result;
                    hull_array_is_new_reference = true;
                }
            }
        }
    }
    Py_DECREF(head_array);
    if (!hull_array_is_new_reference)
    {
        Py_INCREF(hull_array);
    }
    return hull_array;
}

PyObject* hull_array_to_float32(PyArrayObject* hull_array)
{
    if (PyArray_TYPE(hull_array) == NPY_FLOAT32)
    {
        return PyArray_NewCopy(hull_array, NPY_CORDER);
    }
    if (PyArray_DIM(hull_array, 0) == 0)
    {
        npy_intp shape[2] = {0, 2};
        return PyArray_SimpleNew(2, shape, NPY_FLOAT32);
    }
    const npy_intp rows = PyArray_DIM(hull_array, 0);
    npy_intp shape[2] = {rows, 2};
    PyObject* float32_array = PyArray_SimpleNew(2, shape, NPY_FLOAT32);
    if (float32_array == nullptr)
    {
        return nullptr;
    }
    const auto* in = static_cast<const double*>(PyArray_DATA(hull_array));
    auto* out = static_cast<float*>(PyArray_DATA(reinterpret_cast<PyArrayObject*>(float32_array)));
    for (npy_intp row = 0; row < rows; ++row)
    {
        out[row * 2] = static_cast<float>(in[row * 2]);
        out[row * 2 + 1] = static_cast<float>(in[row * 2 + 1]);
    }
    return float32_array;
}

PyObject* compute_convex_hull_2d_for_node_from_stack(PyObject*, PyObject* args)
{
    PyObject* node = nullptr;
    PyObject* convex_hull_node_type = nullptr;
    const char* mode = "offset";
    PyObject* global_stack = nullptr;
    double raft_thickness = 0.0;
    PyObject* setting_resolver = nullptr;
    if (!PyArg_ParseTuple(args, "OOsOd|O:compute_convex_hull_2d_for_node_from_stack", &node, &convex_hull_node_type, &mode, &global_stack, &raft_thickness, &setting_resolver))
    {
        return nullptr;
    }

    std::string mode_str = mode ? mode : "offset";

    // Check ConvexHullNode decorator (only for raw/offset modes; boundary/head modes always recompute)
    if (mode_str != "boundary" && mode_str != "head_full" && convex_hull_node_type != nullptr && convex_hull_node_type != Py_None)
    {
        PyObject* decorator = PyObject_CallMethod(node, "getDecorator", "O", convex_hull_node_type);
        if (decorator != nullptr && decorator != Py_None)
        {
            PyObject* hull = PyObject_CallMethod(decorator, "getHull", nullptr);
            Py_DECREF(decorator);
            if (hull != nullptr && hull != Py_None)
            {
                PyObject* points_array = extract_polygon_points(hull);
                Py_DECREF(hull);
                if (points_array != nullptr)
                {
                    return points_array;
                }
                return nullptr;
            }
            Py_XDECREF(hull);
        }
        Py_XDECREF(decorator);
    }

    std::vector<double> points;
    if (collect_node_points_recursive(node, points, convex_hull_node_type) < 0)
    {
        return nullptr;
    }

    if (points.size() < 6)
    {
        npy_intp shape[2] = {0, 2};
        return PyArray_SimpleNew(2, shape, NPY_FLOAT32);
    }

    npy_intp point_shape[2] = {static_cast<npy_intp>(points.size() / 2), 2};
    PyObject* point_array = PyArray_SimpleNew(2, point_shape, NPY_FLOAT64);
    if (point_array == nullptr)
    {
        return nullptr;
    }
    std::memcpy(PyArray_DATA(reinterpret_cast<PyArrayObject*>(point_array)), points.data(), points.size() * sizeof(double));

    PyArrayObject* hull_array = reinterpret_cast<PyArrayObject*>(convex_hull_2d(reinterpret_cast<PyArrayObject*>(point_array), true));
    Py_DECREF(point_array);
    if (hull_array == nullptr)
    {
        return nullptr;
    }

    if (mode_str == "raw")
    {
        PyObject* result = hull_array_to_float32(hull_array);
        Py_DECREF(hull_array);
        return result;
    }

    // Build settings dict in C++ from global_stack
    PyObject* settings = PyDict_New();
    if (settings == nullptr)
    {
        Py_DECREF(hull_array);
        return nullptr;
    }

    // scale_x from node decoration
    double scale_x = 1.0;
    if (node != nullptr && node != Py_None)
    {
        PyObject* sx = PyObject_CallMethod(node, "callDecoration", "s", "getScaleX");
        if (sx != nullptr && sx != Py_None)
        {
            if (PyFloat_Check(sx))
            {
                scale_x = PyFloat_AsDouble(sx);
            }
            else if (PyLong_Check(sx))
            {
                scale_x = static_cast<double>(PyLong_AsLong(sx));
            }
            Py_DECREF(sx);
        }
        else
        {
            Py_XDECREF(sx);
        }
    }
    set_dict_item_steals(settings, "scale_x", PyFloat_FromDouble(scale_x));

    // shrinkage_xy
    double shrinkage_xy = 100.0;
    if (global_stack != nullptr && global_stack != Py_None)
    {
        PyObject* val = PyObject_CallMethod(global_stack, "getProperty", "ss", "material_shrinkage_percentage_xy", "value");
        if (val != nullptr && val != Py_None)
        {
            if (PyFloat_Check(val)) shrinkage_xy = PyFloat_AsDouble(val);
            else if (PyLong_Check(val)) shrinkage_xy = static_cast<double>(PyLong_AsLong(val));
            Py_DECREF(val);
        }
        else Py_XDECREF(val);
    }
    set_dict_item_steals(settings, "shrinkage_xy", PyFloat_FromDouble(shrinkage_xy));

    auto get_setting_property = [&](const char* stack_key, const char* property_name) -> PyObject* {
        if (setting_resolver != nullptr && setting_resolver != Py_None)
        {
            return PyObject_CallMethod(setting_resolver, "_getSettingProperty", "ss", stack_key, property_name);
        }
        if (global_stack != nullptr && global_stack != Py_None)
        {
            return PyObject_CallMethod(global_stack, "getProperty", "ss", stack_key, property_name);
        }
        Py_RETURN_NONE;
    };

    auto setting_double = [&](const char* stack_key, double fallback) {
        PyObject* val = get_setting_property(stack_key, "value");
        double dval = fallback;
        if (val != nullptr && val != Py_None)
        {
            if (PyFloat_Check(val)) dval = PyFloat_AsDouble(val);
            else if (PyLong_Check(val)) dval = static_cast<double>(PyLong_AsLong(val));
        }
        Py_XDECREF(val);
        return dval;
    };

    auto set_setting = [&](const char* key, const char* stack_key, double fallback) {
        const double dval = setting_double(stack_key, fallback);
        set_dict_item_steals(settings, key, PyFloat_FromDouble(dval));
    };

    PyObject* print_seq = PyUnicode_FromString("all_at_once");
    if (global_stack != nullptr && global_stack != Py_None)
    {
        PyObject* val = PyObject_CallMethod(global_stack, "getProperty", "ss", "print_sequence", "value");
        if (val != nullptr && val != Py_None)
        {
            Py_DECREF(print_seq);
            print_seq = PyObject_Str(val);
            Py_DECREF(val);
        }
        else Py_XDECREF(val);
    }
    if (print_seq == nullptr)
    {
        print_seq = PyUnicode_FromString("all_at_once");
    }
    const bool one_at_a_time = print_seq != nullptr && PyUnicode_CompareWithASCIIString(print_seq, "one_at_a_time") == 0;
    set_dict_item_steals(settings, "print_sequence", print_seq);
    print_seq = nullptr;

    PyObject* is_group = call_node_decoration(node, "isGroup");
    if (is_group != nullptr && PyObject_IsTrue(is_group))
    {
        shrinkage_xy = 100.0;
        set_dict_item_steals(settings, "shrinkage_xy", PyFloat_FromDouble(shrinkage_xy));
    }
    Py_XDECREF(is_group);

    double shrinkage_center_x = 0.0;
    double shrinkage_center_z = 0.0;
    if (shrinkage_xy > 0.0 && shrinkage_xy != 100.0)
    {
        PyObject* root = setting_resolver != nullptr && setting_resolver != Py_None ? PyObject_GetAttrString(setting_resolver, "_root") : nullptr;
        bool center_found = false;
        if (one_at_a_time)
        {
            center_found = compute_one_at_a_time_shrinkage_center(node, root, shrinkage_center_x, shrinkage_center_z);
        }
        else
        {
            center_found = compute_all_at_once_shrinkage_center(root, shrinkage_center_x, shrinkage_center_z);
        }
        Py_XDECREF(root);
        if (!center_found)
        {
            shrinkage_xy = 100.0;
            set_dict_item_steals(settings, "shrinkage_xy", PyFloat_FromDouble(shrinkage_xy));
        }
    }
    set_dict_item_steals(settings, "shrinkage_center_x", PyFloat_FromDouble(shrinkage_center_x));
    set_dict_item_steals(settings, "shrinkage_center_z", PyFloat_FromDouble(shrinkage_center_z));

    // xy_offset = max(xy_offset, xy_offset_layer_0)
    double xy_offset = setting_double("xy_offset", 0.0);
    double xy_offset_layer_0 = setting_double("xy_offset_layer_0", 0.0);
    double xy_offset_max = std::max(xy_offset, xy_offset_layer_0);
    set_dict_item_steals(settings, "xy_offset", PyFloat_FromDouble(xy_offset_max));

    // mold_enabled
    int mold_enabled = 0;
    PyObject* mold_value = get_setting_property("mold_enabled", "value");
    if (mold_value != nullptr && mold_value != Py_None)
    {
        mold_enabled = PyObject_IsTrue(mold_value);
    }
    Py_XDECREF(mold_value);
    set_dict_item_steals(settings, "mold_enabled", PyBool_FromLong(mold_enabled));

    set_setting("mold_width", "mold_width", 0.0);

    set_setting("skirt_brim_line_count", "skirt_brim_line_count", 0.0);
    set_setting("initial_layer_line_width_factor", "initial_layer_line_width_factor", 100.0);
    set_setting("skirt_gap", "skirt_gap", 0.0);
    set_setting("line_width", "line_width", 0.35);
    set_setting("machine_width", "machine_width", 0.0);
    set_setting("machine_depth", "machine_depth", 0.0);
    set_setting("raft_margin", "raft_margin", 0.0);
    set_setting("brim_line_count", "brim_line_count", 0.0);
    set_setting("skirt_brim_line_width", "skirt_brim_line_width", 0.0);
    set_setting("skirt_line_count", "skirt_line_count", 0.0);

    // adhesion_type
    PyObject* adhesion_type = PyUnicode_FromString("none");
    if (global_stack != nullptr && global_stack != Py_None)
    {
        PyObject* val = PyObject_CallMethod(global_stack, "getProperty", "ss", "adhesion_type", "value");
        if (val != nullptr && val != Py_None)
        {
            Py_DECREF(adhesion_type);
            adhesion_type = PyObject_Str(val);
            Py_DECREF(val);
        }
        else Py_XDECREF(val);
    }
    if (adhesion_type == nullptr)
    {
        adhesion_type = PyUnicode_FromString("none");
    }
    set_dict_item_steals(settings, "adhesion_type", adhesion_type);
    adhesion_type = nullptr;

    // raft_thickness passed directly
    set_dict_item_steals(settings, "raft_thickness", PyFloat_FromDouble(raft_thickness));

    if (mode_str == "head_full")
    {
        PyObject* head_polygon = Py_None;
        if (global_stack != nullptr && global_stack != Py_None)
        {
            head_polygon = PyObject_CallMethod(global_stack, "getHeadAndFansCoordinates", nullptr);
        }
        if (head_polygon == nullptr || head_polygon == Py_None)
        {
            Py_XDECREF(head_polygon);
            Py_INCREF(Py_None);
            set_dict_item_steals(settings, "head_with_fans_polygon", Py_None);
        }
        else
        {
            double nozzle_offset_x = setting_double("machine_nozzle_offset_x", 0.0);
            double nozzle_offset_y = setting_double("machine_nozzle_offset_y", 0.0);
            PyObject* translated = translated_head_polygon_points(head_polygon, nozzle_offset_x, nozzle_offset_y);
            Py_DECREF(head_polygon);
            if (translated == nullptr)
            {
                Py_DECREF(settings);
                Py_DECREF(hull_array);
                return nullptr;
            }
            set_dict_item_steals(settings, "head_with_fans_polygon", translated);
        }
    }
    else
    {
        Py_INCREF(Py_None);
        set_dict_item_steals(settings, "head_with_fans_polygon", Py_None);
    }

    PyArrayObject* offset_array = apply_offset_to_hull_array(hull_array, settings);
    Py_DECREF(hull_array);
    if (offset_array == nullptr)
    {
        Py_DECREF(settings);
        return nullptr;
    }

    if (mode_str == "offset")
    {
        PyObject* result = hull_array_to_float32(offset_array);
        Py_DECREF(offset_array);
        Py_DECREF(settings);
        return result;
    }

    PyArrayObject* adhesion_array = apply_adhesion_margin_to_hull_array(offset_array, settings);
    Py_DECREF(offset_array);
    if (adhesion_array == nullptr)
    {
        Py_DECREF(settings);
        return nullptr;
    }

    if (mode_str == "boundary")
    {
        PyObject* result = hull_array_to_float32(adhesion_array);
        Py_DECREF(adhesion_array);
        Py_DECREF(settings);
        return result;
    }

    // mode_str == "head_full"
    PyArrayObject* head_array = apply_head_fans_to_hull_array(adhesion_array, settings);
    Py_DECREF(adhesion_array);
    Py_DECREF(settings);
    if (head_array == nullptr)
    {
        return nullptr;
    }
    PyObject* result = hull_array_to_float32(head_array);
    Py_DECREF(head_array);
    return result;
}

PyObject* compute_convex_hull_2d_for_node(PyObject*, PyObject* args)
{
    PyObject* node = nullptr;
    PyObject* settings = nullptr;
    PyObject* convex_hull_node_type = nullptr;
    const char* mode = "offset";
    if (!PyArg_ParseTuple(args, "OO|Os:compute_convex_hull_2d_for_node", &node, &settings, &convex_hull_node_type, &mode))
    {
        return nullptr;
    }

    std::string mode_str = mode ? mode : "offset";

    // Check ConvexHullNode decorator (only for raw/offset modes; boundary/head modes always recompute)
    if (mode_str != "boundary" && mode_str != "head_full" && convex_hull_node_type != nullptr && convex_hull_node_type != Py_None)
    {
        PyObject* decorator = PyObject_CallMethod(node, "getDecorator", "O", convex_hull_node_type);
        if (decorator != nullptr && decorator != Py_None)
        {
            PyObject* hull = PyObject_CallMethod(decorator, "getHull", nullptr);
            Py_DECREF(decorator);
            if (hull != nullptr && hull != Py_None)
            {
                PyObject* points_array = extract_polygon_points(hull);
                Py_DECREF(hull);
                if (points_array != nullptr)
                {
                    return points_array;
                }
                return nullptr;
            }
            Py_XDECREF(hull);
        }
        Py_XDECREF(decorator);
    }

    std::vector<double> points;
    if (collect_node_points_recursive(node, points, convex_hull_node_type) < 0)
    {
        return nullptr;
    }

    if (points.size() < 6)
    {
        npy_intp shape[2] = {0, 2};
        return PyArray_SimpleNew(2, shape, NPY_FLOAT32);
    }

    npy_intp point_shape[2] = {static_cast<npy_intp>(points.size() / 2), 2};
    PyObject* point_array = PyArray_SimpleNew(2, point_shape, NPY_FLOAT64);
    if (point_array == nullptr)
    {
        return nullptr;
    }
    std::memcpy(PyArray_DATA(reinterpret_cast<PyArrayObject*>(point_array)), points.data(), points.size() * sizeof(double));

    PyArrayObject* hull_array = reinterpret_cast<PyArrayObject*>(convex_hull_2d(reinterpret_cast<PyArrayObject*>(point_array), true));
    Py_DECREF(point_array);
    if (hull_array == nullptr)
    {
        return nullptr;
    }

    if (mode_str == "raw")
    {
        PyObject* result = hull_array_to_float32(hull_array);
        Py_DECREF(hull_array);
        return result;
    }

    PyArrayObject* offset_array = apply_offset_to_hull_array(hull_array, settings);
    Py_DECREF(hull_array);
    if (offset_array == nullptr)
    {
        return nullptr;
    }

    if (mode_str == "offset")
    {
        PyObject* result = hull_array_to_float32(offset_array);
        Py_DECREF(offset_array);
        return result;
    }

    PyArrayObject* adhesion_array = apply_adhesion_margin_to_hull_array(offset_array, settings);
    Py_DECREF(offset_array);
    if (adhesion_array == nullptr)
    {
        return nullptr;
    }

    if (mode_str == "boundary")
    {
        PyObject* result = hull_array_to_float32(adhesion_array);
        Py_DECREF(adhesion_array);
        return result;
    }

    PyArrayObject* head_array = apply_head_fans_to_hull_array(adhesion_array, settings);
    Py_DECREF(adhesion_array);
    PyObject* result = hull_array_to_float32(head_array);
    Py_DECREF(head_array);
    return result;
}

PyObject* apply_offset_to_hull(PyObject*, PyObject* args)
{
    PyArrayObject* hull_array = nullptr;
    PyObject* settings = nullptr;
    if (!PyArg_ParseTuple(args, "O!O:apply_offset_to_hull", &PyArray_Type, &hull_array, &settings))
    {
        return nullptr;
    }
    PyArrayObject* result = apply_offset_to_hull_array(hull_array, settings);
    if (result == nullptr)
    {
        return nullptr;
    }
    PyObject* float32_result = hull_array_to_float32(result);
    Py_DECREF(result);
    return float32_result;
}

PyObject* apply_adhesion_margin_to_hull_from_stack(PyObject*, PyObject* args)
{
    PyObject* hull_array = nullptr;
    PyObject* global_stack = nullptr;
    PyObject* setting_resolver = nullptr;
    if (!PyArg_ParseTuple(args, "O!O|O:apply_adhesion_margin_to_hull_from_stack", &PyArray_Type, &hull_array, &global_stack, &setting_resolver))
    {
        return nullptr;
    }

    PyObject* settings = PyDict_New();
    if (settings == nullptr)
    {
        return nullptr;
    }

    auto get_setting_property = [&](const char* stack_key, const char* property_name) -> PyObject* {
        if (setting_resolver != nullptr && setting_resolver != Py_None)
        {
            return PyObject_CallMethod(setting_resolver, "_getSettingProperty", "ss", stack_key, property_name);
        }
        if (global_stack != nullptr && global_stack != Py_None)
        {
            return PyObject_CallMethod(global_stack, "getProperty", "ss", stack_key, property_name);
        }
        Py_RETURN_NONE;
    };

    auto set_setting = [&](const char* key, const char* stack_key, double fallback) {
        double dval = fallback;
        PyObject* val = get_setting_property(stack_key, "value");
        if (val != nullptr && val != Py_None)
        {
            if (PyFloat_Check(val)) dval = PyFloat_AsDouble(val);
            else if (PyLong_Check(val)) dval = static_cast<double>(PyLong_AsLong(val));
        }
        Py_XDECREF(val);
        set_dict_item_steals(settings, key, PyFloat_FromDouble(dval));
    };

    set_setting("machine_width", "machine_width", 0.0);
    set_setting("machine_depth", "machine_depth", 0.0);
    set_setting("raft_margin", "raft_margin", 0.0);
    set_setting("skirt_gap", "skirt_gap", 0.0);
    set_setting("skirt_brim_line_count", "skirt_brim_line_count", 0.0);
    set_setting("skirt_brim_line_width", "skirt_brim_line_width", 0.0);
    set_setting("skirt_line_count", "skirt_line_count", 0.0);
    set_setting("brim_line_count", "brim_line_count", 0.0);

    // adhesion_type as string
    PyObject* adhesion_type = PyUnicode_FromString("none");
    if (global_stack != nullptr && global_stack != Py_None)
    {
        PyObject* val = PyObject_CallMethod(global_stack, "getProperty", "ss", "adhesion_type", "value");
        if (val != nullptr && val != Py_None)
        {
            Py_DECREF(adhesion_type);
            adhesion_type = PyObject_Str(val);
            Py_DECREF(val);
        }
        else Py_XDECREF(val);
    }
    if (adhesion_type == nullptr)
    {
        adhesion_type = PyUnicode_FromString("none");
    }
    set_dict_item_steals(settings, "adhesion_type", adhesion_type);
    adhesion_type = nullptr;

    PyArrayObject* result = apply_adhesion_margin_to_hull_array(reinterpret_cast<PyArrayObject*>(hull_array), settings);
    Py_DECREF(settings);
    if (result == nullptr)
    {
        return nullptr;
    }
    PyObject* float32_result = hull_array_to_float32(result);
    Py_DECREF(result);
    return float32_result;
}

PyObject* apply_adhesion_margin_to_hull(PyObject*, PyObject* args)
{
    PyArrayObject* hull_array = nullptr;
    PyObject* settings = nullptr;
    if (!PyArg_ParseTuple(args, "O!O:apply_adhesion_margin_to_hull", &PyArray_Type, &hull_array, &settings))
    {
        return nullptr;
    }
    PyArrayObject* result = apply_adhesion_margin_to_hull_array(hull_array, settings);
    if (result == nullptr)
    {
        return nullptr;
    }
    PyObject* float32_result = hull_array_to_float32(result);
    Py_DECREF(result);
    return float32_result;
}

PyMethodDef methods[] = {
    {"mesh_metadata", mesh_metadata, METH_VARARGS, "Return native mesh metadata for a vertex array."},
    {"build_scene_graph", build_scene_graph, METH_VARARGS, "Build native scene hierarchy and build-plate indexes."},
    {"filter_build_plate", filter_build_plate, METH_VARARGS, "Filter visible node ids for a build plate."},
    {"summarize_preview_layers", summarize_preview_layers, METH_VARARGS, "Summarize preview layer data."},
    {"resolve_setting", resolve_setting, METH_VARARGS, "Resolve a setting from fixed Cura stack precedence."},
    {"build_backend_plugin_payload", build_backend_plugin_payload, METH_VARARGS, "Build sorted CuraEngine backend plugin payloads."},
    {"append_backend_plugin_messages", append_backend_plugin_messages, METH_VARARGS, "Append sorted CuraEngine backend plugin messages."},
    {"append_global_settings_message", append_global_settings_message, METH_VARARGS, "Append global CuraEngine settings messages."},
    {"append_global_inherits_stack_message", append_global_inherits_stack_message, METH_VARARGS, "Append CuraEngine limit-to-extruder inheritance messages."},
    {"prepare_slice_message", prepare_slice_message, METH_VARARGS, "Build the CuraEngine slice message payload in native code."},
    {"append_extruder_settings_message", append_extruder_settings_message, METH_VARARGS, "Append CuraEngine extruder settings messages."},
    {"append_all_extruder_settings_messages", append_all_extruder_settings_messages, METH_VARARGS, "Append all CuraEngine extruder settings messages."},
    {"check_stack_for_errors", check_stack_for_errors, METH_VARARGS, "Check a Cura settings stack for invalid changed settings."},
    {"check_scene_nodes_for_setting_errors", check_scene_nodes_for_setting_errors, METH_VARARGS, "Check selectable scene nodes for invalid per-object settings."},
    {"append_per_object_settings_message", append_per_object_settings_message, METH_VARARGS, "Append CuraEngine per-object settings messages."},
    {"filter_slice_object_groups", filter_slice_object_groups, METH_VARARGS, "Filter CuraEngine slice object groups against enabled extruders."},
    {"remove_build_plate_layer_data", remove_build_plate_layer_data, METH_VARARGS, "Remove stale sliced layer data for a build plate."},
    {"build_slice_object_groups", build_slice_object_groups, METH_VARARGS, "Build CuraEngine slice object groups from scene iterators."},
    {"build_slicing_vertices", build_slicing_vertices, METH_VARARGS, "Build transformed and flattened CuraEngine object vertices."},
    {"append_slice_object_messages", append_slice_object_messages, METH_VARARGS, "Append CuraEngine object-list and object messages."},
    {"build_replacement_tokens", build_replacement_tokens, METH_VARARGS, "Build CuraEngine replacement token settings."},
    {"build_extruder_settings_cache", build_extruder_settings_cache, METH_VARARGS, "Build CuraEngine global and extruder replacement-token cache."},
    {"enabled_extruder_materials_compatible", enabled_extruder_materials_compatible, METH_VARARGS, "Check enabled extruder material compatibility."},
    {"count_backend_objects_per_build_plate", count_backend_objects_per_build_plate, METH_VARARGS, "Count sliceable scene objects per build plate for the backend shell."},
    {"backend_has_slicable_object", backend_has_slicable_object, METH_VARARGS, "Check whether the backend scene contains any sliceable objects."},
    {"backend_clear_layer_data", backend_clear_layer_data, METH_VARARGS, "Clear stale backend layer data for all or selected build plates."},
    {"backend_mark_slice_all", backend_mark_slice_all, METH_VARARGS, "Mark every build plate as pending for slicing in the backend shell."},
    {"determine_backend_auto_slicing", determine_backend_auto_slicing, METH_VARARGS, "Determine backend auto-slicing state in native code."},
    {"backend_invoke_slice", backend_invoke_slice, METH_VARARGS, "Run backend auto-slice timer gating in native code."},
    {"backend_needs_slicing", backend_needs_slicing, METH_VARARGS, "Mark the backend scene dirty for slicing in native code."},
    {"backend_on_changed", backend_on_changed, METH_VARARGS, "Handle backend dirty-state updates in native code."},
    {"backend_on_stack_error_check_finished", backend_on_stack_error_check_finished, METH_VARARGS, "Handle backend machine-error completion in native code."},
    {"backend_on_extruder_changed", backend_on_extruder_changed, METH_VARARGS, "Handle backend extruder-change queue updates in native code."},
    {"backend_on_scene_changed", backend_on_scene_changed, METH_VARARGS, "Handle backend scene-change scheduling in native code."},
    {"start_backend_slice", start_backend_slice, METH_VARARGS, "Run backend slice scheduling and StartSliceJob bootstrap in native code."},
    {"handle_backend_print_time_material_estimates", handle_backend_print_time_material_estimates, METH_VARARGS, "Handle backend print-time and material-estimate messages in native code."},
    {"start_backend_process_sliced_layers_job", start_backend_process_sliced_layers_job, METH_VARARGS, "Start backend sliced-layer processing jobs in native code."},
    {"backend_on_active_view_changed", backend_on_active_view_changed, METH_VARARGS, "Handle backend active-view changes in native code."},
    {"backend_on_process_layers_finished", backend_on_process_layers_finished, METH_VARARGS, "Handle backend sliced-layer job completion in native code."},
    {"backend_initialize", backend_initialize, METH_VARARGS, "Initialize CuraEngine backend signal wiring in native code."},
    {"backend_close", backend_close, METH_VARARGS, "Close CuraEngine backend state in native code."},
    {"backend_bootstrap_engine_location", backend_bootstrap_engine_location, METH_VARARGS, "Resolve the CuraEngine executable path and backend/location preference in native code."},
    {"backend_get_engine_command", backend_get_engine_command, METH_VARARGS, "Build the CuraEngine backend command line in native code."},
    {"backend_start_engine", backend_start_engine, METH_VARARGS, "Start the CuraEngine backend process in native code."},
    {"backend_begin_log_threads", backend_begin_log_threads, METH_VARARGS, "Start CuraEngine backend stdout/stderr log threads in native code."},
    {"backend_ensure_old_process_terminated", backend_ensure_old_process_terminated, METH_VARARGS, "Terminate any prior CuraEngine backend process in native code."},
    {"backend_flush_backend_log", backend_flush_backend_log, METH_VARARGS, "Reset backend log buffering state in native code."},
    {"backend_run_engine_process", backend_run_engine_process, METH_VARARGS, "Launch the CuraEngine backend process in native code."},
    {"backend_store_output_log_thread", backend_store_output_log_thread, METH_VARARGS, "Handle CuraEngine backend output-thread log forwarding in native code."},
    {"backend_log_line", backend_log_line, METH_VARARGS, "Decode, log, and buffer one backend output line in native code."},
    {"backend_create_socket", backend_create_socket, METH_VARARGS, "Create or recreate the CuraEngine backend socket in native code."},
    {"backend_stop_slicing", backend_stop_slicing, METH_VARARGS, "Stop slicing and reset backend socket state in native code."},
    {"backend_start_plugins", backend_start_plugins, METH_VARARGS, "Start backend plugins in native code."},
    {"backend_stop_plugins", backend_stop_plugins, METH_VARARGS, "Stop backend plugins in native code."},
    {"backend_terminate", backend_terminate, METH_VARARGS, "Terminate backend lifecycle state in native code."},
    {"backend_on_socket_error", backend_on_socket_error, METH_VARARGS, "Handle backend socket errors and reconnect in native code."},
    {"backend_on_connected", backend_on_connected, METH_VARARGS, "Handle backend connected-state transitions in native code."},
    {"backend_on_tool_operation_started", backend_on_tool_operation_started, METH_VARARGS, "Handle backend tool-operation start in native code."},
    {"backend_on_tool_operation_stopped", backend_on_tool_operation_stopped, METH_VARARGS, "Handle backend tool-operation stop in native code."},
    {"backend_on_quit", backend_on_quit, METH_VARARGS, "Handle backend quit cleanup in native code."},
    {"backend_on_global_stack_changed", backend_on_global_stack_changed, METH_VARARGS, "Handle backend global-stack rewiring in native code."},
    {"backend_enable_timer", backend_enable_timer, METH_VARARGS, "Enable backend auto-slice timer in native code."},
    {"backend_disable_timer", backend_disable_timer, METH_VARARGS, "Disable backend auto-slice timer in native code."},
    {"backend_on_preferences_changed", backend_on_preferences_changed, METH_VARARGS, "Handle backend preference changes in native code."},
    {"backend_tickle", backend_tickle, METH_VARARGS, "Tickle backend auto-slice timing in native code."},
    {"layer_polygon_build_cache", layer_polygon_build_cache, METH_VARARGS, "Build LayerPolygon preview caches in native code."},
    {"layer_polygon_line_lengths", layer_polygon_line_lengths, METH_VARARGS, "Compute LayerPolygon line lengths in native code."},
    {"layer_polygon_get_normals", layer_polygon_get_normals, METH_VARARGS, "Compute LayerPolygon normals in native code."},
    {"layer_line_mesh_vertex_count", layer_line_mesh_vertex_count, METH_VARARGS, "Count Layer line-mesh vertices in native code."},
    {"layer_line_mesh_element_count", layer_line_mesh_element_count, METH_VARARGS, "Count Layer line-mesh elements in native code."},
    {"build_preview_layer_mesh_or_jumps", build_preview_layer_mesh_or_jumps, METH_VARARGS, "Build Layer preview meshes and jumps in native code."},
    {"build_layer_data", build_layer_data, METH_VARARGS, "Build LayerData preview meshes and attributes in native code."},
    {"run_process_sliced_layers_job", run_process_sliced_layers_job, METH_VARARGS, "Run ProcessSlicedLayersJob layer decoding and preview build in native code."},
    {"process_sliced_layers_job_on_active_view_changed", process_sliced_layers_job_on_active_view_changed, METH_VARARGS, "Handle ProcessSlicedLayersJob active-view updates in native code."},
    {"backend_append_gcode_layer", backend_append_gcode_layer, METH_VARARGS, "Append backend g-code layer text in native code."},
    {"backend_prepend_gcode_prefix", backend_prepend_gcode_prefix, METH_VARARGS, "Prepend backend g-code prefix text in native code."},
    {"backend_store_slice_uuid", backend_store_slice_uuid, METH_VARARGS, "Store backend slice UUID metadata in native code."},
    {"handle_backend_slicing_finished", handle_backend_slicing_finished, METH_VARARGS, "Handle backend slicing-finished post-processing and rescheduling in native code."},
    {"run_start_slice_job", run_start_slice_job, METH_VARARGS, "Run the native CuraEngine start-slice preflight and payload path for a StartSliceJob shell."},
    {"handle_start_slice_job_completion", handle_start_slice_job_completion, METH_VARARGS, "Handle native CuraEngine start-slice completion, backend send, and warning-state routing for the backend shell."},
    {"update_global_settings_for_start_gcode", update_global_settings_for_start_gcode, METH_VARARGS, "Update global CuraEngine settings from start g-code."},
    {"build_objects_model_entries_from_nodes", build_objects_model_entries_from_nodes, METH_VARARGS, "Build ObjectsModel entries from scene nodes with native filtering and summarizing."},
    {"parsed_cache_key", parsed_cache_key, METH_VARARGS, "Build the native parsed-data cache key."},
    {"parsed_cache_validate_payload", parsed_cache_validate_payload, METH_VARARGS, "Validate native parsed-data cache metadata and return cached data."},
    {"parsed_cache_build_payload", parsed_cache_build_payload, METH_VARARGS, "Build a native parsed-data cache payload."},
    {"parsed_cache_get_or_parse", parsed_cache_get_or_parse, METH_VARARGS, "Read, validate, populate, and write parsed-data cache entries."},
    {"parsed_cache_invalidate", parsed_cache_invalidate, METH_VARARGS, "Invalidate a parsed-data cache entry."},
    {"sort_visibility_presets", sort_visibility_presets, METH_VARARGS, "Sort UI visibility presets by native model order."},
    {"build_visibility_presets", build_visibility_presets, METH_VARARGS, "Load, augment, and sort setting visibility presets."},
    {"load_visibility_preset_from_file", load_visibility_preset_from_file, METH_VARARGS, "Load one setting visibility preset file with the native parser."},
    {"find_visibility_preset_by_id", find_visibility_preset_by_id, METH_VARARGS, "Return the visibility preset with the requested id."},
    {"find_visibility_preset_matching_settings", find_visibility_preset_matching_settings, METH_VARARGS, "Return the visibility preset matching a settings string."},
    {"visibility_preset_settings_string", visibility_preset_settings_string, METH_VARARGS, "Return a preset settings list as Cura's semicolon-delimited preference string."},
    {"create_network_discovery_state", create_network_discovery_state, METH_NOARGS, "Create native UM3 network discovery startup state."},
    {"request_network_discovery_start", request_network_discovery_start, METH_VARARGS, "Request deferred UM3 network discovery startup through the application event loop."},
    {"run_network_discovery_deferred_start", run_network_discovery_deferred_start, METH_VARARGS, "Run deferred UM3 network discovery startup once with native state tracking."},
    {"stop_network_discovery", stop_network_discovery, METH_VARARGS, "Stop UM3 network discovery and clear native startup state."},
    {"start_network_discovery_now", start_network_discovery_now, METH_VARARGS, "Start or restart UM3 network discovery immediately using native startup state."},
    {"zero_conf_client_start", zero_conf_client_start, METH_VARARGS, "Start ZeroConf local printer discovery in native code."},
    {"zero_conf_client_stop", zero_conf_client_stop, METH_VARARGS, "Stop ZeroConf local printer discovery in native code."},
    {"zero_conf_client_queue_service", zero_conf_client_queue_service, METH_VARARGS, "Queue a ZeroConf service change request in native code."},
    {"zero_conf_client_handle_on_service_changed_requests", zero_conf_client_handle_on_service_changed_requests, METH_VARARGS, "Handle queued ZeroConf service changes in native code."},
    {"zero_conf_client_on_service_changed", zero_conf_client_on_service_changed, METH_VARARGS, "Dispatch a ZeroConf service state change in native code."},
    {"zero_conf_client_on_service_added", zero_conf_client_on_service_added, METH_VARARGS, "Resolve and emit an added ZeroConf printer service in native code."},
    {"zero_conf_client_on_service_removed", zero_conf_client_on_service_removed, METH_VARARGS, "Emit a removed ZeroConf printer service in native code."},
    {"local_cluster_output_device_manager_start", local_cluster_output_device_manager_start, METH_VARARGS, "Start local UM3 cluster discovery orchestration in native code."},
    {"local_cluster_output_device_manager_stop", local_cluster_output_device_manager_stop, METH_VARARGS, "Stop local UM3 cluster discovery orchestration in native code."},
    {"local_cluster_output_device_manager_start_discovery", local_cluster_output_device_manager_start_discovery, METH_VARARGS, "Restart local UM3 cluster discovery orchestration in native code."},
    {"local_cluster_output_device_manager_add_manual_device", local_cluster_output_device_manager_add_manual_device, METH_VARARGS, "Add a manual local UM3 cluster in native code."},
    {"local_cluster_output_device_manager_remove_manual_device", local_cluster_output_device_manager_remove_manual_device, METH_VARARGS, "Remove a manual local UM3 cluster in native code."},
    {"local_cluster_output_device_manager_refresh_connections", local_cluster_output_device_manager_refresh_connections, METH_VARARGS, "Refresh local UM3 cluster connections in native code."},
    {"local_cluster_output_device_manager_get_discovered_devices", local_cluster_output_device_manager_get_discovered_devices, METH_VARARGS, "Return the current local UM3 discovered-device mapping in native code."},
    {"local_cluster_output_device_manager_get_stored_manual_addresses", local_cluster_output_device_manager_get_stored_manual_addresses, METH_VARARGS, "Load stored manual UM3 printer addresses in native code."},
    {"local_cluster_output_device_manager_store_manual_address", local_cluster_output_device_manager_store_manual_address, METH_VARARGS, "Store a manual UM3 printer address in native code."},
    {"local_cluster_output_device_manager_remove_stored_manual_address", local_cluster_output_device_manager_remove_stored_manual_address, METH_VARARGS, "Remove a stored manual UM3 printer address in native code."},
    {"local_cluster_output_device_manager_get_printer_type_identifiers", local_cluster_output_device_manager_get_printer_type_identifiers, METH_VARARGS, "Resolve UM3 printer BOM-number mappings in native code."},
    {"local_cluster_output_device_manager_on_device_discovered", local_cluster_output_device_manager_on_device_discovered, METH_VARARGS, "Handle local UM3 device discovery bookkeeping in native code."},
    {"local_cluster_output_device_manager_on_discovered_device_removed", local_cluster_output_device_manager_on_discovered_device_removed, METH_VARARGS, "Handle local UM3 device removal bookkeeping in native code."},
    {"local_cluster_output_device_manager_on_check_manual_device_response", local_cluster_output_device_manager_on_check_manual_device_response, METH_VARARGS, "Handle manual UM3 device verification responses in native code."},
    {"local_cluster_output_device_manager_associate_active_machine_with_printer_device", local_cluster_output_device_manager_associate_active_machine_with_printer_device, METH_VARARGS, "Associate the active machine with a local UM3 cluster in native code."},
    {"cloud_output_device_manager_start", cloud_output_device_manager_start, METH_VARARGS, "Start cloud UM3 discovery orchestration in native code."},
    {"cloud_output_device_manager_stop", cloud_output_device_manager_stop, METH_VARARGS, "Stop cloud UM3 discovery orchestration in native code."},
    {"cloud_output_device_manager_refresh_connections", cloud_output_device_manager_refresh_connections, METH_VARARGS, "Refresh cloud UM3 connections in native code."},
    {"cloud_output_device_manager_on_login_state_changed", cloud_output_device_manager_on_login_state_changed, METH_VARARGS, "Handle cloud UM3 login-state transitions in native code."},
    {"cloud_output_device_manager_get_remote_clusters", cloud_output_device_manager_get_remote_clusters, METH_VARARGS, "Request remote UM3 cloud clusters in native code."},
    {"cloud_output_device_manager_on_get_remote_clusters_finished", cloud_output_device_manager_on_get_remote_clusters_finished, METH_VARARGS, "Handle completed remote UM3 cloud-cluster sync in native code."},
    {"cloud_output_device_manager_on_get_remote_cluster_failed", cloud_output_device_manager_on_get_remote_cluster_failed, METH_VARARGS, "Handle failed remote UM3 cloud-cluster sync in native code."},
    {"cloud_output_device_manager_update_online_printers", cloud_output_device_manager_update_online_printers, METH_VARARGS, "Update UM3 cloud-printer online metadata in native code."},
    {"cloud_output_device_manager_devices_removed_from_account", cloud_output_device_manager_devices_removed_from_account, METH_VARARGS, "Handle UM3 cloud printers removed from account in native code."},
    {"cloud_output_device_manager_on_discovered_device_removed", cloud_output_device_manager_on_discovered_device_removed, METH_VARARGS, "Handle offline UM3 cloud-device removal in native code."},
    {"plugin_api_descriptor", plugin_api_descriptor, METH_NOARGS, "Return the native plugin API descriptor."},
    {"bridge_event", bridge_event, METH_VARARGS, "Bridge a native event to the Python/Qt thread boundary."},
    {"wrap_native_handle", wrap_native_handle, METH_VARARGS, "Return a native-backed compatibility wrapper handle."},
    {"compute_convex_hull_2d_for_node_from_stack", compute_convex_hull_2d_for_node_from_stack, METH_VARARGS, "Compute 2D convex hull with settings loaded from global_stack."},
    {"compute_convex_hull_2d_for_node", compute_convex_hull_2d_for_node, METH_VARARGS, "Compute 2D convex hull with offsets and adhesion margins for a scene node."},
    {"apply_offset_to_hull", apply_offset_to_hull, METH_VARARGS, "Apply shrinkage and horizontal expansion offsets to a hull array."},
    {"apply_adhesion_margin_to_hull", apply_adhesion_margin_to_hull, METH_VARARGS, "Apply adhesion margin to a hull array."},
    {"apply_adhesion_margin_to_hull_from_stack", apply_adhesion_margin_to_hull_from_stack, METH_VARARGS, "Apply adhesion margin using settings from global_stack."},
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
