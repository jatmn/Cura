#  Copyright (c) 2022 UltiMaker
#  Cura is released under the terms of the LGPLv3 or higher.

import os
from typing import Dict, List, Optional, Set

from PyQt6.QtNetwork import QNetworkReply
from PyQt6.QtWidgets import QMessageBox

from UM import i18nCatalog
from UM.Logger import Logger  # To log errors talking to the API.
from UM.Message import Message
from UM.Settings.Interfaces import ContainerInterface
from UM.Signal import Signal
from cura.API import Account
from cura.API.Account import SyncState
from cura.CuraApplication import CuraApplication
from cura.Native import _cura_native_core
from cura.Settings.GlobalStack import GlobalStack
from cura.UltimakerCloud.UltimakerCloudConstants import META_CAPABILITIES, META_UM_LINKED_TO_ACCOUNT
from .AbstractCloudOutputDevice import AbstractCloudOutputDevice
from .CloudApiClient import CloudApiClient
from .CloudOutputDevice import CloudOutputDevice
from ..Messages.RemovedPrintersMessage import RemovedPrintersMessage
from ..Models.Http.CloudClusterResponse import CloudClusterResponse
from ..Messages.NewPrinterDetectedMessage import NewPrinterDetectedMessage
catalog = i18nCatalog("cura")

