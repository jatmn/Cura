# Copyright (c) 2016 Aleph Objects, Inc.
# Cura is released under the terms of the LGPLv3 or higher.

from cura.Native import _cura_native_core

from UM.i18n import i18nCatalog
i18n_catalog = i18nCatalog("cura")

def getMetaData():
    return _cura_native_core.plugin_entry_gcode_reader_metadata()


def register(app):
    return _cura_native_core.plugin_entry_register_gcode_reader(app)
