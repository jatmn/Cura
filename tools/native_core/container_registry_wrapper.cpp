// container_registry_wrapper.cpp
#include "container_registry_wrapper.h"
#include "tree_nodes.h"
#include <string>
#include <pybind11/pybind11.h>
#include <pybind11/stl.h>

namespace py = pybind11;

PYBIND11_MODULE(_container_registry, m)
{
    m.doc() = "ContainerRegistry C++ wrapper for Cura";

    py::class_<cura::native::ContainerRegistryWrapper>(m, "ContainerRegistryWrapper")
        .def(py::init<>())
        .def("findContainersMetadata", &cura::native::ContainerRegistryWrapper::findContainersMetadata,
             py::arg("id"))
        .def("findInstanceContainersMetadata", &cura::native::ContainerRegistryWrapper::findInstanceContainersMetadata,
             py::arg("type") = "",
             py::arg("definition") = "",
             py::arg("variant") = "",
             py::arg("material") = "",
             py::arg("brand") = "",
             py::arg("guid") = "",
             py::arg("global_quality") = false)
        .def("invalidateCache", &cura::native::ContainerRegistryWrapper::invalidateCache);

    cura::native::registerTreeNodes(m);
}

namespace cura {
namespace native {

ContainerRegistryWrapper::ContainerRegistryWrapper()
{
    py::gil_scoped_acquire gil;
    py::object ContainerRegistry = py::module_::import("UM.Settings.ContainerRegistry").attr("ContainerRegistry");
    registry_ = ContainerRegistry.attr("getInstance")();
}

std::vector<MetadataMap>
ContainerRegistryWrapper::findContainersMetadata(const std::string& id) const
{
    py::gil_scoped_acquire gil;
    py::object result = registry_.attr("findContainersMetadata")(py::arg("id") = id);
    std::vector<MetadataMap> out;
    out.reserve(py::len(result));
    for (py::handle item : result)
    {
        py::dict dict = py::cast<py::dict>(item);
        MetadataMap entry;
        for (auto [key, value] : dict)
        {
            std::string k = py::cast<std::string>(key);
            entry[k] = py::cast<py::object>(value);
        }
        out.push_back(std::move(entry));
    }
    return out;
}

std::vector<MetadataMap>
ContainerRegistryWrapper::findInstanceContainersMetadata(
    const std::string& type,
    const std::string& definition,
    const std::string& variant,
    const std::string& material,
    const std::string& brand,
    const std::string& guid,
    bool global_quality) const
{
    py::gil_scoped_acquire gil;
    py::kwargs query;
    if (!type.empty())
        query["type"] = type;
    if (!definition.empty())
        query["definition"] = definition;
    if (!variant.empty())
        query["variant"] = variant;
    if (!material.empty())
        query["material"] = material;
    if (!brand.empty())
        query["brand"] = brand;
    if (!guid.empty())
        query["GUID"] = guid;
    if (global_quality)
        query["global_quality"] = "True";

    py::object result = registry_.attr("findInstanceContainersMetadata")(**query);
    std::vector<MetadataMap> out;
    out.reserve(py::len(result));
    for (py::handle item : result)
    {
        py::dict dict = py::cast<py::dict>(item);
        MetadataMap entry;
        for (auto [key, value] : dict)
        {
            std::string k = py::cast<std::string>(key);
            entry[k] = py::cast<py::object>(value);
        }
        out.push_back(std::move(entry));
    }
    return out;
}

std::vector<MetadataMap>
ContainerRegistryWrapper::findMaterialContainersMetadata(
    const std::string& definition,
    const std::string& variant_name,
    const std::string& material,
    const std::string& brand,
    const std::string& guid) const
{
    py::gil_scoped_acquire gil;
    py::kwargs query;
    query["type"] = "material";
    if (!definition.empty())
        query["definition"] = definition;
    if (!variant_name.empty())
        query["variant_name"] = variant_name;
    if (!material.empty())
        query["material"] = material;
    if (!brand.empty())
        query["brand"] = brand;
    if (!guid.empty())
        query["GUID"] = guid;

    py::object result = registry_.attr("findInstanceContainersMetadata")(**query);
    std::vector<MetadataMap> out;
    out.reserve(py::len(result));
    for (py::handle item : result)
    {
        py::dict dict = py::cast<py::dict>(item);
        MetadataMap entry;
        for (auto [key, value] : dict)
        {
            std::string k = py::cast<std::string>(key);
            entry[k] = py::cast<py::object>(value);
        }
        out.push_back(std::move(entry));
    }
    return out;
}

void ContainerRegistryWrapper::invalidateCache()
{
    py::gil_scoped_acquire gil;
    metadata_cache_.clear();
}

} // namespace native
} // namespace cura
