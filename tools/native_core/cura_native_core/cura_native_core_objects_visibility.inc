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

int objects_model_add_role_name(PyObject* model, const char* role_attr, const char* role_name)
{
    PyObject* role = PyObject_GetAttrString(model, role_attr);
    PyObject* result = role != nullptr ? PyObject_CallMethod(model, "addRoleName", "Os", role, role_name) : nullptr;
    Py_XDECREF(role);
    if (result == nullptr)
    {
        return -1;
    }
    Py_DECREF(result);
    return 0;
}

int objects_model_connect(PyObject* signal, PyObject* callback)
{
    if (signal == nullptr || callback == nullptr)
    {
        return -1;
    }
    PyObject* result = PyObject_CallMethod(signal, "connect", "O", callback);
    if (result == nullptr)
    {
        return -1;
    }
    Py_DECREF(result);
    return 0;
}

int objects_model_schedule_update_impl(PyObject* model)
{
    PyObject* timer = PyObject_GetAttrString(model, "_update_timer");
    if (timer == nullptr)
    {
        return -1;
    }
    PyObject* result = PyObject_CallMethod(timer, "start", nullptr);
    Py_DECREF(timer);
    if (result == nullptr)
    {
        return -1;
    }
    Py_DECREF(result);
    return 0;
}

int objects_model_collect_scene_nodes_depth_first(PyObject* node, PyObject* nodes)
{
    if (node == Py_None)
    {
        return 0;
    }

    PyObject* depth_first_iterator_class = import_attr("UM.Scene.Iterator.DepthFirstIterator", "DepthFirstIterator");
    PyObject* iterator = depth_first_iterator_class != nullptr ? call_iterator_class(depth_first_iterator_class, node) : nullptr;
    Py_XDECREF(depth_first_iterator_class);
    if (iterator == nullptr)
    {
        return -1;
    }

    PyObject* current = nullptr;
    while ((current = PyIter_Next(iterator)) != nullptr)
    {
        if (PyList_Append(nodes, current) != 0)
        {
            Py_DECREF(current);
            Py_DECREF(iterator);
            return -1;
        }
        Py_DECREF(current);
    }

    const int failed = PyErr_Occurred() ? -1 : 0;
    Py_DECREF(iterator);
    return failed;
}

PyObject* objects_model_initialize(PyObject*, PyObject* args)
{
    PyObject* model = nullptr;
    if (!PyArg_ParseTuple(args, "O:objects_model_initialize", &model))
    {
        return nullptr;
    }

    if (objects_model_add_role_name(model, "NameRole", "name") != 0 ||
        objects_model_add_role_name(model, "SelectedRole", "selected") != 0 ||
        objects_model_add_role_name(model, "OutsideAreaRole", "outside_build_area") != 0 ||
        objects_model_add_role_name(model, "BuilplateNumberRole", "buildplate_number") != 0 ||
        objects_model_add_role_name(model, "ExtruderNumberRole", "extruder_number") != 0 ||
        objects_model_add_role_name(model, "PerObjectSettingsCountRole", "per_object_settings_count") != 0 ||
        objects_model_add_role_name(model, "MeshTypeRole", "mesh_type") != 0 ||
        objects_model_add_role_name(model, "NodeRole", "node") != 0)
    {
        return nullptr;
    }

    PyObject* application_class = import_attr("UM.Application", "Application");
    PyObject* application = application_class != nullptr ? PyObject_CallMethod(application_class, "getInstance", nullptr) : nullptr;
    PyObject* controller = application != nullptr ? PyObject_CallMethod(application, "getController", nullptr) : nullptr;
    PyObject* scene = controller != nullptr ? PyObject_CallMethod(controller, "getScene", nullptr) : nullptr;
    PyObject* scene_changed = scene != nullptr ? PyObject_GetAttrString(scene, "sceneChanged") : nullptr;
    PyObject* preferences = application != nullptr ? PyObject_CallMethod(application, "getPreferences", nullptr) : nullptr;
    PyObject* preference_changed = preferences != nullptr ? PyObject_GetAttrString(preferences, "preferenceChanged") : nullptr;
    PyObject* selection_class = import_attr("UM.Scene.Selection", "Selection");
    PyObject* selection_changed = selection_class != nullptr ? PyObject_GetAttrString(selection_class, "selectionChanged") : nullptr;
    PyObject* update_scene = PyObject_GetAttrString(model, "_updateSceneDelayed");
    PyObject* update_delayed = PyObject_GetAttrString(model, "_updateDelayed");
    const int connected = (scene_changed != nullptr && preference_changed != nullptr && selection_changed != nullptr &&
                           update_scene != nullptr && update_delayed != nullptr &&
                           objects_model_connect(scene_changed, update_scene) == 0 &&
                           objects_model_connect(preference_changed, update_delayed) == 0 &&
                           objects_model_connect(selection_changed, update_delayed) == 0);
    Py_XDECREF(update_delayed);
    Py_XDECREF(update_scene);
    Py_XDECREF(selection_changed);
    Py_XDECREF(selection_class);
    Py_XDECREF(preference_changed);
    Py_XDECREF(preferences);
    Py_XDECREF(scene_changed);
    Py_XDECREF(scene);
    Py_XDECREF(controller);
    Py_XDECREF(application);
    Py_XDECREF(application_class);
    if (!connected)
    {
        return nullptr;
    }

    PyObject* qtimer_type = import_attr("PyQt6.QtCore", "QTimer");
    PyObject* timer = qtimer_type != nullptr ? PyObject_CallNoArgs(qtimer_type) : nullptr;
    PyObject* set_interval = timer != nullptr ? PyObject_CallMethod(timer, "setInterval", "i", 200) : nullptr;
    PyObject* set_single_shot = set_interval != nullptr ? PyObject_CallMethod(timer, "setSingleShot", "O", Py_True) : nullptr;
    PyObject* timeout = set_single_shot != nullptr ? PyObject_GetAttrString(timer, "timeout") : nullptr;
    PyObject* update = timeout != nullptr ? PyObject_GetAttrString(model, "_update") : nullptr;
    const int timeout_connected = timeout != nullptr && update != nullptr && objects_model_connect(timeout, update) == 0;
    Py_XDECREF(update);
    Py_XDECREF(timeout);
    Py_XDECREF(set_single_shot);
    Py_XDECREF(set_interval);
    Py_XDECREF(qtimer_type);
    if (timer == nullptr || !timeout_connected || PyObject_SetAttrString(model, "_update_timer", timer) < 0)
    {
        Py_XDECREF(timer);
        return nullptr;
    }
    Py_DECREF(timer);

    PyObject* build_plate_number = PyLong_FromLong(-1);
    if (build_plate_number == nullptr || PyObject_SetAttrString(model, "_build_plate_number", build_plate_number) < 0)
    {
        Py_XDECREF(build_plate_number);
        return nullptr;
    }
    Py_DECREF(build_plate_number);

    PyObject* model_module = PyImport_ImportModule("cura.UI.ObjectsModel");
    PyObject* catalog = model_module != nullptr ? PyObject_GetAttrString(model_module, "catalog") : nullptr;
    PyObject* group_name_template = catalog != nullptr ? PyObject_CallMethod(catalog, "i18nc", "ss", "@label", "Group #{group_nr}") : nullptr;
    Py_XDECREF(catalog);
    Py_XDECREF(model_module);
    if (group_name_template == nullptr)
    {
        return nullptr;
    }
    const std::string template_text = as_string(group_name_template);
    const std::size_t marker = template_text.find('#');
    const std::string prefix_text = template_text.substr(0, marker == std::string::npos ? template_text.size() : marker);
    PyObject* group_name_prefix = PyUnicode_FromString(prefix_text.c_str());
    if (group_name_prefix == nullptr ||
        PyObject_SetAttrString(model, "_group_name_template", group_name_template) < 0 ||
        PyObject_SetAttrString(model, "_group_name_prefix", group_name_prefix) < 0)
    {
        Py_XDECREF(group_name_prefix);
        Py_DECREF(group_name_template);
        return nullptr;
    }
    Py_DECREF(group_name_prefix);
    Py_DECREF(group_name_template);
    Py_RETURN_NONE;
}

