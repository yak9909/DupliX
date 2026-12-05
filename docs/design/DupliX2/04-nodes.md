# 04 ノードの種類と組み込みのグループ

ノードの深さの種類（Generator・Set・Flatten）と操作が扱う階層は 02。Field の評価は 03。ラックでの見せ方は 08。

## 組み込みのグループ

- 基本のノード（下）を組んだもの。ノード表示では 1 つのノード、ラックでは 1 行、コードでは関数呼び出し。
- 開くと中身が見え、「自分用にコピー」で編集できる（05 の「グループ」）。
- 本体の key の付け方は 02 の「key」。
- 速さのために C++ の実装に差し替えてよい。そのときも、グループのまま評価したものと要素の値と ID が一致する（試験で確かめる）。

### 配置のグループ

どれも入力 `geometry`（`G | null`。つながなければ `null` ＝ レイヤーそのもの）を持ち、受け取ったものを各コピーの中に入れて、外に 1 階層足す（02 の「配置」）。

| グループ | 入力（**太字**は構造の入力） | 残す名前付きの属性 |
|---|---|---|
| Grid | **Count X**・**Count Y**（Int、既定 5）、Spacing X・Spacing Y | `ix`・`iy`、`u`・`v` |
| Circle | **Count**、Radius、Sweep（弧の広さ。決まった向きを中心に左右対称に置く） | `angle`、`t`、`normal`（外向きの単位ベクトル） |
| Line | **Count**、Offset（float3。1 つごとのずれ） | `t` |
| Polar | **Rings**、**Count**、Radius、Step | `ring`、`ix`、`angle` |
| Fibonacci | **Count**、Radius、**Shape**（円盤 / 球） | `angle`、`t`、`h` |
| Sphere | **Rows**、**Cols**、Radius | `row`、`ix`、`lat`、`lon` |
| Point | **Count**（全部を原点に置く） | |
| Spiral・Rose・Torus | 各配置の数と大きさ。まだ作らない | `t`・`u`・`v` など |

- Grid は平面の 1 階層（`ix`・`iy` を残す）。奥行きは `line(count: 3, offset: vec(0, 0, 50)) |> grid(…)`（格子の各点に奥へ 3 つ）か `grid(…) |> line(…)`（格子を奥へ 3 枚重ねる）と組み合わせて書く。2 階層の格子は `line |> line` と書く。**筆者の判断**（1 階層にすること）
- **配置の引数は形を決めるものだけ。** 原点のまわりに並び全体を回すのと結果が同じになる角度（並びの向き）は持たない。並びの向きは後ろの Orbit で決める（ラックでも Orbit の行。08）。並びの形を変える角度（Circle の Sweep）は持つ。名前付きの属性（`angle`・`normal` など）は、配置が作ったときの形の値で、後ろの Orbit では変わらない。**筆者の判断**
- コピーの向きは配置が付けない（既定 0°）。外を向かせるのは Align Outward（下の「書き換えのグループ」）。
- 例（Grid の中身）:

```
group grid(geometry: geometry, count_x: int structural = 5, count_y: int structural = 5, spacing_x = 100, spacing_y = 100) {
    pts = geometry |> points#pts(count_x * count_y)
    a = pts |> store("ix", index % count_x)
    …
    return f |> set_position(vec((ix - (count_x - 1) / 2) * spacing_x, …))
}
```

### 書き換えのグループ

どれも深さ 0 で、Selection を持ち、呼び出しの `level:` が中の Set に当たる（02）。

