import json
import math

from cura.Native import _cura_native_core


def get_or_parse(cache_dir, source, parser, *, resource_type, schema_version = 1, cache_name = "parsed-data",
                 setting_version = None, profile_id = None, enabled = True):
    return _cura_native_core.parsed_cache_get_or_parse(
        str(cache_dir), cache_name, source.resolve(), schema_version, resource_type,
        setting_version, profile_id, parser, enabled
    )


def test_parsed_data_cache_uses_native_core_for_cache_metadata():
    assert _cura_native_core is not None


def test_parsed_data_cache_python_facade_is_removed():
    import pathlib

    assert not (pathlib.Path(__file__).resolve().parents[1] / "cura" / "Settings" / "ParsedDataCache.py").exists()


def test_cache_reuses_parsed_data_when_source_is_unchanged(tmp_path):
    source = tmp_path / "profile.inst.cfg"
    source.write_text("[metadata]\ntype = quality\n", encoding = "utf-8")
    calls = []

    def parser(path):
        calls.append(path)
        return {"type": "quality"}

    assert get_or_parse(tmp_path / "cache", source, parser, resource_type = "quality", setting_version = 27) == {"type": "quality"}
    assert get_or_parse(tmp_path / "cache", source, parser, resource_type = "quality", setting_version = 27) == {"type": "quality"}
    assert calls == [source.resolve()]


def test_cache_json_is_read_and_written_without_python_json_import(tmp_path, monkeypatch):
    import builtins

    source = tmp_path / "profile.inst.cfg"
    source.write_text("[metadata]\ntype = quality\n", encoding = "utf-8")
    real_import = builtins.__import__

    def reject_json_import(name, *args, **kwargs):
        if name == "json":
            raise AssertionError("native cache path must not import Python json")
        return real_import(name, *args, **kwargs)

    monkeypatch.setattr(builtins, "__import__", reject_json_import)

    assert get_or_parse(tmp_path / "cache", source, lambda _path: {"type": "quality"}, resource_type = "quality") == {"type": "quality"}
    assert get_or_parse(tmp_path / "cache", source, lambda _path: {"type": "stale"}, resource_type = "quality") == {"type": "quality"}


def test_cache_reads_legacy_json_surrogate_pairs_without_reparsing(tmp_path):
    source = tmp_path / "profile.inst.cfg"
    source.write_text("[metadata]\ntype = quality\n", encoding = "utf-8")

    assert get_or_parse(tmp_path / "cache", source, lambda _path: {"label": "placeholder"}, resource_type = "quality") == {"label": "placeholder"}
    cache_file = next((tmp_path / "cache" / "parsed-data").glob("*.json"))
    payload = json.loads(cache_file.read_text(encoding = "utf-8"))
    payload["data"] = {"label": "\U0001f600"}
    cache_file.write_text(json.dumps(payload), encoding = "utf-8")

    assert get_or_parse(tmp_path / "cache", source, lambda _path: {"label": "reparsed"}, resource_type = "quality") == {"label": "\U0001f600"}


def test_cache_preserves_embedded_nul_strings(tmp_path):
    source = tmp_path / "profile.inst.cfg"
    source.write_text("[metadata]\ntype = quality\n", encoding = "utf-8")

    expected = {"label": "prefix\0suffix"}

    assert get_or_parse(tmp_path / "cache", source, lambda _path: expected, resource_type = "quality") == expected
    assert get_or_parse(tmp_path / "cache", source, lambda _path: {"label": "reparsed"}, resource_type = "quality") == expected


def test_cache_preserves_embedded_nul_keys(tmp_path):
    source = tmp_path / "profile.inst.cfg"
    source.write_text("[metadata]\ntype = quality\n", encoding = "utf-8")

    expected = {"prefix\0suffix": "full-key", "prefix": "short-key"}

    assert get_or_parse(tmp_path / "cache", source, lambda _path: expected, resource_type = "quality") == expected
    assert get_or_parse(tmp_path / "cache", source, lambda _path: {"label": "reparsed"}, resource_type = "quality") == expected


def test_cache_preserves_integral_float_types(tmp_path):
    source = tmp_path / "profile.inst.cfg"
    source.write_text("[metadata]\ntype = quality\n", encoding = "utf-8")

    expected = {"value": 1.0, "negative_zero": -0.0}

    assert get_or_parse(tmp_path / "cache", source, lambda _path: expected, resource_type = "quality") == expected
    cached = get_or_parse(tmp_path / "cache", source, lambda _path: {"value": "reparsed"}, resource_type = "quality")

    assert isinstance(cached["value"], float)
    assert isinstance(cached["negative_zero"], float)
    assert math.copysign(1.0, cached["negative_zero"]) == -1.0


def test_cache_invalidates_when_source_mtime_changes(tmp_path):
    source = tmp_path / "profile.inst.cfg"
    source.write_text("first", encoding = "utf-8")
    values = [{"value": "first"}, {"value": "second"}]

    def parser(_path):
        return values.pop(0)

    assert get_or_parse(tmp_path / "cache", source, parser, resource_type = "quality") == {"value": "first"}
    source.write_text("second", encoding = "utf-8")

    assert get_or_parse(tmp_path / "cache", source, parser, resource_type = "quality") == {"value": "second"}


