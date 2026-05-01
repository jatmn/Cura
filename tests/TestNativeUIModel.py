from cura.Native import _cura_native_core
from cura.Settings.SettingVisibilityPreset import SettingVisibilityPreset


def test_setting_visibility_model_uses_native_backed_ordering():
    assert _cura_native_core is not None

    medium = SettingVisibilityPreset(preset_id = "medium", name = "Medium", weight = 100)
    early = SettingVisibilityPreset(preset_id = "early", name = "Early", weight = 0)
    alpha = SettingVisibilityPreset(preset_id = "alpha", name = "Alpha", weight = 100)

    items = [medium, early, alpha]
    sorted_presets = _cura_native_core.sort_visibility_presets(items)

    assert [preset.presetId for preset in sorted_presets] == ["early", "alpha", "medium"]