| グループ | 入力 | 中身 |
|---|---|---|
| Modify | Position・Rotation・Scale・Opacity | 各属性に、要素の `weight` を掛けた量を効かせる |
| Rotate | Rotation（float3。X / Y / Z の 3 つの欄を 1 つにまとめたのは**筆者の判断**）、Local Space（既定オフ）、Pivot（Each Copy / Origin、既定 Each Copy） | 軸は Local Space が決める。オフ: 親の座標の軸（`rot(…) * rotation`）。オン: コピー自身の軸（`rotation * rot(…)`）。中心は Pivot が決める。Each Copy: 位置は変えない。Origin: 位置も配置の原点のまわりに同じだけ回す（中身は `set_position` ＋ `set_rotation`）。Local Space オフで Origin なら、並び全体が向きごと回る |
| Scale | Scale（float3、百分率、既定 100）、Local Space（既定オフ）、Pivot（Each Copy / Origin、既定 Each Copy） | オン: コピー自身の軸で掛ける。オフ: 親の軸で拡大する（`conv` に親の軸の拡大を掛ける。違いが出るのは、大きさが軸ごとに違い、かつコピーが回っているときだけ）。Each Copy: 位置は変えない。Origin: 位置も配置の原点から同じ倍率で広げる（中身は `set_position` ＋ `set_scale`） |
| Move | Position（float3） | `g |> set_position(world.position + position, space: world)`（レイヤーの座標で足す。**筆者の判断**） |
| Fade | Opacity（百分率、既定 100） | `opacity * (opacity / 100)` |
| Orbit | Rotation（float3、度） | 下の「Orbit」 |
| Align Outward | なし | 各コピーを、配置の原点から自分の位置へ向かう向きに回す（今の位置から決めるので、Orbit の後ろに置けば回した後の位置で向く）。**筆者の判断** |


### 値を出すグループ

LFO・ENV・Stagger・Cascade（下の「時間で動かす値」）。要素ごとのずれは `index`・`id` の Field で書く。

## Orbit

- 配置が作ったコピーの**位置**を、配置の原点を中心に回す。コピーの向き（`rotation`）は変えない。
- `circle |> orbit(…) |> grid` で円の後ろの Orbit を変えると、各リングがその場で回る。`grid |> orbit(…)` は格子全体の位置を回す。
- 配置の引数ではなく、配置の後ろに置く Set。Set の既定はいちばん外＝直前の配置が作った階層なので、どの配置（組み込みも利用者のグループも）の後ろでも同じに効く。
- 回転の順は `rot(x, y, z)` と同じ（01 の「回転」）。
- 中身: `orbit(rotation: float3 = vec(0, 0, 0), selection: …)` ＝ `g |> set_position(rot(rotation.x, rotation.y, rotation.z) * position, selection: selection)`。**筆者の判断**

## 値を出すノード（入力のノード）

| ノード | コード | 単一か Field か |
|---|---|---|
| Position・Index・ID・Rotation・Scale・Opacity・名前付きの属性 | `position`・`index`・`id` …・`ix` | Field |
| Pick | `pick`（なしは −1） | Field |
| Count | `count` | 単一（扱っている階層のエントリの数）。`count(within: parent)` などは Field（02 の「採番」） |
| Time | `time` | 単一（秒、レイヤーの時間） |
| Seed | `seed` | 単一（Random Seed） |
| Macro | `m1`〜`m32`（Float）、`i1`〜`i32`（Int）、`cm1`〜`cm8`（Color）、`pm1`〜`pm8`（Point）、Float3 のマクロ | 単一。種類・番号・名前は 07 の「マクロ」 |
| Random | `random(salt: 0x3fa1)`（0〜1。hash(id, seed, salt)） | Field |
| Noise | `noise(position * f, time)` | Field |

- 乱数・Jitter・Random の並べ方は ID から作る。並びの位置や数が変わっても、同じ要素の乱数は変わらない。

## 基本のノード（C++ で作る）

| 分類 | ノード |
|---|---|
| ジオメトリを作る | Points（数だけ作る。位置は原点）、Path（AE のマスクを読む）、Mask Vertices、Layer Alpha、Polyhedron（表を引く）、Scatter（偏りの少ない乱数の列） |
| 要素を書き換える | Set Position・Set Rotation・Set Scale・Set Opacity・Set Source・Set Visible・Set Weight・`pick` の Set（Set Pick）・Store（名前付きの属性） |
| 並びを変える | Merge、Place、Flatten、Delete、Sort・Shuffle、Morph・Pair・Move To Target |
| 配置 | Repeat（`repeat(count, step: Xform, offset:)`）、Along（パスに沿って配る）。どれも入力 `geometry` を持つ（02 の「操作の一覧」） |
| 変換 | Set Conv、Affine、Xform Math、Decompose（02 の「変換の持ち方」） |
| 値 | 入力のノード、演算のノード（下）、Combine XYZ・Separate XYZ、At、Nearest、Accumulate、Switch（`cond ? a : b`）、Capture（03） |
| 集計（並び全体から単一の値。**筆者の判断**） | Bounds（`bounds(g, position)` → `.min`・`.max`・`.center`）、Reduce（`sum`・`min`・`max`・`mean`） |
| レイヤーの情報（**筆者の判断**） | Layer Set（`layer_set(k)`。Layer k に AE のレイヤーが入っているか。単一の Bool） |
| ゾーン | Iterate（03） |
| 出口 | Output（Blend・Canvas。07） |