class CloudOutputDeviceManager:
    """The cloud output device manager is responsible for using the Ultimaker Cloud APIs to manage remote clusters.

    Keeping all cloud related logic in this class instead of the UM3OutputDevicePlugin results in more readable code.
    API spec is available on https://docs.api.ultimaker.com/connect/index.html.
    """

    META_CLUSTER_ID = "um_cloud_cluster_id"
    META_HOST_GUID = "host_guid"
    META_NETWORK_KEY = "um_network_key"

    SYNC_SERVICE_NAME = "CloudOutputDeviceManager"

    # The translation catalog for this device.
    i18n_catalog = i18nCatalog("cura")

    # Signal emitted when the list of discovered devices changed.
    discoveredDevicesChanged = Signal()

    def __init__(self) -> None:
        # Persistent dict containing the remote clusters for the authenticated user.
        self._remote_clusters: Dict[str, CloudOutputDevice] = {}

        self._abstract_clusters: Dict[str, AbstractCloudOutputDevice] = {}

        # Dictionary containing all the cloud printers loaded in Cura
        self._um_cloud_printers: Dict[str, GlobalStack] = {}

        self._account: Account = CuraApplication.getInstance().getCuraAPI().account
        self._api = CloudApiClient(CuraApplication.getInstance(), on_error = lambda error: Logger.log("e", str(error)))
        self._account.loginStateChanged.connect(self._onLoginStateChanged)
        self._removed_printers_message: Optional[RemovedPrintersMessage] = None

        # Ensure we don't start twice.
        self._running = False

        self._syncing = False
        CuraApplication.getInstance().getContainerRegistry().containerRemoved.connect(self._printerRemoved)

    def start(self):
        """Starts running the cloud output device manager, thus periodically requesting cloud data."""
        _cura_native_core.cloud_output_device_manager_start(self)

    def stop(self):
        """Stops running the cloud output device manager."""
        _cura_native_core.cloud_output_device_manager_stop(self)

    def refreshConnections(self) -> None:
        """Force refreshing connections."""
        _cura_native_core.cloud_output_device_manager_refresh_connections(self)

    def _onLoginStateChanged(self, is_logged_in: bool) -> None:
        """Called when the uses logs in or out"""
        _cura_native_core.cloud_output_device_manager_on_login_state_changed(self, is_logged_in)

    def _getRemoteClusters(self) -> None:
        """Gets all remote clusters from the API."""
        _cura_native_core.cloud_output_device_manager_get_remote_clusters(self)

    def _onGetRemoteClustersFinished(self, clusters: List[CloudClusterResponse]) -> None:
        """Callback for when the request for getting the clusters is successful and finished."""
        _cura_native_core.cloud_output_device_manager_on_get_remote_clusters_finished(self, clusters)

    def _onGetRemoteClusterFailed(self, reply: QNetworkReply, error: QNetworkReply.NetworkError) -> None:
        _cura_native_core.cloud_output_device_manager_on_get_remote_cluster_failed(self, reply, error)

    def _requestWrite(self, unique_id: str, nodes: List["SceneNode"]):
        for remote in self._remote_clusters.values():
            if unique_id == remote.name:  # No other id-type would match. Assume cloud doesn't have duplicate names.
                remote.requestWrite(nodes)
                return
        Logger.log("e", f"Failed writing to specific cloud printer: {unique_id} not in remote clusters.")

        # This message is added so that user knows when the print job was not sent to cloud printer
        message = Message(catalog.i18nc("@info:status",
                                    "Failed writing to specific cloud printer: {0} not in remote clusters.").format(unique_id),
                      title=catalog.i18nc("@info:title", "Error"),
                      message_type=Message.MessageType.ERROR)
        message.show()

    def _createMachineStacksForDiscoveredClusters(self, discovered_clusters: List[CloudClusterResponse]) -> None:
        _cura_native_core.cloud_output_device_manager_create_machine_stacks(self, discovered_clusters)

    @staticmethod
    def _updateOnlinePrinters(printer_responses: Dict[str, CloudClusterResponse]) -> None:
        """
        Update the metadata of the printers to store whether they are online or not.
        :param printer_responses: The responses received from the API about the printer statuses.
        """
        _cura_native_core.cloud_output_device_manager_update_online_printers(printer_responses)

    def _updateOutdatedMachine(self, outdated_machine: GlobalStack, new_cloud_output_device: CloudOutputDevice) -> None:
        _cura_native_core.cloud_output_device_manager_update_outdated_machine(self, outdated_machine, new_cloud_output_device)

    def _devicesRemovedFromAccount(self, removed_device_ids: Set[str]) -> None:
        """
        Removes the CloudOutputDevice from the received device ids and marks the specific printers as "removed from
        account". In addition, it generates a message to inform the user about the printers that are no longer linked to
        his/her account. The message is not generated if all the printers have been previously reported as not linked
        to the account.

        :param removed_device_ids: Set of device ids, whose CloudOutputDevice needs to be removed
        :return: None
        """
        _cura_native_core.cloud_output_device_manager_devices_removed_from_account(self, removed_device_ids)

    def _onDiscoveredDeviceRemoved(self, device_id: str) -> None:
        """ Remove the CloudOutputDevices for printers that are offline"""
        _cura_native_core.cloud_output_device_manager_on_discovered_device_removed(self, device_id)

    def _createMachineFromDiscoveredDevice(self, key: str, activate: bool = True) -> bool:
        return _cura_native_core.cloud_output_device_manager_create_machine_from_discovered_device(self, key, activate)

    def _connectToActiveMachine(self) -> None:
        _cura_native_core.cloud_output_device_manager_connect_to_active_machine(self)

    def _setOutputDeviceMetadata(self, device: CloudOutputDevice, machine: GlobalStack):
        _cura_native_core.cloud_output_device_manager_set_output_device_metadata(self, device, machine)

    def _connectToAbstractOutputDevice(self, device: AbstractCloudOutputDevice, machine: GlobalStack) -> None:
        _cura_native_core.cloud_output_device_manager_connect_to_abstract_output_device(self, device, machine)

    def _connectToOutputDevice(self, device: CloudOutputDevice, machine: GlobalStack) -> None:
        _cura_native_core.cloud_output_device_manager_connect_to_output_device(self, device, machine)

    def _printerRemoved(self, container: ContainerInterface) -> None:
        """
        Callback connected to the containerRemoved signal. Invoked when a cloud printer is removed from Cura to remove
        the printer's reference from the _remote_clusters.

        :param container: The ContainerInterface passed to this function whenever the ContainerRemoved signal is emitted
        :return: None
        """
        if isinstance(container, GlobalStack):
            container_cluster_id = container.getMetaDataEntry(self.META_CLUSTER_ID, None)
            if container_cluster_id in self._remote_clusters.keys():
                del self._remote_clusters[container_cluster_id]

    def _onRemovedPrintersMessageActionTriggered(self, removed_printers_message: RemovedPrintersMessage, action: str) -> None:
        if action == "keep_printer_configurations_action":
            removed_printers_message.hide()
        elif action == "remove_printers_action":
            machine_manager = CuraApplication.getInstance().getMachineManager()
            remove_printers_ids = {self._um_cloud_printers[i].getId() for i in self.reported_device_ids}
            all_ids = {m.getId() for m in CuraApplication.getInstance().getContainerRegistry().findContainerStacks(type = "machine")}

            question_title = self.i18n_catalog.i18nc("@title:window", "Remove printers?")
            question_content = self.i18n_catalog.i18ncp(
                "@label",
                "You are about to remove {0} printer from Cura. This action cannot be undone.\n"
                "Are you sure you want to continue?",
                "You are about to remove {0} printers from Cura. This action cannot be undone.\n"
                "Are you sure you want to continue?",
                len(remove_printers_ids)
            )
            if remove_printers_ids == all_ids:
                question_content = self.i18n_catalog.i18nc("@label", "You are about to remove all printers from Cura. "
                                                                     "This action cannot be undone.\n"
                                                                     "Are you sure you want to continue?")
            result = QMessageBox.question(None, question_title, question_content)
            if result == QMessageBox.StandardButton.No:
                return

            for machine_cloud_id in self.reported_device_ids:
                machine_manager.setActiveMachine(self._um_cloud_printers[machine_cloud_id].getId())
                machine_manager.removeMachine(self._um_cloud_printers[machine_cloud_id].getId())
            removed_printers_message.hide()
