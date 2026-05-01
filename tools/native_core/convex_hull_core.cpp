#define PY_SSIZE_T_CLEAN
#include <Python.h>

#define NPY_NO_DEPRECATED_API NPY_1_20_API_VERSION
#include <numpy/arrayobject.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <stdexcept>
#include <unordered_set>
#include <vector>

namespace
{
struct Key
{
    std::uint64_t x = 0;
    std::uint64_t z = 0;

    bool operator==(const Key& other) const
    {
        return x == other.x && z == other.z;
    }
};

struct KeyHash
{
    std::size_t operator()(const Key& key) const
    {
        return std::hash<std::uint64_t>{}(key.x) ^ (std::hash<std::uint64_t>{}(key.z) << 1);
    }
};

template<typename T>
Key make_key(T x, T z)
{
    Key key;
    std::memcpy(&key.x, &x, sizeof(T));
    std::memcpy(&key.z, &z, sizeof(T));
    return key;
}

template<typename T>
T round_one_decimal(T value)
{
    return static_cast<T>(std::nearbyint(static_cast<double>(value) * 10.0) / 10.0);
}

template<typename T>
PyObject* project_unique_rounded_xz_typed(PyArrayObject* input)
{
    const npy_intp rows = PyArray_DIM(input, 0);
    const npy_intp columns = PyArray_DIM(input, 1);
    const auto* data = static_cast<const T*>(PyArray_DATA(input));

    std::vector<T> output;
    output.reserve(static_cast<std::size_t>(rows) * 2);
    std::unordered_set<Key, KeyHash> seen;
    seen.reserve(static_cast<std::size_t>(rows));

    for (npy_intp row = 0; row < rows; ++row)
    {
        const T x = round_one_decimal(data[row * columns]);
        const T z = round_one_decimal(data[row * columns + 2]);
        if (seen.insert(make_key(x, z)).second)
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
PyObject* project_convex_hull_rounded_xz_typed(PyArrayObject* input)
{
    PyObject* projected = project_unique_rounded_xz_typed<T>(input);
    if (projected == nullptr)
    {
        return nullptr;
    }
    PyArrayObject* projected_array = reinterpret_cast<PyArrayObject*>(projected);
    const npy_intp rows = PyArray_DIM(projected_array, 0);
    const auto* data = static_cast<const T*>(PyArray_DATA(projected_array));
    if (rows < 3)
    {
        return projected;
    }

    std::vector<std::array<T, 2>> points;
    points.reserve(static_cast<std::size_t>(rows));
    for (npy_intp row = 0; row < rows; ++row)
    {
        points.push_back({data[row * 2], data[row * 2 + 1]});
    }
    Py_DECREF(projected);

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

PyObject* project_unique_rounded_xz(PyObject*, PyObject* args)
{
    PyObject* vertices = nullptr;
    if (!PyArg_ParseTuple(args, "O:project_unique_rounded_xz", &vertices))
    {
        return nullptr;
    }

    PyArrayObject* input = reinterpret_cast<PyArrayObject*>(PyArray_FROM_OTF(vertices, NPY_NOTYPE, NPY_ARRAY_IN_ARRAY));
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

    PyObject* result = nullptr;
    switch (PyArray_TYPE(input))
    {
    case NPY_FLOAT32:
        result = project_unique_rounded_xz_typed<float>(input);
        break;
    case NPY_FLOAT64:
        result = project_unique_rounded_xz_typed<double>(input);
        break;
    default:
        PyErr_SetString(PyExc_TypeError, "vertices must use float32 or float64 dtype");
        break;
    }
    Py_DECREF(input);
    return result;
}

PyObject* project_convex_hull_rounded_xz(PyObject*, PyObject* args)
{
    PyObject* vertices = nullptr;
    if (!PyArg_ParseTuple(args, "O:project_convex_hull_rounded_xz", &vertices))
    {
        return nullptr;
    }

    PyArrayObject* input = reinterpret_cast<PyArrayObject*>(PyArray_FROM_OTF(vertices, NPY_NOTYPE, NPY_ARRAY_IN_ARRAY));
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

    PyObject* result = nullptr;
    switch (PyArray_TYPE(input))
    {
    case NPY_FLOAT32:
        result = project_convex_hull_rounded_xz_typed<float>(input);
        break;
    case NPY_FLOAT64:
        result = project_convex_hull_rounded_xz_typed<double>(input);
        break;
    default:
        PyErr_SetString(PyExc_TypeError, "vertices must use float32 or float64 dtype");
        break;
    }
    Py_DECREF(input);
    return result;
}

PyMethodDef methods[] = {
    {"project_unique_rounded_xz", project_unique_rounded_xz, METH_VARARGS, "Round transformed vertices, project X/Z, and remove duplicates."},
    {"project_convex_hull_rounded_xz", project_convex_hull_rounded_xz, METH_VARARGS, "Round transformed vertices, project X/Z, remove duplicates, and return the convex hull."},
    {nullptr, nullptr, 0, nullptr}
};

PyModuleDef module = {
    PyModuleDef_HEAD_INIT,
    "_convex_hull_core",
    "Cura convex-hull native core",
    -1,
    methods
};
}

PyMODINIT_FUNC PyInit__convex_hull_core()
{
    import_array();
    return PyModule_Create(&module);
}
