# 01 型と値、要素と属性

## 型

| 型 | 中身 | コードの書き方 |
|---|---|---|
| Geometry | G の木（02 の「G の形」） | 変数 |
| Float | 実数 | `1.5` |
| Int | 整数 | `3` |
| Bool | 真偽 | `true`・`a < b` |
| float3 | 実数 3 つ（x, y, z） | `vec(1, 2, 0)`・`v.x` |
| int3 | 整数 3 つ | `int3(5, 5, 1)` |
| Rotation | 回転（クォータニオン） | `rot(x, y, z)`（度） |
| Xform | 変換（4×4。02 の「変換の持ち方」） | `affine(position:, rotation:, scale:, pivot:)` |
| Color | RGBA（直線の値）。まだ作らない | `rgb(1, 0.5, 0)` |

- 表示と保存の型の語は `geometry`・`float`・`int`・`bool`・`float3`・`int3`・`rotation`・`xform`。
- float3 と int3 の要素（`.x`・`.y`・`.z`）は、それぞれ Float と Int。

## 単一と Field

- 値には「単一」と「Field」の 2 つの形がある（Field の決まりは 03）。
- 単一の値はどこにでもつなげる。全要素に同じ値として広がる。
- Field は、Field を受け付ける入力にだけつなげる。

## 構造の入力

- 要素の数や並びを決める入力（Points の Count、Iterate の回数、選択肢の類）は、単一の値だけを受け付ける。
- 単一の値は、定数・マクロ・`time`・`seed` と、それらの計算から作れる。
- エディターとコードの読み取りは、Field を構造の入力につなぐことを拒み、理由（「Count は要素ごとに変えられない」）を出す。
- 構造の入力に小数が来たら、0 から遠い方へ丸める（`RoundHalfAway`。2.5 → 3、−2.5 → −3）。

## 計算

- `/` はいつも Float の割り算（`3 / 2` は 1.5）。
- 切り捨ての整数の割り算は `floordiv(a, b)`。余りは `%`（負の数では床の割り算に合わせる。Python と同じ）。
- `//` は注記の始まり。**筆者の判断**

## 型の変換

暗黙に変わるのは次だけ。ほかは関数（`len(v)` など）で書く。

| 元 | 先 | 決まり |
|---|---|---|
| Int | Float | そのまま |
| Float | Int | 0 から遠い方へ丸める |
| Bool | Int・Float | 0 / 1 |
| Float・Int | float3 | 3 つとも同じ値 |
| Int・Float | int3 | 3 つとも同じ値（Float は丸める） |
| int3 | float3 | そのまま |
| float3 | int3 | 要素ごとに 0 から遠い方へ丸める |
| float3 | Rotation | `rot(x, y, z)` と同じ回転 |

- 次はつながらない（線が赤になる）: Float・Int → Rotation（float3 を通して `rot(f, f, f)` になるのは意外なため）、int3 → Float・Int、Bool → float3・int3。
- Bool の入力に Float・Int をつなげるのは、演算のノードの入力だけ。

## 回転

- Rotation の値（ソケットを流れる値・定数・保存）はクォータニオンで持つ。理由: Morph などで回転を補間するときに必ず要る。
- 要素の向き（属性 `rotation` の列と、描画に渡す `#basis`）は 3×3 の行列で持つ。Set Rotation で書くときと、`rotation` を読むときに変換する。**筆者の判断**
- 補間するノードは、クォータニオンで slerp する。
- q と −q は同じ回転として比べる。**筆者の判断**
- `rot(x, y, z)` の回転の順は AE と同じ（R ＝ Rz·Ry·Rx、Z が先）。
- 画面の上の角度（Circle の Start Angle など）は、0° ＝ 上、時計回りが正（AE の画面の回転と同じ）。
- 保存の形は `quat(w, x, y, z)`。長さが 1 でない値は読まない（06）。**筆者の判断**

## 要素と属性

要素は G の木のエントリ（02）。属性は各エントリが持ち、描く値は経路に沿って重ねる（02 の「属性と、階層を重ねるときの規則」）。

| 属性 | 型 | 意味 |
|---|---|---|
| `id` | Int（64 ビットのハッシュ） | 生まれた経路で決まる番号。乱数の元（02 の「ID」） |
| `index` | Int | 並びの中の位置（0 から） |
| `count` | Int（単一） | 並びの数 |
| `position` | float3 | 位置。レイヤーの画素、原点はレイヤーの中央、y は下向き、z は奥向き。親の座標 |
| `rotation` | Rotation | 向き。親の座標 |
| `scale` | float3 | 大きさ（元のレイヤーに対する倍率）。親の座標 |
| `opacity` | Float | 0〜1 |
| `source` | Int | −1 ＝ 自分のレイヤー、0〜7 ＝ Layer 1〜8。どこも設定しなければ −1 として描く |
| `pick` | Int | 中の候補のどれを使うか（02 の「pick」）。なしのときに読むと −1。`store` には使えない |
| `L`・`conv` | 3×3・Xform | 残りの線形の行列（せん断など。既定は単位行列）と、エントリの変換 `T·R·S·L`（読むだけ） |
| `world.position`・`world.rotation`・`world.scale` | | 経路の積から作る、レイヤーの座標の値 |
| `visible` | Bool | 描くか |
| `weight` | Float | 効き目 |
| `q`・`s` | Float・Int | Order。既定は `q = index / (count − 1)`、`s = index`。Set Order で付け替える（04） |

## 名前付きの属性

- 要素に任意の名前の属性を足せる（Blender の Named Attribute）。`store(g, "ix", 式)` で書き、Field の中では `ix` と名前のまま読む。
- 組み込みのグループは、配置ならではの値を名前付きの属性として残す（04 の表。例: Grid の `ix`・`iy`・`iz` と `u`・`v`・`w`、Circle の `angle` と `t`）。
- 組み込みの属性と同じ名前は `store` できない（誤り）。同じ名前をもう一度 `store` したら上書き。
- 名前の解き方は 05 の「名前の解き方」。

## 入れ子の親

- 入れ子（`circle(…) |> grid(…)`）では、内側のエントリは 1 つ外のエントリの属性を `parent.<名前>` で読める（`parent.index`・`parent.ix`・`parent.position` など）。属性は写さず、木の外の階層を読む。
- 何段も外は `parent.parent.index`。
- `parent.position` は親の、親の座標での位置。レイヤーの座標は `world.position`。