PyObject* objects_model_set_active_build_plate(PyObject*, PyObject* args)
{
    PyObject* model = nullptr;
    long build_plate_number = 0;
    if (!PyArg_ParseTuple(args, "Ol:objects_model_set_active_build_plate", &model, &build_plate_number))
    {
        return nullptr;
    }

    PyObject* current = PyObject_GetAttrString(model, "_build_plate_number");
    if (current == nullptr)
    {
        return nullptr;
    }
    const int matches = object_equals_long(current, build_plate_number);
    Py_DECREF(current);
    if (matches < 0)
    {
        return nullptr;
    }
    if (matches == 0)
    {
        PyObject* value = PyLong_FromLong(build_plate_number);
        if (value == nullptr || PyObject_SetAttrString(model, "_build_plate_number", value) < 0)
        {
            Py_XDECREF(value);
            return nullptr;
        }
        Py_DECREF(value);
        PyObject* update_result = PyObject_CallMethod(model, "_update", nullptr);
        if (update_result == nullptr)
        {
            return nullptr;
        }
        Py_DECREF(update_result);
    }
    Py_RETURN_NONE;
}

PyObject* objects_model_get_nodes(PyObject*, PyObject* args)
{
    PyObject* model = nullptr;
    if (!PyArg_ParseTuple(args, "O:objects_model_get_nodes", &model))
    {
        return nullptr;
    }

    PyObject* items = PyObject_GetAttrString(model, "items");
    if (items == nullptr)
    {
        return nullptr;
    }
    PyObject* sequence = PySequence_Fast(items, "ObjectsModel items must be a sequence");
    Py_DECREF(items);
    if (sequence == nullptr)
    {
        return nullptr;
    }

    PyObject* result = PyList_New(0);
    if (result == nullptr)
    {
        Py_DECREF(sequence);
        return nullptr;
    }

    const Py_ssize_t size = PySequence_Fast_GET_SIZE(sequence);
    for (Py_ssize_t index = 0; index < size; ++index)
    {
        PyObject* item = PySequence_Fast_GET_ITEM(sequence, index);
        PyObject* node = get_item(item, "node");
        if (node == nullptr || PyList_Append(result, node) != 0)
        {
            Py_DECREF(result);
            Py_DECREF(sequence);
            return nullptr;
        }
    }

    Py_DECREF(sequence);
    return result;
}

PyObject* objects_model_on_scene_changed(PyObject*, PyObject* args)
{
    PyObject* model = nullptr;
    PyObject* source = nullptr;
    if (!PyArg_ParseTuple(args, "OO:objects_model_on_scene_changed", &model, &source))
    {
        return nullptr;
    }

    PyObject* camera_type = import_attr("UM.Scene.Camera", "Camera");
    const int is_camera = camera_type != nullptr ? PyObject_IsInstance(source, camera_type) : -1;
    Py_XDECREF(camera_type);
    if (is_camera < 0)
    {
        return nullptr;
    }
    if (is_camera == 0 && objects_model_schedule_update_impl(model) != 0)
    {
        return nullptr;
    }
    Py_RETURN_NONE;
}

PyObject* objects_model_schedule_update(PyObject*, PyObject* args)
{
    PyObject* model = nullptr;
    if (!PyArg_ParseTuple(args, "O:objects_model_schedule_update", &model))
    {
        return nullptr;
    }
    if (objects_model_schedule_update_impl(model) != 0)
    {
        return nullptr;
    }
    Py_RETURN_NONE;
}

