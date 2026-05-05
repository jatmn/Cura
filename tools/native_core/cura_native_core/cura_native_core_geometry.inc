PyObject* extract_polygon_points(PyObject* polygon)
{
    if (polygon == nullptr || polygon == Py_None)
    {
        return nullptr;
    }
    PyObject* points = PyObject_CallMethod(polygon, "getPoints", nullptr);
    if (points == nullptr || points == Py_None)
    {
        Py_XDECREF(points);
        return nullptr;
    }
    PyObject* array = PyArray_FROM_OTF(points, NPY_DOUBLE, NPY_ARRAY_IN_ARRAY);
    Py_DECREF(points);
    return array;
}

int collect_mesh_points(PyObject* node, std::vector<double>& output)
{
    PyObject* mesh_data = call_node_method(node, "getMeshData");
    if (mesh_data == nullptr || mesh_data == Py_None)
    {
        Py_XDECREF(mesh_data);
        return 0;
    }
    PyObject* transform = call_node_method(node, "getWorldTransformation");
    if (transform == nullptr)
    {
        Py_DECREF(mesh_data);
        return 0;
    }
    PyObject* vertices = PyObject_CallMethod(mesh_data, "getConvexHullTransformedVertices", "O", transform);
    Py_DECREF(transform);
    Py_DECREF(mesh_data);
    if (vertices == nullptr || vertices == Py_None)
    {
        Py_XDECREF(vertices);
        return 0;
    }
    PyObject* array = PyArray_FROM_OTF(vertices, NPY_DOUBLE, NPY_ARRAY_IN_ARRAY);
    Py_DECREF(vertices);
    if (array == nullptr)
    {
        return 0;
    }
    PyArrayObject* arr = reinterpret_cast<PyArrayObject*>(array);
    const npy_intp rows = PyArray_DIM(arr, 0);
    const npy_intp columns = PyArray_DIM(arr, 1);
    const double* data = static_cast<const double*>(PyArray_DATA(arr));
    for (npy_intp row = 0; row < rows; ++row)
    {
        output.push_back(data[row * columns]);
        output.push_back(data[row * columns + 2]);
    }
    Py_DECREF(array);
    return 0;
}

int collect_node_points_recursive(PyObject* node, std::vector<double>& output, PyObject* convex_hull_node_type)
{
    // Check ConvexHullNode decorator on this node
    if (convex_hull_node_type != nullptr && convex_hull_node_type != Py_None)
    {
        PyObject* decorator = PyObject_CallMethod(node, "getDecorator", "O", convex_hull_node_type);
        if (decorator != nullptr && decorator != Py_None)
        {
            PyObject* hull = PyObject_CallMethod(decorator, "getHull", nullptr);
            Py_DECREF(decorator);
            if (hull != nullptr && hull != Py_None)
            {
                PyObject* points_array = extract_polygon_points(hull);
                Py_DECREF(hull);
                if (points_array != nullptr)
                {
                    PyArrayObject* arr = reinterpret_cast<PyArrayObject*>(points_array);
                    const npy_intp rows = PyArray_DIM(arr, 0);
                    const npy_intp columns = PyArray_DIM(arr, 1);
                    const double* data = static_cast<const double*>(PyArray_DATA(arr));
                    for (npy_intp row = 0; row < rows; ++row)
                    {
                        output.push_back(data[row * columns]);
                        output.push_back(data[row * columns + 1]);
                    }
                    Py_DECREF(points_array);
                    return 0;
                }
                return -1;
            }
            Py_XDECREF(hull);
        }
        Py_XDECREF(decorator);
    }

    // Check if this node is a group
    PyObject* is_group = call_node_decoration(node, "isGroup");
    int group_flag = 0;
    if (is_group != nullptr)
    {
        group_flag = PyObject_IsTrue(is_group);
        Py_DECREF(is_group);
    }

    if (group_flag)
    {
        PyObject* children = call_node_method(node, "getChildren");
        if (children == nullptr || children == Py_None)
        {
            Py_XDECREF(children);
            return 0;
        }
        PyObject* sequence = PySequence_Fast(children, "children must be a sequence");
        Py_DECREF(children);
        if (sequence == nullptr)
        {
            return -1;
        }
        const Py_ssize_t size = PySequence_Fast_GET_SIZE(sequence);
        for (Py_ssize_t index = 0; index < size; ++index)
        {
            PyObject* child = PySequence_Fast_GET_ITEM(sequence, index);
            PyObject* child_hull = PyObject_CallMethod(child, "callDecoration", "s", "_compute2DConvexHull");
            if (child_hull == nullptr)
            {
                Py_DECREF(sequence);
                return -1;
            }
            if (child_hull != Py_None)
            {
                PyObject* points_array = extract_polygon_points(child_hull);
                Py_DECREF(child_hull);
                if (points_array != nullptr)
                {
                    PyArrayObject* arr = reinterpret_cast<PyArrayObject*>(points_array);
                    const npy_intp rows = PyArray_DIM(arr, 0);
                    const npy_intp columns = PyArray_DIM(arr, 1);
                    const double* data = static_cast<const double*>(PyArray_DATA(arr));
                    for (npy_intp row = 0; row < rows; ++row)
                    {
                        output.push_back(data[row * columns]);
                        output.push_back(data[row * columns + 1]);
                    }
                    Py_DECREF(points_array);
                }
            }
            else
            {
                Py_DECREF(child_hull);
            }
        }
        Py_DECREF(sequence);
        return 0;
    }

    // Leaf node: extract mesh points
    return collect_mesh_points(node, output);
}

bool get_point_axis(PyObject* point, const char* axis, double& value)
{
    PyObject* item = PyObject_GetAttrString(point, axis);
    if (item == nullptr || item == Py_None)
    {
        Py_XDECREF(item);
        return false;
    }
    value = PyFloat_AsDouble(item);
    Py_DECREF(item);
    if (PyErr_Occurred())
    {
        return false;
    }
    return true;
}

bool get_node_bounding_center(PyObject* node, double& center_x, double& center_z)
{
    PyObject* bounding_box = PyObject_CallMethod(node, "getBoundingBox", nullptr);
    if (bounding_box == nullptr || bounding_box == Py_None)
    {
        Py_XDECREF(bounding_box);
        return false;
    }
    PyObject* center = PyObject_GetAttrString(bounding_box, "center");
    Py_DECREF(bounding_box);
    if (center == nullptr || center == Py_None)
    {
        Py_XDECREF(center);
        return false;
    }
    const bool ok = get_point_axis(center, "x", center_x) && get_point_axis(center, "z", center_z);
    Py_DECREF(center);
    return ok;
}

PyObject* add_bounding_boxes(PyObject* left, PyObject* right)
{
    if (left == nullptr || left == Py_None)
    {
        Py_XINCREF(right);
        return right;
    }
    return PyNumber_Add(left, right);
}

bool compute_all_at_once_shrinkage_center(PyObject* root, double& center_x, double& center_z)
{
    if (root == nullptr || root == Py_None)
    {
        return false;
    }
    PyObject* children = PyObject_CallMethod(root, "getChildren", nullptr);
    if (children == nullptr || children == Py_None)
    {
        Py_XDECREF(children);
        return false;
    }
    PyObject* sequence = PySequence_Fast(children, "children must be a sequence");
    Py_DECREF(children);
    if (sequence == nullptr)
    {
        return false;
    }

    PyObject* accumulated = nullptr;
    const Py_ssize_t size = PySequence_Fast_GET_SIZE(sequence);
    for (Py_ssize_t index = 0; index < size; ++index)
    {
        PyObject* printed_node = PySequence_Fast_GET_ITEM(sequence, index);
        PyObject* is_sliceable = call_node_decoration(printed_node, "isSliceable");
        PyObject* is_group = call_node_decoration(printed_node, "isGroup");
        const bool include_node = (is_sliceable != nullptr && PyObject_IsTrue(is_sliceable)) || (is_group != nullptr && PyObject_IsTrue(is_group));
        Py_XDECREF(is_sliceable);
        Py_XDECREF(is_group);
        if (!include_node)
        {
            continue;
        }
        PyObject* bounding_box = PyObject_CallMethod(printed_node, "getBoundingBox", nullptr);
        if (bounding_box == nullptr || bounding_box == Py_None)
        {
            Py_XDECREF(bounding_box);
            continue;
        }
        PyObject* next = add_bounding_boxes(accumulated, bounding_box);
        Py_DECREF(bounding_box);
        Py_XDECREF(accumulated);
        accumulated = next;
        if (accumulated == nullptr)
        {
            Py_DECREF(sequence);
            return false;
        }
    }
    Py_DECREF(sequence);
    if (accumulated == nullptr)
    {
        return false;
    }
    PyObject* center = PyObject_GetAttrString(accumulated, "center");
    Py_DECREF(accumulated);
    if (center == nullptr || center == Py_None)
    {
        Py_XDECREF(center);
        return false;
    }
    const bool ok = get_point_axis(center, "x", center_x) && get_point_axis(center, "z", center_z);
    Py_DECREF(center);
    return ok;
}

bool compute_one_at_a_time_shrinkage_center(PyObject* node, PyObject* root, double& center_x, double& center_z)
{
    if (node == nullptr || node == Py_None)
    {
        return false;
    }
    PyObject* ancestor = node;
    Py_INCREF(ancestor);
    while (true)
    {
        PyObject* parent = PyObject_CallMethod(ancestor, "getParent", nullptr);
        if (parent == nullptr)
        {
            Py_DECREF(ancestor);
            return false;
        }
        if (parent == Py_None || parent == root)
        {
            Py_DECREF(parent);
            break;
        }
        Py_DECREF(ancestor);
        ancestor = parent;
    }
    const bool ok = get_node_bounding_center(ancestor, center_x, center_z);
    Py_DECREF(ancestor);
    return ok;
}

PyObject* translated_head_polygon_points(PyObject* head_polygon, double offset_x, double offset_y)
{
    PyObject* head_array = PyArray_FROM_OTF(head_polygon, NPY_DOUBLE, NPY_ARRAY_IN_ARRAY);
    if (head_array == nullptr)
    {
        return nullptr;
    }
    PyArrayObject* arr = reinterpret_cast<PyArrayObject*>(head_array);
    if (PyArray_NDIM(arr) != 2 || PyArray_DIM(arr, 1) < 2)
    {
        Py_DECREF(head_array);
        PyErr_SetString(PyExc_ValueError, "head/fans polygon must be an Nx2 coordinate array");
        return nullptr;
    }
    PyObject* translated = PyArray_NewCopy(arr, NPY_CORDER);
    Py_DECREF(head_array);
    if (translated == nullptr)
    {
        return nullptr;
    }
    PyArrayObject* translated_arr = reinterpret_cast<PyArrayObject*>(translated);
    const npy_intp rows = PyArray_DIM(translated_arr, 0);
    const npy_intp columns = PyArray_DIM(translated_arr, 1);
    auto* data = static_cast<double*>(PyArray_DATA(translated_arr));
    for (npy_intp row = 0; row < rows; ++row)
    {
        data[row * columns] -= offset_x;
        data[row * columns + 1] -= offset_y;
    }
    return translated;
}

PyArrayObject* apply_offset_to_hull_array(PyArrayObject* hull_array, PyObject* settings)
{
    bool hull_array_is_new_reference = false;
    double shrinkage_xy = get_dict_double(settings, "shrinkage_xy", 100.0);
    double total_scale = 1.0;
    if (shrinkage_xy > 0)
    {
        total_scale = shrinkage_xy / 100.0;
    }
    if (total_scale != 1.0)
    {
        PyObject* double_array = PyArray_FROM_OTF(reinterpret_cast<PyObject*>(hull_array), NPY_DOUBLE, NPY_ARRAY_IN_ARRAY);
        if (double_array == nullptr)
        {
            return nullptr;
        }
        PyObject* copied_array = PyArray_NewCopy(reinterpret_cast<PyArrayObject*>(double_array), NPY_CORDER);
        Py_DECREF(double_array);
        if (copied_array == nullptr)
        {
            return nullptr;
        }
        hull_array = reinterpret_cast<PyArrayObject*>(copied_array);
        hull_array_is_new_reference = true;
        double center_x = get_dict_double(settings, "shrinkage_center_x", 0.0);
        double center_z = get_dict_double(settings, "shrinkage_center_z", 0.0);
        const npy_intp rows = PyArray_DIM(hull_array, 0);
        auto* data = static_cast<double*>(PyArray_DATA(hull_array));
        for (npy_intp row = 0; row < rows; ++row)
        {
            data[row * 2] = center_x + (data[row * 2] - center_x) * total_scale;
            data[row * 2 + 1] = center_z + (data[row * 2 + 1] - center_z) * total_scale;
        }
    }

    double xy_offset = get_dict_double(settings, "xy_offset", 0.0);
    double mold_enabled = get_dict_bool(settings, "mold_enabled", 0);
    double mold_width = get_dict_double(settings, "mold_width", 0.0);
    if ((xy_offset != 0.0 || mold_enabled) && PyArray_DIM(hull_array, 0) > 0)
    {
        if (PyArray_TYPE(hull_array) != NPY_FLOAT64 || !PyArray_IS_C_CONTIGUOUS(hull_array))
        {
            PyObject* double_array = PyArray_FROM_OTF(reinterpret_cast<PyObject*>(hull_array), NPY_DOUBLE, NPY_ARRAY_IN_ARRAY);
            if (double_array == nullptr)
            {
                return nullptr;
            }
            PyObject* copied_array = PyArray_NewCopy(reinterpret_cast<PyArrayObject*>(double_array), NPY_CORDER);
            Py_DECREF(double_array);
            if (copied_array == nullptr)
            {
                return nullptr;
            }
            if (hull_array_is_new_reference)
            {
                Py_DECREF(hull_array);
            }
            hull_array = reinterpret_cast<PyArrayObject*>(copied_array);
            hull_array_is_new_reference = true;
        }
        const npy_intp rows = PyArray_DIM(hull_array, 0);
        std::vector<std::array<double, 2>> hull_points;
        hull_points.reserve(static_cast<std::size_t>(rows));
        const auto* data = static_cast<const double*>(PyArray_DATA(hull_array));
        for (npy_intp row = 0; row < rows; ++row)
        {
            hull_points.push_back({data[row * 2], data[row * 2 + 1]});
        }

        const double hull_offset = xy_offset + (mold_enabled ? mold_width : 0.0);
        if (hull_offset > 0.0)
        {
            auto expanded = minkowski_hull_rectangle(hull_points, hull_offset);
            hull_points = std::move(expanded);
        }

        if (hull_points.size() >= 3)
        {
            npy_intp shape[2] = {static_cast<npy_intp>(hull_points.size()), 2};
            PyObject* expanded_array = PyArray_SimpleNew(2, shape, NPY_FLOAT64);
            if (expanded_array != nullptr)
            {
                auto* out = static_cast<double*>(PyArray_DATA(reinterpret_cast<PyArrayObject*>(expanded_array)));
                for (std::size_t i = 0; i < hull_points.size(); ++i)
                {
                    out[i * 2] = hull_points[i][0];
                    out[i * 2 + 1] = hull_points[i][1];
                }
                PyArrayObject* result = reinterpret_cast<PyArrayObject*>(convex_hull_2d(reinterpret_cast<PyArrayObject*>(expanded_array), false));
                Py_DECREF(expanded_array);
                if (result != nullptr)
                {
                    if (hull_array_is_new_reference)
                    {
                        Py_DECREF(hull_array);
                    }
                    hull_array = result;
                    hull_array_is_new_reference = true;
                }
            }
        }
    }
    if (!hull_array_is_new_reference)
    {
        Py_INCREF(hull_array);
    }
    return hull_array;
}

