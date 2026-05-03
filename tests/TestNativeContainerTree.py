from types import SimpleNamespace
from unittest.mock import MagicMock, patch

from cura.Native import _container_registry


def test_native_container_tree_tracks_cached_machine_definitions():
    registry = MagicMock()
    registry.metadata = {"machine_1": {"id": "machine_1"}}
    registry.findContainersMetadata.side_effect = lambda **kwargs: [{"id": kwargs["id"]}] if kwargs.get("id") == "machine_1" else []

    with patch("UM.Settings.ContainerRegistry.ContainerRegistry.getInstance", MagicMock(return_value = registry)):
        native_tree = _container_registry.ContainerTree.instance()
        native_tree.invalidateAll()
        assert native_tree.containsMachineDefinition("machine_1") is True
        assert native_tree.containsMachineDefinition("missing_machine") is False
        assert native_tree.isMachineCached("machine_1") is False

        native_tree.getMachineNode("machine_1")

        assert native_tree.isMachineCached("machine_1") is True


def test_native_container_tree_lazy_loads_machine_metadata_by_id():
    machine_metadata = {
        "id": "machine_1",
        "type": "machine",
        "has_materials": "true",
        "has_variants": "true",
        "has_machine_quality": "true",
        "quality_definition": "machine_1",
    }

    class LazyMetadataRegistry:
        def __init__(self):
            self.metadata = {}

        def findContainersMetadata(self, **kwargs):
            if kwargs.get("id") != "machine_1":
                return []
            self.metadata["machine_1"] = machine_metadata
            return [machine_metadata]

        def findInstanceContainersMetadata(self, **kwargs):
            return []

        def findInstanceContainers(self, **kwargs):
            return []

    registry = LazyMetadataRegistry()

    with patch("UM.Settings.ContainerRegistry.ContainerRegistry.getInstance", MagicMock(return_value = registry)):
        native_tree = _container_registry.ContainerTree.instance()
        native_tree.invalidateAll()

        assert native_tree.containsMachineDefinition("machine_1") is True

        machine_node = native_tree.getMachineNode("machine_1")

    assert machine_node.quality_definition == "machine_1"
    assert machine_node.has_variants is True
    assert machine_node.has_materials is True


def test_native_registry_wrapper_queries_provider_results_when_metadata_snapshot_is_cold():
    registry = MagicMock()

    machine_metadata = {"id": "machine_1", "type": "machine"}
    variant_metadata = {"id": "variant_1", "type": "variant", "name": "Variant One", "hardware_type": "nozzle", "definition": "machine_1"}
    extruder_quality_metadata = {"id": "quality_1", "type": "quality", "quality_type": "normal", "material": "material_1", "name": "Normal", "definition": "machine_1", "variant": "Variant One"}

    def find_instance_containers_metadata(**kwargs):
        if kwargs.get("type") == "variant" and kwargs.get("definition") == "machine_1":
            return [variant_metadata]
        if kwargs.get("type") == "quality":
            if kwargs.get("definition") == "machine_1" and kwargs.get("variant") == "Variant One" and kwargs.get("material") == "material_1":
                return [extruder_quality_metadata]
            return []
        return []

    registry.metadata = {"machine_1": machine_metadata}
    registry.findInstanceContainersMetadata.side_effect = find_instance_containers_metadata
    registry.findContainersMetadata.side_effect = lambda **kwargs: [{"id": kwargs["id"]}] if kwargs.get("id") == "machine_1" else []

    with patch("UM.Settings.ContainerRegistry.ContainerRegistry.getInstance", MagicMock(return_value = registry)):
        wrapper = _container_registry.ContainerRegistryWrapper()
        variants = wrapper.findInstanceContainersMetadata(type = "variant", definition = "machine_1", hardware_type = "nozzle")
        qualities = wrapper.findInstanceContainersMetadata(type = "quality", definition = "machine_1", variant = "Variant One", material = "material_1")

    assert variants == [variant_metadata]
    assert qualities == [extruder_quality_metadata]


