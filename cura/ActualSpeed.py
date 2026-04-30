# Copyright (c) 2026 Ultimaker B.V.
# Cura is released under the terms of the LGPLv3 or higher.

import math
from typing import Dict, Optional, Tuple

import numpy

from cura.LayerPolygon import LayerPolygon


DEFAULT_PRINT_ACCELERATION = 500.0
DEFAULT_TRAVEL_ACCELERATION = 5000.0
MAX_PLANNER_RAMP_SPLITS = 16
TARGET_PLANNER_RAMP_SPLIT_MM = 0.1
MIN_VISIBLE_ACTUAL_SPEED_RAMP_MM = 1.2
MIN_VISIBLE_SKIN_ACTUAL_SPEED_RAMP_MM = 2.4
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


def split_segments_by_actual_speed_profile(
    points: numpy.ndarray,
    line_types: numpy.ndarray,
    line_widths: numpy.ndarray,
    line_thicknesses: numpy.ndarray,
    line_feedrates: numpy.ndarray,
    actual_entry_feedrates: numpy.ndarray,
    actual_cruise_feedrates: numpy.ndarray,
    actual_exit_feedrates: numpy.ndarray,
    actual_accelerate_until: numpy.ndarray,
    actual_decelerate_after: numpy.ndarray,
    actual_speed_profile_valid: numpy.ndarray,
) -> Optional[Tuple[numpy.ndarray, numpy.ndarray, numpy.ndarray, numpy.ndarray, numpy.ndarray, numpy.ndarray]]:
    """Split segments at planner transition points and assign actual-speed vertex values."""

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
    accelerate_until = _expand_array(actual_accelerate_until.reshape((-1,)), segment_count)
    decelerate_after = _expand_array(actual_decelerate_after.reshape((-1,)), segment_count)

    flat_line_types = _expand_array(line_types.reshape((-1,)), segment_count)
    flat_line_widths = _expand_array(line_widths.reshape((-1,)), segment_count)
    flat_line_thicknesses = _expand_array(line_thicknesses.reshape((-1,)), segment_count)
    flat_line_feedrates = _expand_array(line_feedrates.reshape((-1,)), segment_count)

    split_points = [points[0]]
    split_line_types = []
    split_line_widths = []
    split_line_thicknesses = []
    split_line_feedrates = []
    split_actual_point_feedrates = []

    for index in range(segment_count):
        start = points[index]
        end = points[index + 1]
        length = float(numpy.linalg.norm(end - start))

        if valid[index] == 0 or length <= 0.0:
            transition_points = [(1.0, float(flat_line_feedrates[index]))]
            start_actual_feedrate = float(flat_line_feedrates[index])
        else:
            transition_points = []
            start_actual_feedrate = float(entry[index])
            accel_distance = _clamp_distance(float(accelerate_until[index]), length)
            decel_distance = _clamp_distance(float(decelerate_after[index]), length)
            if decel_distance < accel_distance:
                decel_distance = accel_distance
            visual_accel_distance, visual_decel_distance = _expand_visual_transition_distances(
                accel_distance,
                decel_distance,
                length,
                int(flat_line_types[index]),
                float(flat_line_widths[index]),
                float(entry[index]),
                float(cruise[index]),
                float(exit_feedrate[index]),
            )

            _append_speed_span(
                transition_points,
                0.0,
                visual_accel_distance,
                length,
                float(entry[index]),
                float(cruise[index]),
            )
            _append_speed_span(
                transition_points,
                visual_accel_distance,
                visual_decel_distance,
                length,
                float(cruise[index]),
                float(cruise[index]),
            )
            _append_speed_span(
                transition_points,
                visual_decel_distance,
                length,
                length,
                float(cruise[index]),
                float(exit_feedrate[index]),
            )

        if split_actual_point_feedrates:
            previous_terminal_speed = float(split_actual_point_feedrates[-1])
            if not math.isclose(previous_terminal_speed, start_actual_feedrate, rel_tol = 1e-5, abs_tol = 1e-5):
                split_points.append(start.astype(numpy.float32, copy = False))
                split_line_types.append(flat_line_types[index])
                split_line_widths.append(flat_line_widths[index])
                split_line_thicknesses.append(flat_line_thicknesses[index])
                split_line_feedrates.append(flat_line_feedrates[index])
                split_actual_point_feedrates.append(start_actual_feedrate)

        last_ratio = 0.0
        for ratio, actual_feedrate in transition_points:
            if ratio <= last_ratio:
                continue
            if not split_actual_point_feedrates:
                split_actual_point_feedrates.append(start_actual_feedrate)
            point = end if ratio >= 1.0 else start + ((end - start) * ratio)
            split_points.append(point.astype(numpy.float32, copy = False))
            split_line_types.append(flat_line_types[index])
            split_line_widths.append(flat_line_widths[index])
            split_line_thicknesses.append(flat_line_thicknesses[index])
            split_line_feedrates.append(flat_line_feedrates[index])
            split_actual_point_feedrates.append(actual_feedrate)
            last_ratio = ratio

    if len(split_points) <= 1:
        return None

    return (
        numpy.asarray(split_points, dtype = numpy.float32),
        numpy.asarray(split_line_types, dtype = line_types.dtype).reshape((-1, 1)),
        numpy.asarray(split_line_widths, dtype = numpy.float32).reshape((-1, 1)),
        numpy.asarray(split_line_thicknesses, dtype = numpy.float32).reshape((-1, 1)),
        numpy.asarray(split_line_feedrates, dtype = numpy.float32).reshape((-1, 1)),
        numpy.asarray(split_actual_point_feedrates, dtype = numpy.float32).reshape((-1, 1)),
    )


