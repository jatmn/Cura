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
class IntentNode;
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
    bool supports_abstract_color = false;
    std::string quality_definition;
    std::vector<std::string> exclude_materials;
    std::string preferred_variant_name;
    std::string preferred_material;
    std::string preferred_quality_type;

    // variant_name → VariantNode (owned)
    std::unordered_map<std::string, std::unique_ptr<VariantNode>> variants;
    std::vector<std::string> variant_order;
    // quality_type → QualityNode (global qualities, owned)
    std::unordered_map<std::string, std::unique_ptr<QualityNode>> global_qualities;
    std::vector<std::string> global_quality_order;

    // Load variants + global qualities from ContainerRegistry
    void loadAll(ContainerRegistryWrapper& registry);
    std::unique_ptr<MachineNode> clone() const;
};

// Variant node — child of MachineNode
class VariantNode : public NodeBase {
public:
    MachineNode* machine = nullptr;  // parent pointer
    std::string variant_name;

    // material base_file → MaterialNode (owned)
    std::unordered_map<std::string, std::unique_ptr<MaterialNode>> materials;
    std::vector<std::string> material_order;

    // Load materials from ContainerRegistry
    void loadAll(ContainerRegistryWrapper& registry);
    std::unique_ptr<VariantNode> clone() const;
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
    std::vector<std::string> quality_order;

    // Load qualities with fallback cascade
    void loadAllQualities(ContainerRegistryWrapper& registry);
    std::unique_ptr<MaterialNode> clone() const;
};

class IntentNode : public NodeBase {
public:
    std::string intent_category;
    pybind11::dict metadata;

    pybind11::object getContainer() const;
    pybind11::dict getMetadata() const;
    pybind11::object getMetaDataEntry(const std::string& key, pybind11::object default_value) const;
    static std::shared_ptr<IntentNode> create(const std::string& intent_id, const std::string& category);

private:
    mutable pybind11::object container_;
};

// Quality node — child of MachineNode (global) or MaterialNode
class QualityNode : public NodeBase {
public:
    pybind11::object parent_node;  // either MachineNode* or MaterialNode* as py::object
    std::string quality_type;
    std::string quality_id;
    bool is_global = false;
    pybind11::dict metadata;

    pybind11::object getContainer() const;
    void configureIntents(std::vector<MetadataMap> intents_metadata, bool global_quality);
    pybind11::dict getIntents() const;
    pybind11::object getMetaDataEntry(const std::string& key, pybind11::object default_value) const;
    static std::unique_ptr<QualityNode> create(const std::string& qid, pybind11::object parent);
    std::unique_ptr<QualityNode> clone() const;

private:
    mutable pybind11::object container_;
    mutable pybind11::dict intents_;
    mutable bool intents_loaded_ = false;
    std::vector<MetadataMap> intents_metadata_;
};

// The container tree singleton — owns all machine nodes
class ContainerTree {
public:
    static ContainerTree& instance();
    ContainerTree(const ContainerTree&) = delete;
    ContainerTree& operator=(const ContainerTree&) = delete;

    // Lazy machine node lookup — mirrors Python _MachineNodeMap.__getitem__
    MachineNode* getMachineNode(const std::string& definition_id);
    MachineNode* cloneMachineNode(const std::string& definition_id);

    bool containsMachineDefinition(const std::string& definition_id) const;
    bool isMachineCached(const std::string& definition_id) const;

    // Active-printer-first quality groups — mirrors Python getCurrentQualityGroups()
    pybind11::dict getCurrentQualityGroups();
    pybind11::list getCurrentQualityChangesGroups();

    // Called from Python signal handler when container removed/changed
    void onContainerRemoved(const std::string& container_id);
    void onContainerMetaDataChanged(const std::string& container_id);

    // Invalidate all caches
    void invalidateAll();

    ContainerRegistryWrapper& registry() { return registry_; }
    ~ContainerTree() = default;

private:
    ContainerTree();

    pybind11::object getActiveGlobalStack() const;

    std::unordered_map<std::string, std::unique_ptr<MachineNode>> machines_;
    ContainerRegistryWrapper registry_;
};

void emitMaterialChangedForLoadedMachines(pybind11::object machines_mapping,
                                          pybind11::object emitter,
                                          pybind11::object container);

void registerTreeNodes(pybind11::module_& module);

} // namespace native
} // namespace cura
