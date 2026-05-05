# Copyright (c) 2019 Ultimaker B.V.
# Cura is released under the terms of the LGPLv3 or higher.
from typing import Optional, Callable, Dict

from UM.Signal import Signal
from cura.CuraApplication import CuraApplication
from cura.Native import _cura_native_core

from UM.OutputDevice.OutputDeviceManager import ManualDeviceAdditionAttempt
from UM.OutputDevice.OutputDevicePlugin import OutputDevicePlugin

from .Network.LocalClusterOutputDevice import LocalClusterOutputDevice
from .Network.LocalClusterOutputDeviceManager import LocalClusterOutputDeviceManager
from .Cloud.CloudOutputDeviceManager import CloudOutputDeviceManager


class UM3OutputDevicePlugin(OutputDevicePlugin):
    """This plugin handles the discovery and networking for Ultimaker 3D printers"""

    discoveredDevicesChanged = Signal()
    """Signal emitted when the list of discovered devices changed. Used by printer action in this plugin."""

    def __init__(self) -> None:
        super().__init__()
        _cura_native_core.um3_output_device_plugin_initialize(self)

    def start(self):
        """Start looking for devices in the network and cloud."""

        _cura_native_core.um3_output_device_plugin_start(self)

    def _startDiscoveryAfterStartup(self) -> None:
        _cura_native_core.um3_output_device_plugin_run_deferred_start(self)

    # Stop network and cloud discovery.
    def stop(self) -> None:
        _cura_native_core.um3_output_device_plugin_stop(self)

    def startDiscovery(self) -> None:
        """Restart network discovery."""

        _cura_native_core.um3_output_device_plugin_start_discovery(self)

    def refreshConnections(self) -> None:
        """Force refreshing the network connections."""

        _cura_native_core.um3_output_device_plugin_refresh_connections(self)

    def canAddManualDevice(self, address: str = "") -> ManualDeviceAdditionAttempt:
        """Indicate that this plugin supports adding networked printers manually."""

        return _cura_native_core.um3_output_device_plugin_can_add_manual_device(self, address)

    def addManualDevice(self, address: str, callback: Optional[Callable[[bool, str], None]] = None) -> None:
        """Add a networked printer manually based on its network address."""

        _cura_native_core.um3_output_device_plugin_add_manual_device(self, address, callback)

    def removeManualDevice(self, key: str, address: Optional[str] = None) -> None:
        """Remove a manually connected networked printer."""

        _cura_native_core.um3_output_device_plugin_remove_manual_device(self, key, address)

    def getDiscoveredDevices(self) -> Dict[str, LocalClusterOutputDevice]:
        """Get the discovered devices from the local network."""

        return _cura_native_core.um3_output_device_plugin_get_discovered_devices(self)

    def associateActiveMachineWithPrinterDevice(self, device: LocalClusterOutputDevice) -> None:
        """Connect the active machine to a device."""

        _cura_native_core.um3_output_device_plugin_associate_active_machine_with_printer_device(self, device)
