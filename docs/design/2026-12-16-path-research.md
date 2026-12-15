# パスの調べ（2026-12-16）

DupliX の Path を「AE のマスクを読む」から、助言者の言う「パスという概念」（t を 1 つ取ると位置が 1 つ決まるもの。一列も円形もパス）に広げる前に、他のソフトの作り方を調べた。設計書はまだ変えていない。

## 1. 調べたソフトの要点

### Cavalry（2D のモーショングラフィックス。DupliX にいちばん近い）

- 複製（Duplicator）の並べ方は Distribution として部品になっている: Array・Circle・Custom・Fibonacci・Grid・Intersections・Linear・Mask・Math・Particle・Path・Point・Random。**Linear・Circle は Path と別の並べ方**として持つ。
- Linear の Size Mode: 決めた大きさの中に収める（数を増やすと詰まる）か、決めた間隔で並べる（数を増やすと伸びる）かを選ぶ。
- Path Distribution の欄:
  - Count Mode（Per Shape: 形全体に Count 個 / Per Sub-Mesh・Per Contour: 輪郭ごとに Count 個）、Count
  - Travel（道のりの何 % だけ全体をずらす）、Length（使う道のりの割合。1 で全部）
  - Use Rotation（コピーを道の向きに合わせる）、Flip（道の向きを逆に）
  - Exclude End（開いた道で終点に置かない。Count + 1 個で最後を除くのと同じ）、Offset（道の外へずらす）
- 形を曲げる部品（Behaviour のうち Deformer として使えるもの）が多い: Wave・Noise・Bend Deformer・Chop Path・Extend Open Paths・Path Offset・Path Relax・Resample Path・Reverse Path・Round・Skew・Pinch・Travel Deformer・Lattice Deformer など。
  - **Wave:** Mode（Sine / Square / Sawtooth / Triangle）、Number of Waves（道全体に何周期）、Adaptive Wave Counts（輪郭の長さに合わせて周期の数を変える）、Amplitude、Travel（波を道に沿って流す）、Sample Points（効果に使う点の数。多いほど滑らか）、Output Béziers。
  - **Noise:** Use Normals（法線の向きに動かす）、Noise Type（Cellular / Cubic / Simplex / Value）、Frequency・Seed・Time・Looping・Octaves など。
  - Wave に Sample Points があることから、**曲げるときは道を細かい点に分けてから点を動かしている**と読める（説明書には明記なし）。JavaScript Deformer も、道の点（と各点の法線）を読んで書き戻す作り。
- Falloff（範囲で強さを変える）を Deformer に付けられる。例のファイルに「円の道を Noise で曲げ、その上に Duplicator で並べる」がある。

### Blender（Geometry Nodes）

- 曲線は**制御点を持つデータ**（Poly / Bézier / NURBS など）。関数ではない。
- 作る: Curve Line（始点・終点、または始点・向き・長さ）、Curve Circle、Arc（半径・開始角・Sweep、または 3 点）、Spiral（回転数・始めと終わりの半径・高さ・向き）、Star、Quadratic Bézier など。
- 配る: Curve to Points / Resample Curve の Mode
  - Count: 道のりの等間隔に N 個
  - Length: 決めた長さごと（道に整数個が入るように丸める。長さが変わると跳ぶので、Trim Curve と組み合わせる工夫が書いてある）
  - Evaluated: 曲線の解像度どおりの点
  - 出力に Tangent（向き）・Normal・Rotation（その 2 つから作った回転）。
- Sample Curve: Factor（道のりの割合 0〜1）か Length（始点からの長さ）で 1 点を取り、位置・向き・法線を返す。
- Spline Parameter: 各点の Factor（道のりの割合）と Length（道のり）。「番号 ÷ 数」と違うのは、点が等間隔とは限らないため、と明記。
- Set Curve Normal（向きの残り 1 軸の決め方）: Minimum Twist（道全体でねじれが最小）、Z-Up（Z 軸と道の向きに直交）、Free（自分で与える）。
- Trim Curve（始めと終わりを Factor か Length で切る。閉じた曲線には未対応）、Reverse Curve、Fillet、Subdivide など。
- 波打たせる専用のノードはない。点に分けてから Set Position で法線の向きにずらすのが普通（説明書に例はない。一般的な使い方）。

### Houdini

- 曲線は点と線のデータ。Resample で道のりの等間隔の点にする（Maximum Segment Length / Maximum Segments、Even Last Segment Same Length など）。
- Curve U Attribute: 各点の 0〜1 の道の上の位置を属性として持たせる（入力の点の間隔に依る、と説明書にある）。
- Orient Along Curve: 向きの求め方（前後の辺の平均など）、上向きの決め方（Curve Normal / 属性 / 指定。始点と終点で別の上向き）、閉じた曲線で向きを一周つなげる、ねじり（Full Twists・Partial Twist、辺ごと・長さごと）。

