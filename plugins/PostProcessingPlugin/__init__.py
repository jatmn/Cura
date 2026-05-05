# Copyright (c) 2020 Jaime van Kessel, Ultimaker B.V.
# The PostProcessingPlugin is released under the terms of the AGPLv3 or higher.

from . import PostProcessingPlugin
from cura.Native import _cura_native_core


def getMetaData():
    return _cura_native_core.plugin_entry_empty_metadata()

def register(app):
    return _cura_native_core.plugin_entry_register_post_processing_plugin(app)
