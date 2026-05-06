# Copyright (c) 2018 Ultimaker B.V.
# Cura is released under the terms of the LGPLv3 or higher.

from typing import Any, Dict, TYPE_CHECKING

from cura.Native import _cura_native_core
from . import VersionUpgrade

if TYPE_CHECKING:
    from UM.Application import Application

upgrade = VersionUpgrade.VersionUpgrade22to24()

def getMetaData() -> Dict[str, Any]:
    return _cura_native_core.plugin_entry_version_upgrade_22_to_24_metadata()

def register(app: "Application"):
    return _cura_native_core.plugin_entry_register_version_upgrade_22_to_24(app)
