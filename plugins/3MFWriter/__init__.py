# Copyright (c) 2015 Ultimaker B.V.
# Uranium is released under the terms of the LGPLv3 or higher.
import sys

from PyQt6.QtQml import qmlRegisterType

from UM.Logger import Logger
try:
    from . import ThreeMFWriter
    from .SettingsExportGroup import SettingsExportGroup
    threemf_writer_was_imported = True
except ImportError:
    Logger.log("w", "Could not import ThreeMFWriter; libSavitar may be missing")
    threemf_writer_was_imported = False

from . import ThreeMFWorkspaceWriter
from UM.i18n import i18nCatalog
from cura.Native import _cura_native_core

i18n_catalog = i18nCatalog("cura")


def getMetaData():
    return _cura_native_core.plugin_entry_3mf_writer_metadata()


def register(app):
    return _cura_native_core.plugin_entry_register_3mf_writer(app)