- Set Block は基本のノードではなく、そのノードだけのグループ（03）。Expression ノードは 05。

### Set 系

- すべての Set 系は Selection の入力（`selection:`、Bool の Field、既定は全部）を持つ。Selection が偽の要素は書き換えない。
- `space: world` でレイヤーの座標で書ける（02 の「Field の中の名前」）。
- Set Rotation の Rotation の入力は float3（度）も受け付ける（01 の「型の変換」）。X / Y / Z の一部に線があるときは、Y は −90〜90 だけ打てる（範囲の外はオイラー角に戻すと別の角度の組になり、線の軸の値と混ざるため。**筆者の判断**）。

### Merge

- 入力の数を変えられる（`merge(a, b, c, …)`。**筆者の判断**）。いちばん外の配列をつなぐ。ID は入力の番号 k ごと（02 の「経路の ID」）。
- 入れ子 `merge(merge(a, b), c)` をまとめて読むことはしない（鎖を足すと前の鎖の ID が変わることがあるため）。**筆者の判断**

### Delete

- `selection:` が真の要素を除く。後の `index` と `count` は詰まる。ID は変わらない。
- 要素を見えなくするだけなら Set Visible を勧める（動かしても番号が飛ばない）。**筆者の判断**

### 演算のノード

- 演算ごとにノードの種類を分けず、ノードの上の選択欄で演算子を選ぶ（Blender と同じ）。
- 種類は 5 つ: Math（Float・Int の算数と数の関数）、Vector Math（float3 の演算）、Compare（比較。出力は Bool）、Boolean Math（`&& || !`）、Rotation Math（回転の演算）。保存の種類の名前は 06。
- 使える演算: 算数・比較・論理（`+ − * / % ** == != < <= > >= && || !`）、関数（`sin cos tan asin acos atan2 sqrt abs floor ceil round min max clamp mix smoothstep len normalize dot cross`）、回転（`rot(x, y, z)`・`a * b`（合成）・`r * v`（ベクトルを回す）・`inverse(r)`・`slerp(a, b, t)`・`axis_x(r)` など）。
- 演算子によって入力の数と出力の型が変わる（`sin` は入力 1 つ、`clamp` は 3 つ、`dot` は Float を出す）。
- 使わない入力は隠す。隠した入力の線は外さずに残し、効かなくする。演算子を戻すと線も効き直す。
- 出力の型が変わって先の入力と合わなくなった線は、赤くして効かなくする（外さない）。
- 保存の種類の名前と演算子（`op=`）は 06、コードの書き方は 05。演算子の名前の一覧は作る人に任せる。

### Combine XYZ・Separate XYZ

- 独立したノード（Blender と同じ名前）。Separate XYZ は 1 つの float3 の入力から X / Y / Z の 3 つの出口。

## 何を描くか（`pick`・Layers）

`pick` の解決の決まり（いつ選ぶか・ID・選び直し）は 02 の「`pick`」。

### `pick` の Set

**筆者の判断**

