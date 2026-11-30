# DupliX 2 の木の核（P1.5f: G → G の木）実装計画

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** 設計書 v5 の 20 節（G → G の木）の核を `src/dxg5` に作り、配置を入れ子にした絵（`circle(…) |> grid(…)`）が AE の DupliX 2 で描け、コードで `|>` と key の規則どおりに読み書きできるようにする。保存済みのグラフは同じ要素・同じ ID のまま。

**Architecture:** `Geometry`（1 つの階層の列）に、エントリごとの子（共有する部分木への参照）・経路の ID の関数・その階層を作った配置の参照を足して木にする。いちばん外の階層を扱う操作は今のコードのまま動き、`level:` を指定した操作だけが「その階層の見方（平らな一覧）」を作って書き戻す。Output は木を平らにして、今の `dxg::Element` の一覧を作る（描き方は変えない）。

**Tech Stack:** C++17、MSVC v143（`pwsh tools/build.ps1 -Target dxg5|v2`）、試験は `build\dxg5\dxg5_test.exe`（`tests/dxg5/test_*.cpp`、`TEST`・`CHECK`・`CHECK_NEAR`、`dxg5_test.exe only <名前の一部>`）と AE の自動試験（`tests/ae/run_dx2_graph.ps1 -Bpc 8|16|32`、`run_dx2_p1_fixture.ps1`）。新しい .cpp は vcxproj のワイルドカード（`src\dxg5\*.cpp`・`tests\dxg5\*.cpp`）で入る。

**Spec:** `docs/design/複製プラグイン設計案_v5.md` の 20 節（決定の本文）と、それを指す 3〜14 節の追記。経緯は `docs/design/複製プラグイン設計案_v5_GG案*.md`。

## Global Constraints

- `src/dxg5` は AE・Win32 のヘッダーを含まない。`src/dxg5` の .cpp の名前は `dx5_` で始める。
- **保存済みのグラフ（版 1・版 2）は、同じ要素・同じ ID・同じ値になる**（v5 20.5.1・20.7）。既存の `dxg5_test` はすべて通ったまま（今 840 件）。
  ただし利用者の決定（2026-11-30）: **DupliX 2 はまだリリースしていないので、保存済みの絵が変わってもよい。** 設計どおりなら変わらないので試験は残すが、互換を保つために設計を曲げたり大きな手間をかけたりしない。変えたときは報告に書く。
- 経路の ID の定数（v5 20.5.1。この計画で決め、Task 1 の後に v5 20.5.1 に書く。以後変えない）: `c = 0x9E3779B97F4A7C15`、`a_u = dxg::MixId(u, HashStr("dx5.path.a")) | 1`、`b_u = u − a_u·c`（mod 2⁶⁴）、`mix` ＝ splitmix64 の最後のかき混ぜ（`z ^= z >> 30; z *= 0xBF58476D1CE4E5B9; z ^= z >> 27; z *= 0x94D049BB133111EB; z ^= z >> 31`）、merge の 2 つめ以降の入力 k の関数は `IdFnOf(dxg::MixId(HashStr("dx5.merge"), k))`。
- 経路の ID: n（合成した自分の ID の数の和）が 1 なら `f(c)`、2 以上なら `mix(f(c))`（v5 20.5.1）。
- 誤差の判定は相対 1e-9（v5 20.2.3・20.3.1）。
- 利用者への文言（警告・誤り）は英語。
- 作業ツリーの改行コードだけの変更（`src/core`・`src/gpu` など 11 ファイル）は触らない。`git add` はファイルを指定する。
- この計画に入れないもの（それを作る段階で 20 節に合わせる）: Iterate ゾーン、Sort・Shuffle、Morph・Pair、パスに沿って配る `along`、積み重ね表示（次の計画、前の計画の Task 12）、ノード表示で `level:` を選ぶ UI（積み重ね表示の「On:」と一緒に作る）。

## Review Focus

1. **保存済みのグラフと利用者の試用のプロジェクト**（`tests/ae/fixtures/dx2_p1.aep`、既定のプリセット）を開くと、絵と乱数が変わらない。→ Task 11 の AE の試験と、Task 2 の `legacy_ids_unchanged`。
2. **大きな入れ子**（`grid(cx: 1000, cy: 1000) |> grid(cx: 1000, cy: 1000)`）で、メモリを使い切らずに 10 万で打ち切り、警告を出す。→ Task 1 の `leaf_count_saturates` と Task 2 の `huge_nesting_cut`。
3. **コードで鎖を編集して適用し直す**（末尾に段を足す、途中の段を消す、1 段に減らす）と、残る段の乱数が変わらない。→ Task 9 の `chain_edit_keeps_keys`。
4. **`level:` の参照先のノードを消す**と、その操作が効かなくなり警告が出る（落ちない、黙って別の階層に効かない）。→ Task 5 の `level_missing_target_warns`。
5. **大きさ 0・負の大きさ・特異な一歩の `repeat`** で NaN が出ない（大きさ 0 の後も回転が残る、負の累乗の特異な一歩はそのコピーを作らず警告）。→ Task 3 の `decompose_singular`・Task 4 の `repeat_singular_negative_power`。

