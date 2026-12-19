"""Shared data files for Simutrans Pak 3D, independent of the native executable."""
from pathlib import Path
import shutil

ROOT = Path(__file__).resolve().parents[1]
GUIDE = ROOT / 'docs/PAK3D_FROM_2D.txt'


def copy_data(resources, *, macos=False):
    source = ROOT / 'engine/simutrans'
    target = resources / 'simutrans'
    # Keep exterior model packs out of the image-based distribution.
    excluded = shutil.ignore_patterns('.DS_Store', '*-build', 'pak3d', '*.obj', '*.mtl', 'models.tab')

    for name in ('ai', 'config', 'font', 'music', 'script', 'sound', 'text', 'themes', 'maps'):
        if (source / name).is_dir():
            shutil.copytree(source / name, target / name, ignore=excluded)
    for name in ('license.txt', 'license_squirrel.txt', 'copyright.txt', 'thanks.txt'):
        shutil.copy2(source / name, target / name)
    # The tab reader keeps the first non-comment occurrence of each key.
    config = target / 'config/simuconf.tab'
    defaults = {'singleuser_install': '1'}
    lines = [line for line in config.read_text(encoding='utf-8').splitlines()
             if line.partition('=')[0].strip() not in (*defaults, 'pak_file_path') and not line.startswith('# Simutrans 3D:')]
    lines.extend(['', '# Simutrans Pak 3D'] + [f'{key} = {value}' for key, value in defaults.items()])
    config.write_text('\n'.join(lines) + '\n', encoding='utf-8')
    (target / 'config/pak-startup.tab').touch()
    licenses = resources / 'Licenses'
    shutil.copytree(ROOT / 'docs/third-party', licenses)
    shutil.copy2(ROOT / 'LICENSE.txt', licenses / 'Simutrans-LICENSE.txt')
    shutil.copy2(ROOT / 'THIRD_PARTY.md', licenses / 'THIRD_PARTY.md')
    if macos:
        shutil.copy2(ROOT / 'engine/OSX/simutrans.icns', resources / 'simutrans.icns')
    shutil.copy2(GUIDE, resources / 'はじめに.txt')
    for file in resources.rglob('*'):
        if file.name.lower() in {'ground.outside.pak', 'pak3d', 'models.tab'} or file.suffix.lower() in {'.obj', '.mtl'}:
            raise RuntimeError(f'Unexpected pak content in the game distribution: {file}')
    # Ship only the common interiors. Vehicle-specific cabs belong to the
    # selected pak, so a second pak with the same vehicle IDs stays independent.
    shutil.copytree(ROOT / 'assets/pak3d/rules', target / 'pak3d/rules')
    cabs = target / 'pak3d/cabs'
    cabs.mkdir(parents=True, exist_ok=True)
    source = ROOT / 'assets/pak3d/cabs'
    shutil.copy2(source / 'cab.tab', cabs)
    for name in ('rail', 'road', 'ship', 'aircraft'):
        for ext in ('.obj', '.mtl', '-panel.obj', '-panel.mtl'):
            shutil.copy2(source / (name + ext), cabs)
