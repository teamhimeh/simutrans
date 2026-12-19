# 橋と支柱の3D表示規則

選択するpakセットの `pak3d/rules/` に UTF-8 の `my-bridges.rules` を置きます。**F4** で再読込します。既存の2D pakには変更を加えず、内部IDに対応する行を追加できます。後から指定した項目だけが上書きされます。寸法の単位はタイル、色は RGB 各2桁の16進数です。

2D pak の橋は、元の橋面・欄干・橋脚などの画像を使います。以下のアーチや斜張橋の寸法指定は、外部3Dパックの `infrastructure.tab` で形状を指定した場合に使います。F9 で画像から復元した橋と比較できます。

## 装飾用の道でアーチを架ける

通常の橋には設定が不要です。線路などの属性を借りた橋では、装飾用の道の前後関係と並びを指定すると、左右の画像からアーチの輪郭と横桁を復元できます。次の例では `MyRibLeft` と `MyRibRight` を実際の装飾用の道の内部IDに置き換えます。

```text
way "MyRibLeft"  kind=arch bridgePart=1 piece=2 span=short
way "MyRibRight" kind=arch bridgePart=1 piece=1 span=short
span short shape=arch panels=F0,0,T1,0,R0 rise=.8 bars=3 tint=efca40
span short ribWidth=.05 segments=6 hangerEvery=2 hangerSlope=.3
```

- `piece` は 1 が手前、2 が奥、3 が中央、4 が単独です。左右の `span` 名をそろえると、手前側が横桁も描きます。走行面は道路・線路側で描きます。
- `panels` は東または南へ順に並ぶ装飾用の道の高さです。基準層からの差を整数で書きます。例は5マスで中央だけ1層高くなります。`-1/1` は1層下と1層上の両方を許容します。
- `F` は東または南にだけ接続、`R` は西または北にだけ接続、`T` は直進です。接頭辞を省くと同じ軸の任意の接続を許容します。長さは2〜64マスです。`searchWidth` は対岸側の部材を探す横方向の範囲、`deckTolerance` は走行面を探す上下の層数です。
- `rise` はアーチの高さ、`bars` は横桁の本数、`segments` は1マスの分割数です。特定の高さの並びを要求しない連続アーチには `span` を省き、左右に同じ `bridgePair` を指定できます。

斜張橋では `kind=pier tower=1` と `span` を指定し、対応する行を `shape=stayed` にします。3マス以上で、`anchors` は中央の主塔から左右のケーブル取付点までの距離をカンマで区切ります。たとえば `anchors=.5,1,1.5` は左右それぞれに3本のケーブルを設けます。

## 橋脚と桁

```text
way "Portal-*" kind=pier bridgePart=1 bent=slender portal=1 pairedPosts=1
bent slender postWidth=.06 headDepth=.10 stone=a3a8a9 cap=c4c8c7
way "SteelBeam" kind=girder bridgePart=1 bridgeProfile=blue
profile blue depth=.11 beamTint=335577 stiffeners=8
```

`bent` で橋脚の寸法と色を共有できます。`portal=1` は門型、`pairedPosts=1` は前後2列、`roundPost=1` は丸柱です。`bridgeProfile` は装飾用の桁、トラス、アーチ、主塔の共通寸法を選びます。走行用の橋自体に付くトラスは `bridge "橋の内部ID" trussProfile=名前` で変更できます。標準は `profile runningTruss` です。

高架道の下に自動で付く橋脚には `deckPier` を使います。`pierProfile` は橋の指定を優先し、省略時は上を通る道、最後に `standard` を参照します。下の道路や線路をまたぐところは門型になります。`interval` は通常の配置間隔で、0 にすると自動橋脚を描きません。

```text
way "My-Elevated-Road" pierProfile=slender
bridge "My-Bridge" pierProfile=slender
deckPier slender interval=4 stemWidth=.10 cap=ffcc44
```

## 街灯・架線柱・電柱・坑口

[標準の supports.rules](../assets/pak3d/rules/supports.rules) には、対応するOBJがない場合に2D pakからの表示で使う形状を収録しています。次の例は1種類の架線だけ木製の支柱に変えます。

```text
support "@catenary:My-Wire" shape=woodPole
shape woodPole parts=mast,arm
part woodPole.mast x=.18 y=.15 sx=.014 sy=.30 sz=.014 color=854422 material=bark
part woodPole.arm anchor=wire x=.09 y=.02 sx=.20 sy=.008 sz=.01 color=666666 material=metal
```

`parts` は最大256個の箱部材の一覧です。`x y z` は中心、`sx sy sz` は各辺の全長、Y が上向きです。`anchor=wire` で架線からの相対高さを指定し、`mirrorX=1` で反対側にも同じ箱を追加します。

| 共通指定 | `:` の後に追加する内部ID | 関連する設定 |
| --- | --- | --- |
| `@streetlight` | 道路 | `lightX` `lightY` `lightZ` で光源位置を合わせます。 |
| `@catenary` | 架線の way-object | 専用形状のない架線柱用です。 |
| `@power` | 送電線 | `wireY` `wirePitch` `sag` で電線の高さ・間隔・たるみを変えます。 |
| `@tunnel` | トンネル | `offset` `scaleY` で坑口の位置と高さを変えます。 |

同じ形状を使う全種類に反映するには、例えば `part streetLamp.mast sx=.01 sz=.01` とだけ書きます。読み込み順やワイルドカードについては [道路・線路の表示規則](PATH_RULES.md) も参照してください。
