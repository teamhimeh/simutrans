#!/usr/bin/env python3
"""Inspect prepare_walls_test.nut through a dedicated native MCP game.

Requires Pillow/numpy for the optional --before GPU image comparison.
All construction uses the public player and original terraforming tools.
"""
import argparse
import json
import time
from pathlib import Path

from mcp_client import content_text
from validate_scenarios import Game

TERRAIN = r'''
local out="[",sep="";
for(local y=22;y<=44;y++)for(local x=20;x<=72;x++) {
    local t=square_x(x,y).get_ground_tile();
    out+=sep+"["+x+","+y+","+t.z+","+t.get_slope()+"]";sep=",";
}
return out+"]";
'''


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--port', type=int, required=True)
    parser.add_argument('--output', type=Path, required=True)
    parser.add_argument('--before', type=Path)
    args = parser.parse_args()
    args.output.mkdir(parents=True, exist_ok=True)
    game = Game(args.port)
    game.run('debug.pause();gui.close_all_windows();gui.visual3d("photo",true);return true;')
    terrain = json.loads(game.run(TERRAIN))
    tiles = {(x, y): (z, slope) for x, y, z, slope in terrain}
    assert tiles[24, 25] == (0, 12) and tiles[31, 25] == (0, 28)
    assert tiles[27, 25] == (1, 0) and tiles[25, 40] == (2, 0)
    assert tiles[36, 40] == (-1, 0)
    assert tiles[44, 34] == (0, 12) and tiles[44, 35] == (0, 28)
    captures = []

    def capture(name, x, y, z, yaw, pitch):
        game.run(f'gui.close_all_windows();gui.camera3d({x},{y},{z},{yaw},{pitch});return true;')
        time.sleep(.8)
        game.capture(args.output / (name + '.png'))
        state = json.loads(game.run('return gui.camera3d_state();'))
        assert state['active'] and state['triangles'] > 0
        captures.append({'name': name, 'camera': state})

    capture('after', 33, 4.7, 32, -132, -25)
    comparison = None
    if args.before:
        import numpy as np
        from PIL import Image
        before = np.array(Image.open(args.before).convert('RGB'))
        after = np.array(Image.open(args.output / 'after.png').convert('RGB'))
        assert before.shape == after.shape
        # The old gap exposes the framebuffer clear colour. Restrict the
        # comparison to the lower image so the real sky is never counted.
        region_before = before[before.shape[0] // 3:]
        region_after = after[after.shape[0] // 3:]
        colours, counts = np.unique(region_before.reshape(-1, 3), axis=0, return_counts=True)
        clear = colours[counts.argmax()]
        mask = (region_before == clear).all(axis=2)
        old = int(mask.sum())
        remaining = int(((region_after == clear).all(axis=2) & mask).sum())
        assert old > 10000 and remaining < old * .001, (old, remaining)
        comparison = {'clear_colour': clear.tolist(), 'gap_pixels_before': old,
                      'gap_pixels_after': remaining}

    for name, pose in [
        ('north-east', (34, 4.7, 19, 135, -24)),
        ('north-west', (21, 4.7, 19, 45, -24)),
        ('south-west', (21, 4.7, 32, -45, -24)),
        ('ground-view', (28, 1.12, 28.4, -90, 4)),
        ('terraces', (30, 4.9, 45, -132, -28)),
        ('crossing-south', (46, 2.5, 38, -120, -28)),
        ('crossing-north', (42.5, 2.5, 31, 60, -28)),
        ('excavation', (38.5, 2.9, 43, -132, -32)),
        ('foundation', (54, 2.7, 38, -125, -28)),
    ]:
        capture(name, *pose)
    for i in range(8):
        capture('slope-' + str(i), 44 + i * 4, 2.6, 27, -125, -28)

    # This tile's wall must disappear after restoring natural ground, and
    # reappear after creating the same slope again, without restarting.
    def public(code):
        reply = json.loads(content_text(game.request('run_squirrel', {'code': code, 'player_nr': 1})))
        if 'error' in reply:
            raise RuntimeError(reply['error'])
        return reply.get('result')

    assert public('return command_x.restore_slope(player_x(1),coord3d(42,24,0));') in (None, '')
    assert int(game.run('return square_x(42,24).get_ground_tile().get_slope();')) == 0
    capture('restored', 44, 2.6, 27, -125, -28)
    assert public('return command_x.set_slope(player_x(1),coord3d(42,24,0),slope.west);') in (None, '')
    capture('rebuilt', 44, 2.6, 27, -125, -28)

    # A real click opens the selected slope's information and its 3D preview.
    capture('preview-camera', 24.5, 4, 25.5, -90, -90)
    game.run('gui.visual3d("photo",false);local p=gui.project3d(coord3d(24,25,0));'
             'gui.click(p.x,p.y);return true;')
    time.sleep(1)
    assert int(game.run('return gui.get_windows().len();')) > 0
    assert json.loads(game.run('return gui.camera3d_state();'))['preview_cache_entries'] > 0
    game.capture(args.output / 'slope-information.png')

    # Save/reload through real GUI controls; the native terrain is unchanged.
    before_save = json.loads(game.run(TERRAIN))
    game.dialog_action(13, 'Ok')
    game.dialog_action(12, 'walls-test')
    game.run('debug.pause();gui.visual3d("photo",true);return true;')
    assert json.loads(game.run(TERRAIN)) == before_save
    capture('reloaded', 33, 4.7, 32, -132, -25)

    # Elevated structures must stay open underneath; tunnel mouths stay open.
    result = public(r'''
    function check(e) {if(e!=null && e!="" && e!=true)throw e;}
    function p(x,y,z=0){return coord3d(x,y,z);}
    local pl=player_x(1),bridges=bridge_desc_x.get_available_bridges(wt_rail);
    check(command_x.build_way(pl,p(93,58),p(93,62),way_desc_x("asphalt_road"),true));
    check(command_x.build_bridge(pl,p(90,60),p(96,60),bridges[bridges.len()-1]));
    foreach(y in [66,67])foreach(x in [110,111])check(command_x.grid_raise(pl,p(x,y)));
    local tunnel=tunnel_desc_x.get_available_tunnels(wt_rail)[0];
    check(command_x(tool_build_tunnel).work(pl,p(110,65),tunnel.get_name()));
    if(!tile_x(93,60,0).has_way(wt_road) || !tile_x(93,60,1).is_bridge())throw "Bridge clearance";
    if(!tile_x(110,65,0).is_tunnel() || !tile_x(110,66,0).has_way(wt_rail))throw "Tunnel missing";
    return "built";
    ''')
    assert result == 'built'
    capture('under-bridge', 93.5, 1.10, 63.5, -90, 3)
    capture('bridge', 98, 3.4, 64, -140, -22)
    capture('tunnel-entrance', 110.5, 1.05, 63.8, 90, 0)
    capture('tunnel', 113, 2.8, 62.5, 125, -23)
    report = {'passed': True, 'terrain_tiles': len(terrain), 'image_comparison': comparison,
              'save_reload': True, 'bridge_and_tunnel': True, 'captures': captures}
    (args.output / 'results.json').write_text(json.dumps(report, indent=2) + '\n')
    print(json.dumps({k: v for k, v in report.items() if k != 'captures'}, indent=2))


if __name__ == '__main__':
    main()
