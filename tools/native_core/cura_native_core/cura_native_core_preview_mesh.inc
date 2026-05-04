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

int get_polygon_cached_span(PyObject* polygon, const char* begin_attribute, const char* end_attribute, long* out_span);

PyObject* layer_polygon_build(PyObject*, PyObject* args)
{
    PyObject* polygon = nullptr;
    PyObject* vertices = nullptr;
    PyObject* colors = nullptr;
    PyObject* line_dimensions = nullptr;
    PyObject* feedrates = nullptr;
    PyObject* extruders = nullptr;
    PyObject* line_types = nullptr;
    PyObject* indices = nullptr;
    long vertex_offset = 0;
    long index_offset = 0;
    if (!PyArg_ParseTuple(args, "OllOOOOOOO:layer_polygon_build",
                          &polygon,
                          &vertex_offset,
                          &index_offset,
                          &vertices,
                          &colors,
                          &line_dimensions,
                          &feedrates,
                          &extruders,
                          &line_types,
                          &indices))
    {
        return nullptr;
    }

    if (layer_polygon_build_into_buffers_internal(
            polygon,
            static_cast<npy_intp>(vertex_offset),
            static_cast<npy_intp>(index_offset),
            vertices,
            colors,
            line_dimensions,
            feedrates,
            extruders,
            line_types,
            indices) != 0)
    {
        return nullptr;
    }
    Py_RETURN_NONE;
}

PyObject* layer_polygon_initialize(PyObject*, PyObject* args)
{
    PyObject* polygon = nullptr;
    if (!PyArg_ParseTuple(args, "O:layer_polygon_initialize", &polygon))
    {
        return nullptr;
    }
    if (layer_polygon_initialize_internal(polygon) != 0)
    {
        return nullptr;
    }
    Py_RETURN_NONE;
}

PyObject* layer_polygon_get_color_map(PyObject*, PyObject* args)
{
    PyObject* polygon_type = nullptr;
    if (!PyArg_ParseTuple(args, "O:layer_polygon_get_color_map", &polygon_type))
    {
        return nullptr;
    }

    PyObject* cached = PyObject_GetAttrString(polygon_type, "_LayerPolygon__color_map");
    if (cached == nullptr)
    {
        PyErr_Clear();
    }
    else if (cached != Py_None)
    {
        return cached;
    }
    Py_XDECREF(cached);

    PyObject* application_type = import_attr("UM.Qt.QtApplication", "QtApplication");
    PyObject* application = application_type != nullptr ? PyObject_CallMethod(application_type, "getInstance", nullptr) : nullptr;
    Py_XDECREF(application_type);
    PyObject* theme = application != nullptr ? PyObject_CallMethod(application, "getTheme", nullptr) : nullptr;
    Py_XDECREF(application);
    if (theme == nullptr)
    {
        return nullptr;
    }

    constexpr std::array<const char*, 15> color_names = {
        "layerview_none",
        "layerview_inset_0",
        "layerview_inset_x",
        "layerview_skin",
        "layerview_support",
        "layerview_skirt",
        "layerview_infill",
        "layerview_support_infill",
        "layerview_move_combing",
        "layerview_move_retraction",
        "layerview_support_interface",
        "layerview_prime_tower",
        "layerview_move_while_retracting",
        "layerview_move_while_unretracting",
        "layerview_move_retraction",
    };

    npy_intp dims[2] = { static_cast<npy_intp>(color_names.size()), 4 };
    PyObject* color_map = PyArray_SimpleNew(2, dims, NPY_FLOAT32);
    if (color_map == nullptr)
    {
        Py_DECREF(theme);
        return nullptr;
    }

    auto* color_map_data = reinterpret_cast<float*>(PyArray_DATA(reinterpret_cast<PyArrayObject*>(color_map)));
    for (Py_ssize_t index = 0; index < static_cast<Py_ssize_t>(color_names.size()); ++index)
    {
        PyObject* color = PyObject_CallMethod(theme, "getColor", "s", color_names[index]);
        PyObject* rgba = color != nullptr ? PyObject_CallMethod(color, "getRgbF", nullptr) : nullptr;
        Py_XDECREF(color);
        if (rgba == nullptr)
        {
            Py_DECREF(theme);
            Py_DECREF(color_map);
            return nullptr;
        }
        PyObject* sequence = PySequence_Fast(rgba, "theme color must be a sequence");
        Py_DECREF(rgba);
        if (sequence == nullptr || PySequence_Fast_GET_SIZE(sequence) < 4)
        {
            Py_XDECREF(sequence);
            Py_DECREF(theme);
            Py_DECREF(color_map);
            if (!PyErr_Occurred())
            {
                PyErr_SetString(PyExc_ValueError, "theme color must have four channels");
            }
            return nullptr;
        }
        for (Py_ssize_t channel = 0; channel < 4; ++channel)
        {
            const double value = PyFloat_AsDouble(PySequence_Fast_GET_ITEM(sequence, channel));
            if (PyErr_Occurred())
            {
                Py_DECREF(sequence);
                Py_DECREF(theme);
                Py_DECREF(color_map);
                return nullptr;
            }
            color_map_data[index * 4 + channel] = static_cast<float>(value);
        }
        Py_DECREF(sequence);
    }
    Py_DECREF(theme);

    if (PyObject_SetAttrString(polygon_type, "_LayerPolygon__color_map", color_map) != 0)
    {
        Py_DECREF(color_map);
        return nullptr;
    }
    return color_map;
}

