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

template <typename NodeMap>
void remember_node_order(const std::string& key, const NodeMap& nodes, std::vector<std::string>& order)
{
    if (nodes.find(key) == nodes.end())
    {
        order.push_back(key);
    }
}

template <typename NodeMap>
typename NodeMap::mapped_type::element_type* first_node_in_order(const NodeMap& nodes, const std::vector<std::string>& order)
{
    for (const auto& key : order)
    {
        auto it = nodes.find(key);
        if (it != nodes.end())
        {
            return it->second.get();
        }
    }
    if (nodes.empty())
    {
        return nullptr;
    }
    return nodes.begin()->second.get();
}

template <typename NodeMap>
py::dict ordered_node_dict(NodeMap& nodes, const std::vector<std::string>& order, const py::object& parent)
{
    py::dict result;
    std::unordered_set<std::string> emitted;
    emitted.reserve(order.size());
    for (const auto& key : order)
    {
        auto it = nodes.find(key);
        if (it == nodes.end())
        {
            continue;
        }
        emitted.insert(key);
        result[py::str(key)] = py::cast(it->second.get(), py::return_value_policy::reference_internal, parent);
    }
    for (auto& [key, node] : nodes)
    {
        if (emitted.find(key) != emitted.end())
        {
            continue;
        }
        result[py::str(key)] = py::cast(node.get(), py::return_value_policy::reference_internal, parent);
    }
    return result;
}

py::dict metadata_map_to_dict(const MetadataMap& metadata);

py::dict container_metadata_for_id(const std::string& container_id)
{
    const MetadataMap* metadata = ContainerTree::instance().registry().metadataForId(container_id);
    if (metadata != nullptr)
    {
        return metadata_map_to_dict(*metadata);
    }
    return py::dict();
}

py::object container_metadata_entry_for_id(const std::string& container_id, const std::string& key, py::object default_value)
{
    py::dict metadata = container_metadata_for_id(container_id);
    py::str key_obj(key);
    if (metadata.contains(key_obj))
    {
        return py::reinterpret_borrow<py::object>(metadata[key_obj]);
    }
    return default_value;
}

int container_metadata_int_for_id(const std::string& container_id, const std::string& key, int fallback = -1)
{
    py::object value = container_metadata_entry_for_id(container_id, key, py::none());
    if (value.is_none())
    {
        return fallback;
    }
    if (py::isinstance<py::int_>(value))
    {
        return py::cast<int>(value);
    }
    if (py::isinstance<py::str>(value))
    {
        return std::atoi(py::cast<std::string>(value).c_str());
    }
    return py::cast<int>(value);
}

void load_machine_node_deep(MachineNode& machine_node)
{
    ContainerRegistryWrapper& registry = ContainerTree::instance().registry();
    machine_node.loadAll(registry);
    for (auto& [variant_name, variant_node] : machine_node.variants)
    {
        (void) variant_name;
        variant_node->loadAll(registry);
        for (auto& [base_file, material_node] : variant_node->materials)
        {
            (void) base_file;
            material_node->loadAllQualities(registry);
        }
    }
}

void reset_machine_node(MachineNode* machine_node);

py::object load_container_by_id(const std::string& container_id);