---

## ファイルの構成

| ファイル | 役目 |
|---|---|
| `src/dxg5/tree.h`・`dx5_tree.cpp`（新） | 経路の ID の関数、木の葉の数、平らにする（Output と `flatten`）、差し込み（`place`）、階層の見方と書き戻し |
| `src/dxg5/xform.h`・`dx5_xform.cpp`（新） | Xform（4×4）、`affine`、極分解（v5 20.3.1 の分け方）、整数の累乗 |
| `src/dxg5/geometry.h`・`dx5_geometry.cpp` | Geometry に木の欄（`child`・`subs`・`idfn`・`level`、view の経路）。`GeoPtr` をここへ移す |
| `src/dxg5/value.h`・`dx5_value.cpp` | `Type::Xform` と `Value` の 4×4 |
| `src/dxg5/nodes.h`・`dx5_nodes.cpp` | 配置の入力 `elm`、新しいノード（`place`・`merge`・`flatten`・`repeat`・`affine`・`xform`（演算子を選ぶ）・`decompose`・`set_conv`・`world_position` など・`rank`） |
| `src/dxg5/graph.h`・`dx5_graph.cpp` | `Node::level`・`Node::space`、保存の版 3 |
| `src/dxg5/eval_internal.h`・`dx5_eval.cpp`・`dx5_groups.cpp` | 木の評価、`level:`、実行の番号、採番 |
| `src/dxg5/dx5_lex.cpp`・`dx5_parse.cpp`・`lang_ast.h`・`dx5_lower.cpp` | `|>`・`種類#key(…)`・`..`、鎖の key（v5 20.5.2）、`level:`・`space:`・`world.`・`index(…)` |
| `src/dxg5/dx5_print.cpp` | 鎖の書き出しの形、`#`、新しい引数、`SameGraph` |
| `tests/dxg5/test_tree.cpp`・`test_xform.cpp`・`test_nest.cpp`・`test_level.cpp`・`test_chain.cpp`（新） | 各 Task の試験 |

---

### Task 1: 木の Geometry と経路の ID、平らにする

**Files:**
- Create: `src/dxg5/tree.h`, `src/dxg5/dx5_tree.cpp`, `tests/dxg5/test_tree.cpp`
- Modify: `src/dxg5/geometry.h`, `src/dxg5/dx5_geometry.cpp`, `src/dxg5/eval_internal.h`（`GeoPtr` を geometry.h へ）, `src/dxg5/dx5_eval.cpp`（`Evaluate` は平らにしてから Element を作る）

**Interfaces:**
- Produces（`geometry.h`）:
  - `using GeoPtr = std::shared_ptr<const Geometry>;`
  - `struct IdFn { uint64_t a = 1, b = 0; uint32_t n = 0; };`（n = 0 は「自分の ID そのもの」）
  - `Geometry` の新しい欄: `std::vector<int32_t> child;`（空 ＝ 全部葉。値は −1 ＝ 葉、または `subs` の添え字）、`std::vector<GeoPtr> subs;`、`std::vector<IdFn> idfn;`（空 ＝ 各エントリの n = 0）、`std::string level;`（この階層を作った配置の参照、v5 20.4.1。"" ＝ 不明）。`Filter` はこれらも詰める。
- Produces（`tree.h`）:
  - `IdFn IdFnOf(uint64_t u);`（`f_u(c) = u` の a, b、n = 1）
  - `IdFn Compose(const IdFn& outer, const IdFn& inner);`（`outer ∘ inner`、n は和）
  - `uint64_t PathId(const IdFn& f);`（n ≤ 1 なら `f(c)`、2 以上なら `Mix64(f(c))`）
  - `IdFn EntryIdFn(const Geometry& g, size_t k);`（`idfn` が空か n = 0 なら `IdFnOf(g.id[k])`）
  - `size_t LeafCount(const Geometry& g, size_t cap);`（展開せずに積で数える。cap を超えたら cap + 1）
  - `Geometry FlattenLeaves(const Geometry& g, size_t cap, bool* cut);`（葉だけの 1 階層。位置・回転・大きさは世界の値、`opacity` は積、`visible` は AND、名前付きの属性は内側が勝つ、ID は経路の ID、`idfn` は経路の合成。深さ 1 の葉は値をそのまま写す）
  - エントリの変換はこの Task では `T(position)·R(rotation)·S(scale)`。残りの行列 L（列 `"#L"`）は Task 3 が足す。
  - 2 階層以上の葉で、世界の線形部分が「回転 × 対角」にならないときは、列 `"#basis"`（Rotation 型の列に一般の 3×3 を入れる）を作り、`scale` を (1,1,1) にする（v5 20.2.3）。

- [ ] **Step 1: Write the failing tests** — `tests/dxg5/test_tree.cpp`