PyObject* layer_polygon_get_colors(PyObject*, PyObject* args)
{
    PyObject* polygon = nullptr;
    if (!PyArg_ParseTuple(args, "O:layer_polygon_get_colors", &polygon))
    {
        return nullptr;
    }
    return PyObject_GetAttrString(polygon, "_colors");
}

PyObject* layer_polygon_map_line_type_to_color(PyObject*, PyObject* args)
{
    PyObject* polygon = nullptr;
    PyObject* line_types = nullptr;
    if (!PyArg_ParseTuple(args, "OO:layer_polygon_map_line_type_to_color", &polygon, &line_types))
    {
        return nullptr;
    }
    PyObject* color_map = PyObject_GetAttrString(polygon, "_color_map");
    if (color_map == nullptr)
    {
        return nullptr;
    }
    PyObject* result = PyObject_GetItem(color_map, line_types);
    Py_DECREF(color_map);
    return result;
}

PyObject* layer_polygon_is_infill_or_skin_type(PyObject*, PyObject* args)
{
    PyObject* polygon = nullptr;
    PyObject* line_types = nullptr;
    if (!PyArg_ParseTuple(args, "OO:layer_polygon_is_infill_or_skin_type", &polygon, &line_types))
    {
        return nullptr;
    }
    PyObject* line_type_map = PyObject_GetAttrString(polygon, "_is_infill_or_skin_type_map");
    if (line_type_map == nullptr)
    {
        return nullptr;
    }
    PyObject* result = PyObject_GetItem(line_type_map, line_types);
    Py_DECREF(line_type_map);
    return result;
}

PyObject* layer_polygon_line_mesh_vertex_count(PyObject*, PyObject* args)
{
    PyObject* polygon = nullptr;
    if (!PyArg_ParseTuple(args, "O:layer_polygon_line_mesh_vertex_count", &polygon))
    {
        return nullptr;
    }
    long count = 0;
    const int cached_result = get_polygon_cached_span(polygon, "_vertex_begin", "_vertex_end", &count);
    if (cached_result != 0)
    {
        if (cached_result > 0)
        {
            PyErr_SetString(PyExc_AttributeError, "LayerPolygon cached vertex span is unavailable");
        }
        return nullptr;
    }
    return PyLong_FromLong(count);
}

