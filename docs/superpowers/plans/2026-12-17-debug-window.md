# デバッグ窓 Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** DupliX2Editor.exe に、選んだユニットの入出力の木・型・シグネチャを見せる別窓「DupliX 2 Debug」を足す。

**Architecture:** 核 `src/dxg6` に「調べる評価」（ふだんの `Evaluator` に見たいノードの入出力を写し取る仕掛けを足す）、木の文字の書き出し、シグネチャの表を足し、`dxg6_test` で確かめる。窓 `src/editor_app/debug_win.cpp` はそれを描くだけ。エディターは選んでいるノードをホストに伝える（AE のホストは何もしない）。

**Tech Stack:** C++17、Win32 GDI、既存の `dxg6_test`。

**Spec:** `docs/superpowers/specs/2026-12-17-debug-window-design.md`

## Global Constraints

- exe 版だけ。AE のプラグイン（`src/v2/dx2_aegp.cpp`・`dx2_editor.cpp`）には窓のコードを入れない。プラグインのビルドが通る。
- 調べる評価は、ふだんの評価と同じ結果（描く要素が bit 単位で同じ）。もう一つの評価を書かない。
- 1 階層で見せるコピーは最初の 200 個まで、超えた分は `… and N more`。数と型の要約は全部の数。
- 画面の言葉は英語。
- 内部の列（`#` で始まる名前）も出し、内部と分かる印を付ける。

## Review Focus

1. 見たいノードが評価で一度も通らない（Selection で外れた map のコピー、使われていない鎖）→ `found = false` と理由（`"not evaluated"`）。Task 1 の試験 `inspect_unreached`。
2. Map の中の共有（同じ中身のコピー）で見たいコピーが計算を使い回す → その番号だけ計算して入出力を取る。Task 1 の試験 `inspect_map_shared_copy`。
3. 範囲外のコピー番号（3 個の map で 5）→ `found = false`、`"no copy 5 (0..2)"`。Task 1 の試験 `inspect_copy_out_of_range`。
4. 葉が Layer の値だけの出力（`layer[2]` を選んだ）→ 木の文字が `layer value: Layer 3`。Task 2 の試験 `describe_layer_value`。
5. 200 を超える階層（`points(250)`）→ 200 行のあと `… and 50 more`。Task 2 の試験 `describe_caps_at_200`。

---

### Task 1: 調べる評価（核）

**Files:**
- Create: `src/dxg6/inspect.h`, `src/dxg6/dx6_inspect.cpp`
- Modify: `src/dxg6/eval_internal.h`（`Evaluator` に probe の欄）、`src/dxg6/dx6_eval.cpp`（`GeoOf`・`Field`）、`src/dxg6/dx6_map.cpp`（`ApplyUnit`・`MapNode` の行ごとの番号と共有・`IterateNode` の回）、`src/dxg6/dx6_geo_ops.cpp`（merge のレーン）
- Test: `tests/dxg6/test_inspect.cpp`

**Interfaces:**
- Produces:
```cpp
namespace dx5 {
struct InspectAt {
    uint32_t node = 0;
    std::vector<int> copy;  // inside map / iterate, outermost first; missing numbers are 0
};
struct InspectLane {
    GeoIn received, out;
    bool ignoresInput = false;  // starts from a source (layer, layer[k])
    size_t first = 0, count = 0;  // its copies' range in the merge's result
};
struct Inspection {
    bool found = false;
    std::string why;               // when not found: "not evaluated", "no copy 5 (0..2)", "inside a group: select its call"
    bool wholeLevel = false;       // an each-copy unit inside a map: applied to every copy at once
    std::vector<int> copyCount;    // per container on the way (outermost first): how many copies / rounds
    GeoIn in, out;                 // geometry units
    std::vector<InspectLane> lanes;  // merge
    bool value = false;            // a value node
    Column values;                 // its values over the copies of the first unit that read it
    uint32_t readBy = 0;           // that unit
};
// Evaluates g as Evaluate does and copies what `at` received and made. `drawn` (optional) gets Evaluate's result.
bool Inspect(const Graph& g, const EvalContext& ctx, const InspectAt& at, Inspection* out, dxg::EvalResult* drawn = nullptr);
}
```