def _build_native_quality_registry(*, include_buildplate_variant = False, include_global_quality = True, include_extruder_quality = True, include_no_material_quality = False):
    registry = MagicMock()

    machine_metadata = {
        "id": "machine_1",
        "type": "machine",
        "has_materials": "true",
        "has_variants": "true",
        "has_machine_quality": "true",
        "quality_definition": "machine_1",
    }
    variant_metadata = {"id": "variant_1", "type": "variant", "name": "Variant One", "hardware_type": "nozzle", "definition": "machine_1"}
    buildplate_variant_metadata = {"id": "buildplate_1", "type": "variant", "name": "Glass", "hardware_type": "buildplate", "definition": "machine_1"}
    global_quality_metadata = {"id": "global_quality_1", "type": "quality", "quality_type": "normal", "name": "Normal", "global_quality": "True", "definition": "machine_1"}
    material_metadata = {"id": "material_1", "type": "material", "base_file": "material_1", "material": "pla", "brand": "generic", "GUID": "guid-1", "definition": "machine_1", "variant_name": "Variant One", "approximate_diameter": "3"}
    extruder_quality_metadata = {"id": "quality_1", "type": "quality", "quality_type": "normal", "material": "material_1", "name": "Normal", "definition": "machine_1", "variant": "Variant One"}
    no_material_quality_metadata = {"id": "quality_no_materials", "type": "quality", "quality_type": "normal", "name": "Normal", "definition": "machine_1"}
    intent_metadata = {"id": "engineering_intent", "type": "intent", "intent_category": "engineering", "quality_type": "normal", "material": "material_1", "definition": "machine_1", "variant": "Variant One"}

    def find_containers_metadata(**kwargs):
        if kwargs.get("id") == "machine_1":
            return [machine_metadata]
        return []

    def find_instance_containers_metadata(**kwargs):
        if kwargs.get("type") == "variant" and kwargs.get("definition") == "machine_1":
            variants = [variant_metadata]
            if include_buildplate_variant:
                variants.append(buildplate_variant_metadata)
            if kwargs.get("hardware_type") == "nozzle":
                return [variant for variant in variants if variant.get("hardware_type") == "nozzle"]
            return variants
        if kwargs.get("type") == "material":
            definition = kwargs.get("definition")
            variant_name = kwargs.get("variant_name")
            if definition == "fdmprinter":
                return []
            if definition == "machine_1" and variant_name in (None, "Variant One"):
                return [material_metadata]
            if definition == "machine_1" and variant_name == "":
                return [material_metadata]
            return []
        if kwargs.get("type") == "quality":
            if kwargs.get("global_quality") == "True":
                return [global_quality_metadata] if include_global_quality else []
            if kwargs.get("definition") == "machine_1" and kwargs.get("variant") in (None, "") and kwargs.get("material") in (None, ""):
                return [no_material_quality_metadata] if include_no_material_quality else []
            if kwargs.get("definition") == "machine_1" and kwargs.get("variant") == "Variant One" and kwargs.get("material") == "material_1":
                return [extruder_quality_metadata] if include_extruder_quality else []
            return []
        if kwargs.get("type") == "intent":
            if kwargs.get("definition") == "machine_1" and kwargs.get("variant") == "Variant One" and kwargs.get("material") == "material_1" and kwargs.get("quality_type") == "normal":
                return [intent_metadata]
            return []
        return []

    def find_instance_containers(**kwargs):
        container_id = kwargs.get("id")
        if container_id in {"global_quality_1", "quality_1", "engineering_intent", "empty_intent", "empty_quality"}:
            return [MagicMock(getId = MagicMock(return_value = container_id))]
        return []

    registry.findContainersMetadata.side_effect = find_containers_metadata
    registry.findInstanceContainersMetadata.side_effect = find_instance_containers_metadata
    registry.findInstanceContainers.side_effect = find_instance_containers
    registry.metadata = {
        "machine_1": machine_metadata,
        "variant_1": variant_metadata,
        "material_1": material_metadata,
    }
    if include_buildplate_variant:
        registry.metadata["buildplate_1"] = buildplate_variant_metadata
    if include_global_quality:
        registry.metadata["global_quality_1"] = global_quality_metadata
    if include_extruder_quality:
        registry.metadata["quality_1"] = extruder_quality_metadata
        registry.metadata["engineering_intent"] = intent_metadata
    if include_no_material_quality:
        registry.metadata["quality_no_materials"] = no_material_quality_metadata
    return registry


