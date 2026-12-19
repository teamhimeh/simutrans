#!/usr/bin/env python3
"""Observe a moving convoy selected via Follow, or recheck a saved observation.

Run at normal speed without camera input. Road vehicles should remain locked
to the same screen pixel, including through stops and turns. Trains can change
their leading car at terminals and retain the original camera motion checks.
"""
import argparse
import json
import math
import statistics
import time
from pathlib import Path

from validate_transport import run


def distance(a, b):
    return math.sqrt(sum((a[k] - b[k]) ** 2 for k in ('x', 'y', 'z')))


def observe(port, seconds):
    samples = []
    start = time.monotonic()
    while time.monotonic() - start < seconds:
        data = json.loads(run(port, r'return "{\"camera\":"+gui.camera3d_state()+",\"vehicles\":"+gui.transport3d_state()+"}";'))
        camera = data['camera']
        vehicle = next((v for v in data['vehicles'] if v['id'] == camera['follow_id']), None)
        if vehicle is None:
            raise AssertionError('Follow was released or the vehicle disappeared')
        samples.append({'elapsed': time.monotonic() - start, 'camera': camera, 'vehicle': vehicle})
        time.sleep(.04)
    return samples


def road_tracking(samples):
    # Projection truncates both coordinates independently. A one-pixel change
    # on each axis is possible even if the target never leaves the centre.
    vehicles = [s['vehicle'] for s in samples]
    axes = ('screen_x', 'screen_y')
    spans = [max(v[k] for v in vehicles) - min(v[k] for v in vehicles) for k in axes]
    jumps = {'straight': 0, 'turn': 0, 'stationary': 0}
    counts = dict.fromkeys(jumps, 0)
    reversals = backwards = 0
    previous = None
    for a, b in zip(vehicles, vehicles[1:]):
        straight = a['direction'] == b['direction'] and b['direction'] in (1, 2, 4, 8)
        motion = 'stationary' if distance(a, b) == 0 else 'straight' if straight else 'turn'
        counts[motion] += 1
        dx, dy = (b[k] - a[k] for k in axes)
        jump = max(abs(dx), abs(dy))
        jumps[motion] = max(jumps[motion], jump)
        # A bus that advances in steps while its camera glides will appear
        # to move backwards between updates, even on a straight road.
        if not straight:
            previous = None
            continue
        advance = (b['x'] - a['x']) * b['heading_x'] + (b['z'] - a['z']) * b['heading_z']
        backwards += advance < -.001
        if jump > 1:
            if previous and dx * previous[0] + dy * previous[1] < 0:
                reversals += 1
            previous = (dx, dy)
    return {'span_x_px': spans[0], 'span_y_px': spans[1],
            'max_screen_jump_px': max(jumps.values()), 'max_jump_by_motion_px': jumps,
            'intervals_by_motion': counts, 'straight_screen_reversals': reversals,
            'straight_world_backsteps': backwards}


def validate(samples):
    if len(samples) < 2:
        raise ValueError('Need at least two observations')
    first = samples[0]['camera']
    errors = set()
    changes = max_step = travel = 0
    intervals = []
    tiles = set()
    for a, b in zip(samples, samples[1:]):
        c, v = b['camera'], b['vehicle']
        dt = b['elapsed'] - a['elapsed']
        intervals.append(dt * 1000)
        step = distance(a['camera'], c)
        max_step = max(max_step, step)
        changes += step > .0005
        travel += distance(a['vehicle'], v)
        tiles.add((v['tile_x'], v['tile_y']))
        if c['follow_id'] != first['follow_id']:
            errors.add('Followed convoy changed')
        if abs(c['yaw'] - first['yaw']) > .001 or abs(c['pitch'] - first['pitch']) > .001:
            errors.add('Heading changed without input')
        if distance(c, v) > 4:
            errors.add('Camera too far from vehicle')
        if step > .7 and dt < .5:
            errors.add('Tile-sized camera jump')
    if changes < 10 or len(tiles) < 3:
        errors.add('Insufficient continuous vehicle movement observed')
    intervals.sort()
    result = {'samples_count': len(samples), 'camera_changes': changes,
              'sample_interval_ms': {'min': round(intervals[0], 2),
                                     'median': round(statistics.median(intervals), 2),
                                     'p95': round(intervals[math.ceil(.95 * len(intervals)) - 1], 2),
                                     'max': round(intervals[-1], 2)},
              'max_camera_step': max_step, 'vehicle_travel_tiles': travel,
              'distinct_tiles': len(tiles)}
    if samples[0]['vehicle']['waytype'] == 1:
        if any(abs(s['camera']['follow_distance'] - first['follow_distance']) > .001 for s in samples):
            errors.add('Follow distance changed without input')
        tracking = road_tracking(samples)
        result['road_tracking'] = tracking
        # Check the full span as well as adjacent deltas, to catch slow drift.
        if max(tracking['span_x_px'], tracking['span_y_px']) > 1:
            errors.add('Road vehicle moved more than one pixel relative to its camera')
        if tracking['straight_world_backsteps']:
            errors.add('Road vehicle reversed along a straight run without changing direction')
    return {'passed': not errors, 'errors': sorted(errors), **result, 'samples': samples}


def main():
    p = argparse.ArgumentParser(description=__doc__)
    source = p.add_mutually_exclusive_group(required=True)
    source.add_argument('--port', type=int)
    source.add_argument('--input', type=Path, help='Replay a JSON log without connecting to a game')
    p.add_argument('--seconds', type=float, default=30)
    p.add_argument('--output', type=Path, help='Live default: artifacts/follow-observations.json')
    args = p.parse_args()
    if args.input:
        samples = json.loads(args.input.read_text())['samples']
    else:
        samples = observe(args.port, args.seconds)
        args.output = args.output or Path('artifacts/follow-observations.json')
    result = validate(samples)
    if args.output:
        args.output.parent.mkdir(parents=True, exist_ok=True)
        args.output.write_text(json.dumps(result, indent=2))
    print(json.dumps({k: v for k, v in result.items() if k != 'samples'}, indent=2))
    return not result['passed']


if __name__ == '__main__':
    raise SystemExit(main())
