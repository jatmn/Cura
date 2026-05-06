# Copyright (c) 2018 Ultimaker B.V.
# Cura is released under the terms of the LGPLv3 or higher.

from PyQt6.QtQml import qmlRegisterSingletonType

from UM.i18n import i18nCatalog
from cura.Native import _cura_native_core
from . import SimulationViewProxy, SimulationView

catalog = i18nCatalog("cura")


def getMetaData():
    return _cura_native_core.plugin_entry_simulation_view_metadata()


def createSimulationViewProxy(engine, script_engine):
    return SimulationViewProxy.SimulationViewProxy()


def register(app):
    return _cura_native_core.plugin_entry_register_simulation_view(app)