def _build_native_ordered_fallback_registry():
    registry = MagicMock()

    machine_metadata = {
        "id": "machine_1",
        "type": "machine",
        "has_materials": "true",
        "has_variants": "true",
        "has_machine_quality": "true",
        "quality_definition": "machine_1",
        "preferred_variant_name": "missing_variant",
        "preferred_material": "missing_material",
        "preferred_quality_type": "missing_quality",
    }
    variants = [
        {"id": "variant_a", "type": "variant", "name": "Variant Alpha", "hardware_type": "nozzle", "definition": "machine_1"},
        {"id": "variant_b", "type": "variant", "name": "Variant Beta", "hardware_type": "nozzle", "definition": "machine_1"},
    ]
    materials_by_variant = {
        "Variant Alpha": [
            {"id": "material_first", "type": "material", "base_file": "material_first", "material": "pla", "brand": "generic", "GUID": "guid-first", "approximate_diameter": "3", "definition": "machine_1", "variant_name": "Variant Alpha"},
            {"id": "material_second", "type": "material", "base_file": "material_second", "material": "pla", "brand": "generic", "GUID": "guid-second", "approximate_diameter": "3", "definition": "machine_1", "variant_name": "Variant Alpha"},
        ],
        "Variant Beta": [
            {"id": "material_third", "type": "material", "base_file": "material_third", "material": "pla", "brand": "generic", "GUID": "guid-third", "approximate_diameter": "3", "definition": "machine_1", "variant_name": "Variant Beta"},
        ],
    }
    global_qualities = [
        {"id": "global_quality_first", "type": "quality", "quality_type": "draft", "name": "Draft", "global_quality": "True", "definition": "machine_1"},
        {"id": "global_quality_second", "type": "quality", "quality_type": "normal", "name": "Normal", "global_quality": "True", "definition": "machine_1"},
    ]
    qualities_by_material = {
        "material_first": [
            {"id": "quality_first", "type": "quality", "quality_type": "draft", "material": "material_first", "name": "Draft", "definition": "machine_1", "variant": "Variant Alpha"},
            {"id": "quality_second", "type": "quality", "quality_type": "normal", "material": "material_first", "name": "Normal", "definition": "machine_1", "variant": "Variant Alpha"},
        ],
        "material_second": [
            {"id": "quality_third", "type": "quality", "quality_type": "draft", "material": "material_second", "name": "Draft", "definition": "machine_1", "variant": "Variant Alpha"},
        ],
        "material_third": [
            {"id": "quality_fourth", "type": "quality", "quality_type": "draft", "material": "material_third", "name": "Draft", "definition": "machine_1", "variant": "Variant Beta"},
        ],
    }
    metadata_by_id = {item["id"]: item for group in materials_by_variant.values() for item in group}

    def find_containers_metadata(**kwargs):
        container_id = kwargs.get("id")
        if container_id == "machine_1":
            return [machine_metadata]
        if container_id in metadata_by_id:
            return [metadata_by_id[container_id]]
        return []

    def find_instance_containers_metadata(**kwargs):
        if kwargs.get("type") == "variant" and kwargs.get("definition") == "machine_1":
            if kwargs.get("hardware_type") == "nozzle":
                return list(variants)
            return list(variants)
        if kwargs.get("type") == "material":
            all_materials = [material for group in materials_by_variant.values() for material in group]
            if kwargs.get("definition") == "fdmprinter":
                return []
            if kwargs.get("definition") == "machine_1":
                variant_name = kwargs.get("variant_name")
                if variant_name not in (None, ""):
                    return list(materials_by_variant.get(variant_name, []))
                return list(all_materials)
            if kwargs.get("definition") in (None, ""):
                filtered_materials = list(all_materials)
                if kwargs.get("variant_name") not in (None, ""):
                    filtered_materials = [material for material in filtered_materials if material.get("variant_name") == kwargs["variant_name"]]
                if kwargs.get("material") not in (None, ""):
                    filtered_materials = [material for material in filtered_materials if material.get("material") == kwargs["material"]]
                if kwargs.get("brand") not in (None, ""):
                    filtered_materials = [material for material in filtered_materials if material.get("brand") == kwargs["brand"]]
                if kwargs.get("GUID") not in (None, ""):
                    filtered_materials = [material for material in filtered_materials if material.get("GUID") == kwargs["GUID"]]
                return filtered_materials
            return []
        if kwargs.get("type") == "quality":
            if kwargs.get("global_quality") in ("True", True):
                return list(global_qualities)
            if kwargs.get("definition") == "machine_1":
                material = kwargs.get("material")
                if material not in (None, ""):
                    return list(qualities_by_material.get(material, []))
                qualities = [quality for material_qualities in qualities_by_material.values() for quality in material_qualities]
                if kwargs.get("variant") not in (None, ""):
                    qualities = [quality for quality in qualities if quality.get("variant") == kwargs["variant"]]
                return qualities
            return []
        if kwargs.get("type") == "intent":
            return []
        return []

    def find_instance_containers(**kwargs):
        container_id = kwargs.get("id")
        if container_id in {"global_quality_first", "global_quality_second", "quality_first", "quality_second", "quality_third", "quality_fourth", "empty_quality", "empty_intent"}:
            return [MagicMock(getId = MagicMock(return_value = container_id))]
        return []

    registry.findContainersMetadata.side_effect = find_containers_metadata
    registry.findInstanceContainersMetadata.side_effect = find_instance_containers_metadata
    registry.findInstanceContainers.side_effect = find_instance_containers
    registry.metadata = {
        "machine_1": machine_metadata,
        "variant_a": variants[0],
        "variant_b": variants[1],
        "material_first": materials_by_variant["Variant Alpha"][0],
        "material_second": materials_by_variant["Variant Alpha"][1],
        "material_third": materials_by_variant["Variant Beta"][0],
        "global_quality_first": global_qualities[0],
        "global_quality_second": global_qualities[1],
        "quality_first": qualities_by_material["material_first"][0],
        "quality_second": qualities_by_material["material_first"][1],
        "quality_third": qualities_by_material["material_second"][0],
        "quality_fourth": qualities_by_material["material_third"][0],
    }
    return registry


