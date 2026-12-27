# Simutrans Pak 3D

Simutrans OTRP に3D表示を追加した macOS・Windows 向けの本体です。起動時に表示モードを選び、その先は標準のpakセット選択、言語選択、新規ゲーム、ロードの流れを使います。

| 起動モード | 表示 | シミュレーション | 保存 |
| --- | --- | --- | --- |
| 2D | 通常の2D。3Dモデルは読み込まない | 通常 | 可 |
| 3D viewer | 3D | 運行の観察用。旅客・貨物の流動や収支計算などを停止 | 不可 |
| 3D | 3D | 通常 | 可 |

## 起動

1. OS に合った ZIP を書き込み可能なフォルダーに展開します。macOS は `dist/Simutrans-Pak-3D-macOS-arm64.zip`、Windows は `dist/Simutrans-Pak-3D-Windows-x64.zip` です。
2. 展開したpakセットを `Simutrans Pak 3D.app` または `simutrans-3d.exe` の隣に置きます。各pakフォルダーの直下に `ground.Outside.pak` と `config/` が必要です。配布ZIPにpakセットやセーブは含みません。
3. 本体を起動し、モードを選んで「次へ」を押します。標準の一覧が表示されたら使うpakを選びます。アドオンがある場合は「Load with addons」も選べます。アドオンなしでpakが1つだけなら通常は自動選択されます。
4. 既存の街は `save/` に置いた `.sve` をゲーム内でロードします。アプリの隣にある `simutrans/` も従来のユーザー用pak配置先です。

配布版・検証環境は `singleuser_install = 1` です。設定、セーブ、スクリーンショット、pakごとの自動保存は本体の隣に置かれます。旧版のユーザー領域は変更しません。Mac では署名された .app の外にデータを置きます。

## 3D表示

3Dの両モードは既存の2D画像から立体を組み立てます。運河・路面軌道・橋にはpakの画像を使います。対象のpakフォルダー内の `pak3d/` に個別モデルと `models.tab` を置くと、対応するものから順に切り替わります。鉄道・道路・船舶・航空機の共通運転台を収録しており、車種別の運転台も外部データで追加できます。

- WASD、Q、E で移動し、右ドラッグで見回します。F7 は乗り物図鑑、Shift＋F7 は建物図鑑、追跡中の F5 は運転席です。
- F4 でモデルを再読込し、F9 で2D画像からの復元表示と比較できます。F10 は表示の切替で、起動モードの制限は変わりません。

本体の表示規則は全セット共通です。オブジェクトの内部名に依存する補助情報は、各セットの `pak3d/rules/` に置きます。画像だけから判断できない部材の組み合わせや寸法を、ほかのセットに影響させずに指定できます。

[操作ガイド](docs/PAK3D_FROM_2D.txt) ・ [3Dモデルの導入と検証](docs/PAK_SPRITES.md) ・ [表示規則](docs/DISPLAY_RULES.md) ・ [運転台](docs/CAB_PACK.md) ・ [OBJの形式](docs/PAK3D.md)

## ビルドと検証

### macOS 13以降、Appleシリコン

```sh
brew install sdl3 zstd libpng
make
make run
```

`build/Simutrans Pak 3D.app` と配布ZIPを生成します。`make package` はビルド済み本体を再包装します。`make pak-sprites` も同じ本体を作ります。

### Windows x64

MSYS2 の MINGW64 シェルで実行します。

```sh
pacman -S --needed make tar curl mingw-w64-x86_64-{gcc,binutils,python,zlib,bzip2,libpng,zstd}
bash tools/build_windows.sh
```

既存の Windows 版を更新するための EXE だけを配布する場合は、上記の依存パッケージに CMake と Ninja を追加し、次のコマンドを実行します。

```sh
pacman -S --needed mingw-w64-x86_64-{cmake,ninja}
bash tools/build_windows.sh --exe-only
```

SDL3 を静的リンクし、EXE のインポート一覧に Windows 標準以外の DLL が含まれていないことを確認してから、`dist/` に更新用 ZIP と `.sha256` を生成します。v64.2 のファイル名は `sim-Win64-3D-OTRPv64_2.exe.zip` です。

ZIP 直下の `simutrans-3d.exe` を既存の Simutrans Pak 3D フォルダーに上書きします。`SDL3.dll` は不要です。モード選択用の `config/pak-startup.tab` などのゲームデータと pak セットは既存のものを使います。

### 検証と追加データ

- `make test` で単体テストとパッケージの検査を実行します。外部pakセットの設置は不要です。
- 外部pak64との建物の比較も行う場合は `python3 tools/validate_places.py --pak /path/to/pak64` を実行します。
- `make pak-sample` で車両と停留所の3Dモデルを試すためのサンプルを作成します。対応する外部pakセットは別途用意してください。
- `make pak-definitions` で標準の表示規則、共通運転台、編集用の資料を `dist/Simutrans-Pak-3D-Definitions.zip` にまとめます。

[起動と互換性](docs/STARTUP.md) ・ [実装](docs/ARCHITECTURE.md) ・ [ライセンス](LICENSE.txt) ・ [使用素材](THIRD_PARTY.md)