```cpp
TEST(path_id_single_is_own)      // u = 1, 0xDEADBEEF, HashStr("grid1/pts"): PathId(IdFnOf(u)) == u
TEST(path_id_associative)        // fa, fb, fc = IdFnOf(11), IdFnOf(22), IdFnOf(33):
                                 // PathId(Compose(Compose(fa, fb), fc)) == PathId(Compose(fa, Compose(fb, fc)))
                                 // PathId(Compose(fa, fb)) != PathId(Compose(fb, fa)); Compose(fa, fb).n == 2
TEST(flatten_one_level_unchanged)
// MakePoints(4), id = 5..8, rotation[1] = RotXYZ(10, 20, 30), scale[2] = (0, 2, -1):
// FlattenLeaves(g, 100000, &cut): count 4, cut false, ids 5..8, rotation and scale columns equal exactly, no "#basis"
TEST(flatten_two_levels)
// inner = MakePoints(2): position (10,0,0), (20,0,0), id 11, 12
// outer = MakePoints(3): position (0, 100*k, 0), rotation[1] = RotXYZ(0, 0, 90), opacity[2] = 0.5,
//         visible[0] = false, id 1, 2, 3, child = {0, 0, 0}, subs = {inner}
// flat: count 6, outer-major; leaf 2 (outer 1, inner 0) position (0, 110, 0) within 1e-9;
// opacity of leaves 4, 5 = 0.5; visible of leaves 0, 1 = false;
// id of leaf 3 == PathId(Compose(IdFnOf(2), IdFnOf(12)))
TEST(leaf_count_saturates)
// outer = MakePoints(1000) all child -> inner = MakePoints(1000): LeafCount(outer, 100000) == 100001;
// FlattenLeaves(outer, 100000, &cut): count 100000, cut true
```

- [ ] **Step 2: Run to verify they fail** — `pwsh tools/build.ps1 -Target dxg5`（コンパイルの誤り: `IdFnOf` などがない）

- [ ] **Step 3: Implement** the Geometry fields and `tree.h` / `dx5_tree.cpp` as in Interfaces. `FlattenLeaves` walks the tree depth-first in entry order, carrying the outer world transform (`T·R·S·L` composed as 4×4), opacity product, visible AND, named attributes (inner wins), and the composed `IdFn`; stops when cap leaves are made.

- [ ] **Step 4: `Evaluate` uses `FlattenLeaves`** — `dx5_eval.cpp` の `Evaluate`: `const Geometry G = FlattenLeaves(*geo, ctx.maxElements, &cut)`、cut なら今と同じ警告 "cut to N elements"。`"#basis"` の列があれば `e.basis` にそれ、`e.scale` は (1,1,1)。それ以外は今のまま。

- [ ] **Step 5: Run** — `build\dxg5\dxg5_test.exe` → `ALL PASS`（既存の試験もすべて）

- [ ] **Step 6: Write the constants into v5 20.5.1**（Global Constraints の値。「以後変えない」）and commit

```bash
git add src/dxg5/tree.h src/dxg5/dx5_tree.cpp src/dxg5/geometry.h src/dxg5/dx5_geometry.cpp src/dxg5/eval_internal.h src/dxg5/dx5_eval.cpp tests/dxg5/test_tree.cpp "docs/design/複製プラグイン設計案_v5.md"
git commit -m "dx5: the tree Geometry (child, shared subs, path ids), FlattenLeaves for the Output"
```

---

### Task 2: 配置の入力 `elm`（差し込み）と `place`・`merge`・`flatten`

**Files:**
- Create: `tests/dxg5/test_nest.cpp`
- Modify: `src/dxg5/dx5_nodes.cpp`（`points` と組み込みのグループ grid・circle・line に入力 `elm`（Geometry、既定は線なし）。新しいノード `place`（入力 `elm`・`template`）、`merge`（入力 `a`・`b`）、`flatten`（入力 `geometry`、`levels` は Node の `level` 欄、Task 5）、`src/dxg5/tree.h`・`dx5_tree.cpp`, `src/dxg5/dx5_eval.cpp`, `src/dxg5/dx5_groups.cpp`

**Interfaces:**
- Consumes: Task 1 の Geometry の欄・`FlattenLeaves`・`EntryIdFn`・`Compose`。
- Produces（`tree.h`）:
  - `GeoPtr Place(const GeoPtr& tmpl, const GeoPtr& x);`（tmpl の葉の子を x にした木。x が nullptr なら tmpl そのもの。tmpl のエントリの ID はそのまま）
  - `GeoPtr Merge(const std::vector<GeoPtr>& in);`（いちばん外の連結。入力 k ≥ 1 のエントリの `idfn` は `Compose(IdFnOf(dxg::MixId(HashStr("dx5.merge"), k)), EntryIdFn(...))`）
  - `GeoPtr FlattenSpan(const GeoPtr& g, const std::string& outer, const std::string& inner);`（v5 20.4.4 の `flatten(levels: K1..K2)`。両方 "" なら全部）
- Produces（評価）: 配置のノード（`points`、グループ grid・circle・line、利用者のグループのうち入力 `elm` を持つもの）は、`elm` をつながなければ今と同じ結果。つないだら `Place(結果, elm)`。作った階層の `level` は呼び出しの経路（今の ID の頭と同じ `"<呼んだ key>/<中の key>"`、グループなら呼んだノードの key）。