def _build_global_stack(variant_name: str = "Variant One", material_base_file: str = "material_1", has_materials = "true"):
    extruder = SimpleNamespace(
        isEnabled = True,
        variant = SimpleNamespace(getName = MagicMock(return_value = variant_name)),
        material = SimpleNamespace(getMetaDataEntry = MagicMock(return_value = material_base_file))
    )

    global_stack = SimpleNamespace(
        definition = SimpleNamespace(getId = MagicMock(return_value = "machine_1")),
        extruderList = [extruder],
        getMetaDataEntry = MagicMock(side_effect = lambda key: has_materials if key == "has_materials" else None)
    )
    return global_stack


def _build_disabled_global_stack(variant_name: str = "Variant One"):
    global_stack = _build_global_stack(variant_name)
    global_stack.extruderList[0].isEnabled = False
    return global_stack


def _build_application(global_stack):
    application = MagicMock(getGlobalContainerStack = MagicMock(return_value = global_stack))

    empty_quality_container = MagicMock()
    empty_quality_container.getMetaData = MagicMock(return_value = {
        "id": "empty_quality",
        "quality_type": "not_supported",
        "type": "quality",
        "name": "Not supported",
        "supported": False
    })
    application.empty_quality_container = empty_quality_container
    application.empty_intent_container = MagicMock()
    return application


def test_native_quality_groups_expose_intents_on_extruder_nodes():
    registry = _build_native_quality_registry()
    application = _build_application(_build_global_stack())

    with patch("UM.Settings.ContainerRegistry.ContainerRegistry.getInstance", MagicMock(return_value = registry)):
        with patch("cura.CuraApplication.CuraApplication.getInstance", MagicMock(return_value = application)):
            native_tree = _container_registry.ContainerTree.instance()
            native_tree.invalidateAll()

            quality_groups = native_tree.getCurrentQualityGroups()

    quality_node = quality_groups["normal"].nodes_for_extruders[0]
    assert "engineering_intent" in quality_node.intents
    assert quality_node.intents["engineering_intent"].intent_category == "engineering"
    assert "empty_intent" in quality_node.intents


def test_native_quality_groups_fall_back_to_global_profiles_when_variant_is_missing():
    registry = _build_native_quality_registry()
    application = _build_application(_build_global_stack("Missing Variant"))

    with patch("UM.Settings.ContainerRegistry.ContainerRegistry.getInstance", MagicMock(return_value = registry)):
        with patch("cura.CuraApplication.CuraApplication.getInstance", MagicMock(return_value = application)):
            native_tree = _container_registry.ContainerTree.instance()
            native_tree.invalidateAll()

            quality_groups = native_tree.getCurrentQualityGroups()

    assert "normal" in quality_groups
    assert quality_groups["normal"].is_available is True


