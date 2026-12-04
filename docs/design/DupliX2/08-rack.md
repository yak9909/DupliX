# 08 ラック表示

## 目的

- 初心者が一目で分かる、シンプルな見せ方。難しい機能は見せない。ノードと 1 対 1 でなくてよい。
- 初心者は「Set Rotation の rotation はどう設定するのか」「`m3/100` とは何か」「`where` とは何か」が分からない。
- 見せ方の決まり（隠した設定の印を付けない、上の行で選択肢が変わるドロップダウンを使わない、AI っぽい言い方を出さない）はマスターの思想 13。
- ラックはエディターの中の表示の 1 つ。AE の Overview にラックを出すのは後で考える。**筆者の判断**

## 作り（コードの鎖から作る）

- ラックはコードの `|>` の鎖を縦にしたもの。1 行（**ユニット**）＝ 1 つの関数呼び出し、欄 ＝ 引数、行と行の間 ＝ `|>`。上が内側（上流）、下が外側（02 の「`|>` と合成」）。
- ユニットは 1 つ以上のノードからなる。ユニットの間はアプリがつなぐ（前の段の G を次の段の最初のジオメトリの入力へ）。凝ったつなぎはノード表示で。
- ラックはコードの構文から作る（グラフのパターン照合はしない）。
- **ラックにできる段（筆者の判断。レビュー役の勧め）:** 次の 2 つを満たす段。
  - G を 1 つ受け取って G を返す呼び出しで、`|>` でつながっている。
  - 引数が、定数・マクロ・マクロを使う式・Selection のリストのどれか。
- 満たさない段は、その段だけを**文字のユニット**にする（その段のコードを文字で見せる。クリックで編集、右クリックで Show in Nodes）。鎖の残りはユニットのまま。
- 利用者のグループや文字のユニットの中で Layers の候補を書き換える形は、ラックでは見せない（文字のユニット）。
- 1 つの途中の結果を何か所でも使い、分かれては合流する形（一般の DAG）は、ラックでは見せない。左の鎖の一覧と Merge で表せる所までで、それ以外は文字のユニット。
- ユニットの種類は、深さ（02 の「3 つの種類」）で決める（ノードの分類では決めない）。

## 左の鎖の一覧と Merge

```
 ┌ Copies ─────────────┐  ┌ Grid of Layer 1 ─────────────────────────────┐
 │ ▸ Grid of Layer 1   │  │ Layers   Order [Random ▾]  Seed [ 1 ]        │
 │   Circle of Layer 3 │  │ [  6 ]  Count            Circle              │
 │ ＋ New copies        │  │ [ 50 ]  Radius                               │
 │━━━━━━━━━━━━━━━━━━━━━│  │ [  0 ]  Rotation Z                           │
 │ ⇣ Merge             │  │ [  5 ]  Count X          Grid                │
 └─────────────────────┘  │ [ 30 ]  Rotation Z       Rotate              │
                          │ ▸ Selection   Index of grid = 1, 3, 5        │
                          │ ＋                                           │
                          └──────────────────────────────────────────────┘
```

- **左のリスト:** Output に合流する鎖を 1 行ずつテキストで並べる。クリックでその鎖のラックを右に出す。
  - 行の名前は中身から自動で作る（「Grid of Layer 1」: いちばん下の配置と発生源）。ダブルクリックで名前を付けられる（鎖の頭のノードの Label に保存。06）。**筆者の判断**（自動の名前）
  - 「＋ New copies」で新しい鎖を足す。中身は Layers（This Layer）と Grid（既定の値）。Merge の入力を 1 つ増やしてつなぐ。理由: Layers だけの鎖は 1 枚しか描かず、初心者が「何も起きない」と迷う。**筆者の判断**
  - 別の鎖の Layers の候補に入っている鎖は、一覧に「used in <鎖の名前>」と薄く出す。**筆者の判断**
- **Merge** はリストの一番下に固定し、太い区切りの下に別の色・印（⇣）で出す。鎖が 1 本だけのときも出す（全体に掛けるユニットの置き場所がいつも同じになるため）。
- **Merge のラック:** Merge の行を選ぶと、右に「合流の後」のラック（Merge から Output までの `|>` の鎖）を出す。グラフに Merge のノードがなければ、Merge のラックにユニットを足した時点で作る。
  - Layers はない（そこで候補を受け取る配置がないため）。
  - 置けるのは、深さ 0 の Set のユニット（Rotate・Scale・Move・Fade・Orbit・Set Block・深さ 0 の利用者のグループ・Set Layer）、Flatten、配置（「合流した結果の全体を並べる」）。Reassign は置けない。
  - Set のユニットの扱う階層と Selection は、全部のコピー（`level: leaves`）で数え、名詞は「of copy」。書き出しはいつも `level: leaves` を書く。Merge のラックに置いた配置より下のユニットは、その配置が「すぐ上の配置」になる。**筆者の判断**（配置より下）

