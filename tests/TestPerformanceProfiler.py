import importlib.machinery
import json
from pathlib import Path

from cura.PerformanceProfiler import ImportTimingLoader, PerformanceProfiler
from scripts.run_performance_baseline import build_environment, command_for, output_path_for, parse_args


def test_profiler_writes_json_csv_and_markdown(tmp_path, monkeypatch):
    output = tmp_path / "report.json"
    monkeypatch.setenv("CURA_PERF_ENABLE", "1")
    monkeypatch.setenv("CURA_PERF_OUTPUT", str(output))
    monkeypatch.setenv("CURA_PERF_SCENARIO", "unit")
    monkeypatch.setenv("CURAENGINE_SOURCE", "sibling")
    profiler = PerformanceProfiler()

    with profiler.measure("unit.bucket", value = 1):
        pass
    profiler.finish()

    report = json.loads(output.read_text(encoding = "utf-8"))
    assert report["scenario"] == "unit"
    assert report["environment"]["curaengine_source"] == "sibling"
    assert report["events"][0]["name"] == "unit.bucket"
    assert output.with_suffix(".csv").exists()
    assert output.with_suffix(".md").exists()


def test_baseline_runner_records_scenario_environment(tmp_path):
    args = parse_args_args([
        "--scenario", "slicing-prep",
        "--output-dir", str(tmp_path),
        "--curaengine-source", "packaged/conan",
        "--curaengine-executable", "CuraEngine.exe"
    ])
    env = build_environment(args, "slicing-prep", tmp_path / "slicing-prep.json")

    assert env["CURA_PERF_ENABLE"] == "1"
    assert env["CURA_PERF_SCENARIO"] == "slicing-prep"
    assert env["CURAENGINE_SOURCE"] == "packaged/conan"
    assert env["CURAENGINE_EXECUTABLE"] == "CuraEngine.exe"


def test_startup_baseline_exits_after_startup(tmp_path):
    args = parse_args_args(["--scenario", "cold-startup", "--output-dir", str(tmp_path)])
    env = build_environment(args, "cold-startup", tmp_path / "cold-startup.json")

    assert env["CURA_PERF_EXIT_ON_STARTUP"] == "1"


def test_command_includes_mesh_file_for_mesh_load(tmp_path):
    mesh = tmp_path / "part.stl"
    args = parse_args_args(["--scenario", "mesh-load", "--mesh-file", str(mesh), "--cura-app", "cura_app.py"])

    command = command_for(args, "mesh-load")

    assert command[-1] == str(mesh)


def test_import_timing_loader_delegates_loader_protocol(tmp_path):
    source = tmp_path / "module.py"
    source.write_text("value = 1\n", encoding = "utf-8")
    loader = importlib.machinery.SourceFileLoader("module", str(source))
    wrapped = ImportTimingLoader("module", loader, PerformanceProfiler())

    assert wrapped.get_filename("module") == str(source)


def test_repeat_output_paths_keep_single_run_names(tmp_path):
    assert output_path_for(tmp_path, "cold-startup", 0, 1) == tmp_path / "cold-startup.json"
    assert output_path_for(tmp_path, "cold-startup", 0, 3) == tmp_path / "cold-startup-run01.json"
    assert output_path_for(tmp_path, "cold-startup", 2, 3) == tmp_path / "cold-startup-run03.json"


def parse_args_args(args):
    import sys
    old_argv = sys.argv
    try:
        sys.argv = ["run_performance_baseline.py", *args]
        return parse_args()
    finally:
        sys.argv = old_argv