- [ ] **Step 1: Write the failing tests** — `tests/dxg5/test_nest.cpp`

```cpp
TEST(circle_in_grid)
// circle(count 3, radius 10) --elm--> grid(cx 2, cy 1, sx 100) -> output:
// 6 elements; element 0 position = grid point 0 + circle point 0 = (-50, -10, 0) within 1e-9
TEST(elm_unwired_same)           // grid(cx 3, cy 2) without elm: same elements (ids, positions) as before this task
TEST(place_is_instance)          // points(2) as template, circle(count 4) placed: 8 elements, ids == PathId(Compose(tmpl id, circle id))
TEST(merge_first_keeps_ids)      // merge(grid(2x1), points(3)): 5 elements; first 2 ids equal grid's own; last 3 != points' own ids
TEST(flatten_keeps_ids)          // circle |> grid as above, then flatten: same 6 ids, same world positions as without flatten
TEST(legacy_ids_unchanged)       // a version 1 graph text (tests/graph's fixture used by test_graph.cpp) evaluates to the same ids
TEST(huge_nesting_cut)           // grid(1000x1000) --elm--> grid(1000x1000): 100000 elements, warning "cut to 100000 elements", under 2 s
```

- [ ] **Step 2: Run** — `dxg5_test.exe only nest` → FAIL（`elm` がない）

- [ ] **Step 3: Implement** `Place`・`Merge`・`FlattenSpan`, the `elm` input on placements (the evaluator applies `Place` after making the one-level result; native groups unchanged inside), and the three nodes. `Cap` counts with `LeafCount` before building (Global Constraints: no expansion past the cap).

- [ ] **Step 4: Run** — `dxg5_test.exe` → `ALL PASS`

- [ ] **Step 5: Commit**

```bash
git add src/dxg5/dx5_nodes.cpp src/dxg5/tree.h src/dxg5/dx5_tree.cpp src/dxg5/dx5_eval.cpp src/dxg5/dx5_groups.cpp tests/dxg5/test_nest.cpp
git commit -m "dx5: placements take elm (a template's leaves get it), place, merge, flatten"
```

---

### Task 3: Xform の型と、行列からエントリを作る分け方

**Files:**
- Create: `src/dxg5/xform.h`, `src/dxg5/dx5_xform.cpp`, `tests/dxg5/test_xform.cpp`
- Modify: `src/dxg5/value.h`・`dx5_value.cpp`（`Type::Xform`、`Value::x[16]`、`Value::X(...)`、`TypeName` は "Xform"、`Convert` は Xform → Xform だけ）, `src/dxg5/geometry.h`・`dx5_geometry.cpp`（`Column::x`、`std::vector<std::array<double,16>>`）, `src/dxg5/graph.h`（`TypeWord`・`WordType` に "xform"）, `src/dxg5/dx5_nodes.cpp`・`dx5_eval.cpp`・`dx5_math.cpp`（新しいノード）

**Interfaces:**
- Produces（`xform.h`）:
  - `struct Mat4 { double m[16]; };`（行優先、列ベクトルに掛ける。v5 20.3.1 の `T·R·S·L`）
  - `Mat4 Affine(Vec3 position, const Rot& r, Vec3 scale, Vec3 pivot);`（`T(position)·R·S·T(−pivot)`）
  - `struct Trsl { Vec3 position; Rot rotation; Vec3 scale; Rot L; bool hasL; bool singularShear; };`
  - `Trsl Decompose(const Mat4& m);`（v5 20.3.1: 極分解、det < 0 は第 1 列と scale.x を反転、P が相対 1e-9 で対角でなければ L、特異は Gram–Schmidt で scale 0、特異かつせん断は L を捨てて `singularShear = true`）
  - `Mat4 Compose(const Trsl& t);`、`Mat4 Mul(const Mat4&, const Mat4&);`、`bool Invert(const Mat4&, Mat4*);`、`bool Pow(const Mat4& m, int64_t k, Mat4* out);`（負の k で逆がなければ false）
- Produces（ノード）: `affine`（入力 position・rotation・scale・pivot、出力 Xform）、`xform`（演算子を選ぶ。`mul`・`inverse`・`pow`・`apply`。保存の種類は `xform`、op は `Node::text`、コードは `xform_mul(a, b)` など。v5 6.2 の演算のノードと同じ形）、`decompose`（出力 position・rotation・scale）、`set_conv`（Set 系。値は Xform、エントリの position・rotation・scale・L を `Decompose` で置く）、読み取りの `conv`（エントリの `Compose(Trsl)`）。エントリの L は列 `"#L"`（Rotation 型の列に一般の 3×3）。

- [ ] **Step 1: Write the failing tests** — `tests/dxg5/test_xform.cpp`

