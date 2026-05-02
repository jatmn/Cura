std::string join_labels(const std::set<std::string>& labels)
{
    std::ostringstream output;
    bool first = true;
    for (const auto& label : labels)
    {
        if (!first)
        {
            output << ", ";
        }
        output << label;
        first = false;
    }
    return output.str();
}

void sleep_for_error_checker()
{
    Py_BEGIN_ALLOW_THREADS
    std::this_thread::sleep_for(std::chrono::milliseconds(100));
    Py_END_ALLOW_THREADS
}

PyObject* get_item(PyObject* object, const char* key)
{
    return PyDict_Check(object) ? PyDict_GetItemString(object, key) : nullptr;
}

std::string as_string(PyObject* object)
{
    if (object == nullptr)
    {
        return {};
    }
    PyObject* str = PyObject_Str(object);
    if (str == nullptr)
    {
        PyErr_Clear();
        return {};
    }
    const char* data = PyUnicode_AsUTF8(str);
    std::string result = data != nullptr ? data : "";
    Py_DECREF(str);
    return result;
}

long as_long(PyObject* object, long fallback = 0)
{
    if (object == nullptr)
    {
        return fallback;
    }
    const long result = PyLong_AsLong(object);
    if (PyErr_Occurred())
    {
        PyErr_Clear();
        return fallback;
    }
    return result;
}

int object_equals_long(PyObject* object, long value)
{
    PyObject* expected = PyLong_FromLong(value);
    if (expected == nullptr)
    {
        return -1;
    }
    const int result = PyObject_RichCompareBool(object, expected, Py_EQ);
    Py_DECREF(expected);
    return result;
}

int as_bool(PyObject* object, int fallback = 0)
{
    if (object == nullptr)
    {
        return fallback;
    }
    const int result = PyObject_IsTrue(object);
    if (result < 0)
    {
        return -1;
    }
    return result;
}

bool starts_with(const std::string& value, const std::string& prefix)
{
    return value.rfind(prefix, 0) == 0;
}

std::string trim_ascii(const std::string& value)
{
    std::size_t first = 0;
    while (first < value.size() && std::isspace(static_cast<unsigned char>(value[first])))
    {
        ++first;
    }
    std::size_t last = value.size();
    while (last > first && std::isspace(static_cast<unsigned char>(value[last - 1])))
    {
        --last;
    }
    return value.substr(first, last - first);
}

std::string lowercase_ascii(std::string value)
{
    std::transform(value.begin(), value.end(), value.begin(), [](unsigned char character) {
        return static_cast<char>(std::tolower(character));
    });
    return value;
}

int hex_value(char value)
{
    if (value >= '0' && value <= '9')
    {
        return value - '0';
    }
    if (value >= 'a' && value <= 'f')
    {
        return value - 'a' + 10;
    }
    if (value >= 'A' && value <= 'F')
    {
        return value - 'A' + 10;
    }
    return -1;
}

std::string url_decode_plus(const std::string& value)
{
    std::string result;
    result.reserve(value.size());
    for (std::size_t index = 0; index < value.size(); ++index)
    {
        if (value[index] == '+')
        {
            result.push_back(' ');
        }
        else if (value[index] == '%' && index + 2 < value.size())
        {
            const int high = hex_value(value[index + 1]);
            const int low = hex_value(value[index + 2]);
            if (high >= 0 && low >= 0)
            {
                result.push_back(static_cast<char>((high << 4) | low));
                index += 2;
            }
            else
            {
                result.push_back(value[index]);
            }
        }
        else
        {
            result.push_back(value[index]);
        }
    }
    return result;
}

template<typename T>
T round_one_decimal(T value)
{
    return static_cast<T>(std::nearbyint(static_cast<double>(value) * 10.0) / 10.0);
}

struct ConvexHullKey
{
    std::uint64_t x = 0;
    std::uint64_t z = 0;

    bool operator==(const ConvexHullKey& other) const
    {
        return x == other.x && z == other.z;
    }
};

struct ConvexHullKeyHash
{
    std::size_t operator()(const ConvexHullKey& key) const
    {
        return std::hash<std::uint64_t>{}(key.x) ^ (std::hash<std::uint64_t>{}(key.z) << 1);
    }
};

template<typename T>
ConvexHullKey make_hull_key(T x, T z)
{
    ConvexHullKey key;
    std::memcpy(&key.x, &x, sizeof(T));
    std::memcpy(&key.z, &z, sizeof(T));
    return key;
}

template<typename T>
PyObject* project_unique_rounded_xz_typed(PyArrayObject* input)
{
    const npy_intp rows = PyArray_DIM(input, 0);
    const npy_intp columns = PyArray_DIM(input, 1);
    const auto* data = static_cast<const T*>(PyArray_DATA(input));

    std::vector<T> output;
    output.reserve(static_cast<std::size_t>(rows) * 2);
    std::unordered_set<ConvexHullKey, ConvexHullKeyHash> seen;
    seen.reserve(static_cast<std::size_t>(rows));

    for (npy_intp row = 0; row < rows; ++row)
    {
        const T x = round_one_decimal(data[row * columns]);
        const T z = round_one_decimal(data[row * columns + 2]);
        if (seen.insert(make_hull_key(x, z)).second)
        {
            output.push_back(x);
            output.push_back(z);
        }
    }

    npy_intp shape[2] = {static_cast<npy_intp>(output.size() / 2), 2};
    PyObject* result = PyArray_SimpleNew(2, shape, PyArray_TYPE(input));
    if (result == nullptr)
    {
        return nullptr;
    }

    if (!output.empty())
    {
        std::memcpy(PyArray_DATA(reinterpret_cast<PyArrayObject*>(result)), output.data(), output.size() * sizeof(T));
    }
    return result;
}