PyObject* objects_model_update(PyObject*, PyObject* args)
{
    PyObject* model = nullptr;
    if (!PyArg_ParseTuple(args, "O:objects_model_update", &model))
    {
        return nullptr;
    }

    PyObject* application_class = import_attr("UM.Application", "Application");
    PyObject* application = application_class != nullptr ? PyObject_CallMethod(application_class, "getInstance", nullptr) : nullptr;
    PyObject* controller = application != nullptr ? PyObject_CallMethod(application, "getController", nullptr) : nullptr;
    PyObject* scene = controller != nullptr ? PyObject_CallMethod(controller, "getScene", nullptr) : nullptr;
    PyObject* root = scene != nullptr ? PyObject_CallMethod(scene, "getRoot", nullptr) : nullptr;
    PyObject* preferences = application != nullptr ? PyObject_CallMethod(application, "getPreferences", nullptr) : nullptr;
    PyObject* filter_current_build_plate_object = preferences != nullptr ? PyObject_CallMethod(preferences, "getValue", "s", "view/filter_current_build_plate") : nullptr;
    PyObject* print_order_manager_class = import_attr("cura.PrintOrderManager", "PrintOrderManager");
    PyObject* user_defined_print_order_object = print_order_manager_class != nullptr ? PyObject_CallMethod(print_order_manager_class, "isUserDefinedPrintOrderEnabled", nullptr) : nullptr;
    PyObject* selection_class = import_attr("UM.Scene.Selection", "Selection");
    PyObject* selection_checker = selection_class != nullptr ? PyObject_GetAttrString(selection_class, "isSelected") : nullptr;
    PyObject* print_order_initializer = nullptr;
    PyObject* group_name_prefix = PyObject_GetAttrString(model, "_group_name_prefix");
    PyObject* build_plate_number = PyObject_GetAttrString(model, "_build_plate_number");
    if (application == nullptr || controller == nullptr || scene == nullptr || root == nullptr || preferences == nullptr ||
        filter_current_build_plate_object == nullptr || print_order_manager_class == nullptr || user_defined_print_order_object == nullptr ||
        selection_checker == nullptr || group_name_prefix == nullptr || build_plate_number == nullptr)
    {
        Py_XDECREF(build_plate_number);
        Py_XDECREF(group_name_prefix);
        Py_XDECREF(selection_checker);
        Py_XDECREF(selection_class);
        Py_XDECREF(user_defined_print_order_object);
        Py_XDECREF(print_order_manager_class);
        Py_XDECREF(filter_current_build_plate_object);
        Py_XDECREF(preferences);
        Py_XDECREF(root);
        Py_XDECREF(scene);
        Py_XDECREF(controller);
        Py_XDECREF(application);
        Py_XDECREF(application_class);
        return nullptr;
    }

    const int filter_current_build_plate = filter_current_build_plate_object == Py_True ? 1 : 0;
    const int user_defined_print_order = as_bool(user_defined_print_order_object);
    if (user_defined_print_order < 0)
    {
        Py_DECREF(build_plate_number);
        Py_DECREF(group_name_prefix);
        Py_DECREF(selection_checker);
        Py_DECREF(selection_class);
        Py_DECREF(user_defined_print_order_object);
        Py_DECREF(print_order_manager_class);
        Py_DECREF(filter_current_build_plate_object);
        Py_DECREF(preferences);
        Py_DECREF(root);
        Py_DECREF(scene);
        Py_DECREF(controller);
        Py_DECREF(application);
        Py_DECREF(application_class);
        return nullptr;
    }

    print_order_initializer = user_defined_print_order == 1
        ? PyObject_GetAttrString(print_order_manager_class, "initializePrintOrders")
        : Py_NewRef(Py_None);
    if (print_order_initializer == nullptr)
    {
        Py_DECREF(build_plate_number);
        Py_DECREF(group_name_prefix);
        Py_DECREF(selection_checker);
        Py_DECREF(selection_class);
        Py_DECREF(user_defined_print_order_object);
        Py_DECREF(print_order_manager_class);
        Py_DECREF(filter_current_build_plate_object);
        Py_DECREF(preferences);
        Py_DECREF(root);
        Py_DECREF(scene);
        Py_DECREF(controller);
        Py_DECREF(application);
        Py_DECREF(application_class);
        return nullptr;
    }

    NativeSceneRegistryState* scene_registry = nullptr;
    if (sync_scene_registry(scene, &scene_registry, 0) != 0)
    {
        Py_DECREF(build_plate_number);
        Py_DECREF(group_name_prefix);
        Py_DECREF(print_order_initializer);
        Py_DECREF(selection_checker);
        Py_DECREF(selection_class);
        Py_DECREF(user_defined_print_order_object);
        Py_DECREF(print_order_manager_class);
        Py_DECREF(filter_current_build_plate_object);
        Py_DECREF(preferences);
        Py_DECREF(root);
        Py_DECREF(scene);
        Py_DECREF(controller);
        Py_DECREF(application);
        Py_DECREF(application_class);
        return nullptr;
    }
    PyObject* scene_nodes = build_node_list_from_handles(scene_registry, scene_registry->traversal_handles);
    if (scene_nodes == nullptr)
    {
        Py_DECREF(build_plate_number);
        Py_DECREF(group_name_prefix);
        Py_DECREF(print_order_initializer);
        Py_DECREF(selection_checker);
        Py_DECREF(selection_class);
        Py_DECREF(user_defined_print_order_object);
        Py_DECREF(print_order_manager_class);
        Py_DECREF(filter_current_build_plate_object);
        Py_DECREF(preferences);
        Py_DECREF(root);
        Py_DECREF(scene);
        Py_DECREF(controller);
        Py_DECREF(application);
        Py_DECREF(application_class);
        return nullptr;
    }

    PyObject* helper_args = PyTuple_Pack(7, scene_nodes, group_name_prefix, build_plate_number,
        filter_current_build_plate ? Py_True : Py_False,
        user_defined_print_order ? Py_True : Py_False,
        selection_checker, print_order_initializer);
    Py_DECREF(scene_nodes);
    Py_DECREF(build_plate_number);
    Py_DECREF(group_name_prefix);
    Py_DECREF(print_order_initializer);
    Py_DECREF(selection_checker);
    Py_DECREF(selection_class);
    Py_DECREF(user_defined_print_order_object);
    Py_DECREF(print_order_manager_class);
    Py_DECREF(filter_current_build_plate_object);
    Py_DECREF(preferences);
    Py_DECREF(root);
    Py_DECREF(scene);
    Py_DECREF(controller);
    Py_DECREF(application);
    Py_DECREF(application_class);
    if (helper_args == nullptr)
    {
        return nullptr;
    }

    PyObject* items = build_objects_model_entries_from_nodes(nullptr, helper_args);
    Py_DECREF(helper_args);
    if (items == nullptr)
    {
        return nullptr;
    }

    PyObject* result = PyObject_CallMethod(model, "setItems", "O", items);
    Py_DECREF(items);
    if (result == nullptr)
    {
        return nullptr;
    }
    Py_DECREF(result);
    Py_RETURN_NONE;
}

