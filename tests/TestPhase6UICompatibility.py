import os
from types import SimpleNamespace
from unittest.mock import MagicMock, patch

from PyQt6.QtCore import QObject

from cura.CuraApplication import CuraApplication
from cura.Machines.Models.SettingVisibilityPresetsModel import SettingVisibilityPresetsModel
from cura.UI.UICompatibilityContracts import (
    OBJECTS_MODEL_CONTRACT,
    SETTING_VISIBILITY_PRESETS_CONTRACT,
    UI_MODEL_COMPATIBILITY_CONTRACTS,
)
from plugins.PostProcessingPlugin.PostProcessingPlugin import PostProcessingPlugin
from plugins.SimulationView.SimulationView import SimulationView


def test_setting_visibility_model_hotspot_and_qml_contract_are_documented():
    contract = UI_MODEL_COMPATIBILITY_CONTRACTS[SETTING_VISIBILITY_PRESETS_CONTRACT.model]

    assert contract.phase1_metric == "startup.run.setting_visibility_presets_model"
    assert contract.roles == ()
    assert contract.properties == ("items", "activePreset", "setActivePreset(str)")
    assert contract.signals == ("onItemsChanged", "activePresetChanged")
    assert "QObject" in contract.compatibility_wrapper
    assert contract.owner == "python_qobject"
    assert contract.native_coverage == ("model initialization", "population", "ordering", "id lookup", "preference synchronization", "active preset lookup", "settings serialization")
    assert contract.migration_status == "partial"


def test_setting_visibility_model_keeps_qml_properties_and_signals():
    meta_object = SettingVisibilityPresetsModel.staticMetaObject
    property_names = {
        meta_object.property(index).name()
        for index in range(meta_object.propertyOffset(), meta_object.propertyCount())
    }
    method_names = {
        bytes(meta_object.method(index).name()).decode()
        for index in range(meta_object.methodOffset(), meta_object.methodCount())
    }

    assert {"items", "activePreset"} <= property_names
    assert {"onItemsChanged", "activePresetChanged", "setActivePreset"} <= method_names


def test_objects_model_compatibility_wrapper_documents_scene_node_role():
    assert OBJECTS_MODEL_CONTRACT.phase1_metric == "scene.objects_model.update"
    assert "node" in OBJECTS_MODEL_CONTRACT.roles
    assert "itemsChanged" in OBJECTS_MODEL_CONTRACT.signals
    assert "SceneNode" in OBJECTS_MODEL_CONTRACT.plugin_surface
    assert OBJECTS_MODEL_CONTRACT.algorithmic_work == ("role registration", "scene iteration", "update orchestration", "filtering", "indexing", "ordering", "summary")
    assert OBJECTS_MODEL_CONTRACT.native_coverage == ("role registration", "scene iteration", "selection/preference lookup", "update scheduling", "filtering", "indexing", "ordering", "summary", "node extraction")
    assert OBJECTS_MODEL_CONTRACT.migration_status == "partial"


def test_measured_ui_models_have_source_audit_contracts():
    assert "cura.Machines.Models.SettingVisibilityPresetsModel.SettingVisibilityPresetsModel" in UI_MODEL_COMPATIBILITY_CONTRACTS
    assert "cura.UI.ObjectsModel.ObjectsModel" in UI_MODEL_COMPATIBILITY_CONTRACTS
    for contract in UI_MODEL_COMPATIBILITY_CONTRACTS.values():
        assert contract.owner in {"python_qobject", "native_qt_model", "plugin_translation"}
        assert contract.migration_status in {"complete", "partial", "required"}
        assert contract.algorithmic_work or contract.plugin_translation_only


def test_simulation_view_type_falls_back_to_line_type_for_invalid_preferences():
    assert SimulationView._getValidSimulationViewType("") == SimulationView.LAYER_VIEW_TYPE_LINE_TYPE
    assert SimulationView._getValidSimulationViewType("Infinity") == SimulationView.LAYER_VIEW_TYPE_LINE_TYPE
    assert SimulationView._getValidSimulationViewType(None) == SimulationView.LAYER_VIEW_TYPE_LINE_TYPE
    assert SimulationView._getValidSimulationViewType("-1") == SimulationView.LAYER_VIEW_TYPE_LINE_TYPE
    assert SimulationView._getValidSimulationViewType("6") == SimulationView.LAYER_VIEW_TYPE_LINE_TYPE
    assert SimulationView._getValidSimulationViewType("2") == SimulationView.LAYER_VIEW_TYPE_FEEDRATE


def test_post_processing_plugin_qml_contribution_reaches_additional_components():
    plugin_path = os.path.join("plugins", "PostProcessingPlugin")
    save_button = QObject()
    view = MagicMock()
    view.findChild.return_value = save_button
    app = MagicMock(spec = CuraApplication)
    app.createQmlComponent.return_value = view
    plugin_registry = MagicMock()
    plugin_registry.getPluginPath.return_value = plugin_path
    plugin = SimpleNamespace(loadAllScripts = MagicMock(), _view = None)

    with patch("plugins.PostProcessingPlugin.PostProcessingPlugin.CuraApplication.getInstance", return_value = app), \
            patch("plugins.PostProcessingPlugin.PostProcessingPlugin.PluginRegistry.getInstance", return_value = plugin_registry):
        PostProcessingPlugin._createView(plugin)

    plugin.loadAllScripts.assert_called_once_with()
    app.createQmlComponent.assert_called_once_with(
        os.path.join(plugin_path, "PostProcessingPlugin.qml"),
        {"manager": plugin}
    )
    view.findChild.assert_called_once_with(QObject, "postProcessingSaveAreaButton")
    app.addAdditionalComponent.assert_called_once_with("saveButton", save_button)
    assert plugin._view is view


def test_post_processing_plugin_qml_failure_keeps_additional_components_unchanged():
    app = MagicMock(spec = CuraApplication)
    app.createQmlComponent.return_value = None
    plugin_registry = MagicMock()
    plugin_registry.getPluginPath.return_value = os.path.join("plugins", "PostProcessingPlugin")
    plugin = SimpleNamespace(loadAllScripts = MagicMock(), _view = None)

    with patch("plugins.PostProcessingPlugin.PostProcessingPlugin.CuraApplication.getInstance", return_value = app), \
            patch("plugins.PostProcessingPlugin.PostProcessingPlugin.PluginRegistry.getInstance", return_value = plugin_registry):
        PostProcessingPlugin._createView(plugin)

    app.addAdditionalComponent.assert_not_called()
    assert plugin._view is None
