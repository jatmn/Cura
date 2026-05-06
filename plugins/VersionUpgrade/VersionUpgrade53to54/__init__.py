# Copyright (c) 2023 UltiMaker
# Cura is released under the terms of the LGPLv3 or higher.

from typing import Any, Dict, TYPE_CHECKING

from cura.Native import _cura_native_core
from . import VersionUpgrade53to54

if TYPE_CHECKING:
    from UM.Application import Application

upgrade = VersionUpgrade53to54.VersionUpgrade53to54()


def getMetaData() -> Dict[str, Any]:
    return _cura_native_core.plugin_entry_version_upgrade_53_to_54_metadata()


def register(app: "Application") -> Dict[str, Any]:
    return _cura_native_core.plugin_entry_register_version_upgrade_53_to_54(app)