template<typename T>
T cross(const T* origin, const T* left, const T* right)
{
    return (left[0] - origin[0]) * (right[1] - origin[1]) - (left[1] - origin[1]) * (right[0] - origin[0]);
}

template<typename T>
PyObject* numpy_from_points(const std::vector<std::array<T, 2>>& points, int numpy_type);

template<typename T>
PyObject* convex_hull_2d_typed(PyArrayObject* input, bool round_points)
{
    const npy_intp rows = PyArray_DIM(input, 0);
    const npy_intp columns = PyArray_DIM(input, 1);
    const auto* data = static_cast<const T*>(PyArray_DATA(input));
    std::vector<std::array<T, 2>> points;
    points.reserve(static_cast<std::size_t>(rows));
    std::unordered_set<ConvexHullKey, ConvexHullKeyHash> seen;
    seen.reserve(static_cast<std::size_t>(rows));
    for (npy_intp row = 0; row < rows; ++row)
    {
        T x = data[row * columns];
        T z = data[row * columns + 1];
        if (round_points)
        {
            x = round_one_decimal(x);
            z = round_one_decimal(z);
        }
        if (seen.insert(make_hull_key(x, z)).second)
        {
            points.push_back({x, z});
        }
    }
    if (points.size() < 3)
    {
        return numpy_from_points(points, PyArray_TYPE(input));
    }

    std::sort(points.begin(), points.end(), [](const auto& left, const auto& right) {
        return left[0] == right[0] ? left[1] < right[1] : left[0] < right[0];
    });

    std::vector<std::array<T, 2>> hull;
    hull.reserve(points.size() * 2);
    for (const auto& point : points)
    {
        while (hull.size() >= 2 && cross(hull[hull.size() - 2].data(), hull[hull.size() - 1].data(), point.data()) <= 0)
        {
            hull.pop_back();
        }
        hull.push_back(point);
    }
    const std::size_t lower_size = hull.size();
    for (auto iterator = points.rbegin() + 1; iterator != points.rend(); ++iterator)
    {
        while (hull.size() > lower_size && cross(hull[hull.size() - 2].data(), hull[hull.size() - 1].data(), iterator->data()) <= 0)
        {
            hull.pop_back();
        }
        hull.push_back(*iterator);
    }
    if (!hull.empty())
    {
        hull.pop_back();
    }
    std::reverse(hull.begin(), hull.end());
    const auto start = std::max_element(hull.begin(), hull.end(), [](const auto& left, const auto& right) {
        return left[0] == right[0] ? left[1] > right[1] : left[0] < right[0];
    });
    std::rotate(hull.begin(), start, hull.end());

    npy_intp shape[2] = {static_cast<npy_intp>(hull.size()), 2};
    PyObject* result = PyArray_SimpleNew(2, shape, PyArray_TYPE(input));
    if (result == nullptr)
    {
        return nullptr;
    }
    auto* output_data = static_cast<T*>(PyArray_DATA(reinterpret_cast<PyArrayObject*>(result)));
    for (std::size_t index = 0; index < hull.size(); ++index)
    {
        output_data[index * 2] = hull[index][0];
        output_data[index * 2 + 1] = hull[index][1];
    }
    return result;
}

template<typename T>
PyObject* project_convex_hull_rounded_xz_typed(PyArrayObject* input)
{
    PyObject* projected = project_unique_rounded_xz_typed<T>(input);
    if (projected == nullptr)
    {
        return nullptr;
    }
    PyObject* result = convex_hull_2d_typed<T>(reinterpret_cast<PyArrayObject*>(projected), false);
    Py_DECREF(projected);
    return result;
}

PyObject* project_convex_hull_rounded_xz(PyArrayObject* input)
{
    if (PyArray_TYPE(input) == NPY_FLOAT32)
    {
        return project_convex_hull_rounded_xz_typed<float>(input);
    }
    if (PyArray_TYPE(input) == NPY_FLOAT64)
    {
        return project_convex_hull_rounded_xz_typed<double>(input);
    }
    PyErr_SetString(PyExc_TypeError, "vertices must use float32 or float64 dtype");
    return nullptr;
}

PyObject* convex_hull_2d(PyArrayObject* input, bool round_points)
{
    if (PyArray_TYPE(input) == NPY_FLOAT32)
    {
        return convex_hull_2d_typed<float>(input, round_points);
    }
    if (PyArray_TYPE(input) == NPY_FLOAT64)
    {
        return convex_hull_2d_typed<double>(input, round_points);
    }
    PyErr_SetString(PyExc_TypeError, "points must use float32 or float64 dtype");
    return nullptr;
}

