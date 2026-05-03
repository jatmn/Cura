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
             py::arg("global_quality") = false,
             py::arg("quality_type") = "",
             py::arg("hardware_type") = "")
        .def("invalidateCache", &cura::native::ContainerRegistryWrapper::invalidateCache);

    cura::native::registerTreeNodes(m);
}

namespace cura {
namespace native {

namespace {

py::object current_registry()
{
    py::object ContainerRegistry = py::module_::import("UM.Settings.ContainerRegistry").attr("ContainerRegistry");
    return ContainerRegistry.attr("getInstance")();
}

MetadataMap metadata_from_py_dict(const py::dict& dict)
{
    MetadataMap entry;
    for (auto [key, value] : dict)
    {
        entry[py::cast<std::string>(key)] = py::cast<py::object>(value);
    }
    return entry;
}

}

ContainerRegistryWrapper::ContainerRegistryWrapper()
{
    py::gil_scoped_acquire gil;
    refreshRegistry();
}

void ContainerRegistryWrapper::cacheMetadata(const MetadataMap& metadata) const
{
    auto id_it = metadata.find("id");
    if (id_it == metadata.end() || id_it->second.is_none())
    {
        return;
    }

    const std::string container_id = py::cast<std::string>(py::str(id_it->second));
    if (metadata_cache_.find(container_id) == metadata_cache_.end())
    {
        metadata_order_.push_back(container_id);
    }
    metadata_cache_[container_id] = metadata;
}

void ContainerRegistryWrapper::refreshRegistry() const
{
    py::object current = current_registry();
    if (!current.is_none())
    {
        registry_ = current;
    }
}

void ContainerRegistryWrapper::ensureMetadataLoaded() const
{
    py::gil_scoped_acquire gil;
    refreshRegistry();
    if (metadata_loaded_)
    {
        return;
    }

    py::object metadata_obj = registry_.attr("metadata");
    py::dict metadata_dict = py::cast<py::dict>(metadata_obj);
    metadata_order_.reserve(metadata_order_.size() + py::len(metadata_dict));

    for (auto [key, value] : metadata_dict)
    {
        (void) key;
        cacheMetadata(metadata_from_py_dict(py::cast<py::dict>(value)));
    }

    metadata_loaded_ = true;
}

void ContainerRegistryWrapper::upsertMetadataForId(const std::string& id) const
{
    py::gil_scoped_acquire gil;
    refreshRegistry();
    ensureMetadataLoaded();

    py::dict metadata_dict = py::cast<py::dict>(registry_.attr("metadata"));
    py::str id_key(id);
    if (!metadata_dict.contains(id_key))
    {
        metadata_cache_.erase(id);
        metadata_order_.erase(std::remove(metadata_order_.begin(), metadata_order_.end(), id), metadata_order_.end());
        return;
    }

    if (metadata_cache_.find(id) == metadata_cache_.end())
    {
        metadata_order_.push_back(id);
    }
    metadata_cache_[id] = metadata_from_py_dict(py::cast<py::dict>(metadata_dict[id_key]));
}

std::vector<MetadataMap>
ContainerRegistryWrapper::findContainersMetadata(const std::string& id) const
{
    std::vector<MetadataMap> out;
    const MetadataMap* metadata = metadataForId(id);
    if (metadata != nullptr)
    {
        out.push_back(*metadata);
    }
    return out;
}

std::vector<MetadataMap>
ContainerRegistryWrapper::findContainersMetadataByTypeAndDefinition(
    const std::string& type,
    const std::string& definition) const
{
    py::gil_scoped_acquire gil;
    refreshRegistry();
    py::kwargs query;
    if (!type.empty())
        query["type"] = type;
    if (!definition.empty())
        query["definition"] = definition;

    py::object result = registry_.attr("findContainersMetadata")(**query);
    std::vector<MetadataMap> out;
    out.reserve(py::len(result));
    for (py::handle item : result)
    {
        MetadataMap entry = metadata_from_py_dict(py::cast<py::dict>(item));
        cacheMetadata(entry);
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
    bool global_quality,
    const std::string& quality_type,
    const std::string& hardware_type) const
{
    py::gil_scoped_acquire gil;
    refreshRegistry();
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
    if (!quality_type.empty())
        query["quality_type"] = quality_type;
    if (!hardware_type.empty())
        query["hardware_type"] = hardware_type;

    py::object result = registry_.attr("findInstanceContainersMetadata")(**query);
    std::vector<MetadataMap> out;
    out.reserve(py::len(result));
    for (py::handle item : result)
    {
        MetadataMap entry = metadata_from_py_dict(py::cast<py::dict>(item));
        cacheMetadata(entry);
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
    refreshRegistry();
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
        MetadataMap entry = metadata_from_py_dict(py::cast<py::dict>(item));
        cacheMetadata(entry);
        out.push_back(std::move(entry));
    }
    return out;
}

const MetadataMap* ContainerRegistryWrapper::metadataForId(const std::string& id) const
{
    ensureMetadataLoaded();
    auto it = metadata_cache_.find(id);
    if (it == metadata_cache_.end())
    {
        py::gil_scoped_acquire gil;
        refreshRegistry();
        py::list result = py::cast<py::list>(registry_.attr("findContainersMetadata")(py::arg("id") = id));
        if (py::len(result) == 0)
        {
            return nullptr;
        }

        py::dict metadata_dict = py::cast<py::dict>(registry_.attr("metadata"));
        py::str id_key(id);
        if (metadata_dict.contains(id_key))
        {
            cacheMetadata(metadata_from_py_dict(py::cast<py::dict>(metadata_dict[id_key])));
        }
        else
        {
            cacheMetadata(metadata_from_py_dict(py::cast<py::dict>(result[0])));
        }
        it = metadata_cache_.find(id);
    }
    return &it->second;
}

py::dict ContainerRegistryWrapper::liveMetadataDictForId(const std::string& id) const
{
    py::gil_scoped_acquire gil;
    refreshRegistry();

    py::dict metadata_dict = py::cast<py::dict>(registry_.attr("metadata"));
    py::str id_key(id);
    if (metadata_dict.contains(id_key))
    {
        upsertMetadataForId(id);
        return py::cast<py::dict>(metadata_dict[id_key]);
    }

    py::list result = py::cast<py::list>(registry_.attr("findContainersMetadata")(py::arg("id") = id));
    if (py::len(result) == 0)
    {
        return py::dict();
    }

    metadata_dict = py::cast<py::dict>(registry_.attr("metadata"));
    if (metadata_dict.contains(id_key))
    {
        upsertMetadataForId(id);
        return py::cast<py::dict>(metadata_dict[id_key]);
    }

    return py::cast<py::dict>(result[0]);
}

void ContainerRegistryWrapper::onContainerAdded(const std::string& id)
{
    upsertMetadataForId(id);
}

void ContainerRegistryWrapper::onContainerRemoved(const std::string& id)
{
    ensureMetadataLoaded();
    metadata_cache_.erase(id);
    metadata_order_.erase(std::remove(metadata_order_.begin(), metadata_order_.end(), id), metadata_order_.end());
}

void ContainerRegistryWrapper::onContainerMetaDataChanged(const std::string& id)
{
    upsertMetadataForId(id);
}

void ContainerRegistryWrapper::invalidateCache()
{
    py::gil_scoped_acquire gil;
    metadata_cache_.clear();
    metadata_order_.clear();
    metadata_loaded_ = false;
}

} // namespace native
} // namespace cura