- [ ] **Step 1: Write the failing tests** in `tests/dxg6/test_inspect.cpp`（`Run` と同じ `TestCtx()`。ノードは `TypeId(g, "...")` で取る）:
  - `inspect_same_picture`: 下の 6 つのコードの各ノードで `Inspect` した `drawn.elements` が `Evaluate` と id・pos・scale・source・opacity まで同じ。
  - `inspect_merge_concatenates`: `merge(layer |> grid(count_x: 2, count_y: 2), layer[0] |> grid(count_x: 3, count_y: 1))` の merge で `out` の木の数 7、`lanes.size() == 2`、`lanes[0].first == 0 && lanes[0].count == 4`、`lanes[1].first == 4 && lanes[1].count == 3`、`lanes[1].ignoresInput`。
  - `inspect_points1_wraps`: `layer |> grid(count_x: 2, count_y: 2) |> points(1)` の points で `in` の数 4、`out` の数 1 で子の数 4。
  - `inspect_pick`: `merge(layer[0], layer[1]) |> grid(count_x: 4, count_y: 1) |> pick(index_table("0 1"))` の pick で `out` の `cand` が 4 つとも候補 2 つ、選んだ Layer が 0,1,0,1。
  - `inspect_map_copy`: `points(3) |> map(points(@index + 1))` の内側の points を `copy = {2}` で `out` の数 3、`copy = {0}` で 1、`copyCount == {3}`。
  - `inspect_map_shared_copy`: `points(3) |> map(points(2))`（全コピーが同じ中身で共有）の内側の points を `copy = {1}` で `found` かつ `out` の数 2。
  - `inspect_each_copy_whole`: `points(3) |> map(rotate(rotation: vec(0, 0, 30)))` の rotate は `wholeLevel` で `in` の数 3。
  - `inspect_iterate_round`: `points(1) |> iterate(count: 3, map(level: leaves, points(2)))` の内側の points を `copy = {2}` で `in` の葉の数 4。
  - `inspect_value_node`: `grid(count_x: 3, count_y: 1) |> move()` の move の `position.x` に `index` の Attribute ノードをつないで、そのノードで `value`、`values` が 0,1,2、`readBy` が move。
  - `inspect_unreached`: map の Selection が `false` のとき、中のノードは `found == false`、`why == "not evaluated"`。
  - `inspect_copy_out_of_range`: `inspect_map_copy` のコードで `copy = {5}` は `why == "no copy 5 (0..2)"`。
- [ ] **Step 2: Run** `pwsh tools/build.ps1 -Target dxg6` → コンパイル誤り（`inspect.h` がない）。
- [ ] **Step 3: Implement.** `Evaluator` に `struct Probe { InspectAt at; Inspection* out; std::vector<int> path; }; Probe* probe_ = nullptr;`。`MapNode` の中身の行のループと `IterateNode` の回のループで `probe_->path` に番号を積み（終わりで戻す）、`copyCount` を記録。見たいノードが中にある map では、`path` が `at.copy` と一致する行だけ共有を使わない。`GeoOf`（本体と入れ物の中）と `ApplyUnit`（map・iterate の中）で、ノードが一致し `path` が `at.copy` の先頭と一致するとき、最初の 1 回だけ `in`（`InputGeo`）と `out` を写す。各コピーに掛けるユニットは `wholeLevel = true`。merge は `GeoUncached` のレーンのループで `lanes` を埋める（`first` は前のレーンの数の和）。値のノードは `Field` の最初の 1 回で `values` と `readBy`。グループの本体の評価（`BindGroup` した Evaluator）では写さない。
- [ ] **Step 4: Run** `build/dxg6/dxg6_test.exe only inspect` → 全部 ok、`build/dxg6/dxg6_test.exe` → ALL PASS。
- [ ] **Step 5: Commit** `core: Inspect, a node's input and output as the evaluation made them (debug window Task 1)`

### Task 2: 木の文字（核）

**Files:**
- Modify: `src/dxg6/inspect.h`, `src/dxg6/dx6_inspect.cpp`
- Test: `tests/dxg6/test_inspect.cpp`

**Interfaces:**
- Produces:
```cpp
// "1 level, 4 copies" / "2 levels, 7 copies; level 1 holds 4 copies each" / "layer value: Layer 3" / "empty"
std::string DescribeSummary(const GeoIn& g);
// One line per copy, nested by two spaces per level, at most `cap` copies per level ("… and N more"):
//   "[k] id=<hex> -> <n> copies" | "[k] id=<hex> leaf: This Layer|Layer N" | with a pick: " pick=<p> of <n> candidates"
std::string DescribeTree(const GeoIn& g, size_t cap = 200);
// The level's columns in name order: "<name> : <type word>" (type words as Serialize writes them; "#…" marked " (internal)")
std::vector<std::string> DescribeColumns(const Geometry& level);
```
- [ ] **Step 1: Tests** `describe_summary`（`grid(count_x: 2, count_y: 2)` → `"1 level, 4 copies"`、`circle(count: 3) |> grid(count_x: 2, count_y: 1)` → `"2 levels, 2 copies; level 1 holds 3 copies each"`）、`describe_layer_value`（`layer[2]` の GeoIn → `"layer value: Layer 3"`）、`describe_tree_lines`（`layer[0] |> points(2)` → `"[0] id=… leaf: Layer 1"` の行が 2 つ）、`describe_pick`（Task 1 の pick の out に `pick=1 of 2 candidates`）、`describe_caps_at_200`、`describe_columns`（`grid()` の出力に `position : float3`・`rotation : rotation`・`ix : int`、`#` の列に ` (internal)`）。
- [ ] **Step 2: Run** → 失敗。**Step 3: Implement.** **Step 4: Run** `only describe` → ok、全体 ALL PASS。**Step 5: Commit** `core: DescribeSummary / DescribeTree / DescribeColumns (debug window Task 2)`

