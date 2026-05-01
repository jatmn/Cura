#  Copyright (c) 2024 UltiMaker
#  Cura is released under the terms of the LGPLv3 or higher.
import uuid

from enum import IntEnum
import time
from typing import Any, cast, Dict, List, Optional, Tuple
import pyArcus as Arcus  # For typing.
from PyQt6.QtCore import QCoreApplication

from UM.Job import Job
from UM.Logger import Logger
from UM.Settings.ContainerStack import ContainerStack #For typing.
from UM.Settings.SettingDefinition import SettingDefinition

from UM.Scene.Iterator.DepthFirstIterator import DepthFirstIterator
from UM.Scene.Scene import Scene #For typing.
from UM.Settings.Validator import ValidatorState
from UM.Settings.SettingRelation import RelationType

from cura.CuraApplication import CuraApplication
from cura.Native import _cura_native_core
from cura.Scene.CuraSceneNode import CuraSceneNode
from cura.OneAtATimeIterator import OneAtATimeIterator
from cura.Settings.ExtruderManager import ExtruderManager
from cura.CuraVersion import CuraVersion
from cura import PerformanceProfiler


NON_PRINTING_MESH_SETTINGS = ["anti_overhang_mesh", "infill_mesh", "cutting_mesh"]


class StartJobResult(IntEnum):
    Finished = 1
    Error = 2
    SettingError = 3
    NothingToSlice = 4
    MaterialIncompatible = 5
    BuildPlateError = 6
    ObjectSettingError = 7 #When an error occurs in per-object settings.
    ObjectsWithDisabledExtruder = 8


