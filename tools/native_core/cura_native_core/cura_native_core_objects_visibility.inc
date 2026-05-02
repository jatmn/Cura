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

