#!/usr/bin/env python3
"""Exercise both F7 galleries, model reload and F9 on a disposable profile.

Pauses the simulation, closes dialogs and changes the camera. Use a separate
test profile running with -pak-sprites and -mcp-port.
"""
import argparse
import json
from pathlib import Path
import time

from validate_scenarios import Game, ROOT

SCRIPT = (ROOT / 'tests/pak_gallery.nut').read_text()


def check(game, output=None, require_models=False, require_building_models=False):
    def camera():
        return json.loads(game.run('return gui.camera3d_state();'))

    def redraw():
        # GUI clicks may be dispatched before the next paint updates the
        # thumbnails, button enablement and the rendered preview.
        start = camera()['frames']
        until = time.monotonic() + 8
        while camera()['frames'] <= start:
            if time.monotonic() > until:
                raise RuntimeError('No redraw after GUI action')
            time.sleep(.04)

    def panel(action='', index=0):
        command = f'local action={json.dumps(action, ensure_ascii=False)}, index={index};\n'
        raw = game.run(command + SCRIPT)
        return None if raw == 'closed' else json.loads(raw)

    def wait(predicate):
        until = time.monotonic() + 8
        while True:
            current = panel()
            if predicate(current):
                return current
            if time.monotonic() > until:
                raise RuntimeError(f'Gallery did not reach expected state. Last snapshot {current}')
            time.sleep(.07)

    def capture(name):
        if output:
            redraw()
            output.mkdir(parents=True, exist_ok=True)
            game.capture(output / (name + '.png'))

    def reindex(option, value):
        old = panel()
        game.run(f'gui.visual3d("{option}",{json.dumps(value)});')
        current = wait(lambda p: p and p['generation'] != old['generation'])
        for key in ('buildings', 'index', 'layout', 'yaw', 'pitch', 'total'):
            assert current[key] == old[key], (key, old, current)
        assert not current['comparing'] and not current['restore_button'], current
        return current

    def compare():
        item = wait(lambda p: p and p['has_model'] and p['preview'] == '3Dモデル')
        buildings = item['buildings']
        name = 'gallery' if not buildings else 'building-partial' if item['filter'] == '一部のみ3D' else 'building'
        capture(name + '-model')
        panel('pak画像で比較')
        generated = wait(lambda p: p and p['comparing'] and p['restore_button']
                         and p['preview'] == 'pak画像')
        for key in ('index', 'selection', 'layout', 'sources', 'models', 'generation', 'yaw', 'pitch'):
            assert generated[key] == item[key], (key, item, generated)
        capture(name + '-compare')
        expected = (item['yaw'] + 45) % 360 if buildings else 90
        panel('右回転' if buildings else 'source', 2)
        wait(lambda p: p and p['yaw'] == expected and p['comparing'])
        panel('3Dモデルに戻す')
        restored = wait(lambda p: p and not p['comparing'] and not p['restore_button']
                        and p['preview'] == '3Dモデル')
        assert restored['index'] == item['index'] and restored['yaw'] == expected, restored
        assert restored['layout'] == item['layout'], restored
        assert camera()['prefer_models'], restored
        if item['filter'] == '一部のみ3D' and item['layouts'] == 2:
            panel('source', 1 - item['layout'])
            wait(lambda p: p and not p['has_model'] and p['preview'] == 'pak画像')
            panel('source', item['layout'])
            wait(lambda p: p and p['has_model'] and p['preview'] == '3Dモデル')
        if item['count'] > 1:
            panel('pak画像で比較')
            wait(lambda p: p and p['comparing'])
            panel('次の建物' if buildings else '次の車両')
            wait(lambda p: p and p['selection'] == 1 and not p['comparing'])

    def check_layouts(p):
        # Click the last thumbnail on this page, then cross a page boundary
        # or wrap on a short strip. Layout numbers are zero-based in models.tab.
        last = p['layout'] // 8 * 8 + p['columns'] - 1
        assert p['columns'] == min(8, p['layouts'] - p['layout'] // 8 * 8), p
        if p['layout'] == last:
            panel('source', 0)
            wait(lambda s: s and s['layout'] != last)
        panel('source', p['columns'] - 1)
        wait(lambda s: s and s['layout'] == last)
        redraw()
        panel('次の配置')
        nxt = wait(lambda s: s and s['layout'] == (last + 1) % p['layouts'])
        redraw()
        panel('前の配置')
        old = wait(lambda s: s and s['layout'] == last)
        for key in ('index', 'yaw', 'pitch'):
            assert p[key] == old[key] == nxt[key], (key, p, old, nxt)
        capture('building-layouts' if p['layouts'] <= 8 else 'building-station-layouts')

    def check_filters(initial):
        buildings = initial['buildings']
        filters, tested = {}, set()
        for i in range(1, initial['groups'] + 1):
            panel('kind')
            p = wait(lambda p: p and p['kind'] == i % initial['groups'])
            assert p['count'] and p['selection'] == 0, p
            assert p['models'] == initial['models'] and p['total'] == initial['total'], p
            filters[p['filter']] = p['count']
            if i == 1 and not buildings:
                assert p['live'] and p['count'] <= initial['count'], p
                capture('gallery-running')
            if p['filter'] in ('3Dモデルあり', '一部のみ3D'):
                assert p['has_model'], p
                compare()
            elif p['filter'] == 'pak画像から生成':
                assert not p['has_model'] and not p['comparing'], p
                panel('pak画像で比較')
                redraw()
                assert not panel()['comparing']
                capture('building-generated' if buildings else 'gallery-generated')
            if buildings:
                selected = panel()
                # A station group often starts with several simple platforms.
                if p['filter'] == '駅・停留所' and True not in tested:
                    for j in range(1, min(p['count'], 32)):
                        if selected['layouts'] > 8:
                            break
                        panel('次の建物')
                        selected = wait(lambda s: s and s['selection'] == j)
                many = selected['layouts'] > 8
                if selected['columns'] > 1 and many not in tested:
                    check_layouts(selected)
                    tested.add(many)
        assert len(filters) == initial['groups'], filters
        assert filters.get('3Dモデルあり', 0) == initial['models'], filters
        assert filters.get('一部のみ3D', 0) == initial['partial'], filters
        assert filters.get('pak画像から生成', 0) == initial['total'] - initial['models'] - initial['partial'], filters
        if buildings:
            assert sum(filters.values()) == 3 * initial['total'], filters
        return tested

    def check_models(initial):
        # F4 always switches model priority back on. Exercise F9 restoration
        # with vehicles and reloading while models are hidden with buildings.
        prefer = camera()['prefer_models']
        buildings = initial['buildings']
        try:
            enabled = initial if prefer else reindex('prefer_models', True)
            if not buildings:
                refreshed = reindex('reload_models', True)
                assert refreshed['groups'] == enabled['groups'] and refreshed['models'] == enabled['models'], refreshed
            images = reindex('prefer_models', False)
            assert not camera()['prefer_models']
            assert not images['models'] and not images['partial'] and not images['has_model'], images
            kinds = int(bool(enabled['models'])) + int(bool(enabled['partial']))
            kinds += int(enabled['total'] > enabled['models'] + enabled['partial'])
            assert images['groups'] == enabled['groups'] - kinds + 1, images
            if buildings:
                capture('building-images-only')
            else:
                assert images['preview'] == 'pak画像', images
            restored = reindex('reload_models' if buildings else 'prefer_models', True)
            assert camera()['prefer_models']
            for key in ('groups', 'models', 'partial'):
                assert enabled[key] == restored[key], (key, enabled, restored)
        finally:
            if camera()['prefer_models'] != prefer:
                reindex('prefer_models', prefer)

    assert camera()['pak_sprites'], 'Launch with -pak-sprites'
    game.run('debug.pause(); gui.close_all_windows(); gui.visual3d("photo",true);')
    show = 'gui.visual3d("review",true);'
    game.run(show)
    initial = wait(lambda p: p and p['sources'])
    assert initial['selection'] == 0 and initial['live'] and initial['count'] > 2, initial
    assert initial['groups'] > 2 and initial['sources'] == 8, initial
    assert initial['total'] == initial['count'] and 0 <= initial['models'] <= initial['total'], initial
    if require_models:
        assert initial['models'], 'Expected an active matching 3D model pack'
    before = camera()
    assert not before['photo'] and before['preview_cache_entries'], before
    capture('gallery')
    for i in range(8):
        panel('source', i)
        wait(lambda p: p and p['yaw'] == i*45 and p['pitch'] == 30)
        redraw()
        if i in (0, 2, 4):
            capture(f'gallery-{i*45}')
    panel('右回転')
    wait(lambda p: p and p['yaw'] == 0)
    panel('左回転')
    wait(lambda p: p and p['yaw'] == 315)
    panel('drag')
    wait(lambda p: p and p['yaw'] != 315 and p['pitch'] != 30)
    redraw()
    after = camera()
    for key in ('x','y','z','yaw','pitch','follow_id','ticks'):
        assert before[key] == after[key], (key, before[key], after[key])
    assert after['preview_cache_entries'] >= 8, after['preview_cache_entries']
    panel('search')
    wait(lambda p: p and p['editing'])
    assert camera()['editing_text']
    panel('row', 1)
    wait(lambda p: p and p['selection'] == 1 and not p['editing'])
    assert not camera()['editing_text']
    panel('前の車両')
    wait(lambda p: p and p['selection'] == 0)
    panel('前の車両')
    wait(lambda p: p and p['selection'] == initial['count']-1 and p['top'] > 0)
    panel('次の車両')
    wait(lambda p: p and p['selection'] == 0 and p['top'] == 0)
    check_filters(initial)
    # A reload must preserve a non-default selection and recompute the
    # filter choices without accumulating duplicates. Also test plain paks.
    panel('row', 1)
    wait(lambda p: p and p['selection'] == 1)
    check_models(initial)
    panel('row', 0)
    wait(lambda p: p and p['selection'] == 0)
    redraw()
    panel('追跡')
    wait(lambda p: p is None)
    assert camera()['follow_id'] and camera()['photo']
    capture('gallery-follow')
    # Switching galleries should release the old window, preserve the photo
    # setting on close and avoid decoding the building list on the vehicle tab.
    game.run(show + 'gui.visual3d("building_gallery",true);')
    b = wait(lambda p: p and p['buildings'] and p['sources'])
    assert b['selection'] == 0 and not b['live'] and b['total'] == b['count'] > 1, b
    if require_building_models:
        assert b['models'] + b['partial'], 'Expected a matching building model'
    capture('building-gallery')
    panel('search')
    wait(lambda p: p and p['editing'])
    panel('row', 1)
    wait(lambda p: p and p['selection'] == 1 and not p['editing'])
    panel('前の建物')
    wait(lambda p: p and p['selection'] == 0)
    panel('drag')
    wait(lambda p: p and p['yaw'] != b['yaw'] and p['pitch'] != b['pitch'])
    tested = check_filters(b)
    check_models(b)
    game.run(show)
    wait(lambda p: p and not p['buildings'] and p['sources'] == 8)
    game.run('gui.visual3d("enabled",false);')
    wait(lambda p: p is None)
    game.run('gui.visual3d("enabled",true);' + show + 'gui.visual3d("photo",false);')
    wait(lambda p: p is None)
    assert camera()['active'] and not camera()['photo']
    print(f"PASS: {initial['count']} vehicles, {initial['models']} models, {initial['groups']} filters, "
          "8 source views, rotation, search, scrolling, reload, preference, follow and 2D transitions")
    print(f"PASS: {b['count']} buildings, {b['models']} fully and {b['partial']} partially modeled, "
          f"{b['groups']} filters, layout selection={bool(tested)}, paging={True in tested}")


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--port', type=int, required=True)
    parser.add_argument('--output', type=Path, help='Save game screenshots here')
    parser.add_argument('--require-models', action='store_true',
                        help='Require the vehicle 3D model and local comparison paths to run')
    parser.add_argument('--require-building-models', action='store_true',
                        help='Require a building 3D model and local comparison')
    args = parser.parse_args()
    check(Game(args.port), args.output, args.require_models, args.require_building_models)