## ユニットの一覧

| ユニット | 欄 | コード（例） |
|---|---|---|
| **Layers**（いつも一番上） | 候補の行（レイヤーか左の鎖）、Order（In sequence / Random）、行ごとの × 回数か Chance、Start at copy / Seed | `merge(layer(1), a \|> points(1)) \|> grid(…) \|> pick(…, level: g_grid)` |
| **配置**（Grid・Circle・Line ほか。深さ ＋1 の利用者のグループも） | 配置の引数、Rotation X / Y / Z（すぐ後ろの Orbit を畳んだもの） | `grid(count: …, spacing: …) \|> orbit(rotation: …)` |
| **Orbit**（畳めないとき） | Rotation X / Y / Z、Selection | `orbit(rotation: …, selection: …)` |
| **Rotate** | Rotation X / Y / Z、Local Space、Selection | `rotate(rotation: …, local: true, selection: …)` |
| **Scale** | Scale X / Y / Z（%）、Local Space、Selection | `scale(…)` |
| **Move** | Position X / Y / Z、Selection | `move(…)` |
| **Fade** | Opacity（%）、Selection | `fade(…)` |
| **Reassign** | Order、候補の行（Layers の候補から選ぶ）、Selection | `pick(…, level: g_grid)` |
| **Set Layer**（Merge のラックだけ） | 候補の行（レイヤーだけ）、Order、× 回数 / Chance、Start at copy / Seed、Selection | `set_source(index_table("0 1"), level: leaves)` |
| **Set Block** | なし。▸ で中身をコードの文字で見せる（✎ でコード表示を開く）。中の文をユニットに対応させない（**筆者の判断**） | `g \|> each { … }` |
| 利用者のグループ | グループの引数（表示名・既定値・範囲は作った人が付ける） | `ring(…)` |

- 各ユニットの中身（組み込みのグループ）は 04。
- **ユニットの中身を見る:** ▸ で開くと、中身が `|>` の鎖なら字下げのラックで出す。組み込みは読むだけ。利用者のグループの中を直すと、同じグループを使う所がすべて変わる。右クリックの「Make Local Copy」で、その場所だけのコピーにする（05 の「自分用にコピー」）。

## 配置の Rotation（Orbit を畳む）

**筆者の判断**（配置の行に Rotation を出す見せ方）

- 配置（深さ ＋1 のユニット。組み込みも利用者のグループも）の行には、いつも Rotation X / Y / Z の欄を出す。深さ ＋2 以上のグループの行にも出し、その Orbit はいちばん外の階層を回す。
- その配置のすぐ後ろに Selection なしの Orbit があれば、その値をこの欄に出し、Orbit は別のユニットとして出さない（1 つのユニットに畳む）。なければ欄は 0 で、0 でない値を打つと、すぐ後ろに Orbit を足す。
- Selection のある Orbit や、配置のすぐ後ろでない Orbit は、ふつうのユニット「Orbit」として出す。
- **畳む規則の細部:**
  - 畳むのは、Orbit の `level:` が既定か、その配置の階層を明示したものだけ。
  - 書き出しの順は「配置 → `orbit` → `pick`」。これはラックが段を作る・直すときに書く順で、利用者がコードで別の順に書いたものは、そのまま読み、並べ替えない。
  - 「すぐ後ろ」は、すでに畳んだ行（Layers に畳んだ `pick` など）を飛ばして数える。
  - 欄から新しく足す Orbit は、配置のすぐ後ろ（Selection のある Orbit があれば、その前）に入れる。
  - 畳んだ Orbit は配置と一緒に動き、配置を消すと一緒に消える（取り消しは 1 回分）。
  - 欄を 0 にしても、Orbit を消すのはマウスを離したときで、値が全部「定数の 0」のときだけ。マクロや式がつながっていれば消さない。

## Selection

### 見せ方

- Set 系のユニット（Rotate・Scale・Move・Fade・Orbit・Reassign・Set Layer）には、いつも Selection の行を出す。Layers に畳んだ `pick` は Selection を持たない（02）。
- 閉じた状態は 1 行の要約、▸ で条件のリスト。