class StartSliceJob(Job):
    """Job class that builds up the message of scene data to send to CuraEngine."""

    def __init__(self, slice_message: Arcus.PythonMessage) -> None:
        super().__init__()

        self._scene: Scene = CuraApplication.getInstance().getController().getScene()
        self._slice_message: Arcus.PythonMessage = slice_message
        self._is_cancelled: bool = False
        self._build_plate_number: Optional[int] = None
        self._associated_disabled_extruders: List[int] = []

        # cache for all setting values from all stacks (global & extruder) for the current machine
        self._all_extruders_settings: Optional[Dict[str, Any]] = None

    def getSliceMessage(self) -> Arcus.PythonMessage:
        return self._slice_message

    def getAssociatedDisabledExtruders(self) -> List[int]:
        return self._associated_disabled_extruders

    def setBuildPlate(self, build_plate_number: int) -> None:
        self._build_plate_number = build_plate_number

    def run(self) -> None:
        """Runs the job that initiates the slicing."""

        with PerformanceProfiler.measure("slicing_prep.start_slice_job.run", build_plate = self._build_plate_number):
            self._runMeasured()

    def _runMeasured(self) -> None:
        if self._build_plate_number is None:
            self.setResult(StartJobResult.Error)
            return

        stack = CuraApplication.getInstance().getGlobalContainerStack()
        if not stack:
            self.setResult(StartJobResult.Error)
            return

        if CuraApplication.getInstance().getBuildVolume().hasErrors():
            self.setResult(StartJobResult.BuildPlateError)
            return

        # Wait for error checker to be done.
        while CuraApplication.getInstance().getMachineErrorChecker().needToWaitForResult:
            time.sleep(0.1)

        # Don't slice if there is a setting with an error value.
        if CuraApplication.getInstance().getMachineErrorChecker().hasError:
            self.setResult(StartJobResult.SettingError)
            return

        # Don't slice if the buildplate or the nozzle type is incompatible with the materials
        if not CuraApplication.getInstance().getMachineManager().variantBuildplateCompatible and \
                not CuraApplication.getInstance().getMachineManager().variantBuildplateUsable:
            self.setResult(StartJobResult.MaterialIncompatible)
            return

        if not _cura_native_core.enabled_extruder_materials_compatible(stack):
            self.setResult(StartJobResult.MaterialIncompatible)
            return

        # Don't slice if there is a per object setting with an error value.
        object_setting_error = _cura_native_core.check_scene_nodes_for_setting_errors(
            self._scene.getRoot(),
            DepthFirstIterator,
            CuraSceneNode,
            (ValidatorState.Exception, ValidatorState.MaximumError, ValidatorState.MinimumError, ValidatorState.Invalid),
            RelationType.RequiresTarget,
            SettingDefinition.getValidatorForType,
        )
        if object_setting_error:
            changed_setting_key, validation_state = object_setting_error
            Logger.log("w", "Setting %s is not valid, but %s. Aborting slicing.", changed_setting_key, validation_state)
            self.setResult(StartJobResult.ObjectSettingError)
            return

        _cura_native_core.remove_build_plate_layer_data(DepthFirstIterator(self._scene.getRoot()), self._build_plate_number)

        object_groups = _cura_native_core.build_slice_object_groups(
            self._scene.getRoot(),
            self._build_plate_number,
            stack.getProperty("print_sequence", "value") == "one_at_a_time",
            DepthFirstIterator,
            OneAtATimeIterator,
        )
        if stack.getProperty("print_sequence", "value") == "one_at_a_time" and len(object_groups) == 0:
            Logger.log("w", "No objects suitable for one at a time found, or no correct order found")

        global_stack = CuraApplication.getInstance().getGlobalContainerStack()
        if not global_stack:
            return
        object_group_filter = _cura_native_core.filter_slice_object_groups(
            object_groups,
            global_stack,
        )
        filtered_object_groups = object_group_filter["groups"]
        associated_disabled_extruders = object_group_filter["disabled_extruders"]
        if associated_disabled_extruders:
            self.setResult(StartJobResult.ObjectsWithDisabledExtruder)
            self._associated_disabled_extruders = associated_disabled_extruders
            return

        # There are cases when there is nothing to slice. This can happen due to one at a time slicing not being
        # able to find a possible sequence or because there are no objects on the build plate (or they are outside
        # the build volume)
        if not filtered_object_groups:
            self.setResult(StartJobResult.NothingToSlice)
            return

        self._buildGlobalSettingsMessage(stack)
        self._buildGlobalInheritsStackMessage(stack)

        user_id = uuid.getnode()  # On all of Cura's supported platforms, this returns the MAC address which is pseudonymical information (!= anonymous).
        user_id %= 2 ** 16  # So to make it anonymous, apply a bitmask selecting only the last 16 bits. This prevents it from being traceable to a specific user but still gives somewhat of an idea of whether it's just the same user hitting the same crash over and over again, or if it's widespread.
        self._slice_message.sentry_id = f"{user_id}"
        self._slice_message.cura_version = CuraVersion

        # Add the project name to the message if the user allows for non-anonymous crash data collection.
        account = CuraApplication.getInstance().getCuraAPI().account
        if account and account.isLoggedIn and not CuraApplication.getInstance().getPreferences().getValue("info/anonymous_engine_crash_report"):
            self._slice_message.project_name = CuraApplication.getInstance().getPrintInformation().baseName
            self._slice_message.user_name = account.userName

        if global_stack.extruderList:
            if not self._all_extruders_settings:
                self._cacheAllExtruderSettings()
            if self._all_extruders_settings is None:
                return
            _cura_native_core.append_all_extruder_settings_messages(self._slice_message, global_stack, self._all_extruders_settings)

        _cura_native_core.append_backend_plugin_messages(self._slice_message, CuraApplication.getInstance().getBackendPlugins())

        _cura_native_core.append_slice_object_messages(self._slice_message, filtered_object_groups, RelationType.RequiresTarget)

        self.setResult(StartJobResult.Finished)

    def cancel(self) -> None:
        super().cancel()
        self._is_cancelled = True

    def isCancelled(self) -> bool:
        return self._is_cancelled

    def setIsCancelled(self, value: bool):
        self._is_cancelled = value

    def _cacheAllExtruderSettings(self):
        global_stack = cast(ContainerStack, CuraApplication.getInstance().getGlobalContainerStack())

        self._all_extruders_settings = _cura_native_core.build_extruder_settings_cache(
            global_stack,
            ExtruderManager.getInstance().getActiveExtruderStacks(),
            CuraApplication.getInstance().getExtruderManager().getInitialExtruderNr(),
        )
        QCoreApplication.processEvents()  # Ensure that the GUI does not freeze.

    def _buildGlobalSettingsMessage(self, stack: ContainerStack) -> None:
        """Sends all global settings to the engine.

        The settings are taken from the global stack. This does not include any
        per-extruder settings or per-object settings.
        """

        if not self._all_extruders_settings:
            self._cacheAllExtruderSettings()

        if self._all_extruders_settings is None:
            return

        settings = self._all_extruders_settings["-1"].copy()

        _cura_native_core.update_global_settings_for_start_gcode(settings, CuraApplication.getInstance().getGlobalContainerStack())
        _cura_native_core.append_global_settings_message(self._slice_message, settings)

    def _buildGlobalInheritsStackMessage(self, stack: ContainerStack) -> None:
        """Sends for some settings which extruder they should fallback to if not set.

        This is only set for settings that have the limit_to_extruder
        property.

        :param stack: The global stack with all settings, from which to read the
            limit_to_extruder property.
        """

        _cura_native_core.append_global_inherits_stack_message(self._slice_message, stack)