PyArrayObject* apply_adhesion_margin_to_hull_array(PyArrayObject* hull_array, PyObject* settings)
{
    bool hull_array_is_new_reference = false;
    std::string adhesion_type = get_dict_string(settings, "adhesion_type", "none");
    double max_length_available = 0.0;
    double machine_width = get_dict_double(settings, "machine_width", 0.0);
    double machine_depth = get_dict_double(settings, "machine_depth", 0.0);
    if (machine_width > 0 && machine_depth > 0)
    {
        max_length_available = 0.5 * std::min(machine_width, machine_depth);
    }

    double margin = 0.0;
    if (adhesion_type == "raft")
    {
        margin = std::min(max_length_available, std::max(0.0, get_dict_double(settings, "raft_margin", 0.0)));
    }
    else if (adhesion_type == "brim")
    {
        margin = std::min(max_length_available, std::max(0.0, get_dict_double(settings, "brim_line_count", 0.0) * get_dict_double(settings, "skirt_brim_line_width", 0.0)));
    }
    else if (adhesion_type == "none")
    {
        margin = 0.0;
    }
    else if (adhesion_type == "skirt")
    {
        margin = std::min(max_length_available, std::max(0.0, get_dict_double(settings, "skirt_gap", 0.0) + get_dict_double(settings, "skirt_line_count", 0.0) * get_dict_double(settings, "skirt_brim_line_width", 0.0)));
    }
    else
    {
        PyErr_SetString(PyExc_RuntimeError, "Unknown bed adhesion type. Did you forget to update the convex hull calculations for your new bed adhesion type?");
        return nullptr;
    }

    if (margin > 0.0 && PyArray_DIM(hull_array, 0) > 0)
    {
        if (PyArray_TYPE(hull_array) != NPY_FLOAT64 || !PyArray_IS_C_CONTIGUOUS(hull_array))
        {
            PyObject* double_array = PyArray_FROM_OTF(reinterpret_cast<PyObject*>(hull_array), NPY_DOUBLE, NPY_ARRAY_IN_ARRAY);
            if (double_array == nullptr)
            {
                return nullptr;
            }
            PyObject* copied_array = PyArray_NewCopy(reinterpret_cast<PyArrayObject*>(double_array), NPY_CORDER);
            Py_DECREF(double_array);
            if (copied_array == nullptr)
            {
                return nullptr;
            }
            if (hull_array_is_new_reference)
            {
                Py_DECREF(hull_array);
            }
            hull_array = reinterpret_cast<PyArrayObject*>(copied_array);
            hull_array_is_new_reference = true;
        }
        const npy_intp rows = PyArray_DIM(hull_array, 0);
        std::vector<std::array<double, 2>> hull_points;
        hull_points.reserve(static_cast<std::size_t>(rows));
        const auto* data = static_cast<const double*>(PyArray_DATA(hull_array));
        for (npy_intp row = 0; row < rows; ++row)
        {
            hull_points.push_back({data[row * 2], data[row * 2 + 1]});
        }
        auto expanded = minkowski_hull_circle(hull_points, margin);
        npy_intp shape[2] = {static_cast<npy_intp>(expanded.size()), 2};
        PyObject* expanded_array = PyArray_SimpleNew(2, shape, NPY_FLOAT64);
        if (expanded_array != nullptr)
        {
            auto* out = static_cast<double*>(PyArray_DATA(reinterpret_cast<PyArrayObject*>(expanded_array)));
            for (std::size_t i = 0; i < expanded.size(); ++i)
            {
                out[i * 2] = expanded[i][0];
                out[i * 2 + 1] = expanded[i][1];
            }
            PyArrayObject* result = reinterpret_cast<PyArrayObject*>(convex_hull_2d(reinterpret_cast<PyArrayObject*>(expanded_array), false));
            Py_DECREF(expanded_array);
            if (result != nullptr)
            {
                if (hull_array_is_new_reference)
                {
                    Py_DECREF(hull_array);
                }
                hull_array = result;
                hull_array_is_new_reference = true;
            }
        }
    }
    if (!hull_array_is_new_reference)
    {
        Py_INCREF(hull_array);
    }
    return hull_array;
}

PyArrayObject* apply_head_fans_to_hull_array(PyArrayObject* hull_array, PyObject* settings)
{
    bool hull_array_is_new_reference = false;
    if (PyArray_DIM(hull_array, 0) == 0)
    {
        Py_INCREF(hull_array);
        return hull_array;
    }

    PyObject* head_polygon = get_item(settings, "head_with_fans_polygon");
    if (head_polygon == nullptr || head_polygon == Py_None)
    {
        Py_INCREF(hull_array);
        return hull_array;
    }

    PyObject* head_array = PyArray_FROM_OTF(head_polygon, NPY_DOUBLE, NPY_ARRAY_IN_ARRAY);
    if (head_array == nullptr)
    {
        Py_INCREF(hull_array);
        return hull_array;
    }

    PyArrayObject* head_arr = reinterpret_cast<PyArrayObject*>(head_array);
    const npy_intp head_rows = PyArray_DIM(head_arr, 0);
    const npy_intp head_cols = PyArray_DIM(head_arr, 1);
    if (head_rows > 0 && head_cols >= 2)
    {
        const auto* head_data = static_cast<const double*>(PyArray_DATA(head_arr));
        std::vector<std::array<double, 2>> head_points;
        head_points.reserve(static_cast<std::size_t>(head_rows));
        for (npy_intp row = 0; row < head_rows; ++row)
        {
            head_points.push_back({head_data[row * head_cols], head_data[row * head_cols + 1]});
        }
        const npy_intp rows = PyArray_DIM(hull_array, 0);
        std::vector<std::array<double, 2>> hull_points;
        hull_points.reserve(static_cast<std::size_t>(rows));
        const auto* data = static_cast<const double*>(PyArray_DATA(hull_array));
        for (npy_intp row = 0; row < rows; ++row)
        {
            hull_points.push_back({data[row * 2], data[row * 2 + 1]});
        }

        std::vector<std::array<double, 2>> minkowski;
        for (const auto& hp : hull_points)
        {
            for (const auto& mp : head_points)
            {
                minkowski.push_back({hp[0] + mp[0], hp[1] + mp[1]});
            }
        }
        if (minkowski.size() >= 3)
        {
            npy_intp shape[2] = {static_cast<npy_intp>(minkowski.size()), 2};
            PyObject* minkowski_array = PyArray_SimpleNew(2, shape, NPY_FLOAT64);
            if (minkowski_array != nullptr)
            {
                auto* out = static_cast<double*>(PyArray_DATA(reinterpret_cast<PyArrayObject*>(minkowski_array)));
                for (std::size_t i = 0; i < minkowski.size(); ++i)
                {
                    out[i * 2] = minkowski[i][0];
                    out[i * 2 + 1] = minkowski[i][1];
                }
                PyArrayObject* result = reinterpret_cast<PyArrayObject*>(convex_hull_2d(reinterpret_cast<PyArrayObject*>(minkowski_array), false));
                Py_DECREF(minkowski_array);
                if (result != nullptr)
                {
                    hull_array = result;
                    hull_array_is_new_reference = true;
                }
            }
        }
    }
    Py_DECREF(head_array);
    if (!hull_array_is_new_reference)
    {
        Py_INCREF(hull_array);
    }
    return hull_array;
}

PyObject* hull_array_to_float32(PyArrayObject* hull_array)
{
    if (PyArray_TYPE(hull_array) == NPY_FLOAT32)
    {
        return PyArray_NewCopy(hull_array, NPY_CORDER);
    }
    if (PyArray_DIM(hull_array, 0) == 0)
    {
        npy_intp shape[2] = {0, 2};
        return PyArray_SimpleNew(2, shape, NPY_FLOAT32);
    }
    const npy_intp rows = PyArray_DIM(hull_array, 0);
    npy_intp shape[2] = {rows, 2};
    PyObject* float32_array = PyArray_SimpleNew(2, shape, NPY_FLOAT32);
    if (float32_array == nullptr)
    {
        return nullptr;
    }
    const auto* in = static_cast<const double*>(PyArray_DATA(hull_array));
    auto* out = static_cast<float*>(PyArray_DATA(reinterpret_cast<PyArrayObject*>(float32_array)));
    for (npy_intp row = 0; row < rows; ++row)
    {
        out[row * 2] = static_cast<float>(in[row * 2]);
        out[row * 2 + 1] = static_cast<float>(in[row * 2 + 1]);
    }
    return float32_array;
}

int convex_hull_decorator_connect_signal(PyObject* signal, PyObject* callback)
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

int convex_hull_decorator_disconnect_signal(PyObject* signal, PyObject* callback)
{
    if (signal == nullptr || callback == nullptr)
    {
        return -1;
    }
    PyObject* result = PyObject_CallMethod(signal, "disconnect", "O", callback);
    if (result == nullptr)
    {
        return -1;
    }
    Py_DECREF(result);
    return 0;
}

int convex_hull_decorator_init_cache_internal(PyObject* decorator)
{
    PyObject* profiler_module = PyImport_ImportModule("cura.PerformanceProfiler");
    PyObject* mark = profiler_module != nullptr ? PyObject_GetAttrString(profiler_module, "mark") : nullptr;
    PyObject* mark_result = mark != nullptr ? PyObject_CallFunction(mark, "s", "scene.convex_hull.cache_invalidated") : nullptr;
    Py_XDECREF(mark);
    Py_XDECREF(profiler_module);
    if (mark_result == nullptr)
    {
        return -1;
    }
    Py_DECREF(mark_result);

    if (PyObject_SetAttrString(decorator, "_cached_offset_hull", Py_None) < 0 ||
        PyObject_SetAttrString(decorator, "_cached_boundary_hull", Py_None) < 0 ||
        PyObject_SetAttrString(decorator, "_cached_head_full_hull", Py_None) < 0)
    {
        return -1;
    }
    return 0;
}

PyObject* convex_hull_decorator_initialize(PyObject*, PyObject* args)
{
    PyObject* decorator = nullptr;
    if (!PyArg_ParseTuple(args, "O:convex_hull_decorator_initialize", &decorator))
    {
        return nullptr;
    }

    if (PyObject_SetAttrString(decorator, "_convex_hull_node", Py_None) < 0)
    {
        return nullptr;
    }

    PyObject* cache_result = PyObject_CallMethod(decorator, "_init2DConvexHullCache", nullptr);
    if (cache_result == nullptr)
    {
        return nullptr;
    }
    Py_DECREF(cache_result);

    if (PyObject_SetAttrString(decorator, "_global_stack", Py_None) < 0 ||
        PyObject_SetAttrString(decorator, "_recompute_convex_hull_timer", Py_None) < 0 ||
        PyObject_SetAttrString(decorator, "_timer_scheduled_to_be_created", Py_False) < 0)
    {
        return nullptr;
    }

    PyObject* cura_application_class = import_attr("cura.CuraApplication", "CuraApplication");
    PyObject* cura_application = cura_application_class != nullptr ? PyObject_CallMethod(cura_application_class, "getInstance", nullptr) : nullptr;
    if (cura_application_class == nullptr || cura_application == nullptr)
    {
        Py_XDECREF(cura_application);
        Py_XDECREF(cura_application_class);
        return nullptr;
    }

    if (cura_application != Py_None)
    {
        if (PyObject_SetAttrString(decorator, "_timer_scheduled_to_be_created", Py_True) < 0)
        {
            Py_DECREF(cura_application);
            Py_DECREF(cura_application_class);
            return nullptr;
        }
        PyObject* create_timer = PyObject_GetAttrString(decorator, "createRecomputeConvexHullTimer");
        PyObject* call_later_result = create_timer != nullptr ? PyObject_CallMethod(cura_application, "callLater", "O", create_timer) : nullptr;
        Py_XDECREF(create_timer);
        if (call_later_result == nullptr)
        {
            Py_DECREF(cura_application);
            Py_DECREF(cura_application_class);
            return nullptr;
        }
    Py_DECREF(call_later_result);
    }

    PyObject* raft_thickness = PyFloat_FromDouble(0.0);
    PyObject* build_volume = PyObject_CallMethod(cura_application, "getBuildVolume", nullptr);
    PyObject* on_changed = PyObject_GetAttrString(decorator, "_onChanged");
    PyObject* raft_thickness_changed = build_volume != nullptr ? PyObject_GetAttrString(build_volume, "raftThicknessChanged") : nullptr;
    PyObject* global_stack_changed = PyObject_GetAttrString(cura_application, "globalContainerStackChanged");
    PyObject* on_global_stack_changed = PyObject_GetAttrString(decorator, "_onGlobalStackChanged");
    PyObject* controller = PyObject_CallMethod(cura_application, "getController", nullptr);
    PyObject* tool_operation_started = controller != nullptr ? PyObject_GetAttrString(controller, "toolOperationStarted") : nullptr;
    PyObject* tool_operation_stopped = controller != nullptr ? PyObject_GetAttrString(controller, "toolOperationStopped") : nullptr;
    PyObject* decorator_module = PyImport_ImportModule("cura.Scene.ConvexHullDecorator");
    PyObject* application_class = decorator_module != nullptr ? PyObject_GetAttrString(decorator_module, "Application") : nullptr;
    PyObject* application = application_class != nullptr ? PyObject_CallMethod(application_class, "getInstance", nullptr) : nullptr;
    PyObject* application_controller = application != nullptr ? PyObject_CallMethod(application, "getController", nullptr) : nullptr;
    PyObject* scene = application_controller != nullptr ? PyObject_CallMethod(application_controller, "getScene", nullptr) : nullptr;
    PyObject* root = scene != nullptr ? PyObject_CallMethod(scene, "getRoot", nullptr) : nullptr;

    const int connected = raft_thickness_changed != nullptr && on_changed != nullptr &&
        convex_hull_decorator_connect_signal(raft_thickness_changed, on_changed) == 0 &&
        global_stack_changed != nullptr && on_global_stack_changed != nullptr &&
        convex_hull_decorator_connect_signal(global_stack_changed, on_global_stack_changed) == 0 &&
        tool_operation_started != nullptr &&
        convex_hull_decorator_connect_signal(tool_operation_started, on_changed) == 0 &&
        tool_operation_stopped != nullptr &&
        convex_hull_decorator_connect_signal(tool_operation_stopped, on_changed) == 0;

    if (raft_thickness == nullptr || build_volume == nullptr || root == nullptr || !connected ||
        PyObject_SetAttrString(decorator, "_raft_thickness", raft_thickness) < 0 ||
        PyObject_SetAttrString(decorator, "_build_volume", build_volume) < 0 ||
        PyObject_SetAttrString(decorator, "_root", root) < 0)
    {
        Py_XDECREF(root);
        Py_XDECREF(scene);
        Py_XDECREF(application_controller);
        Py_XDECREF(application);
        Py_XDECREF(application_class);
        Py_XDECREF(decorator_module);
        Py_XDECREF(tool_operation_stopped);
        Py_XDECREF(tool_operation_started);
        Py_XDECREF(controller);
        Py_XDECREF(on_global_stack_changed);
        Py_XDECREF(global_stack_changed);
        Py_XDECREF(raft_thickness_changed);
        Py_XDECREF(on_changed);
        Py_XDECREF(build_volume);
        Py_XDECREF(raft_thickness);
        Py_DECREF(cura_application);
        Py_DECREF(cura_application_class);
        return nullptr;
    }

    Py_DECREF(root);
    Py_XDECREF(scene);
    Py_XDECREF(application_controller);
    Py_XDECREF(application);
    Py_XDECREF(application_class);
    Py_XDECREF(decorator_module);
    Py_XDECREF(tool_operation_stopped);
    Py_XDECREF(tool_operation_started);
    Py_XDECREF(controller);
    Py_XDECREF(on_global_stack_changed);
    Py_XDECREF(global_stack_changed);
    Py_XDECREF(raft_thickness_changed);
    Py_XDECREF(on_changed);
    Py_DECREF(build_volume);
    Py_DECREF(raft_thickness);
    Py_DECREF(cura_application);
    Py_DECREF(cura_application_class);

    PyObject* global_stack_result = PyObject_CallMethod(decorator, "_onGlobalStackChanged", nullptr);
    if (global_stack_result == nullptr)
    {
        return nullptr;
    }
    Py_DECREF(global_stack_result);
    Py_RETURN_NONE;
}

