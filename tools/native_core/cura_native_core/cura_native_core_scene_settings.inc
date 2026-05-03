PyObject* get_scene_depth_first_iterator(PyObject* scene);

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
    PyObject* scene = nullptr;
    if (!PyArg_ParseTuple(args, "O:build_scene_graph", &scene))
    {
        return nullptr;
    }
    PyObject* scene_root = PyObject_CallMethod(scene, "getRoot", nullptr);
    if (scene_root == nullptr)
    {
        return nullptr;
    }
    PyObject* iterator = get_scene_depth_first_iterator(scene);
    if (iterator == nullptr)
    {
        Py_DECREF(scene_root);
        return nullptr;
    }
    PyObject* children = PyDict_New();
    PyObject* roots = PyList_New(0);
    PyObject* build_plates = PyDict_New();
    Py_ssize_t node_count = 0;
    PyObject* node = nullptr;
    auto cleanup_and_fail = [&](PyObject* current_node, PyObject* parent, PyObject* build_plate_number) -> PyObject* {
        Py_XDECREF(build_plate_number);
        Py_XDECREF(parent);
        Py_XDECREF(current_node);
        Py_DECREF(iterator);
        Py_DECREF(scene_root);
        Py_DECREF(children);
        Py_DECREF(roots);
        Py_DECREF(build_plates);
        return nullptr;
    };
    while ((node = PyIter_Next(iterator)) != nullptr)
    {
        const int is_scene_root = PyObject_RichCompareBool(node, scene_root, Py_EQ);
        if (is_scene_root < 0)
        {
            return cleanup_and_fail(node, nullptr, nullptr);
        }
        if (is_scene_root == 1)
        {
            Py_DECREF(node);
            continue;
        }

        PyObject* node_id = node;
        PyObject* parent = call_node_method(node, "getParent");
        if (parent == nullptr)
        {
            return cleanup_and_fail(node, parent, nullptr);
        }
        node_count++;
        PyObject* build_plate_number = call_node_decoration(node, "getBuildPlateNumber");
        if (build_plate_number == nullptr)
        {
            return cleanup_and_fail(node, parent, nullptr);
        }
        const int parent_is_scene_root = parent != Py_None ? PyObject_RichCompareBool(parent, scene_root, Py_EQ) : 0;
        if (parent_is_scene_root < 0)
        {
            return cleanup_and_fail(node, parent, build_plate_number);
        }
        if (parent == Py_None || parent_is_scene_root == 1)
        {
            PyList_Append(roots, node_id);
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
            PyList_Append(child_list, node_id);
        }
        if (build_plate_number != nullptr && build_plate_number != Py_None)
        {
            const long bp = PyLong_AsLong(build_plate_number);
            if (!PyErr_Occurred())
            {
                PyObject* bp_key = PyLong_FromLong(bp);
                PyObject* plate_list = PyDict_GetItem(build_plates, bp_key);
                if (plate_list == nullptr)
                {
                    plate_list = PyList_New(0);
                    PyDict_SetItem(build_plates, bp_key, plate_list);
                    Py_DECREF(plate_list);
                }
                PyList_Append(plate_list, node_id);
                Py_DECREF(bp_key);
            }
        }
        Py_XDECREF(parent);
        Py_XDECREF(build_plate_number);
        Py_DECREF(node);
    }
    if (PyErr_Occurred())
    {
        return cleanup_and_fail(nullptr, nullptr, nullptr);
    }
    Py_DECREF(iterator);
    Py_DECREF(scene_root);
    PyObject* result = PyDict_New();
    PyObject* node_count_py = PyLong_FromSsize_t(node_count);
    PyDict_SetItemString(result, "node_count", node_count_py);
    PyDict_SetItemString(result, "root_ids", roots);
    PyDict_SetItemString(result, "children", children);
    PyDict_SetItemString(result, "build_plates", build_plates);
    Py_DECREF(node_count_py);
    Py_DECREF(roots);
    Py_DECREF(children);
    Py_DECREF(build_plates);
    return result;
}

PyObject* filter_build_plate(PyObject*, PyObject* args)
{
    PyObject* scene = nullptr;
    long plate = 0;
    if (!PyArg_ParseTuple(args, "Ol:filter_build_plate", &scene, &plate))
    {
        return nullptr;
    }
    PyObject* iterator = get_scene_depth_first_iterator(scene);
    if (iterator == nullptr)
    {
        return nullptr;
    }
    PyObject* result = PyList_New(0);
    if (result == nullptr)
    {
        Py_DECREF(iterator);
        return nullptr;
    }
    PyObject* node = nullptr;
    while ((node = PyIter_Next(iterator)) != nullptr)
    {
        PyObject* build_plate_number = call_node_decoration(node, "getBuildPlateNumber");
        if (build_plate_number == nullptr)
        {
            Py_DECREF(node);
            Py_DECREF(result);
            Py_DECREF(iterator);
            return nullptr;
        }
        if (build_plate_number != Py_None)
        {
            const long node_plate = PyLong_AsLong(build_plate_number);
            if (PyErr_Occurred())
            {
                Py_DECREF(build_plate_number);
                Py_DECREF(node);
                Py_DECREF(result);
                Py_DECREF(iterator);
                return nullptr;
            }
            if (node_plate == plate)
            {
                PyObject* is_visible = call_node_method(node, "isVisible");
                if (is_visible == nullptr)
                {
                    Py_DECREF(build_plate_number);
                    Py_DECREF(node);
                    Py_DECREF(result);
                    Py_DECREF(iterator);
                    return nullptr;
                }
                const int visible = PyObject_IsTrue(is_visible);
                Py_DECREF(is_visible);
                if (visible < 0)
                {
                    Py_DECREF(build_plate_number);
                    Py_DECREF(node);
                    Py_DECREF(result);
                    Py_DECREF(iterator);
                    return nullptr;
                }
                if (visible)
                {
                    // Use the Python object as its own identifier
                    PyList_Append(result, node);
                }
            }
        }
        Py_DECREF(build_plate_number);
        Py_DECREF(node);
    }
    Py_DECREF(iterator);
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
        // Access .polygons attribute directly on real Layer objects (not dict entries)
        PyObject* polygons_object = PyObject_GetAttrString(layer, "polygons");
        if (polygons_object == nullptr)
        {
            Py_DECREF(sequence);
            return nullptr;
        }
        const Py_ssize_t polygon_count = PyObject_Length(polygons_object);
        Py_DECREF(polygons_object);
        if (polygon_count < 0)
        {
            Py_DECREF(sequence);
            return nullptr;
        }
        // Each polygon contributes segment data to the preview
        // Use elementCount property from layer as proxy for segment count
        PyObject* element_count = PyObject_GetAttrString(layer, "elementCount");
        if (element_count == nullptr)
        {
            Py_DECREF(sequence);
            return nullptr;
        }
        Py_ssize_t layer_segments = PyLong_AsSsize_t(element_count);
        Py_DECREF(element_count);
        if (PyErr_Occurred())
        {
            Py_DECREF(sequence);
            return nullptr;
        }
        segment_count += layer_segments;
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

