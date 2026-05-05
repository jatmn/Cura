# Copyright (c) 2015 Ultimaker B.V.
# Cura is released under the terms of the LGPLv3 or higher.
from typing import Dict
import sys

from UM.Logger import Logger
try:
    from . import ThreeMFReader
except ImportError:
    Logger.log("w", "Could not import ThreeMFReader; libSavitar may be missing")

from UM.i18n import i18nCatalog
from cura.Native import _cura_native_core

catalog = i18nCatalog("cura")


def getMetaData() -> Dict:
    return _cura_native_core.plugin_entry_3mf_reader_metadata()


def register(app):
    return _cura_native_core.plugin_entry_register_3mf_reader(app)
