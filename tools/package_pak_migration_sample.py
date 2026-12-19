#!/usr/bin/env python3
"""Make an optional two-model pak64 example, independent of the application."""
import argparse
import hashlib
from io import BytesIO
from pathlib import Path
import tempfile
from zipfile import ZIP_DEFLATED, ZipFile, ZipInfo

ROOT = Path(__file__).resolve().parents[1]
SOURCE = ROOT / 'assets/pak3d/starter'
NAME = 'Pak64-Migration-Sample'
ARCHIVE = 'Simutrans-Pak-3D-Migration-Sample.zip'
MANIFEST = 'Doubledeck_city_bus\tbus-express.obj\t1\t0\nBusStop\tbus-stop.obj\t1\t0\n'
GUIDE = """Simutrans Pak 3D　バスと停留所のモデルを試す

用意した外部の pak64 で、二階建て市内バスとバス停の見た目だけを置き換えます。
ほかの車両や建物は引き続き pak の画像から組み立てられます。

配置する
使いたい pak64 セットのフォルダー内に pak3d/ を作り、その中に展開済みの
Pak64-Migration-Sample フォルダーを置きます。F8 で開く場所は全セットの共通追加先です。
Simutrans Pak 3D を起動し、3Dモードまたは3D viewerモードを選んで
対象の pak64 を開きます。すでに開いている場合は F4 で反映します。
外すときは、このフォルダーを別の場所へ移して F4 を押します。

違いを見る
F7 の乗り物図鑑で Doubledeck_city_bus、Shift＋F7 の建物図鑑で BusStop を
探します。一覧で対象をクリックし、F9 で個別モデルと pak 画像からの立体を
切り替えてください。Mac の設定によっては fn キーも一緒に押します。

models.tab の各行は、内部名、OBJ ファイル名、倍率、向きの補正角（度）の順です。
コピーした方で片方の行頭に # を付けて保存し、F4 を押すと、もう一方だけに
モデルを適用できます。モデル、遠景用モデル、材質は CC0 1.0 です（LICENSE.txt）。
"""


def sample_files():
    files = {'models.tab': MANIFEST.encode(), 'はじめに.txt': GUIDE.encode(),
             'LICENSE.txt': (SOURCE / 'LICENSE.txt').read_bytes()}
    for prefix in ('', 'lod/'):
        for name in ('bus-express.obj', 'bus-stop.obj', 'materials.mtl'):
            files[prefix + name] = (SOURCE / prefix / name).read_bytes()
    return files


def zip_bytes(files):
    buffer = BytesIO()
    with ZipFile(buffer, 'w') as bundle:
        for name, data in sorted(files.items()):
            # ZipInfo defaults to a fixed timestamp. No build paths or metadata.
            entry = ZipInfo(f'{NAME}/{name}')
            entry.create_system = 3
            entry.external_attr = 0o100644 << 16
            bundle.writestr(entry, data, ZIP_DEFLATED)
    return buffer.getvalue()


def unchanged(path, data):
    return (not path.is_symlink() and path.is_file() and path.stat().st_size == len(data)
            and path.read_bytes() == data)


def package(output, archive):
    folder = output / NAME
    files = sample_files()
    downloads = {}
    if archive:
        if folder.resolve() in (archive.resolve(), *archive.resolve().parents):
            raise ValueError('ZIP はサンプルのフォルダー外に保存してください。')
        data = zip_bytes(files)
        downloads[archive] = data
        downloads[Path(str(archive) + '.sha256')] = (
            f'{hashlib.sha256(data).hexdigest()}  {archive.name}\n'.encode())

    # A sample is likely to be edited. Reuse identical outputs, but never
    # replace an existing file, directory, symlink or signed app's contents.
    for path in (folder, *downloads):
        if any(p.suffix.lower() == '.app' for p in path.resolve().parents):
            raise ValueError(f'アプリの中には出力できません。{path}')
        if path.is_symlink():
            raise FileExistsError(path)
    if folder.exists():
        # Finder metadata or personal notes stay in place. The ZIP is built
        # exclusively from the source allowlist, never from a directory walk.
        if (not folder.is_dir() or (folder / 'lod').is_symlink() or
                any(not unchanged(folder / name, data) for name, data in files.items())):
            raise FileExistsError(folder)
    for path, data in downloads.items():
        if path.exists() and not unchanged(path, data):
            raise FileExistsError(path)

    if not folder.exists():
        output.mkdir(parents=True, exist_ok=True)
        with tempfile.TemporaryDirectory(dir=output) as tmp:
            staged = Path(tmp) / NAME
            (staged / 'lod').mkdir(parents=True)
            for name, data in files.items():
                (staged / name).write_bytes(data)
            staged.rename(folder)
    print(folder)
    for path, data in downloads.items():
        if not path.exists():
            path.parent.mkdir(parents=True, exist_ok=True)
            with path.open('xb') as stream:
                stream.write(data)
        print(path)


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--output-dir', type=Path, help='Parent folder for the sample and ZIP')
    group = parser.add_mutually_exclusive_group()
    group.add_argument('--zip', type=Path, help='Output ZIP path')
    group.add_argument('--no-zip', action='store_true', help='Only create the sample folder')
    args = parser.parse_args()
    archive = args.zip or (args.output_dir or ROOT / 'dist') / ARCHIVE
    try:
        package(args.output_dir or ROOT / 'build', None if args.no_zip else archive)
    except FileExistsError as error:
        parser.error(f'既存のデータを保護しました。--output-dir で別の場所を指定してください。{error}')
    except (OSError, ValueError) as error:
        parser.error(str(error))