PyObject* layer_polygon_line_mesh_element_count(PyObject*, PyObject* args)
{
    PyObject* polygon = nullptr;
    if (!PyArg_ParseTuple(args, "O:layer_polygon_line_mesh_element_count", &polygon))
    {
        return nullptr;
    }
    long count = 0;
    const int cached_result = get_polygon_cached_span(polygon, "_index_begin", "_index_end", &count);
    if (cached_result != 0)
    {
        if (cached_result > 0)
        {
            PyErr_SetString(PyExc_AttributeError, "LayerPolygon cached index span is unavailable");
        }
        return nullptr;
    }
    return PyLong_FromLong(count);
}

PyObject* layer_set_height(PyObject*, PyObject* args)
{
    PyObject* layer = nullptr;
    PyObject* height = nullptr;
    if (!PyArg_ParseTuple(args, "OO:layer_set_height", &layer, &height))
    {
        return nullptr;
    }
    if (PyObject_SetAttrString(layer, "_height", height) != 0)
    {
        return nullptr;
    }
    Py_RETURN_NONE;
}

PyObject* layer_set_thickness(PyObject*, PyObject* args)
{
    PyObject* layer = nullptr;
    PyObject* thickness = nullptr;
    if (!PyArg_ParseTuple(args, "OO:layer_set_thickness", &layer, &thickness))
    {
        return nullptr;
    }
    if (PyObject_SetAttrString(layer, "_thickness", thickness) != 0)
    {
        return nullptr;
    }
    Py_RETURN_NONE;
}

PyObject* layer_data_builder_initialize(PyObject*, PyObject* args)
{
    PyObject* builder = nullptr;
    if (!PyArg_ParseTuple(args, "O:layer_data_builder_initialize", &builder))
    {
        return nullptr;
    }

    PyObject* layers = PyDict_New();
    PyObject* element_counts = PyDict_New();
    if (layers == nullptr || element_counts == nullptr)
    {
        Py_XDECREF(layers);
        Py_XDECREF(element_counts);
        return nullptr;
    }
    const int set_layers = PyObject_SetAttrString(builder, "_layers", layers);
    const int set_counts = set_layers == 0 ? PyObject_SetAttrString(builder, "_element_counts", element_counts) : -1;
    Py_DECREF(layers);
    Py_DECREF(element_counts);
    if (set_layers != 0 || set_counts != 0)
    {
        return nullptr;
    }
    Py_RETURN_NONE;
}

PyObject* layer_data_builder_add_layer(PyObject*, PyObject* args)
{
    PyObject* builder = nullptr;
    long layer_number = 0;
    if (!PyArg_ParseTuple(args, "Ol:layer_data_builder_add_layer", &builder, &layer_number))
    {
        return nullptr;
    }
    PyObject* layer_object = get_layer_data_builder_layer_internal(builder, layer_number, true);
    if (layer_object == nullptr)
    {
        return nullptr;
    }
    Py_DECREF(layer_object);
    Py_RETURN_NONE;
}

PyObject* layer_data_builder_get_layer(PyObject*, PyObject* args)
{
    PyObject* builder = nullptr;
    long layer_number = 0;
    if (!PyArg_ParseTuple(args, "Ol:layer_data_builder_get_layer", &builder, &layer_number))
    {
        return nullptr;
    }
    return get_layer_data_builder_layer_internal(builder, layer_number, false);
}

PyObject* layer_data_builder_set_layer_height(PyObject*, PyObject* args)
{
    PyObject* builder = nullptr;
    PyObject* height = nullptr;
    long layer_number = 0;
    if (!PyArg_ParseTuple(args, "OlO:layer_data_builder_set_layer_height", &builder, &layer_number, &height))
    {
        return nullptr;
    }
    if (set_layer_data_builder_layer_attr_internal(builder, layer_number, height, "_height") != 0)
    {
        return nullptr;
    }
    Py_RETURN_NONE;
}

