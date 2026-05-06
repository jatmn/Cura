# Copyright (c) 2018 Ultimaker B.V.
# Cura is released under the terms of the LGPLv3 or higher.

from typing import Any, Dict, TYPE_CHECKING

from cura.Native import _cura_native_core
from . import VersionUpgrade33to34

if TYPE_CHECKING:
    from UM.Application import Application

upgrade = VersionUpgrade33to34.VersionUpgrade33to34()

def getMetaData() -> Dict[str, Any]:
    return _cura_native_core.plugin_entry_version_upgrade_33_to_34_metadata()


def register(app: "Application") -> Dict[str, Any]:
    return _cura_native_core.plugin_entry_register_version_upgrade_33_to_34(app)
