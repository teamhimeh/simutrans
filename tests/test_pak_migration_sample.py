"""Verify the optional pak64 model sample independently of macOS and the game."""
import hashlib
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest
from zipfile import ZipFile

ROOT = Path(__file__).resolve().parents[1]
SCRIPT = ROOT / 'tools/package_pak_migration_sample.py'
SOURCE = ROOT / 'assets/pak3d/starter'
NAME = 'Pak64-Migration-Sample'
ZIP = 'Simutrans-Pak-3D-Migration-Sample.zip'


class Sample(unittest.TestCase):
    def setUp(self):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.output = Path(temp.name) / '配布 例'
        self.pack = self.output / NAME
        self.zip = self.output / ZIP

    def build(self, *options, success=True):
        command = [sys.executable, SCRIPT, '--output-dir', self.output, *options]
        result = subprocess.run(command, capture_output=True, text=True)
        self.assertEqual(result.returncode == 0, success, result.stderr)

    def test_exact_mappings_and_resources(self):
        self.build()
        self.assertEqual((self.pack / 'models.tab').read_text().splitlines(), [
            'Doubledeck_city_bus\tbus-express.obj\t1\t0',
            'BusStop\tbus-stop.obj\t1\t0',
        ])
        files = {'models.tab', 'はじめに.txt', 'LICENSE.txt'}
        for prefix in ('', 'lod/'):
            for name in ('bus-express.obj', 'bus-stop.obj', 'materials.mtl'):
                files.add(prefix + name)
                self.assertEqual((self.pack / prefix / name).read_bytes(), (SOURCE / prefix / name).read_bytes())
            materials = (self.pack / prefix / 'materials.mtl').read_text().splitlines()
            available = {s.split()[1] for s in materials if s.startswith('newmtl ')}
            for obj in (self.pack / prefix).glob('*.obj'):
                lines = obj.read_text().splitlines()
                self.assertIn('mtllib materials.mtl', lines)
                self.assertTrue(any(s.startswith('f ') for s in lines))
                self.assertTrue({s.split()[1] for s in lines if s.startswith('usemtl ')} <= available)
        self.assertEqual((self.pack / 'LICENSE.txt').read_bytes(), (SOURCE / 'LICENSE.txt').read_bytes())
        guide = (self.pack / 'はじめに.txt').read_text()
        self.assertNotIn('同梱の pak64', guide)
        for key in ('pak3d/', '外部の pak64', 'Shift', 'F4', 'F7', 'F8', 'F9', 'Doubledeck_city_bus', 'BusStop', 'CC0'):
            self.assertIn(key, guide)
        with ZipFile(self.zip) as z:
            self.assertIsNone(z.testzip())
            self.assertEqual(z.namelist(), [f'{NAME}/{name}' for name in sorted(files)])
            for name in files:
                self.assertEqual(z.read(f'{NAME}/{name}'), (self.pack / name).read_bytes())
        sha = hashlib.sha256(self.zip.read_bytes()).hexdigest()
        self.assertEqual(self.zip.with_suffix('.zip.sha256').read_text(), f'{sha}  {ZIP}\n')
        note = self.pack / 'private.txt'
        note.write_text('personal notes')
        self.build()
        copy = self.output / 'other/sample.zip'
        self.build('--zip', copy)
        self.assertEqual(copy.read_bytes(), self.zip.read_bytes())
        self.assertEqual(note.read_text(), 'personal notes')

    def test_preserve_edits(self):
        self.build('--no-zip')
        self.assertFalse(self.zip.exists())
        manual = self.pack / 'models.tab'
        manual.write_text('handmade')
        self.build(success=False)
        self.assertEqual(manual.read_text(), 'handmade')
        self.assertFalse(self.zip.exists())

    def test_protect_other_outputs(self):
        self.output.mkdir()
        self.zip.write_bytes(b'previous archive')
        self.build(success=False)
        self.assertEqual(self.zip.read_bytes(), b'previous archive')
        self.assertFalse(self.pack.exists())
        self.build('--zip', self.output / 'Simutrans 3D.app/Contents/sample.zip', success=False)
        self.assertFalse((self.output / 'Simutrans 3D.app').exists())
        self.build('--zip', self.pack / 'inside.zip', success=False)
        self.assertFalse(self.pack.exists())

    def test_protect_symlink(self):
        self.output.mkdir()
        target = self.output / 'original'
        target.mkdir()
        try:
            self.pack.symlink_to(target, target_is_directory=True)
        except OSError as error:
            self.skipTest(str(error))
        self.build('--no-zip', success=False)
        self.assertTrue(self.pack.is_symlink())
        self.assertEqual(list(target.iterdir()), [])


if __name__ == '__main__':
    unittest.main()
