#!/usr/bin/env python3
"""Package the three-mode engine as a signed Apple silicon app."""
import argparse
import hashlib
import os
from pathlib import Path
import plistlib
import shutil
import tempfile
import time
from zipfile import ZipFile, ZipInfo, ZIP_DEFLATED

import subprocess
from pak3d_resources import GUIDE, copy_data

ROOT = Path(__file__).resolve().parents[1]
NAME = 'Simutrans Pak 3D'
IDENTIFIER = 'org.simutrans.3d.paksprites'
ARCHIVE = 'Simutrans-Pak-3D-macOS-arm64.zip'
LAUNCHER = 'launch-pak-3d'
GAME = 'simutrans-pak-3d'


def run(*args):
    return subprocess.check_output(list(map(str, args)), text=True).strip()


def dependencies(binary):
    return [line.strip().split(' (', 1)[0] for line in run('otool', '-L', binary).splitlines()[1:]]


def bundle_libraries(game, frameworks):
    frameworks.mkdir()
    system = ('/System/', '/usr/lib/')
    local = '@executable_path/../Frameworks/'
    pending = [game]
    while pending:
        binary = pending.pop()
        for dep in dependencies(binary):
            if dep.startswith(system + (local,)):
                continue
            source = Path(dep)
            if not source.is_absolute():
                raise ValueError(f'Unresolved dependency: {dep}')
            target = frameworks / source.name
            if not target.exists():
                shutil.copy2(source, target)
                target.chmod(0o755)
                run('install_name_tool', '-id', local + source.name, target)
                pending.append(target)
            run('install_name_tool', '-change', dep, local + source.name, binary)
    minimum = (13, 0)
    for binary in [game, *frameworks.iterdir()]:
        run('lipo', '-verify_arch', 'arm64', binary)
        for dep in dependencies(binary):
            if dep.startswith(system) or (dep.startswith(local) and (frameworks / Path(dep).name).is_file()):
                continue
            raise ValueError(f'Missing dependency for {binary}: {dep}')
        for line in run('vtool', '-show-build', binary).splitlines():
            if line.strip().startswith('minos '):
                minimum = max(minimum, tuple(map(int, line.split()[1].split('.'))))
        run('codesign', '--force', '--sign', '-', binary)
    return '.'.join(map(str, minimum))


def assemble(binary, app):
    engine = binary.read_bytes()
    for option in ('-pak-sprites', '-classic-2d', '-pak-viewer', 'pak-startup.tab'):
        if option.encode() not in engine:
            raise ValueError(f'Rebuild {binary} with support for {option} before packaging.')
    contents = app / 'Contents'
    macos = contents / 'MacOS'
    macos.mkdir(parents=True)
    # Keep the existing command-line entry point, now provided by the engine.
    game = macos / LAUNCHER
    shutil.copy2(binary, game)
    copy_data(contents / 'Resources', macos=True)
    minimum = bundle_libraries(game, contents / 'Frameworks')
    info = {
        'CFBundleExecutable': LAUNCHER, 'CFBundleIdentifier': IDENTIFIER,
        'CFBundleName': NAME, 'CFBundleDisplayName': NAME, 'CFBundlePackageType': 'APPL',
        'CFBundleIconFile': 'simutrans.icns', 'CFBundleDevelopmentRegion': 'ja',
        'CFBundleShortVersionString': '0.5.0', 'CFBundleVersion': '8',
        'NSHighResolutionCapable': True, 'LSMinimumSystemVersion': minimum,
        'NSHumanReadableCopyright': 'Simutrans contributors, Simutrans 3D contributors. Artistic License.',
    }
    (contents / 'Info.plist').write_bytes(plistlib.dumps(info))
    run('codesign', '--force', '--sign', '-', app)
    run('codesign', '--verify', '--deep', '--strict', app)
    print(f'{NAME} · arm64 · macOS {minimum}+')


def make_zip(release, path, binary):
    # Use the engine build time instead of the repackaging time. Keep Unix
    # execute bits and the UTF-8 filename flag for Japanese filenames.
    epoch = int(os.environ.get('SOURCE_DATE_EPOCH', binary.stat().st_mtime))
    stamp = time.gmtime(max(315532800, epoch))[:6]  # ZIP dates start in 1980
    with ZipFile(path, 'w') as archive:
        for file in sorted([release, *release.rglob('*')]):
            entry = ZipInfo.from_file(file, file.relative_to(release.parent))
            entry.date_time = stamp
            archive.writestr(entry, b'' if file.is_dir() else file.read_bytes(), ZIP_DEFLATED)
    with ZipFile(path) as archive:
        damaged = archive.testzip()
        if damaged:
            raise RuntimeError(f'ZIP checksum failed: {damaged}')


def package(binary, output, archive):
    dest = output / f'{NAME}.app'
    if dest.exists():
        info = plistlib.loads((dest / 'Contents/Info.plist').read_bytes())
        if dest.is_symlink() or info.get('CFBundleIdentifier') != IDENTIFIER:
            raise FileExistsError(f'Refusing to replace an unrelated app: {dest}')
    output.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(dir=output) as temp:
        release = Path(temp) / NAME
        staged = release / dest.name
        assemble(binary, staged)
        if archive:
            shutil.copyfile(GUIDE, release / 'はじめに.txt')
            archive.parent.mkdir(parents=True, exist_ok=True)
            with tempfile.TemporaryDirectory(dir=archive.parent) as zdir:
                zipped = Path(zdir) / archive.name
                make_zip(release, zipped, binary)
                sha = hashlib.sha256(zipped.read_bytes()).hexdigest()
                zipped.replace(archive)
                archive.with_suffix('.zip.sha256').write_text(f'{sha}  {archive.name}\n')
                print(archive)
        old = Path(temp) / 'previous.app'
        if dest.exists():
            dest.rename(old)
        try:
            staged.rename(dest)
        except OSError:
            if old.exists():
                old.rename(dest)
            raise
    print(dest)


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--binary', type=Path, default=ROOT / 'build' / GAME)
    parser.add_argument('--output-dir', type=Path, help='Output folder for the app (and ZIP if specified)')
    group = parser.add_mutually_exclusive_group()
    group.add_argument('--zip', type=Path, help='Output ZIP path')
    group.add_argument('--no-zip', action='store_true', help='Only create the application')
    args = parser.parse_args()
    location = args.output_dir or ROOT / 'build'
    zipfile = args.zip or (args.output_dir or ROOT / 'dist') / ARCHIVE
    package(args.binary, location, None if args.no_zip else zipfile)
