#!/usr/bin/env python3
"""Validate incremental OBJ adoption using a clean, disposable Metropolitan profile.

Use --profile and -mcp-port on the running Pak 3D app. This closes dialogs,
writes inventory exports, and temporarily adds one small pack. It never
changes the original pak or save. Do not point it at a player's session.
"""
import argparse
import csv
import json
from pathlib import Path
import shutil
import tempfile
import time

from start_bus_follow import camera, fleet
from validate_scenarios import Game, ROOT

BUS = 'Doubledeck_city_bus'
STOP = 'BusStop'
VIEW = ('x', 'y', 'z', 'yaw', 'pitch', 'ticks')


def inspect(game, output):
    """Use the Option-click picking path with real map and convoy coordinates."""
    view = camera(game)
    center = f"{view['width']//2},{view['height']//2}"
    try:
        assert not game.run('return gui.inspect3d(-1,-1);')
        bus = next(v for v in fleet(game) if v['waytype'] == 1)
        for name, x, z in [('IND_01_11', 49.5, 65.5), (BUS, bus['x'], bus['z'])]:
            game.run(f'gui.camera3d({x},4.0,{z},0,-90);')
            time.sleep(.45)
            match = game.run(f'return gui.inspect3d({center});')
            assert match == name, (match, name)
            time.sleep(.2)
            selected = game.run('foreach (w in gui.get_windows()) '
                                'foreach (c in gui.get_window_components(w.id)) '
                                'if ("descriptor" in c) return c.descriptor; return "";')
            assert selected == name, (selected, name)
            game.capture(output / ('inspect-'+name+'.png'))
            game.run('gui.close_all_windows();')
    finally:
        values = ','.join(str(view[k]) for k in VIEW[:-1])
        game.run(f'gui.close_all_windows(); gui.camera3d({values});')
    print('PASS: selected map building and running bus in their respective galleries')


def export(game, models, destination):
    before = set(models.glob('pak-models*.tsv'))
    game.run('gui.visual3d("export_models",true);')
    after = set(models.glob('pak-models*.tsv'))
    assert before < after and len(after-before) == 1
    file, = after-before
    shutil.copy2(file, destination)
    with file.open(encoding='utf-8-sig', newline='') as stream:
        table = list(csv.reader(stream, delimiter='\t', quoting=csv.QUOTE_NONE))
    assert table[0][:4] == ['種別', '内部ID', '表示名', '3D対応状態']
    assert all(len(row) == 8 for row in table)
    ids = {(row[0], row[1]):row[3] for row in table[1:]}
    assert len(ids) == len(table)-1 > 0
    return ids


