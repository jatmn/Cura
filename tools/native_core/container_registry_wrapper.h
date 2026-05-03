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

    const MetadataMap* metadataForId(const std::string& id) const;
    pybind11::dict liveMetadataDictForId(const std::string& id) const;
    void onContainerAdded(const std::string& id);
    void onContainerRemoved(const std::string& id);
    void onContainerMetaDataChanged(const std::string& id);
    void invalidateCache();

private:
    void cacheMetadata(const MetadataMap& metadata) const;
    void refreshRegistry() const;
    void ensureMetadataLoaded() const;
    void upsertMetadataForId(const std::string& id) const;

    mutable pybind11::object registry_;
    mutable std::unordered_map<std::string, MetadataMap> metadata_cache_;
    mutable std::vector<std::string> metadata_order_;
    mutable bool metadata_loaded_ = false;
};

// Forward declarations for tree node classes
class MachineNode;
class VariantNode;
class MaterialNode;
class QualityNode;
class ContainerTree;

} // namespace native
} // namespace cura
