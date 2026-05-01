import numpy

from cura.Native.convex_hull import native_helper_available, project_unique_rounded_xz


def _same_rows(left, right):
    if left.shape != right.shape or left.dtype != right.dtype:
        return False
    left_view = numpy.ascontiguousarray(left).view(numpy.dtype((numpy.void, left.dtype.itemsize * left.shape[1]))).reshape(-1)
    right_view = numpy.ascontiguousarray(right).view(numpy.dtype((numpy.void, right.dtype.itemsize * right.shape[1]))).reshape(-1)
    return set(left_view.tolist()) == set(right_view.tolist())


def test_project_unique_rounded_xz_matches_python_oracle_float32():
    vertices = numpy.array([
        [1.04, 99.0, 2.04],
        [1.05, 88.0, 2.05],
        [3.14, 77.0, -4.24],
        [1.04, 66.0, 2.04],
        [3.16, 55.0, -4.26],
    ], dtype = numpy.float32)

    expected = numpy.array([[1.0, 2.0], [3.1, -4.2], [3.2, -4.3]], dtype = numpy.float32)

    assert _same_rows(project_unique_rounded_xz(vertices), expected)
    assert project_unique_rounded_xz(vertices).dtype == numpy.float32


def test_project_unique_rounded_xz_matches_python_oracle_float64():
    vertices = numpy.array([
        [10.01, 1.0, 20.01],
        [10.02, 2.0, 20.02],
        [-5.55, 3.0, 0.44],
        [-5.54, 4.0, 0.45],
    ], dtype = numpy.float64)

    expected = numpy.array([[10.0, 20.0], [-5.6, 0.4], [-5.5, 0.4]], dtype = numpy.float64)

    assert _same_rows(project_unique_rounded_xz(vertices), expected)
    assert project_unique_rounded_xz(vertices).dtype == numpy.float64


def test_project_unique_rounded_xz_returns_new_array_without_mutating_input():
    vertices = numpy.array([[1.23, 2.0, 3.45], [1.23, 2.0, 3.45]], dtype = numpy.float32)
    original = vertices.copy()

    result = project_unique_rounded_xz(vertices)

    assert numpy.array_equal(vertices, original)
    assert not numpy.shares_memory(vertices, result)


def test_native_helper_availability_is_boolean():
    assert native_helper_available() in {True, False}
