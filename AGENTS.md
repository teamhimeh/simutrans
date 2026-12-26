# AI エージェント向けの手引き

PR の出し方・触らないファイル・よくある見落とし・テストとレビューの決まりは [CONTRIBUTING.md](CONTRIBUTING.md) にあります。作業の前に読んでください。

## ソースの場所

本家 Simutrans の今の構成（`src/simutrans/…`）とは違います。本家のパスで探さず、ファイル名で検索してください。

- ルートの直下: `simworld.cc`・`simconvoi.cc`・`simhalt.cc`・`simtool.cc` などと、`boden/`（地面と道。道は `boden/wege/`）・`vehicle/`・`obj/`・`player/`・`gui/`・`dataobj/`・`descriptor/`・`bauer/`・`network/`・`display/`・`sys/`・`utils/`
- Squirrel API: `script/api/`
- `simutrans/` はソースではなく、ゲームと一緒に配るデータの置き場です。
- コードの全体像（英語）: [documentation/about-the-code.txt](documentation/about-the-code.txt)

## ビルド

ルートの `Makefile` を使います。依存パッケージと設定の例は `.github/workflows/` と `.github/build*.sh` にあります。`config.default` は git の管理外です。

- Linux: `autoconf && ./configure && make -j8`。実行ファイルはルートの `./sim` にできます。
- Windows（MSYS2 MINGW64）: `config.default` を手で書いて `make -j8`。内容は `.github/build64.sh` の `echo` の行が例です。実行ファイルは `build/default/sim.exe` にできます。
- `.github/build*.sh` は CI 用です。MSYS2 のライブラリのファイル名を書き換えるものがあるので、手元でそのまま実行しないでください。

## テスト

手元では、変更に関係するテストを関数名で指定して 1 件ずつ実行します。全件は PR の CI に任せます。

```bash
unzip tests/simutrans-test-base.zip -d "$HOME"
cp -r simutrans/script/. "$HOME/simutrans-test-base/script/"
WORKDIR="$HOME/simutrans-test-base" SIM_BINARY=./sim tests/run-automated-tests.sh test_label
```

`SIM_BINARY` は自分がビルドした実行ファイルにします。詳しくは [tests/README.txt](tests/README.txt) にあります。

## スキル

当てはまる作業では、`.agents/skills/<名前>/SKILL.md` を読んでから進めてください。

| 名前 | 使うとき |
|---|---|
| `run-automated-tests` | ビルドと自動テスト。テスト用の pak にある名前を調べる |
| `fix-failing-test` | 失敗するテストの原因を調べて直す |
| `simutrans-mcp-gui-debug` | ゲームを起動して、画面やダイアログを目で確かめる |
| `simutrans-pr-review` | PR をレビューする（GitHub にコメントを投稿する手順まで含みます） |
| `simutrans-pr-manual-tests` | PR の手動テストの項目を作る（GitHub にコメントを投稿する手順まで含みます） |
