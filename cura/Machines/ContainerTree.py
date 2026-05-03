# Copyright (c) 2019 Ultimaker B.V.
# Cura is released under the terms of the LGPLv3 or higher.
from UM.Logger import Logger
from UM.Settings.ContainerRegistry import ContainerRegistry  # To listen to containers being added.
from UM.Signal import Signal
import cura.CuraApplication  # Imported like this to prevent circular dependencies.
from cura.Native import _container_registry
from cura.Settings.GlobalStack import GlobalStack  # To listen only to global stacks being added.

from typing import Dict, List, Optional, TYPE_CHECKING, Any

if TYPE_CHECKING:
    from cura.Machines.MachineNode import MachineNode
    from cura.Machines.QualityChangesGroup import QualityChangesGroup
    from cura.Machines.QualityGroup import QualityGroup
    from UM.Settings.ContainerStack import ContainerStack
else:
    MachineNode = Any  # Legacy runtime export for tests patching this module symbol.


class ContainerTree:
    """This class contains a look-up tree for which containers are available at which stages of configuration.

    The tree starts at the machine definitions. For every distinct definition there will be one machine node here.

    All of the fallbacks for material choices, quality choices, etc. should be encoded in this tree. There must
    always be at least one child node (for nodes that have children) but that child node may be a node representing
    the empty instance container.
    """

    __instance = None  # type: Optional["ContainerTree"]

    @classmethod
    def getInstance(cls):
        if cls.__instance is None:
            cls.__instance = ContainerTree()
        return cls.__instance

    def __init__(self) -> None:
        self._native_tree = _container_registry.ContainerTree.instance()
        self._native_tree.invalidateAll()
        self.machines = self._native_tree.machines  # Native mapping from definition ID to machine nodes with lazy loading.
        self._quality_changes_group_cache = {}  # type: Dict[Any, Any]
        self.materialsChanged = Signal()  # Emitted when any of the material nodes in the tree got changed.
        container_registry = ContainerRegistry.getInstance()
        container_registry.containerAdded.connect(self._onContainerAdded)
        container_registry.containerRemoved.connect(self._onContainerRemoved)
        container_registry.containerMetaDataChanged.connect(self._onContainerMetaDataChanged)
        cura.CuraApplication.CuraApplication.getInstance().initializationFinished.connect(self._onStartupFinished)  # Start the background task to load more machine nodes after start-up is completed.

    def getCurrentQualityGroups(self) -> Dict[str, "QualityGroup"]:
        """Get the quality groups available for the currently activated printer.

        This contains all quality groups, enabled or disabled. To check whether the quality group can be activated,
        test for the ``QualityGroup.is_available`` property.

        :return: For every quality type, one quality group.
        """

        global_stack = cura.CuraApplication.CuraApplication.getInstance().getGlobalContainerStack()
        if global_stack is None:
            return {}
        return self._native_tree.getCurrentQualityGroups()

    def getCurrentQualityChangesGroups(self) -> List["QualityChangesGroup"]:
        """Get the quality changes groups available for the currently activated printer.

        This contains all quality changes groups, enabled or disabled. To check whether the quality changes group can
        be activated, test for the ``is_available`` property.

        :return: A list of all quality changes groups.
        """

        global_stack = cura.CuraApplication.CuraApplication.getInstance().getGlobalContainerStack()
        if global_stack is None:
            return []
        return [self._bridgeNativeQualityChangesGroup(group) for group in self._native_tree.getCurrentQualityChangesGroups()]

    def _bridgeNativeQualityChangesGroup(self, native_group: Any) -> "QualityChangesGroup":
        """Convert native quality changes metadata into the QObject shape used by QML."""

        from cura.Machines.QualityChangesGroup import QualityChangesGroup

        cache_key = self._qualityChangesGroupCacheKey(native_group)
        quality_changes_group = self._quality_changes_group_cache.get(cache_key)
        if quality_changes_group is None:
            quality_changes_group = QualityChangesGroup(
                native_group.name,
                quality_type = native_group.quality_type,
                intent_category = native_group.intent_category,
                parent = cura.CuraApplication.CuraApplication.getInstance()
            )
            self._quality_changes_group_cache[cache_key] = quality_changes_group
        else:
            quality_changes_group.name = native_group.name
            quality_changes_group.quality_type = native_group.quality_type
            quality_changes_group.intent_category = native_group.intent_category

        quality_changes_group.is_available = native_group.is_available
        quality_changes_group.metadata_for_global = native_group.metadata_for_global
        quality_changes_group.metadata_per_extruder = native_group.metadata_per_extruder
        return quality_changes_group

    def _qualityChangesGroupCacheKey(self, native_group: Any) -> Any:
        global_id = native_group.metadata_for_global.get("id") if native_group.metadata_for_global else None
        extruder_ids = tuple(sorted((int(position), metadata.get("id")) for position, metadata in native_group.metadata_per_extruder.items()))
        return global_id, extruder_ids

    def _evictBridgedQualityChangesGroups(self, container_id: str) -> None:
        keys_to_remove = [
            cache_key
            for cache_key in self._quality_changes_group_cache
            if container_id == cache_key[0] or any(extruder_id == container_id for _, extruder_id in cache_key[1])
        ]
        for cache_key in keys_to_remove:
            quality_changes_group = self._quality_changes_group_cache.pop(cache_key)
            if quality_changes_group.parent() is not None:
                quality_changes_group.setParent(None)

    def _onStartupFinished(self) -> None:
        """Ran after completely starting up the application."""
        Logger.log("d", "ContainerTree MachineNodes remain lazy after startup")

    def _invalidateCaches(self) -> None:
        self._native_tree.invalidateAll()

    def _notifyMaterialChanged(self, container) -> None:
        _container_registry.emitMaterialChangedForLoadedMachines(self._native_tree, self.materialsChanged.emit, container)

    def _onContainerAdded(self, container) -> None:
        self._notifyMaterialChanged(container)
        self._native_tree.onContainerAdded(container.getId())

    def _onContainerRemoved(self, container) -> None:
        self._notifyMaterialChanged(container)
        self._evictBridgedQualityChangesGroups(container.getId())
        self._native_tree.onContainerRemoved(container.getId())

    def _onContainerMetaDataChanged(self, container, **kwargs) -> None:
        self._notifyMaterialChanged(container)
        self._native_tree.onContainerMetaDataChanged(container.getId())
