from types import SimpleNamespace
from unittest.mock import MagicMock, patch

from cura.Native import _container_registry


def test_native_container_tree_tracks_cached_machine_definitions():
    registry = MagicMock()
    registry.findContainersMetadata.side_effect = lambda **kwargs: [{"id": kwargs["id"]}] if kwargs.get("id") == "machine_1" else []

    with patch("UM.Settings.ContainerRegistry.ContainerRegistry.getInstance", MagicMock(return_value = registry)):
        native_tree = _container_registry.ContainerTree.instance()
        native_tree.invalidateAll()
        assert native_tree.containsMachineDefinition("machine_1") is True
        assert native_tree.containsMachineDefinition("missing_machine") is False
        assert native_tree.isMachineCached("machine_1") is False

        native_tree.getMachineNode("machine_1")

        assert native_tree.isMachineCached("machine_1") is True


def _build_native_quality_registry(*, include_buildplate_variant = False, include_global_quality = True, include_extruder_quality = True, include_no_material_quality = False):
    registry = MagicMock()

    machine_metadata = {
        "id": "machine_1",
        "has_materials": "true",
        "has_variants": "true",
        "has_machine_quality": "true",
        "quality_definition": "machine_1",
    }
    variant_metadata = {"id": "variant_1", "name": "Variant One", "hardware_type": "nozzle"}
    buildplate_variant_metadata = {"id": "buildplate_1", "name": "Glass", "hardware_type": "buildplate"}
    global_quality_metadata = {"id": "global_quality_1", "quality_type": "normal", "name": "Normal", "global_quality": "True"}
    material_metadata = {"id": "material_1", "base_file": "material_1", "material": "pla", "brand": "generic", "GUID": "guid-1"}
    extruder_quality_metadata = {"id": "quality_1", "quality_type": "normal", "material": "material_1", "name": "Normal"}
    no_material_quality_metadata = {"id": "quality_no_materials", "quality_type": "normal", "name": "Normal"}
    intent_metadata = {"id": "engineering_intent", "intent_category": "engineering", "quality_type": "normal", "material": "material_1"}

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
    return registry


def _build_native_ordered_fallback_registry():
    registry = MagicMock()

    machine_metadata = {
        "id": "machine_1",
        "has_materials": "true",
        "has_variants": "true",
        "has_machine_quality": "true",
        "quality_definition": "machine_1",
        "preferred_variant_name": "missing_variant",
        "preferred_material": "missing_material",
        "preferred_quality_type": "missing_quality",
    }
    variants = [
        {"id": "variant_a", "name": "Variant Alpha", "hardware_type": "nozzle"},
        {"id": "variant_b", "name": "Variant Beta", "hardware_type": "nozzle"},
    ]
    materials_by_variant = {
        "Variant Alpha": [
            {"id": "material_first", "base_file": "material_first", "material": "pla", "brand": "generic", "GUID": "guid-first", "approximate_diameter": "3"},
            {"id": "material_second", "base_file": "material_second", "material": "pla", "brand": "generic", "GUID": "guid-second", "approximate_diameter": "3"},
        ],
        "Variant Beta": [
            {"id": "material_third", "base_file": "material_third", "material": "pla", "brand": "generic", "GUID": "guid-third", "approximate_diameter": "3"},
        ],
    }
    global_qualities = [
        {"id": "global_quality_first", "quality_type": "draft", "name": "Draft", "global_quality": "True"},
        {"id": "global_quality_second", "quality_type": "normal", "name": "Normal", "global_quality": "True"},
    ]
    qualities_by_material = {
        "material_first": [
            {"id": "quality_first", "quality_type": "draft", "material": "material_first", "name": "Draft"},
            {"id": "quality_second", "quality_type": "normal", "material": "material_first", "name": "Normal"},
        ],
        "material_second": [
            {"id": "quality_third", "quality_type": "draft", "material": "material_second", "name": "Draft"},
        ],
        "material_third": [
            {"id": "quality_fourth", "quality_type": "draft", "material": "material_third", "name": "Draft"},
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
            if kwargs.get("definition") == "fdmprinter":
                return []
            if kwargs.get("definition") == "machine_1":
                return list(materials_by_variant.get(kwargs.get("variant_name"), []))
            return []
        if kwargs.get("type") == "quality":
            if kwargs.get("global_quality") in ("True", True):
                return list(global_qualities)
            if kwargs.get("definition") == "machine_1":
                return list(qualities_by_material.get(kwargs.get("material"), []))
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
            native_tree.getCurrentQualityGroups()

    variant_calls = [call.kwargs for call in registry.findInstanceContainersMetadata.call_args_list if call.kwargs.get("type") == "variant"]
    assert variant_calls
    assert all(call.get("hardware_type") == "nozzle" for call in variant_calls)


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
    assert list(variant_node.materials.keys()) == ["material_first", "material_second"]
    material_node = variant_node.preferredMaterial(3)
    assert material_node.container_id == "material_first"
    assert list(material_node.qualities.keys()) == ["quality_first", "quality_second"]
    assert material_node.preferredQuality().container_id == "quality_first"
    assert list(machine_node.global_qualities.keys()) == ["draft", "normal"]
    assert machine_node.preferredGlobalQuality().container_id == "global_quality_first"


def test_native_cloned_machine_node_supports_machine_settings_reload_hook():
    registry = _build_native_quality_registry()
    application = _build_application(_build_global_stack())

    with patch("UM.Settings.ContainerRegistry.ContainerRegistry.getInstance", MagicMock(return_value = registry)):
        with patch("cura.CuraApplication.CuraApplication.getInstance", MagicMock(return_value = application)):
            native_tree = _container_registry.ContainerTree.instance()
            native_tree.invalidateAll()
            machine_node = native_tree.cloneMachineNode("machine_1")

    assert "material_1" in machine_node.variants["Variant One"].materials
    machine_node.has_materials = False
    machine_node._loadAll()
    assert list(machine_node.variants["Variant One"].materials.keys()) == ["empty_material"]