template<typename T>
std::vector<std::array<T, 2>> minkowski_hull_rectangle(const std::vector<std::array<T, 2>>& points, T half_size)
{
    if (points.empty())
    {
        return {};
    }
    std::vector<std::array<T, 2>> result;
    result.reserve(points.size() * 4);
    for (const auto& point : points)
    {
        result.push_back({point[0] - half_size, point[1] - half_size});
        result.push_back({point[0] + half_size, point[1] - half_size});
        result.push_back({point[0] + half_size, point[1] + half_size});
        result.push_back({point[0] - half_size, point[1] + half_size});
    }
    return result;
}

template<typename T>
std::vector<std::array<T, 2>> minkowski_hull_circle(const std::vector<std::array<T, 2>>& points, T radius)
{
    if (points.empty())
    {
        return {};
    }
    constexpr std::size_t segments = 32;
    constexpr double pi = 3.14159265358979323846;
    std::vector<std::array<T, 2>> result;
    result.reserve(points.size() * segments);
    for (const auto& point : points)
    {
        for (std::size_t segment = 0; segment < segments; ++segment)
        {
            const double angle = 2.0 * pi * static_cast<double>(segment) / static_cast<double>(segments);
            result.push_back({
                point[0] + static_cast<T>(std::cos(angle) * radius),
                point[1] + static_cast<T>(std::sin(angle) * radius)
            });
        }
    }
    return result;
}

template<typename T>
PyObject* numpy_from_points(const std::vector<std::array<T, 2>>& points, int numpy_type)
{
    if (points.empty())
    {
        npy_intp shape[2] = {0, 2};
        return PyArray_SimpleNew(2, shape, numpy_type);
    }
    npy_intp shape[2] = {static_cast<npy_intp>(points.size()), 2};
    PyObject* result = PyArray_SimpleNew(2, shape, numpy_type);
    if (result == nullptr)
    {
        return nullptr;
    }
    auto* data = static_cast<T*>(PyArray_DATA(reinterpret_cast<PyArrayObject*>(result)));
    for (std::size_t index = 0; index < points.size(); ++index)
    {
        data[index * 2] = points[index][0];
        data[index * 2 + 1] = points[index][1];
    }
    return result;
}

double get_dict_double(PyObject* dict, const char* key, double fallback = 0.0)
{
    PyObject* value = get_item(dict, key);
    if (value == nullptr)
    {
        return fallback;
    }
    if (PyFloat_Check(value))
    {
        return PyFloat_AsDouble(value);
    }
    if (PyLong_Check(value))
    {
        return static_cast<double>(PyLong_AsLong(value));
    }
    return fallback;
}

int get_dict_bool(PyObject* dict, const char* key, int fallback = 0)
{
    PyObject* value = get_item(dict, key);
    if (value == nullptr)
    {
        return fallback;
    }
    const int result = PyObject_IsTrue(value);
    if (result < 0)
    {
        return fallback;
    }
    return result;
}

std::string get_dict_string(PyObject* dict, const char* key, const std::string& fallback = "")
{
    PyObject* value = get_item(dict, key);
    if (value == nullptr || value == Py_None)
    {
        return fallback;
    }
    PyObject* str = PyObject_Str(value);
    if (str == nullptr)
    {
        return fallback;
    }
    const char* data = PyUnicode_AsUTF8(str);
    std::string result = data != nullptr ? data : fallback;
    Py_DECREF(str);
    return result;
}

std::string visibility_preset_id_from_path(const std::string& path_text)
{
    std::filesystem::path path = std::filesystem::u8path(path_text);
    std::string filename = path.filename().u8string();
    const std::size_t extension = filename.find_last_of('.');
    if (extension != std::string::npos)
    {
        filename = filename.substr(0, extension);
    }
    return url_decode_plus(filename);
}

bool is_plugin_translation_name(const std::string& value)
{
    return starts_with(value, "marketplace.") || starts_with(value, "third_party.");
}

bool is_plugin_translation_kind(const std::string& value)
{
    return starts_with(value, "marketplace_") || starts_with(value, "third_party_");
}

std::string object_to_string(PyObject* object)
{
    PyObject* text = PyObject_Str(object);
    if (text == nullptr)
    {
        throw std::runtime_error("could not convert object to string");
    }
    const char* data = PyUnicode_AsUTF8(text);
    if (data == nullptr)
    {
        Py_DECREF(text);
        throw std::runtime_error("could not encode object string");
    }
    std::string result(data);
    Py_DECREF(text);
    return result;
}

void fnv_update(std::uint64_t& hash, const std::string& value)
{
    for (const unsigned char character : value)
    {
        hash ^= character;
        hash *= 1099511628211ULL;
    }
    hash ^= 0;
    hash *= 1099511628211ULL;
}

