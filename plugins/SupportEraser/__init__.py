# Copyright (c) 2018 Ultimaker B.V.
# Cura is released under the terms of the LGPLv3 or higher.

from UM.i18n import i18nCatalog

from cura.Native import _cura_native_core

i18n_catalog = i18nCatalog("cura")


def getMetaData():
    return _cura_native_core.plugin_entry_support_eraser_metadata()


def register(app):
    return _cura_native_core.plugin_entry_register_support_eraser(app)
