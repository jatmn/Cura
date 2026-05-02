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
        PyObject* begin_object = PyObject_GetAttrString(polygon, "_vertex_begin");
        PyObject* end_object = PyObject_GetAttrString(polygon, "_vertex_end");
        if (begin_object != nullptr && end_object != nullptr && PyLong_Check(begin_object) != 0 && PyLong_Check(end_object) != 0)
        {
            const long begin = PyLong_AsLong(begin_object);
            const long end = PyLong_AsLong(end_object);
            Py_DECREF(begin_object);
            Py_DECREF(end_object);
            if (PyErr_Occurred())
            {
                Py_DECREF(polygon_sequence);
                return nullptr;
            }
            total += end - begin;
            continue;
        }
        PyErr_Clear();
        Py_XDECREF(begin_object);
        Py_XDECREF(end_object);

        PyObject* count_object = PyObject_CallMethod(polygon, "lineMeshVertexCount", nullptr);
        const long count = count_object != nullptr ? PyLong_AsLong(count_object) : 0;
        Py_XDECREF(count_object);
        if (PyErr_Occurred())
        {
            Py_DECREF(polygon_sequence);
            return nullptr;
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
        PyObject* begin_object = PyObject_GetAttrString(polygon, "_index_begin");
        PyObject* end_object = PyObject_GetAttrString(polygon, "_index_end");
        if (begin_object != nullptr && end_object != nullptr && PyLong_Check(begin_object) != 0 && PyLong_Check(end_object) != 0)
        {
            const long begin = PyLong_AsLong(begin_object);
            const long end = PyLong_AsLong(end_object);
            Py_DECREF(begin_object);
            Py_DECREF(end_object);
            if (PyErr_Occurred())
            {
                Py_DECREF(polygon_sequence);
                return nullptr;
            }
            total += end - begin;
            continue;
        }
        PyErr_Clear();
        Py_XDECREF(begin_object);
        Py_XDECREF(end_object);

        PyObject* count_object = PyObject_CallMethod(polygon, "lineMeshElementCount", nullptr);
        const long count = count_object != nullptr ? PyLong_AsLong(count_object) : 0;
        Py_XDECREF(count_object);
        if (PyErr_Occurred())
        {
            Py_DECREF(polygon_sequence);
            return nullptr;
        }
        total += count;
    }

    Py_DECREF(polygon_sequence);
    return PyLong_FromLong(total);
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