PyObject* convex_hull_decorator_init_cache(PyObject*, PyObject* args)
{
    PyObject* decorator = nullptr;
    if (!PyArg_ParseTuple(args, "O:convex_hull_decorator_init_cache", &decorator))
    {
        return nullptr;
    }

    if (convex_hull_decorator_init_cache_internal(decorator) != 0)
    {
        return nullptr;
    }
    Py_RETURN_NONE;
}

PyObject* convex_hull_decorator_create_timer(PyObject*, PyObject* args)
{
    PyObject* decorator = nullptr;
    if (!PyArg_ParseTuple(args, "O:convex_hull_decorator_create_timer", &decorator))
    {
        return nullptr;
    }

    PyObject* decorator_module = PyImport_ImportModule("cura.Scene.ConvexHullDecorator");
    PyObject* qtimer_type = decorator_module != nullptr ? PyObject_GetAttrString(decorator_module, "QTimer") : nullptr;
    PyObject* timer = qtimer_type != nullptr ? PyObject_CallNoArgs(qtimer_type) : nullptr;
    PyObject* set_interval = timer != nullptr ? PyObject_CallMethod(timer, "setInterval", "i", 200) : nullptr;
    PyObject* set_single_shot = set_interval != nullptr ? PyObject_CallMethod(timer, "setSingleShot", "O", Py_True) : nullptr;
    PyObject* timeout = set_single_shot != nullptr ? PyObject_GetAttrString(timer, "timeout") : nullptr;
    PyObject* recompute = timeout != nullptr ? PyObject_GetAttrString(decorator, "recomputeConvexHull") : nullptr;
    const int connected = timeout != nullptr && recompute != nullptr && convex_hull_decorator_connect_signal(timeout, recompute) == 0;

    if (timer == nullptr || !connected || PyObject_SetAttrString(decorator, "_recompute_convex_hull_timer", timer) < 0)
    {
        Py_XDECREF(recompute);
        Py_XDECREF(timeout);
        Py_XDECREF(set_single_shot);
        Py_XDECREF(set_interval);
        Py_XDECREF(timer);
        Py_XDECREF(qtimer_type);
        Py_XDECREF(decorator_module);
        return nullptr;
    }

    Py_XDECREF(recompute);
    Py_XDECREF(timeout);
    Py_XDECREF(set_single_shot);
    Py_XDECREF(set_interval);
    Py_DECREF(timer);
    Py_XDECREF(qtimer_type);
    Py_XDECREF(decorator_module);
    Py_RETURN_NONE;
}

PyObject* convex_hull_decorator_set_node(PyObject*, PyObject* args)
{
    PyObject* decorator = nullptr;
    PyObject* node = nullptr;
    if (!PyArg_ParseTuple(args, "OO:convex_hull_decorator_set_node", &decorator, &node))
    {
        return nullptr;
    }

    PyObject* previous_node = PyObject_GetAttrString(decorator, "_node");
    PyObject* on_changed = PyObject_GetAttrString(decorator, "_onChanged");
    if (previous_node == nullptr || on_changed == nullptr)
    {
        Py_XDECREF(on_changed);
        Py_XDECREF(previous_node);
        return nullptr;
    }

    if (previous_node != Py_None && previous_node != node)
    {
        PyObject* previous_bounding_box_changed = PyObject_GetAttrString(previous_node, "boundingBoxChanged");
        if (previous_bounding_box_changed == nullptr ||
            convex_hull_decorator_disconnect_signal(previous_bounding_box_changed, on_changed) != 0)
        {
            Py_XDECREF(previous_bounding_box_changed);
            Py_DECREF(on_changed);
            Py_DECREF(previous_node);
            return nullptr;
        }
        Py_DECREF(previous_bounding_box_changed);
    }

    PyObject* decorator_base_type = import_attr("UM.Scene.SceneNodeDecorator", "SceneNodeDecorator");
    PyObject* set_node_result = decorator_base_type != nullptr ? PyObject_CallMethod(decorator_base_type, "setNode", "OO", decorator, node) : nullptr;
    if (set_node_result == nullptr)
    {
        Py_XDECREF(set_node_result);
        Py_XDECREF(decorator_base_type);
        Py_DECREF(on_changed);
        Py_DECREF(previous_node);
        return nullptr;
    }
    Py_DECREF(set_node_result);
    Py_XDECREF(decorator_base_type);
    Py_DECREF(previous_node);

    PyObject* bounding_box_changed = PyObject_GetAttrString(node, "boundingBoxChanged");
    if (bounding_box_changed == nullptr || convex_hull_decorator_connect_signal(bounding_box_changed, on_changed) != 0)
    {
        Py_XDECREF(bounding_box_changed);
        Py_DECREF(on_changed);
        return nullptr;
    }
    Py_DECREF(bounding_box_changed);

    PyObject* per_object_stack = PyObject_CallMethod(node, "callDecoration", "s", "getStack");
    if (per_object_stack == nullptr)
    {
        Py_DECREF(on_changed);
        return nullptr;
    }

    const int has_per_object_stack = per_object_stack != Py_None ? PyObject_IsTrue(per_object_stack) : 0;
    if (has_per_object_stack < 0)
    {
        Py_DECREF(per_object_stack);
        Py_DECREF(on_changed);
        return nullptr;
    }
    if (has_per_object_stack)
    {
        PyObject* property_changed = PyObject_GetAttrString(per_object_stack, "propertyChanged");
        PyObject* on_setting_value_changed = PyObject_GetAttrString(decorator, "_onSettingValueChanged");
        if (property_changed == nullptr || on_setting_value_changed == nullptr ||
            convex_hull_decorator_connect_signal(property_changed, on_setting_value_changed) != 0)
        {
            Py_XDECREF(on_setting_value_changed);
            Py_XDECREF(property_changed);
            Py_DECREF(per_object_stack);
            Py_DECREF(on_changed);
            return nullptr;
        }
        Py_DECREF(on_setting_value_changed);
        Py_DECREF(property_changed);
    }
    Py_DECREF(per_object_stack);

    PyObject* changed_result = PyObject_CallObject(on_changed, nullptr);
    Py_DECREF(on_changed);
    if (changed_result == nullptr)
    {
        return nullptr;
    }
    Py_DECREF(changed_result);
    Py_RETURN_NONE;
}

PyObject* convex_hull_decorator_recompute_delayed(PyObject*, PyObject* args)
{
    PyObject* decorator = nullptr;
    if (!PyArg_ParseTuple(args, "O:convex_hull_decorator_recompute_delayed", &decorator))
    {
        return nullptr;
    }

    PyObject* timer = PyObject_GetAttrString(decorator, "_recompute_convex_hull_timer");
    if (timer == nullptr)
    {
        return nullptr;
    }
    if (timer != Py_None)
    {
        PyObject* start_result = PyObject_CallMethod(timer, "start", nullptr);
        Py_DECREF(timer);
        if (start_result == nullptr)
        {
            return nullptr;
        }
        Py_DECREF(start_result);
        Py_RETURN_NONE;
    }
    Py_DECREF(timer);

    PyObject* cura_application_class = import_attr("cura.CuraApplication", "CuraApplication");
    PyObject* cura_application = cura_application_class != nullptr ? PyObject_CallMethod(cura_application_class, "getInstance", nullptr) : nullptr;
    PyObject* timer_scheduled = PyObject_GetAttrString(decorator, "_timer_scheduled_to_be_created");
    if (cura_application == nullptr || timer_scheduled == nullptr)
    {
        Py_XDECREF(timer_scheduled);
        Py_XDECREF(cura_application);
        Py_XDECREF(cura_application_class);
        return nullptr;
    }

    const int timer_scheduled_truth = PyObject_IsTrue(timer_scheduled);
    Py_DECREF(timer_scheduled);
    if (timer_scheduled_truth < 0)
    {
        Py_DECREF(cura_application);
        Py_DECREF(cura_application_class);
        return nullptr;
    }
    const bool should_schedule_timer = timer_scheduled_truth == 0;
    if (should_schedule_timer)
    {
        PyObject* create_timer = PyObject_GetAttrString(decorator, "createRecomputeConvexHullTimer");
        PyObject* create_result = create_timer != nullptr ? PyObject_CallMethod(cura_application, "callLater", "O", create_timer) : nullptr;
        Py_XDECREF(create_timer);
        if (create_result == nullptr)
        {
            Py_DECREF(cura_application);
            Py_DECREF(cura_application_class);
            return nullptr;
        }
        Py_DECREF(create_result);
    }

    PyObject* recompute_delayed = PyObject_GetAttrString(decorator, "recomputeConvexHullDelayed");
    PyObject* recompute_result = recompute_delayed != nullptr ? PyObject_CallMethod(cura_application, "callLater", "O", recompute_delayed) : nullptr;
    Py_XDECREF(recompute_delayed);
    Py_DECREF(cura_application);
    Py_DECREF(cura_application_class);
    if (recompute_result == nullptr)
    {
        return nullptr;
    }
    Py_DECREF(recompute_result);
    Py_RETURN_NONE;
}

PyObject* convex_hull_decorator_recompute(PyObject*, PyObject* args)
{
    PyObject* decorator = nullptr;
    if (!PyArg_ParseTuple(args, "O:convex_hull_decorator_recompute", &decorator))
    {
        return nullptr;
    }

    PyObject* node = PyObject_GetAttrString(decorator, "_node");
    PyObject* root = PyObject_GetAttrString(decorator, "_root");
    if (node == nullptr || root == nullptr)
    {
        Py_XDECREF(root);
        Py_XDECREF(node);
        return nullptr;
    }

    int is_descendant = 0;
    if (node != Py_None)
    {
        PyObject* is_descendant_method = PyObject_GetAttrString(decorator, "_ConvexHullDecorator__isDescendant");
        PyObject* is_descendant_result = is_descendant_method != nullptr ? PyObject_CallFunctionObjArgs(is_descendant_method, root, node, nullptr) : nullptr;
        Py_XDECREF(is_descendant_method);
        if (is_descendant_result == nullptr)
        {
            Py_DECREF(root);
            Py_DECREF(node);
            return nullptr;
        }
        is_descendant = PyObject_IsTrue(is_descendant_result);
        Py_DECREF(is_descendant_result);
        if (is_descendant < 0)
        {
            Py_DECREF(root);
            Py_DECREF(node);
            return nullptr;
        }
    }

    PyObject* convex_hull_node = PyObject_GetAttrString(decorator, "_convex_hull_node");
    if (convex_hull_node == nullptr)
    {
        Py_DECREF(root);
        Py_DECREF(node);
        return nullptr;
    }

    if (node == Py_None || !is_descendant)
    {
        if (convex_hull_node != Py_None)
        {
            PyObject* detach_result = PyObject_CallMethod(convex_hull_node, "setParent", "O", Py_None);
            if (detach_result == nullptr)
            {
                Py_DECREF(convex_hull_node);
                Py_DECREF(root);
                Py_DECREF(node);
                return nullptr;
            }
            Py_DECREF(detach_result);
            if (PyObject_SetAttrString(decorator, "_convex_hull_node", Py_None) < 0)
            {
                Py_DECREF(convex_hull_node);
                Py_DECREF(root);
                Py_DECREF(node);
                return nullptr;
            }
        }
        Py_DECREF(convex_hull_node);
        Py_DECREF(root);
        Py_DECREF(node);
        Py_RETURN_NONE;
    }

    if (convex_hull_node != Py_None)
    {
        PyObject* detach_result = PyObject_CallMethod(convex_hull_node, "setParent", "O", Py_None);
        if (detach_result == nullptr)
        {
            Py_DECREF(convex_hull_node);
            Py_DECREF(root);
            Py_DECREF(node);
            return nullptr;
        }
        Py_DECREF(detach_result);
    }
    Py_DECREF(convex_hull_node);

    PyObject* printing_area = PyObject_CallMethod(decorator, "getPrintingArea", nullptr);
    PyObject* raft_thickness = PyObject_GetAttrString(decorator, "_raft_thickness");
    PyObject* decorator_module = PyImport_ImportModule("cura.Scene.ConvexHullDecorator");
    PyObject* convex_hull_node_module = decorator_module != nullptr ? PyObject_GetAttrString(decorator_module, "ConvexHullNode") : nullptr;
    PyObject* convex_hull_node_type = convex_hull_node_module != nullptr ? PyObject_GetAttrString(convex_hull_node_module, "ConvexHullNode") : nullptr;
    PyObject* hull_node = convex_hull_node_type != nullptr && printing_area != nullptr && raft_thickness != nullptr
        ? PyObject_CallFunctionObjArgs(convex_hull_node_type, node, printing_area, raft_thickness, root, nullptr)
        : nullptr;
    Py_XDECREF(convex_hull_node_type);
    Py_XDECREF(convex_hull_node_module);
    Py_XDECREF(decorator_module);
    Py_XDECREF(raft_thickness);
    Py_XDECREF(printing_area);
    Py_DECREF(root);
    Py_DECREF(node);
    if (hull_node == nullptr)
    {
        return nullptr;
    }

    if (PyObject_SetAttrString(decorator, "_convex_hull_node", hull_node) < 0)
    {
        Py_DECREF(hull_node);
        return nullptr;
    }
    Py_DECREF(hull_node);
    Py_RETURN_NONE;
}

