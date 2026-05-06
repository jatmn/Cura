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

PyObject* um3_output_device_plugin_initialize(PyObject*, PyObject* args)
{
    PyObject* plugin = nullptr;
    if (!PyArg_ParseTuple(args, "O:um3_output_device_plugin_initialize", &plugin))
    {
        return nullptr;
    }

    PyObject* plugin_module = import_module_with_fallback("plugins.UM3NetworkPrinting.src.UM3OutputDevicePlugin");
    if (plugin_module == nullptr)
    {
        return nullptr;
    }

    PyObject* local_manager_type = PyObject_GetAttrString(plugin_module, "LocalClusterOutputDeviceManager");
    PyObject* cloud_manager_type = local_manager_type != nullptr ? PyObject_GetAttrString(plugin_module, "CloudOutputDeviceManager") : nullptr;
    PyObject* cura_application_type = cloud_manager_type != nullptr ? PyObject_GetAttrString(plugin_module, "CuraApplication") : nullptr;
    Py_DECREF(plugin_module);
    if (local_manager_type == nullptr || cloud_manager_type == nullptr || cura_application_type == nullptr)
    {
        Py_XDECREF(cura_application_type);
        Py_XDECREF(cloud_manager_type);
        Py_XDECREF(local_manager_type);
        return nullptr;
    }

    PyObject* local_manager = PyObject_CallNoArgs(local_manager_type);
    PyObject* cloud_manager = local_manager != nullptr ? PyObject_CallNoArgs(cloud_manager_type) : nullptr;
    Py_DECREF(cloud_manager_type);
    Py_DECREF(local_manager_type);
    if (local_manager == nullptr || cloud_manager == nullptr)
    {
        Py_DECREF(cura_application_type);
        Py_XDECREF(cloud_manager);
        Py_XDECREF(local_manager);
        return nullptr;
    }

    PyObject* native_state = create_network_discovery_state(nullptr, nullptr);
    if (native_state == nullptr)
    {
        Py_DECREF(cura_application_type);
        Py_DECREF(cloud_manager);
        Py_DECREF(local_manager);
        return nullptr;
    }

    if (PyObject_SetAttrString(plugin, "_network_output_device_manager", local_manager) < 0 ||
        PyObject_SetAttrString(plugin, "_cloud_output_device_manager", cloud_manager) < 0 ||
        PyObject_SetAttrString(plugin, "_native_discovery_state", native_state) < 0)
    {
        Py_DECREF(cura_application_type);
        Py_DECREF(native_state);
        Py_DECREF(cloud_manager);
        Py_DECREF(local_manager);
        return nullptr;
    }
    Py_DECREF(native_state);

    PyObject* local_signal = PyObject_GetAttrString(local_manager, "discoveredDevicesChanged");
    PyObject* discovered_devices_changed = local_signal != nullptr ? PyObject_GetAttrString(plugin, "discoveredDevicesChanged") : nullptr;
    PyObject* connect_signal = discovered_devices_changed != nullptr ? PyObject_CallMethod(local_signal, "connect", "O", discovered_devices_changed) : nullptr;
    Py_XDECREF(discovered_devices_changed);
    Py_XDECREF(local_signal);
    if (connect_signal == nullptr)
    {
        Py_DECREF(cura_application_type);
        Py_DECREF(cloud_manager);
        Py_DECREF(local_manager);
        return nullptr;
    }
    Py_DECREF(connect_signal);

    PyObject* application = PyObject_CallMethod(cura_application_type, "getInstance", nullptr);
    Py_DECREF(cura_application_type);
    if (application == nullptr)
    {
        Py_DECREF(cloud_manager);
        Py_DECREF(local_manager);
        return nullptr;
    }

    PyObject* global_stack_changed = PyObject_GetAttrString(application, "globalContainerStackChanged");
    PyObject* refresh_connections = global_stack_changed != nullptr ? PyObject_GetAttrString(plugin, "refreshConnections") : nullptr;
    PyObject* connect_refresh = refresh_connections != nullptr ? PyObject_CallMethod(global_stack_changed, "connect", "O", refresh_connections) : nullptr;
    Py_XDECREF(refresh_connections);
    Py_XDECREF(global_stack_changed);
    Py_DECREF(application);
    Py_DECREF(cloud_manager);
    Py_DECREF(local_manager);
    if (connect_refresh == nullptr)
    {
        return nullptr;
    }
    Py_DECREF(connect_refresh);
    Py_RETURN_NONE;
}

PyObject* um3_output_device_plugin_can_add_manual_device(PyObject*, PyObject* args)
{
    PyObject* plugin = nullptr;
    PyObject* address = Py_None;
    if (!PyArg_ParseTuple(args, "O|O:um3_output_device_plugin_can_add_manual_device", &plugin, &address))
    {
        return nullptr;
    }

    PyObject* manager_module = PyImport_ImportModule("UM.OutputDevice.OutputDeviceManager");
    PyObject* attempt_type = manager_module != nullptr ? PyObject_GetAttrString(manager_module, "ManualDeviceAdditionAttempt") : nullptr;
    PyObject* priority = attempt_type != nullptr ? PyObject_GetAttrString(attempt_type, "PRIORITY") : nullptr;
    Py_XDECREF(attempt_type);
    Py_XDECREF(manager_module);
    if (priority == nullptr)
    {
        return nullptr;
    }
    return priority;
}

PyObject* um3_output_device_plugin_start(PyObject*, PyObject* args)
{
    PyObject* plugin = nullptr;
    if (!PyArg_ParseTuple(args, "O:um3_output_device_plugin_start", &plugin))
    {
        return nullptr;
    }

    PyObject* plugin_module = import_module_with_fallback("plugins.UM3NetworkPrinting.src.UM3OutputDevicePlugin");
    PyObject* cura_application_type = plugin_module != nullptr ? PyObject_GetAttrString(plugin_module, "CuraApplication") : nullptr;
    Py_XDECREF(plugin_module);
    PyObject* application = cura_application_type != nullptr ? PyObject_CallMethod(cura_application_type, "getInstance", nullptr) : nullptr;
    Py_XDECREF(cura_application_type);
    PyObject* state = application != nullptr ? PyObject_GetAttrString(plugin, "_native_discovery_state") : nullptr;
    PyObject* callback = state != nullptr ? PyObject_GetAttrString(plugin, "_startDiscoveryAfterStartup") : nullptr;
    if (application == nullptr || state == nullptr || callback == nullptr)
    {
        Py_XDECREF(callback);
        Py_XDECREF(state);
        Py_XDECREF(application);
        return nullptr;
    }

    PyObject* helper_args = PyTuple_Pack(3, state, application, callback);
    Py_DECREF(callback);
    Py_DECREF(state);
    Py_DECREF(application);
    if (helper_args == nullptr)
    {
        return nullptr;
    }
    PyObject* result = request_network_discovery_start(nullptr, helper_args);
    Py_DECREF(helper_args);
    return result;
}

PyObject* um3_output_device_plugin_run_deferred_start(PyObject*, PyObject* args)
{
    PyObject* plugin = nullptr;
    if (!PyArg_ParseTuple(args, "O:um3_output_device_plugin_run_deferred_start", &plugin))
    {
        return nullptr;
    }

    PyObject* state = PyObject_GetAttrString(plugin, "_native_discovery_state");
    PyObject* local_manager = state != nullptr ? PyObject_GetAttrString(plugin, "_network_output_device_manager") : nullptr;
    PyObject* cloud_manager = local_manager != nullptr ? PyObject_GetAttrString(plugin, "_cloud_output_device_manager") : nullptr;
    PyObject* local_start = local_manager != nullptr ? PyObject_GetAttrString(local_manager, "start") : nullptr;
    PyObject* cloud_start = cloud_manager != nullptr ? PyObject_GetAttrString(cloud_manager, "start") : nullptr;
    if (state == nullptr || local_start == nullptr || cloud_start == nullptr)
    {
        Py_XDECREF(cloud_start);
        Py_XDECREF(local_start);
        Py_XDECREF(cloud_manager);
        Py_XDECREF(local_manager);
        Py_XDECREF(state);
        return nullptr;
    }

    PyObject* helper_args = PyTuple_Pack(3, state, local_start, cloud_start);
    Py_DECREF(cloud_start);
    Py_DECREF(local_start);
    Py_DECREF(cloud_manager);
    Py_DECREF(local_manager);
    Py_DECREF(state);
    if (helper_args == nullptr)
    {
        return nullptr;
    }
    PyObject* result = run_network_discovery_deferred_start(nullptr, helper_args);
    Py_DECREF(helper_args);
    return result;
}

PyObject* um3_output_device_plugin_stop(PyObject*, PyObject* args)
{
    PyObject* plugin = nullptr;
    if (!PyArg_ParseTuple(args, "O:um3_output_device_plugin_stop", &plugin))
    {
        return nullptr;
    }

    PyObject* state = PyObject_GetAttrString(plugin, "_native_discovery_state");
    PyObject* local_manager = state != nullptr ? PyObject_GetAttrString(plugin, "_network_output_device_manager") : nullptr;
    PyObject* cloud_manager = local_manager != nullptr ? PyObject_GetAttrString(plugin, "_cloud_output_device_manager") : nullptr;
    PyObject* local_stop = local_manager != nullptr ? PyObject_GetAttrString(local_manager, "stop") : nullptr;
    PyObject* cloud_stop = cloud_manager != nullptr ? PyObject_GetAttrString(cloud_manager, "stop") : nullptr;
    if (state == nullptr || local_stop == nullptr || cloud_stop == nullptr)
    {
        Py_XDECREF(cloud_stop);
        Py_XDECREF(local_stop);
        Py_XDECREF(cloud_manager);
        Py_XDECREF(local_manager);
        Py_XDECREF(state);
        return nullptr;
    }

    PyObject* helper_args = PyTuple_Pack(3, state, local_stop, cloud_stop);
    Py_DECREF(cloud_stop);
    Py_DECREF(local_stop);
    Py_DECREF(cloud_manager);
    Py_DECREF(local_manager);
    Py_DECREF(state);
    if (helper_args == nullptr)
    {
        return nullptr;
    }
    PyObject* result = stop_network_discovery(nullptr, helper_args);
    Py_DECREF(helper_args);
    return result;
}

PyObject* um3_output_device_plugin_start_discovery(PyObject*, PyObject* args)
{
    PyObject* plugin = nullptr;
    if (!PyArg_ParseTuple(args, "O:um3_output_device_plugin_start_discovery", &plugin))
    {
        return nullptr;
    }

    PyObject* state = PyObject_GetAttrString(plugin, "_native_discovery_state");
    PyObject* local_manager = state != nullptr ? PyObject_GetAttrString(plugin, "_network_output_device_manager") : nullptr;
    PyObject* cloud_manager = local_manager != nullptr ? PyObject_GetAttrString(plugin, "_cloud_output_device_manager") : nullptr;
    PyObject* local_start_discovery = local_manager != nullptr ? PyObject_GetAttrString(local_manager, "startDiscovery") : nullptr;
    PyObject* local_start = local_manager != nullptr ? PyObject_GetAttrString(local_manager, "start") : nullptr;
    PyObject* cloud_start = cloud_manager != nullptr ? PyObject_GetAttrString(cloud_manager, "start") : nullptr;
    if (state == nullptr || local_start_discovery == nullptr || local_start == nullptr || cloud_start == nullptr)
    {
        Py_XDECREF(cloud_start);
        Py_XDECREF(local_start);
        Py_XDECREF(local_start_discovery);
        Py_XDECREF(cloud_manager);
        Py_XDECREF(local_manager);
        Py_XDECREF(state);
        return nullptr;
    }

    PyObject* helper_args = PyTuple_Pack(4, state, local_start_discovery, local_start, cloud_start);
    Py_DECREF(cloud_start);
    Py_DECREF(local_start);
    Py_DECREF(local_start_discovery);
    Py_DECREF(cloud_manager);
    Py_DECREF(local_manager);
    Py_DECREF(state);
    if (helper_args == nullptr)
    {
        return nullptr;
    }
    PyObject* result = start_network_discovery_now(nullptr, helper_args);
    Py_DECREF(helper_args);
    return result;
}

PyObject* um3_output_device_plugin_refresh_connections(PyObject*, PyObject* args)
{
    PyObject* plugin = nullptr;
    if (!PyArg_ParseTuple(args, "O:um3_output_device_plugin_refresh_connections", &plugin))
    {
        return nullptr;
    }

    PyObject* local_manager = PyObject_GetAttrString(plugin, "_network_output_device_manager");
    PyObject* cloud_manager = local_manager != nullptr ? PyObject_GetAttrString(plugin, "_cloud_output_device_manager") : nullptr;
    PyObject* local_result = local_manager != nullptr ? PyObject_CallMethod(local_manager, "refreshConnections", nullptr) : nullptr;
    PyObject* cloud_result = cloud_manager != nullptr ? PyObject_CallMethod(cloud_manager, "refreshConnections", nullptr) : nullptr;
    Py_XDECREF(cloud_manager);
    Py_XDECREF(local_manager);
    if (local_result == nullptr || cloud_result == nullptr)
    {
        Py_XDECREF(cloud_result);
        Py_XDECREF(local_result);
        return nullptr;
    }
    Py_DECREF(cloud_result);
    Py_DECREF(local_result);
    Py_RETURN_NONE;
}

PyObject* um3_output_device_plugin_add_manual_device(PyObject*, PyObject* args)
{
    PyObject* plugin = nullptr;
    PyObject* address = nullptr;
    PyObject* callback = Py_None;
    if (!PyArg_ParseTuple(args, "OO|O:um3_output_device_plugin_add_manual_device", &plugin, &address, &callback))
    {
        return nullptr;
    }

    PyObject* local_manager = PyObject_GetAttrString(plugin, "_network_output_device_manager");
    PyObject* result = nullptr;
    if (local_manager != nullptr)
    {
        result = callback == Py_None
            ? PyObject_CallMethod(local_manager, "addManualDevice", "O", address)
            : PyObject_CallMethod(local_manager, "addManualDevice", "OO", address, callback);
    }
    Py_XDECREF(local_manager);
    if (result == nullptr)
    {
        return nullptr;
    }
    Py_DECREF(result);
    Py_RETURN_NONE;
}

PyObject* um3_output_device_plugin_remove_manual_device(PyObject*, PyObject* args)
{
    PyObject* plugin = nullptr;
    PyObject* key = nullptr;
    PyObject* address = Py_None;
    if (!PyArg_ParseTuple(args, "OO|O:um3_output_device_plugin_remove_manual_device", &plugin, &key, &address))
    {
        return nullptr;
    }

    PyObject* local_manager = PyObject_GetAttrString(plugin, "_network_output_device_manager");
    PyObject* result = nullptr;
    if (local_manager != nullptr)
    {
        result = address == Py_None
            ? PyObject_CallMethod(local_manager, "removeManualDevice", "O", key)
            : PyObject_CallMethod(local_manager, "removeManualDevice", "OO", key, address);
    }
    Py_XDECREF(local_manager);
    if (result == nullptr)
    {
        return nullptr;
    }
    Py_DECREF(result);
    Py_RETURN_NONE;
}

PyObject* um3_output_device_plugin_get_discovered_devices(PyObject*, PyObject* args)
{
    PyObject* plugin = nullptr;
    if (!PyArg_ParseTuple(args, "O:um3_output_device_plugin_get_discovered_devices", &plugin))
    {
        return nullptr;
    }

    PyObject* local_manager = PyObject_GetAttrString(plugin, "_network_output_device_manager");
    if (local_manager == nullptr)
    {
        return nullptr;
    }
    PyObject* result = PyObject_CallMethod(local_manager, "getDiscoveredDevices", nullptr);
    Py_DECREF(local_manager);
    return result;
}

PyObject* um3_output_device_plugin_associate_active_machine_with_printer_device(PyObject*, PyObject* args)
{
    PyObject* plugin = nullptr;
    PyObject* device = nullptr;
    if (!PyArg_ParseTuple(args, "OO:um3_output_device_plugin_associate_active_machine_with_printer_device", &plugin, &device))
    {
        return nullptr;
    }

    PyObject* local_manager = PyObject_GetAttrString(plugin, "_network_output_device_manager");
    if (local_manager == nullptr)
    {
        return nullptr;
    }
    PyObject* result = PyObject_CallMethod(local_manager, "associateActiveMachineWithPrinterDevice", "O", device);
    Py_DECREF(local_manager);
    if (result == nullptr)
    {
        return nullptr;
    }
    Py_DECREF(result);
    Py_RETURN_NONE;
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
    PyObject* put_method = PyObject_GetAttrString(request_queue, "put");
    PyObject* put_args = item != nullptr ? PyTuple_Pack(1, item) : nullptr;
    PyObject* put_result = (put_method != nullptr && put_args != nullptr) ? PyObject_CallObject(put_method, put_args) : nullptr;
    PyObject* set_result = request_event != nullptr ? PyObject_CallMethod(request_event, "set", nullptr) : nullptr;
    Py_XDECREF(item);
    Py_XDECREF(put_method);
    Py_XDECREF(put_args);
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
            PyObject* put_method = PyObject_GetAttrString(request_queue, "put");
            PyObject* put_args = PyTuple_Pack(1, request);
            PyObject* put_result = (put_method != nullptr && put_args != nullptr) ? PyObject_CallObject(put_method, put_args) : nullptr;
            Py_XDECREF(put_method);
            Py_XDECREF(put_args);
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

PyObject* cloud_output_device_manager_ensure_removed_printers_callback(PyObject* manager);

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

    PyObject* removed_message_class = import_attr("plugins.UM3NetworkPrinting.src.Messages.RemovedPrintersMessage", "RemovedPrintersMessage");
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
    PyObject* callback = cloud_output_device_manager_ensure_removed_printers_callback(manager);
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

PyObject* cloud_output_device_manager_ensure_removed_printers_callback(PyObject* manager)
{
    PyObject* callback = PyObject_GetAttrString(manager, "_removed_printers_message_callback");
    if (callback != nullptr && callback != Py_None)
    {
        return callback;
    }
    if (callback == nullptr)
    {
        PyErr_Clear();
    }
    Py_XDECREF(callback);

    PyObject* partial = import_attr("functools", "partial");
    PyObject* native_module = import_attr("cura.Native", "_cura_native_core");
    PyObject* callback_function = native_module != nullptr
        ? PyObject_GetAttrString(native_module, "cloud_output_device_manager_on_removed_printers_message_action_triggered")
        : nullptr;
    Py_XDECREF(native_module);
    PyObject* created = (partial != nullptr && callback_function != nullptr)
        ? PyObject_CallFunctionObjArgs(partial, callback_function, manager, nullptr)
        : nullptr;
    Py_XDECREF(callback_function);
    Py_XDECREF(partial);
    if (created == nullptr)
    {
        return nullptr;
    }
    if (PyObject_SetAttrString(manager, "_removed_printers_message_callback", created) != 0)
    {
        Py_DECREF(created);
        return nullptr;
    }
    return created;
}

int cloud_output_device_manager_set_output_device_metadata_impl(PyObject* manager, PyObject* device, PyObject* machine)
{
    PyObject* device_name = PyObject_GetAttrString(device, "name");
    PyObject* device_key = PyObject_GetAttrString(device, "key");
    PyObject* cluster_data = PyObject_GetAttrString(device, "clusterData");
    PyObject* host_guid = cluster_data != nullptr ? PyObject_GetAttrString(cluster_data, "host_guid") : nullptr;
    PyObject* cluster_size = PyObject_GetAttrString(device, "clusterSize");
    PyObject* connection_type = PyObject_GetAttrString(device, "connectionType");
    PyObject* connection_type_value = connection_type != nullptr ? PyObject_GetAttrString(connection_type, "value") : nullptr;
    PyObject* set_name_result = device_name != nullptr ? PyObject_CallMethod(machine, "setName", "O", device_name) : nullptr;
    PyObject* set_cluster_result = (device_key != nullptr) ? PyObject_CallMethod(machine, "setMetaDataEntry", "sO", "um_cloud_cluster_id", device_key) : nullptr;
    PyObject* set_host_guid_result = (host_guid != nullptr) ? PyObject_CallMethod(machine, "setMetaDataEntry", "sO", "host_guid", host_guid) : nullptr;
    PyObject* set_group_name_result = (device_name != nullptr) ? PyObject_CallMethod(machine, "setMetaDataEntry", "sO", "group_name", device_name) : nullptr;
    PyObject* set_group_size_result = (cluster_size != nullptr) ? PyObject_CallMethod(machine, "setMetaDataEntry", "sO", "group_size", cluster_size) : nullptr;
    if (device_name == nullptr || device_key == nullptr || cluster_data == nullptr || host_guid == nullptr || cluster_size == nullptr ||
        connection_type == nullptr || connection_type_value == nullptr || set_name_result == nullptr || set_cluster_result == nullptr ||
        set_host_guid_result == nullptr || set_group_name_result == nullptr || set_group_size_result == nullptr)
    {
        Py_XDECREF(device_name);
        Py_XDECREF(device_key);
        Py_XDECREF(cluster_data);
        Py_XDECREF(host_guid);
        Py_XDECREF(cluster_size);
        Py_XDECREF(connection_type);
        Py_XDECREF(connection_type_value);
        Py_XDECREF(set_name_result);
        Py_XDECREF(set_cluster_result);
        Py_XDECREF(set_host_guid_result);
        Py_XDECREF(set_group_name_result);
        Py_XDECREF(set_group_size_result);
        return -1;
    }
    Py_DECREF(set_name_result);
    Py_DECREF(set_cluster_result);
    Py_DECREF(set_host_guid_result);
    Py_DECREF(set_group_name_result);
    Py_DECREF(set_group_size_result);

    PyObject* catalog = PyObject_GetAttrString(manager, "i18n_catalog");
    PyObject* digital_factory_text = catalog != nullptr ? PyObject_CallMethod(catalog, "i18nc", "ss", "info:name", "Ultimaker Digital Factory") : nullptr;
    const std::string device_name_text = as_string(device_name);
    const std::string digital_factory_link = "<a href='https://digitalfactory.ultimaker.com?utm_source=cura&utm_medium=software&"
                                             "utm_campaign=change-account-remove-printer'>" +
                                             as_string(digital_factory_text) + "</a>";
    PyObject* removal_warning_part_1 = catalog != nullptr
        ? PyObject_CallMethod(catalog, "i18nc", "ss",
                              "@message {printer_name} is replaced with the name of the printer",
                              "{printer_name} will be removed until the next account sync.")
        : nullptr;
    PyObject* removal_warning_part_2 = catalog != nullptr
        ? PyObject_CallMethod(catalog, "i18nc", "ss",
                              "@message {printer_name} is replaced with the name of the printer",
                              "To remove {printer_name} permanently, visit {digital_factory_link}")
        : nullptr;
    PyObject* removal_warning_part_3 = catalog != nullptr
        ? PyObject_CallMethod(catalog, "i18nc", "ss",
                              "@message {printer_name} is replaced with the name of the printer",
                              "Are you sure you want to remove {printer_name} temporarily?")
        : nullptr;
    if (catalog == nullptr || digital_factory_text == nullptr || removal_warning_part_1 == nullptr || removal_warning_part_2 == nullptr ||
        removal_warning_part_3 == nullptr)
    {
        Py_XDECREF(device_name);
        Py_XDECREF(device_key);
        Py_XDECREF(cluster_data);
        Py_XDECREF(host_guid);
        Py_XDECREF(cluster_size);
        Py_XDECREF(connection_type);
        Py_XDECREF(connection_type_value);
        Py_XDECREF(catalog);
        Py_XDECREF(digital_factory_text);
        Py_XDECREF(removal_warning_part_1);
        Py_XDECREF(removal_warning_part_2);
        Py_XDECREF(removal_warning_part_3);
        return -1;
    }
    Py_DECREF(catalog);
    Py_DECREF(digital_factory_text);
    auto replace_token = [](std::string text, const std::string& token, const std::string& value) {
        size_t pos = 0;
        while ((pos = text.find(token, pos)) != std::string::npos)
        {
            text.replace(pos, token.size(), value);
            pos += value.size();
        }
        return text;
    };
    std::string formatted_part_1_text = replace_token(as_string(removal_warning_part_1), "{printer_name}", device_name_text);
    std::string formatted_part_2_text = replace_token(as_string(removal_warning_part_2), "{printer_name}", device_name_text);
    formatted_part_2_text = replace_token(formatted_part_2_text, "{digital_factory_link}", digital_factory_link);
    std::string formatted_part_3_text = replace_token(as_string(removal_warning_part_3), "{printer_name}", device_name_text);
    Py_DECREF(removal_warning_part_1);
    Py_DECREF(removal_warning_part_2);
    Py_DECREF(removal_warning_part_3);
    PyObject* removal_warning = PyUnicode_FromString(
        (formatted_part_1_text + "<br>" + formatted_part_2_text + "<br><br>" + formatted_part_3_text).c_str());
    if (removal_warning == nullptr)
    {
        Py_DECREF(device_name);
        Py_DECREF(device_key);
        Py_DECREF(cluster_data);
        Py_DECREF(host_guid);
        Py_DECREF(cluster_size);
        Py_DECREF(connection_type);
        Py_DECREF(connection_type_value);
        return -1;
    }

    PyObject* set_warning_result = PyObject_CallMethod(machine, "setMetaDataEntry", "sO", "removal_warning", removal_warning);
    Py_DECREF(removal_warning);
    PyObject* add_connection_type_result = PyObject_CallMethod(machine, "addConfiguredConnectionType", "O", connection_type_value);
    Py_DECREF(device_name);
    Py_DECREF(device_key);
    Py_DECREF(cluster_data);
    Py_DECREF(host_guid);
    Py_DECREF(cluster_size);
    Py_DECREF(connection_type);
    Py_DECREF(connection_type_value);
    if (set_warning_result == nullptr || add_connection_type_result == nullptr)
    {
        Py_XDECREF(set_warning_result);
        Py_XDECREF(add_connection_type_result);
        return -1;
    }
    Py_DECREF(set_warning_result);
    Py_DECREF(add_connection_type_result);
    return 0;
}

int cloud_output_device_manager_connect_to_output_device_impl(PyObject* manager, PyObject* device, PyObject* machine)
{
    if (cloud_output_device_manager_set_output_device_metadata_impl(manager, device, machine) != 0)
    {
        return -1;
    }

    PyObject* is_connected_result = PyObject_CallMethod(device, "isConnected", nullptr);
    const int is_connected = is_connected_result != nullptr ? PyObject_IsTrue(is_connected_result) : -1;
    Py_XDECREF(is_connected_result);
    if (is_connected < 0)
    {
        return -1;
    }
    if (is_connected == 0)
    {
        PyObject* connect_result = PyObject_CallMethod(device, "connect", nullptr);
        if (connect_result == nullptr)
        {
            return -1;
        }
        Py_DECREF(connect_result);
    }

    PyObject* application = cloud_output_device_manager_get_application_instance();
    PyObject* output_device_manager = application != nullptr ? PyObject_CallMethod(application, "getOutputDeviceManager", nullptr) : nullptr;
    PyObject* output_device_ids = output_device_manager != nullptr ? PyObject_CallMethod(output_device_manager, "getOutputDeviceIds", nullptr) : nullptr;
    PyObject* device_key = PyObject_GetAttrString(device, "key");
    const int contains = (output_device_ids != nullptr && device_key != nullptr) ? PySequence_Contains(output_device_ids, device_key) : -1;
    Py_XDECREF(application);
    if (output_device_manager == nullptr || output_device_ids == nullptr || device_key == nullptr || contains < 0)
    {
        Py_XDECREF(output_device_manager);
        Py_XDECREF(output_device_ids);
        Py_XDECREF(device_key);
        return -1;
    }
    if (contains == 0)
    {
        PyObject* add_result = PyObject_CallMethod(output_device_manager, "addOutputDevice", "O", device);
        if (add_result == nullptr)
        {
            Py_DECREF(output_device_manager);
            Py_DECREF(output_device_ids);
            Py_DECREF(device_key);
            return -1;
        }
        Py_DECREF(add_result);
    }
    Py_DECREF(output_device_manager);
    Py_DECREF(output_device_ids);
    Py_DECREF(device_key);
    return 0;
}

int cloud_output_device_manager_connect_to_abstract_output_device_impl(PyObject* device, PyObject* machine)
{
    PyObject* machine_id = PyObject_GetAttrString(machine, "id");
    const std::string machine_id_text = machine_id != nullptr ? as_string(machine_id) : "";
    Py_XDECREF(machine_id);
    std::string log_message = "Attempting to connect to abstract machine " + machine_id_text;
    if (call_logger_log("d", log_message.c_str()) != 0)
    {
        return -1;
    }

    PyObject* is_connected_result = PyObject_CallMethod(device, "isConnected", nullptr);
    const int is_connected = is_connected_result != nullptr ? PyObject_IsTrue(is_connected_result) : -1;
    Py_XDECREF(is_connected_result);
    if (is_connected < 0)
    {
        return -1;
    }
    if (is_connected == 0)
    {
        PyObject* connect_result = PyObject_CallMethod(device, "connect", nullptr);
        if (connect_result == nullptr)
        {
            return -1;
        }
        Py_DECREF(connect_result);
    }

    PyObject* connection_type = PyObject_GetAttrString(device, "connectionType");
    PyObject* connection_type_value = connection_type != nullptr ? PyObject_GetAttrString(connection_type, "value") : nullptr;
    PyObject* add_connection_type_result = connection_type_value != nullptr ? PyObject_CallMethod(machine, "addConfiguredConnectionType", "O", connection_type_value) : nullptr;
    Py_XDECREF(connection_type);
    Py_XDECREF(connection_type_value);
    if (add_connection_type_result == nullptr)
    {
        return -1;
    }
    Py_DECREF(add_connection_type_result);

    PyObject* application = cloud_output_device_manager_get_application_instance();
    PyObject* output_device_manager = application != nullptr ? PyObject_CallMethod(application, "getOutputDeviceManager", nullptr) : nullptr;
    PyObject* output_device_ids = output_device_manager != nullptr ? PyObject_CallMethod(output_device_manager, "getOutputDeviceIds", nullptr) : nullptr;
    PyObject* device_key = PyObject_GetAttrString(device, "key");
    const int contains = (output_device_ids != nullptr && device_key != nullptr) ? PySequence_Contains(output_device_ids, device_key) : -1;
    Py_XDECREF(application);
    if (output_device_manager == nullptr || output_device_ids == nullptr || device_key == nullptr || contains < 0)
    {
        Py_XDECREF(output_device_manager);
        Py_XDECREF(output_device_ids);
        Py_XDECREF(device_key);
        return -1;
    }
    if (contains == 0)
    {
        PyObject* add_result = PyObject_CallMethod(output_device_manager, "addOutputDevice", "O", device);
        if (add_result == nullptr)
        {
            Py_DECREF(output_device_manager);
            Py_DECREF(output_device_ids);
            Py_DECREF(device_key);
            return -1;
        }
        Py_DECREF(add_result);
    }
    Py_DECREF(output_device_manager);
    Py_DECREF(output_device_ids);
    Py_DECREF(device_key);
    return 0;
}

int cloud_output_device_manager_update_outdated_machine_impl(PyObject* manager, PyObject* outdated_machine, PyObject* new_cloud_output_device)
{
    PyObject* old_cluster_id = PyObject_CallMethod(outdated_machine, "getMetaDataEntry", "s", "um_cloud_cluster_id");
    PyObject* new_device_key = PyObject_GetAttrString(new_cloud_output_device, "key");
    PyObject* set_cluster_result = new_device_key != nullptr ? PyObject_CallMethod(outdated_machine, "setMetaDataEntry", "sO", "um_cloud_cluster_id", new_device_key) : nullptr;
    PyObject* set_linked_result = PyObject_CallMethod(outdated_machine, "setMetaDataEntry", "sO", "um_linked_to_account", Py_True);
    PyObject* um_cloud_printers = PyObject_GetAttrString(manager, "_um_cloud_printers");
    PyObject* migrated_machine = (um_cloud_printers != nullptr && old_cluster_id != nullptr) ? PyObject_CallMethod(um_cloud_printers, "pop", "O", old_cluster_id) : nullptr;
    if (old_cluster_id == nullptr || new_device_key == nullptr || set_cluster_result == nullptr || set_linked_result == nullptr ||
        um_cloud_printers == nullptr || migrated_machine == nullptr || PyObject_SetItem(um_cloud_printers, new_device_key, migrated_machine) != 0)
    {
        Py_XDECREF(old_cluster_id);
        Py_XDECREF(new_device_key);
        Py_XDECREF(set_cluster_result);
        Py_XDECREF(set_linked_result);
        Py_XDECREF(um_cloud_printers);
        Py_XDECREF(migrated_machine);
        return -1;
    }
    Py_DECREF(set_cluster_result);
    Py_DECREF(set_linked_result);
    Py_DECREF(migrated_machine);

    PyObject* application = cloud_output_device_manager_get_application_instance();
    PyObject* output_device_manager = application != nullptr ? PyObject_CallMethod(application, "getOutputDeviceManager", nullptr) : nullptr;
    PyObject* output_device_ids = output_device_manager != nullptr ? PyObject_CallMethod(output_device_manager, "getOutputDeviceIds", nullptr) : nullptr;
    const int has_old_output_device = (output_device_ids != nullptr && old_cluster_id != nullptr) ? PySequence_Contains(output_device_ids, old_cluster_id) : -1;
    if (application == nullptr || output_device_manager == nullptr || output_device_ids == nullptr || has_old_output_device < 0)
    {
        Py_XDECREF(application);
        Py_XDECREF(output_device_manager);
        Py_XDECREF(output_device_ids);
        Py_DECREF(old_cluster_id);
        Py_DECREF(new_device_key);
        Py_DECREF(um_cloud_printers);
        return -1;
    }
    if (has_old_output_device != 0)
    {
        PyObject* remove_result = PyObject_CallMethod(output_device_manager, "removeOutputDevice", "O", old_cluster_id);
        if (remove_result == nullptr)
        {
            Py_DECREF(application);
            Py_DECREF(output_device_manager);
            Py_DECREF(output_device_ids);
            Py_DECREF(old_cluster_id);
            Py_DECREF(new_device_key);
            Py_DECREF(um_cloud_printers);
            return -1;
        }
        Py_DECREF(remove_result);
    }
    Py_DECREF(application);
    Py_DECREF(output_device_manager);
    Py_DECREF(output_device_ids);

    PyObject* remote_clusters = PyObject_GetAttrString(manager, "_remote_clusters");
    const int has_old_remote_device = (remote_clusters != nullptr && old_cluster_id != nullptr) ? PyDict_Contains(remote_clusters, old_cluster_id) : -1;
    if (remote_clusters == nullptr || has_old_remote_device < 0)
    {
        Py_XDECREF(remote_clusters);
        Py_DECREF(old_cluster_id);
        Py_DECREF(new_device_key);
        Py_DECREF(um_cloud_printers);
        return -1;
    }
    if (has_old_remote_device != 0)
    {
        PyObject* old_device = PyObject_GetItem(remote_clusters, old_cluster_id);
        PyObject* close_result = old_device != nullptr ? PyObject_CallMethod(old_device, "close", nullptr) : nullptr;
        if (old_device == nullptr || close_result == nullptr || PyDict_DelItem(remote_clusters, old_cluster_id) != 0 ||
            PyDict_SetItem(remote_clusters, new_device_key, new_cloud_output_device) != 0)
        {
            Py_XDECREF(old_device);
            Py_XDECREF(close_result);
            Py_DECREF(remote_clusters);
            Py_DECREF(old_cluster_id);
            Py_DECREF(new_device_key);
            Py_DECREF(um_cloud_printers);
            return -1;
        }
        Py_DECREF(old_device);
        Py_DECREF(close_result);
    }
    Py_DECREF(remote_clusters);
    Py_DECREF(old_cluster_id);
    Py_DECREF(new_device_key);
    Py_DECREF(um_cloud_printers);
    return 0;
}

int cloud_output_device_manager_create_machine_from_discovered_device_impl(PyObject* manager, PyObject* key, bool activate, int* created)
{
    *created = 0;
    PyObject* remote_clusters = PyObject_GetAttrString(manager, "_remote_clusters");
    PyObject* device = remote_clusters != nullptr ? PyObject_CallMethod(remote_clusters, "get", "O", key) : nullptr;
    Py_XDECREF(remote_clusters);
    if (device == nullptr)
    {
        return -1;
    }
    if (device == Py_None)
    {
        Py_DECREF(device);
        return 0;
    }

    PyObject* stack_builder = import_attr("cura.Settings.CuraStackBuilder", "CuraStackBuilder");
    PyObject* device_name = PyObject_GetAttrString(device, "name");
    PyObject* printer_type = PyObject_GetAttrString(device, "printerType");
    PyObject* new_machine = (stack_builder != nullptr && device_name != nullptr && printer_type != nullptr)
        ? PyObject_CallMethod(stack_builder, "createMachine", "OOOO", device_name, printer_type, Py_None, Py_False)
        : nullptr;
    Py_XDECREF(stack_builder);
    if (device_name == nullptr || printer_type == nullptr || new_machine == nullptr)
    {
        Py_XDECREF(device_name);
        Py_XDECREF(printer_type);
        Py_XDECREF(new_machine);
        Py_DECREF(device);
        return -1;
    }
    if (new_machine == Py_None)
    {
        std::string message = "Failed creating a new machine for " + as_string(device_name);
        Py_DECREF(device_name);
        Py_DECREF(printer_type);
        Py_DECREF(new_machine);
        Py_DECREF(device);
        if (call_logger_log("e", message.c_str()) != 0)
        {
            return -1;
        }
        return 0;
    }
    Py_DECREF(device_name);
    Py_DECREF(printer_type);

    if (cloud_output_device_manager_set_output_device_metadata_impl(manager, device, new_machine) != 0)
    {
        Py_DECREF(new_machine);
        Py_DECREF(device);
        return -1;
    }

    if (activate)
    {
        PyObject* application = cloud_output_device_manager_get_application_instance();
        PyObject* machine_manager = application != nullptr ? PyObject_CallMethod(application, "getMachineManager", nullptr) : nullptr;
        PyObject* machine_id = PyObject_CallMethod(new_machine, "getId", nullptr);
        PyObject* activate_result = (machine_manager != nullptr && machine_id != nullptr)
            ? PyObject_CallMethod(machine_manager, "setActiveMachine", "O", machine_id)
            : nullptr;
        Py_XDECREF(application);
        Py_XDECREF(machine_manager);
        Py_XDECREF(machine_id);
        if (activate_result == nullptr)
        {
            Py_DECREF(new_machine);
            Py_DECREF(device);
            return -1;
        }
        Py_DECREF(activate_result);
    }

    Py_DECREF(new_machine);
    Py_DECREF(device);
    *created = 1;
    return 0;
}

int cloud_output_device_manager_connect_to_active_machine_impl(PyObject* manager)
{
    PyObject* application = cloud_output_device_manager_get_application_instance();
    PyObject* active_machine = application != nullptr ? PyObject_CallMethod(application, "getGlobalContainerStack", nullptr) : nullptr;
    const int has_active_machine = active_machine != nullptr ? PyObject_IsTrue(active_machine) : -1;
    if (application == nullptr || active_machine == nullptr || has_active_machine < 0)
    {
        Py_XDECREF(application);
        Py_XDECREF(active_machine);
        return -1;
    }
    if (has_active_machine == 0)
    {
        Py_DECREF(application);
        Py_DECREF(active_machine);
        return 0;
    }

    PyObject* output_device_manager = PyObject_CallMethod(application, "getOutputDeviceManager", nullptr);
    PyObject* stored_cluster_id = PyObject_CallMethod(active_machine, "getMetaDataEntry", "s", "um_cloud_cluster_id");
    PyObject* local_network_key = PyObject_CallMethod(active_machine, "getMetaDataEntry", "s", "um_network_key");
    PyObject* remote_clusters = PyObject_GetAttrString(manager, "_remote_clusters");
    PyObject* remote_values = remote_clusters != nullptr ? PyObject_CallMethod(remote_clusters, "values", nullptr) : nullptr;
    PyObject* remote_sequence = remote_values != nullptr ? PySequence_Fast(remote_values, "remote clusters must be a sequence") : nullptr;
    if (output_device_manager == nullptr || stored_cluster_id == nullptr || local_network_key == nullptr || remote_clusters == nullptr ||
        remote_values == nullptr || remote_sequence == nullptr)
    {
        Py_XDECREF(output_device_manager);
        Py_XDECREF(stored_cluster_id);
        Py_XDECREF(local_network_key);
        Py_XDECREF(remote_clusters);
        Py_XDECREF(remote_values);
        Py_XDECREF(remote_sequence);
        Py_DECREF(application);
        Py_DECREF(active_machine);
        return -1;
    }
    Py_DECREF(remote_clusters);
    Py_DECREF(remote_values);

    const Py_ssize_t remote_count = PySequence_Fast_GET_SIZE(remote_sequence);
    for (Py_ssize_t index = 0; index < remote_count; ++index)
    {
        PyObject* device = PySequence_Fast_GET_ITEM(remote_sequence, index);
        PyObject* device_key = PyObject_GetAttrString(device, "key");
        const int matches_cluster = device_key != nullptr ? PyObject_RichCompareBool(device_key, stored_cluster_id, Py_EQ) : -1;
        if (device_key == nullptr || matches_cluster < 0)
        {
            Py_XDECREF(device_key);
            Py_DECREF(remote_sequence);
            Py_DECREF(output_device_manager);
            Py_DECREF(stored_cluster_id);
            Py_DECREF(local_network_key);
            Py_DECREF(application);
            Py_DECREF(active_machine);
            return -1;
        }

        int should_connect = matches_cluster;
        if (should_connect == 0)
        {
            const int has_network_key = PyObject_IsTrue(local_network_key);
            if (has_network_key < 0)
            {
                Py_DECREF(device_key);
                Py_DECREF(remote_sequence);
                Py_DECREF(output_device_manager);
                Py_DECREF(stored_cluster_id);
                Py_DECREF(local_network_key);
                Py_DECREF(application);
                Py_DECREF(active_machine);
                return -1;
            }
            if (has_network_key != 0)
            {
                PyObject* match_result = PyObject_CallMethod(device, "matchesNetworkKey", "O", local_network_key);
                should_connect = match_result != nullptr ? PyObject_IsTrue(match_result) : -1;
                Py_XDECREF(match_result);
                if (should_connect < 0)
                {
                    Py_DECREF(device_key);
                    Py_DECREF(remote_sequence);
                    Py_DECREF(output_device_manager);
                    Py_DECREF(stored_cluster_id);
                    Py_DECREF(local_network_key);
                    Py_DECREF(application);
                    Py_DECREF(active_machine);
                    return -1;
                }
            }
        }

        if (should_connect != 0)
        {
            if (cloud_output_device_manager_connect_to_output_device_impl(manager, device, active_machine) != 0)
            {
                Py_DECREF(device_key);
                Py_DECREF(remote_sequence);
                Py_DECREF(output_device_manager);
                Py_DECREF(stored_cluster_id);
                Py_DECREF(local_network_key);
                Py_DECREF(application);
                Py_DECREF(active_machine);
                return -1;
            }
        }
        else
        {
            PyObject* output_device_ids = PyObject_CallMethod(output_device_manager, "getOutputDeviceIds", nullptr);
            const int contains = (output_device_ids != nullptr) ? PySequence_Contains(output_device_ids, device_key) : -1;
            if (output_device_ids == nullptr || contains < 0)
            {
                Py_XDECREF(output_device_ids);
                Py_DECREF(device_key);
                Py_DECREF(remote_sequence);
                Py_DECREF(output_device_manager);
                Py_DECREF(stored_cluster_id);
                Py_DECREF(local_network_key);
                Py_DECREF(application);
                Py_DECREF(active_machine);
                return -1;
            }
            if (contains != 0)
            {
                PyObject* remove_result = PyObject_CallMethod(output_device_manager, "removeOutputDevice", "O", device_key);
                if (remove_result == nullptr)
                {
                    Py_DECREF(output_device_ids);
                    Py_DECREF(device_key);
                    Py_DECREF(remote_sequence);
                    Py_DECREF(output_device_manager);
                    Py_DECREF(stored_cluster_id);
                    Py_DECREF(local_network_key);
                    Py_DECREF(application);
                    Py_DECREF(active_machine);
                    return -1;
                }
                Py_DECREF(remove_result);
            }
            Py_DECREF(output_device_ids);
        }
        Py_DECREF(device_key);
    }
    Py_DECREF(remote_sequence);

    PyObject* definition = PyObject_GetAttrString(active_machine, "definition");
    PyObject* definition_id = definition != nullptr ? PyObject_CallMethod(definition, "getId", nullptr) : nullptr;
    PyObject* is_abstract = PyObject_CallMethod(active_machine, "getMetaDataEntry", "sO", "is_abstract_machine", Py_False);
    const int is_abstract_machine = is_abstract != nullptr ? cloud_output_device_manager_parse_bool(is_abstract) : -1;
    Py_XDECREF(is_abstract);
    if (definition == nullptr || definition_id == nullptr || is_abstract_machine < 0)
    {
        Py_XDECREF(definition);
        Py_XDECREF(definition_id);
        Py_DECREF(output_device_manager);
        Py_DECREF(stored_cluster_id);
        Py_DECREF(local_network_key);
        Py_DECREF(application);
        Py_DECREF(active_machine);
        return -1;
    }

    PyObject* abstract_clusters = PyObject_GetAttrString(manager, "_abstract_clusters");
    PyObject* abstract_values = abstract_clusters != nullptr ? PyObject_CallMethod(abstract_clusters, "values", nullptr) : nullptr;
    PyObject* abstract_sequence = abstract_values != nullptr ? PySequence_Fast(abstract_values, "abstract clusters must be a sequence") : nullptr;
    Py_XDECREF(abstract_clusters);
    Py_XDECREF(abstract_values);
    if (abstract_sequence == nullptr)
    {
        Py_DECREF(definition);
        Py_DECREF(definition_id);
        Py_DECREF(output_device_manager);
        Py_DECREF(stored_cluster_id);
        Py_DECREF(local_network_key);
        Py_DECREF(application);
        Py_DECREF(active_machine);
        return -1;
    }

    const Py_ssize_t abstract_count = PySequence_Fast_GET_SIZE(abstract_sequence);
    for (Py_ssize_t index = 0; index < abstract_count; ++index)
    {
        PyObject* device = PySequence_Fast_GET_ITEM(abstract_sequence, index);
        PyObject* printer_type = PyObject_GetAttrString(device, "printerType");
        PyObject* device_key = PyObject_GetAttrString(device, "key");
        const int matches_printer_type = printer_type != nullptr ? PyObject_RichCompareBool(printer_type, definition_id, Py_EQ) : -1;
        if (printer_type == nullptr || device_key == nullptr || matches_printer_type < 0)
        {
            Py_XDECREF(printer_type);
            Py_XDECREF(device_key);
            Py_DECREF(abstract_sequence);
            Py_DECREF(definition);
            Py_DECREF(definition_id);
            Py_DECREF(output_device_manager);
            Py_DECREF(stored_cluster_id);
            Py_DECREF(local_network_key);
            Py_DECREF(application);
            Py_DECREF(active_machine);
            return -1;
        }
        if (matches_printer_type != 0 && is_abstract_machine != 0)
        {
            if (cloud_output_device_manager_connect_to_abstract_output_device_impl(device, active_machine) != 0)
            {
                Py_DECREF(printer_type);
                Py_DECREF(device_key);
                Py_DECREF(abstract_sequence);
                Py_DECREF(definition);
                Py_DECREF(definition_id);
                Py_DECREF(output_device_manager);
                Py_DECREF(stored_cluster_id);
                Py_DECREF(local_network_key);
                Py_DECREF(application);
                Py_DECREF(active_machine);
                return -1;
            }
        }
        else
        {
            PyObject* output_device_ids = PyObject_CallMethod(output_device_manager, "getOutputDeviceIds", nullptr);
            const int contains = (output_device_ids != nullptr) ? PySequence_Contains(output_device_ids, device_key) : -1;
            if (output_device_ids == nullptr || contains < 0)
            {
                Py_XDECREF(output_device_ids);
                Py_DECREF(printer_type);
                Py_DECREF(device_key);
                Py_DECREF(abstract_sequence);
                Py_DECREF(definition);
                Py_DECREF(definition_id);
                Py_DECREF(output_device_manager);
                Py_DECREF(stored_cluster_id);
                Py_DECREF(local_network_key);
                Py_DECREF(application);
                Py_DECREF(active_machine);
                return -1;
            }
            if (contains != 0)
            {
                PyObject* remove_result = PyObject_CallMethod(output_device_manager, "removeOutputDevice", "O", device_key);
                if (remove_result == nullptr)
                {
                    Py_DECREF(output_device_ids);
                    Py_DECREF(printer_type);
                    Py_DECREF(device_key);
                    Py_DECREF(abstract_sequence);
                    Py_DECREF(definition);
                    Py_DECREF(definition_id);
                    Py_DECREF(output_device_manager);
                    Py_DECREF(stored_cluster_id);
                    Py_DECREF(local_network_key);
                    Py_DECREF(application);
                    Py_DECREF(active_machine);
                    return -1;
                }
                Py_DECREF(remove_result);
            }
            Py_DECREF(output_device_ids);
        }
        Py_DECREF(printer_type);
        Py_DECREF(device_key);
    }

    Py_DECREF(abstract_sequence);
    Py_DECREF(definition);
    Py_DECREF(definition_id);
    Py_DECREF(output_device_manager);
    Py_DECREF(stored_cluster_id);
    Py_DECREF(local_network_key);
    Py_DECREF(application);
    Py_DECREF(active_machine);
    return 0;
}

int cloud_output_device_manager_create_machine_stacks_impl(PyObject* manager, PyObject* discovered_clusters)
{
    PyObject* cluster_sequence = PySequence_Fast(discovered_clusters, "discovered clusters must be a sequence");
    PyObject* remote_clusters = PyObject_GetAttrString(manager, "_remote_clusters");
    PyObject* um_cloud_printers = PyObject_GetAttrString(manager, "_um_cloud_printers");
    PyObject* abstract_clusters = PyObject_GetAttrString(manager, "_abstract_clusters");
    PyObject* api_client = PyObject_GetAttrString(manager, "_api");
    PyObject* application = cloud_output_device_manager_get_application_instance();
    PyObject* machine_manager = application != nullptr ? PyObject_CallMethod(application, "getMachineManager", nullptr) : nullptr;
    if (cluster_sequence == nullptr || remote_clusters == nullptr || um_cloud_printers == nullptr || abstract_clusters == nullptr ||
        api_client == nullptr || application == nullptr || machine_manager == nullptr)
    {
        Py_XDECREF(cluster_sequence);
        Py_XDECREF(remote_clusters);
        Py_XDECREF(um_cloud_printers);
        Py_XDECREF(abstract_clusters);
        Py_XDECREF(api_client);
        Py_XDECREF(application);
        Py_XDECREF(machine_manager);
        return -1;
    }

    std::map<std::string, std::string> host_guid_map;
    PyObject* printer_items = PyMapping_Items(um_cloud_printers);
    PyObject* printer_sequence = printer_items != nullptr ? PySequence_Fast(printer_items, "cloud printers must be a sequence") : nullptr;
    Py_XDECREF(printer_items);
    if (printer_sequence == nullptr)
    {
        Py_DECREF(cluster_sequence);
        Py_DECREF(remote_clusters);
        Py_DECREF(um_cloud_printers);
        Py_DECREF(abstract_clusters);
        Py_DECREF(api_client);
        Py_DECREF(application);
        Py_DECREF(machine_manager);
        return -1;
    }
    const Py_ssize_t printer_count = PySequence_Fast_GET_SIZE(printer_sequence);
    for (Py_ssize_t index = 0; index < printer_count; ++index)
    {
        PyObject* item = PySequence_Fast_GET_ITEM(printer_sequence, index);
        PyObject* device_cluster_id = PySequence_GetItem(item, 0);
        PyObject* machine = PySequence_GetItem(item, 1);
        PyObject* host_guid = machine != nullptr ? PyObject_CallMethod(machine, "getMetaDataEntry", "s", "host_guid") : nullptr;
        const int has_host_guid = host_guid != nullptr ? PyObject_IsTrue(host_guid) : -1;
        if (device_cluster_id == nullptr || machine == nullptr || host_guid == nullptr || has_host_guid < 0)
        {
            Py_XDECREF(device_cluster_id);
            Py_XDECREF(machine);
            Py_XDECREF(host_guid);
            Py_DECREF(printer_sequence);
            Py_DECREF(cluster_sequence);
            Py_DECREF(remote_clusters);
            Py_DECREF(um_cloud_printers);
            Py_DECREF(abstract_clusters);
            Py_DECREF(api_client);
            Py_DECREF(application);
            Py_DECREF(machine_manager);
            return -1;
        }
        if (has_host_guid != 0)
        {
            host_guid_map.emplace(as_string(host_guid), as_string(device_cluster_id));
        }
        Py_DECREF(device_cluster_id);
        Py_DECREF(machine);
        Py_DECREF(host_guid);
    }
    Py_DECREF(printer_sequence);

    std::set<std::string> online_cluster_names;
    std::vector<PyObject*> new_output_devices;
    bool remote_clusters_added = false;
    const Py_ssize_t cluster_count = PySequence_Fast_GET_SIZE(cluster_sequence);
    for (Py_ssize_t index = 0; index < cluster_count; ++index)
    {
        PyObject* cluster_data = PySequence_Fast_GET_ITEM(cluster_sequence, index);
        PyObject* cluster_class = import_attr("plugins.UM3NetworkPrinting.src.Cloud.CloudOutputDeviceManager", "CloudOutputDevice");
        PyObject* output_device = cluster_class != nullptr ? PyObject_CallFunctionObjArgs(cluster_class, api_client, cluster_data, nullptr) : nullptr;
        Py_XDECREF(cluster_class);
        if (output_device == nullptr)
        {
            for (PyObject* pending_device : new_output_devices) Py_DECREF(pending_device);
            Py_DECREF(cluster_sequence);
            Py_DECREF(remote_clusters);
            Py_DECREF(um_cloud_printers);
            Py_DECREF(abstract_clusters);
            Py_DECREF(api_client);
            Py_DECREF(application);
            Py_DECREF(machine_manager);
            return -1;
        }

        PyObject* cluster_online = PyObject_GetAttrString(cluster_data, "is_online");
        PyObject* cluster_name = PyObject_GetAttrString(cluster_data, "friendly_name");
        const int is_online = cluster_online != nullptr ? PyObject_IsTrue(cluster_online) : -1;
        const int has_name = cluster_name != nullptr ? (cluster_name != Py_None && PyObject_IsTrue(cluster_name)) : -1;
        if (cluster_online == nullptr || cluster_name == nullptr || is_online < 0 || has_name < 0)
        {
            Py_XDECREF(cluster_online);
            Py_XDECREF(cluster_name);
            Py_DECREF(output_device);
            for (PyObject* pending_device : new_output_devices) Py_DECREF(pending_device);
            Py_DECREF(cluster_sequence);
            Py_DECREF(remote_clusters);
            Py_DECREF(um_cloud_printers);
            Py_DECREF(abstract_clusters);
            Py_DECREF(api_client);
            Py_DECREF(application);
            Py_DECREF(machine_manager);
            return -1;
        }
        if (is_online != 0 && has_name != 0)
        {
            online_cluster_names.insert(lowercase_ascii(as_string(cluster_name)));
        }
        Py_DECREF(cluster_online);
        Py_DECREF(cluster_name);

        PyObject* printer_type = PyObject_GetAttrString(cluster_data, "printer_type");
        const int has_abstract_cluster = (printer_type != nullptr) ? PyDict_Contains(abstract_clusters, printer_type) : -1;
        if (printer_type == nullptr || has_abstract_cluster < 0)
        {
            Py_XDECREF(printer_type);
            Py_DECREF(output_device);
            for (PyObject* pending_device : new_output_devices) Py_DECREF(pending_device);
            Py_DECREF(cluster_sequence);
            Py_DECREF(remote_clusters);
            Py_DECREF(um_cloud_printers);
            Py_DECREF(abstract_clusters);
            Py_DECREF(api_client);
            Py_DECREF(application);
            Py_DECREF(machine_manager);
            return -1;
        }
        if (has_abstract_cluster == 0)
        {
            PyObject* abstract_class = import_attr("plugins.UM3NetworkPrinting.src.Cloud.CloudOutputDeviceManager", "AbstractCloudOutputDevice");
            PyObject* request_write = PyObject_GetAttrString(manager, "_requestWrite");
            PyObject* refresh_connections = PyObject_GetAttrString(manager, "refreshConnections");
            PyObject* abstract_device = (abstract_class != nullptr && request_write != nullptr && refresh_connections != nullptr)
                ? PyObject_CallFunctionObjArgs(abstract_class, api_client, printer_type, request_write, refresh_connections, nullptr)
                : nullptr;
            PyObject* stack_builder = import_attr("cura.Settings.CuraStackBuilder", "CuraStackBuilder");
            PyObject* abstract_machine = stack_builder != nullptr ? PyObject_CallMethod(stack_builder, "createAbstractMachine", "O", printer_type) : nullptr;
            Py_XDECREF(abstract_class);
            Py_XDECREF(request_write);
            Py_XDECREF(refresh_connections);
            Py_XDECREF(stack_builder);
            Py_XDECREF(abstract_machine);
            if (abstract_device == nullptr || PyObject_SetItem(abstract_clusters, printer_type, abstract_device) != 0)
            {
                Py_XDECREF(abstract_device);
                Py_DECREF(printer_type);
                Py_DECREF(output_device);
                for (PyObject* pending_device : new_output_devices) Py_DECREF(pending_device);
                Py_DECREF(cluster_sequence);
                Py_DECREF(remote_clusters);
                Py_DECREF(um_cloud_printers);
                Py_DECREF(abstract_clusters);
                Py_DECREF(api_client);
                Py_DECREF(application);
                Py_DECREF(machine_manager);
                return -1;
            }
            Py_DECREF(abstract_device);
        }

        PyObject* host_guid = PyObject_GetAttrString(cluster_data, "host_guid");
        const std::string host_guid_text = host_guid != nullptr ? as_string(host_guid) : "";
        const auto existing_host = host_guid_map.find(host_guid_text);
        if (host_guid == nullptr)
        {
            Py_DECREF(printer_type);
            Py_DECREF(output_device);
            for (PyObject* pending_device : new_output_devices) Py_DECREF(pending_device);
            Py_DECREF(cluster_sequence);
            Py_DECREF(remote_clusters);
            Py_DECREF(um_cloud_printers);
            Py_DECREF(abstract_clusters);
            Py_DECREF(api_client);
            Py_DECREF(application);
            Py_DECREF(machine_manager);
            return -1;
        }
        if (existing_host != host_guid_map.end())
        {
            PyObject* metadata = Py_BuildValue("{s:s}", "host_guid", existing_host->first.c_str());
            PyObject* device_printer_type = PyObject_GetAttrString(output_device, "printerType");
            PyObject* existing_machine = (device_printer_type != nullptr && metadata != nullptr)
                ? PyObject_CallMethod(machine_manager, "getMachine", "OO", device_printer_type, metadata)
                : nullptr;
            PyObject* current_cluster_id = (existing_machine != nullptr && existing_machine != Py_None)
                ? PyObject_CallMethod(existing_machine, "getMetaDataEntry", "s", "um_cloud_cluster_id")
                : nullptr;
            PyObject* new_device_key = PyObject_GetAttrString(output_device, "key");
            const int cluster_changed = (existing_machine == Py_None)
                ? 0
                : (current_cluster_id != nullptr && new_device_key != nullptr)
                    ? PyObject_RichCompareBool(current_cluster_id, new_device_key, Py_NE)
                    : -1;
            Py_XDECREF(metadata);
            Py_XDECREF(device_printer_type);
            Py_XDECREF(current_cluster_id);
            if (existing_machine == nullptr || new_device_key == nullptr || cluster_changed < 0)
            {
                Py_XDECREF(existing_machine);
                Py_XDECREF(new_device_key);
                Py_DECREF(host_guid);
                Py_DECREF(printer_type);
                Py_DECREF(output_device);
                for (PyObject* pending_device : new_output_devices) Py_DECREF(pending_device);
                Py_DECREF(cluster_sequence);
                Py_DECREF(remote_clusters);
                Py_DECREF(um_cloud_printers);
                Py_DECREF(abstract_clusters);
                Py_DECREF(api_client);
                Py_DECREF(application);
                Py_DECREF(machine_manager);
                return -1;
            }
            if (existing_machine != Py_None && cluster_changed != 0 &&
                cloud_output_device_manager_update_outdated_machine_impl(manager, existing_machine, output_device) != 0)
            {
                Py_DECREF(existing_machine);
                Py_DECREF(new_device_key);
                Py_DECREF(host_guid);
                Py_DECREF(printer_type);
                Py_DECREF(output_device);
                for (PyObject* pending_device : new_output_devices) Py_DECREF(pending_device);
                Py_DECREF(cluster_sequence);
                Py_DECREF(remote_clusters);
                Py_DECREF(um_cloud_printers);
                Py_DECREF(abstract_clusters);
                Py_DECREF(api_client);
                Py_DECREF(application);
                Py_DECREF(machine_manager);
                return -1;
            }
            Py_DECREF(existing_machine);
            Py_DECREF(new_device_key);
        }
        Py_DECREF(host_guid);

        PyObject* output_device_printer_type = PyObject_GetAttrString(output_device, "printerType");
        PyObject* output_device_key = PyObject_GetAttrString(output_device, "key");
        PyObject* cluster_host_name = PyObject_GetAttrString(cluster_data, "host_name");
        PyObject* network_key = cluster_host_name != nullptr ? PyUnicode_FromFormat("%S*", cluster_host_name) : nullptr;
        PyObject* metadata_cluster = output_device_key != nullptr ? Py_BuildValue("{s:O}", "um_cloud_cluster_id", output_device_key) : nullptr;
        PyObject* metadata_network = network_key != nullptr ? Py_BuildValue("{s:O}", "um_network_key", network_key) : nullptr;
        PyObject* existing_cloud_machine = (output_device_printer_type != nullptr && metadata_cluster != nullptr)
            ? PyObject_CallMethod(machine_manager, "getMachine", "OO", output_device_printer_type, metadata_cluster)
            : nullptr;
        PyObject* existing_network_machine = (output_device_printer_type != nullptr && metadata_network != nullptr)
            ? PyObject_CallMethod(machine_manager, "getMachine", "OO", output_device_printer_type, metadata_network)
            : nullptr;
        const int has_cloud_machine = existing_cloud_machine != nullptr ? (existing_cloud_machine != Py_None && PyObject_IsTrue(existing_cloud_machine)) : -1;
        const int has_network_machine = existing_network_machine != nullptr ? (existing_network_machine != Py_None && PyObject_IsTrue(existing_network_machine)) : -1;
        if (output_device_printer_type == nullptr || output_device_key == nullptr || cluster_host_name == nullptr || network_key == nullptr ||
            metadata_cluster == nullptr || metadata_network == nullptr || existing_cloud_machine == nullptr || existing_network_machine == nullptr ||
            has_cloud_machine < 0 || has_network_machine < 0)
        {
            Py_XDECREF(output_device_printer_type);
            Py_XDECREF(output_device_key);
            Py_XDECREF(cluster_host_name);
            Py_XDECREF(network_key);
            Py_XDECREF(metadata_cluster);
            Py_XDECREF(metadata_network);
            Py_XDECREF(existing_cloud_machine);
            Py_XDECREF(existing_network_machine);
            Py_DECREF(printer_type);
            Py_DECREF(output_device);
            for (PyObject* pending_device : new_output_devices) Py_DECREF(pending_device);
            Py_DECREF(cluster_sequence);
            Py_DECREF(remote_clusters);
            Py_DECREF(um_cloud_printers);
            Py_DECREF(abstract_clusters);
            Py_DECREF(api_client);
            Py_DECREF(application);
            Py_DECREF(machine_manager);
            return -1;
        }

        if (has_cloud_machine == 0 && has_network_machine == 0)
        {
            new_output_devices.push_back(output_device);
        }
        else
        {
            PyObject* device_id = PyObject_CallMethod(output_device, "getId", nullptr);
            const int known_remote = device_id != nullptr ? PyDict_Contains(remote_clusters, device_id) : -1;
            if (device_id == nullptr || known_remote < 0)
            {
                Py_XDECREF(device_id);
                Py_DECREF(output_device_printer_type);
                Py_DECREF(output_device_key);
                Py_DECREF(cluster_host_name);
                Py_DECREF(network_key);
                Py_DECREF(metadata_cluster);
                Py_DECREF(metadata_network);
                Py_DECREF(existing_cloud_machine);
                Py_DECREF(existing_network_machine);
                Py_DECREF(printer_type);
                Py_DECREF(output_device);
                for (PyObject* pending_device : new_output_devices) Py_DECREF(pending_device);
                Py_DECREF(cluster_sequence);
                Py_DECREF(remote_clusters);
                Py_DECREF(um_cloud_printers);
                Py_DECREF(abstract_clusters);
                Py_DECREF(api_client);
                Py_DECREF(application);
                Py_DECREF(machine_manager);
                return -1;
            }
            if (known_remote == 0)
            {
                if (PyDict_SetItem(remote_clusters, device_id, output_device) != 0)
                {
                    Py_DECREF(device_id);
                    Py_DECREF(output_device_printer_type);
                    Py_DECREF(output_device_key);
                    Py_DECREF(cluster_host_name);
                    Py_DECREF(network_key);
                    Py_DECREF(metadata_cluster);
                    Py_DECREF(metadata_network);
                    Py_DECREF(existing_cloud_machine);
                    Py_DECREF(existing_network_machine);
                    Py_DECREF(printer_type);
                    Py_DECREF(output_device);
                    for (PyObject* pending_device : new_output_devices) Py_DECREF(pending_device);
                    Py_DECREF(cluster_sequence);
                    Py_DECREF(remote_clusters);
                    Py_DECREF(um_cloud_printers);
                    Py_DECREF(abstract_clusters);
                    Py_DECREF(api_client);
                    Py_DECREF(application);
                    Py_DECREF(machine_manager);
                    return -1;
                }
                remote_clusters_added = true;
            }
            else
            {
                PyObject* linked_machine = PyDict_GetItemWithError(um_cloud_printers, output_device_key);
                if (linked_machine == nullptr && PyErr_Occurred())
                {
                    Py_DECREF(device_id);
                    Py_DECREF(output_device_printer_type);
                    Py_DECREF(output_device_key);
                    Py_DECREF(cluster_host_name);
                    Py_DECREF(network_key);
                    Py_DECREF(metadata_cluster);
                    Py_DECREF(metadata_network);
                    Py_DECREF(existing_cloud_machine);
                    Py_DECREF(existing_network_machine);
                    Py_DECREF(printer_type);
                    Py_DECREF(output_device);
                    for (PyObject* pending_device : new_output_devices) Py_DECREF(pending_device);
                    Py_DECREF(cluster_sequence);
                    Py_DECREF(remote_clusters);
                    Py_DECREF(um_cloud_printers);
                    Py_DECREF(abstract_clusters);
                    Py_DECREF(api_client);
                    Py_DECREF(application);
                    Py_DECREF(machine_manager);
                    return -1;
                }
                if (linked_machine != nullptr)
                {
                    PyObject* linked_value = PyObject_CallMethod(linked_machine, "getMetaDataEntry", "ss", "um_linked_to_account", "true");
                    const int is_linked = linked_value != nullptr ? cloud_output_device_manager_parse_bool(linked_value) : -1;
                    Py_XDECREF(linked_value);
                    if (is_linked < 0)
                    {
                        Py_DECREF(device_id);
                        Py_DECREF(output_device_printer_type);
                        Py_DECREF(output_device_key);
                        Py_DECREF(cluster_host_name);
                        Py_DECREF(network_key);
                        Py_DECREF(metadata_cluster);
                        Py_DECREF(metadata_network);
                        Py_DECREF(existing_cloud_machine);
                        Py_DECREF(existing_network_machine);
                        Py_DECREF(printer_type);
                        Py_DECREF(output_device);
                        for (PyObject* pending_device : new_output_devices) Py_DECREF(pending_device);
                        Py_DECREF(cluster_sequence);
                        Py_DECREF(remote_clusters);
                        Py_DECREF(um_cloud_printers);
                        Py_DECREF(abstract_clusters);
                        Py_DECREF(api_client);
                        Py_DECREF(application);
                        Py_DECREF(machine_manager);
                        return -1;
                    }
                    if (is_linked == 0)
                    {
                        PyObject* relink_result = PyObject_CallMethod(linked_machine, "setMetaDataEntry", "sO", "um_linked_to_account", Py_True);
                        if (relink_result == nullptr)
                        {
                            Py_DECREF(device_id);
                            Py_DECREF(output_device_printer_type);
                            Py_DECREF(output_device_key);
                            Py_DECREF(cluster_host_name);
                            Py_DECREF(network_key);
                            Py_DECREF(metadata_cluster);
                            Py_DECREF(metadata_network);
                            Py_DECREF(existing_cloud_machine);
                            Py_DECREF(existing_network_machine);
                            Py_DECREF(printer_type);
                            Py_DECREF(output_device);
                            for (PyObject* pending_device : new_output_devices) Py_DECREF(pending_device);
                            Py_DECREF(cluster_sequence);
                            Py_DECREF(remote_clusters);
                            Py_DECREF(um_cloud_printers);
                            Py_DECREF(abstract_clusters);
                            Py_DECREF(api_client);
                            Py_DECREF(application);
                            Py_DECREF(machine_manager);
                            return -1;
                        }
                        Py_DECREF(relink_result);
                    }
                }
            }
            Py_DECREF(device_id);
            Py_DECREF(output_device);
        }

        Py_DECREF(output_device_printer_type);
        Py_DECREF(output_device_key);
        Py_DECREF(cluster_host_name);
        Py_DECREF(network_key);
        Py_DECREF(metadata_cluster);
        Py_DECREF(metadata_network);
        Py_DECREF(existing_cloud_machine);
        Py_DECREF(existing_network_machine);
        Py_DECREF(printer_type);

        PyObject* process_events_result = PyObject_CallMethod(application, "processEvents", nullptr);
        if (process_events_result == nullptr)
        {
            for (PyObject* pending_device : new_output_devices) Py_DECREF(pending_device);
            Py_DECREF(cluster_sequence);
            Py_DECREF(remote_clusters);
            Py_DECREF(um_cloud_printers);
            Py_DECREF(abstract_clusters);
            Py_DECREF(api_client);
            Py_DECREF(application);
            Py_DECREF(machine_manager);
            return -1;
        }
        Py_DECREF(process_events_result);
    }

    PyObject* discovered_cloud_printers_model = PyObject_CallMethod(application, "getDiscoveredCloudPrintersModel", nullptr);
    PyObject* new_devices_payload = PyList_New(0);
    if (discovered_cloud_printers_model == nullptr || new_devices_payload == nullptr)
    {
        Py_XDECREF(discovered_cloud_printers_model);
        Py_XDECREF(new_devices_payload);
        for (PyObject* pending_device : new_output_devices) Py_DECREF(pending_device);
        Py_DECREF(cluster_sequence);
        Py_DECREF(remote_clusters);
        Py_DECREF(um_cloud_printers);
        Py_DECREF(abstract_clusters);
        Py_DECREF(api_client);
        Py_DECREF(application);
        Py_DECREF(machine_manager);
        return -1;
    }
    for (PyObject* output_device : new_output_devices)
    {
        PyObject* payload = Py_BuildValue("{s:O,s:O,s:O,s:O}",
                                          "key", PyObject_GetAttrString(output_device, "key"),
                                          "name", PyObject_GetAttrString(output_device, "name"),
                                          "machine_type", PyObject_GetAttrString(output_device, "printerTypeName"),
                                          "firmware_version", PyObject_GetAttrString(output_device, "firmwareVersion"));
        if (payload == nullptr || PyList_Append(new_devices_payload, payload) != 0)
        {
            Py_XDECREF(payload);
            Py_DECREF(discovered_cloud_printers_model);
            Py_DECREF(new_devices_payload);
            for (PyObject* pending_device : new_output_devices) Py_DECREF(pending_device);
            Py_DECREF(cluster_sequence);
            Py_DECREF(remote_clusters);
            Py_DECREF(um_cloud_printers);
            Py_DECREF(abstract_clusters);
            Py_DECREF(api_client);
            Py_DECREF(application);
            Py_DECREF(machine_manager);
            return -1;
        }
        Py_DECREF(payload);
    }
    PyObject* add_discovered_result = PyObject_CallMethod(discovered_cloud_printers_model, "addDiscoveredCloudPrinters", "O", new_devices_payload);
    Py_DECREF(discovered_cloud_printers_model);
    Py_DECREF(new_devices_payload);
    if (add_discovered_result == nullptr)
    {
        for (PyObject* pending_device : new_output_devices) Py_DECREF(pending_device);
        Py_DECREF(cluster_sequence);
        Py_DECREF(remote_clusters);
        Py_DECREF(um_cloud_printers);
        Py_DECREF(abstract_clusters);
        Py_DECREF(api_client);
        Py_DECREF(application);
        Py_DECREF(machine_manager);
        return -1;
    }
    Py_DECREF(add_discovered_result);

    if (new_output_devices.empty())
    {
        if (remote_clusters_added && cloud_output_device_manager_connect_to_active_machine_impl(manager) != 0)
        {
            Py_DECREF(cluster_sequence);
            Py_DECREF(remote_clusters);
            Py_DECREF(um_cloud_printers);
            Py_DECREF(abstract_clusters);
            Py_DECREF(api_client);
            Py_DECREF(application);
            Py_DECREF(machine_manager);
            return -1;
        }
        Py_DECREF(cluster_sequence);
        Py_DECREF(remote_clusters);
        Py_DECREF(um_cloud_printers);
        Py_DECREF(abstract_clusters);
        Py_DECREF(api_client);
        Py_DECREF(application);
        Py_DECREF(machine_manager);
        return 0;
    }

    std::sort(new_output_devices.begin(), new_output_devices.end(), [&](PyObject* left, PyObject* right) {
        const std::string left_name = lowercase_ascii(as_string(PyObject_GetAttrString(left, "name")));
        const std::string right_name = lowercase_ascii(as_string(PyObject_GetAttrString(right, "name")));
        const bool left_online = online_cluster_names.count(left_name) != 0;
        const bool right_online = online_cluster_names.count(right_name) != 0;
        if (left_online != right_online)
        {
            return left_online;
        }
        return left_name < right_name;
    });

    PyObject* message_class = import_attr("plugins.UM3NetworkPrinting.src.Cloud.CloudOutputDeviceManager", "NewPrinterDetectedMessage");
    PyObject* message = message_class != nullptr ? PyObject_CallFunction(message_class, "n", static_cast<Py_ssize_t>(new_output_devices.size())) : nullptr;
    Py_XDECREF(message_class);
    if (message == nullptr)
    {
        for (PyObject* pending_device : new_output_devices) Py_DECREF(pending_device);
        Py_DECREF(cluster_sequence);
        Py_DECREF(remote_clusters);
        Py_DECREF(um_cloud_printers);
        Py_DECREF(abstract_clusters);
        Py_DECREF(api_client);
        Py_DECREF(application);
        Py_DECREF(machine_manager);
        return -1;
    }
    PyObject* show_result = PyObject_CallMethod(message, "show", nullptr);
    if (show_result == nullptr)
    {
        Py_DECREF(message);
        for (PyObject* pending_device : new_output_devices) Py_DECREF(pending_device);
        Py_DECREF(cluster_sequence);
        Py_DECREF(remote_clusters);
        Py_DECREF(um_cloud_printers);
        Py_DECREF(abstract_clusters);
        Py_DECREF(api_client);
        Py_DECREF(application);
        Py_DECREF(machine_manager);
        return -1;
    }
    Py_DECREF(show_result);

    PyObject* new_devices_added = PyList_New(0);
    if (new_devices_added == nullptr)
    {
        Py_DECREF(message);
        for (PyObject* pending_device : new_output_devices) Py_DECREF(pending_device);
        Py_DECREF(cluster_sequence);
        Py_DECREF(remote_clusters);
        Py_DECREF(um_cloud_printers);
        Py_DECREF(abstract_clusters);
        Py_DECREF(api_client);
        Py_DECREF(application);
        Py_DECREF(machine_manager);
        return -1;
    }

    for (PyObject* output_device : new_output_devices)
    {
        PyObject* update_progress_result = PyObject_CallMethod(message, "updateProgressText", "O", output_device);
        PyObject* device_id = PyObject_CallMethod(output_device, "getId", nullptr);
        const int has_active_machine = PyObject_GetAttrString(machine_manager, "activeMachine") != nullptr
            ? PyObject_IsTrue(PyObject_GetAttrString(machine_manager, "activeMachine"))
            : -1;
        if (update_progress_result == nullptr || device_id == nullptr || has_active_machine < 0 || PyDict_SetItem(remote_clusters, device_id, output_device) != 0)
        {
            Py_XDECREF(update_progress_result);
            Py_XDECREF(device_id);
            Py_DECREF(new_devices_added);
            Py_DECREF(message);
            for (PyObject* pending_device : new_output_devices) Py_DECREF(pending_device);
            Py_DECREF(cluster_sequence);
            Py_DECREF(remote_clusters);
            Py_DECREF(um_cloud_printers);
            Py_DECREF(abstract_clusters);
            Py_DECREF(api_client);
            Py_DECREF(application);
            Py_DECREF(machine_manager);
            return -1;
        }
        Py_DECREF(update_progress_result);

        int created = 0;
        if (cloud_output_device_manager_create_machine_from_discovered_device_impl(manager, device_id, has_active_machine == 0, &created) != 0)
        {
            Py_DECREF(device_id);
            Py_DECREF(new_devices_added);
            Py_DECREF(message);
            for (PyObject* pending_device : new_output_devices) Py_DECREF(pending_device);
            Py_DECREF(cluster_sequence);
            Py_DECREF(remote_clusters);
            Py_DECREF(um_cloud_printers);
            Py_DECREF(abstract_clusters);
            Py_DECREF(api_client);
            Py_DECREF(application);
            Py_DECREF(machine_manager);
            return -1;
        }
        if (created != 0 && PyList_Append(new_devices_added, output_device) != 0)
        {
            Py_DECREF(device_id);
            Py_DECREF(new_devices_added);
            Py_DECREF(message);
            for (PyObject* pending_device : new_output_devices) Py_DECREF(pending_device);
            Py_DECREF(cluster_sequence);
            Py_DECREF(remote_clusters);
            Py_DECREF(um_cloud_printers);
            Py_DECREF(abstract_clusters);
            Py_DECREF(api_client);
            Py_DECREF(application);
            Py_DECREF(machine_manager);
            return -1;
        }
        Py_DECREF(device_id);
    }

    PyObject* all_new_devices = PyList_New(static_cast<Py_ssize_t>(new_output_devices.size()));
    if (all_new_devices == nullptr)
    {
        Py_DECREF(new_devices_added);
        Py_DECREF(message);
        for (PyObject* pending_device : new_output_devices) Py_DECREF(pending_device);
        Py_DECREF(cluster_sequence);
        Py_DECREF(remote_clusters);
        Py_DECREF(um_cloud_printers);
        Py_DECREF(abstract_clusters);
        Py_DECREF(api_client);
        Py_DECREF(application);
        Py_DECREF(machine_manager);
        return -1;
    }
    for (Py_ssize_t index = 0; index < static_cast<Py_ssize_t>(new_output_devices.size()); ++index)
    {
        PyObject* output_device = new_output_devices[static_cast<size_t>(index)];
        Py_INCREF(output_device);
        PyList_SET_ITEM(all_new_devices, index, output_device);
    }
    PyObject* finalize_result = PyObject_CallMethod(message, "finalize", "OO", new_devices_added, all_new_devices);
    Py_DECREF(all_new_devices);
    Py_DECREF(new_devices_added);
    Py_DECREF(message);
    for (PyObject* pending_device : new_output_devices) Py_DECREF(pending_device);
    Py_DECREF(cluster_sequence);
    Py_DECREF(remote_clusters);
    Py_DECREF(um_cloud_printers);
    Py_DECREF(abstract_clusters);
    Py_DECREF(api_client);
    Py_DECREF(application);
    Py_DECREF(machine_manager);
    if (finalize_result == nullptr)
    {
        return -1;
    }
    Py_DECREF(finalize_result);
    return 0;
}

PyObject* cloud_output_device_manager_get_remote_clusters(PyObject*, PyObject* args);
PyObject* cloud_output_device_manager_on_get_remote_clusters_finished(PyObject*, PyObject* args);
PyObject* cloud_output_device_manager_on_removed_printers_message_action_triggered(PyObject*, PyObject* args);

PyObject* cloud_output_device_manager_create_machine_stacks(PyObject*, PyObject* args)
{
    PyObject* manager = nullptr;
    PyObject* discovered_clusters = nullptr;
    if (!PyArg_ParseTuple(args, "OO:cloud_output_device_manager_create_machine_stacks", &manager, &discovered_clusters))
    {
        return nullptr;
    }
    if (cloud_output_device_manager_create_machine_stacks_impl(manager, discovered_clusters) != 0)
    {
        return nullptr;
    }
    Py_RETURN_NONE;
}

PyObject* cloud_output_device_manager_update_outdated_machine(PyObject*, PyObject* args)
{
    PyObject* manager = nullptr;
    PyObject* outdated_machine = nullptr;
    PyObject* new_cloud_output_device = nullptr;
    if (!PyArg_ParseTuple(args, "OOO:cloud_output_device_manager_update_outdated_machine", &manager, &outdated_machine, &new_cloud_output_device))
    {
        return nullptr;
    }
    if (cloud_output_device_manager_update_outdated_machine_impl(manager, outdated_machine, new_cloud_output_device) != 0)
    {
        return nullptr;
    }
    Py_RETURN_NONE;
}

PyObject* cloud_output_device_manager_create_machine_from_discovered_device(PyObject*, PyObject* args)
{
    PyObject* manager = nullptr;
    PyObject* key = nullptr;
    int activate = 1;
    if (!PyArg_ParseTuple(args, "OOp:cloud_output_device_manager_create_machine_from_discovered_device", &manager, &key, &activate))
    {
        return nullptr;
    }
    int created = 0;
    if (cloud_output_device_manager_create_machine_from_discovered_device_impl(manager, key, activate != 0, &created) != 0)
    {
        return nullptr;
    }
    if (created != 0)
    {
        Py_RETURN_TRUE;
    }
    Py_RETURN_FALSE;
}

PyObject* cloud_output_device_manager_connect_to_active_machine(PyObject*, PyObject* args)
{
    PyObject* manager = nullptr;
    if (!PyArg_ParseTuple(args, "O:cloud_output_device_manager_connect_to_active_machine", &manager))
    {
        return nullptr;
    }
    if (cloud_output_device_manager_connect_to_active_machine_impl(manager) != 0)
    {
        return nullptr;
    }
    Py_RETURN_NONE;
}

PyObject* cloud_output_device_manager_set_output_device_metadata(PyObject*, PyObject* args)
{
    PyObject* manager = nullptr;
    PyObject* device = nullptr;
    PyObject* machine = nullptr;
    if (!PyArg_ParseTuple(args, "OOO:cloud_output_device_manager_set_output_device_metadata", &manager, &device, &machine))
    {
        return nullptr;
    }
    if (cloud_output_device_manager_set_output_device_metadata_impl(manager, device, machine) != 0)
    {
        return nullptr;
    }
    Py_RETURN_NONE;
}

PyObject* cloud_output_device_manager_connect_to_abstract_output_device(PyObject*, PyObject* args)
{
    PyObject* manager = nullptr;
    PyObject* device = nullptr;
    PyObject* machine = nullptr;
    if (!PyArg_ParseTuple(args, "OOO:cloud_output_device_manager_connect_to_abstract_output_device", &manager, &device, &machine))
    {
        return nullptr;
    }
    (void) manager;
    if (cloud_output_device_manager_connect_to_abstract_output_device_impl(device, machine) != 0)
    {
        return nullptr;
    }
    Py_RETURN_NONE;
}

PyObject* cloud_output_device_manager_connect_to_output_device(PyObject*, PyObject* args)
{
    PyObject* manager = nullptr;
    PyObject* device = nullptr;
    PyObject* machine = nullptr;
    if (!PyArg_ParseTuple(args, "OOO:cloud_output_device_manager_connect_to_output_device", &manager, &device, &machine))
    {
        return nullptr;
    }
    if (cloud_output_device_manager_connect_to_output_device_impl(manager, device, machine) != 0)
    {
        return nullptr;
    }
    Py_RETURN_NONE;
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

    PyObject* get_clusters_args = PyTuple_Pack(1, manager);
    PyObject* get_clusters_result = get_clusters_args != nullptr ? cloud_output_device_manager_get_remote_clusters(nullptr, get_clusters_args) : nullptr;
    Py_XDECREF(get_clusters_args);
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
    PyObject* finish_args = empty_clusters != nullptr ? PyTuple_Pack(2, manager, empty_clusters) : nullptr;
    PyObject* finish_result = finish_args != nullptr ? cloud_output_device_manager_on_get_remote_clusters_finished(nullptr, finish_args) : nullptr;
    Py_XDECREF(finish_args);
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

    if (cloud_output_device_manager_connect_to_active_machine_impl(manager) != 0)
    {
        return nullptr;
    }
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

    PyObject* helper_args = PyTuple_Pack(1, manager);
    PyObject* result = helper_args != nullptr
        ? (logged_in != 0 ? cloud_output_device_manager_start(nullptr, helper_args)
                          : cloud_output_device_manager_stop(nullptr, helper_args))
        : nullptr;
    Py_XDECREF(helper_args);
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

PyObject* cloud_output_device_manager_on_removed_printers_message_action_triggered(PyObject*, PyObject* args)
{
    PyObject* manager = nullptr;
    PyObject* removed_printers_message = nullptr;
    PyObject* action = nullptr;
    if (!PyArg_ParseTuple(args, "OOO:cloud_output_device_manager_on_removed_printers_message_action_triggered", &manager, &removed_printers_message, &action))
    {
        return nullptr;
    }

    const int keep_action = PyUnicode_CompareWithASCIIString(action, "keep_printer_configurations_action");
    if (keep_action < 0)
    {
        return nullptr;
    }
    if (keep_action == 0)
    {
        PyObject* hide_result = PyObject_CallMethod(removed_printers_message, "hide", nullptr);
        if (hide_result == nullptr)
        {
            return nullptr;
        }
        Py_DECREF(hide_result);
        Py_RETURN_NONE;
    }

    const int remove_action = PyUnicode_CompareWithASCIIString(action, "remove_printers_action");
    if (remove_action < 0)
    {
        return nullptr;
    }
    if (remove_action != 0)
    {
        Py_RETURN_NONE;
    }

    PyObject* application = cloud_output_device_manager_get_application_instance();
    PyObject* machine_manager = application != nullptr ? PyObject_CallMethod(application, "getMachineManager", nullptr) : nullptr;
    PyObject* container_registry = application != nullptr ? PyObject_CallMethod(application, "getContainerRegistry", nullptr) : nullptr;
    PyObject* reported_device_ids = PyObject_GetAttrString(manager, "reported_device_ids");
    PyObject* reported_sequence = reported_device_ids != nullptr ? PySequence_Fast(reported_device_ids, "reported device ids must be a sequence") : nullptr;
    PyObject* um_cloud_printers = reported_sequence != nullptr ? PyObject_GetAttrString(manager, "_um_cloud_printers") : nullptr;
    PyObject* remove_printers_ids = PySet_New(nullptr);
    if (application == nullptr || machine_manager == nullptr || container_registry == nullptr || reported_device_ids == nullptr ||
        reported_sequence == nullptr || um_cloud_printers == nullptr || remove_printers_ids == nullptr)
    {
        Py_XDECREF(remove_printers_ids);
        Py_XDECREF(um_cloud_printers);
        Py_XDECREF(reported_sequence);
        Py_XDECREF(reported_device_ids);
        Py_XDECREF(container_registry);
        Py_XDECREF(machine_manager);
        Py_XDECREF(application);
        return nullptr;
    }

    const Py_ssize_t reported_count = PySequence_Fast_GET_SIZE(reported_sequence);
    for (Py_ssize_t index = 0; index < reported_count; ++index)
    {
        PyObject* device_id = PySequence_Fast_GET_ITEM(reported_sequence, index);
        PyObject* printer_stack = PyDict_GetItemWithError(um_cloud_printers, device_id);
        if (printer_stack == nullptr && PyErr_Occurred())
        {
            Py_DECREF(remove_printers_ids);
            Py_DECREF(um_cloud_printers);
            Py_DECREF(reported_sequence);
            Py_DECREF(reported_device_ids);
            Py_DECREF(container_registry);
            Py_DECREF(machine_manager);
            Py_DECREF(application);
            return nullptr;
        }
        if (printer_stack == nullptr)
        {
            continue;
        }
        PyObject* machine_id = PyObject_CallMethod(printer_stack, "getId", nullptr);
        if (machine_id == nullptr)
        {
            Py_DECREF(remove_printers_ids);
            Py_DECREF(um_cloud_printers);
            Py_DECREF(reported_sequence);
            Py_DECREF(reported_device_ids);
            Py_DECREF(container_registry);
            Py_DECREF(machine_manager);
            Py_DECREF(application);
            return nullptr;
        }
        if (PySet_Add(remove_printers_ids, machine_id) != 0)
        {
            Py_DECREF(machine_id);
            Py_DECREF(remove_printers_ids);
            Py_DECREF(um_cloud_printers);
            Py_DECREF(reported_sequence);
            Py_DECREF(reported_device_ids);
            Py_DECREF(container_registry);
            Py_DECREF(machine_manager);
            Py_DECREF(application);
            return nullptr;
        }
        Py_DECREF(machine_id);
    }

    PyObject* find_container_stacks = PyObject_GetAttrString(container_registry, "findContainerStacks");
    PyObject* empty_args = find_container_stacks != nullptr ? PyTuple_New(0) : nullptr;
    PyObject* find_kwargs = empty_args != nullptr ? Py_BuildValue("{s:s}", "type", "machine") : nullptr;
    PyObject* all_machine_stacks = (find_container_stacks != nullptr && empty_args != nullptr && find_kwargs != nullptr)
        ? PyObject_Call(find_container_stacks, empty_args, find_kwargs)
        : nullptr;
    Py_XDECREF(find_kwargs);
    Py_XDECREF(empty_args);
    Py_XDECREF(find_container_stacks);
    PyObject* all_machine_sequence = all_machine_stacks != nullptr ? PySequence_Fast(all_machine_stacks, "machine stacks must be a sequence") : nullptr;
    PyObject* all_ids = PySet_New(nullptr);
    PyObject* i18n_catalog = all_ids != nullptr ? PyObject_GetAttrString(manager, "i18n_catalog") : nullptr;
    if (all_machine_stacks == nullptr || all_machine_sequence == nullptr || all_ids == nullptr || i18n_catalog == nullptr)
    {
        Py_XDECREF(i18n_catalog);
        Py_XDECREF(all_ids);
        Py_XDECREF(all_machine_sequence);
        Py_XDECREF(all_machine_stacks);
        Py_DECREF(remove_printers_ids);
        Py_DECREF(um_cloud_printers);
        Py_DECREF(reported_sequence);
        Py_DECREF(reported_device_ids);
        Py_DECREF(container_registry);
        Py_DECREF(machine_manager);
        Py_DECREF(application);
        return nullptr;
    }

    const Py_ssize_t machine_count = PySequence_Fast_GET_SIZE(all_machine_sequence);
    for (Py_ssize_t index = 0; index < machine_count; ++index)
    {
        PyObject* machine = PySequence_Fast_GET_ITEM(all_machine_sequence, index);
        PyObject* machine_id = PyObject_CallMethod(machine, "getId", nullptr);
        if (machine_id == nullptr)
        {
            Py_DECREF(i18n_catalog);
            Py_DECREF(all_ids);
            Py_DECREF(all_machine_sequence);
            Py_DECREF(all_machine_stacks);
            Py_DECREF(remove_printers_ids);
            Py_DECREF(um_cloud_printers);
            Py_DECREF(reported_sequence);
            Py_DECREF(reported_device_ids);
            Py_DECREF(container_registry);
            Py_DECREF(machine_manager);
            Py_DECREF(application);
            return nullptr;
        }
        if (PySet_Add(all_ids, machine_id) != 0)
        {
            Py_DECREF(machine_id);
            Py_DECREF(i18n_catalog);
            Py_DECREF(all_ids);
            Py_DECREF(all_machine_sequence);
            Py_DECREF(all_machine_stacks);
            Py_DECREF(remove_printers_ids);
            Py_DECREF(um_cloud_printers);
            Py_DECREF(reported_sequence);
            Py_DECREF(reported_device_ids);
            Py_DECREF(container_registry);
            Py_DECREF(machine_manager);
            Py_DECREF(application);
            return nullptr;
        }
        Py_DECREF(machine_id);
    }

    const Py_ssize_t remove_printer_count = PySet_Size(remove_printers_ids);
    if (remove_printer_count < 0)
    {
        Py_DECREF(i18n_catalog);
        Py_DECREF(all_ids);
        Py_DECREF(all_machine_sequence);
        Py_DECREF(all_machine_stacks);
        Py_DECREF(remove_printers_ids);
        Py_DECREF(um_cloud_printers);
        Py_DECREF(reported_sequence);
        Py_DECREF(reported_device_ids);
        Py_DECREF(container_registry);
        Py_DECREF(machine_manager);
        Py_DECREF(application);
        return nullptr;
    }

    PyObject* question_title = PyObject_CallMethod(i18n_catalog, "i18nc", "ss", "@title:window", "Remove printers?");
    PyObject* question_content = question_title != nullptr
        ? PyObject_CallMethod(
            i18n_catalog,
            "i18ncp",
            "sssn",
            "@label",
            "You are about to remove {0} printer from Cura. This action cannot be undone.\nAre you sure you want to continue?",
            "You are about to remove {0} printers from Cura. This action cannot be undone.\nAre you sure you want to continue?",
            remove_printer_count)
        : nullptr;
    if (question_title == nullptr || question_content == nullptr)
    {
        Py_XDECREF(question_content);
        Py_XDECREF(question_title);
        Py_DECREF(i18n_catalog);
        Py_DECREF(all_ids);
        Py_DECREF(all_machine_sequence);
        Py_DECREF(all_machine_stacks);
        Py_DECREF(remove_printers_ids);
        Py_DECREF(um_cloud_printers);
        Py_DECREF(reported_sequence);
        Py_DECREF(reported_device_ids);
        Py_DECREF(container_registry);
        Py_DECREF(machine_manager);
        Py_DECREF(application);
        return nullptr;
    }

    const int removing_all_printers = PyObject_RichCompareBool(remove_printers_ids, all_ids, Py_EQ);
    if (removing_all_printers < 0)
    {
        Py_DECREF(question_content);
        Py_DECREF(question_title);
        Py_DECREF(i18n_catalog);
        Py_DECREF(all_ids);
        Py_DECREF(all_machine_sequence);
        Py_DECREF(all_machine_stacks);
        Py_DECREF(remove_printers_ids);
        Py_DECREF(um_cloud_printers);
        Py_DECREF(reported_sequence);
        Py_DECREF(reported_device_ids);
        Py_DECREF(container_registry);
        Py_DECREF(machine_manager);
        Py_DECREF(application);
        return nullptr;
    }
    if (removing_all_printers == 1)
    {
        PyObject* all_content = PyObject_CallMethod(
            i18n_catalog,
            "i18nc",
            "ss",
            "@label",
            "You are about to remove all printers from Cura. This action cannot be undone.\nAre you sure you want to continue?");
        if (all_content == nullptr)
        {
            Py_DECREF(question_content);
            Py_DECREF(question_title);
            Py_DECREF(i18n_catalog);
            Py_DECREF(all_ids);
            Py_DECREF(all_machine_sequence);
            Py_DECREF(all_machine_stacks);
            Py_DECREF(remove_printers_ids);
            Py_DECREF(um_cloud_printers);
            Py_DECREF(reported_sequence);
            Py_DECREF(reported_device_ids);
            Py_DECREF(container_registry);
            Py_DECREF(machine_manager);
            Py_DECREF(application);
            return nullptr;
        }
        Py_DECREF(question_content);
        question_content = all_content;
    }

    PyObject* message_box_class = import_attr("PyQt6.QtWidgets", "QMessageBox");
    PyObject* question_result = message_box_class != nullptr
        ? PyObject_CallMethod(message_box_class, "question", "OOO", Py_None, question_title, question_content)
        : nullptr;
    PyObject* standard_button = message_box_class != nullptr ? PyObject_GetAttrString(message_box_class, "StandardButton") : nullptr;
    PyObject* no_button = standard_button != nullptr ? PyObject_GetAttrString(standard_button, "No") : nullptr;
    Py_XDECREF(message_box_class);
    Py_XDECREF(standard_button);
    Py_DECREF(question_content);
    Py_DECREF(question_title);
    Py_DECREF(i18n_catalog);
    Py_DECREF(all_ids);
    Py_DECREF(all_machine_sequence);
    Py_DECREF(all_machine_stacks);
    Py_DECREF(remove_printers_ids);
    if (question_result == nullptr || no_button == nullptr)
    {
        Py_XDECREF(no_button);
        Py_XDECREF(question_result);
        Py_DECREF(um_cloud_printers);
        Py_DECREF(reported_sequence);
        Py_DECREF(reported_device_ids);
        Py_DECREF(container_registry);
        Py_DECREF(machine_manager);
        Py_DECREF(application);
        return nullptr;
    }

    const int answered_no = PyObject_RichCompareBool(question_result, no_button, Py_EQ);
    Py_DECREF(no_button);
    Py_DECREF(question_result);
    if (answered_no < 0)
    {
        Py_DECREF(um_cloud_printers);
        Py_DECREF(reported_sequence);
        Py_DECREF(reported_device_ids);
        Py_DECREF(container_registry);
        Py_DECREF(machine_manager);
        Py_DECREF(application);
        return nullptr;
    }
    if (answered_no == 1)
    {
        Py_DECREF(um_cloud_printers);
        Py_DECREF(reported_sequence);
        Py_DECREF(reported_device_ids);
        Py_DECREF(container_registry);
        Py_DECREF(machine_manager);
        Py_DECREF(application);
        Py_RETURN_NONE;
    }

    for (Py_ssize_t index = 0; index < reported_count; ++index)
    {
        PyObject* device_id = PySequence_Fast_GET_ITEM(reported_sequence, index);
        PyObject* printer_stack = PyDict_GetItemWithError(um_cloud_printers, device_id);
        if (printer_stack == nullptr && PyErr_Occurred())
        {
            Py_DECREF(um_cloud_printers);
            Py_DECREF(reported_sequence);
            Py_DECREF(reported_device_ids);
            Py_DECREF(container_registry);
            Py_DECREF(machine_manager);
            Py_DECREF(application);
            return nullptr;
        }
        if (printer_stack == nullptr)
        {
            continue;
        }
        PyObject* machine_id = PyObject_CallMethod(printer_stack, "getId", nullptr);
        PyObject* set_active = machine_id != nullptr ? PyObject_CallMethod(machine_manager, "setActiveMachine", "O", machine_id) : nullptr;
        PyObject* remove_machine = set_active != nullptr ? PyObject_CallMethod(machine_manager, "removeMachine", "O", machine_id) : nullptr;
        Py_XDECREF(set_active);
        Py_XDECREF(machine_id);
        if (remove_machine == nullptr)
        {
            Py_XDECREF(remove_machine);
            Py_DECREF(um_cloud_printers);
            Py_DECREF(reported_sequence);
            Py_DECREF(reported_device_ids);
            Py_DECREF(container_registry);
            Py_DECREF(machine_manager);
            Py_DECREF(application);
            return nullptr;
        }
        Py_DECREF(remove_machine);
    }

    Py_DECREF(um_cloud_printers);
    Py_DECREF(reported_sequence);
    Py_DECREF(reported_device_ids);
    Py_DECREF(container_registry);
    Py_DECREF(machine_manager);
    Py_DECREF(application);

    PyObject* hide_result = PyObject_CallMethod(removed_printers_message, "hide", nullptr);
    if (hide_result == nullptr)
    {
        return nullptr;
    }
    Py_DECREF(hide_result);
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

    if (cloud_output_device_manager_create_machine_stacks_impl(manager, new_clusters) != 0)
    {
        Py_DECREF(cluster_sequence);
        Py_DECREF(new_clusters);
        Py_DECREF(all_clusters);
        Py_DECREF(online_clusters);
        Py_DECREF(remote_clusters);
        Py_DECREF(um_cloud_printers);
        return nullptr;
    }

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
        PyObject* callback = PyObject_GetAttrString(manager, "_removed_printers_message_callback");
        if (callback == nullptr)
        {
            PyErr_Clear();
            Py_INCREF(Py_None);
            callback = Py_None;
        }
        PyObject* disconnect_result = (action_triggered != nullptr && callback != Py_None)
            ? PyObject_CallMethod(action_triggered, "disconnect", "O", callback)
            : Py_NewRef(Py_None);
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
        if (cloud_output_device_manager_connect_to_active_machine_impl(manager) != 0)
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
    return Py_BuildValue("{s:s,s:O,s:O,s:s,s:s,s:s,s:(ss),s:(sss),s:O}",
                         "abi", "cura.native.plugin.v1",
                         "python_plugins_required", Py_False,
                         "legacy_python_plugins_supported", Py_True,
                         "registration", "side_by_side",
                         "new_surface_registration", "native_only",
                         "new_surface_python_translation", "marketplace_translation",
                         "legacy_python_surface_scope", "marketplace_translation", "third_party_plugin_translation",
                         "capabilities", "plugin_api_descriptor", "bridge_event", "wrap_native_handle",
                         "loadable_without_plugin_imports", Py_True);
}

PyObject* plugin_entry_empty_metadata(PyObject*, PyObject*)
{
    return PyDict_New();
}

PyObject* plugin_entry_build_string_set(std::initializer_list<const char*> values)
{
    PyObject* result = PySet_New(nullptr);
    if (result == nullptr)
    {
        return nullptr;
    }

    for (const char* value : values)
    {
        PyObject* item = PyUnicode_FromString(value);
        if (item == nullptr || PySet_Add(result, item) != 0)
        {
            Py_XDECREF(item);
            Py_DECREF(result);
            return nullptr;
        }
        Py_DECREF(item);
    }

    return result;
}

PyObject* plugin_entry_build_source_metadata(PyObject* get_version, std::initializer_list<const char*> locations)
{
    PyObject* location_set = plugin_entry_build_string_set(locations);
    if (location_set == nullptr)
    {
        return nullptr;
    }

    PyObject* metadata = Py_BuildValue("{s:O,s:O}", "get_version", get_version, "location", location_set);
    Py_DECREF(location_set);
    return metadata;
}

PyObject* plugin_entry_register_cura_drive(PyObject*, PyObject* args)
{
    PyObject* app = nullptr;
    if (!PyArg_ParseTuple(args, "O:plugin_entry_register_cura_drive", &app))
    {
        return nullptr;
    }

    PyObject* extension_class = import_bundled_plugin_attr("CuraDrive", "src.DrivePluginExtension", "DrivePluginExtension");
    PyObject* extension = extension_class != nullptr ? PyObject_CallObject(extension_class, nullptr) : nullptr;
    Py_XDECREF(extension_class);
    if (extension == nullptr)
    {
        return nullptr;
    }

    PyObject* registered = PyDict_New();
    if (registered == nullptr || PyDict_SetItemString(registered, "extension", extension) != 0)
    {
        Py_DECREF(extension);
        Py_XDECREF(registered);
        return nullptr;
    }

    Py_DECREF(extension);
    return registered;
}

PyObject* plugin_entry_register_firmware_update_checker(PyObject*, PyObject* args)
{
    PyObject* app = nullptr;
    if (!PyArg_ParseTuple(args, "O:plugin_entry_register_firmware_update_checker", &app))
    {
        return nullptr;
    }

    PyObject* checker_class = import_bundled_plugin_attr("FirmwareUpdateChecker", "FirmwareUpdateChecker", "FirmwareUpdateChecker");
    PyObject* checker = checker_class != nullptr ? PyObject_CallObject(checker_class, nullptr) : nullptr;
    Py_XDECREF(checker_class);
    if (checker == nullptr)
    {
        return nullptr;
    }

    PyObject* registered = PyDict_New();
    if (registered == nullptr || PyDict_SetItemString(registered, "extension", checker) != 0)
    {
        Py_DECREF(checker);
        Py_XDECREF(registered);
        return nullptr;
    }

    Py_DECREF(checker);
    return registered;
}

PyObject* plugin_entry_3dconnexion_metadata(PyObject*, PyObject*)
{
    return Py_BuildValue("{s:{s:O}}", "tool", "visible", Py_False);
}

PyObject* plugin_entry_register_3dconnexion(PyObject*, PyObject* args)
{
    PyObject* app = nullptr;
    if (!PyArg_ParseTuple(args, "O:plugin_entry_register_3dconnexion", &app))
    {
        return nullptr;
    }

    PyObject* navlib_client_class = import_bundled_plugin_attr("3DConnexion", "NavlibClient", "NavlibClient");
    PyObject* controller = navlib_client_class != nullptr ? PyObject_CallMethod(app, "getController", nullptr) : nullptr;
    PyObject* scene = controller != nullptr ? PyObject_CallMethod(controller, "getScene", nullptr) : nullptr;
    PyObject* renderer = scene != nullptr ? PyObject_CallMethod(app, "getRenderer", nullptr) : nullptr;
    PyObject* tool = renderer != nullptr ? PyObject_CallFunctionObjArgs(navlib_client_class, scene, renderer, nullptr) : nullptr;
    Py_XDECREF(navlib_client_class);
    Py_XDECREF(controller);
    Py_XDECREF(scene);
    Py_XDECREF(renderer);
    if (tool == nullptr)
    {
        PyObject *type = nullptr, *value = nullptr, *traceback = nullptr;
        PyErr_Fetch(&type, &value, &traceback);
        PyErr_NormalizeException(&type, &value, &traceback);

        PyObject* logger_class = import_attr("UM.Logger", "Logger");
        PyObject* error_text = value != nullptr ? PyObject_Str(value) : PyUnicode_FromString("unknown error");
        PyObject* message = error_text != nullptr ? PyUnicode_FromFormat("Unable to load 3Dconnexion library: %U", error_text) : nullptr;
        PyObject* log_result = logger_class != nullptr && message != nullptr ? PyObject_CallMethod(logger_class, "warning", "O", message) : nullptr;
        Py_XDECREF(log_result);
        Py_XDECREF(message);
        Py_XDECREF(error_text);
        Py_XDECREF(logger_class);
        Py_XDECREF(type);
        Py_XDECREF(value);
        Py_XDECREF(traceback);
        PyErr_Clear();
        return PyDict_New();
    }

    PyObject* registered = PyDict_New();
    if (registered == nullptr || PyDict_SetItemString(registered, "tool", tool) != 0)
    {
        Py_DECREF(tool);
        Py_XDECREF(registered);
        return nullptr;
    }

    Py_DECREF(tool);
    return registered;
}

PyObject* plugin_entry_register_marketplace(PyObject*, PyObject* args)
{
    PyObject* app = nullptr;
    if (!PyArg_ParseTuple(args, "O:plugin_entry_register_marketplace", &app))
    {
        return nullptr;
    }

    PyObject* sync_class = import_bundled_plugin_attr("Marketplace", "CloudSync.SyncOrchestrator", "SyncOrchestrator");
    PyObject* marketplace_class = sync_class != nullptr ? import_bundled_plugin_attr("Marketplace", "Marketplace", "Marketplace") : nullptr;
    PyObject* sync = sync_class != nullptr ? PyObject_CallFunctionObjArgs(sync_class, app, nullptr) : nullptr;
    PyObject* marketplace = sync != nullptr && marketplace_class != nullptr ? PyObject_CallObject(marketplace_class, nullptr) : nullptr;
    Py_XDECREF(sync_class);
    Py_XDECREF(marketplace_class);
    if (sync == nullptr || marketplace == nullptr)
    {
        Py_XDECREF(sync);
        Py_XDECREF(marketplace);
        return nullptr;
    }

    PyObject* extensions = PyList_New(2);
    if (extensions == nullptr)
    {
        Py_DECREF(sync);
        Py_DECREF(marketplace);
        return nullptr;
    }
    PyList_SET_ITEM(extensions, 0, sync);
    PyList_SET_ITEM(extensions, 1, marketplace);

    PyObject* registered = PyDict_New();
    if (registered == nullptr || PyDict_SetItemString(registered, "extension", extensions) != 0)
    {
        Py_DECREF(extensions);
        Py_XDECREF(registered);
        return nullptr;
    }

    Py_DECREF(extensions);
    return registered;
}

PyObject* plugin_entry_3mf_writer_metadata(PyObject*, PyObject*)
{
    PyObject* imported_flag = import_bundled_plugin_attr("3MFWriter", "threemf_writer_was_imported");
    if (imported_flag == nullptr)
    {
        return nullptr;
    }

    const int writer_imported = PyObject_IsTrue(imported_flag);
    Py_DECREF(imported_flag);
    if (writer_imported < 0)
    {
        return nullptr;
    }
    if (!writer_imported)
    {
        return PyDict_New();
    }

    PyObject* translate = import_bundled_plugin_attr("3MFWriter", "i18n_catalog");
    PyObject* writer_class = translate != nullptr ? import_bundled_plugin_attr("3MFWriter", "ThreeMFWriter", "ThreeMFWriter") : nullptr;
    PyObject* workspace_writer_class = writer_class != nullptr ? import_bundled_plugin_attr("3MFWriter", "ThreeMFWorkspaceWriter", "ThreeMFWorkspaceWriter") : nullptr;
    PyObject* mesh_description = translate != nullptr ? PyObject_CallMethod(translate, "i18nc", "ss", "@item:inlistbox", "3MF file") : nullptr;
    PyObject* project_description = mesh_description != nullptr ? PyObject_CallMethod(translate, "i18nc", "ss", "@item:inlistbox", "Cura Project 3MF file") : nullptr;
    PyObject* ucp_description = project_description != nullptr ? PyObject_CallMethod(translate, "i18nc", "ss", "@item:inlistbox", "Universal Cura Project") : nullptr;
    PyObject* writer_output_mode = writer_class != nullptr ? PyObject_GetAttrString(writer_class, "OutputMode") : nullptr;
    PyObject* writer_binary_mode = writer_output_mode != nullptr ? PyObject_GetAttrString(writer_output_mode, "BinaryMode") : nullptr;
    PyObject* workspace_output_mode = workspace_writer_class != nullptr ? PyObject_GetAttrString(workspace_writer_class, "OutputMode") : nullptr;
    PyObject* workspace_binary_mode = workspace_output_mode != nullptr ? PyObject_GetAttrString(workspace_output_mode, "BinaryMode") : nullptr;
    Py_XDECREF(translate);
    Py_XDECREF(writer_class);
    Py_XDECREF(workspace_writer_class);
    Py_XDECREF(writer_output_mode);
    Py_XDECREF(workspace_output_mode);
    if (mesh_description == nullptr || project_description == nullptr || ucp_description == nullptr || writer_binary_mode == nullptr || workspace_binary_mode == nullptr)
    {
        Py_XDECREF(mesh_description);
        Py_XDECREF(project_description);
        Py_XDECREF(ucp_description);
        Py_XDECREF(writer_binary_mode);
        Py_XDECREF(workspace_binary_mode);
        return nullptr;
    }

    PyObject* metadata = Py_BuildValue(
        "{s:{s:[{s:s,s:O,s:s,s:O}]},s:{s:[{s:s,s:O,s:s,s:O},{s:s,s:O,s:s,s:O}]}}",
        "mesh_writer",
        "output",
        "extension", "3mf",
        "description", mesh_description,
        "mime_type", "application/vnd.ms-package.3dmanufacturing-3dmodel+xml",
        "mode", writer_binary_mode,
        "workspace_writer",
        "output",
        "extension", "3mf",
        "description", project_description,
        "mime_type", "application/vnd.ms-package.3dmanufacturing-3dmodel+xml",
        "mode", workspace_binary_mode,
        "extension", "3mf",
        "description", ucp_description,
        "mime_type", "application/x-ucp",
        "mode", workspace_binary_mode
    );
    Py_DECREF(mesh_description);
    Py_DECREF(project_description);
    Py_DECREF(ucp_description);
    Py_DECREF(writer_binary_mode);
    Py_DECREF(workspace_binary_mode);
    return metadata;
}

PyObject* plugin_entry_register_removable_drive_output_device(PyObject*, PyObject* args)
{
    PyObject* app = nullptr;
    if (!PyArg_ParseTuple(args, "O:plugin_entry_register_removable_drive_output_device", &app))
    {
        return nullptr;
    }

    PyObject* platform = import_attr("UM.Platform", "Platform");
    if (platform == nullptr)
    {
        return nullptr;
    }

    PyObject* is_windows_value = PyObject_CallMethod(platform, "isWindows", nullptr);
    const bool is_windows = is_windows_value != nullptr && PyObject_IsTrue(is_windows_value) == 1;
    Py_XDECREF(is_windows_value);
    if (is_windows_value == nullptr || PyErr_Occurred())
    {
        Py_DECREF(platform);
        return nullptr;
    }

    PyObject* is_osx_value = !is_windows ? PyObject_CallMethod(platform, "isOSX", nullptr) : nullptr;
    const bool is_osx = is_osx_value != nullptr && PyObject_IsTrue(is_osx_value) == 1;
    Py_XDECREF(is_osx_value);
    if ((!is_windows && is_osx_value == nullptr) || PyErr_Occurred())
    {
        Py_DECREF(platform);
        return nullptr;
    }

    PyObject* is_linux_value = !is_windows && !is_osx ? PyObject_CallMethod(platform, "isLinux", nullptr) : nullptr;
    const bool is_linux = is_linux_value != nullptr && PyObject_IsTrue(is_linux_value) == 1;
    Py_XDECREF(is_linux_value);
    if ((!is_windows && !is_osx && is_linux_value == nullptr) || PyErr_Occurred())
    {
        Py_DECREF(platform);
        return nullptr;
    }
    Py_DECREF(platform);

    const char* submodule_path = nullptr;
    const char* class_name = nullptr;
    if (is_windows)
    {
        submodule_path = "WindowsRemovableDrivePlugin";
        class_name = "WindowsRemovableDrivePlugin";
    }
    else if (is_osx)
    {
        submodule_path = "OSXRemovableDrivePlugin";
        class_name = "OSXRemovableDrivePlugin";
    }
    else if (is_linux)
    {
        submodule_path = "LinuxRemovableDrivePlugin";
        class_name = "LinuxRemovableDrivePlugin";
    }
    else
    {
        PyObject* logger_class = import_attr("UM.Logger", "Logger");
        PyObject* log_result = logger_class != nullptr
            ? PyObject_CallMethod(logger_class, "log", "ss", "e", "Unsupported system, thus no removable device hotplugging support available.")
            : nullptr;
        Py_XDECREF(log_result);
        Py_XDECREF(logger_class);
        return PyDict_New();
    }

    PyObject* plugin_class = import_bundled_plugin_attr("RemovableDriveOutputDevice", submodule_path, class_name);
    PyObject* output_device = plugin_class != nullptr ? PyObject_CallObject(plugin_class, nullptr) : nullptr;
    Py_XDECREF(plugin_class);
    if (output_device == nullptr)
    {
        return nullptr;
    }

    PyObject* registered = PyDict_New();
    if (registered == nullptr || PyDict_SetItemString(registered, "output_device", output_device) != 0)
    {
        Py_DECREF(output_device);
        Py_XDECREF(registered);
        return nullptr;
    }

    Py_DECREF(output_device);
    return registered;
}

PyObject* plugin_entry_register_3mf_writer(PyObject*, PyObject* args)
{
    PyObject* app = nullptr;
    if (!PyArg_ParseTuple(args, "O:plugin_entry_register_3mf_writer", &app))
    {
        return nullptr;
    }

    PyObject* sys_modules = import_attr("sys", "modules");
    if (sys_modules == nullptr)
    {
        return nullptr;
    }

    const int short_key_loaded = PyMapping_HasKeyString(sys_modules, "3MFWriter.ThreeMFWriter");
    const int full_key_loaded = PyMapping_HasKeyString(sys_modules, "plugins.3MFWriter.ThreeMFWriter");
    Py_DECREF(sys_modules);
    if (short_key_loaded < 0 || full_key_loaded < 0)
    {
        return nullptr;
    }
    if (short_key_loaded == 0 && full_key_loaded == 0)
    {
        return PyDict_New();
    }

    PyObject* qml_register_type = import_attr("PyQt6.QtQml", "qmlRegisterType");
    PyObject* settings_export_group = qml_register_type != nullptr ? import_bundled_plugin_attr("3MFWriter", "SettingsExportGroup", "SettingsExportGroup") : nullptr;
    PyObject* register_result = nullptr;
    if (qml_register_type != nullptr && settings_export_group != nullptr)
    {
        PyObject* qml_args = Py_BuildValue("(Osiis)", settings_export_group, "ThreeMFWriter", 1, 0, "SettingsExportGroup");
        register_result = qml_args != nullptr ? PyObject_CallObject(qml_register_type, qml_args) : nullptr;
        Py_XDECREF(qml_args);
    }
    Py_XDECREF(qml_register_type);
    Py_XDECREF(settings_export_group);
    if (register_result == nullptr)
    {
        return nullptr;
    }
    Py_DECREF(register_result);

    PyObject* mesh_writer_class = import_bundled_plugin_attr("3MFWriter", "ThreeMFWriter", "ThreeMFWriter");
    PyObject* workspace_writer_class = mesh_writer_class != nullptr ? import_bundled_plugin_attr("3MFWriter", "ThreeMFWorkspaceWriter", "ThreeMFWorkspaceWriter") : nullptr;
    PyObject* mesh_writer = mesh_writer_class != nullptr ? PyObject_CallObject(mesh_writer_class, nullptr) : nullptr;
    PyObject* workspace_writer = mesh_writer != nullptr && workspace_writer_class != nullptr ? PyObject_CallObject(workspace_writer_class, nullptr) : nullptr;
    Py_XDECREF(mesh_writer_class);
    Py_XDECREF(workspace_writer_class);
    if (mesh_writer == nullptr || workspace_writer == nullptr)
    {
        Py_XDECREF(mesh_writer);
        Py_XDECREF(workspace_writer);
        return nullptr;
    }

    PyObject* registered = PyDict_New();
    if (registered == nullptr ||
        PyDict_SetItemString(registered, "mesh_writer", mesh_writer) != 0 ||
        PyDict_SetItemString(registered, "workspace_writer", workspace_writer) != 0)
    {
        Py_DECREF(mesh_writer);
        Py_DECREF(workspace_writer);
        Py_XDECREF(registered);
        return nullptr;
    }

    Py_DECREF(mesh_writer);
    Py_DECREF(workspace_writer);
    return registered;
}

PyObject* plugin_entry_register_digital_library(PyObject*, PyObject* args)
{
    PyObject* app = nullptr;
    if (!PyArg_ParseTuple(args, "O:plugin_entry_register_digital_library", &app))
    {
        return nullptr;
    }

    PyObject* controller_class = import_bundled_plugin_attr("DigitalLibrary", "src.DigitalFactoryController", "DigitalFactoryController");
    PyObject* file_provider_class = controller_class != nullptr ? import_bundled_plugin_attr("DigitalLibrary", "src.DigitalFactoryFileProvider", "DigitalFactoryFileProvider") : nullptr;
    PyObject* output_device_class = file_provider_class != nullptr ? import_bundled_plugin_attr("DigitalLibrary", "src.DigitalFactoryOutputDevicePlugin", "DigitalFactoryOutputDevicePlugin") : nullptr;
    PyObject* controller = controller_class != nullptr ? PyObject_CallFunctionObjArgs(controller_class, app, nullptr) : nullptr;
    PyObject* file_provider = controller != nullptr && file_provider_class != nullptr ? PyObject_CallFunctionObjArgs(file_provider_class, controller, nullptr) : nullptr;
    PyObject* output_device = file_provider != nullptr && output_device_class != nullptr ? PyObject_CallFunctionObjArgs(output_device_class, controller, nullptr) : nullptr;
    Py_XDECREF(controller_class);
    Py_XDECREF(file_provider_class);
    Py_XDECREF(output_device_class);
    Py_XDECREF(controller);
    if (file_provider == nullptr || output_device == nullptr)
    {
        Py_XDECREF(file_provider);
        Py_XDECREF(output_device);
        return nullptr;
    }

    PyObject* registered = PyDict_New();
    if (registered == nullptr ||
        PyDict_SetItemString(registered, "file_provider", file_provider) != 0 ||
        PyDict_SetItemString(registered, "output_device", output_device) != 0)
    {
        Py_DECREF(file_provider);
        Py_DECREF(output_device);
        Py_XDECREF(registered);
        return nullptr;
    }

    Py_DECREF(file_provider);
    Py_DECREF(output_device);
    return registered;
}

PyObject* plugin_entry_simulation_view_metadata(PyObject*, PyObject*)
{
    PyObject* translate = import_bundled_plugin_attr("SimulationView", "catalog");
    PyObject* name = translate != nullptr ? PyObject_CallMethod(translate, "i18nc", "ss", "@item:inlistbox", "Layer view") : nullptr;
    Py_XDECREF(translate);
    if (name == nullptr)
    {
        return nullptr;
    }

    PyObject* metadata = Py_BuildValue("{s:{s:O,s:i}}", "view", "name", name, "weight", 0);
    Py_DECREF(name);
    return metadata;
}

PyObject* plugin_entry_register_simulation_view(PyObject*, PyObject* args)
{
    PyObject* app = nullptr;
    if (!PyArg_ParseTuple(args, "O:plugin_entry_register_simulation_view", &app))
    {
        return nullptr;
    }

    PyObject* qml_register_singleton = import_attr("PyQt6.QtQml", "qmlRegisterSingletonType");
    PyObject* proxy_class = qml_register_singleton != nullptr ? import_bundled_plugin_attr("SimulationView", "SimulationViewProxy", "SimulationViewProxy") : nullptr;
    PyObject* view_class = proxy_class != nullptr ? import_bundled_plugin_attr("SimulationView", "SimulationView", "SimulationView") : nullptr;
    PyObject* view = view_class != nullptr ? PyObject_CallObject(view_class, nullptr) : nullptr;
    PyObject* get_proxy = view != nullptr ? PyObject_GetAttrString(view, "getProxy") : nullptr;
    PyObject* register_result = nullptr;
    if (qml_register_singleton != nullptr && proxy_class != nullptr && get_proxy != nullptr)
    {
        PyObject* qml_args = Py_BuildValue("(OsiiOs)", proxy_class, "UM", 1, 0, get_proxy, "SimulationView");
        register_result = qml_args != nullptr ? PyObject_CallObject(qml_register_singleton, qml_args) : nullptr;
        Py_XDECREF(qml_args);
    }
    Py_XDECREF(qml_register_singleton);
    Py_XDECREF(proxy_class);
    Py_XDECREF(view_class);
    Py_XDECREF(get_proxy);
    if (view == nullptr || register_result == nullptr)
    {
        Py_XDECREF(view);
        Py_XDECREF(register_result);
        return nullptr;
    }
    Py_DECREF(register_result);

    PyObject* registered = PyDict_New();
    if (registered == nullptr || PyDict_SetItemString(registered, "view", view) != 0)
    {
        Py_DECREF(view);
        Py_XDECREF(registered);
        return nullptr;
    }

    Py_DECREF(view);
    return registered;
}

PyObject* plugin_entry_version_upgrade_21_to_22_metadata(PyObject*, PyObject*)
{
    PyObject* upgrade = import_attr_with_fallback("VersionUpgrade21to22", "plugins.VersionUpgrade.VersionUpgrade21to22", "upgrade");
    if (upgrade == nullptr)
    {
        return nullptr;
    }

    PyObject* upgrade_profile = PyObject_GetAttrString(upgrade, "upgradeProfile");
    PyObject* upgrade_machine_instance = upgrade_profile != nullptr ? PyObject_GetAttrString(upgrade, "upgradeMachineInstance") : nullptr;
    PyObject* upgrade_preferences = upgrade_machine_instance != nullptr ? PyObject_GetAttrString(upgrade, "upgradePreferences") : nullptr;
    PyObject* get_cfg_version = upgrade_preferences != nullptr ? PyObject_GetAttrString(upgrade, "getCfgVersion") : nullptr;
    if (upgrade_profile == nullptr || upgrade_machine_instance == nullptr || upgrade_preferences == nullptr || get_cfg_version == nullptr)
    {
        Py_XDECREF(upgrade_profile);
        Py_XDECREF(upgrade_machine_instance);
        Py_XDECREF(upgrade_preferences);
        Py_XDECREF(get_cfg_version);
        Py_DECREF(upgrade);
        return nullptr;
    }

    PyObject* version_upgrade = PyDict_New();
    PyObject* sources = PyDict_New();
    PyObject* profile_key = Py_BuildValue("(si)", "profile", 1000000);
    PyObject* profile_value = Py_BuildValue("(siO)", "quality", 2000000, upgrade_profile);
    PyObject* machine_key = Py_BuildValue("(si)", "machine_instance", 1000000);
    PyObject* machine_value = Py_BuildValue("(siO)", "machine_stack", 2000000, upgrade_machine_instance);
    PyObject* preferences_key = Py_BuildValue("(si)", "preferences", 2000000);
    PyObject* preferences_value = Py_BuildValue("(siO)", "preferences", 3000000, upgrade_preferences);
    PyObject* profile_source = plugin_entry_build_source_metadata(get_cfg_version, {"./profiles", "./instance_profiles"});
    PyObject* machine_source = plugin_entry_build_source_metadata(get_cfg_version, {"./machine_instances"});
    PyObject* preferences_source = plugin_entry_build_source_metadata(get_cfg_version, {"."});
    PyObject* user_source = plugin_entry_build_source_metadata(get_cfg_version, {"./user"});
    if (version_upgrade == nullptr || sources == nullptr ||
        profile_key == nullptr || profile_value == nullptr ||
        machine_key == nullptr || machine_value == nullptr ||
        preferences_key == nullptr || preferences_value == nullptr ||
        profile_source == nullptr || machine_source == nullptr || preferences_source == nullptr || user_source == nullptr ||
        PyDict_SetItem(version_upgrade, profile_key, profile_value) != 0 ||
        PyDict_SetItem(version_upgrade, machine_key, machine_value) != 0 ||
        PyDict_SetItem(version_upgrade, preferences_key, preferences_value) != 0 ||
        PyDict_SetItemString(sources, "profile", profile_source) != 0 ||
        PyDict_SetItemString(sources, "machine_instance", machine_source) != 0 ||
        PyDict_SetItemString(sources, "preferences", preferences_source) != 0 ||
        PyDict_SetItemString(sources, "user", user_source) != 0)
    {
        Py_XDECREF(version_upgrade);
        Py_XDECREF(sources);
        Py_XDECREF(profile_key);
        Py_XDECREF(profile_value);
        Py_XDECREF(machine_key);
        Py_XDECREF(machine_value);
        Py_XDECREF(preferences_key);
        Py_XDECREF(preferences_value);
        Py_XDECREF(profile_source);
        Py_XDECREF(machine_source);
        Py_XDECREF(preferences_source);
        Py_XDECREF(user_source);
        Py_DECREF(upgrade_profile);
        Py_DECREF(upgrade_machine_instance);
        Py_DECREF(upgrade_preferences);
        Py_DECREF(get_cfg_version);
        Py_DECREF(upgrade);
        return nullptr;
    }

    Py_DECREF(profile_key);
    Py_DECREF(profile_value);
    Py_DECREF(machine_key);
    Py_DECREF(machine_value);
    Py_DECREF(preferences_key);
    Py_DECREF(preferences_value);
    Py_DECREF(profile_source);
    Py_DECREF(machine_source);
    Py_DECREF(preferences_source);
    Py_DECREF(user_source);
    Py_DECREF(upgrade_profile);
    Py_DECREF(upgrade_machine_instance);
    Py_DECREF(upgrade_preferences);
    Py_DECREF(get_cfg_version);
    Py_DECREF(upgrade);

    PyObject* metadata = Py_BuildValue("{s:O,s:O}", "version_upgrade", version_upgrade, "sources", sources);
    Py_DECREF(version_upgrade);
    Py_DECREF(sources);
    return metadata;
}

PyObject* plugin_entry_register_version_upgrade_21_to_22(PyObject*, PyObject* args)
{
    PyObject* app = nullptr;
    if (!PyArg_ParseTuple(args, "O:plugin_entry_register_version_upgrade_21_to_22", &app))
    {
        return nullptr;
    }

    PyObject* upgrade = import_attr_with_fallback("VersionUpgrade21to22", "plugins.VersionUpgrade.VersionUpgrade21to22", "upgrade");
    if (upgrade == nullptr)
    {
        return nullptr;
    }

    PyObject* registered = PyDict_New();
    if (registered == nullptr || PyDict_SetItemString(registered, "version_upgrade", upgrade) != 0)
    {
        Py_DECREF(upgrade);
        Py_XDECREF(registered);
        return nullptr;
    }

    Py_DECREF(upgrade);
    return registered;
}

PyObject* plugin_entry_version_upgrade_22_to_24_metadata(PyObject*, PyObject*)
{
    PyObject* upgrade = import_attr_with_fallback("VersionUpgrade22to24", "plugins.VersionUpgrade.VersionUpgrade22to24", "upgrade");
    if (upgrade == nullptr)
    {
        return nullptr;
    }

    PyObject* upgrade_machine_instance = PyObject_GetAttrString(upgrade, "upgradeMachineInstance");
    PyObject* upgrade_extruder_train = upgrade_machine_instance != nullptr ? PyObject_GetAttrString(upgrade, "upgradeExtruderTrain") : nullptr;
    PyObject* upgrade_preferences = upgrade_extruder_train != nullptr ? PyObject_GetAttrString(upgrade, "upgradePreferences") : nullptr;
    PyObject* upgrade_quality = upgrade_preferences != nullptr ? PyObject_GetAttrString(upgrade, "upgradeQuality") : nullptr;
    PyObject* get_cfg_version = upgrade_quality != nullptr ? PyObject_GetAttrString(upgrade, "getCfgVersion") : nullptr;
    if (upgrade_machine_instance == nullptr || upgrade_extruder_train == nullptr || upgrade_preferences == nullptr || upgrade_quality == nullptr || get_cfg_version == nullptr)
    {
        Py_XDECREF(upgrade_machine_instance);
        Py_XDECREF(upgrade_extruder_train);
        Py_XDECREF(upgrade_preferences);
        Py_XDECREF(upgrade_quality);
        Py_XDECREF(get_cfg_version);
        Py_DECREF(upgrade);
        return nullptr;
    }

    PyObject* version_upgrade = PyDict_New();
    PyObject* sources = PyDict_New();
    PyObject* machine_key = Py_BuildValue("(si)", "machine_instance", 2000000);
    PyObject* machine_value = Py_BuildValue("(siO)", "machine_stack", 3000000, upgrade_machine_instance);
    PyObject* extruder_key = Py_BuildValue("(si)", "extruder_train", 2000000);
    PyObject* extruder_value = Py_BuildValue("(siO)", "extruder_train", 3000000, upgrade_extruder_train);
    PyObject* preferences_key = Py_BuildValue("(si)", "preferences", 3000000);
    PyObject* preferences_value = Py_BuildValue("(siO)", "preferences", 4000000, upgrade_preferences);
    PyObject* quality_key = Py_BuildValue("(si)", "quality", 2000000);
    PyObject* quality_value = Py_BuildValue("(siO)", "quality_changes", 2000000, upgrade_quality);
    PyObject* machine_source = plugin_entry_build_source_metadata(get_cfg_version, {"./machine_instances"});
    PyObject* extruder_source = plugin_entry_build_source_metadata(get_cfg_version, {"./extruders"});
    if (version_upgrade == nullptr || sources == nullptr ||
        machine_key == nullptr || machine_value == nullptr ||
        extruder_key == nullptr || extruder_value == nullptr ||
        preferences_key == nullptr || preferences_value == nullptr ||
        quality_key == nullptr || quality_value == nullptr ||
        machine_source == nullptr || extruder_source == nullptr ||
        PyDict_SetItem(version_upgrade, machine_key, machine_value) != 0 ||
        PyDict_SetItem(version_upgrade, extruder_key, extruder_value) != 0 ||
        PyDict_SetItem(version_upgrade, preferences_key, preferences_value) != 0 ||
        PyDict_SetItem(version_upgrade, quality_key, quality_value) != 0 ||
        PyDict_SetItemString(sources, "machine_stack", machine_source) != 0 ||
        PyDict_SetItemString(sources, "extruder_train", extruder_source) != 0)
    {
        Py_XDECREF(version_upgrade);
        Py_XDECREF(sources);
        Py_XDECREF(machine_key);
        Py_XDECREF(machine_value);
        Py_XDECREF(extruder_key);
        Py_XDECREF(extruder_value);
        Py_XDECREF(preferences_key);
        Py_XDECREF(preferences_value);
        Py_XDECREF(quality_key);
        Py_XDECREF(quality_value);
        Py_XDECREF(machine_source);
        Py_XDECREF(extruder_source);
        Py_DECREF(upgrade_machine_instance);
        Py_DECREF(upgrade_extruder_train);
        Py_DECREF(upgrade_preferences);
        Py_DECREF(upgrade_quality);
        Py_DECREF(get_cfg_version);
        Py_DECREF(upgrade);
        return nullptr;
    }

    Py_DECREF(machine_key);
    Py_DECREF(machine_value);
    Py_DECREF(extruder_key);
    Py_DECREF(extruder_value);
    Py_DECREF(preferences_key);
    Py_DECREF(preferences_value);
    Py_DECREF(quality_key);
    Py_DECREF(quality_value);
    Py_DECREF(machine_source);
    Py_DECREF(extruder_source);
    Py_DECREF(upgrade_machine_instance);
    Py_DECREF(upgrade_extruder_train);
    Py_DECREF(upgrade_preferences);
    Py_DECREF(upgrade_quality);
    Py_DECREF(get_cfg_version);
    Py_DECREF(upgrade);

    PyObject* metadata = Py_BuildValue("{s:O,s:O}", "version_upgrade", version_upgrade, "sources", sources);
    Py_DECREF(version_upgrade);
    Py_DECREF(sources);
    return metadata;
}

PyObject* plugin_entry_register_version_upgrade_22_to_24(PyObject*, PyObject* args)
{
    PyObject* app = nullptr;
    if (!PyArg_ParseTuple(args, "O:plugin_entry_register_version_upgrade_22_to_24", &app))
    {
        return nullptr;
    }

    PyObject* upgrade = import_attr_with_fallback("VersionUpgrade22to24", "plugins.VersionUpgrade.VersionUpgrade22to24", "upgrade");
    if (upgrade == nullptr)
    {
        return nullptr;
    }

    PyObject* registered = PyDict_New();
    if (registered == nullptr || PyDict_SetItemString(registered, "version_upgrade", upgrade) != 0)
    {
        Py_DECREF(upgrade);
        Py_XDECREF(registered);
        return nullptr;
    }

    Py_DECREF(upgrade);
    return registered;
}

PyObject* plugin_entry_version_upgrade_25_to_26_metadata(PyObject*, PyObject*)
{
    PyObject* upgrade = import_attr_with_fallback("VersionUpgrade25to26", "plugins.VersionUpgrade.VersionUpgrade25to26", "upgrade");
    if (upgrade == nullptr)
    {
        return nullptr;
    }

    PyObject* upgrade_preferences = PyObject_GetAttrString(upgrade, "upgradePreferences");
    PyObject* upgrade_instance_container = upgrade_preferences != nullptr ? PyObject_GetAttrString(upgrade, "upgradeInstanceContainer") : nullptr;
    PyObject* upgrade_machine_stack = upgrade_instance_container != nullptr ? PyObject_GetAttrString(upgrade, "upgradeMachineStack") : nullptr;
    PyObject* get_cfg_version = upgrade_machine_stack != nullptr ? PyObject_GetAttrString(upgrade, "getCfgVersion") : nullptr;
    if (upgrade_preferences == nullptr || upgrade_instance_container == nullptr || upgrade_machine_stack == nullptr || get_cfg_version == nullptr)
    {
        Py_XDECREF(upgrade_preferences);
        Py_XDECREF(upgrade_instance_container);
        Py_XDECREF(upgrade_machine_stack);
        Py_XDECREF(get_cfg_version);
        Py_DECREF(upgrade);
        return nullptr;
    }

    PyObject* version_upgrade = PyDict_New();
    PyObject* sources = PyDict_New();
    PyObject* preferences_key = Py_BuildValue("(si)", "preferences", 4000000);
    PyObject* preferences_value = Py_BuildValue("(siO)", "preferences", 4000001, upgrade_preferences);
    PyObject* quality_changes_key = Py_BuildValue("(si)", "quality_changes", 2000000);
    PyObject* quality_changes_value = Py_BuildValue("(siO)", "quality_changes", 2000001, upgrade_instance_container);
    PyObject* user_key = Py_BuildValue("(si)", "user", 2000000);
    PyObject* user_value = Py_BuildValue("(siO)", "user", 2000001, upgrade_instance_container);
    PyObject* definition_changes_key = Py_BuildValue("(si)", "definition_changes", 2000000);
    PyObject* definition_changes_value = Py_BuildValue("(siO)", "definition_changes", 2000001, upgrade_instance_container);
    PyObject* machine_stack_key = Py_BuildValue("(si)", "machine_stack", 3000000);
    PyObject* machine_stack_value = Py_BuildValue("(siO)", "machine_stack", 3000001, upgrade_machine_stack);
    PyObject* quality_changes_source = plugin_entry_build_source_metadata(get_cfg_version, {"./quality"});
    PyObject* preferences_source = plugin_entry_build_source_metadata(get_cfg_version, {"."});
    PyObject* user_source = plugin_entry_build_source_metadata(get_cfg_version, {"./user"});
    PyObject* definition_changes_source = plugin_entry_build_source_metadata(get_cfg_version, {"./machine_instances"});
    PyObject* machine_stack_source = plugin_entry_build_source_metadata(get_cfg_version, {"./machine_instances"});
    if (version_upgrade == nullptr || sources == nullptr ||
        preferences_key == nullptr || preferences_value == nullptr ||
        quality_changes_key == nullptr || quality_changes_value == nullptr ||
        user_key == nullptr || user_value == nullptr ||
        definition_changes_key == nullptr || definition_changes_value == nullptr ||
        machine_stack_key == nullptr || machine_stack_value == nullptr ||
        quality_changes_source == nullptr || preferences_source == nullptr || user_source == nullptr ||
        definition_changes_source == nullptr || machine_stack_source == nullptr ||
        PyDict_SetItem(version_upgrade, preferences_key, preferences_value) != 0 ||
        PyDict_SetItem(version_upgrade, quality_changes_key, quality_changes_value) != 0 ||
        PyDict_SetItem(version_upgrade, user_key, user_value) != 0 ||
        PyDict_SetItem(version_upgrade, definition_changes_key, definition_changes_value) != 0 ||
        PyDict_SetItem(version_upgrade, machine_stack_key, machine_stack_value) != 0 ||
        PyDict_SetItemString(sources, "quality_changes", quality_changes_source) != 0 ||
        PyDict_SetItemString(sources, "preferences", preferences_source) != 0 ||
        PyDict_SetItemString(sources, "user", user_source) != 0 ||
        PyDict_SetItemString(sources, "definition_changes", definition_changes_source) != 0 ||
        PyDict_SetItemString(sources, "machine_stack", machine_stack_source) != 0)
    {
        Py_XDECREF(version_upgrade);
        Py_XDECREF(sources);
        Py_XDECREF(preferences_key);
        Py_XDECREF(preferences_value);
        Py_XDECREF(quality_changes_key);
        Py_XDECREF(quality_changes_value);
        Py_XDECREF(user_key);
        Py_XDECREF(user_value);
        Py_XDECREF(definition_changes_key);
        Py_XDECREF(definition_changes_value);
        Py_XDECREF(machine_stack_key);
        Py_XDECREF(machine_stack_value);
        Py_XDECREF(quality_changes_source);
        Py_XDECREF(preferences_source);
        Py_XDECREF(user_source);
        Py_XDECREF(definition_changes_source);
        Py_XDECREF(machine_stack_source);
        Py_DECREF(upgrade_preferences);
        Py_DECREF(upgrade_instance_container);
        Py_DECREF(upgrade_machine_stack);
        Py_DECREF(get_cfg_version);
        Py_DECREF(upgrade);
        return nullptr;
    }

    Py_DECREF(preferences_key);
    Py_DECREF(preferences_value);
    Py_DECREF(quality_changes_key);
    Py_DECREF(quality_changes_value);
    Py_DECREF(user_key);
    Py_DECREF(user_value);
    Py_DECREF(definition_changes_key);
    Py_DECREF(definition_changes_value);
    Py_DECREF(machine_stack_key);
    Py_DECREF(machine_stack_value);
    Py_DECREF(quality_changes_source);
    Py_DECREF(preferences_source);
    Py_DECREF(user_source);
    Py_DECREF(definition_changes_source);
    Py_DECREF(machine_stack_source);
    Py_DECREF(upgrade_preferences);
    Py_DECREF(upgrade_instance_container);
    Py_DECREF(upgrade_machine_stack);
    Py_DECREF(get_cfg_version);
    Py_DECREF(upgrade);

    PyObject* metadata = Py_BuildValue("{s:O,s:O}", "version_upgrade", version_upgrade, "sources", sources);
    Py_DECREF(version_upgrade);
    Py_DECREF(sources);
    return metadata;
}

PyObject* plugin_entry_register_version_upgrade_25_to_26(PyObject*, PyObject* args)
{
    PyObject* app = nullptr;
    if (!PyArg_ParseTuple(args, "O:plugin_entry_register_version_upgrade_25_to_26", &app))
    {
        return nullptr;
    }

    PyObject* upgrade = import_attr_with_fallback("VersionUpgrade25to26", "plugins.VersionUpgrade.VersionUpgrade25to26", "upgrade");
    if (upgrade == nullptr)
    {
        return nullptr;
    }

    PyObject* registered = PyDict_New();
    if (registered == nullptr || PyDict_SetItemString(registered, "version_upgrade", upgrade) != 0)
    {
        Py_DECREF(upgrade);
        Py_XDECREF(registered);
        return nullptr;
    }

    Py_DECREF(upgrade);
    return registered;
}

PyObject* plugin_entry_version_upgrade_26_to_27_metadata(PyObject*, PyObject*)
{
    PyObject* upgrade = import_attr_with_fallback("VersionUpgrade26to27", "plugins.VersionUpgrade.VersionUpgrade26to27", "upgrade");
    if (upgrade == nullptr)
    {
        return nullptr;
    }

    PyObject* upgrade_stack = PyObject_GetAttrString(upgrade, "upgradeStack");
    PyObject* upgrade_preferences = upgrade_stack != nullptr ? PyObject_GetAttrString(upgrade, "upgradePreferences") : nullptr;
    PyObject* upgrade_other_container = upgrade_preferences != nullptr ? PyObject_GetAttrString(upgrade, "upgradeOtherContainer") : nullptr;
    PyObject* get_cfg_version = upgrade_other_container != nullptr ? PyObject_GetAttrString(upgrade, "getCfgVersion") : nullptr;
    if (upgrade_stack == nullptr || upgrade_preferences == nullptr || upgrade_other_container == nullptr || get_cfg_version == nullptr)
    {
        Py_XDECREF(upgrade_stack);
        Py_XDECREF(upgrade_preferences);
        Py_XDECREF(upgrade_other_container);
        Py_XDECREF(get_cfg_version);
        Py_DECREF(upgrade);
        return nullptr;
    }

    PyObject* version_upgrade = PyDict_New();
    PyObject* sources = PyDict_New();
    PyObject* machine_stack_key = Py_BuildValue("(si)", "machine_stack", 3000001);
    PyObject* machine_stack_value = Py_BuildValue("(siO)", "machine_stack", 3000002, upgrade_stack);
    PyObject* extruder_train_key = Py_BuildValue("(si)", "extruder_train", 3000000);
    PyObject* extruder_train_value = Py_BuildValue("(siO)", "extruder_train", 3000002, upgrade_stack);
    PyObject* preferences_key = Py_BuildValue("(si)", "preferences", 4000001);
    PyObject* preferences_value = Py_BuildValue("(siO)", "preferences", 4000002, upgrade_preferences);
    PyObject* quality_changes_key = Py_BuildValue("(si)", "quality_changes", 2000001);
    PyObject* quality_changes_value = Py_BuildValue("(siO)", "quality_changes", 2000002, upgrade_other_container);
    PyObject* user_key = Py_BuildValue("(si)", "user", 2000001);
    PyObject* user_value = Py_BuildValue("(siO)", "user", 2000002, upgrade_other_container);
    PyObject* definition_changes_key = Py_BuildValue("(si)", "definition_changes", 2000001);
    PyObject* definition_changes_value = Py_BuildValue("(siO)", "definition_changes", 2000002, upgrade_other_container);
    PyObject* variant_key = Py_BuildValue("(si)", "variant", 2000000);
    PyObject* variant_value = Py_BuildValue("(siO)", "variant", 2000002, upgrade_other_container);
    PyObject* machine_stack_source = plugin_entry_build_source_metadata(get_cfg_version, {"./machine_instances"});
    PyObject* extruder_train_source = plugin_entry_build_source_metadata(get_cfg_version, {"./extruders"});
    PyObject* preferences_source = plugin_entry_build_source_metadata(get_cfg_version, {"."});
    PyObject* quality_changes_source = plugin_entry_build_source_metadata(get_cfg_version, {"./quality"});
    PyObject* user_source = plugin_entry_build_source_metadata(get_cfg_version, {"./user"});
    PyObject* definition_changes_source = plugin_entry_build_source_metadata(get_cfg_version, {"./definition_changes"});
    PyObject* variant_source = plugin_entry_build_source_metadata(get_cfg_version, {"./variants"});
    if (version_upgrade == nullptr || sources == nullptr ||
        machine_stack_key == nullptr || machine_stack_value == nullptr ||
        extruder_train_key == nullptr || extruder_train_value == nullptr ||
        preferences_key == nullptr || preferences_value == nullptr ||
        quality_changes_key == nullptr || quality_changes_value == nullptr ||
        user_key == nullptr || user_value == nullptr ||
        definition_changes_key == nullptr || definition_changes_value == nullptr ||
        variant_key == nullptr || variant_value == nullptr ||
        machine_stack_source == nullptr || extruder_train_source == nullptr || preferences_source == nullptr ||
        quality_changes_source == nullptr || user_source == nullptr || definition_changes_source == nullptr ||
        variant_source == nullptr ||
        PyDict_SetItem(version_upgrade, machine_stack_key, machine_stack_value) != 0 ||
        PyDict_SetItem(version_upgrade, extruder_train_key, extruder_train_value) != 0 ||
        PyDict_SetItem(version_upgrade, preferences_key, preferences_value) != 0 ||
        PyDict_SetItem(version_upgrade, quality_changes_key, quality_changes_value) != 0 ||
        PyDict_SetItem(version_upgrade, user_key, user_value) != 0 ||
        PyDict_SetItem(version_upgrade, definition_changes_key, definition_changes_value) != 0 ||
        PyDict_SetItem(version_upgrade, variant_key, variant_value) != 0 ||
        PyDict_SetItemString(sources, "machine_stack", machine_stack_source) != 0 ||
        PyDict_SetItemString(sources, "extruder_train", extruder_train_source) != 0 ||
        PyDict_SetItemString(sources, "preferences", preferences_source) != 0 ||
        PyDict_SetItemString(sources, "quality_changes", quality_changes_source) != 0 ||
        PyDict_SetItemString(sources, "user", user_source) != 0 ||
        PyDict_SetItemString(sources, "definition_changes", definition_changes_source) != 0 ||
        PyDict_SetItemString(sources, "variant", variant_source) != 0)
    {
        Py_XDECREF(version_upgrade);
        Py_XDECREF(sources);
        Py_XDECREF(machine_stack_key);
        Py_XDECREF(machine_stack_value);
        Py_XDECREF(extruder_train_key);
        Py_XDECREF(extruder_train_value);
        Py_XDECREF(preferences_key);
        Py_XDECREF(preferences_value);
        Py_XDECREF(quality_changes_key);
        Py_XDECREF(quality_changes_value);
        Py_XDECREF(user_key);
        Py_XDECREF(user_value);
        Py_XDECREF(definition_changes_key);
        Py_XDECREF(definition_changes_value);
        Py_XDECREF(variant_key);
        Py_XDECREF(variant_value);
        Py_XDECREF(machine_stack_source);
        Py_XDECREF(extruder_train_source);
        Py_XDECREF(preferences_source);
        Py_XDECREF(quality_changes_source);
        Py_XDECREF(user_source);
        Py_XDECREF(definition_changes_source);
        Py_XDECREF(variant_source);
        Py_DECREF(upgrade_stack);
        Py_DECREF(upgrade_preferences);
        Py_DECREF(upgrade_other_container);
        Py_DECREF(get_cfg_version);
        Py_DECREF(upgrade);
        return nullptr;
    }

    Py_DECREF(machine_stack_key);
    Py_DECREF(machine_stack_value);
    Py_DECREF(extruder_train_key);
    Py_DECREF(extruder_train_value);
    Py_DECREF(preferences_key);
    Py_DECREF(preferences_value);
    Py_DECREF(quality_changes_key);
    Py_DECREF(quality_changes_value);
    Py_DECREF(user_key);
    Py_DECREF(user_value);
    Py_DECREF(definition_changes_key);
    Py_DECREF(definition_changes_value);
    Py_DECREF(variant_key);
    Py_DECREF(variant_value);
    Py_DECREF(machine_stack_source);
    Py_DECREF(extruder_train_source);
    Py_DECREF(preferences_source);
    Py_DECREF(quality_changes_source);
    Py_DECREF(user_source);
    Py_DECREF(definition_changes_source);
    Py_DECREF(variant_source);
    Py_DECREF(upgrade_stack);
    Py_DECREF(upgrade_preferences);
    Py_DECREF(upgrade_other_container);
    Py_DECREF(get_cfg_version);
    Py_DECREF(upgrade);

    PyObject* metadata = Py_BuildValue("{s:O,s:O}", "version_upgrade", version_upgrade, "sources", sources);
    Py_DECREF(version_upgrade);
    Py_DECREF(sources);
    return metadata;
}

PyObject* plugin_entry_register_version_upgrade_26_to_27(PyObject*, PyObject* args)
{
    PyObject* app = nullptr;
    if (!PyArg_ParseTuple(args, "O:plugin_entry_register_version_upgrade_26_to_27", &app))
    {
        return nullptr;
    }

    PyObject* upgrade = import_attr_with_fallback("VersionUpgrade26to27", "plugins.VersionUpgrade.VersionUpgrade26to27", "upgrade");
    if (upgrade == nullptr)
    {
        return nullptr;
    }

    PyObject* registered = PyDict_New();
    if (registered == nullptr || PyDict_SetItemString(registered, "version_upgrade", upgrade) != 0)
    {
        Py_DECREF(upgrade);
        Py_XDECREF(registered);
        return nullptr;
    }

    Py_DECREF(upgrade);
    return registered;
}

PyObject* plugin_entry_version_upgrade_27_to_30_metadata(PyObject*, PyObject*)
{
    PyObject* upgrade = import_attr_with_fallback("VersionUpgrade27to30", "plugins.VersionUpgrade.VersionUpgrade27to30", "upgrade");
    if (upgrade == nullptr)
    {
        return nullptr;
    }

    PyObject* upgrade_preferences = PyObject_GetAttrString(upgrade, "upgradePreferences");
    PyObject* upgrade_stack = upgrade_preferences != nullptr ? PyObject_GetAttrString(upgrade, "upgradeStack") : nullptr;
    PyObject* upgrade_quality_changes = upgrade_stack != nullptr ? PyObject_GetAttrString(upgrade, "upgradeQualityChangesContainer") : nullptr;
    PyObject* upgrade_other_container = upgrade_quality_changes != nullptr ? PyObject_GetAttrString(upgrade, "upgradeOtherContainer") : nullptr;
    PyObject* get_cfg_version = upgrade_other_container != nullptr ? PyObject_GetAttrString(upgrade, "getCfgVersion") : nullptr;
    if (upgrade_preferences == nullptr || upgrade_stack == nullptr || upgrade_quality_changes == nullptr || upgrade_other_container == nullptr || get_cfg_version == nullptr)
    {
        Py_XDECREF(upgrade_preferences);
        Py_XDECREF(upgrade_stack);
        Py_XDECREF(upgrade_quality_changes);
        Py_XDECREF(upgrade_other_container);
        Py_XDECREF(get_cfg_version);
        Py_DECREF(upgrade);
        return nullptr;
    }

    PyObject* version_upgrade = PyDict_New();
    PyObject* sources = PyDict_New();
    PyObject* preferences_key = Py_BuildValue("(si)", "preferences", 4000002);
    PyObject* preferences_value = Py_BuildValue("(siO)", "preferences", 5000003, upgrade_preferences);
    PyObject* machine_stack_key = Py_BuildValue("(si)", "machine_stack", 3000002);
    PyObject* machine_stack_value = Py_BuildValue("(siO)", "machine_stack", 3000003, upgrade_stack);
    PyObject* extruder_train_key = Py_BuildValue("(si)", "extruder_train", 3000002);
    PyObject* extruder_train_value = Py_BuildValue("(siO)", "extruder_train", 3000003, upgrade_stack);
    PyObject* quality_changes_key = Py_BuildValue("(si)", "quality_changes", 2000002);
    PyObject* quality_changes_value = Py_BuildValue("(siO)", "quality_changes", 2000003, upgrade_quality_changes);
    PyObject* user_key = Py_BuildValue("(si)", "user", 2000002);
    PyObject* user_value = Py_BuildValue("(siO)", "user", 2000003, upgrade_other_container);
    PyObject* definition_changes_key = Py_BuildValue("(si)", "definition_changes", 2000002);
    PyObject* definition_changes_value = Py_BuildValue("(siO)", "definition_changes", 2000003, upgrade_other_container);
    PyObject* variant_key = Py_BuildValue("(si)", "variant", 2000002);
    PyObject* variant_value = Py_BuildValue("(siO)", "variant", 2000003, upgrade_other_container);
    PyObject* preferences_source = plugin_entry_build_source_metadata(get_cfg_version, {"."});
    PyObject* machine_stack_source = plugin_entry_build_source_metadata(get_cfg_version, {"./machine_instances"});
    PyObject* extruder_train_source = plugin_entry_build_source_metadata(get_cfg_version, {"./extruders"});
    PyObject* quality_changes_source = plugin_entry_build_source_metadata(get_cfg_version, {"./quality"});
    PyObject* user_source = plugin_entry_build_source_metadata(get_cfg_version, {"./user"});
    PyObject* definition_changes_source = plugin_entry_build_source_metadata(get_cfg_version, {"./definition_changes"});
    PyObject* variant_source = plugin_entry_build_source_metadata(get_cfg_version, {"./variants"});
    if (version_upgrade == nullptr || sources == nullptr ||
        preferences_key == nullptr || preferences_value == nullptr ||
        machine_stack_key == nullptr || machine_stack_value == nullptr ||
        extruder_train_key == nullptr || extruder_train_value == nullptr ||
        quality_changes_key == nullptr || quality_changes_value == nullptr ||
        user_key == nullptr || user_value == nullptr ||
        definition_changes_key == nullptr || definition_changes_value == nullptr ||
        variant_key == nullptr || variant_value == nullptr ||
        preferences_source == nullptr || machine_stack_source == nullptr || extruder_train_source == nullptr ||
        quality_changes_source == nullptr || user_source == nullptr || definition_changes_source == nullptr ||
        variant_source == nullptr ||
        PyDict_SetItem(version_upgrade, preferences_key, preferences_value) != 0 ||
        PyDict_SetItem(version_upgrade, machine_stack_key, machine_stack_value) != 0 ||
        PyDict_SetItem(version_upgrade, extruder_train_key, extruder_train_value) != 0 ||
        PyDict_SetItem(version_upgrade, quality_changes_key, quality_changes_value) != 0 ||
        PyDict_SetItem(version_upgrade, user_key, user_value) != 0 ||
        PyDict_SetItem(version_upgrade, definition_changes_key, definition_changes_value) != 0 ||
        PyDict_SetItem(version_upgrade, variant_key, variant_value) != 0 ||
        PyDict_SetItemString(sources, "preferences", preferences_source) != 0 ||
        PyDict_SetItemString(sources, "machine_stack", machine_stack_source) != 0 ||
        PyDict_SetItemString(sources, "extruder_train", extruder_train_source) != 0 ||
        PyDict_SetItemString(sources, "quality_changes", quality_changes_source) != 0 ||
        PyDict_SetItemString(sources, "user", user_source) != 0 ||
        PyDict_SetItemString(sources, "definition_changes", definition_changes_source) != 0 ||
        PyDict_SetItemString(sources, "variant", variant_source) != 0)
    {
        Py_XDECREF(version_upgrade);
        Py_XDECREF(sources);
        Py_XDECREF(preferences_key);
        Py_XDECREF(preferences_value);
        Py_XDECREF(machine_stack_key);
        Py_XDECREF(machine_stack_value);
        Py_XDECREF(extruder_train_key);
        Py_XDECREF(extruder_train_value);
        Py_XDECREF(quality_changes_key);
        Py_XDECREF(quality_changes_value);
        Py_XDECREF(user_key);
        Py_XDECREF(user_value);
        Py_XDECREF(definition_changes_key);
        Py_XDECREF(definition_changes_value);
        Py_XDECREF(variant_key);
        Py_XDECREF(variant_value);
        Py_XDECREF(preferences_source);
        Py_XDECREF(machine_stack_source);
        Py_XDECREF(extruder_train_source);
        Py_XDECREF(quality_changes_source);
        Py_XDECREF(user_source);
        Py_XDECREF(definition_changes_source);
        Py_XDECREF(variant_source);
        Py_DECREF(upgrade_preferences);
        Py_DECREF(upgrade_stack);
        Py_DECREF(upgrade_quality_changes);
        Py_DECREF(upgrade_other_container);
        Py_DECREF(get_cfg_version);
        Py_DECREF(upgrade);
        return nullptr;
    }

    Py_DECREF(preferences_key);
    Py_DECREF(preferences_value);
    Py_DECREF(machine_stack_key);
    Py_DECREF(machine_stack_value);
    Py_DECREF(extruder_train_key);
    Py_DECREF(extruder_train_value);
    Py_DECREF(quality_changes_key);
    Py_DECREF(quality_changes_value);
    Py_DECREF(user_key);
    Py_DECREF(user_value);
    Py_DECREF(definition_changes_key);
    Py_DECREF(definition_changes_value);
    Py_DECREF(variant_key);
    Py_DECREF(variant_value);
    Py_DECREF(preferences_source);
    Py_DECREF(machine_stack_source);
    Py_DECREF(extruder_train_source);
    Py_DECREF(quality_changes_source);
    Py_DECREF(user_source);
    Py_DECREF(definition_changes_source);
    Py_DECREF(variant_source);
    Py_DECREF(upgrade_preferences);
    Py_DECREF(upgrade_stack);
    Py_DECREF(upgrade_quality_changes);
    Py_DECREF(upgrade_other_container);
    Py_DECREF(get_cfg_version);
    Py_DECREF(upgrade);

    PyObject* metadata = Py_BuildValue("{s:O,s:O}", "version_upgrade", version_upgrade, "sources", sources);
    Py_DECREF(version_upgrade);
    Py_DECREF(sources);
    return metadata;
}

PyObject* plugin_entry_register_version_upgrade_27_to_30(PyObject*, PyObject* args)
{
    PyObject* app = nullptr;
    if (!PyArg_ParseTuple(args, "O:plugin_entry_register_version_upgrade_27_to_30", &app))
    {
        return nullptr;
    }

    PyObject* upgrade = import_attr_with_fallback("VersionUpgrade27to30", "plugins.VersionUpgrade.VersionUpgrade27to30", "upgrade");
    if (upgrade == nullptr)
    {
        return nullptr;
    }

    PyObject* registered = PyDict_New();
    if (registered == nullptr || PyDict_SetItemString(registered, "version_upgrade", upgrade) != 0)
    {
        Py_DECREF(upgrade);
        Py_XDECREF(registered);
        return nullptr;
    }

    Py_DECREF(upgrade);
    return registered;
}

PyObject* plugin_entry_version_upgrade_30_to_31_metadata(PyObject*, PyObject*)
{
    PyObject* upgrade = import_attr_with_fallback("VersionUpgrade30to31", "plugins.VersionUpgrade.VersionUpgrade30to31", "upgrade");
    if (upgrade == nullptr)
    {
        return nullptr;
    }

    PyObject* upgrade_preferences = PyObject_GetAttrString(upgrade, "upgradePreferences");
    PyObject* upgrade_stack = upgrade_preferences != nullptr ? PyObject_GetAttrString(upgrade, "upgradeStack") : nullptr;
    PyObject* upgrade_instance_container = upgrade_stack != nullptr ? PyObject_GetAttrString(upgrade, "upgradeInstanceContainer") : nullptr;
    PyObject* get_cfg_version = upgrade_instance_container != nullptr ? PyObject_GetAttrString(upgrade, "getCfgVersion") : nullptr;
    if (upgrade_preferences == nullptr || upgrade_stack == nullptr || upgrade_instance_container == nullptr || get_cfg_version == nullptr)
    {
        Py_XDECREF(upgrade_preferences);
        Py_XDECREF(upgrade_stack);
        Py_XDECREF(upgrade_instance_container);
        Py_XDECREF(get_cfg_version);
        Py_DECREF(upgrade);
        return nullptr;
    }

    PyObject* version_upgrade = PyDict_New();
    PyObject* sources = PyDict_New();
    PyObject* preferences_key = Py_BuildValue("(si)", "preferences", 5000003);
    PyObject* preferences_value = Py_BuildValue("(siO)", "preferences", 5000004, upgrade_preferences);
    PyObject* machine_stack_key = Py_BuildValue("(si)", "machine_stack", 3000003);
    PyObject* machine_stack_value = Py_BuildValue("(siO)", "machine_stack", 3000004, upgrade_stack);
    PyObject* extruder_train_key = Py_BuildValue("(si)", "extruder_train", 3000003);
    PyObject* extruder_train_value = Py_BuildValue("(siO)", "extruder_train", 3000004, upgrade_stack);
    PyObject* quality_changes_key = Py_BuildValue("(si)", "quality_changes", 2000003);
    PyObject* quality_changes_value = Py_BuildValue("(siO)", "quality_changes", 2000004, upgrade_instance_container);
    PyObject* user_key = Py_BuildValue("(si)", "user", 2000003);
    PyObject* user_value = Py_BuildValue("(siO)", "user", 2000004, upgrade_instance_container);
    PyObject* definition_changes_key = Py_BuildValue("(si)", "definition_changes", 2000003);
    PyObject* definition_changes_value = Py_BuildValue("(siO)", "definition_changes", 2000004, upgrade_instance_container);
    PyObject* variant_key = Py_BuildValue("(si)", "variant", 2000003);
    PyObject* variant_value = Py_BuildValue("(siO)", "variant", 2000004, upgrade_instance_container);
    PyObject* preferences_source = plugin_entry_build_source_metadata(get_cfg_version, {"."});
    PyObject* machine_stack_source = plugin_entry_build_source_metadata(get_cfg_version, {"./machine_instances"});
    PyObject* extruder_train_source = plugin_entry_build_source_metadata(get_cfg_version, {"./extruders"});
    PyObject* quality_source = plugin_entry_build_source_metadata(get_cfg_version, {"./quality"});
    PyObject* quality_changes_source = plugin_entry_build_source_metadata(get_cfg_version, {"./quality"});
    PyObject* user_source = plugin_entry_build_source_metadata(get_cfg_version, {"./user"});
    PyObject* definition_changes_source = plugin_entry_build_source_metadata(get_cfg_version, {"./definition_changes"});
    PyObject* variant_source = plugin_entry_build_source_metadata(get_cfg_version, {"./variants"});
    if (version_upgrade == nullptr || sources == nullptr ||
        preferences_key == nullptr || preferences_value == nullptr ||
        machine_stack_key == nullptr || machine_stack_value == nullptr ||
        extruder_train_key == nullptr || extruder_train_value == nullptr ||
        quality_changes_key == nullptr || quality_changes_value == nullptr ||
        user_key == nullptr || user_value == nullptr ||
        definition_changes_key == nullptr || definition_changes_value == nullptr ||
        variant_key == nullptr || variant_value == nullptr ||
        preferences_source == nullptr || machine_stack_source == nullptr || extruder_train_source == nullptr ||
        quality_source == nullptr || quality_changes_source == nullptr || user_source == nullptr ||
        definition_changes_source == nullptr || variant_source == nullptr ||
        PyDict_SetItem(version_upgrade, preferences_key, preferences_value) != 0 ||
        PyDict_SetItem(version_upgrade, machine_stack_key, machine_stack_value) != 0 ||
        PyDict_SetItem(version_upgrade, extruder_train_key, extruder_train_value) != 0 ||
        PyDict_SetItem(version_upgrade, quality_changes_key, quality_changes_value) != 0 ||
        PyDict_SetItem(version_upgrade, user_key, user_value) != 0 ||
        PyDict_SetItem(version_upgrade, definition_changes_key, definition_changes_value) != 0 ||
        PyDict_SetItem(version_upgrade, variant_key, variant_value) != 0 ||
        PyDict_SetItemString(sources, "preferences", preferences_source) != 0 ||
        PyDict_SetItemString(sources, "machine_stack", machine_stack_source) != 0 ||
        PyDict_SetItemString(sources, "extruder_train", extruder_train_source) != 0 ||
        PyDict_SetItemString(sources, "quality", quality_source) != 0 ||
        PyDict_SetItemString(sources, "quality_changes", quality_changes_source) != 0 ||
        PyDict_SetItemString(sources, "user", user_source) != 0 ||
        PyDict_SetItemString(sources, "definition_changes", definition_changes_source) != 0 ||
        PyDict_SetItemString(sources, "variant", variant_source) != 0)
    {
        Py_XDECREF(version_upgrade);
        Py_XDECREF(sources);
        Py_XDECREF(preferences_key);
        Py_XDECREF(preferences_value);
        Py_XDECREF(machine_stack_key);
        Py_XDECREF(machine_stack_value);
        Py_XDECREF(extruder_train_key);
        Py_XDECREF(extruder_train_value);
        Py_XDECREF(quality_changes_key);
        Py_XDECREF(quality_changes_value);
        Py_XDECREF(user_key);
        Py_XDECREF(user_value);
        Py_XDECREF(definition_changes_key);
        Py_XDECREF(definition_changes_value);
        Py_XDECREF(variant_key);
        Py_XDECREF(variant_value);
        Py_XDECREF(preferences_source);
        Py_XDECREF(machine_stack_source);
        Py_XDECREF(extruder_train_source);
        Py_XDECREF(quality_source);
        Py_XDECREF(quality_changes_source);
        Py_XDECREF(user_source);
        Py_XDECREF(definition_changes_source);
        Py_XDECREF(variant_source);
        Py_DECREF(upgrade_preferences);
        Py_DECREF(upgrade_stack);
        Py_DECREF(upgrade_instance_container);
        Py_DECREF(get_cfg_version);
        Py_DECREF(upgrade);
        return nullptr;
    }

    Py_DECREF(preferences_key);
    Py_DECREF(preferences_value);
    Py_DECREF(machine_stack_key);
    Py_DECREF(machine_stack_value);
    Py_DECREF(extruder_train_key);
    Py_DECREF(extruder_train_value);
    Py_DECREF(quality_changes_key);
    Py_DECREF(quality_changes_value);
    Py_DECREF(user_key);
    Py_DECREF(user_value);
    Py_DECREF(definition_changes_key);
    Py_DECREF(definition_changes_value);
    Py_DECREF(variant_key);
    Py_DECREF(variant_value);
    Py_DECREF(preferences_source);
    Py_DECREF(machine_stack_source);
    Py_DECREF(extruder_train_source);
    Py_DECREF(quality_source);
    Py_DECREF(quality_changes_source);
    Py_DECREF(user_source);
    Py_DECREF(definition_changes_source);
    Py_DECREF(variant_source);
    Py_DECREF(upgrade_preferences);
    Py_DECREF(upgrade_stack);
    Py_DECREF(upgrade_instance_container);
    Py_DECREF(get_cfg_version);
    Py_DECREF(upgrade);

    PyObject* metadata = Py_BuildValue("{s:O,s:O}", "version_upgrade", version_upgrade, "sources", sources);
    Py_DECREF(version_upgrade);
    Py_DECREF(sources);
    return metadata;
}

PyObject* plugin_entry_register_version_upgrade_30_to_31(PyObject*, PyObject* args)
{
    PyObject* app = nullptr;
    if (!PyArg_ParseTuple(args, "O:plugin_entry_register_version_upgrade_30_to_31", &app))
    {
        return nullptr;
    }

    PyObject* upgrade = import_attr_with_fallback("VersionUpgrade30to31", "plugins.VersionUpgrade.VersionUpgrade30to31", "upgrade");
    if (upgrade == nullptr)
    {
        return nullptr;
    }

    PyObject* registered = PyDict_New();
    if (registered == nullptr || PyDict_SetItemString(registered, "version_upgrade", upgrade) != 0)
    {
        Py_DECREF(upgrade);
        Py_XDECREF(registered);
        return nullptr;
    }

    Py_DECREF(upgrade);
    return registered;
}

PyObject* plugin_entry_version_upgrade_32_to_33_metadata(PyObject*, PyObject*)
{
    PyObject* upgrade = import_attr_with_fallback("VersionUpgrade32to33", "plugins.VersionUpgrade.VersionUpgrade32to33", "upgrade");
    if (upgrade == nullptr)
    {
        return nullptr;
    }

    PyObject* upgrade_preferences = PyObject_GetAttrString(upgrade, "upgradePreferences");
    PyObject* upgrade_stack = upgrade_preferences != nullptr ? PyObject_GetAttrString(upgrade, "upgradeStack") : nullptr;
    PyObject* upgrade_instance_container = upgrade_stack != nullptr ? PyObject_GetAttrString(upgrade, "upgradeInstanceContainer") : nullptr;
    PyObject* upgrade_quality_changes = upgrade_instance_container != nullptr ? PyObject_GetAttrString(upgrade, "upgradeQualityChanges") : nullptr;
    PyObject* upgrade_variants = upgrade_quality_changes != nullptr ? PyObject_GetAttrString(upgrade, "upgradeVariants") : nullptr;
    PyObject* get_cfg_version = upgrade_variants != nullptr ? PyObject_GetAttrString(upgrade, "getCfgVersion") : nullptr;
    if (upgrade_preferences == nullptr || upgrade_stack == nullptr || upgrade_instance_container == nullptr || upgrade_quality_changes == nullptr || upgrade_variants == nullptr || get_cfg_version == nullptr)
    {
        Py_XDECREF(upgrade_preferences);
        Py_XDECREF(upgrade_stack);
        Py_XDECREF(upgrade_instance_container);
        Py_XDECREF(upgrade_quality_changes);
        Py_XDECREF(upgrade_variants);
        Py_XDECREF(get_cfg_version);
        Py_DECREF(upgrade);
        return nullptr;
    }

    PyObject* version_upgrade = PyDict_New();
    PyObject* sources = PyDict_New();
    PyObject* preferences_key = Py_BuildValue("(si)", "preferences", 5000004);
    PyObject* preferences_value = Py_BuildValue("(siO)", "preferences", 6000004, upgrade_preferences);
    PyObject* machine_stack_key = Py_BuildValue("(si)", "machine_stack", 3000004);
    PyObject* machine_stack_value = Py_BuildValue("(siO)", "machine_stack", 4000004, upgrade_stack);
    PyObject* extruder_train_key = Py_BuildValue("(si)", "extruder_train", 3000004);
    PyObject* extruder_train_value = Py_BuildValue("(siO)", "extruder_train", 4000004, upgrade_stack);
    PyObject* definition_changes_key = Py_BuildValue("(si)", "definition_changes", 2000004);
    PyObject* definition_changes_value = Py_BuildValue("(siO)", "definition_changes", 3000004, upgrade_instance_container);
    PyObject* quality_changes_key = Py_BuildValue("(si)", "quality_changes", 2000004);
    PyObject* quality_changes_value = Py_BuildValue("(siO)", "quality_changes", 3000004, upgrade_quality_changes);
    PyObject* user_key = Py_BuildValue("(si)", "user", 2000004);
    PyObject* user_value = Py_BuildValue("(siO)", "user", 3000004, upgrade_instance_container);
    PyObject* variant_key = Py_BuildValue("(si)", "variant", 2000004);
    PyObject* variant_value = Py_BuildValue("(siO)", "variant", 3000004, upgrade_variants);
    PyObject* preferences_source = plugin_entry_build_source_metadata(get_cfg_version, {"."});
    PyObject* machine_stack_source = plugin_entry_build_source_metadata(get_cfg_version, {"./machine_instances"});
    PyObject* extruder_train_source = plugin_entry_build_source_metadata(get_cfg_version, {"./extruders"});
    PyObject* definition_changes_source = plugin_entry_build_source_metadata(get_cfg_version, {"./definition_changes"});
    PyObject* quality_changes_source = plugin_entry_build_source_metadata(get_cfg_version, {"./quality"});
    PyObject* user_source = plugin_entry_build_source_metadata(get_cfg_version, {"./user", "./materials/*"});
    PyObject* variant_source = plugin_entry_build_source_metadata(get_cfg_version, {"./variants"});
    if (version_upgrade == nullptr || sources == nullptr ||
        preferences_key == nullptr || preferences_value == nullptr ||
        machine_stack_key == nullptr || machine_stack_value == nullptr ||
        extruder_train_key == nullptr || extruder_train_value == nullptr ||
        definition_changes_key == nullptr || definition_changes_value == nullptr ||
        quality_changes_key == nullptr || quality_changes_value == nullptr ||
        user_key == nullptr || user_value == nullptr ||
        variant_key == nullptr || variant_value == nullptr ||
        preferences_source == nullptr || machine_stack_source == nullptr || extruder_train_source == nullptr ||
        definition_changes_source == nullptr || quality_changes_source == nullptr || user_source == nullptr ||
        variant_source == nullptr ||
        PyDict_SetItem(version_upgrade, preferences_key, preferences_value) != 0 ||
        PyDict_SetItem(version_upgrade, machine_stack_key, machine_stack_value) != 0 ||
        PyDict_SetItem(version_upgrade, extruder_train_key, extruder_train_value) != 0 ||
        PyDict_SetItem(version_upgrade, definition_changes_key, definition_changes_value) != 0 ||
        PyDict_SetItem(version_upgrade, quality_changes_key, quality_changes_value) != 0 ||
        PyDict_SetItem(version_upgrade, user_key, user_value) != 0 ||
        PyDict_SetItem(version_upgrade, variant_key, variant_value) != 0 ||
        PyDict_SetItemString(sources, "preferences", preferences_source) != 0 ||
        PyDict_SetItemString(sources, "machine_stack", machine_stack_source) != 0 ||
        PyDict_SetItemString(sources, "extruder_train", extruder_train_source) != 0 ||
        PyDict_SetItemString(sources, "definition_changes", definition_changes_source) != 0 ||
        PyDict_SetItemString(sources, "quality_changes", quality_changes_source) != 0 ||
        PyDict_SetItemString(sources, "user", user_source) != 0 ||
        PyDict_SetItemString(sources, "variant", variant_source) != 0)
    {
        Py_XDECREF(version_upgrade);
        Py_XDECREF(sources);
        Py_XDECREF(preferences_key);
        Py_XDECREF(preferences_value);
        Py_XDECREF(machine_stack_key);
        Py_XDECREF(machine_stack_value);
        Py_XDECREF(extruder_train_key);
        Py_XDECREF(extruder_train_value);
        Py_XDECREF(definition_changes_key);
        Py_XDECREF(definition_changes_value);
        Py_XDECREF(quality_changes_key);
        Py_XDECREF(quality_changes_value);
        Py_XDECREF(user_key);
        Py_XDECREF(user_value);
        Py_XDECREF(variant_key);
        Py_XDECREF(variant_value);
        Py_XDECREF(preferences_source);
        Py_XDECREF(machine_stack_source);
        Py_XDECREF(extruder_train_source);
        Py_XDECREF(definition_changes_source);
        Py_XDECREF(quality_changes_source);
        Py_XDECREF(user_source);
        Py_XDECREF(variant_source);
        Py_DECREF(upgrade_preferences);
        Py_DECREF(upgrade_stack);
        Py_DECREF(upgrade_instance_container);
        Py_DECREF(upgrade_quality_changes);
        Py_DECREF(upgrade_variants);
        Py_DECREF(get_cfg_version);
        Py_DECREF(upgrade);
        return nullptr;
    }

    Py_DECREF(preferences_key);
    Py_DECREF(preferences_value);
    Py_DECREF(machine_stack_key);
    Py_DECREF(machine_stack_value);
    Py_DECREF(extruder_train_key);
    Py_DECREF(extruder_train_value);
    Py_DECREF(definition_changes_key);
    Py_DECREF(definition_changes_value);
    Py_DECREF(quality_changes_key);
    Py_DECREF(quality_changes_value);
    Py_DECREF(user_key);
    Py_DECREF(user_value);
    Py_DECREF(variant_key);
    Py_DECREF(variant_value);
    Py_DECREF(preferences_source);
    Py_DECREF(machine_stack_source);
    Py_DECREF(extruder_train_source);
    Py_DECREF(definition_changes_source);
    Py_DECREF(quality_changes_source);
    Py_DECREF(user_source);
    Py_DECREF(variant_source);
    Py_DECREF(upgrade_preferences);
    Py_DECREF(upgrade_stack);
    Py_DECREF(upgrade_instance_container);
    Py_DECREF(upgrade_quality_changes);
    Py_DECREF(upgrade_variants);
    Py_DECREF(get_cfg_version);
    Py_DECREF(upgrade);

    PyObject* metadata = Py_BuildValue("{s:O,s:O}", "version_upgrade", version_upgrade, "sources", sources);
    Py_DECREF(version_upgrade);
    Py_DECREF(sources);
    return metadata;
}

PyObject* plugin_entry_register_version_upgrade_32_to_33(PyObject*, PyObject* args)
{
    PyObject* app = nullptr;
    if (!PyArg_ParseTuple(args, "O:plugin_entry_register_version_upgrade_32_to_33", &app))
    {
        return nullptr;
    }

    PyObject* upgrade = import_attr_with_fallback("VersionUpgrade32to33", "plugins.VersionUpgrade.VersionUpgrade32to33", "upgrade");
    if (upgrade == nullptr)
    {
        return nullptr;
    }

    PyObject* registered = PyDict_New();
    if (registered == nullptr || PyDict_SetItemString(registered, "version_upgrade", upgrade) != 0)
    {
        Py_DECREF(upgrade);
        Py_XDECREF(registered);
        return nullptr;
    }

    Py_DECREF(upgrade);
    return registered;
}

PyObject* plugin_entry_version_upgrade_33_to_34_metadata(PyObject*, PyObject*)
{
    PyObject* upgrade = import_attr_with_fallback("VersionUpgrade33to34", "plugins.VersionUpgrade.VersionUpgrade33to34", "upgrade");
    if (upgrade == nullptr)
    {
        return nullptr;
    }

    PyObject* upgrade_instance_container = PyObject_GetAttrString(upgrade, "upgradeInstanceContainer");
    PyObject* get_cfg_version = upgrade_instance_container != nullptr ? PyObject_GetAttrString(upgrade, "getCfgVersion") : nullptr;
    if (upgrade_instance_container == nullptr || get_cfg_version == nullptr)
    {
        Py_XDECREF(upgrade_instance_container);
        Py_XDECREF(get_cfg_version);
        Py_DECREF(upgrade);
        return nullptr;
    }

    PyObject* version_upgrade = PyDict_New();
    PyObject* sources = PyDict_New();
    PyObject* definition_changes_key = Py_BuildValue("(si)", "definition_changes", 3000004);
    PyObject* definition_changes_value = Py_BuildValue("(siO)", "definition_changes", 4000004, upgrade_instance_container);
    PyObject* quality_changes_key = Py_BuildValue("(si)", "quality_changes", 3000004);
    PyObject* quality_changes_value = Py_BuildValue("(siO)", "quality_changes", 4000004, upgrade_instance_container);
    PyObject* quality_key = Py_BuildValue("(si)", "quality", 3000004);
    PyObject* quality_value = Py_BuildValue("(siO)", "quality", 4000004, upgrade_instance_container);
    PyObject* user_key = Py_BuildValue("(si)", "user", 3000004);
    PyObject* user_value = Py_BuildValue("(siO)", "user", 4000004, upgrade_instance_container);
    PyObject* definition_changes_source = plugin_entry_build_source_metadata(get_cfg_version, {"./definition_changes"});
    PyObject* quality_changes_source = plugin_entry_build_source_metadata(get_cfg_version, {"./quality_changes"});
    PyObject* quality_source = plugin_entry_build_source_metadata(get_cfg_version, {"./quality"});
    PyObject* user_source = plugin_entry_build_source_metadata(get_cfg_version, {"./user"});
    if (version_upgrade == nullptr || sources == nullptr ||
        definition_changes_key == nullptr || definition_changes_value == nullptr ||
        quality_changes_key == nullptr || quality_changes_value == nullptr ||
        quality_key == nullptr || quality_value == nullptr ||
        user_key == nullptr || user_value == nullptr ||
        definition_changes_source == nullptr || quality_changes_source == nullptr ||
        quality_source == nullptr || user_source == nullptr ||
        PyDict_SetItem(version_upgrade, definition_changes_key, definition_changes_value) != 0 ||
        PyDict_SetItem(version_upgrade, quality_changes_key, quality_changes_value) != 0 ||
        PyDict_SetItem(version_upgrade, quality_key, quality_value) != 0 ||
        PyDict_SetItem(version_upgrade, user_key, user_value) != 0 ||
        PyDict_SetItemString(sources, "definition_changes", definition_changes_source) != 0 ||
        PyDict_SetItemString(sources, "quality_changes", quality_changes_source) != 0 ||
        PyDict_SetItemString(sources, "quality", quality_source) != 0 ||
        PyDict_SetItemString(sources, "user", user_source) != 0)
    {
        Py_XDECREF(version_upgrade);
        Py_XDECREF(sources);
        Py_XDECREF(definition_changes_key);
        Py_XDECREF(definition_changes_value);
        Py_XDECREF(quality_changes_key);
        Py_XDECREF(quality_changes_value);
        Py_XDECREF(quality_key);
        Py_XDECREF(quality_value);
        Py_XDECREF(user_key);
        Py_XDECREF(user_value);
        Py_XDECREF(definition_changes_source);
        Py_XDECREF(quality_changes_source);
        Py_XDECREF(quality_source);
        Py_XDECREF(user_source);
        Py_DECREF(upgrade_instance_container);
        Py_DECREF(get_cfg_version);
        Py_DECREF(upgrade);
        return nullptr;
    }

    Py_DECREF(definition_changes_key);
    Py_DECREF(definition_changes_value);
    Py_DECREF(quality_changes_key);
    Py_DECREF(quality_changes_value);
    Py_DECREF(quality_key);
    Py_DECREF(quality_value);
    Py_DECREF(user_key);
    Py_DECREF(user_value);
    Py_DECREF(definition_changes_source);
    Py_DECREF(quality_changes_source);
    Py_DECREF(quality_source);
    Py_DECREF(user_source);
    Py_DECREF(upgrade_instance_container);
    Py_DECREF(get_cfg_version);
    Py_DECREF(upgrade);

    PyObject* metadata = Py_BuildValue("{s:O,s:O}", "version_upgrade", version_upgrade, "sources", sources);
    Py_DECREF(version_upgrade);
    Py_DECREF(sources);
    return metadata;
}

PyObject* plugin_entry_register_version_upgrade_33_to_34(PyObject*, PyObject* args)
{
    PyObject* app = nullptr;
    if (!PyArg_ParseTuple(args, "O:plugin_entry_register_version_upgrade_33_to_34", &app))
    {
        return nullptr;
    }

    PyObject* upgrade = import_attr_with_fallback("VersionUpgrade33to34", "plugins.VersionUpgrade.VersionUpgrade33to34", "upgrade");
    if (upgrade == nullptr)
    {
        return nullptr;
    }

    PyObject* registered = PyDict_New();
    if (registered == nullptr || PyDict_SetItemString(registered, "version_upgrade", upgrade) != 0)
    {
        Py_DECREF(upgrade);
        Py_XDECREF(registered);
        return nullptr;
    }

    Py_DECREF(upgrade);
    return registered;
}

PyObject* plugin_entry_version_upgrade_34_to_35_metadata(PyObject*, PyObject*)
{
    PyObject* upgrade = import_attr_with_fallback("VersionUpgrade34to35", "plugins.VersionUpgrade.VersionUpgrade34to35", "upgrade");
    if (upgrade == nullptr)
    {
        return nullptr;
    }

    PyObject* upgrade_preferences = PyObject_GetAttrString(upgrade, "upgradePreferences");
    PyObject* upgrade_instance_container = upgrade_preferences != nullptr ? PyObject_GetAttrString(upgrade, "upgradeInstanceContainer") : nullptr;
    PyObject* upgrade_stack = upgrade_instance_container != nullptr ? PyObject_GetAttrString(upgrade, "upgradeStack") : nullptr;
    PyObject* get_cfg_version = upgrade_stack != nullptr ? PyObject_GetAttrString(upgrade, "getCfgVersion") : nullptr;
    if (upgrade_preferences == nullptr || upgrade_instance_container == nullptr || upgrade_stack == nullptr || get_cfg_version == nullptr)
    {
        Py_XDECREF(upgrade_preferences);
        Py_XDECREF(upgrade_instance_container);
        Py_XDECREF(upgrade_stack);
        Py_XDECREF(get_cfg_version);
        Py_DECREF(upgrade);
        return nullptr;
    }

    PyObject* version_upgrade = PyDict_New();
    PyObject* sources = PyDict_New();
    PyObject* preferences_6000000_key = Py_BuildValue("(si)", "preferences", 6000000);
    PyObject* preferences_6000000_value = Py_BuildValue("(siO)", "preferences", 6000005, upgrade_preferences);
    PyObject* preferences_6000004_key = Py_BuildValue("(si)", "preferences", 6000004);
    PyObject* preferences_6000004_value = Py_BuildValue("(siO)", "preferences", 6000005, upgrade_preferences);
    PyObject* definition_changes_key = Py_BuildValue("(si)", "definition_changes", 4000004);
    PyObject* definition_changes_value = Py_BuildValue("(siO)", "definition_changes", 4000005, upgrade_instance_container);
    PyObject* quality_changes_key = Py_BuildValue("(si)", "quality_changes", 4000004);
    PyObject* quality_changes_value = Py_BuildValue("(siO)", "quality_changes", 4000005, upgrade_instance_container);
    PyObject* quality_key = Py_BuildValue("(si)", "quality", 4000004);
    PyObject* quality_value = Py_BuildValue("(siO)", "quality", 4000005, upgrade_instance_container);
    PyObject* user_key = Py_BuildValue("(si)", "user", 4000004);
    PyObject* user_value = Py_BuildValue("(siO)", "user", 4000005, upgrade_instance_container);
    PyObject* machine_stack_key = Py_BuildValue("(si)", "machine_stack", 4000004);
    PyObject* machine_stack_value = Py_BuildValue("(siO)", "machine_stack", 4000005, upgrade_stack);
    PyObject* extruder_train_key = Py_BuildValue("(si)", "extruder_train", 4000004);
    PyObject* extruder_train_value = Py_BuildValue("(siO)", "extruder_train", 4000005, upgrade_stack);
    PyObject* preferences_source = plugin_entry_build_source_metadata(get_cfg_version, {"."});
    PyObject* machine_stack_source = plugin_entry_build_source_metadata(get_cfg_version, {"./machine_instances"});
    PyObject* extruder_train_source = plugin_entry_build_source_metadata(get_cfg_version, {"./extruders"});
    PyObject* definition_changes_source = plugin_entry_build_source_metadata(get_cfg_version, {"./definition_changes"});
    PyObject* quality_changes_source = plugin_entry_build_source_metadata(get_cfg_version, {"./quality_changes"});
    PyObject* quality_source = plugin_entry_build_source_metadata(get_cfg_version, {"./quality"});
    PyObject* user_source = plugin_entry_build_source_metadata(get_cfg_version, {"./user"});
    if (version_upgrade == nullptr || sources == nullptr ||
        preferences_6000000_key == nullptr || preferences_6000000_value == nullptr ||
        preferences_6000004_key == nullptr || preferences_6000004_value == nullptr ||
        definition_changes_key == nullptr || definition_changes_value == nullptr ||
        quality_changes_key == nullptr || quality_changes_value == nullptr ||
        quality_key == nullptr || quality_value == nullptr ||
        user_key == nullptr || user_value == nullptr ||
        machine_stack_key == nullptr || machine_stack_value == nullptr ||
        extruder_train_key == nullptr || extruder_train_value == nullptr ||
        preferences_source == nullptr || machine_stack_source == nullptr || extruder_train_source == nullptr ||
        definition_changes_source == nullptr || quality_changes_source == nullptr || quality_source == nullptr ||
        user_source == nullptr ||
        PyDict_SetItem(version_upgrade, preferences_6000000_key, preferences_6000000_value) != 0 ||
        PyDict_SetItem(version_upgrade, preferences_6000004_key, preferences_6000004_value) != 0 ||
        PyDict_SetItem(version_upgrade, definition_changes_key, definition_changes_value) != 0 ||
        PyDict_SetItem(version_upgrade, quality_changes_key, quality_changes_value) != 0 ||
        PyDict_SetItem(version_upgrade, quality_key, quality_value) != 0 ||
        PyDict_SetItem(version_upgrade, user_key, user_value) != 0 ||
        PyDict_SetItem(version_upgrade, machine_stack_key, machine_stack_value) != 0 ||
        PyDict_SetItem(version_upgrade, extruder_train_key, extruder_train_value) != 0 ||
        PyDict_SetItemString(sources, "preferences", preferences_source) != 0 ||
        PyDict_SetItemString(sources, "machine_stack", machine_stack_source) != 0 ||
        PyDict_SetItemString(sources, "extruder_train", extruder_train_source) != 0 ||
        PyDict_SetItemString(sources, "definition_changes", definition_changes_source) != 0 ||
        PyDict_SetItemString(sources, "quality_changes", quality_changes_source) != 0 ||
        PyDict_SetItemString(sources, "quality", quality_source) != 0 ||
        PyDict_SetItemString(sources, "user", user_source) != 0)
    {
        Py_XDECREF(version_upgrade);
        Py_XDECREF(sources);
        Py_XDECREF(preferences_6000000_key);
        Py_XDECREF(preferences_6000000_value);
        Py_XDECREF(preferences_6000004_key);
        Py_XDECREF(preferences_6000004_value);
        Py_XDECREF(definition_changes_key);
        Py_XDECREF(definition_changes_value);
        Py_XDECREF(quality_changes_key);
        Py_XDECREF(quality_changes_value);
        Py_XDECREF(quality_key);
        Py_XDECREF(quality_value);
        Py_XDECREF(user_key);
        Py_XDECREF(user_value);
        Py_XDECREF(machine_stack_key);
        Py_XDECREF(machine_stack_value);
        Py_XDECREF(extruder_train_key);
        Py_XDECREF(extruder_train_value);
        Py_XDECREF(preferences_source);
        Py_XDECREF(machine_stack_source);
        Py_XDECREF(extruder_train_source);
        Py_XDECREF(definition_changes_source);
        Py_XDECREF(quality_changes_source);
        Py_XDECREF(quality_source);
        Py_XDECREF(user_source);
        Py_DECREF(upgrade_preferences);
        Py_DECREF(upgrade_instance_container);
        Py_DECREF(upgrade_stack);
        Py_DECREF(get_cfg_version);
        Py_DECREF(upgrade);
        return nullptr;
    }

    Py_DECREF(preferences_6000000_key);
    Py_DECREF(preferences_6000000_value);
    Py_DECREF(preferences_6000004_key);
    Py_DECREF(preferences_6000004_value);
    Py_DECREF(definition_changes_key);
    Py_DECREF(definition_changes_value);
    Py_DECREF(quality_changes_key);
    Py_DECREF(quality_changes_value);
    Py_DECREF(quality_key);
    Py_DECREF(quality_value);
    Py_DECREF(user_key);
    Py_DECREF(user_value);
    Py_DECREF(machine_stack_key);
    Py_DECREF(machine_stack_value);
    Py_DECREF(extruder_train_key);
    Py_DECREF(extruder_train_value);
    Py_DECREF(preferences_source);
    Py_DECREF(machine_stack_source);
    Py_DECREF(extruder_train_source);
    Py_DECREF(definition_changes_source);
    Py_DECREF(quality_changes_source);
    Py_DECREF(quality_source);
    Py_DECREF(user_source);
    Py_DECREF(upgrade_preferences);
    Py_DECREF(upgrade_instance_container);
    Py_DECREF(upgrade_stack);
    Py_DECREF(get_cfg_version);
    Py_DECREF(upgrade);

    PyObject* metadata = Py_BuildValue("{s:O,s:O}", "version_upgrade", version_upgrade, "sources", sources);
    Py_DECREF(version_upgrade);
    Py_DECREF(sources);
    return metadata;
}

PyObject* plugin_entry_register_version_upgrade_34_to_35(PyObject*, PyObject* args)
{
    PyObject* app = nullptr;
    if (!PyArg_ParseTuple(args, "O:plugin_entry_register_version_upgrade_34_to_35", &app))
    {
        return nullptr;
    }

    PyObject* upgrade = import_attr_with_fallback("VersionUpgrade34to35", "plugins.VersionUpgrade.VersionUpgrade34to35", "upgrade");
    if (upgrade == nullptr)
    {
        return nullptr;
    }

    PyObject* registered = PyDict_New();
    if (registered == nullptr || PyDict_SetItemString(registered, "version_upgrade", upgrade) != 0)
    {
        Py_DECREF(upgrade);
        Py_XDECREF(registered);
        return nullptr;
    }

    Py_DECREF(upgrade);
    return registered;
}

PyObject* plugin_entry_version_upgrade_35_to_40_metadata(PyObject*, PyObject*)
{
    PyObject* upgrade = import_attr_with_fallback("VersionUpgrade35to40", "plugins.VersionUpgrade.VersionUpgrade35to40", "upgrade");
    if (upgrade == nullptr)
    {
        return nullptr;
    }

    PyObject* upgrade_preferences = PyObject_GetAttrString(upgrade, "upgradePreferences");
    PyObject* upgrade_instance_container = upgrade_preferences != nullptr ? PyObject_GetAttrString(upgrade, "upgradeInstanceContainer") : nullptr;
    PyObject* upgrade_stack = upgrade_instance_container != nullptr ? PyObject_GetAttrString(upgrade, "upgradeStack") : nullptr;
    PyObject* get_cfg_version = upgrade_stack != nullptr ? PyObject_GetAttrString(upgrade, "getCfgVersion") : nullptr;
    if (upgrade_preferences == nullptr || upgrade_instance_container == nullptr || upgrade_stack == nullptr || get_cfg_version == nullptr)
    {
        Py_XDECREF(upgrade_preferences);
        Py_XDECREF(upgrade_instance_container);
        Py_XDECREF(upgrade_stack);
        Py_XDECREF(get_cfg_version);
        Py_DECREF(upgrade);
        return nullptr;
    }

    PyObject* version_upgrade = PyDict_New();
    PyObject* sources = PyDict_New();
    PyObject* preferences_key = Py_BuildValue("(si)", "preferences", 6000005);
    PyObject* preferences_value = Py_BuildValue("(siO)", "preferences", 6000006, upgrade_preferences);
    PyObject* definition_changes_key = Py_BuildValue("(si)", "definition_changes", 4000005);
    PyObject* definition_changes_value = Py_BuildValue("(siO)", "definition_changes", 4000006, upgrade_instance_container);
    PyObject* quality_changes_key = Py_BuildValue("(si)", "quality_changes", 4000005);
    PyObject* quality_changes_value = Py_BuildValue("(siO)", "quality_changes", 4000006, upgrade_instance_container);
    PyObject* quality_key = Py_BuildValue("(si)", "quality", 4000005);
    PyObject* quality_value = Py_BuildValue("(siO)", "quality", 4000006, upgrade_instance_container);
    PyObject* user_key = Py_BuildValue("(si)", "user", 4000005);
    PyObject* user_value = Py_BuildValue("(siO)", "user", 4000006, upgrade_instance_container);
    PyObject* machine_stack_key = Py_BuildValue("(si)", "machine_stack", 4000005);
    PyObject* machine_stack_value = Py_BuildValue("(siO)", "machine_stack", 4000006, upgrade_stack);
    PyObject* extruder_train_key = Py_BuildValue("(si)", "extruder_train", 4000005);
    PyObject* extruder_train_value = Py_BuildValue("(siO)", "extruder_train", 4000006, upgrade_stack);
    PyObject* preferences_source = plugin_entry_build_source_metadata(get_cfg_version, {"."});
    PyObject* machine_stack_source = plugin_entry_build_source_metadata(get_cfg_version, {"./machine_instances"});
    PyObject* extruder_train_source = plugin_entry_build_source_metadata(get_cfg_version, {"./extruders"});
    PyObject* definition_changes_source = plugin_entry_build_source_metadata(get_cfg_version, {"./definition_changes"});
    PyObject* quality_changes_source = plugin_entry_build_source_metadata(get_cfg_version, {"./quality_changes"});
    PyObject* quality_source = plugin_entry_build_source_metadata(get_cfg_version, {"./quality"});
    PyObject* user_source = plugin_entry_build_source_metadata(get_cfg_version, {"./user"});
    if (version_upgrade == nullptr || sources == nullptr ||
        preferences_key == nullptr || preferences_value == nullptr ||
        definition_changes_key == nullptr || definition_changes_value == nullptr ||
        quality_changes_key == nullptr || quality_changes_value == nullptr ||
        quality_key == nullptr || quality_value == nullptr ||
        user_key == nullptr || user_value == nullptr ||
        machine_stack_key == nullptr || machine_stack_value == nullptr ||
        extruder_train_key == nullptr || extruder_train_value == nullptr ||
        preferences_source == nullptr || machine_stack_source == nullptr || extruder_train_source == nullptr ||
        definition_changes_source == nullptr || quality_changes_source == nullptr || quality_source == nullptr ||
        user_source == nullptr ||
        PyDict_SetItem(version_upgrade, preferences_key, preferences_value) != 0 ||
        PyDict_SetItem(version_upgrade, definition_changes_key, definition_changes_value) != 0 ||
        PyDict_SetItem(version_upgrade, quality_changes_key, quality_changes_value) != 0 ||
        PyDict_SetItem(version_upgrade, quality_key, quality_value) != 0 ||
        PyDict_SetItem(version_upgrade, user_key, user_value) != 0 ||
        PyDict_SetItem(version_upgrade, machine_stack_key, machine_stack_value) != 0 ||
        PyDict_SetItem(version_upgrade, extruder_train_key, extruder_train_value) != 0 ||
        PyDict_SetItemString(sources, "preferences", preferences_source) != 0 ||
        PyDict_SetItemString(sources, "machine_stack", machine_stack_source) != 0 ||
        PyDict_SetItemString(sources, "extruder_train", extruder_train_source) != 0 ||
        PyDict_SetItemString(sources, "definition_changes", definition_changes_source) != 0 ||
        PyDict_SetItemString(sources, "quality_changes", quality_changes_source) != 0 ||
        PyDict_SetItemString(sources, "quality", quality_source) != 0 ||
        PyDict_SetItemString(sources, "user", user_source) != 0)
    {
        Py_XDECREF(version_upgrade);
        Py_XDECREF(sources);
        Py_XDECREF(preferences_key);
        Py_XDECREF(preferences_value);
        Py_XDECREF(definition_changes_key);
        Py_XDECREF(definition_changes_value);
        Py_XDECREF(quality_changes_key);
        Py_XDECREF(quality_changes_value);
        Py_XDECREF(quality_key);
        Py_XDECREF(quality_value);
        Py_XDECREF(user_key);
        Py_XDECREF(user_value);
        Py_XDECREF(machine_stack_key);
        Py_XDECREF(machine_stack_value);
        Py_XDECREF(extruder_train_key);
        Py_XDECREF(extruder_train_value);
        Py_XDECREF(preferences_source);
        Py_XDECREF(machine_stack_source);
        Py_XDECREF(extruder_train_source);
        Py_XDECREF(definition_changes_source);
        Py_XDECREF(quality_changes_source);
        Py_XDECREF(quality_source);
        Py_XDECREF(user_source);
        Py_DECREF(upgrade_preferences);
        Py_DECREF(upgrade_instance_container);
        Py_DECREF(upgrade_stack);
        Py_DECREF(get_cfg_version);
        Py_DECREF(upgrade);
        return nullptr;
    }

    Py_DECREF(preferences_key);
    Py_DECREF(preferences_value);
    Py_DECREF(definition_changes_key);
    Py_DECREF(definition_changes_value);
    Py_DECREF(quality_changes_key);
    Py_DECREF(quality_changes_value);
    Py_DECREF(quality_key);
    Py_DECREF(quality_value);
    Py_DECREF(user_key);
    Py_DECREF(user_value);
    Py_DECREF(machine_stack_key);
    Py_DECREF(machine_stack_value);
    Py_DECREF(extruder_train_key);
    Py_DECREF(extruder_train_value);
    Py_DECREF(preferences_source);
    Py_DECREF(machine_stack_source);
    Py_DECREF(extruder_train_source);
    Py_DECREF(definition_changes_source);
    Py_DECREF(quality_changes_source);
    Py_DECREF(quality_source);
    Py_DECREF(user_source);
    Py_DECREF(upgrade_preferences);
    Py_DECREF(upgrade_instance_container);
    Py_DECREF(upgrade_stack);
    Py_DECREF(get_cfg_version);
    Py_DECREF(upgrade);

    PyObject* metadata = Py_BuildValue("{s:O,s:O}", "version_upgrade", version_upgrade, "sources", sources);
    Py_DECREF(version_upgrade);
    Py_DECREF(sources);
    return metadata;
}

PyObject* plugin_entry_register_version_upgrade_35_to_40(PyObject*, PyObject* args)
{
    PyObject* app = nullptr;
    if (!PyArg_ParseTuple(args, "O:plugin_entry_register_version_upgrade_35_to_40", &app))
    {
        return nullptr;
    }

    PyObject* upgrade = import_attr_with_fallback("VersionUpgrade35to40", "plugins.VersionUpgrade.VersionUpgrade35to40", "upgrade");
    if (upgrade == nullptr)
    {
        return nullptr;
    }

    PyObject* registered = PyDict_New();
    if (registered == nullptr || PyDict_SetItemString(registered, "version_upgrade", upgrade) != 0)
    {
        Py_DECREF(upgrade);
        Py_XDECREF(registered);
        return nullptr;
    }

    Py_DECREF(upgrade);
    return registered;
}

PyObject* plugin_entry_version_upgrade_40_to_41_metadata(PyObject*, PyObject*)
{
    PyObject* upgrade = import_attr_with_fallback("VersionUpgrade40to41", "plugins.VersionUpgrade.VersionUpgrade40to41", "upgrade");
    if (upgrade == nullptr)
    {
        return nullptr;
    }

    PyObject* upgrade_preferences = PyObject_GetAttrString(upgrade, "upgradePreferences");
    PyObject* upgrade_stack = upgrade_preferences != nullptr ? PyObject_GetAttrString(upgrade, "upgradeStack") : nullptr;
    PyObject* upgrade_instance_container = upgrade_stack != nullptr ? PyObject_GetAttrString(upgrade, "upgradeInstanceContainer") : nullptr;
    PyObject* get_cfg_version = upgrade_instance_container != nullptr ? PyObject_GetAttrString(upgrade, "getCfgVersion") : nullptr;
    if (upgrade_preferences == nullptr || upgrade_stack == nullptr || upgrade_instance_container == nullptr || get_cfg_version == nullptr)
    {
        Py_XDECREF(upgrade_preferences);
        Py_XDECREF(upgrade_stack);
        Py_XDECREF(upgrade_instance_container);
        Py_XDECREF(get_cfg_version);
        Py_DECREF(upgrade);
        return nullptr;
    }

    PyObject* version_upgrade = PyDict_New();
    PyObject* sources = PyDict_New();
    PyObject* preferences_key = Py_BuildValue("(si)", "preferences", 6000006);
    PyObject* preferences_value = Py_BuildValue("(siO)", "preferences", 6000007, upgrade_preferences);
    PyObject* machine_stack_key = Py_BuildValue("(si)", "machine_stack", 4000006);
    PyObject* machine_stack_value = Py_BuildValue("(siO)", "machine_stack", 4000007, upgrade_stack);
    PyObject* extruder_train_key = Py_BuildValue("(si)", "extruder_train", 4000006);
    PyObject* extruder_train_value = Py_BuildValue("(siO)", "extruder_train", 4000007, upgrade_stack);
    PyObject* definition_changes_key = Py_BuildValue("(si)", "definition_changes", 4000006);
    PyObject* definition_changes_value = Py_BuildValue("(siO)", "definition_changes", 4000007, upgrade_instance_container);
    PyObject* quality_changes_key = Py_BuildValue("(si)", "quality_changes", 4000006);
    PyObject* quality_changes_value = Py_BuildValue("(siO)", "quality_changes", 4000007, upgrade_instance_container);
    PyObject* quality_key = Py_BuildValue("(si)", "quality", 4000006);
    PyObject* quality_value = Py_BuildValue("(siO)", "quality", 4000007, upgrade_instance_container);
    PyObject* user_key = Py_BuildValue("(si)", "user", 4000006);
    PyObject* user_value = Py_BuildValue("(siO)", "user", 4000007, upgrade_instance_container);
    PyObject* preferences_source = plugin_entry_build_source_metadata(get_cfg_version, {"."});
    PyObject* machine_stack_source = plugin_entry_build_source_metadata(get_cfg_version, {"./machine_instances"});
    PyObject* extruder_train_source = plugin_entry_build_source_metadata(get_cfg_version, {"./extruders"});
    PyObject* definition_changes_source = plugin_entry_build_source_metadata(get_cfg_version, {"./definition_changes"});
    PyObject* quality_changes_source = plugin_entry_build_source_metadata(get_cfg_version, {"./quality_changes"});
    PyObject* quality_source = plugin_entry_build_source_metadata(get_cfg_version, {"./quality"});
    PyObject* user_source = plugin_entry_build_source_metadata(get_cfg_version, {"./user"});
    if (version_upgrade == nullptr || sources == nullptr ||
        preferences_key == nullptr || preferences_value == nullptr ||
        machine_stack_key == nullptr || machine_stack_value == nullptr ||
        extruder_train_key == nullptr || extruder_train_value == nullptr ||
        definition_changes_key == nullptr || definition_changes_value == nullptr ||
        quality_changes_key == nullptr || quality_changes_value == nullptr ||
        quality_key == nullptr || quality_value == nullptr ||
        user_key == nullptr || user_value == nullptr ||
        preferences_source == nullptr || machine_stack_source == nullptr || extruder_train_source == nullptr ||
        definition_changes_source == nullptr || quality_changes_source == nullptr || quality_source == nullptr ||
        user_source == nullptr ||
        PyDict_SetItem(version_upgrade, preferences_key, preferences_value) != 0 ||
        PyDict_SetItem(version_upgrade, machine_stack_key, machine_stack_value) != 0 ||
        PyDict_SetItem(version_upgrade, extruder_train_key, extruder_train_value) != 0 ||
        PyDict_SetItem(version_upgrade, definition_changes_key, definition_changes_value) != 0 ||
        PyDict_SetItem(version_upgrade, quality_changes_key, quality_changes_value) != 0 ||
        PyDict_SetItem(version_upgrade, quality_key, quality_value) != 0 ||
        PyDict_SetItem(version_upgrade, user_key, user_value) != 0 ||
        PyDict_SetItemString(sources, "preferences", preferences_source) != 0 ||
        PyDict_SetItemString(sources, "machine_stack", machine_stack_source) != 0 ||
        PyDict_SetItemString(sources, "extruder_train", extruder_train_source) != 0 ||
        PyDict_SetItemString(sources, "definition_changes", definition_changes_source) != 0 ||
        PyDict_SetItemString(sources, "quality_changes", quality_changes_source) != 0 ||
        PyDict_SetItemString(sources, "quality", quality_source) != 0 ||
        PyDict_SetItemString(sources, "user", user_source) != 0)
    {
        Py_XDECREF(version_upgrade);
        Py_XDECREF(sources);
        Py_XDECREF(preferences_key);
        Py_XDECREF(preferences_value);
        Py_XDECREF(machine_stack_key);
        Py_XDECREF(machine_stack_value);
        Py_XDECREF(extruder_train_key);
        Py_XDECREF(extruder_train_value);
        Py_XDECREF(definition_changes_key);
        Py_XDECREF(definition_changes_value);
        Py_XDECREF(quality_changes_key);
        Py_XDECREF(quality_changes_value);
        Py_XDECREF(quality_key);
        Py_XDECREF(quality_value);
        Py_XDECREF(user_key);
        Py_XDECREF(user_value);
        Py_XDECREF(preferences_source);
        Py_XDECREF(machine_stack_source);
        Py_XDECREF(extruder_train_source);
        Py_XDECREF(definition_changes_source);
        Py_XDECREF(quality_changes_source);
        Py_XDECREF(quality_source);
        Py_XDECREF(user_source);
        Py_DECREF(upgrade_preferences);
        Py_DECREF(upgrade_stack);
        Py_DECREF(upgrade_instance_container);
        Py_DECREF(get_cfg_version);
        Py_DECREF(upgrade);
        return nullptr;
    }

    Py_DECREF(preferences_key);
    Py_DECREF(preferences_value);
    Py_DECREF(machine_stack_key);
    Py_DECREF(machine_stack_value);
    Py_DECREF(extruder_train_key);
    Py_DECREF(extruder_train_value);
    Py_DECREF(definition_changes_key);
    Py_DECREF(definition_changes_value);
    Py_DECREF(quality_changes_key);
    Py_DECREF(quality_changes_value);
    Py_DECREF(quality_key);
    Py_DECREF(quality_value);
    Py_DECREF(user_key);
    Py_DECREF(user_value);
    Py_DECREF(preferences_source);
    Py_DECREF(machine_stack_source);
    Py_DECREF(extruder_train_source);
    Py_DECREF(definition_changes_source);
    Py_DECREF(quality_changes_source);
    Py_DECREF(quality_source);
    Py_DECREF(user_source);
    Py_DECREF(upgrade_preferences);
    Py_DECREF(upgrade_stack);
    Py_DECREF(upgrade_instance_container);
    Py_DECREF(get_cfg_version);
    Py_DECREF(upgrade);

    PyObject* metadata = Py_BuildValue("{s:O,s:O}", "version_upgrade", version_upgrade, "sources", sources);
    Py_DECREF(version_upgrade);
    Py_DECREF(sources);
    return metadata;
}

PyObject* plugin_entry_register_version_upgrade_40_to_41(PyObject*, PyObject* args)
{
    PyObject* app = nullptr;
    if (!PyArg_ParseTuple(args, "O:plugin_entry_register_version_upgrade_40_to_41", &app))
    {
        return nullptr;
    }

    PyObject* upgrade = import_attr_with_fallback("VersionUpgrade40to41", "plugins.VersionUpgrade.VersionUpgrade40to41", "upgrade");
    if (upgrade == nullptr)
    {
        return nullptr;
    }

    PyObject* registered = PyDict_New();
    if (registered == nullptr || PyDict_SetItemString(registered, "version_upgrade", upgrade) != 0)
    {
        Py_DECREF(upgrade);
        Py_XDECREF(registered);
        return nullptr;
    }

    Py_DECREF(upgrade);
    return registered;
}

PyObject* plugin_entry_version_upgrade_41_to_42_metadata(PyObject*, PyObject*)
{
    PyObject* upgrade = import_attr_with_fallback("VersionUpgrade41to42", "plugins.VersionUpgrade.VersionUpgrade41to42", "upgrade");
    if (upgrade == nullptr)
    {
        return nullptr;
    }

    PyObject* upgrade_preferences = PyObject_GetAttrString(upgrade, "upgradePreferences");
    PyObject* upgrade_stack = upgrade_preferences != nullptr ? PyObject_GetAttrString(upgrade, "upgradeStack") : nullptr;
    PyObject* upgrade_instance_container = upgrade_stack != nullptr ? PyObject_GetAttrString(upgrade, "upgradeInstanceContainer") : nullptr;
    PyObject* get_cfg_version = upgrade_instance_container != nullptr ? PyObject_GetAttrString(upgrade, "getCfgVersion") : nullptr;
    if (upgrade_preferences == nullptr || upgrade_stack == nullptr || upgrade_instance_container == nullptr || get_cfg_version == nullptr)
    {
        Py_XDECREF(upgrade_preferences);
        Py_XDECREF(upgrade_stack);
        Py_XDECREF(upgrade_instance_container);
        Py_XDECREF(get_cfg_version);
        Py_DECREF(upgrade);
        return nullptr;
    }

    PyObject* version_upgrade = PyDict_New();
    PyObject* sources = PyDict_New();
    PyObject* preferences_key = Py_BuildValue("(si)", "preferences", 6000007);
    PyObject* preferences_value = Py_BuildValue("(siO)", "preferences", 6000008, upgrade_preferences);
    PyObject* machine_stack_key = Py_BuildValue("(si)", "machine_stack", 4000007);
    PyObject* machine_stack_value = Py_BuildValue("(siO)", "machine_stack", 4000008, upgrade_stack);
    PyObject* extruder_train_key = Py_BuildValue("(si)", "extruder_train", 4000007);
    PyObject* extruder_train_value = Py_BuildValue("(siO)", "extruder_train", 4000008, upgrade_stack);
    PyObject* definition_changes_key = Py_BuildValue("(si)", "definition_changes", 4000007);
    PyObject* definition_changes_value = Py_BuildValue("(siO)", "definition_changes", 4000008, upgrade_instance_container);
    PyObject* quality_changes_key = Py_BuildValue("(si)", "quality_changes", 4000007);
    PyObject* quality_changes_value = Py_BuildValue("(siO)", "quality_changes", 4000008, upgrade_instance_container);
    PyObject* quality_key = Py_BuildValue("(si)", "quality", 4000007);
    PyObject* quality_value = Py_BuildValue("(siO)", "quality", 4000008, upgrade_instance_container);
    PyObject* user_key = Py_BuildValue("(si)", "user", 4000007);
    PyObject* user_value = Py_BuildValue("(siO)", "user", 4000008, upgrade_instance_container);
    PyObject* preferences_source = plugin_entry_build_source_metadata(get_cfg_version, {"."});
    PyObject* machine_stack_source = plugin_entry_build_source_metadata(get_cfg_version, {"./machine_instances"});
    PyObject* extruder_train_source = plugin_entry_build_source_metadata(get_cfg_version, {"./extruders"});
    PyObject* definition_changes_source = plugin_entry_build_source_metadata(get_cfg_version, {"./definition_changes"});
    PyObject* quality_changes_source = plugin_entry_build_source_metadata(get_cfg_version, {"./quality_changes"});
    PyObject* quality_source = plugin_entry_build_source_metadata(get_cfg_version, {"./quality"});
    PyObject* user_source = plugin_entry_build_source_metadata(get_cfg_version, {"./user"});
    if (version_upgrade == nullptr || sources == nullptr ||
        preferences_key == nullptr || preferences_value == nullptr ||
        machine_stack_key == nullptr || machine_stack_value == nullptr ||
        extruder_train_key == nullptr || extruder_train_value == nullptr ||
        definition_changes_key == nullptr || definition_changes_value == nullptr ||
        quality_changes_key == nullptr || quality_changes_value == nullptr ||
        quality_key == nullptr || quality_value == nullptr ||
        user_key == nullptr || user_value == nullptr ||
        preferences_source == nullptr || machine_stack_source == nullptr || extruder_train_source == nullptr ||
        definition_changes_source == nullptr || quality_changes_source == nullptr || quality_source == nullptr ||
        user_source == nullptr ||
        PyDict_SetItem(version_upgrade, preferences_key, preferences_value) != 0 ||
        PyDict_SetItem(version_upgrade, machine_stack_key, machine_stack_value) != 0 ||
        PyDict_SetItem(version_upgrade, extruder_train_key, extruder_train_value) != 0 ||
        PyDict_SetItem(version_upgrade, definition_changes_key, definition_changes_value) != 0 ||
        PyDict_SetItem(version_upgrade, quality_changes_key, quality_changes_value) != 0 ||
        PyDict_SetItem(version_upgrade, quality_key, quality_value) != 0 ||
        PyDict_SetItem(version_upgrade, user_key, user_value) != 0 ||
        PyDict_SetItemString(sources, "preferences", preferences_source) != 0 ||
        PyDict_SetItemString(sources, "machine_stack", machine_stack_source) != 0 ||
        PyDict_SetItemString(sources, "extruder_train", extruder_train_source) != 0 ||
        PyDict_SetItemString(sources, "definition_changes", definition_changes_source) != 0 ||
        PyDict_SetItemString(sources, "quality_changes", quality_changes_source) != 0 ||
        PyDict_SetItemString(sources, "quality", quality_source) != 0 ||
        PyDict_SetItemString(sources, "user", user_source) != 0)
    {
        Py_XDECREF(version_upgrade);
        Py_XDECREF(sources);
        Py_XDECREF(preferences_key);
        Py_XDECREF(preferences_value);
        Py_XDECREF(machine_stack_key);
        Py_XDECREF(machine_stack_value);
        Py_XDECREF(extruder_train_key);
        Py_XDECREF(extruder_train_value);
        Py_XDECREF(definition_changes_key);
        Py_XDECREF(definition_changes_value);
        Py_XDECREF(quality_changes_key);
        Py_XDECREF(quality_changes_value);
        Py_XDECREF(quality_key);
        Py_XDECREF(quality_value);
        Py_XDECREF(user_key);
        Py_XDECREF(user_value);
        Py_XDECREF(preferences_source);
        Py_XDECREF(machine_stack_source);
        Py_XDECREF(extruder_train_source);
        Py_XDECREF(definition_changes_source);
        Py_XDECREF(quality_changes_source);
        Py_XDECREF(quality_source);
        Py_XDECREF(user_source);
        Py_DECREF(upgrade_preferences);
        Py_DECREF(upgrade_stack);
        Py_DECREF(upgrade_instance_container);
        Py_DECREF(get_cfg_version);
        Py_DECREF(upgrade);
        return nullptr;
    }

    Py_DECREF(preferences_key);
    Py_DECREF(preferences_value);
    Py_DECREF(machine_stack_key);
    Py_DECREF(machine_stack_value);
    Py_DECREF(extruder_train_key);
    Py_DECREF(extruder_train_value);
    Py_DECREF(definition_changes_key);
    Py_DECREF(definition_changes_value);
    Py_DECREF(quality_changes_key);
    Py_DECREF(quality_changes_value);
    Py_DECREF(quality_key);
    Py_DECREF(quality_value);
    Py_DECREF(user_key);
    Py_DECREF(user_value);
    Py_DECREF(preferences_source);
    Py_DECREF(machine_stack_source);
    Py_DECREF(extruder_train_source);
    Py_DECREF(definition_changes_source);
    Py_DECREF(quality_changes_source);
    Py_DECREF(quality_source);
    Py_DECREF(user_source);
    Py_DECREF(upgrade_preferences);
    Py_DECREF(upgrade_stack);
    Py_DECREF(upgrade_instance_container);
    Py_DECREF(get_cfg_version);
    Py_DECREF(upgrade);

    PyObject* metadata = Py_BuildValue("{s:O,s:O}", "version_upgrade", version_upgrade, "sources", sources);
    Py_DECREF(version_upgrade);
    Py_DECREF(sources);
    return metadata;
}

PyObject* plugin_entry_register_version_upgrade_41_to_42(PyObject*, PyObject* args)
{
    PyObject* app = nullptr;
    if (!PyArg_ParseTuple(args, "O:plugin_entry_register_version_upgrade_41_to_42", &app))
    {
        return nullptr;
    }

    PyObject* upgrade = import_attr_with_fallback("VersionUpgrade41to42", "plugins.VersionUpgrade.VersionUpgrade41to42", "upgrade");
    if (upgrade == nullptr)
    {
        return nullptr;
    }

    PyObject* registered = PyDict_New();
    if (registered == nullptr || PyDict_SetItemString(registered, "version_upgrade", upgrade) != 0)
    {
        Py_DECREF(upgrade);
        Py_XDECREF(registered);
        return nullptr;
    }

    Py_DECREF(upgrade);
    return registered;
}

PyObject* plugin_entry_version_upgrade_42_to_43_metadata(PyObject*, PyObject*)
{
    PyObject* upgrade = import_attr_with_fallback("VersionUpgrade42to43", "plugins.VersionUpgrade.VersionUpgrade42to43", "upgrade");
    if (upgrade == nullptr)
    {
        return nullptr;
    }

    PyObject* upgrade_preferences = PyObject_GetAttrString(upgrade, "upgradePreferences");
    PyObject* upgrade_stack = upgrade_preferences != nullptr ? PyObject_GetAttrString(upgrade, "upgradeStack") : nullptr;
    PyObject* upgrade_instance_container = upgrade_stack != nullptr ? PyObject_GetAttrString(upgrade, "upgradeInstanceContainer") : nullptr;
    PyObject* get_cfg_version = upgrade_instance_container != nullptr ? PyObject_GetAttrString(upgrade, "getCfgVersion") : nullptr;
    if (upgrade_preferences == nullptr || upgrade_stack == nullptr || upgrade_instance_container == nullptr || get_cfg_version == nullptr)
    {
        Py_XDECREF(upgrade_preferences);
        Py_XDECREF(upgrade_stack);
        Py_XDECREF(upgrade_instance_container);
        Py_XDECREF(get_cfg_version);
        Py_DECREF(upgrade);
        return nullptr;
    }

    PyObject* version_upgrade = PyDict_New();
    PyObject* sources = PyDict_New();
    PyObject* preferences_key = Py_BuildValue("(si)", "preferences", 6000008);
    PyObject* preferences_value = Py_BuildValue("(siO)", "preferences", 6000009, upgrade_preferences);
    PyObject* machine_stack_key = Py_BuildValue("(si)", "machine_stack", 4000008);
    PyObject* machine_stack_value = Py_BuildValue("(siO)", "machine_stack", 4000009, upgrade_stack);
    PyObject* extruder_train_key = Py_BuildValue("(si)", "extruder_train", 4000008);
    PyObject* extruder_train_value = Py_BuildValue("(siO)", "extruder_train", 4000009, upgrade_stack);
    PyObject* definition_changes_key = Py_BuildValue("(si)", "definition_changes", 4000008);
    PyObject* definition_changes_value = Py_BuildValue("(siO)", "definition_changes", 4000009, upgrade_instance_container);
    PyObject* quality_changes_key = Py_BuildValue("(si)", "quality_changes", 4000008);
    PyObject* quality_changes_value = Py_BuildValue("(siO)", "quality_changes", 4000009, upgrade_instance_container);
    PyObject* quality_key = Py_BuildValue("(si)", "quality", 4000008);
    PyObject* quality_value = Py_BuildValue("(siO)", "quality", 4000009, upgrade_instance_container);
    PyObject* user_key = Py_BuildValue("(si)", "user", 4000008);
    PyObject* user_value = Py_BuildValue("(siO)", "user", 4000009, upgrade_instance_container);
    PyObject* preferences_source = plugin_entry_build_source_metadata(get_cfg_version, {"."});
    PyObject* machine_stack_source = plugin_entry_build_source_metadata(get_cfg_version, {"./machine_instances"});
    PyObject* extruder_train_source = plugin_entry_build_source_metadata(get_cfg_version, {"./extruders"});
    PyObject* definition_changes_source = plugin_entry_build_source_metadata(get_cfg_version, {"./definition_changes"});
    PyObject* quality_changes_source = plugin_entry_build_source_metadata(get_cfg_version, {"./quality_changes"});
    PyObject* quality_source = plugin_entry_build_source_metadata(get_cfg_version, {"./quality"});
    PyObject* user_source = plugin_entry_build_source_metadata(get_cfg_version, {"./user"});
    if (version_upgrade == nullptr || sources == nullptr ||
        preferences_key == nullptr || preferences_value == nullptr ||
        machine_stack_key == nullptr || machine_stack_value == nullptr ||
        extruder_train_key == nullptr || extruder_train_value == nullptr ||
        definition_changes_key == nullptr || definition_changes_value == nullptr ||
        quality_changes_key == nullptr || quality_changes_value == nullptr ||
        quality_key == nullptr || quality_value == nullptr ||
        user_key == nullptr || user_value == nullptr ||
        preferences_source == nullptr || machine_stack_source == nullptr || extruder_train_source == nullptr ||
        definition_changes_source == nullptr || quality_changes_source == nullptr || quality_source == nullptr ||
        user_source == nullptr ||
        PyDict_SetItem(version_upgrade, preferences_key, preferences_value) != 0 ||
        PyDict_SetItem(version_upgrade, machine_stack_key, machine_stack_value) != 0 ||
        PyDict_SetItem(version_upgrade, extruder_train_key, extruder_train_value) != 0 ||
        PyDict_SetItem(version_upgrade, definition_changes_key, definition_changes_value) != 0 ||
        PyDict_SetItem(version_upgrade, quality_changes_key, quality_changes_value) != 0 ||
        PyDict_SetItem(version_upgrade, quality_key, quality_value) != 0 ||
        PyDict_SetItem(version_upgrade, user_key, user_value) != 0 ||
        PyDict_SetItemString(sources, "preferences", preferences_source) != 0 ||
        PyDict_SetItemString(sources, "machine_stack", machine_stack_source) != 0 ||
        PyDict_SetItemString(sources, "extruder_train", extruder_train_source) != 0 ||
        PyDict_SetItemString(sources, "definition_changes", definition_changes_source) != 0 ||
        PyDict_SetItemString(sources, "quality_changes", quality_changes_source) != 0 ||
        PyDict_SetItemString(sources, "quality", quality_source) != 0 ||
        PyDict_SetItemString(sources, "user", user_source) != 0)
    {
        Py_XDECREF(version_upgrade);
        Py_XDECREF(sources);
        Py_XDECREF(preferences_key);
        Py_XDECREF(preferences_value);
        Py_XDECREF(machine_stack_key);
        Py_XDECREF(machine_stack_value);
        Py_XDECREF(extruder_train_key);
        Py_XDECREF(extruder_train_value);
        Py_XDECREF(definition_changes_key);
        Py_XDECREF(definition_changes_value);
        Py_XDECREF(quality_changes_key);
        Py_XDECREF(quality_changes_value);
        Py_XDECREF(quality_key);
        Py_XDECREF(quality_value);
        Py_XDECREF(user_key);
        Py_XDECREF(user_value);
        Py_XDECREF(preferences_source);
        Py_XDECREF(machine_stack_source);
        Py_XDECREF(extruder_train_source);
        Py_XDECREF(definition_changes_source);
        Py_XDECREF(quality_changes_source);
        Py_XDECREF(quality_source);
        Py_XDECREF(user_source);
        Py_DECREF(upgrade_preferences);
        Py_DECREF(upgrade_stack);
        Py_DECREF(upgrade_instance_container);
        Py_DECREF(get_cfg_version);
        Py_DECREF(upgrade);
        return nullptr;
    }

    Py_DECREF(preferences_key);
    Py_DECREF(preferences_value);
    Py_DECREF(machine_stack_key);
    Py_DECREF(machine_stack_value);
    Py_DECREF(extruder_train_key);
    Py_DECREF(extruder_train_value);
    Py_DECREF(definition_changes_key);
    Py_DECREF(definition_changes_value);
    Py_DECREF(quality_changes_key);
    Py_DECREF(quality_changes_value);
    Py_DECREF(quality_key);
    Py_DECREF(quality_value);
    Py_DECREF(user_key);
    Py_DECREF(user_value);
    Py_DECREF(preferences_source);
    Py_DECREF(machine_stack_source);
    Py_DECREF(extruder_train_source);
    Py_DECREF(definition_changes_source);
    Py_DECREF(quality_changes_source);
    Py_DECREF(quality_source);
    Py_DECREF(user_source);
    Py_DECREF(upgrade_preferences);
    Py_DECREF(upgrade_stack);
    Py_DECREF(upgrade_instance_container);
    Py_DECREF(get_cfg_version);
    Py_DECREF(upgrade);

    PyObject* metadata = Py_BuildValue("{s:O,s:O}", "version_upgrade", version_upgrade, "sources", sources);
    Py_DECREF(version_upgrade);
    Py_DECREF(sources);
    return metadata;
}

PyObject* plugin_entry_register_version_upgrade_42_to_43(PyObject*, PyObject* args)
{
    PyObject* app = nullptr;
    if (!PyArg_ParseTuple(args, "O:plugin_entry_register_version_upgrade_42_to_43", &app))
    {
        return nullptr;
    }

    PyObject* upgrade = import_attr_with_fallback("VersionUpgrade42to43", "plugins.VersionUpgrade.VersionUpgrade42to43", "upgrade");
    if (upgrade == nullptr)
    {
        return nullptr;
    }

    PyObject* registered = PyDict_New();
    if (registered == nullptr || PyDict_SetItemString(registered, "version_upgrade", upgrade) != 0)
    {
        Py_DECREF(upgrade);
        Py_XDECREF(registered);
        return nullptr;
    }

    Py_DECREF(upgrade);
    return registered;
}

PyObject* plugin_entry_version_upgrade_43_to_44_metadata(PyObject*, PyObject*)
{
    PyObject* upgrade = import_attr_with_fallback("VersionUpgrade43to44", "plugins.VersionUpgrade.VersionUpgrade43to44", "upgrade");
    if (upgrade == nullptr)
    {
        return nullptr;
    }

    PyObject* upgrade_preferences = PyObject_GetAttrString(upgrade, "upgradePreferences");
    PyObject* upgrade_stack = upgrade_preferences != nullptr ? PyObject_GetAttrString(upgrade, "upgradeStack") : nullptr;
    PyObject* upgrade_instance_container = upgrade_stack != nullptr ? PyObject_GetAttrString(upgrade, "upgradeInstanceContainer") : nullptr;
    PyObject* get_cfg_version = upgrade_instance_container != nullptr ? PyObject_GetAttrString(upgrade, "getCfgVersion") : nullptr;
    if (upgrade_preferences == nullptr || upgrade_stack == nullptr || upgrade_instance_container == nullptr || get_cfg_version == nullptr)
    {
        Py_XDECREF(upgrade_preferences);
        Py_XDECREF(upgrade_stack);
        Py_XDECREF(upgrade_instance_container);
        Py_XDECREF(get_cfg_version);
        Py_DECREF(upgrade);
        return nullptr;
    }

    PyObject* version_upgrade = PyDict_New();
    PyObject* sources = PyDict_New();
    PyObject* preferences_key = Py_BuildValue("(si)", "preferences", 6000009);
    PyObject* preferences_value = Py_BuildValue("(siO)", "preferences", 6000010, upgrade_preferences);
    PyObject* machine_stack_key = Py_BuildValue("(si)", "machine_stack", 4000009);
    PyObject* machine_stack_value = Py_BuildValue("(siO)", "machine_stack", 4000010, upgrade_stack);
    PyObject* extruder_train_key = Py_BuildValue("(si)", "extruder_train", 4000009);
    PyObject* extruder_train_value = Py_BuildValue("(siO)", "extruder_train", 4000010, upgrade_stack);
    PyObject* definition_changes_key = Py_BuildValue("(si)", "definition_changes", 4000009);
    PyObject* definition_changes_value = Py_BuildValue("(siO)", "definition_changes", 4000010, upgrade_instance_container);
    PyObject* quality_changes_key = Py_BuildValue("(si)", "quality_changes", 4000009);
    PyObject* quality_changes_value = Py_BuildValue("(siO)", "quality_changes", 4000010, upgrade_instance_container);
    PyObject* quality_key = Py_BuildValue("(si)", "quality", 4000009);
    PyObject* quality_value = Py_BuildValue("(siO)", "quality", 4000010, upgrade_instance_container);
    PyObject* user_key = Py_BuildValue("(si)", "user", 4000009);
    PyObject* user_value = Py_BuildValue("(siO)", "user", 4000010, upgrade_instance_container);
    PyObject* preferences_source = plugin_entry_build_source_metadata(get_cfg_version, {"."});
    PyObject* machine_stack_source = plugin_entry_build_source_metadata(get_cfg_version, {"./machine_instances"});
    PyObject* extruder_train_source = plugin_entry_build_source_metadata(get_cfg_version, {"./extruders"});
    PyObject* definition_changes_source = plugin_entry_build_source_metadata(get_cfg_version, {"./definition_changes"});
    PyObject* quality_changes_source = plugin_entry_build_source_metadata(get_cfg_version, {"./quality_changes"});
    PyObject* quality_source = plugin_entry_build_source_metadata(get_cfg_version, {"./quality"});
    PyObject* user_source = plugin_entry_build_source_metadata(get_cfg_version, {"./user"});
    if (version_upgrade == nullptr || sources == nullptr ||
        preferences_key == nullptr || preferences_value == nullptr ||
        machine_stack_key == nullptr || machine_stack_value == nullptr ||
        extruder_train_key == nullptr || extruder_train_value == nullptr ||
        definition_changes_key == nullptr || definition_changes_value == nullptr ||
        quality_changes_key == nullptr || quality_changes_value == nullptr ||
        quality_key == nullptr || quality_value == nullptr ||
        user_key == nullptr || user_value == nullptr ||
        preferences_source == nullptr || machine_stack_source == nullptr || extruder_train_source == nullptr ||
        definition_changes_source == nullptr || quality_changes_source == nullptr || quality_source == nullptr ||
        user_source == nullptr ||
        PyDict_SetItem(version_upgrade, preferences_key, preferences_value) != 0 ||
        PyDict_SetItem(version_upgrade, machine_stack_key, machine_stack_value) != 0 ||
        PyDict_SetItem(version_upgrade, extruder_train_key, extruder_train_value) != 0 ||
        PyDict_SetItem(version_upgrade, definition_changes_key, definition_changes_value) != 0 ||
        PyDict_SetItem(version_upgrade, quality_changes_key, quality_changes_value) != 0 ||
        PyDict_SetItem(version_upgrade, quality_key, quality_value) != 0 ||
        PyDict_SetItem(version_upgrade, user_key, user_value) != 0 ||
        PyDict_SetItemString(sources, "preferences", preferences_source) != 0 ||
        PyDict_SetItemString(sources, "machine_stack", machine_stack_source) != 0 ||
        PyDict_SetItemString(sources, "extruder_train", extruder_train_source) != 0 ||
        PyDict_SetItemString(sources, "definition_changes", definition_changes_source) != 0 ||
        PyDict_SetItemString(sources, "quality_changes", quality_changes_source) != 0 ||
        PyDict_SetItemString(sources, "quality", quality_source) != 0 ||
        PyDict_SetItemString(sources, "user", user_source) != 0)
    {
        Py_XDECREF(version_upgrade);
        Py_XDECREF(sources);
        Py_XDECREF(preferences_key);
        Py_XDECREF(preferences_value);
        Py_XDECREF(machine_stack_key);
        Py_XDECREF(machine_stack_value);
        Py_XDECREF(extruder_train_key);
        Py_XDECREF(extruder_train_value);
        Py_XDECREF(definition_changes_key);
        Py_XDECREF(definition_changes_value);
        Py_XDECREF(quality_changes_key);
        Py_XDECREF(quality_changes_value);
        Py_XDECREF(quality_key);
        Py_XDECREF(quality_value);
        Py_XDECREF(user_key);
        Py_XDECREF(user_value);
        Py_XDECREF(preferences_source);
        Py_XDECREF(machine_stack_source);
        Py_XDECREF(extruder_train_source);
        Py_XDECREF(definition_changes_source);
        Py_XDECREF(quality_changes_source);
        Py_XDECREF(quality_source);
        Py_XDECREF(user_source);
        Py_DECREF(upgrade_preferences);
        Py_DECREF(upgrade_stack);
        Py_DECREF(upgrade_instance_container);
        Py_DECREF(get_cfg_version);
        Py_DECREF(upgrade);
        return nullptr;
    }

    Py_DECREF(preferences_key);
    Py_DECREF(preferences_value);
    Py_DECREF(machine_stack_key);
    Py_DECREF(machine_stack_value);
    Py_DECREF(extruder_train_key);
    Py_DECREF(extruder_train_value);
    Py_DECREF(definition_changes_key);
    Py_DECREF(definition_changes_value);
    Py_DECREF(quality_changes_key);
    Py_DECREF(quality_changes_value);
    Py_DECREF(quality_key);
    Py_DECREF(quality_value);
    Py_DECREF(user_key);
    Py_DECREF(user_value);
    Py_DECREF(preferences_source);
    Py_DECREF(machine_stack_source);
    Py_DECREF(extruder_train_source);
    Py_DECREF(definition_changes_source);
    Py_DECREF(quality_changes_source);
    Py_DECREF(quality_source);
    Py_DECREF(user_source);
    Py_DECREF(upgrade_preferences);
    Py_DECREF(upgrade_stack);
    Py_DECREF(upgrade_instance_container);
    Py_DECREF(get_cfg_version);
    Py_DECREF(upgrade);

    PyObject* metadata = Py_BuildValue("{s:O,s:O}", "version_upgrade", version_upgrade, "sources", sources);
    Py_DECREF(version_upgrade);
    Py_DECREF(sources);
    return metadata;
}

PyObject* plugin_entry_register_version_upgrade_43_to_44(PyObject*, PyObject* args)
{
    PyObject* app = nullptr;
    if (!PyArg_ParseTuple(args, "O:plugin_entry_register_version_upgrade_43_to_44", &app))
    {
        return nullptr;
    }

    PyObject* upgrade = import_attr_with_fallback("VersionUpgrade43to44", "plugins.VersionUpgrade.VersionUpgrade43to44", "upgrade");
    if (upgrade == nullptr)
    {
        return nullptr;
    }

    PyObject* registered = PyDict_New();
    if (registered == nullptr || PyDict_SetItemString(registered, "version_upgrade", upgrade) != 0)
    {
        Py_DECREF(upgrade);
        Py_XDECREF(registered);
        return nullptr;
    }

    Py_DECREF(upgrade);
    return registered;
}

PyObject* plugin_entry_version_upgrade_44_to_45_metadata(PyObject*, PyObject*)
{
    PyObject* upgrade = import_attr_with_fallback("VersionUpgrade44to45", "plugins.VersionUpgrade.VersionUpgrade44to45", "upgrade");
    if (upgrade == nullptr)
    {
        return nullptr;
    }

    PyObject* upgrade_preferences = PyObject_GetAttrString(upgrade, "upgradePreferences");
    PyObject* upgrade_stack = upgrade_preferences != nullptr ? PyObject_GetAttrString(upgrade, "upgradeStack") : nullptr;
    PyObject* upgrade_instance_container = upgrade_stack != nullptr ? PyObject_GetAttrString(upgrade, "upgradeInstanceContainer") : nullptr;
    PyObject* get_cfg_version = upgrade_instance_container != nullptr ? PyObject_GetAttrString(upgrade, "getCfgVersion") : nullptr;
    if (upgrade_preferences == nullptr || upgrade_stack == nullptr || upgrade_instance_container == nullptr || get_cfg_version == nullptr)
    {
        Py_XDECREF(upgrade_preferences);
        Py_XDECREF(upgrade_stack);
        Py_XDECREF(upgrade_instance_container);
        Py_XDECREF(get_cfg_version);
        Py_DECREF(upgrade);
        return nullptr;
    }

    PyObject* version_upgrade = PyDict_New();
    PyObject* sources = PyDict_New();
    PyObject* preferences_key = Py_BuildValue("(si)", "preferences", 6000010);
    PyObject* preferences_value = Py_BuildValue("(siO)", "preferences", 6000011, upgrade_preferences);
    PyObject* machine_stack_key = Py_BuildValue("(si)", "machine_stack", 4000010);
    PyObject* machine_stack_value = Py_BuildValue("(siO)", "machine_stack", 4000011, upgrade_stack);
    PyObject* extruder_train_key = Py_BuildValue("(si)", "extruder_train", 4000010);
    PyObject* extruder_train_value = Py_BuildValue("(siO)", "extruder_train", 4000011, upgrade_stack);
    PyObject* definition_changes_key = Py_BuildValue("(si)", "definition_changes", 4000010);
    PyObject* definition_changes_value = Py_BuildValue("(siO)", "definition_changes", 4000011, upgrade_instance_container);
    PyObject* quality_changes_key = Py_BuildValue("(si)", "quality_changes", 4000010);
    PyObject* quality_changes_value = Py_BuildValue("(siO)", "quality_changes", 4000011, upgrade_instance_container);
    PyObject* quality_key = Py_BuildValue("(si)", "quality", 4000010);
    PyObject* quality_value = Py_BuildValue("(siO)", "quality", 4000011, upgrade_instance_container);
    PyObject* user_key = Py_BuildValue("(si)", "user", 4000010);
    PyObject* user_value = Py_BuildValue("(siO)", "user", 4000011, upgrade_instance_container);
    PyObject* preferences_source = plugin_entry_build_source_metadata(get_cfg_version, {"."});
    PyObject* machine_stack_source = plugin_entry_build_source_metadata(get_cfg_version, {"./machine_instances"});
    PyObject* extruder_train_source = plugin_entry_build_source_metadata(get_cfg_version, {"./extruders"});
    PyObject* definition_changes_source = plugin_entry_build_source_metadata(get_cfg_version, {"./definition_changes"});
    PyObject* quality_changes_source = plugin_entry_build_source_metadata(get_cfg_version, {"./quality_changes"});
    PyObject* quality_source = plugin_entry_build_source_metadata(get_cfg_version, {"./quality"});
    PyObject* user_source = plugin_entry_build_source_metadata(get_cfg_version, {"./user"});
    if (version_upgrade == nullptr || sources == nullptr ||
        preferences_key == nullptr || preferences_value == nullptr ||
        machine_stack_key == nullptr || machine_stack_value == nullptr ||
        extruder_train_key == nullptr || extruder_train_value == nullptr ||
        definition_changes_key == nullptr || definition_changes_value == nullptr ||
        quality_changes_key == nullptr || quality_changes_value == nullptr ||
        quality_key == nullptr || quality_value == nullptr ||
        user_key == nullptr || user_value == nullptr ||
        preferences_source == nullptr || machine_stack_source == nullptr || extruder_train_source == nullptr ||
        definition_changes_source == nullptr || quality_changes_source == nullptr || quality_source == nullptr ||
        user_source == nullptr ||
        PyDict_SetItem(version_upgrade, preferences_key, preferences_value) != 0 ||
        PyDict_SetItem(version_upgrade, machine_stack_key, machine_stack_value) != 0 ||
        PyDict_SetItem(version_upgrade, extruder_train_key, extruder_train_value) != 0 ||
        PyDict_SetItem(version_upgrade, definition_changes_key, definition_changes_value) != 0 ||
        PyDict_SetItem(version_upgrade, quality_changes_key, quality_changes_value) != 0 ||
        PyDict_SetItem(version_upgrade, quality_key, quality_value) != 0 ||
        PyDict_SetItem(version_upgrade, user_key, user_value) != 0 ||
        PyDict_SetItemString(sources, "preferences", preferences_source) != 0 ||
        PyDict_SetItemString(sources, "machine_stack", machine_stack_source) != 0 ||
        PyDict_SetItemString(sources, "extruder_train", extruder_train_source) != 0 ||
        PyDict_SetItemString(sources, "definition_changes", definition_changes_source) != 0 ||
        PyDict_SetItemString(sources, "quality_changes", quality_changes_source) != 0 ||
        PyDict_SetItemString(sources, "quality", quality_source) != 0 ||
        PyDict_SetItemString(sources, "user", user_source) != 0)
    {
        Py_XDECREF(version_upgrade);
        Py_XDECREF(sources);
        Py_XDECREF(preferences_key);
        Py_XDECREF(preferences_value);
        Py_XDECREF(machine_stack_key);
        Py_XDECREF(machine_stack_value);
        Py_XDECREF(extruder_train_key);
        Py_XDECREF(extruder_train_value);
        Py_XDECREF(definition_changes_key);
        Py_XDECREF(definition_changes_value);
        Py_XDECREF(quality_changes_key);
        Py_XDECREF(quality_changes_value);
        Py_XDECREF(quality_key);
        Py_XDECREF(quality_value);
        Py_XDECREF(user_key);
        Py_XDECREF(user_value);
        Py_XDECREF(preferences_source);
        Py_XDECREF(machine_stack_source);
        Py_XDECREF(extruder_train_source);
        Py_XDECREF(definition_changes_source);
        Py_XDECREF(quality_changes_source);
        Py_XDECREF(quality_source);
        Py_XDECREF(user_source);
        Py_DECREF(upgrade_preferences);
        Py_DECREF(upgrade_stack);
        Py_DECREF(upgrade_instance_container);
        Py_DECREF(get_cfg_version);
        Py_DECREF(upgrade);
        return nullptr;
    }

    Py_DECREF(preferences_key);
    Py_DECREF(preferences_value);
    Py_DECREF(machine_stack_key);
    Py_DECREF(machine_stack_value);
    Py_DECREF(extruder_train_key);
    Py_DECREF(extruder_train_value);
    Py_DECREF(definition_changes_key);
    Py_DECREF(definition_changes_value);
    Py_DECREF(quality_changes_key);
    Py_DECREF(quality_changes_value);
    Py_DECREF(quality_key);
    Py_DECREF(quality_value);
    Py_DECREF(user_key);
    Py_DECREF(user_value);
    Py_DECREF(preferences_source);
    Py_DECREF(machine_stack_source);
    Py_DECREF(extruder_train_source);
    Py_DECREF(definition_changes_source);
    Py_DECREF(quality_changes_source);
    Py_DECREF(quality_source);
    Py_DECREF(user_source);
    Py_DECREF(upgrade_preferences);
    Py_DECREF(upgrade_stack);
    Py_DECREF(upgrade_instance_container);
    Py_DECREF(get_cfg_version);
    Py_DECREF(upgrade);

    PyObject* metadata = Py_BuildValue("{s:O,s:O}", "version_upgrade", version_upgrade, "sources", sources);
    Py_DECREF(version_upgrade);
    Py_DECREF(sources);
    return metadata;
}

PyObject* plugin_entry_register_version_upgrade_44_to_45(PyObject*, PyObject* args)
{
    PyObject* app = nullptr;
    if (!PyArg_ParseTuple(args, "O:plugin_entry_register_version_upgrade_44_to_45", &app))
    {
        return nullptr;
    }

    PyObject* upgrade = import_attr_with_fallback("VersionUpgrade44to45", "plugins.VersionUpgrade.VersionUpgrade44to45", "upgrade");
    if (upgrade == nullptr)
    {
        return nullptr;
    }

    PyObject* registered = PyDict_New();
    if (registered == nullptr || PyDict_SetItemString(registered, "version_upgrade", upgrade) != 0)
    {
        Py_DECREF(upgrade);
        Py_XDECREF(registered);
        return nullptr;
    }

    Py_DECREF(upgrade);
    return registered;
}

PyObject* plugin_entry_version_upgrade_45_to_46_metadata(PyObject*, PyObject*)
{
    PyObject* upgrade = import_attr_with_fallback("VersionUpgrade45to46", "plugins.VersionUpgrade.VersionUpgrade45to46", "upgrade");
    if (upgrade == nullptr)
    {
        return nullptr;
    }

    PyObject* upgrade_preferences = PyObject_GetAttrString(upgrade, "upgradePreferences");
    PyObject* upgrade_stack = upgrade_preferences != nullptr ? PyObject_GetAttrString(upgrade, "upgradeStack") : nullptr;
    PyObject* upgrade_instance_container = upgrade_stack != nullptr ? PyObject_GetAttrString(upgrade, "upgradeInstanceContainer") : nullptr;
    PyObject* get_cfg_version = upgrade_instance_container != nullptr ? PyObject_GetAttrString(upgrade, "getCfgVersion") : nullptr;
    if (upgrade_preferences == nullptr || upgrade_stack == nullptr || upgrade_instance_container == nullptr || get_cfg_version == nullptr)
    {
        Py_XDECREF(upgrade_preferences);
        Py_XDECREF(upgrade_stack);
        Py_XDECREF(upgrade_instance_container);
        Py_XDECREF(get_cfg_version);
        Py_DECREF(upgrade);
        return nullptr;
    }

    PyObject* version_upgrade = PyDict_New();
    PyObject* sources = PyDict_New();
    PyObject* preferences_6000011_key = Py_BuildValue("(si)", "preferences", 6000011);
    PyObject* preferences_6000011_value = Py_BuildValue("(siO)", "preferences", 6000013, upgrade_preferences);
    PyObject* machine_stack_4000011_key = Py_BuildValue("(si)", "machine_stack", 4000011);
    PyObject* machine_stack_4000011_value = Py_BuildValue("(siO)", "machine_stack", 4000013, upgrade_stack);
    PyObject* extruder_train_4000011_key = Py_BuildValue("(si)", "extruder_train", 4000011);
    PyObject* extruder_train_4000011_value = Py_BuildValue("(siO)", "extruder_train", 4000013, upgrade_stack);
    PyObject* definition_changes_4000011_key = Py_BuildValue("(si)", "definition_changes", 4000011);
    PyObject* definition_changes_4000011_value = Py_BuildValue("(siO)", "definition_changes", 4000013, upgrade_instance_container);
    PyObject* quality_changes_4000011_key = Py_BuildValue("(si)", "quality_changes", 4000011);
    PyObject* quality_changes_4000011_value = Py_BuildValue("(siO)", "quality_changes", 4000013, upgrade_instance_container);
    PyObject* quality_4000011_key = Py_BuildValue("(si)", "quality", 4000011);
    PyObject* quality_4000011_value = Py_BuildValue("(siO)", "quality", 4000013, upgrade_instance_container);
    PyObject* user_4000011_key = Py_BuildValue("(si)", "user", 4000011);
    PyObject* user_4000011_value = Py_BuildValue("(siO)", "user", 4000013, upgrade_instance_container);
    PyObject* preferences_6000012_key = Py_BuildValue("(si)", "preferences", 6000012);
    PyObject* preferences_6000012_value = Py_BuildValue("(siO)", "preferences", 6000013, upgrade_preferences);
    PyObject* machine_stack_4000012_key = Py_BuildValue("(si)", "machine_stack", 4000012);
    PyObject* machine_stack_4000012_value = Py_BuildValue("(siO)", "machine_stack", 4000013, upgrade_stack);
    PyObject* extruder_train_4000012_key = Py_BuildValue("(si)", "extruder_train", 4000012);
    PyObject* extruder_train_4000012_value = Py_BuildValue("(siO)", "extruder_train", 4000013, upgrade_stack);
    PyObject* definition_changes_4000012_key = Py_BuildValue("(si)", "definition_changes", 4000012);
    PyObject* definition_changes_4000012_value = Py_BuildValue("(siO)", "definition_changes", 4000013, upgrade_instance_container);
    PyObject* quality_changes_4000012_key = Py_BuildValue("(si)", "quality_changes", 4000012);
    PyObject* quality_changes_4000012_value = Py_BuildValue("(siO)", "quality_changes", 4000013, upgrade_instance_container);
    PyObject* quality_4000012_key = Py_BuildValue("(si)", "quality", 4000012);
    PyObject* quality_4000012_value = Py_BuildValue("(siO)", "quality", 4000013, upgrade_instance_container);
    PyObject* user_4000012_key = Py_BuildValue("(si)", "user", 4000012);
    PyObject* user_4000012_value = Py_BuildValue("(siO)", "user", 4000013, upgrade_instance_container);
    PyObject* preferences_source = plugin_entry_build_source_metadata(get_cfg_version, {"."});
    PyObject* machine_stack_source = plugin_entry_build_source_metadata(get_cfg_version, {"./machine_instances"});
    PyObject* extruder_train_source = plugin_entry_build_source_metadata(get_cfg_version, {"./extruders"});
    PyObject* definition_changes_source = plugin_entry_build_source_metadata(get_cfg_version, {"./definition_changes"});
    PyObject* quality_changes_source = plugin_entry_build_source_metadata(get_cfg_version, {"./quality_changes"});
    PyObject* quality_source = plugin_entry_build_source_metadata(get_cfg_version, {"./quality"});
    PyObject* user_source = plugin_entry_build_source_metadata(get_cfg_version, {"./user"});
    if (version_upgrade == nullptr || sources == nullptr ||
        preferences_6000011_key == nullptr || preferences_6000011_value == nullptr ||
        machine_stack_4000011_key == nullptr || machine_stack_4000011_value == nullptr ||
        extruder_train_4000011_key == nullptr || extruder_train_4000011_value == nullptr ||
        definition_changes_4000011_key == nullptr || definition_changes_4000011_value == nullptr ||
        quality_changes_4000011_key == nullptr || quality_changes_4000011_value == nullptr ||
        quality_4000011_key == nullptr || quality_4000011_value == nullptr ||
        user_4000011_key == nullptr || user_4000011_value == nullptr ||
        preferences_6000012_key == nullptr || preferences_6000012_value == nullptr ||
        machine_stack_4000012_key == nullptr || machine_stack_4000012_value == nullptr ||
        extruder_train_4000012_key == nullptr || extruder_train_4000012_value == nullptr ||
        definition_changes_4000012_key == nullptr || definition_changes_4000012_value == nullptr ||
        quality_changes_4000012_key == nullptr || quality_changes_4000012_value == nullptr ||
        quality_4000012_key == nullptr || quality_4000012_value == nullptr ||
        user_4000012_key == nullptr || user_4000012_value == nullptr ||
        preferences_source == nullptr || machine_stack_source == nullptr || extruder_train_source == nullptr ||
        definition_changes_source == nullptr || quality_changes_source == nullptr || quality_source == nullptr ||
        user_source == nullptr ||
        PyDict_SetItem(version_upgrade, preferences_6000011_key, preferences_6000011_value) != 0 ||
        PyDict_SetItem(version_upgrade, machine_stack_4000011_key, machine_stack_4000011_value) != 0 ||
        PyDict_SetItem(version_upgrade, extruder_train_4000011_key, extruder_train_4000011_value) != 0 ||
        PyDict_SetItem(version_upgrade, definition_changes_4000011_key, definition_changes_4000011_value) != 0 ||
        PyDict_SetItem(version_upgrade, quality_changes_4000011_key, quality_changes_4000011_value) != 0 ||
        PyDict_SetItem(version_upgrade, quality_4000011_key, quality_4000011_value) != 0 ||
        PyDict_SetItem(version_upgrade, user_4000011_key, user_4000011_value) != 0 ||
        PyDict_SetItem(version_upgrade, preferences_6000012_key, preferences_6000012_value) != 0 ||
        PyDict_SetItem(version_upgrade, machine_stack_4000012_key, machine_stack_4000012_value) != 0 ||
        PyDict_SetItem(version_upgrade, extruder_train_4000012_key, extruder_train_4000012_value) != 0 ||
        PyDict_SetItem(version_upgrade, definition_changes_4000012_key, definition_changes_4000012_value) != 0 ||
        PyDict_SetItem(version_upgrade, quality_changes_4000012_key, quality_changes_4000012_value) != 0 ||
        PyDict_SetItem(version_upgrade, quality_4000012_key, quality_4000012_value) != 0 ||
        PyDict_SetItem(version_upgrade, user_4000012_key, user_4000012_value) != 0 ||
        PyDict_SetItemString(sources, "preferences", preferences_source) != 0 ||
        PyDict_SetItemString(sources, "machine_stack", machine_stack_source) != 0 ||
        PyDict_SetItemString(sources, "extruder_train", extruder_train_source) != 0 ||
        PyDict_SetItemString(sources, "definition_changes", definition_changes_source) != 0 ||
        PyDict_SetItemString(sources, "quality_changes", quality_changes_source) != 0 ||
        PyDict_SetItemString(sources, "quality", quality_source) != 0 ||
        PyDict_SetItemString(sources, "user", user_source) != 0)
    {
        Py_XDECREF(version_upgrade);
        Py_XDECREF(sources);
        Py_XDECREF(preferences_6000011_key);
        Py_XDECREF(preferences_6000011_value);
        Py_XDECREF(machine_stack_4000011_key);
        Py_XDECREF(machine_stack_4000011_value);
        Py_XDECREF(extruder_train_4000011_key);
        Py_XDECREF(extruder_train_4000011_value);
        Py_XDECREF(definition_changes_4000011_key);
        Py_XDECREF(definition_changes_4000011_value);
        Py_XDECREF(quality_changes_4000011_key);
        Py_XDECREF(quality_changes_4000011_value);
        Py_XDECREF(quality_4000011_key);
        Py_XDECREF(quality_4000011_value);
        Py_XDECREF(user_4000011_key);
        Py_XDECREF(user_4000011_value);
        Py_XDECREF(preferences_6000012_key);
        Py_XDECREF(preferences_6000012_value);
        Py_XDECREF(machine_stack_4000012_key);
        Py_XDECREF(machine_stack_4000012_value);
        Py_XDECREF(extruder_train_4000012_key);
        Py_XDECREF(extruder_train_4000012_value);
        Py_XDECREF(definition_changes_4000012_key);
        Py_XDECREF(definition_changes_4000012_value);
        Py_XDECREF(quality_changes_4000012_key);
        Py_XDECREF(quality_changes_4000012_value);
        Py_XDECREF(quality_4000012_key);
        Py_XDECREF(quality_4000012_value);
        Py_XDECREF(user_4000012_key);
        Py_XDECREF(user_4000012_value);
        Py_XDECREF(preferences_source);
        Py_XDECREF(machine_stack_source);
        Py_XDECREF(extruder_train_source);
        Py_XDECREF(definition_changes_source);
        Py_XDECREF(quality_changes_source);
        Py_XDECREF(quality_source);
        Py_XDECREF(user_source);
        Py_DECREF(upgrade_preferences);
        Py_DECREF(upgrade_stack);
        Py_DECREF(upgrade_instance_container);
        Py_DECREF(get_cfg_version);
        Py_DECREF(upgrade);
        return nullptr;
    }

    Py_DECREF(preferences_6000011_key);
    Py_DECREF(preferences_6000011_value);
    Py_DECREF(machine_stack_4000011_key);
    Py_DECREF(machine_stack_4000011_value);
    Py_DECREF(extruder_train_4000011_key);
    Py_DECREF(extruder_train_4000011_value);
    Py_DECREF(definition_changes_4000011_key);
    Py_DECREF(definition_changes_4000011_value);
    Py_DECREF(quality_changes_4000011_key);
    Py_DECREF(quality_changes_4000011_value);
    Py_DECREF(quality_4000011_key);
    Py_DECREF(quality_4000011_value);
    Py_DECREF(user_4000011_key);
    Py_DECREF(user_4000011_value);
    Py_DECREF(preferences_6000012_key);
    Py_DECREF(preferences_6000012_value);
    Py_DECREF(machine_stack_4000012_key);
    Py_DECREF(machine_stack_4000012_value);
    Py_DECREF(extruder_train_4000012_key);
    Py_DECREF(extruder_train_4000012_value);
    Py_DECREF(definition_changes_4000012_key);
    Py_DECREF(definition_changes_4000012_value);
    Py_DECREF(quality_changes_4000012_key);
    Py_DECREF(quality_changes_4000012_value);
    Py_DECREF(quality_4000012_key);
    Py_DECREF(quality_4000012_value);
    Py_DECREF(user_4000012_key);
    Py_DECREF(user_4000012_value);
    Py_DECREF(preferences_source);
    Py_DECREF(machine_stack_source);
    Py_DECREF(extruder_train_source);
    Py_DECREF(definition_changes_source);
    Py_DECREF(quality_changes_source);
    Py_DECREF(quality_source);
    Py_DECREF(user_source);
    Py_DECREF(upgrade_preferences);
    Py_DECREF(upgrade_stack);
    Py_DECREF(upgrade_instance_container);
    Py_DECREF(get_cfg_version);
    Py_DECREF(upgrade);

    PyObject* metadata = Py_BuildValue("{s:O,s:O}", "version_upgrade", version_upgrade, "sources", sources);
    Py_DECREF(version_upgrade);
    Py_DECREF(sources);
    return metadata;
}

PyObject* plugin_entry_register_version_upgrade_45_to_46(PyObject*, PyObject* args)
{
    PyObject* app = nullptr;
    if (!PyArg_ParseTuple(args, "O:plugin_entry_register_version_upgrade_45_to_46", &app))
    {
        return nullptr;
    }

    PyObject* upgrade = import_attr_with_fallback("VersionUpgrade45to46", "plugins.VersionUpgrade.VersionUpgrade45to46", "upgrade");
    if (upgrade == nullptr)
    {
        return nullptr;
    }

    PyObject* registered = PyDict_New();
    if (registered == nullptr || PyDict_SetItemString(registered, "version_upgrade", upgrade) != 0)
    {
        Py_DECREF(upgrade);
        Py_XDECREF(registered);
        return nullptr;
    }

    Py_DECREF(upgrade);
    return registered;
}

PyObject* plugin_entry_version_upgrade_460_to_462_metadata(PyObject*, PyObject*)
{
    PyObject* upgrade = import_attr_with_fallback("VersionUpgrade460to462", "plugins.VersionUpgrade.VersionUpgrade460to462", "upgrade");
    if (upgrade == nullptr)
    {
        return nullptr;
    }

    PyObject* upgrade_preferences = PyObject_GetAttrString(upgrade, "upgradePreferences");
    PyObject* upgrade_stack = upgrade_preferences != nullptr ? PyObject_GetAttrString(upgrade, "upgradeStack") : nullptr;
    PyObject* upgrade_extruder_instance_container = upgrade_stack != nullptr ? PyObject_GetAttrString(upgrade, "upgradeExtruderInstanceContainer") : nullptr;
    PyObject* get_cfg_version = upgrade_extruder_instance_container != nullptr ? PyObject_GetAttrString(upgrade, "getCfgVersion") : nullptr;
    if (upgrade_preferences == nullptr || upgrade_stack == nullptr || upgrade_extruder_instance_container == nullptr || get_cfg_version == nullptr)
    {
        Py_XDECREF(upgrade_preferences);
        Py_XDECREF(upgrade_stack);
        Py_XDECREF(upgrade_extruder_instance_container);
        Py_XDECREF(get_cfg_version);
        Py_DECREF(upgrade);
        return nullptr;
    }

    PyObject* version_upgrade = PyDict_New();
    PyObject* sources = PyDict_New();
    PyObject* preferences_key = Py_BuildValue("(si)", "preferences", 6000013);
    PyObject* preferences_value = Py_BuildValue("(siO)", "preferences", 6000014, upgrade_preferences);
    PyObject* machine_stack_key = Py_BuildValue("(si)", "machine_stack", 4000013);
    PyObject* machine_stack_value = Py_BuildValue("(siO)", "machine_stack", 4000014, upgrade_stack);
    PyObject* extruder_train_key = Py_BuildValue("(si)", "extruder_train", 4000013);
    PyObject* extruder_train_value = Py_BuildValue("(siO)", "extruder_train", 4000014, upgrade_stack);
    PyObject* definition_changes_key = Py_BuildValue("(si)", "definition_changes", 4000013);
    PyObject* definition_changes_value = Py_BuildValue("(siO)", "definition_changes", 4000014, upgrade_extruder_instance_container);
    PyObject* quality_changes_key = Py_BuildValue("(si)", "quality_changes", 4000013);
    PyObject* quality_changes_value = Py_BuildValue("(siO)", "quality_changes", 4000014, upgrade_extruder_instance_container);
    PyObject* quality_key = Py_BuildValue("(si)", "quality", 4000013);
    PyObject* quality_value = Py_BuildValue("(siO)", "quality", 4000014, upgrade_extruder_instance_container);
    PyObject* user_key = Py_BuildValue("(si)", "user", 4000013);
    PyObject* user_value = Py_BuildValue("(siO)", "user", 4000014, upgrade_extruder_instance_container);
    PyObject* preferences_source = plugin_entry_build_source_metadata(get_cfg_version, {"."});
    PyObject* machine_stack_source = plugin_entry_build_source_metadata(get_cfg_version, {"./machine_instances"});
    PyObject* extruder_train_source = plugin_entry_build_source_metadata(get_cfg_version, {"./extruders"});
    PyObject* definition_changes_source = plugin_entry_build_source_metadata(get_cfg_version, {"./definition_changes"});
    PyObject* quality_changes_source = plugin_entry_build_source_metadata(get_cfg_version, {"./quality_changes"});
    PyObject* quality_source = plugin_entry_build_source_metadata(get_cfg_version, {"./quality"});
    PyObject* user_source = plugin_entry_build_source_metadata(get_cfg_version, {"./user"});
    if (version_upgrade == nullptr || sources == nullptr ||
        preferences_key == nullptr || preferences_value == nullptr ||
        machine_stack_key == nullptr || machine_stack_value == nullptr ||
        extruder_train_key == nullptr || extruder_train_value == nullptr ||
        definition_changes_key == nullptr || definition_changes_value == nullptr ||
        quality_changes_key == nullptr || quality_changes_value == nullptr ||
        quality_key == nullptr || quality_value == nullptr ||
        user_key == nullptr || user_value == nullptr ||
        preferences_source == nullptr || machine_stack_source == nullptr || extruder_train_source == nullptr ||
        definition_changes_source == nullptr || quality_changes_source == nullptr || quality_source == nullptr ||
        user_source == nullptr ||
        PyDict_SetItem(version_upgrade, preferences_key, preferences_value) != 0 ||
        PyDict_SetItem(version_upgrade, machine_stack_key, machine_stack_value) != 0 ||
        PyDict_SetItem(version_upgrade, extruder_train_key, extruder_train_value) != 0 ||
        PyDict_SetItem(version_upgrade, definition_changes_key, definition_changes_value) != 0 ||
        PyDict_SetItem(version_upgrade, quality_changes_key, quality_changes_value) != 0 ||
        PyDict_SetItem(version_upgrade, quality_key, quality_value) != 0 ||
        PyDict_SetItem(version_upgrade, user_key, user_value) != 0 ||
        PyDict_SetItemString(sources, "preferences", preferences_source) != 0 ||
        PyDict_SetItemString(sources, "machine_stack", machine_stack_source) != 0 ||
        PyDict_SetItemString(sources, "extruder_train", extruder_train_source) != 0 ||
        PyDict_SetItemString(sources, "definition_changes", definition_changes_source) != 0 ||
        PyDict_SetItemString(sources, "quality_changes", quality_changes_source) != 0 ||
        PyDict_SetItemString(sources, "quality", quality_source) != 0 ||
        PyDict_SetItemString(sources, "user", user_source) != 0)
    {
        Py_XDECREF(version_upgrade);
        Py_XDECREF(sources);
        Py_XDECREF(preferences_key);
        Py_XDECREF(preferences_value);
        Py_XDECREF(machine_stack_key);
        Py_XDECREF(machine_stack_value);
        Py_XDECREF(extruder_train_key);
        Py_XDECREF(extruder_train_value);
        Py_XDECREF(definition_changes_key);
        Py_XDECREF(definition_changes_value);
        Py_XDECREF(quality_changes_key);
        Py_XDECREF(quality_changes_value);
        Py_XDECREF(quality_key);
        Py_XDECREF(quality_value);
        Py_XDECREF(user_key);
        Py_XDECREF(user_value);
        Py_XDECREF(preferences_source);
        Py_XDECREF(machine_stack_source);
        Py_XDECREF(extruder_train_source);
        Py_XDECREF(definition_changes_source);
        Py_XDECREF(quality_changes_source);
        Py_XDECREF(quality_source);
        Py_XDECREF(user_source);
        Py_DECREF(upgrade_preferences);
        Py_DECREF(upgrade_stack);
        Py_DECREF(upgrade_extruder_instance_container);
        Py_DECREF(get_cfg_version);
        Py_DECREF(upgrade);
        return nullptr;
    }

    Py_DECREF(preferences_key);
    Py_DECREF(preferences_value);
    Py_DECREF(machine_stack_key);
    Py_DECREF(machine_stack_value);
    Py_DECREF(extruder_train_key);
    Py_DECREF(extruder_train_value);
    Py_DECREF(definition_changes_key);
    Py_DECREF(definition_changes_value);
    Py_DECREF(quality_changes_key);
    Py_DECREF(quality_changes_value);
    Py_DECREF(quality_key);
    Py_DECREF(quality_value);
    Py_DECREF(user_key);
    Py_DECREF(user_value);
    Py_DECREF(preferences_source);
    Py_DECREF(machine_stack_source);
    Py_DECREF(extruder_train_source);
    Py_DECREF(definition_changes_source);
    Py_DECREF(quality_changes_source);
    Py_DECREF(quality_source);
    Py_DECREF(user_source);
    Py_DECREF(upgrade_preferences);
    Py_DECREF(upgrade_stack);
    Py_DECREF(upgrade_extruder_instance_container);
    Py_DECREF(get_cfg_version);
    Py_DECREF(upgrade);

    PyObject* metadata = Py_BuildValue("{s:O,s:O}", "version_upgrade", version_upgrade, "sources", sources);
    Py_DECREF(version_upgrade);
    Py_DECREF(sources);
    return metadata;
}

PyObject* plugin_entry_register_version_upgrade_460_to_462(PyObject*, PyObject* args)
{
    PyObject* app = nullptr;
    if (!PyArg_ParseTuple(args, "O:plugin_entry_register_version_upgrade_460_to_462", &app))
    {
        return nullptr;
    }

    PyObject* upgrade = import_attr_with_fallback("VersionUpgrade460to462", "plugins.VersionUpgrade.VersionUpgrade460to462", "upgrade");
    if (upgrade == nullptr)
    {
        return nullptr;
    }

    PyObject* registered = PyDict_New();
    if (registered == nullptr || PyDict_SetItemString(registered, "version_upgrade", upgrade) != 0)
    {
        Py_DECREF(upgrade);
        Py_XDECREF(registered);
        return nullptr;
    }

    Py_DECREF(upgrade);
    return registered;
}

PyObject* plugin_entry_version_upgrade_462_to_47_metadata(PyObject*, PyObject*)
{
    PyObject* upgrade = import_attr_with_fallback("VersionUpgrade462to47", "plugins.VersionUpgrade.VersionUpgrade462to47", "upgrade");
    if (upgrade == nullptr)
    {
        return nullptr;
    }

    PyObject* upgrade_preferences = PyObject_GetAttrString(upgrade, "upgradePreferences");
    PyObject* upgrade_stack = upgrade_preferences != nullptr ? PyObject_GetAttrString(upgrade, "upgradeStack") : nullptr;
    PyObject* upgrade_instance_container = upgrade_stack != nullptr ? PyObject_GetAttrString(upgrade, "upgradeInstanceContainer") : nullptr;
    PyObject* get_cfg_version = upgrade_instance_container != nullptr ? PyObject_GetAttrString(upgrade, "getCfgVersion") : nullptr;
    if (upgrade_preferences == nullptr || upgrade_stack == nullptr || upgrade_instance_container == nullptr || get_cfg_version == nullptr)
    {
        Py_XDECREF(upgrade_preferences);
        Py_XDECREF(upgrade_stack);
        Py_XDECREF(upgrade_instance_container);
        Py_XDECREF(get_cfg_version);
        Py_DECREF(upgrade);
        return nullptr;
    }

    PyObject* version_upgrade = PyDict_New();
    PyObject* sources = PyDict_New();
    PyObject* preferences_key = Py_BuildValue("(si)", "preferences", 6000014);
    PyObject* preferences_value = Py_BuildValue("(siO)", "preferences", 6000015, upgrade_preferences);
    PyObject* machine_stack_key = Py_BuildValue("(si)", "machine_stack", 4000014);
    PyObject* machine_stack_value = Py_BuildValue("(siO)", "machine_stack", 4000015, upgrade_stack);
    PyObject* extruder_train_key = Py_BuildValue("(si)", "extruder_train", 4000014);
    PyObject* extruder_train_value = Py_BuildValue("(siO)", "extruder_train", 4000015, upgrade_stack);
    PyObject* definition_changes_key = Py_BuildValue("(si)", "definition_changes", 4000014);
    PyObject* definition_changes_value = Py_BuildValue("(siO)", "definition_changes", 4000015, upgrade_instance_container);
    PyObject* quality_changes_key = Py_BuildValue("(si)", "quality_changes", 4000014);
    PyObject* quality_changes_value = Py_BuildValue("(siO)", "quality_changes", 4000015, upgrade_instance_container);
    PyObject* quality_key = Py_BuildValue("(si)", "quality", 4000014);
    PyObject* quality_value = Py_BuildValue("(siO)", "quality", 4000015, upgrade_instance_container);
    PyObject* user_key = Py_BuildValue("(si)", "user", 4000014);
    PyObject* user_value = Py_BuildValue("(siO)", "user", 4000015, upgrade_instance_container);
    PyObject* preferences_source = plugin_entry_build_source_metadata(get_cfg_version, {"."});
    PyObject* machine_stack_source = plugin_entry_build_source_metadata(get_cfg_version, {"./machine_instances"});
    PyObject* extruder_train_source = plugin_entry_build_source_metadata(get_cfg_version, {"./extruders"});
    PyObject* definition_changes_source = plugin_entry_build_source_metadata(get_cfg_version, {"./definition_changes"});
    PyObject* quality_changes_source = plugin_entry_build_source_metadata(get_cfg_version, {"./quality_changes"});
    PyObject* quality_source = plugin_entry_build_source_metadata(get_cfg_version, {"./quality"});
    PyObject* user_source = plugin_entry_build_source_metadata(get_cfg_version, {"./user"});
    if (version_upgrade == nullptr || sources == nullptr ||
        preferences_key == nullptr || preferences_value == nullptr ||
        machine_stack_key == nullptr || machine_stack_value == nullptr ||
        extruder_train_key == nullptr || extruder_train_value == nullptr ||
        definition_changes_key == nullptr || definition_changes_value == nullptr ||
        quality_changes_key == nullptr || quality_changes_value == nullptr ||
        quality_key == nullptr || quality_value == nullptr ||
        user_key == nullptr || user_value == nullptr ||
        preferences_source == nullptr || machine_stack_source == nullptr || extruder_train_source == nullptr ||
        definition_changes_source == nullptr || quality_changes_source == nullptr || quality_source == nullptr ||
        user_source == nullptr ||
        PyDict_SetItem(version_upgrade, preferences_key, preferences_value) != 0 ||
        PyDict_SetItem(version_upgrade, machine_stack_key, machine_stack_value) != 0 ||
        PyDict_SetItem(version_upgrade, extruder_train_key, extruder_train_value) != 0 ||
        PyDict_SetItem(version_upgrade, definition_changes_key, definition_changes_value) != 0 ||
        PyDict_SetItem(version_upgrade, quality_changes_key, quality_changes_value) != 0 ||
        PyDict_SetItem(version_upgrade, quality_key, quality_value) != 0 ||
        PyDict_SetItem(version_upgrade, user_key, user_value) != 0 ||
        PyDict_SetItemString(sources, "preferences", preferences_source) != 0 ||
        PyDict_SetItemString(sources, "machine_stack", machine_stack_source) != 0 ||
        PyDict_SetItemString(sources, "extruder_train", extruder_train_source) != 0 ||
        PyDict_SetItemString(sources, "definition_changes", definition_changes_source) != 0 ||
        PyDict_SetItemString(sources, "quality_changes", quality_changes_source) != 0 ||
        PyDict_SetItemString(sources, "quality", quality_source) != 0 ||
        PyDict_SetItemString(sources, "user", user_source) != 0)
    {
        Py_XDECREF(version_upgrade);
        Py_XDECREF(sources);
        Py_XDECREF(preferences_key);
        Py_XDECREF(preferences_value);
        Py_XDECREF(machine_stack_key);
        Py_XDECREF(machine_stack_value);
        Py_XDECREF(extruder_train_key);
        Py_XDECREF(extruder_train_value);
        Py_XDECREF(definition_changes_key);
        Py_XDECREF(definition_changes_value);
        Py_XDECREF(quality_changes_key);
        Py_XDECREF(quality_changes_value);
        Py_XDECREF(quality_key);
        Py_XDECREF(quality_value);
        Py_XDECREF(user_key);
        Py_XDECREF(user_value);
        Py_XDECREF(preferences_source);
        Py_XDECREF(machine_stack_source);
        Py_XDECREF(extruder_train_source);
        Py_XDECREF(definition_changes_source);
        Py_XDECREF(quality_changes_source);
        Py_XDECREF(quality_source);
        Py_XDECREF(user_source);
        Py_DECREF(upgrade_preferences);
        Py_DECREF(upgrade_stack);
        Py_DECREF(upgrade_instance_container);
        Py_DECREF(get_cfg_version);
        Py_DECREF(upgrade);
        return nullptr;
    }

    Py_DECREF(preferences_key);
    Py_DECREF(preferences_value);
    Py_DECREF(machine_stack_key);
    Py_DECREF(machine_stack_value);
    Py_DECREF(extruder_train_key);
    Py_DECREF(extruder_train_value);
    Py_DECREF(definition_changes_key);
    Py_DECREF(definition_changes_value);
    Py_DECREF(quality_changes_key);
    Py_DECREF(quality_changes_value);
    Py_DECREF(quality_key);
    Py_DECREF(quality_value);
    Py_DECREF(user_key);
    Py_DECREF(user_value);
    Py_DECREF(preferences_source);
    Py_DECREF(machine_stack_source);
    Py_DECREF(extruder_train_source);
    Py_DECREF(definition_changes_source);
    Py_DECREF(quality_changes_source);
    Py_DECREF(quality_source);
    Py_DECREF(user_source);
    Py_DECREF(upgrade_preferences);
    Py_DECREF(upgrade_stack);
    Py_DECREF(upgrade_instance_container);
    Py_DECREF(get_cfg_version);
    Py_DECREF(upgrade);

    PyObject* metadata = Py_BuildValue("{s:O,s:O}", "version_upgrade", version_upgrade, "sources", sources);
    Py_DECREF(version_upgrade);
    Py_DECREF(sources);
    return metadata;
}

PyObject* plugin_entry_register_version_upgrade_462_to_47(PyObject*, PyObject* args)
{
    PyObject* app = nullptr;
    if (!PyArg_ParseTuple(args, "O:plugin_entry_register_version_upgrade_462_to_47", &app))
    {
        return nullptr;
    }

    PyObject* upgrade = import_attr_with_fallback("VersionUpgrade462to47", "plugins.VersionUpgrade.VersionUpgrade462to47", "upgrade");
    if (upgrade == nullptr)
    {
        return nullptr;
    }

    PyObject* registered = PyDict_New();
    if (registered == nullptr || PyDict_SetItemString(registered, "version_upgrade", upgrade) != 0)
    {
        Py_DECREF(upgrade);
        Py_XDECREF(registered);
        return nullptr;
    }

    Py_DECREF(upgrade);
    return registered;
}

PyObject* plugin_entry_version_upgrade_47_to_48_metadata(PyObject*, PyObject*)
{
    PyObject* upgrade = import_attr_with_fallback("VersionUpgrade47to48", "plugins.VersionUpgrade.VersionUpgrade47to48", "upgrade");
    if (upgrade == nullptr)
    {
        return nullptr;
    }

    PyObject* upgrade_preferences = PyObject_GetAttrString(upgrade, "upgradePreferences");
    PyObject* upgrade_stack = upgrade_preferences != nullptr ? PyObject_GetAttrString(upgrade, "upgradeStack") : nullptr;
    PyObject* upgrade_instance_container = upgrade_stack != nullptr ? PyObject_GetAttrString(upgrade, "upgradeInstanceContainer") : nullptr;
    PyObject* get_cfg_version = upgrade_instance_container != nullptr ? PyObject_GetAttrString(upgrade, "getCfgVersion") : nullptr;
    if (upgrade_preferences == nullptr || upgrade_stack == nullptr || upgrade_instance_container == nullptr || get_cfg_version == nullptr)
    {
        Py_XDECREF(upgrade_preferences);
        Py_XDECREF(upgrade_stack);
        Py_XDECREF(upgrade_instance_container);
        Py_XDECREF(get_cfg_version);
        Py_DECREF(upgrade);
        return nullptr;
    }

    PyObject* version_upgrade = PyDict_New();
    PyObject* sources = PyDict_New();
    PyObject* preferences_key = Py_BuildValue("(si)", "preferences", 6000015);
    PyObject* preferences_value = Py_BuildValue("(siO)", "preferences", 6000016, upgrade_preferences);
    PyObject* machine_stack_key = Py_BuildValue("(si)", "machine_stack", 4000015);
    PyObject* machine_stack_value = Py_BuildValue("(siO)", "machine_stack", 4000016, upgrade_stack);
    PyObject* extruder_train_key = Py_BuildValue("(si)", "extruder_train", 4000015);
    PyObject* extruder_train_value = Py_BuildValue("(siO)", "extruder_train", 4000016, upgrade_stack);
    PyObject* definition_changes_key = Py_BuildValue("(si)", "definition_changes", 4000015);
    PyObject* definition_changes_value = Py_BuildValue("(siO)", "definition_changes", 4000016, upgrade_instance_container);
    PyObject* quality_changes_key = Py_BuildValue("(si)", "quality_changes", 4000015);
    PyObject* quality_changes_value = Py_BuildValue("(siO)", "quality_changes", 4000016, upgrade_instance_container);
    PyObject* quality_key = Py_BuildValue("(si)", "quality", 4000015);
    PyObject* quality_value = Py_BuildValue("(siO)", "quality", 4000016, upgrade_instance_container);
    PyObject* user_key = Py_BuildValue("(si)", "user", 4000015);
    PyObject* user_value = Py_BuildValue("(siO)", "user", 4000016, upgrade_instance_container);
    PyObject* preferences_source = plugin_entry_build_source_metadata(get_cfg_version, {"."});
    PyObject* machine_stack_source = plugin_entry_build_source_metadata(get_cfg_version, {"./machine_instances"});
    PyObject* extruder_train_source = plugin_entry_build_source_metadata(get_cfg_version, {"./extruders"});
    PyObject* definition_changes_source = plugin_entry_build_source_metadata(get_cfg_version, {"./definition_changes"});
    PyObject* quality_changes_source = plugin_entry_build_source_metadata(get_cfg_version, {"./quality_changes"});
    PyObject* quality_source = plugin_entry_build_source_metadata(get_cfg_version, {"./quality"});
    PyObject* user_source = plugin_entry_build_source_metadata(get_cfg_version, {"./user"});
    if (version_upgrade == nullptr || sources == nullptr ||
        preferences_key == nullptr || preferences_value == nullptr ||
        machine_stack_key == nullptr || machine_stack_value == nullptr ||
        extruder_train_key == nullptr || extruder_train_value == nullptr ||
        definition_changes_key == nullptr || definition_changes_value == nullptr ||
        quality_changes_key == nullptr || quality_changes_value == nullptr ||
        quality_key == nullptr || quality_value == nullptr ||
        user_key == nullptr || user_value == nullptr ||
        preferences_source == nullptr || machine_stack_source == nullptr || extruder_train_source == nullptr ||
        definition_changes_source == nullptr || quality_changes_source == nullptr || quality_source == nullptr ||
        user_source == nullptr ||
        PyDict_SetItem(version_upgrade, preferences_key, preferences_value) != 0 ||
        PyDict_SetItem(version_upgrade, machine_stack_key, machine_stack_value) != 0 ||
        PyDict_SetItem(version_upgrade, extruder_train_key, extruder_train_value) != 0 ||
        PyDict_SetItem(version_upgrade, definition_changes_key, definition_changes_value) != 0 ||
        PyDict_SetItem(version_upgrade, quality_changes_key, quality_changes_value) != 0 ||
        PyDict_SetItem(version_upgrade, quality_key, quality_value) != 0 ||
        PyDict_SetItem(version_upgrade, user_key, user_value) != 0 ||
        PyDict_SetItemString(sources, "preferences", preferences_source) != 0 ||
        PyDict_SetItemString(sources, "machine_stack", machine_stack_source) != 0 ||
        PyDict_SetItemString(sources, "extruder_train", extruder_train_source) != 0 ||
        PyDict_SetItemString(sources, "definition_changes", definition_changes_source) != 0 ||
        PyDict_SetItemString(sources, "quality_changes", quality_changes_source) != 0 ||
        PyDict_SetItemString(sources, "quality", quality_source) != 0 ||
        PyDict_SetItemString(sources, "user", user_source) != 0)
    {
        Py_XDECREF(version_upgrade);
        Py_XDECREF(sources);
        Py_XDECREF(preferences_key);
        Py_XDECREF(preferences_value);
        Py_XDECREF(machine_stack_key);
        Py_XDECREF(machine_stack_value);
        Py_XDECREF(extruder_train_key);
        Py_XDECREF(extruder_train_value);
        Py_XDECREF(definition_changes_key);
        Py_XDECREF(definition_changes_value);
        Py_XDECREF(quality_changes_key);
        Py_XDECREF(quality_changes_value);
        Py_XDECREF(quality_key);
        Py_XDECREF(quality_value);
        Py_XDECREF(user_key);
        Py_XDECREF(user_value);
        Py_XDECREF(preferences_source);
        Py_XDECREF(machine_stack_source);
        Py_XDECREF(extruder_train_source);
        Py_XDECREF(definition_changes_source);
        Py_XDECREF(quality_changes_source);
        Py_XDECREF(quality_source);
        Py_XDECREF(user_source);
        Py_DECREF(upgrade_preferences);
        Py_DECREF(upgrade_stack);
        Py_DECREF(upgrade_instance_container);
        Py_DECREF(get_cfg_version);
        Py_DECREF(upgrade);
        return nullptr;
    }

    Py_DECREF(preferences_key);
    Py_DECREF(preferences_value);
    Py_DECREF(machine_stack_key);
    Py_DECREF(machine_stack_value);
    Py_DECREF(extruder_train_key);
    Py_DECREF(extruder_train_value);
    Py_DECREF(definition_changes_key);
    Py_DECREF(definition_changes_value);
    Py_DECREF(quality_changes_key);
    Py_DECREF(quality_changes_value);
    Py_DECREF(quality_key);
    Py_DECREF(quality_value);
    Py_DECREF(user_key);
    Py_DECREF(user_value);
    Py_DECREF(preferences_source);
    Py_DECREF(machine_stack_source);
    Py_DECREF(extruder_train_source);
    Py_DECREF(definition_changes_source);
    Py_DECREF(quality_changes_source);
    Py_DECREF(quality_source);
    Py_DECREF(user_source);
    Py_DECREF(upgrade_preferences);
    Py_DECREF(upgrade_stack);
    Py_DECREF(upgrade_instance_container);
    Py_DECREF(get_cfg_version);
    Py_DECREF(upgrade);

    PyObject* metadata = Py_BuildValue("{s:O,s:O}", "version_upgrade", version_upgrade, "sources", sources);
    Py_DECREF(version_upgrade);
    Py_DECREF(sources);
    return metadata;
}

PyObject* plugin_entry_register_version_upgrade_47_to_48(PyObject*, PyObject* args)
{
    PyObject* app = nullptr;
    if (!PyArg_ParseTuple(args, "O:plugin_entry_register_version_upgrade_47_to_48", &app))
    {
        return nullptr;
    }

    PyObject* upgrade = import_attr_with_fallback("VersionUpgrade47to48", "plugins.VersionUpgrade.VersionUpgrade47to48", "upgrade");
    if (upgrade == nullptr)
    {
        return nullptr;
    }

    PyObject* registered = PyDict_New();
    if (registered == nullptr || PyDict_SetItemString(registered, "version_upgrade", upgrade) != 0)
    {
        Py_DECREF(upgrade);
        Py_XDECREF(registered);
        return nullptr;
    }

    Py_DECREF(upgrade);
    return registered;
}

PyObject* plugin_entry_version_upgrade_48_to_49_metadata(PyObject*, PyObject*)
{
    PyObject* upgrade = import_attr_with_fallback("VersionUpgrade48to49", "plugins.VersionUpgrade.VersionUpgrade48to49", "upgrade");
    if (upgrade == nullptr)
    {
        return nullptr;
    }

    PyObject* upgrade_preferences = PyObject_GetAttrString(upgrade, "upgradePreferences");
    PyObject* upgrade_stack = upgrade_preferences != nullptr ? PyObject_GetAttrString(upgrade, "upgradeStack") : nullptr;
    PyObject* upgrade_setting_visibility = upgrade_stack != nullptr ? PyObject_GetAttrString(upgrade, "upgradeSettingVisibility") : nullptr;
    PyObject* get_cfg_version = upgrade_setting_visibility != nullptr ? PyObject_GetAttrString(upgrade, "getCfgVersion") : nullptr;
    if (upgrade_preferences == nullptr || upgrade_stack == nullptr || upgrade_setting_visibility == nullptr || get_cfg_version == nullptr)
    {
        Py_XDECREF(upgrade_preferences);
        Py_XDECREF(upgrade_stack);
        Py_XDECREF(upgrade_setting_visibility);
        Py_XDECREF(get_cfg_version);
        Py_DECREF(upgrade);
        return nullptr;
    }

    PyObject* version_upgrade = PyDict_New();
    PyObject* sources = PyDict_New();
    PyObject* preferences_key = Py_BuildValue("(si)", "preferences", 6000016);
    PyObject* preferences_value = Py_BuildValue("(siO)", "preferences", 7000016, upgrade_preferences);
    PyObject* machine_stack_key = Py_BuildValue("(si)", "machine_stack", 4000016);
    PyObject* machine_stack_value = Py_BuildValue("(siO)", "machine_stack", 5000016, upgrade_stack);
    PyObject* extruder_train_key = Py_BuildValue("(si)", "extruder_train", 4000016);
    PyObject* extruder_train_value = Py_BuildValue("(siO)", "extruder_train", 5000016, upgrade_stack);
    PyObject* setting_visibility_key = Py_BuildValue("(si)", "setting_visibility", 1000000);
    PyObject* setting_visibility_value = Py_BuildValue("(siO)", "setting_visibility", 2000016, upgrade_setting_visibility);
    PyObject* preferences_source = plugin_entry_build_source_metadata(get_cfg_version, {"."});
    PyObject* machine_stack_source = plugin_entry_build_source_metadata(get_cfg_version, {"./machine_instances"});
    PyObject* extruder_train_source = plugin_entry_build_source_metadata(get_cfg_version, {"./extruders"});
    PyObject* setting_visibility_source = plugin_entry_build_source_metadata(get_cfg_version, {"./setting_visibility"});
    if (version_upgrade == nullptr || sources == nullptr ||
        preferences_key == nullptr || preferences_value == nullptr ||
        machine_stack_key == nullptr || machine_stack_value == nullptr ||
        extruder_train_key == nullptr || extruder_train_value == nullptr ||
        setting_visibility_key == nullptr || setting_visibility_value == nullptr ||
        preferences_source == nullptr || machine_stack_source == nullptr ||
        extruder_train_source == nullptr || setting_visibility_source == nullptr ||
        PyDict_SetItem(version_upgrade, preferences_key, preferences_value) != 0 ||
        PyDict_SetItem(version_upgrade, machine_stack_key, machine_stack_value) != 0 ||
        PyDict_SetItem(version_upgrade, extruder_train_key, extruder_train_value) != 0 ||
        PyDict_SetItem(version_upgrade, setting_visibility_key, setting_visibility_value) != 0 ||
        PyDict_SetItemString(sources, "preferences", preferences_source) != 0 ||
        PyDict_SetItemString(sources, "machine_stack", machine_stack_source) != 0 ||
        PyDict_SetItemString(sources, "extruder_train", extruder_train_source) != 0 ||
        PyDict_SetItemString(sources, "setting_visibility", setting_visibility_source) != 0)
    {
        Py_XDECREF(version_upgrade);
        Py_XDECREF(sources);
        Py_XDECREF(preferences_key);
        Py_XDECREF(preferences_value);
        Py_XDECREF(machine_stack_key);
        Py_XDECREF(machine_stack_value);
        Py_XDECREF(extruder_train_key);
        Py_XDECREF(extruder_train_value);
        Py_XDECREF(setting_visibility_key);
        Py_XDECREF(setting_visibility_value);
        Py_XDECREF(preferences_source);
        Py_XDECREF(machine_stack_source);
        Py_XDECREF(extruder_train_source);
        Py_XDECREF(setting_visibility_source);
        Py_DECREF(upgrade_preferences);
        Py_DECREF(upgrade_stack);
        Py_DECREF(upgrade_setting_visibility);
        Py_DECREF(get_cfg_version);
        Py_DECREF(upgrade);
        return nullptr;
    }

    Py_DECREF(preferences_key);
    Py_DECREF(preferences_value);
    Py_DECREF(machine_stack_key);
    Py_DECREF(machine_stack_value);
    Py_DECREF(extruder_train_key);
    Py_DECREF(extruder_train_value);
    Py_DECREF(setting_visibility_key);
    Py_DECREF(setting_visibility_value);
    Py_DECREF(preferences_source);
    Py_DECREF(machine_stack_source);
    Py_DECREF(extruder_train_source);
    Py_DECREF(setting_visibility_source);
    Py_DECREF(upgrade_preferences);
    Py_DECREF(upgrade_stack);
    Py_DECREF(upgrade_setting_visibility);
    Py_DECREF(get_cfg_version);
    Py_DECREF(upgrade);

    PyObject* metadata = Py_BuildValue("{s:O,s:O}", "version_upgrade", version_upgrade, "sources", sources);
    Py_DECREF(version_upgrade);
    Py_DECREF(sources);
    return metadata;
}

PyObject* plugin_entry_register_version_upgrade_48_to_49(PyObject*, PyObject* args)
{
    PyObject* app = nullptr;
    if (!PyArg_ParseTuple(args, "O:plugin_entry_register_version_upgrade_48_to_49", &app))
    {
        return nullptr;
    }

    PyObject* upgrade = import_attr_with_fallback("VersionUpgrade48to49", "plugins.VersionUpgrade.VersionUpgrade48to49", "upgrade");
    if (upgrade == nullptr)
    {
        return nullptr;
    }

    PyObject* registered = PyDict_New();
    if (registered == nullptr || PyDict_SetItemString(registered, "version_upgrade", upgrade) != 0)
    {
        Py_DECREF(upgrade);
        Py_XDECREF(registered);
        return nullptr;
    }

    Py_DECREF(upgrade);
    return registered;
}

PyObject* plugin_entry_version_upgrade_49_to_410_metadata(PyObject*, PyObject*)
{
    PyObject* upgrade = import_attr_with_fallback("VersionUpgrade49to410", "plugins.VersionUpgrade.VersionUpgrade49to410", "upgrade");
    if (upgrade == nullptr)
    {
        return nullptr;
    }

    PyObject* upgrade_stack = PyObject_GetAttrString(upgrade, "upgradeStack");
    PyObject* upgrade_instance_container = upgrade_stack != nullptr ? PyObject_GetAttrString(upgrade, "upgradeInstanceContainer") : nullptr;
    PyObject* upgrade_preferences = upgrade_instance_container != nullptr ? PyObject_GetAttrString(upgrade, "upgradePreferences") : nullptr;
    PyObject* get_cfg_version = upgrade_preferences != nullptr ? PyObject_GetAttrString(upgrade, "getCfgVersion") : nullptr;
    if (upgrade_stack == nullptr || upgrade_instance_container == nullptr || upgrade_preferences == nullptr || get_cfg_version == nullptr)
    {
        Py_XDECREF(upgrade_stack);
        Py_XDECREF(upgrade_instance_container);
        Py_XDECREF(upgrade_preferences);
        Py_XDECREF(get_cfg_version);
        Py_DECREF(upgrade);
        return nullptr;
    }

    PyObject* version_upgrade = PyDict_New();
    PyObject* sources = PyDict_New();
    PyObject* machine_stack_key = Py_BuildValue("(si)", "machine_stack", 5000016);
    PyObject* machine_stack_value = Py_BuildValue("(siO)", "machine_stack", 5000017, upgrade_stack);
    PyObject* extruder_train_key = Py_BuildValue("(si)", "extruder_train", 5000016);
    PyObject* extruder_train_value = Py_BuildValue("(siO)", "extruder_train", 5000017, upgrade_stack);
    PyObject* definition_changes_key = Py_BuildValue("(si)", "definition_changes", 4000016);
    PyObject* definition_changes_value = Py_BuildValue("(siO)", "definition_changes", 4000017, upgrade_instance_container);
    PyObject* quality_changes_key = Py_BuildValue("(si)", "quality_changes", 4000016);
    PyObject* quality_changes_value = Py_BuildValue("(siO)", "quality_changes", 4000017, upgrade_instance_container);
    PyObject* quality_key = Py_BuildValue("(si)", "quality", 4000016);
    PyObject* quality_value = Py_BuildValue("(siO)", "quality", 4000017, upgrade_instance_container);
    PyObject* user_key = Py_BuildValue("(si)", "user", 4000016);
    PyObject* user_value = Py_BuildValue("(siO)", "user", 4000017, upgrade_instance_container);
    PyObject* preferences_key = Py_BuildValue("(si)", "preferences", 7000016);
    PyObject* preferences_value = Py_BuildValue("(siO)", "preferences", 7000017, upgrade_preferences);
    PyObject* machine_stack_source = plugin_entry_build_source_metadata(get_cfg_version, {"./machine_instances"});
    PyObject* extruder_train_source = plugin_entry_build_source_metadata(get_cfg_version, {"./extruders"});
    PyObject* definition_changes_source = plugin_entry_build_source_metadata(get_cfg_version, {"./definition_changes"});
    PyObject* quality_changes_source = plugin_entry_build_source_metadata(get_cfg_version, {"./quality_changes"});
    PyObject* quality_source = plugin_entry_build_source_metadata(get_cfg_version, {"./quality"});
    PyObject* user_source = plugin_entry_build_source_metadata(get_cfg_version, {"./user"});
    if (version_upgrade == nullptr || sources == nullptr ||
        machine_stack_key == nullptr || machine_stack_value == nullptr ||
        extruder_train_key == nullptr || extruder_train_value == nullptr ||
        definition_changes_key == nullptr || definition_changes_value == nullptr ||
        quality_changes_key == nullptr || quality_changes_value == nullptr ||
        quality_key == nullptr || quality_value == nullptr ||
        user_key == nullptr || user_value == nullptr ||
        preferences_key == nullptr || preferences_value == nullptr ||
        machine_stack_source == nullptr || extruder_train_source == nullptr ||
        definition_changes_source == nullptr || quality_changes_source == nullptr ||
        quality_source == nullptr || user_source == nullptr ||
        PyDict_SetItem(version_upgrade, machine_stack_key, machine_stack_value) != 0 ||
        PyDict_SetItem(version_upgrade, extruder_train_key, extruder_train_value) != 0 ||
        PyDict_SetItem(version_upgrade, definition_changes_key, definition_changes_value) != 0 ||
        PyDict_SetItem(version_upgrade, quality_changes_key, quality_changes_value) != 0 ||
        PyDict_SetItem(version_upgrade, quality_key, quality_value) != 0 ||
        PyDict_SetItem(version_upgrade, user_key, user_value) != 0 ||
        PyDict_SetItem(version_upgrade, preferences_key, preferences_value) != 0 ||
        PyDict_SetItemString(sources, "machine_stack", machine_stack_source) != 0 ||
        PyDict_SetItemString(sources, "extruder_train", extruder_train_source) != 0 ||
        PyDict_SetItemString(sources, "definition_changes", definition_changes_source) != 0 ||
        PyDict_SetItemString(sources, "quality_changes", quality_changes_source) != 0 ||
        PyDict_SetItemString(sources, "quality", quality_source) != 0 ||
        PyDict_SetItemString(sources, "user", user_source) != 0)
    {
        Py_XDECREF(version_upgrade);
        Py_XDECREF(sources);
        Py_XDECREF(machine_stack_key);
        Py_XDECREF(machine_stack_value);
        Py_XDECREF(extruder_train_key);
        Py_XDECREF(extruder_train_value);
        Py_XDECREF(definition_changes_key);
        Py_XDECREF(definition_changes_value);
        Py_XDECREF(quality_changes_key);
        Py_XDECREF(quality_changes_value);
        Py_XDECREF(quality_key);
        Py_XDECREF(quality_value);
        Py_XDECREF(user_key);
        Py_XDECREF(user_value);
        Py_XDECREF(preferences_key);
        Py_XDECREF(preferences_value);
        Py_XDECREF(machine_stack_source);
        Py_XDECREF(extruder_train_source);
        Py_XDECREF(definition_changes_source);
        Py_XDECREF(quality_changes_source);
        Py_XDECREF(quality_source);
        Py_XDECREF(user_source);
        Py_DECREF(upgrade_stack);
        Py_DECREF(upgrade_instance_container);
        Py_DECREF(upgrade_preferences);
        Py_DECREF(get_cfg_version);
        Py_DECREF(upgrade);
        return nullptr;
    }

    Py_DECREF(machine_stack_key);
    Py_DECREF(machine_stack_value);
    Py_DECREF(extruder_train_key);
    Py_DECREF(extruder_train_value);
    Py_DECREF(definition_changes_key);
    Py_DECREF(definition_changes_value);
    Py_DECREF(quality_changes_key);
    Py_DECREF(quality_changes_value);
    Py_DECREF(quality_key);
    Py_DECREF(quality_value);
    Py_DECREF(user_key);
    Py_DECREF(user_value);
    Py_DECREF(preferences_key);
    Py_DECREF(preferences_value);
    Py_DECREF(machine_stack_source);
    Py_DECREF(extruder_train_source);
    Py_DECREF(definition_changes_source);
    Py_DECREF(quality_changes_source);
    Py_DECREF(quality_source);
    Py_DECREF(user_source);
    Py_DECREF(upgrade_stack);
    Py_DECREF(upgrade_instance_container);
    Py_DECREF(upgrade_preferences);
    Py_DECREF(get_cfg_version);
    Py_DECREF(upgrade);

    PyObject* metadata = Py_BuildValue("{s:O,s:O}", "version_upgrade", version_upgrade, "sources", sources);
    Py_DECREF(version_upgrade);
    Py_DECREF(sources);
    return metadata;
}

PyObject* plugin_entry_register_version_upgrade_49_to_410(PyObject*, PyObject* args)
{
    PyObject* app = nullptr;
    if (!PyArg_ParseTuple(args, "O:plugin_entry_register_version_upgrade_49_to_410", &app))
    {
        return nullptr;
    }

    PyObject* upgrade = import_attr_with_fallback("VersionUpgrade49to410", "plugins.VersionUpgrade.VersionUpgrade49to410", "upgrade");
    if (upgrade == nullptr)
    {
        return nullptr;
    }

    PyObject* registered = PyDict_New();
    if (registered == nullptr || PyDict_SetItemString(registered, "version_upgrade", upgrade) != 0)
    {
        Py_DECREF(upgrade);
        Py_XDECREF(registered);
        return nullptr;
    }

    Py_DECREF(upgrade);
    return registered;
}

PyObject* plugin_entry_version_upgrade_411_to_412_metadata(PyObject*, PyObject*)
{
    PyObject* upgrade = import_attr_with_fallback("VersionUpgrade411to412", "plugins.VersionUpgrade.VersionUpgrade411to412", "upgrade");
    if (upgrade == nullptr)
    {
        return nullptr;
    }

    PyObject* upgrade_stack = PyObject_GetAttrString(upgrade, "upgradeStack");
    PyObject* upgrade_instance_container = upgrade_stack != nullptr ? PyObject_GetAttrString(upgrade, "upgradeInstanceContainer") : nullptr;
    PyObject* upgrade_preferences = upgrade_instance_container != nullptr ? PyObject_GetAttrString(upgrade, "upgradePreferences") : nullptr;
    PyObject* get_cfg_version = upgrade_preferences != nullptr ? PyObject_GetAttrString(upgrade, "getCfgVersion") : nullptr;
    if (upgrade_stack == nullptr || upgrade_instance_container == nullptr || upgrade_preferences == nullptr || get_cfg_version == nullptr)
    {
        Py_XDECREF(upgrade_stack);
        Py_XDECREF(upgrade_instance_container);
        Py_XDECREF(upgrade_preferences);
        Py_XDECREF(get_cfg_version);
        Py_DECREF(upgrade);
        return nullptr;
    }

    PyObject* version_upgrade = PyDict_New();
    PyObject* sources = PyDict_New();
    PyObject* machine_stack_key = Py_BuildValue("(si)", "machine_stack", 5000017);
    PyObject* machine_stack_value = Py_BuildValue("(siO)", "machine_stack", 5000019, upgrade_stack);
    PyObject* extruder_train_key = Py_BuildValue("(si)", "extruder_train", 5000017);
    PyObject* extruder_train_value = Py_BuildValue("(siO)", "extruder_train", 5000019, upgrade_stack);
    PyObject* definition_changes_key = Py_BuildValue("(si)", "definition_changes", 4000017);
    PyObject* definition_changes_value = Py_BuildValue("(siO)", "definition_changes", 4000019, upgrade_instance_container);
    PyObject* quality_changes_key = Py_BuildValue("(si)", "quality_changes", 4000017);
    PyObject* quality_changes_value = Py_BuildValue("(siO)", "quality_changes", 4000019, upgrade_instance_container);
    PyObject* quality_key = Py_BuildValue("(si)", "quality", 4000017);
    PyObject* quality_value = Py_BuildValue("(siO)", "quality", 4000019, upgrade_instance_container);
    PyObject* user_key = Py_BuildValue("(si)", "user", 4000017);
    PyObject* user_value = Py_BuildValue("(siO)", "user", 4000019, upgrade_instance_container);
    PyObject* preferences_key = Py_BuildValue("(si)", "preferences", 7000017);
    PyObject* preferences_value = Py_BuildValue("(siO)", "preferences", 7000019, upgrade_preferences);
    PyObject* machine_stack_source = plugin_entry_build_source_metadata(get_cfg_version, {"./machine_instances"});
    PyObject* extruder_train_source = plugin_entry_build_source_metadata(get_cfg_version, {"./extruders"});
    PyObject* definition_changes_source = plugin_entry_build_source_metadata(get_cfg_version, {"./definition_changes"});
    PyObject* quality_changes_source = plugin_entry_build_source_metadata(get_cfg_version, {"./quality_changes"});
    PyObject* quality_source = plugin_entry_build_source_metadata(get_cfg_version, {"./quality"});
    PyObject* user_source = plugin_entry_build_source_metadata(get_cfg_version, {"./user"});
    if (version_upgrade == nullptr || sources == nullptr ||
        machine_stack_key == nullptr || machine_stack_value == nullptr ||
        extruder_train_key == nullptr || extruder_train_value == nullptr ||
        definition_changes_key == nullptr || definition_changes_value == nullptr ||
        quality_changes_key == nullptr || quality_changes_value == nullptr ||
        quality_key == nullptr || quality_value == nullptr ||
        user_key == nullptr || user_value == nullptr ||
        preferences_key == nullptr || preferences_value == nullptr ||
        machine_stack_source == nullptr || extruder_train_source == nullptr ||
        definition_changes_source == nullptr || quality_changes_source == nullptr ||
        quality_source == nullptr || user_source == nullptr ||
        PyDict_SetItem(version_upgrade, machine_stack_key, machine_stack_value) != 0 ||
        PyDict_SetItem(version_upgrade, extruder_train_key, extruder_train_value) != 0 ||
        PyDict_SetItem(version_upgrade, definition_changes_key, definition_changes_value) != 0 ||
        PyDict_SetItem(version_upgrade, quality_changes_key, quality_changes_value) != 0 ||
        PyDict_SetItem(version_upgrade, quality_key, quality_value) != 0 ||
        PyDict_SetItem(version_upgrade, user_key, user_value) != 0 ||
        PyDict_SetItem(version_upgrade, preferences_key, preferences_value) != 0 ||
        PyDict_SetItemString(sources, "machine_stack", machine_stack_source) != 0 ||
        PyDict_SetItemString(sources, "extruder_train", extruder_train_source) != 0 ||
        PyDict_SetItemString(sources, "definition_changes", definition_changes_source) != 0 ||
        PyDict_SetItemString(sources, "quality_changes", quality_changes_source) != 0 ||
        PyDict_SetItemString(sources, "quality", quality_source) != 0 ||
        PyDict_SetItemString(sources, "user", user_source) != 0)
    {
        Py_XDECREF(version_upgrade);
        Py_XDECREF(sources);
        Py_XDECREF(machine_stack_key);
        Py_XDECREF(machine_stack_value);
        Py_XDECREF(extruder_train_key);
        Py_XDECREF(extruder_train_value);
        Py_XDECREF(definition_changes_key);
        Py_XDECREF(definition_changes_value);
        Py_XDECREF(quality_changes_key);
        Py_XDECREF(quality_changes_value);
        Py_XDECREF(quality_key);
        Py_XDECREF(quality_value);
        Py_XDECREF(user_key);
        Py_XDECREF(user_value);
        Py_XDECREF(preferences_key);
        Py_XDECREF(preferences_value);
        Py_XDECREF(machine_stack_source);
        Py_XDECREF(extruder_train_source);
        Py_XDECREF(definition_changes_source);
        Py_XDECREF(quality_changes_source);
        Py_XDECREF(quality_source);
        Py_XDECREF(user_source);
        Py_DECREF(upgrade_stack);
        Py_DECREF(upgrade_instance_container);
        Py_DECREF(upgrade_preferences);
        Py_DECREF(get_cfg_version);
        Py_DECREF(upgrade);
        return nullptr;
    }

    Py_DECREF(machine_stack_key);
    Py_DECREF(machine_stack_value);
    Py_DECREF(extruder_train_key);
    Py_DECREF(extruder_train_value);
    Py_DECREF(definition_changes_key);
    Py_DECREF(definition_changes_value);
    Py_DECREF(quality_changes_key);
    Py_DECREF(quality_changes_value);
    Py_DECREF(quality_key);
    Py_DECREF(quality_value);
    Py_DECREF(user_key);
    Py_DECREF(user_value);
    Py_DECREF(preferences_key);
    Py_DECREF(preferences_value);
    Py_DECREF(machine_stack_source);
    Py_DECREF(extruder_train_source);
    Py_DECREF(definition_changes_source);
    Py_DECREF(quality_changes_source);
    Py_DECREF(quality_source);
    Py_DECREF(user_source);
    Py_DECREF(upgrade_stack);
    Py_DECREF(upgrade_instance_container);
    Py_DECREF(upgrade_preferences);
    Py_DECREF(get_cfg_version);
    Py_DECREF(upgrade);

    PyObject* metadata = Py_BuildValue("{s:O,s:O}", "version_upgrade", version_upgrade, "sources", sources);
    Py_DECREF(version_upgrade);
    Py_DECREF(sources);
    return metadata;
}

PyObject* plugin_entry_register_version_upgrade_411_to_412(PyObject*, PyObject* args)
{
    PyObject* app = nullptr;
    if (!PyArg_ParseTuple(args, "O:plugin_entry_register_version_upgrade_411_to_412", &app))
    {
        return nullptr;
    }

    PyObject* upgrade = import_attr_with_fallback("VersionUpgrade411to412", "plugins.VersionUpgrade.VersionUpgrade411to412", "upgrade");
    if (upgrade == nullptr)
    {
        return nullptr;
    }

    PyObject* registered = PyDict_New();
    if (registered == nullptr || PyDict_SetItemString(registered, "version_upgrade", upgrade) != 0)
    {
        Py_DECREF(upgrade);
        Py_XDECREF(registered);
        return nullptr;
    }

    Py_DECREF(upgrade);
    return registered;
}

PyObject* plugin_entry_version_upgrade_413_to_50_metadata(PyObject*, PyObject*)
{
    PyObject* upgrade = import_attr_with_fallback("VersionUpgrade413to50", "plugins.VersionUpgrade.VersionUpgrade413to50", "upgrade");
    if (upgrade == nullptr)
    {
        return nullptr;
    }

    PyObject* upgrade_preferences = PyObject_GetAttrString(upgrade, "upgradePreferences");
    PyObject* upgrade_stack = upgrade_preferences != nullptr ? PyObject_GetAttrString(upgrade, "upgradeStack") : nullptr;
    PyObject* upgrade_instance_container = upgrade_stack != nullptr ? PyObject_GetAttrString(upgrade, "upgradeInstanceContainer") : nullptr;
    PyObject* get_cfg_version = upgrade_instance_container != nullptr ? PyObject_GetAttrString(upgrade, "getCfgVersion") : nullptr;
    if (upgrade_preferences == nullptr || upgrade_stack == nullptr || upgrade_instance_container == nullptr || get_cfg_version == nullptr)
    {
        Py_XDECREF(upgrade_preferences);
        Py_XDECREF(upgrade_stack);
        Py_XDECREF(upgrade_instance_container);
        Py_XDECREF(get_cfg_version);
        Py_DECREF(upgrade);
        return nullptr;
    }

    PyObject* version_upgrade = PyDict_New();
    PyObject* sources = PyDict_New();
    PyObject* preferences_key = Py_BuildValue("(si)", "preferences", 7000019);
    PyObject* preferences_value = Py_BuildValue("(siO)", "preferences", 7000020, upgrade_preferences);
    PyObject* machine_stack_key = Py_BuildValue("(si)", "machine_stack", 5000019);
    PyObject* machine_stack_value = Py_BuildValue("(siO)", "machine_stack", 5000020, upgrade_stack);
    PyObject* extruder_train_key = Py_BuildValue("(si)", "extruder_train", 5000019);
    PyObject* extruder_train_value = Py_BuildValue("(siO)", "extruder_train", 5000020, upgrade_stack);
    PyObject* definition_changes_key = Py_BuildValue("(si)", "definition_changes", 4000019);
    PyObject* definition_changes_value = Py_BuildValue("(siO)", "definition_changes", 4000020, upgrade_instance_container);
    PyObject* quality_changes_key = Py_BuildValue("(si)", "quality_changes", 4000019);
    PyObject* quality_changes_value = Py_BuildValue("(siO)", "quality_changes", 4000020, upgrade_instance_container);
    PyObject* quality_key = Py_BuildValue("(si)", "quality", 4000019);
    PyObject* quality_value = Py_BuildValue("(siO)", "quality", 4000020, upgrade_instance_container);
    PyObject* user_key = Py_BuildValue("(si)", "user", 4000019);
    PyObject* user_value = Py_BuildValue("(siO)", "user", 4000020, upgrade_instance_container);
    PyObject* preferences_source = plugin_entry_build_source_metadata(get_cfg_version, {"."});
    PyObject* machine_stack_source = plugin_entry_build_source_metadata(get_cfg_version, {"./machine_instances"});
    PyObject* extruder_train_source = plugin_entry_build_source_metadata(get_cfg_version, {"./extruders"});
    PyObject* definition_changes_source = plugin_entry_build_source_metadata(get_cfg_version, {"./definition_changes"});
    PyObject* quality_changes_source = plugin_entry_build_source_metadata(get_cfg_version, {"./quality_changes"});
    PyObject* quality_source = plugin_entry_build_source_metadata(get_cfg_version, {"./quality"});
    PyObject* user_source = plugin_entry_build_source_metadata(get_cfg_version, {"./user"});
    if (version_upgrade == nullptr || sources == nullptr ||
        preferences_key == nullptr || preferences_value == nullptr ||
        machine_stack_key == nullptr || machine_stack_value == nullptr ||
        extruder_train_key == nullptr || extruder_train_value == nullptr ||
        definition_changes_key == nullptr || definition_changes_value == nullptr ||
        quality_changes_key == nullptr || quality_changes_value == nullptr ||
        quality_key == nullptr || quality_value == nullptr ||
        user_key == nullptr || user_value == nullptr ||
        preferences_source == nullptr || machine_stack_source == nullptr || extruder_train_source == nullptr ||
        definition_changes_source == nullptr || quality_changes_source == nullptr || quality_source == nullptr ||
        user_source == nullptr ||
        PyDict_SetItem(version_upgrade, preferences_key, preferences_value) != 0 ||
        PyDict_SetItem(version_upgrade, machine_stack_key, machine_stack_value) != 0 ||
        PyDict_SetItem(version_upgrade, extruder_train_key, extruder_train_value) != 0 ||
        PyDict_SetItem(version_upgrade, definition_changes_key, definition_changes_value) != 0 ||
        PyDict_SetItem(version_upgrade, quality_changes_key, quality_changes_value) != 0 ||
        PyDict_SetItem(version_upgrade, quality_key, quality_value) != 0 ||
        PyDict_SetItem(version_upgrade, user_key, user_value) != 0 ||
        PyDict_SetItemString(sources, "preferences", preferences_source) != 0 ||
        PyDict_SetItemString(sources, "machine_stack", machine_stack_source) != 0 ||
        PyDict_SetItemString(sources, "extruder_train", extruder_train_source) != 0 ||
        PyDict_SetItemString(sources, "definition_changes", definition_changes_source) != 0 ||
        PyDict_SetItemString(sources, "quality_changes", quality_changes_source) != 0 ||
        PyDict_SetItemString(sources, "quality", quality_source) != 0 ||
        PyDict_SetItemString(sources, "user", user_source) != 0)
    {
        Py_XDECREF(version_upgrade);
        Py_XDECREF(sources);
        Py_XDECREF(preferences_key);
        Py_XDECREF(preferences_value);
        Py_XDECREF(machine_stack_key);
        Py_XDECREF(machine_stack_value);
        Py_XDECREF(extruder_train_key);
        Py_XDECREF(extruder_train_value);
        Py_XDECREF(definition_changes_key);
        Py_XDECREF(definition_changes_value);
        Py_XDECREF(quality_changes_key);
        Py_XDECREF(quality_changes_value);
        Py_XDECREF(quality_key);
        Py_XDECREF(quality_value);
        Py_XDECREF(user_key);
        Py_XDECREF(user_value);
        Py_XDECREF(preferences_source);
        Py_XDECREF(machine_stack_source);
        Py_XDECREF(extruder_train_source);
        Py_XDECREF(definition_changes_source);
        Py_XDECREF(quality_changes_source);
        Py_XDECREF(quality_source);
        Py_XDECREF(user_source);
        Py_DECREF(upgrade_preferences);
        Py_DECREF(upgrade_stack);
        Py_DECREF(upgrade_instance_container);
        Py_DECREF(get_cfg_version);
        Py_DECREF(upgrade);
        return nullptr;
    }

    Py_DECREF(preferences_key);
    Py_DECREF(preferences_value);
    Py_DECREF(machine_stack_key);
    Py_DECREF(machine_stack_value);
    Py_DECREF(extruder_train_key);
    Py_DECREF(extruder_train_value);
    Py_DECREF(definition_changes_key);
    Py_DECREF(definition_changes_value);
    Py_DECREF(quality_changes_key);
    Py_DECREF(quality_changes_value);
    Py_DECREF(quality_key);
    Py_DECREF(quality_value);
    Py_DECREF(user_key);
    Py_DECREF(user_value);
    Py_DECREF(preferences_source);
    Py_DECREF(machine_stack_source);
    Py_DECREF(extruder_train_source);
    Py_DECREF(definition_changes_source);
    Py_DECREF(quality_changes_source);
    Py_DECREF(quality_source);
    Py_DECREF(user_source);
    Py_DECREF(upgrade_preferences);
    Py_DECREF(upgrade_stack);
    Py_DECREF(upgrade_instance_container);
    Py_DECREF(get_cfg_version);
    Py_DECREF(upgrade);

    PyObject* metadata = Py_BuildValue("{s:O,s:O}", "version_upgrade", version_upgrade, "sources", sources);
    Py_DECREF(version_upgrade);
    Py_DECREF(sources);
    return metadata;
}

PyObject* plugin_entry_register_version_upgrade_413_to_50(PyObject*, PyObject* args)
{
    PyObject* app = nullptr;
    if (!PyArg_ParseTuple(args, "O:plugin_entry_register_version_upgrade_413_to_50", &app))
    {
        return nullptr;
    }

    PyObject* upgrade = import_attr_with_fallback("VersionUpgrade413to50", "plugins.VersionUpgrade.VersionUpgrade413to50", "upgrade");
    if (upgrade == nullptr)
    {
        return nullptr;
    }

    PyObject* registered = PyDict_New();
    if (registered == nullptr || PyDict_SetItemString(registered, "version_upgrade", upgrade) != 0)
    {
        Py_DECREF(upgrade);
        Py_XDECREF(registered);
        return nullptr;
    }

    Py_DECREF(upgrade);
    return registered;
}

PyObject* plugin_entry_version_upgrade_52_to_53_metadata(PyObject*, PyObject*)
{
    PyObject* upgrade = import_attr_with_fallback("VersionUpgrade52to53", "plugins.VersionUpgrade.VersionUpgrade52to53", "upgrade");
    if (upgrade == nullptr)
    {
        return nullptr;
    }

    PyObject* upgrade_preferences = PyObject_GetAttrString(upgrade, "upgradePreferences");
    PyObject* upgrade_stack = upgrade_preferences != nullptr ? PyObject_GetAttrString(upgrade, "upgradeStack") : nullptr;
    PyObject* upgrade_instance_container = upgrade_stack != nullptr ? PyObject_GetAttrString(upgrade, "upgradeInstanceContainer") : nullptr;
    PyObject* get_cfg_version = upgrade_instance_container != nullptr ? PyObject_GetAttrString(upgrade, "getCfgVersion") : nullptr;
    if (upgrade_preferences == nullptr || upgrade_stack == nullptr || upgrade_instance_container == nullptr || get_cfg_version == nullptr)
    {
        Py_XDECREF(upgrade_preferences);
        Py_XDECREF(upgrade_stack);
        Py_XDECREF(upgrade_instance_container);
        Py_XDECREF(get_cfg_version);
        Py_DECREF(upgrade);
        return nullptr;
    }

    PyObject* version_upgrade = PyDict_New();
    PyObject* sources = PyDict_New();
    PyObject* preferences_key = Py_BuildValue("(si)", "preferences", 7000020);
    PyObject* preferences_value = Py_BuildValue("(siO)", "preferences", 7000021, upgrade_preferences);
    PyObject* machine_stack_key = Py_BuildValue("(si)", "machine_stack", 5000020);
    PyObject* machine_stack_value = Py_BuildValue("(siO)", "machine_stack", 5000021, upgrade_stack);
    PyObject* extruder_train_key = Py_BuildValue("(si)", "extruder_train", 5000020);
    PyObject* extruder_train_value = Py_BuildValue("(siO)", "extruder_train", 5000021, upgrade_stack);
    PyObject* definition_changes_key = Py_BuildValue("(si)", "definition_changes", 4000020);
    PyObject* definition_changes_value = Py_BuildValue("(siO)", "definition_changes", 4000021, upgrade_instance_container);
    PyObject* quality_changes_key = Py_BuildValue("(si)", "quality_changes", 4000020);
    PyObject* quality_changes_value = Py_BuildValue("(siO)", "quality_changes", 4000021, upgrade_instance_container);
    PyObject* quality_key = Py_BuildValue("(si)", "quality", 4000020);
    PyObject* quality_value = Py_BuildValue("(siO)", "quality", 4000021, upgrade_instance_container);
    PyObject* user_key = Py_BuildValue("(si)", "user", 4000020);
    PyObject* user_value = Py_BuildValue("(siO)", "user", 4000021, upgrade_instance_container);
    PyObject* intent_key = Py_BuildValue("(si)", "intent", 4000020);
    PyObject* intent_value = Py_BuildValue("(siO)", "intent", 4000021, upgrade_instance_container);
    PyObject* preferences_source = plugin_entry_build_source_metadata(get_cfg_version, {"."});
    PyObject* machine_stack_source = plugin_entry_build_source_metadata(get_cfg_version, {"./machine_instances"});
    PyObject* extruder_train_source = plugin_entry_build_source_metadata(get_cfg_version, {"./extruders"});
    PyObject* definition_changes_source = plugin_entry_build_source_metadata(get_cfg_version, {"./definition_changes"});
    PyObject* quality_changes_source = plugin_entry_build_source_metadata(get_cfg_version, {"./quality_changes"});
    PyObject* quality_source = plugin_entry_build_source_metadata(get_cfg_version, {"./quality"});
    PyObject* user_source = plugin_entry_build_source_metadata(get_cfg_version, {"./user"});
    if (version_upgrade == nullptr || sources == nullptr ||
        preferences_key == nullptr || preferences_value == nullptr ||
        machine_stack_key == nullptr || machine_stack_value == nullptr ||
        extruder_train_key == nullptr || extruder_train_value == nullptr ||
        definition_changes_key == nullptr || definition_changes_value == nullptr ||
        quality_changes_key == nullptr || quality_changes_value == nullptr ||
        quality_key == nullptr || quality_value == nullptr ||
        user_key == nullptr || user_value == nullptr ||
        intent_key == nullptr || intent_value == nullptr ||
        preferences_source == nullptr || machine_stack_source == nullptr || extruder_train_source == nullptr ||
        definition_changes_source == nullptr || quality_changes_source == nullptr || quality_source == nullptr ||
        user_source == nullptr ||
        PyDict_SetItem(version_upgrade, preferences_key, preferences_value) != 0 ||
        PyDict_SetItem(version_upgrade, machine_stack_key, machine_stack_value) != 0 ||
        PyDict_SetItem(version_upgrade, extruder_train_key, extruder_train_value) != 0 ||
        PyDict_SetItem(version_upgrade, definition_changes_key, definition_changes_value) != 0 ||
        PyDict_SetItem(version_upgrade, quality_changes_key, quality_changes_value) != 0 ||
        PyDict_SetItem(version_upgrade, quality_key, quality_value) != 0 ||
        PyDict_SetItem(version_upgrade, user_key, user_value) != 0 ||
        PyDict_SetItem(version_upgrade, intent_key, intent_value) != 0 ||
        PyDict_SetItemString(sources, "preferences", preferences_source) != 0 ||
        PyDict_SetItemString(sources, "machine_stack", machine_stack_source) != 0 ||
        PyDict_SetItemString(sources, "extruder_train", extruder_train_source) != 0 ||
        PyDict_SetItemString(sources, "definition_changes", definition_changes_source) != 0 ||
        PyDict_SetItemString(sources, "quality_changes", quality_changes_source) != 0 ||
        PyDict_SetItemString(sources, "quality", quality_source) != 0 ||
        PyDict_SetItemString(sources, "user", user_source) != 0)
    {
        Py_XDECREF(version_upgrade);
        Py_XDECREF(sources);
        Py_XDECREF(preferences_key);
        Py_XDECREF(preferences_value);
        Py_XDECREF(machine_stack_key);
        Py_XDECREF(machine_stack_value);
        Py_XDECREF(extruder_train_key);
        Py_XDECREF(extruder_train_value);
        Py_XDECREF(definition_changes_key);
        Py_XDECREF(definition_changes_value);
        Py_XDECREF(quality_changes_key);
        Py_XDECREF(quality_changes_value);
        Py_XDECREF(quality_key);
        Py_XDECREF(quality_value);
        Py_XDECREF(user_key);
        Py_XDECREF(user_value);
        Py_XDECREF(intent_key);
        Py_XDECREF(intent_value);
        Py_XDECREF(preferences_source);
        Py_XDECREF(machine_stack_source);
        Py_XDECREF(extruder_train_source);
        Py_XDECREF(definition_changes_source);
        Py_XDECREF(quality_changes_source);
        Py_XDECREF(quality_source);
        Py_XDECREF(user_source);
        Py_DECREF(upgrade_preferences);
        Py_DECREF(upgrade_stack);
        Py_DECREF(upgrade_instance_container);
        Py_DECREF(get_cfg_version);
        Py_DECREF(upgrade);
        return nullptr;
    }

    Py_DECREF(preferences_key);
    Py_DECREF(preferences_value);
    Py_DECREF(machine_stack_key);
    Py_DECREF(machine_stack_value);
    Py_DECREF(extruder_train_key);
    Py_DECREF(extruder_train_value);
    Py_DECREF(definition_changes_key);
    Py_DECREF(definition_changes_value);
    Py_DECREF(quality_changes_key);
    Py_DECREF(quality_changes_value);
    Py_DECREF(quality_key);
    Py_DECREF(quality_value);
    Py_DECREF(user_key);
    Py_DECREF(user_value);
    Py_DECREF(intent_key);
    Py_DECREF(intent_value);
    Py_DECREF(preferences_source);
    Py_DECREF(machine_stack_source);
    Py_DECREF(extruder_train_source);
    Py_DECREF(definition_changes_source);
    Py_DECREF(quality_changes_source);
    Py_DECREF(quality_source);
    Py_DECREF(user_source);
    Py_DECREF(upgrade_preferences);
    Py_DECREF(upgrade_stack);
    Py_DECREF(upgrade_instance_container);
    Py_DECREF(get_cfg_version);
    Py_DECREF(upgrade);

    PyObject* metadata = Py_BuildValue("{s:O,s:O}", "version_upgrade", version_upgrade, "sources", sources);
    Py_DECREF(version_upgrade);
    Py_DECREF(sources);
    return metadata;
}

PyObject* plugin_entry_register_version_upgrade_52_to_53(PyObject*, PyObject* args)
{
    PyObject* app = nullptr;
    if (!PyArg_ParseTuple(args, "O:plugin_entry_register_version_upgrade_52_to_53", &app))
    {
        return nullptr;
    }

    PyObject* upgrade = import_attr_with_fallback("VersionUpgrade52to53", "plugins.VersionUpgrade.VersionUpgrade52to53", "upgrade");
    if (upgrade == nullptr)
    {
        return nullptr;
    }

    PyObject* registered = PyDict_New();
    if (registered == nullptr || PyDict_SetItemString(registered, "version_upgrade", upgrade) != 0)
    {
        Py_DECREF(upgrade);
        Py_XDECREF(registered);
        return nullptr;
    }

    Py_DECREF(upgrade);
    return registered;
}

PyObject* plugin_entry_version_upgrade_53_to_54_metadata(PyObject*, PyObject*)
{
    PyObject* upgrade = import_attr_with_fallback("VersionUpgrade53to54", "plugins.VersionUpgrade.VersionUpgrade53to54", "upgrade");
    if (upgrade == nullptr)
    {
        return nullptr;
    }

    PyObject* upgrade_preferences = PyObject_GetAttrString(upgrade, "upgradePreferences");
    PyObject* upgrade_stack = upgrade_preferences != nullptr ? PyObject_GetAttrString(upgrade, "upgradeStack") : nullptr;
    PyObject* upgrade_instance_container = upgrade_stack != nullptr ? PyObject_GetAttrString(upgrade, "upgradeInstanceContainer") : nullptr;
    PyObject* get_cfg_version = upgrade_instance_container != nullptr ? PyObject_GetAttrString(upgrade, "getCfgVersion") : nullptr;
    if (upgrade_preferences == nullptr || upgrade_stack == nullptr || upgrade_instance_container == nullptr || get_cfg_version == nullptr)
    {
        Py_XDECREF(upgrade_preferences);
        Py_XDECREF(upgrade_stack);
        Py_XDECREF(upgrade_instance_container);
        Py_XDECREF(get_cfg_version);
        Py_DECREF(upgrade);
        return nullptr;
    }

    PyObject* version_upgrade = PyDict_New();
    PyObject* sources = PyDict_New();
    PyObject* preferences_key = Py_BuildValue("(si)", "preferences", 7000021);
    PyObject* preferences_value = Py_BuildValue("(siO)", "preferences", 7000022, upgrade_preferences);
    PyObject* machine_stack_key = Py_BuildValue("(si)", "machine_stack", 5000021);
    PyObject* machine_stack_value = Py_BuildValue("(siO)", "machine_stack", 5000022, upgrade_stack);
    PyObject* extruder_train_key = Py_BuildValue("(si)", "extruder_train", 5000021);
    PyObject* extruder_train_value = Py_BuildValue("(siO)", "extruder_train", 5000022, upgrade_stack);
    PyObject* definition_changes_key = Py_BuildValue("(si)", "definition_changes", 4000021);
    PyObject* definition_changes_value = Py_BuildValue("(siO)", "definition_changes", 4000022, upgrade_instance_container);
    PyObject* quality_changes_key = Py_BuildValue("(si)", "quality_changes", 4000021);
    PyObject* quality_changes_value = Py_BuildValue("(siO)", "quality_changes", 4000022, upgrade_instance_container);
    PyObject* quality_key = Py_BuildValue("(si)", "quality", 4000021);
    PyObject* quality_value = Py_BuildValue("(siO)", "quality", 4000022, upgrade_instance_container);
    PyObject* user_key = Py_BuildValue("(si)", "user", 4000021);
    PyObject* user_value = Py_BuildValue("(siO)", "user", 4000022, upgrade_instance_container);
    PyObject* intent_key = Py_BuildValue("(si)", "intent", 4000021);
    PyObject* intent_value = Py_BuildValue("(siO)", "intent", 4000022, upgrade_instance_container);
    PyObject* preferences_source = plugin_entry_build_source_metadata(get_cfg_version, {"."});
    PyObject* machine_stack_source = plugin_entry_build_source_metadata(get_cfg_version, {"./machine_instances"});
    PyObject* extruder_train_source = plugin_entry_build_source_metadata(get_cfg_version, {"./extruders"});
    PyObject* definition_changes_source = plugin_entry_build_source_metadata(get_cfg_version, {"./definition_changes"});
    PyObject* quality_changes_source = plugin_entry_build_source_metadata(get_cfg_version, {"./quality_changes"});
    PyObject* quality_source = plugin_entry_build_source_metadata(get_cfg_version, {"./quality"});
    PyObject* user_source = plugin_entry_build_source_metadata(get_cfg_version, {"./user"});
    if (version_upgrade == nullptr || sources == nullptr ||
        preferences_key == nullptr || preferences_value == nullptr ||
        machine_stack_key == nullptr || machine_stack_value == nullptr ||
        extruder_train_key == nullptr || extruder_train_value == nullptr ||
        definition_changes_key == nullptr || definition_changes_value == nullptr ||
        quality_changes_key == nullptr || quality_changes_value == nullptr ||
        quality_key == nullptr || quality_value == nullptr ||
        user_key == nullptr || user_value == nullptr ||
        intent_key == nullptr || intent_value == nullptr ||
        preferences_source == nullptr || machine_stack_source == nullptr || extruder_train_source == nullptr ||
        definition_changes_source == nullptr || quality_changes_source == nullptr || quality_source == nullptr ||
        user_source == nullptr ||
        PyDict_SetItem(version_upgrade, preferences_key, preferences_value) != 0 ||
        PyDict_SetItem(version_upgrade, machine_stack_key, machine_stack_value) != 0 ||
        PyDict_SetItem(version_upgrade, extruder_train_key, extruder_train_value) != 0 ||
        PyDict_SetItem(version_upgrade, definition_changes_key, definition_changes_value) != 0 ||
        PyDict_SetItem(version_upgrade, quality_changes_key, quality_changes_value) != 0 ||
        PyDict_SetItem(version_upgrade, quality_key, quality_value) != 0 ||
        PyDict_SetItem(version_upgrade, user_key, user_value) != 0 ||
        PyDict_SetItem(version_upgrade, intent_key, intent_value) != 0 ||
        PyDict_SetItemString(sources, "preferences", preferences_source) != 0 ||
        PyDict_SetItemString(sources, "machine_stack", machine_stack_source) != 0 ||
        PyDict_SetItemString(sources, "extruder_train", extruder_train_source) != 0 ||
        PyDict_SetItemString(sources, "definition_changes", definition_changes_source) != 0 ||
        PyDict_SetItemString(sources, "quality_changes", quality_changes_source) != 0 ||
        PyDict_SetItemString(sources, "quality", quality_source) != 0 ||
        PyDict_SetItemString(sources, "user", user_source) != 0)
    {
        Py_XDECREF(version_upgrade);
        Py_XDECREF(sources);
        Py_XDECREF(preferences_key);
        Py_XDECREF(preferences_value);
        Py_XDECREF(machine_stack_key);
        Py_XDECREF(machine_stack_value);
        Py_XDECREF(extruder_train_key);
        Py_XDECREF(extruder_train_value);
        Py_XDECREF(definition_changes_key);
        Py_XDECREF(definition_changes_value);
        Py_XDECREF(quality_changes_key);
        Py_XDECREF(quality_changes_value);
        Py_XDECREF(quality_key);
        Py_XDECREF(quality_value);
        Py_XDECREF(user_key);
        Py_XDECREF(user_value);
        Py_XDECREF(intent_key);
        Py_XDECREF(intent_value);
        Py_XDECREF(preferences_source);
        Py_XDECREF(machine_stack_source);
        Py_XDECREF(extruder_train_source);
        Py_XDECREF(definition_changes_source);
        Py_XDECREF(quality_changes_source);
        Py_XDECREF(quality_source);
        Py_XDECREF(user_source);
        Py_DECREF(upgrade_preferences);
        Py_DECREF(upgrade_stack);
        Py_DECREF(upgrade_instance_container);
        Py_DECREF(get_cfg_version);
        Py_DECREF(upgrade);
        return nullptr;
    }

    Py_DECREF(preferences_key);
    Py_DECREF(preferences_value);
    Py_DECREF(machine_stack_key);
    Py_DECREF(machine_stack_value);
    Py_DECREF(extruder_train_key);
    Py_DECREF(extruder_train_value);
    Py_DECREF(definition_changes_key);
    Py_DECREF(definition_changes_value);
    Py_DECREF(quality_changes_key);
    Py_DECREF(quality_changes_value);
    Py_DECREF(quality_key);
    Py_DECREF(quality_value);
    Py_DECREF(user_key);
    Py_DECREF(user_value);
    Py_DECREF(intent_key);
    Py_DECREF(intent_value);
    Py_DECREF(preferences_source);
    Py_DECREF(machine_stack_source);
    Py_DECREF(extruder_train_source);
    Py_DECREF(definition_changes_source);
    Py_DECREF(quality_changes_source);
    Py_DECREF(quality_source);
    Py_DECREF(user_source);
    Py_DECREF(upgrade_preferences);
    Py_DECREF(upgrade_stack);
    Py_DECREF(upgrade_instance_container);
    Py_DECREF(get_cfg_version);
    Py_DECREF(upgrade);

    PyObject* metadata = Py_BuildValue("{s:O,s:O}", "version_upgrade", version_upgrade, "sources", sources);
    Py_DECREF(version_upgrade);
    Py_DECREF(sources);
    return metadata;
}

PyObject* plugin_entry_register_version_upgrade_53_to_54(PyObject*, PyObject* args)
{
    PyObject* app = nullptr;
    if (!PyArg_ParseTuple(args, "O:plugin_entry_register_version_upgrade_53_to_54", &app))
    {
        return nullptr;
    }

    PyObject* upgrade = import_attr_with_fallback("VersionUpgrade53to54", "plugins.VersionUpgrade.VersionUpgrade53to54", "upgrade");
    if (upgrade == nullptr)
    {
        return nullptr;
    }

    PyObject* registered = PyDict_New();
    if (registered == nullptr || PyDict_SetItemString(registered, "version_upgrade", upgrade) != 0)
    {
        Py_DECREF(upgrade);
        Py_XDECREF(registered);
        return nullptr;
    }

    Py_DECREF(upgrade);
    return registered;
}

PyObject* plugin_entry_version_upgrade_54_to_55_metadata(PyObject*, PyObject*)
{
    PyObject* upgrade = import_attr_with_fallback("VersionUpgrade54to55", "plugins.VersionUpgrade.VersionUpgrade54to55", "upgrade");
    if (upgrade == nullptr)
    {
        return nullptr;
    }

    PyObject* upgrade_stack = PyObject_GetAttrString(upgrade, "upgradeStack");
    PyObject* get_cfg_version = upgrade_stack != nullptr ? PyObject_GetAttrString(upgrade, "getCfgVersion") : nullptr;
    if (upgrade_stack == nullptr || get_cfg_version == nullptr)
    {
        Py_XDECREF(upgrade_stack);
        Py_XDECREF(get_cfg_version);
        Py_DECREF(upgrade);
        return nullptr;
    }

    PyObject* version_upgrade = PyDict_New();
    PyObject* sources = PyDict_New();
    PyObject* machine_stack_key = Py_BuildValue("(si)", "machine_stack", 5000022);
    PyObject* machine_stack_value = Py_BuildValue("(siO)", "machine_stack", 6000022, upgrade_stack);
    PyObject* extruder_train_key = Py_BuildValue("(si)", "extruder_train", 5000022);
    PyObject* extruder_train_value = Py_BuildValue("(siO)", "extruder_train", 6000022, upgrade_stack);
    PyObject* machine_stack_source = plugin_entry_build_source_metadata(get_cfg_version, {"./machine_instances"});
    PyObject* extruder_train_source = plugin_entry_build_source_metadata(get_cfg_version, {"./extruders"});
    if (version_upgrade == nullptr || sources == nullptr ||
        machine_stack_key == nullptr || machine_stack_value == nullptr ||
        extruder_train_key == nullptr || extruder_train_value == nullptr ||
        machine_stack_source == nullptr || extruder_train_source == nullptr ||
        PyDict_SetItem(version_upgrade, machine_stack_key, machine_stack_value) != 0 ||
        PyDict_SetItem(version_upgrade, extruder_train_key, extruder_train_value) != 0 ||
        PyDict_SetItemString(sources, "machine_stack", machine_stack_source) != 0 ||
        PyDict_SetItemString(sources, "extruder_train", extruder_train_source) != 0)
    {
        Py_XDECREF(version_upgrade);
        Py_XDECREF(sources);
        Py_XDECREF(machine_stack_key);
        Py_XDECREF(machine_stack_value);
        Py_XDECREF(extruder_train_key);
        Py_XDECREF(extruder_train_value);
        Py_XDECREF(machine_stack_source);
        Py_XDECREF(extruder_train_source);
        Py_DECREF(upgrade_stack);
        Py_DECREF(get_cfg_version);
        Py_DECREF(upgrade);
        return nullptr;
    }

    Py_DECREF(machine_stack_key);
    Py_DECREF(machine_stack_value);
    Py_DECREF(extruder_train_key);
    Py_DECREF(extruder_train_value);
    Py_DECREF(machine_stack_source);
    Py_DECREF(extruder_train_source);
    Py_DECREF(upgrade_stack);
    Py_DECREF(get_cfg_version);
    Py_DECREF(upgrade);

    PyObject* metadata = Py_BuildValue("{s:O,s:O}", "version_upgrade", version_upgrade, "sources", sources);
    Py_DECREF(version_upgrade);
    Py_DECREF(sources);
    return metadata;
}

PyObject* plugin_entry_register_version_upgrade_54_to_55(PyObject*, PyObject* args)
{
    PyObject* app = nullptr;
    if (!PyArg_ParseTuple(args, "O:plugin_entry_register_version_upgrade_54_to_55", &app))
    {
        return nullptr;
    }

    PyObject* upgrade = import_attr_with_fallback("VersionUpgrade54to55", "plugins.VersionUpgrade.VersionUpgrade54to55", "upgrade");
    if (upgrade == nullptr)
    {
        return nullptr;
    }

    PyObject* registered = PyDict_New();
    if (registered == nullptr || PyDict_SetItemString(registered, "version_upgrade", upgrade) != 0)
    {
        Py_DECREF(upgrade);
        Py_XDECREF(registered);
        return nullptr;
    }

    Py_DECREF(upgrade);
    return registered;
}

PyObject* plugin_entry_version_upgrade_56_to_57_metadata(PyObject*, PyObject*)
{
    PyObject* upgrade = import_attr_with_fallback("VersionUpgrade56to57", "plugins.VersionUpgrade.VersionUpgrade56to57", "upgrade");
    if (upgrade == nullptr)
    {
        return nullptr;
    }

    PyObject* upgrade_preferences = PyObject_GetAttrString(upgrade, "upgradePreferences");
    PyObject* upgrade_stack = upgrade_preferences != nullptr ? PyObject_GetAttrString(upgrade, "upgradeStack") : nullptr;
    PyObject* upgrade_instance_container = upgrade_stack != nullptr ? PyObject_GetAttrString(upgrade, "upgradeInstanceContainer") : nullptr;
    PyObject* get_cfg_version = upgrade_instance_container != nullptr ? PyObject_GetAttrString(upgrade, "getCfgVersion") : nullptr;
    if (upgrade_preferences == nullptr || upgrade_stack == nullptr || upgrade_instance_container == nullptr || get_cfg_version == nullptr)
    {
        Py_XDECREF(upgrade_preferences);
        Py_XDECREF(upgrade_stack);
        Py_XDECREF(upgrade_instance_container);
        Py_XDECREF(get_cfg_version);
        Py_DECREF(upgrade);
        return nullptr;
    }

    PyObject* version_upgrade = PyDict_New();
    PyObject* sources = PyDict_New();
    PyObject* preferences_key = Py_BuildValue("(si)", "preferences", 7000022);
    PyObject* preferences_value = Py_BuildValue("(siO)", "preferences", 7000023, upgrade_preferences);
    PyObject* machine_stack_key = Py_BuildValue("(si)", "machine_stack", 6000022);
    PyObject* machine_stack_value = Py_BuildValue("(siO)", "machine_stack", 6000023, upgrade_stack);
    PyObject* extruder_train_key = Py_BuildValue("(si)", "extruder_train", 6000022);
    PyObject* extruder_train_value = Py_BuildValue("(siO)", "extruder_train", 6000023, upgrade_stack);
    PyObject* definition_changes_key = Py_BuildValue("(si)", "definition_changes", 4000022);
    PyObject* definition_changes_value = Py_BuildValue("(siO)", "definition_changes", 4000023, upgrade_instance_container);
    PyObject* quality_changes_key = Py_BuildValue("(si)", "quality_changes", 4000022);
    PyObject* quality_changes_value = Py_BuildValue("(siO)", "quality_changes", 4000023, upgrade_instance_container);
    PyObject* quality_key = Py_BuildValue("(si)", "quality", 4000022);
    PyObject* quality_value = Py_BuildValue("(siO)", "quality", 4000023, upgrade_instance_container);
    PyObject* user_key = Py_BuildValue("(si)", "user", 4000022);
    PyObject* user_value = Py_BuildValue("(siO)", "user", 4000023, upgrade_instance_container);
    PyObject* intent_key = Py_BuildValue("(si)", "intent", 4000022);
    PyObject* intent_value = Py_BuildValue("(siO)", "intent", 4000023, upgrade_instance_container);
    PyObject* preferences_source = plugin_entry_build_source_metadata(get_cfg_version, {"."});
    PyObject* machine_stack_source = plugin_entry_build_source_metadata(get_cfg_version, {"./machine_instances"});
    PyObject* extruder_train_source = plugin_entry_build_source_metadata(get_cfg_version, {"./extruders"});
    PyObject* definition_changes_source = plugin_entry_build_source_metadata(get_cfg_version, {"./definition_changes"});
    PyObject* quality_changes_source = plugin_entry_build_source_metadata(get_cfg_version, {"./quality_changes"});
    PyObject* quality_source = plugin_entry_build_source_metadata(get_cfg_version, {"./quality"});
    PyObject* user_source = plugin_entry_build_source_metadata(get_cfg_version, {"./user"});
    if (version_upgrade == nullptr || sources == nullptr ||
        preferences_key == nullptr || preferences_value == nullptr ||
        machine_stack_key == nullptr || machine_stack_value == nullptr ||
        extruder_train_key == nullptr || extruder_train_value == nullptr ||
        definition_changes_key == nullptr || definition_changes_value == nullptr ||
        quality_changes_key == nullptr || quality_changes_value == nullptr ||
        quality_key == nullptr || quality_value == nullptr ||
        user_key == nullptr || user_value == nullptr ||
        intent_key == nullptr || intent_value == nullptr ||
        preferences_source == nullptr || machine_stack_source == nullptr || extruder_train_source == nullptr ||
        definition_changes_source == nullptr || quality_changes_source == nullptr || quality_source == nullptr ||
        user_source == nullptr ||
        PyDict_SetItem(version_upgrade, preferences_key, preferences_value) != 0 ||
        PyDict_SetItem(version_upgrade, machine_stack_key, machine_stack_value) != 0 ||
        PyDict_SetItem(version_upgrade, extruder_train_key, extruder_train_value) != 0 ||
        PyDict_SetItem(version_upgrade, definition_changes_key, definition_changes_value) != 0 ||
        PyDict_SetItem(version_upgrade, quality_changes_key, quality_changes_value) != 0 ||
        PyDict_SetItem(version_upgrade, quality_key, quality_value) != 0 ||
        PyDict_SetItem(version_upgrade, user_key, user_value) != 0 ||
        PyDict_SetItem(version_upgrade, intent_key, intent_value) != 0 ||
        PyDict_SetItemString(sources, "preferences", preferences_source) != 0 ||
        PyDict_SetItemString(sources, "machine_stack", machine_stack_source) != 0 ||
        PyDict_SetItemString(sources, "extruder_train", extruder_train_source) != 0 ||
        PyDict_SetItemString(sources, "definition_changes", definition_changes_source) != 0 ||
        PyDict_SetItemString(sources, "quality_changes", quality_changes_source) != 0 ||
        PyDict_SetItemString(sources, "quality", quality_source) != 0 ||
        PyDict_SetItemString(sources, "user", user_source) != 0)
    {
        Py_XDECREF(version_upgrade);
        Py_XDECREF(sources);
        Py_XDECREF(preferences_key);
        Py_XDECREF(preferences_value);
        Py_XDECREF(machine_stack_key);
        Py_XDECREF(machine_stack_value);
        Py_XDECREF(extruder_train_key);
        Py_XDECREF(extruder_train_value);
        Py_XDECREF(definition_changes_key);
        Py_XDECREF(definition_changes_value);
        Py_XDECREF(quality_changes_key);
        Py_XDECREF(quality_changes_value);
        Py_XDECREF(quality_key);
        Py_XDECREF(quality_value);
        Py_XDECREF(user_key);
        Py_XDECREF(user_value);
        Py_XDECREF(intent_key);
        Py_XDECREF(intent_value);
        Py_XDECREF(preferences_source);
        Py_XDECREF(machine_stack_source);
        Py_XDECREF(extruder_train_source);
        Py_XDECREF(definition_changes_source);
        Py_XDECREF(quality_changes_source);
        Py_XDECREF(quality_source);
        Py_XDECREF(user_source);
        Py_DECREF(upgrade_preferences);
        Py_DECREF(upgrade_stack);
        Py_DECREF(upgrade_instance_container);
        Py_DECREF(get_cfg_version);
        Py_DECREF(upgrade);
        return nullptr;
    }

    Py_DECREF(preferences_key);
    Py_DECREF(preferences_value);
    Py_DECREF(machine_stack_key);
    Py_DECREF(machine_stack_value);
    Py_DECREF(extruder_train_key);
    Py_DECREF(extruder_train_value);
    Py_DECREF(definition_changes_key);
    Py_DECREF(definition_changes_value);
    Py_DECREF(quality_changes_key);
    Py_DECREF(quality_changes_value);
    Py_DECREF(quality_key);
    Py_DECREF(quality_value);
    Py_DECREF(user_key);
    Py_DECREF(user_value);
    Py_DECREF(intent_key);
    Py_DECREF(intent_value);
    Py_DECREF(preferences_source);
    Py_DECREF(machine_stack_source);
    Py_DECREF(extruder_train_source);
    Py_DECREF(definition_changes_source);
    Py_DECREF(quality_changes_source);
    Py_DECREF(quality_source);
    Py_DECREF(user_source);
    Py_DECREF(upgrade_preferences);
    Py_DECREF(upgrade_stack);
    Py_DECREF(upgrade_instance_container);
    Py_DECREF(get_cfg_version);
    Py_DECREF(upgrade);

    PyObject* metadata = Py_BuildValue("{s:O,s:O}", "version_upgrade", version_upgrade, "sources", sources);
    Py_DECREF(version_upgrade);
    Py_DECREF(sources);
    return metadata;
}

PyObject* plugin_entry_register_version_upgrade_56_to_57(PyObject*, PyObject* args)
{
    PyObject* app = nullptr;
    if (!PyArg_ParseTuple(args, "O:plugin_entry_register_version_upgrade_56_to_57", &app))
    {
        return nullptr;
    }

    PyObject* upgrade = import_attr_with_fallback("VersionUpgrade56to57", "plugins.VersionUpgrade.VersionUpgrade56to57", "upgrade");
    if (upgrade == nullptr)
    {
        return nullptr;
    }

    PyObject* registered = PyDict_New();
    if (registered == nullptr || PyDict_SetItemString(registered, "version_upgrade", upgrade) != 0)
    {
        Py_DECREF(upgrade);
        Py_XDECREF(registered);
        return nullptr;
    }

    Py_DECREF(upgrade);
    return registered;
}

PyObject* plugin_entry_version_upgrade_58_to_59_metadata(PyObject*, PyObject*)
{
    PyObject* upgrade = import_attr_with_fallback("VersionUpgrade58to59", "plugins.VersionUpgrade.VersionUpgrade58to59", "upgrade");
    if (upgrade == nullptr)
    {
        return nullptr;
    }

    PyObject* upgrade_preferences = PyObject_GetAttrString(upgrade, "upgradePreferences");
    PyObject* upgrade_stack = upgrade_preferences != nullptr ? PyObject_GetAttrString(upgrade, "upgradeStack") : nullptr;
    PyObject* upgrade_instance_container = upgrade_stack != nullptr ? PyObject_GetAttrString(upgrade, "upgradeInstanceContainer") : nullptr;
    PyObject* get_cfg_version = upgrade_instance_container != nullptr ? PyObject_GetAttrString(upgrade, "getCfgVersion") : nullptr;
    if (upgrade_preferences == nullptr || upgrade_stack == nullptr || upgrade_instance_container == nullptr || get_cfg_version == nullptr)
    {
        Py_XDECREF(upgrade_preferences);
        Py_XDECREF(upgrade_stack);
        Py_XDECREF(upgrade_instance_container);
        Py_XDECREF(get_cfg_version);
        Py_DECREF(upgrade);
        return nullptr;
    }

    PyObject* version_upgrade = PyDict_New();
    PyObject* sources = PyDict_New();
    PyObject* preferences_key = Py_BuildValue("(si)", "preferences", 7000023);
    PyObject* preferences_value = Py_BuildValue("(siO)", "preferences", 7000024, upgrade_preferences);
    PyObject* machine_stack_key = Py_BuildValue("(si)", "machine_stack", 6000023);
    PyObject* machine_stack_value = Py_BuildValue("(siO)", "machine_stack", 6000024, upgrade_stack);
    PyObject* extruder_train_key = Py_BuildValue("(si)", "extruder_train", 6000023);
    PyObject* extruder_train_value = Py_BuildValue("(siO)", "extruder_train", 6000024, upgrade_stack);
    PyObject* definition_changes_key = Py_BuildValue("(si)", "definition_changes", 4000023);
    PyObject* definition_changes_value = Py_BuildValue("(siO)", "definition_changes", 4000024, upgrade_instance_container);
    PyObject* quality_changes_key = Py_BuildValue("(si)", "quality_changes", 4000023);
    PyObject* quality_changes_value = Py_BuildValue("(siO)", "quality_changes", 4000024, upgrade_instance_container);
    PyObject* quality_key = Py_BuildValue("(si)", "quality", 4000023);
    PyObject* quality_value = Py_BuildValue("(siO)", "quality", 4000024, upgrade_instance_container);
    PyObject* user_key = Py_BuildValue("(si)", "user", 4000023);
    PyObject* user_value = Py_BuildValue("(siO)", "user", 4000024, upgrade_instance_container);
    PyObject* intent_key = Py_BuildValue("(si)", "intent", 4000023);
    PyObject* intent_value = Py_BuildValue("(siO)", "intent", 4000024, upgrade_instance_container);
    PyObject* preferences_source = plugin_entry_build_source_metadata(get_cfg_version, {"."});
    PyObject* machine_stack_source = plugin_entry_build_source_metadata(get_cfg_version, {"./machine_instances"});
    PyObject* extruder_train_source = plugin_entry_build_source_metadata(get_cfg_version, {"./extruders"});
    PyObject* definition_changes_source = plugin_entry_build_source_metadata(get_cfg_version, {"./definition_changes"});
    PyObject* quality_changes_source = plugin_entry_build_source_metadata(get_cfg_version, {"./quality_changes"});
    PyObject* quality_source = plugin_entry_build_source_metadata(get_cfg_version, {"./quality"});
    PyObject* user_source = plugin_entry_build_source_metadata(get_cfg_version, {"./user"});
    if (version_upgrade == nullptr || sources == nullptr ||
        preferences_key == nullptr || preferences_value == nullptr ||
        machine_stack_key == nullptr || machine_stack_value == nullptr ||
        extruder_train_key == nullptr || extruder_train_value == nullptr ||
        definition_changes_key == nullptr || definition_changes_value == nullptr ||
        quality_changes_key == nullptr || quality_changes_value == nullptr ||
        quality_key == nullptr || quality_value == nullptr ||
        user_key == nullptr || user_value == nullptr ||
        intent_key == nullptr || intent_value == nullptr ||
        preferences_source == nullptr || machine_stack_source == nullptr || extruder_train_source == nullptr ||
        definition_changes_source == nullptr || quality_changes_source == nullptr || quality_source == nullptr ||
        user_source == nullptr ||
        PyDict_SetItem(version_upgrade, preferences_key, preferences_value) != 0 ||
        PyDict_SetItem(version_upgrade, machine_stack_key, machine_stack_value) != 0 ||
        PyDict_SetItem(version_upgrade, extruder_train_key, extruder_train_value) != 0 ||
        PyDict_SetItem(version_upgrade, definition_changes_key, definition_changes_value) != 0 ||
        PyDict_SetItem(version_upgrade, quality_changes_key, quality_changes_value) != 0 ||
        PyDict_SetItem(version_upgrade, quality_key, quality_value) != 0 ||
        PyDict_SetItem(version_upgrade, user_key, user_value) != 0 ||
        PyDict_SetItem(version_upgrade, intent_key, intent_value) != 0 ||
        PyDict_SetItemString(sources, "preferences", preferences_source) != 0 ||
        PyDict_SetItemString(sources, "machine_stack", machine_stack_source) != 0 ||
        PyDict_SetItemString(sources, "extruder_train", extruder_train_source) != 0 ||
        PyDict_SetItemString(sources, "definition_changes", definition_changes_source) != 0 ||
        PyDict_SetItemString(sources, "quality_changes", quality_changes_source) != 0 ||
        PyDict_SetItemString(sources, "quality", quality_source) != 0 ||
        PyDict_SetItemString(sources, "user", user_source) != 0)
    {
        Py_XDECREF(version_upgrade);
        Py_XDECREF(sources);
        Py_XDECREF(preferences_key);
        Py_XDECREF(preferences_value);
        Py_XDECREF(machine_stack_key);
        Py_XDECREF(machine_stack_value);
        Py_XDECREF(extruder_train_key);
        Py_XDECREF(extruder_train_value);
        Py_XDECREF(definition_changes_key);
        Py_XDECREF(definition_changes_value);
        Py_XDECREF(quality_changes_key);
        Py_XDECREF(quality_changes_value);
        Py_XDECREF(quality_key);
        Py_XDECREF(quality_value);
        Py_XDECREF(user_key);
        Py_XDECREF(user_value);
        Py_XDECREF(intent_key);
        Py_XDECREF(intent_value);
        Py_XDECREF(preferences_source);
        Py_XDECREF(machine_stack_source);
        Py_XDECREF(extruder_train_source);
        Py_XDECREF(definition_changes_source);
        Py_XDECREF(quality_changes_source);
        Py_XDECREF(quality_source);
        Py_XDECREF(user_source);
        Py_DECREF(upgrade_preferences);
        Py_DECREF(upgrade_stack);
        Py_DECREF(upgrade_instance_container);
        Py_DECREF(get_cfg_version);
        Py_DECREF(upgrade);
        return nullptr;
    }

    Py_DECREF(preferences_key);
    Py_DECREF(preferences_value);
    Py_DECREF(machine_stack_key);
    Py_DECREF(machine_stack_value);
    Py_DECREF(extruder_train_key);
    Py_DECREF(extruder_train_value);
    Py_DECREF(definition_changes_key);
    Py_DECREF(definition_changes_value);
    Py_DECREF(quality_changes_key);
    Py_DECREF(quality_changes_value);
    Py_DECREF(quality_key);
    Py_DECREF(quality_value);
    Py_DECREF(user_key);
    Py_DECREF(user_value);
    Py_DECREF(intent_key);
    Py_DECREF(intent_value);
    Py_DECREF(preferences_source);
    Py_DECREF(machine_stack_source);
    Py_DECREF(extruder_train_source);
    Py_DECREF(definition_changes_source);
    Py_DECREF(quality_changes_source);
    Py_DECREF(quality_source);
    Py_DECREF(user_source);
    Py_DECREF(upgrade_preferences);
    Py_DECREF(upgrade_stack);
    Py_DECREF(upgrade_instance_container);
    Py_DECREF(get_cfg_version);
    Py_DECREF(upgrade);

    PyObject* metadata = Py_BuildValue("{s:O,s:O}", "version_upgrade", version_upgrade, "sources", sources);
    Py_DECREF(version_upgrade);
    Py_DECREF(sources);
    return metadata;
}

PyObject* plugin_entry_register_version_upgrade_58_to_59(PyObject*, PyObject* args)
{
    PyObject* app = nullptr;
    if (!PyArg_ParseTuple(args, "O:plugin_entry_register_version_upgrade_58_to_59", &app))
    {
        return nullptr;
    }

    PyObject* upgrade = import_attr_with_fallback("VersionUpgrade58to59", "plugins.VersionUpgrade.VersionUpgrade58to59", "upgrade");
    if (upgrade == nullptr)
    {
        return nullptr;
    }

    PyObject* registered = PyDict_New();
    if (registered == nullptr || PyDict_SetItemString(registered, "version_upgrade", upgrade) != 0)
    {
        Py_DECREF(upgrade);
        Py_XDECREF(registered);
        return nullptr;
    }

    Py_DECREF(upgrade);
    return registered;
}

PyObject* plugin_entry_version_upgrade_59_to_510_metadata(PyObject*, PyObject*)
{
    PyObject* upgrade = import_attr_with_fallback("VersionUpgrade59to510", "plugins.VersionUpgrade.VersionUpgrade59to510", "upgrade");
    if (upgrade == nullptr)
    {
        return nullptr;
    }

    PyObject* upgrade_preferences = PyObject_GetAttrString(upgrade, "upgradePreferences");
    PyObject* upgrade_stack = upgrade_preferences != nullptr ? PyObject_GetAttrString(upgrade, "upgradeStack") : nullptr;
    PyObject* upgrade_instance_container = upgrade_stack != nullptr ? PyObject_GetAttrString(upgrade, "upgradeInstanceContainer") : nullptr;
    PyObject* get_cfg_version = upgrade_instance_container != nullptr ? PyObject_GetAttrString(upgrade, "getCfgVersion") : nullptr;
    if (upgrade_preferences == nullptr || upgrade_stack == nullptr || upgrade_instance_container == nullptr || get_cfg_version == nullptr)
    {
        Py_XDECREF(upgrade_preferences);
        Py_XDECREF(upgrade_stack);
        Py_XDECREF(upgrade_instance_container);
        Py_XDECREF(get_cfg_version);
        Py_DECREF(upgrade);
        return nullptr;
    }

    PyObject* version_upgrade = PyDict_New();
    PyObject* sources = PyDict_New();
    PyObject* preferences_key = Py_BuildValue("(si)", "preferences", 7000024);
    PyObject* preferences_value = Py_BuildValue("(siO)", "preferences", 7000025, upgrade_preferences);
    PyObject* machine_stack_key = Py_BuildValue("(si)", "machine_stack", 6000024);
    PyObject* machine_stack_value = Py_BuildValue("(siO)", "machine_stack", 6000025, upgrade_stack);
    PyObject* extruder_train_key = Py_BuildValue("(si)", "extruder_train", 6000024);
    PyObject* extruder_train_value = Py_BuildValue("(siO)", "extruder_train", 6000025, upgrade_stack);
    PyObject* definition_changes_key = Py_BuildValue("(si)", "definition_changes", 4000024);
    PyObject* definition_changes_value = Py_BuildValue("(siO)", "definition_changes", 4000025, upgrade_instance_container);
    PyObject* quality_changes_key = Py_BuildValue("(si)", "quality_changes", 4000024);
    PyObject* quality_changes_value = Py_BuildValue("(siO)", "quality_changes", 4000025, upgrade_instance_container);
    PyObject* quality_key = Py_BuildValue("(si)", "quality", 4000024);
    PyObject* quality_value = Py_BuildValue("(siO)", "quality", 4000025, upgrade_instance_container);
    PyObject* user_key = Py_BuildValue("(si)", "user", 4000024);
    PyObject* user_value = Py_BuildValue("(siO)", "user", 4000025, upgrade_instance_container);
    PyObject* intent_key = Py_BuildValue("(si)", "intent", 4000024);
    PyObject* intent_value = Py_BuildValue("(siO)", "intent", 4000025, upgrade_instance_container);
    PyObject* preferences_source = plugin_entry_build_source_metadata(get_cfg_version, {"."});
    PyObject* machine_stack_source = plugin_entry_build_source_metadata(get_cfg_version, {"./machine_instances"});
    PyObject* extruder_train_source = plugin_entry_build_source_metadata(get_cfg_version, {"./extruders"});
    PyObject* definition_changes_source = plugin_entry_build_source_metadata(get_cfg_version, {"./definition_changes"});
    PyObject* quality_changes_source = plugin_entry_build_source_metadata(get_cfg_version, {"./quality_changes"});
    PyObject* quality_source = plugin_entry_build_source_metadata(get_cfg_version, {"./quality"});
    PyObject* user_source = plugin_entry_build_source_metadata(get_cfg_version, {"./user"});
    if (version_upgrade == nullptr || sources == nullptr ||
        preferences_key == nullptr || preferences_value == nullptr ||
        machine_stack_key == nullptr || machine_stack_value == nullptr ||
        extruder_train_key == nullptr || extruder_train_value == nullptr ||
        definition_changes_key == nullptr || definition_changes_value == nullptr ||
        quality_changes_key == nullptr || quality_changes_value == nullptr ||
        quality_key == nullptr || quality_value == nullptr ||
        user_key == nullptr || user_value == nullptr ||
        intent_key == nullptr || intent_value == nullptr ||
        preferences_source == nullptr || machine_stack_source == nullptr || extruder_train_source == nullptr ||
        definition_changes_source == nullptr || quality_changes_source == nullptr || quality_source == nullptr ||
        user_source == nullptr ||
        PyDict_SetItem(version_upgrade, preferences_key, preferences_value) != 0 ||
        PyDict_SetItem(version_upgrade, machine_stack_key, machine_stack_value) != 0 ||
        PyDict_SetItem(version_upgrade, extruder_train_key, extruder_train_value) != 0 ||
        PyDict_SetItem(version_upgrade, definition_changes_key, definition_changes_value) != 0 ||
        PyDict_SetItem(version_upgrade, quality_changes_key, quality_changes_value) != 0 ||
        PyDict_SetItem(version_upgrade, quality_key, quality_value) != 0 ||
        PyDict_SetItem(version_upgrade, user_key, user_value) != 0 ||
        PyDict_SetItem(version_upgrade, intent_key, intent_value) != 0 ||
        PyDict_SetItemString(sources, "preferences", preferences_source) != 0 ||
        PyDict_SetItemString(sources, "machine_stack", machine_stack_source) != 0 ||
        PyDict_SetItemString(sources, "extruder_train", extruder_train_source) != 0 ||
        PyDict_SetItemString(sources, "definition_changes", definition_changes_source) != 0 ||
        PyDict_SetItemString(sources, "quality_changes", quality_changes_source) != 0 ||
        PyDict_SetItemString(sources, "quality", quality_source) != 0 ||
        PyDict_SetItemString(sources, "user", user_source) != 0)
    {
        Py_XDECREF(version_upgrade);
        Py_XDECREF(sources);
        Py_XDECREF(preferences_key);
        Py_XDECREF(preferences_value);
        Py_XDECREF(machine_stack_key);
        Py_XDECREF(machine_stack_value);
        Py_XDECREF(extruder_train_key);
        Py_XDECREF(extruder_train_value);
        Py_XDECREF(definition_changes_key);
        Py_XDECREF(definition_changes_value);
        Py_XDECREF(quality_changes_key);
        Py_XDECREF(quality_changes_value);
        Py_XDECREF(quality_key);
        Py_XDECREF(quality_value);
        Py_XDECREF(user_key);
        Py_XDECREF(user_value);
        Py_XDECREF(intent_key);
        Py_XDECREF(intent_value);
        Py_XDECREF(preferences_source);
        Py_XDECREF(machine_stack_source);
        Py_XDECREF(extruder_train_source);
        Py_XDECREF(definition_changes_source);
        Py_XDECREF(quality_changes_source);
        Py_XDECREF(quality_source);
        Py_XDECREF(user_source);
        Py_DECREF(upgrade_preferences);
        Py_DECREF(upgrade_stack);
        Py_DECREF(upgrade_instance_container);
        Py_DECREF(get_cfg_version);
        Py_DECREF(upgrade);
        return nullptr;
    }

    Py_DECREF(preferences_key);
    Py_DECREF(preferences_value);
    Py_DECREF(machine_stack_key);
    Py_DECREF(machine_stack_value);
    Py_DECREF(extruder_train_key);
    Py_DECREF(extruder_train_value);
    Py_DECREF(definition_changes_key);
    Py_DECREF(definition_changes_value);
    Py_DECREF(quality_changes_key);
    Py_DECREF(quality_changes_value);
    Py_DECREF(quality_key);
    Py_DECREF(quality_value);
    Py_DECREF(user_key);
    Py_DECREF(user_value);
    Py_DECREF(intent_key);
    Py_DECREF(intent_value);
    Py_DECREF(preferences_source);
    Py_DECREF(machine_stack_source);
    Py_DECREF(extruder_train_source);
    Py_DECREF(definition_changes_source);
    Py_DECREF(quality_changes_source);
    Py_DECREF(quality_source);
    Py_DECREF(user_source);
    Py_DECREF(upgrade_preferences);
    Py_DECREF(upgrade_stack);
    Py_DECREF(upgrade_instance_container);
    Py_DECREF(get_cfg_version);
    Py_DECREF(upgrade);

    PyObject* metadata = Py_BuildValue("{s:O,s:O}", "version_upgrade", version_upgrade, "sources", sources);
    Py_DECREF(version_upgrade);
    Py_DECREF(sources);
    return metadata;
}

PyObject* plugin_entry_register_version_upgrade_59_to_510(PyObject*, PyObject* args)
{
    PyObject* app = nullptr;
    if (!PyArg_ParseTuple(args, "O:plugin_entry_register_version_upgrade_59_to_510", &app))
    {
        return nullptr;
    }

    PyObject* upgrade = import_attr_with_fallback("VersionUpgrade59to510", "plugins.VersionUpgrade.VersionUpgrade59to510", "upgrade");
    if (upgrade == nullptr)
    {
        return nullptr;
    }

    PyObject* registered = PyDict_New();
    if (registered == nullptr || PyDict_SetItemString(registered, "version_upgrade", upgrade) != 0)
    {
        Py_DECREF(upgrade);
        Py_XDECREF(registered);
        return nullptr;
    }

    Py_DECREF(upgrade);
    return registered;
}

PyObject* plugin_entry_version_upgrade_511_to_512_metadata(PyObject*, PyObject*)
{
    PyObject* upgrade = import_attr_with_fallback("VersionUpgrade511to512", "plugins.VersionUpgrade.VersionUpgrade511to512", "upgrade");
    if (upgrade == nullptr)
    {
        return nullptr;
    }

    PyObject* upgrade_preferences = PyObject_GetAttrString(upgrade, "upgradePreferences");
    PyObject* upgrade_stack = upgrade_preferences != nullptr ? PyObject_GetAttrString(upgrade, "upgradeStack") : nullptr;
    PyObject* upgrade_instance_container = upgrade_stack != nullptr ? PyObject_GetAttrString(upgrade, "upgradeInstanceContainer") : nullptr;
    PyObject* get_cfg_version = upgrade_instance_container != nullptr ? PyObject_GetAttrString(upgrade, "getCfgVersion") : nullptr;
    if (upgrade_preferences == nullptr || upgrade_stack == nullptr || upgrade_instance_container == nullptr || get_cfg_version == nullptr)
    {
        Py_XDECREF(upgrade_preferences);
        Py_XDECREF(upgrade_stack);
        Py_XDECREF(upgrade_instance_container);
        Py_XDECREF(get_cfg_version);
        Py_DECREF(upgrade);
        return nullptr;
    }

    PyObject* version_upgrade = PyDict_New();
    PyObject* sources = PyDict_New();
    PyObject* preferences_key = Py_BuildValue("(si)", "preferences", 7000025);
    PyObject* preferences_value = Py_BuildValue("(siO)", "preferences", 7000026, upgrade_preferences);
    PyObject* machine_stack_key = Py_BuildValue("(si)", "machine_stack", 6000025);
    PyObject* machine_stack_value = Py_BuildValue("(siO)", "machine_stack", 6000026, upgrade_stack);
    PyObject* extruder_train_key = Py_BuildValue("(si)", "extruder_train", 6000025);
    PyObject* extruder_train_value = Py_BuildValue("(siO)", "extruder_train", 6000026, upgrade_stack);
    PyObject* definition_changes_key = Py_BuildValue("(si)", "definition_changes", 4000025);
    PyObject* definition_changes_value = Py_BuildValue("(siO)", "definition_changes", 4000026, upgrade_instance_container);
    PyObject* quality_changes_key = Py_BuildValue("(si)", "quality_changes", 4000025);
    PyObject* quality_changes_value = Py_BuildValue("(siO)", "quality_changes", 4000026, upgrade_instance_container);
    PyObject* quality_key = Py_BuildValue("(si)", "quality", 4000025);
    PyObject* quality_value = Py_BuildValue("(siO)", "quality", 4000026, upgrade_instance_container);
    PyObject* user_key = Py_BuildValue("(si)", "user", 4000025);
    PyObject* user_value = Py_BuildValue("(siO)", "user", 4000026, upgrade_instance_container);
    PyObject* intent_key = Py_BuildValue("(si)", "intent", 4000025);
    PyObject* intent_value = Py_BuildValue("(siO)", "intent", 4000026, upgrade_instance_container);
    PyObject* preferences_source = plugin_entry_build_source_metadata(get_cfg_version, {"."});
    PyObject* machine_stack_source = plugin_entry_build_source_metadata(get_cfg_version, {"./machine_instances"});
    PyObject* extruder_train_source = plugin_entry_build_source_metadata(get_cfg_version, {"./extruders"});
    PyObject* definition_changes_source = plugin_entry_build_source_metadata(get_cfg_version, {"./definition_changes"});
    PyObject* quality_changes_source = plugin_entry_build_source_metadata(get_cfg_version, {"./quality_changes"});
    PyObject* quality_source = plugin_entry_build_source_metadata(get_cfg_version, {"./quality"});
    PyObject* user_source = plugin_entry_build_source_metadata(get_cfg_version, {"./user"});
    if (version_upgrade == nullptr || sources == nullptr ||
        preferences_key == nullptr || preferences_value == nullptr ||
        machine_stack_key == nullptr || machine_stack_value == nullptr ||
        extruder_train_key == nullptr || extruder_train_value == nullptr ||
        definition_changes_key == nullptr || definition_changes_value == nullptr ||
        quality_changes_key == nullptr || quality_changes_value == nullptr ||
        quality_key == nullptr || quality_value == nullptr ||
        user_key == nullptr || user_value == nullptr ||
        intent_key == nullptr || intent_value == nullptr ||
        preferences_source == nullptr || machine_stack_source == nullptr || extruder_train_source == nullptr ||
        definition_changes_source == nullptr || quality_changes_source == nullptr || quality_source == nullptr ||
        user_source == nullptr ||
        PyDict_SetItem(version_upgrade, preferences_key, preferences_value) != 0 ||
        PyDict_SetItem(version_upgrade, machine_stack_key, machine_stack_value) != 0 ||
        PyDict_SetItem(version_upgrade, extruder_train_key, extruder_train_value) != 0 ||
        PyDict_SetItem(version_upgrade, definition_changes_key, definition_changes_value) != 0 ||
        PyDict_SetItem(version_upgrade, quality_changes_key, quality_changes_value) != 0 ||
        PyDict_SetItem(version_upgrade, quality_key, quality_value) != 0 ||
        PyDict_SetItem(version_upgrade, user_key, user_value) != 0 ||
        PyDict_SetItem(version_upgrade, intent_key, intent_value) != 0 ||
        PyDict_SetItemString(sources, "preferences", preferences_source) != 0 ||
        PyDict_SetItemString(sources, "machine_stack", machine_stack_source) != 0 ||
        PyDict_SetItemString(sources, "extruder_train", extruder_train_source) != 0 ||
        PyDict_SetItemString(sources, "definition_changes", definition_changes_source) != 0 ||
        PyDict_SetItemString(sources, "quality_changes", quality_changes_source) != 0 ||
        PyDict_SetItemString(sources, "quality", quality_source) != 0 ||
        PyDict_SetItemString(sources, "user", user_source) != 0)
    {
        Py_XDECREF(version_upgrade);
        Py_XDECREF(sources);
        Py_XDECREF(preferences_key);
        Py_XDECREF(preferences_value);
        Py_XDECREF(machine_stack_key);
        Py_XDECREF(machine_stack_value);
        Py_XDECREF(extruder_train_key);
        Py_XDECREF(extruder_train_value);
        Py_XDECREF(definition_changes_key);
        Py_XDECREF(definition_changes_value);
        Py_XDECREF(quality_changes_key);
        Py_XDECREF(quality_changes_value);
        Py_XDECREF(quality_key);
        Py_XDECREF(quality_value);
        Py_XDECREF(user_key);
        Py_XDECREF(user_value);
        Py_XDECREF(intent_key);
        Py_XDECREF(intent_value);
        Py_XDECREF(preferences_source);
        Py_XDECREF(machine_stack_source);
        Py_XDECREF(extruder_train_source);
        Py_XDECREF(definition_changes_source);
        Py_XDECREF(quality_changes_source);
        Py_XDECREF(quality_source);
        Py_XDECREF(user_source);
        Py_DECREF(upgrade_preferences);
        Py_DECREF(upgrade_stack);
        Py_DECREF(upgrade_instance_container);
        Py_DECREF(get_cfg_version);
        Py_DECREF(upgrade);
        return nullptr;
    }

    Py_DECREF(preferences_key);
    Py_DECREF(preferences_value);
    Py_DECREF(machine_stack_key);
    Py_DECREF(machine_stack_value);
    Py_DECREF(extruder_train_key);
    Py_DECREF(extruder_train_value);
    Py_DECREF(definition_changes_key);
    Py_DECREF(definition_changes_value);
    Py_DECREF(quality_changes_key);
    Py_DECREF(quality_changes_value);
    Py_DECREF(quality_key);
    Py_DECREF(quality_value);
    Py_DECREF(user_key);
    Py_DECREF(user_value);
    Py_DECREF(intent_key);
    Py_DECREF(intent_value);
    Py_DECREF(preferences_source);
    Py_DECREF(machine_stack_source);
    Py_DECREF(extruder_train_source);
    Py_DECREF(definition_changes_source);
    Py_DECREF(quality_changes_source);
    Py_DECREF(quality_source);
    Py_DECREF(user_source);
    Py_DECREF(upgrade_preferences);
    Py_DECREF(upgrade_stack);
    Py_DECREF(upgrade_instance_container);
    Py_DECREF(get_cfg_version);
    Py_DECREF(upgrade);

    PyObject* metadata = Py_BuildValue("{s:O,s:O}", "version_upgrade", version_upgrade, "sources", sources);
    Py_DECREF(version_upgrade);
    Py_DECREF(sources);
    return metadata;
}

PyObject* plugin_entry_register_version_upgrade_511_to_512(PyObject*, PyObject* args)
{
    PyObject* app = nullptr;
    if (!PyArg_ParseTuple(args, "O:plugin_entry_register_version_upgrade_511_to_512", &app))
    {
        return nullptr;
    }

    PyObject* upgrade = import_attr_with_fallback("VersionUpgrade511to512", "plugins.VersionUpgrade.VersionUpgrade511to512", "upgrade");
    if (upgrade == nullptr)
    {
        return nullptr;
    }

    PyObject* registered = PyDict_New();
    if (registered == nullptr || PyDict_SetItemString(registered, "version_upgrade", upgrade) != 0)
    {
        Py_DECREF(upgrade);
        Py_XDECREF(registered);
        return nullptr;
    }

    Py_DECREF(upgrade);
    return registered;
}

PyObject* plugin_entry_version_upgrade_512_to_513_metadata(PyObject*, PyObject*)
{
    PyObject* upgrade = import_attr_with_fallback("VersionUpgrade512to513", "plugins.VersionUpgrade.VersionUpgrade512to513", "upgrade");
    if (upgrade == nullptr)
    {
        return nullptr;
    }

    PyObject* upgrade_preferences = PyObject_GetAttrString(upgrade, "upgradePreferences");
    PyObject* upgrade_stack = upgrade_preferences != nullptr ? PyObject_GetAttrString(upgrade, "upgradeStack") : nullptr;
    PyObject* upgrade_instance_container = upgrade_stack != nullptr ? PyObject_GetAttrString(upgrade, "upgradeInstanceContainer") : nullptr;
    PyObject* get_cfg_version = upgrade_instance_container != nullptr ? PyObject_GetAttrString(upgrade, "getCfgVersion") : nullptr;
    if (upgrade_preferences == nullptr || upgrade_stack == nullptr || upgrade_instance_container == nullptr || get_cfg_version == nullptr)
    {
        Py_XDECREF(upgrade_preferences);
        Py_XDECREF(upgrade_stack);
        Py_XDECREF(upgrade_instance_container);
        Py_XDECREF(get_cfg_version);
        Py_DECREF(upgrade);
        return nullptr;
    }

    PyObject* version_upgrade = PyDict_New();
    PyObject* sources = PyDict_New();
    PyObject* preferences_key = Py_BuildValue("(si)", "preferences", 7000026);
    PyObject* preferences_value = Py_BuildValue("(siO)", "preferences", 7000027, upgrade_preferences);
    PyObject* machine_stack_key = Py_BuildValue("(si)", "machine_stack", 6000026);
    PyObject* machine_stack_value = Py_BuildValue("(siO)", "machine_stack", 6000027, upgrade_stack);
    PyObject* extruder_train_key = Py_BuildValue("(si)", "extruder_train", 6000026);
    PyObject* extruder_train_value = Py_BuildValue("(siO)", "extruder_train", 6000027, upgrade_stack);
    PyObject* definition_changes_key = Py_BuildValue("(si)", "definition_changes", 4000026);
    PyObject* definition_changes_value = Py_BuildValue("(siO)", "definition_changes", 4000027, upgrade_instance_container);
    PyObject* quality_changes_key = Py_BuildValue("(si)", "quality_changes", 4000026);
    PyObject* quality_changes_value = Py_BuildValue("(siO)", "quality_changes", 4000027, upgrade_instance_container);
    PyObject* quality_key = Py_BuildValue("(si)", "quality", 4000026);
    PyObject* quality_value = Py_BuildValue("(siO)", "quality", 4000027, upgrade_instance_container);
    PyObject* user_key = Py_BuildValue("(si)", "user", 4000026);
    PyObject* user_value = Py_BuildValue("(siO)", "user", 4000027, upgrade_instance_container);
    PyObject* intent_key = Py_BuildValue("(si)", "intent", 4000026);
    PyObject* intent_value = Py_BuildValue("(siO)", "intent", 4000027, upgrade_instance_container);
    PyObject* preferences_source = plugin_entry_build_source_metadata(get_cfg_version, {"."});
    PyObject* machine_stack_source = plugin_entry_build_source_metadata(get_cfg_version, {"./machine_instances"});
    PyObject* extruder_train_source = plugin_entry_build_source_metadata(get_cfg_version, {"./extruders"});
    PyObject* definition_changes_source = plugin_entry_build_source_metadata(get_cfg_version, {"./definition_changes"});
    PyObject* quality_changes_source = plugin_entry_build_source_metadata(get_cfg_version, {"./quality_changes"});
    PyObject* quality_source = plugin_entry_build_source_metadata(get_cfg_version, {"./quality"});
    PyObject* user_source = plugin_entry_build_source_metadata(get_cfg_version, {"./user"});
    if (version_upgrade == nullptr || sources == nullptr ||
        preferences_key == nullptr || preferences_value == nullptr ||
        machine_stack_key == nullptr || machine_stack_value == nullptr ||
        extruder_train_key == nullptr || extruder_train_value == nullptr ||
        definition_changes_key == nullptr || definition_changes_value == nullptr ||
        quality_changes_key == nullptr || quality_changes_value == nullptr ||
        quality_key == nullptr || quality_value == nullptr ||
        user_key == nullptr || user_value == nullptr ||
        intent_key == nullptr || intent_value == nullptr ||
        preferences_source == nullptr || machine_stack_source == nullptr || extruder_train_source == nullptr ||
        definition_changes_source == nullptr || quality_changes_source == nullptr || quality_source == nullptr ||
        user_source == nullptr ||
        PyDict_SetItem(version_upgrade, preferences_key, preferences_value) != 0 ||
        PyDict_SetItem(version_upgrade, machine_stack_key, machine_stack_value) != 0 ||
        PyDict_SetItem(version_upgrade, extruder_train_key, extruder_train_value) != 0 ||
        PyDict_SetItem(version_upgrade, definition_changes_key, definition_changes_value) != 0 ||
        PyDict_SetItem(version_upgrade, quality_changes_key, quality_changes_value) != 0 ||
        PyDict_SetItem(version_upgrade, quality_key, quality_value) != 0 ||
        PyDict_SetItem(version_upgrade, user_key, user_value) != 0 ||
        PyDict_SetItem(version_upgrade, intent_key, intent_value) != 0 ||
        PyDict_SetItemString(sources, "preferences", preferences_source) != 0 ||
        PyDict_SetItemString(sources, "machine_stack", machine_stack_source) != 0 ||
        PyDict_SetItemString(sources, "extruder_train", extruder_train_source) != 0 ||
        PyDict_SetItemString(sources, "definition_changes", definition_changes_source) != 0 ||
        PyDict_SetItemString(sources, "quality_changes", quality_changes_source) != 0 ||
        PyDict_SetItemString(sources, "quality", quality_source) != 0 ||
        PyDict_SetItemString(sources, "user", user_source) != 0)
    {
        Py_XDECREF(version_upgrade);
        Py_XDECREF(sources);
        Py_XDECREF(preferences_key);
        Py_XDECREF(preferences_value);
        Py_XDECREF(machine_stack_key);
        Py_XDECREF(machine_stack_value);
        Py_XDECREF(extruder_train_key);
        Py_XDECREF(extruder_train_value);
        Py_XDECREF(definition_changes_key);
        Py_XDECREF(definition_changes_value);
        Py_XDECREF(quality_changes_key);
        Py_XDECREF(quality_changes_value);
        Py_XDECREF(quality_key);
        Py_XDECREF(quality_value);
        Py_XDECREF(user_key);
        Py_XDECREF(user_value);
        Py_XDECREF(intent_key);
        Py_XDECREF(intent_value);
        Py_XDECREF(preferences_source);
        Py_XDECREF(machine_stack_source);
        Py_XDECREF(extruder_train_source);
        Py_XDECREF(definition_changes_source);
        Py_XDECREF(quality_changes_source);
        Py_XDECREF(quality_source);
        Py_XDECREF(user_source);
        Py_DECREF(upgrade_preferences);
        Py_DECREF(upgrade_stack);
        Py_DECREF(upgrade_instance_container);
        Py_DECREF(get_cfg_version);
        Py_DECREF(upgrade);
        return nullptr;
    }

    Py_DECREF(preferences_key);
    Py_DECREF(preferences_value);
    Py_DECREF(machine_stack_key);
    Py_DECREF(machine_stack_value);
    Py_DECREF(extruder_train_key);
    Py_DECREF(extruder_train_value);
    Py_DECREF(definition_changes_key);
    Py_DECREF(definition_changes_value);
    Py_DECREF(quality_changes_key);
    Py_DECREF(quality_changes_value);
    Py_DECREF(quality_key);
    Py_DECREF(quality_value);
    Py_DECREF(user_key);
    Py_DECREF(user_value);
    Py_DECREF(intent_key);
    Py_DECREF(intent_value);
    Py_DECREF(preferences_source);
    Py_DECREF(machine_stack_source);
    Py_DECREF(extruder_train_source);
    Py_DECREF(definition_changes_source);
    Py_DECREF(quality_changes_source);
    Py_DECREF(quality_source);
    Py_DECREF(user_source);
    Py_DECREF(upgrade_preferences);
    Py_DECREF(upgrade_stack);
    Py_DECREF(upgrade_instance_container);
    Py_DECREF(get_cfg_version);
    Py_DECREF(upgrade);

    PyObject* metadata = Py_BuildValue("{s:O,s:O}", "version_upgrade", version_upgrade, "sources", sources);
    Py_DECREF(version_upgrade);
    Py_DECREF(sources);
    return metadata;
}

PyObject* plugin_entry_register_version_upgrade_512_to_513(PyObject*, PyObject* args)
{
    PyObject* app = nullptr;
    if (!PyArg_ParseTuple(args, "O:plugin_entry_register_version_upgrade_512_to_513", &app))
    {
        return nullptr;
    }

    PyObject* upgrade = import_attr_with_fallback("VersionUpgrade512to513", "plugins.VersionUpgrade.VersionUpgrade512to513", "upgrade");
    if (upgrade == nullptr)
    {
        return nullptr;
    }

    PyObject* registered = PyDict_New();
    if (registered == nullptr || PyDict_SetItemString(registered, "version_upgrade", upgrade) != 0)
    {
        Py_DECREF(upgrade);
        Py_XDECREF(registered);
        return nullptr;
    }

    Py_DECREF(upgrade);
    return registered;
}

PyObject* plugin_entry_register_sentry_logger(PyObject*, PyObject* args)
{
    PyObject* app = nullptr;
    if (!PyArg_ParseTuple(args, "O:plugin_entry_register_sentry_logger", &app))
    {
        return nullptr;
    }

    PyObject* has_sentry = import_bundled_plugin_attr("SentryLogger", "has_sentry");
    if (has_sentry == nullptr)
    {
        return nullptr;
    }

    const int sentry_enabled = PyObject_IsTrue(has_sentry);
    Py_DECREF(has_sentry);
    if (sentry_enabled < 0)
    {
        return nullptr;
    }
    if (!sentry_enabled)
    {
        return PyDict_New();
    }

    PyObject* logger_class = import_bundled_plugin_attr("SentryLogger", "SentryLogger", "SentryLogger");
    PyObject* logger = logger_class != nullptr ? PyObject_CallObject(logger_class, nullptr) : nullptr;
    Py_XDECREF(logger_class);
    if (logger == nullptr)
    {
        return nullptr;
    }

    PyObject* registered = PyDict_New();
    if (registered == nullptr || PyDict_SetItemString(registered, "logger", logger) != 0)
    {
        Py_DECREF(logger);
        Py_XDECREF(registered);
        return nullptr;
    }

    Py_DECREF(logger);
    return registered;
}

PyObject* plugin_entry_register_cura_engine_backend(PyObject*, PyObject* args)
{
    PyObject* app = nullptr;
    if (!PyArg_ParseTuple(args, "O:plugin_entry_register_cura_engine_backend", &app))
    {
        return nullptr;
    }

    PyObject* backend_class = import_attr("plugins.CuraEngineBackend.CuraEngineBackend", "CuraEngineBackend");
    PyObject* backend_instance = backend_class != nullptr ? PyObject_CallObject(backend_class, nullptr) : nullptr;
    Py_XDECREF(backend_class);
    if (backend_instance == nullptr)
    {
        return nullptr;
    }

    PyObject* registered = PyDict_New();
    if (registered == nullptr || PyDict_SetItemString(registered, "backend", backend_instance) != 0)
    {
        Py_DECREF(backend_instance);
        Py_XDECREF(registered);
        return nullptr;
    }

    Py_DECREF(backend_instance);
    return registered;
}

PyObject* plugin_entry_register_um3_network_printing(PyObject*, PyObject* args)
{
    PyObject* app = nullptr;
    if (!PyArg_ParseTuple(args, "O:plugin_entry_register_um3_network_printing", &app))
    {
        return nullptr;
    }

    PyObject* output_device_class = import_attr("plugins.UM3NetworkPrinting.src.UM3OutputDevicePlugin", "UM3OutputDevicePlugin");
    PyObject* machine_action_class = output_device_class != nullptr
        ? import_attr("plugins.UM3NetworkPrinting.src.UltimakerNetworkedPrinterAction", "UltimakerNetworkedPrinterAction")
        : nullptr;
    PyObject* output_device = output_device_class != nullptr ? PyObject_CallObject(output_device_class, nullptr) : nullptr;
    PyObject* machine_action = output_device != nullptr && machine_action_class != nullptr ? PyObject_CallObject(machine_action_class, nullptr) : nullptr;
    Py_XDECREF(output_device_class);
    Py_XDECREF(machine_action_class);
    if (output_device == nullptr || machine_action == nullptr)
    {
        Py_XDECREF(output_device);
        Py_XDECREF(machine_action);
        return nullptr;
    }

    PyObject* registered = PyDict_New();
    if (registered == nullptr ||
        PyDict_SetItemString(registered, "output_device", output_device) != 0 ||
        PyDict_SetItemString(registered, "machine_action", machine_action) != 0)
    {
        Py_DECREF(output_device);
        Py_DECREF(machine_action);
        Py_XDECREF(registered);
        return nullptr;
    }

    Py_DECREF(output_device);
    Py_DECREF(machine_action);
    return registered;
}

PyObject* plugin_entry_register_usb_printing(PyObject*, PyObject* args)
{
    PyObject* app = nullptr;
    if (!PyArg_ParseTuple(args, "O:plugin_entry_register_usb_printing", &app))
    {
        return nullptr;
    }

    PyObject* manager_class = import_attr("plugins.USBPrinting.USBPrinterOutputDeviceManager", "USBPrinterOutputDeviceManager");
    PyObject* manager = manager_class != nullptr ? PyObject_CallFunctionObjArgs(manager_class, app, nullptr) : nullptr;
    Py_XDECREF(manager_class);
    if (manager == nullptr)
    {
        return nullptr;
    }

    PyObject* registered = PyDict_New();
    if (registered == nullptr || PyDict_SetItemString(registered, "output_device", manager) != 0)
    {
        Py_DECREF(manager);
        Py_XDECREF(registered);
        return nullptr;
    }

    Py_DECREF(manager);
    return registered;
}

PyObject* plugin_entry_prepare_stage_metadata(PyObject*, PyObject*)
{
    PyObject* translate = import_attr("plugins.PrepareStage", "i18n_catalog");
    PyObject* name = translate != nullptr ? PyObject_CallMethod(translate, "i18nc", "ss", "@item:inmenu", "Prepare") : nullptr;
    Py_XDECREF(translate);
    if (name == nullptr)
    {
        return nullptr;
    }

    PyObject* metadata = Py_BuildValue("{s:{s:O,s:i}}", "stage", "name", name, "weight", 10);
    Py_DECREF(name);
    return metadata;
}

PyObject* plugin_entry_register_prepare_stage(PyObject*, PyObject* args)
{
    PyObject* app = nullptr;
    if (!PyArg_ParseTuple(args, "O:plugin_entry_register_prepare_stage", &app))
    {
        return nullptr;
    }

    PyObject* stage_class = import_attr("plugins.PrepareStage.PrepareStage", "PrepareStage");
    PyObject* stage = stage_class != nullptr ? PyObject_CallObject(stage_class, nullptr) : nullptr;
    Py_XDECREF(stage_class);
    if (stage == nullptr)
    {
        return nullptr;
    }

    PyObject* registered = PyDict_New();
    if (registered == nullptr || PyDict_SetItemString(registered, "stage", stage) != 0)
    {
        Py_DECREF(stage);
        Py_XDECREF(registered);
        return nullptr;
    }

    Py_DECREF(stage);
    return registered;
}

PyObject* plugin_entry_solid_view_metadata(PyObject*, PyObject*)
{
    PyObject* translate = import_attr("plugins.SolidView", "i18n_catalog");
    PyObject* name = translate != nullptr ? PyObject_CallMethod(translate, "i18nc", "ss", "@item:inmenu", "Solid view") : nullptr;
    Py_XDECREF(translate);
    if (name == nullptr)
    {
        return nullptr;
    }

    PyObject* metadata = Py_BuildValue("{s:{s:O,s:i,s:O}}", "view", "name", name, "weight", 0, "visible", Py_False);
    Py_DECREF(name);
    return metadata;
}

PyObject* plugin_entry_register_solid_view(PyObject*, PyObject* args)
{
    PyObject* app = nullptr;
    if (!PyArg_ParseTuple(args, "O:plugin_entry_register_solid_view", &app))
    {
        return nullptr;
    }

    PyObject* view_class = import_attr("plugins.SolidView.SolidView", "SolidView");
    PyObject* view = view_class != nullptr ? PyObject_CallObject(view_class, nullptr) : nullptr;
    Py_XDECREF(view_class);
    if (view == nullptr)
    {
        return nullptr;
    }

    PyObject* registered = PyDict_New();
    if (registered == nullptr || PyDict_SetItemString(registered, "view", view) != 0)
    {
        Py_DECREF(view);
        Py_XDECREF(registered);
        return nullptr;
    }

    Py_DECREF(view);
    return registered;
}

PyObject* plugin_entry_register_post_processing_plugin(PyObject*, PyObject* args)
{
    PyObject* app = nullptr;
    if (!PyArg_ParseTuple(args, "O:plugin_entry_register_post_processing_plugin", &app))
    {
        return nullptr;
    }

    PyObject* extension_class = import_attr("plugins.PostProcessingPlugin.PostProcessingPlugin", "PostProcessingPlugin");
    PyObject* extension = extension_class != nullptr ? PyObject_CallObject(extension_class, nullptr) : nullptr;
    Py_XDECREF(extension_class);
    if (extension == nullptr)
    {
        return nullptr;
    }

    PyObject* registered = PyDict_New();
    if (registered == nullptr || PyDict_SetItemString(registered, "extension", extension) != 0)
    {
        Py_DECREF(extension);
        Py_XDECREF(registered);
        return nullptr;
    }

    Py_DECREF(extension);
    return registered;
}

PyObject* plugin_entry_profile_reader_metadata(PyObject*, PyObject*)
{
    PyObject* translate = import_attr("plugins.CuraProfileReader", "catalog");
    PyObject* description = translate != nullptr ? PyObject_CallMethod(translate, "i18nc", "ss", "@item:inlistbox", "Cura Profile") : nullptr;
    Py_XDECREF(translate);
    if (description == nullptr)
    {
        return nullptr;
    }

    PyObject* metadata = Py_BuildValue("{s:[{s:s,s:O}]}", "profile_reader", "extension", "curaprofile", "description", description);
    Py_DECREF(description);
    return metadata;
}

PyObject* plugin_entry_register_cura_profile_reader(PyObject*, PyObject* args)
{
    PyObject* app = nullptr;
    if (!PyArg_ParseTuple(args, "O:plugin_entry_register_cura_profile_reader", &app))
    {
        return nullptr;
    }

    PyObject* reader_class = import_attr("plugins.CuraProfileReader.CuraProfileReader", "CuraProfileReader");
    PyObject* reader = reader_class != nullptr ? PyObject_CallObject(reader_class, nullptr) : nullptr;
    Py_XDECREF(reader_class);
    if (reader == nullptr)
    {
        return nullptr;
    }

    PyObject* registered = PyDict_New();
    if (registered == nullptr || PyDict_SetItemString(registered, "profile_reader", reader) != 0)
    {
        Py_DECREF(reader);
        Py_XDECREF(registered);
        return nullptr;
    }

    Py_DECREF(reader);
    return registered;
}

PyObject* plugin_entry_profile_writer_metadata(PyObject*, PyObject*)
{
    PyObject* translate = import_attr("plugins.CuraProfileWriter", "catalog");
    PyObject* description = translate != nullptr ? PyObject_CallMethod(translate, "i18nc", "ss", "@item:inlistbox", "Cura Profile") : nullptr;
    Py_XDECREF(translate);
    if (description == nullptr)
    {
        return nullptr;
    }

    PyObject* metadata = Py_BuildValue("{s:[{s:s,s:O}]}", "profile_writer", "extension", "curaprofile", "description", description);
    Py_DECREF(description);
    return metadata;
}

PyObject* plugin_entry_register_cura_profile_writer(PyObject*, PyObject* args)
{
    PyObject* app = nullptr;
    if (!PyArg_ParseTuple(args, "O:plugin_entry_register_cura_profile_writer", &app))
    {
        return nullptr;
    }

    PyObject* writer_class = import_attr("plugins.CuraProfileWriter.CuraProfileWriter", "CuraProfileWriter");
    PyObject* writer = writer_class != nullptr ? PyObject_CallObject(writer_class, nullptr) : nullptr;
    Py_XDECREF(writer_class);
    if (writer == nullptr)
    {
        return nullptr;
    }

    PyObject* registered = PyDict_New();
    if (registered == nullptr || PyDict_SetItemString(registered, "profile_writer", writer) != 0)
    {
        Py_DECREF(writer);
        Py_XDECREF(registered);
        return nullptr;
    }

    Py_DECREF(writer);
    return registered;
}

PyObject* plugin_entry_gcode_writer_metadata(PyObject*, PyObject*)
{
    PyObject* translate = import_attr("plugins.GCodeWriter", "catalog");
    PyObject* description = translate != nullptr ? PyObject_CallMethod(translate, "i18nc", "ss", "@item:inlistbox", "G-code File") : nullptr;
    Py_XDECREF(translate);
    PyObject* writer_class = description != nullptr ? import_attr("plugins.GCodeWriter.GCodeWriter", "GCodeWriter") : nullptr;
    PyObject* output_mode = writer_class != nullptr ? PyObject_GetAttrString(writer_class, "OutputMode") : nullptr;
    PyObject* text_mode = output_mode != nullptr ? PyObject_GetAttrString(output_mode, "TextMode") : nullptr;
    Py_XDECREF(output_mode);
    Py_XDECREF(writer_class);
    if (description == nullptr || text_mode == nullptr)
    {
        Py_XDECREF(description);
        Py_XDECREF(text_mode);
        return nullptr;
    }

    PyObject* metadata = Py_BuildValue(
        "{s:{s:[{s:s,s:O,s:s,s:O}]}}",
        "mesh_writer",
        "output",
        "extension", "gcode",
        "description", description,
        "mime_type", "text/x-gcode",
        "mode", text_mode
    );
    Py_DECREF(description);
    Py_DECREF(text_mode);
    return metadata;
}

PyObject* plugin_entry_register_gcode_writer(PyObject*, PyObject* args)
{
    PyObject* app = nullptr;
    if (!PyArg_ParseTuple(args, "O:plugin_entry_register_gcode_writer", &app))
    {
        return nullptr;
    }

    PyObject* writer_class = import_attr("plugins.GCodeWriter.GCodeWriter", "GCodeWriter");
    PyObject* writer = writer_class != nullptr ? PyObject_CallObject(writer_class, nullptr) : nullptr;
    Py_XDECREF(writer_class);
    if (writer == nullptr)
    {
        return nullptr;
    }

    PyObject* registered = PyDict_New();
    if (registered == nullptr || PyDict_SetItemString(registered, "mesh_writer", writer) != 0)
    {
        Py_DECREF(writer);
        Py_XDECREF(registered);
        return nullptr;
    }

    Py_DECREF(writer);
    return registered;
}

PyObject* plugin_entry_preview_stage_metadata(PyObject*, PyObject*)
{
    PyObject* translate = import_attr("plugins.PreviewStage", "i18n_catalog");
    PyObject* name = translate != nullptr ? PyObject_CallMethod(translate, "i18nc", "ss", "@item:inmenu", "Preview") : nullptr;
    Py_XDECREF(translate);
    if (name == nullptr)
    {
        return nullptr;
    }

    PyObject* metadata = Py_BuildValue("{s:{s:O,s:i}}", "stage", "name", name, "weight", 20);
    Py_DECREF(name);
    return metadata;
}

PyObject* plugin_entry_register_preview_stage(PyObject*, PyObject* args)
{
    PyObject* app = nullptr;
    if (!PyArg_ParseTuple(args, "O:plugin_entry_register_preview_stage", &app))
    {
        return nullptr;
    }

    PyObject* stage_class = import_attr("plugins.PreviewStage.PreviewStage", "PreviewStage");
    PyObject* stage = stage_class != nullptr ? PyObject_CallFunctionObjArgs(stage_class, app, nullptr) : nullptr;
    Py_XDECREF(stage_class);
    if (stage == nullptr)
    {
        return nullptr;
    }

    PyObject* registered = PyDict_New();
    if (registered == nullptr || PyDict_SetItemString(registered, "stage", stage) != 0)
    {
        Py_DECREF(stage);
        Py_XDECREF(registered);
        return nullptr;
    }

    Py_DECREF(stage);
    return registered;
}

PyObject* plugin_entry_monitor_stage_metadata(PyObject*, PyObject*)
{
    PyObject* translate = import_attr("plugins.MonitorStage", "i18n_catalog");
    PyObject* name = translate != nullptr ? PyObject_CallMethod(translate, "i18nc", "ss", "@item:inmenu", "Monitor") : nullptr;
    Py_XDECREF(translate);
    if (name == nullptr)
    {
        return nullptr;
    }

    PyObject* metadata = Py_BuildValue("{s:{s:O,s:i}}", "stage", "name", name, "weight", 30);
    Py_DECREF(name);
    return metadata;
}

PyObject* plugin_entry_register_monitor_stage(PyObject*, PyObject* args)
{
    PyObject* app = nullptr;
    if (!PyArg_ParseTuple(args, "O:plugin_entry_register_monitor_stage", &app))
    {
        return nullptr;
    }

    PyObject* stage_class = import_attr("plugins.MonitorStage.MonitorStage", "MonitorStage");
    PyObject* stage = stage_class != nullptr ? PyObject_CallObject(stage_class, nullptr) : nullptr;
    Py_XDECREF(stage_class);
    if (stage == nullptr)
    {
        return nullptr;
    }

    PyObject* registered = PyDict_New();
    if (registered == nullptr || PyDict_SetItemString(registered, "stage", stage) != 0)
    {
        Py_DECREF(stage);
        Py_XDECREF(registered);
        return nullptr;
    }

    Py_DECREF(stage);
    return registered;
}

PyObject* plugin_entry_xray_view_metadata(PyObject*, PyObject*)
{
    PyObject* translate = import_attr("plugins.XRayView", "catalog");
    PyObject* name = translate != nullptr ? PyObject_CallMethod(translate, "i18nc", "ss", "@item:inlistbox", "X-Ray view") : nullptr;
    Py_XDECREF(translate);
    if (name == nullptr)
    {
        return nullptr;
    }

    PyObject* metadata = Py_BuildValue("{s:{s:O,s:i}}", "view", "name", name, "weight", 1);
    Py_DECREF(name);
    return metadata;
}

PyObject* plugin_entry_register_xray_view(PyObject*, PyObject* args)
{
    PyObject* app = nullptr;
    if (!PyArg_ParseTuple(args, "O:plugin_entry_register_xray_view", &app))
    {
        return nullptr;
    }

    PyObject* view_class = import_attr("plugins.XRayView.XRayView", "XRayView");
    PyObject* view = view_class != nullptr ? PyObject_CallObject(view_class, nullptr) : nullptr;
    Py_XDECREF(view_class);
    if (view == nullptr)
    {
        return nullptr;
    }

    PyObject* registered = PyDict_New();
    if (registered == nullptr || PyDict_SetItemString(registered, "view", view) != 0)
    {
        Py_DECREF(view);
        Py_XDECREF(registered);
        return nullptr;
    }

    Py_DECREF(view);
    return registered;
}

PyObject* plugin_entry_amf_reader_metadata(PyObject*, PyObject*)
{
    PyObject* translate = import_attr("plugins.AMFReader", "i18n_catalog");
    PyObject* description = translate != nullptr ? PyObject_CallMethod(translate, "i18nc", "ss", "@item:inlistbox", "AMF File") : nullptr;
    Py_XDECREF(translate);
    if (description == nullptr)
    {
        return nullptr;
    }

    PyObject* metadata = Py_BuildValue("{s:[{s:s,s:O}]}", "mesh_reader", "extension", "amf", "description", description);
    Py_DECREF(description);
    return metadata;
}

PyObject* plugin_entry_register_amf_reader(PyObject*, PyObject* args)
{
    PyObject* app = nullptr;
    if (!PyArg_ParseTuple(args, "O:plugin_entry_register_amf_reader", &app))
    {
        return nullptr;
    }

    PyObject* reader_class = import_attr("plugins.AMFReader.AMFReader", "AMFReader");
    PyObject* reader = reader_class != nullptr ? PyObject_CallObject(reader_class, nullptr) : nullptr;
    Py_XDECREF(reader_class);
    if (reader == nullptr)
    {
        return nullptr;
    }

    PyObject* registered = PyDict_New();
    if (registered == nullptr || PyDict_SetItemString(registered, "mesh_reader", reader) != 0)
    {
        Py_DECREF(reader);
        Py_XDECREF(registered);
        return nullptr;
    }

    Py_DECREF(reader);
    return registered;
}

PyObject* plugin_entry_x3d_reader_metadata(PyObject*, PyObject*)
{
    PyObject* translate = import_attr("plugins.X3DReader", "catalog");
    PyObject* description = translate != nullptr ? PyObject_CallMethod(translate, "i18nc", "ss", "@item:inlistbox", "X3D File") : nullptr;
    Py_XDECREF(translate);
    if (description == nullptr)
    {
        return nullptr;
    }

    PyObject* metadata = Py_BuildValue("{s:[{s:s,s:O}]}", "mesh_reader", "extension", "x3d", "description", description);
    Py_DECREF(description);
    return metadata;
}

PyObject* plugin_entry_register_x3d_reader(PyObject*, PyObject* args)
{
    PyObject* app = nullptr;
    if (!PyArg_ParseTuple(args, "O:plugin_entry_register_x3d_reader", &app))
    {
        return nullptr;
    }

    PyObject* reader_class = import_attr("plugins.X3DReader.X3DReader", "X3DReader");
    PyObject* reader = reader_class != nullptr ? PyObject_CallObject(reader_class, nullptr) : nullptr;
    Py_XDECREF(reader_class);
    if (reader == nullptr)
    {
        return nullptr;
    }

    PyObject* registered = PyDict_New();
    if (registered == nullptr || PyDict_SetItemString(registered, "mesh_reader", reader) != 0)
    {
        Py_DECREF(reader);
        Py_XDECREF(registered);
        return nullptr;
    }

    Py_DECREF(reader);
    return registered;
}

PyObject* plugin_entry_image_reader_metadata(PyObject*, PyObject*)
{
    PyObject* translate = import_attr("plugins.ImageReader", "i18n_catalog");
    PyObject* jpg = translate != nullptr ? PyObject_CallMethod(translate, "i18nc", "ss", "@item:inlistbox", "JPG Image") : nullptr;
    PyObject* jpeg = jpg != nullptr ? PyObject_CallMethod(translate, "i18nc", "ss", "@item:inlistbox", "JPEG Image") : nullptr;
    PyObject* png = jpeg != nullptr ? PyObject_CallMethod(translate, "i18nc", "ss", "@item:inlistbox", "PNG Image") : nullptr;
    PyObject* bmp = png != nullptr ? PyObject_CallMethod(translate, "i18nc", "ss", "@item:inlistbox", "BMP Image") : nullptr;
    PyObject* gif = bmp != nullptr ? PyObject_CallMethod(translate, "i18nc", "ss", "@item:inlistbox", "GIF Image") : nullptr;
    Py_XDECREF(translate);
    if (jpg == nullptr || jpeg == nullptr || png == nullptr || bmp == nullptr || gif == nullptr)
    {
        Py_XDECREF(jpg);
        Py_XDECREF(jpeg);
        Py_XDECREF(png);
        Py_XDECREF(bmp);
        Py_XDECREF(gif);
        return nullptr;
    }

    PyObject* metadata = Py_BuildValue(
        "{s:[{s:s,s:O},{s:s,s:O},{s:s,s:O},{s:s,s:O},{s:s,s:O}]}",
        "mesh_reader",
        "extension", "jpg", "description", jpg,
        "extension", "jpeg", "description", jpeg,
        "extension", "png", "description", png,
        "extension", "bmp", "description", bmp,
        "extension", "gif", "description", gif
    );
    Py_DECREF(jpg);
    Py_DECREF(jpeg);
    Py_DECREF(png);
    Py_DECREF(bmp);
    Py_DECREF(gif);
    return metadata;
}

PyObject* plugin_entry_register_image_reader(PyObject*, PyObject* args)
{
    PyObject* app = nullptr;
    if (!PyArg_ParseTuple(args, "O:plugin_entry_register_image_reader", &app))
    {
        return nullptr;
    }

    PyObject* reader_class = import_attr("plugins.ImageReader.ImageReader", "ImageReader");
    PyObject* reader = reader_class != nullptr ? PyObject_CallObject(reader_class, nullptr) : nullptr;
    Py_XDECREF(reader_class);
    if (reader == nullptr)
    {
        return nullptr;
    }

    PyObject* registered = PyDict_New();
    if (registered == nullptr || PyDict_SetItemString(registered, "mesh_reader", reader) != 0)
    {
        Py_DECREF(reader);
        Py_XDECREF(registered);
        return nullptr;
    }

    Py_DECREF(reader);
    return registered;
}

PyObject* plugin_entry_gcode_reader_metadata(PyObject*, PyObject*)
{
    PyObject* translate = import_attr("plugins.GCodeReader", "i18n_catalog");
    PyObject* gcode = translate != nullptr ? PyObject_CallMethod(translate, "i18nc", "ss", "@item:inlistbox", "G-code File") : nullptr;
    PyObject* g = gcode != nullptr ? PyObject_CallMethod(translate, "i18nc", "ss", "@item:inlistbox", "G File") : nullptr;
    Py_XDECREF(translate);
    if (gcode == nullptr || g == nullptr)
    {
        Py_XDECREF(gcode);
        Py_XDECREF(g);
        return nullptr;
    }

    PyObject* metadata = Py_BuildValue(
        "{s:[{s:s,s:O},{s:s,s:O}]}",
        "mesh_reader",
        "extension", "gcode", "description", gcode,
        "extension", "g", "description", g
    );
    Py_DECREF(gcode);
    Py_DECREF(g);
    return metadata;
}

PyObject* plugin_entry_register_gcode_reader(PyObject*, PyObject* args)
{
    PyObject* app = nullptr;
    if (!PyArg_ParseTuple(args, "O:plugin_entry_register_gcode_reader", &app))
    {
        return nullptr;
    }

    PyObject* add_gcode = PyObject_CallMethod(app, "addNonSliceableExtension", "s", ".gcode");
    PyObject* add_g = add_gcode != nullptr ? PyObject_CallMethod(app, "addNonSliceableExtension", "s", ".g") : nullptr;
    Py_XDECREF(add_gcode);
    if (add_g == nullptr)
    {
        Py_XDECREF(add_g);
        return nullptr;
    }
    Py_DECREF(add_g);

    PyObject* reader_class = import_attr("plugins.GCodeReader.GCodeReader", "GCodeReader");
    PyObject* reader = reader_class != nullptr ? PyObject_CallObject(reader_class, nullptr) : nullptr;
    Py_XDECREF(reader_class);
    if (reader == nullptr)
    {
        return nullptr;
    }

    PyObject* registered = PyDict_New();
    if (registered == nullptr || PyDict_SetItemString(registered, "mesh_reader", reader) != 0)
    {
        Py_DECREF(reader);
        Py_XDECREF(registered);
        return nullptr;
    }

    Py_DECREF(reader);
    return registered;
}

PyObject* plugin_entry_gcode_gz_reader_metadata(PyObject*, PyObject*)
{
    PyObject* platform = import_attr("plugins.GCodeGzReader", "Platform");
    PyObject* is_osx = platform != nullptr ? PyObject_CallMethod(platform, "isOSX", nullptr) : nullptr;
    const int on_osx = is_osx != nullptr ? PyObject_IsTrue(is_osx) : -1;
    Py_XDECREF(is_osx);
    Py_XDECREF(platform);
    if (on_osx < 0)
    {
        return nullptr;
    }

    PyObject* translate = import_attr("plugins.GCodeGzReader", "i18n_catalog");
    PyObject* description = translate != nullptr ? PyObject_CallMethod(translate, "i18nc", "ss", "@item:inlistbox", "Compressed G-code File") : nullptr;
    Py_XDECREF(translate);
    if (description == nullptr)
    {
        return nullptr;
    }

    const char* extension = on_osx ? "gz" : "gcode.gz";
    PyObject* metadata = Py_BuildValue("{s:[{s:s,s:O}]}", "mesh_reader", "extension", extension, "description", description);
    Py_DECREF(description);
    return metadata;
}

PyObject* plugin_entry_register_gcode_gz_reader(PyObject*, PyObject* args)
{
    PyObject* app = nullptr;
    if (!PyArg_ParseTuple(args, "O:plugin_entry_register_gcode_gz_reader", &app))
    {
        return nullptr;
    }

    PyObject* add_gz = PyObject_CallMethod(app, "addNonSliceableExtension", "s", ".gz");
    if (add_gz == nullptr)
    {
        return nullptr;
    }
    Py_DECREF(add_gz);

    PyObject* reader_class = import_attr("plugins.GCodeGzReader.GCodeGzReader", "GCodeGzReader");
    PyObject* reader = reader_class != nullptr ? PyObject_CallObject(reader_class, nullptr) : nullptr;
    Py_XDECREF(reader_class);
    if (reader == nullptr)
    {
        return nullptr;
    }

    PyObject* registered = PyDict_New();
    if (registered == nullptr || PyDict_SetItemString(registered, "mesh_reader", reader) != 0)
    {
        Py_DECREF(reader);
        Py_XDECREF(registered);
        return nullptr;
    }

    Py_DECREF(reader);
    return registered;
}

PyObject* plugin_entry_gcode_gz_writer_metadata(PyObject*, PyObject*)
{
    PyObject* translate = import_attr("plugins.GCodeGzWriter", "catalog");
    PyObject* description = translate != nullptr ? PyObject_CallMethod(translate, "i18nc", "ss", "@item:inlistbox", "Compressed G-code File") : nullptr;
    Py_XDECREF(translate);
    PyObject* writer_class = description != nullptr ? import_attr("plugins.GCodeGzWriter.GCodeGzWriter", "GCodeGzWriter") : nullptr;
    PyObject* output_mode = writer_class != nullptr ? PyObject_GetAttrString(writer_class, "OutputMode") : nullptr;
    PyObject* binary_mode = output_mode != nullptr ? PyObject_GetAttrString(output_mode, "BinaryMode") : nullptr;
    Py_XDECREF(output_mode);
    Py_XDECREF(writer_class);
    if (description == nullptr || binary_mode == nullptr)
    {
        Py_XDECREF(description);
        Py_XDECREF(binary_mode);
        return nullptr;
    }

    PyObject* metadata = Py_BuildValue(
        "{s:{s:[{s:s,s:O,s:s,s:O,s:O}]}}",
        "mesh_writer",
        "output",
        "extension", "gcode.gz",
        "description", description,
        "mime_type", "application/gzip",
        "mode", binary_mode,
        "hide_in_file_dialog", Py_True
    );
    Py_DECREF(description);
    Py_DECREF(binary_mode);
    return metadata;
}

PyObject* plugin_entry_register_gcode_gz_writer(PyObject*, PyObject* args)
{
    PyObject* app = nullptr;
    if (!PyArg_ParseTuple(args, "O:plugin_entry_register_gcode_gz_writer", &app))
    {
        return nullptr;
    }

    PyObject* writer_class = import_attr("plugins.GCodeGzWriter.GCodeGzWriter", "GCodeGzWriter");
    PyObject* writer = writer_class != nullptr ? PyObject_CallObject(writer_class, nullptr) : nullptr;
    Py_XDECREF(writer_class);
    if (writer == nullptr)
    {
        return nullptr;
    }

    PyObject* registered = PyDict_New();
    if (registered == nullptr || PyDict_SetItemString(registered, "mesh_writer", writer) != 0)
    {
        Py_DECREF(writer);
        Py_XDECREF(registered);
        return nullptr;
    }

    Py_DECREF(writer);
    return registered;
}

PyObject* plugin_entry_makerbot_writer_metadata(PyObject*, PyObject*)
{
    PyObject* translate = import_attr("plugins.MakerbotWriter", "catalog");
    PyObject* makerbot = translate != nullptr ? PyObject_CallMethod(translate, "i18nc", "ss", "@item:inlistbox", "Makerbot Printfile") : nullptr;
    PyObject* sketch = makerbot != nullptr ? PyObject_CallMethod(translate, "i18nc", "ss", "@item:inlistbox", "Makerbot Sketch Printfile") : nullptr;
    PyObject* replicator = sketch != nullptr ? PyObject_CallMethod(translate, "i18nc", "ss", "@item:inlistbox", "Makerbot Replicator+ Printfile") : nullptr;
    Py_XDECREF(translate);
    PyObject* writer_class = replicator != nullptr ? import_attr("plugins.MakerbotWriter.MakerbotWriter", "MakerbotWriter") : nullptr;
    PyObject* output_mode = writer_class != nullptr ? PyObject_GetAttrString(writer_class, "OutputMode") : nullptr;
    PyObject* binary_mode = output_mode != nullptr ? PyObject_GetAttrString(output_mode, "BinaryMode") : nullptr;
    Py_XDECREF(output_mode);
    Py_XDECREF(writer_class);
    if (makerbot == nullptr || sketch == nullptr || replicator == nullptr || binary_mode == nullptr)
    {
        Py_XDECREF(makerbot);
        Py_XDECREF(sketch);
        Py_XDECREF(replicator);
        Py_XDECREF(binary_mode);
        return nullptr;
    }

    PyObject* metadata = Py_BuildValue(
        "{s:{s:[{s:s,s:O,s:s,s:O},{s:s,s:O,s:s,s:O},{s:s,s:O,s:s,s:O}]}}",
        "mesh_writer",
        "output",
        "extension", "makerbot", "description", makerbot, "mime_type", "application/x-makerbot", "mode", binary_mode,
        "extension", "makerbot", "description", sketch, "mime_type", "application/x-makerbot-sketch", "mode", binary_mode,
        "extension", "makerbot", "description", replicator, "mime_type", "application/x-makerbot-replicator_plus", "mode", binary_mode
    );
    Py_DECREF(makerbot);
    Py_DECREF(sketch);
    Py_DECREF(replicator);
    Py_DECREF(binary_mode);
    return metadata;
}

PyObject* plugin_entry_register_makerbot_writer(PyObject*, PyObject* args)
{
    PyObject* app = nullptr;
    if (!PyArg_ParseTuple(args, "O:plugin_entry_register_makerbot_writer", &app))
    {
        return nullptr;
    }

    PyObject* writer_class = import_attr("plugins.MakerbotWriter.MakerbotWriter", "MakerbotWriter");
    PyObject* writer = writer_class != nullptr ? PyObject_CallObject(writer_class, nullptr) : nullptr;
    Py_XDECREF(writer_class);
    if (writer == nullptr)
    {
        return nullptr;
    }

    PyObject* registered = PyDict_New();
    if (registered == nullptr || PyDict_SetItemString(registered, "mesh_writer", writer) != 0)
    {
        Py_DECREF(writer);
        Py_XDECREF(registered);
        return nullptr;
    }

    Py_DECREF(writer);
    return registered;
}

PyObject* plugin_entry_ufp_reader_metadata(PyObject*, PyObject*)
{
    PyObject* translate = import_attr("plugins.UFPReader", "i18n_catalog");
    PyObject* description = translate != nullptr ? PyObject_CallMethod(translate, "i18nc", "ss", "@item:inlistbox", "UltiMaker Format Package") : nullptr;
    Py_XDECREF(translate);
    if (description == nullptr)
    {
        return nullptr;
    }

    PyObject* metadata = Py_BuildValue(
        "{s:[{s:s,s:s,s:O}]}",
        "mesh_reader",
        "mime_type", "application/x-ufp",
        "extension", "ufp",
        "description", description
    );
    Py_DECREF(description);
    return metadata;
}

PyObject* plugin_entry_register_ufp_reader(PyObject*, PyObject* args)
{
    PyObject* app = nullptr;
    if (!PyArg_ParseTuple(args, "O:plugin_entry_register_ufp_reader", &app))
    {
        return nullptr;
    }

    PyObject* sys_module = PyImport_ImportModule("sys");
    PyObject* modules = sys_module != nullptr ? PyObject_GetAttrString(sys_module, "modules") : nullptr;
    PyObject* key = modules != nullptr ? PyDict_GetItemString(modules, "UFPReader.UFPReader") : nullptr;
    Py_XDECREF(modules);
    Py_XDECREF(sys_module);
    if (key == nullptr)
    {
        return PyDict_New();
    }

    PyObject* add_ufp = PyObject_CallMethod(app, "addNonSliceableExtension", "s", ".ufp");
    if (add_ufp == nullptr)
    {
        return nullptr;
    }
    Py_DECREF(add_ufp);

    PyObject* reader_class = import_attr("plugins.UFPReader.UFPReader", "UFPReader");
    PyObject* reader = reader_class != nullptr ? PyObject_CallObject(reader_class, nullptr) : nullptr;
    Py_XDECREF(reader_class);
    if (reader == nullptr)
    {
        return nullptr;
    }

    PyObject* registered = PyDict_New();
    if (registered == nullptr || PyDict_SetItemString(registered, "mesh_reader", reader) != 0)
    {
        Py_DECREF(reader);
        Py_XDECREF(registered);
        return nullptr;
    }

    Py_DECREF(reader);
    return registered;
}

PyObject* plugin_entry_ufp_writer_metadata(PyObject*, PyObject*)
{
    PyObject* sys_module = PyImport_ImportModule("sys");
    PyObject* modules = sys_module != nullptr ? PyObject_GetAttrString(sys_module, "modules") : nullptr;
    PyObject* key = modules != nullptr ? PyDict_GetItemString(modules, "UFPWriter.UFPWriter") : nullptr;
    Py_XDECREF(modules);
    Py_XDECREF(sys_module);
    if (key == nullptr)
    {
        return PyDict_New();
    }

    PyObject* translate = import_attr("plugins.UFPWriter", "i18n_catalog");
    PyObject* description = translate != nullptr ? PyObject_CallMethod(translate, "i18nc", "ss", "@item:inlistbox", "UltiMaker Format Package") : nullptr;
    Py_XDECREF(translate);
    PyObject* mesh_writer = description != nullptr ? import_attr("plugins.UFPWriter", "MeshWriter") : nullptr;
    PyObject* output_mode = mesh_writer != nullptr ? PyObject_GetAttrString(mesh_writer, "OutputMode") : nullptr;
    PyObject* binary_mode = output_mode != nullptr ? PyObject_GetAttrString(output_mode, "BinaryMode") : nullptr;
    Py_XDECREF(output_mode);
    Py_XDECREF(mesh_writer);
    if (description == nullptr || binary_mode == nullptr)
    {
        Py_XDECREF(description);
        Py_XDECREF(binary_mode);
        return nullptr;
    }

    PyObject* metadata = Py_BuildValue(
        "{s:{s:[{s:s,s:O,s:s,s:O}]}}",
        "mesh_writer",
        "output",
        "mime_type", "application/x-ufp",
        "mode", binary_mode,
        "extension", "ufp",
        "description", description
    );
    Py_DECREF(description);
    Py_DECREF(binary_mode);
    return metadata;
}

PyObject* plugin_entry_register_ufp_writer(PyObject*, PyObject* args)
{
    PyObject* app = nullptr;
    if (!PyArg_ParseTuple(args, "O:plugin_entry_register_ufp_writer", &app))
    {
        return nullptr;
    }

    PyObject* sys_module = PyImport_ImportModule("sys");
    PyObject* modules = sys_module != nullptr ? PyObject_GetAttrString(sys_module, "modules") : nullptr;
    PyObject* key = modules != nullptr ? PyDict_GetItemString(modules, "UFPWriter.UFPWriter") : nullptr;
    Py_XDECREF(modules);
    Py_XDECREF(sys_module);
    if (key == nullptr)
    {
        return PyDict_New();
    }

    PyObject* writer_class = import_attr("plugins.UFPWriter.UFPWriter", "UFPWriter");
    PyObject* writer = writer_class != nullptr ? PyObject_CallObject(writer_class, nullptr) : nullptr;
    Py_XDECREF(writer_class);
    if (writer == nullptr)
    {
        return nullptr;
    }

    PyObject* registered = PyDict_New();
    if (registered == nullptr || PyDict_SetItemString(registered, "mesh_writer", writer) != 0)
    {
        Py_DECREF(writer);
        Py_XDECREF(registered);
        return nullptr;
    }

    Py_DECREF(writer);
    return registered;
}

PyObject* plugin_entry_register_machine_settings_action(PyObject*, PyObject* args)
{
    PyObject* app = nullptr;
    if (!PyArg_ParseTuple(args, "O:plugin_entry_register_machine_settings_action", &app))
    {
        return nullptr;
    }

    PyObject* action_class = import_attr("plugins.MachineSettingsAction.MachineSettingsAction", "MachineSettingsAction");
    PyObject* action = action_class != nullptr ? PyObject_CallObject(action_class, nullptr) : nullptr;
    Py_XDECREF(action_class);
    if (action == nullptr)
    {
        return nullptr;
    }

    PyObject* registered = PyDict_New();
    if (registered == nullptr || PyDict_SetItemString(registered, "machine_action", action) != 0)
    {
        Py_DECREF(action);
        Py_XDECREF(registered);
        return nullptr;
    }

    Py_DECREF(action);
    return registered;
}

PyObject* plugin_entry_register_model_checker(PyObject*, PyObject* args)
{
    PyObject* app = nullptr;
    if (!PyArg_ParseTuple(args, "O:plugin_entry_register_model_checker", &app))
    {
        return nullptr;
    }

    PyObject* checker_class = import_attr("plugins.ModelChecker.ModelChecker", "ModelChecker");
    PyObject* checker = checker_class != nullptr ? PyObject_CallObject(checker_class, nullptr) : nullptr;
    Py_XDECREF(checker_class);
    if (checker == nullptr)
    {
        return nullptr;
    }

    PyObject* registered = PyDict_New();
    if (registered == nullptr || PyDict_SetItemString(registered, "extension", checker) != 0)
    {
        Py_DECREF(checker);
        Py_XDECREF(registered);
        return nullptr;
    }

    Py_DECREF(checker);
    return registered;
}

PyObject* plugin_entry_register_slice_info_plugin(PyObject*, PyObject* args)
{
    PyObject* app = nullptr;
    if (!PyArg_ParseTuple(args, "O:plugin_entry_register_slice_info_plugin", &app))
    {
        return nullptr;
    }

    PyObject* extension_class = import_attr("plugins.SliceInfoPlugin.SliceInfo", "SliceInfo");
    PyObject* extension = extension_class != nullptr ? PyObject_CallObject(extension_class, nullptr) : nullptr;
    Py_XDECREF(extension_class);
    if (extension == nullptr)
    {
        return nullptr;
    }

    PyObject* registered = PyDict_New();
    if (registered == nullptr || PyDict_SetItemString(registered, "extension", extension) != 0)
    {
        Py_DECREF(extension);
        Py_XDECREF(registered);
        return nullptr;
    }

    Py_DECREF(extension);
    return registered;
}

PyObject* plugin_entry_register_firmware_updater(PyObject*, PyObject* args)
{
    PyObject* app = nullptr;
    if (!PyArg_ParseTuple(args, "O:plugin_entry_register_firmware_updater", &app))
    {
        return nullptr;
    }

    PyObject* action_class = import_attr("plugins.FirmwareUpdater.FirmwareUpdaterMachineAction", "FirmwareUpdaterMachineAction");
    PyObject* action = action_class != nullptr ? PyObject_CallObject(action_class, nullptr) : nullptr;
    Py_XDECREF(action_class);
    if (action == nullptr)
    {
        return nullptr;
    }

    PyObject* action_list = PyList_New(1);
    if (action_list == nullptr)
    {
        Py_DECREF(action);
        return nullptr;
    }
    PyList_SET_ITEM(action_list, 0, action);

    PyObject* registered = PyDict_New();
    if (registered == nullptr || PyDict_SetItemString(registered, "machine_action", action_list) != 0)
    {
        Py_DECREF(action_list);
        Py_XDECREF(registered);
        return nullptr;
    }

    Py_DECREF(action_list);
    return registered;
}

PyObject* plugin_entry_register_ultimaker_machine_actions(PyObject*, PyObject* args)
{
    PyObject* app = nullptr;
    if (!PyArg_ParseTuple(args, "O:plugin_entry_register_ultimaker_machine_actions", &app))
    {
        return nullptr;
    }

    PyObject* bed_level_class = import_attr("plugins.UltimakerMachineActions.BedLevelMachineAction", "BedLevelMachineAction");
    PyObject* bed_level = bed_level_class != nullptr ? PyObject_CallObject(bed_level_class, nullptr) : nullptr;
    Py_XDECREF(bed_level_class);
    PyObject* umo_upgrade_class = bed_level != nullptr ? import_attr("plugins.UltimakerMachineActions.UMOUpgradeSelection", "UMOUpgradeSelection") : nullptr;
    PyObject* umo_upgrade = umo_upgrade_class != nullptr ? PyObject_CallObject(umo_upgrade_class, nullptr) : nullptr;
    Py_XDECREF(umo_upgrade_class);
    if (bed_level == nullptr || umo_upgrade == nullptr)
    {
        Py_XDECREF(bed_level);
        Py_XDECREF(umo_upgrade);
        return nullptr;
    }

    PyObject* action_list = PyList_New(2);
    if (action_list == nullptr)
    {
        Py_DECREF(bed_level);
        Py_DECREF(umo_upgrade);
        return nullptr;
    }
    PyList_SET_ITEM(action_list, 0, bed_level);
    PyList_SET_ITEM(action_list, 1, umo_upgrade);

    PyObject* registered = PyDict_New();
    if (registered == nullptr || PyDict_SetItemString(registered, "machine_action", action_list) != 0)
    {
        Py_DECREF(action_list);
        Py_XDECREF(registered);
        return nullptr;
    }

    Py_DECREF(action_list);
    return registered;
}

PyObject* plugin_entry_legacy_profile_reader_metadata(PyObject*, PyObject*)
{
    PyObject* translate = import_attr("plugins.LegacyProfileReader", "catalog");
    PyObject* description = translate != nullptr ? PyObject_CallMethod(translate, "i18nc", "ss", "@item:inlistbox", "Cura 15.04 profiles") : nullptr;
    Py_XDECREF(translate);
    if (description == nullptr)
    {
        return nullptr;
    }

    PyObject* metadata = Py_BuildValue(
        "{s:[{s:s,s:O}]}",
        "profile_reader",
        "extension", "ini",
        "description", description
    );
    Py_DECREF(description);
    return metadata;
}

PyObject* plugin_entry_register_legacy_profile_reader(PyObject*, PyObject* args)
{
    PyObject* app = nullptr;
    if (!PyArg_ParseTuple(args, "O:plugin_entry_register_legacy_profile_reader", &app))
    {
        return nullptr;
    }

    PyObject* reader_class = import_attr("plugins.LegacyProfileReader.LegacyProfileReader", "LegacyProfileReader");
    PyObject* reader = reader_class != nullptr ? PyObject_CallObject(reader_class, nullptr) : nullptr;
    Py_XDECREF(reader_class);
    if (reader == nullptr)
    {
        return nullptr;
    }

    PyObject* registered = PyDict_New();
    if (registered == nullptr || PyDict_SetItemString(registered, "profile_reader", reader) != 0)
    {
        Py_DECREF(reader);
        Py_XDECREF(registered);
        return nullptr;
    }

    Py_DECREF(reader);
    return registered;
}

PyObject* plugin_entry_per_object_settings_tool_metadata(PyObject*, PyObject*)
{
    PyObject* translate = import_attr("plugins.PerObjectSettingsTool", "i18n_catalog");
    PyObject* name = translate != nullptr ? PyObject_CallMethod(translate, "i18nc", "ss", "@label", "Per Model Settings") : nullptr;
    PyObject* description = name != nullptr ? PyObject_CallMethod(translate, "i18nc", "ss", "@info:tooltip", "Configure Per Model Settings") : nullptr;
    Py_XDECREF(translate);
    if (name == nullptr || description == nullptr)
    {
        Py_XDECREF(name);
        Py_XDECREF(description);
        return nullptr;
    }

    PyObject* metadata = Py_BuildValue(
        "{s:{s:O,s:O,s:s,s:s,s:i}}",
        "tool",
        "name", name,
        "description", description,
        "icon", "MeshType",
        "tool_panel", "PerObjectSettingsPanel.qml",
        "weight", 3
    );
    Py_DECREF(name);
    Py_DECREF(description);
    return metadata;
}

PyObject* plugin_entry_register_per_object_settings_tool(PyObject*, PyObject* args)
{
    PyObject* app = nullptr;
    if (!PyArg_ParseTuple(args, "O:plugin_entry_register_per_object_settings_tool", &app))
    {
        return nullptr;
    }

    PyObject* register_type = import_attr("plugins.PerObjectSettingsTool", "qmlRegisterType");
    PyObject* handler_class = register_type != nullptr ? import_attr("plugins.PerObjectSettingsTool.PerObjectSettingVisibilityHandler", "PerObjectSettingVisibilityHandler") : nullptr;
    PyObject* register_result = handler_class != nullptr ? PyObject_CallFunction(register_type, "Osiis", handler_class, "Cura", 1, 0, "PerObjectSettingVisibilityHandler") : nullptr;
    Py_XDECREF(register_type);
    Py_XDECREF(handler_class);
    if (register_result == nullptr)
    {
        return nullptr;
    }
    Py_DECREF(register_result);

    PyObject* tool_class = import_attr("plugins.PerObjectSettingsTool.PerObjectSettingsTool", "PerObjectSettingsTool");
    PyObject* tool = tool_class != nullptr ? PyObject_CallObject(tool_class, nullptr) : nullptr;
    Py_XDECREF(tool_class);
    if (tool == nullptr)
    {
        return nullptr;
    }

    PyObject* registered = PyDict_New();
    if (registered == nullptr || PyDict_SetItemString(registered, "tool", tool) != 0)
    {
        Py_DECREF(tool);
        Py_XDECREF(registered);
        return nullptr;
    }

    Py_DECREF(tool);
    return registered;
}

PyObject* plugin_entry_paint_tool_metadata(PyObject*, PyObject*)
{
    PyObject* translate = import_attr("plugins.PaintTool", "i18n_catalog");
    PyObject* tool_name = translate != nullptr ? PyObject_CallMethod(translate, "i18nc", "ss", "@action:button", "Paint") : nullptr;
    PyObject* tool_description = tool_name != nullptr ? PyObject_CallMethod(translate, "i18nc", "ss", "@info:tooltip", "Paint Model") : nullptr;
    PyObject* view_name = tool_description != nullptr ? PyObject_CallMethod(translate, "i18nc", "ss", "@item:inmenu", "Paint view") : nullptr;
    Py_XDECREF(translate);
    if (tool_name == nullptr || tool_description == nullptr || view_name == nullptr)
    {
        Py_XDECREF(tool_name);
        Py_XDECREF(tool_description);
        Py_XDECREF(view_name);
        return nullptr;
    }

    PyObject* metadata = Py_BuildValue(
        "{s:{s:O,s:O,s:s,s:s,s:i},s:{s:O,s:i,s:O}}",
        "tool",
        "name", tool_name,
        "description", tool_description,
        "icon", "Brush",
        "tool_panel", "PaintTool.qml",
        "weight", 0,
        "view",
        "name", view_name,
        "weight", 0,
        "visible", Py_False
    );
    Py_DECREF(tool_name);
    Py_DECREF(tool_description);
    Py_DECREF(view_name);
    return metadata;
}

PyObject* plugin_entry_register_paint_tool(PyObject*, PyObject* args)
{
    PyObject* app = nullptr;
    if (!PyArg_ParseTuple(args, "O:plugin_entry_register_paint_tool", &app))
    {
        return nullptr;
    }

    PyObject* register_type = import_attr("plugins.PaintTool", "qmlRegisterUncreatableType");
    PyObject* tool_class = register_type != nullptr ? import_attr("plugins.PaintTool.PaintTool", "PaintTool") : nullptr;
    PyObject* brush = tool_class != nullptr ? PyObject_GetAttrString(tool_class, "Brush") : nullptr;
    PyObject* paint = brush != nullptr ? PyObject_GetAttrString(tool_class, "Paint") : nullptr;
    PyObject* brush_result = paint != nullptr ? PyObject_CallFunction(register_type, "Osiiss", brush, "Cura", 1, 0, "This is an enumeration class", "PaintToolBrush") : nullptr;
    PyObject* paint_result = brush_result != nullptr ? PyObject_CallFunction(register_type, "Osiiss", paint, "Cura", 1, 0, "This is an enumeration class", "PaintToolState") : nullptr;
    Py_XDECREF(register_type);
    Py_XDECREF(brush);
    Py_XDECREF(paint);
    if (brush_result == nullptr || paint_result == nullptr)
    {
        Py_XDECREF(brush_result);
        Py_XDECREF(paint_result);
        Py_XDECREF(tool_class);
        return nullptr;
    }
    Py_DECREF(brush_result);
    Py_DECREF(paint_result);

    PyObject* view_class = import_attr("plugins.PaintTool.PaintView", "PaintView");
    PyObject* view = view_class != nullptr ? PyObject_CallObject(view_class, nullptr) : nullptr;
    Py_XDECREF(view_class);
    PyObject* tool = view != nullptr ? PyObject_CallFunctionObjArgs(tool_class, view, nullptr) : nullptr;
    Py_XDECREF(tool_class);
    if (view == nullptr || tool == nullptr)
    {
        Py_XDECREF(view);
        Py_XDECREF(tool);
        return nullptr;
    }

    PyObject* registered = PyDict_New();
    if (registered == nullptr || PyDict_SetItemString(registered, "tool", tool) != 0 || PyDict_SetItemString(registered, "view", view) != 0)
    {
        Py_DECREF(tool);
        Py_DECREF(view);
        Py_XDECREF(registered);
        return nullptr;
    }

    Py_DECREF(tool);
    Py_DECREF(view);
    return registered;
}

PyObject* plugin_entry_support_eraser_metadata(PyObject*, PyObject*)
{
    PyObject* translate = import_attr("plugins.SupportEraser", "i18n_catalog");
    PyObject* name = translate != nullptr ? PyObject_CallMethod(translate, "i18nc", "ss", "@label", "Support Blocker") : nullptr;
    PyObject* description = name != nullptr ? PyObject_CallMethod(translate, "i18nc", "ss", "@info:tooltip", "Create a volume in which supports are not printed.") : nullptr;
    Py_XDECREF(translate);
    if (name == nullptr || description == nullptr)
    {
        Py_XDECREF(name);
        Py_XDECREF(description);
        return nullptr;
    }

    PyObject* metadata = Py_BuildValue(
        "{s:{s:O,s:O,s:s,s:i}}",
        "tool",
        "name", name,
        "description", description,
        "icon", "SupportBlocker",
        "weight", 4
    );
    Py_DECREF(name);
    Py_DECREF(description);
    return metadata;
}

PyObject* plugin_entry_register_support_eraser(PyObject*, PyObject* args)
{
    PyObject* app = nullptr;
    if (!PyArg_ParseTuple(args, "O:plugin_entry_register_support_eraser", &app))
    {
        return nullptr;
    }

    PyObject* tool_class = import_attr("plugins.SupportEraser.SupportEraser", "SupportEraser");
    PyObject* tool = tool_class != nullptr ? PyObject_CallObject(tool_class, nullptr) : nullptr;
    Py_XDECREF(tool_class);
    if (tool == nullptr)
    {
        return nullptr;
    }

    PyObject* registered = PyDict_New();
    if (registered == nullptr || PyDict_SetItemString(registered, "tool", tool) != 0)
    {
        Py_DECREF(tool);
        Py_XDECREF(registered);
        return nullptr;
    }

    Py_DECREF(tool);
    return registered;
}

PyObject* plugin_entry_trimesh_reader_metadata(PyObject*, PyObject*)
{
    PyObject* translate = import_attr("plugins.TrimeshReader", "i18n_catalog");
    PyObject* ctm = translate != nullptr ? PyObject_CallMethod(translate, "i18nc", "ss", "@item:inlistbox 'Open' is part of the name of this file format.", "Open Compressed Triangle Mesh") : nullptr;
    PyObject* dae = ctm != nullptr ? PyObject_CallMethod(translate, "i18nc", "ss", "@item:inlistbox", "COLLADA Digital Asset Exchange") : nullptr;
    PyObject* glb = dae != nullptr ? PyObject_CallMethod(translate, "i18nc", "ss", "@item:inlistbox", "glTF Binary") : nullptr;
    PyObject* gltf = glb != nullptr ? PyObject_CallMethod(translate, "i18nc", "ss", "@item:inlistbox", "glTF Embedded JSON") : nullptr;
    PyObject* ply = gltf != nullptr ? PyObject_CallMethod(translate, "i18nc", "ss", "@item:inlistbox", "Stanford Triangle Format") : nullptr;
    PyObject* zae = ply != nullptr ? PyObject_CallMethod(translate, "i18nc", "ss", "@item:inlistbox", "Compressed COLLADA Digital Asset Exchange") : nullptr;
    Py_XDECREF(translate);
    if (ctm == nullptr || dae == nullptr || glb == nullptr || gltf == nullptr || ply == nullptr || zae == nullptr)
    {
        Py_XDECREF(ctm);
        Py_XDECREF(dae);
        Py_XDECREF(glb);
        Py_XDECREF(gltf);
        Py_XDECREF(ply);
        Py_XDECREF(zae);
        return nullptr;
    }

    PyObject* metadata = Py_BuildValue(
        "{s:[{s:s,s:O},{s:s,s:O},{s:s,s:O},{s:s,s:O},{s:s,s:O},{s:s,s:O}]}",
        "mesh_reader",
        "extension", "ctm", "description", ctm,
        "extension", "dae", "description", dae,
        "extension", "glb", "description", glb,
        "extension", "gltf", "description", gltf,
        "extension", "ply", "description", ply,
        "extension", "zae", "description", zae
    );
    Py_DECREF(ctm);
    Py_DECREF(dae);
    Py_DECREF(glb);
    Py_DECREF(gltf);
    Py_DECREF(ply);
    Py_DECREF(zae);
    return metadata;
}

PyObject* plugin_entry_register_trimesh_reader(PyObject*, PyObject* args)
{
    PyObject* app = nullptr;
    if (!PyArg_ParseTuple(args, "O:plugin_entry_register_trimesh_reader", &app))
    {
        return nullptr;
    }

    PyObject* reader_class = import_attr("plugins.TrimeshReader.TrimeshReader", "TrimeshReader");
    PyObject* reader = reader_class != nullptr ? PyObject_CallObject(reader_class, nullptr) : nullptr;
    Py_XDECREF(reader_class);
    if (reader == nullptr)
    {
        return nullptr;
    }

    PyObject* registered = PyDict_New();
    if (registered == nullptr || PyDict_SetItemString(registered, "mesh_reader", reader) != 0)
    {
        Py_DECREF(reader);
        Py_XDECREF(registered);
        return nullptr;
    }

    Py_DECREF(reader);
    return registered;
}

PyObject* plugin_entry_gcode_profile_reader_metadata(PyObject*, PyObject*)
{
    PyObject* translate = import_attr("plugins.GCodeProfileReader", "catalog");
    PyObject* description = translate != nullptr ? PyObject_CallMethod(translate, "i18nc", "ss", "@item:inlistbox", "G-code File") : nullptr;
    Py_XDECREF(translate);
    if (description == nullptr)
    {
        return nullptr;
    }

    PyObject* metadata = Py_BuildValue("{s:[{s:s,s:O}]}", "profile_reader", "extension", "gcode", "description", description);
    Py_DECREF(description);
    return metadata;
}

PyObject* plugin_entry_register_gcode_profile_reader(PyObject*, PyObject* args)
{
    PyObject* app = nullptr;
    if (!PyArg_ParseTuple(args, "O:plugin_entry_register_gcode_profile_reader", &app))
    {
        return nullptr;
    }

    PyObject* reader_class = import_attr("plugins.GCodeProfileReader.GCodeProfileReader", "GCodeProfileReader");
    PyObject* reader = reader_class != nullptr ? PyObject_CallObject(reader_class, nullptr) : nullptr;
    Py_XDECREF(reader_class);
    if (reader == nullptr)
    {
        return nullptr;
    }

    PyObject* registered = PyDict_New();
    if (registered == nullptr || PyDict_SetItemString(registered, "profile_reader", reader) != 0)
    {
        Py_DECREF(reader);
        Py_XDECREF(registered);
        return nullptr;
    }

    Py_DECREF(reader);
    return registered;
}

PyObject* plugin_entry_3mf_reader_metadata(PyObject*, PyObject*)
{
    PyObject* sys_module = PyImport_ImportModule("sys");
    PyObject* modules = sys_module != nullptr ? PyObject_GetAttrString(sys_module, "modules") : nullptr;
    PyObject* key = modules != nullptr ? PyDict_GetItemString(modules, "3MFReader.ThreeMFReader") : nullptr;
    Py_XDECREF(modules);
    Py_XDECREF(sys_module);
    if (key == nullptr)
    {
        return PyDict_New();
    }

    PyObject* translate = import_attr("plugins.3MFReader", "catalog");
    PyObject* description = translate != nullptr ? PyObject_CallMethod(translate, "i18nc", "ss", "@item:inlistbox", "3MF File") : nullptr;
    Py_XDECREF(translate);
    if (description == nullptr)
    {
        return nullptr;
    }

    PyObject* metadata = Py_BuildValue(
        "{s:[{s:s,s:O}],s:[{s:s,s:O}]}",
        "mesh_reader",
        "extension", "3mf",
        "description", description,
        "workspace_reader",
        "extension", "3mf",
        "description", description
    );
    Py_DECREF(description);
    return metadata;
}

PyObject* plugin_entry_register_3mf_reader(PyObject*, PyObject* args)
{
    PyObject* app = nullptr;
    if (!PyArg_ParseTuple(args, "O:plugin_entry_register_3mf_reader", &app))
    {
        return nullptr;
    }

    PyObject* sys_module = PyImport_ImportModule("sys");
    PyObject* modules = sys_module != nullptr ? PyObject_GetAttrString(sys_module, "modules") : nullptr;
    PyObject* key = modules != nullptr ? PyDict_GetItemString(modules, "3MFReader.ThreeMFReader") : nullptr;
    Py_XDECREF(modules);
    Py_XDECREF(sys_module);
    if (key == nullptr)
    {
        return PyDict_New();
    }

    PyObject* mesh_reader_class = import_attr("plugins.3MFReader.ThreeMFReader", "ThreeMFReader");
    PyObject* mesh_reader = mesh_reader_class != nullptr ? PyObject_CallObject(mesh_reader_class, nullptr) : nullptr;
    Py_XDECREF(mesh_reader_class);
    PyObject* workspace_reader_class = mesh_reader != nullptr ? import_attr("plugins.3MFReader.ThreeMFWorkspaceReader", "ThreeMFWorkspaceReader") : nullptr;
    PyObject* workspace_reader = workspace_reader_class != nullptr ? PyObject_CallObject(workspace_reader_class, nullptr) : nullptr;
    Py_XDECREF(workspace_reader_class);
    if (mesh_reader == nullptr || workspace_reader == nullptr)
    {
        Py_XDECREF(mesh_reader);
        Py_XDECREF(workspace_reader);
        return nullptr;
    }

    PyObject* registered = PyDict_New();
    if (registered == nullptr || PyDict_SetItemString(registered, "mesh_reader", mesh_reader) != 0 || PyDict_SetItemString(registered, "workspace_reader", workspace_reader) != 0)
    {
        Py_DECREF(mesh_reader);
        Py_DECREF(workspace_reader);
        Py_XDECREF(registered);
        return nullptr;
    }

    Py_DECREF(mesh_reader);
    Py_DECREF(workspace_reader);
    return registered;
}

PyObject* bridge_event(PyObject*, PyObject* args)
{
    const char* name = nullptr;
    PyObject* payload = Py_None;
    if (!PyArg_ParseTuple(args, "s|O:bridge_event", &name, &payload))
    {
        return nullptr;
    }
    if (!is_marketplace_translation_name(name))
    {
        PyErr_SetString(PyExc_ValueError, "native event bridge is limited to Marketplace plugin translation events");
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
    if (!is_marketplace_translation_kind(kind))
    {
        PyErr_SetString(PyExc_ValueError, "native handle wrappers are limited to Marketplace plugin translation");
        return nullptr;
    }
    return Py_BuildValue("{s:s,s:O,s:s}", "kind", kind, "id", identifier, "owner", "native_core");
}