PyObject* objects_model_profiled_update(PyObject*, PyObject* args)
{
    PyObject* model = nullptr;
    if (!PyArg_ParseTuple(args, "O:objects_model_profiled_update", &model))
    {
        return nullptr;
    }

    PyObject* context_manager = enter_profiler_measure("scene.objects_model.update");
    if (context_manager == nullptr)
    {
        return nullptr;
    }

    PyObject* native_core = import_attr("cura.Native", "_cura_native_core");
    PyObject* result = native_core != nullptr ? PyObject_CallMethod(native_core, "objects_model_update", "O", model) : nullptr;
    Py_XDECREF(native_core);
    if (result == nullptr)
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
        return nullptr;
    }

    const int exit_result = exit_measure_context(context_manager, Py_None, Py_None, Py_None);
    Py_DECREF(context_manager);
    if (exit_result != 0)
    {
        Py_DECREF(result);
        return nullptr;
    }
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

int setting_visibility_model_emit_active_preset_changed(PyObject* model)
{
    PyObject* signal = PyObject_GetAttrString(model, "activePresetChanged");
    if (signal == nullptr)
    {
        return -1;
    }
    PyObject* result = PyObject_CallMethod(signal, "emit", nullptr);
    Py_DECREF(signal);
    if (result == nullptr)
    {
        return -1;
    }
    Py_DECREF(result);
    return 0;
}

int setting_visibility_model_emit_items_changed(PyObject* model)
{
    PyObject* signal = PyObject_GetAttrString(model, "onItemsChanged");
    if (signal == nullptr)
    {
        return -1;
    }
    PyObject* result = PyObject_CallMethod(signal, "emit", nullptr);
    Py_DECREF(signal);
    if (result == nullptr)
    {
        return -1;
    }
    Py_DECREF(result);
    return 0;
}

int setting_visibility_model_item_matches_id(PyObject* item, const char* preset_id)
{
    if (item == Py_None)
    {
        return 0;
    }
    PyObject* item_id = PyObject_GetAttrString(item, "presetId");
    if (item_id == nullptr)
    {
        return -1;
    }
    const int matches = PyUnicode_CompareWithASCIIString(item_id, preset_id) == 0 ? 1 : 0;
    Py_DECREF(item_id);
    return matches;
}

int setting_visibility_model_items_have_same_id(PyObject* left, PyObject* right)
{
    if (left == Py_None || right == Py_None)
    {
        return left == right ? 1 : 0;
    }

    PyObject* left_id = PyObject_GetAttrString(left, "presetId");
    PyObject* right_id = left_id != nullptr ? PyObject_GetAttrString(right, "presetId") : nullptr;
    if (left_id == nullptr || right_id == nullptr)
    {
        Py_XDECREF(right_id);
        Py_XDECREF(left_id);
        return -1;
    }
    const int same_id = PyObject_RichCompareBool(left_id, right_id, Py_EQ);
    Py_DECREF(right_id);
    Py_DECREF(left_id);
    return same_id;
}

PyObject* setting_visibility_model_find_preset(PyObject* items, const char* preset_id)
{
    PyObject* preset_id_object = PyUnicode_FromString(preset_id);
    if (preset_id_object == nullptr)
    {
        return nullptr;
    }
    PyObject* helper_args = PyTuple_Pack(2, items, preset_id_object);
    Py_DECREF(preset_id_object);
    if (helper_args == nullptr)
    {
        return nullptr;
    }
    PyObject* result = find_visibility_preset_by_id(nullptr, helper_args);
    Py_DECREF(helper_args);
    return result;
}

PyObject* setting_visibility_model_settings_string(PyObject* preset)
{
    PyObject* helper_args = PyTuple_Pack(1, preset);
    if (helper_args == nullptr)
    {
        return nullptr;
    }
    PyObject* result = visibility_preset_settings_string(nullptr, helper_args);
    Py_DECREF(helper_args);
    return result;
}

PyObject* setting_visibility_model_find_matching_preset(PyObject* items, PyObject* visibility_string)
{
    PyObject* helper_args = PyTuple_Pack(2, items, visibility_string);
    if (helper_args == nullptr)
    {
        return nullptr;
    }
    PyObject* result = find_visibility_preset_matching_settings(nullptr, helper_args);
    Py_DECREF(helper_args);
    return result;
}