### Cinema 4D（MoGraph）

- Cloner の Object モードで Spline に並べる。Distribution: Count（数。間隔は Spline の補間に依る）、Step（実際の間隔で詰める）、Even（数を道のりの等間隔に）、Spline points（制御点ごと）、Axis。
- Per segment（線の切れ目ごとに数える）、Offset（道に沿ってずらす。0〜100% の外も可）、Offset Variation、Start / End（使う範囲）、Loop（ずらして終点を越えたら始点へ回す）、Rate（毎秒どれだけ進むか）。
- 向き: Align Clone（Z 軸を道の向きに）、Rail（2 本目の Spline で向きを決める）、Smooth Rotation。
- Spline の Interpolation（Natural / Uniform / Adaptive / Subdivided）: 曲線を何個の点に分けて扱うか。Uniform は等間隔、Adaptive は曲がる所を細かく。
- 数式で作る Formula Spline（X(t)・Y(t)・Z(t)、t の範囲、Samples）がある（説明書のページは今回読めず未確認）。

### After Effects（シェイプレイヤーのパスの操作）

- シェイプのパスの下に操作を積む: Merge Paths・Offset Paths・Pucker & Bloat・Repeater・Round Corners・Trim Paths・Twist・Wiggle Paths・Zig Zag。上から順に効く。
- Wiggle Paths: Wiggles/Second（毎秒の揺れの速さ）、Correlation（隣り合う頂点の揺れをどれだけ揃えるか）、Temporal Phase（時間の向きのずらし）、Spatial Phase（乱れの場の別の場所から値を取る）、Random Seed。
- Zig Zag・Trim Paths などの欄の正確な名前は、Adobe の説明書のページを自動で読めず未確認。

### プログラムのライブラリ（Skia・Flutter・Paper.js・Unity Splines）

- どれも「道のり（距離）」で引く関数を持つ: Skia `getPosTan(distance)`（位置と向き）・`getSegment(startD, stopD)`（一部を切り出す）、Flutter `getTangentForOffset`・`extractPath`、Paper.js `getPointAt(offset)`・`getTangentAt`・`getNormalAt`。
- Paper.js は 2 種類の位置の指定を分けている: offset（道のり）と time（曲線の式の t、0〜1）。**t を等間隔に進めても道のりは等間隔にならない**ので、等間隔に置くなら offset を使う、と明記。
- 長さは近似: Unity は曲線を細かい線分に分けて長さを足す（既定 30 分割）。道のりから t を引く表（DistanceToInterpolation）を先に作って使い回す。

## 2. 多くのソフトに共通する作り

| 論点 | 共通の作り |
|---|---|
| パスの持ち方 | 制御点のデータ（ベジェなど）。計算するときは細かい点の列にして、各点までの道のりの表を作る |
| 位置の指定 | 道のりの割合（0〜1）か道のり（px）。式の t（制御点の間の位置）と分けて扱う |
| 配り方 | 数を道のりの等間隔に（Even / Count）、決めた間隔で詰める（Step / Length）、制御点ごと |
| 範囲とずらし | Start / End（Trim）、Offset / Travel、終点を越えたら回す（Loop）、開いた道の終点を除く |
| 輪郭が複数 | 全体で数えるか、輪郭ごとに数えるかを選ぶ |
| 向き | 道の向き（接線）に合わせるかを選ぶ。残りの 1 軸は Z-Up、ねじれ最小、2 本目の道（Rail）、指定 |
| 曲げる | 細かい点に分けてから、点を法線の向きなどに動かす（Wave・Noise・Zig Zag・Wiggle）。曲げた結果もパス |
| 並べ方の部品 | Cavalry・C4D は直線・円・格子を「パスに配る」とは別の並べ方としても持つ |

## 3. 関数で持つか、データで持つか

助言者の言う「t の関数」は数学では自然だが、調べたソフトはどれも、**中ではデータ（点の列と道のりの表）で持っている**。理由として読み取れること:

- 等間隔に置くには道のりが要る。道のりは一般に式で求まらず、細かく分けて足すしかない（Paper.js・Unity）。結局、点の列が要る。
- AE のマスクはベジェのデータ。関数だけで持つと、マスクと同じ扱いにならない。
- 道を切る・つなぐ・逆にする・外へずらす（Offset Paths）・曲げた結果をさらに曲げる、はデータの方が素直。

一方で、関数の良さもある: 円や螺旋は式で正確に書ける、t ごとに一度に計算できる。C4D の Formula Spline のように「式で作り、点の列にして使う」形が両方の良い所を取る。

