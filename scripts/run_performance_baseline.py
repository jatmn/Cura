#!/usr/bin/env python3
import argparse
import json
import os
import platform
import statistics
import subprocess
import sys
from pathlib import Path
from typing import Any, Dict, List


SCENARIOS = {
    "cold-startup": {"run_kind": "cold", "args": []},
    "warm-startup": {"run_kind": "warm", "args": []},
    "mesh-load": {"run_kind": "warm", "args": []},
    "preview": {"run_kind": "warm", "args": []},
    "slicing-prep": {"run_kind": "warm", "args": []}
}


def build_environment(args: argparse.Namespace, scenario: str, output_path: Path) -> Dict[str, str]:
    env = os.environ.copy()
    env.update({
        "CURA_PERF_ENABLE": "1",
        "CURA_PERF_OUTPUT": str(output_path),
        "CURA_PERF_SCENARIO": scenario,
        "CURA_PERF_RUN_KIND": SCENARIOS[scenario]["run_kind"],
        "CURA_PERF_CONFIG_PROFILE": args.config_profile,
        "CURAENGINE_SOURCE": args.curaengine_source,
        "CURAENGINE_EXECUTABLE": args.curaengine_executable
    })
    if scenario in {"cold-startup", "warm-startup"}:
        env["CURA_PERF_EXIT_ON_STARTUP"] = "1"
    return env


def command_for(args: argparse.Namespace, scenario: str) -> List[str]:
    command = [args.python, str(args.cura_app)]
    command.extend(SCENARIOS[scenario]["args"])
    if scenario == "mesh-load" and args.mesh_file:
        command.append(str(args.mesh_file))
    if scenario in {"preview", "slicing-prep"} and args.project_file:
        command.append(str(args.project_file))
    return command


def write_manifest(output_dir: Path, args: argparse.Namespace, scenarios: List[str]) -> Path:
    manifest = {
        "schema_version": 1,
        "benchmark_corpus": {
            "cold-startup": "Empty startup with the provided config profile.",
            "warm-startup": "Second startup with the same config profile.",
            "mesh-load": str(args.mesh_file or "to measure: pass --mesh-file"),
            "preview": str(args.project_file or "to measure: pass --project-file and open preview manually/with harness"),
            "slicing-prep": str(args.project_file or "to measure: pass --project-file and trigger slicing manually/with harness")
        },
        "local_test_setup": {
            "curaengine_source": args.curaengine_source,
            "curaengine_executable": args.curaengine_executable,
            "sibling_curaengine_exists": Path("../CuraEngine").exists()
        },
        "host": {
            "platform": platform.platform(),
            "python": platform.python_version(),
            "machine": platform.machine(),
            "processor": platform.processor()
        },
        "repeat": args.repeat,
        "scenarios": scenarios
    }
    path = output_dir / "baseline-manifest.json"
    path.write_text(json.dumps(manifest, indent = 2, sort_keys = True), encoding = "utf-8")
    return path


def parse_args() -> argparse.Namespace:
    parser = argparse.ArgumentParser(description = "Run Cura Phase 1 performance baseline scenarios.")
    parser.add_argument("--scenario", choices = sorted(SCENARIOS), action = "append",
                        help = "Scenario to run. Defaults to all Phase 1 baseline scenarios.")
    parser.add_argument("--output-dir", type = Path, default = Path("build") / "performance",
                        help = "Directory for JSON, CSV, Markdown, and manifest output.")
    parser.add_argument("--python", default = sys.executable, help = "Python executable used to launch Cura.")
    parser.add_argument("--cura-app", type = Path, default = Path("run-cura-from-conan.py"),
                        help = "Path to the Cura launcher script.")
    parser.add_argument("--config-profile", default = "default-user-config",
                        help = "Human-readable config profile name recorded in reports.")
    parser.add_argument("--curaengine-source", default = "unspecified",
                        help = "packaged/conan, sibling checkout, or custom executable.")
    parser.add_argument("--curaengine-executable", default = "unspecified",
                        help = "CuraEngine executable path used for slicing-prep runs.")
    parser.add_argument("--mesh-file", type = Path, help = "Small/medium/large mesh file for mesh-load runs.")
    parser.add_argument("--project-file", type = Path, help = "Project file for preview and slicing-prep runs.")
    parser.add_argument("--timeout", type = int, default = 300, help = "Per-scenario timeout in seconds.")
    parser.add_argument("--repeat", type = int, default = 1, help = "Number of times to run each scenario.")
    parser.add_argument("--dry-run", action = "store_true", help = "Write manifest and print commands without launching Cura.")
    args = parser.parse_args()
    if args.repeat < 1:
        parser.error("--repeat must be at least 1")
    return args


