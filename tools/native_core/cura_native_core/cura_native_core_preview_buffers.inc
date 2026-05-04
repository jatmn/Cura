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

PyObject* get_layer_data_builder_layers_mapping(PyObject* builder)
{
    PyObject* layers_mapping = PyObject_GetAttrString(builder, "_layers");
    if (layers_mapping == nullptr)
    {
        return nullptr;
    }
    if (PyDict_Check(layers_mapping) == 0)
    {
        PyErr_SetString(PyExc_TypeError, "LayerDataBuilder._layers must be a dict");
        Py_DECREF(layers_mapping);
        return nullptr;
    }
    return layers_mapping;
}

PyObject* get_layer_data_builder_layer_internal(PyObject* builder, long layer_number, bool create_if_missing)
{
    PyObject* layers_mapping = get_layer_data_builder_layers_mapping(builder);
    if (layers_mapping == nullptr)
    {
        return nullptr;
    }

    PyObject* layer_number_object = PyLong_FromLong(layer_number);
    if (layer_number_object == nullptr)
    {
        Py_DECREF(layers_mapping);
        return nullptr;
    }

    PyObject* layer_object = PyDict_GetItemWithError(layers_mapping, layer_number_object);
    if (layer_object != nullptr)
    {
        Py_INCREF(layer_object);
        Py_DECREF(layer_number_object);
        Py_DECREF(layers_mapping);
        return layer_object;
    }
    if (PyErr_Occurred())
    {
        Py_DECREF(layer_number_object);
        Py_DECREF(layers_mapping);
        return nullptr;
    }
    if (!create_if_missing)
    {
        Py_DECREF(layer_number_object);
        Py_DECREF(layers_mapping);
        Py_INCREF(Py_None);
        return Py_None;
    }

    PyObject* layer_type = import_attr("cura.Layer", "Layer");
    PyObject* new_layer = layer_type != nullptr ? PyObject_CallFunctionObjArgs(layer_type, layer_number_object, nullptr) : nullptr;
    Py_XDECREF(layer_type);
    if (new_layer == nullptr || PyDict_SetItem(layers_mapping, layer_number_object, new_layer) != 0)
    {
        Py_XDECREF(new_layer);
        Py_DECREF(layer_number_object);
        Py_DECREF(layers_mapping);
        return nullptr;
    }

    Py_DECREF(layer_number_object);
    Py_DECREF(layers_mapping);
    return new_layer;
}

int set_layer_data_builder_layer_attr_internal(PyObject* builder, long layer_number, PyObject* value, const char* attribute_name)
{
    PyObject* layer_object = get_layer_data_builder_layer_internal(builder, layer_number, true);
    if (layer_object == nullptr)
    {
        return -1;
    }

    const int result = PyObject_SetAttrString(layer_object, attribute_name, value);
    Py_DECREF(layer_object);
    return result;
}