def test_native_quality_groups_remain_usable_after_tree_invalidation():
    registry = _build_native_quality_registry()
    application = _build_application(_build_global_stack())

    with patch("UM.Settings.ContainerRegistry.ContainerRegistry.getInstance", MagicMock(return_value = registry)):
        with patch("cura.CuraApplication.CuraApplication.getInstance", MagicMock(return_value = application)):
            native_tree = _container_registry.ContainerTree.instance()
            native_tree.invalidateAll()

            quality_groups = native_tree.getCurrentQualityGroups()
            native_tree.invalidateAll()

    quality_group = quality_groups["normal"]
    assert quality_group.node_for_global.getMetaDataEntry("name", "") == "Normal"
    assert quality_group.nodes_for_extruders[0].container_id == "quality_1"
    assert quality_group.nodes_for_extruders[0].intents["engineering_intent"].intent_category == "engineering"


def test_native_machine_node_only_requests_nozzle_variants():
    registry = _build_native_quality_registry(include_buildplate_variant = True)
    application = _build_application(_build_global_stack())

    with patch("UM.Settings.ContainerRegistry.ContainerRegistry.getInstance", MagicMock(return_value = registry)):
        with patch("cura.CuraApplication.CuraApplication.getInstance", MagicMock(return_value = application)):
            native_tree = _container_registry.ContainerTree.instance()
            native_tree.invalidateAll()
            machine_node = native_tree.cloneMachineNode("machine_1")

    assert list(machine_node.variants.keys()) == ["Variant One"]


def test_native_quality_groups_fall_back_to_empty_quality_when_globals_are_missing():
    registry = _build_native_quality_registry(include_global_quality = False, include_extruder_quality = False)
    application = _build_application(_build_global_stack())

    with patch("UM.Settings.ContainerRegistry.ContainerRegistry.getInstance", MagicMock(return_value = registry)):
        with patch("cura.CuraApplication.CuraApplication.getInstance", MagicMock(return_value = application)):
            native_tree = _container_registry.ContainerTree.instance()
            native_tree.invalidateAll()

            quality_groups = native_tree.getCurrentQualityGroups()

    assert "not_supported" in quality_groups
    assert quality_groups["not_supported"].node_for_global.container_id == "empty_quality"
    assert quality_groups["not_supported"].is_available is True


def test_native_quality_groups_do_not_mark_not_supported_available_when_material_quality_exists():
    registry = _build_native_quality_registry(include_global_quality = False, include_extruder_quality = True)
    application = _build_application(_build_global_stack())

    with patch("UM.Settings.ContainerRegistry.ContainerRegistry.getInstance", MagicMock(return_value = registry)):
        with patch("cura.CuraApplication.CuraApplication.getInstance", MagicMock(return_value = application)):
            native_tree = _container_registry.ContainerTree.instance()
            native_tree.invalidateAll()

            quality_groups = native_tree.getCurrentQualityGroups()

    assert "normal" in quality_groups
    assert quality_groups["normal"].is_available is True
    assert quality_groups["normal"].node_for_global.container_id == "empty_quality"
    assert quality_groups["normal"].nodes_for_extruders[0].container_id == "quality_1"