## 4. DupliX で決めること（案）

1. **パスの持ち方:** Path を型にする。中は細かい点の列と道のりの表。作るのは式（Line・Arc・Circle・Spiral・Rose・式で書いたパス）でも、AE のマスクでもよい。
2. **配り方:** 数（道のりの等間隔）、間隔（px ごと）、制御点ごと。範囲（Start / End）、ずらし（Offset。Loop で回す）、閉じた道で始点と終点を重ねない。輪郭が複数あるときの数え方。
3. **向き:** 道の向きに合わせるか。残りの 1 軸（2D なら不要。3D ではねじれ最小か Z-Up か）。
4. **曲げる部品:** Wave（形・周期の数・振れ幅・流す）、Noise（法線の向き・Seed・時間）、Zig Zag、Trim、Reverse、Offset、Mix（2 本の間）など。どれを最初に作るか。
5. **直線・円の並べ方:** Cavalry と同じく、「パスに配る」とは別に今の Line・Circle（間隔で並べる・半径で並べる）も残すか。Cavalry の Linear は「大きさに収める / 間隔で並べる」を選べる。

## 出典

- Cavalry: [Path Distribution](https://cavalry.studio/docs/nodes/general/distribution-types/path-distribution/)、[Distribution Types](https://cavalry.studio/docs/nodes/general/distribution-types/)、[Linear Distribution](https://cavalry.studio/docs/nodes/general/distribution-types/linear-distribution/)、[Wave](https://cavalry.studio/docs/nodes/behaviours/wave/)、[Noise](https://cavalry.studio/docs/nodes/behaviours/noise/)、[Deformer Module](https://cavalry.studio/docs/tech-info/scripting/deformer-module/)、[Path Relax](https://cavalry.studio/docs/nodes/behaviours/path-relax/)、[Behaviours](https://cavalry.studio/docs/nodes/behaviours/)、[Example Files](https://scenegroup.gitbook.io/cavalry/getting-started/example-files)
- Blender（説明書の写し。元は docs.blender.org の Geometry Nodes ▸ Curve）: Resample Curve、Curve to Points、Sample Curve、Set Curve Normal、Spline Parameter、Trim Curve、Curve Line、Curve Circle、Arc、Spiral、Curve Tangent
- Houdini: [Resample](https://www.sidefx.com/docs/houdini/nodes/sop/resample.html)、[Orient Along Curve](https://www.sidefx.com/docs/houdini/nodes/sop/orientalongcurve.html)
- Cinema 4D: [Cloner Object](https://help.maxon.net/c4d/en-us/Content/html/OMOGRAPH_CLONER-ID_OBJECTPROPERTIES.html)、[Spline Object](https://help.maxon.net/c4d/en-us/Content/html/OSPLINE-ID_OBJECTPROPERTIES.html)、[Spline Effector](https://help.maxon.net/c4d/en-us/Content/html/OESPLINE.html)、[Spline Even](https://help.maxon.net/c4d/2027/en-us/Content/html/NET_MAXON_NEUTRON_NODE_DISTRIBUTION_SPLINE_EVEN.html)、[Spline Step](https://help.maxon.net/c4d/2027/en-us/Content/html/NET_MAXON_NEUTRON_NODE_DISTRIBUTION_SPLINE_STEP.html)
- After Effects: [Shape attributes, paint operations, and path operations](https://helpx.adobe.com/after-effects/using/shape-attributes-paint-operations-path.html)（自動で読めず、一覧だけ検索の結果から）、[Wiggle Paths の Phase の説明（Adobe Community）](https://community.adobe.com/t5/After-Effects/Please-explain-Temporal-spatial-phase-and-Random-seed-in-Wiggle/td-p/10531090)
- ライブラリ: [Skia SkPathMeasure](https://api.skia.org/classSkPathMeasure.html)、[Flutter PathMetric](https://api.flutter.dev/flutter/dart-ui/PathMetric-class.html)、[Paper.js Path](http://paperjs.org/reference/path/)、[Paper.js Curve](http://paperjs.org/reference/curve/)、[Unity SplineUtility](https://docs.unity3d.com/Packages/com.unity.splines@2.5/api/UnityEngine.Splines.SplineUtility.html)、[Unity CurveUtility](https://docs.unity3d.com/Packages/com.unity.splines@2.8/api/UnityEngine.Splines.CurveUtility.html)
- 向きのねじれ: Wang, Jüttler, Zheng, Liu「Computation of Rotation Minimizing Frames」ACM TOG 27(1), 2008（[Microsoft Research](https://www.microsoft.com/en-us/research/?p=344486)）
- 助言者の考え: `.superpowers/design-merge/jogensha-shisou.md` 56〜70 行
