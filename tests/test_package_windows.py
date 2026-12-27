"""Check full and EXE-only Windows releases on any host using synthetic PE signatures."""
import hashlib
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest
from unittest.mock import patch
import zipfile

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT))
from tools import package_windows

PE_X64 = b'MZ' + bytes(58) + (64).to_bytes(4, 'little') + b'PE\0\0\x64\x86'
ENGINE = PE_X64 + b'-pak-sprites -classic-2d -pak-viewer config/pak-startup.tab'


class WindowsPackageTest(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.root = Path(tmp.name)
        self.bin = self.root / 'ビルド x64'
        (self.bin / 'licenses').mkdir(parents=True)
        (self.bin / 'licenses/runtime.txt').write_bytes(b'Notice')
        (self.bin / 'simutrans-3d.exe').write_bytes(ENGINE)
        (self.bin / 'SDL3.dll').write_bytes(PE_X64)
        self.output = self.root / 'dist/game.zip'

    def package(self, *options):
        return subprocess.run([sys.executable, ROOT / 'tools/package_windows.py',
                               '--bin-dir', self.bin, '--output', self.output, *options],
                              capture_output=True, cwd=self.root)

    def test_only_integrated_build(self):
        for arg in ('--viewer', '--without-world', '--source', '--models'):
            result = self.package(arg)
            self.assertNotEqual(result.returncode, 0)
            self.assertIn(arg.encode(), result.stderr)
            self.assertFalse(self.output.exists())
        # Earlier engines understand the switches but skip the startup menu.
        (self.bin / 'simutrans-3d.exe').write_bytes(PE_X64 + b'-pak-sprites -classic-2d -pak-viewer')
        for options in ((), ('--exe-only',)):
            result = self.package(*options)
            self.assertNotEqual(result.returncode, 0)
            self.assertIn(b'pak-startup.tab', result.stderr)
            self.assertFalse(self.output.exists())

    def test_exe_only_archive(self):
        report = b'\tDLL Name: KERNEL32.dll\r\n\tDLL Name: api-ms-win-crt-runtime-l1-1-0.dll\r\n'
        with patch('subprocess.check_output', return_value=report):
            package_windows.package(self.bin, self.output, exe_only=True)
        with zipfile.ZipFile(self.output) as archive:
            self.assertEqual(archive.namelist(), ['simutrans-3d.exe'])
            self.assertEqual(archive.read('simutrans-3d.exe'), ENGINE)
        digest = hashlib.sha256(self.output.read_bytes()).hexdigest()
        self.assertEqual(self.output.with_suffix('.zip.sha256').read_text(), f'{digest}  game.zip\n')

    def test_exe_only_requires_system_imports(self):
        self.output.parent.mkdir()
        self.output.write_bytes(b'previous')
        for dll in ('SDL3.dll', 'libstdc++-6.dll', 'libwinpthread-1.dll', ''):
            report = f'DLL Name: kernel32.dll\nDLL Name: {dll}\n'.encode() if dll else b''
            with self.subTest(dll=dll), patch('subprocess.check_output', return_value=report):
                with self.assertRaises(ValueError) as error:
                    package_windows.package(self.bin, self.output, exe_only=True)
                self.assertIn(dll.lower() or 'Could not read', str(error.exception))
                self.assertEqual(self.output.read_bytes(), b'previous')

    def test_runtime_errors_keep_last_archive(self):
        self.output.parent.mkdir()
        self.output.write_bytes(b'previous')
        (self.bin / 'SDL3.dll').unlink()
        result = self.package()
        self.assertNotEqual(result.returncode, 0)
        self.assertIn(b'SDL3.dll', result.stderr)
        (self.bin / 'SDL3.dll').write_bytes(PE_X64)
        (self.bin / 'runtime.DLL').write_bytes(PE_X64[:-2] + b'\x4c\x01')
        result = self.package()
        self.assertNotEqual(result.returncode, 0)
        self.assertIn(b'x64 Windows binary', result.stderr)
        self.assertEqual(self.output.read_bytes(), b'previous')

    def test_archive(self):
        (self.bin / 'runtime.DLL').write_bytes(PE_X64)
        (self.bin / 'settings.xml').write_bytes(b'Private')
        (self.bin / 'save').mkdir()
        (self.bin / 'save/private.sve').write_bytes(b'Private')
        (self.bin / 'pak').mkdir()
        (self.bin / 'pak/ground.Outside.pak').write_bytes(b'Private')
        result = self.package()
        self.assertEqual(result.returncode, 0, result.stderr)
        digest = hashlib.sha256(self.output.read_bytes()).hexdigest()
        self.assertEqual(self.output.with_suffix('.zip.sha256').read_text(), f'{digest}  game.zip\n')
        with zipfile.ZipFile(self.output) as archive:
            self.assertIsNone(archive.testzip())
            names = archive.namelist()
            self.assertTrue(all(n.startswith('simutrans/') for n in names))
            self.assertEqual(len(names), len({n.casefold() for n in names}))
            self.assertEqual(archive.read('simutrans/config/pak-startup.tab'), b'')
            self.assertEqual(archive.read('simutrans/simutrans-3d.exe'), ENGINE)
            for name in ('SDL3.dll', 'runtime.DLL', 'licenses/runtime.txt', 'licenses/SDL3-LICENSE.txt',
                         'font/m+10r.bdf', 'themes/themes.tab', 'themes/modern.pak', 'license_squirrel.txt',
                         'pak3d/cabs/cab.tab', 'pak3d/cabs/rail-panel.obj', 'pak3d/rules/reconstruction.rules'):
                self.assertIn('simutrans/' + name, names)
            cab_dir = 'simutrans/pak3d/cabs/'
            self.assertEqual(archive.read(cab_dir + 'cab.tab'), (ROOT / 'assets/pak3d/cabs/cab.tab').read_bytes())
            expected_cabs = {'cab.tab'} | {kind + suffix for kind in ('rail', 'road', 'ship', 'aircraft')
                                           for suffix in ('.obj', '.mtl', '-panel.obj', '-panel.mtl')}
            self.assertEqual({n for n in names if n.startswith(cab_dir) and not n.endswith('/')},
                             {cab_dir + n for n in expected_cabs})
            rules = 'simutrans/pak3d/rules/'
            self.assertEqual({n: archive.read(n) for n in names if n.startswith(rules) and not n.endswith('/')},
                             {rules + p.name: p.read_bytes() for p in (ROOT / 'assets/pak3d/rules').glob('*.rules')})
            for name in names:
                self.assertFalse(name.startswith(('simutrans/pak/', 'simutrans/save/')))
                self.assertFalse(name.lower().endswith(('models.tab', '.sve', '.xml', '.log', '.ds_store')))
                if name.endswith('.pak'):
                    self.assertTrue(name.startswith('simutrans/themes/'))
                if name.endswith(('.obj', '.mtl')):
                    self.assertTrue(name.startswith('simutrans/pak3d/cabs/'))
            conf = archive.read('simutrans/config/simuconf.tab').decode('utf-8').splitlines()
            self.assertEqual([line for line in conf if line.partition('=')[0].strip() == 'singleuser_install'],
                             ['singleuser_install = 1'])
            self.assertFalse(any(line.partition('=')[0].strip() in ('pak_file_path', 'viewer_save', 'light_viewer')
                                 for line in conf))
            readme = archive.read('simutrans/README-Windows.txt').decode('utf-8-sig')
            self.assertEqual(readme.replace('\r\n', '\n'), (ROOT / 'docs/PAK3D_FROM_2D.txt').read_text(encoding='utf-8'))


if __name__ == '__main__':
    unittest.main()
