# Copyright (c) 2015 Ultimaker B.V.
# Uranium is released under the terms of the LGPLv3 or higher.

from PyQt6.QtQml import qmlRegisterType
from UM.i18n import i18nCatalog

from cura.Native import _cura_native_core

i18n_catalog = i18nCatalog("cura")


def getMetaData():
    return _cura_native_core.plugin_entry_per_object_settings_tool_metadata()


def register(app):
    return _cura_native_core.plugin_entry_register_per_object_settings_tool(app)
