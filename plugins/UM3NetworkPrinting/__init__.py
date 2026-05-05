# Copyright (c) 2019 Ultimaker B.V.
# Cura is released under the terms of the LGPLv3 or higher.
from .src import UM3OutputDevicePlugin
from .src import UltimakerNetworkedPrinterAction
from cura.Native import _cura_native_core


def getMetaData():
    return _cura_native_core.plugin_entry_empty_metadata()


def register(app):
    return _cura_native_core.plugin_entry_register_um3_network_printing(app)
