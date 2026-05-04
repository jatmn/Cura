PyObject* get_scene_depth_first_iterator(PyObject* scene);

void destroy_native_mesh_state(NativeMeshState& state)
{
    Py_XDECREF(state.indices);
    Py_XDECREF(state.vertices);
    Py_XDECREF(state.mesh);
    state.indices = nullptr;
    state.vertices = nullptr;
    state.mesh = nullptr;
}

NativeMeshState retain_native_mesh_state(const NativeMeshState& state)
{
    NativeMeshState retained = state;
    Py_XINCREF(retained.mesh);
    Py_XINCREF(retained.vertices);
    Py_XINCREF(retained.indices);
    return retained;
}

void destroy_native_scene_node_state(NativeSceneNodeState& state)
{
    Py_XDECREF(state.node);
    state.node = nullptr;
}

void destroy_scene_registry_state(NativeSceneRegistryState* state)
{
    if (state == nullptr)
    {
        return;
    }
    for (auto& entry : state->nodes)
    {
        destroy_native_scene_node_state(entry.second);
    }
    for (auto& entry : state->meshes)
    {
        destroy_native_mesh_state(entry.second);
    }
    delete state;
}

void destroy_temporary_scene_registry_entries(std::map<std::uint64_t, NativeSceneNodeState>& nodes,
                                              std::map<std::uint64_t, NativeMeshState>& meshes)
{
    for (auto& entry : nodes)
    {
        destroy_native_scene_node_state(entry.second);
    }
    nodes.clear();
    for (auto& entry : meshes)
    {
        destroy_native_mesh_state(entry.second);
    }
    meshes.clear();
}

void clear_scene_registry_mesh_states(NativeSceneRegistryState* state)
{
    if (state == nullptr)
    {
        return;
    }
    for (auto& entry : state->meshes)
    {
        destroy_native_mesh_state(entry.second);
    }
    state->meshes.clear();
}

void destroy_scene_registry_capsule(PyObject* capsule)
{
    void* pointer = PyCapsule_GetPointer(capsule, SCENE_REGISTRY_STATE_CAPSULE);
    if (pointer == nullptr)
    {
        PyErr_Clear();
        return;
    }
    destroy_scene_registry_state(static_cast<NativeSceneRegistryState*>(pointer));
}

NativeSceneRegistryState* get_scene_registry_state(PyObject* capsule)
{
    return static_cast<NativeSceneRegistryState*>(PyCapsule_GetPointer(capsule, SCENE_REGISTRY_STATE_CAPSULE));
}

constexpr int SCENE_REGISTRY_SYNC_MESH_METADATA = 1 << 1;

std::uint64_t get_or_create_native_handle(std::map<PyObject*, std::uint64_t>& handles, std::uint64_t& next_handle, PyObject* object)
{
    auto existing = handles.find(object);
    if (existing != handles.end())
    {
        return existing->second;
    }
    const std::uint64_t handle = next_handle++;
    handles.emplace(object, handle);
    return handle;
}

int optional_object_bool_attr(PyObject* object, const char* attr_name, int default_value)
{
    if (!PyObject_HasAttrString(object, attr_name))
    {
        return default_value;
    }
    PyObject* value = PyObject_GetAttrString(object, attr_name);
    if (value == nullptr)
    {
        return -1;
    }
    const int result = as_bool(value);
    Py_DECREF(value);
    return result;
}

int optional_node_visible(PyObject* node)
{
    if (!PyObject_HasAttrString(node, "isVisible"))
    {
        return 1;
    }
    PyObject* visible = PyObject_CallMethod(node, "isVisible", nullptr);
    if (visible == nullptr)
    {
        return -1;
    }
    const int result = as_bool(visible);
    Py_DECREF(visible);
    return result;
}

int optional_node_outside_build_area(PyObject* node)
{
    if (!PyObject_HasAttrString(node, "_outside_buildarea"))
    {
        return 0;
    }
    PyObject* outside = PyObject_GetAttrString(node, "_outside_buildarea");
    if (outside == nullptr)
    {
        return -1;
    }
    const int result = as_bool(outside);
    Py_DECREF(outside);
    return result;
}

int optional_node_decoration_bool(PyObject* node, const char* decoration, int default_value)
{
    PyObject* value = call_node_decoration(node, decoration);
    if (value == nullptr)
    {
        return -1;
    }
    if (value == Py_None)
    {
        Py_DECREF(value);
        return default_value;
    }
    const int result = as_bool(value);
    Py_DECREF(value);
    if (result < 0)
    {
        return -1;
    }
    return result;
}

int set_optional_native_handle_attr(PyObject* object, const char* attr_name, std::uint64_t handle)
{
    PyObject* value = PyLong_FromUnsignedLongLong(handle);
    if (value == nullptr)
    {
        return -1;
    }
    const int result = PyObject_SetAttrString(object, attr_name, value);
    Py_DECREF(value);
    if (result < 0)
    {
        PyErr_Clear();
        return 0;
    }
    return 0;
}

int get_optional_native_handle_attr(PyObject* object, const char* attr_name, std::uint64_t& handle)
{
    handle = 0;
    if (!PyObject_HasAttrString(object, attr_name))
    {
        return 0;
    }
    PyObject* value = PyObject_GetAttrString(object, attr_name);
    if (value == nullptr)
    {
        PyErr_Clear();
        return 0;
    }
    const unsigned long long parsed = PyLong_AsUnsignedLongLong(value);
    Py_DECREF(value);
    if (PyErr_Occurred())
    {
        PyErr_Clear();
        return 0;
    }
    if (parsed == 0)
    {
        return 0;
    }
    handle = static_cast<std::uint64_t>(parsed);
    return 1;
}