int setting_visibility_model_sync_active_item(PyObject* model, PyObject* preferences, PyObject* visibility_string, bool emit_changes)
{
    if (visibility_string == nullptr)
    {
        return -1;
    }
    const int has_visibility_string = PyObject_IsTrue(visibility_string);
    if (has_visibility_string < 0)
    {
        return -1;
    }
    if (has_visibility_string == 0)
    {
        return 0;
    }

    PyObject* items = PyObject_GetAttrString(model, "_items");
    PyObject* active_preset_item = items != nullptr ? PyObject_GetAttrString(model, "_active_preset_item") : nullptr;
    PyObject* custom_preset = items != nullptr ? PyObject_GetAttrString(model, "_custom_preset") : nullptr;
    if (items == nullptr || active_preset_item == nullptr || custom_preset == nullptr)
    {
        Py_XDECREF(custom_preset);
        Py_XDECREF(active_preset_item);
        Py_XDECREF(items);
        return -1;
    }

    PyObject* matching_preset_item = setting_visibility_model_find_matching_preset(items, visibility_string);
    if (matching_preset_item == nullptr)
    {
        Py_DECREF(custom_preset);
        Py_DECREF(active_preset_item);
        Py_DECREF(items);
        return -1;
    }

    PyObject* item_to_set = nullptr;
    if (matching_preset_item == Py_None)
    {
        const int active_is_custom = setting_visibility_model_item_matches_id(active_preset_item, "custom");
        if (active_is_custom < 0)
        {
            Py_DECREF(matching_preset_item);
            Py_DECREF(custom_preset);
            Py_DECREF(active_preset_item);
            Py_DECREF(items);
            return -1;
        }
        if (active_preset_item == Py_None || active_is_custom == 1)
        {
            PyObject* store_custom = PyObject_CallMethod(preferences, "setValue", "sO", "cura/custom_visible_settings", visibility_string);
            if (store_custom == nullptr)
            {
                Py_DECREF(matching_preset_item);
                Py_DECREF(custom_preset);
                Py_DECREF(active_preset_item);
                Py_DECREF(items);
                return -1;
            }
            Py_DECREF(store_custom);
            item_to_set = active_preset_item;
            Py_INCREF(item_to_set);
        }
        else
        {
            item_to_set = setting_visibility_model_find_preset(items, "custom");
            if (item_to_set == nullptr)
            {
                Py_DECREF(matching_preset_item);
                Py_DECREF(custom_preset);
                Py_DECREF(active_preset_item);
                Py_DECREF(items);
                return -1;
            }
        }
    }
    else
    {
        item_to_set = matching_preset_item;
        Py_INCREF(item_to_set);
    }

    if (item_to_set == Py_None)
    {
        Py_DECREF(item_to_set);
        item_to_set = custom_preset;
        Py_INCREF(item_to_set);
    }

    int same_active_item = active_preset_item == Py_None ? 0 : setting_visibility_model_items_have_same_id(active_preset_item, item_to_set);
    if (same_active_item < 0)
    {
        Py_DECREF(item_to_set);
        Py_DECREF(matching_preset_item);
        Py_DECREF(custom_preset);
        Py_DECREF(active_preset_item);
        Py_DECREF(items);
        return -1;
    }

    if (active_preset_item == Py_None || same_active_item == 0)
    {
        if (PyObject_SetAttrString(model, "_active_preset_item", item_to_set) < 0)
        {
            Py_DECREF(item_to_set);
            Py_DECREF(matching_preset_item);
            Py_DECREF(custom_preset);
            Py_DECREF(active_preset_item);
            Py_DECREF(items);
            return -1;
        }

        PyObject* preset_id = PyObject_GetAttrString(item_to_set, "presetId");
        PyObject* set_active = preset_id != nullptr ? PyObject_CallMethod(preferences, "setValue", "sO", "cura/active_setting_visibility_preset", preset_id) : nullptr;
        Py_XDECREF(preset_id);
        if (set_active == nullptr)
        {
            Py_DECREF(item_to_set);
            Py_DECREF(matching_preset_item);
            Py_DECREF(custom_preset);
            Py_DECREF(active_preset_item);
            Py_DECREF(items);
            return -1;
        }
        Py_DECREF(set_active);

        if (emit_changes && setting_visibility_model_emit_active_preset_changed(model) != 0)
        {
            Py_DECREF(item_to_set);
            Py_DECREF(matching_preset_item);
            Py_DECREF(custom_preset);
            Py_DECREF(active_preset_item);
            Py_DECREF(items);
            return -1;
        }
    }

    Py_DECREF(item_to_set);
    Py_DECREF(matching_preset_item);
    Py_DECREF(custom_preset);
    Py_DECREF(active_preset_item);
    Py_DECREF(items);
    return 0;
}

PyObject* setting_visibility_model_get_preset_by_id(PyObject*, PyObject* args)
{
    PyObject* model = nullptr;
    PyObject* preset_id = nullptr;
    if (!PyArg_ParseTuple(args, "OO:setting_visibility_model_get_preset_by_id", &model, &preset_id))
    {
        return nullptr;
    }

    PyObject* items = PyObject_GetAttrString(model, "_items");
    if (items == nullptr)
    {
        PyErr_Clear();
        Py_RETURN_NONE;
    }

    PyObject* helper_args = PyTuple_Pack(2, items, preset_id);
    Py_DECREF(items);
    if (helper_args == nullptr)
    {
        return nullptr;
    }
    PyObject* result = find_visibility_preset_by_id(nullptr, helper_args);
    Py_DECREF(helper_args);
    return result;
}

PyObject* setting_visibility_model_get_items(PyObject*, PyObject* args)
{
    PyObject* model = nullptr;
    if (!PyArg_ParseTuple(args, "O:setting_visibility_model_get_items", &model))
    {
        return nullptr;
    }

    PyObject* items = PyObject_GetAttrString(model, "_items");
    if (items != nullptr)
    {
        return items;
    }
    PyErr_Clear();
    return PyList_New(0);
}