std::string parsed_cache_key_string(const std::string& source_path, const std::string& resource_type,
                                    PyObject* setting_version, PyObject* profile_id)
{
    std::uint64_t hash = 14695981039346656037ULL;
    fnv_update(hash, source_path);
    fnv_update(hash, resource_type);
    fnv_update(hash, object_to_string(setting_version));
    fnv_update(hash, object_to_string(profile_id));
    std::ostringstream stream;
    stream << std::hex << std::setw(16) << std::setfill('0') << hash;
    return stream.str();
}

PyObject* none_for_optional(PyObject* object)
{
    return object == nullptr ? Py_None : object;
}

PyObject* parsed_cache_key(PyObject*, PyObject* args)
{
    const char* source_path = nullptr;
    const char* resource_type = nullptr;
    PyObject* setting_version = Py_None;
    PyObject* profile_id = Py_None;
    if (!PyArg_ParseTuple(args, "ss|OO:parsed_cache_key", &source_path, &resource_type, &setting_version, &profile_id))
    {
        return nullptr;
    }

    try
    {
        return PyUnicode_FromString(parsed_cache_key_string(source_path, resource_type, setting_version, profile_id).c_str());
    }
    catch (const std::exception& error)
    {
        PyErr_SetString(PyExc_RuntimeError, error.what());
        return nullptr;
    }
}

PyObject* parsed_cache_validate_payload(PyObject*, PyObject* args)
{
    PyObject* payload = nullptr;
    const char* source_path = nullptr;
    long long source_mtime_ns = 0;
    long schema_version = 0;
    const char* resource_type = nullptr;
    PyObject* setting_version = Py_None;
    PyObject* profile_id = Py_None;
    if (!PyArg_ParseTuple(args, "OsLls|OO:parsed_cache_validate_payload", &payload, &source_path, &source_mtime_ns,
                          &schema_version, &resource_type, &setting_version, &profile_id))
    {
        return nullptr;
    }
    if (!PyDict_Check(payload))
    {
        Py_RETURN_NONE;
    }
    PyObject* metadata = PyDict_GetItemString(payload, "metadata");
    PyObject* data = PyDict_GetItemString(payload, "data");
    if (!PyDict_Check(metadata) || !PyDict_Check(data))
    {
        Py_RETURN_NONE;
    }

    PyObject* expected_schema = PyLong_FromLong(schema_version);
    PyObject* expected_path = PyUnicode_FromString(source_path);
    PyObject* expected_mtime = PyLong_FromLongLong(source_mtime_ns);
    PyObject* expected_type = PyUnicode_FromString(resource_type);
    PyObject* actual_schema = PyDict_GetItemString(metadata, "schema_version");
    PyObject* actual_path = PyDict_GetItemString(metadata, "source_path");
    PyObject* actual_mtime = PyDict_GetItemString(metadata, "source_mtime_ns");
    PyObject* actual_type = PyDict_GetItemString(metadata, "resource_type");
    const bool has_required_metadata = actual_schema != nullptr && actual_path != nullptr && actual_mtime != nullptr && actual_type != nullptr;
    const bool valid = has_required_metadata &&
        PyObject_RichCompareBool(actual_schema, expected_schema, Py_EQ) == 1 &&
        PyObject_RichCompareBool(actual_path, expected_path, Py_EQ) == 1 &&
        PyObject_RichCompareBool(actual_mtime, expected_mtime, Py_EQ) == 1 &&
        PyObject_RichCompareBool(actual_type, expected_type, Py_EQ) == 1 &&
        PyObject_RichCompareBool(none_for_optional(PyDict_GetItemString(metadata, "setting_version")), setting_version, Py_EQ) == 1 &&
        PyObject_RichCompareBool(none_for_optional(PyDict_GetItemString(metadata, "profile_id")), profile_id, Py_EQ) == 1;
    Py_DECREF(expected_schema);
    Py_DECREF(expected_path);
    Py_DECREF(expected_mtime);
    Py_DECREF(expected_type);
    if (!valid)
    {
        if (PyErr_Occurred())
        {
            PyErr_Clear();
        }
        Py_RETURN_NONE;
    }
    Py_INCREF(data);
    return data;
}

PyObject* parsed_cache_build_payload(PyObject*, PyObject* args)
{
    PyObject* data = nullptr;
    const char* source_path = nullptr;
    long long source_mtime_ns = 0;
    long schema_version = 0;
    const char* resource_type = nullptr;
    PyObject* setting_version = Py_None;
    PyObject* profile_id = Py_None;
    if (!PyArg_ParseTuple(args, "OsLls|OO:parsed_cache_build_payload", &data, &source_path, &source_mtime_ns,
                          &schema_version, &resource_type, &setting_version, &profile_id))
    {
        return nullptr;
    }
    PyObject* metadata = Py_BuildValue("{s:l,s:s,s:L,s:s,s:O,s:O}",
                                       "schema_version", schema_version,
                                       "source_path", source_path,
                                       "source_mtime_ns", source_mtime_ns,
                                       "resource_type", resource_type,
                                       "setting_version", setting_version,
                                       "profile_id", profile_id);
    if (metadata == nullptr)
    {
        return nullptr;
    }
    PyObject* payload = Py_BuildValue("{s:O,s:O}", "metadata", metadata, "data", data);
    Py_DECREF(metadata);
    return payload;
}

