# AI エージェント向けの手引き

PR の出し方・触らないファイル・よくある見落とし・テストとレビューの決まりは [CONTRIBUTING.md](.github/CONTRIBUTING.md) にあります。作業の前に読んでください。

## ソースの場所

本家 Simutrans の今の構成（`src/simutrans/…`）とは違います。本家のパスで探さず、ファイル名で検索してください。

- ルートの直下: `simworld.cc`・`simconvoi.cc`・`simhalt.cc`・`simtool.cc` などと、`boden/`（地面と道。道は `boden/wege/`）・`vehicle/`・`obj/`・`player/`・`gui/`・`dataobj/`・`descriptor/`・`bauer/`・`network/`・`display/`・`sys/`・`utils/`
- Squirrel: `script/`（API のバインディングは `script/api/`）
- `simutrans/` はゲームと一緒に配るデータの置き場です。Squirrel の共通スクリプトは `simutrans/script/` にあります。
- コードの全体像（英語）: [documentation/about-the-code.txt](documentation/about-the-code.txt)

## ビルド

ルートの `Makefile` を使います。依存パッケージと設定の例は `.github/workflows/` と `.github/build*.sh` にあります。`config.default` は git の管理外です。

- Linux: `config.default` が無いときだけ `autoconf && ./configure` を実行し（あると上書きされます）、`make -j$(nproc)`。実行ファイルはルートの `./sim` にできます。できた `configure` と `autom4te.cache/` はコミットしないでください。
- Windows（MSYS2 UCRT64）: `config.default` が無ければ `.github/build64.sh` の `echo` の行を例に手で書き、`make -j$(nproc)`。実行ファイルは `build/default/sim.exe` にできます。`STATIC` を書かず `USE_FREETYPE = 0` にしてもビルドできます（bitmap フォントしか読めなくなります）。
- Windows で要る部品（GDI 版。MSYS2 UCRT64 のシェルで）: `pacman -S --needed make mingw-w64-ucrt-x86_64-{gcc,pkgconf,zlib,bzip2,libpng,freetype,brotli,zstd}`。SDL3 版は `mingw-w64-ucrt-x86_64-sdl3` を足します。
- `.github/build*.sh` は CI 用です。MSYS2 のライブラリのファイル名を書き換えるものがあるので、手元でそのまま実行しないでください。

## テスト

手元では、変更に関係するテストを関数名で指定して 1 件ずつ実行します。

```bash
# 展開は初回だけ
unzip tests/simutrans-test-base.zip -d "$HOME"
cp -r simutrans/script/. "$HOME/simutrans-test-base/script/"
# SIM_BINARY は自分がビルドした実行ファイル（Windows なら build/default/sim.exe）
WORKDIR="$HOME/simutrans-test-base" SIM_BINARY=./sim tests/run-automated-tests.sh test_label
```

詳しくは [tests/README.txt](tests/README.txt) にあります。

## スキル

当てはまる作業では、`.agents/skills/<名前>/SKILL.md` を読んでから進めてください。スキルの `SIMUTRANS_TEST_BASE` は、上の展開先（`$HOME/simutrans-test-base`）です。

| 名前 | 使うとき |
|---|---|
| `run-automated-tests` | ビルドと自動テスト。テスト用の pak にある名前を調べる |
| `fix-failing-test` | 失敗するテストの原因を調べて直す |
| `simutrans-mcp-gui-debug` | ゲームを起動して、画面やダイアログを目で確かめる |
| `simutrans-pr-review` | PR をレビューする（GitHub にコメントを投稿する手順まで含みます） |
| `simutrans-pr-manual-tests` | PR の手動テストの項目を作る（GitHub にコメントを投稿する手順まで含みます） |
