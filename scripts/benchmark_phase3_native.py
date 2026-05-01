#!/usr/bin/env python3
import argparse
import json
import os
import sys
import time
from pathlib import Path
from typing import Any, Callable, Dict

import numpy

REPO_ROOT = Path(__file__).resolve().parents[1]
if str(REPO_ROOT) not in sys.path:
    sys.path.insert(0, str(REPO_ROOT))

from cura.Native.convex_hull import native_helper_available, project_unique_rounded_xz, project_unique_rounded_xz_python


def _same_rows(left: numpy.ndarray, right: numpy.ndarray) -> bool:
    if left.shape != right.shape or left.dtype != right.dtype:
        return False
    left_view = numpy.ascontiguousarray(left).view(numpy.dtype((numpy.void, left.dtype.itemsize * left.shape[1])))
    right_view = numpy.ascontiguousarray(right).view(numpy.dtype((numpy.void, right.dtype.itemsize * right.shape[1])))
    return numpy.array_equal(numpy.sort(left_view, axis = 0), numpy.sort(right_view, axis = 0))


def _time_call(function: Callable[[numpy.ndarray], numpy.ndarray], vertices: numpy.ndarray, repeat: int) -> Dict[str, Any]:
    timings = []
    result = None
    for _ in range(repeat):
        start = time.perf_counter()
        result = function(vertices)
        timings.append((time.perf_counter() - start) * 1000)
    return {
        "mean_ms": sum(timings) / len(timings),
        "min_ms": min(timings),
        "max_ms": max(timings),
        "rows": int(result.shape[0]) if result is not None else 0
    }


def main() -> int:
    parser = argparse.ArgumentParser(description = "Benchmark the Phase 3 convex-hull native helper boundary.")
    parser.add_argument("--rows", type = int, action = "append",
                        help = "Dataset size to benchmark. May be passed multiple times.")
    parser.add_argument("--repeat", type = int, default = 25)
    parser.add_argument("--output", type = Path, default = Path("build") / "performance-phase3" / "convex-hull-helper.json")
    args = parser.parse_args()

    row_counts = args.rows or [5000, 50000, 200000]
    datasets = []
    for rows in row_counts:
        rng = numpy.random.default_rng(42 + rows)
        vertices = rng.normal(0, 100, size = (rows, 3)).astype(numpy.float32)
        vertices[rows // 2:] = vertices[:rows // 2]

        python_result = project_unique_rounded_xz_python(vertices)
        native_result = project_unique_rounded_xz(vertices)
        if not _same_rows(python_result, native_result):
            raise AssertionError(f"native helper output does not match Python fallback for {rows} rows")

        python_stats = _time_call(project_unique_rounded_xz_python, vertices, args.repeat)
        native_stats = _time_call(project_unique_rounded_xz, vertices, args.repeat)
        datasets.append({
            "rows": rows,
            "python": python_stats,
            "native": native_stats,
            "speedup": python_stats["mean_ms"] / native_stats["mean_ms"] if native_stats["mean_ms"] else 0
        })

    report = {
        "schema_version": 1,
        "helper": "project_unique_rounded_xz",
        "native_available": native_helper_available(),
        "repeat": args.repeat,
        "datasets": datasets,
        "disable_env": "CURA_PHASE3_DISABLE_NATIVE",
        "disable_env_value": os.environ.get("CURA_PHASE3_DISABLE_NATIVE", "")
    }

    args.output.parent.mkdir(parents = True, exist_ok = True)
    args.output.write_text(json.dumps(report, indent = 2, sort_keys = True), encoding = "utf-8")
    print(json.dumps(report, indent = 2, sort_keys = True))
    return 0 if report["native_available"] and all(dataset["speedup"] > 1.0 for dataset in datasets) else 1


if __name__ == "__main__":
    raise SystemExit(main())