PyObject* layer_data_builder_set_layer_thickness(PyObject*, PyObject* args)
{
    PyObject* builder = nullptr;
    PyObject* thickness = nullptr;
    long layer_number = 0;
    if (!PyArg_ParseTuple(args, "OlO:layer_data_builder_set_layer_thickness", &builder, &layer_number, &thickness))
    {
        return nullptr;
    }
    if (set_layer_data_builder_layer_attr_internal(builder, layer_number, thickness, "_thickness") != 0)
    {
        return nullptr;
    }
    Py_RETURN_NONE;
}

PyObject* layer_data_builder_get_layers(PyObject*, PyObject* args)
{
    PyObject* builder = nullptr;
    if (!PyArg_ParseTuple(args, "O:layer_data_builder_get_layers", &builder))
    {
        return nullptr;
    }
    return get_layer_data_builder_layers_mapping(builder);
}

PyObject* layer_data_builder_get_element_counts(PyObject*, PyObject* args)
{
    PyObject* builder = nullptr;
    if (!PyArg_ParseTuple(args, "O:layer_data_builder_get_element_counts", &builder))
    {
        return nullptr;
    }

    PyObject* element_counts = PyObject_GetAttrString(builder, "_element_counts");
    if (element_counts == nullptr)
    {
        return nullptr;
    }
    if (PyDict_Check(element_counts) == 0)
    {
        PyErr_SetString(PyExc_TypeError, "LayerDataBuilder._element_counts must be a dict");
        Py_DECREF(element_counts);
        return nullptr;
    }
    return element_counts;
}

PyObject* layer_data_get_layer(PyObject*, PyObject* args)
{
    PyObject* layer_data = nullptr;
    PyObject* layer_key = nullptr;
    if (!PyArg_ParseTuple(args, "OO:layer_data_get_layer", &layer_data, &layer_key))
    {
        return nullptr;
    }

    PyObject* layers_mapping = get_layer_data_dict_attr(layer_data, "_layers");
    if (layers_mapping == nullptr)
    {
        return nullptr;
    }

    PyObject* layer_object = PyDict_GetItemWithError(layers_mapping, layer_key);
    if (layer_object != nullptr)
    {
        Py_INCREF(layer_object);
        Py_DECREF(layers_mapping);
        return layer_object;
    }
    if (PyErr_Occurred())
    {
        Py_DECREF(layers_mapping);
        return nullptr;
    }

    Py_DECREF(layers_mapping);
    Py_INCREF(Py_None);
    return Py_None;
}

PyObject* layer_data_get_layers(PyObject*, PyObject* args)
{
    PyObject* layer_data = nullptr;
    if (!PyArg_ParseTuple(args, "O:layer_data_get_layers", &layer_data))
    {
        return nullptr;
    }
    return get_layer_data_dict_attr(layer_data, "_layers");
}

PyObject* layer_data_get_element_counts(PyObject*, PyObject* args)
{
    PyObject* layer_data = nullptr;
    if (!PyArg_ParseTuple(args, "O:layer_data_get_element_counts", &layer_data))
    {
        return nullptr;
    }
    return get_layer_data_dict_attr(layer_data, "_element_counts");
}

int get_polygon_cached_span(PyObject* polygon, const char* begin_attribute, const char* end_attribute, long* out_span)
{
    PyObject* begin_object = PyObject_GetAttrString(polygon, begin_attribute);
    PyObject* end_object = PyObject_GetAttrString(polygon, end_attribute);
    if (begin_object == nullptr || end_object == nullptr)
    {
        PyErr_Clear();
        Py_XDECREF(begin_object);
        Py_XDECREF(end_object);
        return 1;
    }
    if (PyLong_Check(begin_object) == 0 || PyLong_Check(end_object) == 0)
    {
        Py_DECREF(begin_object);
        Py_DECREF(end_object);
        return 1;
    }

    const long begin = PyLong_AsLong(begin_object);
    const long end = PyLong_AsLong(end_object);
    Py_DECREF(begin_object);
    Py_DECREF(end_object);
    if (PyErr_Occurred())
    {
        return -1;
    }

    *out_span = end - begin;
    return 0;
}

