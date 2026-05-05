# Copyright (c) 2015 Ultimaker B.V.
# Cura is released under the terms of the LGPLv3 or higher.

#Shoopdawoop
from . import CuraEngineBackend
from cura.Native import _cura_native_core

def getMetaData():
    return _cura_native_core.plugin_entry_empty_metadata()

def register(app):
    return _cura_native_core.plugin_entry_register_cura_engine_backend(app)

