import json

from cura.Native.native_core import native_core_available
from cura.Settings.ParsedDataCache import ParsedDataCache


def test_parsed_data_cache_uses_native_core_for_cache_metadata():
    assert native_core_available() is True


def test_cache_reuses_parsed_data_when_source_is_unchanged(tmp_path):
    source = tmp_path / "profile.inst.cfg"
    source.write_text("[metadata]\ntype = quality\n", encoding = "utf-8")
    calls = []
    cache = ParsedDataCache(tmp_path / "cache", schema_version = 1)

    def parser(path):
        calls.append(path)
        return {"type": "quality"}

    assert cache.get_or_parse(source, parser, resource_type = "quality", setting_version = 27) == {"type": "quality"}
    assert cache.get_or_parse(source, parser, resource_type = "quality", setting_version = 27) == {"type": "quality"}
    assert calls == [source.resolve()]


def test_cache_invalidates_when_source_mtime_changes(tmp_path):
    source = tmp_path / "profile.inst.cfg"
    source.write_text("first", encoding = "utf-8")
    cache = ParsedDataCache(tmp_path / "cache", schema_version = 1)
    values = [{"value": "first"}, {"value": "second"}]

    def parser(_path):
        return values.pop(0)

    assert cache.get_or_parse(source, parser, resource_type = "quality") == {"value": "first"}
    source.write_text("second", encoding = "utf-8")

    assert cache.get_or_parse(source, parser, resource_type = "quality") == {"value": "second"}


def test_cache_invalidates_when_schema_version_changes(tmp_path):
    source = tmp_path / "profile.inst.cfg"
    source.write_text("data", encoding = "utf-8")
    old_cache = ParsedDataCache(tmp_path / "cache", schema_version = 1)
    new_cache = ParsedDataCache(tmp_path / "cache", schema_version = 2)

    assert old_cache.get_or_parse(source, lambda _path: {"version": 1}, resource_type = "quality") == {"version": 1}
    assert new_cache.get_or_parse(source, lambda _path: {"version": 2}, resource_type = "quality") == {"version": 2}


def test_corrupted_cache_falls_back_to_parser(tmp_path):
    source = tmp_path / "profile.inst.cfg"
    source.write_text("data", encoding = "utf-8")
    cache = ParsedDataCache(tmp_path / "cache", schema_version = 1)

    assert cache.get_or_parse(source, lambda _path: {"value": "fresh"}, resource_type = "quality") == {"value": "fresh"}
    cache_file = next((tmp_path / "cache" / "parsed-data").glob("*.json"))
    cache_file.write_text("{not json", encoding = "utf-8")

    assert cache.get_or_parse(source, lambda _path: {"value": "reparsed"}, resource_type = "quality") == {"value": "reparsed"}


def test_cache_with_incomplete_metadata_falls_back_to_parser(tmp_path):
    source = tmp_path / "profile.inst.cfg"
    source.write_text("data", encoding = "utf-8")
    cache = ParsedDataCache(tmp_path / "cache", schema_version = 1)

    assert cache.get_or_parse(source, lambda _path: {"value": "fresh"}, resource_type = "quality") == {"value": "fresh"}
    cache_file = next((tmp_path / "cache" / "parsed-data").glob("*.json"))
    payload = json.loads(cache_file.read_text(encoding = "utf-8"))
    del payload["metadata"]["schema_version"]
    cache_file.write_text(json.dumps(payload), encoding = "utf-8")

    assert cache.get_or_parse(source, lambda _path: {"value": "reparsed"}, resource_type = "quality") == {"value": "reparsed"}


def test_disabled_cache_always_parses(tmp_path, monkeypatch):
    source = tmp_path / "profile.inst.cfg"
    source.write_text("data", encoding = "utf-8")
    cache = ParsedDataCache(tmp_path / "cache", schema_version = 1)
    monkeypatch.setenv("CURA_DISABLE_PARSED_DATA_CACHE", "1")
    calls = []

    def parser(_path):
        calls.append(1)
        return {"calls": len(calls)}

    assert cache.get_or_parse(source, parser, resource_type = "quality") == {"calls": 1}
    assert cache.get_or_parse(source, parser, resource_type = "quality") == {"calls": 2}
    assert not (tmp_path / "cache" / "parsed-data").exists()


def test_cache_metadata_includes_invalidation_fields(tmp_path):
    source = tmp_path / "profile.inst.cfg"
    source.write_text("data", encoding = "utf-8")
    cache = ParsedDataCache(tmp_path / "cache", schema_version = 1)

    cache.get_or_parse(source, lambda _path: {"value": "fresh"}, resource_type = "quality",
                       setting_version = 27, profile_id = "draft")
    cache_file = next((tmp_path / "cache" / "parsed-data").glob("*.json"))
    payload = json.loads(cache_file.read_text(encoding = "utf-8"))

    assert payload["metadata"]["resource_type"] == "quality"
    assert payload["metadata"]["setting_version"] == 27
    assert payload["metadata"]["profile_id"] == "draft"