PyObject* layer_initialize(PyObject*, PyObject* args)
{
    PyObject* layer = nullptr;
    long layer_id = 0;
    if (!PyArg_ParseTuple(args, "Ol:layer_initialize", &layer, &layer_id))
    {
        return nullptr;
    }

    PyObject* layer_id_object = PyLong_FromLong(layer_id);
    PyObject* polygons = PyList_New(0);
    PyObject* zero_float = PyFloat_FromDouble(0.0);
    PyObject* zero_count = PyLong_FromLong(0);
    if (layer_id_object == nullptr || polygons == nullptr || zero_float == nullptr || zero_count == nullptr)
    {
        Py_XDECREF(layer_id_object);
        Py_XDECREF(polygons);
        Py_XDECREF(zero_float);
        Py_XDECREF(zero_count);
        return nullptr;
    }

    const int set_id = PyObject_SetAttrString(layer, "_id", layer_id_object);
    const int set_height = set_id == 0 ? PyObject_SetAttrString(layer, "_height", zero_float) : -1;
    const int set_thickness = set_height == 0 ? PyObject_SetAttrString(layer, "_thickness", zero_float) : -1;
    const int set_polygons = set_thickness == 0 ? PyObject_SetAttrString(layer, "_polygons", polygons) : -1;
    const int set_count = set_polygons == 0 ? PyObject_SetAttrString(layer, "_element_count", zero_count) : -1;
    Py_DECREF(layer_id_object);
    Py_DECREF(polygons);
    Py_DECREF(zero_float);
    Py_DECREF(zero_count);
    if (set_id != 0 || set_height != 0 || set_thickness != 0 || set_polygons != 0 || set_count != 0)
    {
        return nullptr;
    }
    Py_RETURN_NONE;
}

PyObject* layer_get_height(PyObject*, PyObject* args)
{
    PyObject* layer = nullptr;
    if (!PyArg_ParseTuple(args, "O:layer_get_height", &layer))
    {
        return nullptr;
    }
    return PyObject_GetAttrString(layer, "_height");
}

PyObject* layer_get_thickness(PyObject*, PyObject* args)
{
    PyObject* layer = nullptr;
    if (!PyArg_ParseTuple(args, "O:layer_get_thickness", &layer))
    {
        return nullptr;
    }
    return PyObject_GetAttrString(layer, "_thickness");
}

PyObject* layer_get_polygons(PyObject*, PyObject* args)
{
    PyObject* layer = nullptr;
    if (!PyArg_ParseTuple(args, "O:layer_get_polygons", &layer))
    {
        return nullptr;
    }
    return PyObject_GetAttrString(layer, "_polygons");
}

PyObject* layer_get_element_count(PyObject*, PyObject* args)
{
    PyObject* layer = nullptr;
    if (!PyArg_ParseTuple(args, "O:layer_get_element_count", &layer))
    {
        return nullptr;
    }
    return PyObject_GetAttrString(layer, "_element_count");
}

PyObject* layer_polygon_get_extruder(PyObject*, PyObject* args)
{
    PyObject* polygon = nullptr;
    if (!PyArg_ParseTuple(args, "O:layer_polygon_get_extruder", &polygon))
    {
        return nullptr;
    }
    return PyObject_GetAttrString(polygon, "_extruder");
}

PyObject* layer_polygon_get_types(PyObject*, PyObject* args)
{
    PyObject* polygon = nullptr;
    if (!PyArg_ParseTuple(args, "O:layer_polygon_get_types", &polygon))
    {
        return nullptr;
    }
    return PyObject_GetAttrString(polygon, "_types");
}