void append_utf8(std::string& output, unsigned int codepoint)
{
    if (codepoint <= 0x7F)
    {
        output.push_back(static_cast<char>(codepoint));
    }
    else if (codepoint <= 0x7FF)
    {
        output.push_back(static_cast<char>(0xC0 | (codepoint >> 6)));
        output.push_back(static_cast<char>(0x80 | (codepoint & 0x3F)));
    }
    else if (codepoint <= 0xFFFF)
    {
        output.push_back(static_cast<char>(0xE0 | (codepoint >> 12)));
        output.push_back(static_cast<char>(0x80 | ((codepoint >> 6) & 0x3F)));
        output.push_back(static_cast<char>(0x80 | (codepoint & 0x3F)));
    }
    else
    {
        output.push_back(static_cast<char>(0xF0 | (codepoint >> 18)));
        output.push_back(static_cast<char>(0x80 | ((codepoint >> 12) & 0x3F)));
        output.push_back(static_cast<char>(0x80 | ((codepoint >> 6) & 0x3F)));
        output.push_back(static_cast<char>(0x80 | (codepoint & 0x3F)));
    }
}

bool append_json_string(std::string& output, const char* value, Py_ssize_t length)
{
    output.push_back('"');
    for (Py_ssize_t index = 0; index < length; ++index)
    {
        const unsigned char character = static_cast<unsigned char>(value[index]);
        switch (character)
        {
        case '"':
            output += "\\\"";
            break;
        case '\\':
            output += "\\\\";
            break;
        case '\b':
            output += "\\b";
            break;
        case '\f':
            output += "\\f";
            break;
        case '\n':
            output += "\\n";
            break;
        case '\r':
            output += "\\r";
            break;
        case '\t':
            output += "\\t";
            break;
        default:
            if (character < 0x20)
            {
                static const char* digits = "0123456789abcdef";
                output += "\\u00";
                output.push_back(digits[character >> 4]);
                output.push_back(digits[character & 0x0F]);
            }
            else
            {
                output.push_back(static_cast<char>(character));
            }
        }
    }
    output.push_back('"');
    return true;
}

bool append_json_value(std::string& output, PyObject* value);

bool append_json_sequence(std::string& output, PyObject* value)
{
    PyObject* sequence = PySequence_Fast(value, "cache JSON arrays must be sequences");
    if (sequence == nullptr)
    {
        return false;
    }
    output.push_back('[');
    const Py_ssize_t size = PySequence_Fast_GET_SIZE(sequence);
    for (Py_ssize_t index = 0; index < size; ++index)
    {
        if (index > 0)
        {
            output.push_back(',');
        }
        if (!append_json_value(output, PySequence_Fast_GET_ITEM(sequence, index)))
        {
            Py_DECREF(sequence);
            return false;
        }
    }
    Py_DECREF(sequence);
    output.push_back(']');
    return true;
}

bool append_json_dict(std::string& output, PyObject* value)
{
    output.push_back('{');
    PyObject* key = nullptr;
    PyObject* item = nullptr;
    Py_ssize_t position = 0;
    bool first = true;
    while (PyDict_Next(value, &position, &key, &item))
    {
        if (!PyUnicode_Check(key))
        {
            PyErr_SetString(PyExc_TypeError, "cache JSON object keys must be strings");
            return false;
        }
        Py_ssize_t key_length = 0;
        const char* key_text = PyUnicode_AsUTF8AndSize(key, &key_length);
        if (key_text == nullptr)
        {
            return false;
        }
        if (!first)
        {
            output.push_back(',');
        }
        first = false;
        append_json_string(output, key_text, key_length);
        output.push_back(':');
        if (!append_json_value(output, item))
        {
            return false;
        }
    }
    output.push_back('}');
    return true;
}

bool append_json_value(std::string& output, PyObject* value)
{
    if (value == Py_None)
    {
        output += "null";
        return true;
    }
    if (PyBool_Check(value))
    {
        output += value == Py_True ? "true" : "false";
        return true;
    }
    if (PyLong_Check(value))
    {
        PyObject* text = PyObject_Str(value);
        if (text == nullptr)
        {
            return false;
        }
        const char* data = PyUnicode_AsUTF8(text);
        if (data == nullptr)
        {
            Py_DECREF(text);
            return false;
        }
        output += data;
        Py_DECREF(text);
        return true;
    }
    if (PyFloat_Check(value))
    {
        const double number = PyFloat_AS_DOUBLE(value);
        if (!std::isfinite(number))
        {
            PyErr_SetString(PyExc_ValueError, "cache JSON floats must be finite");
            return false;
        }
        std::ostringstream stream;
        stream << std::setprecision(17) << number;
        std::string text = stream.str();
        if (text.find_first_of(".eE") == std::string::npos)
        {
            text += ".0";
        }
        output += text;
        return true;
    }
    if (PyUnicode_Check(value))
    {
        Py_ssize_t length = 0;
        const char* data = PyUnicode_AsUTF8AndSize(value, &length);
        return data != nullptr && append_json_string(output, data, length);
    }
    if (PyDict_Check(value))
    {
        return append_json_dict(output, value);
    }
    if (PyList_Check(value) || PyTuple_Check(value))
    {
        return append_json_sequence(output, value);
    }
    PyErr_SetString(PyExc_TypeError, "cache payload contains a value that cannot be serialized as native JSON");
    return false;
}

