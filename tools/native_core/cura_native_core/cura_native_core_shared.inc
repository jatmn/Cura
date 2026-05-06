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

void destroy_process_layers_job_state(PyObject* capsule)
{
    void* pointer = PyCapsule_GetPointer(capsule, PROCESS_LAYERS_JOB_STATE_CAPSULE);
    if (pointer == nullptr)
    {
        PyErr_Clear();
        return;
    }

    auto* state = static_cast<ProcessLayersJobState*>(pointer);
    Py_XDECREF(state->build_plate_number);
    Py_XDECREF(state->progress_message);
    delete state;
}

void destroy_start_slice_job_state(PyObject* capsule)
{
    void* pointer = PyCapsule_GetPointer(capsule, START_SLICE_JOB_STATE_CAPSULE);
    if (pointer == nullptr)
    {
        PyErr_Clear();
        return;
    }

    auto* state = static_cast<StartSliceJobState*>(pointer);
    Py_XDECREF(state->scene);
    Py_XDECREF(state->slice_message);
    Py_XDECREF(state->build_plate_number);
    Py_XDECREF(state->associated_disabled_extruders);
    delete state;
}

NetworkDiscoveryState* get_network_discovery_state(PyObject* capsule)
{
    return static_cast<NetworkDiscoveryState*>(PyCapsule_GetPointer(capsule, NETWORK_DISCOVERY_STATE_CAPSULE));
}

ProcessLayersJobState* get_process_layers_job_state(PyObject* job)
{
    PyObject* capsule = PyObject_GetAttrString(job, "_native_process_layers_job_state");
    if (capsule == nullptr)
    {
        return nullptr;
    }

    ProcessLayersJobState* state = static_cast<ProcessLayersJobState*>(PyCapsule_GetPointer(capsule, PROCESS_LAYERS_JOB_STATE_CAPSULE));
    Py_DECREF(capsule);
    return state;
}

PyObject* get_process_layers_build_plate(PyObject* job)
{
    ProcessLayersJobState* state = get_process_layers_job_state(job);
    if (state == nullptr)
    {
        return nullptr;
    }
    return Py_NewRef(state->build_plate_number);
}

int set_process_layers_build_plate(PyObject* job, PyObject* build_plate_number)
{
    ProcessLayersJobState* state = get_process_layers_job_state(job);
    if (state == nullptr)
    {
        return -1;
    }

    PyObject* replacement = Py_NewRef(build_plate_number);
    if (replacement == nullptr)
    {
        return -1;
    }
    Py_SETREF(state->build_plate_number, replacement);
    return 0;
}

PyObject* get_process_layers_progress_message(PyObject* job)
{
    ProcessLayersJobState* state = get_process_layers_job_state(job);
    if (state == nullptr)
    {
        return nullptr;
    }
    return Py_NewRef(state->progress_message);
}

StartSliceJobState* get_start_slice_job_state(PyObject* job)
{
    PyObject* capsule = PyObject_GetAttrString(job, "_native_start_slice_job_state");
    if (capsule == nullptr)
    {
        PyErr_Clear();
        return nullptr;
    }

    StartSliceJobState* state = static_cast<StartSliceJobState*>(PyCapsule_GetPointer(capsule, START_SLICE_JOB_STATE_CAPSULE));
    Py_DECREF(capsule);
    return state;
}

PyObject* get_start_slice_job_scene(PyObject* job)
{
    StartSliceJobState* state = get_start_slice_job_state(job);
    if (state != nullptr)
    {
        return Py_NewRef(state->scene);
    }
    return PyObject_GetAttrString(job, "_scene");
}

PyObject* get_start_slice_job_slice_message(PyObject* job)
{
    StartSliceJobState* state = get_start_slice_job_state(job);
    if (state != nullptr)
    {
        return Py_NewRef(state->slice_message);
    }
    return PyObject_GetAttrString(job, "_slice_message");
}

