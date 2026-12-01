# 確認用のプレビュー Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** 単独のエディター `DupliX2Editor.exe` に、評価の結果を遠近つきで描く別の窓「DupliX 2 Preview」を足す。

**Architecture:** 描画の窓は `src/editor_app/preview_win.cpp` だけに書く。`editor_app.cpp` は評価のたびに `PreviewShow(const dxg::EvalResult&)` を呼ぶ。投影は AE の既定のカメラの単純なピンホール、塗りは GDI+。

**Tech Stack:** C++17、Win32、GDI+（`gdiplus.lib`）、MSBuild（`tools/build.ps1 -Target editor`）。

**Spec:** `docs/superpowers/specs/2026-12-01-preview-exe-design.md`

## Global Constraints

- `src/v2/dx2_editor_win.cpp` と `src/dxg5/*` は変えない。AE 用のプラグイン（`-Target v2`）に入るファイルは変えない。
- コンポ 1920×1080、原点はコンポの中心、y は下向き、z は奥が正。カメラは視点 (0, 0, -2666.7)、zoom 2666.7 px。
- 図形は 100×100 px（中心が要素の位置）。円は 32 角形。
- Layer の既定はすべて円。色: This Layer 白 `#FFFFFF`、Layer 1〜8 は `#E0745A #E3B341 #8DC255 #45BFB0 #5B9BE8 #A98BE8 #E57FB8 #B0B0B0`（`MacroColour` の並び）。
- 評価は `layersSet = 0xff`（8 つの Layer がすべて選ばれている扱い）。
- 割り当ては保存しない。

## Review Focus

- 出力のないグラフ・要素 0 個: 枠と背景だけを描き、落ちない（Task 1 の `--shot` で空のグラフ）。
- カメラより手前（z ≤ -2666.7 + 1）の要素: 描かない（Task 1 の手で確かめる場面）。
- 拡大 0・不透明度 0 の要素: 何も描かず落ちない（Task 1）。
- 要素 10 万個: 窓が固まりすぎない（目安 1 秒以内。Task 1 で `grid(count: vec(300, 300, 1))` を `--shot` して時間を見る）。
- 読めない画像ファイル: 割り当てを変えず、状態の行に「cannot read <file>」（Task 2）。

---

### Task 1: 描画の窓と遠近の投影、`--shot`

**Files:**
- Create: `src/editor_app/preview_win.h`、`src/editor_app/preview_win.cpp`
- Modify: `src/editor_app/editor_app.cpp`（`Evaluate()` の結果を渡す、`--shot` の引数）、`src/editor_app/editor_app.vcxproj`（`preview_win.cpp` と `gdiplus.lib`）

**Interfaces:**
- Produces:
  - `namespace dx2::preview { void PreviewShow(const dxg::EvalResult& r); bool PreviewShot(const std::wstring& pngPath); }`
  - `PreviewShow` は初回に窓を作り（GDI+ の起動もここ）、結果を写して `InvalidateRect` する。
  - `PreviewShot` は今の結果を 960×540 のビットマップに描いて PNG に保存する。
- `editor_app.cpp`: `Evaluate()` で `ctx.layersSet = 0xff` を足し、評価のあとに `preview::PreviewShow(r)` を呼ぶ。`--shot FILE` があれば、窓を開いた直後に `PreviewShot` して終了コード 0 で閉じる（`--test` と同時は使わない）。

- [ ] **Step 1: 投影を書く。** 要素の点 p（図形の局所座標 (u, v, 0)、u, v は ±50）を `w = pos + basis * (scale ⊙ p)` で動かす（basis は列が x・y・z 軸の 3×3、`Element::basis` の並びは dxg の決まりのとおり読む）。投影は `d = w.z + 2666.7`、`d < 1` なら描かない、画面は `(960 + w.x * 2666.7 / d, 540 + w.y * 2666.7 / d)` をコンポから窓の大きさへ縮小。
- [ ] **Step 2: 描く。** 背景 `#202020`、コンポの枠線 `#606060`。要素を `w.z`（中心）の大きい順に並べ、図形の多角形を投影して `FillPolygon`（色は Layer の色、アルファは opacity）。窓のサイズ 0（最小化）では描かない。
- [ ] **Step 3: ビルド。** Run: `pwsh tools/build.ps1 -Target editor`。Expected: `DupliX2Editor.exe` ができ、エラーなし。
- [ ] **Step 4: 絵で確かめる。** 既定のプリセット・`c = circle(count: 12, radius: 400)` を `set_rotation` で X に 60 度倒したもの・`sphere()`・出力のないグラフ・`grid(count: vec(300, 300, 1))` を、それぞれ `--graph`（保存の形式）と `--shot` で PNG にし、Read で見る。Expected: 格子が並ぶ／倒した円は楕円に並び奥が小さい／球は奥が小さく重なりが奥から／空は枠だけ／9 万個は 1 秒以内に終わる。
- [ ] **Step 5: エディターの試験。** Run: `run_editor.ps1` を rack_test・editor_test・old_graph_test（`-Graph tests/editor/old_graph.txt`）で。Expected: 3 本とも EDITOR PASS。
- [ ] **Step 6: Commit。**

### Task 2: 右クリックで Layer に図形・画像を割り当てる

**Files:**
- Modify: `src/editor_app/preview_win.cpp`

**Interfaces:**
- Consumes: Task 1 の窓と描画。
- Produces: 割り当ての表 `struct Look { int shape; /* 0 円 1 四角 2 三角 3 星 4 画像 */ std::unique_ptr<Gdiplus::Bitmap> image; }`、9 個（[0] This Layer、[1..8] Layer 1〜8）。要素の `source`（-1 は This Layer）で引く。

- [ ] **Step 1: メニュー。** 窓の右クリックで `This Layer`・`Layer 1`〜`Layer 8` の子メニューに `Circle / Square / Triangle / Star / Image File…`（今の選択に印）。Win32 の `TrackPopupMenu`。
- [ ] **Step 2: 図形。** 四角は 4 点、三角は上向きの 3 点、星は 10 点（外 50・内 20）。いずれも 100×100 に収まる。
- [ ] **Step 3: 画像。** `GetOpenFileNameW`（png・jpg・bmp・gif）で選び、`Gdiplus::Bitmap` で読む。読めなければ割り当てを変えず、窓の題に「cannot read <file>」。描くときは図形の (-50,-50)・(50,-50)・(-50,50) の 3 角を投影し、`DrawImage(img, pts, 3)` の平行四辺形に貼る。不透明度は `ColorMatrix` で掛ける。画像の縦横比は 100×100 に合わせて引き伸ばす（筆者の判断）。
- [ ] **Step 4: ビルドと確かめ。** `--shot` に `--look 1=square --look 2=image:<file>` のような引数を足して、割り当てた絵を PNG で見る。Expected: 割り当てた図形・画像が出る。読めない画像では題に出て、落ちない。
- [ ] **Step 5: エディターの試験 3 本 PASS。Commit・push。HANDOFF を更新。**
