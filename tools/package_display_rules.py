#!/usr/bin/env python3
"""Export the editable graphics assets, independently of the game and any world."""
import argparse
from hashlib import sha256
from pathlib import Path
from tempfile import TemporaryDirectory
from zipfile import ZIP_DEFLATED, ZipFile, ZipInfo

ROOT = Path(__file__).resolve().parents[1]
DATA = ROOT / 'assets/pak3d'
OUT = ROOT / 'dist'


def package(entries, output):
    archive = output / 'Simutrans-Pak-3D-Definitions.zip'
    output.mkdir(exist_ok=True, parents=True)
    with TemporaryDirectory(dir=output) as folder:
        path = Path(folder) / archive.name
        with ZipFile(path, 'w') as zipped:
            for dest, data in sorted(entries.items()):
                info = ZipInfo(dest)
                info.external_attr = 0o100644 << 16
                zipped.writestr(info, data, ZIP_DEFLATED)
        with ZipFile(path) as zipped:
            if zipped.testzip():
                raise ValueError(f'Invalid archive {path}')
        path.replace(archive)
    digest = sha256(archive.read_bytes()).hexdigest()
    archive.with_suffix('.zip.sha256').write_text(f'{digest}  {archive.name}\n')
    print(archive)


def main(output=OUT):
    files = {'pak3d/rules/' + p.name: p.read_bytes() for p in (DATA / 'rules').glob('*.rules')
             if p.is_file() and not p.is_symlink() and not p.name.startswith('.')}
    # Export exactly the four generic interiors shipped with the game.
    cabs = ['cab.tab'] + [kind + suffix for kind in ('rail', 'road', 'ship', 'aircraft')
                          for suffix in ('.obj', '.mtl', '-panel.obj', '-panel.mtl')]
    for name in cabs:
        path = DATA / 'cabs' / name
        if path.is_symlink():
            raise ValueError(f'Unexpected cab symlink {path}')
        files['pak3d/cabs/' + name] = path.read_bytes()
    for name in ('DISPLAY_RULES', 'BRIDGE_RULES', 'PATH_RULES', 'FITTINGS', 'RECONSTRUCTION',
                 'CAB_PACK', 'PAK3D', 'PAK_SPRITES'):
        doc = 'docs/' + name + '.md'
        text = (ROOT / doc).read_text(encoding='utf-8').replace('../assets/pak3d/', '../pak3d/')
        files[doc] = text.encode('utf-8')
    files['docs/PAK3D_FROM_2D.txt'] = (ROOT / 'docs/PAK3D_FROM_2D.txt').read_bytes()
    files['はじめに.txt'] = (
        'Simutrans Pak 3D の標準定義と編集用資料です。アプリには同じ内容が入っています。\n'
        'docs/DISPLAY_RULES.md に使い方と作例があります。\n'
        '3D表示で F8 を押し、開いたフォルダーに変更する項目だけを .rules で追加してください。\n'
        '運転台は cabs フォルダーをコピーして編集できます。F4 で再読み込みします。\n'
        '標準定義を丸ごとコピーすると、同じ項目のアプリ側の更新が反映されなくなります。\n'
    ).encode('utf-8')
    package(files, output)


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--output-dir', type=Path, default=OUT)
    main(parser.parse_args().output_dir)