PyObject* get_start_slice_job_build_plate(PyObject* job)
{
    StartSliceJobState* state = get_start_slice_job_state(job);
    if (state != nullptr)
    {
        return Py_NewRef(state->build_plate_number);
    }
    return PyObject_GetAttrString(job, "_build_plate_number");
}

int set_start_slice_job_build_plate(PyObject* job, PyObject* build_plate_number)
{
    StartSliceJobState* state = get_start_slice_job_state(job);
    if (state != nullptr)
    {
        PyObject* replacement = Py_NewRef(build_plate_number);
        if (replacement == nullptr)
        {
            return -1;
        }
        Py_SETREF(state->build_plate_number, replacement);
        return 0;
    }
    return PyObject_SetAttrString(job, "_build_plate_number", build_plate_number);
}

PyObject* get_start_slice_job_associated_disabled_extruders(PyObject* job)
{
    StartSliceJobState* state = get_start_slice_job_state(job);
    if (state != nullptr)
    {
        return Py_NewRef(state->associated_disabled_extruders);
    }
    return PyObject_GetAttrString(job, "_associated_disabled_extruders");
}

int set_start_slice_job_associated_disabled_extruders(PyObject* job, PyObject* associated_disabled_extruders)
{
    StartSliceJobState* state = get_start_slice_job_state(job);
    if (state != nullptr)
    {
        PyObject* replacement = Py_NewRef(associated_disabled_extruders);
        if (replacement == nullptr)
        {
            return -1;
        }
        Py_SETREF(state->associated_disabled_extruders, replacement);
        return 0;
    }
    return PyObject_SetAttrString(job, "_associated_disabled_extruders", associated_disabled_extruders);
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

PyObject* enter_profiler_measure(const char* label, PyObject* kwargs = nullptr)
{
    PyObject* profiler_module = PyImport_ImportModule("cura.PerformanceProfiler");
    if (profiler_module == nullptr)
    {
        return nullptr;
    }
    PyObject* measure = PyObject_GetAttrString(profiler_module, "measure");
    Py_DECREF(profiler_module);
    if (measure == nullptr)
    {
        return nullptr;
    }

    PyObject* label_object = PyUnicode_FromString(label);
    PyObject* measure_args = label_object != nullptr ? PyTuple_Pack(1, label_object) : nullptr;
    Py_XDECREF(label_object);
    PyObject* context_manager = measure_args != nullptr ? PyObject_Call(measure, measure_args, kwargs) : nullptr;
    Py_XDECREF(measure_args);
    Py_DECREF(measure);
    if (context_manager == nullptr)
    {
        return nullptr;
    }

    PyObject* enter_result = PyObject_CallMethod(context_manager, "__enter__", nullptr);
    if (enter_result == nullptr)
    {
        Py_DECREF(context_manager);
        return nullptr;
    }
    Py_DECREF(enter_result);
    return context_manager;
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

PyObject* import_module_with_fallback(const char* module_name)
{
    const char repo_prefix[] = "plugins.";
    bool is_repo_plugin_module = true;
    for (int prefix_index = 0; repo_prefix[prefix_index] != '\0'; ++prefix_index)
    {
        if (module_name[prefix_index] != repo_prefix[prefix_index])
        {
            is_repo_plugin_module = false;
            break;
        }
    }
    if (is_repo_plugin_module)
    {
        PyObject* module = PyImport_ImportModule(module_name + 8);
        if (module != nullptr)
        {
            return module;
        }
        if (!PyErr_ExceptionMatches(PyExc_ImportError))
        {
            return nullptr;
        }
        PyErr_Clear();
    }

    return PyImport_ImportModule(module_name);
}

PyObject* import_attr(const char* module_name, const char* attr_name)
{
    PyObject* module = import_module_with_fallback(module_name);
    if (module == nullptr)
    {
        return nullptr;
    }
    PyObject* attribute = PyObject_GetAttrString(module, attr_name);
    Py_DECREF(module);
    return attribute;
}

PyObject* import_attr_with_fallback(const char* primary_module_name, const char* fallback_module_name, const char* attr_name)
{
    PyObject* attribute = import_attr(primary_module_name, attr_name);
    if (attribute != nullptr)
    {
        return attribute;
    }
    if (!PyErr_ExceptionMatches(PyExc_ImportError))
    {
        return nullptr;
    }
    PyErr_Clear();

    return import_attr(fallback_module_name, attr_name);
}

PyObject* import_bundled_plugin_attr(const char* plugin_id, const char* attr_name)
{
    const std::string repo_module_name = std::string("plugins.") + plugin_id;
    return import_attr_with_fallback(plugin_id, repo_module_name.c_str(), attr_name);
}

PyObject* import_bundled_plugin_attr(const char* plugin_id, const char* submodule_path, const char* attr_name)
{
    const std::string module_name = std::string(plugin_id) + "." + submodule_path;
    const std::string repo_module_name = std::string("plugins.") + module_name;
    return import_attr_with_fallback(module_name.c_str(), repo_module_name.c_str(), attr_name);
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

int call_logger_log_exception(const char* level, const char* message)
{
    PyObject* type = nullptr;
    PyObject* value = nullptr;
    PyObject* traceback = nullptr;
    PyErr_Fetch(&type, &value, &traceback);
    PyErr_NormalizeException(&type, &value, &traceback);

    const std::string prefix = std::string("Exception: ") + message;
    if (call_logger_log(level, prefix.c_str()) != 0)
    {
        Py_XDECREF(type);
        Py_XDECREF(value);
        Py_XDECREF(traceback);
        return -1;
    }

    PyObject* traceback_module = PyImport_ImportModule("traceback");
    PyObject* formatted = traceback_module != nullptr
        ? PyObject_CallMethod(traceback_module, "format_exception", "OOO", type != nullptr ? type : Py_None, value != nullptr ? value : Py_None, traceback != nullptr ? traceback : Py_None)
        : nullptr;
    Py_XDECREF(traceback_module);
    if (formatted == nullptr)
    {
        Py_XDECREF(type);
        Py_XDECREF(value);
        Py_XDECREF(traceback);
        return -1;
    }

    PyObject* separator = PyUnicode_FromString("");
    PyObject* text = separator != nullptr ? PyUnicode_Join(separator, formatted) : nullptr;
    Py_XDECREF(separator);
    Py_DECREF(formatted);
    PyObject* lines = text != nullptr ? PyObject_CallMethod(text, "splitlines", nullptr) : nullptr;
    Py_XDECREF(text);
    if (lines == nullptr)
    {
        Py_XDECREF(type);
        Py_XDECREF(value);
        Py_XDECREF(traceback);
        return -1;
    }

    PyObject* line = nullptr;
    PyObject* iterator = PyObject_GetIter(lines);
    Py_DECREF(lines);
    if (iterator == nullptr)
    {
        Py_XDECREF(type);
        Py_XDECREF(value);
        Py_XDECREF(traceback);
        return -1;
    }
    while ((line = PyIter_Next(iterator)) != nullptr)
    {
        const int log_result = call_logger_log(level, "%s", line);
        Py_DECREF(line);
        if (log_result != 0)
        {
            Py_DECREF(iterator);
            Py_XDECREF(type);
            Py_XDECREF(value);
            Py_XDECREF(traceback);
            return -1;
        }
    }
    Py_DECREF(iterator);
    if (PyErr_Occurred())
    {
        Py_XDECREF(type);
        Py_XDECREF(value);
        Py_XDECREF(traceback);
        return -1;
    }

    Py_XDECREF(type);
    Py_XDECREF(value);
    Py_XDECREF(traceback);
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
    PyObject* progress_message = get_process_layers_progress_message(job);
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
    PyObject* progress_message = get_process_layers_progress_message(job);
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
    PyObject* progress_message = get_process_layers_progress_message(job);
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
    ProcessLayersJobState* state = get_process_layers_job_state(job);
    if (state == nullptr)
    {
        return -1;
    }
    *abort_requested = state->abort_requested;
    return 0;
}

