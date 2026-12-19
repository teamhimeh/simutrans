#!/usr/bin/env python3
"""Check sample site bindings and optionally compare an external pak64."""
import argparse
from collections import Counter
from pathlib import Path
from shlex import split
from struct import unpack_from

from place_assets import LOTS
from airport_assets import AIRPORTS

ROOT = Path(__file__).resolve().parents[1]
ASSETS = ROOT / 'assets/pak3d/starter'


def read_site(path):
    # The reference building and factory paks contain one BUIL node, whose first
    # child is the descriptor name. Avoid deriving game IDs from filenames.
    raw = path.read_bytes()
    start = raw.index(b'BUIL')
    length = unpack_from('<H', raw, start+6)[0]
    version, _, kind, _, _, width, depth, layouts = unpack_from('<HBBHIHHB', raw, start+8)
    assert version in (0x8008, 0x8009, 0x800a, 0x800b), (path,hex(version))
    node = start+8+length
    assert raw[node:node+4] == b'TEXT', path
    key = raw[node+8:raw.index(0,node+8)].decode('utf8')
    return key, (kind,width,depth,layouts)


def check_tennis(path):
    # Two painted hard courts and their line markings, including at distance.
    courts = Counter()
    for line in path.read_text().splitlines():
        if line.startswith('v '):
            x,y,z,r,g,b = map(float,line.split()[1:])
            assert abs(x) <= .5 and abs(z) <= .5, path
            colour = tuple(round(v*255) for v in (r,g,b))
            if colour == (53,106,153) and .023 < y < .025:
                courts[x>0,'court'] += 1
            if colour == (246,243,231) and .025 < y < .027:
                courts[x>0,'lines'] += 1
            if colour == (246,243,231) and .05 < y < .06 and abs(z) < .003:
                courts[x>0,'net'] += 1
    for side in (True,False):
        assert courts[side,'court'] == 4, path
        assert courts[side,'lines'] >= 36, path
        assert courts[side,'net'] >= 4, path


def compare_descriptors(pak, bindings):
    descriptors = dict(read_site(p) for kind in ('building','factory')
                       for p in pak.glob(f'{kind}.*.pak'))
    for key in bindings:
        assert key in descriptors, key
    for key,(kind,*_) in descriptors.items():
        if kind in (1,2,3,4,5,7,37,38,39):
            assert key in bindings, key
    assert descriptors['BigTerminal477'][1:3] == (4,2)
    assert descriptors['Tennis_Court'][1:] == (2,2,1)
    assert descriptors['STADIUM2'][1:] == (2,3,2)
    print(f'Compared {len(descriptors)} native buildings and factories.')


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--pak', type=Path, help='External pak64 directory')
    args = parser.parse_args()
    rows = {}
    for line in (ASSETS / 'models.tab').read_text().splitlines():
        if line and not line.startswith('#'):
            key, model, scale, yaw, *flags = split(line)
            assert key not in rows, key
            rows[key] = (model, flags)
    bindings = {key: model for model, ids in LOTS.items() for key in ids.split()}
    bindings.update(AIRPORTS)
    for key, model in bindings.items():
        assert rows.get(key) == (model+'.obj',['footprint']), key
        for folder in (ASSETS, ASSETS/'lod'):
            assert (folder/(model+'.obj')).stat().st_size > 0, key
    assert bindings['BigTerminal477'] == 'airport-concourse'
    assert bindings['Tower1930'] != bindings['ModernAirTerminal477']
    for key, name in {'Tennis_Court':'tennis-court','STADIUM2':'stadium',
                      'RES_01_09':'pool','RES_00_06':'fountain','IND_01_01':'parking',
                      'Windmill':'windmill','Windkraftwerk':'turbine','Lighthouse':'lighthouse',
                      'Gymnasium':'school','COM_00_02':'fuel','TANKE':'fuel'}.items():
        assert bindings[key] == name, key
    assert bindings['RES_10_15'].startswith('apartment')
    for folder in (ASSETS, ASSETS/'lod'):
        check_tennis(folder / rows['Tennis_Court'][0])
    print(f'Validated {len(bindings)} site IDs and {len(set(bindings.values()))} meshes + LODs.')
    if args.pak:
        compare_descriptors(args.pak, bindings)


if __name__ == '__main__':
    main()
