# Copyright (c) 2019 Ultimaker B.V.
# Cura is released under the terms of the LGPLv3 or higher.
from UM.Logger import Logger
from UM.Settings.ContainerRegistry import ContainerRegistry  # To listen to containers being added.
from UM.Signal import Signal
import cura.CuraApplication  # Imported like this to prevent circular dependencies.
from cura.Native import _container_registry
from cura.Machines.MachineNode import MachineNode
from cura.Settings.GlobalStack import GlobalStack  # To listen only to global stacks being added.

from typing import Dict, List, Optional, TYPE_CHECKING
from types import SimpleNamespace
import time

if TYPE_CHECKING:
    from cura.Machines.QualityGroup import QualityGroup
    from cura.Machines.QualityChangesGroup import QualityChangesGroup
    from UM.Settings.ContainerStack import ContainerStack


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
        self.machines = self._MachineNodeMap(self)  # Mapping from definition ID to machine nodes with lazy loading.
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
        be activated, test for the ``QualityChangesGroup.is_available`` property.

        :return: A list of all quality changes groups.
        """

        global_stack = cura.CuraApplication.CuraApplication.getInstance().getGlobalContainerStack()
        if global_stack is None:
            return []
        return self._native_tree.getCurrentQualityChangesGroups()

    def _onStartupFinished(self) -> None:
        """Ran after completely starting up the application."""
        Logger.log("d", "ContainerTree MachineNodes remain lazy after startup")

    def _invalidateCaches(self) -> None:
        self._native_tree.invalidateAll()
        self.machines.clear()

    def _notifyMaterialChanged(self, container) -> None:
        if container.getMetaDataEntry("type") != "material":
            return

        material_definition = container.getMetaDataEntry("definition")
        material_variant_name = container.getMetaDataEntry("variant_name")
        base_file = container.getMetaDataEntry("base_file")

        for machine_node in self.machines._machines.values():
            if material_definition not in {"fdmprinter", machine_node.container_id}:
                continue

            if machine_node.has_variants:
                if material_variant_name:
                    variant_nodes = [machine_node.variants[material_variant_name]] if material_variant_name in machine_node.variants else []
                else:
                    variant_nodes = list(machine_node.variants.values())
            else:
                variant_node = machine_node.variants.get("empty")
                variant_nodes = [variant_node] if variant_node else []

            for variant_node in variant_nodes:
                material_node = variant_node.materials.get(base_file)
                if material_node is not None:
                    self.materialsChanged.emit(material_node)
                else:
                    self.materialsChanged.emit(SimpleNamespace(
                        variant = SimpleNamespace(
                            container_id = variant_node.container_id,
                            machine = SimpleNamespace(container_id = machine_node.container_id)
                        )
                    ))

    def _onContainerAdded(self, container) -> None:
        self._notifyMaterialChanged(container)
        self._invalidateCaches()

    def _onContainerRemoved(self, container) -> None:
        self._notifyMaterialChanged(container)
        self._native_tree.onContainerRemoved(container.getId())
        self.machines.clear()

    def _onContainerMetaDataChanged(self, container, **kwargs) -> None:
        self._notifyMaterialChanged(container)
        self._native_tree.onContainerMetaDataChanged(container.getId())
        self.machines.clear()

    class _MachineNodeMap:
        """Dictionary-like object that contains the machines.

        This handles the lazy loading of MachineNodes.
        """

        def __init__(self, owner: "ContainerTree") -> None:
            self._owner = owner
            self._machines = {}  # type: Dict[str, MachineNode]

        def __contains__(self, definition_id: str) -> bool:
            """Returns whether a printer with a certain definition ID exists.

            This is regardless of whether or not the printer is loaded yet.

            :param definition_id: The definition to look for.

            :return: Whether or not a printer definition exists with that name.
            """

            return self._owner._native_tree.containsMachineDefinition(definition_id)

        def __getitem__(self, definition_id: str) -> MachineNode:
            """Returns a machine node for the specified definition ID.

            If the machine node wasn't loaded yet, this will load it lazily.

            :param definition_id: The definition to look for.

            :return: A machine node for that definition.
            """

            if definition_id not in self._machines:
                self._owner._native_tree.getMachineNode(definition_id)
                start_time = time.time()
                self._machines[definition_id] = MachineNode(definition_id)
                self._machines[definition_id].materialsChanged.connect(self._owner.materialsChanged)
                Logger.log("d", "Adding container tree for {definition_id} took {duration} seconds.".format(definition_id = definition_id, duration = time.time() - start_time))
            return self._machines[definition_id]

        def get(self, definition_id: str, default: Optional[MachineNode] = None) -> Optional[MachineNode]:
            """Gets a machine node for the specified definition ID, with default.

            The default is returned if there is no definition with the specified ID. If the machine node wasn't
            loaded yet, this will load it lazily.

            :param definition_id: The definition to look for.
            :param default: The machine node to return if there is no machine with that definition (can be ``None``
            optionally or if not provided).

            :return: A machine node for that definition, or the default if there is no definition with the provided
            definition_id.
            """

            if definition_id not in self:
                return default
            return self[definition_id]

        def is_loaded(self, definition_id: str) -> bool:
            """Returns whether we've already cached this definition's node.

            :param definition_id: The definition that we may have cached.

            :return: ``True`` if it's cached.
            """

            return self._owner._native_tree.isMachineCached(definition_id)

        def clear(self) -> None:
            self._machines.clear()
