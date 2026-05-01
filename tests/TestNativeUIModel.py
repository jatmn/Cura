from cura.Native import _cura_native_core
from cura.Settings.SettingVisibilityPreset import SettingVisibilityPreset


def test_setting_visibility_model_uses_native_backed_ordering():
    assert _cura_native_core is not None

    medium = SettingVisibilityPreset(preset_id = "medium", name = "Medium", weight = 100)
    early = SettingVisibilityPreset(preset_id = "early", name = "Early", weight = 0)
    alpha = SettingVisibilityPreset(preset_id = "alpha", name = "Alpha", weight = 100)

    items = [medium, early, alpha]
    order = _cura_native_core.sort_visibility_presets([
        {"index": index, "weight": int(item.weight), "preset_id": item.presetId}
        for index, item in enumerate(items)
    ])
    sorted_presets = [items[index] for index in order]

    assert [preset.presetId for preset in sorted_presets] == ["early", "alpha", "medium"]