def check(game, profile, output):
    models = profile.resolve() / 'pak3d'
    assert models.is_dir() and not list(models.rglob('models.tab')), 'Use an empty test profile'
    initial = camera(game)
    assert initial['pak_sprites'] and initial['active'] and initial['prefer_models']
    assert not initial['models'] and not initial['follow_id'] and not initial['model_errors']
    paused = game.run('return debug.is_paused();')
    game.run('debug.pause(); gui.close_all_windows(); gui.visual3d("photo",true);')
    output.mkdir(exist_ok=True, parents=True)
    base = camera(game)
    results = {}

    def option(name, value=True):
        game.run(f'gui.visual3d("{name}",{json.dumps(value)});')

    def record(label, *, vehicles=0, buildings=0, errors=0, action='reload_models', value=True):
        before = camera(game)
        option(action, value)
        until = time.monotonic() + 20
        while True:
            s = camera(game)
            if s['model_generation'] > before['model_generation'] and s['frames'] >= before['frames']+2:
                break
            if time.monotonic() > until:
                raise RuntimeError(f'Reload timeout for {label}')
            time.sleep(.06)
        fields = ('model_vehicles', 'model_buildings', 'model_errors')
        assert tuple(s[k] for k in fields) == (vehicles, buildings, errors), (label, {k:s[k] for k in fields})
        assert all(s[k] == base[k] for k in VIEW), (label, {k:s[k] for k in VIEW})
        assert s['sprite_buildings'] and s['sprite_vehicles'] and s['sprite_ground']
        assert not s['sprite_dropped'] and not s['empty_vehicles'] and not s['empty_buildings']
        results[label] = s
        game.capture(output / (label+'.png'))
        print(label, 'models', s['models'], 'used', vehicles, buildings, 'errors', errors, flush=True)
        return s

    def inventory(label, vehicle, building):
        ids = export(game, models, output / (label + '.tsv'))
        assert ids['車両', BUS] == vehicle and ids['建物', STOP] == building
        assert ids['車両', '1Ellok'] == '画像のみ'
        assert sum(v != '画像のみ' for v in ids.values()) == 2

    try:
        with tempfile.TemporaryDirectory(prefix='試験 パック-', dir=models) as tmp:
            root = Path(tmp)
            starter = ROOT / 'assets/pak3d/starter'
            for name in ('bus-stop.obj', 'materials.mtl', 'bus-express.obj'):
                shutil.copy2(starter / name, root / name)
            (root / 'bus-express.obj').rename(root / '赤い バス.obj')
            (root / 'invalid.obj').write_text('o empty\n')
            (root / 'lod').mkdir()
            manifest = root / 'models.tab'

            def write(*entries):
                manifest.write_text('\n'.join(entries)+'\n',encoding='utf-8-sig')

            bus = f'"{BUS}" "赤い バス.obj" 1 0'
            stop = f'{STOP} bus-stop.obj 1 0'
            clean = record('images')
            assert not clean['models']
            write('  # categories must not replace all sprites',
                  '@bus bus-stop.obj 1 0', '@house bus-stop.obj 1 0')
            generic = record('category')
            assert generic['models'] == 2 and generic['sprite_buildings'] == clean['sprite_buildings']
            write(bus)
            first = record('first-vehicle', vehicles=1)
            assert first['models'] == 1 and first['sprite_vehicles'] < clean['sprite_vehicles']
            write(bus, '@layout/1/'+stop, '1Ellok invalid.obj 1 0', '0Ben103 missing.obj 1 0',
                  '1Ben140 bus-stop.obj broken 0')
            partial = record('first-layout', vehicles=1, buildings=1, errors=3)
            assert partial['models'] == 2
            inventory('first-layout', 'ID完全一致', '部分レイアウトのみ')
            write(bus, stop)
            (root / 'lod/赤い バス.obj').write_text('o empty\n')
            record('bad-lod', vehicles=1, buildings=1, errors=1)
            (root / 'lod/赤い バス.obj').unlink()
            both = record('hybrid', vehicles=1, buildings=1)
            assert both['models'] == 2 and both['sprite_buildings'] < clean['sprite_buildings']
            inventory('hybrid', 'ID完全一致', 'ID完全一致')
            pure = record('off', action='prefer_models', value=False)
            assert not pure['prefer_models'] and not pure['models']
            inventory('off', 'ID完全一致', 'ID完全一致')
            # F9 restores the already parsed model set. Only F4 re-reads
            # files that the user may currently be editing.
            write(f'{BUS} missing.obj 1 0', stop)
            back = record('on', vehicles=1, buildings=1, action='prefer_models')
            assert back['prefer_models'] and back['models'] == 2
            record('removed-vehicle', buildings=1, errors=1)
        restored = record('restored')
        assert not restored['models']
        inspect(game, output)
        (output / 'states.json').write_text(json.dumps(results, indent=2)+'\n')
    finally:
        if not camera(game)['prefer_models']:
            option('prefer_models')
        option('reload_models')
        option('photo', initial['photo'])
        if not paused:
            game.run('debug.unpause();')
    print('PASS: incremental vehicle, layout, building, export, reload, compare and fallback')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--port', type=int, default=19736)
    parser.add_argument('--profile', type=Path, required=True)
    parser.add_argument('--inventory-only', action='store_true',
                        help='Export and validate any running test pakset without changing models or camera')
    parser.add_argument('--output', type=Path, default=ROOT / 'artifacts/pak-sprites/migration')
    args = parser.parse_args()
    if args.inventory_only:
        args.output.mkdir(exist_ok=True, parents=True)
        ids = export(Game(args.port), args.profile/'pak3d', args.output/'inventory.tsv')
        print(f'PASS: {len(ids)} unique descriptors, UTF-8, eight fields')
    else:
        check(Game(args.port), args.profile, args.output)