```
 [ 30 ]  Rotation Z          Rotate
 ▸ Selection   All
 ─────────────────────────────────────
 [ 30 ]  Rotation Z          Rotate
 ▾ Selection   Index of circle = 1, 3, 5  and  Random 50%
       Index   [ 1, 3, 5 ]   of circle
   ∩   Random  [ 50 ] %  Seed [ 1 ]    ☐ Invert
   ＋ Add condition
```

- **要約（筆者の判断。レビュー役の勧め）:** 空なら「All」。2 件まで書き、残りは「… ほか N 件」。モードは「and」（Intersect）・「or」（Add）・「except」（Subtract）、Invert は「not」。
- **数える単位:** 条件は、その行のすぐ上の配置のコピーの番号で数え、名詞（「of circle」「of grid」。すぐ上がなければ「of copy」）を行に出す。選択肢の増える欄ではなく、決まった規則。外の配置の番号で選ぶのは、ノード表示で `index(level: …)` を使う。
  - 例外: Reassign の Selection は、その Reassign が書く階層（`level:`）のコピーの番号で数え、名詞もその配置の名前を出す。
  - Merge のラックは上の「Merge のラック」。

### 条件の行

| 条件 | 欄 | ノード（決まった形） |
|---|---|---|
| Index | 番号の指定（`3`、`1, 3, 5`、`10-20`） | Index（level ＝ すぐ上の配置）→ Compare（Equal、または範囲は Greater Equal と Less Equal）。複数の番号は Boolean Math (OR) |
| Every | N 個おき、開始 | Index → Math (Modulo) → Compare (Equal) |
| Random | 割合 %、Seed | Random（その配置のコピーの ID）→ Compare (Less Than) |
| Position | 軸、最小、最大 | Position → Separate XYZ → Compare ×2 → Boolean Math (AND) |

- **行の結び方:** 上から順に評価し、行ごとにモードを持つ。最初の行のモードは使わない。
  - Add: 上までの結果に足す（OR）。
  - Intersect: 上までの結果を絞る（AND）。新しく足した行の既定。
  - Subtract: 上までの結果から除く（AND NOT）。
- 各行の Invert は、その行の条件を反転してから結ぶ。
- リストが空なら全部が真（Selection は未接続、コードは引数を省く）。
- 真偽のまま（重み 0〜1 にはしない。**筆者の判断**、レビュー役の勧め）。効き具合が要るときは、別の入力として後で足す。

### ノードとの往復

- 1 行は「条件のノード →（Invert なら Boolean Math (NOT)）→ Boolean Math（前の結果と）」。ノードの並びと Boolean Math の木の組み方（左から畳む、定数を右に置く）を 1 通りに決める。ラック → コード → ラックで同じ形に戻る。**筆者の判断**
- ノード表示では、Selection を作るノードの塊を Frame で囲み、どこまでがリストかを見せる。
- **形が崩れたとき:** ノード表示で決まった形から外れる変更をしたら（Compare の種類を変える、間に Math を挟むなど）、その Selection の欄だけを式の文字で見せる（「ƒ index % 3 == 0」。クリックで Show in Nodes）。ユニットのほかの欄はそのまま。
- **共有:** 1 つの Selection の塊を複数の Set 系につないだら、ラックでは同じ色の印を付ける。片方を直すと両方が変わる。右クリック「Make Separate」で切り離す（塊を写す）。

## Layers

```
 Order [In sequence ▾]          Start at copy [ 1 ]
 [Layer 1] × [ 2 ]
 [Layer 2] × [ 1 ]
 [Layer 3] × [ 3 ]
 ＋
 1 1 2 3 3 3 │ 1 1 2 …   (row by row →)

 Order [Random ▾]               Seed [ 1 ]
 [Layer 1] Chance [ 70 ]  70%
 [Layer 2] Chance [ 30 ]  30%
 ＋
```

