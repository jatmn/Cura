from typing import Dict, Any

from cura.Native import _cura_native_core
from . import VersionUpgrade35to40

upgrade = VersionUpgrade35to40.VersionUpgrade35to40()


def getMetaData() -> Dict[str, Any]:
    return _cura_native_core.plugin_entry_version_upgrade_35_to_40_metadata()


def register(app) -> Dict[str, Any]:
    return _cura_native_core.plugin_entry_register_version_upgrade_35_to_40(app)