PyObject* setting_visibility_model_get_active_preset(PyObject*, PyObject* args)
{
    PyObject* model = nullptr;
    if (!PyArg_ParseTuple(args, "O:setting_visibility_model_get_active_preset", &model))
    {
        return nullptr;
    }

    PyObject* active_preset_item = PyObject_GetAttrString(model, "_active_preset_item");
    if (active_preset_item == nullptr)
    {
        PyErr_Clear();
        return PyUnicode_FromString("");
    }
    if (active_preset_item == Py_None)
    {
        Py_DECREF(active_preset_item);
        return PyUnicode_FromString("");
    }

    PyObject* preset_id = PyObject_GetAttrString(active_preset_item, "presetId");
    Py_DECREF(active_preset_item);
    return preset_id;
}

PyObject* setting_visibility_model_initialize(PyObject*, PyObject* args)
{
    PyObject* model = nullptr;
    PyObject* preferences = nullptr;
    if (!PyArg_ParseTuple(args, "OO:setting_visibility_model_initialize", &model, &preferences))
    {
        return nullptr;
    }

    PyObject* resource_type_owner = import_attr("cura.CuraApplication", "CuraApplication");
    PyObject* resources_type = import_attr("UM.Resources", "Resources");
    PyObject* preset_class = import_attr("cura.Settings.SettingVisibilityPreset", "SettingVisibilityPreset");
    PyObject* custom_preset = preset_class != nullptr
        ? PyObject_CallFunction(preset_class, "ssi", "custom", "Custom selection", -100)
        : nullptr;
    if (resource_type_owner == nullptr || resources_type == nullptr || preset_class == nullptr || custom_preset == nullptr)
    {
        Py_XDECREF(custom_preset);
        Py_XDECREF(preset_class);
        Py_XDECREF(resources_type);
        Py_XDECREF(resource_type_owner);
        return nullptr;
    }

    PyObject* resource_types = PyObject_GetAttrString(resource_type_owner, "ResourceTypes");
    PyObject* visibility_resource_type = resource_types != nullptr ? PyObject_GetAttrString(resource_types, "SettingVisibilityPreset") : nullptr;
    PyObject* resource_paths = visibility_resource_type != nullptr ? PyObject_CallMethod(resources_type, "getAllResourcesOfType", "O", visibility_resource_type) : nullptr;
    PyObject* application = PyObject_CallMethod(resource_type_owner, "getInstance", nullptr);
    PyObject* machine_manager = application != nullptr ? PyObject_CallMethod(application, "getMachineManager", nullptr) : nullptr;
    PyObject* all_setting_keys = machine_manager != nullptr ? PyObject_CallMethod(machine_manager, "getAllSettingKeys", nullptr) : nullptr;
    Py_XDECREF(machine_manager);
    Py_XDECREF(application);
    Py_XDECREF(visibility_resource_type);
    Py_XDECREF(resource_types);
    Py_DECREF(resources_type);
    Py_DECREF(resource_type_owner);
    if (resource_paths == nullptr || all_setting_keys == nullptr)
    {
        Py_XDECREF(all_setting_keys);
        Py_XDECREF(resource_paths);
        Py_DECREF(custom_preset);
        Py_DECREF(preset_class);
        return nullptr;
    }

    if (PyObject_SetAttrString(model, "_preferences", preferences) < 0)
    {
        Py_DECREF(custom_preset);
        Py_DECREF(all_setting_keys);
        Py_DECREF(resource_paths);
        Py_DECREF(preset_class);
        return nullptr;
    }

    if (PyObject_SetAttrString(model, "_custom_preset", custom_preset) < 0)
    {
        Py_DECREF(custom_preset);
        Py_DECREF(all_setting_keys);
        Py_DECREF(resource_paths);
        Py_DECREF(preset_class);
        return nullptr;
    }
    Py_DECREF(custom_preset);
    PyObject* stored_custom_preset = PyObject_GetAttrString(model, "_custom_preset");
    PyObject* build_args = stored_custom_preset != nullptr ? PyTuple_Pack(4, resource_paths, preset_class, stored_custom_preset, all_setting_keys) : nullptr;
    Py_XDECREF(stored_custom_preset);
    Py_DECREF(all_setting_keys);
    Py_DECREF(resource_paths);
    Py_DECREF(preset_class);
    if (build_args == nullptr)
    {
        return nullptr;
    }
    if (PyObject_SetAttrString(model, "_active_preset_item", Py_None) < 0)
    {
        Py_DECREF(build_args);
        return nullptr;
    }
    PyObject* items = build_visibility_presets(nullptr, build_args);
    Py_DECREF(build_args);
    if (items == nullptr)
    {
        return nullptr;
    }

    if (PyObject_SetAttrString(model, "_items", items) < 0 || setting_visibility_model_emit_items_changed(model) != 0)
    {
        Py_DECREF(items);
        return nullptr;
    }

    PyObject* basic_item = setting_visibility_model_find_preset(items, "basic");
    PyObject* basic_visible_settings = nullptr;
    if (basic_item == nullptr)
    {
        Py_DECREF(items);
        return nullptr;
    }
    if (basic_item == Py_None)
    {
        if (call_logger_log("w", "Unable to find the basic visibility preset.") != 0)
        {
            Py_DECREF(basic_item);
            Py_DECREF(items);
            return nullptr;
        }
        basic_visible_settings = PyUnicode_FromString("");
    }
    else
    {
        basic_visible_settings = setting_visibility_model_settings_string(basic_item);
    }
    Py_DECREF(basic_item);
    if (basic_visible_settings == nullptr)
    {
        Py_DECREF(items);
        return nullptr;
    }

    PyObject* add_active_preference = PyObject_CallMethod(preferences, "addPreference", "ss", "cura/active_setting_visibility_preset", "basic");
    PyObject* add_custom_preference = add_active_preference != nullptr ? PyObject_CallMethod(preferences, "addPreference", "sO", "cura/custom_visible_settings", basic_visible_settings) : nullptr;
    Py_DECREF(basic_visible_settings);
    if (add_active_preference == nullptr || add_custom_preference == nullptr)
    {
        Py_XDECREF(add_custom_preference);
        Py_XDECREF(add_active_preference);
        Py_DECREF(items);
        return nullptr;
    }
    Py_DECREF(add_custom_preference);
    Py_DECREF(add_active_preference);

    PyObject* active_preset_id = PyObject_CallMethod(preferences, "getValue", "s", "cura/active_setting_visibility_preset");
    PyObject* active_find_args = active_preset_id != nullptr ? PyTuple_Pack(2, items, active_preset_id) : nullptr;
    PyObject* active_preset_item = active_find_args != nullptr ? find_visibility_preset_by_id(nullptr, active_find_args) : nullptr;
    Py_XDECREF(active_find_args);
    Py_XDECREF(active_preset_id);
    if (active_preset_item == nullptr)
    {
        Py_DECREF(items);
        return nullptr;
    }
    if (PyObject_SetAttrString(model, "_active_preset_item", active_preset_item) < 0)
    {
        Py_DECREF(active_preset_item);
        Py_DECREF(items);
        return nullptr;
    }
    Py_DECREF(active_preset_item);

    PyObject* visible_settings = PyObject_CallMethod(preferences, "getValue", "s", "general/visible_settings");
    if (visible_settings == nullptr)
    {
        Py_DECREF(items);
        return nullptr;
    }
    const int has_visible_settings = PyObject_IsTrue(visible_settings);
    if (has_visible_settings < 0)
    {
        Py_DECREF(visible_settings);
        Py_DECREF(items);
        return nullptr;
    }
    if (has_visible_settings == 0)
    {
        PyObject* current_active_preset = PyObject_GetAttrString(model, "_active_preset_item");
        PyObject* new_visible_settings = current_active_preset != nullptr && current_active_preset != Py_None ?
            setting_visibility_model_settings_string(current_active_preset) : PyUnicode_FromString("");
        Py_XDECREF(current_active_preset);
        if (new_visible_settings == nullptr)
        {
            Py_DECREF(visible_settings);
            Py_DECREF(items);
            return nullptr;
        }
        PyObject* set_visible = PyObject_CallMethod(preferences, "setValue", "sO", "general/visible_settings", new_visible_settings);
        Py_DECREF(new_visible_settings);
        if (set_visible == nullptr)
        {
            Py_DECREF(visible_settings);
            Py_DECREF(items);
            return nullptr;
        }
        Py_DECREF(set_visible);
    }
    else if (setting_visibility_model_sync_active_item(model, preferences, visible_settings, false) != 0)
    {
        Py_DECREF(visible_settings);
        Py_DECREF(items);
        return nullptr;
    }

    PyObject* preference_changed = PyObject_GetAttrString(preferences, "preferenceChanged");
    PyObject* on_preferences_changed = preference_changed != nullptr ? PyObject_GetAttrString(model, "_onPreferencesChanged") : nullptr;
    PyObject* connect_result = (preference_changed != nullptr && on_preferences_changed != nullptr)
        ? PyObject_CallMethod(preference_changed, "connect", "O", on_preferences_changed)
        : nullptr;
    Py_XDECREF(on_preferences_changed);
    Py_XDECREF(preference_changed);
    if (connect_result == nullptr)
    {
        Py_DECREF(visible_settings);
        Py_DECREF(items);
        return nullptr;
    }
    Py_DECREF(connect_result);

    if (setting_visibility_model_emit_active_preset_changed(model) != 0)
    {
        Py_DECREF(visible_settings);
        Py_DECREF(items);
        return nullptr;
    }

    Py_DECREF(visible_settings);
    Py_DECREF(items);
    Py_RETURN_NONE;
}

