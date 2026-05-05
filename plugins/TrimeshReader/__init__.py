# Copyright (c) 2019 Ultimaker
# Cura is released under the terms of the LGPLv3 or higher.

from UM.i18n import i18nCatalog
from cura.Native import _cura_native_core

i18n_catalog = i18nCatalog("uranium")


def getMetaData():
    return _cura_native_core.plugin_entry_trimesh_reader_metadata()


def register(app):
    return _cura_native_core.plugin_entry_register_trimesh_reader(app)
