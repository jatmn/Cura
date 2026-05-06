# Copyright (c) 2019 Ultimaker B.V.
# Cura is released under the terms of the LGPLv3 or higher.
from typing import TYPE_CHECKING, Dict, Any
try:
    import sentry_sdk
    has_sentry = True
except ImportError:
    has_sentry = False

from cura.Native import _cura_native_core

if TYPE_CHECKING:
    from UM.Application import Application


def getMetaData() -> Dict[str, Any]:
    return _cura_native_core.plugin_entry_empty_metadata()


def register(app: "Application") -> Dict[str, Any]:
    return _cura_native_core.plugin_entry_register_sentry_logger(app)
