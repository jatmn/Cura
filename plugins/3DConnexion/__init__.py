# Copyright (c) 2025 UltiMaker
# Cura is released under the terms of the LGPLv3 or higher.

from typing import TYPE_CHECKING, Dict, Any
from cura.Native import _cura_native_core

if TYPE_CHECKING:
    from UM.Application import Application


def getMetaData() -> Dict[str, Any]:
    return _cura_native_core.plugin_entry_3dconnexion_metadata()


def register(app: "Application") -> Dict[str, Any]:
    return _cura_native_core.plugin_entry_register_3dconnexion(app)