class JsonParser
{
public:
    explicit JsonParser(const std::string& input) : text(input) {}

    PyObject* parse()
    {
        skip_whitespace();
        PyObject* result = parse_value();
        if (result == nullptr)
        {
            return nullptr;
        }
        skip_whitespace();
        if (position != text.size())
        {
            Py_DECREF(result);
            PyErr_SetString(PyExc_ValueError, "trailing data in cache JSON");
            return nullptr;
        }
        return result;
    }

private:
    const std::string& text;
    std::size_t position = 0;

    void skip_whitespace()
    {
        while (position < text.size() && std::isspace(static_cast<unsigned char>(text[position])))
        {
            ++position;
        }
    }

    bool consume(char expected)
    {
        skip_whitespace();
        if (position < text.size() && text[position] == expected)
        {
            ++position;
            return true;
        }
        return false;
    }

    bool consume_literal(const char* literal)
    {
        const std::size_t length = std::strlen(literal);
        if (text.compare(position, length, literal) == 0)
        {
            position += length;
            return true;
        }
        return false;
    }

    PyObject* parse_value()
    {
        skip_whitespace();
        if (position >= text.size())
        {
            PyErr_SetString(PyExc_ValueError, "unexpected end of cache JSON");
            return nullptr;
        }
        switch (text[position])
        {
        case '{':
            return parse_object();
        case '[':
            return parse_array();
        case '"':
            return parse_string_object();
        case 't':
            if (consume_literal("true"))
            {
                Py_RETURN_TRUE;
            }
            break;
        case 'f':
            if (consume_literal("false"))
            {
                Py_RETURN_FALSE;
            }
            break;
        case 'n':
            if (consume_literal("null"))
            {
                Py_RETURN_NONE;
            }
            break;
        default:
            if (text[position] == '-' || std::isdigit(static_cast<unsigned char>(text[position])))
            {
                return parse_number();
            }
        }
        PyErr_SetString(PyExc_ValueError, "invalid cache JSON value");
        return nullptr;
    }

    PyObject* parse_object()
    {
        if (!consume('{'))
        {
            PyErr_SetString(PyExc_ValueError, "expected cache JSON object");
            return nullptr;
        }
        PyObject* result = PyDict_New();
        if (result == nullptr)
        {
            return nullptr;
        }
        if (consume('}'))
        {
            return result;
        }
        while (true)
        {
            std::string key;
            if (!parse_string(key))
            {
                Py_DECREF(result);
                return nullptr;
            }
            if (!consume(':'))
            {
                Py_DECREF(result);
                PyErr_SetString(PyExc_ValueError, "expected ':' in cache JSON object");
                return nullptr;
            }
            PyObject* value = parse_value();
            if (value == nullptr)
            {
                Py_DECREF(result);
                return nullptr;
            }
            PyObject* key_object = PyUnicode_FromStringAndSize(key.data(), static_cast<Py_ssize_t>(key.size()));
            if (key_object == nullptr)
            {
                Py_DECREF(value);
                Py_DECREF(result);
                return nullptr;
            }
            const int set_result = PyDict_SetItem(result, key_object, value);
            Py_DECREF(key_object);
            Py_DECREF(value);
            if (set_result < 0)
            {
                Py_DECREF(result);
                return nullptr;
            }
            if (consume('}'))
            {
                return result;
            }
            if (!consume(','))
            {
                Py_DECREF(result);
                PyErr_SetString(PyExc_ValueError, "expected ',' in cache JSON object");
                return nullptr;
            }
        }
    }

    PyObject* parse_array()
    {
        if (!consume('['))
        {
            PyErr_SetString(PyExc_ValueError, "expected cache JSON array");
            return nullptr;
        }
        PyObject* result = PyList_New(0);
        if (result == nullptr)
        {
            return nullptr;
        }
        if (consume(']'))
        {
            return result;
        }
        while (true)
        {
            PyObject* value = parse_value();
            if (value == nullptr)
            {
                Py_DECREF(result);
                return nullptr;
            }
            const int append_result = PyList_Append(result, value);
            Py_DECREF(value);
            if (append_result < 0)
            {
                Py_DECREF(result);
                return nullptr;
            }
            if (consume(']'))
            {
                return result;
            }
            if (!consume(','))
            {
                Py_DECREF(result);
                PyErr_SetString(PyExc_ValueError, "expected ',' in cache JSON array");
                return nullptr;
            }
        }
    }

    PyObject* parse_string_object()
    {
        std::string value;
        if (!parse_string(value))
        {
            return nullptr;
        }
        return PyUnicode_FromStringAndSize(value.data(), static_cast<Py_ssize_t>(value.size()));
    }

