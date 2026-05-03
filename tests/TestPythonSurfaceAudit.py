from pathlib import Path

from cura.PythonSurfaceAudit import COMPLETED_NATIVE_SURFACES, PRODUCTION_PYTHON_SURFACES


REPO_ROOT = Path(__file__).resolve().parents[1]


def test_production_python_surfaces_are_classified_with_native_migration_tasks():
    assert PRODUCTION_PYTHON_SURFACES

    for surface in PRODUCTION_PYTHON_SURFACES.values():
        assert (REPO_ROOT / surface.path).exists(), surface.path
        assert surface.classification in {"marketplace_translation", "third_party_plugin_translation", "migration_candidate", "native_facade"}
        assert surface.owner
        assert surface.python_work
        assert surface.completion_gate
        if surface.classification == "migration_candidate":
            assert surface.native_task.startswith("native.")
        else:
            assert surface.native_task == ""


def test_non_plugin_algorithmic_python_surfaces_remain_migration_candidates():
    for surface in PRODUCTION_PYTHON_SURFACES.values():
        performs_algorithmic_work = any(
            keyword in " ".join(surface.python_work)
            for keyword in ("payload", "cache", "loading", "filtering", "indexing", "scheduling", "scene", "settings")
        )
        if performs_algorithmic_work and surface.classification not in {"marketplace_translation", "native_facade"}:
            assert surface.classification == "migration_candidate"
            assert surface.native_task


def test_container_tree_remains_migration_candidate_until_quality_changes_groups_are_native():
    surface = PRODUCTION_PYTHON_SURFACES["container_tree"]

    assert surface.classification == "migration_candidate"
    assert surface.native_task == "native.container_tree"
    assert "QualityChangesGroup QObject bridge" in surface.python_work


def test_container_tree_is_not_listed_as_completed_native_work_while_bridge_remains():
    assert "container_tree_runtime" not in COMPLETED_NATIVE_SURFACES


def test_completed_native_surfaces_do_not_reintroduce_python_fallback_names():
    forbidden = ("project_unique_rounded_xz_python", "CURA_CONVEX_HULL_DISABLE_NATIVE")

    for paths in COMPLETED_NATIVE_SURFACES.values():
        for path in paths:
            content = (REPO_ROOT / path).read_text(encoding = "utf-8")
            for token in forbidden:
                assert token not in content
