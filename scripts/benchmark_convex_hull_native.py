#!/usr/bin/env python3
import argparse
import json
import sys
import time
from pathlib import Path
from typing import Any, Callable, Dict

import numpy

REPO_ROOT = Path(__file__).resolve().parents[1]
if str(REPO_ROOT) not in sys.path:
    sys.path.insert(0, str(REPO_ROOT))

from cura.Native.convex_hull import native_helper_available, project_unique_rounded_xz


def _project_unique_rounded_xz_reference(vertices: numpy.ndarray) -> numpy.ndarray:
    rounded_vertices = numpy.round(vertices, 1)
    projected_vertices = rounded_vertices[:, [0, 2]]
    vertex_byte_view = numpy.ascontiguousarray(projected_vertices).view(
        numpy.dtype((numpy.void, projected_vertices.dtype.itemsize * projected_vertices.shape[1]))
    )
    _, unique_indices = numpy.unique(vertex_byte_view, return_index = True)
    return projected_vertices[unique_indices]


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
    parser = argparse.ArgumentParser(description = "Benchmark the convex-hull native core boundary.")
    parser.add_argument("--rows", type = int, action = "append",
                        help = "Dataset size to benchmark. May be passed multiple times.")
    parser.add_argument("--repeat", type = int, default = 25)
    parser.add_argument("--output", type = Path, default = Path("build") / "performance-native" / "convex-hull-helper.json")
    args = parser.parse_args()

    row_counts = args.rows or [5000, 50000, 200000]
    datasets = []
    for rows in row_counts:
        rng = numpy.random.default_rng(42 + rows)
        vertices = rng.normal(0, 100, size = (rows, 3)).astype(numpy.float32)
        vertices[rows // 2:] = vertices[:rows // 2]

        python_result = _project_unique_rounded_xz_reference(vertices)
        native_result = project_unique_rounded_xz(vertices)
        if not _same_rows(python_result, native_result):
            raise AssertionError(f"native helper output does not match benchmark reference for {rows} rows")

        python_stats = _time_call(_project_unique_rounded_xz_reference, vertices, args.repeat)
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
        "datasets": datasets
    }

    args.output.parent.mkdir(parents = True, exist_ok = True)
    args.output.write_text(json.dumps(report, indent = 2, sort_keys = True), encoding = "utf-8")
    print(json.dumps(report, indent = 2, sort_keys = True))
    return 0 if report["native_available"] and all(dataset["speedup"] > 1.0 for dataset in datasets) else 1


if __name__ == "__main__":
    raise SystemExit(main())
