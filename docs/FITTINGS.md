# 標識・架線・駅設備の3D表示を調整する

例として、選択するpakの中に `pak3d/my-station/fittings.rules` をUTF-8で作ります。F8 で開く追加先は全pakで共通です。設定だけの追加には `models.tab` は不要です。編集後に F4 で再読込します。

1行に種類、元の `.dat` の `name=` に対応する内部ID、設定を並べます。次の例では、案内板を青くし、駅前だけを電光掲示板に変えます。IDは手元のpakに合わせてください。

```text
roadsign "Guide_*" sign=guide board=18518a gantry=1
roadsign "Guide_Station" electronic=1 board=353331 green=48d27b
roadsign "Stop_Line" sign=zebra stopLine=1 lineOffset=.111
wayobject "Tram_Mast" kind=wirepole mast=1 mastCantilever=1 mastOffset=.153 mastColor=728391
wayobject "Shop" kind=shop bands=2 band1=147e63 band1Y=.18 band2=cf662c band2Y=.16
building "Main_Station" platformHeight=.083 platformColor=bab7a7 shelterColor=6f8190
```

大文字と小文字を区別します。`*` は任意の長さ、`?` は1バイトに一致し、IDの先頭に `=` を付けると完全一致になります。同じ種類とIDに一致する行は順に適用し、後の行で指定した項目だけ上書きします。`key=~` で以前の値を消せます。色は `#` を付けずに16進6桁で、寸法は原則として1タイルを1として記入します。

| 種類 | 主な指定 |
| --- | --- |
| `roadsign` | `sign=guide` は案内板、`sign=zebra` は横断歩道、`sign=speed` は最低速度の表示。速度は元の定義から取り、`speed=40` で表示だけ変えられます。`signWidth`、`signHeight`、`signLength` はそれぞれ道を横切る向き、高さ、進行方向の倍率です。 |
| `crossing` | `gateOffset` と `gateSetback` で遮断機の位置、`gateLength` と `stripes` で棒の長さと縞数を指定します。開閉はゲームの踏切状態に従います。 |
| `wayobject` | `kind` で基本形を選びます。架線柱は `wirepole`、駅名板は `nameboard`、窓は `window`、店舗は `shop` です。店舗の `band1`、`band1Y`、`band1H` は1本目の帯の色・中心高さ・厚さです。`infrastructure.tab` に同じIDがある場合はそちらの基本形を使います。 |
| `building` | [駅のレイアウト](PAK3D.md) を `platforms.tab` か `bus-stops.tab` で指定し、ホームの床や屋根の色、バス停の幅 `busWidth` や標識の色 `stopSign` を調整します。 |
| `way` | 法面の `slopeHeight` は立体交差1段を1とした倍率です。`slopeColor`、`jointColor`、`jointWidth` で面と目地を調整します。 |
| `field` | 畑の生成には `crop=rows`、`crop=forest`、`crop=dish` があります。`rows` は畝の数、`rowStep` は畝の間隔です。 |

[共通の fittings.rules](../assets/pak3d/rules/fittings.rules) が基本寸法を定めます。標識の専用OBJを追加する場合は [外部3D pak](PAK3D.md) の `models.tab` に内部IDを登録します。2D画像とOBJを併用する設定では、専用OBJのある標識を優先して描きます。
