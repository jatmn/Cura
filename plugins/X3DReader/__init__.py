# Seva Alekseyev with National Institutes of Health, 2016

from . import X3DReader
from cura.Native import _cura_native_core

from UM.i18n import i18nCatalog
catalog = i18nCatalog("cura")

def getMetaData():
    return _cura_native_core.plugin_entry_x3d_reader_metadata()


def register(app):
    return _cura_native_core.plugin_entry_register_x3d_reader(app)
