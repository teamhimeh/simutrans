#!/usr/bin/env python3
"""Exercise the Windows ZIP in all three modes with an external pak64 test set."""
import argparse
from contextlib import chdir
import os
from pathlib import Path
import shutil
from tempfile import TemporaryDirectory
from unittest.mock import patch
from zipfile import ZipFile

from package_windows import DEFAULT_ZIP, EXE, ROOT
from validate_pak_modes import validate


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('archive', type=Path, nargs='?', default=DEFAULT_ZIP)
    parser.add_argument('--pak', type=Path, default=ROOT / 'engine/simutrans/pak',
                        help='External pak64 folder compatible with the Metropolitan test save')
    parser.add_argument('--output', type=Path, default=ROOT / 'artifacts/windows')
    args = parser.parse_args()
    if os.name != 'nt':
        parser.error('Run this launcher test on Windows')
    if not (args.pak / 'ground.Outside.pak').is_file():
        parser.error(f'Missing external pak64 test set at {args.pak}')
    output = args.output.resolve()
    output.mkdir(parents=True, exist_ok=True)
    with TemporaryDirectory() as scratch:
        root = Path(scratch)
        folder = root / '日本語 テスト' / 'simutrans'
        with ZipFile(args.archive) as archive:
            archive.extractall(folder.parent)
        assert (folder / 'config/pak-startup.tab').is_file()
        assert not (folder / 'pak').exists()
        assert not list(folder.rglob('*.sve'))
        # Only the test installation receives an external pakset. Use a copy
        # to protect the developer's original pak, saves and preferences.
        pak = folder / 'pak'
        shutil.copytree(args.pak, pak)
        cwd = root / 'other'
        (cwd / 'config').mkdir(parents=True)
        (cwd / 'config/simuconf.tab').write_text('singleuser_install = 1\n')
        env = {k: v for k, v in os.environ.items() if not k.startswith('SIMUTRANS_')}
        env['LOCALAPPDATA'] = str(root / 'AppData')
        env['PATH'] = os.pathsep.join([os.path.join(env['SYSTEMROOT'], 'System32'), env['SYSTEMROOT']])
        with patch.dict(os.environ, env, clear=True), chdir(cwd):
            validate(folder / EXE, folder, output, pak)
        for name in ('settings.xml', 'autosave-pak.sve', 'save/mode-check.sve'):
            assert (folder / name).stat().st_size > 0
        for path in (cwd, root / 'AppData', pak):
            assert not list(path.rglob('settings.xml'))
            assert not list(path.rglob('autosave-pak.sve'))
            assert not list(path.rglob('mode-check.sve'))


if __name__ == '__main__':
    main()