- 候補の一覧。行はレイヤー（This Layer・Layer 1〜8）か左の鎖。Order で最初の選び方を決める。候補の持ち方（1 行は 1 エントリ、空のレイヤーの行）は 04 の「何を描くか」。
- 行が This Layer の 1 つだけのときは「This Layer」の 1 行（Order は出さない）。これは `elm` が null と同じ。ラックで行を全部消すと、この形になる。
- Layers は消せない（右クリックの Remove も X も効かない）。理由: 何を並べているかがいつも分かるようにする（C4D・Blender・Cavalry・Trapcode も、候補の一覧は生成元が必ず持つ）。
- **In sequence:** 行は「レイヤー × 何個続けるか」。同じレイヤーを何行置いてもよい。Start at copy は画面では 1 から数える。
- **見本の 1 行:** 並びの最初の 1 周と次の周の頭を、レイヤーの番号（1 から）で出す。数える順（「row by row →」など、配置の種類ごとに決まった言葉）も添える。
- **Random:** 行は「レイヤー Chance [数]」、右に割合（%）を自動で出す。言葉は Seed。
- **Order を切り替えたとき:** 前の値を持ち越さない。Random にしたときは同じ割合から始め、戻したときは × 1 から始める。
- 画面に出さないもの: 0 から数える番号、表の生の列、Index Table・Weighted Random というノードの名前、Index の入力。
- **中身:** 候補の Merge と、一番上の配置のすぐ後ろの `pick` の Set（Order の欄はこの `pick` の値）。この `pick` は Layers に畳み、別のユニットとして出さない。**筆者の判断**（以下の規則）
  - Layers の `pick` は Selection を持たず、`level:` を明示する（候補を受け取った配置の階層）。書き出しでは `level:` をいつも書く。
  - 畳むのは、候補を受け取る配置の後ろで最初の `pick` のうち、Selection がなく、`level:` が既定かその配置のもの（「すぐ後ろ」を探すときは、畳んだ Orbit の行を飛ばす）。
  - ラックの差し込み・移動・削除で候補を受け取る配置が変わったときは、Layers の `pick` の `level:` を付け替える。
- リングの単位で選ぶ（入れ子の配置の外の段で数える）のは、ラックでは扱わない。ノード表示で Index に式をつなぐ。

## Reassign（選び直し）

- 書く階層（`level:`）のコピーごとに、Layers の候補から番号を選び直す。新しい候補は足さない（C4D の Effector の Modify Clone、Cavalry の Shape Id、Houdini の `variant` の書き換えと同じ形）。
- 欄: Order（In sequence / Random）、候補の行（Layers の候補から選ぶ。× 回数 / Chance）、Start at copy / Seed、Selection（選ばれたコピーだけ選び直す）。
- 意味はどこに置いても同じで、結果だけが置き場所で変わる。Grid と Circle の間なら「選び直した同じ格子を円に並べる」、最後なら「全部のコピーがばらばら」。
- 中身は `pick` の Set で、`level:` は候補を持つ階層（Layers を受け取った配置が作った階層）。ラックはこの `level:` を明示して作る。

```
layers |> grid(…) |> pick(…, level: g_grid) |> circle(…) |> pick(random(…), level: g_grid)
```

- 選び直しと下流の決まり（選び直すと中への変更が消える）は 02 の「`pick`」。
- **上書きの見せ方:** 下の Reassign が Selection なしでコピー全部を選び直すとき、Layers の Order の欄に「ⓘ Reassign below re-picks every copy」と出し、Order の欄だけを薄くする。候補の行は薄くしない（候補としては使われているため）。注記を押すとその行へ飛ぶ。**筆者の判断**
- **名前:** Reassign（次点は Re-pick）。**筆者の判断**（先例を調べて選んだ）
  - 先例: Houdini の Attribute from Pieces（「どのモデルを使うかを点に assign する」）、tyFlow の Shape operator（「パーティクルにメッシュを assign する」）。選び直しに一番近いのは X-Particles の xpGeometry。番号を選ぶ語は C4D の Modify Clone、Blender の Pick Instances、Cavalry の Shape Id。
  - 理由: Reassign は、業界でよく使う assign に re- を付けた辞書にある語で、「上で決めた割り当てを選び直す」がそのまま伝わる。Repick は辞書にない語。Assign Layers は最初の割り当てに読め、候補が形（左の鎖）のときに「Layers」が合わない。

## Set Layer（Merge のラック）

- 合流したコピーに、候補のレイヤーを順に・乱数で割り当てる。中身は 04 の「Set Layer」。
- 鎖のラックには出さない（鎖では Layers と Reassign が同じ役をするため）。**筆者の判断**
- Selection なしで全部のコピーに書くとき、各鎖の Layers の Order の欄に「ⓘ Set Layer in Merge sets every copy」と出す（Reassign の注記と同じ見せ方）。鎖の一覧の「used in」の印は変えない。

## 値の欄

| 欄の中身 | 見せ方 |
|---|---|
| 定数 | 白い文字の数値 |
| マクロ 1 つ | そのマクロの色の数値（計算した今の値）＋右に薄く「● 名前」（名前がなければ「● M3」） |
| マクロを使う式（`m3 / 100` など） | 計算した値をマクロの色で＋「ƒ」。クリックで式を開き、マクロは名前で見せる（`Spread / 100`） |
| Field の式（`index`・`random()`・`time` などを使う） | 値の代わりに「ƒ」と式の短い文字 |

