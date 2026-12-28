# 道路・線路・高架・滑走路の3D表示規則

[標準の paths.rules](../assets/pak3d/rules/paths.rules) に、道路や線路の種類に応じた断面、寸法、色、線の引き方を収録しています。2D pak に変更を加えずに、特定の道路や線路から順に見た目を変えられます。

## まず1種類の道路を変更する

対象のpakの `pak3d/rules/` に UTF-8 の `my-paths.rules` を作ります。次の例の `city_road` は使っている道路の内部IDに置き換えてください。保存して **F4** で再読込します。OBJや `models.tab` は不要です。

```text
way "city_road" road=imported pavement=asphalt roadTone=504e48 sidewalks=1 stripe=1
way "city_road" line=dashed lineTone=fff5cb lineWidth=.008 dashCount=4 junction=zebra
```

- 先頭の `way` は対象の種類、続く文字列は内部IDです。大文字小文字を区別し、`*` は任意の長さ、`?` は1バイトに一致します。先頭に `=` を付けると完全一致です。
- 後の行に同じキーがあれば、そのキーだけが上書きされます。`line=~` で指定を解除できます。色は RGB 各2桁の16進数、真偽値は `1` または `0` です。行頭や項目の後に `#` でコメントを書けます。
- 読込順は同梱データ、選択中のpak、F8のユーザーフォルダー、起動時に指定した追加モデルです。各場所で直下の `.rules` をファイル名順に読み、次に直下の各サブフォルダーを名前順に読みます。
- 道路の舗装画像や専用の路面テクスチャが優先される場合、その画像に含まれる色や標示が見えます。規則は 3D 表示に使います。線路の接続や経路探索、セーブデータは変更しません。

## 斜めと直線をつなぐ

```text
way "Sample Road" smoothDiagonal=1 walkOffset=.265
way "Sample Tram" smoothDiagonal=1
building "Sample Bus Stop" fitRoadStop=1
```

- `smoothDiagonal=1` は、斜め道に入る手前の直線を半タイル使って曲がります。道路と車両は同じ曲線を使い、斜めの区間には45度でつながります。交差点のそばでは中央の平らな部分を残し、短い円弧に切り替えます。坂では勾配の境界で路面を分けます。
- 併用軌道では、道路と路面電車の両方に指定すると、道と線路が同じ方向につながる坂や、斜めの直後にある終点でもレール・架線・車両が同じ曲線に沿います。分岐先が違う場合はそれぞれの接続を使います。
- `profile road terminalEdges=1` で歩道を道路の終端まで延ばします。`cornerExtent` は交差点の中心から歩道の外端までの距離です。単位はタイルで、既定は0.5です。
- `way` の `closeLegs=1` は、OTRP で同じタイルに入った2本の独立した斜めの道路や水路を分けて描きます。`closeWaterScale` はそのタイルでの水路幅の倍率です。0.5から1の間で指定できます。
- 水路に `waterDeck=1` を指定すると高架や橋の床を水路に沿わせます。`waterEndCap=1` で端の断面を閉じます。
- 専用の変電所モデルがある場合は、`support` の `terminalReach` で送電線の接続点をタイルの中心から隣の鉄塔の方向へ移し、`terminalDrop` で接続点を下げます。どちらも単位はタイルです。
- `walkOffset` は歩行者が通る位置と道路中心との距離です。単位はタイルで、0より大きく0.5未満の値を指定します。専用の歩道がある道路に使います。
- `fitRoadStop=1` は、配置別のモデルがある停留所で、直線からカーブに入る側だけを短くします。連続する停留所の間に隙間を作りません。

## 断面から立体を作る

`section` は名前を付けた断面です。各線分を車両の通る経路に沿って延ばし、曲線や勾配に追従する面を作ります。次の例では道路と左右の縁石を1つの断面で作ります。標準の路面の高さは `.025`、幅は `.40` です。

```text
way "Sample Avenue" road=imported roadShape=myAvenue stripe=0
section myAvenue strips=-.20,.025,.20,.025,asphalt,383f43;.20,.025,.20,.045,concrete,9e9a8f,mirror;.20,.045,.24,.045,concrete,bebcaf,mirror
```