def test_native_quality_groups_use_material_fallbacks_when_globals_are_missing():
    registry = _build_native_ordered_fallback_registry()
    fallback_material_metadata = {
        "id": "material_brand_only",
        "type": "material",
        "base_file": "material_brand_only",
        "material": "pla",
        "brand": "generic",
        "GUID": "guid-brand-only",
        "approximate_diameter": "3",
        "definition": "machine_1",
        "variant_name": "Variant Alpha",
    }
    registry.metadata["material_brand_only"] = fallback_material_metadata

    original_find_instance_containers_metadata = registry.findInstanceContainersMetadata.side_effect

    def find_instance_containers_metadata(**kwargs):
        if kwargs.get("type") == "quality" and kwargs.get("global_quality") in ("True", True):
            return []
        if kwargs.get("type") == "material" and kwargs.get("definition") == "machine_1" and kwargs.get("variant_name") == "Variant Alpha":
            return original_find_instance_containers_metadata(**kwargs) + [fallback_material_metadata]
        if kwargs.get("type") == "quality" and kwargs.get("definition") == "machine_1" and kwargs.get("material") == "material_brand_only":
            return []
        return original_find_instance_containers_metadata(**kwargs)

    registry.findInstanceContainersMetadata.side_effect = find_instance_containers_metadata
    registry.metadata.pop("global_quality_first")
    registry.metadata.pop("global_quality_second")
    application = _build_application(_build_global_stack("Variant Alpha", "material_brand_only"))

    with patch("UM.Settings.ContainerRegistry.ContainerRegistry.getInstance", MagicMock(return_value = registry)):
        with patch("cura.CuraApplication.CuraApplication.getInstance", MagicMock(return_value = application)):
            native_tree = _container_registry.ContainerTree.instance()
            native_tree.invalidateAll()

            quality_groups = native_tree.getCurrentQualityGroups()

    assert set(quality_groups.keys()) == {"draft", "normal"}
    assert quality_groups["draft"].is_available is True
    assert quality_groups["normal"].is_available is True
    assert quality_groups["draft"].node_for_global.container_id == "empty_quality"
    assert quality_groups["draft"].nodes_for_extruders[0].container_id == "quality_first"
    assert quality_groups["normal"].node_for_global.container_id == "empty_quality"
    assert quality_groups["normal"].nodes_for_extruders[0].container_id == "quality_second"


def test_native_quality_changes_groups_keep_live_metadata_dicts():
    registry = _build_native_quality_registry()
    draft_global = {"id": "draft_global", "type": "quality_changes", "name": "Draft", "quality_type": "normal", "definition": "machine_1"}
    draft_extruder = {"id": "draft_extruder_0", "type": "quality_changes", "name": "Draft", "quality_type": "normal", "definition": "machine_1", "position": "0"}
    registry.metadata["draft_global"] = draft_global
    registry.metadata["draft_extruder_0"] = draft_extruder

    original_find_containers_metadata = registry.findContainersMetadata.side_effect

    def find_containers_metadata(**kwargs):
        if kwargs.get("type") == "quality_changes" and kwargs.get("definition") == "machine_1":
            return [draft_global, draft_extruder]
        return original_find_containers_metadata(**kwargs)

    registry.findContainersMetadata.side_effect = find_containers_metadata
    application = _build_application(_build_global_stack())

    with patch("UM.Settings.ContainerRegistry.ContainerRegistry.getInstance", MagicMock(return_value = registry)):
        with patch("cura.CuraApplication.CuraApplication.getInstance", MagicMock(return_value = application)):
            native_tree = _container_registry.ContainerTree.instance()
            native_tree.invalidateAll()

            quality_changes_group = native_tree.getCurrentQualityChangesGroups()[0]

    assert quality_changes_group.metadata_for_global is draft_global
    assert quality_changes_group.metadata_per_extruder[0] is draft_extruder

    quality_changes_group.metadata_for_global["quality_type"] = "not_supported"
    quality_changes_group.metadata_per_extruder[0]["quality_type"] = "not_supported"

    assert registry.metadata["draft_global"]["quality_type"] == "not_supported"
    assert registry.metadata["draft_extruder_0"]["quality_type"] == "not_supported"


def test_native_quality_groups_remain_available_when_all_extruders_are_disabled():
    registry = _build_native_quality_registry()
    application = _build_application(_build_disabled_global_stack())

    with patch("UM.Settings.ContainerRegistry.ContainerRegistry.getInstance", MagicMock(return_value = registry)):
        with patch("cura.CuraApplication.CuraApplication.getInstance", MagicMock(return_value = application)):
            native_tree = _container_registry.ContainerTree.instance()
            native_tree.invalidateAll()

            quality_groups = native_tree.getCurrentQualityGroups()

    assert "normal" in quality_groups
    assert quality_groups["normal"].is_available is True


def test_native_quality_groups_follow_runtime_has_materials_override():
    registry = _build_native_quality_registry(include_no_material_quality = True)
    application = _build_application(_build_global_stack(material_base_file = "empty_material", has_materials = None))

    with patch("UM.Settings.ContainerRegistry.ContainerRegistry.getInstance", MagicMock(return_value = registry)):
        with patch("cura.CuraApplication.CuraApplication.getInstance", MagicMock(return_value = application)):
            native_tree = _container_registry.ContainerTree.instance()
            native_tree.invalidateAll()

            quality_groups = native_tree.getCurrentQualityGroups()

    assert "normal" in quality_groups
    assert quality_groups["normal"].nodes_for_extruders[0].container_id == "quality_no_materials"