```cpp
TEST(affine_pivot)               // Affine((10,0,0), RotXYZ(0,0,90), (2,2,2), (1,0,0)) applied to (1,0,0) == (10,0,0) within 1e-9
TEST(decompose_round_trip)       // for t = {(1,2,3), RotXYZ(10,20,30), (2,-3,0.5)}: Compose(Decompose(Compose(t))) == Compose(t) within 1e-9;
                                 // Decompose keeps scale.y negative: scale == (2,-3,0.5) within 1e-9, hasL false
TEST(decompose_shear)            // M = Rz(30)·diag(2,1,1)·Rz(-30): hasL true, Compose(Decompose(M)) == M within 1e-9
TEST(decompose_singular)         // M = diag(1, 0, 1): scale == (1,0,1), rotation orthonormal (det 1), no NaN anywhere
TEST(pow_negative_singular)      // Pow(diag(1,0,1), -1, &out) == false; Pow(Affine((5,0,0),...,1), 3) translation x == 15
TEST(set_conv_then_read)         // points(1) |> set_conv(affine(position: vec(1,2,3), rotation: rot(0,0,45))) -> conv read back equal within 1e-9
```

- [ ] **Step 2: Run** — `dxg5_test.exe only xform` → FAIL
- [ ] **Step 3: Implement** as in Interfaces（`Decompose` の極分解は 3×3 の Newton 反復 `Q ← (Q + Q⁻ᵀ)/2` を相対 1e-12 まで、最大 50 回）。
- [ ] **Step 4: Run** — `dxg5_test.exe` → `ALL PASS`
- [ ] **Step 5: Commit** — `git add src/dxg5/xform.h src/dxg5/dx5_xform.cpp src/dxg5/value.h src/dxg5/dx5_value.cpp src/dxg5/geometry.h src/dxg5/dx5_geometry.cpp src/dxg5/graph.h src/dxg5/dx5_nodes.cpp src/dxg5/dx5_eval.cpp src/dxg5/dx5_math.cpp tests/dxg5/test_xform.cpp` → `git commit -m "dx5: the Xform type, affine, xform math, decompose, set_conv (v5 20.3.1)"`

---

### Task 4: `repeat`（タートル的な複製）

**Files:**
- Modify: `src/dxg5/dx5_nodes.cpp`, `src/dxg5/dx5_eval.cpp`
- Test: `tests/dxg5/test_xform.cpp`

**Interfaces:**
- Consumes: Task 3 の `Pow`・`Decompose`、Task 2 の `elm`。
- Produces: ノード `repeat`（入力 `elm`、`count`（構造の入力、Int、既定 5）、`step`（Xform、既定は `Affine((100,0,0), I, (1,1,1), 0)`）、`offset`（構造の入力、Int、既定 0））。i 番目のエントリは `Decompose(step^(i + offset))`。`Pow` が false のエントリは作らず、警告 `"<key>: step has no inverse"`。`singularShear` のエントリは警告 `"<key>: shear dropped (singular step)"`。ID は `points` と同じ `ElementId(n, i)`。

- [ ] **Step 1: Write the failing tests**

```cpp
TEST(repeat_turtle)              // repeat(count 4, step: affine(position: vec(10,0,0), rotation: rot(0,0,90))):
                                 // positions (0,0,0), (10,0,0), (10,10,0), (0,10,0) within 1e-9; rotation of entry 2 == RotXYZ(0,0,180)
TEST(repeat_singular_negative_power) // count 3, offset -1, step = affine(position: vec(10,0,0), scale: vec(1,0,1)):
                                 // powers -1, 0, 1 -> the -1 copy is not made: 2 elements, positions (0,0,0), (10,0,0);
                                 // warning contains "has no inverse", no NaN in positions
```

- [ ] **Step 2: Run** → FAIL. **Step 3: Implement.** **Step 4: Run** → `ALL PASS`.
- [ ] **Step 5: Commit** — `git commit -m "dx5: repeat, the turtle placement (step^(i + offset))"`（`dx5_nodes.cpp`・`dx5_eval.cpp`・`test_xform.cpp`）

---

### Task 5: 扱う階層 `level:`・`space: world`・`world.`・`parent.`・名前付きの属性の探し方

**Files:**
- Create: `tests/dxg5/test_level.cpp`
- Modify: `src/dxg5/graph.h`（`Node::level`（std::string、"" ＝ 既定のいちばん外、`"leaves"`、または参照）、`Node::space`（0 ＝ 親の座標、1 ＝ world））, `src/dxg5/tree.h`・`dx5_tree.cpp`, `src/dxg5/geometry.h`（view の経路）, `src/dxg5/dx5_eval.cpp`, `src/dxg5/dx5_nodes.cpp`（読み取りの `world_position`・`world_rotation`・`world_scale`）

