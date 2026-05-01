// tree_nodes.h
#pragma once
#include <string>
#include <vector>
#include <unordered_map>
#include <unordered_set>
#include <memory>
#include <pybind11/pybind11.h>
#include "container_registry_wrapper.h"

namespace cura {
namespace native {

class QualityNode;
class MaterialNode;
class VariantNode;

// Lazy-loaded node base
class NodeBase {
public:
    NodeBase() = default;
    NodeBase(const NodeBase&) = delete;
    NodeBase& operator=(const NodeBase&) = delete;
    std::string container_id;
    bool is_loaded = false;

    virtual ~NodeBase() = default;
};

// Machine node — top level, lazy-loads variants + global qualities
class MachineNode : public NodeBase {
public:
    std::string definition_id;
    bool has_materials = true;
    bool has_variants = false;
    bool has_machine_quality = false;
    std::string quality_definition;
    std::vector<std::string> exclude_materials;
    std::string preferred_variant_name;
    std::string preferred_material;
    std::string preferred_quality_type;

    // variant_name → VariantNode (owned)
    std::unordered_map<std::string, std::unique_ptr<VariantNode>> variants;
    // quality_type → QualityNode (global qualities, owned)
    std::unordered_map<std::string, std::unique_ptr<QualityNode>> global_qualities;

    // Load variants + global qualities from ContainerRegistry
    void loadAll(ContainerRegistryWrapper& registry);
};

// Variant node — child of MachineNode
class VariantNode : public NodeBase {
public:
    MachineNode* machine = nullptr;  // parent pointer
    std::string variant_name;

    // material base_file → MaterialNode (owned)
    std::unordered_map<std::string, std::unique_ptr<MaterialNode>> materials;

    // Load materials from ContainerRegistry
    void loadAll(ContainerRegistryWrapper& registry);
};

// Material node — child of VariantNode
class MaterialNode : public NodeBase {
public:
    VariantNode* variant = nullptr;  // parent pointer
    std::string base_file;
    std::string material_type;
    std::string brand;
    std::string guid;

    // quality_type → QualityNode (owned)
    std::unordered_map<std::string, std::unique_ptr<QualityNode>> qualities;

    // Load qualities with fallback cascade
    void loadAllQualities(ContainerRegistryWrapper& registry);
};

// Quality node — child of MachineNode (global) or MaterialNode
class QualityNode : public NodeBase {
public:
    pybind11::object parent_node;  // either MachineNode* or MaterialNode* as py::object
    std::string quality_type;
    std::string quality_id;
    pybind11::dict metadata;

    pybind11::object getContainer() const;
    pybind11::object getMetaDataEntry(const std::string& key, pybind11::object default_value) const;
    static std::unique_ptr<QualityNode> create(const std::string& qid, pybind11::object parent);

private:
    mutable pybind11::object container_;
};

// The container tree singleton — owns all machine nodes
class ContainerTree {
public:
    static ContainerTree& instance();
    ContainerTree(const ContainerTree&) = delete;
    ContainerTree& operator=(const ContainerTree&) = delete;

    // Lazy machine node lookup — mirrors Python _MachineNodeMap.__getitem__
    MachineNode* getMachineNode(const std::string& definition_id);

    // Active-printer-first quality groups — mirrors Python getCurrentQualityGroups()
    pybind11::dict getCurrentQualityGroups();

    // Called from Python signal handler when container removed/changed
    void onContainerRemoved(const std::string& container_id);
    void onContainerMetaDataChanged(const std::string& container_id);

    // Invalidate all caches
    void invalidateAll();

    ContainerRegistryWrapper& registry() { return registry_; }
    ~ContainerTree() = default;

private:
    ContainerTree();

    // Active printer resolution (calls back to Python CuraApplication)
    pybind11::object getActiveGlobalStack();

    std::unordered_map<std::string, std::unique_ptr<MachineNode>> machines_;
    ContainerRegistryWrapper registry_;
    pybind11::object cura_application_;  // Python CuraApplication.getInstance()
};

void registerTreeNodes(pybind11::module_& module);

} // namespace native
} // namespace cura
