#Copyright (c) 2019 Ultimaker B.V.
#Cura is released under the terms of the LGPLv3 or higher.

from UM.Job import Job
from UM.Application import Application
from UM.Message import Message
from UM.i18n import i18nCatalog

from cura import PerformanceProfiler
from cura.Native import _cura_native_core
catalog = i18nCatalog("cura")


class ProcessSlicedLayersJob(Job):
    def __init__(self, layers):
        super().__init__()
        self._layers = layers
        self._scene = Application.getInstance().getController().getScene()
        self._progress_message = Message(catalog.i18nc("@info:status", "Processing Layers"), 0, False, -1)
        self._abort_requested = False
        self._build_plate_number = None

    def abort(self):
        """Aborts the processing of layers.

        This abort is made on a best-effort basis, meaning that the actual
        job thread will check once in a while to see whether an abort is
        requested and then stop processing by itself. There is no guarantee
        that the abort will stop the job any time soon or even at all.
        """

        self._abort_requested = True

    def setBuildPlate(self, new_value):
        self._build_plate_number = new_value

    def getBuildPlate(self):
        return self._build_plate_number

    def run(self):
        with PerformanceProfiler.measure("preview.process_sliced_layers_job", build_plate = self._build_plate_number):
            self._runMeasured()

    def _runMeasured(self):
        _cura_native_core.run_process_sliced_layers_job(self)

    def _onActiveViewChanged(self):
        _cura_native_core.process_sliced_layers_job_on_active_view_changed(self)