**Interfaces:**
- Consumes: Task 1・2。
- Produces（`tree.h`）:
  - `struct PathStep { const Geometry* geo; uint32_t entry; };`
  - `struct LevelView { GeoPtr flat; std::vector<std::vector<PathStep>> paths; };`（flat は、その階層のエントリを flatten の順に並べた 1 階層。列は各エントリ自身の属性。`flat->viewPaths` が `paths` を指す）
  - `bool ResolveLevel(const Geometry& g, const std::string& ref, std::string* why);`（参照が g の中の階層を指すか。省略の形（1 階層だけを作る呼び出しは呼び出しの key まで）、同じ参照が 1 本の経路に 2 回ならいちばん外、v5 20.4.1）
  - `LevelView ViewLevel(const GeoPtr& g, const std::string& ref);`（"" ならいちばん外で flat は g 自身、paths は長さ 1）
  - `GeoPtr WriteLevel(const GeoPtr& g, const LevelView& v, const Geometry& modified);`（modified は flat と同じ数と順。書き換えた階層とその外だけを作り直す）
  - `Geometry` に `std::shared_ptr<const std::vector<std::vector<PathStep>>> viewPaths;`
- 評価: Set 系・Store・Capture・Delete・Each と、`at`・`bounds`・`reduce`・`accumulate` は `Node::level` の階層の view を文脈にする。参照が解けないときは入力をそのまま通し、警告 `"<key>: On: target not found"`。`space == 1` の Set 系は、親の世界の変換の逆を掛けて置く。`attr("x")`（Attr ノード）は view のエントリ自身、次に経路を外へ探す。`parent.x` は経路の 1 つ外（いちばん外では 0 と警告 `"<key>: no parent at the outermost level"`）。`world_*` は経路の積（v5 20.4.2）。

- [ ] **Step 1: Write the failing tests** — `tests/dxg5/test_level.cpp`（場面: `h = circle(count 6, radius 20) --elm--> grid(cx 2, cy 1, sx 100)`）

```cpp
TEST(set_rotation_outer_default) // set_rotation(h, rot(0,0,90)) with no level: element 0 world position == grid0 + Rz90 * circle0 within 1e-9
TEST(set_rotation_leaves)        // the same with level "leaves": world position == grid0 + circle0, rotation of element 0 == RotXYZ(0,0,90)
TEST(level_by_ref)               // level = the grid node's key: same as outer default; level = the circle node's key: same as leaves
TEST(level_missing_target_warns) // level = "nosuch": elements equal to h's, warning "On: target not found"
TEST(parent_attr_reads_outer)    // store(grid, "ix", ...) outer; on leaves attr "parent.ix" of element 7 == 1
TEST(world_position_read)        // on leaves, world_position of element 7 == the flattened position of element 7
TEST(space_world_set)            // set_position(h, vec(0,0,0), level leaves, space world): every element's world position == (0,0,0)
```

- [ ] **Step 2: Run** → FAIL. **Step 3: Implement.** **Step 4: Run** `dxg5_test.exe` → `ALL PASS`.
- [ ] **Step 5: Commit** — `git commit -m "dx5: level (the level a placement made, leaves), space world, world.*, parent.* and attr lookup outward (v5 20.4)"`

---

### Task 6: 採番（`index`・`count` の範囲、`rank`）

**Files:**
- Modify: `src/dxg5/dx5_eval.cpp`, `src/dxg5/dx5_nodes.cpp`（`rank` ノード: 入力 `value`（Field）。`index`・`count`・`rank` は `Node::setting` で範囲: 0 ＝ 既定（階層全体、flatten の順）、1 ＝ `within: parent`、2 ＝ `level:`（参照は `Node::level`）、3 ＝ `levels:`（`Node::level` に `"K1..K2"`））
- Test: `tests/dxg5/test_level.cpp`

**Interfaces:**
- Consumes: Task 5 の view。
- Produces: v5 20.4.4 の表どおりの値。範囲の付いた `count` は Field（構造の入力につなぐと今の「cannot vary per element」の警告）。裸の `count` は単一のまま。`accumulate` も `setting` 1 で兄弟の中。

- [ ] **Step 1: Write the failing tests**（場面は Task 5 と同じ。葉の階層で読む）

```cpp
TEST(index_default_flat)         // leaves: index of element 7 == 7, count == 12
TEST(index_within_parent)        // setting 1: index of element 7 == 1, count(within) of element 7 == 6
TEST(index_level_ref)            // setting 2, level = grid key: index of element 7 == 1 (the grid point it is in)
TEST(index_levels_range)         // setting 3, "<grid key>..<circle key>" (K1 outer, K2 inner: v5 20.4.4): index of element 7 == 7
TEST(rank_by_value)              // rank(world_position.x) on leaves: the leftmost element has 0, ties keep flatten order
TEST(one_level_numbering_same)   // grid(3x2) one level: every setting gives index 0..5 and count 6
```

- [ ] **Step 2: Run** → FAIL. **Step 3: Implement.** **Step 4: Run** → `ALL PASS`.
- [ ] **Step 5: Commit** — `git commit -m "dx5: numbering views: index/count within parent, level, levels; rank (v5 20.4.4)"`

---

### Task 7: 実行の番号と「後に設定したもの」が勝つ（`source`・`weight`・`q`・`s`）、`source` の未設定

**Files:**
- Modify: `src/dxg5/eval_internal.h`・`dx5_eval.cpp`（`Evaluator` に実行の番号。グループの中の評価器は外の番号を使う）, `src/dxg5/dx5_geometry.cpp`（`source` の既定を −2）, `src/dxg5/dx5_tree.cpp`（`FlattenLeaves` が番号で選ぶ）
- Test: `tests/dxg5/test_level.cpp`