PyObject* convex_hull_decorator_on_changed(PyObject*, PyObject* args)
{
    PyObject* decorator = nullptr;
    if (!PyArg_ParseTuple(args, "O:convex_hull_decorator_on_changed", &decorator))
    {
        return nullptr;
    }

    PyObject* build_volume = PyObject_GetAttrString(decorator, "_build_volume");
    if (build_volume == nullptr)
    {
        return nullptr;
    }

    PyObject* raft_thickness = PyObject_CallMethod(build_volume, "getRaftThickness", nullptr);
    if (raft_thickness == nullptr || PyObject_SetAttrString(decorator, "_raft_thickness", raft_thickness) < 0)
    {
        Py_XDECREF(raft_thickness);
        Py_DECREF(build_volume);
        return nullptr;
    }

    PyObject* cache_result = PyObject_CallMethod(decorator, "_init2DConvexHullCache", nullptr);
    PyObject* recompute_result = cache_result != nullptr ? PyObject_CallMethod(decorator, "recomputeConvexHullDelayed", nullptr) : nullptr;
    if (cache_result == nullptr || recompute_result == nullptr)
    {
        Py_XDECREF(recompute_result);
        Py_XDECREF(cache_result);
        Py_DECREF(raft_thickness);
        Py_DECREF(build_volume);
        return nullptr;
    }

    Py_DECREF(recompute_result);
    Py_DECREF(cache_result);
    Py_DECREF(raft_thickness);
    Py_DECREF(build_volume);
    Py_RETURN_NONE;
}

PyObject* convex_hull_decorator_on_setting_value_changed(PyObject*, PyObject* args)
{
    PyObject* decorator = nullptr;
    const char* key = nullptr;
    const char* property_name = nullptr;
    if (!PyArg_ParseTuple(args, "Oss:convex_hull_decorator_on_setting_value_changed", &decorator, &key, &property_name))
    {
        return nullptr;
    }

    if (std::strcmp(property_name, "value") != 0)
    {
        Py_RETURN_NONE;
    }

    PyObject* affected_settings = PyObject_GetAttrString(decorator, "_affected_settings");
    PyObject* influencing_settings = PyObject_GetAttrString(decorator, "_influencing_settings");
    PyObject* key_object = PyUnicode_FromString(key);
    if (affected_settings == nullptr || influencing_settings == nullptr || key_object == nullptr)
    {
        Py_XDECREF(key_object);
        Py_XDECREF(influencing_settings);
        Py_XDECREF(affected_settings);
        return nullptr;
    }

    const int is_affected = PySequence_Contains(affected_settings, key_object);
    const int is_influencing = PySequence_Contains(influencing_settings, key_object);
    Py_DECREF(key_object);
    Py_DECREF(influencing_settings);
    Py_DECREF(affected_settings);
    if (is_affected < 0 || is_influencing < 0)
    {
        return nullptr;
    }

    if (is_affected)
    {
        PyObject* changed_result = PyObject_CallMethod(decorator, "_onChanged", nullptr);
        if (changed_result == nullptr)
        {
            return nullptr;
        }
        Py_DECREF(changed_result);
    }
    if (is_influencing)
    {
        PyObject* cache_result = PyObject_CallMethod(decorator, "_init2DConvexHullCache", nullptr);
        PyObject* changed_result = cache_result != nullptr ? PyObject_CallMethod(decorator, "_onChanged", nullptr) : nullptr;
        if (cache_result == nullptr || changed_result == nullptr)
        {
            Py_XDECREF(changed_result);
            Py_XDECREF(cache_result);
            return nullptr;
        }
        Py_DECREF(changed_result);
        Py_DECREF(cache_result);
    }

    Py_RETURN_NONE;
}

PyObject* convex_hull_decorator_on_global_stack_changed(PyObject*, PyObject* args)
{
    PyObject* decorator = nullptr;
    if (!PyArg_ParseTuple(args, "O:convex_hull_decorator_on_global_stack_changed", &decorator))
    {
        return nullptr;
    }

    PyObject* current_stack = PyObject_GetAttrString(decorator, "_global_stack");
    PyObject* on_setting_value_changed = PyObject_GetAttrString(decorator, "_onSettingValueChanged");
    PyObject* on_changed = PyObject_GetAttrString(decorator, "_onChanged");
    PyObject* decorator_module = PyImport_ImportModule("cura.Scene.ConvexHullDecorator");
    PyObject* extruder_manager_type = decorator_module != nullptr ? PyObject_GetAttrString(decorator_module, "ExtruderManager") : nullptr;
    PyObject* extruder_manager = extruder_manager_type != nullptr ? PyObject_CallMethod(extruder_manager_type, "getInstance", nullptr) : nullptr;
    if (current_stack == nullptr || on_setting_value_changed == nullptr || on_changed == nullptr ||
        decorator_module == nullptr || extruder_manager_type == nullptr || extruder_manager == nullptr)
    {
        Py_XDECREF(extruder_manager);
        Py_XDECREF(extruder_manager_type);
        Py_XDECREF(decorator_module);
        Py_XDECREF(on_changed);
        Py_XDECREF(on_setting_value_changed);
        Py_XDECREF(current_stack);
        return nullptr;
    }

    if (current_stack != Py_None)
    {
        PyObject* property_changed = PyObject_GetAttrString(current_stack, "propertyChanged");
        PyObject* containers_changed = PyObject_GetAttrString(current_stack, "containersChanged");
        PyObject* disconnect_property = property_changed != nullptr ? PyObject_CallMethod(property_changed, "disconnect", "O", on_setting_value_changed) : nullptr;
        PyObject* disconnect_containers = containers_changed != nullptr ? PyObject_CallMethod(containers_changed, "disconnect", "O", on_changed) : nullptr;
        Py_XDECREF(containers_changed);
        Py_XDECREF(property_changed);
        if (disconnect_property == nullptr || disconnect_containers == nullptr)
        {
            Py_XDECREF(disconnect_containers);
            Py_XDECREF(disconnect_property);
            Py_DECREF(extruder_manager);
            Py_DECREF(extruder_manager_type);
            Py_DECREF(decorator_module);
            Py_DECREF(on_changed);
            Py_DECREF(on_setting_value_changed);
            Py_DECREF(current_stack);
            return nullptr;
        }
        Py_DECREF(disconnect_containers);
        Py_DECREF(disconnect_property);

        PyObject* extruders = PyObject_CallMethod(extruder_manager, "getActiveExtruderStacks", nullptr);
        PyObject* iterator = extruders != nullptr ? PyObject_GetIter(extruders) : nullptr;
        if (iterator == nullptr)
        {
            Py_XDECREF(extruders);
            Py_DECREF(extruder_manager);
            Py_DECREF(extruder_manager_type);
            Py_DECREF(decorator_module);
            Py_DECREF(on_changed);
            Py_DECREF(on_setting_value_changed);
            Py_DECREF(current_stack);
            return nullptr;
        }
        PyObject* extruder = nullptr;
        while ((extruder = PyIter_Next(iterator)) != nullptr)
        {
            PyObject* property_changed = PyObject_GetAttrString(extruder, "propertyChanged");
            PyObject* disconnect_result = property_changed != nullptr ? PyObject_CallMethod(property_changed, "disconnect", "O", on_setting_value_changed) : nullptr;
            Py_XDECREF(property_changed);
            Py_DECREF(extruder);
            if (disconnect_result == nullptr)
            {
                Py_DECREF(iterator);
                Py_XDECREF(extruders);
                Py_DECREF(extruder_manager);
                Py_DECREF(extruder_manager_type);
                Py_DECREF(decorator_module);
                Py_DECREF(on_changed);
                Py_DECREF(on_setting_value_changed);
                Py_DECREF(current_stack);
                return nullptr;
            }
            Py_DECREF(disconnect_result);
        }
        const int iter_failed = PyErr_Occurred() ? -1 : 0;
        Py_DECREF(iterator);
        Py_XDECREF(extruders);
        if (iter_failed != 0)
        {
            Py_DECREF(extruder_manager);
            Py_DECREF(extruder_manager_type);
            Py_DECREF(decorator_module);
            Py_DECREF(on_changed);
            Py_DECREF(on_setting_value_changed);
            Py_DECREF(current_stack);
            return nullptr;
        }
    }
    Py_DECREF(current_stack);

    PyObject* application_type = decorator_module != nullptr ? PyObject_GetAttrString(decorator_module, "Application") : nullptr;
    PyObject* application = application_type != nullptr ? PyObject_CallMethod(application_type, "getInstance", nullptr) : nullptr;
    PyObject* new_stack = application != nullptr ? PyObject_CallMethod(application, "getGlobalContainerStack", nullptr) : nullptr;
    if (application_type == nullptr || application == nullptr || new_stack == nullptr ||
        PyObject_SetAttrString(decorator, "_global_stack", new_stack) < 0)
    {
        Py_XDECREF(new_stack);
        Py_XDECREF(application);
        Py_XDECREF(application_type);
        Py_DECREF(extruder_manager);
        Py_DECREF(extruder_manager_type);
        Py_DECREF(decorator_module);
        Py_DECREF(on_changed);
        Py_DECREF(on_setting_value_changed);
        return nullptr;
    }

    if (new_stack != Py_None)
    {
        PyObject* property_changed = PyObject_GetAttrString(new_stack, "propertyChanged");
        PyObject* containers_changed = PyObject_GetAttrString(new_stack, "containersChanged");
        PyObject* connect_property = property_changed != nullptr ? PyObject_CallMethod(property_changed, "connect", "O", on_setting_value_changed) : nullptr;
        PyObject* connect_containers = containers_changed != nullptr ? PyObject_CallMethod(containers_changed, "connect", "O", on_changed) : nullptr;
        Py_XDECREF(containers_changed);
        Py_XDECREF(property_changed);
        if (connect_property == nullptr || connect_containers == nullptr)
        {
            Py_XDECREF(connect_containers);
            Py_XDECREF(connect_property);
            Py_DECREF(new_stack);
            Py_DECREF(application);
            Py_DECREF(application_type);
            Py_DECREF(extruder_manager);
            Py_DECREF(extruder_manager_type);
            Py_DECREF(decorator_module);
            Py_DECREF(on_changed);
            Py_DECREF(on_setting_value_changed);
            return nullptr;
        }
        Py_DECREF(connect_containers);
        Py_DECREF(connect_property);

        PyObject* extruders = PyObject_CallMethod(extruder_manager, "getActiveExtruderStacks", nullptr);
        PyObject* iterator = extruders != nullptr ? PyObject_GetIter(extruders) : nullptr;
        if (iterator == nullptr)
        {
            Py_XDECREF(extruders);
            Py_DECREF(new_stack);
            Py_DECREF(application);
            Py_DECREF(application_type);
            Py_DECREF(extruder_manager);
            Py_DECREF(extruder_manager_type);
            Py_DECREF(decorator_module);
            Py_DECREF(on_changed);
            Py_DECREF(on_setting_value_changed);
            return nullptr;
        }
        PyObject* extruder = nullptr;
        while ((extruder = PyIter_Next(iterator)) != nullptr)
        {
            PyObject* property_changed = PyObject_GetAttrString(extruder, "propertyChanged");
            PyObject* connect_result = property_changed != nullptr ? PyObject_CallMethod(property_changed, "connect", "O", on_setting_value_changed) : nullptr;
            Py_XDECREF(property_changed);
            Py_DECREF(extruder);
            if (connect_result == nullptr)
            {
                Py_DECREF(iterator);
                Py_XDECREF(extruders);
                Py_DECREF(new_stack);
                Py_DECREF(application);
                Py_DECREF(application_type);
                Py_DECREF(extruder_manager);
                Py_DECREF(extruder_manager_type);
                Py_DECREF(decorator_module);
                Py_DECREF(on_changed);
                Py_DECREF(on_setting_value_changed);
                return nullptr;
            }
            Py_DECREF(connect_result);
        }
        const int iter_failed = PyErr_Occurred() ? -1 : 0;
        Py_DECREF(iterator);
        Py_XDECREF(extruders);
        if (iter_failed != 0)
        {
            Py_DECREF(new_stack);
            Py_DECREF(application);
            Py_DECREF(application_type);
            Py_DECREF(extruder_manager);
            Py_DECREF(extruder_manager_type);
            Py_DECREF(decorator_module);
            Py_DECREF(on_changed);
            Py_DECREF(on_setting_value_changed);
            return nullptr;
        }

        PyObject* changed_result = PyObject_CallObject(on_changed, nullptr);
        if (changed_result == nullptr)
        {
            Py_DECREF(new_stack);
            Py_DECREF(application);
            Py_DECREF(application_type);
            Py_DECREF(extruder_manager);
            Py_DECREF(extruder_manager_type);
            Py_DECREF(decorator_module);
            Py_DECREF(on_changed);
            Py_DECREF(on_setting_value_changed);
            return nullptr;
        }
        Py_DECREF(changed_result);
    }

    Py_DECREF(new_stack);
    Py_DECREF(application);
    Py_DECREF(application_type);
    Py_DECREF(extruder_manager);
    Py_DECREF(extruder_manager_type);
    Py_DECREF(decorator_module);
    Py_DECREF(on_changed);
    Py_DECREF(on_setting_value_changed);
    Py_RETURN_NONE;
}

