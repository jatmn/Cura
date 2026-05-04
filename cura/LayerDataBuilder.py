# Copyright (c) 2015 Ultimaker B.V.
# Cura is released under the terms of the LGPLv3 or higher.

from .Layer import Layer
from UM.Mesh.MeshBuilder import MeshBuilder
from cura import PerformanceProfiler
from cura.Native import _cura_native_core

from typing import Dict, Optional


class LayerDataBuilder(MeshBuilder):
    """Builder class for constructing a :py:class:`cura.LayerData.LayerData` object"""

    def __init__(self) -> None:
        super().__init__()
        self._layers = {}  # type: Dict[int, Layer]
        self._element_counts = {}  # type: Dict[int, int]

    def addLayer(self, layer: int) -> None:
        _cura_native_core.layer_data_builder_add_layer(self, layer)

    def getLayer(self, layer: int) -> Optional[Layer]:
        return _cura_native_core.layer_data_builder_get_layer(self, layer)

    def getLayers(self) -> Dict[int, Layer]:
        return _cura_native_core.layer_data_builder_get_layers(self)

    def getElementCounts(self) -> Dict[int, int]:
        return _cura_native_core.layer_data_builder_get_element_counts(self)

    def setLayerHeight(self, layer: int, height: float) -> None:
        _cura_native_core.layer_data_builder_set_layer_height(self, layer, height)

    def setLayerThickness(self, layer: int, thickness: float) -> None:
        _cura_native_core.layer_data_builder_set_layer_thickness(self, layer, thickness)

    def build(self, material_color_map, line_type_brightness = 1.0):
        """Return the layer data as :py:class:`cura.LayerData.LayerData`.

        :param material_color_map: [r, g, b, a] for each extruder row.
        :param line_type_brightness: compatibility layer view uses line type brightness of 0.5
        """

        with PerformanceProfiler.measure("preview.layer_data_builder.build", layer_count = len(self._layers)):
            return _cura_native_core.build_layer_data(self, material_color_map, line_type_brightness)

    def _buildMeasured(self, material_color_map, line_type_brightness = 1.0):
        return _cura_native_core.build_layer_data(self, material_color_map, line_type_brightness)
