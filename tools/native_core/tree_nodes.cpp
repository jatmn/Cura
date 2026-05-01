// tree_nodes.cpp
#include "tree_nodes.h"
#include "container_registry_wrapper.h"
#include <string>
#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <unordered_map>
#include <vector>

namespace py = pybind11;

namespace cura {
namespace native {

void registerTreeNodes(py::module_& m)
{
    // Expose MachineNode
    py::class_<cura::native::MachineNode>(m, "MachineNode")
        .def(py::init<>())
        .def_readwrite("container_id", &cura::native::MachineNode::container_id)
        .def_readwrite("definition_id", &cura::native::MachineNode::definition_id)
        .def_readwrite("has_materials", &cura::native::MachineNode::has_materials)
        .def_readwrite("has_variants", &cura::native::MachineNode::has_variants)
        .def_readwrite("has_machine_quality", &cura::native::MachineNode::has_machine_quality)
        .def_readwrite("quality_definition", &cura::native::MachineNode::quality_definition)
        .def_readwrite("is_loaded", &cura::native::MachineNode::is_loaded)
        .def("loadAll", &cura::native::MachineNode::loadAll, py::arg("registry"));

    // Expose VariantNode
    py::class_<cura::native::VariantNode>(m, "VariantNode")
        .def(py::init<>())
        .def_readwrite("container_id", &cura::native::VariantNode::container_id)
        .def_readwrite("variant_name", &cura::native::VariantNode::variant_name)
        .def_readwrite("is_loaded", &cura::native::VariantNode::is_loaded)
        .def("loadAll", &cura::native::VariantNode::loadAll, py::arg("registry"));

    // Expose MaterialNode
    py::class_<cura::native::MaterialNode>(m, "MaterialNode")
        .def(py::init<>())
        .def_readwrite("container_id", &cura::native::MaterialNode::container_id)
        .def_readwrite("base_file", &cura::native::MaterialNode::base_file)
        .def_readwrite("material_type", &cura::native::MaterialNode::material_type)
        .def_readwrite("brand", &cura::native::MaterialNode::brand)
        .def_readwrite("guid", &cura::native::MaterialNode::guid)
        .def_readwrite("is_loaded", &cura::native::MaterialNode::is_loaded)
        .def("loadAllQualities", &cura::native::MaterialNode::loadAllQualities, py::arg("registry"));

    // Expose QualityNode
    py::class_<cura::native::QualityNode>(m, "QualityNode")
        .def(py::init<>())
        .def_readwrite("container_id", &cura::native::QualityNode::container_id)
        .def_readwrite("quality_type", &cura::native::QualityNode::quality_type)
        .def_readwrite("quality_id", &cura::native::QualityNode::quality_id)
        .def_readwrite("is_loaded", &cura::native::QualityNode::is_loaded)
        .def_readwrite("metadata", &cura::native::QualityNode::metadata)
        .def_property_readonly("container", &cura::native::QualityNode::getContainer)
        .def("getMetaDataEntry", &cura::native::QualityNode::getMetaDataEntry, py::arg("key"), py::arg("default") = py::none());

    // Expose ContainerTree
    py::class_<cura::native::ContainerTree>(m, "ContainerTree")
        .def_static("instance", &cura::native::ContainerTree::instance, py::return_value_policy::reference_internal)
        .def("getMachineNode", &cura::native::ContainerTree::getMachineNode, py::return_value_policy::reference_internal)
        .def("getCurrentQualityGroups", &cura::native::ContainerTree::getCurrentQualityGroups)
        .def("onContainerRemoved", &cura::native::ContainerTree::onContainerRemoved)
        .def("onContainerMetaDataChanged", &cura::native::ContainerTree::onContainerMetaDataChanged)
        .def("invalidateAll", &cura::native::ContainerTree::invalidateAll);
}

// ===================== QualityNode =====================

std::string metadata_string(const MetadataMap& metadata, const std::string& key, const std::string& fallback = "")
{
    auto it = metadata.find(key);
    if (it == metadata.end() || it->second.is_none())
    {
        return fallback;
    }
    return py::cast<std::string>(it->second);
}

bool metadata_bool(const MetadataMap& metadata, const std::string& key, bool fallback = false)
{
    auto it = metadata.find(key);
    if (it == metadata.end() || it->second.is_none())
    {
        return fallback;
    }
    if (py::isinstance<py::bool_>(it->second))
    {
        return py::cast<bool>(it->second);
    }
    if (py::isinstance<py::str>(it->second))
    {
        std::string value = py::cast<std::string>(it->second);
        std::transform(value.begin(), value.end(), value.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
        return value == "true" || value == "1" || value == "yes";
    }
    return py::cast<bool>(it->second);
}

std::unique_ptr<QualityNode> make_quality_node(const MetadataMap& quality_meta, py::object parent)
{
    auto node = QualityNode::create(metadata_string(quality_meta, "id", "empty_quality"), parent);
    node->quality_type = metadata_string(quality_meta, "quality_type", node->quality_id);
    for (const auto& [key, value] : quality_meta)
    {
        node->metadata[py::str(key)] = value;
    }
    return node;
}

py::object QualityNode::getContainer() const
{
    if (container_ && !container_.is_none())
    {
        return container_;
    }

    py::object ContainerRegistry = py::module_::import("UM.Settings.ContainerRegistry").attr("ContainerRegistry");
    py::object registry = ContainerRegistry.attr("getInstance")();
    py::list containers = registry.attr("findInstanceContainers")(py::arg("id") = container_id);
    if (py::len(containers) == 0)
    {
        return py::none();
    }
    container_ = py::reinterpret_borrow<py::object>(containers[0]);
    return container_;
}

py::object QualityNode::getMetaDataEntry(const std::string& key, py::object default_value) const
{
    if (metadata.contains(py::str(key)))
    {
        return metadata[py::str(key)];
    }
    return default_value;
}

std::string metadata_entry_string(py::object metadata_owner, const char* key)
{
    if (metadata_owner.is_none())
    {
        return "";
    }
    py::object value = metadata_owner.attr("getMetaDataEntry")(key);
    if (value.is_none())
    {
        return "";
    }
    return py::cast<std::string>(value);
}

std::unique_ptr<QualityNode> QualityNode::create(const std::string& qid, py::object parent)
{
    auto node = std::make_unique<QualityNode>();
    node->quality_id = qid;
    node->parent_node = parent;
    node->container_id = qid;
    node->container_ = py::none();
    return node;
}

// ===================== MachineNode =====================

void MachineNode::loadAll(ContainerRegistryWrapper& registry)
{
    if (is_loaded)
    {
        return;
    }
    is_loaded = true;

    if (!has_variants)
    {
        // Create implicit "empty" variant
        auto variant_node = std::make_unique<VariantNode>();
        variant_node->container_id = "empty_variant";
        variant_node->variant_name = "empty";
        variant_node->machine = this;
        variants["empty"] = std::move(variant_node);
    }
    else
    {
        // Find all nozzle variants for this machine
        auto variant_results = registry.findInstanceContainersMetadata(
            /*type*/ "variant",
            /*definition*/ container_id,
            /*variant*/ "",
            /*material*/ "",
            /*brand*/ "",
            /*guid*/ "",
            /*global_quality*/ false
        );

        for (auto& variant_meta : variant_results)
        {
            auto it = variant_meta.find("name");
            if (it == variant_meta.end())
                continue;
            std::string variant_name = py::cast<std::string>(it->second);
            if (variants.find(variant_name) == variants.end())
            {
                auto variant_node = std::make_unique<VariantNode>();
                auto id_it = variant_meta.find("id");
                variant_node->container_id = (id_it != variant_meta.end()) ? py::cast<std::string>(id_it->second) : variant_name;
                variant_node->variant_name = variant_name;
                variant_node->machine = this;
                variants[variant_name] = std::move(variant_node);
            }
        }

        if (variants.empty())
        {
            auto variant_node = std::make_unique<VariantNode>();
            variant_node->container_id = "empty_variant";
            variant_node->variant_name = "empty";
            variant_node->machine = this;
            variants["empty"] = std::move(variant_node);
        }
    }

    // Load global qualities
    auto gq_result = registry.findInstanceContainersMetadata(
        /*type*/ "quality",
        /*definition*/ quality_definition,
        /*variant*/ "",
        /*material*/ "",
        /*brand*/ "",
        /*guid*/ "",
        /*global_quality*/ true
    );

    if (gq_result.empty())
    {
        gq_result = registry.findInstanceContainersMetadata(
            /*type*/ "quality",
            /*definition*/ "fdmprinter",
            /*variant*/ "",
            /*material*/ "",
            /*brand*/ "",
            /*guid*/ "",
            /*global_quality*/ true
        );
    }

    for (auto& quality_meta : gq_result)
    {
        auto qid_it = quality_meta.find("id");
        auto qt_it = quality_meta.find("quality_type");
        if (qid_it == quality_meta.end() || qt_it == quality_meta.end())
            continue;
        std::string qtype = py::cast<std::string>(qt_it->second);
        global_qualities[qtype] = make_quality_node(quality_meta, py::cast<py::object>(py::none()));
    }
}

// ===================== VariantNode =====================

void VariantNode::loadAll(ContainerRegistryWrapper& registry)
{
    if (is_loaded)
    {
        return;
    }
    is_loaded = true;

    // Query: fdmprinter materials
    auto fdm_materials = registry.findMaterialContainersMetadata(
        /*definition*/ "fdmprinter",
        /*variant_name*/ "",
        /*material*/ "",
        /*brand*/ "",
        /*guid*/ ""
    );

    // Query: machine-specific materials
    auto machine_materials = registry.findMaterialContainersMetadata(
        /*definition*/ machine->container_id,
        /*variant_name*/ "",
        /*material*/ "",
        /*brand*/ "",
        /*guid*/ ""
    );

    // Query: variant-specific materials
    auto variant_materials = registry.findMaterialContainersMetadata(
        /*definition*/ machine->container_id,
        /*variant_name*/ variant_name,
        /*material*/ "",
        /*brand*/ "",
        /*guid*/ ""
    );

    // Match Python's dict update order: global, machine, then variant metadata overrides.
    std::unordered_map<std::string, MetadataMap> materials_per_base_file;
    std::vector<std::vector<MetadataMap>*> material_sources = {&fdm_materials, &machine_materials, &variant_materials};
    for (auto* source : material_sources)
    {
        for (auto& mat_meta : *source)
        {
            auto bf_it = mat_meta.find("base_file");
            if (bf_it == mat_meta.end())
                continue;
            std::string base_file = py::cast<std::string>(bf_it->second);
            materials_per_base_file[base_file] = mat_meta;
        }
    }

    for (auto& [base_file, mat_meta] : materials_per_base_file)
    {
        auto bf_it = mat_meta.find("base_file");
        auto mt_it = mat_meta.find("material");
        auto br_it = mat_meta.find("brand");
        auto guid_it = mat_meta.find("GUID");
        auto id_it = mat_meta.find("id");

        if (bf_it == mat_meta.end())
            continue;

        if (materials.find(base_file) != materials.end())
            continue;

        auto mat_node = std::make_unique<MaterialNode>();
        mat_node->container_id = (id_it != mat_meta.end()) ? py::cast<std::string>(id_it->second) : base_file;
        mat_node->base_file = base_file;
        mat_node->material_type = (mt_it != mat_meta.end()) ? py::cast<std::string>(mt_it->second) : "";
        mat_node->brand = (br_it != mat_meta.end()) ? py::cast<std::string>(br_it->second) : "";
        mat_node->guid = (guid_it != mat_meta.end()) ? py::cast<std::string>(guid_it->second) : "";
        mat_node->variant = this;

        materials[base_file] = std::move(mat_node);
    }
}

// ===================== MaterialNode =====================

void MaterialNode::loadAllQualities(ContainerRegistryWrapper& registry)
{
    if (is_loaded)
    {
        return;
    }
    is_loaded = true;

    if (!variant->machine->has_machine_quality)
    {
        // Need global qualities from fdmprinter
        auto result = registry.findInstanceContainersMetadata(
            /*type*/ "quality",
            /*definition*/ "fdmprinter",
            /*variant*/ "",
            /*material*/ "",
            /*brand*/ "",
            /*guid*/ "",
            /*global_quality*/ false
        );
        for (auto& q : result)
        {
            auto qid_it = q.find("id");
            if (qid_it == q.end())
                continue;
            std::string qid = py::cast<std::string>(qid_it->second);
            qualities[qid] = make_quality_node(q, py::cast<py::object>(py::none()));
        }
    }
    else if (!variant->machine->has_materials)
    {
        auto result = registry.findInstanceContainersMetadata(
            /*type*/ "quality",
            /*definition*/ variant->machine->quality_definition,
            /*variant*/ "",
            /*material*/ "",
            /*brand*/ "",
            /*guid*/ "",
            /*global_quality*/ false
        );
        for (auto& q : result)
        {
            auto qid_it = q.find("id");
            if (qid_it == q.end())
                continue;
            std::string qid = py::cast<std::string>(qid_it->second);
            qualities[qid] = make_quality_node(q, py::cast<py::object>(py::none()));
        }
    }
    else
    {
        // Step 1: exact match
        std::vector<MetadataMap> exact_qualities;
        if (variant->machine->has_variants)
        {
            exact_qualities = registry.findInstanceContainersMetadata(
                /*type*/ "quality",
                /*definition*/ variant->machine->quality_definition,
                /*variant*/ variant->variant_name,
                /*material*/ base_file,
                /*brand*/ "",
                /*guid*/ "",
                /*global_quality*/ false
            );
        }
        else
        {
            exact_qualities = registry.findInstanceContainersMetadata(
                /*type*/ "quality",
                /*definition*/ variant->machine->quality_definition,
                /*variant*/ "",
                /*material*/ base_file,
                /*brand*/ "",
                /*guid*/ "",
                /*global_quality*/ false
            );
        }

        if (!exact_qualities.empty())
        {
            // Found exact qualities — build nodes directly
            for (auto& q : exact_qualities)
            {
                auto qid_it = q.find("id");
                if (qid_it == q.end())
                    continue;
                std::string qid = py::cast<std::string>(qid_it->second);
                qualities[qid] = make_quality_node(q, py::cast<py::object>(py::none()));
            }
            if (!qualities.empty())
            {
                is_loaded = true;
                return;
            }
        }

        // Step 2: qualities_any_material (no material filter)
        std::vector<MetadataMap> quals_any;
        if (variant->machine->has_variants)
        {
            quals_any = registry.findInstanceContainersMetadata(
                /*type*/ "quality",
                /*definition*/ variant->machine->quality_definition,
                /*variant*/ variant->variant_name,
                /*material*/ "",
                /*brand*/ "",
                /*guid*/ "",
                /*global_quality*/ false
            );
        }
        else
        {
            quals_any = registry.findInstanceContainersMetadata(
                /*type*/ "quality",
                /*definition*/ variant->machine->quality_definition,
                /*variant*/ "",
                /*material*/ "",
                /*brand*/ "",
                /*guid*/ "",
                /*global_quality*/ false
            );
        }

        // Steps 3-5: brand fallback
        auto right_brand_materials = registry.findMaterialContainersMetadata(
            /*definition*/ "",
            /*variant_name*/ "",
            /*material*/ material_type,
            /*brand*/ brand,
            /*guid*/ ""
        );
        std::unordered_set<std::string> right_brand_bases;
        for (auto& m : right_brand_materials)
        {
            auto bf_it = m.find("base_file");
            if (bf_it != m.end())
                right_brand_bases.insert(py::cast<std::string>(bf_it->second));
        }

        std::vector<MetadataMap> brand_fallback_qualities;
        for (auto& q : quals_any)
        {
            auto mat_it = q.find("material");
            if (mat_it == q.end())
                continue;
            std::string mat_base = py::cast<std::string>(mat_it->second);
            if (right_brand_bases.count(mat_base))
                brand_fallback_qualities.push_back(q);
        }

        if (!brand_fallback_qualities.empty())
        {
            for (auto& q : brand_fallback_qualities)
            {
                auto qid_it = q.find("id");
                if (qid_it == q.end())
                    continue;
                std::string qid = py::cast<std::string>(qid_it->second);
                qualities[qid] = make_quality_node(q, py::cast<py::object>(py::none()));
            }
            if (!qualities.empty())
            {
                is_loaded = true;
                return;
            }
        }

        // Steps 6-7: type-only fallback
        auto type_materials = registry.findMaterialContainersMetadata(
            /*definition*/ "",
            /*variant_name*/ "",
            /*material*/ material_type,
            /*brand*/ "",
            /*guid*/ ""
        );
        std::unordered_set<std::string> type_bases;
        for (auto& m : type_materials)
        {
            auto bf_it = m.find("base_file");
            if (bf_it != m.end())
                type_bases.insert(py::cast<std::string>(bf_it->second));
        }

        std::vector<MetadataMap> type_fallback_qualities;
        for (auto& q : quals_any)
        {
            auto mat_it = q.find("material");
            if (mat_it == q.end())
                continue;
            std::string mat_base = py::cast<std::string>(mat_it->second);
            if (type_bases.count(mat_base))
                type_fallback_qualities.push_back(q);
        }

        if (!type_fallback_qualities.empty())
        {
            for (auto& q : type_fallback_qualities)
            {
                auto qid_it = q.find("id");
                if (qid_it == q.end())
                    continue;
                std::string qid = py::cast<std::string>(qid_it->second);
                qualities[qid] = make_quality_node(q, py::cast<py::object>(py::none()));
            }
            if (!qualities.empty())
            {
                is_loaded = true;
                return;
            }
        }

        // Step 8: GUID-based
        auto guid_materials = registry.findMaterialContainersMetadata(
            /*definition*/ "",
            /*variant_name*/ "",
            /*material*/ "",
            /*brand*/ "",
            /*guid*/ guid
        );
        std::unordered_set<std::string> guid_bases;
        for (auto& m : guid_materials)
        {
            auto bf_it = m.find("base_file");
            if (bf_it != m.end())
                guid_bases.insert(py::cast<std::string>(bf_it->second));
        }

        std::vector<MetadataMap> guid_fallback_qualities;
        for (auto& q : quals_any)
        {
            auto mat_it = q.find("material");
            if (mat_it == q.end())
                continue;
            std::string mat_base = py::cast<std::string>(mat_it->second);
            if (guid_bases.count(mat_base))
                guid_fallback_qualities.push_back(q);
        }

        if (!guid_fallback_qualities.empty())
        {
            for (auto& q : guid_fallback_qualities)
            {
                auto qid_it = q.find("id");
                if (qid_it == q.end())
                    continue;
                std::string qid = py::cast<std::string>(qid_it->second);
                qualities[qid] = make_quality_node(q, py::cast<py::object>(py::none()));
            }
            if (!qualities.empty())
            {
                is_loaded = true;
                return;
            }
        }

        // Step 9: global_quality fallback
        auto global_qualities = registry.findInstanceContainersMetadata(
            /*type*/ "quality",
            /*definition*/ variant->machine->quality_definition,
            /*variant*/ "",
            /*material*/ "",
            /*brand*/ "",
            /*guid*/ "",
            /*global_quality*/ true
        );

        for (auto& q : global_qualities)
        {
            auto qid_it = q.find("id");
            if (qid_it == q.end())
                continue;
            std::string qid = py::cast<std::string>(qid_it->second);
            qualities[qid] = make_quality_node(q, py::cast<py::object>(py::none()));
        }
    }

    if (qualities.empty())
    {
        qualities["empty_quality"] = QualityNode::create("empty_quality", py::cast<py::object>(py::none()));
    }

    is_loaded = true;
}

// ===================== ContainerTree =====================

ContainerTree::ContainerTree()
{
    py::gil_scoped_acquire gil;
    py::object CuraApplication = py::module_::import("cura.CuraApplication").attr("CuraApplication");
    cura_application_ = CuraApplication.attr("getInstance")();
}

ContainerTree& ContainerTree::instance()
{
    static ContainerTree instance;
    return instance;
}

MachineNode* ContainerTree::getMachineNode(const std::string& definition_id)
{
    auto it = machines_.find(definition_id);
    if (it != machines_.end())
    {
        return it->second.get();
    }

    // Lazy create MachineNode
    py::gil_scoped_acquire gil;
    auto machine_node = std::make_unique<MachineNode>();
    machine_node->container_id = definition_id;
    machine_node->definition_id = definition_id;

    // Query machine metadata from registry
    auto meta_results = registry_.findContainersMetadata(definition_id);
    if (!meta_results.empty())
    {
        auto& meta = meta_results[0];
        machine_node->has_materials = metadata_bool(meta, "has_materials", true);

        machine_node->has_variants = metadata_bool(meta, "has_variants", false);

        machine_node->has_machine_quality = metadata_bool(meta, "has_machine_quality", false);

        auto qd_it = meta.find("quality_definition");
        if (machine_node->has_machine_quality && qd_it != meta.end())
            machine_node->quality_definition = py::cast<std::string>(qd_it->second);
        else
            machine_node->quality_definition = machine_node->has_machine_quality ? definition_id : "fdmprinter";
    }
    else
    {
        machine_node->quality_definition = "fdmprinter";
    }

    MachineNode* ptr = machine_node.get();
    machines_[definition_id] = std::move(machine_node);
    return ptr;
}

pybind11::dict ContainerTree::getCurrentQualityGroups()
{
    py::gil_scoped_acquire gil;
    py::object global_stack = cura_application_.attr("getGlobalContainerStack")();
    if (global_stack.is_none())
    {
        return py::dict();
    }

    py::list extruder_list = global_stack.attr("extruderList");
    if (py::len(extruder_list) == 0)
    {
        return py::dict();
    }

    py::object machine_definition = global_stack.attr("definition");
    std::string machine_definition_id = py::cast<std::string>(machine_definition.attr("getId")());
    MachineNode* machine_node = getMachineNode(machine_definition_id);
    machine_node->loadAll(registry_);

    std::vector<std::unordered_map<std::string, QualityNode*>> qualities_per_extruder(py::len(extruder_list));
    std::vector<bool> extruder_enabled(py::len(extruder_list), true);

    for (py::ssize_t extruder_index = 0; extruder_index < py::len(extruder_list); ++extruder_index)
    {
        py::object extruder_obj = py::reinterpret_borrow<py::object>(extruder_list[extruder_index]);
        extruder_enabled[extruder_index] = py::cast<bool>(extruder_obj.attr("isEnabled"));
        if (!extruder_enabled[extruder_index])
        {
            continue;
        }

        py::object variant = extruder_obj.attr("variant");
        py::object material = extruder_obj.attr("material");
        std::string variant_name = variant.is_none() ? "" : py::cast<std::string>(variant.attr("getName")());
        std::string material_base = metadata_entry_string(material, "base_file");

        VariantNode* variant_node = nullptr;
        auto var_it = machine_node->variants.find(variant_name);
        if (var_it != machine_node->variants.end())
        {
            variant_node = var_it->second.get();
        }
        else if (machine_node->has_variants && !variant_name.empty())
        {
            // Create a stub variant node if not found
            auto vn = std::make_unique<VariantNode>();
            vn->variant_name = variant_name;
            vn->machine = machine_node;
            vn->is_loaded = true;
            variant_node = vn.get();
            machine_node->variants[variant_name] = std::move(vn);
        }
        else
        {
            auto var_empty_it = machine_node->variants.find("empty");
            if (var_empty_it != machine_node->variants.end())
                variant_node = var_empty_it->second.get();
        }

        if (variant_node == nullptr)
            continue;

        variant_node->loadAll(registry_);

        MaterialNode* material_node = nullptr;
        if (!material_base.empty())
        {
            auto mat_it = variant_node->materials.find(material_base);
            if (mat_it != variant_node->materials.end())
            {
                material_node = mat_it->second.get();
            }
        }

        if (material_node == nullptr)
        {
            if (!variant_node->materials.empty())
            {
                material_node = variant_node->materials.begin()->second.get();
            }
        }

        if (material_node == nullptr)
            continue;

        material_node->loadAllQualities(registry_);

        if (variant_name.empty() || material_base.empty() ||
            machine_node->variants.find(variant_name) == machine_node->variants.end() ||
            variant_node->materials.find(material_base) == variant_node->materials.end())
        {
            for (auto& [quality_type, qnode] : machine_node->global_qualities)
                qualities_per_extruder[extruder_index][quality_type] = qnode.get();
        }
        else
        {
            for (auto& [quality_id, qnode] : material_node->qualities)
                qualities_per_extruder[extruder_index][qnode->quality_type] = qnode.get();
        }
    }

    py::object QualityGroup = py::module_::import("cura.Machines.QualityGroup").attr("QualityGroup");
    py::dict result;
    std::unordered_set<std::string> available_quality_types;
    bool initialized_available_types = false;

    for (const auto& [quality_type, global_quality_node] : machine_node->global_qualities)
    {
        py::object name = global_quality_node->getMetaDataEntry("name", py::str("Unnamed profile"));
        py::object quality_group = QualityGroup(name, quality_type);
        quality_group.attr("setGlobalNode")(py::cast(global_quality_node.get(), py::return_value_policy::reference));

        for (py::ssize_t extruder_index = 0; extruder_index < static_cast<py::ssize_t>(qualities_per_extruder.size()); ++extruder_index)
        {
            auto quality_it = qualities_per_extruder[extruder_index].find(quality_type);
            if (quality_it != qualities_per_extruder[extruder_index].end())
            {
                quality_group.attr("setExtruderNode")(extruder_index, py::cast(quality_it->second, py::return_value_policy::reference));
            }
        }
        result[py::str(quality_type)] = quality_group;
    }

    for (py::ssize_t extruder_index = 0; extruder_index < static_cast<py::ssize_t>(qualities_per_extruder.size()); ++extruder_index)
    {
        if (!extruder_enabled[extruder_index])
        {
            continue;
        }
        if (!initialized_available_types)
        {
            for (const auto& [quality_type, qnode] : qualities_per_extruder[extruder_index])
            {
                available_quality_types.insert(quality_type);
            }
            initialized_available_types = true;
            continue;
        }
        for (auto it = available_quality_types.begin(); it != available_quality_types.end();)
        {
            if (qualities_per_extruder[extruder_index].find(*it) == qualities_per_extruder[extruder_index].end())
                it = available_quality_types.erase(it);
            else
                ++it;
        }
    }

    for (const auto& quality_type : available_quality_types)
    {
        if (result.contains(quality_type.c_str()))
        {
            result[py::str(quality_type)].attr("is_available") = true;
        }
    }

    return result;
}

void ContainerTree::onContainerRemoved(const std::string& container_id)
{
    py::gil_scoped_acquire gil;
    machines_.clear();  // Simple invalidation: clear all machines
}

void ContainerTree::onContainerMetaDataChanged(const std::string& container_id)
{
    py::gil_scoped_acquire gil;
    machines_.clear();
}

void ContainerTree::invalidateAll()
{
    py::gil_scoped_acquire gil;
    machines_.clear();
}

} // namespace native
} // namespace cura
