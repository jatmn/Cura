import pytest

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


def test_setting_visibility_model_native_builds_items_and_active_lookup(tmp_path, monkeypatch):
    preset_file = tmp_path / "native.cfg"
    preset_file.write_text(
        "[general]\n"
        "name = Native\n"
        "weight = 5\n"
        "\n"
        "[category]\n"
        "speed\n",
        encoding = "utf-8"
    )
    custom = SettingVisibilityPreset(preset_id = "custom", name = "Custom selection", weight = -100)

    def fail_python_parser(self, path):
        raise AssertionError("native builder must not call Python parsing")

    monkeypatch.setattr(SettingVisibilityPreset, "loadFromFile", fail_python_parser)

    items = _cura_native_core.build_visibility_presets(
        [str(preset_file)],
        SettingVisibilityPreset,
        custom,
        ["category", "speed", "wall"]
    )

    assert [preset.presetId for preset in items] == ["custom", "native", "all"]
    assert _cura_native_core.find_visibility_preset_by_id(items, "native") is items[1]
    assert _cura_native_core.find_visibility_preset_by_id(items, "missing") is None
    assert _cura_native_core.visibility_preset_settings_string(items[1]) in {"speed;category", "category;speed"}
    assert _cura_native_core.find_visibility_preset_matching_settings(items, "speed;category") is items[1]
    assert _cura_native_core.find_visibility_preset_matching_settings(items, "category;speed;wall") is items[2]
    assert _cura_native_core.find_visibility_preset_matching_settings(items, "speed") is None


def test_setting_visibility_model_native_accessors_read_shell_state():
    custom = SettingVisibilityPreset(preset_id = "custom", name = "Custom selection", weight = -100)
    basic = SettingVisibilityPreset(preset_id = "basic", name = "Basic", weight = 0)
    advanced = SettingVisibilityPreset(preset_id = "advanced", name = "Advanced", weight = 10)

    model = type("VisibilityShell", (), {})()
    model._items = [custom, basic, advanced]
    model._active_preset_item = advanced

    assert _cura_native_core.setting_visibility_model_get_items(model) == [custom, basic, advanced]
    assert _cura_native_core.setting_visibility_model_get_preset_by_id(model, "basic") is basic
    assert _cura_native_core.setting_visibility_model_get_preset_by_id(model, "missing") is None
    assert _cura_native_core.setting_visibility_model_get_active_preset(model) == "advanced"


def test_setting_visibility_model_native_accessors_preserve_empty_shell_defaults():
    model = type("VisibilityShell", (), {})()

    assert _cura_native_core.setting_visibility_model_get_items(model) == []
    assert _cura_native_core.setting_visibility_model_get_preset_by_id(model, "basic") is None
    assert _cura_native_core.setting_visibility_model_get_active_preset(model) == ""


def test_setting_visibility_native_loader_preserves_malformed_file_errors(tmp_path):
    bad_weight = tmp_path / "bad_weight.cfg"
    bad_weight.write_text("[general]\nname = Bad\nweight = nope\n", encoding = "utf-8")
    duplicate_section = tmp_path / "duplicate.cfg"
    duplicate_section.write_text(
        "[general]\n"
        "name = Duplicate\n"
        "weight = 1\n"
        "\n"
        "[speed]\n"
        "speed_print\n"
        "\n"
        "[speed]\n"
        "speed_travel\n",
        encoding = "utf-8"
    )
    duplicate_option = tmp_path / "duplicate_option.cfg"
    duplicate_option.write_text(
        "[general]\n"
        "name = Duplicate Option\n"
        "weight = 1\n"
        "\n"
        "[speed]\n"
        "speed_print\n"
        "speed_print\n",
        encoding = "utf-8"
    )

    with pytest.raises(ValueError):
        SettingVisibilityPreset().loadFromFile(str(bad_weight))
    with pytest.raises(ValueError):
        SettingVisibilityPreset().loadFromFile(str(duplicate_section))
    with pytest.raises(ValueError):
        SettingVisibilityPreset().loadFromFile(str(duplicate_option))
