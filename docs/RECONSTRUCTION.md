# 2D画像から作る立体を調整する

2Dのpakに専用OBJを追加する前に、元の画像を生かして寸法や使う向きを調整できます。選択するpakの中に `pak3d/my-shapes/sprites.rules` を作ります。F8 で開く追加先は全pakで共通です。編集後は F4 で再読込します。

次の例では、車体の幅を10%縮め、駅舎の壁を1方向から補完し、植え込みに元の画像を交差させて使います。二重引用符の中は手元のpakの内部IDに置き換えてください。

```text
vehicle "My Train" spriteScaleX=.90 spriteRoofCut=.58
building "My Station Hall" spriteViews=1 spriteShape=box spriteScaleY=1.15
tree "My Hedge" spriteShape=cross
```

共通値は [reconstruction.rules](../assets/pak3d/rules/reconstruction.rules) の `reconstruction` 行、個別指定は `vehicle` や `building` などの行です。例えば全鉄道車両で斜め画像を車体の角に貼る処理を止め、ある系列だけ使う場合は次のように書けます。

```text
reconstruction "vehicle_rail" spriteCorners=0
vehicle "Suburban_*" spriteCorners=1
```

個別指定は共通値に優先します。寸法の単位はタイルです。`spriteScaleX`、`spriteScaleY`、`spriteScaleZ` は画像の解析後に、立体の幅、高さ、奥行きに掛ける倍率です。車両の Z は進行方向で、長さを変えてもゲーム内の連結間隔は変わりません。専用OBJの倍率は [models.tab](PAK3D.md) で指定します。

## 画像の選択と貼り方

| 対象 | 指定例と効果 |
| --- | --- |
| 車両・自家用車 `vehicle` | `spriteViews` は南・西・南西・南東・北・東・北東・北西を順に 1、2、4、8、16、32、64、128 として足します。例の `spriteViews=12` は南西の側面と南東の正面を使い、反対側を補います。 |
| 車体 | `spriteRoofCut=.58` は正面・背面画像の上58%を屋根、下42%を妻面に使います。自動判定は `-1`、屋根の参照方向は `spriteRoof=front`、`rear`、`auto` です。`spriteBevel=0` で屋根の面取りを止めます。 |
| 船・航空機 | `spriteDecks=0` で船体と上部構造をまとめ、`spriteWings=0` で航空機を通常の車体と同じ方法で復元します。`spriteLift` は運行車両の上下位置を補正します。 |
| 建物 `building` | `spriteViews` は現在のレイアウト、そこから90度ずつ回した3向きを 1、2、4、8 として足します。`spriteShape` には自動推定の `auto`、直方体の `box`、円筒の `cylinder`、敷地だけを貼る `ground` があります。 |
| 建物の表面 | `spriteProjection=raw` で斜め画像を直接投影します。通常の `rectified` では壁や屋根を正面から見た画像に直します。`spriteRoof=flat` は屋根を平らにします。`spriteGround=0`、`spriteTrees=0`、`spriteTowers=0` で敷地の貼付け、樹木の分離、煙突などの抽出を個別に止められます。 |
| 停留所 `building` | `spriteShape=platform` はホーム、`shelter` は小型待合所です。`spritePlatformInner` と `spritePlatformOuter` は路線中心からの距離、`spritePlatformHeight` は床の高さです。`spriteCanopy` は `auto`、`roof`、`open`、`none` から選べます。 |
| 路面の標示 `way` | `spriteBackLift` と `spriteFrontLift` で道路面からの高さを指定します。建物・停留所・路面標示で `spriteLayers=background` または `foreground` を指定すると、元画像の片方のレイヤーだけを使えます。既定は `both` です。 |

## 樹木・歩行者・地面の小物

`tree`、`pedestrian`、`groundobj`、`field` では `spriteShape=revolve` で輪郭を回転させた立体、`cross` で交差する2枚の面、`board` で両面に画像を貼った1枚の面を作れます。回転体の縦方向の分割数は `spriteBands`、円周方向は `spriteSides`、奥行きと幅の比は `spriteThickness` です。樹木に焼き込まれた影を除く処理は `spriteShadowCutoff=-1` で止まります。

`groundobj` と `field` は、通常は画像上端の位置や縦横比から形状を選びます。`spriteShape=ground` で斜面に沿う画像、`building` で建物と同じ復元法を選べます。畑で [作物の生成規則](FITTINGS.md) を優先する場合は、例えば `field "My Field" spriteShape=crop crop=rows rows=6 rowStep=.16` と指定します。
