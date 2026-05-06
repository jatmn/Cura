# Copyright (c) 2021 Ultimaker B.V.
# Cura is released under the terms of the LGPLv3 or higher.
from cura.Native import _cura_native_core


def getMetaData():
    """
    Extension-type plug-ins don't have any specific metadata being used by Cura.
    """
    return _cura_native_core.plugin_entry_empty_metadata()


def register(app):
    """
    Register the plug-in object with Uranium.
    """
    return _cura_native_core.plugin_entry_register_marketplace(app)
