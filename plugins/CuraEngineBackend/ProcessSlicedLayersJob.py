#Copyright (c) 2019 Ultimaker B.V.
#Cura is released under the terms of the LGPLv3 or higher.

from UM.Application import Application
from UM.Job import Job
from UM.Message import Message
from UM.i18n import i18nCatalog

from cura import PerformanceProfiler
from cura.Native import _cura_native_core

catalog = i18nCatalog("cura")


class ProcessSlicedLayersJob(Job):
    def __init__(self, layers):
        super().__init__()
        _cura_native_core.process_sliced_layers_job_initialize(self, layers)

    def abort(self):
        """Aborts the processing of layers.

        This abort is made on a best-effort basis, meaning that the actual
        job thread will check once in a while to see whether an abort is
        requested and then stop processing by itself. There is no guarantee
        that the abort will stop the job any time soon or even at all.
        """

        _cura_native_core.process_sliced_layers_job_abort(self)

    def setBuildPlate(self, new_value):
        _cura_native_core.process_sliced_layers_job_set_build_plate(self, new_value)

    def getBuildPlate(self):
        return _cura_native_core.process_sliced_layers_job_get_build_plate(self)

    def run(self):
        _cura_native_core.process_sliced_layers_job_run(self)

    def _runMeasured(self):
        _cura_native_core.run_process_sliced_layers_job(self)

    def _onActiveViewChanged(self):
        _cura_native_core.process_sliced_layers_job_on_active_view_changed(self)