PyObject* get_layer_data_dict_attr(PyObject* layer_data, const char* attribute_name)
{
    PyObject* mapping = PyObject_GetAttrString(layer_data, attribute_name);
    if (mapping == nullptr)
    {
        return nullptr;
    }
    if (PyDict_Check(mapping) == 0)
    {
        PyErr_Format(PyExc_TypeError, "LayerData.%s must be a dict", attribute_name);
        Py_DECREF(mapping);
        return nullptr;
    }
    return mapping;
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
    PyObject* layers_mapping = get_layer_data_builder_layers_mapping(builder);
    PyObject* layer_keys = layers_mapping != nullptr ? PyMapping_Keys(layers_mapping) : nullptr;
    if (layers_mapping == nullptr || layer_keys == nullptr || PyList_Sort(layer_keys) != 0)
    {
        Py_XDECREF(layer_keys);
        Py_XDECREF(layers_mapping);
        return nullptr;
    }

    PyObject* material_color_array = PyArray_FROM_OTF(material_color_map, NPY_FLOAT32, NPY_ARRAY_IN_ARRAY | NPY_ARRAY_FORCECAST);
    if (material_color_array == nullptr ||
        PyArray_NDIM(reinterpret_cast<PyArrayObject*>(material_color_array)) != 2 ||
        PyArray_DIMS(reinterpret_cast<PyArrayObject*>(material_color_array))[1] != 4)
    {
        if (material_color_array != nullptr && !PyErr_Occurred())
        {
            PyErr_SetString(PyExc_ValueError, "material_color_map must be castable to float32 with shape (n, 4)");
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
            PyObject* colors_object = PyObject_GetAttrString(polygon, "_colors");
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

int require_writeable_array(PyObject* object, int typenum, int ndim, npy_intp trailing_dim, const char* name, PyArrayObject** out)
{
    if (!PyArray_Check(object))
    {
        PyErr_Format(PyExc_TypeError, "%s must be a numpy.ndarray", name);
        return -1;
    }
    auto* array = reinterpret_cast<PyArrayObject*>(object);
    if (PyArray_TYPE(array) != typenum || PyArray_NDIM(array) != ndim || !PyArray_ISCARRAY(array) || !PyArray_ISWRITEABLE(array))
    {
        PyErr_Format(PyExc_TypeError, "%s must be a writable C-contiguous ndarray with the expected dtype", name);
        return -1;
    }
    if (trailing_dim >= 0 && PyArray_DIMS(array)[ndim - 1] != trailing_dim)
    {
        PyErr_Format(PyExc_ValueError, "%s has an unexpected trailing dimension", name);
        return -1;
    }
    *out = array;
    return 0;
}

PyObject* column_numeric_array(PyObject* object, int typenum, const char* name)
{
    PyObject* array = PyArray_FROM_OTF(object, typenum, NPY_ARRAY_IN_ARRAY | NPY_ARRAY_FORCECAST);
    if (array == nullptr)
    {
        return nullptr;
    }
    if (PyArray_NDIM(reinterpret_cast<PyArrayObject*>(array)) > 2)
    {
        PyErr_Format(PyExc_ValueError, "%s must be one- or two-dimensional", name);
        Py_DECREF(array);
        return nullptr;
    }

    const npy_intp size = PyArray_SIZE(reinterpret_cast<PyArrayObject*>(array));
    npy_intp dims[2] = { size, 1 };
    PyArray_Dims new_dims = { dims, 2 };
    PyObject* reshaped = PyArray_Newshape(reinterpret_cast<PyArrayObject*>(array), &new_dims, NPY_CORDER);
    Py_DECREF(array);
    return reshaped;
}

int layer_polygon_initialize_internal(PyObject* polygon)
{
    PyObject* types_object = PyObject_GetAttrString(polygon, "_types");
    PyObject* line_widths_object = PyObject_GetAttrString(polygon, "_line_widths");
    PyObject* line_thicknesses_object = PyObject_GetAttrString(polygon, "_line_thicknesses");
    PyObject* line_feedrates_object = PyObject_GetAttrString(polygon, "_line_feedrates");
    PyObject* color_map_object = PyObject_CallMethod(polygon, "getColorMap", nullptr);

    PyObject* types_array = types_object != nullptr ? column_numeric_array(types_object, NPY_INT32, "_types") : nullptr;
    PyObject* line_widths_array = line_widths_object != nullptr ? column_numeric_array(line_widths_object, NPY_FLOAT32, "_line_widths") : nullptr;
    PyObject* line_thicknesses_array = line_thicknesses_object != nullptr ? column_numeric_array(line_thicknesses_object, NPY_FLOAT32, "_line_thicknesses") : nullptr;
    PyObject* line_feedrates_array = line_feedrates_object != nullptr ? column_numeric_array(line_feedrates_object, NPY_FLOAT32, "_line_feedrates") : nullptr;
    PyObject* color_map_array = color_map_object != nullptr ? PyArray_FROM_OTF(color_map_object, NPY_FLOAT32, NPY_ARRAY_IN_ARRAY | NPY_ARRAY_FORCECAST) : nullptr;

    Py_XDECREF(types_object);
    Py_XDECREF(line_widths_object);
    Py_XDECREF(line_thicknesses_object);
    Py_XDECREF(line_feedrates_object);
    Py_XDECREF(color_map_object);

    if (types_array == nullptr || line_widths_array == nullptr || line_thicknesses_array == nullptr ||
        line_feedrates_array == nullptr || color_map_array == nullptr)
    {
        Py_XDECREF(types_array);
        Py_XDECREF(line_widths_array);
        Py_XDECREF(line_thicknesses_array);
        Py_XDECREF(line_feedrates_array);
        Py_XDECREF(color_map_array);
        return -1;
    }

    const npy_intp type_count = PyArray_SIZE(reinterpret_cast<PyArrayObject*>(types_array));
    if (PyArray_SIZE(reinterpret_cast<PyArrayObject*>(line_widths_array)) != type_count ||
        PyArray_SIZE(reinterpret_cast<PyArrayObject*>(line_thicknesses_array)) != type_count ||
        PyArray_SIZE(reinterpret_cast<PyArrayObject*>(line_feedrates_array)) != type_count)
    {
        PyErr_SetString(PyExc_ValueError, "LayerPolygon line arrays must match the type count");
        Py_DECREF(types_array);
        Py_DECREF(line_widths_array);
        Py_DECREF(line_thicknesses_array);
        Py_DECREF(line_feedrates_array);
        Py_DECREF(color_map_array);
        return -1;
    }

    const npy_intp color_rows = PyArray_NDIM(reinterpret_cast<PyArrayObject*>(color_map_array)) == 2
        ? PyArray_DIMS(reinterpret_cast<PyArrayObject*>(color_map_array))[0]
        : 0;
    const npy_intp color_columns = PyArray_NDIM(reinterpret_cast<PyArrayObject*>(color_map_array)) == 2
        ? PyArray_DIMS(reinterpret_cast<PyArrayObject*>(color_map_array))[1]
        : 0;
    if (color_rows < 15 || color_columns != 4)
    {
        PyErr_SetString(PyExc_ValueError, "LayerPolygon color map must have shape (n>=15, 4)");
        Py_DECREF(types_array);
        Py_DECREF(line_widths_array);
        Py_DECREF(line_thicknesses_array);
        Py_DECREF(line_feedrates_array);
        Py_DECREF(color_map_array);
        return -1;
    }

    auto* types_data = reinterpret_cast<int32_t*>(PyArray_DATA(reinterpret_cast<PyArrayObject*>(types_array)));
    npy_intp jump_dims[2] = { type_count, 1 };
    npy_intp color_dims[2] = { type_count, 4 };
    npy_intp infill_dims[1] = { 12 };
    PyObject* jump_mask = PyArray_SimpleNew(2, jump_dims, NPY_BOOL);
    PyObject* colors = PyArray_SimpleNew(2, color_dims, NPY_FLOAT32);
    PyObject* infill_skin_map = PyArray_SimpleNew(1, infill_dims, NPY_BOOL);
    if (jump_mask == nullptr || colors == nullptr || infill_skin_map == nullptr)
    {
        Py_XDECREF(jump_mask);
        Py_XDECREF(colors);
        Py_XDECREF(infill_skin_map);
        Py_DECREF(types_array);
        Py_DECREF(line_widths_array);
        Py_DECREF(line_thicknesses_array);
        Py_DECREF(line_feedrates_array);
        Py_DECREF(color_map_array);
        return -1;
    }

    auto* jump_mask_data = reinterpret_cast<npy_bool*>(PyArray_DATA(reinterpret_cast<PyArrayObject*>(jump_mask)));
    auto* colors_data = reinterpret_cast<float*>(PyArray_DATA(reinterpret_cast<PyArrayObject*>(colors)));
    auto* infill_skin_map_data = reinterpret_cast<npy_bool*>(PyArray_DATA(reinterpret_cast<PyArrayObject*>(infill_skin_map)));
    const auto* color_map_data = reinterpret_cast<const float*>(PyArray_DATA(reinterpret_cast<PyArrayObject*>(color_map_array)));

    long jump_count = 0;
    long mesh_line_count = 0;
    long vertex_count = 0;
    for (npy_intp type_index = 0; type_index < type_count; ++type_index)
    {
        if (types_data[type_index] < 0 || types_data[type_index] >= 15)
        {
            types_data[type_index] = 0;
        }
        const bool is_jump = is_move_line_type(types_data[type_index]) || types_data[type_index] == 0;
        jump_mask_data[type_index] = is_jump ? 1 : 0;
        jump_count += is_jump ? 1 : 0;
        mesh_line_count += is_jump ? 0 : 1;
        if (!is_jump)
        {
            ++vertex_count;
        }
        if (type_index > 0 && types_data[type_index] == types_data[type_index - 1])
        {
            ++vertex_count;
        }
        std::memcpy(colors_data + type_index * 4, color_map_data + types_data[type_index] * 4, sizeof(float) * 4);
    }

    std::fill_n(infill_skin_map_data, 12, static_cast<npy_bool>(0));
    infill_skin_map_data[3] = 1;
    infill_skin_map_data[6] = 1;
    infill_skin_map_data[7] = 1;
    infill_skin_map_data[10] = 1;

    PyObject* jump_count_value = PyLong_FromLong(jump_count);
    PyObject* mesh_line_count_value = PyLong_FromLong(mesh_line_count);
    PyObject* vertex_count_value = PyLong_FromLong(vertex_count);
    PyObject* zero_value = PyLong_FromLong(0);
    const int status =
        jump_count_value != nullptr &&
        mesh_line_count_value != nullptr &&
        vertex_count_value != nullptr &&
        zero_value != nullptr &&
        PyObject_SetAttrString(polygon, "_types", types_array) == 0 &&
        PyObject_SetAttrString(polygon, "_line_widths", line_widths_array) == 0 &&
        PyObject_SetAttrString(polygon, "_line_thicknesses", line_thicknesses_array) == 0 &&
        PyObject_SetAttrString(polygon, "_line_feedrates", line_feedrates_array) == 0 &&
        PyObject_SetAttrString(polygon, "_jump_mask", jump_mask) == 0 &&
        PyObject_SetAttrString(polygon, "_jump_count", jump_count_value) == 0 &&
        PyObject_SetAttrString(polygon, "_mesh_line_count", mesh_line_count_value) == 0 &&
        PyObject_SetAttrString(polygon, "_vertex_count", vertex_count_value) == 0 &&
        PyObject_SetAttrString(polygon, "_color_map", color_map_array) == 0 &&
        PyObject_SetAttrString(polygon, "_colors", colors) == 0 &&
        PyObject_SetAttrString(polygon, "_is_infill_or_skin_type_map", infill_skin_map) == 0 &&
        PyObject_SetAttrString(polygon, "_build_cache_line_mesh_mask", Py_None) == 0 &&
        PyObject_SetAttrString(polygon, "_build_cache_needed_points", Py_None) == 0 &&
        PyObject_SetAttrString(polygon, "_vertex_begin", zero_value) == 0 &&
        PyObject_SetAttrString(polygon, "_vertex_end", zero_value) == 0 &&
        PyObject_SetAttrString(polygon, "_index_begin", zero_value) == 0 &&
        PyObject_SetAttrString(polygon, "_index_end", zero_value) == 0
        ? 0
        : -1;

    Py_XDECREF(jump_count_value);
    Py_XDECREF(mesh_line_count_value);
    Py_XDECREF(vertex_count_value);
    Py_XDECREF(zero_value);
    Py_DECREF(types_array);
    Py_DECREF(line_widths_array);
    Py_DECREF(line_thicknesses_array);
    Py_DECREF(line_feedrates_array);
    Py_DECREF(color_map_array);
    Py_DECREF(jump_mask);
    Py_DECREF(colors);
    Py_DECREF(infill_skin_map);
    return status;
}

int layer_polygon_build_into_buffers_internal(PyObject* polygon,
                                              npy_intp vertex_offset,
                                              npy_intp index_offset,
                                              PyObject* vertices_object,
                                              PyObject* colors_object,
                                              PyObject* line_dimensions_object,
                                              PyObject* feedrates_object,
                                              PyObject* extruders_object,
                                              PyObject* line_types_object,
                                              PyObject* indices_object,
                                              npy_intp* out_vertex_end = nullptr,
                                              npy_intp* out_index_end = nullptr)
{
    PyObject* line_mesh_mask_object = PyObject_GetAttrString(polygon, "_build_cache_line_mesh_mask");
    if (line_mesh_mask_object == nullptr)
    {
        PyErr_Clear();
        line_mesh_mask_object = Py_NewRef(Py_None);
    }
    PyObject* needed_points_object = PyObject_GetAttrString(polygon, "_build_cache_needed_points");
    if (needed_points_object == nullptr)
    {
        PyErr_Clear();
        needed_points_object = Py_NewRef(Py_None);
    }
    if (line_mesh_mask_object == Py_None || needed_points_object == Py_None)
    {
        Py_DECREF(line_mesh_mask_object);
        Py_DECREF(needed_points_object);
        if (layer_polygon_build_cache_internal(polygon) != 0)
        {
            return -1;
        }
        line_mesh_mask_object = PyObject_GetAttrString(polygon, "_build_cache_line_mesh_mask");
        needed_points_object = PyObject_GetAttrString(polygon, "_build_cache_needed_points");
        if (line_mesh_mask_object == nullptr || needed_points_object == nullptr)
        {
            Py_XDECREF(line_mesh_mask_object);
            Py_XDECREF(needed_points_object);
            return -1;
        }
    }

    PyObject* data_object = PyObject_GetAttrString(polygon, "data");
    PyObject* types_object = PyObject_GetAttrString(polygon, "types");
    PyObject* line_widths_object = PyObject_GetAttrString(polygon, "lineWidths");
    PyObject* line_thicknesses_object = PyObject_GetAttrString(polygon, "lineThicknesses");
    PyObject* line_feedrates_object = PyObject_GetAttrString(polygon, "lineFeedrates");
    PyObject* polygon_colors_object = PyObject_GetAttrString(polygon, "_colors");
    PyObject* extruder_object = PyObject_GetAttrString(polygon, "extruder");

    PyObject* data_array = data_object != nullptr ? PyArray_FROM_OTF(data_object, NPY_FLOAT32, NPY_ARRAY_IN_ARRAY) : nullptr;
    PyObject* types_array = types_object != nullptr ? PyArray_FROM_OTF(types_object, NPY_INT32, NPY_ARRAY_IN_ARRAY) : nullptr;
    PyObject* line_widths_array = line_widths_object != nullptr ? PyArray_FROM_OTF(line_widths_object, NPY_FLOAT32, NPY_ARRAY_IN_ARRAY) : nullptr;
    PyObject* line_thicknesses_array = line_thicknesses_object != nullptr ? PyArray_FROM_OTF(line_thicknesses_object, NPY_FLOAT32, NPY_ARRAY_IN_ARRAY) : nullptr;
    PyObject* line_feedrates_array = line_feedrates_object != nullptr ? PyArray_FROM_OTF(line_feedrates_object, NPY_FLOAT32, NPY_ARRAY_IN_ARRAY) : nullptr;
    PyObject* polygon_colors_array = polygon_colors_object != nullptr ? PyArray_FROM_OTF(polygon_colors_object, NPY_FLOAT32, NPY_ARRAY_IN_ARRAY) : nullptr;
    PyObject* line_mesh_mask_array = PyArray_FROM_OTF(line_mesh_mask_object, NPY_BOOL, NPY_ARRAY_IN_ARRAY);
    PyObject* needed_points_array = PyArray_FROM_OTF(needed_points_object, NPY_BOOL, NPY_ARRAY_IN_ARRAY);

    Py_XDECREF(data_object);
    Py_XDECREF(types_object);
    Py_XDECREF(line_widths_object);
    Py_XDECREF(line_thicknesses_object);
    Py_XDECREF(line_feedrates_object);
    Py_XDECREF(polygon_colors_object);
    Py_DECREF(line_mesh_mask_object);
    Py_DECREF(needed_points_object);

    const long extruder = extruder_object != nullptr ? PyLong_AsLong(extruder_object) : 0;
    Py_XDECREF(extruder_object);

    PyArrayObject* vertices_array = nullptr;
    PyArrayObject* colors_array = nullptr;
    PyArrayObject* line_dimensions_array = nullptr;
    PyArrayObject* feedrates_array = nullptr;
    PyArrayObject* extruders_array = nullptr;
    PyArrayObject* line_types_array = nullptr;
    PyArrayObject* indices_array = nullptr;

    if (data_array == nullptr || types_array == nullptr || line_widths_array == nullptr ||
        line_thicknesses_array == nullptr || line_feedrates_array == nullptr || polygon_colors_array == nullptr ||
        line_mesh_mask_array == nullptr || needed_points_array == nullptr || PyErr_Occurred() ||
        require_writeable_array(vertices_object, NPY_FLOAT32, 2, 3, "vertices", &vertices_array) != 0 ||
        require_writeable_array(colors_object, NPY_FLOAT32, 2, 4, "colors", &colors_array) != 0 ||
        require_writeable_array(line_dimensions_object, NPY_FLOAT32, 2, 2, "line_dimensions", &line_dimensions_array) != 0 ||
        require_writeable_array(feedrates_object, NPY_FLOAT32, 1, -1, "feedrates", &feedrates_array) != 0 ||
        require_writeable_array(extruders_object, NPY_FLOAT32, 1, -1, "extruders", &extruders_array) != 0 ||
        require_writeable_array(line_types_object, NPY_FLOAT32, 1, -1, "line_types", &line_types_array) != 0 ||
        require_writeable_array(indices_object, NPY_INT32, 2, 2, "indices", &indices_array) != 0)
    {
        Py_XDECREF(data_array);
        Py_XDECREF(types_array);
        Py_XDECREF(line_widths_array);
        Py_XDECREF(line_thicknesses_array);
        Py_XDECREF(line_feedrates_array);
        Py_XDECREF(polygon_colors_array);
        Py_XDECREF(line_mesh_mask_array);
        Py_XDECREF(needed_points_array);
        return -1;
    }

    const npy_intp type_count = PyArray_SIZE(reinterpret_cast<PyArrayObject*>(types_array));
    const npy_intp point_count = PyArray_SIZE(reinterpret_cast<PyArrayObject*>(data_array)) / 3;
    const npy_intp line_width_count = PyArray_SIZE(reinterpret_cast<PyArrayObject*>(line_widths_array));
    const npy_intp line_thickness_count = PyArray_SIZE(reinterpret_cast<PyArrayObject*>(line_thicknesses_array));
    const npy_intp line_feedrate_count = PyArray_SIZE(reinterpret_cast<PyArrayObject*>(line_feedrates_array));
    const npy_intp color_count = PyArray_SIZE(reinterpret_cast<PyArrayObject*>(polygon_colors_array)) / 4;
    if (point_count < type_count + 1 || line_width_count != type_count || line_thickness_count != type_count ||
        line_feedrate_count != type_count || color_count != type_count)
    {
        PyErr_SetString(PyExc_ValueError, "LayerPolygon arrays are inconsistent");
        Py_DECREF(data_array);
        Py_DECREF(types_array);
        Py_DECREF(line_widths_array);
        Py_DECREF(line_thicknesses_array);
        Py_DECREF(line_feedrates_array);
        Py_DECREF(polygon_colors_array);
        Py_DECREF(line_mesh_mask_array);
        Py_DECREF(needed_points_array);
        return -1;
    }

    const auto* points_data = reinterpret_cast<const float*>(PyArray_DATA(reinterpret_cast<PyArrayObject*>(data_array)));
    const auto* types_data = reinterpret_cast<const int32_t*>(PyArray_DATA(reinterpret_cast<PyArrayObject*>(types_array)));
    const auto* line_widths_data = reinterpret_cast<const float*>(PyArray_DATA(reinterpret_cast<PyArrayObject*>(line_widths_array)));
    const auto* line_thicknesses_data = reinterpret_cast<const float*>(PyArray_DATA(reinterpret_cast<PyArrayObject*>(line_thicknesses_array)));
    const auto* line_feedrates_data = reinterpret_cast<const float*>(PyArray_DATA(reinterpret_cast<PyArrayObject*>(line_feedrates_array)));
    const auto* polygon_colors_data = reinterpret_cast<const float*>(PyArray_DATA(reinterpret_cast<PyArrayObject*>(polygon_colors_array)));
    const auto* needed_points_data = reinterpret_cast<const npy_bool*>(PyArray_DATA(reinterpret_cast<PyArrayObject*>(needed_points_array)));

    auto* vertices_data = reinterpret_cast<float*>(PyArray_DATA(vertices_array));
    auto* colors_data = reinterpret_cast<float*>(PyArray_DATA(colors_array));
    auto* line_dimensions_data = reinterpret_cast<float*>(PyArray_DATA(line_dimensions_array));
    auto* feedrates_data = reinterpret_cast<float*>(PyArray_DATA(feedrates_array));
    auto* extruders_data = reinterpret_cast<float*>(PyArray_DATA(extruders_array));
    auto* line_types_data = reinterpret_cast<float*>(PyArray_DATA(line_types_array));
    auto* indices_data = reinterpret_cast<int32_t*>(PyArray_DATA(indices_array));

    const npy_intp vertex_capacity = PyArray_DIMS(vertices_array)[0];
    const npy_intp color_capacity = PyArray_DIMS(colors_array)[0];
    const npy_intp line_dimension_capacity = PyArray_DIMS(line_dimensions_array)[0];
    const npy_intp scalar_capacity = PyArray_DIMS(feedrates_array)[0];
    const npy_intp index_capacity = PyArray_DIMS(indices_array)[0];

    npy_intp current_vertex = vertex_offset;
    npy_intp current_index = index_offset;
    auto write_vertex = [&](npy_intp vertex_index, const float* point, const float* color, float line_width, float line_thickness,
                            float line_feedrate, int32_t line_type_value) {
        vertices_data[vertex_index * 3] = point[0];
        vertices_data[vertex_index * 3 + 1] = point[1];
        vertices_data[vertex_index * 3 + 2] = point[2];

        std::memcpy(colors_data + vertex_index * 4, color, sizeof(float) * 4);

        line_dimensions_data[vertex_index * 2] = line_width;
        line_dimensions_data[vertex_index * 2 + 1] = line_thickness;
        feedrates_data[vertex_index] = line_feedrate;
        extruders_data[vertex_index] = static_cast<float>(extruder);
        line_types_data[vertex_index] = static_cast<float>(line_type_value);
    };

    for (npy_intp type_index = 0; type_index < type_count; ++type_index)
    {
        const bool include_start = needed_points_data[type_index * 2] != 0;
        const float* start_point = points_data + type_index * 3;
        const float* end_point = points_data + (type_index + 1) * 3;
        const float* color = polygon_colors_data + type_index * 4;
        const float line_width = line_widths_data[type_index];
        const float line_thickness = line_thicknesses_data[type_index];
        const float line_feedrate = line_feedrates_data[type_index];
        const int32_t line_type = types_data[type_index];

        const npy_intp vertices_needed = include_start ? 2 : 1;
        if (current_vertex + vertices_needed > vertex_capacity || current_vertex + vertices_needed > color_capacity ||
            current_vertex + vertices_needed > line_dimension_capacity || current_vertex + vertices_needed > scalar_capacity ||
            current_index + 1 > index_capacity)
        {
            PyErr_SetString(PyExc_ValueError, "target preview buffers are too small for LayerPolygon data");
            Py_DECREF(data_array);
            Py_DECREF(types_array);
            Py_DECREF(line_widths_array);
            Py_DECREF(line_thicknesses_array);
            Py_DECREF(line_feedrates_array);
            Py_DECREF(polygon_colors_array);
            Py_DECREF(line_mesh_mask_array);
            Py_DECREF(needed_points_array);
            return -1;
        }

        npy_intp start_vertex_index = current_vertex - 1;
        if (include_start)
        {
            start_vertex_index = current_vertex;
            write_vertex(current_vertex, start_point, color, line_width, line_thickness, line_feedrate, line_type);
            ++current_vertex;
        }

        const npy_intp end_vertex_index = current_vertex;
        write_vertex(current_vertex, end_point, color, line_width, line_thickness, line_feedrate, line_type);
        ++current_vertex;

        indices_data[current_index * 2] = static_cast<int32_t>(start_vertex_index);
        indices_data[current_index * 2 + 1] = static_cast<int32_t>(end_vertex_index);
        ++current_index;
    }

    PyObject* vertex_begin_value = PyLong_FromSsize_t(vertex_offset);
    PyObject* vertex_end_value = PyLong_FromSsize_t(current_vertex);
    PyObject* index_begin_value = PyLong_FromSsize_t(index_offset);
    PyObject* index_end_value = PyLong_FromSsize_t(current_index);
    const int status =
        vertex_begin_value != nullptr &&
        vertex_end_value != nullptr &&
        index_begin_value != nullptr &&
        index_end_value != nullptr &&
        PyObject_SetAttrString(polygon, "_vertex_begin", vertex_begin_value) == 0 &&
        PyObject_SetAttrString(polygon, "_vertex_end", vertex_end_value) == 0 &&
        PyObject_SetAttrString(polygon, "_index_begin", index_begin_value) == 0 &&
        PyObject_SetAttrString(polygon, "_index_end", index_end_value) == 0 &&
        PyObject_SetAttrString(polygon, "_build_cache_line_mesh_mask", Py_None) == 0 &&
        PyObject_SetAttrString(polygon, "_build_cache_needed_points", Py_None) == 0
        ? 0
        : -1;

    Py_XDECREF(vertex_begin_value);
    Py_XDECREF(vertex_end_value);
    Py_XDECREF(index_begin_value);
    Py_XDECREF(index_end_value);

    Py_DECREF(data_array);
    Py_DECREF(types_array);
    Py_DECREF(line_widths_array);
    Py_DECREF(line_thicknesses_array);
    Py_DECREF(line_feedrates_array);
    Py_DECREF(polygon_colors_array);
    Py_DECREF(line_mesh_mask_array);
    Py_DECREF(needed_points_array);

    if (status != 0)
    {
        return -1;
    }

    if (out_vertex_end != nullptr)
    {
        *out_vertex_end = current_vertex;
    }
    if (out_index_end != nullptr)
    {
        *out_index_end = current_index;
    }
    return 0;
}

PyObject* layer_build_internal(PyObject* layer,
                               npy_intp vertex_offset,
                               npy_intp index_offset,
                               PyObject* vertices_object,
                               PyObject* colors_object,
                               PyObject* line_dimensions_object,
                               PyObject* feedrates_object,
                               PyObject* extruders_object,
                               PyObject* line_types_object,
                               PyObject* indices_object)
{
    PyObject* polygons_object = PyObject_GetAttrString(layer, "polygons");
    PyObject* polygon_sequence = polygons_object != nullptr ? PySequence_Fast(polygons_object, "layer polygons must be a sequence") : nullptr;
    Py_XDECREF(polygons_object);
    if (polygon_sequence == nullptr)
    {
        return nullptr;
    }

    npy_intp current_vertex = vertex_offset;
    npy_intp current_index = index_offset;
    long element_count = 0;
    const Py_ssize_t polygon_count = PySequence_Fast_GET_SIZE(polygon_sequence);
    for (Py_ssize_t polygon_index = 0; polygon_index < polygon_count; ++polygon_index)
    {
        PyObject* polygon = PySequence_Fast_GET_ITEM(polygon_sequence, polygon_index);
        npy_intp polygon_vertex_end = current_vertex;
        npy_intp polygon_index_end = current_index;
        if (layer_polygon_build_into_buffers_internal(
                polygon,
                current_vertex,
                current_index,
                vertices_object,
                colors_object,
                line_dimensions_object,
                feedrates_object,
                extruders_object,
                line_types_object,
                indices_object,
                &polygon_vertex_end,
                &polygon_index_end) != 0)
        {
            Py_DECREF(polygon_sequence);
            return nullptr;
        }
        element_count += static_cast<long>((polygon_index_end - current_index) * 2);
        current_vertex = polygon_vertex_end;
        current_index = polygon_index_end;
    }

    PyObject* element_count_value = PyLong_FromLong(element_count);
    PyObject* result = element_count_value != nullptr ? Py_BuildValue("(nn)", current_vertex, current_index) : nullptr;
    const int set_status = element_count_value != nullptr ? PyObject_SetAttrString(layer, "_element_count", element_count_value) : -1;
    Py_XDECREF(element_count_value);
    Py_DECREF(polygon_sequence);
    if (result == nullptr || set_status != 0)
    {
        Py_XDECREF(result);
        return nullptr;
    }
    return result;
}