PyObject* convex_hull_decorator_get_setting_property(PyObject*, PyObject* args)
{
    PyObject* decorator = nullptr;
    const char* setting_key = nullptr;
    const char* property_name = "value";
    if (!PyArg_ParseTuple(args, "Os|s:convex_hull_decorator_get_setting_property", &decorator, &setting_key, &property_name))
    {
        return nullptr;
    }

    PyObject* global_stack = PyObject_GetAttrString(decorator, "_global_stack");
    PyObject* node = PyObject_GetAttrString(decorator, "_node");
    if (global_stack == nullptr || node == nullptr)
    {
        Py_XDECREF(node);
        Py_XDECREF(global_stack);
        return nullptr;
    }
    if (global_stack == Py_None || node == Py_None)
    {
        Py_DECREF(node);
        Py_DECREF(global_stack);
        Py_RETURN_NONE;
    }

    PyObject* per_mesh_stack = PyObject_CallMethod(node, "callDecoration", "s", "getStack");
    if (per_mesh_stack == nullptr)
    {
        Py_DECREF(node);
        Py_DECREF(global_stack);
        return nullptr;
    }
    const int has_per_mesh_stack = per_mesh_stack != Py_None ? PyObject_IsTrue(per_mesh_stack) : 0;
    if (has_per_mesh_stack < 0)
    {
        Py_DECREF(per_mesh_stack);
        Py_DECREF(node);
        Py_DECREF(global_stack);
        return nullptr;
    }
    if (has_per_mesh_stack)
    {
        PyObject* result = PyObject_CallMethod(per_mesh_stack, "getProperty", "ss", setting_key, property_name);
        Py_DECREF(per_mesh_stack);
        Py_DECREF(node);
        Py_DECREF(global_stack);
        return result;
    }
    Py_DECREF(per_mesh_stack);

    PyObject* extruder_index = PyObject_CallMethod(global_stack, "getProperty", "ss", setting_key, "limit_to_extruder");
    if (extruder_index == nullptr)
    {
        Py_DECREF(node);
        Py_DECREF(global_stack);
        return nullptr;
    }
    const int use_extruder_stack = PyUnicode_Check(extruder_index) && PyUnicode_CompareWithASCIIString(extruder_index, "-1") == 0;
    Py_DECREF(extruder_index);
    if (PyErr_Occurred())
    {
        Py_DECREF(node);
        Py_DECREF(global_stack);
        return nullptr;
    }
    if (!use_extruder_stack)
    {
        PyObject* result = PyObject_CallMethod(global_stack, "getProperty", "ss", setting_key, property_name);
        Py_DECREF(node);
        Py_DECREF(global_stack);
        return result;
    }

    PyObject* extruder_stack_id = PyObject_CallMethod(node, "callDecoration", "s", "getActiveExtruder");
    if (extruder_stack_id == nullptr)
    {
        Py_DECREF(node);
        Py_DECREF(global_stack);
        return nullptr;
    }
    const int has_extruder_stack_id = extruder_stack_id != Py_None ? PyObject_IsTrue(extruder_stack_id) : 0;
    if (has_extruder_stack_id < 0)
    {
        Py_DECREF(extruder_stack_id);
        Py_DECREF(node);
        Py_DECREF(global_stack);
        return nullptr;
    }

    PyObject* decorator_module = PyImport_ImportModule("cura.Scene.ConvexHullDecorator");
    PyObject* extruder_manager_type = decorator_module != nullptr ? PyObject_GetAttrString(decorator_module, "ExtruderManager") : nullptr;
    PyObject* extruder_manager = extruder_manager_type != nullptr ? PyObject_CallMethod(extruder_manager_type, "getInstance", nullptr) : nullptr;
    PyObject* container_registry_type = decorator_module != nullptr ? PyObject_GetAttrString(decorator_module, "ContainerRegistry") : nullptr;
    PyObject* container_registry = container_registry_type != nullptr ? PyObject_CallMethod(container_registry_type, "getInstance", nullptr) : nullptr;
    if (decorator_module == nullptr || extruder_manager_type == nullptr || extruder_manager == nullptr ||
        container_registry_type == nullptr || container_registry == nullptr)
    {
        Py_XDECREF(container_registry);
        Py_XDECREF(container_registry_type);
        Py_XDECREF(extruder_manager);
        Py_XDECREF(extruder_manager_type);
        Py_XDECREF(decorator_module);
        Py_DECREF(extruder_stack_id);
        Py_DECREF(node);
        Py_DECREF(global_stack);
        return nullptr;
    }

    if (!has_extruder_stack_id)
    {
        Py_DECREF(extruder_stack_id);
        PyObject* extruder_ids = PyObject_GetAttrString(extruder_manager, "extruderIds");
        PyObject* default_key = PyUnicode_FromString("0");
        extruder_stack_id = (extruder_ids != nullptr && default_key != nullptr) ? PyObject_GetItem(extruder_ids, default_key) : nullptr;
        Py_XDECREF(default_key);
        Py_XDECREF(extruder_ids);
        if (extruder_stack_id == nullptr)
        {
            Py_DECREF(container_registry);
            Py_DECREF(container_registry_type);
            Py_DECREF(extruder_manager);
            Py_DECREF(extruder_manager_type);
            Py_DECREF(decorator_module);
            Py_DECREF(node);
            Py_DECREF(global_stack);
            return nullptr;
        }
    }

    PyObject* find_stacks = PyObject_GetAttrString(container_registry, "findContainerStacks");
    PyObject* find_args = PyTuple_New(0);
    PyObject* find_kwargs = Py_BuildValue("{sO}", "id", extruder_stack_id);
    Py_DECREF(extruder_stack_id);
    PyObject* stacks = (find_stacks != nullptr && find_args != nullptr && find_kwargs != nullptr)
        ? PyObject_Call(find_stacks, find_args, find_kwargs)
        : nullptr;
    Py_XDECREF(find_kwargs);
    Py_XDECREF(find_args);
    Py_XDECREF(find_stacks);
    if (stacks == nullptr)
    {
        Py_DECREF(container_registry);
        Py_DECREF(container_registry_type);
        Py_DECREF(extruder_manager);
        Py_DECREF(extruder_manager_type);
        Py_DECREF(decorator_module);
        Py_DECREF(node);
        Py_DECREF(global_stack);
        return nullptr;
    }
    PyObject* extruder_stack = PySequence_GetItem(stacks, 0);
    Py_DECREF(stacks);
    if (extruder_stack == nullptr)
    {
        Py_DECREF(container_registry);
        Py_DECREF(container_registry_type);
        Py_DECREF(extruder_manager);
        Py_DECREF(extruder_manager_type);
        Py_DECREF(decorator_module);
        Py_DECREF(node);
        Py_DECREF(global_stack);
        return nullptr;
    }

    PyObject* result = PyObject_CallMethod(extruder_stack, "getProperty", "ss", setting_key, property_name);
    Py_DECREF(extruder_stack);
    Py_DECREF(container_registry);
    Py_DECREF(container_registry_type);
    Py_DECREF(extruder_manager);
    Py_DECREF(extruder_manager_type);
    Py_DECREF(decorator_module);
    Py_DECREF(node);
    Py_DECREF(global_stack);
    return result;
}

PyObject* convex_hull_decorator_has_group_as_parent(PyObject*, PyObject* args)
{
    PyObject* node = nullptr;
    if (!PyArg_ParseTuple(args, "O:convex_hull_decorator_has_group_as_parent", &node))
    {
        return nullptr;
    }

    PyObject* parent = PyObject_CallMethod(node, "getParent", nullptr);
    if (parent == nullptr)
    {
        return nullptr;
    }
    if (parent == Py_None)
    {
        Py_DECREF(parent);
        Py_RETURN_FALSE;
    }

    PyObject* is_group = PyObject_CallMethod(parent, "callDecoration", "s", "isGroup");
    Py_DECREF(parent);
    if (is_group == nullptr)
    {
        return nullptr;
    }
    const int result = PyObject_IsTrue(is_group);
    Py_DECREF(is_group);
    if (result < 0)
    {
        return nullptr;
    }
    return PyBool_FromLong(result);
}

PyObject* convex_hull_decorator_is_descendant(PyObject*, PyObject* args)
{
    PyObject* root = nullptr;
    PyObject* node = nullptr;
    if (!PyArg_ParseTuple(args, "OO:convex_hull_decorator_is_descendant", &root, &node))
    {
        return nullptr;
    }

    PyObject* current = node;
    Py_INCREF(current);
    while (current != Py_None)
    {
        if (current == root)
        {
            Py_DECREF(current);
            Py_RETURN_TRUE;
        }
        PyObject* parent = PyObject_CallMethod(current, "getParent", nullptr);
        Py_DECREF(current);
        if (parent == nullptr)
        {
            return nullptr;
        }
        current = parent;
    }

    Py_DECREF(current);
    Py_RETURN_FALSE;
}

PyObject* convex_hull_decorator_is_singular_one_at_a_time_node(PyObject*, PyObject* args)
{
    PyObject* decorator = nullptr;
    if (!PyArg_ParseTuple(args, "O:convex_hull_decorator_is_singular_one_at_a_time_node", &decorator))
    {
        return nullptr;
    }

    PyObject* node = PyObject_GetAttrString(decorator, "_node");
    PyObject* global_stack = PyObject_GetAttrString(decorator, "_global_stack");
    if (node == nullptr || global_stack == nullptr)
    {
        Py_XDECREF(global_stack);
        Py_XDECREF(node);
        return nullptr;
    }
    if (node == Py_None || global_stack == Py_None)
    {
        Py_DECREF(global_stack);
        Py_DECREF(node);
        Py_RETURN_FALSE;
    }

    PyObject* print_sequence = PyObject_CallMethod(global_stack, "getProperty", "ss", "print_sequence", "value");
    if (print_sequence == nullptr)
    {
        Py_DECREF(global_stack);
        Py_DECREF(node);
        return nullptr;
    }
    const int one_at_a_time = PyUnicode_Check(print_sequence) && PyUnicode_CompareWithASCIIString(print_sequence, "one_at_a_time") == 0;
    Py_DECREF(print_sequence);
    if (PyErr_Occurred())
    {
        Py_DECREF(global_stack);
        Py_DECREF(node);
        return nullptr;
    }
    if (!one_at_a_time)
    {
        Py_DECREF(global_stack);
        Py_DECREF(node);
        Py_RETURN_FALSE;
    }

    PyObject* helper_args = PyTuple_Pack(1, node);
    Py_DECREF(node);
    Py_DECREF(global_stack);
    if (helper_args == nullptr)
    {
        return nullptr;
    }
    PyObject* has_group_parent = convex_hull_decorator_has_group_as_parent(nullptr, helper_args);
    Py_DECREF(helper_args);
    if (has_group_parent == nullptr)
    {
        return nullptr;
    }
    const int is_group_parent = PyObject_IsTrue(has_group_parent);
    Py_DECREF(has_group_parent);
    if (is_group_parent < 0)
    {
        return nullptr;
    }
    return PyBool_FromLong(!is_group_parent);
}

PyObject* convex_hull_decorator_build_polygon_cache(PyObject* decorator, const char* cache_attr, PyObject* result, bool none_on_empty)
{
    if (result == nullptr)
    {
        return nullptr;
    }
    if (result == Py_None)
    {
        Py_INCREF(Py_None);
        return Py_None;
    }

    Py_ssize_t result_length = PyObject_Length(result);
    if (result_length < 0)
    {
        return nullptr;
    }
    if (result_length == 0)
    {
        if (none_on_empty)
        {
            Py_RETURN_NONE;
        }
        PyObject* decorator_module = PyImport_ImportModule("cura.Scene.ConvexHullDecorator");
        PyObject* polygon_type = decorator_module != nullptr ? PyObject_GetAttrString(decorator_module, "Polygon") : nullptr;
        PyObject* empty_list = polygon_type != nullptr ? PyList_New(0) : nullptr;
        PyObject* polygon = (polygon_type != nullptr && empty_list != nullptr)
            ? PyObject_CallFunctionObjArgs(polygon_type, empty_list, nullptr)
            : nullptr;
        Py_XDECREF(empty_list);
        Py_XDECREF(polygon_type);
        Py_XDECREF(decorator_module);
        if (polygon == nullptr || PyObject_SetAttrString(decorator, cache_attr, polygon) < 0)
        {
            Py_XDECREF(polygon);
            return nullptr;
        }
        return polygon;
    }

    PyObject* decorator_module = PyImport_ImportModule("cura.Scene.ConvexHullDecorator");
    PyObject* polygon_type = decorator_module != nullptr ? PyObject_GetAttrString(decorator_module, "Polygon") : nullptr;
    PyObject* numpy_module = PyImport_ImportModule("numpy");
    PyObject* float32_type = numpy_module != nullptr ? PyObject_GetAttrString(numpy_module, "float32") : nullptr;
    PyObject* array = (numpy_module != nullptr && float32_type != nullptr)
        ? PyObject_CallMethod(numpy_module, "array", "OO", result, float32_type)
        : nullptr;
    PyObject* polygon = (polygon_type != nullptr && array != nullptr)
        ? PyObject_CallFunctionObjArgs(polygon_type, array, nullptr)
        : nullptr;
    Py_XDECREF(array);
    Py_XDECREF(float32_type);
    Py_XDECREF(numpy_module);
    Py_XDECREF(polygon_type);
    Py_XDECREF(decorator_module);
    if (polygon == nullptr || PyObject_SetAttrString(decorator, cache_attr, polygon) < 0)
    {
        Py_XDECREF(polygon);
        return nullptr;
    }
    return polygon;
}

PyObject* convex_hull_decorator_run_cached_stack_hull(PyObject* decorator, const char* cache_attr, const char* mode, bool none_on_empty)
{
    PyObject* node = PyObject_GetAttrString(decorator, "_node");
    PyObject* global_stack = PyObject_GetAttrString(decorator, "_global_stack");
    PyObject* cached = PyObject_GetAttrString(decorator, cache_attr);
    PyObject* decorator_module = PyImport_ImportModule("cura.Scene.ConvexHullDecorator");
    PyObject* convex_hull_node_module = decorator_module != nullptr ? PyObject_GetAttrString(decorator_module, "ConvexHullNode") : nullptr;
    PyObject* convex_hull_node_type = convex_hull_node_module != nullptr ? PyObject_GetAttrString(convex_hull_node_module, "ConvexHullNode") : nullptr;
    PyObject* raft_thickness = PyObject_GetAttrString(decorator, "_raft_thickness");
    if (node == nullptr || global_stack == nullptr || cached == nullptr || raft_thickness == nullptr ||
        decorator_module == nullptr || convex_hull_node_module == nullptr || convex_hull_node_type == nullptr)
    {
        Py_XDECREF(raft_thickness);
        Py_XDECREF(convex_hull_node_type);
        Py_XDECREF(convex_hull_node_module);
        Py_XDECREF(decorator_module);
        Py_XDECREF(cached);
        Py_XDECREF(global_stack);
        Py_XDECREF(node);
        return nullptr;
    }

    if (node == Py_None)
    {
        Py_DECREF(raft_thickness);
        Py_DECREF(convex_hull_node_type);
        Py_DECREF(convex_hull_node_module);
        Py_DECREF(decorator_module);
        Py_DECREF(cached);
        Py_DECREF(global_stack);
        Py_DECREF(node);
        Py_RETURN_NONE;
    }
    if (cached != Py_None)
    {
        Py_DECREF(raft_thickness);
        Py_DECREF(convex_hull_node_type);
        Py_DECREF(convex_hull_node_module);
        Py_DECREF(decorator_module);
        Py_DECREF(global_stack);
        Py_DECREF(node);
        return cached;
    }
    Py_DECREF(cached);
    if (global_stack == Py_None)
    {
        Py_DECREF(raft_thickness);
        Py_DECREF(convex_hull_node_type);
        Py_DECREF(convex_hull_node_module);
        Py_DECREF(decorator_module);
        Py_DECREF(global_stack);
        Py_DECREF(node);
        Py_RETURN_NONE;
    }

    PyObject* native_core = import_attr("cura.Native", "_cura_native_core");
    PyObject* result = native_core != nullptr
        ? PyObject_CallMethod(
            native_core,
            "compute_convex_hull_2d_for_node_from_stack",
            "OOsOOO",
            node,
            convex_hull_node_type,
            mode,
            global_stack,
            raft_thickness,
            decorator
        )
        : nullptr;
    Py_XDECREF(native_core);
    Py_DECREF(raft_thickness);
    Py_DECREF(convex_hull_node_type);
    Py_DECREF(convex_hull_node_module);
    Py_DECREF(decorator_module);
    Py_DECREF(global_stack);
    Py_DECREF(node);
    if (result == nullptr)
    {
        return nullptr;
    }

    PyObject* polygon = convex_hull_decorator_build_polygon_cache(decorator, cache_attr, result, none_on_empty);
    Py_DECREF(result);
    return polygon;
}