1本の線分の形式は `x0,y0,x1,y1,材質,RRGGBB[,複製方法[,開始,終了[,個数,間隔]]]` です。複数本は `;` でつなぎ、値の中に空白を入れません。

- 長さは1タイルを1とします。`x` は中心から進行方向の右への距離、`y` は地表・床からの高さです。直線では原則としてタイル中心から各接続端に向かって描きます。レール頭部や壁などの原点は下表の通りです。
- 上面は左から右へ線を引きます。`mirror` は原点で左右反転し、反転側でも表面が上を向くようにします。`once` は1本だけ描きます。
- 開始・終了は各描画区間を0から1とした割合です。例の `mirror,.1,.2,3,.3` は両側の 0.1–0.2、0.4–0.5、0.7–0.8 を描きます。曲線は分割された区間ごとの指定になるため、連続する車線の破線には `line=dashed` を推奨します。
- 材質には `plain`、`asphalt`、`dirt-road`、`gravel-road`、`gravel`、`pavers`、`concrete`、`brick`、`paint`、`metal`、`grass`、`glass`、`emissive` などを使えます。`screen` は防音壁用の透過ガラスです。一般の水路・モノレール・リニアでは色を `@909d9b` のように指定すると、道の `tone` がある場合にその色を優先します。
- 各座標の範囲は −2 から 2 です。1項目は8192バイト、繰り返し展開後で96本までです。無効な断面はその項目全体を無視します。主要断面には通常の生成処理があり、追加装飾は省略されます。

| 指定先 | 役割 |
| --- | --- |
| `way … roadShape=名前` | 直線・カーブの道路断面を歩道ごと変更します。交差点中央と橋桁は別に生成します。車線も自作する場合は `stripe=0` にします。 |
| `way … sidewalkShape=名前` | 歩道側の縁石です。`strips` のほかに `walk`、`green` または `outer`、近景の `near` または `junction`、カーブの `curve` を使えます。 |
| `way … verge=名前` | 歩道の直線部に面と支柱を追加します。`walk` で歩道の舗装を変更できます。 |
| `way … shoulderShape=名前` | 歩道のない道路の路肩です。高速カーブの `curve` と橋の `bridge` を指定できます。 |
| `way … apronShape=名前 barrier=名前` | 追加の路肩と標準ガードレールです。橋などで専用の壁があるときはガードレールを省略します。 |
| `way … jointShape=名前` | 道路の継ぎ目です。交差点では `junction` を使います。 |
| `way … bedShape=名前` | 線路の道床です。併用軌道と分岐の中央は専用の接続処理を使います。 |
| `way … headShape=名前` | 左右各レールの中心、レール上面の高さ `.042` を原点にします。 |
| `way … wallShape=名前` | 鉄道の床版外縁を原点にした側壁です。負の横座標が床版側です。`near` で近景の装飾を加えます。 |
| `way … guideBody=名前` | 誘導路の桁です。床版がない場合に `uncovered`、近景に `near`、分岐以外に `edge`、案内軌条がある場合に `guide` を加えます。 |
| `way … shape=名前` | 一般のモノレール、リニア、水路に指定できる断面です。 |
| `guard … shape=名前 panel=名前` | 防護壁本体は床版外縁、上部パネルは壁の中心を原点にします。本体には `near` と近景の支柱位置でだけ出す `post` も指定できます。 |
| `profile … airShape=名前` | 滑走路・誘導路です。終端では `threshold`、近景では `near` を加えます。 |

## 線路の例

```text
way "Sample Track*" gauge=.0215 bed=.071 tieEnd=.052 ties=wood timberTone=714f37 tiePitch=.029 tieWidth=.008
way "Sample Track*" headShape=myHead
section myHead strips=-.0016,0,.0016,0,metal,c2c1b8 far=-.0024,0,.0024,0,metal,c2c1b8
section myHead web=.0006 webTone=705141 webDrop=.001 close=.0006,-.001,.0016,0,metal,78614c,mirror
way "Sample Track elevated" deck=elevated deckPiece=single deckWall=fence slabDepth=.07
```

