from cura.Native.phase4_core import native_core_available, sort_visibility_presets
from cura.Settings.SettingVisibilityPreset import SettingVisibilityPreset


def test_setting_visibility_model_uses_native_backed_ordering():
    assert native_core_available() is True

    medium = SettingVisibilityPreset(preset_id = "medium", name = "Medium", weight = 100)
    early = SettingVisibilityPreset(preset_id = "early", name = "Early", weight = 0)
    alpha = SettingVisibilityPreset(preset_id = "alpha", name = "Alpha", weight = 100)

    sorted_presets = sort_visibility_presets([medium, early, alpha])

    assert [preset.presetId for preset in sorted_presets] == ["early", "alpha", "medium"]