### Task 3: シグネチャの表（核）

**Files:**
- Modify: `src/dxg6/inspect.h`, `src/dxg6/dx6_inspect.cpp`
- Test: `tests/dxg6/test_inspect.cpp`

**Interfaces:**
- Produces:
```cpp
struct UnitSignature {
    std::string type;       // node type ("merge", "grid", "pick", "set_attr", ...)
    std::string signature;  // "merge<T>(fs...: (T -> G)) -> (T -> G)"
    std::string depth;      // "+1", "0", "-1", "lanes'", "chain's", "count x chain's"
    std::string effect;     // one line: what it does to the tree (from 02's tables)
    std::string source;     // "original 103-112", "design 02", "author"
};
const std::vector<UnitSignature>& Signatures();
const UnitSignature* SignatureOf(const std::string& type);
```
- [ ] **Step 1: Tests** `signatures_cover_units`: ジオメトリを出す全部の NodeDef（`category != "Hidden"`）と `GroupSource` が知る全部の組み込みのグループに行がある。`signatures_merge_pick`: merge の `signature` が `"merge<T>(fs...: (T -> G)) -> (T -> G)"` で `source` が `"original 103-112"`、pick の `effect` に `"candidates"` を含む、各行の `source` が空でない。
- [ ] **Step 2〜4:** 失敗を見て、表を書き（effect は 02 の「3 つの種類」「操作の一覧」の文を英語で 1 行）、通す。**Step 5: Commit** `core: the units' signatures for the debug window (Task 3)`

### Task 4: 窓とエディターのつなぎ（exe）

**Files:**
- Modify: `src/v2/dx2_editor.h`（ホストの関数 2 つ）、`src/v2/dx2_editor_win.cpp`（描くたびに注目のノードを伝える、F12 で窓を開く）、`src/v2/dx2_editor.cpp`（AE: 何もしない）、`src/editor_app/editor_app.cpp`（`--debug-shot FILE`・`--debug-node ID`・`--debug-copy 0/1`、評価のたびに窓を更新）、`src/editor_app/editor_app.vcxproj`
- Create: `src/editor_app/debug_win.h`, `src/editor_app/debug_win.cpp`

**Interfaces:**
- Consumes: Task 1〜3 の全部。
- Produces:
```cpp
namespace dx2::ed {
// The node the editor looks at changed (the rack's selected unit, else the node view's selected node; 0 none;
// `inGroup`: it is inside an opened group's body). AE: nothing.
void FocusChanged(uint32_t node, bool inGroup);
// F12: the host's debug window (AE: nothing).
void ShowDebugWindow();
}
namespace dx2::debugwin {
void DebugUpdate(const dx5::Graph& g, const dx5::EvalContext& ctx);  // graph or macros changed
void DebugFocus(uint32_t node, bool inGroup);
void DebugShow();
bool DebugShot(const std::wstring& png);  // the window's client area (as PreviewShot)
}
```
- [ ] **Step 1:** `editor_app.cpp` の `Evaluate()` から `DebugUpdate`、`FocusChanged`・`ShowDebugWindow` を窓へ。窓の中身（上から）: Unit（名前・`UnitCode`・シグネチャと source、map/iterate の中ならコピー番号の `◂ N ▸` と範囲）、In/Out の要約、merge のレーンの行、Tree（`DescribeTree` の行、▸ で開閉）、Columns（一覧で選んだ階層の `DescribeColumns` と値の表、最初の 200 行）、Inputs（各入力の型・単一か Field か・定数 / 欄の式 / 線 / マクロ）、「Reference」タブ（`Signatures()` の全部）。Lock / Refresh のボタン。
- [ ] **Step 2: Run** `pwsh tools/build.ps1 -Target all` → 誤りなし（AE のプラグインも通る）。`pwsh tests/editor/run_editor.ps1 -All` → EDITOR ALL PASS。
- [ ] **Step 3: Shot** `build\editor\DupliX2Editor.exe --graph <merge と pick のコードの scratch> --debug-node <merge の id> --debug-shot <png>` で PNG を書き出し、見て確かめる（Unit・In/Out・レーン・Tree・Columns が出ている）。pick と map の中（`--debug-copy 1`）も同じく。
- [ ] **Step 4: Commit** `editor app: the debug window (F12; DupliX 2 Debug) (Task 4)`
