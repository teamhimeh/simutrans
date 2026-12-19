#!/usr/bin/env python3
"""Observe native road traffic; never move a vehicle or change its route."""
import argparse
import json
import math
import time
from pathlib import Path

from mcp_client import connect, send, read_responses, save_capture
from validate_transport import run


def capture(port, path):
    with connect(['::1', '127.0.0.1'], port, 10) as sock:
        send(sock, {'jsonrpc': '2.0', 'id': 1, 'method': 'tools/call',
                    'params': {'name': 'capture_screen', 'arguments': {}}})
        save_capture(read_responses(sock, {1}, 10)[1], path)


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('--port', required=True, type=int)
    p.add_argument('--seconds', type=float, default=60)
    p.add_argument('--output', required=True, type=Path)
    a = p.parse_args()
    a.output.mkdir(parents=True, exist_ok=True)
    run(a.port, 'debug.set_game_speed(4); debug.unpause(); return true;')
    start = time.monotonic()
    samples, captures, errors = [], [], []
    directions, turn_directions, ids = set(), set(), set()
    max_error = 0
    while time.monotonic() - start < a.seconds:
        rows = json.loads(run(a.port, 'return gui.transport3d_state();'))
        samples.append({'seconds': round(time.monotonic() - start, 3), 'vehicles': rows})
        for v in rows:
            if v['waytype'] != 1:
                continue
            ids.add(v['id'])
            d = v['direction']
            if d in (1, 2, 4, 8):
                directions.add(d)
                dx, dz = {1: (0, -1), 2: (1, 0), 4: (0, 1), 8: (-1, 0)}[d]
                lateral = -(v['x'] - v['tile_x'] - .5) * dz + (v['z'] - v['tile_y'] - .5) * dx
                expected = .1 * (-1 if v['drive_left'] else 1)
                expected *= -1 if v['overtaking'] > 0 else 1.2 if v['overtaking'] < 0 else 1
                error = abs(lateral - expected)
                max_error = max(max_error, error)
                if error > .0002:
                    errors.append({'reason': 'wrong straight lane', 'vehicle': v, 'error': error})
            elif d in (3, 6, 9, 12):
                turn_directions.add(d)
                if abs(math.hypot(v['heading_x'], v['heading_z']) - 1) > .0001:
                    errors.append({'reason': 'invalid turn heading', 'vehicle': v})
                if min(abs(v['x'] - v['tile_x'] - .5), abs(v['z'] - v['tile_y'] - .5)) > .2002:
                    errors.append({'reason': 'turn left road surface', 'vehicle': v})
        # Capture an actual mid-turn, with the simulation paused for consistent
        # camera placement and GPU readback. No model pose is assigned here.
        if not captures and any(v['waytype'] == 1 and .2 < abs(v['heading_x']) < .95
                                and .2 < abs(v['heading_z']) < .95 for v in rows):
            frozen = json.loads(run(a.port, 'debug.pause(); return gui.transport3d_state();'))
            buses = [v for v in frozen if v['waytype'] == 1 and v['direction'] in (3, 6, 9, 12)]
            if buses:
                bus = buses[0]
                run(a.port, f'gui.close_all_windows(); gui.visual3d("photo",true); gui.camera3d({bus["tile_x"]+.5},{bus["y"]+2.3},{bus["tile_y"]+.5},-90,-90); return true;')
                time.sleep(.3)
                capture(a.port, a.output / 'turn.png')
                captures.append(bus)
            run(a.port, 'debug.unpause(); return true;')
        time.sleep(.15)
    run(a.port, 'debug.pause(); return true;')
    if directions != {1, 2, 4, 8}:
        errors.append({'reason': 'incomplete compass coverage', 'directions': sorted(directions)})
    if not turn_directions or not captures:
        errors.append({'reason': 'no mid-turn captured'})
    result = {'passed': not errors, 'vehicle_ids': sorted(ids), 'directions': sorted(directions),
              'turn_directions': sorted(turn_directions), 'max_lane_error': max_error,
              'errors': errors, 'captures': captures, 'samples': samples}
    (a.output / 'results.json').write_text(json.dumps(result, indent=2) + '\n')
    print(json.dumps({k: v for k, v in result.items() if k != 'samples'}, indent=2))
    return bool(errors)


if __name__ == '__main__':
    raise SystemExit(main())
