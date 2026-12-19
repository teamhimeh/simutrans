#!/usr/bin/env python3
"""Package the three-mode Simutrans Pak 3D application for Windows x64."""
import argparse
import hashlib
from pathlib import Path
import tempfile
import zipfile

if __package__:
    from .pak3d_resources import copy_data
else:
    from pak3d_resources import copy_data

ROOT = Path(__file__).resolve().parents[1]
DEFAULT_BIN = ROOT / 'build/windows/bin'
DEFAULT_ZIP = ROOT / 'dist/Simutrans-Pak-3D-Windows-x64.zip'
EXE = 'simutrans-3d.exe'


def check_x64(path):
    with path.open('rb') as f:
        header = f.read(64)
        f.seek(int.from_bytes(header[60:64], 'little'))
        if header[:2] != b'MZ' or f.read(6) != b'PE\0\0\x64\x86':
            raise ValueError(f'Expected an x64 Windows binary: {path}')


def package(bin_dir, output):
    # Older binaries silently bypass the startup screen, even with new data.
    check_x64(bin_dir / EXE)
    engine = (bin_dir / EXE).read_bytes()
    for option in ('-pak-sprites', '-classic-2d', '-pak-viewer', 'pak-startup.tab'):
        if option.encode() not in engine and option.encode('utf-16-le') not in engine:
            raise ValueError(f'Rebuild {bin_dir / EXE} with support for {option} before packaging.')

    # Only the application, DLLs and notices can come from the build directory.
    files = {EXE: bin_dir / EXE}
    for dll in bin_dir.iterdir():
        if dll.suffix.lower() == '.dll' and not dll.name.startswith('.') and not dll.is_symlink():
            check_x64(dll)
            files[dll.name] = dll
    if 'sdl3.dll' not in {name.casefold() for name in files}:
        raise FileNotFoundError(bin_dir / 'SDL3.dll')

    def add_tree(source, target=''):
        if not source.is_dir():
            raise FileNotFoundError(source)
        for path in source.rglob('*'):
            relative = path.relative_to(source)
            if any(p.startswith('.') for p in relative.parts):
                continue
            suffix = path.suffix.lower()
            if suffix in ('.log', '.bak', '.tmp', '.exe', '.dll', '.xml', '.sve') or path.is_symlink():
                continue
            dest = (Path(target) / relative).as_posix()
            if suffix == '.pak' and not dest.startswith('themes/'):
                continue
            if path.is_file():
                files[dest] = path

    add_tree(bin_dir / 'licenses', 'licenses')
    output.parent.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(dir=output.parent) as tmp:
        resources = Path(tmp) / 'resources'
        copy_data(resources)
        if (resources / 'simutrans/pak').exists():
            raise ValueError('The application must not bundle a pakset')
        add_tree(resources / 'simutrans')
        add_tree(resources / 'Licenses', 'licenses')
        if 'config/pak-startup.tab' not in files:
            raise FileNotFoundError(resources / 'simutrans/config/pak-startup.tab')
        guide = (resources / 'はじめに.txt').read_text(encoding='utf-8')
        files['README-Windows.txt'] = guide.replace('\n', '\r\n').encode('utf-8-sig')
        if len({name.casefold() for name in files}) != len(files):
            raise ValueError('File names collide on a case-insensitive Windows volume')

        archive = Path(tmp) / output.name
        with zipfile.ZipFile(archive, 'w', compression=zipfile.ZIP_DEFLATED) as z:
            for name, source in sorted(files.items()):
                if isinstance(source, bytes):
                    z.writestr('simutrans/' + name, source)
                else:
                    z.write(source, 'simutrans/' + name)
        digest = hashlib.sha256(archive.read_bytes()).hexdigest()
        checksum = archive.with_name(archive.name + '.sha256')
        checksum.write_text(f'{digest}  {archive.name}\n', encoding='utf-8')
        archive.replace(output)
        checksum.replace(output.with_name(checksum.name))


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--bin-dir', type=Path, default=DEFAULT_BIN,
                        help='Directory containing simutrans-3d.exe, its DLLs and licenses/')
    parser.add_argument('--output', type=Path, default=DEFAULT_ZIP)
    args = parser.parse_args()
    package(args.bin_dir, args.output)
    print(args.output)