PyObject* layer_polygon_get_data(PyObject*, PyObject* args)
{
    PyObject* polygon = nullptr;
    if (!PyArg_ParseTuple(args, "O:layer_polygon_get_data", &polygon))
    {
        return nullptr;
    }
    return PyObject_GetAttrString(polygon, "_data");
}

PyObject* layer_polygon_get_element_count(PyObject*, PyObject* args)
{
    PyObject* polygon = nullptr;
    if (!PyArg_ParseTuple(args, "O:layer_polygon_get_element_count", &polygon))
    {
        return nullptr;
    }
    long count = 0;
    const int cached_result = get_polygon_cached_span(polygon, "_index_begin", "_index_end", &count);
    if (cached_result != 0)
    {
        if (cached_result > 0)
        {
            PyErr_SetString(PyExc_AttributeError, "LayerPolygon cached index span is unavailable");
        }
        return nullptr;
    }
    return PyLong_FromLong(count * 2);
}

PyObject* layer_polygon_get_line_widths(PyObject*, PyObject* args)
{
    PyObject* polygon = nullptr;
    if (!PyArg_ParseTuple(args, "O:layer_polygon_get_line_widths", &polygon))
    {
        return nullptr;
    }
    return PyObject_GetAttrString(polygon, "_line_widths");
}

PyObject* layer_polygon_get_line_thicknesses(PyObject*, PyObject* args)
{
    PyObject* polygon = nullptr;
    if (!PyArg_ParseTuple(args, "O:layer_polygon_get_line_thicknesses", &polygon))
    {
        return nullptr;
    }
    return PyObject_GetAttrString(polygon, "_line_thicknesses");
}

PyObject* layer_polygon_get_line_feedrates(PyObject*, PyObject* args)
{
    PyObject* polygon = nullptr;
    if (!PyArg_ParseTuple(args, "O:layer_polygon_get_line_feedrates", &polygon))
    {
        return nullptr;
    }
    return PyObject_GetAttrString(polygon, "_line_feedrates");
}

PyObject* layer_polygon_get_jump_mask(PyObject*, PyObject* args)
{
    PyObject* polygon = nullptr;
    if (!PyArg_ParseTuple(args, "O:layer_polygon_get_jump_mask", &polygon))
    {
        return nullptr;
    }
    return PyObject_GetAttrString(polygon, "_jump_mask");
}

PyObject* layer_polygon_get_mesh_line_count(PyObject*, PyObject* args)
{
    PyObject* polygon = nullptr;
    if (!PyArg_ParseTuple(args, "O:layer_polygon_get_mesh_line_count", &polygon))
    {
        return nullptr;
    }
    return PyObject_GetAttrString(polygon, "_mesh_line_count");
}

PyObject* layer_polygon_get_jump_count(PyObject*, PyObject* args)
{
    PyObject* polygon = nullptr;
    if (!PyArg_ParseTuple(args, "O:layer_polygon_get_jump_count", &polygon))
    {
        return nullptr;
    }
    return PyObject_GetAttrString(polygon, "_jump_count");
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
        long count = 0;
        const int cached_result = get_polygon_cached_span(polygon, "_vertex_begin", "_vertex_end", &count);
        if (cached_result < 0)
        {
            Py_DECREF(polygon_sequence);
            return nullptr;
        }
        if (cached_result > 0)
        {
            PyObject* count_object = PyObject_CallMethod(polygon, "lineMeshVertexCount", nullptr);
            count = count_object != nullptr ? PyLong_AsLong(count_object) : 0;
            Py_XDECREF(count_object);
            if (PyErr_Occurred())
            {
                Py_DECREF(polygon_sequence);
                return nullptr;
            }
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
        long count = 0;
        const int cached_result = get_polygon_cached_span(polygon, "_index_begin", "_index_end", &count);
        if (cached_result < 0)
        {
            Py_DECREF(polygon_sequence);
            return nullptr;
        }
        if (cached_result > 0)
        {
            PyObject* count_object = PyObject_CallMethod(polygon, "lineMeshElementCount", nullptr);
            count = count_object != nullptr ? PyLong_AsLong(count_object) : 0;
            Py_XDECREF(count_object);
            if (PyErr_Occurred())
            {
                Py_DECREF(polygon_sequence);
                return nullptr;
            }
        }
        total += count;
    }

    Py_DECREF(polygon_sequence);
    return PyLong_FromLong(total);
}