def test_native_cloned_machine_node_exposes_loaded_variant_material_quality_tree():
    registry = _build_native_quality_registry()
    application = _build_application(_build_global_stack())

    with patch("UM.Settings.ContainerRegistry.ContainerRegistry.getInstance", MagicMock(return_value = registry)):
        with patch("cura.CuraApplication.CuraApplication.getInstance", MagicMock(return_value = application)):
            native_tree = _container_registry.ContainerTree.instance()
            native_tree.invalidateAll()
            machine_node = native_tree.cloneMachineNode("machine_1")

    assert machine_node.quality_definition == "machine_1"
    assert "Variant One" in machine_node.variants
    variant_node = machine_node.variants["Variant One"]
    assert variant_node.machine.container_id == "machine_1"
    assert "material_1" in variant_node.materials
    material_node = variant_node.preferredMaterial(3)
    assert material_node.base_file == "material_1"
    quality_node = material_node.preferredQuality()
    assert quality_node.container_id == "quality_1"
    assert machine_node.preferredGlobalQuality().container_id == "global_quality_1"


def test_native_cloned_machine_node_preserves_insertion_order_for_fallbacks():
    registry = _build_native_ordered_fallback_registry()
    application = _build_application(_build_global_stack("Missing Variant", "material_first"))

    with patch("UM.Settings.ContainerRegistry.ContainerRegistry.getInstance", MagicMock(return_value = registry)):
        with patch("cura.CuraApplication.CuraApplication.getInstance", MagicMock(return_value = application)):
            native_tree = _container_registry.ContainerTree.instance()
            native_tree.invalidateAll()
            machine_node = native_tree.cloneMachineNode("machine_1")

    assert list(machine_node.variants.keys()) == ["Variant Alpha", "Variant Beta"]
    variant_node = next(iter(machine_node.variants.values()))
    assert variant_node.container_id == "variant_a"
    assert list(variant_node.materials.keys()) == ["material_first", "material_second", "material_third"]
    material_node = variant_node.preferredMaterial(3)
    assert material_node.container_id == "material_first"
    assert list(material_node.qualities.keys()) == ["quality_first", "quality_second"]
    assert material_node.preferredQuality().container_id == "quality_first"
    assert list(machine_node.global_qualities.keys()) == ["draft", "normal"]
    assert machine_node.preferredGlobalQuality().container_id == "global_quality_first"


def test_native_material_quality_brand_fallback_includes_variant_specific_reference_materials():
    registry = _build_native_ordered_fallback_registry()
    fallback_material_metadata = {
        "id": "material_brand_only",
        "type": "material",
        "base_file": "material_brand_only",
        "material": "pla",
        "brand": "generic",
        "GUID": "guid-brand-only",
        "approximate_diameter": "3",
        "definition": "machine_1",
        "variant_name": "Variant Alpha",
    }
    registry.metadata["material_brand_only"] = fallback_material_metadata

    original_find_instance_containers_metadata = registry.findInstanceContainersMetadata.side_effect

    def find_instance_containers_metadata(**kwargs):
        if kwargs.get("type") == "material" and kwargs.get("definition") == "machine_1" and kwargs.get("variant_name") == "Variant Alpha":
            return original_find_instance_containers_metadata(**kwargs) + [fallback_material_metadata]
        if kwargs.get("type") == "quality" and kwargs.get("definition") == "machine_1" and kwargs.get("material") == "material_brand_only":
            return []
        return original_find_instance_containers_metadata(**kwargs)

    registry.findInstanceContainersMetadata.side_effect = find_instance_containers_metadata
    application = _build_application(_build_global_stack("Variant Alpha", "material_brand_only"))

    with patch("UM.Settings.ContainerRegistry.ContainerRegistry.getInstance", MagicMock(return_value = registry)):
        with patch("cura.CuraApplication.CuraApplication.getInstance", MagicMock(return_value = application)):
            native_tree = _container_registry.ContainerTree.instance()
            native_tree.invalidateAll()
            machine_node = native_tree.cloneMachineNode("machine_1")

    material_node = machine_node.variants["Variant Alpha"].materials["material_brand_only"]
    assert material_node.preferredQuality().container_id == "quality_first"


