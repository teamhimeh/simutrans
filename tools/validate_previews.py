#!/usr/bin/env python3
"""Exercise 3D information previews in a dedicated running transport-lab profile.

Uses real GUI clicks and right-drags. Pauses the game and closes open dialogs;
run only on a disposable test profile. Writes native GPU screenshots for review.
"""
import argparse
import json
import time
from pathlib import Path
from mcp_client import connect, send, read_responses, save_capture
from validate_transport import run


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--port', type=int, default=19484)
    parser.add_argument('--output', type=Path, default=Path('artifacts/preview-validation'))
    args = parser.parse_args()
    args.output.mkdir(parents=True, exist_ok=True)
    results = []

    def call(code):
        return run(args.port, code)

    def state():
        return json.loads(call('return gui.camera3d_state();'))

    def capture(name):
        with connect(['::1', '127.0.0.1'], args.port, 10) as sock:
            send(sock, {'jsonrpc': '2.0', 'id': 1, 'method': 'tools/call',
                        'params': {'name': 'capture_screen', 'arguments': {}}})
            response = read_responses(sock, {1}, 10)[1]
        save_capture(response, args.output / f'{name}.png')

    def camera(x, y, z, pitch=-38):
        call(f'gui.close_all_windows(); gui.camera3d({x},{y},{z},-90,{pitch});')
        time.sleep(.2)

    def check(name):
        time.sleep(.3)
        windows = int(call('return gui.get_windows().len();'))
        a = state()
        assert windows > 0 and a['preview_cache_entries'] > 0, (name, windows, a)
        time.sleep(.3)
        b = state()
        assert a['preview_renders'] == b['preview_renders'], (name, 'uncached redraw', a, b)
        capture(name)
        results.append({'name': name, 'windows': windows, 'render': b})
        print(f'PASS {name}: {windows} window(s), cached preview', flush=True)

    call('debug.pause(); gui.close_all_windows(); gui.click(80,16);')
    time.sleep(.2)
    for name, x, y in [('road',80,10),('rail',80,14),('monorail',80,26),
                       ('maglev',80,38),('narrowgauge',80,50),('tram',80,62),
                       ('runway',30,78),('canal',80,88),('powerline',55,68)]:
        camera(x,9,y+11)
        call(f'local p=gui.project3d(coord3d({x},{y},0)); gui.click(p.x,p.y);')
        check(name)

    # Opening a halt with a departure in either extra rail mode used to
    # dereference an optional symbol missing from the base pak64.
    for name,y in [('maglev-station',38),('narrowgauge-station',50)]:
        camera(29,5,y+4,-48)
        call(f'local p=gui.project3d(coord3d(29,{y},0)); gui.click(p.x,p.y);')
        check(name)

    # Real convoys, including the aircraft at its current physical altitude.
    convoys = json.loads(call('return gui.transport3d_state();'))
    for vehicle in convoys:
        camera(vehicle['x'],vehicle['y']+4,vehicle['z']+8,-26)
        v = next(v for v in json.loads(call('return gui.transport3d_state();')) if v['id']==vehicle['id'])
        call(f"gui.click({v['screen_x']},{v['screen_y']});")
        check(f"convoy-{v['id']}-waytype-{v['waytype']}")

    # Rotate the actual preview component through its mouse event path.
    bounds = json.loads(call(r'''
        local result="null";
        function scan(cs) { foreach(c in cs) {
            local b=c.screen_bounds;
            if(c.role=="unknown" && b.w==128 && b.h==96)
                result="{\"x\":"+b.x+",\"y\":"+b.y+",\"w\":"+b.w+",\"h\":"+b.h+"}";
            if("children" in c)scan(c.children);
        }}
        foreach(w in gui.get_windows())scan(gui.get_window_components(w.id));
        return result;
    '''))
    assert bounds, 'Object preview component missing'
    x,y=bounds['x']+35,bounds['y']+35
    before=state()
    call(f'gui.right_drag({x},{y},{x+45},{y+22});')
    time.sleep(.3)
    after=state()
    assert after['preview_renders']>before['preview_renders'], 'Rotation did not redraw preview'
    assert all(before[k]==after[k] for k in ('x','y','z','yaw','pitch')), 'Rotation moved world camera'
    capture('rotated-bus')
    results.append({'name':'rotation','camera_unchanged':True})
    (args.output/'results.json').write_text(json.dumps({'passed':True,'checks':results},indent=2))
    print('PASS: 9 infrastructure and 2 station previews, 10 convoys, cache reuse and independent rotation',flush=True)


if __name__ == '__main__':
    main()