PyObject* layer_build(PyObject*, PyObject* args)
{
    PyObject* layer = nullptr;
    PyObject* vertices = nullptr;
    PyObject* colors = nullptr;
    PyObject* line_dimensions = nullptr;
    PyObject* feedrates = nullptr;
    PyObject* extruders = nullptr;
    PyObject* line_types = nullptr;
    PyObject* indices = nullptr;
    long vertex_offset = 0;
    long index_offset = 0;
    if (!PyArg_ParseTuple(args, "OllOOOOOOO:layer_build",
                          &layer,
                          &vertex_offset,
                          &index_offset,
                          &vertices,
                          &colors,
                          &line_dimensions,
                          &feedrates,
                          &extruders,
                          &line_types,
                          &indices))
    {
        return nullptr;
    }
    return layer_build_internal(
        layer,
        static_cast<npy_intp>(vertex_offset),
        static_cast<npy_intp>(index_offset),
        vertices,
        colors,
        line_dimensions,
        feedrates,
        extruders,
        line_types,
        indices);
}

PyObject* layer_create_mesh(PyObject*, PyObject* args)
{
    PyObject* layer = nullptr;
    if (!PyArg_ParseTuple(args, "O:layer_create_mesh", &layer))
    {
        return nullptr;
    }
    return build_preview_layer_mesh_or_jumps_internal(layer, true);
}

PyObject* layer_create_jumps(PyObject*, PyObject* args)
{
    PyObject* layer = nullptr;
    if (!PyArg_ParseTuple(args, "O:layer_create_jumps", &layer))
    {
        return nullptr;
    }
    return build_preview_layer_mesh_or_jumps_internal(layer, false);
}

PyObject* layer_create_mesh_or_jumps_compat(PyObject*, PyObject* args)
{
    PyObject* layer = nullptr;
    int make_mesh = 0;
    if (!PyArg_ParseTuple(args, "Op:layer_create_mesh_or_jumps_compat", &layer, &make_mesh))
    {
        return nullptr;
    }
    return build_preview_layer_mesh_or_jumps_internal(layer, make_mesh != 0);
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

PyObject* layer_data_builder_profiled_build(PyObject*, PyObject* args)
{
    PyObject* builder = nullptr;
    PyObject* material_color_map = nullptr;
    double line_type_brightness = 1.0;
    if (!PyArg_ParseTuple(args, "OO|d:layer_data_builder_profiled_build", &builder, &material_color_map, &line_type_brightness))
    {
        return nullptr;
    }

    PyObject* layers = PyObject_GetAttrString(builder, "_layers");
    if (layers == nullptr)
    {
        return nullptr;
    }
    const Py_ssize_t layer_count = PyObject_Length(layers);
    Py_DECREF(layers);
    if (layer_count < 0)
    {
        return nullptr;
    }

    PyObject* kwargs = Py_BuildValue("{sn}", "layer_count", layer_count);
    PyObject* context_manager = enter_profiler_measure("preview.layer_data_builder.build", kwargs);
    Py_XDECREF(kwargs);
    if (context_manager == nullptr)
    {
        return nullptr;
    }

    PyObject* native_core = import_attr("cura.Native", "_cura_native_core");
    PyObject* result = native_core != nullptr
        ? PyObject_CallMethod(native_core, "build_layer_data", "OOd", builder, material_color_map, line_type_brightness)
        : nullptr;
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