def test_native_machine_node_refreshes_cached_metadata_after_metadata_change():
    registry = MagicMock()

    machine_metadata = {
        "id": "machine_1",
        "type": "machine",
        "has_materials": "true",
        "has_variants": "true",
        "has_machine_quality": "true",
        "quality_definition": "machine_1",
        "preferred_variant_name": "Variant One",
    }
    variant_metadata = {"id": "variant_1", "type": "variant", "name": "Variant One", "hardware_type": "nozzle", "definition": "machine_1"}
    material_metadata = {"id": "material_1", "type": "material", "base_file": "material_1", "material": "pla", "brand": "generic", "GUID": "guid-1", "definition": "machine_1", "variant_name": "Variant One", "approximate_diameter": "3"}
    global_quality_metadata = {"id": "global_quality_1", "type": "quality", "quality_type": "normal", "name": "Normal", "global_quality": "True", "definition": "machine_1"}
    extruder_quality_metadata = {"id": "quality_1", "type": "quality", "quality_type": "normal", "material": "material_1", "name": "Normal", "definition": "machine_1", "variant": "Variant One"}

    def find_containers_metadata(**kwargs):
        if kwargs.get("id") == "machine_1":
            return [dict(machine_metadata)]
        return []

    def find_instance_containers_metadata(**kwargs):
        if kwargs.get("type") == "variant" and kwargs.get("definition") == "machine_1":
            return [variant_metadata]
        if kwargs.get("type") == "material":
            if kwargs.get("definition") == "fdmprinter":
                return []
            if kwargs.get("definition") == "machine_1" and kwargs.get("variant_name") in (None, "Variant One"):
                return [material_metadata]
            return []
        if kwargs.get("type") == "quality":
            if kwargs.get("global_quality") in ("True", True):
                return [global_quality_metadata]
            if kwargs.get("definition") == "machine_1" and kwargs.get("variant") == "Variant One" and kwargs.get("material") == "material_1":
                return [extruder_quality_metadata]
            return []
        if kwargs.get("type") == "intent":
            return []
        return []

    registry.findContainersMetadata.side_effect = find_containers_metadata
    registry.findInstanceContainersMetadata.side_effect = find_instance_containers_metadata
    registry.findInstanceContainers.side_effect = lambda **kwargs: []
    registry.metadata = {
        "machine_1": machine_metadata,
        "variant_1": variant_metadata,
        "material_1": material_metadata,
        "global_quality_1": global_quality_metadata,
        "quality_1": extruder_quality_metadata,
    }

    application = _build_application(_build_global_stack())

    with patch("UM.Settings.ContainerRegistry.ContainerRegistry.getInstance", MagicMock(return_value = registry)):
        with patch("cura.CuraApplication.CuraApplication.getInstance", MagicMock(return_value = application)):
            native_tree = _container_registry.ContainerTree.instance()
            native_tree.invalidateAll()

            first_machine_node = native_tree.cloneMachineNode("machine_1")
            assert first_machine_node.preferred_variant_name == "Variant One"

            machine_metadata["preferred_variant_name"] = "Updated Variant"
            native_tree.onContainerMetaDataChanged("machine_1")

            refreshed_machine_node = native_tree.cloneMachineNode("machine_1")

    assert refreshed_machine_node.preferred_variant_name == "Updated Variant"


def test_native_cached_machine_nodes_survive_tree_invalidation_while_referenced():
    registry = _build_native_quality_registry()
    application = _build_application(_build_global_stack())

    with patch("UM.Settings.ContainerRegistry.ContainerRegistry.getInstance", MagicMock(return_value = registry)):
        with patch("cura.CuraApplication.CuraApplication.getInstance", MagicMock(return_value = application)):
            native_tree = _container_registry.ContainerTree.instance()
            native_tree.invalidateAll()

            machine_node = native_tree.machines["machine_1"]
            material_node = machine_node.variants["Variant One"].materials["material_1"]

            native_tree.onContainerMetaDataChanged("machine_1")

    assert machine_node.container_id == "machine_1"
    assert machine_node.quality_definition == "machine_1"
    assert material_node.base_file == "material_1"
    assert material_node.variant.container_id == "variant_1"
    assert material_node.variant.machine.container_id == "machine_1"
