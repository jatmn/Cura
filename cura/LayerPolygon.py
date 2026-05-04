# Copyright (c) 2019 Ultimaker B.V.
# Cura is released under the terms of the LGPLv3 or higher.
import numpy

from typing import Optional, cast

from UM.Qt.Bindings.Theme import Theme
from UM.Qt.QtApplication import QtApplication
from cura.Native import _cura_native_core


class LayerPolygon:
    NoneType = 0
    Inset0Type = 1
    InsetXType = 2
    SkinType = 3
    SupportType = 4
    SkirtType = 5
    InfillType = 6
    SupportInfillType = 7
    MoveUnretractedType = 8
    MoveRetractedType = 9
    SupportInterfaceType = 10
    PrimeTowerType = 11
    MoveWhileRetractingType = 12
    MoveWhileUnretractingType = 13
    StationaryRetractUnretract = 14
    __number_of_types = 15

    __jump_map = numpy.logical_or(numpy.logical_or(numpy.logical_or(
                                                   numpy.arange(__number_of_types) == NoneType,
                                                   numpy.arange(__number_of_types) == MoveUnretractedType),
                                                   numpy.logical_or(
                                                   numpy.arange(__number_of_types) == MoveRetractedType,
                                                   numpy.arange(__number_of_types) == MoveWhileRetractingType)),
                                                   numpy.arange(__number_of_types) == MoveWhileUnretractingType)

    def __init__(self, extruder: int, line_types: numpy.ndarray, data: numpy.ndarray,
                 line_widths: numpy.ndarray, line_thicknesses: numpy.ndarray, line_feedrates: numpy.ndarray) -> None:
        """LayerPolygon, used in ProcessSlicedLayersJob

        :param extruder: The position of the extruder
        :param line_types: array with line_types
        :param data: new_points
        :param line_widths: array with line widths
        :param line_thicknesses: array with type as index and thickness as value
        :param line_feedrates: array with line feedrates
        """

        self._extruder = extruder
        self._types = line_types
        self._data = data
        self._line_widths = line_widths
        self._line_thicknesses = line_thicknesses
        self._line_feedrates = line_feedrates

        _cura_native_core.layer_polygon_initialize(self)

    def buildCache(self) -> None:
        _cura_native_core.layer_polygon_build_cache(self)

    def _buildCachePython(self) -> None:
        # For the line mesh we do not draw Infill or Jumps. Therefore those lines are filtered out.
        self._build_cache_line_mesh_mask = numpy.ones(self._jump_mask.shape, dtype = bool)
        self._index_begin = 0
        self._index_end = cast(int, numpy.sum(self._build_cache_line_mesh_mask))

        self._build_cache_needed_points = numpy.ones((len(self._types), 2), dtype = bool)
        # Only if the type of line segment changes do we need to add an extra vertex to change colors
        self._build_cache_needed_points[1:, 0][:, numpy.newaxis] = self._types[1:] != self._types[:-1]
        # Mark points as unneeded if they are of types we don't want in the line mesh according to the calculated mask
        numpy.logical_and(self._build_cache_needed_points, self._build_cache_line_mesh_mask, self._build_cache_needed_points)

        self._vertex_begin = 0
        self._vertex_end = cast(int, numpy.sum(self._build_cache_needed_points))

    def build(self, vertex_offset: int, index_offset: int, vertices: numpy.ndarray,
              colors: numpy.ndarray, line_dimensions: numpy.ndarray, feedrates: numpy.ndarray,
              extruders: numpy.ndarray, line_types: numpy.ndarray, indices: numpy.ndarray) -> None:
        """Set all the arrays provided by the function caller, representing the LayerPolygon

        The arrays are either by vertex or by indices.

        :param vertex_offset: determines where to start and end filling the arrays
        :param index_offset: determines where to start and end filling the arrays
        :param vertices: vertex numpy array to be filled
        :param colors: vertex numpy array to be filled
        :param line_dimensions: vertex numpy array to be filled
        :param feedrates: vertex numpy array to be filled
        :param extruders: vertex numpy array to be filled
        :param line_types: vertex numpy array to be filled
        :param indices: index numpy array to be filled
        """

        _cura_native_core.layer_polygon_build(
            self,
            vertex_offset,
            index_offset,
            vertices,
            colors,
            line_dimensions,
            feedrates,
            extruders,
            line_types,
            indices,
        )

    def getColors(self):
        return _cura_native_core.layer_polygon_get_colors(self)

    def mapLineTypeToColor(self, line_types: numpy.ndarray) -> numpy.ndarray:
        return _cura_native_core.layer_polygon_map_line_type_to_color(self, line_types)

    def isInfillOrSkinType(self, line_types: numpy.ndarray) -> numpy.ndarray:
        return _cura_native_core.layer_polygon_is_infill_or_skin_type(self, line_types)

    def lineMeshVertexCount(self) -> int:
        return _cura_native_core.layer_polygon_line_mesh_vertex_count(self)

    def lineMeshElementCount(self) -> int:
        return _cura_native_core.layer_polygon_line_mesh_element_count(self)

    @property
    def extruder(self):
        return _cura_native_core.layer_polygon_get_extruder(self)

    @property
    def types(self):
        return _cura_native_core.layer_polygon_get_types(self)

    @property
    def lineLengths(self):
        return _cura_native_core.layer_polygon_line_lengths(self)

    @property
    def data(self):
        return _cura_native_core.layer_polygon_get_data(self)

    @property
    def elementCount(self):
        return _cura_native_core.layer_polygon_get_element_count(self)

    @property
    def lineWidths(self):
        return _cura_native_core.layer_polygon_get_line_widths(self)

    @property
    def lineThicknesses(self):
        return _cura_native_core.layer_polygon_get_line_thicknesses(self)

    @property
    def lineFeedrates(self):
        return _cura_native_core.layer_polygon_get_line_feedrates(self)

    @property
    def jumpMask(self):
        return _cura_native_core.layer_polygon_get_jump_mask(self)

    @property
    def meshLineCount(self):
        return _cura_native_core.layer_polygon_get_mesh_line_count(self)

    @property
    def jumpCount(self):
        return _cura_native_core.layer_polygon_get_jump_count(self)

    def getNormals(self) -> numpy.ndarray:
        return _cura_native_core.layer_polygon_get_normals(self)

    __color_map = None  # type: numpy.ndarray

    @classmethod
    def getColorMap(cls) -> numpy.ndarray:
        """Gets the instance of the VersionUpgradeManager, or creates one."""

        if cls.__color_map is None:
            theme = cast(Theme, QtApplication.getInstance().getTheme())
            cls.__color_map = numpy.array([
                theme.getColor("layerview_none").getRgbF(),  # NoneType
                theme.getColor("layerview_inset_0").getRgbF(),  # Inset0Type
                theme.getColor("layerview_inset_x").getRgbF(),  # InsetXType
                theme.getColor("layerview_skin").getRgbF(),  # SkinType
                theme.getColor("layerview_support").getRgbF(),  # SupportType
                theme.getColor("layerview_skirt").getRgbF(),  # SkirtType
                theme.getColor("layerview_infill").getRgbF(),  # InfillType
                theme.getColor("layerview_support_infill").getRgbF(),  # SupportInfillType
                theme.getColor("layerview_move_combing").getRgbF(),  # MoveUnretractedType
                theme.getColor("layerview_move_retraction").getRgbF(),  # MoveRetractedType
                theme.getColor("layerview_support_interface").getRgbF(),   # SupportInterfaceType
                theme.getColor("layerview_prime_tower").getRgbF(),   # PrimeTowerType
                theme.getColor("layerview_move_while_retracting").getRgbF(),  # MoveWhileRetracting
                theme.getColor("layerview_move_while_unretracting").getRgbF(),  # MoveWhileUnretracting
                theme.getColor("layerview_move_retraction").getRgbF(),  # StationaryRetractUnretract
            ], dtype = numpy.float32)

        return cls.__color_map
