# Layer ユニット（D52）Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:executing-plans to implement this plan task-by-task (Native). Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** ラックの Layers ユニット（候補の行）をなくし、レイヤーは 1 つずつの Layer ユニット、候補はふつうの Merge のレーン、Pick はレーンごとの行にする。Set Layer は言語からも消す。

**Architecture:** 核のラック（`dx6_rack*.cpp`）が `layer` のノードを `RackUnit::Layer`、候補の merge を `RackUnit::Merge` として返す。Pick の値の式（`index_table` / `weighted_random`）の形は変えず、行の元を「Layers の行」から「候補の merge のレーン」に替える。ラックの編集は、編集の前に Pick の行を控え、後で書き直す（`HoldPicks` / `FollowPicks`）。

**Tech Stack:** C++17（`src/dxg6`）、Win32 GDI（`src/v2/dx2_editor_win.cpp`）、`dxg6_test`、エディターの台本。

**Spec:** `docs/design/DupliX2/08-rack.md`（「Layer」「Pick」）、`04-nodes.md`（「何を描くか」）、`decisions.md` D52。

## Global Constraints

- マイグレーションを作らない。古い `set_layer`・Layers の読み替えは足さず、消す。
- 画面の言葉は英語。筆者の判断の印は外さない。
- 31: 鎖のレーンの `points(1)` は利用者が書く。ラックは知らせとボタンだけを出し、黙って足さない。
- 30-b: Pick を自動で足さない。
- 絵が変わらないこと: 同じコードの評価の結果は、この計画の前と同じ。

## 筆者の判断（08 に印を付けて書く。利用者に伝える）

1. Merge のレーンの中身が Ident 1 つだけのとき、そこに Layer を足すと Ident と置き換える（`merge(layer, layer[1])` になる）。
2. Pick の行の名前は「Lane 1  Layer 2」、見本の 1 行はレーンの番号。
3. 鎖のレーンは候補 1 つとして数えて式を書く（points(1) を置けばそのまま正しくなる）。
4. Merge を消すと、そこから選ぶ Pick も消える（取り消しは 1 回）。Pick が Merge より上になる動かし方は断る。
5. `layer_range(…)` はコードでだけ書ける。ラックでは文字のユニット。

## Review Focus

1. 自分のグループで始まるレーン（`merge(layer[0], ring())`・`merge(h() |> grid(), h() |> circle())`。読み込みが呼び出しを merge の前に置く）が、ラックで消えて見えず、編集しても絵が変わらない → Task 2 `rack_lane_shows_shared_group_call`・`rack_edit_in_shared_group_lane`
2. Random の Pick があるとき、Layer を替えると `rows` が古くなり Pick が文字のユニットになる → Task 2 `rack_set_layer_choice_keeps_random_pick`
3. Merge の上のユニットを消す・Merge を動かすと、`fan` の印が残って Pick が候補を見つけられない → Task 2 `rack_merge_fan_follows_place`
4. レーンが 4 個のとき、知らせを押すと points(1) が入り、その候補が丸ごと選ばれる → Task 2 `rack_wrap_lane_makes_one_candidate`
5. レーンの複製・削除で、下の Pick の × の数がずれない → Task 2 `rack_lanes_carry_picks`

---

### Task 1: Set Layer を消す

**Files:** Modify `src/dxg6/dx6_nodes.cpp`・`dx6_geo_ops.cpp`・`eval_internal.h`・`dx6_map.cpp`・`dx6_edit.cpp`・`dx6_inspect.cpp`・`dx6_rack.cpp`・`dx6_rack_layers.cpp`・`dx6_rack_edit.cpp`・`rack2.h`、`tests/dxg6/*`、`tests/ae/dx2_fast_match_script.txt`、`docs/design/DupliX2/04-nodes.md`

- [ ] 試験 `set_layer_is_gone`（`test_read.cpp`）: `ReadError("points(1) |> set_layer(0);")` が空でない。落ちることを見る。
- [ ] ノード・評価（`SetLayerNode`）・ラック（`SetLayerSpec`・`ReadSetLayer`・`WriteSetLayer`・置き場所の決まり）・Inspect の行・`UsedLayers` の行を消す。`SetLeaves` は `place` が使うので残す。
- [ ] `set_layer` の試験を消し、AE の case 4 を `layer[0] |> points(1) |> @{ … }` に書き直す。
- [ ] `dxg6_test` ALL PASS、commit。

