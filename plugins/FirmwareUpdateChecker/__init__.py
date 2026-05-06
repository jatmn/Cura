# Copyright (c) 2017 Ultimaker B.V.
# Cura is released under the terms of the LGPLv3 or higher.

from cura.Native import _cura_native_core


def getMetaData():
    return _cura_native_core.plugin_entry_empty_metadata()


def register(app):
    return _cura_native_core.plugin_entry_register_firmware_update_checker(app)
