"""macOS packaging and launch tests. No WindowServer, game, or personal saves required."""
import hashlib
import os
from pathlib import Path
import platform
import plistlib
import subprocess
import sys
import tempfile
import unittest
from zipfile import ZipFile

ROOT = Path(__file__).resolve().parents[1]
NAME = 'Simutrans Pak 3D'
PACKAGE = ROOT / 'tools/package_pak3d_from_2d.py'
COMMON_CABS = {'cab.tab'} | {name + ext for name in ('rail', 'road', 'ship', 'aircraft')
                             for ext in ('.obj', '.mtl', '-panel.obj', '-panel.mtl')}


def run(*command, **kwargs):
    return subprocess.check_output(command, **kwargs, text=True, stderr=subprocess.PIPE).splitlines()


def value(args, key):
    return args[args.index(key) + 1]


def make_pak(pak):
    (pak / 'config').mkdir(parents=True)
    for name in ('ground.Outside.pak', 'config/menuconf.tab', 'config/cityrules.tab'):
        (pak / name).touch()
    return pak


class CabPackages(unittest.TestCase):
    def test_standalone_cabs_and_definitions(self):
        with tempfile.TemporaryDirectory() as temp:
            out = Path(temp) / '配布先'
            run(sys.executable, ROOT / 'tools/package_display_rules.py', '--output-dir', out)
            archive = out / 'Simutrans-Pak-3D-Definitions.zip'
            checksum = archive.with_suffix('.zip.sha256')
            self.assertEqual(set(out.iterdir()), {archive, checksum})
            self.assertEqual(checksum.read_text(), f'{hashlib.sha256(archive.read_bytes()).hexdigest()}  {archive.name}\n')
            with ZipFile(archive) as full:
                self.assertIsNone(full.testzip())
                rules = {'pak3d/rules/' + p.name: p.read_bytes()
                         for p in (ROOT / 'assets/pak3d/rules').glob('*.rules')}
                self.assertTrue(rules)
                cabs = {'pak3d/cabs/' + name: (ROOT / 'assets/pak3d/cabs' / name).read_bytes()
                        for name in COMMON_CABS}
                self.assertEqual({p: full.read(p) for p in full.namelist() if p.startswith('pak3d/')},
                                 {**rules, **cabs})
                manifest = full.read('pak3d/cabs/cab.tab').decode('utf-8').splitlines()
                selectors = [row.split()[0] for row in manifest if row.strip() and not row.startswith('#')]
                self.assertCountEqual(selectors, ['@rail', '@road', '@ship', '@aircraft'])
                self.assertEqual(full.read('docs/PAK3D_FROM_2D.txt'), (ROOT / 'docs/PAK3D_FROM_2D.txt').read_bytes())