- `pick(geometry, value: Int の Field = 0, selection: Bool の Field = true)`。扱う階層（既定はいちばん外＝直前の配置が作った階層）のエントリの属性 `pick` を書く。`level:` はほかの Set と同じ。
- **`from:`:** `pick(…, from: c)`（c は候補を束ねた merge の key）は、c の階層（02 の「merge も参照にできる」）の 1 つ外のエントリに書く。つまり「c の候補から選ぶ」。鎖のどこに置いても、間に配置や Set が入っても、同じエントリに書く。`level:` と一緒には書けない。c の階層が上流にまだないとき（最初の配置より上に置いたとき）は効かず、問題の一覧に「候補を受け取る配置がありません」と出す。例: `layers = merge(layer(1), layer(2))`、`layers |> circle(count: 3) |> circle(count: 4) |> pick(index(level: g_circle_2) % 2, from: layers)` は、外の組ごとに赤・青を交互にする。**筆者の判断**
- 表示名は Set Pick（読む側の入力のノード Pick と、追加のメニューで見分けるため）。
- 番号の作り方: Sequence（Index Table: 回数の表を展開した番号の列、Start at copy）、Random（Weighted Random: Chance と Seed、rendezvous hashing）、Input（任意の Int の Field）。
- 範囲の外の番号は 02 の「`pick`」。
- **Index Table:** 入力 Index（つながなければコピーの番号）・Offset。出力は `表[(Index + Offset) mod 表の長さ]`。
- **Weighted Random:** 重み付きの rendezvous hashing。候補を 1 つ足しても、その取り分だけが入れ替わる（累積分布の方式は採らない）。
  - 各行の鍵は、行を足したときに付けて保存する番号（引数として保存し、コードにも書く。既定の並びと同じ番号なら書かない）。行を並べ替えても各コピーの選ばれ方は変わらず、行を消すとその行だったコピーだけが選び直される。
  - 式は実装のものに固定し、変えない（変えると保存済みの絵が変わる）。固定の値の試験で守る。

### 候補

- 候補は Merge で 1 つの G に束ね、配置の入力 `geometry` に渡す。配置の後ろの `pick` の Set で、コピーごとに番号を決める。

```
layers = merge(layer(1), layer(2))
g = layers |> grid(count: …) |> pick(index_table("0 0 1"), from: layers)
h = merge(a |> points(1), b |> points(1)) |> circle(count: 6) |> pick(index % 2)
```

- **候補の 1 行は 1 エントリ。** 候補の数 n は行の数。**筆者の判断**
  - レイヤーの行は `layer(k)`。組み込みのグループで、中身は `points#pts(1) |> set_source(…)`（葉 1 つ）。k が 1〜8 なら `set_source(k − 1)`（`source` は 0 始まり。01）、k が 1 より小さければ This Layer（`set_source(-1)`）。
  - `layer(k, count: c)` は c 行に広がる（k から順に）。
  - 左の鎖の行は `鎖 |> points(1)`（鎖全体を包む 1 エントリ）。`merge(a, b)` のままだと、a・b のいちばん外のエントリの数だけ候補が増える。
  - `pick` で選ぶと包んだエントリは外れ、ID は包む前と同じ。
- **空のレイヤーの行:** AE の Layer の欄が空の行の扱い。**筆者の判断**
  - `layer(k)` の行は、空でも候補として残り、This Layer を描く（In sequence の番号は行に付いたまま）。
  - `count` 2 以上の行は、空のレイヤーを飛ばして広がる。
  - Random は空の行の重みを 0 にする（`weighted_random` の引数 `rows`）。
  - 候補が 0 個なら何も描かない（02 の「n が 0 なら空」）。
- 候補がどれもレイヤー（葉）なら、選び直しは Set Source と同じ計算で済む。

### Set Layer

**筆者の判断**

- 中身は `set_source` に `index_table`（In sequence）か `index_table(…, index: weighted_random(…, rows: …))`（Random）をつないだ決まった形。
- 空の欄のレイヤーの重みは上の「候補」と同じ。In sequence で欄が空のレイヤーに当たったコピーは、Set Source と同じ扱い。
- ラックで使う所は 08（Merge のラックだけ）。

## 順番（Order）

**筆者の判断**

- 順番を使うグループ（Stagger・Cascade など）は、順番を入力 `order:`（Field、既定は `index`）で受け取る。要素に順番の属性は置かない。値の小さい順に進む（同じ値は flatten の順。02 の `rank`）。
- ラックとグループの Order の欄は、`order:` につなぐ Field の決まった形を選ぶもの。

| Order | `order:` につなぐもの |
|---|---|
| Index | `index` |
| Parent / Child（入れ子の後） | `index(level: 外の配置)` / `index(within: parent)` |
| Random | `random()` |
| Distance | Center からの距離（Center は既定で並び全体の外接箱の中心、Point のマクロも選べる） |
| X / Y / Z | `position.x` など |
| t（t で決まる配置） | `attr("t")` |

- 数が変わる（Count のマクロにキー、Merge の入力の数が変わる）と、順番の割合（何番目 ÷ 数）は変わる。数に依らない時刻には、Stagger の Interval（1 つごとの秒）を使う。

