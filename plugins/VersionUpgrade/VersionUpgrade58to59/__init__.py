# Copyright (c) 2024 UltiMaker
# Cura is released under the terms of the LGPLv3 or higher.

from typing import Any, Dict, TYPE_CHECKING

from cura.Native import _cura_native_core
from . import VersionUpgrade58to59

if TYPE_CHECKING:
    from UM.Application import Application

upgrade = VersionUpgrade58to59.VersionUpgrade58to59()


def getMetaData() -> Dict[str, Any]:
    return _cura_native_core.plugin_entry_version_upgrade_58_to_59_metadata()


def register(app: "Application") -> Dict[str, Any]:
    return _cura_native_core.plugin_entry_register_version_upgrade_58_to_59(app)
