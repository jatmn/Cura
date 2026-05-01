import atexit
import csv
import importlib
import importlib.abc
import json
import os
import platform
import sys
import time
from contextlib import contextmanager
from dataclasses import dataclass, field
from pathlib import Path
from typing import Any, Dict, Iterator, List, Optional

try:
    import resource
except ImportError:
    resource = None


_ENV_ENABLED = "CURA_PERF_ENABLE"
_ENV_OUTPUT = "CURA_PERF_OUTPUT"
_ENV_SCENARIO = "CURA_PERF_SCENARIO"
_ENV_RUN_KIND = "CURA_PERF_RUN_KIND"
_ENV_CONFIG_PROFILE = "CURA_PERF_CONFIG_PROFILE"
_ENV_ENGINE_SOURCE = "CURAENGINE_SOURCE"
_ENV_ENGINE_EXECUTABLE = "CURAENGINE_EXECUTABLE"
_ENV_EXIT_ON_STARTUP = "CURA_PERF_EXIT_ON_STARTUP"


@dataclass
class TimingEvent:
    name: str
    wall_ms: float
    cpu_ms: float
    started_at_ms: float
    metadata: Dict[str, Any] = field(default_factory=dict)


class ImportTimingFinder(importlib.abc.MetaPathFinder):
    def __init__(self, profiler: "PerformanceProfiler") -> None:
        self._profiler = profiler

    def find_spec(self, fullname: str, path: Any, target: Any = None) -> Any:
        if self._profiler.is_import_finder_active:
            return None
        self._profiler.is_import_finder_active = True
        try:
            spec = importlib.machinery.PathFinder.find_spec(fullname, path, target)
        finally:
            self._profiler.is_import_finder_active = False

        if spec is None or spec.loader is None or isinstance(spec.loader, ImportTimingLoader):
            return spec
        if isinstance(spec.loader, importlib.machinery.ExtensionFileLoader):
            return spec
        spec.loader = ImportTimingLoader(fullname, spec.loader, self._profiler)
        return spec


class ImportTimingLoader(importlib.abc.Loader):
    def __init__(self, fullname: str, loader: importlib.abc.Loader, profiler: "PerformanceProfiler") -> None:
        self._fullname = fullname
        self._loader = loader
        self._profiler = profiler

    def __getattr__(self, name: str) -> Any:
        return getattr(self._loader, name)

    def create_module(self, spec: Any) -> Any:
        create_module = getattr(self._loader, "create_module", None)
        if create_module is None:
            return None
        return create_module(spec)

    def exec_module(self, module: Any) -> None:
        with self._profiler.measure("python.import", module = self._fullname):
            self._loader.exec_module(module)


