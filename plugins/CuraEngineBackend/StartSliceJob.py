#  Copyright (c) 2026 UltiMaker
#  Cura is released under the terms of the LGPLv3 or higher.
from enum import IntEnum
from typing import List, Optional

import pyArcus as Arcus  # For typing.

from UM.Job import Job
from UM.Scene.Scene import Scene  # For typing.

from cura import PerformanceProfiler
from cura.CuraApplication import CuraApplication
from cura.Native import _cura_native_core


NON_PRINTING_MESH_SETTINGS = ["anti_overhang_mesh", "infill_mesh", "cutting_mesh"]


class StartJobResult(IntEnum):
    Finished = 1
    Error = 2
    SettingError = 3
    NothingToSlice = 4
    MaterialIncompatible = 5
    BuildPlateError = 6
    ObjectSettingError = 7  # When an error occurs in per-object settings.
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

    def getSliceMessage(self) -> Arcus.PythonMessage:
        return self._slice_message

    def getAssociatedDisabledExtruders(self) -> List[int]:
        return self._associated_disabled_extruders

    def setBuildPlate(self, build_plate_number: int) -> None:
        self._build_plate_number = build_plate_number

    def run(self) -> None:
        """Runs the job that initiates the slicing."""

        with PerformanceProfiler.measure("slicing_prep.start_slice_job.run", build_plate=self._build_plate_number):
            self._runMeasured()

    def _runMeasured(self) -> None:
        _cura_native_core.run_start_slice_job(self)

    def cancel(self) -> None:
        super().cancel()
        self._is_cancelled = True

    def isCancelled(self) -> bool:
        return self._is_cancelled

    def setIsCancelled(self, value: bool):
        self._is_cancelled = value
