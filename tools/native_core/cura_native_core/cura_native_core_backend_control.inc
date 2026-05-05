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
    NativeSceneRegistryState* scene_registry = nullptr;
    if (sync_scene_registry(scene, &scene_registry, 0) != 0)
    {
        return nullptr;
    }

    std::map<long, long> counts;
    for (const std::uint64_t handle : scene_registry->traversal_handles)
    {
        auto node_entry = scene_registry->nodes.find(handle);
        if (node_entry == scene_registry->nodes.end())
        {
            continue;
        }
        if (!node_entry->second.is_sliceable || !node_entry->second.has_build_plate)
        {
            continue;
        }
        counts[node_entry->second.build_plate] += 1;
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

PyObject* backend_store_layer_message(PyObject*, PyObject* args)
{
    PyObject* backend = nullptr;
    PyObject* message = nullptr;
    if (!PyArg_ParseTuple(args, "OO:backend_store_layer_message", &backend, &message))
    {
        return nullptr;
    }

    PyObject* stored_layer_data = PyObject_GetAttrString(backend, "_stored_layer_data");
    if (stored_layer_data == nullptr)
    {
        return nullptr;
    }
    PyObject* append_result = PyObject_CallMethod(stored_layer_data, "append", "O", message);
    Py_DECREF(stored_layer_data);
    if (append_result == nullptr)
    {
        return nullptr;
    }
    Py_DECREF(append_result);
    Py_RETURN_NONE;
}

PyObject* backend_store_optimized_layer_message(PyObject*, PyObject* args)
{
    PyObject* backend = nullptr;
    PyObject* message = nullptr;
    if (!PyArg_ParseTuple(args, "OO:backend_store_optimized_layer_message", &backend, &message))
    {
        return nullptr;
    }

    PyObject* build_plate = PyObject_GetAttrString(backend, "_start_slice_job_build_plate");
    if (build_plate == nullptr)
    {
        return nullptr;
    }
    if (build_plate == Py_None)
    {
        Py_DECREF(build_plate);
        Py_RETURN_NONE;
    }

    PyObject* stored_optimized_layer_data = PyObject_GetAttrString(backend, "_stored_optimized_layer_data");
    if (stored_optimized_layer_data == nullptr)
    {
        Py_DECREF(build_plate);
        return nullptr;
    }

    PyObject* layers = PyObject_GetItem(stored_optimized_layer_data, build_plate);
    if (layers == nullptr)
    {
        PyErr_Clear();
        layers = PyList_New(0);
        if (layers == nullptr || PyObject_SetItem(stored_optimized_layer_data, build_plate, layers) != 0)
        {
            Py_XDECREF(layers);
            Py_DECREF(stored_optimized_layer_data);
            Py_DECREF(build_plate);
            return nullptr;
        }
    }

    PyObject* append_result = PyObject_CallMethod(layers, "append", "O", message);
    Py_DECREF(layers);
    Py_DECREF(stored_optimized_layer_data);
    Py_DECREF(build_plate);
    if (append_result == nullptr)
    {
        return nullptr;
    }
    Py_DECREF(append_result);
    Py_RETURN_NONE;
}

PyObject* backend_handle_progress_message(PyObject*, PyObject* args)
{
    PyObject* backend = nullptr;
    PyObject* message = nullptr;
    if (!PyArg_ParseTuple(args, "OO:backend_handle_progress_message", &backend, &message))
    {
        return nullptr;
    }

    PyObject* amount = PyObject_GetAttrString(message, "amount");
    PyObject* processing_progress = PyObject_GetAttrString(backend, "processingProgress");
    PyObject* emit_result = (amount != nullptr && processing_progress != nullptr) ? PyObject_CallMethod(processing_progress, "emit", "O", amount) : nullptr;
    Py_XDECREF(amount);
    Py_XDECREF(processing_progress);
    if (emit_result == nullptr)
    {
        return nullptr;
    }
    Py_DECREF(emit_result);
    if (set_backend_state(backend, "Processing") != 0)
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

PyObject* backend_force_slice(PyObject*, PyObject* args)
{
    PyObject* backend = nullptr;
    if (!PyArg_ParseTuple(args, "O:backend_force_slice", &backend))
    {
        return nullptr;
    }

    PyObject* mark_result = PyObject_CallMethod(backend, "markSliceAll", nullptr);
    PyObject* slice_result = mark_result != nullptr ? PyObject_CallMethod(backend, "slice", nullptr) : nullptr;
    Py_XDECREF(mark_result);
    if (slice_result == nullptr)
    {
        return nullptr;
    }
    Py_DECREF(slice_result);
    Py_RETURN_NONE;
}

PyObject* backend_create_snapshot(PyObject*, PyObject* args)
{
    PyObject* backend = nullptr;
    if (!PyArg_ParseTuple(args, "O:backend_create_snapshot", &backend))
    {
        return nullptr;
    }

    if (PyObject_SetAttrString(backend, "_snapshot", Py_None) != 0)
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

    PyObject* is_visible = PyObject_GetAttrString(application, "isVisible");
    Py_DECREF(application);
    const int visible = is_visible != nullptr ? PyObject_IsTrue(is_visible) : -1;
    Py_XDECREF(is_visible);
    if (visible < 0)
    {
        return nullptr;
    }
    if (!visible)
    {
        if (call_logger_log("w", "Can't create snapshot when renderer not initialized.") != 0)
        {
            return nullptr;
        }
        Py_RETURN_NONE;
    }

    if (call_logger_log("i", "Creating thumbnail image (just before slice)...") != 0)
    {
        return nullptr;
    }

    PyObject* snapshot_type = import_attr("cura.Snapshot", "Snapshot");
    PyObject* snapshot = snapshot_type != nullptr ? PyObject_CallMethod(snapshot_type, "snapshot", "ii", 300, 300) : nullptr;
    Py_XDECREF(snapshot_type);
    if (snapshot == nullptr)
    {
        if (call_logger_log_exception("w", "Failed to create snapshot image") != 0)
        {
            return nullptr;
        }
        PyErr_Clear();
        Py_RETURN_NONE;
    }

    if (PyObject_SetAttrString(backend, "_snapshot", snapshot) != 0)
    {
        Py_DECREF(snapshot);
        return nullptr;
    }
    Py_DECREF(snapshot);
    Py_RETURN_NONE;
}

PyObject* backend_get_latest_snapshot(PyObject*, PyObject* args)
{
    PyObject* backend = nullptr;
    if (!PyArg_ParseTuple(args, "O:backend_get_latest_snapshot", &backend))
    {
        return nullptr;
    }
    return PyObject_GetAttrString(backend, "_snapshot");
}

PyObject* backend_report_error(PyObject*, PyObject* args)
{
    PyObject* backend = nullptr;
    PyObject* message_id = nullptr;
    PyObject* action_id = nullptr;
    if (!PyArg_ParseTuple(args, "OOO:backend_report_error", &backend, &message_id, &action_id))
    {
        return nullptr;
    }

    PyObject* url_type = import_attr("PyQt6.QtCore", "QUrl");
    PyObject* url = url_type != nullptr ? PyObject_CallFunction(url_type, "s", "https://github.com/Ultimaker/Cura/issues/new/choose") : nullptr;
    Py_XDECREF(url_type);
    if (url == nullptr)
    {
        return nullptr;
    }

    PyObject* desktop_services = import_attr("PyQt6.QtGui", "QDesktopServices");
    PyObject* result = (desktop_services != nullptr) ? PyObject_CallMethod(desktop_services, "openUrl", "O", url) : nullptr;
    Py_DECREF(url);
    Py_XDECREF(desktop_services);
    if (result == nullptr)
    {
        return nullptr;
    }
    Py_DECREF(result);
    Py_RETURN_NONE;
}

PyObject* backend_on_setting_changed(PyObject*, PyObject* args)
{
    PyObject* backend = nullptr;
    PyObject* instance = nullptr;
    const char* property = nullptr;
    if (!PyArg_ParseTuple(args, "OOs:backend_on_setting_changed", &backend, &instance, &property))
    {
        return nullptr;
    }

    if (std::strcmp(property, "value") == 0)
    {
        PyObject* needs_slicing_result = PyObject_CallMethod(backend, "needsSlicing", nullptr);
        PyObject* changed_result = needs_slicing_result != nullptr ? PyObject_CallMethod(backend, "_onChanged", nullptr) : nullptr;
        Py_XDECREF(needs_slicing_result);
        if (changed_result == nullptr)
        {
            return nullptr;
        }
        Py_DECREF(changed_result);
    }
    else if (std::strcmp(property, "validationState") == 0)
    {
        PyObject* use_timer = PyObject_GetAttrString(backend, "_use_timer");
        const int timer_enabled = use_timer != nullptr ? PyObject_IsTrue(use_timer) : -1;
        Py_XDECREF(use_timer);
        if (timer_enabled < 0)
        {
            return nullptr;
        }
        if (timer_enabled)
        {
            PyObject* change_timer = PyObject_GetAttrString(backend, "_change_timer");
            PyObject* stop_result = change_timer != nullptr ? PyObject_CallMethod(change_timer, "stop", nullptr) : nullptr;
            Py_XDECREF(change_timer);
            if (stop_result == nullptr)
            {
                return nullptr;
            }
            Py_DECREF(stop_result);
        }
    }

    Py_RETURN_NONE;
}

PyObject* backend_on_message_action_triggered(PyObject*, PyObject* args)
{
    PyObject* backend = nullptr;
    PyObject* message = nullptr;
    const char* action = nullptr;
    if (!PyArg_ParseTuple(args, "OOs:backend_on_message_action_triggered", &backend, &message, &action))
    {
        return nullptr;
    }

    const bool disable = std::strcmp(action, "disable_extruders") == 0;
    const bool enable = std::strcmp(action, "enable_extruders") == 0;
    if (!disable && !enable)
    {
        Py_RETURN_NONE;
    }

    PyObject* hide_result = PyObject_CallMethod(message, "hide", nullptr);
    if (hide_result == nullptr)
    {
        return nullptr;
    }
    Py_DECREF(hide_result);

    PyObject* application_type = import_attr("cura.CuraApplication", "CuraApplication");
    PyObject* application = application_type != nullptr ? PyObject_CallMethod(application_type, "getInstance", nullptr) : nullptr;
    Py_XDECREF(application_type);
    if (application == nullptr)
    {
        return nullptr;
    }
    PyObject* machine_manager = PyObject_CallMethod(application, "getMachineManager", nullptr);
    Py_DECREF(application);
    PyObject* extruders = PyObject_GetAttrString(backend, disable ? "_unused_extruders" : "_required_extruders");
    PyObject* extruder_sequence = extruders != nullptr ? PySequence_Fast(extruders, "extruder list must be a sequence") : nullptr;
    Py_XDECREF(extruders);
    if (machine_manager == nullptr || extruder_sequence == nullptr)
    {
        Py_XDECREF(machine_manager);
        Py_XDECREF(extruder_sequence);
        return nullptr;
    }

    const Py_ssize_t count = PySequence_Fast_GET_SIZE(extruder_sequence);
    for (Py_ssize_t index = 0; index < count; ++index)
    {
        PyObject* extruder = PySequence_Fast_GET_ITEM(extruder_sequence, index);
        PyObject* enabled = enable ? Py_True : Py_False;
        PyObject* result = PyObject_CallMethod(machine_manager, "setExtruderEnabled", "OO", extruder, enabled);
        if (result == nullptr)
        {
            Py_DECREF(machine_manager);
            Py_DECREF(extruder_sequence);
            return nullptr;
        }
        Py_DECREF(result);
    }

    Py_DECREF(machine_manager);
    Py_DECREF(extruder_sequence);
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

PyObject* backend_reset_slice_time_stats(PyObject*, PyObject* args)
{
    PyObject* backend = nullptr;
    if (!PyArg_ParseTuple(args, "O:backend_reset_slice_time_stats", &backend))
    {
        return nullptr;
    }

    if (PyObject_SetAttrString(backend, "_time_start_process", Py_None) != 0 ||
        PyObject_SetAttrString(backend, "_time_send_message", Py_None) != 0 ||
        PyObject_SetAttrString(backend, "_time_end_slice", Py_None) != 0)
    {
        return nullptr;
    }

    Py_RETURN_NONE;
}

PyObject* backend_reset_and_return_slice_time_stats(PyObject*, PyObject* args)
{
    PyObject* backend = nullptr;
    if (!PyArg_ParseTuple(args, "O:backend_reset_and_return_slice_time_stats", &backend))
    {
        return nullptr;
    }

    PyObject* start_time = PyObject_GetAttrString(backend, "_time_start_process");
    PyObject* send_time = PyObject_GetAttrString(backend, "_time_send_message");
    PyObject* end_time = PyObject_GetAttrString(backend, "_time_end_slice");
    if (start_time == nullptr || send_time == nullptr || end_time == nullptr)
    {
        Py_XDECREF(end_time);
        Py_XDECREF(send_time);
        Py_XDECREF(start_time);
        return nullptr;
    }

    PyObject* snapshot = Py_BuildValue(
        "{s:O,s:O,s:O}",
        "time_start_process", start_time,
        "time_send_message", send_time,
        "time_end_slice", end_time
    );
    Py_DECREF(end_time);
    Py_DECREF(send_time);
    Py_DECREF(start_time);
    if (snapshot == nullptr)
    {
        return nullptr;
    }

    PyObject* native_core = import_attr("cura.Native", "_cura_native_core");
    PyObject* reset_result = native_core != nullptr ? PyObject_CallMethod(native_core, "backend_reset_slice_time_stats", "O", backend) : nullptr;
    Py_XDECREF(native_core);
    if (reset_result == nullptr)
    {
        Py_DECREF(snapshot);
        return nullptr;
    }
    Py_DECREF(reset_result);
    return snapshot;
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