def test_cache_invalidates_when_schema_version_changes(tmp_path):
    source = tmp_path / "profile.inst.cfg"
    source.write_text("data", encoding = "utf-8")
    assert get_or_parse(tmp_path / "cache", source, lambda _path: {"version": 1}, resource_type = "quality", schema_version = 1) == {"version": 1}
    assert get_or_parse(tmp_path / "cache", source, lambda _path: {"version": 2}, resource_type = "quality", schema_version = 2) == {"version": 2}


def test_corrupted_cache_falls_back_to_parser(tmp_path):
    source = tmp_path / "profile.inst.cfg"
    source.write_text("data", encoding = "utf-8")
    assert get_or_parse(tmp_path / "cache", source, lambda _path: {"value": "fresh"}, resource_type = "quality") == {"value": "fresh"}
    cache_file = next((tmp_path / "cache" / "parsed-data").glob("*.json"))
    cache_file.write_text("{not json", encoding = "utf-8")

    assert get_or_parse(tmp_path / "cache", source, lambda _path: {"value": "reparsed"}, resource_type = "quality") == {"value": "reparsed"}


def test_cache_with_malformed_number_falls_back_to_parser(tmp_path):
    source = tmp_path / "profile.inst.cfg"
    source.write_text("data", encoding = "utf-8")
    assert get_or_parse(tmp_path / "cache", source, lambda _path: {"value": "fresh"}, resource_type = "quality") == {"value": "fresh"}
    cache_file = next((tmp_path / "cache" / "parsed-data").glob("*.json"))
    payload = json.loads(cache_file.read_text(encoding = "utf-8"))
    payload["data"] = {"value": 0}
    cache_file.write_text(json.dumps(payload).replace('"value": 0', '"value": 1.'), encoding = "utf-8")

    assert get_or_parse(tmp_path / "cache", source, lambda _path: {"value": "reparsed"}, resource_type = "quality") == {"value": "reparsed"}


def test_cache_with_raw_control_character_falls_back_to_parser(tmp_path):
    source = tmp_path / "profile.inst.cfg"
    source.write_text("data", encoding = "utf-8")
    assert get_or_parse(tmp_path / "cache", source, lambda _path: {"value": "fresh"}, resource_type = "quality") == {"value": "fresh"}
    cache_file = next((tmp_path / "cache" / "parsed-data").glob("*.json"))
    payload = json.loads(cache_file.read_text(encoding = "utf-8"))
    payload["data"] = {"value": "clean"}
    cache_file.write_text(json.dumps(payload).replace('"clean"', '"bad\nvalue"'), encoding = "utf-8")

    assert get_or_parse(tmp_path / "cache", source, lambda _path: {"value": "reparsed"}, resource_type = "quality") == {"value": "reparsed"}


def test_cache_with_incomplete_metadata_falls_back_to_parser(tmp_path):
    source = tmp_path / "profile.inst.cfg"
    source.write_text("data", encoding = "utf-8")
    assert get_or_parse(tmp_path / "cache", source, lambda _path: {"value": "fresh"}, resource_type = "quality") == {"value": "fresh"}
    cache_file = next((tmp_path / "cache" / "parsed-data").glob("*.json"))
    payload = json.loads(cache_file.read_text(encoding = "utf-8"))
    del payload["metadata"]["schema_version"]
    cache_file.write_text(json.dumps(payload), encoding = "utf-8")

    assert get_or_parse(tmp_path / "cache", source, lambda _path: {"value": "reparsed"}, resource_type = "quality") == {"value": "reparsed"}


def test_disabled_cache_always_parses(tmp_path, monkeypatch):
    source = tmp_path / "profile.inst.cfg"
    source.write_text("data", encoding = "utf-8")
    calls = []

    def parser(_path):
        calls.append(1)
        return {"calls": len(calls)}

    assert get_or_parse(tmp_path / "cache", source, parser, resource_type = "quality", enabled = False) == {"calls": 1}
    assert get_or_parse(tmp_path / "cache", source, parser, resource_type = "quality", enabled = False) == {"calls": 2}
    assert not (tmp_path / "cache" / "parsed-data").exists()


def test_cache_metadata_includes_invalidation_fields(tmp_path):
    source = tmp_path / "profile.inst.cfg"
    source.write_text("data", encoding = "utf-8")
    get_or_parse(tmp_path / "cache", source, lambda _path: {"value": "fresh"}, resource_type = "quality",
                 setting_version = 27, profile_id = "draft")
    cache_file = next((tmp_path / "cache" / "parsed-data").glob("*.json"))
    payload = json.loads(cache_file.read_text(encoding = "utf-8"))

    assert payload["metadata"]["resource_type"] == "quality"
    assert payload["metadata"]["setting_version"] == 27
    assert payload["metadata"]["profile_id"] == "draft"
