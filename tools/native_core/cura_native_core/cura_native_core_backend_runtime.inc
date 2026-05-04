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
    const long long return_code = PyLong_AsLongLong(return_code_object);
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