    bool parse_string(std::string& result)
    {
        skip_whitespace();
        if (position >= text.size() || text[position] != '"')
        {
            PyErr_SetString(PyExc_ValueError, "expected cache JSON string");
            return false;
        }
        ++position;
        while (position < text.size())
        {
            const unsigned char character = static_cast<unsigned char>(text[position++]);
            if (character == '"')
            {
                return true;
            }
            if (character == '\\')
            {
                if (position >= text.size())
                {
                    PyErr_SetString(PyExc_ValueError, "unterminated cache JSON escape");
                    return false;
                }
                const char escape = text[position++];
                switch (escape)
                {
                case '"':
                case '\\':
                case '/':
                    result.push_back(escape);
                    break;
                case 'b':
                    result.push_back('\b');
                    break;
                case 'f':
                    result.push_back('\f');
                    break;
                case 'n':
                    result.push_back('\n');
                    break;
                case 'r':
                    result.push_back('\r');
                    break;
                case 't':
                    result.push_back('\t');
                    break;
                case 'u':
                    if (!parse_unicode_escape(result))
                    {
                        return false;
                    }
                    break;
                default:
                    PyErr_SetString(PyExc_ValueError, "invalid cache JSON escape");
                    return false;
                }
            }
            else
            {
                if (character < 0x20)
                {
                    PyErr_SetString(PyExc_ValueError, "invalid cache JSON control character");
                    return false;
                }
                result.push_back(static_cast<char>(character));
            }
        }
        PyErr_SetString(PyExc_ValueError, "unterminated cache JSON string");
        return false;
    }

    bool parse_unicode_escape(std::string& result)
    {
        unsigned int codepoint = 0;
        if (!parse_four_hex_digits(codepoint))
        {
            return false;
        }

        if (codepoint >= 0xD800 && codepoint <= 0xDBFF)
        {
            if (position + 6 > text.size() || text[position] != '\\' || text[position + 1] != 'u')
            {
                PyErr_SetString(PyExc_ValueError, "missing low surrogate in cache JSON unicode escape");
                return false;
            }
            position += 2;
            unsigned int low_surrogate = 0;
            if (!parse_four_hex_digits(low_surrogate))
            {
                return false;
            }
            if (low_surrogate < 0xDC00 || low_surrogate > 0xDFFF)
            {
                PyErr_SetString(PyExc_ValueError, "invalid low surrogate in cache JSON unicode escape");
                return false;
            }
            codepoint = 0x10000 + ((codepoint - 0xD800) << 10) + (low_surrogate - 0xDC00);
        }
        else if (codepoint >= 0xDC00 && codepoint <= 0xDFFF)
        {
            PyErr_SetString(PyExc_ValueError, "unexpected low surrogate in cache JSON unicode escape");
            return false;
        }

        append_utf8(result, codepoint);
        return true;
    }

    bool parse_four_hex_digits(unsigned int& codepoint)
    {
        if (position + 4 > text.size())
        {
            PyErr_SetString(PyExc_ValueError, "invalid cache JSON unicode escape");
            return false;
        }
        codepoint = 0;
        for (int index = 0; index < 4; ++index)
        {
            const char digit = text[position++];
            codepoint <<= 4;
            if (digit >= '0' && digit <= '9')
            {
                codepoint += digit - '0';
            }
            else if (digit >= 'a' && digit <= 'f')
            {
                codepoint += digit - 'a' + 10;
            }
            else if (digit >= 'A' && digit <= 'F')
            {
                codepoint += digit - 'A' + 10;
            }
            else
            {
                PyErr_SetString(PyExc_ValueError, "invalid cache JSON unicode escape");
                return false;
            }
        }
        return true;
    }

    PyObject* parse_number()
    {
        const std::size_t start = position;
        if (text[position] == '-')
        {
            ++position;
        }
        if (position >= text.size() || !std::isdigit(static_cast<unsigned char>(text[position])))
        {
            PyErr_SetString(PyExc_ValueError, "invalid cache JSON number");
            return nullptr;
        }
        if (text[position] == '0')
        {
            ++position;
            if (position < text.size() && std::isdigit(static_cast<unsigned char>(text[position])))
            {
                PyErr_SetString(PyExc_ValueError, "invalid cache JSON number");
                return nullptr;
            }
        }
        else
        {
            while (position < text.size() && std::isdigit(static_cast<unsigned char>(text[position])))
            {
                ++position;
            }
        }
        bool is_float = false;
        if (position < text.size() && text[position] == '.')
        {
            is_float = true;
            ++position;
            if (position >= text.size() || !std::isdigit(static_cast<unsigned char>(text[position])))
            {
                PyErr_SetString(PyExc_ValueError, "invalid cache JSON number");
                return nullptr;
            }
            while (position < text.size() && std::isdigit(static_cast<unsigned char>(text[position])))
            {
                ++position;
            }
        }
        if (position < text.size() && (text[position] == 'e' || text[position] == 'E'))
        {
            is_float = true;
            ++position;
            if (position < text.size() && (text[position] == '+' || text[position] == '-'))
            {
                ++position;
            }
            if (position >= text.size() || !std::isdigit(static_cast<unsigned char>(text[position])))
            {
                PyErr_SetString(PyExc_ValueError, "invalid cache JSON number");
                return nullptr;
            }
            while (position < text.size() && std::isdigit(static_cast<unsigned char>(text[position])))
            {
                ++position;
            }
        }
        const std::string number = text.substr(start, position - start);
        try
        {
            return is_float ? PyFloat_FromDouble(std::stod(number)) : PyLong_FromString(const_cast<char*>(number.c_str()), nullptr, 10);
        }
        catch (const std::exception&)
        {
            PyErr_SetString(PyExc_ValueError, "invalid cache JSON number");
            return nullptr;
        }
    }
};