- `gauge` は軌間の **半分**、`bed` と `tieEnd` は道床と枕木の **半幅** です。`tiePitch` は枕木間隔、`tieWidth` は枕木の進行方向の幅です。線路中心から左右に `gauge` 離れた位置に各レールを置きます。
- `far` は遠景で使う頭部、`close` は接近時に追加する断面です。`web` は腹部の半幅、`webDrop` は接近時に頭部との接続位置を下げる量です。
- `railSlab=1` は舗装道床、`ladder=1` は梯子形枕木、`openTram=1` は専用軌道です。`railSurface` には `grass`、`asphalt`、`pavers` を指定できます。`crossingOnly=1` は十字接続を直進2本として描きます。`bendArm` は描画と車両姿勢が共有する曲線の制御点までの長さです。
- 床版は `deck=elevated` または `deck=ground` と `deckPiece=single|front|back|center` を組み合わせます。`deckSwap=1` で斜めの前後を交換し、`deckCurve=1` で単線カーブの外縁を丸めます。`groundWall=1` で地上にも側壁を設けます。
- 誘導式軌道は `guideway=tyre|linear|beam|covered|wide|suspended`、`guideSide=front|back|center`、`guideBody` を組み合わせます。`noPier`、`portalPier`、`pierSpacing` で橋脚の有無・方式・間隔を指定します。

## 路面標示・橋・空港

`line` は `edges`、`amber`、`dashed`、`four`、`junction` は `guide`、`zebra`、`fork`、`plain`、`northSouth`、`eastWest`、`colour` から選べます。2Dの路面軌道は元の画像を自動的に重ねます。個別の高さを調整する場合は次のように指定します。

```text
way "Sample Paint*" requires=tram spriteFrontLift=.006
```

外部3Dパックの路面を使う場合、`marking=urban|split|apron|line` で標示の形状を指定できます。`fullDeck=1` と道路の `piece` で舗装をタイル全体に広げ、`swap_diagonal=1` で斜めの前後の扱いを入れ替えます。

`profile viaduct` は道路と線路の高架・分岐に共通の桁です。`depth` と `trussDepth` で厚さ、`bevel` で下面の幅の減少量、`trussHeight` と `braceRise` でトラスの高さと斜材の高低差を調整します。`guard` は `parapet`、`divider`、`noise`、`hedge`、`fence`、`low`、`light` ごとに変更できます。

滑走路・誘導路の共通設定は `profile runway` と `profile taxiway` にあります。道ごとに変更する場合は `way "Sample Strip" runwayProfile=myStrip` のように新しいプロファイルを指定し、`profile myStrip` に必要な値を記述します。独自プロファイルには元のプロファイルの値は継承されません。


## 共通の配置・水路・モノレール

`profile way` の `detailRange`、`closeRange` は詳細な部品を描き始めるカメラからの距離です。`lampRange`、`plantRange`、`boardRange` で街灯、街路樹、案内標識に別々の距離を指定できます。 `profile road` の `arrowEvery`、`furnitureEvery` は配置の間隔で、0にすると省略します。街路樹を置ける場所では、位置から求めた値を `plantPeriod` で割った余りが `plantCount` 未満のときに植えます。各 `way` で `plantPeriod=1 plantCount=1` とすると毎回、`plantCount=0` とすると植えません。

高架の幅は `profile viaduct` の `roadHalf`、`trackHalf`、`waterHalf` で、それぞれ道路・軌道・水路の **半幅** を指定します。`profile monorail` と `profile maglev` の `shape` は、個別の断面や誘導式軌道が未指定の道に使います。2D pak の運河は元の画像を使います。外部3Dパックの `infrastructure.tab` で形状を指定した水路では、`waterway` が道の `kind` に対応します。

```text
way "Sample Canal" kind=smallCanal
waterway smallCanal shape=myCanal
section myCanal strips=-.18,.028,.18,.028,water,438da1;.18,.028,.18,.065,concrete,978e82,mirror;.18,.065,.24,.065,concrete,bdb6ab,mirror
```

自然の水面がある水路では、水面の二重描画を避けるため `waterway` の断面を省略します。 `waterway basin fullTile=1 level=.034 water=4f9baa` は1タイル全体を水で満たします。
