# Copyright (c) 2015 Ultimaker B.V.
# Cura is released under the terms of the LGPLv3 or higher.
from UM.Mesh.MeshData import MeshData
from cura.Native import _cura_native_core


class LayerData(MeshData):
    """Class to holds the layer mesh and information about the layers.

    Immutable, use :py:class:`cura.LayerDataBuilder.LayerDataBuilder` to create one of these.
    """

    def __init__(self, vertices = None, normals = None, indices = None, colors = None, uvs = None, file_name = None,
                 center_position = None, layers=None, element_counts=None, attributes=None):
        super().__init__(vertices=vertices, normals=normals, indices=indices, colors=colors, uvs=uvs,
                         file_name=file_name, center_position=center_position, attributes=attributes)
        self._layers = layers
        self._element_counts = element_counts

    def getLayer(self, layer):
        return _cura_native_core.layer_data_get_layer(self, layer)

    def getLayers(self):
        return _cura_native_core.layer_data_get_layers(self)

    def getElementCounts(self):
        return _cura_native_core.layer_data_get_element_counts(self)