**Interfaces:**
- Produces: `uint64_t Evaluator::NextExec();`（評価全体で 1 から増える。ジオメトリのノードの操作を 1 回実行するごとに 1 つ。入力は入力の順に評価してから自分の番号を取る）。Set Source・Set Weight・Store の `q`・`s` は列 `"#ord:<属性>"`（Int）にその番号を置く。`FlattenLeaves` は経路の中で番号のいちばん大きい値を使う（どこも設定していなければ source −1、weight 1、q・s は葉の階層の既定の採番から）。`source` の Field の読み取りは −2 を −1 として返す。

- [ ] **Step 1: Write the failing tests**

```cpp
TEST(later_source_wins_outer)    // c = circle(count 3) -> set_source(2); h = c --elm--> grid(cx 2); h -> set_source(3) (outer, later): all 6 leaves source 3
TEST(later_source_wins_leaves)   // grid then set_source(3) outer then set_source(4, level leaves): all leaves source 4
TEST(place_template_wins)        // x = points(2) |> set_source(4); t = points(3) |> set_source(3); x |> place(t): source 3
TEST(unset_source_is_own_layer)  // one-level grid with no set_source: every element source -1 (as before)
```

- [ ] **Step 2: Run** → FAIL. **Step 3: Implement.** **Step 4: Run** → `ALL PASS`.
- [ ] **Step 5: Commit** — `git commit -m "dx5: execution numbers; source/weight/q/s set later win along the path; source unset (v5 20.3.2)"`

---

### Task 8: 保存の版 3

**Files:**
- Modify: `src/dxg5/graph.h`（`kFormatVersion = 3`）, `src/dxg5/dx5_graph.cpp`
- Test: `tests/dxg5/test_graph.cpp`

**Interfaces:**
- Produces: ノードの行に `level=<参照>`（空なら書かない）・`space=world`（0 なら書かない）。範囲の付いた `index`・`count`・`rank` は今の `setting` の書き方。新しいノード（`elm` の線を含む）は今の `link` の文で書く。版 2 の文は今のとおり読む（`level` なし、`space` 0）。

- [ ] **Step 1: Write the failing tests**

```cpp
TEST(v3_round_trip)              // a graph with level "leaves", space world, index setting 3 "a..b", an elm wire:
                                 // Parse(Serialize(g)) gives the same nodes, inputs, level, space, setting, text
TEST(v2_reads_as_before)         // the version 2 texts already in test_graph.cpp parse to graphs that evaluate to the same elements
```

- [ ] **Step 2: Run** → FAIL. **Step 3: Implement.** **Step 4: Run** → `ALL PASS`.
- [ ] **Step 5: Commit** — `git commit -m "dx5: the stored form version 3 (level, space)"`

---

### Task 9: コードの読み取り（`|>`・`種類#key`・鎖の key・`level:` など）

**Files:**
- Create: `tests/dxg5/test_chain.cpp`
- Modify: `src/dxg5/dx5_lex.cpp`（演算子 `|>`・`#`・`..`）, `src/dxg5/lang_ast.h`（`Expr::Pipe`（args: [左, 右の Call]）、`Expr::Call` の `explicitKey`）, `src/dxg5/dx5_parse.cpp`, `src/dxg5/dx5_lower.cpp`

**Interfaces:**
- Consumes: Task 2〜8 のノードと Node の欄。
- Produces: v5 20.5.2・20.5.3 の規則で読む。
  - `a |> f(args)` は `f` の最初のジオメトリの入力に `a`。配置の位置の引数は `elm` を数えない。`|>` の右にジオメトリの入力のない関数は誤り `"this function takes no geometry"`。Each・Capture・iterate は `|>` に置けない。
  - key: 1 ノードの文は変数名。鎖の文（`|>`、または 1 つめのジオメトリの入力への入れ子で 2 つ以上）は `<変数名>_<種類>[_n]`（`_n` は `|>` の順、入れ子は内側が先）。前のノードとの対応は手順 1〜4（明示の `#` → 規則の名前 → もう一方の形の名前 → 新しく）。すべての文に手順 2 を先に当て、残りに手順 3。同じ名前に 2 回代入した文の頭は `g_2`。付けた key がほかとぶつかったら `_2` と注意 `"names overlapped; the key was changed"`。
  - 名前の引数: `level: <key>`・`level: leaves`（知らない参照・上流でない配置への参照は誤り `"On: <ref> is not a level upstream"`）、`space: world`、`within: parent`、`levels: <key>..<key>`。`world.position` などは `world_position` ノード。

- [ ] **Step 1: Write the failing tests** — `tests/dxg5/test_chain.cpp`（`previous` は直前に読んだグラフ）

