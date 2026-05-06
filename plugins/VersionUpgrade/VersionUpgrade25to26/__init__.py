# Copyright (c) 2018 Ultimaker B.V.
# Cura is released under the terms of the LGPLv3 or higher.

from typing import Any, Dict, TYPE_CHECKING

from cura.Native import _cura_native_core
from . import VersionUpgrade25to26

if TYPE_CHECKING:
    from UM.Application import Application

upgrade = VersionUpgrade25to26.VersionUpgrade25to26()

def getMetaData() -> Dict[str, Any]:
    return _cura_native_core.plugin_entry_version_upgrade_25_to_26_metadata()

def register(app: "Application") -> Dict[str, Any]:
    return _cura_native_core.plugin_entry_register_version_upgrade_25_to_26(app)
