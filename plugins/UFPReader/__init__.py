#  Copyright (c) 2022 UltiMaker
#  Cura is released under the terms of the LGPLv3 or higher.

import sys

from UM.Logger import Logger
try:
    from . import UFPReader
except ImportError:
    Logger.log("w", "Could not import UFPReader; libCharon may be missing")

from UM.i18n import i18nCatalog
from cura.Native import _cura_native_core
i18n_catalog = i18nCatalog("cura")


def getMetaData():
    return _cura_native_core.plugin_entry_ufp_reader_metadata()


def register(app):
    return _cura_native_core.plugin_entry_register_ufp_reader(app)