## Morph と対応付け

- **補間する属性:** 位置（線形）、向き（slerp）、大きさ・透明度（線形）、色（OKLab で線形）、名前付きの属性（数とベクトルは線形）。
- **補間しないもの:** ID・`t_i`・`source`・それ以外の名前付きの属性。進み具合が 0.5 を超えたら行き先のものに切り替える。
- 要素は並びから取り除かない。「消える」は `visible` を偽にすること。
- 数が時間で変わる入力どうしの対応は、飛ぶことがある（仕様）。
- Morph・Pair の入力と出力の階層は 02 の「操作の一覧」。

### Morph

- 入力: 形 1〜K、Morph の値（1.5 なら 1 番目と 2 番目の中間）、**Match**（Spread（既定）/ One-to-one）。
- 出力の数は N_max（全部の形の数の最大）に固定する。
- スロット i が使う形 k の要素: Spread なら floor(i × N_k / N_max)（少ない形では 1 つの要素を複数のスロットが使う＝重なって集まる）。One-to-one なら i < N_k のときだけ。
- One-to-one で相手のいないスロットは、その形にいる間は見えない。進み具合に合わせて透明度でフェードする（25 → 12 なら、13〜25 番は 12 の形へ近づくにつれて薄くなる）。
- ID は 02 の「経路の ID」。Morph の途中で切り替えない（下流の乱数が途中で跳ばないように）。重なった要素どうしも ID が別なので、乱数でずらせる。
- 3 つ以上の形では、隣り合う 2 つの形の間を補間する。

### Pair と Move To Target

Morph 以外でも使う部品。

- **Pair:** 入力は元の形と候補の形（候補は `visible` で絞る）、決め方（Spread / One-to-one / Nearest / Random / Point）。出力は、行き先の位置・向き・色を属性として持たせた元の形。
  - Nearest は Pair Time（構造の入力、時間で変えない）の時点で対応を決める（動くと相手がフレームごとに入れ替わって飛ぶため）。
- **Move To Target:** Amount（マクロ・ENV・Stagger から入れる）。着いたときに縮める・薄くする・消す（`visible` を偽）を選べる。

### Absorb（吸い込み）

- 独立したノードにせず、プリセットにする: Set Visible ＋ Pair（Nearest、候補は残る要素）＋ Move To Target（着いたら消す）。
- 「縮めて消す Morph」は、One-to-one の Morph ＋ Absorb のプリセット。
- 使い始めの人に見せるのは Morph と Absorb だけ。

## 時間で動かす値

AE のキーフレームを打てるのはマクロだけ（07）。中の値を時間で動かすには、次の値のグループをつなぐか、マクロに出してキーやエクスプレッションを打つ。

| グループ | 出力 |
|---|---|
| LFO | 周期の波（Sine / Triangle / Square / Saw / Random Hold）。Rate、Phase、要素ごとの Phase のずれ |
| ENV | 時間の変化。Start からの Attack / Hold / Release とカーブ。要素ごとに開始を `t_i` にできる |
| Stagger | 要素ごとの進み具合 r（Drive Time / Progress、Duration / Interval、Transition、Easing、Jitter、順番 `order:`（上の「順番」））。出力は r か 1 − r（Remaining）。要素の `t_i`（開始時刻）もここで決まる |
| Cascade | 段数 k |
| Field | Point のマクロからの距離で 1 → 0 |
| Map | Layer の画素の明るさなど（03 の「画素を読む Field」） |

- 出現（Reveal）は、Stagger の Remaining を「出る前の姿」に効かせる（大きさに −100% → 出る前は大きさ 0）。

## Emitter（配置 ＋ 時間のずらし ＋ 出た後の動き）

粒子の見た目を、前のフレームを使わずに作る。