void registerTreeNodes(py::module_& m)
{
    m.def("emitMaterialChangedForLoadedMachines", &cura::native::emitMaterialChangedForLoadedMachines,
        py::arg("machines_mapping"), py::arg("emitter"), py::arg("container"));

    // Expose MachineNode
    py::class_<cura::native::MachineNode>(m, "MachineNode")
        .def(py::init<>())
        .def_readwrite("container_id", &cura::native::MachineNode::container_id)
        .def_readwrite("definition_id", &cura::native::MachineNode::definition_id)
        .def_readwrite("has_materials", &cura::native::MachineNode::has_materials)
        .def_readwrite("has_variants", &cura::native::MachineNode::has_variants)
        .def_readwrite("has_machine_quality", &cura::native::MachineNode::has_machine_quality)
        .def_readwrite("supports_abstract_color", &cura::native::MachineNode::supports_abstract_color)
        .def_readwrite("quality_definition", &cura::native::MachineNode::quality_definition)
        .def_readwrite("exclude_materials", &cura::native::MachineNode::exclude_materials)
        .def_readwrite("preferred_variant_name", &cura::native::MachineNode::preferred_variant_name)
        .def_readwrite("preferred_material", &cura::native::MachineNode::preferred_material)
        .def_readwrite("preferred_quality_type", &cura::native::MachineNode::preferred_quality_type)
        .def_readwrite("is_loaded", &cura::native::MachineNode::is_loaded)
        .def_property_readonly("variants", [](cura::native::MachineNode& self) {
            load_machine_node_deep(self);
            py::object parent = py::cast(&self, py::return_value_policy::reference);
            return ordered_node_dict(self.variants, self.variant_order, parent);
        })
        .def_property_readonly("global_qualities", [](cura::native::MachineNode& self) {
            load_machine_node_deep(self);
            py::object parent = py::cast(&self, py::return_value_policy::reference);
            return ordered_node_dict(self.global_qualities, self.global_quality_order, parent);
        })
        .def_property_readonly("container", [](cura::native::MachineNode& self) {
            return load_container_by_id(self.container_id);
        })
        .def("getMetadata", [](cura::native::MachineNode& self) {
            return container_metadata_for_id(self.container_id);
        })
        .def("getMetaDataEntry", [](cura::native::MachineNode& self, const std::string& key, py::object default_value) {
            return container_metadata_entry_for_id(self.container_id, key, default_value);
        }, py::arg("key"), py::arg("default") = py::none())
        .def("preferredGlobalQuality", [](cura::native::MachineNode& self) -> py::object {
            load_machine_node_deep(self);
            auto it = self.global_qualities.find(self.preferred_quality_type);
            QualityNode* quality_node = it != self.global_qualities.end() ? it->second.get()
                : first_node_in_order(self.global_qualities, self.global_quality_order);
            if (quality_node == nullptr)
            {
                return py::none();
            }
            return py::cast(quality_node, py::return_value_policy::reference_internal, py::cast(&self, py::return_value_policy::reference));
        })
        .def("isExcludedMaterialBaseFile", [](const cura::native::MachineNode& self, const std::string& material_base_file) {
            for (const auto& exclude_material : self.exclude_materials)
            {
                if (!exclude_material.empty() && material_base_file.find(exclude_material) != std::string::npos)
                {
                    return true;
                }
            }
            return false;
        })
        .def("_loadAll", [](cura::native::MachineNode& self) {
            reset_machine_node(&self);
            load_machine_node_deep(self);
        })
        .def("loadAll", &cura::native::MachineNode::loadAll, py::arg("registry"));

    // Expose VariantNode
    py::class_<cura::native::VariantNode>(m, "VariantNode")
        .def(py::init<>())
        .def_readwrite("container_id", &cura::native::VariantNode::container_id)
        .def_readwrite("variant_name", &cura::native::VariantNode::variant_name)
        .def_readwrite("is_loaded", &cura::native::VariantNode::is_loaded)
        .def_property_readonly("machine", [](cura::native::VariantNode& self) -> py::object {
            if (self.machine == nullptr)
            {
                return py::none();
            }
            return py::cast(self.machine, py::return_value_policy::reference_internal, py::cast(&self, py::return_value_policy::reference));
        })
        .def_property_readonly("materials", [](cura::native::VariantNode& self) {
            ContainerRegistryWrapper& registry = ContainerTree::instance().registry();
            self.loadAll(registry);
            for (auto& [base_file, material_node] : self.materials)
            {
                (void) base_file;
                material_node->loadAllQualities(registry);
            }
            py::object parent = py::cast(&self, py::return_value_policy::reference);
            return ordered_node_dict(self.materials, self.material_order, parent);
        })
        .def_property_readonly("container", [](cura::native::VariantNode& self) {
            return load_container_by_id(self.container_id);
        })
        .def("getMetadata", [](cura::native::VariantNode& self) {
            return container_metadata_for_id(self.container_id);
        })
        .def("getMetaDataEntry", [](cura::native::VariantNode& self, const std::string& key, py::object default_value) {
            return container_metadata_entry_for_id(self.container_id, key, default_value);
        }, py::arg("key"), py::arg("default") = py::none())
        .def("preferredMaterial", [](cura::native::VariantNode& self, int approximate_diameter) -> py::object {
            ContainerRegistryWrapper& registry = ContainerTree::instance().registry();
            self.loadAll(registry);
            auto find_preferred = [&](const std::string& preferred_base_file) -> MaterialNode* {
                for (const auto& base_file : self.material_order)
                {
                    auto it = self.materials.find(base_file);
                    if (it == self.materials.end())
                    {
                        continue;
                    }
                    MaterialNode* material_node = it->second.get();
                    if (base_file == preferred_base_file &&
                        container_metadata_int_for_id(material_node->container_id, "approximate_diameter") == approximate_diameter)
                    {
                        return material_node;
                    }
                }
                for (auto& [base_file, material_node] : self.materials)
                {
                    if (base_file == preferred_base_file &&
                        container_metadata_int_for_id(material_node->container_id, "approximate_diameter") == approximate_diameter)
                    {
                        return material_node.get();
                    }
                }
                return nullptr;
            };

            MaterialNode* preferred = find_preferred(self.machine != nullptr ? self.machine->preferred_material : "");
            if (preferred == nullptr && approximate_diameter == 2 && self.machine != nullptr)
            {
                preferred = find_preferred(self.machine->preferred_material + "_175");
            }
            if (preferred == nullptr)
            {
                for (const auto& base_file : self.material_order)
                {
                    auto it = self.materials.find(base_file);
                    if (it == self.materials.end())
                    {
                        continue;
                    }
                    MaterialNode* material_node = it->second.get();
                    if (container_metadata_int_for_id(material_node->container_id, "approximate_diameter") == approximate_diameter)
                    {
                        preferred = material_node;
                        break;
                    }
                }
            }
            if (preferred == nullptr)
            {
                for (auto& [base_file, material_node] : self.materials)
                {
                    (void) base_file;
                    if (container_metadata_int_for_id(material_node->container_id, "approximate_diameter") == approximate_diameter)
                    {
                        preferred = material_node.get();
                        break;
                    }
                }
            }
            if (preferred == nullptr)
            {
                preferred = first_node_in_order(self.materials, self.material_order);
            }
            if (preferred == nullptr)
            {
                return py::none();
            }
            return py::cast(preferred, py::return_value_policy::reference_internal, py::cast(&self, py::return_value_policy::reference));
        }, py::arg("approximate_diameter"))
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
        .def_property_readonly("variant", [](cura::native::MaterialNode& self) -> py::object {
            if (self.variant == nullptr)
            {
                return py::none();
            }
            return py::cast(self.variant, py::return_value_policy::reference_internal, py::cast(&self, py::return_value_policy::reference));
        })
        .def_property_readonly("qualities", [](cura::native::MaterialNode& self) {
            self.loadAllQualities(ContainerTree::instance().registry());
            py::object parent = py::cast(&self, py::return_value_policy::reference);
            return ordered_node_dict(self.qualities, self.quality_order, parent);
        })
        .def_property_readonly("container", [](cura::native::MaterialNode& self) {
            return load_container_by_id(self.container_id);
        })
        .def("getMetadata", [](cura::native::MaterialNode& self) {
            return container_metadata_for_id(self.container_id);
        })
        .def("getMetaDataEntry", [](cura::native::MaterialNode& self, const std::string& key, py::object default_value) {
            return container_metadata_entry_for_id(self.container_id, key, default_value);
        }, py::arg("key"), py::arg("default") = py::none())
        .def("preferredQuality", [](cura::native::MaterialNode& self) -> py::object {
            self.loadAllQualities(ContainerTree::instance().registry());
            QualityNode* preferred = nullptr;
            if (self.variant != nullptr && self.variant->machine != nullptr)
            {
                for (const auto& quality_id : self.quality_order)
                {
                    auto it = self.qualities.find(quality_id);
                    if (it == self.qualities.end())
                    {
                        continue;
                    }
                    QualityNode* quality_node = it->second.get();
                    if (quality_node->quality_type == self.variant->machine->preferred_quality_type)
                    {
                        preferred = quality_node;
                        break;
                    }
                }
            }
            if (preferred == nullptr && self.variant != nullptr && self.variant->machine != nullptr)
            {
                for (auto& [quality_id, quality_node] : self.qualities)
                {
                    (void) quality_id;
                    if (quality_node->quality_type == self.variant->machine->preferred_quality_type)
                    {
                        preferred = quality_node.get();
                        break;
                    }
                }
            }
            if (preferred == nullptr)
            {
                preferred = first_node_in_order(self.qualities, self.quality_order);
            }
            if (preferred == nullptr)
            {
                return py::none();
            }
            return py::cast(preferred, py::return_value_policy::reference_internal, py::cast(&self, py::return_value_policy::reference));
        })
        .def("loadAllQualities", &cura::native::MaterialNode::loadAllQualities, py::arg("registry"));

    // Expose QualityNode
    py::class_<cura::native::QualityNode>(m, "QualityNode")
        .def(py::init<>())
        .def_readwrite("container_id", &cura::native::QualityNode::container_id)
        .def_readwrite("quality_type", &cura::native::QualityNode::quality_type)
        .def_readwrite("quality_id", &cura::native::QualityNode::quality_id)
        .def_readwrite("is_loaded", &cura::native::QualityNode::is_loaded)
        .def_readwrite("metadata", &cura::native::QualityNode::metadata)
        .def_property_readonly("intents", &cura::native::QualityNode::getIntents)
        .def_property_readonly("container", &cura::native::QualityNode::getContainer)
        .def("getMetaDataEntry", &cura::native::QualityNode::getMetaDataEntry, py::arg("key"), py::arg("default") = py::none());

    py::class_<cura::native::IntentNode, std::shared_ptr<cura::native::IntentNode>>(m, "IntentNode")
        .def(py::init<>())
        .def_readwrite("container_id", &cura::native::IntentNode::container_id)
        .def_readwrite("intent_category", &cura::native::IntentNode::intent_category)
        .def_readwrite("metadata", &cura::native::IntentNode::metadata)
        .def_property_readonly("container", &cura::native::IntentNode::getContainer)
        .def("getMetadata", &cura::native::IntentNode::getMetadata)
        .def("getMetaDataEntry", &cura::native::IntentNode::getMetaDataEntry, py::arg("key"), py::arg("default") = py::none());

    py::class_<cura::native::QualityGroup>(m, "QualityGroup")
        .def(py::init<>())
        .def_readwrite("name", &cura::native::QualityGroup::name)
        .def_readwrite("node_for_global", &cura::native::QualityGroup::node_for_global)
        .def_readwrite("nodes_for_extruders", &cura::native::QualityGroup::nodes_for_extruders)
        .def_readwrite("quality_type", &cura::native::QualityGroup::quality_type)
        .def_readwrite("is_available", &cura::native::QualityGroup::is_available)
        .def_readwrite("is_experimental", &cura::native::QualityGroup::is_experimental)
        .def("getName", &cura::native::QualityGroup::getName)
        .def("getAllKeys", &cura::native::QualityGroup::getAllKeys)
        .def("getAllNodes", &cura::native::QualityGroup::getAllNodes)
        .def("setGlobalNode", &cura::native::QualityGroup::setGlobalNode)
        .def("setExtruderNode", &cura::native::QualityGroup::setExtruderNode);

    // Native replacement for Python QualityChangesGroup
    py::class_<cura::native::QualityChangesNode>(m, "QualityChangesNode")
        .def(py::init<>())
        .def(py::init<const std::string&, const std::string&, const std::string&>(),
             py::arg("name"), py::arg("quality_type"), py::arg("intent_category"))
        .def_readwrite("name", &cura::native::QualityChangesNode::name)
        .def_readwrite("quality_type", &cura::native::QualityChangesNode::quality_type)
        .def_readwrite("intent_category", &cura::native::QualityChangesNode::intent_category)
        .def_readwrite("is_available", &cura::native::QualityChangesNode::is_available)
        .def_readwrite("metadata_for_global", &cura::native::QualityChangesNode::metadata_for_global)
        .def_readwrite("metadata_per_extruder", &cura::native::QualityChangesNode::metadata_per_extruder);

    py::class_<cura::native::MachineNodeMap>(m, "MachineNodeMap")
        .def("__contains__", &cura::native::MachineNodeMap::contains)
        .def("__getitem__", &cura::native::MachineNodeMap::getItem)
        .def("get", &cura::native::MachineNodeMap::get, py::arg("definition_id"), py::arg("default") = py::none())
        .def("is_loaded", &cura::native::MachineNodeMap::isLoaded)
        .def("clear", &cura::native::MachineNodeMap::clear);

    // Expose ContainerTree
    py::class_<cura::native::ContainerTree>(m, "ContainerTree")
        .def_static("instance", &cura::native::ContainerTree::instance, py::return_value_policy::reference)
        .def_property_readonly("machines", &cura::native::ContainerTree::machineNodeMap, py::return_value_policy::reference_internal)
        .def("getMachineNode", &cura::native::ContainerTree::getMachineNode, py::return_value_policy::reference_internal)
        .def("cloneMachineNode", &cura::native::ContainerTree::cloneMachineNode, py::return_value_policy::take_ownership)
        .def("containsMachineDefinition", &cura::native::ContainerTree::containsMachineDefinition)
        .def("isMachineCached", &cura::native::ContainerTree::isMachineCached)
        .def("loadedMachineValues", &cura::native::ContainerTree::loadedMachineValues)
        .def("getCurrentQualityGroups", &cura::native::ContainerTree::getCurrentQualityGroups)
        .def("getCurrentQualityChangesGroups", &cura::native::ContainerTree::getCurrentQualityChangesGroups)
        .def("onContainerAdded", &cura::native::ContainerTree::onContainerAdded)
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

std::vector<MetadataMap> find_quality_intents(
    ContainerRegistryWrapper& registry,
    const std::string& definition,
    const std::string& variant_name,
    const std::string& material,
    const std::string& quality_type,
    bool is_global)
{
    if (is_global)
    {
        return {};
    }

    return registry.findInstanceContainersMetadata(
        "intent",
        definition,
        variant_name,
        material,
        "",
        "",
        false,
        quality_type);
}

std::shared_ptr<IntentNode> make_intent_node(const MetadataMap& intent_meta)
{
    auto node = IntentNode::create(
        metadata_string(intent_meta, "id", "empty_intent"),
        metadata_string(intent_meta, "intent_category", "default"));
    for (const auto& [key, value] : intent_meta)
    {
        node->metadata[py::str(key)] = value;
    }
    return node;
}

py::dict metadata_map_to_dict(const MetadataMap& metadata);

py::object empty_container_for_id(const std::string& container_id)
{
    if (container_id == "empty_quality" || container_id == "empty_intent")
    {
        py::object CuraApplication = py::module_::import("cura.CuraApplication").attr("CuraApplication");
        py::object application = CuraApplication.attr("getInstance")();
        if (!application.is_none())
        {
            if (container_id == "empty_quality")
            {
                return application.attr("empty_quality_container");
            }
            return application.attr("empty_intent_container");
        }
    }
    return py::none();
}

py::object load_container_by_id(const std::string& container_id)
{
    py::object ContainerRegistry = py::module_::import("UM.Settings.ContainerRegistry").attr("ContainerRegistry");
    py::object registry = ContainerRegistry.attr("getInstance")();
    if (!registry.is_none())
    {
        py::list containers = registry.attr("findInstanceContainers")(py::arg("id") = container_id);
        if (py::len(containers) > 0)
        {
            return py::reinterpret_borrow<py::object>(containers[0]);
        }
    }
    return empty_container_for_id(container_id);
}

MetadataMap empty_quality_metadata()
{
    py::dict metadata = py::cast<py::dict>(empty_container_for_id("empty_quality").attr("getMetaData")());
    MetadataMap result;
    for (auto [key, value] : metadata)
    {
        result[py::cast<std::string>(key)] = py::cast<py::object>(value);
    }
    return result;
}

py::object make_intent_proxy(const MetadataMap& intent_meta)
{
    py::dict metadata = metadata_map_to_dict(intent_meta);
    py::object proxy = py::module_::import("types").attr("SimpleNamespace")();

    const std::string container_id = metadata_string(intent_meta, "id", "empty_intent");
    proxy.attr("container_id") = py::str(container_id);
    proxy.attr("intent_category") = py::str(metadata_string(intent_meta, "intent_category", "default"));
    proxy.attr("metadata") = metadata;

    proxy.attr("container") = load_container_by_id(container_id);

    proxy.attr("getMetadata") = py::cpp_function([metadata]() {
        return metadata;
    });
    proxy.attr("getMetaDataEntry") = py::cpp_function(
        [metadata](const std::string& key, py::object default_value) -> py::object {
            if (metadata.contains(py::str(key)))
            {
                return py::reinterpret_borrow<py::object>(metadata[py::str(key)]);
            }
            return default_value;
        },
        py::arg("key"),
        py::arg("default") = py::none());

    return proxy;
}

py::dict metadata_map_to_dict(const MetadataMap& metadata)
{
    py::dict result;
    for (const auto& [key, value] : metadata)
    {
        result[py::str(key)] = value;
    }
    return result;
}

py::object QualityNode::getContainer() const
{
    if (container_ && !container_.is_none())
    {
        return container_;
    }
    container_ = load_container_by_id(container_id);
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

bool metadata_entry_bool(py::object metadata_owner, const char* key, bool fallback = false)
{
    if (metadata_owner.is_none())
    {
        return fallback;
    }

    py::object value = metadata_owner.attr("getMetaDataEntry")(key);
    if (value.is_none())
    {
        return fallback;
    }
    if (py::isinstance<py::bool_>(value))
    {
        return py::cast<bool>(value);
    }
    if (py::isinstance<py::str>(value))
    {
        std::string parsed = py::cast<std::string>(value);
        std::transform(parsed.begin(), parsed.end(), parsed.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
        return parsed == "true" || parsed == "1" || parsed == "yes";
    }
    return py::cast<bool>(value);
}

QualityGroup::QualityGroup()
    : node_for_global(py::none())
    , nodes_for_extruders(py::dict())
{
}

std::string QualityGroup::getName() const
{
    return name;
}

py::set QualityGroup::getAllKeys() const
{
    py::set result;
    py::list all_nodes = getAllNodes();
    for (py::handle node_handle : all_nodes)
    {
        py::object node = py::reinterpret_borrow<py::object>(node_handle);
        py::object container = node.attr("container");
        if (container.is_none())
        {
            continue;
        }
        for (py::handle key : container.attr("getAllKeys")())
        {
            result.add(py::reinterpret_borrow<py::object>(key));
        }
    }
    return result;
}

py::list QualityGroup::getAllNodes() const
{
    py::list result;
    if (!node_for_global.is_none())
    {
        result.append(node_for_global);
    }
    for (auto entry : nodes_for_extruders)
    {
        result.append(py::reinterpret_borrow<py::object>(entry.second));
    }
    return result;
}

void QualityGroup::setGlobalNode(py::object node)
{
    node_for_global = node;
    if (node.is_none())
    {
        return;
    }
    is_experimental = is_experimental || metadata_entry_bool(node, "is_experimental", false);
}

void QualityGroup::setExtruderNode(int position, py::object node)
{
    nodes_for_extruders[py::int_(position)] = node;
    if (node.is_none())
    {
        return;
    }
    is_experimental = is_experimental || metadata_entry_bool(node, "is_experimental", false);
}

// ===================== QualityChangesNode =====================

QualityChangesNode::QualityChangesNode(const std::string& n, const std::string& qt, const std::string& ic)
    : name(n)
    , quality_type(qt)
    , intent_category(ic)
    , is_available(false)
    , metadata_for_global(py::dict())
    , metadata_per_extruder(py::dict())
{
}

MachineNodeMap::MachineNodeMap(ContainerTree* owner)
    : owner_(owner)
{
}

void MachineNodeMap::setOwner(ContainerTree* owner)
{
    owner_ = owner;
}

bool MachineNodeMap::contains(const std::string& definition_id) const
{
    return owner_ != nullptr && owner_->containsMachineDefinition(definition_id);
}

py::object MachineNodeMap::getItem(const std::string& definition_id)
{
    if (owner_ == nullptr)
    {
        throw py::key_error(definition_id);
    }
    py::object machine_node = owner_->getClonedMachineNode(definition_id);
    if (machine_node.is_none())
    {
        throw py::key_error(definition_id);
    }
    return py::reinterpret_borrow<py::object>(machine_node);
}

py::object MachineNodeMap::get(const std::string& definition_id, py::object default_value)
{
    if (!contains(definition_id))
    {
        return default_value;
    }
    return getItem(definition_id);
}

bool MachineNodeMap::isLoaded(const std::string& definition_id) const
{
    return owner_ != nullptr && owner_->isClonedMachineCached(definition_id);
}

void MachineNodeMap::clear()
{
    if (owner_ != nullptr)
    {
        owner_->invalidateAll();
    }
}

void emitMaterialChangedForLoadedMachines(py::object machines_source, py::object emitter, py::object container)
{
    py::gil_scoped_acquire gil;

    auto safe_metadata_entry_string = [](py::object metadata_owner, const char* key) -> std::string
    {
        if (metadata_owner.is_none())
        {
            return {};
        }
        py::object value = metadata_owner.attr("getMetaDataEntry")(key);
        if (value.is_none() || !py::isinstance<py::str>(value))
        {
            return {};
        }
        return py::cast<std::string>(value);
    };

    if (safe_metadata_entry_string(container, "type") != "material")
    {
        return;
    }

    const std::string material_definition = safe_metadata_entry_string(container, "definition");
    const std::string material_variant_name = safe_metadata_entry_string(container, "variant_name");
    const std::string base_file = safe_metadata_entry_string(container, "base_file");
    py::object simple_namespace = py::module_::import("types").attr("SimpleNamespace");
    py::object machine_values = machines_source.attr("loadedMachineValues")();

    for (py::handle machine_handle : machine_values)
    {
        py::object machine_node = py::reinterpret_borrow<py::object>(machine_handle);
        const std::string machine_container_id = py::cast<std::string>(machine_node.attr("container_id"));
        if (material_definition != "fdmprinter" && material_definition != machine_container_id)
        {
            continue;
        }

        py::dict variants = py::reinterpret_borrow<py::dict>(machine_node.attr("variants"));
        std::vector<py::object> variant_nodes;
        if (py::cast<bool>(machine_node.attr("has_variants")))
        {
            if (!material_variant_name.empty())
            {
                const py::str variant_key(material_variant_name);
                if (variants.contains(variant_key))
                {
                    variant_nodes.push_back(py::reinterpret_borrow<py::object>(variants[variant_key]));
                }
            }
            else
            {
                variant_nodes.reserve(py::len(variants));
                for (py::handle variant_handle : variants.attr("values")())
                {
                    variant_nodes.push_back(py::reinterpret_borrow<py::object>(variant_handle));
                }
            }
        }
        else
        {
            const py::str empty_variant_key("empty");
            if (variants.contains(empty_variant_key))
            {
                variant_nodes.push_back(py::reinterpret_borrow<py::object>(variants[empty_variant_key]));
            }
        }

        for (const py::object& variant_node : variant_nodes)
        {
            py::dict materials = py::reinterpret_borrow<py::dict>(variant_node.attr("materials"));
            const py::str base_file_key(base_file);
            if (materials.contains(base_file_key))
            {
                emitter(py::reinterpret_borrow<py::object>(materials[base_file_key]));
                continue;
            }

            py::object machine_proxy = simple_namespace(py::arg("container_id") = machine_container_id);
            py::object variant_proxy = simple_namespace(
                py::arg("container_id") = py::cast<std::string>(variant_node.attr("container_id")),
                py::arg("machine") = machine_proxy);
            emitter(simple_namespace(py::arg("variant") = variant_proxy));
        }
    }
}

void reset_machine_node(MachineNode* machine_node)
{
    machine_node->is_loaded = false;
    machine_node->variants.clear();
    machine_node->global_qualities.clear();
}

void sync_runtime_machine_overrides(MachineNode* machine_node, py::object global_stack)
{
    const bool runtime_has_materials = metadata_entry_bool(global_stack, "has_materials", false);
    if (machine_node->has_materials != runtime_has_materials)
    {
        machine_node->has_materials = runtime_has_materials;
        reset_machine_node(machine_node);
    }
}

std::unique_ptr<QualityNode> QualityNode::create(const std::string& qid, py::object parent)
{
    auto node = std::make_unique<QualityNode>();
    node->quality_id = qid;
    node->parent_node = parent;
    node->container_id = qid;
    node->container_ = py::none();
    node->intents_ = py::dict();
    return node;
}

std::unique_ptr<QualityNode> QualityNode::clone() const
{
    auto node = QualityNode::create(quality_id, py::none());
    node->container_id = container_id;
    node->is_loaded = is_loaded;
    node->quality_type = quality_type;
    node->is_global = is_global;
    node->metadata = py::dict(metadata);
    node->configureIntents(intents_metadata_, is_global);
    if (container_ && !container_.is_none())
    {
        node->container_ = container_;
    }
    return node;
}

std::unique_ptr<MaterialNode> MaterialNode::clone() const
{
    auto node = std::make_unique<MaterialNode>();
    node->container_id = container_id;
    node->is_loaded = is_loaded;
    node->base_file = base_file;
    node->material_type = material_type;
    node->brand = brand;
    node->guid = guid;
    node->quality_order = quality_order;
    for (const auto& [quality_id, quality_node] : qualities)
    {
        node->qualities[quality_id] = quality_node->clone();
    }
    return node;
}

std::unique_ptr<VariantNode> VariantNode::clone() const
{
    auto node = std::make_unique<VariantNode>();
    node->container_id = container_id;
    node->is_loaded = is_loaded;
    node->variant_name = variant_name;
    node->material_order = material_order;
    for (const auto& [base_file, material_node] : materials)
    {
        auto cloned_material = material_node->clone();
        cloned_material->variant = node.get();
        node->materials[base_file] = std::move(cloned_material);
    }
    return node;
}

std::unique_ptr<MachineNode> MachineNode::clone() const
{
    auto node = std::make_unique<MachineNode>();
    node->container_id = container_id;
    node->definition_id = definition_id;
    node->is_loaded = is_loaded;
    node->has_materials = has_materials;
    node->has_variants = has_variants;
    node->has_machine_quality = has_machine_quality;
    node->supports_abstract_color = supports_abstract_color;
    node->quality_definition = quality_definition;
    node->exclude_materials = exclude_materials;
    node->preferred_variant_name = preferred_variant_name;
    node->preferred_material = preferred_material;
    node->preferred_quality_type = preferred_quality_type;
    node->variant_order = variant_order;
    node->global_quality_order = global_quality_order;
    for (const auto& [variant_name_key, variant_node] : variants)
    {
        auto cloned_variant = variant_node->clone();
        cloned_variant->machine = node.get();
        node->variants[variant_name_key] = std::move(cloned_variant);
    }
    for (const auto& [quality_type, quality_node] : global_qualities)
    {
        node->global_qualities[quality_type] = quality_node->clone();
    }
    return node;
}

void QualityNode::configureIntents(std::vector<MetadataMap> intents_metadata, bool global_quality)
{
    is_global = global_quality;
    intents_metadata_ = std::move(intents_metadata);
    intents_loaded_ = false;
    intents_ = py::dict();
}

py::dict QualityNode::getIntents() const
{
    py::gil_scoped_acquire gil;
    if (intents_loaded_)
    {
        return intents_;
    }

    intents_ = py::dict();
    if (!is_global)
    {
        for (const auto& intent_meta : intents_metadata_)
        {
            intents_[py::str(metadata_string(intent_meta, "id", "empty_intent"))] = make_intent_proxy(intent_meta);
        }
    }

    MetadataMap empty_intent_metadata;
    empty_intent_metadata["id"] = py::str("empty_intent");
    empty_intent_metadata["intent_category"] = py::str("default");
    intents_[py::str("empty_intent")] = make_intent_proxy(empty_intent_metadata);
    intents_loaded_ = true;
    return intents_;
}

py::object IntentNode::getContainer() const
{
    if (container_ && !container_.is_none())
    {
        return container_;
    }
    container_ = load_container_by_id(container_id);
    return container_;
}

py::dict IntentNode::getMetadata() const
{
    return metadata;
}

py::object IntentNode::getMetaDataEntry(const std::string& key, py::object default_value) const
{
    if (metadata.contains(py::str(key)))
    {
        return metadata[py::str(key)];
    }
    return default_value;
}

std::shared_ptr<IntentNode> IntentNode::create(const std::string& intent_id, const std::string& category)
{
    auto node = std::make_shared<IntentNode>();
    node->container_id = intent_id;
    node->intent_category = category;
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
    variants.clear();
    variant_order.clear();
    global_qualities.clear();
    global_quality_order.clear();

    if (!has_variants)
    {
        // Create implicit "empty" variant
        auto variant_node = std::make_unique<VariantNode>();
        variant_node->container_id = "empty_variant";
        variant_node->variant_name = "empty";
        variant_node->machine = this;
        remember_node_order("empty", variants, variant_order);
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
            /*global_quality*/ false,
            /*quality_type*/ "",
            /*hardware_type*/ "nozzle"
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
                remember_node_order(variant_name, variants, variant_order);
                variants[variant_name] = std::move(variant_node);
            }
        }

        if (variants.empty())
        {
            auto variant_node = std::make_unique<VariantNode>();
            variant_node->container_id = "empty_variant";
            variant_node->variant_name = "empty";
            variant_node->machine = this;
            remember_node_order("empty", variants, variant_order);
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
    if (gq_result.empty())
    {
        gq_result.push_back(empty_quality_metadata());
    }

    for (auto& quality_meta : gq_result)
    {
        auto qid_it = quality_meta.find("id");
        auto qt_it = quality_meta.find("quality_type");
        if (qid_it == quality_meta.end() || qt_it == quality_meta.end())
            continue;
        std::string qtype = py::cast<std::string>(qt_it->second);
        remember_node_order(qtype, global_qualities, global_quality_order);
        global_qualities[qtype] = make_quality_node(quality_meta, py::cast<py::object>(py::none()));
        global_qualities[qtype]->configureIntents({}, true);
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
    materials.clear();
    material_order.clear();

    if (!machine->has_materials)
    {
        auto mat_node = std::make_unique<MaterialNode>();
        mat_node->container_id = "empty_material";
        mat_node->base_file = "empty_material";
        mat_node->material_type = "empty";
        mat_node->brand = "empty_brand";
        mat_node->guid = "FFFFFFFF-FFFF-FFFF-FFFF-FFFFFFFFFFFF";
        mat_node->variant = this;
        remember_node_order("empty_material", materials, material_order);
        materials["empty_material"] = std::move(mat_node);
        return;
    }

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
    std::vector<std::string> material_keys_in_order;
    std::vector<std::vector<MetadataMap>*> material_sources = {&fdm_materials, &machine_materials, &variant_materials};
    for (auto* source : material_sources)
    {
        for (auto& mat_meta : *source)
        {
            auto bf_it = mat_meta.find("base_file");
            if (bf_it == mat_meta.end())
                continue;
            std::string base_file = py::cast<std::string>(bf_it->second);
            if (materials_per_base_file.find(base_file) == materials_per_base_file.end())
            {
                material_keys_in_order.push_back(base_file);
            }
            materials_per_base_file[base_file] = mat_meta;
        }
    }

    for (const auto& base_file : material_keys_in_order)
    {
        auto mat_meta_it = materials_per_base_file.find(base_file);
        if (mat_meta_it == materials_per_base_file.end())
            continue;
        auto& mat_meta = mat_meta_it->second;
        auto bf_it = mat_meta.find("base_file");
        auto mt_it = mat_meta.find("material");
        auto br_it = mat_meta.find("brand");
        auto guid_it = mat_meta.find("GUID");
        auto id_it = mat_meta.find("id");

        if (bf_it == mat_meta.end())
            continue;

        if (materials.find(base_file) != materials.end())
            continue;

        bool excluded = false;
        for (const auto& exclude_material : machine->exclude_materials)
        {
            if (!exclude_material.empty() && base_file.find(exclude_material) != std::string::npos)
            {
                excluded = true;
                break;
            }
        }
        if (excluded)
            continue;

        if (!machine->supports_abstract_color && metadata_bool(mat_meta, "abstract_color", false))
            continue;

        auto mat_node = std::make_unique<MaterialNode>();
        mat_node->container_id = (id_it != mat_meta.end()) ? py::cast<std::string>(id_it->second) : base_file;
        mat_node->base_file = base_file;
        mat_node->material_type = (mt_it != mat_meta.end()) ? py::cast<std::string>(mt_it->second) : "";
        mat_node->brand = (br_it != mat_meta.end()) ? py::cast<std::string>(br_it->second) : "";
        mat_node->guid = (guid_it != mat_meta.end()) ? py::cast<std::string>(guid_it->second) : "";
        mat_node->variant = this;

        remember_node_order(base_file, materials, material_order);
        materials[base_file] = std::move(mat_node);
    }

    if (materials.empty())
    {
        auto mat_node = std::make_unique<MaterialNode>();
        mat_node->container_id = "empty_material";
        mat_node->base_file = "empty_material";
        mat_node->material_type = "empty";
        mat_node->brand = "empty_brand";
        mat_node->guid = "FFFFFFFF-FFFF-FFFF-FFFF-FFFFFFFFFFFF";
        mat_node->variant = this;
        remember_node_order("empty_material", materials, material_order);
        materials["empty_material"] = std::move(mat_node);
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
    qualities.clear();
    quality_order.clear();

    auto store_quality = [this](const std::string& qid, std::unique_ptr<QualityNode> quality_node) {
        remember_node_order(qid, qualities, quality_order);
        qualities[qid] = std::move(quality_node);
    };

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
            store_quality(qid, make_quality_node(q, py::cast<py::object>(py::none())));
            qualities[qid]->configureIntents(
                find_quality_intents(registry, "fdmprinter", variant->variant_name, metadata_string(q, "material"), qualities[qid]->quality_type, false),
                false);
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
            store_quality(qid, make_quality_node(q, py::cast<py::object>(py::none())));
            qualities[qid]->configureIntents(
                find_quality_intents(registry, variant->machine->quality_definition, variant->variant_name, metadata_string(q, "material"), qualities[qid]->quality_type, false),
                false);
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
                store_quality(qid, make_quality_node(q, py::cast<py::object>(py::none())));
                qualities[qid]->configureIntents(
                    find_quality_intents(registry, variant->machine->quality_definition, variant->variant_name, metadata_string(q, "material"), qualities[qid]->quality_type, false),
                    false);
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
                store_quality(qid, make_quality_node(q, py::cast<py::object>(py::none())));
                qualities[qid]->configureIntents(
                    find_quality_intents(registry, variant->machine->quality_definition, variant->variant_name, metadata_string(q, "material"), qualities[qid]->quality_type, false),
                    false);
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
                store_quality(qid, make_quality_node(q, py::cast<py::object>(py::none())));
                qualities[qid]->configureIntents(
                    find_quality_intents(registry, variant->machine->quality_definition, variant->variant_name, metadata_string(q, "material"), qualities[qid]->quality_type, false),
                    false);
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
                store_quality(qid, make_quality_node(q, py::cast<py::object>(py::none())));
                qualities[qid]->configureIntents(
                    find_quality_intents(registry, variant->machine->quality_definition, variant->variant_name, metadata_string(q, "material"), qualities[qid]->quality_type, false),
                    false);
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
            store_quality(qid, make_quality_node(q, py::cast<py::object>(py::none())));
            qualities[qid]->configureIntents(
                find_quality_intents(registry, variant->machine->quality_definition, variant->variant_name, metadata_string(q, "material"), qualities[qid]->quality_type, false),
                false);
        }
    }

    if (qualities.empty())
    {
        auto empty_quality = make_quality_node(empty_quality_metadata(), py::cast<py::object>(py::none()));
        store_quality(empty_quality->quality_id, std::move(empty_quality));
        qualities["empty_quality"]->configureIntents({}, false);
    }

    is_loaded = true;
}

// ===================== ContainerTree =====================

ContainerTree::ContainerTree()
    : machine_node_map_(this)
{
}

ContainerTree& ContainerTree::instance()
{
    static ContainerTree instance;
    return instance;
}

py::object ContainerTree::getActiveGlobalStack() const
{
    py::gil_scoped_acquire gil;
    py::object CuraApplication = py::module_::import("cura.CuraApplication").attr("CuraApplication");
    py::object application = CuraApplication.attr("getInstance")();
    return application.attr("getGlobalContainerStack")();
}

bool ContainerTree::containsMachineDefinition(const std::string& definition_id) const
{
    return !registry_.findContainersMetadata(definition_id).empty();
}

bool ContainerTree::isMachineCached(const std::string& definition_id) const
{
    return machines_.find(definition_id) != machines_.end();
}

bool ContainerTree::isClonedMachineCached(const std::string& definition_id) const
{
    return cloned_machines_.find(definition_id) != cloned_machines_.end();
}

py::list ContainerTree::loadedMachineValues() const
{
    py::list values;
    for (const auto& [definition_id, machine_node] : cloned_machines_)
    {
        (void) definition_id;
        values.append(machine_node);
    }
    return values;
}

MachineNodeMap& ContainerTree::machineNodeMap()
{
    return machine_node_map_;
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
        machine_node->supports_abstract_color = metadata_bool(meta, "supports_abstract_color", false);

        auto qd_it = meta.find("quality_definition");
        if (machine_node->has_machine_quality && qd_it != meta.end())
            machine_node->quality_definition = py::cast<std::string>(qd_it->second);
        else
            machine_node->quality_definition = machine_node->has_machine_quality ? definition_id : "fdmprinter";

        auto exclude_it = meta.find("exclude_materials");
        if (exclude_it != meta.end() && py::isinstance<py::sequence>(exclude_it->second))
        {
            for (py::handle item : exclude_it->second)
            {
                machine_node->exclude_materials.push_back(py::cast<std::string>(item));
            }
        }

        auto preferred_variant_it = meta.find("preferred_variant_name");
        if (preferred_variant_it != meta.end() && !preferred_variant_it->second.is_none())
            machine_node->preferred_variant_name = py::cast<std::string>(preferred_variant_it->second);

        auto preferred_material_it = meta.find("preferred_material");
        if (preferred_material_it != meta.end() && !preferred_material_it->second.is_none())
            machine_node->preferred_material = py::cast<std::string>(preferred_material_it->second);

        auto preferred_quality_it = meta.find("preferred_quality_type");
        if (preferred_quality_it != meta.end() && !preferred_quality_it->second.is_none())
            machine_node->preferred_quality_type = py::cast<std::string>(preferred_quality_it->second);
    }
    else
    {
        machine_node->quality_definition = "fdmprinter";
    }

    MachineNode* ptr = machine_node.get();
    machines_[definition_id] = std::move(machine_node);
    return ptr;
}

MachineNode* ContainerTree::cloneMachineNode(const std::string& definition_id)
{
    MachineNode* machine_node = getMachineNode(definition_id);
    if (machine_node == nullptr)
    {
        return nullptr;
    }
    load_machine_node_deep(*machine_node);
    return machine_node->clone().release();
}

py::object ContainerTree::getClonedMachineNode(const std::string& definition_id)
{
    auto it = cloned_machines_.find(definition_id);
    if (it != cloned_machines_.end())
    {
        return py::reinterpret_borrow<py::object>(it->second);
    }

    std::unique_ptr<MachineNode> cloned_machine(cloneMachineNode(definition_id));
    if (!cloned_machine)
    {
        return py::none();
    }

    py::object clone_object = py::cast(cloned_machine.release(), py::return_value_policy::take_ownership);
    cloned_machines_[definition_id] = clone_object;
    return py::reinterpret_borrow<py::object>(cloned_machines_[definition_id]);
}

pybind11::dict ContainerTree::getCurrentQualityGroups()
{
    py::gil_scoped_acquire gil;
    py::object global_stack = getActiveGlobalStack();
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
    sync_runtime_machine_overrides(machine_node, global_stack);
    machine_node->loadAll(registry_);
    const bool has_only_empty_global_quality =
        machine_node->global_qualities.size() == 1 &&
        machine_node->global_qualities.find("not_supported") != machine_node->global_qualities.end() &&
        machine_node->global_qualities.at("not_supported")->container_id == "empty_quality";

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

        bool use_global_qualities = false;
        VariantNode* variant_node = nullptr;
        auto var_it = machine_node->variants.find(variant_name);
        if (var_it != machine_node->variants.end())
        {
            variant_node = var_it->second.get();
        }
        else if (!machine_node->has_variants)
        {
            auto var_empty_it = machine_node->variants.find("empty");
            if (var_empty_it != machine_node->variants.end())
                variant_node = var_empty_it->second.get();
        }
        else
        {
            use_global_qualities = true;
        }

        if (variant_node == nullptr)
            use_global_qualities = true;

        if (!use_global_qualities)
        {
            variant_node->loadAll(registry_);
        }

        MaterialNode* material_node = nullptr;
        if (!use_global_qualities && !material_base.empty())
        {
            auto mat_it = variant_node->materials.find(material_base);
            if (mat_it != variant_node->materials.end())
            {
                material_node = mat_it->second.get();
            }
        }

        if (!use_global_qualities && material_node == nullptr)
        {
            use_global_qualities = true;
        }

        if (!use_global_qualities && has_only_empty_global_quality)
        {
            // Keep this decision aligned with MaterialNode::loadAllQualities(), which applies the
            // full material fallback cascade before settling on empty_quality.
            material_node->loadAllQualities(registry_);

            bool has_real_material_quality = false;
            for (const auto& quality_id : material_node->quality_order)
            {
                auto quality_node_it = material_node->qualities.find(quality_id);
                if (quality_node_it == material_node->qualities.end())
                {
                    continue;
                }

                QualityNode* quality_node = quality_node_it->second.get();
                if (quality_node->quality_type != "not_supported")
                {
                    has_real_material_quality = true;
                    break;
                }
            }

            if (!has_real_material_quality)
            {
                use_global_qualities = true;
            }
        }

        if (use_global_qualities)
        {
            for (auto& [quality_type, qnode] : machine_node->global_qualities)
                qualities_per_extruder[extruder_index][quality_type] = qnode.get();
            continue;
        }

        material_node->loadAllQualities(registry_);
        for (const auto& quality_id : material_node->quality_order)
        {
            auto quality_node_it = material_node->qualities.find(quality_id);
            if (quality_node_it == material_node->qualities.end())
            {
                continue;
            }
            QualityNode* qnode = quality_node_it->second.get();
            if (qualities_per_extruder[extruder_index].find(qnode->quality_type) == qualities_per_extruder[extruder_index].end())
            {
                qualities_per_extruder[extruder_index][qnode->quality_type] = qnode;
            }
        }
    }

    bool has_real_extruder_quality_type = false;
    for (py::ssize_t extruder_index = 0; extruder_index < static_cast<py::ssize_t>(qualities_per_extruder.size()); ++extruder_index)
    {
        for (const auto& [quality_type, quality_node] : qualities_per_extruder[extruder_index])
        {
            (void) quality_node;
            if (quality_type != "not_supported")
            {
                has_real_extruder_quality_type = true;
                break;
            }
        }
        if (has_real_extruder_quality_type)
        {
            break;
        }
    }

    const bool use_material_quality_fallback_groups = has_only_empty_global_quality && has_real_extruder_quality_type;
    py::dict result;
    std::unordered_set<std::string> available_quality_types;

    if (!use_material_quality_fallback_groups)
    {
        for (const auto& [quality_type, global_quality_node] : machine_node->global_qualities)
        {
            py::object name = global_quality_node->getMetaDataEntry("name", py::str("Unnamed profile"));
            auto quality_group = std::make_unique<QualityGroup>();
            quality_group->name = py::cast<std::string>(name);
            quality_group->quality_type = quality_type;
            quality_group->setGlobalNode(py::cast(global_quality_node->clone().release(), py::return_value_policy::take_ownership));
            available_quality_types.insert(quality_type);

            for (py::ssize_t extruder_index = 0; extruder_index < static_cast<py::ssize_t>(qualities_per_extruder.size()); ++extruder_index)
            {
                auto quality_it = qualities_per_extruder[extruder_index].find(quality_type);
                if (quality_it != qualities_per_extruder[extruder_index].end())
                {
                    quality_group->setExtruderNode(static_cast<int>(extruder_index), py::cast(quality_it->second->clone().release(), py::return_value_policy::take_ownership));
                }
            }
            result[py::str(quality_type)] = py::cast(quality_group.release(), py::return_value_policy::take_ownership);
        }
    }
    else
    {
        QualityNode* fallback_global_node = nullptr;
        auto fallback_global_it = machine_node->global_qualities.find("not_supported");
        if (fallback_global_it != machine_node->global_qualities.end())
        {
            fallback_global_node = fallback_global_it->second.get();
        }

        std::vector<std::string> quality_type_order;
        std::unordered_set<std::string> emitted_quality_types;
        auto remember_quality_type = [&quality_type_order, &emitted_quality_types](const std::string& quality_type) {
            if (emitted_quality_types.insert(quality_type).second)
            {
                quality_type_order.push_back(quality_type);
            }
        };

        for (py::ssize_t extruder_index = 0; extruder_index < static_cast<py::ssize_t>(qualities_per_extruder.size()); ++extruder_index)
        {
            for (const auto& [quality_type, quality_node] : qualities_per_extruder[extruder_index])
            {
                (void) quality_node;
                if (quality_type == "not_supported")
                {
                    continue;
                }
                remember_quality_type(quality_type);
            }
        }

        available_quality_types = std::unordered_set<std::string>(quality_type_order.begin(), quality_type_order.end());

        for (const auto& quality_type : quality_type_order)
        {
            QualityNode* representative_node = nullptr;
            for (py::ssize_t extruder_index = 0; extruder_index < static_cast<py::ssize_t>(qualities_per_extruder.size()); ++extruder_index)
            {
                auto quality_it = qualities_per_extruder[extruder_index].find(quality_type);
                if (quality_it == qualities_per_extruder[extruder_index].end())
                {
                    continue;
                }
                representative_node = quality_it->second;
                break;
            }

            if (representative_node == nullptr)
            {
                continue;
            }

            py::object name = representative_node->getMetaDataEntry("name", py::str("Unnamed profile"));
            auto quality_group = std::make_unique<QualityGroup>();
            quality_group->name = py::cast<std::string>(name);
            quality_group->quality_type = quality_type;
            if (fallback_global_node != nullptr)
            {
                quality_group->setGlobalNode(py::cast(fallback_global_node->clone().release(), py::return_value_policy::take_ownership));
            }

            for (py::ssize_t extruder_index = 0; extruder_index < static_cast<py::ssize_t>(qualities_per_extruder.size()); ++extruder_index)
            {
                auto quality_it = qualities_per_extruder[extruder_index].find(quality_type);
                if (quality_it != qualities_per_extruder[extruder_index].end())
                {
                    quality_group->setExtruderNode(static_cast<int>(extruder_index), py::cast(quality_it->second->clone().release(), py::return_value_policy::take_ownership));
                }
            }
            result[py::str(quality_type)] = py::cast(quality_group.release(), py::return_value_policy::take_ownership);
        }
    }

    for (py::ssize_t extruder_index = 0; extruder_index < static_cast<py::ssize_t>(qualities_per_extruder.size()); ++extruder_index)
    {
        if (!extruder_enabled[extruder_index])
        {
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
            py::object quality_group = py::reinterpret_borrow<py::object>(result[py::str(quality_type)]);
            py::cast<QualityGroup*>(quality_group)->is_available = true;
        }
    }

    return result;
}

pybind11::list ContainerTree::getCurrentQualityChangesGroups()
{
    py::gil_scoped_acquire gil;
    py::object global_stack = getActiveGlobalStack();
    if (global_stack.is_none())
    {
        return py::list();
    }

    py::object machine_definition = global_stack.attr("definition");
    std::string machine_definition_id = py::cast<std::string>(machine_definition.attr("getId")());
    MachineNode* machine_node = getMachineNode(machine_definition_id);
    sync_runtime_machine_overrides(machine_node, global_stack);
    machine_node->loadAll(registry_);

    py::dict quality_groups = getCurrentQualityGroups();
    auto machine_quality_changes = registry_.findContainersMetadataByTypeAndDefinition("quality_changes", machine_node->quality_definition);

    // Use py::dict to store owned py::object references (pybind11 reference counting keeps them alive)
    py::dict groups_by_name;
    py::list ordered_groups;

    for (const auto& quality_changes : machine_quality_changes)
    {
        std::string name = metadata_string(quality_changes, "name");
        if (name.empty())
            continue;

        py::object group;
        if (!groups_by_name.contains(py::str(name)))
        {
            // Create native QualityChangesNode wrapped in py::object
            group = py::cast(
                new QualityChangesNode(
                    name,
                    metadata_string(quality_changes, "quality_type"),
                    metadata_string(quality_changes, "intent_category", "default")),
                py::return_value_policy::take_ownership);
            groups_by_name[py::str(name)] = group;
            ordered_groups.append(group);
        }
        else
        {
            group = groups_by_name[py::str(name)];
            QualityChangesNode* group_ptr = py::cast<QualityChangesNode*>(group);
            if (group_ptr->intent_category == "default")
            {
                group_ptr->intent_category = metadata_string(quality_changes, "intent_category", "default");
            }
        }

        py::dict metadata = py::dict();
        auto id_it = quality_changes.find("id");
        if (id_it != quality_changes.end() && !id_it->second.is_none())
        {
            metadata = registry_.liveMetadataDictForId(py::cast<std::string>(py::str(id_it->second)));
        }
        if (py::len(metadata) == 0)
        {
            metadata = metadata_map_to_dict(quality_changes);
        }
        auto position_it = quality_changes.find("position");
        if (position_it != quality_changes.end() && !position_it->second.is_none())
        {
            std::string position = py::cast<std::string>(position_it->second);
            if (position != "None")
            {
                QualityChangesNode* group_ptr = py::cast<QualityChangesNode*>(group);
                group_ptr->metadata_per_extruder[py::int_(std::stoi(position))] = metadata;
                continue;
            }
        }
        QualityChangesNode* group_ptr = py::cast<QualityChangesNode*>(group);
        group_ptr->metadata_for_global = metadata;
    }

    for (py::handle entry : ordered_groups)
    {
        py::object group_obj = py::reinterpret_borrow<py::object>(entry);
        QualityChangesNode* group_ptr = py::cast<QualityChangesNode*>(group_obj);
        if (!quality_groups.contains(py::str(group_ptr->quality_type)))
        {
            group_ptr->is_available = (group_ptr->quality_type == "not_supported");
        }
        else
        {
            py::object quality_group = quality_groups[py::str(group_ptr->quality_type)];
            group_ptr->is_available = py::cast<bool>(quality_group.attr("is_available"));
        }
    }

    return ordered_groups;
}

void ContainerTree::onContainerAdded(const std::string& container_id)
{
    py::gil_scoped_acquire gil;
    registry_.onContainerAdded(container_id);
    machines_.clear();
    cloned_machines_.clear();
}

void ContainerTree::onContainerRemoved(const std::string& container_id)
{
    py::gil_scoped_acquire gil;
    registry_.onContainerRemoved(container_id);
    machines_.clear();
    cloned_machines_.clear();
}

void ContainerTree::onContainerMetaDataChanged(const std::string& container_id)
{
    py::gil_scoped_acquire gil;
    registry_.onContainerMetaDataChanged(container_id);
    machines_.clear();
    cloned_machines_.clear();
}

void ContainerTree::invalidateAll()
{
    py::gil_scoped_acquire gil;
    machines_.clear();
    cloned_machines_.clear();
    registry_.invalidateCache();
}

} // namespace native
} // namespace cura