def _array_has_length(values: numpy.ndarray, segment_count: int) -> bool:
    return values.size == 1 or values.size == segment_count


def _expand_array(values: numpy.ndarray, segment_count: int) -> numpy.ndarray:
    if values.size == segment_count:
        return values
    if values.size == 1:
        return numpy.repeat(values, segment_count)
    raise ValueError("Actual speed profile array length does not match path segment count")


def _distance_to_ratio(distance: float, segment_length: float) -> float:
    if segment_length <= 0.0:
        return 1.0
    return max(0.0, min(1.0, distance / segment_length))


def _clamp_distance(distance: float, segment_length: float) -> float:
    return max(0.0, min(segment_length, distance))


def _expand_visual_transition_distances(
    accel_distance: float,
    decel_distance: float,
    segment_length: float,
    line_type: int,
    line_width: float,
    entry_speed: float,
    cruise_speed: float,
    exit_speed: float,
) -> Tuple[float, float]:
    if segment_length <= 0.0:
        return 0.0, 0.0

    minimum_ramp_length = MIN_VISIBLE_SKIN_ACTUAL_SPEED_RAMP_MM if line_type == LayerPolygon.SkinType else MIN_VISIBLE_ACTUAL_SPEED_RAMP_MM
    visual_ramp_length = max(minimum_ramp_length, (line_width * 4.0) if line_width > 0.0 else 0.0)
    accel_span = accel_distance
    decel_span = segment_length - decel_distance
    if abs(cruise_speed - entry_speed) > 1e-5:
        accel_span = max(accel_span, visual_ramp_length)
    if abs(cruise_speed - exit_speed) > 1e-5:
        decel_span = max(decel_span, visual_ramp_length)

    total_transition_span = accel_span + decel_span
    if total_transition_span > segment_length:
        scale = segment_length / total_transition_span
        accel_span *= scale
        decel_span *= scale

    return _clamp_distance(accel_span, segment_length), _clamp_distance(segment_length - decel_span, segment_length)


def _append_speed_span(
    transition_points,
    start_distance: float,
    end_distance: float,
    segment_length: float,
    start_speed: float,
    end_speed: float,
) -> None:
    span_length = end_distance - start_distance
    if span_length <= 0.0:
        return

    speed_delta = abs(end_speed - start_speed)
    if speed_delta <= 1e-5:
        sample_count = 1
    else:
        sample_count = max(1, min(MAX_PLANNER_RAMP_SPLITS, int(math.ceil(span_length / TARGET_PLANNER_RAMP_SPLIT_MM))))
    for sample_index in range(sample_count):
        sample_ratio = (sample_index + 1) / sample_count
        sample_end = start_distance + span_length * sample_ratio
        if speed_delta <= 1e-5:
            sample_end_speed = start_speed
        else:
            # Under constant acceleration, speed^2 varies linearly with distance.
            speed_squared = (start_speed * start_speed) + (((end_speed * end_speed) - (start_speed * start_speed)) * sample_ratio)
            sample_end_speed = math.sqrt(max(0.0, speed_squared))
        transition_points.append((_distance_to_ratio(sample_end, segment_length), sample_end_speed))
