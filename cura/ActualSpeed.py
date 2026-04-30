# Copyright (c) 2026 Ultimaker B.V.
# Cura is released under the terms of the LGPLv3 or higher.

import math
from typing import Dict, Optional

import numpy

from cura.LayerPolygon import LayerPolygon


DEFAULT_PRINT_ACCELERATION = 500.0
DEFAULT_TRAVEL_ACCELERATION = 5000.0
# Credit: this color-scheme concept follows OrcaSlicer/PrusaSlicer's
# "Actual Speed" preview. OrcaSlicer's integration came through Andrew Sun's
# libvgcode port from PrusaSlicer, whose libvgcode work credits Prusa Research,
# Enrico Turri, and Pavel Mikus. This module is a Cura-native estimate because
# Cura's layer preview data does not expose Orca/Prusa planner speed blocks.


def _setting_value(container, key: str, default: float) -> float:
    if container is None:
        return default
    try:
        value = container.getProperty(key, "value")
    except Exception:
        return default
    if value is None:
        return default
    try:
        return float(value)
    except (TypeError, ValueError):
        return default


def acceleration_by_line_type(container) -> Dict[int, float]:
    print_acceleration = _setting_value(container, "acceleration_print", DEFAULT_PRINT_ACCELERATION)
    travel_acceleration = _setting_value(container, "acceleration_travel", DEFAULT_TRAVEL_ACCELERATION)
    wall_acceleration = _setting_value(container, "acceleration_wall", print_acceleration)
    skin_acceleration = _setting_value(container, "acceleration_topbottom", print_acceleration)
    infill_acceleration = _setting_value(container, "acceleration_infill", print_acceleration)
    support_acceleration = _setting_value(container, "acceleration_support", print_acceleration)
    support_interface_acceleration = _setting_value(container, "acceleration_support_interface", support_acceleration)
    prime_tower_acceleration = _setting_value(container, "acceleration_prime_tower", print_acceleration)
    skirt_acceleration = _setting_value(container, "acceleration_skirt_brim", print_acceleration)

    return {
        LayerPolygon.Inset0Type: wall_acceleration,
        LayerPolygon.InsetXType: wall_acceleration,
        LayerPolygon.SkinType: skin_acceleration,
        LayerPolygon.InfillType: infill_acceleration,
        LayerPolygon.SupportType: support_acceleration,
        LayerPolygon.SupportInfillType: support_acceleration,
        LayerPolygon.SupportInterfaceType: support_interface_acceleration,
        LayerPolygon.PrimeTowerType: prime_tower_acceleration,
        LayerPolygon.SkirtType: skirt_acceleration,
        LayerPolygon.MoveUnretractedType: travel_acceleration,
        LayerPolygon.MoveRetractedType: travel_acceleration,
        LayerPolygon.MoveWhileRetractingType: travel_acceleration,
        LayerPolygon.MoveWhileUnretractingType: travel_acceleration,
    }


def commanded_speed_by_line_type(container) -> Dict[int, float]:
    default_speed = _setting_value(container, "speed_print", 0.0)
    wall_0_speed = max(
        _setting_value(container, "speed_wall_0", default_speed),
        _setting_value(container, "speed_wall_0_roofing", default_speed),
        _setting_value(container, "speed_wall_0_flooring", default_speed),
    )
    wall_x_speed = max(
        _setting_value(container, "speed_wall_x", default_speed),
        _setting_value(container, "speed_wall_x_roofing", default_speed),
        _setting_value(container, "speed_wall_x_flooring", default_speed),
        _setting_value(container, "speed_wall", default_speed),
    )
    skin_speed = max(
        _setting_value(container, "speed_topbottom", default_speed),
        _setting_value(container, "speed_roofing", default_speed),
        _setting_value(container, "speed_flooring", default_speed),
    )
    infill_speed = max(
        _setting_value(container, "speed_infill", default_speed),
        default_speed,
    )
    support_speed = max(
        _setting_value(container, "speed_support", default_speed),
        _setting_value(container, "speed_support_bottom", default_speed),
        _setting_value(container, "speed_support_roof", default_speed),
    )
    support_infill_speed = max(
        _setting_value(container, "speed_support_infill", support_speed),
        support_speed,
    )
    support_interface_speed = max(
        _setting_value(container, "speed_support_interface", support_speed),
        _setting_value(container, "speed_support_roof", support_speed),
        _setting_value(container, "speed_support_bottom", support_speed),
    )
    skirt_speed = _setting_value(container, "speed_skirt_brim", default_speed)
    prime_tower_speed = _setting_value(container, "speed_prime_tower", default_speed)
    travel_speed = max(
        _setting_value(container, "speed_travel", default_speed),
        _setting_value(container, "speed_travel_layer_0", default_speed),
    )

    return {
        LayerPolygon.Inset0Type: wall_0_speed,
        LayerPolygon.InsetXType: wall_x_speed,
        LayerPolygon.SkinType: skin_speed,
        LayerPolygon.InfillType: infill_speed,
        LayerPolygon.SupportType: support_speed,
        LayerPolygon.SupportInfillType: support_infill_speed,
        LayerPolygon.SupportInterfaceType: support_interface_speed,
        LayerPolygon.PrimeTowerType: prime_tower_speed,
        LayerPolygon.SkirtType: skirt_speed,
        LayerPolygon.MoveUnretractedType: travel_speed,
        LayerPolygon.MoveRetractedType: travel_speed,
        LayerPolygon.MoveWhileRetractingType: travel_speed,
        LayerPolygon.MoveWhileUnretractingType: travel_speed,
    }


