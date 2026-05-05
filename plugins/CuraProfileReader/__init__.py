# Copyright (c) 2015 Ultimaker B.V.
# Cura is released under the terms of the LGPLv3 or higher.

from . import CuraProfileReader
from cura.Native import _cura_native_core

from UM.i18n import i18nCatalog
catalog = i18nCatalog("cura")

def getMetaData():
    return _cura_native_core.plugin_entry_profile_reader_metadata()

def register(app):
    return _cura_native_core.plugin_entry_register_cura_profile_reader(app)
