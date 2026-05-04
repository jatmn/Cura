#  Copyright (c) 2026 UltiMaker
#  Cura is released under the terms of the LGPLv3 or higher.
from enum import IntEnum
from typing import List, Optional

import pyArcus as Arcus  # For typing.

from UM.Job import Job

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
        _cura_native_core.start_slice_job_initialize(self, slice_message)

    def getSliceMessage(self) -> Arcus.PythonMessage:
        return _cura_native_core.start_slice_job_get_slice_message(self)

    def getAssociatedDisabledExtruders(self) -> List[int]:
        return _cura_native_core.start_slice_job_get_associated_disabled_extruders(self)

    def setBuildPlate(self, build_plate_number: int) -> None:
        _cura_native_core.start_slice_job_set_build_plate(self, build_plate_number)

    def getBuildPlate(self) -> Optional[int]:
        return _cura_native_core.start_slice_job_get_build_plate(self)

    def run(self) -> None:
        """Runs the job that initiates the slicing."""
        _cura_native_core.start_slice_job_run(self)

    def _runMeasured(self) -> None:
        _cura_native_core.run_start_slice_job(self)

    def cancel(self) -> None:
        super().cancel()
        _cura_native_core.start_slice_job_cancel(self)

    def isCancelled(self) -> bool:
        return _cura_native_core.start_slice_job_is_cancelled(self)

    def setIsCancelled(self, value: bool):
        _cura_native_core.start_slice_job_set_is_cancelled(self, value)
