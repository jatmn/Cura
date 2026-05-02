from unittest.mock import MagicMock, patch
import importlib


def test_marketplace_update_check_is_deferred_until_scheduled_callback():
    MarketplaceModule = importlib.import_module("plugins.Marketplace.Marketplace")

    application = MagicMock()
    package_manager = MagicMock()
    package_manager.local_packages = {"installed": "package"}
    preferences = MagicMock()
    preferences.getValue.return_value = True
    application.getPackageManager.return_value = package_manager
    application.getPreferences.return_value = preferences

    with patch.object(MarketplaceModule.CuraApplication, "getInstance", return_value = application), \
            patch.object(MarketplaceModule, "LocalPackageList") as local_package_list_type:
        marketplace = MarketplaceModule.Marketplace()

    application.callLater.assert_called_once_with(marketplace._checkForUpdatesAfterStartup)
    local_package_list_type.return_value.checkForUpdates.assert_not_called()

    marketplace._checkForUpdatesAfterStartup()

    local_package_list_type.return_value.checkForUpdates.assert_called_once_with(package_manager.local_packages)


def test_cloud_package_checker_defers_initial_package_sync_until_after_startup():
    from plugins.Marketplace.CloudSync.CloudPackageChecker import CloudPackageChecker

    application = MagicMock()
    checker = CloudPackageChecker(application)

    checker._onAppInitialized()

    application.callLater.assert_called_once_with(checker._getPackagesIfLoggedInAfterStartup)
    application.getCuraAPI.return_value.account.loginStateChanged.connect.assert_called_once_with(
        checker._onLoginStateChanged
    )
    application.getCuraAPI.return_value.account.syncRequested.connect.assert_called_once_with(
        checker._getPackagesIfLoggedIn
    )

    checker._getPackagesIfLoggedIn = MagicMock()
    checker._getPackagesIfLoggedInAfterStartup()

    checker._getPackagesIfLoggedIn.assert_called_once_with()


def test_um3_network_discovery_start_is_deferred_and_idempotent():
    UM3OutputDevicePluginModule = importlib.import_module(
        "plugins.UM3NetworkPrinting.src.UM3OutputDevicePlugin"
    )
    OutputDevicePluginModule = importlib.import_module("UM.OutputDevice.OutputDevicePlugin")

    application = MagicMock()
    um_application = MagicMock()
    local_manager = MagicMock()
    cloud_manager = MagicMock()

    with patch.object(UM3OutputDevicePluginModule.CuraApplication, "getInstance", return_value = application), \
            patch.object(OutputDevicePluginModule.Application, "getInstance", return_value = um_application), \
            patch.object(UM3OutputDevicePluginModule, "LocalClusterOutputDeviceManager",
                         return_value = local_manager), \
            patch.object(UM3OutputDevicePluginModule, "CloudOutputDeviceManager",
                         return_value = cloud_manager):
        plugin = UM3OutputDevicePluginModule.UM3OutputDevicePlugin()
        plugin.start()

        application.callLater.assert_called_once_with(plugin._startDiscoveryAfterStartup)
        local_manager.start.assert_not_called()
        cloud_manager.start.assert_not_called()

        plugin._startDiscoveryAfterStartup()
        plugin._startDiscoveryAfterStartup()

    local_manager.start.assert_called_once_with()
    cloud_manager.start.assert_called_once_with()


def test_um3_network_discovery_can_be_forced_before_deferred_callback_runs():
    UM3OutputDevicePluginModule = importlib.import_module(
        "plugins.UM3NetworkPrinting.src.UM3OutputDevicePlugin"
    )
    OutputDevicePluginModule = importlib.import_module("UM.OutputDevice.OutputDevicePlugin")

    application = MagicMock()
    um_application = MagicMock()
    local_manager = MagicMock()
    cloud_manager = MagicMock()

    with patch.object(UM3OutputDevicePluginModule.CuraApplication, "getInstance", return_value = application), \
            patch.object(OutputDevicePluginModule.Application, "getInstance", return_value = um_application), \
            patch.object(UM3OutputDevicePluginModule, "LocalClusterOutputDeviceManager",
                         return_value = local_manager), \
            patch.object(UM3OutputDevicePluginModule, "CloudOutputDeviceManager",
                         return_value = cloud_manager):
        plugin = UM3OutputDevicePluginModule.UM3OutputDevicePlugin()
        plugin.start()
        plugin.startDiscovery()

    local_manager.start.assert_called_once_with()
    cloud_manager.start.assert_called_once_with()


def test_um3_network_discovery_restart_uses_local_restart_after_startup():
    UM3OutputDevicePluginModule = importlib.import_module(
        "plugins.UM3NetworkPrinting.src.UM3OutputDevicePlugin"
    )
    OutputDevicePluginModule = importlib.import_module("UM.OutputDevice.OutputDevicePlugin")

    application = MagicMock()
    um_application = MagicMock()
    local_manager = MagicMock()
    cloud_manager = MagicMock()

    with patch.object(UM3OutputDevicePluginModule.CuraApplication, "getInstance", return_value = application), \
            patch.object(OutputDevicePluginModule.Application, "getInstance", return_value = um_application), \
            patch.object(UM3OutputDevicePluginModule, "LocalClusterOutputDeviceManager",
                         return_value = local_manager), \
            patch.object(UM3OutputDevicePluginModule, "CloudOutputDeviceManager",
                         return_value = cloud_manager):
        plugin = UM3OutputDevicePluginModule.UM3OutputDevicePlugin()
        plugin.start()
        plugin._startDiscoveryAfterStartup()
        plugin.startDiscovery()

    local_manager.start.assert_called_once_with()
    cloud_manager.start.assert_called_once_with()
    local_manager.startDiscovery.assert_called_once_with()