PyObject* json_load_file(const std::filesystem::path& path)
{
    std::ifstream input(path, std::ios::binary);
    if (!input)
    {
        Py_RETURN_NONE;
    }
    std::ostringstream buffer;
    buffer << input.rdbuf();
    const std::string payload = buffer.str();
    JsonParser parser(payload);
    PyObject* result = parser.parse();
    if (result == nullptr)
    {
        PyErr_Clear();
        Py_RETURN_NONE;
    }
    return result;
}

bool json_write_file(const std::filesystem::path& path, PyObject* payload)
{
    std::string data;
    if (!append_json_value(data, payload))
    {
        return false;
    }
    std::filesystem::create_directories(path.parent_path());
    std::ofstream output(path, std::ios::binary);
    if (!output)
    {
        PyErr_SetFromErrno(PyExc_OSError);
        return false;
    }
    output << data;
    return true;
}

long long source_mtime_ns(PyObject* source_path)
{
    PyObject* stat = PyObject_CallMethod(source_path, "stat", nullptr);
    if (stat == nullptr)
    {
        throw std::runtime_error("could not stat cache source path");
    }
    PyObject* mtime = PyObject_GetAttrString(stat, "st_mtime_ns");
    Py_DECREF(stat);
    if (mtime == nullptr)
    {
        throw std::runtime_error("could not read source mtime");
    }
    const long long result = PyLong_AsLongLong(mtime);
    Py_DECREF(mtime);
    if (PyErr_Occurred())
    {
        throw std::runtime_error("invalid source mtime");
    }
    return result;
}

PyObject* parsed_cache_get_or_parse(PyObject*, PyObject* args)
{
    const char* cache_dir = nullptr;
    const char* cache_name = nullptr;
    PyObject* source_path = nullptr;
    long schema_version = 0;
    const char* resource_type = nullptr;
    PyObject* setting_version = Py_None;
    PyObject* profile_id = Py_None;
    PyObject* parser = nullptr;
    int enabled = 1;
    if (!PyArg_ParseTuple(args, "ssOlsOOOp:parsed_cache_get_or_parse", &cache_dir, &cache_name, &source_path,
                          &schema_version, &resource_type, &setting_version, &profile_id, &parser, &enabled))
    {
        return nullptr;
    }
    if (!PyCallable_Check(parser))
    {
        PyErr_SetString(PyExc_TypeError, "parser must be callable");
        return nullptr;
    }
    if (!enabled)
    {
        return PyObject_CallFunctionObjArgs(parser, source_path, nullptr);
    }

    try
    {
        const std::string source = object_to_string(source_path);
        const long long mtime_ns = source_mtime_ns(source_path);
        const std::string key = parsed_cache_key_string(source, resource_type, setting_version, profile_id);
        const std::filesystem::path cache_path = std::filesystem::path(cache_dir) / cache_name / (key + ".json");

        PyObject* cached_payload = json_load_file(cache_path);
        if (cached_payload == nullptr)
        {
            return nullptr;
        }
        if (cached_payload != Py_None)
        {
            PyObject* validate_args = Py_BuildValue("OsLlsOO", cached_payload, source.c_str(), mtime_ns,
                                                    schema_version, resource_type, setting_version, profile_id);
            PyObject* cached_data = validate_args != nullptr ? parsed_cache_validate_payload(nullptr, validate_args) : nullptr;
            Py_XDECREF(validate_args);
            Py_DECREF(cached_payload);
            if (cached_data == nullptr)
            {
                return nullptr;
            }
            if (cached_data != Py_None)
            {
                return cached_data;
            }
            Py_DECREF(cached_data);
        }
        else
        {
            Py_DECREF(cached_payload);
        }

        PyObject* parsed = PyObject_CallFunctionObjArgs(parser, source_path, nullptr);
        if (parsed == nullptr)
        {
            return nullptr;
        }
        PyObject* payload_args = Py_BuildValue("OsLlsOO", parsed, source.c_str(), mtime_ns,
                                               schema_version, resource_type, setting_version, profile_id);
        PyObject* payload = payload_args != nullptr ? parsed_cache_build_payload(nullptr, payload_args) : nullptr;
        Py_XDECREF(payload_args);
        if (payload == nullptr)
        {
            Py_DECREF(parsed);
            return nullptr;
        }
        const bool wrote = json_write_file(cache_path, payload);
        Py_DECREF(payload);
        if (!wrote)
        {
            Py_DECREF(parsed);
            return nullptr;
        }
        return parsed;
    }
    catch (const std::exception& error)
    {
        PyErr_SetString(PyExc_RuntimeError, error.what());
        return nullptr;
    }
}