def output_path_for(output_dir: Path, scenario: str, run_index: int, repeat: int) -> Path:
    if repeat == 1:
        return output_dir / f"{scenario}.json"
    return output_dir / f"{scenario}-run{run_index + 1:02d}.json"


def write_summary(output_dir: Path, scenarios: List[str], repeat: int) -> None:
    summary: Dict[str, Any] = {"schema_version": 1, "repeat": repeat, "scenarios": {}}
    markdown = [
        "# Cura Performance Summary",
        "",
        f"- Repeat count: {repeat}",
        "",
        "| Scenario | Runs | Mean Wall ms | Std Dev Wall ms | Min Wall ms | Max Wall ms |",
        "| --- | ---: | ---: | ---: | ---: | ---: |"
    ]
    for scenario in scenarios:
        reports = []
        for run_index in range(repeat):
            report_path = output_path_for(output_dir, scenario, run_index, repeat)
            if not report_path.exists():
                continue
            reports.append(json.loads(report_path.read_text(encoding = "utf-8")))
        wall_times = [report["process"]["wall_ms"] for report in reports]
        if not wall_times:
            continue
        scenario_summary = {
            "runs": len(wall_times),
            "mean_wall_ms": statistics.fmean(wall_times),
            "stdev_wall_ms": statistics.stdev(wall_times) if len(wall_times) > 1 else 0.0,
            "min_wall_ms": min(wall_times),
            "max_wall_ms": max(wall_times)
        }
        summary["scenarios"][scenario] = scenario_summary
        markdown.append(
            f"| `{scenario}` | {scenario_summary['runs']} | "
            f"{scenario_summary['mean_wall_ms']:.1f} | "
            f"{scenario_summary['stdev_wall_ms']:.1f} | "
            f"{scenario_summary['min_wall_ms']:.1f} | "
            f"{scenario_summary['max_wall_ms']:.1f} |"
        )
    (output_dir / "summary.json").write_text(json.dumps(summary, indent = 2, sort_keys = True), encoding = "utf-8")
    (output_dir / "summary.md").write_text("\n".join(markdown) + "\n", encoding = "utf-8")


def main() -> int:
    args = parse_args()
    scenarios = args.scenario or list(SCENARIOS)
    args.output_dir.mkdir(parents = True, exist_ok = True)
    manifest = write_manifest(args.output_dir, args, scenarios)
    print(f"Wrote {manifest}")

    exit_code = 0
    for scenario in scenarios:
        command = command_for(args, scenario)
        for run_index in range(args.repeat):
            output_path = output_path_for(args.output_dir, scenario, run_index, args.repeat)
            print(" ".join(command))
            if args.dry_run:
                continue
            completed = subprocess.run(
                command,
                cwd = Path(__file__).resolve().parents[1],
                env = build_environment(args, scenario, output_path),
                timeout = args.timeout,
                check = False
            )
            if completed.returncode != 0:
                exit_code = completed.returncode
    if not args.dry_run:
        write_summary(args.output_dir, scenarios, args.repeat)
    return exit_code


if __name__ == "__main__":
    raise SystemExit(main())
