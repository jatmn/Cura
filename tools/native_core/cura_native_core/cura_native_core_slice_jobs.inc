PyObject* process_sliced_layers_job_run(PyObject*, PyObject* args)
{
    PyObject* job = nullptr;
    if (!PyArg_ParseTuple(args, "O:process_sliced_layers_job_run", &job))
    {
        return nullptr;
    }

    PyObject* build_plate = PyObject_CallMethod(job, "getBuildPlate", nullptr);
    if (build_plate == nullptr)
    {
        return nullptr;
    }

    PyObject* kwargs = Py_BuildValue("{sO}", "build_plate", build_plate);
    Py_DECREF(build_plate);
    PyObject* context_manager = enter_profiler_measure("preview.process_sliced_layers_job", kwargs);
    Py_XDECREF(kwargs);
    if (context_manager == nullptr)
    {
        return nullptr;
    }

    PyObject* native_core = import_attr("cura.Native", "_cura_native_core");
    PyObject* result = native_core != nullptr ? PyObject_CallMethod(native_core, "run_process_sliced_layers_job", "O", job) : nullptr;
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

PyObject* run_process_sliced_layers_job(PyObject*, PyObject* args)
{
    PyObject* job = nullptr;
    if (!PyArg_ParseTuple(args, "O:run_process_sliced_layers_job", &job))
    {
        return nullptr;
    }

    const auto start_time = std::chrono::steady_clock::now();
    PyObject* build_plate_number = get_process_layers_build_plate(job);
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
        PyObject* this_layer = get_layer_data_builder_layer_internal(layer_data, abs_layer_number, true);
        PyObject* height_object = PyObject_GetAttrString(layer, "height");
        PyObject* thickness_object = PyObject_GetAttrString(layer, "thickness");
        const double layer_height = height_object != nullptr ? PyFloat_AsDouble(height_object) : 0.0;
        const int set_height_result = height_object != nullptr ? set_layer_data_builder_layer_attr_internal(layer_data, abs_layer_number, height_object, "_height") : -1;
        const int set_thickness_result = thickness_object != nullptr ? set_layer_data_builder_layer_attr_internal(layer_data, abs_layer_number, thickness_object, "_thickness") : -1;
        Py_XDECREF(height_object);
        Py_XDECREF(thickness_object);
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
        if (set_height_result != 0 || set_thickness_result != 0)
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

PyObject* process_sliced_layers_job_initialize(PyObject*, PyObject* args)
{
    PyObject* job = nullptr;
    PyObject* layers = nullptr;
    if (!PyArg_ParseTuple(args, "OO:process_sliced_layers_job_initialize", &job, &layers))
    {
        return nullptr;
    }

    PyObject* module = import_module_with_fallback("plugins.CuraEngineBackend.ProcessSlicedLayersJob");
    PyObject* application_type = module != nullptr ? PyObject_GetAttrString(module, "Application") : nullptr;
    PyObject* message_type = module != nullptr ? PyObject_GetAttrString(module, "Message") : nullptr;
    PyObject* catalog = module != nullptr ? PyObject_GetAttrString(module, "catalog") : nullptr;
    Py_XDECREF(module);
    PyObject* application = application_type != nullptr ? PyObject_CallMethod(application_type, "getInstance", nullptr) : nullptr;
    Py_XDECREF(application_type);
    PyObject* controller = application != nullptr ? PyObject_CallMethod(application, "getController", nullptr) : nullptr;
    PyObject* scene = controller != nullptr ? PyObject_CallMethod(controller, "getScene", nullptr) : nullptr;
    Py_XDECREF(controller);
    Py_XDECREF(application);
    PyObject* progress_text = catalog != nullptr ? PyObject_CallMethod(catalog, "i18nc", "ss", "@info:status", "Processing Layers") : nullptr;
    Py_XDECREF(catalog);
    PyObject* zero = PyLong_FromLong(0);
    PyObject* minus_one = PyLong_FromLong(-1);
    PyObject* progress_message = (message_type != nullptr && progress_text != nullptr && zero != nullptr && minus_one != nullptr)
        ? PyObject_CallFunctionObjArgs(message_type, progress_text, zero, Py_False, minus_one, nullptr)
        : nullptr;
    Py_XDECREF(message_type);
    Py_XDECREF(progress_text);
    Py_XDECREF(zero);
    Py_XDECREF(minus_one);
    if (scene == nullptr || progress_message == nullptr)
    {
        Py_XDECREF(scene);
        Py_XDECREF(progress_message);
        return nullptr;
    }

    auto* state = new ProcessLayersJobState();
    state->build_plate_number = Py_NewRef(Py_None);
    state->progress_message = Py_NewRef(progress_message);
    PyObject* capsule = PyCapsule_New(state, PROCESS_LAYERS_JOB_STATE_CAPSULE, destroy_process_layers_job_state);
    if (state->build_plate_number == nullptr || state->progress_message == nullptr || capsule == nullptr ||
        PyObject_SetAttrString(job, "_layers", layers) != 0 ||
        PyObject_SetAttrString(job, "_scene", scene) != 0 ||
        PyObject_SetAttrString(job, "_native_process_layers_job_state", capsule) != 0)
    {
        Py_DECREF(scene);
        Py_DECREF(progress_message);
        if (capsule != nullptr)
        {
            Py_DECREF(capsule);
        }
        else
        {
            Py_XDECREF(state->build_plate_number);
            Py_XDECREF(state->progress_message);
            delete state;
        }
        return nullptr;
    }

    Py_DECREF(scene);
    Py_DECREF(progress_message);
    Py_DECREF(capsule);
    Py_RETURN_NONE;
}

PyObject* process_sliced_layers_job_abort(PyObject*, PyObject* args)
{
    PyObject* job = nullptr;
    if (!PyArg_ParseTuple(args, "O:process_sliced_layers_job_abort", &job))
    {
        return nullptr;
    }

    ProcessLayersJobState* state = get_process_layers_job_state(job);
    if (state == nullptr)
    {
        return nullptr;
    }
    state->abort_requested = true;
    Py_RETURN_NONE;
}

PyObject* process_sliced_layers_job_set_build_plate(PyObject*, PyObject* args)
{
    PyObject* job = nullptr;
    PyObject* build_plate_number = nullptr;
    if (!PyArg_ParseTuple(args, "OO:process_sliced_layers_job_set_build_plate", &job, &build_plate_number))
    {
        return nullptr;
    }

    if (set_process_layers_build_plate(job, build_plate_number) != 0)
    {
        return nullptr;
    }
    Py_RETURN_NONE;
}

PyObject* process_sliced_layers_job_get_build_plate(PyObject*, PyObject* args)
{
    PyObject* job = nullptr;
    if (!PyArg_ParseTuple(args, "O:process_sliced_layers_job_get_build_plate", &job))
    {
        return nullptr;
    }
    return get_process_layers_build_plate(job);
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
        PyObject* progress_message = get_process_layers_progress_message(job);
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

PyObject* start_slice_job_run(PyObject*, PyObject* args)
{
    PyObject* job = nullptr;
    if (!PyArg_ParseTuple(args, "O:start_slice_job_run", &job))
    {
        return nullptr;
    }

    PyObject* build_plate = PyObject_CallMethod(job, "getBuildPlate", nullptr);
    if (build_plate == nullptr)
    {
        return nullptr;
    }

    PyObject* kwargs = Py_BuildValue("{sO}", "build_plate", build_plate);
    Py_DECREF(build_plate);
    PyObject* context_manager = enter_profiler_measure("slicing_prep.start_slice_job.run", kwargs);
    Py_XDECREF(kwargs);
    if (context_manager == nullptr)
    {
        return nullptr;
    }

    PyObject* native_core = import_attr("cura.Native", "_cura_native_core");
    PyObject* result = native_core != nullptr ? PyObject_CallMethod(native_core, "run_start_slice_job", "O", job) : nullptr;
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

PyObject* run_start_slice_job(PyObject*, PyObject* args)
{
    PyObject* job = nullptr;
    if (!PyArg_ParseTuple(args, "O:run_start_slice_job", &job))
    {
        return nullptr;
    }

    PyObject* build_plate_number = get_start_slice_job_build_plate(job);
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

    PyObject* scene = get_start_slice_job_scene(job);
    PyObject* slice_message = get_start_slice_job_slice_message(job);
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
        PyObject* cancelled = PyObject_CallMethod(job, "isCancelled", nullptr);
        const int is_cancelled = cancelled != nullptr ? PyObject_IsTrue(cancelled) : -1;
        Py_XDECREF(cancelled);
        if (is_cancelled < 0)
        {
            Py_DECREF(machine_error_checker);
            Py_DECREF(stack);
            Py_DECREF(application);
            Py_DECREF(scene);
            Py_DECREF(slice_message);
            Py_DECREF(build_plate_number);
            return nullptr;
        }
        if (is_cancelled)
        {
            Py_DECREF(machine_error_checker);
            Py_DECREF(stack);
            Py_DECREF(application);
            Py_DECREF(scene);
            Py_DECREF(slice_message);
            Py_DECREF(build_plate_number);
            Py_RETURN_NONE;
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
    if (call_logger_log("d", "Preparing native slice message payload...") != 0)
    {
        Py_DECREF(one_at_a_time_iterator_class);
        Py_DECREF(backend_plugins);
        Py_DECREF(initial_extruder_nr);
        Py_DECREF(active_extruder_stacks);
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
    if (call_logger_log("d", "Native slice message payload prepared.") != 0)
    {
        Py_DECREF(prepare_result);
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
        if (set_start_slice_job_associated_disabled_extruders(job, disabled_extruders) != 0)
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

PyObject* start_slice_job_initialize(PyObject*, PyObject* args)
{
    PyObject* job = nullptr;
    PyObject* slice_message = nullptr;
    if (!PyArg_ParseTuple(args, "OO:start_slice_job_initialize", &job, &slice_message))
    {
        return nullptr;
    }

    PyObject* application_type = import_attr("plugins.CuraEngineBackend.StartSliceJob", "CuraApplication");
    PyObject* application = application_type != nullptr ? PyObject_CallMethod(application_type, "getInstance", nullptr) : nullptr;
    Py_XDECREF(application_type);
    PyObject* controller = application != nullptr ? PyObject_CallMethod(application, "getController", nullptr) : nullptr;
    PyObject* scene = controller != nullptr ? PyObject_CallMethod(controller, "getScene", nullptr) : nullptr;
    Py_XDECREF(controller);
    Py_XDECREF(application);
    if (scene == nullptr)
    {
        return nullptr;
    }

    auto* state = new StartSliceJobState();
    state->scene = Py_NewRef(scene);
    state->slice_message = Py_NewRef(slice_message);
    state->build_plate_number = Py_NewRef(Py_None);
    state->associated_disabled_extruders = PyList_New(0);
    PyObject* capsule = PyCapsule_New(state, START_SLICE_JOB_STATE_CAPSULE, destroy_start_slice_job_state);
    if (state->scene == nullptr || state->slice_message == nullptr || state->build_plate_number == nullptr ||
        state->associated_disabled_extruders == nullptr || capsule == nullptr ||
        PyObject_SetAttrString(job, "_native_start_slice_job_state", capsule) != 0)
    {
        Py_DECREF(scene);
        if (capsule != nullptr)
        {
            Py_DECREF(capsule);
        }
        else
        {
            Py_XDECREF(state->scene);
            Py_XDECREF(state->slice_message);
            Py_XDECREF(state->build_plate_number);
            Py_XDECREF(state->associated_disabled_extruders);
            delete state;
        }
        return nullptr;
    }

    Py_DECREF(scene);
    Py_DECREF(capsule);
    Py_RETURN_NONE;
}

PyObject* start_slice_job_get_slice_message(PyObject*, PyObject* args)
{
    PyObject* job = nullptr;
    if (!PyArg_ParseTuple(args, "O:start_slice_job_get_slice_message", &job))
    {
        return nullptr;
    }
    return get_start_slice_job_slice_message(job);
}

PyObject* start_slice_job_get_associated_disabled_extruders(PyObject*, PyObject* args)
{
    PyObject* job = nullptr;
    if (!PyArg_ParseTuple(args, "O:start_slice_job_get_associated_disabled_extruders", &job))
    {
        return nullptr;
    }
    return get_start_slice_job_associated_disabled_extruders(job);
}

PyObject* start_slice_job_set_build_plate(PyObject*, PyObject* args)
{
    PyObject* job = nullptr;
    PyObject* build_plate_number = nullptr;
    if (!PyArg_ParseTuple(args, "OO:start_slice_job_set_build_plate", &job, &build_plate_number))
    {
        return nullptr;
    }
    if (set_start_slice_job_build_plate(job, build_plate_number) != 0)
    {
        return nullptr;
    }
    Py_RETURN_NONE;
}

PyObject* start_slice_job_get_build_plate(PyObject*, PyObject* args)
{
    PyObject* job = nullptr;
    if (!PyArg_ParseTuple(args, "O:start_slice_job_get_build_plate", &job))
    {
        return nullptr;
    }
    return get_start_slice_job_build_plate(job);
}

PyObject* start_slice_job_cancel(PyObject*, PyObject* args)
{
    PyObject* job = nullptr;
    if (!PyArg_ParseTuple(args, "O:start_slice_job_cancel", &job))
    {
        return nullptr;
    }

    PyObject* job_module = PyImport_ImportModule("UM.Job");
    PyObject* job_class = job_module != nullptr ? PyObject_GetAttrString(job_module, "Job") : nullptr;
    PyObject* cancel_result = job_class != nullptr ? PyObject_CallMethod(job_class, "cancel", "O", job) : nullptr;
    Py_XDECREF(job_class);
    Py_XDECREF(job_module);
    if (cancel_result == nullptr)
    {
        return nullptr;
    }
    Py_DECREF(cancel_result);

    StartSliceJobState* state = get_start_slice_job_state(job);
    if (state == nullptr)
    {
        if (PyObject_SetAttrString(job, "_is_cancelled", Py_True) != 0)
        {
            return nullptr;
        }
        Py_RETURN_NONE;
    }
    state->is_cancelled = true;
    Py_RETURN_NONE;
}

PyObject* start_slice_job_is_cancelled(PyObject*, PyObject* args)
{
    PyObject* job = nullptr;
    if (!PyArg_ParseTuple(args, "O:start_slice_job_is_cancelled", &job))
    {
        return nullptr;
    }
    StartSliceJobState* state = get_start_slice_job_state(job);
    if (state == nullptr)
    {
        PyObject* value = PyObject_GetAttrString(job, "_is_cancelled");
        if (value == nullptr)
        {
            return nullptr;
        }
        const int result = PyObject_IsTrue(value);
        Py_DECREF(value);
        if (result < 0)
        {
            return nullptr;
        }
        if (result)
        {
            Py_RETURN_TRUE;
        }
        Py_RETURN_FALSE;
    }
    if (state->is_cancelled)
    {
        Py_RETURN_TRUE;
    }
    Py_RETURN_FALSE;
}

PyObject* start_slice_job_set_is_cancelled(PyObject*, PyObject* args)
{
    PyObject* job = nullptr;
    PyObject* value = nullptr;
    if (!PyArg_ParseTuple(args, "OO:start_slice_job_set_is_cancelled", &job, &value))
    {
        return nullptr;
    }
    StartSliceJobState* state = get_start_slice_job_state(job);
    if (state == nullptr)
    {
        if (PyObject_SetAttrString(job, "_is_cancelled", value) != 0)
        {
            return nullptr;
        }
        Py_RETURN_NONE;
    }
    const int bool_value = PyObject_IsTrue(value);
    if (bool_value < 0)
    {
        return nullptr;
    }
    state->is_cancelled = bool_value != 0;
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
    if (is_cancelled)
    {
        Py_DECREF(job_result);
        Py_RETURN_NONE;
    }
    if (has_job_error || is_error_result)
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
    if (call_logger_log("d", "Sending native slice message to backend socket...") != 0)
    {
        Py_XDECREF(socket);
        Py_XDECREF(slice_message);
        Py_DECREF(application);
        Py_DECREF(job_result);
        return nullptr;
    }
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
    if (call_logger_log("d", "Backend socket sendMessage returned.") != 0)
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

