# Copyright (c) 2019 Ultimaker B.V.
# Cura is released under the terms of the LGPLv3 or higher.

from typing import List

from UM.Mesh.MeshData import MeshData
from cura.Native import _cura_native_core
from cura.LayerPolygon import LayerPolygon


class Layer:
    def __init__(self, layer_id: int) -> None:
        _cura_native_core.layer_initialize(self, layer_id)

    @property
    def height(self):
        return _cura_native_core.layer_get_height(self)

    @property
    def thickness(self):
        return _cura_native_core.layer_get_thickness(self)

    @property
    def polygons(self) -> List[LayerPolygon]:
        return _cura_native_core.layer_get_polygons(self)

    @property
    def elementCount(self):
        return _cura_native_core.layer_get_element_count(self)

    def setHeight(self, height: float) -> None:
        _cura_native_core.layer_set_height(self, height)

    def setThickness(self, thickness: float) -> None:
        _cura_native_core.layer_set_thickness(self, thickness)

    def lineMeshVertexCount(self) -> int:
        return _cura_native_core.layer_line_mesh_vertex_count(self)

    def lineMeshElementCount(self) -> int:
        return _cura_native_core.layer_line_mesh_element_count(self)

    def build(self, vertex_offset, index_offset, vertices, colors, line_dimensions, feedrates, extruders, line_types, indices):
        return _cura_native_core.layer_build(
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

    def createMesh(self) -> MeshData:
        return _cura_native_core.layer_create_mesh(self)

    def createJumps(self) -> MeshData:
        return _cura_native_core.layer_create_jumps(self)

    def createMeshOrJumps(self, make_mesh: bool) -> MeshData:
        return _cura_native_core.build_preview_layer_mesh_or_jumps(self, make_mesh)

    def _createMeshOrJumpsPython(self, make_mesh: bool) -> MeshData:
        return _cura_native_core.layer_create_mesh_or_jumps_compat(self, make_mesh)
