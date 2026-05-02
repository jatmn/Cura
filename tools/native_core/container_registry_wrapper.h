// container_registry_wrapper.h
#pragma once
#include <string>
#include <vector>
#include <unordered_map>
#include <pybind11/pybind11.h>

namespace cura {
namespace native {

using MetadataMap = std::unordered_map<std::string, pybind11::object>;

class ContainerRegistryWrapper {
public:
    ContainerRegistryWrapper();

    std::vector<MetadataMap>
    findContainersMetadata(const std::string& id) const;

    std::vector<MetadataMap>
    findContainersMetadataByTypeAndDefinition(
        const std::string& type,
        const std::string& definition) const;

    std::vector<MetadataMap>
    findInstanceContainersMetadata(
        const std::string& type,
        const std::string& definition = "",
        const std::string& variant = "",
        const std::string& material = "",
        const std::string& brand = "",
        const std::string& guid = "",
        bool global_quality = false,
        const std::string& quality_type = "",
        const std::string& hardware_type = "") const;

    std::vector<MetadataMap>
    findMaterialContainersMetadata(
        const std::string& definition = "",
        const std::string& variant_name = "",
        const std::string& material = "",
        const std::string& brand = "",
        const std::string& guid = "") const;

    void invalidateCache();

private:
    mutable pybind11::object registry_;
    mutable std::unordered_map<std::string, pybind11::object> metadata_cache_;
};

// Forward declarations for tree node classes
class MachineNode;
class VariantNode;
class MaterialNode;
class QualityNode;
class ContainerTree;

} // namespace native
} // namespace cura