@unittest.skipUnless(sys.platform == 'darwin' and platform.machine() == 'arm64', 'Apple silicon')
class Distribution(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        scratch = ROOT / 'build/pak-dist-dev'
        scratch.mkdir(parents=True, exist_ok=True)
        temp = tempfile.TemporaryDirectory(dir=scratch)
        cls.addClassCleanup(temp.cleanup)
        cls.base = base = Path(temp.name)
        cls.old = base / 'Simutrans 3D.app/Contents/MacOS/simutrans-3d'
        cls.old.parent.mkdir(parents=True)
        cls.old.write_text('existing application')
        cls.pak = make_pak(base / '外部データ/pak')
        cls.env = {k: v for k, v in os.environ.items() if not k.startswith('PAK_TEST_')}
        cls.env.update(CFFIXED_USER_HOME=str(base), HOME=str(base))
        # Package the real startup state machine with scripted UI responses.
        # Both CLI and Finder tests run the same signed entry point.
        driver = base / 'pak-startup-driver'
        run('clang++', '-std=c++17', ROOT / 'tests/pak_startup_driver.cc', '-o', driver)
        cls.build = [sys.executable, PACKAGE, '--binary', driver, '--output-dir', base]
        run(*cls.build)
        cls.app = base / (NAME + '.app')
        cls.launch = cls.app / 'Contents/MacOS/launch-pak-3d'

    def assert_paths(self, args, pak=None, app=None):
        self.assertEqual(Path(value(args, '-set_workdir')), (app or self.app) / 'Contents/Resources/simutrans')
        if pak is None:
            self.assertNotIn('-set_pakdir', args)
        else:
            self.assertEqual(value(args, '-set_pakdir'), str(pak.resolve()))
        self.assertNotIn('-objects', args)

    def test_rebuild_and_relocate(self):
        archive = next(self.base.glob('*.zip'))
        digest = hashlib.sha256(archive.read_bytes()).hexdigest()
        run(*self.build)
        self.assertEqual(digest, hashlib.sha256(archive.read_bytes()).hexdigest())
        self.assertEqual(digest, archive.with_suffix('.zip.sha256').read_text().split()[0])
        self.assertEqual(self.old.read_text(), 'existing application')
        with ZipFile(archive) as z:
            self.assertIn(f'{NAME}/はじめに.txt', z.namelist())
            info = plistlib.loads(z.read(f'{NAME}/{NAME}.app/Contents/Info.plist'))
            self.assertEqual((info['CFBundleShortVersionString'], info['CFBundleVersion']),
                             ('0.5.0', '8'))
            self.assertEqual(info['CFBundleExecutable'], self.launch.name)
            self.assertNotIn(f'{NAME}/{NAME}.app/Contents/MacOS/simutrans-pak-3d', z.namelist())
            prefix = f'{NAME}/{NAME}.app/Contents/Resources/'
            self.assertIn(prefix + 'simutrans/config/pak-startup.tab', z.namelist())
            config = z.read(prefix + 'simutrans/config/simuconf.tab').decode('utf-8').splitlines()
            self.assertEqual([v.strip() for k, _, v in (line.partition('=') for line in config)
                              if k.strip() == 'singleuser_install'], ['1'])
            cab_dir = prefix + 'simutrans/pak3d/cabs/'
            expected = {cab_dir + name for name in COMMON_CABS}
            self.assertEqual(z.read(cab_dir + 'cab.tab'), (ROOT / 'assets/pak3d/cabs/cab.tab').read_bytes())
            rules = list((ROOT / 'assets/pak3d/rules').glob('*.rules'))
            self.assertIn('bridges.rules', {p.name for p in rules})
            for path in rules:
                name = prefix + 'simutrans/pak3d/rules/' + path.name
                self.assertEqual(z.read(name), path.read_bytes())
                expected.add(name)
            self.assertEqual({f for f in z.namelist() if not f.endswith('/') and
                              ('/pak3d/' in f or f.endswith(('.obj', '.mtl', 'models.tab', 'cab.tab')))},
                             expected)
            self.assertFalse(any(p.startswith(prefix + 'simutrans/pak/') for p in z.namelist()))
            self.assertFalse(any(p.endswith('/ground.Outside.pak') for p in z.namelist()))
        run('ditto', '-xk', archive, self.base / 'moved')
        moved = self.base / 'moved' / NAME / self.app.name
        run('codesign', '--verify', '--strict', '--deep', moved)
        args = run(moved / 'Contents/MacOS/launch-pak-3d', '--pak', self.pak, '-mcp-port', '8888',
                   env=self.env)
        self.assertNotIn('-scenario', args)
        self.assertEqual(value(args, '-mcp-port'), '8888')
        self.assert_paths(args, self.pak, moved)
        self.assertEqual(Path(value(args, '-set_userdir')), moved.parent)
        self.assertNotIn('-pak-models', args)
        self.assertNotIn('-pak-images-only', args)
        self.assertFalse((moved.parent / 'pak3d').exists())
        self.assertFalse((moved.parent / 'save').exists())

    def test_old_engine_rejected_before_replacing_app(self):
        stale = self.base / 'stale-engine'
        launcher = self.launch.read_bytes()
        for features, missing in ((b'-pak-sprites', b'-classic-2d'),
                                  (b'-pak-sprites -classic-2d', b'-pak-viewer'),
                                  (b'-pak-sprites -classic-2d -pak-viewer', b'pak-startup.tab')):
            stale.write_bytes(features)
            with self.assertRaises(subprocess.CalledProcessError) as result:
                run(sys.executable, PACKAGE, '--binary', stale, '--output-dir', self.base)
            self.assertIn(missing.decode(), result.exception.stderr)
            self.assertEqual(self.launch.read_bytes(), launcher)

    def assert_mode(self, args, name):
        self.assertEqual('-classic-2d' in args, name == '2d')
        self.assertEqual('-pak-viewer' in args, name == 'viewer')
        self.assertEqual('-pak-sprites' in args, name != '2d')
        if name == '2d':
            self.assertNotIn('-pak-models', args)
            self.assertNotIn('-pak-images-only', args)

    def test_mode_before_standard_pak_selection(self):
        for mode in ('2d', 'viewer', '3d'):
            with self.subTest(mode=mode):
                env = dict(self.env, PAK_TEST_TRACE='1', PAK_TEST_MODE=mode)
                args = run(self.launch, env=env)
                self.assertEqual(args[0], 'mode')
                self.assertEqual(run(self.launch, '-psn_0_2', env=env), args)
                self.assertEqual(run(self.launch, '--mode', mode, env=env), args[1:])
                self.assert_mode(args, mode)
                self.assert_paths(args)
                self.assertEqual(Path(value(args, '-set_userdir')), self.app.parent)
                for flag in ('-addons', '-noaddons', '-lang', '-load', '-scenario', '-pause', '-pak-models'):
                    self.assertNotIn(flag, args)
        cancel = self.base / 'cancelled-mode'
        env = dict(self.env, PAK_TEST_TRACE='1', PAK_TEST_MODE='cancel')
        self.assertEqual(run(self.launch, '--profile', cancel, '--choose-mode', env=env), ['mode'])
        self.assertFalse(cancel.exists())

    def test_explicit_cli_options(self):
        for flag in ('-addons', '-noaddons'):
            with self.subTest(flag=flag):
                args = run(self.launch, '--pak', self.pak, flag, '-lang', 'en', env=self.env)
                self.assert_paths(args, self.pak)
                self.assertEqual([a for a in args if a in ('-addons', '-noaddons')], [flag])
                self.assertEqual(value(args, '-lang'), 'en')
                self.assertEqual(args.count('-lang'), 1)

    def test_mode_cli_and_import_isolation(self):
        profile = self.base / 'mode-test-profile'
        cmd = [self.launch, '--profile', profile, '--pak', self.pak]
        for options in (('--mode',), ('--mode', 'bad'), ('--mode', 'viewer', '--mode', '3d'),
                        ('--mode', 'viewer', '--choose-mode'), ('--choose-models',), ('--choose-pak',),
                        ('--mode', '2d', '--models', self.base), ('--mode', '2d', '--sprites-only'),
                        ('--mode', '2d', '-pak-sprites'), ('--mode', '2d', '-pak-viewer')):
            with self.assertRaises(subprocess.CalledProcessError):
                run(*cmd, *options, env=self.env)
        self.assertFalse(profile.exists())
        for name in ('2d', 'viewer', '3d'):
            args = run(*cmd, '--mode', name, env=self.env)
            self.assert_mode(args, name)
            self.assertNotIn('-scenario', args)
            self.assertEqual((profile / 'pak3d').is_dir(), name != '2d')
        self.assertEqual(run(*cmd, env=self.env), run(*cmd, '--mode', '3d', env=self.env))
        sprites = run(*cmd, '--mode', 'viewer', '--sprites-only', env=self.env)
        self.assert_mode(sprites, 'viewer')
        self.assertIn('-pak-images-only', sprites)
        normal = self.base / 'プレイ用.sve'
        normal.write_bytes(b'ordinary')
        viewer = self.base / '閲覧用.sve'
        viewer.write_bytes(b'viewing')
        regular = run(*cmd, '--mode', '2d', '--save', normal, env=self.env)
        viewed = run(*cmd, '--mode', 'viewer', '--save', viewer, env=self.env)
        self.assertNotEqual(value(regular, '-load'), value(viewed, '-load'))
        for args, original in ((regular, normal), (viewed, viewer)):
            self.assertIn('-pause', args)
            self.assertNotIn('-scenario', args)
            self.assertEqual((profile / 'save' / value(args, '-load')).read_bytes(), original.read_bytes())
        autosave = profile / 'autosave-pak.sve'
        autosave.write_bytes(b'previous state')
        resumed = run(*cmd, '--mode', 'viewer', env=self.env)
        self.assertNotIn('-scenario', resumed)
        self.assertEqual(autosave.read_bytes(), b'previous state')
        self.assert_mode(resumed, 'viewer')

    def test_portable_save_import(self):
        original = self.base / '元データ.sve'
        original.write_bytes(b'first')
        named = self.base / 'save' / original.name
        named.parent.mkdir(exist_ok=True)
        named.write_bytes(b'my own save')
        args = run(self.launch, '--pak', self.pak, '--save', original, env=self.env)
        self.assert_paths(args, self.pak)
        self.assertEqual(Path(value(args, '-set_userdir')), self.base)
        imported = self.base / 'save' / value(args, '-load')
        self.assertEqual(imported.read_bytes(), b'first')
        self.assertFalse(imported.samefile(original))
        self.assertEqual(named.read_bytes(), b'my own save')
        self.assertEqual(original.read_bytes(), b'first')
        with self.assertRaises(subprocess.CalledProcessError):
            run(self.launch, '--pak', self.base, env=self.env)
        run('codesign', '--verify', '--deep', '--strict', self.app)

    def test_one_time_models(self):
        root = self.base / '借りたモデル/pak3d'
        pack = root / '車両 A'
        pack.mkdir(parents=True)
        (pack / 'models.tab').write_text('example-train train.obj 1 0')
        (pack / 'train.obj').write_text('# test')
        profile = self.base / 'one-time profile'
        local = profile / 'pak3d'
        cmd = [self.launch, '--profile', profile, '--pak', self.pak]
        for folder in (root, pack):
            args = run(*cmd, '--models', folder.relative_to(self.base), env=self.env, cwd=self.base)
            self.assertEqual(value(args, '-pak-models'), str(folder.resolve()))
            self.assertNotIn('-pak-images-only', args)
            self.assertFalse(local.is_symlink())
            self.assertEqual(list(local.iterdir()), [])
        (local / 'models.tab').write_text('private')
        normal = run(*cmd, env=self.env)
        self.assertNotIn('-pak-models', normal)
        self.assertNotIn('-pak-images-only', normal)
        only = run(*cmd, '--sprites-only', env=self.env)
        self.assertIn('-pak-images-only', only)
        self.assertNotIn('-pak-models', only)
        self.assertEqual((local / 'models.tab').read_text(), 'private')
        self.assertEqual((pack / 'models.tab').read_text(), 'example-train train.obj 1 0')
        self.assertFalse(any(p.is_symlink() for p in profile.rglob('*')))
        for args in (('--models',), ('--models', pack / 'models.tab'),
                     ('--models', root.parent), ('--models', root, '--sprites-only')):
            with self.assertRaises(subprocess.CalledProcessError):
                run(*cmd, *args, env=self.env)


if __name__ == '__main__':
    unittest.main()