PyObject* apply_adhesion_margin_to_hull_from_stack(PyObject*, PyObject* args);

PyObject* convex_hull_decorator_get_adhesion_area(PyObject*, PyObject* args)
{
    PyObject* decorator = nullptr;
    if (!PyArg_ParseTuple(args, "O:convex_hull_decorator_get_adhesion_area", &decorator))
    {
        return nullptr;
    }
    return convex_hull_decorator_run_cached_stack_hull(decorator, "_cached_boundary_hull", "boundary", false);
}

PyObject* convex_hull_decorator_get_head_full(PyObject*, PyObject* args)
{
    PyObject* decorator = nullptr;
    if (!PyArg_ParseTuple(args, "O:convex_hull_decorator_get_head_full", &decorator))
    {
        return nullptr;
    }

    PyObject* node = PyObject_GetAttrString(decorator, "_node");
    if (node == nullptr)
    {
        return nullptr;
    }
    const bool no_node = node == Py_None;
    Py_DECREF(node);
    if (no_node)
    {
        Py_RETURN_NONE;
    }

    PyObject* native_core = import_attr("cura.Native", "_cura_native_core");
    PyObject* singular = native_core != nullptr
        ? PyObject_CallMethod(
            native_core,
            "convex_hull_decorator_is_singular_one_at_a_time_node",
            "O",
            decorator
        )
        : nullptr;
    Py_XDECREF(native_core);
    if (singular == nullptr)
    {
        return nullptr;
    }
    const int singular_truth = PyObject_IsTrue(singular);
    Py_DECREF(singular);
    if (singular_truth <= 0)
    {
        if (singular_truth < 0)
        {
            return nullptr;
        }
        Py_RETURN_NONE;
    }

    return convex_hull_decorator_run_cached_stack_hull(decorator, "_cached_head_full_hull", "head_full", true);
}

PyObject* convex_hull_decorator_compute_2d(PyObject*, PyObject* args)
{
    PyObject* decorator = nullptr;
    if (!PyArg_ParseTuple(args, "O:convex_hull_decorator_compute_2d", &decorator))
    {
        return nullptr;
    }
    return convex_hull_decorator_run_cached_stack_hull(decorator, "_cached_offset_hull", "offset", false);
}