- 上の表の見せ方（色・薄い名前・ƒ）は**筆者の判断**。
- 値を行の最初に出し、全行で値の列をそろえる。
- マクロの色は全部の場所でそろえる。色そのもの（**筆者の判断**）は、マクロごとに決まった色（番号から決める繰り返し。名前を付け替えても変わらない）。ベクトルの箱・1 行の欄・Macros の欄のどこでも同じ色（`MacroColour`）。
- **欄に入れてよい式（筆者の判断）:** 出口が 1 つの Expression ノードで、その入口がすべて Macro ノード（またはつながっていない）もの。それ以外がつながった段は文字のユニット。
- 入力につながった Expression ノードの出口が 1 つで、その使う先がその入力だけのときは、欄に式を出し、欄で直すとその Expression ノードの式が変わる。定数やマクロの欄に名前を含む式を打つと、出口 1 つの Expression ノードを作ってつなぐ。
- 式を打つ欄では（**筆者の判断**）、マクロは `M3` の形で書く（名前の空白・重なり・組み込みの名前とのぶつかりを避けるため）。確定した後の表示は名前。ラックでは入口を見せられないので、知らない名前は誤り（その場で読む名前（05）と `attr("…")` だけ）。
- 入力の表示名（Count・Spacing など）を出す。コードの引数名は画面に出さない（表示名は 09）。

## 操作

- ユニットはクリックで選べる（選んだユニットは枠を明るく）。X で消す（取り消しで戻せる）。
- **ドラッグで並べ替え:** ユニットの見出しをつかんで上下に動かす。置ける所に線を出す。置けない所（Layers より上など）には出さない。
- **偶数行の色:** パラメータの行を 1 行おきにわずかに明るくする（ユニットの区切りでは数え直さない）。
- **値のドラッグ:** 左右のドラッグで値を変える。Shift で 10 倍、Ctrl で 0.1 倍。ドラッグの間は AE にすぐ反映する。マクロにつながった欄はドラッグしない（マクロの値は変えない。07）。式の欄はクリックで式を開く。
- **Macros からドラッグ:** 欄に落とすと、そのマクロをつなぐ。
- **値の右クリック:** Reset（既定の値）、Connect Macro ▸（M1〜M32 / I1〜I32、名前つき）、Disconnect Macro（今の値を定数として残す）、Expose as Macro（07）、Edit Expression、Show in Nodes。**筆者の判断**
- **ユニットの右クリック:** Move Up / Move Down、Remove、Show in Nodes、Make Local Copy（利用者のグループ）。
- **「＋」:** ユニットの一覧を出す。

## やらないこと

- 一般の DAG をラックで見せること。
- ラックで外の配置の番号で数えること（ノード表示で `index(level: …)`）。
- 指定した点を中心に回すこと（ノード表示の Set Position ＋ Set Rotation）。**筆者の判断**
- 要素ごとに 2 つの結果から選ぶ Switch（構造の違う結果のエントリの対応が決められないため）。**筆者の判断**（レビュー役の勧め）
- Selection の重み（0〜1）。
- 入れ子の Merge をラックで開くこと。
- コンポ画面での強調表示・中心のハンドル（後の候補）。

## 作る人に任せること

- 画面の細部（色、行の高さ、区切り、ユニットの名前の置き場所）。値の列がそろうことだけは必須。
- 表示名の表、Selection の名詞の表。
- ユニットの中のノードの key の付け方（02 の key の規則と ID の決まりを守る）。

## 確かめ方

- コード → ラック → コードで同じ文字。表せない段は文字のユニットになり、鎖の残りはユニットのまま。
- Selection: 4 つの条件 × 3 つのモード × Invert が、決まったノードの形とラックの行の間で往復する。形を崩すと欄だけが式になる。共有と Make Separate。
- Layers と Reassign: 行 ↔ 表の往復（同じレイヤーの行を含む）、見本の 1 行、Order の切り替え。Reassign を Grid と Circle の間と最後に置いたときの絵。
- 配置の Rotation: 位置だけが回り、コピーの向きは 0° のまま。欄を 0 でなくすると Orbit が足され、マウスを離したときに値が全部定数の 0 なら消える。
- Merge のラック: Set Layer の In sequence・Random・Selection、上書きの注記。