```cpp
TEST(pipe_keys)                  // "g = circle(count: 3) |> grid(cx: 2)\noutput(g)": nodes g_circle, g_grid; grid's elm wired from g_circle
TEST(nested_same_keys)           // "g = grid(elm: circle(count: 3), cx: 2)": the same graph as pipe_keys (SameGraph)
TEST(chain_edit_keeps_keys)      // apply "g = grid(cx: 2)" (key g), then "g = grid(cx: 2) |> repeat(count: 3)": grid keeps key g, repeat is g_repeat;
                                 // then "g = circle() |> grid()" -> "g = grid()" keeps g_grid; ids of the kept nodes' elements unchanged
TEST(same_kind_twice)            // "g = circle() |> grid() |> grid()": g_circle, g_grid, g_grid_2
TEST(explicit_key)               // "g = grid#keep(cx: 2) |> repeat()": grid key keep
TEST(level_arg)                  // "h = circle() |> grid()\nr = set_rotation(h, rot(0,0,9), level: h_circle)": r's level == "h_circle";
                                 // level: nosuch -> error with line 2
TEST(pipe_into_no_geometry_errors) // "g = circle() |> layer_set(1)": error "this function takes no geometry"
```

- [ ] **Step 2: Run** → FAIL. **Step 3: Implement.** **Step 4: Run** `dxg5_test.exe` → `ALL PASS`.
- [ ] **Step 5: Commit** — `git commit -m "dx5: code reads |>, kind#key, chain keys with matching to the previous graph, level/space/within/levels/world (v5 20.5.2, 20.5.3)"`

---

### Task 10: コードの書き出しと往復

**Files:**
- Modify: `src/dxg5/dx5_print.cpp`（書き出しと `SameGraph` に `level`・`space`・範囲）
- Test: `tests/dxg5/test_chain.cpp`

**Interfaces:**
- Produces: v5 20.5.2 の書き出しの形: 鎖（各段の出力をほかで使わない）は、2 段以上・最後の段の key が `<頭>_<種類>[_n]`・頭がほかの変数名と key（その鎖自身の段を除く）と重ならない、のすべてを満たすときだけ `|>` の 1 文（変数名は頭）。規則の名前と違う段と、同じ種類が 2 つ以上ある種類の段には `種類#key(…)`。それ以外は今の形。1 つめ以外の入力に入れ子にしたものは独立の文。

- [ ] **Step 1: Write the failing tests**

```cpp
TEST(print_chain)                // graph from pipe_keys -> "g = circle(count: 3) |> grid(cx: 2)" line; read back: SameGraph
TEST(print_one_stage_chain)      // a graph with one node keyed g_grid -> "g_grid = grid(...)"; read back: key g_grid
TEST(print_mixed_keys)           // nodes g (grid) -> g_repeat: "g = grid#g(...) |> repeat(...)"; read into an empty graph: keys g, g_repeat
TEST(print_same_kind)            // g_circle, g_grid, g_grid_2: both grids written with #; delete the first grid in the text, apply: g_grid_2 kept
TEST(print_existing_graphs_unchanged) // every graph in the existing print tests (test_print.cpp) prints exactly as before this task
TEST(print_level_space)          // level leaves + space world -> "set_position(h, ..., level: leaves, space: world)"; round trip SameGraph
```

- [ ] **Step 2: Run** → FAIL. **Step 3: Implement.** **Step 4: Run** `dxg5_test.exe` → `ALL PASS`（既存の往復の試験も）。
- [ ] **Step 5: Commit** — `git commit -m "dx5: code writes chains as |> (2+ stages, free head, # where needed), level/space; round trips"`

---

### Task 11: AE での確認（DupliX 2）と記録

**Files:**
- Modify: `HANDOFF.md`, `docs/experiments/2026-11-30-dev-log.md`（または当日の dev-log）、v5 19 節（実装の記録）
- 試験の場面を足す: `tests/ae/` の DupliX 2 のグラフの試験（`run_dx2_graph.ps1` が読むグラフの一覧）に「円を格子に並べる」グラフを 1 つ

**Interfaces:**
- Consumes: Task 1〜10。

- [ ] **Step 1: Build** — `pwsh tools/build.ps1 -Target v2` と `-Target dxg5`、`-Target editor`（エラーなし）
- [ ] **Step 2: Run the AE tests** — `pwsh tests/ae/run_dx2_graph.ps1 -Bpc 8`・`-Bpc 16`・`-Bpc 32`、`pwsh tests/ae/run_dx2_p1_fixture.ps1`、`pwsh tests/editor/run_editor.ps1` → すべて PASS（既存の場面の絵は前と同じ、入れ子の場面は `dxg5_test.exe eval` の答えと一致）
- [ ] **Step 3: Record** — HANDOFF の冒頭（済み・試験・次の 1 手 ＝ 積み重ね表示の計画）、dev-log、v5 19 節に「P1.5f 実装」を 1 行。
- [ ] **Step 4: Commit and push**

```bash
git add HANDOFF.md docs/experiments/2026-11-30-dev-log.md "docs/design/複製プラグイン設計案_v5.md" tests/ae/<足した場面のファイル>
git commit -m "DupliX 2: the tree core (P1.5f) in AE: nested placements draw; saved graphs unchanged"
git push
```