PyObject* setting_visibility_model_set_active_preset(PyObject*, PyObject* args)
{
    PyObject* model = nullptr;
    PyObject* preset_id = nullptr;
    if (!PyArg_ParseTuple(args, "OO:setting_visibility_model_set_active_preset", &model, &preset_id))
    {
        return nullptr;
    }

    PyObject* active_preset_item = PyObject_GetAttrString(model, "_active_preset_item");
    PyObject* items = active_preset_item != nullptr ? PyObject_GetAttrString(model, "_items") : nullptr;
    PyObject* preferences = items != nullptr ? PyObject_GetAttrString(model, "_preferences") : nullptr;
    if (active_preset_item == nullptr || items == nullptr || preferences == nullptr)
    {
        Py_XDECREF(preferences);
        Py_XDECREF(items);
        Py_XDECREF(active_preset_item);
        return nullptr;
    }

    if (active_preset_item != Py_None)
    {
        PyObject* active_preset_id = PyObject_GetAttrString(active_preset_item, "presetId");
        const int same_preset = active_preset_id != nullptr ? PyObject_RichCompareBool(preset_id, active_preset_id, Py_EQ) : -1;
        Py_XDECREF(active_preset_id);
        if (same_preset < 0)
        {
            Py_DECREF(preferences);
            Py_DECREF(items);
            Py_DECREF(active_preset_item);
            return nullptr;
        }
        if (same_preset == 1)
        {
            if (call_logger_log("d", "Same setting visibility preset [%s] selected, do nothing.", preset_id) != 0)
            {
                Py_DECREF(preferences);
                Py_DECREF(items);
                Py_DECREF(active_preset_item);
                return nullptr;
            }
            Py_DECREF(preferences);
            Py_DECREF(items);
            Py_DECREF(active_preset_item);
            Py_RETURN_NONE;
        }
    }

    PyObject* preset_find_args = PyTuple_Pack(2, items, preset_id);
    PyObject* preset_item = preset_find_args != nullptr ? find_visibility_preset_by_id(nullptr, preset_find_args) : nullptr;
    Py_XDECREF(preset_find_args);
    if (preset_item == nullptr)
    {
        Py_DECREF(preferences);
        Py_DECREF(items);
        Py_DECREF(active_preset_item);
        return nullptr;
    }
    if (preset_item == Py_None)
    {
        if (call_logger_log("w", "Tried to set active preset to unknown id [%s]", preset_id) != 0)
        {
            Py_DECREF(preset_item);
            Py_DECREF(preferences);
            Py_DECREF(items);
            Py_DECREF(active_preset_item);
            return nullptr;
        }
        Py_DECREF(preset_item);
        Py_DECREF(preferences);
        Py_DECREF(items);
        Py_DECREF(active_preset_item);
        Py_RETURN_NONE;
    }

    const int active_is_custom = setting_visibility_model_item_matches_id(active_preset_item, "custom");
    const int target_is_custom = PyUnicode_CompareWithASCIIString(preset_id, "custom") == 0 ? 1 : 0;
    if (active_is_custom < 0)
    {
        Py_DECREF(preset_item);
        Py_DECREF(preferences);
        Py_DECREF(items);
        Py_DECREF(active_preset_item);
        return nullptr;
    }
    const bool need_to_save_to_custom = active_preset_item == Py_None || (active_is_custom == 1 && target_is_custom == 0);
    if (need_to_save_to_custom)
    {
        PyObject* current_visibility_string = PyObject_CallMethod(preferences, "getValue", "s", "general/visible_settings");
        if (current_visibility_string == nullptr)
        {
            Py_DECREF(preset_item);
            Py_DECREF(preferences);
            Py_DECREF(items);
            Py_DECREF(active_preset_item);
            return nullptr;
        }
        const int has_current_visibility = PyObject_IsTrue(current_visibility_string);
        if (has_current_visibility < 0)
        {
            Py_DECREF(current_visibility_string);
            Py_DECREF(preset_item);
            Py_DECREF(preferences);
            Py_DECREF(items);
            Py_DECREF(active_preset_item);
            return nullptr;
        }
        if (has_current_visibility == 1)
        {
            PyObject* save_custom = PyObject_CallMethod(preferences, "setValue", "sO", "cura/custom_visible_settings", current_visibility_string);
            if (save_custom == nullptr)
            {
                Py_DECREF(current_visibility_string);
                Py_DECREF(preset_item);
                Py_DECREF(preferences);
                Py_DECREF(items);
                Py_DECREF(active_preset_item);
                return nullptr;
            }
            Py_DECREF(save_custom);
        }
        Py_DECREF(current_visibility_string);
    }

    PyObject* new_visibility_string = setting_visibility_model_settings_string(preset_item);
    if (new_visibility_string == nullptr)
    {
        Py_DECREF(preset_item);
        Py_DECREF(preferences);
        Py_DECREF(items);
        Py_DECREF(active_preset_item);
        return nullptr;
    }
    if (target_is_custom == 1)
    {
        Py_DECREF(new_visibility_string);
        new_visibility_string = PyObject_CallMethod(preferences, "getValue", "s", "cura/custom_visible_settings");
        if (new_visibility_string == nullptr)
        {
            Py_DECREF(preset_item);
            Py_DECREF(preferences);
            Py_DECREF(items);
            Py_DECREF(active_preset_item);
            return nullptr;
        }
        if (new_visibility_string == Py_None)
        {
            Py_DECREF(new_visibility_string);
            new_visibility_string = PyObject_CallMethod(preferences, "getValue", "s", "general/visible_settings");
            if (new_visibility_string == nullptr)
            {
                Py_DECREF(preset_item);
                Py_DECREF(preferences);
                Py_DECREF(items);
                Py_DECREF(active_preset_item);
                return nullptr;
            }
        }
    }

    PyObject* set_visible_settings = PyObject_CallMethod(preferences, "setValue", "sO", "general/visible_settings", new_visibility_string);
    PyObject* set_active_preset = set_visible_settings != nullptr ? PyObject_CallMethod(preferences, "setValue", "sO", "cura/active_setting_visibility_preset", preset_id) : nullptr;
    Py_DECREF(new_visibility_string);
    if (set_visible_settings == nullptr || set_active_preset == nullptr)
    {
        Py_XDECREF(set_active_preset);
        Py_XDECREF(set_visible_settings);
        Py_DECREF(preset_item);
        Py_DECREF(preferences);
        Py_DECREF(items);
        Py_DECREF(active_preset_item);
        return nullptr;
    }
    Py_DECREF(set_active_preset);
    Py_DECREF(set_visible_settings);

    if (PyObject_SetAttrString(model, "_active_preset_item", preset_item) < 0 ||
        setting_visibility_model_emit_active_preset_changed(model) != 0)
    {
        Py_DECREF(preset_item);
        Py_DECREF(preferences);
        Py_DECREF(items);
        Py_DECREF(active_preset_item);
        return nullptr;
    }

    Py_DECREF(preset_item);
    Py_DECREF(preferences);
    Py_DECREF(items);
    Py_DECREF(active_preset_item);
    Py_RETURN_NONE;
}

PyObject* setting_visibility_model_on_preferences_changed(PyObject*, PyObject* args)
{
    PyObject* model = nullptr;
    PyObject* name = nullptr;
    if (!PyArg_ParseTuple(args, "OO:setting_visibility_model_on_preferences_changed", &model, &name))
    {
        return nullptr;
    }
    if (PyUnicode_CompareWithASCIIString(name, "general/visible_settings") != 0)
    {
        Py_RETURN_NONE;
    }

    PyObject* preferences = PyObject_GetAttrString(model, "_preferences");
    if (preferences == nullptr)
    {
        return nullptr;
    }
    PyObject* visibility_string = PyObject_CallMethod(preferences, "getValue", "s", "general/visible_settings");
    if (visibility_string == nullptr)
    {
        Py_DECREF(preferences);
        return nullptr;
    }
    const int result = setting_visibility_model_sync_active_item(model, preferences, visibility_string, true);
    Py_DECREF(visibility_string);
    Py_DECREF(preferences);
    if (result != 0)
    {
        return nullptr;
    }
    Py_RETURN_NONE;
}