def estimate_actual_feedrates(
    points: numpy.ndarray,
    line_feedrates: numpy.ndarray,
    line_types: numpy.ndarray,
    accelerations: Optional[Dict[int, float]] = None,
) -> numpy.ndarray:
    """Estimate effective per-segment speeds from commanded speed and acceleration.

    OrcaSlicer's Actual Speed preview uses planner-generated speed transitions. Cura's
    layer data does not expose planner blocks, so this computes a conservative
    trapezoid/triangle average speed per segment using Cura acceleration settings.
    """

    actual_feedrates = numpy.empty(line_feedrates.shape, numpy.float32)
    if line_feedrates.size == 0:
        return actual_feedrates

    default_acceleration = DEFAULT_PRINT_ACCELERATION
    if accelerations:
        default_acceleration = accelerations.get(LayerPolygon.Inset0Type, DEFAULT_PRINT_ACCELERATION)

    distances = numpy.linalg.norm(points[1:] - points[:-1], axis=1)
    flat_feedrates = line_feedrates.reshape((-1,))
    flat_types = line_types.reshape((-1,))
    flat_actual_feedrates = actual_feedrates.reshape((-1,))

    for index, feedrate in enumerate(flat_feedrates):
        distance = float(distances[index])
        target_speed = max(float(feedrate), 0.0)
        line_type = int(flat_types[index])
        acceleration = max(float(accelerations.get(line_type, default_acceleration) if accelerations else default_acceleration), 0.001)

        if distance <= 0.0 or target_speed <= 0.0:
            flat_actual_feedrates[index] = target_speed
            continue

        acceleration_distance = (target_speed * target_speed) / acceleration
        if distance <= acceleration_distance:
            peak_speed = math.sqrt(distance * acceleration)
            duration = 2.0 * peak_speed / acceleration
        else:
            duration = (2.0 * target_speed / acceleration) + ((distance - acceleration_distance) / target_speed)

        flat_actual_feedrates[index] = target_speed if duration <= 0.0 else min(target_speed, distance / duration)

    return actual_feedrates


def actual_feedrates_from_speed_profile(
    points: numpy.ndarray,
    line_feedrates: numpy.ndarray,
    actual_entry_feedrates: numpy.ndarray,
    actual_cruise_feedrates: numpy.ndarray,
    actual_exit_feedrates: numpy.ndarray,
    actual_speed_profile_valid: numpy.ndarray,
) -> Optional[numpy.ndarray]:
    """Return per-segment planner actual speeds without changing preview geometry."""

    segment_count = max(len(points) - 1, 0)
    if segment_count == 0:
        return None

    if not _array_has_length(actual_speed_profile_valid, segment_count):
        return None

    valid = _expand_array(actual_speed_profile_valid.reshape((-1,)), segment_count).astype(numpy.uint8)
    if not valid.any():
        return None

    entry = _expand_array(actual_entry_feedrates.reshape((-1,)), segment_count)
    cruise = _expand_array(actual_cruise_feedrates.reshape((-1,)), segment_count)
    exit_feedrate = _expand_array(actual_exit_feedrates.reshape((-1,)), segment_count)
    commanded = _expand_array(line_feedrates.reshape((-1,)), segment_count)

    actual_feedrates = numpy.empty((segment_count, 1), numpy.float32)

    for index in range(segment_count):
        if valid[index]:
            actual_feedrates[index, 0] = max(float(entry[index]), float(cruise[index]), float(exit_feedrate[index]))
        else:
            actual_feedrates[index, 0] = float(commanded[index])

    return actual_feedrates


def _array_has_length(values: numpy.ndarray, segment_count: int) -> bool:
    return values.size == 1 or values.size == segment_count


def _expand_array(values: numpy.ndarray, segment_count: int) -> numpy.ndarray:
    if values.size == segment_count:
        return values
    if values.size == 1:
        return numpy.repeat(values, segment_count)
    raise ValueError("Actual speed profile array length does not match path segment count")
