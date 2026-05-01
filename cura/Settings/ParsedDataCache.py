import hashlib
import json
import os
from pathlib import Path
from typing import Any, Callable, Dict, Optional

from cura.Native.native_core import (
    native_core_available,
    parsed_cache_build_payload,
    parsed_cache_key,
    parsed_cache_validate_payload,
)


_ENV_DISABLE_CACHE = "CURA_DISABLE_PARSED_DATA_CACHE"


class ParsedDataCache:
    """Versioned cache for parsed settings/profile/material data.

    The cache deliberately stores only caller-provided structured data. Callers
    remain responsible for parsing source files and validating resolved values.
    """

    def __init__(self, cache_dir: Path, schema_version: int, cache_name: str = "parsed-data") -> None:
        self._cache_dir = cache_dir
        self._schema_version = schema_version
        self._cache_name = cache_name

    @property
    def enabled(self) -> bool:
        return os.environ.get(_ENV_DISABLE_CACHE, "").lower() not in {"1", "true", "yes", "on"}

    def get_or_parse(self, source_path: Path, parser: Callable[[Path], Dict[str, Any]],
                     *, resource_type: str, setting_version: Optional[int] = None,
                     profile_id: Optional[str] = None) -> Dict[str, Any]:
        if not self.enabled:
            return parser(source_path)

        source_path = source_path.resolve()
        source_stat = source_path.stat()
        key = self._cache_key(source_path, resource_type, setting_version, profile_id)
        cache_path = self._cache_dir / self._cache_name / f"{key}.json"

        cached = self._read_valid_cache(cache_path, source_path, source_stat.st_mtime_ns, resource_type,
                                        setting_version, profile_id)
        if cached is not None:
            return cached

        parsed = parser(source_path)
        self._write_cache(cache_path, parsed, source_path, source_stat.st_mtime_ns, resource_type,
                          setting_version, profile_id)
        return parsed

    def invalidate(self, source_path: Path, *, resource_type: str, setting_version: Optional[int] = None,
                   profile_id: Optional[str] = None) -> None:
        key = self._cache_key(source_path.resolve(), resource_type, setting_version, profile_id)
        cache_path = self._cache_dir / self._cache_name / f"{key}.json"
        try:
            cache_path.unlink()
        except FileNotFoundError:
            pass

    def _read_valid_cache(self, cache_path: Path, source_path: Path, source_mtime_ns: int,
                          resource_type: str, setting_version: Optional[int],
                          profile_id: Optional[str]) -> Optional[Dict[str, Any]]:
        try:
            payload = json.loads(cache_path.read_text(encoding = "utf-8"))
        except (OSError, ValueError):
            return None

        metadata = payload.get("metadata", {})
        if native_core_available():
            cached = parsed_cache_validate_payload(payload, str(source_path), source_mtime_ns, self._schema_version,
                                                  resource_type, setting_version, profile_id)
            return cached if isinstance(cached, dict) else None
        if metadata.get("schema_version") == self._schema_version and \
                metadata.get("source_path") == str(source_path) and \
                metadata.get("source_mtime_ns") == source_mtime_ns and \
                metadata.get("resource_type") == resource_type and \
                metadata.get("setting_version") == setting_version and \
                metadata.get("profile_id") == profile_id:
            data = payload.get("data")
            return data if isinstance(data, dict) else None
        return None

    def _write_cache(self, cache_path: Path, data: Dict[str, Any], source_path: Path, source_mtime_ns: int,
                     resource_type: str, setting_version: Optional[int], profile_id: Optional[str]) -> None:
        cache_path.parent.mkdir(parents = True, exist_ok = True)
        if native_core_available():
            payload = parsed_cache_build_payload(data, str(source_path), source_mtime_ns, self._schema_version,
                                                 resource_type, setting_version, profile_id)
        else:
            payload = {
                "metadata": {
                    "schema_version": self._schema_version,
                    "source_path": str(source_path),
                    "source_mtime_ns": source_mtime_ns,
                    "resource_type": resource_type,
                    "setting_version": setting_version,
                    "profile_id": profile_id
                },
                "data": data
            }
        cache_path.write_text(json.dumps(payload, indent = 2, sort_keys = True), encoding = "utf-8")

    @staticmethod
    def _cache_key(source_path: Path, resource_type: str, setting_version: Optional[int],
                   profile_id: Optional[str]) -> str:
        if native_core_available():
            return parsed_cache_key(str(source_path), resource_type, setting_version, profile_id)
        digest = hashlib.sha256()
        digest.update(str(source_path).encode("utf-8"))
        digest.update(b"\0")
        digest.update(resource_type.encode("utf-8"))
        digest.update(b"\0")
        digest.update(str(setting_version).encode("utf-8"))
        digest.update(b"\0")
        digest.update(str(profile_id).encode("utf-8"))
        return digest.hexdigest()