### Task 2: 核のラック（Layer・Merge・Pick）

**Files:** Modify `rack2.h`・`rack_internal.h`・`dx6_rack.cpp`・`dx6_rack_layers.cpp`・`dx6_rack_edit.cpp`、Test `test_rack.cpp`・`test_rack_layers.cpp`・`test_rack_edit.cpp`

**Interfaces（Produces）:**

```cpp
struct RackUnit { enum Kind { Layer, Placement, Call, Group, Merge, Map, Iterate, Text } kind; … };  // Layer: name "Layer"
int RackLayerOf(const Graph& g, uint32_t node);                 // -1 This Layer, 1..8; 0: not a Layer unit
bool RackSetLayer(Graph& g, uint32_t node, int layer, std::string* why);
struct PickRow { std::string name; int layer = 0; int count = 1; };  // layer 0: a chain; count: layer_range
bool ReadPickRows(const Graph& g, uint32_t pickNode, std::vector<PickRow>* out);   // one per lane
bool ReadPickLayer / WritePickLayer(…)                          // 形は同じ、行はレーン
std::vector<int> RackLaneCounts(const Graph& g, uint32_t mergeNode, const EvalContext& ctx);  // 空: 評価されていない
bool RackWrapLane(Graph& g, uint32_t mergeNode, int lane, std::string* why);       // 最後に points(1)
// RackAddUnit の種類: "layers" → "layer"、"pick_layer" → "pick"。"set_layer" はない
// 消す: LayersRow, LayersSpec, ReadLayers, WriteLayers, RackSetLayers, AddPickLayer, ReadPickLayerCandidates
```

- [ ] 試験を書く（Review Focus の 5 つと、下の形）。落ちることを見る。
  - `merge(layer, layer[1]) |> grid() |> pick(index_table("0 1"));` → Merge[Layer | Layer]・Grid・Pick。行の名前は `This Layer`・`Layer 2`。
  - `RackAddUnit(grid(), 0,0,0,"merge")` → レーンの先頭に `layer` 2 つ → `RackSetLayer(…, 2)` → `"pick"` で上と同じコード。
  - Pick は自動で足されない。Layer の上には何も置けない。Layer は消せる（レーンの最後の 1 つは断る）。
  - `merge(layer |> grid() |> points(1), layer[0] |> circle() |> points(1)) |> points(1) |> pick(index_table("1"));` が円だけを描き、行が 2 つになる。
- [ ] 実装。`dxg6_test` ALL PASS、commit。

### Task 3: エディター

**Files:** Modify `src/v2/dx2_editor_win.cpp`、Test `tests/editor/layers_x_test.txt`・`rack2_test.txt`・`rack_test.txt`

- [ ] Layer ユニットは値の欄 1 つ（押すと This Layer / Layer 1〜8）。Pick の行は `× n   Lane 1  Layer 2`。候補が 1 個でないレーンの行の下に `ⓘ Lane 2 has 4 copies: press to add Points 1 and pick it whole`（押すと `RackWrapLane`）。`LayersUnit`・`rackSelectedLayers`・行の追加と削除・Set Layer の分岐を消す。
- [ ] 台本: ＋ から Merge → 各レーンに Layer → Layer 2 を選ぶ → Pick を足す → `expect-layer-preview` → 知らせを押す。命令は `point rack REF layer`・`point rack REF wrap K`、`expect-rack` の名前は `layer`・`pick`。
- [ ] `run_editor.ps1 -All` ALL PASS、撮影で見る、`build.ps1 -Target all`、commit。

### Task 4: 文書と AE

- [ ] 08・04・decisions（D52「作りはまだ」を外す）・HANDOFF・台帳。AE `run_dx2_graph.ps1 -Bpc 8`・`run_dx2_fast_match.ps1`。
- [ ] 全体レビュー（別の Opus）→ 直し → push。
