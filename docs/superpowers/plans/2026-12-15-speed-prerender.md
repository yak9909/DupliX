# 計画: PreRender を軽くする（利用者の場面の速さ）

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** 利用者の `Duplix2 test.aep`（Advanced 3D のコンポ）で、AE が 1 フレームに約 115 回呼ぶ PreRender の 1 回の時間（v2 1.3〜1.5 ms、v1 0.2〜0.4 ms）を下げる。1 フレームの書き出しの時間の大半はこれ（2025 枚で約 170 ms / フレーム。dev-log 11 節 12/15）。

**Architecture:** PreRender の内訳の大半は、グラフの Arbitrary Data の取り出し（`graphco` 0.39 ms）と返却（`graph` 0.32 ms のうち）。取り出すたびに AE はこちらの写す処理（`COPY_FUNC`）を呼ぶ。隠した欄 Graph Revision に「グラフの文字から作った番号」を書くようにし、PreRender は先に Revision を読んで、その番号のグラフを覚えていれば Arbitrary Data を取り出さない。

**Tech Stack:** C++17・AE SDK、`tools/build.ps1 -Target v2`、`tests/ae/run_dx2_*.ps1`。

**Spec:** `docs/design/DupliX2/07-ae.md`（欄の並び）、dev-log 11 節・6 節（11/29・11/30: Revision の役目）。

## Global Constraints

- 絵は変えない（`run_dx2_fast_match.ps1` 8 場面とも画素が同じ、`run_dx2_graph.ps1 -Bpc 8` PASS）。
- エディターの編集・取り消し・プリセットが絵に出る（`run_dx2_live`・`run_dx2_drag`・`run_dx2_drag_live` PASS）。
- 速さは前の版と交互に測る（dev-log に表）。

## Review Focus

1. エフェクトを複製した 2 つが、別々に直されて別のグラフになる: それぞれの絵が正しい（番号が別）。
2. 取り消しで前のグラフに戻る: 前の番号に戻り、前の絵になる（11/30 の「同じ番号では AE が描き直さない」は、番号が同じならグラフも同じなので起きない）。
3. 番号がぶつかる（違うグラフで同じ番号）と黙って違う絵になる: 番号の幅を広くとり、ぶつかる見込みを書く。
4. 一度も書いていないエフェクト（新しく足したもの、Reset）: Revision の既定と既定のグラフが合う。
5. 古い保存（数え上げの番号）: 合わなければ取り出す道（今と同じ）で描く。

---

### Task 1: Revision をグラフの番号にし、PreRender で取り出しを省く

**Files:** Modify `src/v2/dx2_arb.cpp`（`GraphRevision(const std::string& text) -> A_long`: FNV-1a 64 の下位 30 ビット、0 は 1 に）、`src/v2/dx2_editor.cpp:~259`（書き込むとき Revision に `GraphRevision(w.text)`）、`src/v2/dx2.cpp:78`（Revision の欄の範囲 0〜2^30−1、既定は `GraphRevision(DefaultGraphText())`）、`src/v2/dx2_render.cpp:~490`（先に Revision を読み、覚えた `revision → graph` に当たれば Arbitrary Data を取り出さない。外れたら取り出し、文字の番号が Revision と同じときだけ覚える）。

- [ ] **Step 1:** 計測の印を足す: PreRender の記録に `revhit 0/1`。`run_dx2_user_perf.ps1 -Counts 2025` の集計に足す。今の版で測る（hit は全部 0、graphco が出る）。
- [ ] **Step 2:** 実装する。覚える数は 64 まで（超えたら古いものから捨てる）。番号の幅（2^30）とぶつかる見込み（1 つのセッションのグラフが N 個なら約 N²/2^31）をコメントに書く。
- [ ] **Step 3:** `run_dx2_live.ps1`・`run_dx2_drag.ps1`・`run_dx2_drag_live.ps1`・`run_dx2_graph.ps1 -Bpc 8`・`run_dx2_fast_match.ps1` → PASS。
- [ ] **Step 4:** `run_dx2_user_perf.ps1 -Counts 289,2025` を前の版（`git worktree` で今の HEAD をビルド）と交互に 2 回ずつ。PreRender 1 回の時間と hit の割合を dev-log 11 節に。
- [ ] **Step 5: Commit**

### Task 2: 残りの段（build・params・setup）

- [ ] **Step 1:** Task 1 の後の内訳で、次に大きい段のコードを読み、毎回作り直しているもの（コピーの並び `build`、欄の読み `params`）を同じ入力の間は使い回せるかを決める（台帳に Ruling）。
- [ ] **Step 2:** 使い回せるものを直し、Task 1 の Step 3・4 をもう一度。
- [ ] **Step 3: Commit**

## 終わったら

- 別の Opus に全体のレビューを頼む。HANDOFF と台帳（`.superpowers/sdd/2026-12-15-speed-prerender/progress.md`）を更新し、commit・push。利用者に数を伝える。
