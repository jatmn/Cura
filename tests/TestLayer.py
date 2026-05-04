from cura.Layer import Layer
import numpy
from unittest.mock import MagicMock


def test_lineMeshVertexCount():
    layer = Layer(1)
    layer_polygon = MagicMock()
    layer_polygon.lineMeshVertexCount = MagicMock(return_value = 9001)
    layer.polygons.append(layer_polygon)
    assert layer.lineMeshVertexCount() == 9001


def test_lineMeshElementCount():
    layer = Layer(1)
    layer_polygon = MagicMock()
    layer_polygon.lineMeshElementCount = MagicMock(return_value = 9001)
    layer.polygons.append(layer_polygon)
    assert layer.lineMeshElementCount() == 9001


def test_getAndSet():
    layer = Layer(0)

    layer.setThickness(12)
    assert layer.thickness == 12

    layer.setHeight(0.1)
    assert layer.height == 0.1


def test_elementCount():
    layer = Layer(1)
    layer_polygon = type("Polygon", (), {})()
    layer_polygon.types = numpy.array([1, 1], dtype = numpy.int32)
    layer_polygon.data = numpy.array([
        [0.0, 0.0, 0.0],
        [1.0, 0.0, 0.0],
        [2.0, 0.0, 0.0],
    ], dtype = numpy.float32)
    layer_polygon.lineWidths = numpy.array([0.4, 0.4], dtype = numpy.float32)
    layer_polygon.lineThicknesses = numpy.array([0.2, 0.2], dtype = numpy.float32)
    layer_polygon.lineFeedrates = numpy.array([25.0, 25.0], dtype = numpy.float32)
    layer_polygon.extruder = 2
    layer_polygon._colors = numpy.array([
        [1.0, 0.0, 0.0, 1.0],
        [1.0, 0.0, 0.0, 1.0],
    ], dtype = numpy.float32)
    layer_polygon._build_cache_line_mesh_mask = None
    layer_polygon._build_cache_needed_points = None
    layer_polygon._vertex_begin = 0
    layer_polygon._vertex_end = 0
    layer_polygon._index_begin = 0
    layer_polygon._index_end = 0
    layer.polygons.append(layer_polygon)

    vertices = numpy.zeros((3, 3), dtype = numpy.float32)
    colors = numpy.zeros((3, 4), dtype = numpy.float32)
    line_dimensions = numpy.zeros((3, 2), dtype = numpy.float32)
    feedrates = numpy.zeros(3, dtype = numpy.float32)
    extruders = numpy.zeros(3, dtype = numpy.float32)
    line_types = numpy.zeros(3, dtype = numpy.float32)
    indices = numpy.zeros((2, 2), dtype = numpy.int32)

    assert layer.build(0, 0, vertices, colors, line_dimensions, feedrates, extruders, line_types, indices) == (3, 2)
    assert layer.elementCount == 4
    assert numpy.array_equal(vertices, numpy.array([
        [0.0, 0.0, 0.0],
        [1.0, 0.0, 0.0],
        [2.0, 0.0, 0.0],
    ], dtype = numpy.float32))
    assert numpy.array_equal(indices, numpy.array([[0, 1], [1, 2]], dtype = numpy.int32))
    assert numpy.array_equal(colors, numpy.array([
        [1.0, 0.0, 0.0, 1.0],
        [1.0, 0.0, 0.0, 1.0],
        [1.0, 0.0, 0.0, 1.0],
    ], dtype = numpy.float32))
    assert numpy.array_equal(line_dimensions, numpy.array([
        [0.4, 0.2],
        [0.4, 0.2],
        [0.4, 0.2],
    ], dtype = numpy.float32))
    assert numpy.array_equal(feedrates, numpy.array([25.0, 25.0, 25.0], dtype = numpy.float32))
    assert numpy.array_equal(extruders, numpy.array([2.0, 2.0, 2.0], dtype = numpy.float32))
    assert numpy.array_equal(line_types, numpy.array([1.0, 1.0, 1.0], dtype = numpy.float32))