int populate_native_mesh_state(PyObject* mesh, std::uint64_t handle, NativeMeshState& state)
{
    state.handle = handle;
    Py_INCREF(mesh);
    state.mesh = mesh;
    PyObject* vertices = PyObject_CallMethod(mesh, "getVertices", nullptr);
    if (vertices == nullptr)
    {
        destroy_native_mesh_state(state);
        return -1;
    }
    state.vertices = vertices;

    if (vertices == Py_None)
    {
        state.has_vertices = false;
        return 0;
    }

    PyArrayObject* input = reinterpret_cast<PyArrayObject*>(PyArray_FROM_OTF(vertices, NPY_DOUBLE, NPY_ARRAY_IN_ARRAY));
    if (input == nullptr)
    {
        destroy_native_mesh_state(state);
        return -1;
    }
    if (PyArray_NDIM(input) != 2 || PyArray_DIM(input, 1) < 3)
    {
        Py_DECREF(input);
        PyErr_SetString(PyExc_ValueError, "vertices must be a two-dimensional array with at least three columns");
        destroy_native_mesh_state(state);
        return -1;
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

    Py_DECREF(input);
    state.has_vertices = true;
    state.vertex_count = rows;
    state.bounds_min = {min_values[0], min_values[1], min_values[2]};
    state.bounds_max = {max_values[0], max_values[1], max_values[2]};
    return 0;
}

NativeSceneRegistryState* ensure_scene_registry_for_scene(PyObject* scene)
{
    if (PyObject_HasAttrString(scene, "_native_scene_registry"))
    {
        PyObject* capsule = PyObject_GetAttrString(scene, "_native_scene_registry");
        if (capsule != nullptr)
        {
            NativeSceneRegistryState* state = get_scene_registry_state(capsule);
            Py_DECREF(capsule);
            if (state != nullptr)
            {
                return state;
            }
            PyErr_Clear();
        }
        else
        {
            PyErr_Clear();
        }
    }

    NativeSceneRegistryState* state = new NativeSceneRegistryState();
    PyObject* capsule = PyCapsule_New(state, SCENE_REGISTRY_STATE_CAPSULE, destroy_scene_registry_capsule);
    if (capsule == nullptr)
    {
        destroy_scene_registry_state(state);
        return nullptr;
    }
    if (PyObject_SetAttrString(scene, "_native_scene_registry", capsule) == 0)
    {
        Py_DECREF(capsule);
        return state;
    }
    Py_DECREF(capsule);
    return nullptr;
}

int sync_scene_registry(PyObject* scene, NativeSceneRegistryState** state_output, int sync_flags = 0)
{
    (void)sync_flags;
    NativeSceneRegistryState* state = ensure_scene_registry_for_scene(scene);
    if (state == nullptr)
    {
        return -1;
    }

    PyObject* scene_root = PyObject_CallMethod(scene, "getRoot", nullptr);
    if (scene_root == nullptr)
    {
        return -1;
    }
    PyObject* iterator = get_scene_depth_first_iterator(scene);
    if (iterator == nullptr)
    {
        Py_DECREF(scene_root);
        return -1;
    }

    std::map<PyObject*, std::uint64_t> seen_node_handles;
    std::map<std::uint64_t, NativeSceneNodeState> new_nodes;
    std::map<std::uint64_t, NativeMeshState> new_meshes;
    std::map<std::uint64_t, std::vector<std::uint64_t>> child_links;
    std::vector<std::uint64_t> traversal_handles;
    std::vector<std::uint64_t> root_handles;
    std::map<long, std::vector<std::uint64_t>> build_plates;

    PyObject* node = nullptr;
    while ((node = PyIter_Next(iterator)) != nullptr)
    {
        const int is_scene_root = PyObject_RichCompareBool(node, scene_root, Py_EQ);
        if (is_scene_root < 0)
        {
            destroy_temporary_scene_registry_entries(new_nodes, new_meshes);
            Py_DECREF(node);
            Py_DECREF(iterator);
            Py_DECREF(scene_root);
            return -1;
        }
        if (is_scene_root == 1)
        {
            const int is_scene_root_sliceable = optional_node_decoration_bool(node, "isSliceable", 0);
            if (is_scene_root_sliceable < 0)
            {
                destroy_temporary_scene_registry_entries(new_nodes, new_meshes);
                Py_DECREF(node);
                Py_DECREF(iterator);
                Py_DECREF(scene_root);
                return -1;
            }
            const int is_scene_root_group = optional_node_decoration_bool(node, "isGroup", 0);
            if (is_scene_root_group < 0)
            {
                destroy_temporary_scene_registry_entries(new_nodes, new_meshes);
                Py_DECREF(node);
                Py_DECREF(iterator);
                Py_DECREF(scene_root);
                return -1;
            }
            if (is_scene_root_sliceable != 1 && is_scene_root_group != 1)
            {
                Py_DECREF(node);
                continue;
            }
        }

        const std::uint64_t node_handle = get_or_create_native_handle(state->node_handles, state->next_node_handle, node);
        seen_node_handles.emplace(node, node_handle);
        set_optional_native_handle_attr(node, "_native_node_handle", node_handle);

        NativeSceneNodeState node_state;
        node_state.handle = node_handle;
        Py_INCREF(node);
        node_state.node = node;

        PyObject* parent = PyObject_HasAttrString(node, "getParent") ? call_node_method(node, "getParent") : Py_NewRef(Py_None);
        if (parent == nullptr)
        {
            destroy_native_scene_node_state(node_state);
            destroy_temporary_scene_registry_entries(new_nodes, new_meshes);
            Py_DECREF(node);
            Py_DECREF(iterator);
            Py_DECREF(scene_root);
            return -1;
        }
        const int parent_is_scene_root = parent != Py_None ? PyObject_RichCompareBool(parent, scene_root, Py_EQ) : 0;
        if (parent_is_scene_root < 0)
        {
            Py_DECREF(parent);
            destroy_native_scene_node_state(node_state);
            destroy_temporary_scene_registry_entries(new_nodes, new_meshes);
            Py_DECREF(node);
            Py_DECREF(iterator);
            Py_DECREF(scene_root);
            return -1;
        }
        if (parent != Py_None && parent_is_scene_root == 0)
        {
            node_state.parent_handle = get_or_create_native_handle(state->node_handles, state->next_node_handle, parent);
            child_links[node_state.parent_handle].push_back(node_handle);
        }
        else
        {
            root_handles.push_back(node_handle);
        }
        Py_DECREF(parent);

        PyObject* build_plate = call_node_decoration(node, "getBuildPlateNumber");
        if (build_plate == nullptr)
        {
            destroy_native_scene_node_state(node_state);
            destroy_temporary_scene_registry_entries(new_nodes, new_meshes);
            Py_DECREF(node);
            Py_DECREF(iterator);
            Py_DECREF(scene_root);
            return -1;
        }
        if (build_plate != Py_None)
        {
            const long parsed_build_plate = PyLong_AsLong(build_plate);
            if (PyErr_Occurred())
            {
                PyErr_Clear();
                node_state.has_invalid_build_plate = true;
                Py_DECREF(build_plate);
            }
            else
            {
                node_state.build_plate = parsed_build_plate;
                node_state.has_build_plate = true;
                build_plates[node_state.build_plate].push_back(node_handle);
                Py_DECREF(build_plate);
            }
        }
        else
        {
            Py_DECREF(build_plate);
        }

        const int is_sliceable_value = optional_node_decoration_bool(node, "isSliceable", 0);
        if (is_sliceable_value < 0)
        {
            destroy_native_scene_node_state(node_state);
            destroy_temporary_scene_registry_entries(new_nodes, new_meshes);
            Py_DECREF(node);
            Py_DECREF(iterator);
            Py_DECREF(scene_root);
            return -1;
        }
        const int is_group_value = optional_node_decoration_bool(node, "isGroup", 0);
        if (is_group_value < 0)
        {
            destroy_native_scene_node_state(node_state);
            destroy_temporary_scene_registry_entries(new_nodes, new_meshes);
            Py_DECREF(node);
            Py_DECREF(iterator);
            Py_DECREF(scene_root);
            return -1;
        }
        const int is_non_printing_value = optional_node_decoration_bool(node, "isNonPrintingMesh", 0);
        if (is_non_printing_value < 0)
        {
            destroy_native_scene_node_state(node_state);
            destroy_temporary_scene_registry_entries(new_nodes, new_meshes);
            Py_DECREF(node);
            Py_DECREF(iterator);
            Py_DECREF(scene_root);
            return -1;
        }
        node_state.is_sliceable = is_sliceable_value == 1;
        node_state.is_group = is_group_value == 1;
        node_state.is_non_printing = is_non_printing_value == 1;

        const int outside_build_area = optional_node_outside_build_area(node);
        if (outside_build_area < 0)
        {
            destroy_native_scene_node_state(node_state);
            destroy_temporary_scene_registry_entries(new_nodes, new_meshes);
            Py_DECREF(node);
            Py_DECREF(iterator);
            Py_DECREF(scene_root);
            return -1;
        }
        node_state.outside_build_area = outside_build_area == 1;

        traversal_handles.push_back(node_handle);
        new_nodes[node_handle] = node_state;
        Py_DECREF(node);
    }
    Py_DECREF(iterator);
    Py_DECREF(scene_root);
    if (PyErr_Occurred())
    {
        destroy_temporary_scene_registry_entries(new_nodes, new_meshes);
        return -1;
    }

    for (auto& entry : child_links)
    {
        auto node_entry = new_nodes.find(entry.first);
        if (node_entry != new_nodes.end())
        {
            node_entry->second.children = entry.second;
        }
    }

    for (auto& entry : state->nodes)
    {
        destroy_native_scene_node_state(entry.second);
    }

    state->nodes = std::move(new_nodes);
    state->traversal_handles = std::move(traversal_handles);
    state->root_handles = std::move(root_handles);
    state->build_plates = std::move(build_plates);
    state->node_handles = std::move(seen_node_handles);
    state->mesh_handles.clear();
    clear_scene_registry_mesh_states(state);

    *state_output = state;
    return 0;
}

PyObject* build_handle_list(const std::vector<std::uint64_t>& handles)
{
    PyObject* result = PyList_New(0);
    if (result == nullptr)
    {
        return nullptr;
    }
    for (const std::uint64_t handle : handles)
    {
        PyObject* value = PyLong_FromUnsignedLongLong(handle);
        if (value == nullptr || PyList_Append(result, value) < 0)
        {
            Py_XDECREF(value);
            Py_DECREF(result);
            return nullptr;
        }
        Py_DECREF(value);
    }
    return result;
}

PyObject* build_node_list_from_handles(NativeSceneRegistryState* state, const std::vector<std::uint64_t>& handles)
{
    PyObject* result = PyList_New(0);
    if (result == nullptr)
    {
        return nullptr;
    }
    for (const std::uint64_t handle : handles)
    {
        auto node_entry = state->nodes.find(handle);
        if (node_entry == state->nodes.end() || node_entry->second.node == nullptr)
        {
            continue;
        }
        if (PyList_Append(result, node_entry->second.node) < 0)
        {
            Py_DECREF(result);
            return nullptr;
        }
    }
    return result;
}

NativeSceneNodeState* find_scene_node_state(NativeSceneRegistryState* state, PyObject* node)
{
    auto handle = state->node_handles.find(node);
    if (handle == state->node_handles.end())
    {
        return nullptr;
    }
    auto node_entry = state->nodes.find(handle->second);
    if (node_entry == state->nodes.end())
    {
        return nullptr;
    }
    return &node_entry->second;
}

const NativeMeshState* find_native_mesh_state(NativeSceneRegistryState* state, std::uint64_t mesh_handle)
{
    if (mesh_handle == 0)
    {
        return nullptr;
    }
    auto mesh_entry = state->meshes.find(mesh_handle);
    if (mesh_entry == state->meshes.end())
    {
        return nullptr;
    }
    return &mesh_entry->second;
}

int ensure_scene_node_mesh_handle(NativeSceneRegistryState* state, NativeSceneNodeState& node_state);

int ensure_native_mesh_state(NativeSceneRegistryState* state, NativeSceneNodeState& node_state)
{
    if (ensure_scene_node_mesh_handle(state, node_state) != 0)
    {
        return -1;
    }
    if (node_state.mesh_handle == 0)
    {
        return 0;
    }

    const NativeMeshState* existing = find_native_mesh_state(state, node_state.mesh_handle);
    if (existing != nullptr)
    {
        return 1;
    }
    if (node_state.node == nullptr || !PyObject_HasAttrString(node_state.node, "getMeshData"))
    {
        return 0;
    }

    PyObject* mesh = call_node_method(node_state.node, "getMeshData");
    if (mesh == nullptr)
    {
        return -1;
    }
    if (mesh == Py_None)
    {
        Py_DECREF(mesh);
        node_state.mesh_handle = 0;
        return 0;
    }

    const int has_mesh = as_bool(mesh);
    if (has_mesh < 0)
    {
        Py_DECREF(mesh);
        return -1;
    }
    if (!has_mesh)
    {
        Py_DECREF(mesh);
        node_state.mesh_handle = 0;
        return 0;
    }

    NativeMeshState mesh_state;
    if (populate_native_mesh_state(mesh, node_state.mesh_handle, mesh_state) != 0)
    {
        Py_DECREF(mesh);
        return -1;
    }
    Py_DECREF(mesh);
    state->meshes[node_state.mesh_handle] = std::move(mesh_state);
    return 1;
}

int node_state_has_printable_mesh(NativeSceneRegistryState* state, NativeSceneNodeState& node_state)
{
    const int has_mesh_state = ensure_native_mesh_state(state, node_state);
    if (has_mesh_state <= 0)
    {
        return has_mesh_state;
    }
    const NativeMeshState* mesh_state = find_native_mesh_state(state, node_state.mesh_handle);
    return mesh_state != nullptr && mesh_state->has_vertices ? 1 : 0;
}

int ensure_scene_node_mesh_handle(NativeSceneRegistryState* state, NativeSceneNodeState& node_state)
{
    node_state.mesh_handle = 0;
    if (node_state.node == nullptr || !PyObject_HasAttrString(node_state.node, "getMeshData"))
    {
        return 0;
    }

    PyObject* mesh = call_node_method(node_state.node, "getMeshData");
    if (mesh == nullptr)
    {
        return -1;
    }
    if (mesh != Py_None)
    {
        const int has_mesh = as_bool(mesh);
        if (has_mesh < 0)
        {
            Py_DECREF(mesh);
            return -1;
        }
        if (has_mesh)
        {
            std::uint64_t mesh_handle = 0;
            if (get_optional_native_handle_attr(mesh, "_native_mesh_handle", mesh_handle) == 1)
            {
                state->mesh_handles[mesh] = mesh_handle;
                state->next_mesh_handle = std::max(state->next_mesh_handle, mesh_handle + 1);
            }
            else
            {
                mesh_handle = get_or_create_native_handle(state->mesh_handles, state->next_mesh_handle, mesh);
            }
            set_optional_native_handle_attr(mesh, "_native_mesh_handle", mesh_handle);
            node_state.mesh_handle = mesh_handle;
        }
    }
    Py_DECREF(mesh);
    return 0;
}

int append_registry_descendant_mesh_nodes(NativeSceneRegistryState* state, const NativeSceneNodeState& node_state, PyObject* group)
{
    for (const std::uint64_t child_handle : node_state.children)
    {
        auto child_entry = state->nodes.find(child_handle);
        if (child_entry == state->nodes.end())
        {
            continue;
        }
        NativeSceneNodeState& child_state = child_entry->second;
        const int child_has_printable_mesh = node_state_has_printable_mesh(state, child_state);
        if (child_has_printable_mesh < 0)
        {
            return -1;
        }
        if (child_has_printable_mesh && child_state.node != nullptr &&
            PyList_Append(group, child_state.node) < 0)
        {
            return -1;
        }
        if (append_registry_descendant_mesh_nodes(state, child_state, group) != 0)
        {
            return -1;
        }
    }
    return 0;
}

int node_state_matches_build_plate(const NativeSceneNodeState& state, long build_plate, bool none_matches)
{
    if (state.has_build_plate)
    {
        return state.build_plate == build_plate ? 1 : 0;
    }
    if (state.has_invalid_build_plate)
    {
        return 0;
    }
    return none_matches ? 1 : 0;
}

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
    PyObject* source = nullptr;
    if (!PyArg_ParseTuple(args, "O:mesh_metadata", &source))
    {
        return nullptr;
    }

    NativeMeshState mesh_state;
    bool use_native_mesh_state = false;
    if (PyObject_HasAttrString(source, "getMeshData"))
    {
        PyObject* mesh = call_node_method(source, "getMeshData");
        if (mesh == nullptr)
        {
            return nullptr;
        }
        if (mesh != Py_None && as_bool(mesh) == 1)
        {
            use_native_mesh_state = true;
            if (populate_native_mesh_state(mesh, 0, mesh_state) != 0)
            {
                Py_DECREF(mesh);
                return nullptr;
            }
        }
        Py_DECREF(mesh);
    }
    else if (PyObject_HasAttrString(source, "getVertices"))
    {
        use_native_mesh_state = populate_native_mesh_state(source, 0, mesh_state) == 0;
        if (!use_native_mesh_state)
        {
            return nullptr;
        }
    }

    PyObject* result = PyDict_New();
    if (result == nullptr)
    {
        destroy_native_mesh_state(mesh_state);
        return nullptr;
    }

    if (use_native_mesh_state)
    {
        PyObject* vertex_count = PyLong_FromSsize_t(mesh_state.vertex_count);
        PyObject* bounds_min = Py_BuildValue("[ddd]", mesh_state.bounds_min[0], mesh_state.bounds_min[1], mesh_state.bounds_min[2]);
        PyObject* bounds_max = Py_BuildValue("[ddd]", mesh_state.bounds_max[0], mesh_state.bounds_max[1], mesh_state.bounds_max[2]);
        PyDict_SetItemString(result, "vertex_count", vertex_count);
        PyDict_SetItemString(result, "bounds_min", bounds_min);
        PyDict_SetItemString(result, "bounds_max", bounds_max);
        Py_DECREF(vertex_count);
        Py_DECREF(bounds_min);
        Py_DECREF(bounds_max);
        destroy_native_mesh_state(mesh_state);
        return result;
    }

    PyArrayObject* input = reinterpret_cast<PyArrayObject*>(PyArray_FROM_OTF(source, NPY_DOUBLE, NPY_ARRAY_IN_ARRAY));
    if (input == nullptr)
    {
        Py_DECREF(result);
        return nullptr;
    }
    if (PyArray_NDIM(input) != 2 || PyArray_DIM(input, 1) < 3)
    {
        Py_DECREF(result);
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
    NativeSceneRegistryState* state = nullptr;
    if (sync_scene_registry(scene, &state, 0) != 0)
    {
        return nullptr;
    }
    PyObject* children = PyDict_New();
    PyObject* roots = build_handle_list(state->root_handles);
    PyObject* build_plates = PyDict_New();
    PyObject* result = PyDict_New();
    PyObject* node_count_py = PyLong_FromSsize_t(static_cast<Py_ssize_t>(state->traversal_handles.size()));
    if (children == nullptr || roots == nullptr || build_plates == nullptr || result == nullptr || node_count_py == nullptr)
    {
        Py_XDECREF(node_count_py);
        Py_XDECREF(result);
        Py_XDECREF(build_plates);
        Py_XDECREF(roots);
        Py_XDECREF(children);
        return nullptr;
    }
    for (const auto& entry : state->nodes)
    {
        PyObject* key = PyLong_FromUnsignedLongLong(entry.first);
        PyObject* value = build_handle_list(entry.second.children);
        if (key == nullptr || value == nullptr || PyDict_SetItem(children, key, value) < 0)
        {
            Py_XDECREF(value);
            Py_XDECREF(key);
            Py_DECREF(node_count_py);
            Py_DECREF(result);
            Py_DECREF(build_plates);
            Py_DECREF(roots);
            Py_DECREF(children);
            return nullptr;
        }
        Py_DECREF(value);
        Py_DECREF(key);
    }
    for (const auto& entry : state->build_plates)
    {
        PyObject* key = PyLong_FromLong(entry.first);
        PyObject* value = build_handle_list(entry.second);
        if (key == nullptr || value == nullptr || PyDict_SetItem(build_plates, key, value) < 0)
        {
            Py_XDECREF(value);
            Py_XDECREF(key);
            Py_DECREF(node_count_py);
            Py_DECREF(result);
            Py_DECREF(build_plates);
            Py_DECREF(roots);
            Py_DECREF(children);
            return nullptr;
        }
        Py_DECREF(value);
        Py_DECREF(key);
    }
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
    NativeSceneRegistryState* state = nullptr;
    if (sync_scene_registry(scene, &state, 0) != 0)
    {
        return nullptr;
    }
    auto matches = state->build_plates.find(plate);
    if (matches == state->build_plates.end())
    {
        return PyList_New(0);
    }
    std::vector<std::uint64_t> visible_handles;
    for (const std::uint64_t handle : matches->second)
    {
        auto node_entry = state->nodes.find(handle);
        if (node_entry == state->nodes.end() || node_entry->second.node == nullptr)
        {
            continue;
        }
        const int visible = optional_node_visible(node_entry->second.node);
        if (visible < 0)
        {
            return nullptr;
        }
        if (visible == 1)
        {
            visible_handles.push_back(handle);
        }
    }
    return build_handle_list(visible_handles);
}

PyObject* scene_node_handle(PyObject*, PyObject* args)
{
    PyObject* scene = nullptr;
    PyObject* node = nullptr;
    if (!PyArg_ParseTuple(args, "OO:scene_node_handle", &scene, &node))
    {
        return nullptr;
    }
    NativeSceneRegistryState* state = nullptr;
    if (sync_scene_registry(scene, &state, 0) != 0)
    {
        return nullptr;
    }
    auto handle = state->node_handles.find(node);
    if (handle == state->node_handles.end())
    {
        Py_RETURN_NONE;
    }
    return PyLong_FromUnsignedLongLong(handle->second);
}

PyObject* scene_mesh_handle(PyObject*, PyObject* args)
{
    PyObject* scene = nullptr;
    PyObject* node = nullptr;
    if (!PyArg_ParseTuple(args, "OO:scene_mesh_handle", &scene, &node))
    {
        return nullptr;
    }
    NativeSceneRegistryState* state = nullptr;
    if (sync_scene_registry(scene, &state, 0) != 0)
    {
        return nullptr;
    }
    auto handle = state->node_handles.find(node);
    if (handle == state->node_handles.end())
    {
        Py_RETURN_NONE;
    }
    auto node_entry = state->nodes.find(handle->second);
    if (node_entry == state->nodes.end() || ensure_scene_node_mesh_handle(state, node_entry->second) != 0)
    {
        return nullptr;
    }
    if (node_entry->second.mesh_handle == 0)
    {
        Py_RETURN_NONE;
    }
    return PyLong_FromUnsignedLongLong(node_entry->second.mesh_handle);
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

int rounded_long_from_object(PyObject* object, long& result);

PyObject* get_stack_containers_sequence(PyObject* stack)
{
    PyObject* containers = PyObject_GetAttrString(stack, "_containers");
    if (containers == nullptr)
    {
        PyErr_Clear();
        return nullptr;
    }
    PyObject* sequence = PySequence_Fast(containers, "stack containers must be a sequence");
    Py_DECREF(containers);
    return sequence;
}

int stack_container_has_property(PyObject* container, PyObject* key, const char* property)
{
    PyObject* has_property = PyObject_CallMethod(container, "hasProperty", "Os", key, property);
    if (has_property == nullptr)
    {
        return -1;
    }
    const int result = PyObject_IsTrue(has_property);
    Py_DECREF(has_property);
    return result;
}

PyObject* stack_container_get_property(PyObject* container, PyObject* key, const char* property)
{
    return PyObject_CallMethod(container, "getProperty", "Os", key, property);
}

int stack_is_instance_of(PyObject* stack, const char* module_name, const char* class_name)
{
    PyObject* type = import_attr(module_name, class_name);
    if (type == nullptr)
    {
        PyErr_Clear();
        return 0;
    }
    const int result = PyObject_IsInstance(stack, type);
    Py_DECREF(type);
    return result;
}

int stack_is_global_stack(PyObject* stack)
{
    return PyObject_HasAttrString(stack, "_extruders") ? 1 : 0;
}

int stack_is_per_object_stack(PyObject* stack);

int stack_is_extruder_stack(PyObject* stack)
{
    return !stack_is_global_stack(stack) && !stack_is_per_object_stack(stack) && PyObject_HasAttrString(stack, "_next_stack") ? 1 : 0;
}

int stack_is_per_object_stack(PyObject* stack)
{
    const int result = stack_is_instance_of(stack, "cura.Settings.PerObjectContainerStack", "PerObjectContainerStack");
    return result < 0 ? 0 : result;
}

int stack_container_value_is_user_override(PyObject* container, PyObject* key)
{
    const int has_value = stack_container_has_property(container, key, "value");
    if (has_value <= 0)
    {
        return has_value;
    }

    PyObject* state = stack_container_get_property(container, key, "state");
    PyObject* instance_state = state != nullptr ? import_attr("UM.Settings.SettingInstance", "InstanceState") : nullptr;
    PyObject* user_state = instance_state != nullptr ? PyObject_GetAttrString(instance_state, "User") : nullptr;
    Py_XDECREF(instance_state);
    if (state == nullptr || user_state == nullptr)
    {
        Py_XDECREF(state);
        Py_XDECREF(user_state);
        return -1;
    }
    const int result = PyObject_RichCompareBool(state, user_state, Py_EQ);
    Py_DECREF(state);
    Py_DECREF(user_state);
    return result;
}

PyObject* raw_lookup_stack_property(PyObject* stack, PyObject* key, const char* property, int skip_non_user_top_value = 0, int include_definition = 1)
{
    PyObject* sequence = get_stack_containers_sequence(stack);
    if (sequence == nullptr)
    {
        if (PyObject_HasAttrString(stack, "getProperty"))
        {
            return PyObject_CallMethod(stack, "getProperty", "Os", key, property);
        }
        Py_RETURN_NONE;
    }

    const Py_ssize_t size = PySequence_Fast_GET_SIZE(sequence);
    for (Py_ssize_t index = 0; index < size; ++index)
    {
        if (!include_definition && index == size - 1)
        {
            break;
        }

        PyObject* container = PySequence_Fast_GET_ITEM(sequence, index);
        if (container == nullptr)
        {
            continue;
        }

        if (skip_non_user_top_value && index == 0 && std::strcmp(property, "value") == 0)
        {
            const int is_user_override = stack_container_value_is_user_override(container, key);
            if (is_user_override < 0)
            {
                Py_DECREF(sequence);
                return nullptr;
            }
            if (!is_user_override)
            {
                continue;
            }
        }

        const int has_property = stack_container_has_property(container, key, property);
        if (has_property < 0)
        {
            Py_DECREF(sequence);
            return nullptr;
        }
        if (!has_property)
        {
            continue;
        }

        PyObject* value = stack_container_get_property(container, key, property);
        Py_DECREF(sequence);
        return value;
    }

    Py_DECREF(sequence);
    Py_RETURN_NONE;
}

PyObject* get_extruder_stack_next_stack(PyObject* extruder_stack);

PyObject* inherited_lookup_stack_property(PyObject* stack, PyObject* key, const char* property, int skip_non_user_top_value = 0,
                                          int include_definition = 1)
{
    PyObject* value = raw_lookup_stack_property(stack, key, property, skip_non_user_top_value, include_definition);
    if (value == nullptr)
    {
        return nullptr;
    }
    if (value != Py_None || std::strcmp(property, "value") == 0 || std::strcmp(property, "state") == 0 ||
        std::strcmp(property, "validationState") == 0)
    {
        return value;
    }
    Py_DECREF(value);

    if (!PyObject_HasAttrString(stack, "getNextStack") && !PyObject_HasAttrString(stack, "_next_stack"))
    {
        Py_RETURN_NONE;
    }

    PyObject* next_stack = nullptr;
    if (PyObject_HasAttrString(stack, "_next_stack"))
    {
        next_stack = get_extruder_stack_next_stack(stack);
    }
    else
    {
        next_stack = PyObject_CallMethod(stack, "getNextStack", nullptr);
    }
    if (next_stack == nullptr)
    {
        return nullptr;
    }
    if (next_stack == Py_None)
    {
        Py_DECREF(next_stack);
        Py_RETURN_NONE;
    }

    PyObject* inherited = inherited_lookup_stack_property(next_stack, key, property, skip_non_user_top_value, include_definition);
    Py_DECREF(next_stack);
    return inherited;
}

int value_needs_python_fallback(PyObject* stack, PyObject* key, PyObject* value)
{
    if (value == nullptr)
    {
        return -1;
    }
    if (value == Py_None || !PyUnicode_Check(value))
    {
        return 0;
    }

    int text_like_definition = 0;
    if (PyObject_HasAttrString(stack, "getSettingDefinition"))
    {
        PyObject* definition = PyObject_CallMethod(stack, "getSettingDefinition", "O", key);
        PyObject* definition_type = definition != nullptr ? PyObject_GetAttrString(definition, "type") : nullptr;
        Py_XDECREF(definition);
        if (definition_type != nullptr)
        {
            const char* type_name = PyUnicode_Check(definition_type) ? PyUnicode_AsUTF8(definition_type) : nullptr;
            if (type_name != nullptr)
            {
                text_like_definition = std::strcmp(type_name, "str") == 0 || std::strcmp(type_name, "enum") == 0;
            }
            else
            {
                PyErr_Clear();
            }
        }
        else
        {
            PyErr_Clear();
        }
        Py_XDECREF(definition_type);
    }

    int fallback_needed = text_like_definition ? 0 : 1;
    if (!fallback_needed)
    {
        Py_ssize_t size = 0;
        const char* value_text = PyUnicode_AsUTF8AndSize(value, &size);
        if (value_text == nullptr)
        {
            PyErr_Clear();
            fallback_needed = 1;
        }
        else
        {
            for (Py_ssize_t index = 0; index < size; ++index)
            {
                const unsigned char character = static_cast<unsigned char>(value_text[index]);
                if (std::isspace(character) || value_text[index] == '(' || value_text[index] == ')' ||
                    value_text[index] == '[' || value_text[index] == ']' || value_text[index] == '{' ||
                    value_text[index] == '}' || value_text[index] == '+' || value_text[index] == '-' ||
                    value_text[index] == '*' || value_text[index] == '/' || value_text[index] == '%' ||
                    value_text[index] == '<' || value_text[index] == '>' || value_text[index] == '=' ||
                    value_text[index] == '!' || value_text[index] == '&' || value_text[index] == '|' ||
                    value_text[index] == ',' || value_text[index] == ':' || value_text[index] == '?' ||
                    value_text[index] == '\'' || value_text[index] == '"')
                {
                    fallback_needed = 1;
                    break;
                }
            }
        }
    }

    return fallback_needed;
}

PyObject* raw_non_definition_value(PyObject* stack, PyObject* key, int skip_non_user_top_value = 0)
{
    PyObject* sequence = get_stack_containers_sequence(stack);
    if (sequence == nullptr)
    {
        PyErr_Clear();
        Py_RETURN_NONE;
    }

    const Py_ssize_t size = PySequence_Fast_GET_SIZE(sequence);
    for (Py_ssize_t index = 0; index + 1 < size; ++index)
    {
        PyObject* container = PySequence_Fast_GET_ITEM(sequence, index);
        if (container == nullptr)
        {
            continue;
        }

        if (skip_non_user_top_value && index == 0)
        {
            const int is_user_override = stack_container_value_is_user_override(container, key);
            if (is_user_override < 0)
            {
                Py_DECREF(sequence);
                return nullptr;
            }
            if (is_user_override)
            {
                const int has_value = stack_container_has_property(container, key, "value");
                if (has_value < 0)
                {
                    Py_DECREF(sequence);
                    return nullptr;
                }
                if (has_value)
                {
                    PyObject* value = stack_container_get_property(container, key, "value");
                    Py_DECREF(sequence);
                    return value;
                }
            }
            continue;
        }

        const int has_value = stack_container_has_property(container, key, "value");
        if (has_value < 0)
        {
            Py_DECREF(sequence);
            return nullptr;
        }
        if (has_value)
        {
            PyObject* value = stack_container_get_property(container, key, "value");
            Py_DECREF(sequence);
            return value;
        }
    }

    Py_DECREF(sequence);
    Py_RETURN_NONE;
}

int stack_value_needs_python_fallback(PyObject* stack, PyObject* key, int skip_non_user_top_value = 0)
{
    PyObject* instance_value = raw_non_definition_value(stack, key, skip_non_user_top_value);
    if (instance_value == nullptr)
    {
        return -1;
    }
    if (instance_value != Py_None)
    {
        const int fallback_needed = value_needs_python_fallback(stack, key, instance_value);
        Py_DECREF(instance_value);
        return fallback_needed;
    }
    Py_DECREF(instance_value);

    PyObject* resolve = raw_lookup_stack_property(stack, key, "resolve", 0, 1);
    if (resolve == nullptr)
    {
        return -1;
    }
    const int result = resolve == Py_None ? 0 : PyObject_IsTrue(resolve);
    Py_DECREF(resolve);
    if (result != 0)
    {
        return result;
    }

    PyObject* definition_value = raw_lookup_stack_property(stack, key, "value", skip_non_user_top_value, 1);
    if (definition_value == nullptr)
    {
        return -1;
    }
    const int fallback_needed = value_needs_python_fallback(stack, key, definition_value);
    Py_DECREF(definition_value);
    return fallback_needed;
}

PyObject* get_global_extruder_stack(PyObject* global_stack, long position)
{
    if (!PyObject_HasAttrString(global_stack, "_extruders"))
    {
        Py_RETURN_NONE;
    }

    PyObject* extruders = PyObject_GetAttrString(global_stack, "_extruders");
    PyObject* key = extruders != nullptr ? PyUnicode_FromFormat("%ld", position) : nullptr;
    PyObject* value = key != nullptr && PyDict_Check(extruders) ? PyDict_GetItemWithError(extruders, key) : nullptr;
    if (key == nullptr || (value == nullptr && PyErr_Occurred()))
    {
        Py_XDECREF(key);
        Py_XDECREF(extruders);
        return nullptr;
    }
    if (value != nullptr)
    {
        Py_INCREF(value);
    }
    Py_XDECREF(key);
    Py_XDECREF(extruders);
    if (value != nullptr)
    {
        return value;
    }
    Py_RETURN_NONE;
}

PyObject* get_extruder_stack_next_stack(PyObject* extruder_stack)
{
    if (PyObject_HasAttrString(extruder_stack, "_next_stack"))
    {
        PyObject* next_stack = PyObject_GetAttrString(extruder_stack, "_next_stack");
        if (next_stack != nullptr)
        {
            return next_stack;
        }
        PyErr_Clear();
    }
    return PyObject_CallMethod(extruder_stack, "getNextStack", nullptr);
}

PyObject* lookup_limit_to_extruder_property(PyObject* stack, PyObject* key)
{
    PyObject* limit = inherited_lookup_stack_property(stack, key, "limit_to_extruder");
    if (limit == nullptr || limit == Py_None)
    {
        return limit;
    }

    long parsed = 0;
    if (rounded_long_from_object(limit, parsed) == 0)
    {
        return limit;
    }
    PyErr_Clear();

    if (PyCallable_Check(limit))
    {
        PyObject* evaluated = PyObject_CallFunctionObjArgs(limit, stack, nullptr);
        Py_DECREF(limit);
        return evaluated;
    }

    if (!PyObject_HasAttrString(stack, "getProperty"))
    {
        return limit;
    }

    Py_DECREF(limit);
    return PyObject_CallMethod(stack, "getProperty", "Os", key, "limit_to_extruder");
}

long raw_limit_to_extruder_value(PyObject* stack, PyObject* key, int* has_limit)
{
    *has_limit = 0;
    PyObject* limit = lookup_limit_to_extruder_property(stack, key);
    if (limit == nullptr)
    {
        return 0;
    }
    if (limit == Py_None)
    {
        Py_DECREF(limit);
        return 0;
    }
    long value = 0;
    const int rounded = rounded_long_from_object(limit, value);
    Py_DECREF(limit);
    if (rounded < 0)
    {
        return 0;
    }
    *has_limit = 1;
    return value;
}

PyObject* native_resolve_stack_property(PyObject* stack, PyObject* key, const char* property, int allow_python_fallback = 1,
                                        int depth = 0, int has_original_limit_to_extruder = 0,
                                        long original_limit_to_extruder = -1)
{
    if (depth > 16)
    {
        PyErr_SetString(PyExc_RecursionError, "native settings resolver exceeded stack routing depth");
        return nullptr;
    }
    if (stack == nullptr || stack == Py_None)
    {
        Py_RETURN_NONE;
    }
    if (!PyObject_HasAttrString(stack, "_containers"))
    {
        if (PyObject_HasAttrString(stack, "getProperty"))
        {
            return PyObject_CallMethod(stack, "getProperty", "Os", key, property);
        }
        Py_RETURN_NONE;
    }

    const int is_global_stack = stack_is_global_stack(stack);
    const int is_per_object_stack = !is_global_stack && stack_is_per_object_stack(stack);
    const int is_extruder_stack = !is_global_stack && !is_per_object_stack && stack_is_extruder_stack(stack);
    const bool property_is_value = std::strcmp(property, "value") == 0;
    const int skip_non_user_top_value = is_per_object_stack && property_is_value ? 1 : 0;

    if (is_extruder_stack)
    {
        PyObject* settable = inherited_lookup_stack_property(stack, key, "settable_per_extruder");
        if (settable == nullptr)
        {
            return nullptr;
        }
        const int is_settable = settable == Py_None ? 0 : as_bool(settable);
        Py_DECREF(settable);
        if (is_settable < 0)
        {
            return nullptr;
        }
        if (!is_settable)
        {
            PyObject* next_stack = get_extruder_stack_next_stack(stack);
            if (next_stack == nullptr)
            {
                return nullptr;
            }
            PyObject* result = native_resolve_stack_property(next_stack, key, property, allow_python_fallback, depth + 1,
                                                             has_original_limit_to_extruder,
                                                             original_limit_to_extruder);
            Py_DECREF(next_stack);
            return result;
        }

        int has_limit = 0;
        const long limit = raw_limit_to_extruder_value(stack, key, &has_limit);
        if (has_limit && limit >= 0)
        {
            PyObject* position_value = PyObject_CallMethod(stack, "getMetaDataEntry", "ss", "position", "-1");
            PyObject* position_number = position_value != nullptr ? PyNumber_Long(position_value) : nullptr;
            const long position = position_number != nullptr ? PyLong_AsLong(position_number) : -1;
            Py_XDECREF(position_value);
            Py_XDECREF(position_number);
            if (PyErr_Occurred())
            {
                return nullptr;
            }
            if (position != limit)
            {
                PyObject* next_stack = get_extruder_stack_next_stack(stack);
                if (next_stack == nullptr)
                {
                    return nullptr;
                }
                PyObject* target_stack = next_stack != Py_None ? get_global_extruder_stack(next_stack, limit) : Py_NewRef(Py_None);
                Py_DECREF(next_stack);
                if (target_stack == nullptr)
                {
                    return nullptr;
                }
                if (target_stack == Py_None)
                {
                    Py_DECREF(target_stack);
                }
                else
                {
                    PyObject* result = native_resolve_stack_property(target_stack, key, property, allow_python_fallback, depth + 1,
                                                                     has_original_limit_to_extruder,
                                                                     original_limit_to_extruder);
                    Py_DECREF(target_stack);
                    return result;
                }
            }
        }
    }
    else if (is_global_stack)
    {
        int has_limit = 0;
        const long limit = raw_limit_to_extruder_value(stack, key, &has_limit);
        if (has_limit && limit >= 0)
        {
            PyObject* settable = inherited_lookup_stack_property(stack, key, "settable_per_extruder");
            if (settable == nullptr)
            {
                return nullptr;
            }
            const int is_settable = settable == Py_None ? 0 : as_bool(settable);
            Py_DECREF(settable);
            if (is_settable < 0)
            {
                return nullptr;
            }
            if (is_settable)
            {
                PyObject* target_stack = get_global_extruder_stack(stack, limit);
                if (target_stack == nullptr)
                {
                    return nullptr;
                }
                if (target_stack == Py_None)
                {
                    Py_DECREF(target_stack);
                }
                else
                {
                    PyObject* result = native_resolve_stack_property(target_stack, key, property, allow_python_fallback, depth + 1,
                                                                     has_original_limit_to_extruder,
                                                                     original_limit_to_extruder);
                    Py_DECREF(target_stack);
                    return result;
                }
            }
        }
    }
    else if (is_per_object_stack)
    {
        int has_limit = 0;
        const long limit = raw_limit_to_extruder_value(stack, key, &has_limit);
        long effective_limit = limit;
        if (has_limit && limit == -1 && has_original_limit_to_extruder)
        {
            effective_limit = original_limit_to_extruder;
        }
        if (has_limit && effective_limit >= 0)
        {
            PyObject* settable = inherited_lookup_stack_property(stack, key, "settable_per_extruder");
            if (settable == nullptr)
            {
                return nullptr;
            }
            const int is_settable = settable == Py_None ? 0 : as_bool(settable);
            Py_DECREF(settable);
            if (is_settable < 0)
            {
                return nullptr;
            }
            if (is_settable)
            {
                PyObject* application_type = import_attr("UM.Application", "Application");
                PyObject* application = application_type != nullptr ? PyObject_CallMethod(application_type, "getInstance", nullptr) : nullptr;
                PyObject* global_stack = application != nullptr ? PyObject_CallMethod(application, "getGlobalContainerStack", nullptr) : nullptr;
                Py_XDECREF(application_type);
                Py_XDECREF(application);
                if (global_stack == nullptr)
                {
                    return nullptr;
                }
                PyObject* target_stack = get_global_extruder_stack(global_stack, effective_limit);
                Py_DECREF(global_stack);
                if (target_stack == nullptr)
                {
                    return nullptr;
                }
                const int route_has_original_limit = 1;
                const long route_original_limit = has_original_limit_to_extruder ? original_limit_to_extruder : effective_limit;
                if (target_stack == Py_None)
                {
                    Py_DECREF(target_stack);
                }
                else
                {
                    PyObject* result = native_resolve_stack_property(target_stack, key, property, allow_python_fallback, depth + 1,
                                                                     route_has_original_limit, route_original_limit);
                    Py_DECREF(target_stack);
                    return result;
                }
            }
        }
    }

    if (property_is_value && allow_python_fallback)
    {
        const int needs_python_fallback = stack_value_needs_python_fallback(stack, key, skip_non_user_top_value);
        if (needs_python_fallback < 0)
        {
            return nullptr;
        }
        if (needs_python_fallback)
        {
            return PyObject_CallMethod(stack, "getProperty", "Os", key, property);
        }
    }

    return raw_lookup_stack_property(stack, key, property, skip_non_user_top_value);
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

    if (PyObject_HasAttrString(stacks, "_containers"))
    {
        PyObject* key_object = PyUnicode_FromString(key);
        if (key_object == nullptr)
        {
            return nullptr;
        }
        PyObject* result = native_resolve_stack_property(stacks, key_object, property);
        Py_DECREF(key_object);
        return result;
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
    PyObject* number = PyUnicode_Check(object) ? PyFloat_FromString(object) : PyNumber_Float(object);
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
        PyObject* limit = lookup_limit_to_extruder_property(stack, key);
        if (limit == nullptr)
        {
            Py_DECREF(key_sequence);
            return nullptr;
        }
        if (limit == Py_None)
        {
            Py_DECREF(limit);
            continue;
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

int add_setting_relations(PyObject* relations_set, PyObject* relations, PyObject* requires_target_type,
                          PyObject* inherited_limits = nullptr, int has_original_limit = 0, long original_limit = -1)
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
        if (add_key_result >= 0 && inherited_limits != nullptr && has_original_limit)
        {
            PyObject* existing_limit = PyDict_GetItemWithError(inherited_limits, target_key);
            if (existing_limit == nullptr && PyErr_Occurred())
            {
                Py_DECREF(target_key);
                Py_DECREF(target_relations);
                Py_DECREF(sequence);
                return -1;
            }
            if (existing_limit == nullptr)
            {
                PyObject* original_limit_value = PyLong_FromLong(original_limit);
                const int set_limit_result = original_limit_value != nullptr ? PyDict_SetItem(inherited_limits, target_key, original_limit_value) : -1;
                Py_XDECREF(original_limit_value);
                if (set_limit_result < 0)
                {
                    Py_DECREF(target_key);
                    Py_DECREF(target_relations);
                    Py_DECREF(sequence);
                    return -1;
                }
            }
            else if (existing_limit != Py_None)
            {
                const long existing_limit_value = PyLong_AsLong(existing_limit);
                if (PyErr_Occurred())
                {
                    Py_DECREF(target_key);
                    Py_DECREF(target_relations);
                    Py_DECREF(sequence);
                    return -1;
                }
                if (existing_limit_value != original_limit && PyDict_SetItem(inherited_limits, target_key, Py_None) < 0)
                {
                    Py_DECREF(target_key);
                    Py_DECREF(target_relations);
                    Py_DECREF(sequence);
                    return -1;
                }
            }
        }
        Py_DECREF(target_key);
        if (add_key_result < 0 ||
            add_setting_relations(relations_set, target_relations, requires_target_type, inherited_limits, has_original_limit, original_limit) < 0)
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
    PyObject* original_changed_keys = changed_keys_source != nullptr ? PySet_New(changed_keys_source) : nullptr;
    PyObject* inherited_limits = changed_keys != nullptr ? PyDict_New() : nullptr;
    if (changed_keys_source == nullptr || changed_keys == nullptr || original_changed_keys == nullptr || inherited_limits == nullptr)
    {
        Py_XDECREF(changed_keys_source);
        Py_XDECREF(changed_keys);
        Py_XDECREF(original_changed_keys);
        Py_XDECREF(inherited_limits);
        Py_XDECREF(top);
        Py_DECREF(stack);
        return nullptr;
    }

    PyObject* source_iterator = PyObject_GetIter(changed_keys_source);
    Py_DECREF(changed_keys_source);
    if (source_iterator == nullptr)
    {
        Py_DECREF(changed_keys);
        Py_DECREF(original_changed_keys);
        Py_DECREF(inherited_limits);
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
        PyObject* limit = lookup_limit_to_extruder_property(stack, key);
        long original_limit = -1;
        int has_original_limit = 0;
        if (limit == nullptr)
        {
            Py_XDECREF(relations);
            Py_DECREF(source_iterator);
            Py_DECREF(changed_keys);
            Py_DECREF(original_changed_keys);
            Py_DECREF(inherited_limits);
            Py_DECREF(top);
            Py_DECREF(stack);
            return nullptr;
        }
        if (limit != Py_None)
        {
            const int rounded = rounded_long_from_object(limit, original_limit);
            if (rounded < 0)
            {
                Py_DECREF(limit);
                Py_XDECREF(relations);
                Py_DECREF(source_iterator);
                Py_DECREF(changed_keys);
                Py_DECREF(original_changed_keys);
                Py_DECREF(inherited_limits);
                Py_DECREF(top);
                Py_DECREF(stack);
                return nullptr;
            }
            has_original_limit = rounded == 0 && original_limit >= 0;
        }
        Py_DECREF(limit);
        if (relations == nullptr ||
            add_setting_relations(changed_keys, relations, requires_target_type, inherited_limits, has_original_limit, original_limit) < 0)
        {
            Py_XDECREF(relations);
            Py_DECREF(source_iterator);
            Py_DECREF(changed_keys);
            Py_DECREF(original_changed_keys);
            Py_DECREF(inherited_limits);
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
        Py_DECREF(original_changed_keys);
        Py_DECREF(inherited_limits);
        Py_DECREF(stack);
        return nullptr;
    }

    PyObject* extruder_key = PyUnicode_FromString("extruder_nr");
    if (extruder_key == nullptr || PySet_Add(changed_keys, extruder_key) < 0)
    {
        Py_XDECREF(extruder_key);
        Py_DECREF(changed_keys);
        Py_DECREF(original_changed_keys);
        Py_DECREF(inherited_limits);
        Py_DECREF(stack);
        return nullptr;
    }
    Py_DECREF(extruder_key);

    PyObject* changed_iterator = PyObject_GetIter(changed_keys);
    if (changed_iterator == nullptr)
    {
        Py_DECREF(changed_keys);
        Py_DECREF(original_changed_keys);
        Py_DECREF(inherited_limits);
        Py_DECREF(stack);
        return nullptr;
    }
    while ((key = PyIter_Next(changed_iterator)) != nullptr)
    {
        PyObject* limit = lookup_limit_to_extruder_property(stack, key);
        long extruder = 0;
        int rounded = -1;
        if (limit == Py_None)
        {
            rounded = 1;
        }
        else if (limit != nullptr)
        {
            rounded = rounded_long_from_object(limit, extruder);
        }
        Py_XDECREF(limit);
        if (rounded < 0)
        {
            Py_DECREF(key);
            Py_DECREF(changed_iterator);
            Py_DECREF(changed_keys);
            Py_DECREF(original_changed_keys);
            Py_DECREF(inherited_limits);
            Py_DECREF(stack);
            return nullptr;
        }
        int has_original_limit = rounded == 0 && extruder >= 0 ? 1 : 0;
        const int is_original_changed_key = PySet_Contains(original_changed_keys, key);
        if (is_original_changed_key < 0)
        {
            Py_DECREF(key);
            Py_DECREF(changed_iterator);
            Py_DECREF(changed_keys);
            Py_DECREF(original_changed_keys);
            Py_DECREF(inherited_limits);
            Py_DECREF(stack);
            return nullptr;
        }
        if (!has_original_limit && !is_original_changed_key)
        {
            PyObject* inherited_limit = PyDict_GetItemWithError(inherited_limits, key);
            if (inherited_limit == nullptr && PyErr_Occurred())
            {
                Py_DECREF(key);
                Py_DECREF(changed_iterator);
                Py_DECREF(changed_keys);
                Py_DECREF(original_changed_keys);
                Py_DECREF(inherited_limits);
                Py_DECREF(stack);
                return nullptr;
            }
            if (inherited_limit != nullptr && inherited_limit != Py_None)
            {
                extruder = PyLong_AsLong(inherited_limit);
                if (PyErr_Occurred())
                {
                    Py_DECREF(key);
                    Py_DECREF(changed_iterator);
                    Py_DECREF(changed_keys);
                    Py_DECREF(original_changed_keys);
                    Py_DECREF(inherited_limits);
                    Py_DECREF(stack);
                    return nullptr;
                }
                has_original_limit = 1;
            }
        }
        PyObject* value = native_resolve_stack_property(stack, key, "value", 1, 0, has_original_limit, extruder);
        if (value == nullptr)
        {
            Py_DECREF(key);
            Py_DECREF(changed_iterator);
            Py_DECREF(changed_keys);
            Py_DECREF(original_changed_keys);
            Py_DECREF(inherited_limits);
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
            Py_DECREF(original_changed_keys);
            Py_DECREF(inherited_limits);
            Py_DECREF(stack);
            return nullptr;
        }
    }
    Py_DECREF(changed_iterator);
    Py_DECREF(changed_keys);
    Py_DECREF(original_changed_keys);
    Py_DECREF(inherited_limits);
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

const std::map<std::string, std::vector<const char*>> MESHGROUP_EXTRUDER_SETTINGS = {
    {"wall_extruder_nr", {"wall_0_extruder_nr", "wall_x_extruder_nr"}},
    {"wall_0_extruder_nr", {"wall_0_extruder_nr"}},
    {"wall_x_extruder_nr", {"wall_x_extruder_nr"}},
    {"top_bottom_extruder_nr", {"top_bottom_extruder_nr", "roofing_extruder_nr", "flooring_extruder_nr"}},
    {"roofing_extruder_nr", {"roofing_extruder_nr"}},
    {"flooring_extruder_nr", {"flooring_extruder_nr"}},
    {"infill_extruder_nr", {"infill_extruder_nr"}},
    {"support_extruder_nr", {"support_infill_extruder_nr", "support_extruder_nr_layer_0", "support_interface_extruder_nr",
                             "support_roof_extruder_nr", "support_bottom_extruder_nr"}},
    {"support_infill_extruder_nr", {"support_infill_extruder_nr"}},
    {"support_extruder_nr_layer_0", {"support_extruder_nr_layer_0"}},
    {"support_interface_extruder_nr", {"support_interface_extruder_nr", "support_roof_extruder_nr", "support_bottom_extruder_nr"}},
    {"support_roof_extruder_nr", {"support_roof_extruder_nr"}},
    {"support_bottom_extruder_nr", {"support_bottom_extruder_nr"}},
    {"adhesion_extruder_nr", {"skirt_brim_extruder_nr", "raft_base_extruder_nr", "raft_interface_extruder_nr", "raft_surface_extruder_nr"}},
    {"skirt_brim_extruder_nr", {"skirt_brim_extruder_nr"}},
    {"raft_base_extruder_nr", {"raft_base_extruder_nr"}},
    {"raft_interface_extruder_nr", {"raft_interface_extruder_nr"}},
    {"raft_surface_extruder_nr", {"raft_surface_extruder_nr"}},
};

PyObject* get_mesh_group_parent(PyObject* node)
{
    PyObject* parent = call_node_method(node, "getParent");
    if (parent == nullptr)
    {
        return nullptr;
    }
    if (parent == Py_None)
    {
        return parent;
    }

    PyObject* parent_is_group = call_node_decoration(parent, "isGroup");
    const int parent_is_group_value = parent_is_group != nullptr ? as_bool(parent_is_group) : -1;
    Py_XDECREF(parent_is_group);
    if (parent_is_group_value < 0)
    {
        Py_DECREF(parent);
        return nullptr;
    }
    if (!parent_is_group_value)
    {
        Py_DECREF(parent);
        Py_RETURN_NONE;
    }
    return parent;
}

int check_slice_mesh_group_extruders(PyObject* group, const std::map<long, int>& extruders_enabled,
                                     const std::map<long, long>& extruder_indices, std::vector<long>& disabled_extruders)
{
    PyObject* group_sequence = PySequence_Fast(group, "object group must be a sequence");
    if (group_sequence == nullptr)
    {
        return -1;
    }
    if (PySequence_Fast_GET_SIZE(group_sequence) == 0)
    {
        Py_DECREF(group_sequence);
        return 0;
    }

    PyObject* parent = get_mesh_group_parent(PySequence_Fast_GET_ITEM(group_sequence, 0));
    if (parent == nullptr)
    {
        Py_DECREF(group_sequence);
        return -1;
    }
    if (parent == Py_None)
    {
        Py_DECREF(parent);
        Py_DECREF(group_sequence);
        return 0;
    }

    PyObject* stack = call_node_decoration(parent, "getStack");
    if (stack == nullptr)
    {
        Py_DECREF(parent);
        Py_DECREF(group_sequence);
        return -1;
    }

    PyObject* top_of_stack = PyObject_CallMethod(stack, "getTop", nullptr);
    PyObject* changed_keys = top_of_stack != nullptr ? PyObject_CallMethod(top_of_stack, "getAllKeys", nullptr) : nullptr;
    Py_XDECREF(top_of_stack);
    PyObject* changed_keys_sequence = changed_keys != nullptr ? PySequence_Fast(changed_keys, "changed setting keys must be a sequence") : nullptr;
    Py_XDECREF(changed_keys);
    if (changed_keys_sequence == nullptr)
    {
        Py_DECREF(stack);
        Py_DECREF(parent);
        Py_DECREF(group_sequence);
        return -1;
    }

    int has_disabled_extruder = 0;
    const Py_ssize_t changed_key_count = PySequence_Fast_GET_SIZE(changed_keys_sequence);
    for (Py_ssize_t index = 0; index < changed_key_count; ++index)
    {
        PyObject* changed_key = PySequence_Fast_GET_ITEM(changed_keys_sequence, index);
        const char* changed_key_name = PyUnicode_AsUTF8(changed_key);
        if (changed_key_name == nullptr)
        {
            Py_DECREF(changed_keys_sequence);
            Py_DECREF(stack);
            Py_DECREF(parent);
            Py_DECREF(group_sequence);
            return -1;
        }

        const auto features_iterator = MESHGROUP_EXTRUDER_SETTINGS.find(changed_key_name);
        if (features_iterator == MESHGROUP_EXTRUDER_SETTINGS.end())
        {
            continue;
        }

        for (const char* feature_name : features_iterator->second)
        {
            PyObject* value = PyObject_CallMethod(stack, "getProperty", "ss", feature_name, "value");
            if (value == nullptr)
            {
                Py_DECREF(changed_keys_sequence);
                Py_DECREF(stack);
                Py_DECREF(parent);
                Py_DECREF(group_sequence);
                return -1;
            }
            if (value == Py_None)
            {
                Py_DECREF(value);
                continue;
            }

            long used_extruder = 0;
            const int rounded = rounded_long_from_object(value, used_extruder);
            Py_DECREF(value);
            if (rounded != 0)
            {
                Py_DECREF(changed_keys_sequence);
                Py_DECREF(stack);
                Py_DECREF(parent);
                Py_DECREF(group_sequence);
                return -1;
            }

            const auto enabled_iterator = extruders_enabled.find(used_extruder);
            if (enabled_iterator == extruders_enabled.end() || enabled_iterator->second)
            {
                continue;
            }

            const auto index_iterator = extruder_indices.find(used_extruder);
            record_disabled_extruder(disabled_extruders,
                                     index_iterator != extruder_indices.end() ? index_iterator->second : used_extruder);
            has_disabled_extruder = 1;
        }
    }

    Py_DECREF(changed_keys_sequence);
    Py_DECREF(stack);
    Py_DECREF(parent);
    Py_DECREF(group_sequence);
    return has_disabled_extruder;
}

int check_slice_node_extruders(PyObject* node, const std::map<long, int>& extruders_enabled,
                               const std::map<long, long>& extruder_indices, std::vector<long>& disabled_extruders)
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

    const Py_ssize_t used_count = PySequence_Fast_GET_SIZE(used_extruders);
    int has_disabled_extruder = 0;
    for (Py_ssize_t index = 0; index < used_count; ++index)
    {
        PyObject* used_object = PySequence_Fast_GET_ITEM(used_extruders, index);
        long used_extruder = 0;
        if (rounded_long_from_object(used_object, used_extruder) != 0)
        {
            Py_DECREF(used_extruders);
            return -1;
        }
        const auto enabled_iterator = extruders_enabled.find(used_extruder);
        if (enabled_iterator == extruders_enabled.end())
        {
            continue;
        }
        if (!enabled_iterator->second)
        {
            const auto index_iterator = extruder_indices.find(used_extruder);
            record_disabled_extruder(disabled_extruders,
                                     index_iterator != extruder_indices.end() ? index_iterator->second : used_extruder);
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

    std::map<long, int> extruders_enabled;
    std::map<long, long> extruder_indices;
    const Py_ssize_t extruder_count = PySequence_Fast_GET_SIZE(extruders_sequence);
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
        long extruder_position = static_cast<long>(index);
        if (extruders_from_global_stack)
        {
            PyObject* position_value = PyObject_CallMethod(extruder, "getMetaDataEntry", "ss", "position", "0");
            if (position_value == nullptr)
            {
                if (!PyErr_ExceptionMatches(PyExc_AttributeError))
                {
                    Py_DECREF(extruders_sequence);
                    Py_DECREF(groups_sequence);
                    return nullptr;
                }
                PyErr_Clear();
            }
            else
            {
                if (position_value != Py_None && rounded_long_from_object(position_value, extruder_position) != 0)
                {
                    Py_DECREF(position_value);
                    Py_DECREF(extruders_sequence);
                    Py_DECREF(groups_sequence);
                    return nullptr;
                }
                Py_DECREF(position_value);
            }
        }
        extruders_enabled[extruder_position] = enabled;
        extruder_indices[extruder_position] = static_cast<long>(index);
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
            const int node_has_disabled_extruder = check_slice_node_extruders(node, extruders_enabled, extruder_indices, disabled_extruders);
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
        const int group_has_disabled_extruder = check_slice_mesh_group_extruders(group, extruders_enabled, extruder_indices, disabled_extruders);
        if (group_has_disabled_extruder < 0)
        {
            Py_DECREF(group_sequence);
            Py_DECREF(filtered_groups);
            Py_DECREF(groups_sequence);
            return nullptr;
        }
        if (group_has_disabled_extruder)
        {
            skip_group = 1;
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

int append_grouped_object_node(PyObject* grouped_nodes, PyObject* group_order, PyObject* group_key, PyObject* node)
{
    PyObject* group = PyDict_GetItemWithError(grouped_nodes, group_key);
    if (group == nullptr)
    {
        if (PyErr_Occurred())
        {
            return -1;
        }

        group = PyList_New(0);
        if (group == nullptr)
        {
            return -1;
        }
        if (PyDict_SetItem(grouped_nodes, group_key, group) < 0 ||
            PyList_Append(group_order, group_key) < 0 ||
            PyList_Append(group, node) < 0)
        {
            Py_DECREF(group);
            return -1;
        }
        Py_DECREF(group);
        return 0;
    }

    return PyList_Append(group, node);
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

    NativeSceneRegistryState* scene_registry = nullptr;
    bool have_scene_registry = false;
    if (PyObject_HasAttrString(root, "_scene"))
    {
        PyObject* scene = PyObject_GetAttrString(root, "_scene");
        if (scene != nullptr)
        {
            have_scene_registry = sync_scene_registry(scene, &scene_registry, SCENE_REGISTRY_SYNC_MESH_METADATA) == 0;
            if (!have_scene_registry)
            {
                PyErr_Clear();
            }
            Py_DECREF(scene);
        }
        else
        {
            PyErr_Clear();
        }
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
        if (have_scene_registry)
        {
            for (const std::uint64_t handle : scene_registry->traversal_handles)
            {
                auto node_entry = scene_registry->nodes.find(handle);
                if (node_entry == scene_registry->nodes.end())
                {
                    continue;
                }
                const NativeSceneNodeState& node_state = node_entry->second;
                if (!node_state.is_non_printing)
                {
                    continue;
                }
                const int matches_build_plate = node_state_matches_build_plate(node_state, build_plate, false);
                if (matches_build_plate < 0)
                {
                    Py_DECREF(modifier_mesh_nodes);
                    Py_DECREF(object_groups);
                    return nullptr;
                }
                if (matches_build_plate && node_state.node != nullptr &&
                    PyList_Append(modifier_mesh_nodes, node_state.node) < 0)
                {
                    Py_DECREF(modifier_mesh_nodes);
                    Py_DECREF(object_groups);
                    return nullptr;
                }
            }
            if (PyErr_Occurred())
            {
                Py_DECREF(modifier_mesh_nodes);
                Py_DECREF(object_groups);
                return nullptr;
            }
        }
        else
        {
            PyObject* depth_iterator = call_iterator_class(depth_first_iterator_class, root);
            if (depth_iterator == nullptr)
            {
                Py_DECREF(modifier_mesh_nodes);
                Py_DECREF(object_groups);
                return nullptr;
            }
            PyObject* modifier_node = nullptr;
            while ((modifier_node = PyIter_Next(depth_iterator)) != nullptr)
            {
                PyObject* non_printing = call_node_decoration(modifier_node, "isNonPrintingMesh");
                if (non_printing == nullptr)
                {
                    Py_DECREF(modifier_node);
                    Py_DECREF(depth_iterator);
                    Py_DECREF(modifier_mesh_nodes);
                    Py_DECREF(object_groups);
                    return nullptr;
                }
                const int non_printing_value = as_bool(non_printing);
                Py_DECREF(non_printing);
                const int plate_matches = non_printing_value >= 0 ? node_build_plate_matches(modifier_node, build_plate, false) : -1;
                if (non_printing_value < 0 || plate_matches < 0)
                {
                    Py_DECREF(modifier_node);
                    Py_DECREF(depth_iterator);
                    Py_DECREF(modifier_mesh_nodes);
                    Py_DECREF(object_groups);
                    return nullptr;
                }
                if (non_printing_value && plate_matches && PyList_Append(modifier_mesh_nodes, modifier_node) < 0)
                {
                    Py_DECREF(modifier_node);
                    Py_DECREF(depth_iterator);
                    Py_DECREF(modifier_mesh_nodes);
                    Py_DECREF(object_groups);
                    return nullptr;
                }
                Py_DECREF(modifier_node);
            }
            Py_DECREF(depth_iterator);
            if (PyErr_Occurred())
            {
                Py_DECREF(modifier_mesh_nodes);
                Py_DECREF(object_groups);
                return nullptr;
            }
        }

        PyObject* one_iterator = call_iterator_class(one_at_a_time_iterator_class, root);
        if (one_iterator == nullptr)
        {
            Py_DECREF(modifier_mesh_nodes);
            Py_DECREF(object_groups);
            return nullptr;
        }
        PyObject* node = nullptr;
        while ((node = PyIter_Next(one_iterator)) != nullptr)
        {
            NativeSceneNodeState* node_state = have_scene_registry ? find_scene_node_state(scene_registry, node) : nullptr;
            const int plate_matches = have_scene_registry
                ? (node_state != nullptr ? node_state_matches_build_plate(*node_state, build_plate, true) : -1)
                : node_build_plate_matches(node, build_plate, true);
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
            if (group == nullptr)
            {
                Py_DECREF(node);
                Py_DECREF(one_iterator);
                Py_DECREF(modifier_mesh_nodes);
                Py_DECREF(object_groups);
                return nullptr;
            }

            if (have_scene_registry)
            {
                if (append_registry_descendant_mesh_nodes(scene_registry, *node_state, group) != 0)
                {
                    Py_DECREF(group);
                    Py_DECREF(node);
                    Py_DECREF(one_iterator);
                    Py_DECREF(modifier_mesh_nodes);
                    Py_DECREF(object_groups);
                    return nullptr;
                }
            }
            else
            {
                PyObject* children = call_node_method(node, "getAllChildren");
                PyObject* children_sequence = children != nullptr ? PySequence_Fast(children, "children must be a sequence") : nullptr;
                Py_XDECREF(children);
                if (children_sequence == nullptr)
                {
                    Py_DECREF(group);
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
            }
            const int append_self = have_scene_registry ? node_state_has_printable_mesh(scene_registry, *node_state) : append_node_if_mesh(group, node);
            if (append_self < 0 || (have_scene_registry && append_self && PyList_Append(group, node) < 0))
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

    PyObject* grouped_nodes = PyDict_New();
    PyObject* group_order = PyList_New(0);
    PyObject* groups_with_printing_mesh = PyDict_New();
    if (grouped_nodes == nullptr || group_order == nullptr || groups_with_printing_mesh == nullptr)
    {
        Py_XDECREF(grouped_nodes);
        Py_XDECREF(group_order);
        Py_XDECREF(groups_with_printing_mesh);
        Py_DECREF(object_groups);
        return nullptr;
    }

    int has_printing_mesh = 0;
    if (have_scene_registry)
    {
        for (const std::uint64_t handle : scene_registry->traversal_handles)
        {
            auto node_entry = scene_registry->nodes.find(handle);
            if (node_entry == scene_registry->nodes.end())
            {
                continue;
            }
            NativeSceneNodeState& node_state = node_entry->second;
            const int matches_build_plate = node_state_matches_build_plate(node_state, build_plate, false);
            if (matches_build_plate < 0)
            {
                Py_DECREF(grouped_nodes);
                Py_DECREF(group_order);
                Py_DECREF(groups_with_printing_mesh);
                Py_DECREF(object_groups);
                return nullptr;
            }
            if (!node_state.is_sliceable || !matches_build_plate)
            {
                continue;
            }
            const int has_printable_mesh = node_state_has_printable_mesh(scene_registry, node_state);
            if (has_printable_mesh < 0)
            {
                Py_DECREF(grouped_nodes);
                Py_DECREF(group_order);
                Py_DECREF(groups_with_printing_mesh);
                Py_DECREF(object_groups);
                return nullptr;
            }
            if (!has_printable_mesh)
            {
                continue;
            }
            if (node_state.outside_build_area && !node_state.is_non_printing)
            {
                continue;
            }
            PyObject* group_key = Py_None;
            if (node_state.parent_handle != 0)
            {
                auto parent_entry = scene_registry->nodes.find(node_state.parent_handle);
                if (parent_entry != scene_registry->nodes.end() && parent_entry->second.is_group && parent_entry->second.node != nullptr)
                {
                    group_key = parent_entry->second.node;
                }
            }
            if (node_state.node != nullptr && append_grouped_object_node(grouped_nodes, group_order, group_key, node_state.node) < 0)
            {
                Py_DECREF(grouped_nodes);
                Py_DECREF(group_order);
                Py_DECREF(groups_with_printing_mesh);
                Py_DECREF(object_groups);
                return nullptr;
            }
            if (!node_state.is_non_printing)
            {
                if (PyDict_SetItem(groups_with_printing_mesh, group_key, Py_True) < 0)
                {
                    Py_DECREF(grouped_nodes);
                    Py_DECREF(group_order);
                    Py_DECREF(groups_with_printing_mesh);
                    Py_DECREF(object_groups);
                    return nullptr;
                }
                has_printing_mesh = 1;
            }
        }
        if (PyErr_Occurred())
        {
            Py_DECREF(grouped_nodes);
            Py_DECREF(group_order);
            Py_DECREF(groups_with_printing_mesh);
            Py_DECREF(object_groups);
            return nullptr;
        }
    }
    else
    {
        PyObject* depth_iterator = call_iterator_class(depth_first_iterator_class, root);
        if (depth_iterator == nullptr)
        {
            Py_DECREF(grouped_nodes);
            Py_DECREF(group_order);
            Py_DECREF(groups_with_printing_mesh);
            Py_DECREF(object_groups);
            return nullptr;
        }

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
                Py_DECREF(grouped_nodes);
                Py_DECREF(group_order);
                Py_DECREF(groups_with_printing_mesh);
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
                Py_DECREF(grouped_nodes);
                Py_DECREF(group_order);
                Py_DECREF(groups_with_printing_mesh);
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
                Py_DECREF(grouped_nodes);
                Py_DECREF(group_order);
                Py_DECREF(groups_with_printing_mesh);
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
                    Py_DECREF(grouped_nodes);
                    Py_DECREF(group_order);
                    Py_DECREF(groups_with_printing_mesh);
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
                Py_DECREF(grouped_nodes);
                Py_DECREF(group_order);
                Py_DECREF(groups_with_printing_mesh);
                Py_DECREF(object_groups);
                return nullptr;
            }
            if (outside_value && !non_printing_value)
            {
                Py_DECREF(node);
                continue;
            }

            PyObject* parent = get_mesh_group_parent(node);
            if (parent == nullptr)
            {
                Py_DECREF(node);
                Py_DECREF(depth_iterator);
                Py_DECREF(grouped_nodes);
                Py_DECREF(group_order);
                Py_DECREF(groups_with_printing_mesh);
                Py_DECREF(object_groups);
                return nullptr;
            }
            PyObject* group_key = parent == Py_None ? Py_None : parent;
            const int append_result = append_grouped_object_node(grouped_nodes, group_order, group_key, node);
            if (append_result < 0)
            {
                Py_DECREF(parent);
                Py_DECREF(node);
                Py_DECREF(depth_iterator);
                Py_DECREF(grouped_nodes);
                Py_DECREF(group_order);
                Py_DECREF(groups_with_printing_mesh);
                Py_DECREF(object_groups);
                return nullptr;
            }
            if (!non_printing_value)
            {
                if (PyDict_SetItem(groups_with_printing_mesh, group_key, Py_True) < 0)
                {
                    Py_DECREF(parent);
                    Py_DECREF(node);
                    Py_DECREF(depth_iterator);
                    Py_DECREF(grouped_nodes);
                    Py_DECREF(group_order);
                    Py_DECREF(groups_with_printing_mesh);
                    Py_DECREF(object_groups);
                    return nullptr;
                }
                has_printing_mesh = 1;
            }
            Py_DECREF(parent);
            Py_DECREF(node);
        }
        Py_DECREF(depth_iterator);
        if (PyErr_Occurred())
        {
            Py_DECREF(grouped_nodes);
            Py_DECREF(group_order);
            Py_DECREF(groups_with_printing_mesh);
            Py_DECREF(object_groups);
            return nullptr;
        }
    }
    if (has_printing_mesh)
    {
        const Py_ssize_t group_count = PyList_GET_SIZE(group_order);
        for (Py_ssize_t index = 0; index < group_count; ++index)
        {
            PyObject* group_key = PyList_GET_ITEM(group_order, index);
            PyObject* group = PyDict_GetItemWithError(grouped_nodes, group_key);
            if (group == nullptr)
            {
                if (!PyErr_Occurred())
                {
                    PyErr_SetString(PyExc_KeyError, "missing grouped nodes entry");
                }
                Py_DECREF(grouped_nodes);
                Py_DECREF(group_order);
                Py_DECREF(groups_with_printing_mesh);
                Py_DECREF(object_groups);
                return nullptr;
            }
            const int group_has_printing_mesh = PyDict_Contains(groups_with_printing_mesh, group_key);
            if (group_has_printing_mesh < 0)
            {
                Py_DECREF(grouped_nodes);
                Py_DECREF(group_order);
                Py_DECREF(groups_with_printing_mesh);
                Py_DECREF(object_groups);
                return nullptr;
            }
            if (!group_has_printing_mesh)
            {
                continue;
            }
            if (PyList_GET_SIZE(group) > 0 && PyList_Append(object_groups, group) < 0)
            {
                Py_DECREF(grouped_nodes);
                Py_DECREF(group_order);
                Py_DECREF(groups_with_printing_mesh);
                Py_DECREF(object_groups);
                return nullptr;
            }
        }
    }
    Py_DECREF(grouped_nodes);
    Py_DECREF(group_order);
    Py_DECREF(groups_with_printing_mesh);
    if (PyErr_Occurred())
    {
        Py_DECREF(object_groups);
        return nullptr;
    }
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
            PyObject* parent = get_mesh_group_parent(PySequence_Fast_GET_ITEM(group_sequence, 0));
            if (parent == nullptr)
            {
                Py_DECREF(group_message);
                Py_DECREF(group_sequence);
                Py_DECREF(groups_sequence);
                return nullptr;
            }
            if (parent != Py_None)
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
        PyObject* value = native_resolve_stack_property(stack, key, "value");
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

    PyObject* extruder_list = PyObject_GetAttrString(global_stack, "extruderList");
    PyObject* sequence = extruder_list != nullptr ? PySequence_Fast(extruder_list, "extruderList must be a sequence") : nullptr;
    Py_XDECREF(extruder_list);
    if (sequence == nullptr)
    {
        PyErr_Clear();
        sequence = PySequence_Fast(active_extruder_stacks, "active extruder stacks must be a sequence");
    }
    if (sequence == nullptr)
    {
        Py_DECREF(result);
        return nullptr;
    }
    const Py_ssize_t count = PySequence_Fast_GET_SIZE(sequence);
    for (Py_ssize_t index = 0; index < count; ++index)
    {
        PyObject* extruder_stack = PySequence_Fast_GET_ITEM(sequence, index);
        PyObject* extruder_key = PyUnicode_FromString("extruder_nr");
        PyObject* extruder_nr = extruder_key != nullptr ? raw_lookup_stack_property(extruder_stack, extruder_key, "value") : nullptr;
        Py_XDECREF(extruder_key);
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