| 部品 | ノード | 例 |
|---|---|---|
| どこから出るか | 配置（全部を最初から並べる） | 円の上、点 1 つ、レイヤーのアルファ |
| いつ出るか | Stagger（Interval で 1 つごとに何秒。毎秒 R 個 ＝ Interval 1/R。全部 0 秒なら爆発） | 毎秒 30 個 |
| 出た後どう動くか | Motion: 経過 age ＝ t − t_i（t_i より前は描かない） | 初速・重力・乱れ |
| いつ消えるか | Life（age が Life を超えたら描かない）、ENV で消え方 | 2 秒で薄くなって消える |
| 出し続けるか | Loop（同じ要素が周期ごとに生まれ直す。Period（秒）で指定し、t_i は周期の中に収める）。Pre-roll（秒）で、0 秒の時点ですでに湧き続けている状態から始める | 少ない数で湧き続ける |

- Life ≦ Period（1 つの要素を同時に 2 か所に描けないため。エディターが Life を Period に収める）。周期は秒で決まるので、要素の数を変えても周期は変わらない。
- **Motion の式**（age と要素だけで決まる）:
  - 位置 ＝ 出た位置 ＋ 初速 × age ＋ ½ × 重力 × age²
  - 空気抵抗は速さに比例する抵抗だけ（閉じた式があるのはこれだけ）: 位置 ＝ 出た位置 ＋ (初速 − 終端速度) × (1 − e^(−k·age)) / k ＋ 終端速度 × age（終端速度 ＝ 重力 ÷ k）
  - 初速 ＝ 向き（外向き / 接線 / 指定の方向）× 速さ、要素ごとの乱れ（Spread・Speed Random、hash(ID)）
  - 乱流 ＝ Curl Noise を「乱流を足す前の位置」と age で評価した変位に、age ＝ 0 で 0 になる立ち上がり（Fade In）を掛けたもの
  - 風 ＝ 一定の力（重力と同じ式）
- Motion の入力（初速・重力・風・空気抵抗・乱れの強さ）と出た位置は、t_i の時刻の値を使う。理由: 今の t の値を使うと、マクロを動かしたときに、もう飛んでいる粒の軌跡が丸ごと変わる。評価の仕方は 03 の「別の時刻での評価」。
- **作らないもの:** 粒どうしの衝突・跳ね返り・引き合い、途中の出来事で別の粒を出す。前の状態が要るため（思想 1）。
- プリセット: Emitter（湧き出し）、Burst（爆発）、Fountain（噴水）、Rain（降らせる）、Disperse（配置が崩れて飛び散る）。

## Layer Alpha

- レイヤーのアルファに点を敷き詰める。Sample Time（読む時刻。時間で変えない構造の入力）を持ち、一度読んだ点の並びをキャッシュする。
- 読むレイヤーは Layer 1〜8 のパラメータで選ぶ（07）。

## 未決

- Spread で集まったとき、半透明の要素が重なった所だけ濃く見えるか（確かめる）。
- 色（Color 型・Appearance・Gradient・Color Blend・Tint）は、まだ作らない。作るときに、色と透明度の順番（グラフの上流から下流へ）と Gradient の補間を決める。
- Modulator の深さ（「基準 ＋ 深さ × LFO などの出力」を欄で決める仕組み）を持つか。今は Expression ノードの式で書く。作るときに利用者に訊く。

## 後の候補

- **パスと分割（筆者の判断）:** t で決まる配置（Line・Circle、後の Spiral・Rose・Along）の中身を、「分割（各コピーの t を作る。既定は等間隔、ほかに距離の間隔）」と「パスの関数（t から位置を出す値のノード。`line_at(t, …)`・`arc_at(t, …)`・`mask_at(t, …)`）」の 2 つに分けて組む。開くとこの 2 つが見える。分割を変えると点の間隔が変わり、パスの関数を `mix` すると形の間を行き来できる。
- **Grid の数える順（筆者の判断）:** Grid に Order（Rows first / Columns first）を足す。index と flatten の順が変わり、In sequence がその順に進む。
- **乱数の元を選ぶ（筆者の判断）:** Random と Weighted Random に入力 `id:`（Int の Field、既定は `id`）を足す。`random(id: index(within: parent))` なら、どの格子の点でも円の中の並びが同じ乱数になる。
- Flow（t で決まる配置の t をずらしてループさせる）。
- Output の Billboard（コピーがいつもカメラを向く）・Depth（奥から描く順）。
- コピーごとに素材の時刻をずらす（タイムサンプリング）、Morph の変化の時刻をコピーごとにずらす、大きさを変えるときの動かない点（最初・最後のコピー・番号・配置の角・ヌル）、色のグラデーション。