PyObject* convex_hull_decorator_profiled_compute_2d(PyObject*, PyObject* args)
{
    PyObject* decorator = nullptr;
    if (!PyArg_ParseTuple(args, "O:convex_hull_decorator_profiled_compute_2d", &decorator))
    {
        return nullptr;
    }

    PyObject* context_manager = enter_profiler_measure("scene.convex_hull.compute_2d");
    if (context_manager == nullptr)
    {
        return nullptr;
    }

    PyObject* native_core = import_attr("cura.Native", "_cura_native_core");
    PyObject* result = native_core != nullptr ? PyObject_CallMethod(native_core, "convex_hull_decorator_compute_2d", "O", decorator) : nullptr;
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

PyObject* convex_hull_decorator_get_convex_hull(PyObject*, PyObject* args)
{
    PyObject* decorator = nullptr;
    if (!PyArg_ParseTuple(args, "O:convex_hull_decorator_get_convex_hull", &decorator))
    {
        return nullptr;
    }

    PyObject* node = PyObject_GetAttrString(decorator, "_node");
    if (node == nullptr)
    {
        return nullptr;
    }
    if (node == Py_None)
    {
        Py_DECREF(node);
        Py_RETURN_NONE;
    }

    PyObject* non_printing = PyObject_CallMethod(node, "callDecoration", "s", "isNonPrintingMesh");
    Py_DECREF(node);
    if (non_printing == nullptr)
    {
        return nullptr;
    }
    const int is_non_printing = PyObject_IsTrue(non_printing);
    Py_DECREF(non_printing);
    if (is_non_printing < 0)
    {
        return nullptr;
    }
    if (is_non_printing)
    {
        Py_RETURN_NONE;
    }

    PyObject* singular = PyObject_CallMethod(decorator, "_isSingularOneAtATimeNode", nullptr);
    if (singular == nullptr)
    {
        return nullptr;
    }
    const int singular_truth = PyObject_IsTrue(singular);
    Py_DECREF(singular);
    if (singular_truth < 0)
    {
        return nullptr;
    }
    if (singular_truth)
    {
        return PyObject_CallMethod(decorator, "getConvexHullHeadFull", nullptr);
    }

    return PyObject_CallMethod(decorator, "_compute2DConvexHull", nullptr);
}

PyObject* convex_hull_decorator_get_convex_hull_head(PyObject*, PyObject* args)
{
    PyObject* decorator = nullptr;
    if (!PyArg_ParseTuple(args, "O:convex_hull_decorator_get_convex_hull_head", &decorator))
    {
        return nullptr;
    }

    PyObject* node = PyObject_GetAttrString(decorator, "_node");
    if (node == nullptr)
    {
        return nullptr;
    }
    if (node == Py_None)
    {
        Py_DECREF(node);
        Py_RETURN_NONE;
    }

    PyObject* non_printing = PyObject_CallMethod(node, "callDecoration", "s", "isNonPrintingMesh");
    Py_DECREF(node);
    if (non_printing == nullptr)
    {
        return nullptr;
    }
    const int is_non_printing = PyObject_IsTrue(non_printing);
    Py_DECREF(non_printing);
    if (is_non_printing < 0)
    {
        return nullptr;
    }
    if (is_non_printing)
    {
        Py_RETURN_NONE;
    }

    PyObject* singular = PyObject_CallMethod(decorator, "_isSingularOneAtATimeNode", nullptr);
    if (singular == nullptr)
    {
        return nullptr;
    }
    const int singular_truth = PyObject_IsTrue(singular);
    Py_DECREF(singular);
    if (singular_truth <= 0)
    {
        if (singular_truth < 0)
        {
            return nullptr;
        }
        Py_RETURN_NONE;
    }

    PyObject* head_min = PyObject_CallMethod(decorator, "_compute2DConvexHeadMin", nullptr);
    if (head_min == nullptr || head_min == Py_None)
    {
        Py_XDECREF(head_min);
        Py_RETURN_NONE;
    }
    PyObject* result = PyObject_CallMethod(decorator, "_add2DAdhesionMargin", "O", head_min);
    Py_DECREF(head_min);
    return result;
}

PyObject* convex_hull_decorator_get_convex_hull_boundary(PyObject*, PyObject* args)
{
    PyObject* decorator = nullptr;
    if (!PyArg_ParseTuple(args, "O:convex_hull_decorator_get_convex_hull_boundary", &decorator))
    {
        return nullptr;
    }

    PyObject* node = PyObject_GetAttrString(decorator, "_node");
    if (node == nullptr)
    {
        return nullptr;
    }
    if (node == Py_None)
    {
        Py_DECREF(node);
        Py_RETURN_NONE;
    }

    PyObject* non_printing = PyObject_CallMethod(node, "callDecoration", "s", "isNonPrintingMesh");
    Py_DECREF(node);
    if (non_printing == nullptr)
    {
        return nullptr;
    }
    const int is_non_printing = PyObject_IsTrue(non_printing);
    Py_DECREF(non_printing);
    if (is_non_printing < 0)
    {
        return nullptr;
    }
    if (is_non_printing)
    {
        Py_RETURN_NONE;
    }

    PyObject* singular = PyObject_CallMethod(decorator, "_isSingularOneAtATimeNode", nullptr);
    if (singular == nullptr)
    {
        return nullptr;
    }
    const int singular_truth = PyObject_IsTrue(singular);
    Py_DECREF(singular);
    if (singular_truth <= 0)
    {
        if (singular_truth < 0)
        {
            return nullptr;
        }
        Py_RETURN_NONE;
    }

    return PyObject_CallMethod(decorator, "_compute2DConvexHull", nullptr);
}

PyObject* convex_hull_decorator_get_printing_area(PyObject*, PyObject* args)
{
    PyObject* decorator = nullptr;
    if (!PyArg_ParseTuple(args, "O:convex_hull_decorator_get_printing_area", &decorator))
    {
        return nullptr;
    }

    PyObject* singular = PyObject_CallMethod(decorator, "_isSingularOneAtATimeNode", nullptr);
    if (singular == nullptr)
    {
        return nullptr;
    }
    const int singular_truth = PyObject_IsTrue(singular);
    Py_DECREF(singular);
    if (singular_truth < 0)
    {
        return nullptr;
    }

    if (singular_truth)
    {
        return PyObject_CallMethod(decorator, "getAdhesionArea", nullptr);
    }
    return PyObject_CallMethod(decorator, "getConvexHull", nullptr);
}

PyObject* convex_hull_decorator_get_head_and_fans(PyObject*, PyObject* args)
{
    PyObject* decorator = nullptr;
    if (!PyArg_ParseTuple(args, "O:convex_hull_decorator_get_head_and_fans", &decorator))
    {
        return nullptr;
    }

    PyObject* global_stack = PyObject_GetAttrString(decorator, "_global_stack");
    if (global_stack == nullptr)
    {
        return nullptr;
    }
    const int has_global_stack = global_stack != Py_None ? PyObject_IsTrue(global_stack) : 0;
    if (has_global_stack < 0)
    {
        Py_DECREF(global_stack);
        return nullptr;
    }

    PyObject* decorator_module = PyImport_ImportModule("cura.Scene.ConvexHullDecorator");
    PyObject* polygon_type = decorator_module != nullptr ? PyObject_GetAttrString(decorator_module, "Polygon") : nullptr;
    if (!has_global_stack)
    {
        Py_DECREF(global_stack);
        PyObject* empty_polygon = polygon_type != nullptr ? PyObject_CallNoArgs(polygon_type) : nullptr;
        Py_XDECREF(polygon_type);
        Py_XDECREF(decorator_module);
        return empty_polygon;
    }

    PyObject* numpy_module = decorator_module != nullptr ? PyObject_GetAttrString(decorator_module, "numpy") : nullptr;
    PyObject* float32_type = numpy_module != nullptr ? PyObject_GetAttrString(numpy_module, "float32") : nullptr;
    PyObject* coordinates = PyObject_CallMethod(global_stack, "getHeadAndFansCoordinates", nullptr);
    PyObject* points = (numpy_module != nullptr && float32_type != nullptr && coordinates != nullptr)
        ? PyObject_CallMethod(numpy_module, "array", "OO", coordinates, float32_type)
        : nullptr;
    PyObject* polygon = (polygon_type != nullptr && points != nullptr)
        ? PyObject_CallFunctionObjArgs(polygon_type, points, nullptr)
        : nullptr;
    Py_XDECREF(points);
    Py_XDECREF(coordinates);
    if (polygon == nullptr)
    {
        Py_XDECREF(float32_type);
        Py_XDECREF(numpy_module);
        Py_XDECREF(polygon_type);
        Py_XDECREF(decorator_module);
        Py_DECREF(global_stack);
        return nullptr;
    }

    PyObject* offset_x = PyObject_CallMethod(decorator, "_getSettingProperty", "ss", "machine_nozzle_offset_x", "value");
    PyObject* offset_y = PyObject_CallMethod(decorator, "_getSettingProperty", "ss", "machine_nozzle_offset_y", "value");
    if (offset_x == nullptr || offset_y == nullptr)
    {
        Py_XDECREF(offset_y);
        Py_XDECREF(offset_x);
        Py_DECREF(polygon);
        Py_XDECREF(float32_type);
        Py_XDECREF(numpy_module);
        Py_XDECREF(polygon_type);
        Py_XDECREF(decorator_module);
        Py_DECREF(global_stack);
        return nullptr;
    }

    PyObject* neg_x = PyNumber_Negative(offset_x);
    PyObject* neg_y = PyNumber_Negative(offset_y);
    Py_DECREF(offset_y);
    Py_DECREF(offset_x);
    PyObject* translated = (neg_x != nullptr && neg_y != nullptr) ? PyObject_CallMethod(polygon, "translate", "OO", neg_x, neg_y) : nullptr;
    Py_XDECREF(neg_y);
    Py_XDECREF(neg_x);
    Py_DECREF(polygon);
    Py_XDECREF(float32_type);
    Py_XDECREF(numpy_module);
    Py_XDECREF(polygon_type);
    Py_XDECREF(decorator_module);
    Py_DECREF(global_stack);
    return translated;
}

PyObject* convex_hull_decorator_compute_head_min(PyObject*, PyObject* args)
{
    PyObject* decorator = nullptr;
    if (!PyArg_ParseTuple(args, "O:convex_hull_decorator_compute_head_min", &decorator))
    {
        return nullptr;
    }

    PyObject* head_and_fans = PyObject_CallMethod(decorator, "_getHeadAndFans", nullptr);
    if (head_and_fans == nullptr)
    {
        return nullptr;
    }

    PyObject* origin = Py_BuildValue("[ii]", 0, 0);
    PyObject* vertical = Py_BuildValue("[ii]", 0, 1);
    PyObject* horizontal = Py_BuildValue("[ii]", 1, 0);
    PyObject* mirrored_once = (origin != nullptr && vertical != nullptr) ? PyObject_CallMethod(head_and_fans, "mirror", "OO", origin, vertical) : nullptr;
    PyObject* mirrored = (mirrored_once != nullptr && origin != nullptr && horizontal != nullptr)
        ? PyObject_CallMethod(mirrored_once, "mirror", "OO", origin, horizontal)
        : nullptr;
    Py_XDECREF(mirrored_once);
    Py_XDECREF(horizontal);
    Py_XDECREF(vertical);
    Py_XDECREF(origin);
    if (mirrored == nullptr)
    {
        Py_DECREF(head_and_fans);
        return nullptr;
    }

    PyObject* second_head = PyObject_CallMethod(decorator, "_getHeadAndFans", nullptr);
    PyObject* intersection = second_head != nullptr ? PyObject_CallMethod(second_head, "intersectionConvexHulls", "O", mirrored) : nullptr;
    Py_XDECREF(second_head);
    Py_DECREF(mirrored);
    if (intersection == nullptr)
    {
        Py_DECREF(head_and_fans);
        return nullptr;
    }
    Py_DECREF(head_and_fans);

    PyObject* convex_hull = PyObject_CallMethod(decorator, "_compute2DConvexHull", nullptr);
    if (convex_hull == nullptr)
    {
        Py_DECREF(intersection);
        return nullptr;
    }
    const int has_convex_hull = convex_hull != Py_None ? PyObject_IsTrue(convex_hull) : 0;
    if (has_convex_hull < 0)
    {
        Py_DECREF(convex_hull);
        Py_DECREF(intersection);
        return nullptr;
    }
    if (!has_convex_hull)
    {
        Py_DECREF(convex_hull);
        Py_DECREF(intersection);
        Py_RETURN_NONE;
    }

    PyObject* result = PyObject_CallMethod(convex_hull, "getMinkowskiHull", "O", intersection);
    Py_DECREF(convex_hull);
    Py_DECREF(intersection);
    return result;
}

PyObject* convex_hull_decorator_compute_head_full(PyObject*, PyObject* args)
{
    PyObject* decorator = nullptr;
    if (!PyArg_ParseTuple(args, "O:convex_hull_decorator_compute_head_full", &decorator))
    {
        return nullptr;
    }

    PyObject* convex_hull = PyObject_CallMethod(decorator, "_compute2DConvexHull", nullptr);
    if (convex_hull == nullptr)
    {
        return nullptr;
    }

    PyObject* hull_with_adhesion = PyObject_CallMethod(decorator, "_add2DAdhesionMargin", "O", convex_hull);
    Py_DECREF(convex_hull);
    if (hull_with_adhesion == nullptr)
    {
        return nullptr;
    }

    const int has_hull = hull_with_adhesion != Py_None ? PyObject_IsTrue(hull_with_adhesion) : 0;
    if (has_hull < 0)
    {
        Py_DECREF(hull_with_adhesion);
        return nullptr;
    }
    if (!has_hull)
    {
        Py_DECREF(hull_with_adhesion);
        Py_RETURN_NONE;
    }

    PyObject* head_and_fans = PyObject_CallMethod(decorator, "_getHeadAndFans", nullptr);
    if (head_and_fans == nullptr)
    {
        Py_DECREF(hull_with_adhesion);
        return nullptr;
    }

    PyObject* result = PyObject_CallMethod(hull_with_adhesion, "getMinkowskiHull", "O", head_and_fans);
    Py_DECREF(head_and_fans);
    Py_DECREF(hull_with_adhesion);
    return result;
}

PyObject* convex_hull_decorator_add_adhesion_margin(PyObject*, PyObject* args)
{
    PyObject* decorator = nullptr;
    PyObject* poly = nullptr;
    if (!PyArg_ParseTuple(args, "OO:convex_hull_decorator_add_adhesion_margin", &decorator, &poly))
    {
        return nullptr;
    }

    PyObject* global_stack = PyObject_GetAttrString(decorator, "_global_stack");
    if (global_stack == nullptr)
    {
        return nullptr;
    }
    const int has_global_stack = global_stack != Py_None ? PyObject_IsTrue(global_stack) : 0;
    if (has_global_stack < 0)
    {
        Py_DECREF(global_stack);
        return nullptr;
    }

    PyObject* decorator_module = PyImport_ImportModule("cura.Scene.ConvexHullDecorator");
    PyObject* polygon_type = decorator_module != nullptr ? PyObject_GetAttrString(decorator_module, "Polygon") : nullptr;
    PyObject* numpy_module = decorator_module != nullptr ? PyObject_GetAttrString(decorator_module, "numpy") : nullptr;
    if (!has_global_stack)
    {
        Py_DECREF(global_stack);
        PyObject* empty_polygon = polygon_type != nullptr ? PyObject_CallNoArgs(polygon_type) : nullptr;
        Py_XDECREF(numpy_module);
        Py_XDECREF(polygon_type);
        Py_XDECREF(decorator_module);
        return empty_polygon;
    }

    PyObject* points = PyObject_CallMethod(poly, "getPoints", nullptr);
    if (points == nullptr)
    {
        Py_XDECREF(numpy_module);
        Py_XDECREF(polygon_type);
        Py_XDECREF(decorator_module);
        Py_DECREF(global_stack);
        return nullptr;
    }
    if (points == Py_None)
    {
        Py_DECREF(points);
        Py_XDECREF(numpy_module);
        Py_XDECREF(polygon_type);
        Py_XDECREF(decorator_module);
        Py_DECREF(global_stack);
        Py_INCREF(poly);
        return poly;
    }

    const Py_ssize_t point_count = PyObject_Length(points);
    if (point_count < 0)
    {
        Py_DECREF(points);
        Py_XDECREF(numpy_module);
        Py_XDECREF(polygon_type);
        Py_XDECREF(decorator_module);
        Py_DECREF(global_stack);
        return nullptr;
    }
    if (point_count == 0)
    {
        Py_DECREF(points);
        Py_XDECREF(numpy_module);
        Py_XDECREF(polygon_type);
        Py_XDECREF(decorator_module);
        Py_DECREF(global_stack);
        Py_INCREF(poly);
        return poly;
    }

    PyObject* float64_type = numpy_module != nullptr ? PyObject_GetAttrString(numpy_module, "float64") : nullptr;
    PyObject* float32_type = numpy_module != nullptr ? PyObject_GetAttrString(numpy_module, "float32") : nullptr;
    PyObject* hull_array = (numpy_module != nullptr && float64_type != nullptr)
        ? PyObject_CallMethod(numpy_module, "array", "OO", points, float64_type)
        : nullptr;
    Py_DECREF(points);
    if (hull_array == nullptr)
    {
        Py_XDECREF(float32_type);
        Py_XDECREF(float64_type);
        Py_XDECREF(numpy_module);
        Py_XDECREF(polygon_type);
        Py_XDECREF(decorator_module);
        Py_DECREF(global_stack);
        return nullptr;
    }

    PyObject* helper_args = Py_BuildValue("(OOO)", hull_array, global_stack, decorator);
    PyObject* result = helper_args != nullptr ? apply_adhesion_margin_to_hull_from_stack(nullptr, helper_args) : nullptr;
    Py_XDECREF(helper_args);
    Py_DECREF(hull_array);
    Py_DECREF(global_stack);
    if (result == nullptr)
    {
        Py_XDECREF(float32_type);
        Py_XDECREF(float64_type);
        Py_XDECREF(numpy_module);
        Py_XDECREF(polygon_type);
        Py_XDECREF(decorator_module);
        return nullptr;
    }
    if (result == Py_None)
    {
        Py_DECREF(result);
        Py_XDECREF(float32_type);
        Py_XDECREF(float64_type);
        Py_XDECREF(numpy_module);
        Py_XDECREF(polygon_type);
        Py_XDECREF(decorator_module);
        Py_INCREF(poly);
        return poly;
    }

    const Py_ssize_t result_count = PyObject_Length(result);
    if (result_count < 0)
    {
        Py_DECREF(result);
        Py_XDECREF(float32_type);
        Py_XDECREF(float64_type);
        Py_XDECREF(numpy_module);
        Py_XDECREF(polygon_type);
        Py_XDECREF(decorator_module);
        return nullptr;
    }
    if (result_count == 0)
    {
        Py_DECREF(result);
        Py_XDECREF(float32_type);
        Py_XDECREF(float64_type);
        Py_XDECREF(numpy_module);
        Py_XDECREF(polygon_type);
        Py_XDECREF(decorator_module);
        Py_INCREF(poly);
        return poly;
    }

    PyObject* converted = (numpy_module != nullptr && float32_type != nullptr)
        ? PyObject_CallMethod(numpy_module, "array", "OO", result, float32_type)
        : nullptr;
    Py_DECREF(result);
    Py_XDECREF(float32_type);
    Py_XDECREF(float64_type);
    if (converted == nullptr)
    {
        Py_XDECREF(numpy_module);
        Py_XDECREF(polygon_type);
        Py_XDECREF(decorator_module);
        return nullptr;
    }

    PyObject* polygon = polygon_type != nullptr ? PyObject_CallFunctionObjArgs(polygon_type, converted, nullptr) : nullptr;
    Py_DECREF(converted);
    Py_XDECREF(numpy_module);
    Py_XDECREF(polygon_type);
    Py_XDECREF(decorator_module);
    return polygon;
}

PyObject* convex_hull_decorator_offset_hull(PyObject*, PyObject* args)
{
    PyObject* decorator = nullptr;
    PyObject* convex_hull = nullptr;
    if (!PyArg_ParseTuple(args, "OO:convex_hull_decorator_offset_hull", &decorator, &convex_hull))
    {
        return nullptr;
    }

    Py_INCREF(convex_hull);
    return convex_hull;
}

PyObject* compute_convex_hull_2d_for_node_from_stack(PyObject*, PyObject* args)
{
    PyObject* node = nullptr;
    PyObject* convex_hull_node_type = nullptr;
    const char* mode = "offset";
    PyObject* global_stack = nullptr;
    double raft_thickness = 0.0;
    PyObject* setting_resolver = nullptr;
    if (!PyArg_ParseTuple(args, "OOsOd|O:compute_convex_hull_2d_for_node_from_stack", &node, &convex_hull_node_type, &mode, &global_stack, &raft_thickness, &setting_resolver))
    {
        return nullptr;
    }

    std::string mode_str = mode ? mode : "offset";

    // Check ConvexHullNode decorator (only for raw/offset modes; boundary/head modes always recompute)
    if (mode_str != "boundary" && mode_str != "head_full" && convex_hull_node_type != nullptr && convex_hull_node_type != Py_None)
    {
        PyObject* decorator = PyObject_CallMethod(node, "getDecorator", "O", convex_hull_node_type);
        if (decorator != nullptr && decorator != Py_None)
        {
            PyObject* hull = PyObject_CallMethod(decorator, "getHull", nullptr);
            Py_DECREF(decorator);
            if (hull != nullptr && hull != Py_None)
            {
                PyObject* points_array = extract_polygon_points(hull);
                Py_DECREF(hull);
                if (points_array != nullptr)
                {
                    return points_array;
                }
                return nullptr;
            }
            Py_XDECREF(hull);
        }
        Py_XDECREF(decorator);
    }

    std::vector<double> points;
    if (collect_node_points_recursive(node, points, convex_hull_node_type) < 0)
    {
        return nullptr;
    }

    if (points.size() < 6)
    {
        npy_intp shape[2] = {0, 2};
        return PyArray_SimpleNew(2, shape, NPY_FLOAT32);
    }

    npy_intp point_shape[2] = {static_cast<npy_intp>(points.size() / 2), 2};
    PyObject* point_array = PyArray_SimpleNew(2, point_shape, NPY_FLOAT64);
    if (point_array == nullptr)
    {
        return nullptr;
    }
    std::memcpy(PyArray_DATA(reinterpret_cast<PyArrayObject*>(point_array)), points.data(), points.size() * sizeof(double));

    PyArrayObject* hull_array = reinterpret_cast<PyArrayObject*>(convex_hull_2d(reinterpret_cast<PyArrayObject*>(point_array), true));
    Py_DECREF(point_array);
    if (hull_array == nullptr)
    {
        return nullptr;
    }

    if (mode_str == "raw")
    {
        PyObject* result = hull_array_to_float32(hull_array);
        Py_DECREF(hull_array);
        return result;
    }

    // Build settings dict in C++ from global_stack
    PyObject* settings = PyDict_New();
    if (settings == nullptr)
    {
        Py_DECREF(hull_array);
        return nullptr;
    }

    // scale_x from node decoration
    double scale_x = 1.0;
    if (node != nullptr && node != Py_None)
    {
        PyObject* sx = PyObject_CallMethod(node, "callDecoration", "s", "getScaleX");
        if (sx != nullptr && sx != Py_None)
        {
            if (PyFloat_Check(sx))
            {
                scale_x = PyFloat_AsDouble(sx);
            }
            else if (PyLong_Check(sx))
            {
                scale_x = static_cast<double>(PyLong_AsLong(sx));
            }
            Py_DECREF(sx);
        }
        else
        {
            Py_XDECREF(sx);
        }
    }
    set_dict_item_steals(settings, "scale_x", PyFloat_FromDouble(scale_x));

    // shrinkage_xy
    double shrinkage_xy = 100.0;
    if (global_stack != nullptr && global_stack != Py_None)
    {
        PyObject* val = PyObject_CallMethod(global_stack, "getProperty", "ss", "material_shrinkage_percentage_xy", "value");
        if (val != nullptr && val != Py_None)
        {
            if (PyFloat_Check(val)) shrinkage_xy = PyFloat_AsDouble(val);
            else if (PyLong_Check(val)) shrinkage_xy = static_cast<double>(PyLong_AsLong(val));
            Py_DECREF(val);
        }
        else Py_XDECREF(val);
    }
    set_dict_item_steals(settings, "shrinkage_xy", PyFloat_FromDouble(shrinkage_xy));

    auto get_setting_property = [&](const char* stack_key, const char* property_name) -> PyObject* {
        if (setting_resolver != nullptr && setting_resolver != Py_None)
        {
            return PyObject_CallMethod(setting_resolver, "_getSettingProperty", "ss", stack_key, property_name);
        }
        if (global_stack != nullptr && global_stack != Py_None)
        {
            return PyObject_CallMethod(global_stack, "getProperty", "ss", stack_key, property_name);
        }
        Py_RETURN_NONE;
    };

    auto setting_double = [&](const char* stack_key, double fallback) {
        PyObject* val = get_setting_property(stack_key, "value");
        double dval = fallback;
        if (val != nullptr && val != Py_None)
        {
            if (PyFloat_Check(val)) dval = PyFloat_AsDouble(val);
            else if (PyLong_Check(val)) dval = static_cast<double>(PyLong_AsLong(val));
        }
        Py_XDECREF(val);
        return dval;
    };

    auto set_setting = [&](const char* key, const char* stack_key, double fallback) {
        const double dval = setting_double(stack_key, fallback);
        set_dict_item_steals(settings, key, PyFloat_FromDouble(dval));
    };

    PyObject* print_seq = PyUnicode_FromString("all_at_once");
    if (global_stack != nullptr && global_stack != Py_None)
    {
        PyObject* val = PyObject_CallMethod(global_stack, "getProperty", "ss", "print_sequence", "value");
        if (val != nullptr && val != Py_None)
        {
            Py_DECREF(print_seq);
            print_seq = PyObject_Str(val);
            Py_DECREF(val);
        }
        else Py_XDECREF(val);
    }
    if (print_seq == nullptr)
    {
        print_seq = PyUnicode_FromString("all_at_once");
    }
    const bool one_at_a_time = print_seq != nullptr && PyUnicode_CompareWithASCIIString(print_seq, "one_at_a_time") == 0;
    set_dict_item_steals(settings, "print_sequence", print_seq);
    print_seq = nullptr;

    PyObject* is_group = call_node_decoration(node, "isGroup");
    if (is_group != nullptr && PyObject_IsTrue(is_group))
    {
        shrinkage_xy = 100.0;
        set_dict_item_steals(settings, "shrinkage_xy", PyFloat_FromDouble(shrinkage_xy));
    }
    Py_XDECREF(is_group);

    double shrinkage_center_x = 0.0;
    double shrinkage_center_z = 0.0;
    if (shrinkage_xy > 0.0 && shrinkage_xy != 100.0)
    {
        PyObject* root = setting_resolver != nullptr && setting_resolver != Py_None ? PyObject_GetAttrString(setting_resolver, "_root") : nullptr;
        bool center_found = false;
        if (one_at_a_time)
        {
            center_found = compute_one_at_a_time_shrinkage_center(node, root, shrinkage_center_x, shrinkage_center_z);
        }
        else
        {
            center_found = compute_all_at_once_shrinkage_center(root, shrinkage_center_x, shrinkage_center_z);
        }
        Py_XDECREF(root);
        if (!center_found)
        {
            shrinkage_xy = 100.0;
            set_dict_item_steals(settings, "shrinkage_xy", PyFloat_FromDouble(shrinkage_xy));
        }
    }
    set_dict_item_steals(settings, "shrinkage_center_x", PyFloat_FromDouble(shrinkage_center_x));
    set_dict_item_steals(settings, "shrinkage_center_z", PyFloat_FromDouble(shrinkage_center_z));

    // xy_offset = max(xy_offset, xy_offset_layer_0)
    double xy_offset = setting_double("xy_offset", 0.0);
    double xy_offset_layer_0 = setting_double("xy_offset_layer_0", 0.0);
    double xy_offset_max = std::max(xy_offset, xy_offset_layer_0);
    set_dict_item_steals(settings, "xy_offset", PyFloat_FromDouble(xy_offset_max));

    // mold_enabled
    int mold_enabled = 0;
    PyObject* mold_value = get_setting_property("mold_enabled", "value");
    if (mold_value != nullptr && mold_value != Py_None)
    {
        mold_enabled = PyObject_IsTrue(mold_value);
    }
    Py_XDECREF(mold_value);
    set_dict_item_steals(settings, "mold_enabled", PyBool_FromLong(mold_enabled));

    set_setting("mold_width", "mold_width", 0.0);

    set_setting("skirt_brim_line_count", "skirt_brim_line_count", 0.0);
    set_setting("initial_layer_line_width_factor", "initial_layer_line_width_factor", 100.0);
    set_setting("skirt_gap", "skirt_gap", 0.0);
    set_setting("line_width", "line_width", 0.35);
    set_setting("machine_width", "machine_width", 0.0);
    set_setting("machine_depth", "machine_depth", 0.0);
    set_setting("raft_margin", "raft_margin", 0.0);
    set_setting("brim_line_count", "brim_line_count", 0.0);
    set_setting("skirt_brim_line_width", "skirt_brim_line_width", 0.0);
    set_setting("skirt_line_count", "skirt_line_count", 0.0);

    // adhesion_type
    PyObject* adhesion_type = PyUnicode_FromString("none");
    if (global_stack != nullptr && global_stack != Py_None)
    {
        PyObject* val = PyObject_CallMethod(global_stack, "getProperty", "ss", "adhesion_type", "value");
        if (val != nullptr && val != Py_None)
        {
            Py_DECREF(adhesion_type);
            adhesion_type = PyObject_Str(val);
            Py_DECREF(val);
        }
        else Py_XDECREF(val);
    }
    if (adhesion_type == nullptr)
    {
        adhesion_type = PyUnicode_FromString("none");
    }
    set_dict_item_steals(settings, "adhesion_type", adhesion_type);
    adhesion_type = nullptr;

    // raft_thickness passed directly
    set_dict_item_steals(settings, "raft_thickness", PyFloat_FromDouble(raft_thickness));

    if (mode_str == "head_full")
    {
        PyObject* head_polygon = Py_None;
        if (global_stack != nullptr && global_stack != Py_None)
        {
            head_polygon = PyObject_CallMethod(global_stack, "getHeadAndFansCoordinates", nullptr);
        }
        if (head_polygon == nullptr || head_polygon == Py_None)
        {
            Py_XDECREF(head_polygon);
            Py_INCREF(Py_None);
            set_dict_item_steals(settings, "head_with_fans_polygon", Py_None);
        }
        else
        {
            double nozzle_offset_x = setting_double("machine_nozzle_offset_x", 0.0);
            double nozzle_offset_y = setting_double("machine_nozzle_offset_y", 0.0);
            PyObject* translated = translated_head_polygon_points(head_polygon, nozzle_offset_x, nozzle_offset_y);
            Py_DECREF(head_polygon);
            if (translated == nullptr)
            {
                Py_DECREF(settings);
                Py_DECREF(hull_array);
                return nullptr;
            }
            set_dict_item_steals(settings, "head_with_fans_polygon", translated);
        }
    }
    else
    {
        Py_INCREF(Py_None);
        set_dict_item_steals(settings, "head_with_fans_polygon", Py_None);
    }

    PyArrayObject* offset_array = apply_offset_to_hull_array(hull_array, settings);
    Py_DECREF(hull_array);
    if (offset_array == nullptr)
    {
        Py_DECREF(settings);
        return nullptr;
    }

    if (mode_str == "offset")
    {
        PyObject* result = hull_array_to_float32(offset_array);
        Py_DECREF(offset_array);
        Py_DECREF(settings);
        return result;
    }

    PyArrayObject* adhesion_array = apply_adhesion_margin_to_hull_array(offset_array, settings);
    Py_DECREF(offset_array);
    if (adhesion_array == nullptr)
    {
        Py_DECREF(settings);
        return nullptr;
    }

    if (mode_str == "boundary")
    {
        PyObject* result = hull_array_to_float32(adhesion_array);
        Py_DECREF(adhesion_array);
        Py_DECREF(settings);
        return result;
    }

    // mode_str == "head_full"
    PyArrayObject* head_array = apply_head_fans_to_hull_array(adhesion_array, settings);
    Py_DECREF(adhesion_array);
    Py_DECREF(settings);
    if (head_array == nullptr)
    {
        return nullptr;
    }
    PyObject* result = hull_array_to_float32(head_array);
    Py_DECREF(head_array);
    return result;
}

PyObject* compute_convex_hull_2d_for_node(PyObject*, PyObject* args)
{
    PyObject* node = nullptr;
    PyObject* settings = nullptr;
    PyObject* convex_hull_node_type = nullptr;
    const char* mode = "offset";
    if (!PyArg_ParseTuple(args, "OO|Os:compute_convex_hull_2d_for_node", &node, &settings, &convex_hull_node_type, &mode))
    {
        return nullptr;
    }

    std::string mode_str = mode ? mode : "offset";

    // Check ConvexHullNode decorator (only for raw/offset modes; boundary/head modes always recompute)
    if (mode_str != "boundary" && mode_str != "head_full" && convex_hull_node_type != nullptr && convex_hull_node_type != Py_None)
    {
        PyObject* decorator = PyObject_CallMethod(node, "getDecorator", "O", convex_hull_node_type);
        if (decorator != nullptr && decorator != Py_None)
        {
            PyObject* hull = PyObject_CallMethod(decorator, "getHull", nullptr);
            Py_DECREF(decorator);
            if (hull != nullptr && hull != Py_None)
            {
                PyObject* points_array = extract_polygon_points(hull);
                Py_DECREF(hull);
                if (points_array != nullptr)
                {
                    return points_array;
                }
                return nullptr;
            }
            Py_XDECREF(hull);
        }
        Py_XDECREF(decorator);
    }

    std::vector<double> points;
    if (collect_node_points_recursive(node, points, convex_hull_node_type) < 0)
    {
        return nullptr;
    }

    if (points.size() < 6)
    {
        npy_intp shape[2] = {0, 2};
        return PyArray_SimpleNew(2, shape, NPY_FLOAT32);
    }

    npy_intp point_shape[2] = {static_cast<npy_intp>(points.size() / 2), 2};
    PyObject* point_array = PyArray_SimpleNew(2, point_shape, NPY_FLOAT64);
    if (point_array == nullptr)
    {
        return nullptr;
    }
    std::memcpy(PyArray_DATA(reinterpret_cast<PyArrayObject*>(point_array)), points.data(), points.size() * sizeof(double));

    PyArrayObject* hull_array = reinterpret_cast<PyArrayObject*>(convex_hull_2d(reinterpret_cast<PyArrayObject*>(point_array), true));
    Py_DECREF(point_array);
    if (hull_array == nullptr)
    {
        return nullptr;
    }

    if (mode_str == "raw")
    {
        PyObject* result = hull_array_to_float32(hull_array);
        Py_DECREF(hull_array);
        return result;
    }

    PyArrayObject* offset_array = apply_offset_to_hull_array(hull_array, settings);
    Py_DECREF(hull_array);
    if (offset_array == nullptr)
    {
        return nullptr;
    }

    if (mode_str == "offset")
    {
        PyObject* result = hull_array_to_float32(offset_array);
        Py_DECREF(offset_array);
        return result;
    }

    PyArrayObject* adhesion_array = apply_adhesion_margin_to_hull_array(offset_array, settings);
    Py_DECREF(offset_array);
    if (adhesion_array == nullptr)
    {
        return nullptr;
    }

    if (mode_str == "boundary")
    {
        PyObject* result = hull_array_to_float32(adhesion_array);
        Py_DECREF(adhesion_array);
        return result;
    }

    PyArrayObject* head_array = apply_head_fans_to_hull_array(adhesion_array, settings);
    Py_DECREF(adhesion_array);
    PyObject* result = hull_array_to_float32(head_array);
    Py_DECREF(head_array);
    return result;
}

PyObject* apply_offset_to_hull(PyObject*, PyObject* args)
{
    PyArrayObject* hull_array = nullptr;
    PyObject* settings = nullptr;
    if (!PyArg_ParseTuple(args, "O!O:apply_offset_to_hull", &PyArray_Type, &hull_array, &settings))
    {
        return nullptr;
    }
    PyArrayObject* result = apply_offset_to_hull_array(hull_array, settings);
    if (result == nullptr)
    {
        return nullptr;
    }
    PyObject* float32_result = hull_array_to_float32(result);
    Py_DECREF(result);
    return float32_result;
}

PyObject* apply_adhesion_margin_to_hull_from_stack(PyObject*, PyObject* args)
{
    PyObject* hull_array = nullptr;
    PyObject* global_stack = nullptr;
    PyObject* setting_resolver = nullptr;
    if (!PyArg_ParseTuple(args, "O!O|O:apply_adhesion_margin_to_hull_from_stack", &PyArray_Type, &hull_array, &global_stack, &setting_resolver))
    {
        return nullptr;
    }

    PyObject* settings = PyDict_New();
    if (settings == nullptr)
    {
        return nullptr;
    }

    auto get_setting_property = [&](const char* stack_key, const char* property_name) -> PyObject* {
        if (setting_resolver != nullptr && setting_resolver != Py_None)
        {
            return PyObject_CallMethod(setting_resolver, "_getSettingProperty", "ss", stack_key, property_name);
        }
        if (global_stack != nullptr && global_stack != Py_None)
        {
            return PyObject_CallMethod(global_stack, "getProperty", "ss", stack_key, property_name);
        }
        Py_RETURN_NONE;
    };

    auto set_setting = [&](const char* key, const char* stack_key, double fallback) {
        double dval = fallback;
        PyObject* val = get_setting_property(stack_key, "value");
        if (val != nullptr && val != Py_None)
        {
            if (PyFloat_Check(val)) dval = PyFloat_AsDouble(val);
            else if (PyLong_Check(val)) dval = static_cast<double>(PyLong_AsLong(val));
        }
        Py_XDECREF(val);
        set_dict_item_steals(settings, key, PyFloat_FromDouble(dval));
    };

    set_setting("machine_width", "machine_width", 0.0);
    set_setting("machine_depth", "machine_depth", 0.0);
    set_setting("raft_margin", "raft_margin", 0.0);
    set_setting("skirt_gap", "skirt_gap", 0.0);
    set_setting("skirt_brim_line_count", "skirt_brim_line_count", 0.0);
    set_setting("skirt_brim_line_width", "skirt_brim_line_width", 0.0);
    set_setting("skirt_line_count", "skirt_line_count", 0.0);
    set_setting("brim_line_count", "brim_line_count", 0.0);

    // adhesion_type as string
    PyObject* adhesion_type = PyUnicode_FromString("none");
    if (global_stack != nullptr && global_stack != Py_None)
    {
        PyObject* val = PyObject_CallMethod(global_stack, "getProperty", "ss", "adhesion_type", "value");
        if (val != nullptr && val != Py_None)
        {
            Py_DECREF(adhesion_type);
            adhesion_type = PyObject_Str(val);
            Py_DECREF(val);
        }
        else Py_XDECREF(val);
    }
    if (adhesion_type == nullptr)
    {
        adhesion_type = PyUnicode_FromString("none");
    }
    set_dict_item_steals(settings, "adhesion_type", adhesion_type);
    adhesion_type = nullptr;

    PyArrayObject* result = apply_adhesion_margin_to_hull_array(reinterpret_cast<PyArrayObject*>(hull_array), settings);
    Py_DECREF(settings);
    if (result == nullptr)
    {
        return nullptr;
    }
    PyObject* float32_result = hull_array_to_float32(result);
    Py_DECREF(result);
    return float32_result;
}

PyObject* apply_adhesion_margin_to_hull(PyObject*, PyObject* args)
{
    PyArrayObject* hull_array = nullptr;
    PyObject* settings = nullptr;
    if (!PyArg_ParseTuple(args, "O!O:apply_adhesion_margin_to_hull", &PyArray_Type, &hull_array, &settings))
    {
        return nullptr;
    }
    PyArrayObject* result = apply_adhesion_margin_to_hull_array(hull_array, settings);
    if (result == nullptr)
    {
        return nullptr;
    }
    PyObject* float32_result = hull_array_to_float32(result);
    Py_DECREF(result);
    return float32_result;
}

