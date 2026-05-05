# Copyright (c) 2019 fieldOfView
# Cura is released under the terms of the LGPLv3 or higher.

from . import AMFReader
from cura.Native import _cura_native_core

from UM.i18n import i18nCatalog
i18n_catalog = i18nCatalog("uranium")


def getMetaData():
    return _cura_native_core.plugin_entry_amf_reader_metadata()

def register(app):
    return _cura_native_core.plugin_entry_register_amf_reader(app)