class PerformanceProfiler:
    def __init__(self) -> None:
        self.enabled = os.environ.get(_ENV_ENABLED, "").lower() in {"1", "true", "yes", "on"}
        self.output_path = os.environ.get(_ENV_OUTPUT)
        self.process_start = time.perf_counter()
        self.process_cpu_start = time.process_time()
        self.events: List[TimingEvent] = []
        self.is_import_finder_active = False
        self._import_finder: Optional[ImportTimingFinder] = None
        self._finished = False

    @contextmanager
    def measure(self, name: str, **metadata: Any) -> Iterator[None]:
        if not self.enabled:
            yield
            return
        wall_start = time.perf_counter()
        cpu_start = time.process_time()
        try:
            yield
        finally:
            wall_end = time.perf_counter()
            self.events.append(TimingEvent(
                name = name,
                wall_ms = (wall_end - wall_start) * 1000,
                cpu_ms = (time.process_time() - cpu_start) * 1000,
                started_at_ms = (wall_start - self.process_start) * 1000,
                metadata = {key: value for key, value in metadata.items() if value is not None}
            ))

    def mark(self, name: str, **metadata: Any) -> None:
        if not self.enabled:
            return
        now = time.perf_counter()
        self.events.append(TimingEvent(
            name = name,
            wall_ms = 0.0,
            cpu_ms = 0.0,
            started_at_ms = (now - self.process_start) * 1000,
            metadata = {key: value for key, value in metadata.items() if value is not None}
        ))

    def install_import_timer(self) -> None:
        if not self.enabled or self._import_finder is not None:
            return
        self._import_finder = ImportTimingFinder(self)
        sys.meta_path.insert(0, self._import_finder)

    def install_exit_writer(self) -> None:
        if self.enabled:
            atexit.register(self.finish)

    def finish(self) -> None:
        if not self.enabled or self._finished:
            return
        self._finished = True
        self.mark("process.exit")
        report = self._build_report()
        output = Path(self.output_path or Path("build") / "performance" / "cura-performance.json")
        output.parent.mkdir(parents = True, exist_ok = True)
        output.write_text(json.dumps(report, indent = 2, sort_keys = True), encoding = "utf-8")
        self._write_csv(output.with_suffix(".csv"), report["events"])
        self._write_markdown(output.with_suffix(".md"), report)

    def _build_report(self) -> Dict[str, Any]:
        return {
            "schema_version": 1,
            "scenario": os.environ.get(_ENV_SCENARIO, "unspecified"),
            "run_kind": os.environ.get(_ENV_RUN_KIND, "unspecified"),
            "config_profile": os.environ.get(_ENV_CONFIG_PROFILE, "unspecified"),
            "command": sys.argv,
            "environment": {
                "platform": platform.platform(),
                "python": platform.python_version(),
                "processor": platform.processor(),
                "machine": platform.machine(),
                "curaengine_source": os.environ.get(_ENV_ENGINE_SOURCE, "unspecified"),
                "curaengine_executable": os.environ.get(_ENV_ENGINE_EXECUTABLE, "unspecified")
            },
            "process": {
                "wall_ms": (time.perf_counter() - self.process_start) * 1000,
                "cpu_ms": (time.process_time() - self.process_cpu_start) * 1000,
                "peak_rss_kb": self._peak_rss_kb()
            },
            "events": [event.__dict__ for event in self.events]
        }

    def _write_csv(self, path: Path, events: List[Dict[str, Any]]) -> None:
        with path.open("w", newline = "", encoding = "utf-8") as handle:
            writer = csv.DictWriter(handle, fieldnames = ["name", "wall_ms", "cpu_ms", "started_at_ms", "metadata"])
            writer.writeheader()
            for event in events:
                writer.writerow({
                    "name": event["name"],
                    "wall_ms": f"{event['wall_ms']:.3f}",
                    "cpu_ms": f"{event['cpu_ms']:.3f}",
                    "started_at_ms": f"{event['started_at_ms']:.3f}",
                    "metadata": json.dumps(event["metadata"], sort_keys = True)
                })

    def _write_markdown(self, path: Path, report: Dict[str, Any]) -> None:
        totals: Dict[str, float] = {}
        for event in report["events"]:
            totals[event["name"]] = totals.get(event["name"], 0.0) + event["wall_ms"]
        lines = [
            "# Cura Performance Report",
            "",
            f"- Scenario: {report['scenario']}",
            f"- Run kind: {report['run_kind']}",
            f"- Config profile: {report['config_profile']}",
            f"- CuraEngine source: {report['environment']['curaengine_source']}",
            f"- CuraEngine executable: {report['environment']['curaengine_executable']}",
            f"- Process wall time: {report['process']['wall_ms']:.1f} ms",
            f"- Process CPU time: {report['process']['cpu_ms']:.1f} ms",
            f"- Peak RSS: {report['process']['peak_rss_kb']} KB",
            "",
            "## Timing Buckets",
            "",
            "| Bucket | Total Wall ms |",
            "| --- | ---: |"
        ]
        for name, wall_ms in sorted(totals.items(), key = lambda item: item[1], reverse = True):
            lines.append(f"| `{name}` | {wall_ms:.1f} |")
        path.write_text("\n".join(lines) + "\n", encoding = "utf-8")

    def _peak_rss_kb(self) -> int:
        try:
            if resource is None:
                return 0
            peak = resource.getrusage(resource.RUSAGE_SELF).ru_maxrss
        except Exception:
            return 0
        if sys.platform == "darwin":
            return int(peak / 1024)
        return int(peak)


profiler = PerformanceProfiler()


def is_enabled() -> bool:
    return profiler.enabled


def should_exit_on_startup() -> bool:
    return os.environ.get(_ENV_EXIT_ON_STARTUP, "").lower() in {"1", "true", "yes", "on"}


def install() -> None:
    profiler.install_import_timer()
    profiler.install_exit_writer()


def finish() -> None:
    profiler.finish()


def mark(name: str, **metadata: Any) -> None:
    profiler.mark(name, **metadata)


@contextmanager
def measure(name: str, **metadata: Any) -> Iterator[None]:
    with profiler.measure(name, **metadata):
        yield
