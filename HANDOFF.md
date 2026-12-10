# 引き継ぎメモ（最新: 2026-12-11、全体レビューの 13 件を直し終えた。次は速さ）

## 再開の手順

### いまの状態（12/11）

- **利用者の回答（12/11）:** (1) 全体レビューの指摘は **13 件全部直す**（Minor 4 件も）。(2) **計画 F の前に速くする作業**を入れる（直しの後）。(3) `origin` は承諾（decisions D48。**筆者の判断の印は残す**: 利用者「承諾しただけでは取り消さない」）。
- **13 件は全部直した**（`c5b9775..b4b5923`、push 済み。`dxg6_test` 2805 件 ALL PASS）。各直しは失敗を見た試験で確かめた（台帳 `progress.md` の `Final: fixed …` の行）。判断は台帳の `Final: Ruling:` の行（Task 7・8・9 の Ruling のいくつかを置き換えた）。設計書は 05 に文字列 `"…"`（表）を筆者の判断で足した。
- **速さの作業（計画 E2）は完了**（`0a0f535..ed25453`、push 済み。2841 件 ALL PASS）。計画 `docs/superpowers/plans/2026-12-11-speed.md`、台帳 `.superpowers/sdd/2026-12-11-speed/progress.md`（計測・Ruling）。golden の試験 `tests/dxg6/test_golden.cpp`（全要素をビット単位でハッシュ）と、速い道と遅い道のビット比較（`g_slowPathsOnly`）で、絵は 1 ビットも変えていない。混ぜた例 767 → 約 71〜75 ms（目安 10 ms の約 7 倍）。`test_speed` は 10 回の最短 < 100 ms を合否に。
- **計画 E2 の全体レビュー（別の Opus）は済み、Critical 1・Important 1 を直した**（`2a209e4`、2854 件 ALL PASS、golden 同じ。台帳の `Final:` の行。後回しの Minor 3 つも台帳）。
- 床の計測（台帳）: Rotate 1 個の回転の計算だけで、ビット単位で保つ形 4.2 ms、桁を緩める形 1.7 ms。ほかの 15 個で約 13 ms かかるので、緩めても 10 ms には届かない。混ぜた例は計るたびに 71〜86 ms で揺れる。
- **利用者に報告した・回答待ち（12/11）:** (1) 10 ms に届かないまま計画 F に進むか。(2) 数字の 16 桁目あたりが変わる（画面では見えない）のを許して Rotate を速くするか（床の差から、混ぜた例で最大 約 12 ms 減る見込み）。
- **次の 1 手:** 回答に従う。F に進むなら計画 F を書く（writing-plans → 確認を待たずに Native で実行）。
- 気を付けること: 回転の値は Value を通るたびに ToQuat・ToRot の往復で下の桁が変わる。速い道は同じ往復を同じ回数だけ通す（台帳の Task 3）。Bash の `$TEMP` と PowerShell の `$env:TEMP` は別の場所。
- 利用者に報告すること: 13 件の直しと判断（台帳の `Final: Ruling:`）。

### その前（12/10 夜）

- **実行の仕方: Native（executing-plans、Claude が自分で実装）。** 利用者の指示（12/10「Subagent-Drive ではなく Native で」）。サブエージェントは立てない（最後の全体レビューだけ別の Opus）。5 時間枠の止めは利用者の指示で「なし」（週間枠 95% は残す）。
- **計画 E の 11 タスクは全部完了**（`73766ab..392ebd8`、dxg6_test 2651 件 ALL PASS）。判断は台帳 `.superpowers/sdd/2026-12-10-core-e/progress.md` の各 Task の Ruling。設計書 04・05・06・decisions に書き足した（`0ed625c`）。
- **全体レビューは終わった（12/10 夜、別の Opus）。報告書 `.superpowers/sdd/2026-12-10-core-e/final-review.md`。判定「このままでは計画 F の土台にできない」。Critical 2・Important 7・Minor 4。** 利用者の指示（12/10 夜「指摘は直さずに報告」）で、どれも直していない。利用者には報告済み。
  - C1: map の中でコピーごとに中身を作り直すため 10 万の上限が効かない（`grid(60,50) |> map(grid(100,100))` で 8.7 秒・5.6 GB）。Task 8 の Ruling「map の中は共有しない」が原因。
  - C2: map・iterate の中の merge のレーンが `layer` を受け取り、最初のコピー・回の結果が使い回される。
  - I1 扇形の merge のレーンの深さが違うと pick が 1 段深く書く。I2 iterate の上限が回数 × 要素を数えない。I3 `at(h(), …)`・`bounds(h(), …)` が 0 になる。I4 index_table・weighted_random の表がコードの往復で消え、SameGraph が違う表を同じとみなす。I5 配置の C++ の差し替えが `@t` などを読む欄で定義と違う。I6 owner が自分を指す保存で評価が止まる。I7 構造の入力の `@iteration`・裸の `@count` を誤りで拒む。
- **次の 1 手:** 利用者に、指摘を直すか（どこまで直すか）を聞く（回答待ち）。直すなら executing-plans の Final Review の手順（Critical・Important を 1 回で直し、各直しは RED→GREEN、Minor は台帳へ）。速さの課題と合わせて、計画 F の前に「直しと速さ」の作業を入れるかも相談する。
- **大きな課題（報告する）: 評価が遅い。** 1 万要素＋ユニット 20 で中央値 0.9 秒（03 の目安 10 ms の約 90 倍）。原因の見当は台帳の Task 11。F・G の前に速くする作業が要る（利用者に相談）。
- 利用者に聞いていること（回答待ち）: 計画で決めたこと 7（`origin`）でよいか。

### その前（12/10 午後、Task 2 まで完了して中断）

### いまの状態（12/10 午後、利用者の指示「切りのいいところで中断」で止めた）

- **計画 E は Task 1・2 が完了**（`73766ab..0f08255`。Task 1 `2a7f303`、Task 2 `1279234`・`1ce275f`・`0f08255`、どちらもレビュー承認。`dxg6_test` 784 件 ALL PASS）。
- **次の 1 手: Task 3（ノードの表・グラフ・保存）を Opus のサブエージェントに頼む。** brief は `.superpowers/sdd/2026-12-10-core-e/task-3-brief.md`（取り出し済み）、BASE は `0f08255`。頼み方は台帳と同じ（契約 `implementer-contract.md` → brief → 報告 `task-3-report.md`）。終わったらレビュー（別の Opus）→ Task 4。
- Task 2 で決めたこと（台帳の Ruling）: 出口が 2 つの値の式は Expr の Tuple、`a |> @{ }` は SetBlock、`@{ }` の中の `@position.x =` は誤り、`|>` の行の前の注記はその呼び出しの note。後回しの Minor は台帳。
- 作業ツリーに commit していない変更はない（`spike/Macro3Probe/` は前から対象外）。
- **利用者の決定（12/10、D47）:** `seed:` は単一の値の式を書ける Int の欄（`seed: m1 + 1`）。06 の `seed=` をなくした。計画の「計画で決めたこと 4」と Task 3・4 を直し、Task 3 の brief も取り出し直した。
- **利用者に聞いていること（回答待ち）:** 計画で決めたこと 7（Rotate・Scale を map の中でその場で回すための値 `origin`）でよいか。

### その前の状態（12/10 昼前）

- **計画 E を書いた:** `docs/superpowers/plans/2026-12-10-core-e.md`（`e4d5464..73766ab`、11 タスク）。台帳 `.superpowers/sdd/2026-12-10-core-e/progress.md`（事前の食い違いの表と Ruling 1〜4）、決まり `implementer-contract.md`。
- **実行中:** Subagent-driven。**12/10 の利用者の指示で Codex はもう使わない。実装もレビューも Opus のサブエージェント（general-purpose、model opus）。** Task 1 は完了（`2a7f303`、レビュー承認）。Task 2 を Opus に頼んだ（BASE `2a7f303`。Codex は作業せずに終わった）。**再開したら台帳の最後の行から続ける**（`git log` と台帳が正。完了の行のないタスクは、その brief と report の有無で状態を確かめる）。
- 利用者は 12/10 昼に AE を使っていたが、同日に「AE を閉じた。使ってよい」。計画と契約の「AE を起動しない・v2 をビルドしない」は E では残しておく（E は AE を使わないため困らない）。
- 計画で決めたこと 7 の `origin`: map の外は原点、map の中で各コピーに掛けるときはそのコピーの位置。Task 11 で設計書に筆者の判断として書く（上の回答待ち）。
- 新しいタブの起動用スクリプトに歯止めを足した: 60 分以内に開いていたら開かない（`.superpowers/resume/last-open.txt`）。

### 前の状態（12/10 9 時前、5 時間枠 75% で止めた）

- **利用者が設計書と下の 5 つの問いを全部承認した（12/10、「よいと思います」）。** 承認の記録は `afa7179`（D46 の見出し、02・04 の筆者の印を外した）。
- 次の 1 手だったもの: 計画 E を書く → 確認を待たずに Subagent-driven（済み。上）。
- **方式（助言役と決めた。計画に書く）:** 新しい核を `src/dxg6/` に並べて作る（案 2）。名前空間は `dx5` のまま（切り替えで include を直すだけにする）。新しい核を作っている間は `src/dxg5`・`src/v2` を触らない（Global Constraints に書く）。計画は境目で 3 本に分ける:
  - **E（今書く）:** 新しい核。グラフと保存、コードの読み書き（`;`・`=>`・`@`・`@{ }`・`layer[k]`・`this`・`map(level:, …)`・`iterate(count:, …)`）、木と評価（葉の Layer の値・数で指す階層・map の掛け方・同じ式は同じ結果・key ＝ 関数名 ＋ seed）、組み込みのグループ。試験は新しい `dxg6_test` だけ。最初のタスクで `tools/build.ps1` に `-Target dxg6`、`tests/dxg6/dxg6_test.vcxproj`（dxg5_test と同じ形で `..\..\src\dxg6\*.cpp`）、台帳 `.superpowers/sdd/2026-12-10-core-e/` と `implementer-contract.md` を作る。決定で変わらない値の試験（ID の式の固定値・変換の分け方・配置の位置・`groupsByDefinition` の一致）を持ち越す。
  - **F（E の後）:** 核の中の編集のモデル（RackModel・edit・nodeops・viewparts）を新しい核の上に。UI なしで試験。
  - **G（F の後）:** AE（render・arb）とエディターの描画を一度に切り替え、AE の試験を回して dxg5 を消す。
- **調べたこと（計画に使う）:** 共有できそうなのは `value.h`・`xform.h`（依存なし）と `dx5_value.cpp`・`dx5_xform.cpp`・`dx5_lex.cpp`（字句は `@`・`;`・`=>` を足す要あり）くらい。`geometry.h` は `source`（`kSourceUnset`・`IsOrderedAttr`）と文字列の階層（level・aliases・levelSets）を持つので新しく書く。dxg5 の外で核を使うのは `src/v2/dx2_editor_win.cpp`（約 6,000 行、CRLF）・`dx2_render.cpp`・`dx2_editor.cpp`・`dx2_arb.cpp`・`dx2.h`・`dx2_params.h`。Node は key・salt・level（文字列）・from・space・body（Set Block）を持つ。グループの本体は param / param_geo / group_output のノードを持つグラフ（map・iterate・merge のレーンの中身にも使える）。
- 利用枠の見張り: 5 時間枠は 75% で止める（利用者が 12/10 に設定）。週間枠は 95%。
- **再開の予約（12/10 9 時、利用者の指示。下の「予約は立てない」より優先）:** 9:42 に、このセッションで HANDOFF を読んで再開する予約を立てた。止めに入ったら HANDOFF を更新して commit・push し、`wt -w 0 new-tab -d "<作業ディレクトリ>" pwsh -NoExit -File "<作業ディレクトリ>\.superpowers\resume\open-next-tab.ps1"` で新しいタブを開く（本文 `next-tab-prompt.txt` は利用者の wt コマンドの文そのもの。本文に `"` があるのでファイルで渡す）。新しいタブを開いた後は、元のセッションで作業しない。

### 前の状態（12/10、設計書を書き直した）

- **設計書 `docs/design/DupliX2.md` と `DupliX2/01〜09`・`decisions.md` を、12/08〜12/10 の決定（E 案・map の C・葉は Layer の値・階層は数・key ＝ 関数名 ＋ seed など）に書き直した（`c9af56a..0b60d68`）。** 02・03・04・05・08 は丸ごと書き直し、01・06・07・09・マスターは部分の直し。決定の一覧は decisions の D40〜D46（D46 は筆者の判断の一覧、D40 の上に予定になかった新しい仕組みの一覧）。
  - 正本にした決定の一覧: `.superpowers/design-merge/jogensha-decisions-2026-12-09.html` の「決まったこと」。レビュー役の `reviewer-e-map-2026-12-09.md` は道しるべとしてだけ使った（C-2・C-3 と「値は式を 2 回」は決定で覆ったので写していない）。
  - 確かめたこと: 古い書き方（salt・`#key`・each・Set Block・Capture・`layer(`・`attr(`・`level: g_`・`from: layers`・Pivot・左の一覧など）を Grep で探し、意図して残したもの以外は 0 件。節の参照も切れていない。
- **利用者の回答待ち（設計書の承認と、筆者の判断）。** 報告で聞いたこと:
  1. 配置の Radius などの欄（構造の入力でないもの）は、作るコピーごとに評価する（今の実装どおり）でよいか。原文 53〜59 行の引数はただの数（D46）。
  2. 属性 `source` と Set Source をなくし、Set Layer を「葉の Layer の値を書き換える」ユニットにした（D46）。
  3. Orbit の B 案で Rotate・Scale の Pivot を外した（D45）。
  4. `pick` の `from:` をなくし、書く先は「上流でいちばん近い候補の merge」にした（扇形の merge は数えない。D46）。
  5. Set Position などの属性ごとのノードと Store をなくし、Set Attributes 1 つにした（6 で決まったのはコードの書き方だけ。D46）。
  - 報告の前に、助言役の指摘で直した（`c8fec84`）: `pick` の候補の merge の定義、引数の順（`map(level: 2, …)`・`iterate(count: 4, …)`、原文 279 行）、レーンとグループの先頭の Layers、`@world.`。古い書き方の探し直しも済み。
- **次の 1 手:** 利用者の承認を受けて、writing-plans → Subagent-driven（実装は Codex、見た目とレビューは Opus。記憶の `sdd-workers`）。承認の前に計画を書かない（設計書の承認は利用者が別にする）。直しの指摘が来たら、該当の分割設計書と decisions を直す。
- 気を付けること: 利用者への説明は図と例から。和語を作らない（各コピー・中身・コピーの番号）。1 枠 1 問で簡潔に。原文と照らすときは項ごとに原文の文を読む。過去の経緯は docs/handoff-history.md の冒頭。

### いまの状態（12/08 14 時半）

- **利用者の依頼「マクロを足してもタイムラインや Effect Controls で何も展開しない」（12/08）は完了。** dev-log 6 節の 12/08 14:30 の行。
  - マクロのスライダーを閉じた状態で作る（`COLLAPSE_TWIRLY`、07 に記載。既定の M2・M3・I1 も閉じて出るのは筆者の判断）。Effect Controls でスライダーが開かず、AE が勝手にスクロールもしない。
  - タイムラインは AE の仕組みで開く。利用者は「今のまま」を選んだ（07 に記載）。切り分けの試験用の環境変数は消した。
  - 試験: `run_dx2_twirl.ps1`（判定付き）と `-Two` PASS、rownames（場面に上から開き直す・A を上に移す段階を足した）・ecw・graph 8 PASS、macro3 は前からの AE の警告で 1 回止まり、回し直して PASS。
  - 利用者に伝える: 既存のマクロのスライダーも閉じて出る。

- **下の 3 本は 14 時に 1 本ずつ回し直して 3 本とも PASS**（occ `-Gpu`・live・macro3）。live の台本の書き込みのぶつかりは直した。初回の失敗は dev-log 6 節の 12/08 3:55 の行（Cinema 4D の警告は原因不明で記録だけ）。
- **次の 1 手:** 利用者に、手元の AE で `Duplix2 test.aep` を試してもらう（回答待ち）。重いままなら、どの操作で重いか（再生・数の変更・エディター）を聞き、`run_dx2_user_perf.ps1` で測る。

- **利用者の依頼「DupliX 2 は数を増やすと重い。無印と同じくらい軽く」（`C:\Users\yakuruto\Desktop\Duplix2 test.aep`、元のファイルは開かない）。** 原因と数字は dev-log 6 節の 12/08 3:40 の行。
  - 直した 1（`2296cbe`、push 済み）: 同じ平面に並ぶコピーで、不透明な断片の下を順位で捨てる（`raster.cpp`・`fast_raster.cu`、無印と共通）。単体 1674 → 46 ms、参照との差 0、GPU も差 0。
  - 直した 2（この commit）: PreRender の評価の使い回し（`dx2_render.cpp` の `CachedEvaluate`・`ReadsTime`）とグラフの照合（`dx2_arb.cpp` の `GraphOf`）。PreRender 1 回 1.1〜1.5 ms（無印 0.2 ms）。書き出し 1 フレームは DupliX 2 だけ 190〜300 ms、無印だけ 630〜810 ms。
  - 試験（直し 1・2 の後）: 単体 ALL PASS（84）、GPU ALL PASS、AE の fast_match（CPU・GPU）・occ（CPU）・graph 8・16・drag・drag_live・ecw・fast_mode PASS。**落ちた 3 本は回し直していない:** occ `-Gpu`（Cinema 4D の「レンダリングできません」の警告で止まった）、live（台本が `dump.txt` に書くときファイルが使用中）、macro3（「内部確認に失敗しました {no current context}」、前からある AE の警告）。
  - **次の 1 手:** この 3 本を 1 本ずつ回し直す（必要なら `DUPLIX2_NO_EVAL_CACHE=1` と比べる）→ 通れば利用者に報告。残りの候補: PreRender ごとのグラフのパラメータの取り出し（AE 側 0.65 ms。revision で済ませるのは、ffx などで graph と revision が食い違う危険があり未着手）。
  - 裏の AE では GPU が使われない（GPU の AE での数はない）。

- **Overview の一枚絵は完了（`dd337b9`・`1762b1e`）。** 左にロゴ（角丸の四角 3 つ、手前が青）、右に「DupliX 2」。新しいチェックボックス **Show Copy Count**（Overview の直下、Disk ID 192、既定オフ。どれも筆者の判断、07 の表に記載）がオンのときだけコピーの数と問題の 1 行を出し、グラフを評価する。数は描画と同じ上限（10 万）で数える。
  - 計測（dev-log 6 節の 12/08 2:50）: 2000 枚の再生ヘッド移動で cmd 15 はオフ 0.9〜1.6 ms、オン 6〜7.6 ms（前は 15 ms、不透明度ランダムで約 60 ms）。
  - 試験: AE の ecw（Effect Controls を開いたままチェックを入れる・外すと、そのたびに Overview が数える・数えないで描き直される、を足した）・macro3（古いレイアウトの aep の値とキーも Disk ID で戻る）・rownames・fast_match・live・occ・graph 8 PASS。macro3 の I1 の index の期待値を 113 に直した（Show Copy Count が前に入ったため。Disk ID は同じ）。`ecw_preview` に `--on <チェックボックス名>` を足して絵を確かめた（問題の 1 行が出る絵は見ていない。位置の計算は前と同じ）。
  - 利用者に伝えること: 既定オフ（重さのため）でよいか、置き場所（Overview の直下）とロゴの見た目。
  - 次の 1 手: 利用者の回答を待つ。ほかは下の「Hidden by 3D Layers」の回答待ちと、性能の残り（PreRender の評価・不透明度ランダムの描画）。

- **利用者の依頼「DupliX 2 が重い。内訳を調べ、無印と比べ、内部が重いなら最適化」（12/07 夜）: 1 回目の直しは済み、commit・push 済み。** 計測は `tests/ae/run_dx2_vs_v1_perf.ps1`（`dx2_vs_v1_perf.jsx`、`dx2_vs_v1_perf_script.txt`、`DUPLIX_PROFILE=1` で両プラグインの命令ごとの時間・PreRender の段・Overview・Idle）。数字と原因は dev-log 6 節の 12/07 23:00〜23:12 の行。直す前の出力は `%TEMP%\perf_before.txt`、後は `%TEMP%\perf_after.txt`（消えうる）。
  - 直した: (1) 描画（`raster.cpp`・`fast_raster.cu`、無印と共通）: 断片の並びの間隔とソートの向き。不透明度ランダム 2000 枚で単体 1748 → 650 ms、AE 6〜9.5 秒 → 1.4〜2.7 秒。(2) Overview の点をまとめて塗る: 主スレッドで 44 → 15 ms（カメラ静止の再生ヘッド移動）。(3) エディターを開いている間の見回りを 200 ms に 1 回（AE の取り消しの反映が最大 0.2 秒遅れる）。
  - 試験: 3 ビルド＋無印＋単体 ALL PASS＋GPU ALL PASS、核 ALL PASS、AE の fast_match・occ・graph 8・live・drag・drag_live・macro3 PASS。エディターの台本 10 本は回していない（エディターのコードは触っていない）。
  - 残り（次の 1 手の候補）: PreRender の評価（2000 枚で 7〜8 ms、描画のスレッド）、Overview の評価 4〜5.6 ms（主スレッド、Show Copy Count がオンのときだけ）、不透明度ランダムの描画そのもの。利用者に報告して、どこまで進めるかを聞く。

- **利用者「Hidden by 3D Layers にチェックを入れても隠れなかった」の調べ（12/07 夜）。** 新しい AE の試験 `tests/ae/run_dx2_occ.ps1`（`dx2_occ.jsx`、15 場面。`-Gpu`、`-Cases a,b`）で 2 つの原因を見つけた。詳しくは dev-log の 6 節の 12/07 21:40 の行。
  - **直した: DupliX のレイヤー自身が 3D だと隠れなかった。** AE がこのレイヤーのテクスチャの要求の内側で PreRender を何度も呼び、そのたびに取り込みを空にしていた。同じフレームの取り込み中は続けるように直した（`OccFrame`、`dx2_occ.h`）。CPU 15 場面・GPU 5 場面・`run_dx2_fast_match` 8 場面 PASS。無印 DupliX（`bee_hooks.cpp` の `OccCaptureBegin`）も同じ作りで、直していない。
  - **直していない: コンポのレンダラーが Advanced 3D だと隠れない。** テクスチャの入口が呼ばれない（クラシック 3D・Cinema 4D は隠れる）。対応には AE の内部の新しい調べが要る。
  - **記録: DupliX のレイヤーが 3D だと、Fast (2D) の絵を AE がもう一度 3D で動かし、コピーが小さく出る**（直す前から。設計書に決まりがない）。試験は `self3d_ref` との差を記録として出す（合否に入れない）。
  - 利用者の AE 25.6 の設定では、新しいコンポの既定はクラシック 3D（`ADBE Escher`）。
  - Advanced 3D と「レイヤーは 2D」は決定済みだった（利用者 11/23「Advanced 3D／Cinema 4D は当面対象外」、handoff-history 432 行の 2D 前提）。正本に無かったので 07-ae.md の Render Mode に足した。Advanced 3D は直さない。
  - **利用者に聞いていること:** (1) 隠れなかったコンポのレンダラー。(2) DupliX のレイヤーの 3D スイッチ。(3) DupliX のレイヤーと 3D レイヤーの間に 2D レイヤーがあるか。
  - 次の 1 手: 回答を待つ。クラシック 3D・2D のレイヤー・間に 2D なし、で隠れないなら、その場面を `dx2_occ.jsx` に足して再現から。

- **12/07 夜の利用者の依頼「ラックのドラッグ中を薄くハイライト」は完了。** ドラッグ中のユニット（見出しから次のユニットまで）を水色（`kLinkC`、不透明度 40/255）で塗る。台本の `shot` は表示が同じなら `SetView` を呼ばない（ドラッグが切れないように）。撮影で確かめた（スクラッチパッドの絵。台本の判定は足していない）。台本 10 本 PASS、3 ビルド。利用者に試してもらう。

- **12/07 夕の利用者の依頼「ラックの左の Copies を右クリックで消せるように」は完了（`eba2514`）。** 核 `RackRemoveChainV2`（Merge の入力を外し、鎖のノードとほかから使われない値を消す。「used in」の鎖は断る）、右クリックに Remove。08 に筆者の判断で追記。核 6,656 件 ALL PASS、台本 10 本 772 件 PASS、3 ビルド。AE では回していない。利用者に試してもらう。

- **計画 C（ラック v2）は完了（`2db8f2e..9491cf4`、push 済み）。** 全体のレビュー（Opus）の直しは Codex `372553a`・`9491cf4`、範囲を絞った再レビューで 10 件中 9 件が直った。核 6,619 件 ALL PASS、エディターの台本 10 本 767 件 PASS、3 ビルド。AE は Task 10 で graph 8/16/32・live・fast_match・macro3 PASS（直しの後の AE は回していない）。
- **Claude が決めたことの一覧（日本語）:** `.superpowers/sdd/2026-12-02-rack-c/rulings-ja.md`（36 件、台帳の `Ruling:` の全部）。利用者に見てもらい、違うものは直す。
- **利用者の決定（12/07）:** ラックの Selection の番号は画面では 1 から（08 に記載、実装 `9491cf4`）。
- **保留（全体のレビューの 3）:** ラックでレーンの中にユニットを足す・替える操作がない。08 の「中央に 1 つ ＋ 円に 3 つ」はラックだけでは作れない（Merge とレーン 2 本は「＋」から作れる）。
- 後回しの Minor は台帳 `progress.md` の `minor (deferred)` の行（全体のレビューで「後でよい」と振り分け済み）。
- `feat/mvp` はマージしない（12/03 の指示）。台帳のフォルダーは消さない。

### 経緯（今どこまで）

- **12/05 夜の依頼（いま進めている）: 設計書と助言者の思想の照合。** 助言者の会話記録は利用者の手元にあり、GitHub に入れない。まとめは `.superpowers/design-merge/jogensha-shisou.md`、照合の結果は同じフォルダーの `jogensha-check.md`（どちらも git の対象外）。照合の結果は利用者に報告済みで、設計書と decisions はまだ変えていない。利用者の補足（12/05 夜）: pick・level・Iterate は助言者の案出しの段階で、よりよい案を採る。それを受けて `jogensha-check.md` の「案出しの段階のもの」に勧めを書いた。利用者の回答（12/05 夜）: 「全部おすすめで。助言者が決めていない所は今のまま。AI が決めた所は承認と扱わない」。→ 設計書 01〜06・08・09・マスターと decisions D28〜D35 に入れた（`2c563b8..a1827f9`、どれも「筆者の判断」）。承認と扱わない一覧は `.superpowers/design-merge/new-concepts-2026-12-05.md` の 4 節（今のままにした所も含む）。勧めの一覧と他のソフトの調べは `jogensha-check.md` の「勧めの一覧」。計画 C の冒頭に「12/05 夜の設計の変更」の節（新しい Task 0 ＝ 核の直し、Pick Layer、畳まない、レーン）を足した（`6145342`）。後の候補（パスと分割・Grid の数える順・Random の `id:`）は計画に入れていない。続けて int3 をなくし（D36、利用者）、配置の引数を形だけにした（D37、筆者。レビュー役に相談済み）（`06ec522`・`f43f671`）。計画 C の Task 0 の 5・6 に入れた。さらに Transform をなくし、Rotate・Scale に Pivot を足した（D38、利用者）。Task 0 の 7。flatten の範囲とラックの Flatten の行を補った（D39、筆者。Task 0 の 8）。
  - **12/05 23 時: 計画 B の Task 9 は完了（`fbe05b3..0509a8a`）。** 固定の値の試験 `tests/dxg5/test_fixed.cpp`（経路の ID・Random・Weighted Random）。3 ビルド、核 5,705 件、台本 9 本、AE 5 本（graph 8 bpc・live・fast_match・macro3・rownames）PASS。最終の絵 `build/test/editor/shots/b_final_nodes.png`・`b_final_rack.png`。全体のレビュー（Opus、範囲 `7db4c32..0509a8a`）を頼んだ。
  - **計画 B は完了。** 全体のレビュー（Opus、`7db4c32..0509a8a`）は With fixes → Important 2 つを直した（`97ea524` ドラッグの書き込みを origin どうしで比べる、`ad4403b` 葉の候補を選び直すと前の重ねを外す。どちらも試験を赤→緑）。3 ビルド・単体・核 5,712 件・台本 9 本・AE 5 本 PASS。判断と後回しの Minor は台帳 `.superpowers/sdd/2026-12-02-types-b/progress.md` の `Final:` の行。`feat/mvp` はマージしない（12/03 の指示）。
  - **12/06: 計画 C を Codex で進める（利用者の指示「Codex Bridge を使って進めてください」）。** 作業場所 `.superpowers/sdd/2026-12-02-rack-c/`（台帳 `progress.md`、決まり `implementer-contract.md`、brief）。Task 0 を 0a（コードの形・int3・q/s）・0b（merge を指す `level:`・`from:`・Transform の削除）・0c（Line・Circle・Align Outward・プリセット・図の例）に分けた。**0a は完了（`09b9a6f`）。0b を Codex `t20261206-012955-81` に送った。** 結果は get_result と共有フォルダーで確かめる。mycodex の週間枠は 87%（12/10 16:46 リセット）。
  - **12/06 1 時: Task 0b の Codex `t20261206-012955-81` は週間枠の上限で中断（変更なし）。再開できるのは 2026-12-10 16:46。** 再開は send_task の `continue_task_id: t20261206-012955-81`（同じ mycodex）。taiyo は未接続。ほかの人へ回すかは利用者が決める。
  - **12/06 4 時: mycodex の週間枠が予定より早く戻った（0%、次のリセットは 12/13）。0b を続きとして `t20261206-043103-82` に送った。**
  - **12/06 5 時: 0b は完了（`69c6022`）。** Claude が確かめた: 核 5,761 件 ALL PASS、src に transform の残りなし、試験は 02 の素通しの規則どおり。Codex の報告: 3 ビルド・台本 9 本 717 件・AE graph 8 bpc・fast_match PASS（報告書 `task-0b-report.md`）。**0c を `t20261206-050753-83`（0b の続き）に送った。**
  - **12/06 5 時半: 0c は実装済み（`40f7803`、核 5,957 件 PASS を Claude も確認）。** 全周の Circle の最初のコピーが真下に来ていた（奇数で上下逆、Polar と食い違い）ので、全周は今どおり真上から・弧だけ中央揃えに直す（筆者の判断、台帳の Ruling）。直しを `t20261206-053235-84` に送った。
  - **12/06 6 時: 0c の直し `t20261206-053235-84` は mycodex の 5 時間枠の上限で中断（再開できるのは 12/06 09:31）。** 直し自体は作業ツリーにある（commit していない: `src/dxg5/dx5_groups.cpp`・`tests/dxg5/test_groups.cpp`・`tests/dxg5/test_nest.cpp`。消さない）。残りは試験の確かめと報告書の「Fix」・commit。
  - **12/06 14 時: Task 0 は完了（0c の直し `09ad0bb`、Codex `t20261206-140252-85`。Claude も核 5,968 件 ALL PASS を確認）。Task 1 を `t20261206-141608-86` に送った（BASE `09ad0bb`）。** Codex の質問 2 つに答えた（v1 の Rotate は local true と比べる・Pivot はコードで数。08 の例を直した `39a3bb8`。台帳の Ruling）→ 続きは `t20261206-141808-87`。
  - **12/06 15 時: Task 1 は完了（`b851ddb`。Claude も核 6,290 件 ALL PASS と差分を確認）。Task 2 の brief（`task-2-brief.md`、D34・int3 なし・D32 を織り込んだ）を書き、`t20261206-151811-88` に送った。** Codex の質問（Set Block の中の新しい名前への代入）に答えた: 今のまま（上流にない名前はローカル、名前付きの属性は `store()`）。03 を直した `d7a4c7c`。続きは `t20261206-151957-89`。
  - **12/06 15 時半: `t20261206-151957-89` は mycodex の 5 時間枠の上限で中断（ファイルの変更なし。再開できるのは 12/06 19:03）。**
  - **12/06 22 時半: Task 2 は完了（`e6fd89c`、Codex `t20261206-215609-90`。Claude も核 6,376 件 ALL PASS と撮影 `c2_set_block*.png` を確認）。Task 3 の brief（`task-3-brief.md`。Layers は候補の merge だけ、`pick` は `from:`、Pick Layer は Task 5）を書き、`t20261206-224140-91` に送った（BASE `e6fd89c`）。**
  - **12/06 23 時: `t20261206-224140-91` は mycodex の 5 時間枠の上限で中断（ソースと試験は未変更。再開できるのは 12/07 00:25）。** Task 4 の brief（`task-4-brief.md`）は書き済み（判断は台帳の Ruling）。
  - **12/06 夜: 利用者の指示で、Task 3 から Claude が自分で実装する（executing-plans、Native。Codex Bridge は使わない）。** `t20261206-224140-91` は続けない（変更なし）。
  - **12/06 23 時台: Task 3 は完了（`b0b8411`）。** 報告 `task-3-report.md`。核 6,194 件 ALL PASS（v1 の試験 4 本は `DISABLED_`）、3 ビルド、台本 9 本 730 件、AE graph 8 bpc・fast_match（0 px）PASS。判断 3 つは台帳（merge・place は `|>` のときだけ鎖＝`layers = merge(…)` の key が `layers`。02 に追記。v1 ラックの Layer 部品は Task 8 まで This Layer だけ）。
  - **12/07 0 時台: Task 4 は完了（`83e0bd2`、Selection の核）。** 報告 `task-4-report.md`。核 6,388 件 ALL PASS、3 ビルド、台本 9 本 730 件。判断 3 つは台帳（Intersect＋Invert は Subtract として読む、Index は 02 の裸の `index`＝階層全体の通し番号、要約の語）。
  - **12/07 1 時台: Task 5 は完了（`5d1c770`、Pick Layer と Set Layer の核）。** 報告 `task-5-report.md`（例で動きを書いた＝予定になかった仕組み 1-1・1-5）。核 6,476 件 ALL PASS、3 ビルド、台本 9 本。助言役の指摘で 3 つ直した: 書き出しで merge・place をいつも 1 つの文に（`01c3cc8`、05 に追記）、`ReadSetLayer` は書く形と同じときだけ読む（`6b59310`）、Weighted Random の重みのずれ（`f29f20d`）。核 6,499 件 ALL PASS。
  - **12/07 3 時台: Task 6 は完了（`9ad812e`、ラックのモデル `RackModel`・`RackGroupBody`）。** 報告 `task-6-report.md`。核 6,549 件 ALL PASS、3 ビルド、台本 9 本。判断は台帳（グラフを Output からたどる、2 か所で読む段は読む側の鎖の一番上に Text、Output 直前のレーンの merge は鎖 1 本の Merge のユニット、Text の text は key）。
  - **12/07 4 時台: Task 7 は完了（`06a0bf0`、ラックの編集の核）。** 報告 `task-7-report.md`。核 6,607 件 ALL PASS（3 回）、3 ビルド、台本 9 本。全体のときだけ落ちる試験が 1 本出た（古いポインタ）→ 直して dev-log に記録。
  - **12/07 5 時台: Task 8 の前に助言役の指摘を直した:** 式の欄の判定を式の読み取りで（`0fa3291`）、ラックの編集の試験に書き出し → 読み直しの確かめ、文字のユニットの文を返す `RackStepCode`（`8da16ee`）。核 6,628 件 ALL PASS。
  - **12/07 2 時台: 利用者の指示で Codex Bridge を使った Subagent-driven に戻した（実装は Codex、見た目と レビューは Opus）。8a を Codex `t20261207-021847-92` に送った（BASE `7508faa`、報告 `task-8-report.md`）。** 結果が来たらタスクのレビュー（Opus）→ 8b（見た目、Opus）。
  - **12/07 3 時台: 8a は完了（`1a8e948..7b1a30a`、レビュー 1 回の直しで clean）。** 核 6,717 件 ALL PASS、台本 10 本（rack2 を足した）。判断: Layers が This Layer だけに戻ると Pick Layer は消える（Task 7 の判断を差し替え、08 に筆者の印で追記）。後回しの Minor は台帳。**8b（見た目）を Opus のサブエージェントに頼んだ（BASE `7b1a30a`）。** 結果が来たらタスクのレビュー（Opus）→ Task 9（Codex）。
  - **12/07 4 時前: Task 8 は完了（`1a8e948..15bfba1`）。** 8b（Opus）: `7d130e7` 描画をユニットの種類ごとに分けた（PNG はバイト一致）、`15bfba1` 値の列が先・表示名・No Output・Flatten の範囲。レビュー Approved。核 6,717 件 ALL PASS、台本 10 本 759 件。撮影 `build/test/editor/shots/c8_after_*.png`。**Claude の 5 時間枠が 95% に達して止めた（リセット 12/07 4:00）。**
  - **次の 1 手: Task 9 を Codex に送る。** brief は `task-brief` で取り出しただけ（`task-9-brief.md`、計画の本文のまま。D28 などに合わせて書き直すかを先に読んで決める）。Task 9 の依頼に足すもの: (1) Merge のラックで足した Set Layer のノードが Output と同じ位置に置かれ、ノード表示で Output が隠れる（8a の不具合。`rack2_test.txt` の回り道も外す）。(2) `RackLabel` が作者の付けたラベルまで Title Case にする（`dx5_rack2.cpp` 1099 行付近、名前の側だけにする）。後回しの Minor は台帳の `Task 8a/8b: minor (deferred)`。
  - **12/07 朝（利用者の「進めてください」で続けた）: Task 9 は完了（`52f47ad..8c11d9e`、注記はノードの Label で運ぶ（05・06 どおり。計画の `Node::note` は作らない）、v1 のラックを削除、`DISABLED_` 0 本）。Task 10 は完了（`8c11d9e..6e5a0dc`、鎖の名前は最後のユニットに付ける、Set Layer の置き場所、AE の場面 F を元に戻した、Set Block の ▸ は `each` の中身の書き方、ラックでは Nodes のヘルプを出さない）。** 核 6,446 件 ALL PASS、台本 10 本 759 件、AE graph 8/16/32・live・fast_match・macro3 PASS。最終の絵 `build/test/editor/shots/c_*.png`。
  - **次の 1 手: 計画 C 全体のレビュー（Opus、範囲 `2db8f2e..6e5a0dc`、差分 `review-2db8f2e..6e5a0dc.diff`）を頼んだ。** 結果が来たら、指摘を 1 回の直し（Codex）→ 範囲を絞った再レビュー → 台帳の `Ruling:` の全部を利用者に報告。`feat/mvp` はマージしない。台帳のフォルダーは消さない。
  - **12/07 8 時台: 全体のレビューは With fixes（Critical 0、Important 5）。** 直しを 1 回分まとめた `final-fix-brief.md` を Codex `t20261207-084113-97` に送った（BASE `576d102`、報告 `final-fix-report.md`）。判断（台帳の `Final: Ruling:`）: Layers の直下は配置だけ（入口で守る）、鎖の名前は最後のユニットの Label だけ（08 を直す）、文に付かない注記とマクロの注記は警告、Selection の Index は 0 から（利用者に報告）。結果が来たら範囲を絞った再レビュー（Opus）→ 利用者に `Ruling:` の全部を報告。
  - **12/07 9 時前: その Codex は mycodex の使用量の上限で中断（再開できるのは 12/07 11:55）。** 直しは commit 済み `372553a`（Codex の報告: 3 ビルド、核 6,598 件、台本 10 本 PASS）。残りは commit 後の差分の確かめと報告書 `final-fix-report.md`。**次の 1 手: 11:55 以降に send_task の `continue_task_id: t20261207-084113-97` で続きを頼む（ほかの人へ回さない）→ 報告が来たら再レビュー（Opus、範囲 `fe10149..HEAD`、re-review-prompt）。** 利用者の回答待ち: Selection の Index を 0 から数える表示のままでよいか。
  - 次の 1 手: Task 8（エディターの表示）。`task-start … 8` は実行済み（BASE `5a86671`）、brief `task-8-brief.md` は書き直し済み。進め方（助言役）: 8a（`RackModel` などへの付け替え・当たり判定・選択と X・ドラッグ・台本の命令・`rack2_test.txt`）を先に 1 つの commit にし、台帳と HANDOFF を更新してから 8b（見た目、撮影の PNG を Read で確かめる。エディターの `shot rack PATH` だけ使う）。値の欄の仕組み（`RackValueOf`・`RackFormulaShown`・`RackSetValueText`・マクロの色・値のドラッグ・右クリック）は使い続ける。v1 の部品の構造は Task 9 で消す。`dx2_editor_win.cpp` は CRLF: Edit か python の `newline=''` で直し、`sed -i` は使わない。commit の前に `git diff --stat` で差分の大きさを確かめる。`rack_test.txt` の v1 の確かめを外すなら `rack2_test.txt` に移し、`implementer-contract.md` と HANDOFF の台本の一覧を同じ commit で直す。8a で Layers の行が足せるようになったら「利用者に試してもらうこと」に足す。その後 Task 9（注記をノードに付ける・v1 のラックを消す。`DISABLED_` の 4 本も消す）、Task 10（まとめの確かめと AE の回帰）、最後にブランチ全体のレビュー（requesting-code-review、いちばん能力の高いモデル）。**注意: `task-start` は brief を計画の本文で上書きする**（task-start の後に brief を書き直す）。
- ブランチ `feat/mvp`（push 済み、`efa66e6` 以降）。計画 D（ノードの操作）は完了（`e75f610..79ed856`）。台帳 `.superpowers/sdd/2026-12-03-node-ops-d/progress.md`（git の対象外）に判断と後回しの指摘。消さない。利用者の回答（12/03 17 時）: `feat/mvp` はマージせず残し、計画 B・C を続ける。
- エディターの台本は 9 本: keys・editor・rack・shot・nodeops、old_graph（`-Graph tests/editor/old_graph.txt`）、vec（`-Graph tests/editor/vec_graph.txt`）、nodeops_reroute（`-Graph tests/editor/nodeops_reroute_graph.txt`）、nodeops_each（`-Graph tests/editor/nodeops_each_graph.txt`）。
- 計画 B の進め方: 台帳 `.superpowers/sdd/2026-12-02-types-b/progress.md` の最後の行から再開する（12/05 夕から executing-plans: brief は executing-plans の `scripts/task-start`、完了は `scripts/task-done`。試験の決まりは `implementer-contract.md` のとおり）。
- **計画 B（`docs/superpowers/plans/2026-12-02-types-b.md`）を実行中。** 台帳 `.superpowers/sdd/2026-12-02-types-b/progress.md`、Codex への決まり `implementer-contract.md`（同じフォルダー）。利用者の要望で Task 1b〜1f を足した（順: 1 → 1b → 1f → 1c → 1d → 1e → 2 …）。Task 1・1b・1f・1c は完了（〜`7ceadf9`）。**Task 1d（Frame の色・範囲選択・Frame に入れる）は実装済み `2db375e`。** `nodeops_test.txt` が 1 回だけ失敗した件は Codex `t20261203-225011-51` が直した（`4a104d6`）。原因: 台本が Windows 側の Shift を拾い、Frame のクリックが選択解除になっていた。Shift の注入で 82 件の失敗を再現し、台本の実行中は台本の入力状態だけを見るように直した。Codex の報告: 3 ビルド成功、核 4,358 件・エディター 9 本 608 件成功、`nodeops_test.txt` 216 件で 20 回連続 PASS。報告書 `.superpowers/sdd/2026-12-02-types-b/task-1d-report.md` の「直し」、dev-log のトラブルの表（85 行目付近）に記録済み。**Claude はまだ get_result と差分を確かめていない。**
  - **12/04 02 時: Task 1d は完了（`7ceadf9..2b495de`、レビュー済み）。** レビューの指摘（F で Frame から出しても確定で入れ直される）を直した: F はその移動の間だけ「確定で Frame に入れる」を切り替える（Blender 4.x と同じ）。
  - **Task 1e（線を空いた所で離すと検索メニュー）は完了（`2b495de..605ad07`、レビュー済み）。** エディターの台本は `link_search_test.txt` を足して 10 本。
  - **Task 2（型 int3・float3）は完了（`605ad07..ec694df`、レビュー済み）。** 判断 2 つを台帳に Ruling として記録した（マクロを数学以外の Bool 入力につなげなくなったのを採る。int3 の演算は後回し）。
  - **Task 3a は完了（`ec694df..f60cd8f`）。** 12/04 の利用者の指示「マイグレーションを勝手に足さない。あるものは全部消す」（記憶 `no-migrations`、`implementer-contract.md`、計画 B・C に反映）で、古い保存の扱いは取りやめた。
  - **Task M（マイグレーションを全部消す）は実装済み `0ebbdb3`**（3,102 行削除、成果物 −598KB、核 4,809・台本 9 本・fast_match RGB 0・graph 8 bpc PASS）。**レビューは Needs fixes（Critical なし）。** 指摘: コードの言語がまだ古い XYZ の名前（`vmath_vec`・`vmath_sep_x` など）を読む。中身と直し方は台帳 `.superpowers/sdd/2026-12-02-types-b/progress.md` の Task M の行。
  - **12/05: Task M は完了（`f60cd8f..f11c416`、再レビュー Approved）。** 残りの Minor 3 つ（graph.h の版の履歴のコメント、sep_x/y/z の展開の試験、旧名の拒否の試験で文言を確かめる）は台帳の Task M の行。Task 3 が終わったら、その Codex の続き（`continue_task_id`）で頼む。「{no current context}」は dev-log の表に足した（`de1fa91`）。
  - **12/05: Task 3・1g・4・5 は完了（〜`7db4c32`、どれもレビュー Approved）。** 経緯は台帳。
  - **12/05 夕: 実行の仕方を変えた（利用者の指示）。Task 6 の直しから、Claude が自分で実装する（superpowers:executing-plans、Native）。Codex・サブエージェントには渡さない。タスクごとのレビューはせず、計画の最後にブランチ全体を 1 回レビューする。** Codex `t20261205-142315-78` は続けない。
  - **Task 6 は完了（`7db4c32..4124621`）。** AE の終了（I-1、Task 6 の前からの不具合）は `bcb8030` で直した: エディターはエフェクトの参照を持たず、使うたびに今のプロジェクトから引き直す（鍵は origin）。台本の実行中はプロジェクトを読めないので待つ。aep から読んだシーケンスデータには新しい origin を振る。Minor は `4124621`（3 は Task 9）。結果と測った事実は `task-6-fix-report.md` の「Claude が直しを仕上げた」と dev-log。`run_dx2_macro3` 12 回で AE の終了 0、PASS 8、残り 4 回は前からの「{no current context}」の警告（AE 自身の idle から出ている。DupliX の関数はスタックにない。記録だけ）。`dev_plugins/DupliX2.aex` は HEAD のビルド（`b822091c…`）。
  - **Task 7（Orbit・DepthChange・深さ 0 の呼び出しの `level:`）は完了（`9258dac..5e2c8fb`）。Task 8（属性 `pick`・`pick` の Set・木の中の解決・`layer` のグループ・`weighted_random` の `rows:`・`keys:`（D24））は完了（`5e2c8fb..fbe05b3`）。** 判断は台帳の `Task 7: Ruling` / `Task 8: Ruling` の行。核 5,700 件・エディターの台本 9 本・`run_dx2_graph -Bpc 8` は PASS。
    - **12/05 17 時台、5 時間枠が 90% に達して止めた（リセット 18:00）。** 次の 1 手: Task 9 を始める。`scripts/task-start … 9` は実行済みで、brief は `.superpowers/sdd/2026-12-02-types-b/task-9-brief.md`、BASE は `fbe05b3`。brief を読むところから。そのあとブランチ全体のレビュー（requesting-code-review の code-reviewer、いちばん能力の高いモデル）→ finishing-a-development-branch。
    - Task 8 は「予定になかった仕組み」（`new-concepts-2026-12-05.md` の 1-1）。最後の報告で、例で動きを見せる（`test_pick.cpp` の場面: `merge(layer(1), layer(2))` を grid に入れて `pick(g, index_table("0 1"))` → コピーが 1 2 1 2。行を並べ替えても `keys:` で各コピーのレイヤーが変わらない）。
    - 1g の残り: Alt を離したとき AE のメニューに入らないかは AE の上での試用で確かめる。
  - エディターの台本は 9 本: keys・editor・rack・shot・nodeops・link_search、vec・nodeops_reroute・nodeops_each（`-Graph`）。`implementer-contract.md` の一覧も直した。
- **設計書の統合（12/04 の依頼）:** 決まりと進め方は `docs/superpowers/specs/2026-12-04-design-merge.md`（利用者が承認）。作業ファイルは `.superpowers/design-merge/`（git の対象外。消さない。README に一覧）。
  - 済み: 台帳 E1〜E8、塊 `blocks.tsv`、置き換えの地図と節の行き先 `routing.md`、質問の貯め場 `questions.md`、分割設計書の下書き **`docs/design/DupliX2/01-types.md`・`02-tree.md`・`03-evaluation.md`・`04-nodes.md`・`05-code.md`・`06-save.md`・`07-ae.md`・`08-rack.md`・`09-node-editor.md`**（まだ照合していない）。覆った決定の候補は `questions.md` の「decisions.md に入れるもの」に貯めている。04 で見つけた食い違い（Morph の ID、Modulator の深さ、Flow など）は `questions.md` に足した。05 の未決にグループの版（実装は版を持たない）。06・07 は実装の形で書いたところがある（保存の文の名前、Canvas、マクロの名前。違いは `questions.md`）。
  - マスター `docs/design/DupliX2.md`（約 110 行）と `docs/design/DupliX2/decisions.md`（D1〜D18）も下書き済み。
  - **4.2 節の 3（在るかの照合）は完了**（直しは `1b31d4b`・`6f1aa46`・`5f1db78`）。無い・食い違い・印の不一致は本文を直すか `questions.md` に回した（照合 ID 付き）。以下は記録: 台帳の行を節の行き先で振り分けた（スクリプトはスクラッチパッドの `route_ledger.py`。手順の行と古い版の利用者以外の行 488 行は除外）。振り分けは `.superpowers/design-merge/check-in/`（01・02・02gg・03〜09・M・D・spread・old）。エージェント 8 本の結果は `check-out/`（01-06-07・02・02gg・03-05・04・08・09・master-spread-old）。判定は 在る／置換／既知／省いた妥当／無い／食い違い と、印の一致（台帳が筆者なのに文書に印なし、など）。
  - 07 と 08 のドラッグは実装（11/30 の決定どおり）に合わせて 07 を直した（`ed3598c`）。
  - **手順 4（矛盾の探索）を実行中:** 用語ごとの出現 `.superpowers/design-merge/terms.md`（スクラッチパッドの `collect_terms.py` で作った）をエージェントに渡し、結果は `.superpowers/design-merge/contradictions.md`。
  - 結果は届いた（矛盾 6・古い名前の残り 1・二重の記述 4・参照の切れ 1・迷うもの 8）。ただしエージェントは本文の前後を確かめていない。特に表の #2（`layer(k)` と `source` の番号が 1 ずれる疑い）と #6（05 の例が書き出さない `s = f(s)` の形）は Claude が本文で確かめる。
  - **利用者の指示（12/04 夜）: 細かく書きすぎ。** 一般論・定番・推測できる細部は書かない（仕様 3.2 節に追記）。照合で足した細部（角度の向き・マクロの既定値・数値の書き方・Sweep の端・Weighted Random の式の細部・グループの深さ 64 など）は消した。手順 5 のレビューの観点に「書く必要のない細部」を入れ、元からある細部も削る。
  - **12/05: 手順 4 は完了（`42b3468`）。** 12 件を本文の前後で確かめて直した（#5 の Rotate の表示名の重なりだけ `questions.md`）。結果は `contradictions.md` の末尾。
  - **12/05: 手順 5 は完了（`8cda8aa`）。** 74 件を仕分けて直した（結果は `review-step5.md` の末尾）。思想の言い直し・利用者の決定とぶつかるもの・式の定義（#12〜#19、#24）は `questions.md` の末尾の節に入れ、本文は変えていない。
  - **12/05: 手順 6（ネット調査）・手順 7 のまとめは完了。** 結果は `research-step6.md`、名前の衝突は `questions.md` へ。マスターの「キー」はキーフレームと書き分けた。
  - **12/05: ask-1 の回答を受けて設計書・decisions（D19〜D25）・計画 B・C に入れた**（〜`ca28945`）。回答の一覧は `.superpowers/design-merge/ask-1-answers.md`、レビュー役の勧めは `reviewer-ask1.md`、名前の調べは `research-names.md`。
    - 問 2: Orbit のまま（12/05、利用者）。
    - **予定になかった新しい仕組み**（`.superpowers/design-merge/new-concepts-2026-12-05.md`）: 1-3（警告）は取りやめ、1-4 は今の実装に戻した。1-1・1-2・1-5・1-6 は利用者が理解しきらないまま承認したので、その枠のまま扱う。作るとき（計画 B の Task 8、計画 C の Task 5）と利用者の試用のときに、この文書を指して例で動きを見せる。
    - 問 22 の訂正: Claude が ask-1 に「Blender の Ctrl+X は写さない」と書いたのは古い Blender の話で誤り。Blender 5 の Ctrl+X は写してから消す（node-ops の表 6 行の利用者の指定どおり）。Ctrl+X・Ctrl+Delete は今のまま、Alt+ドラッグだけ変える（D20）。
    - 実装に回すもの: 回転の演算のノードの表示名 Rotation Math（1g の後）。Orbit は名前を変えない。
    - 次: 手順 8 の残り（natural-japanese で添削 → 台帳の行と用語の出現の数を確かめる）→ 手順 9（元の文書を消し、参照を直す）。
  - 残り（Claude が自分で）: #24 式の中の裸の名前付きの属性（`ix`）を読み取ったときのノード。実装を見て 05 に書く。
  - commit は `git commit -m … -- <パス>` で範囲を限る（Codex が同じ作業ツリーで `src`・`tests` を直しているため）。
  - 書き方の決まり（仕様の 3.2 節）: 本文は今の決まりだけ（取り消し線・経緯・日付を書かない）、1 つの決まりは 1 か所、筆者の判断に印、マイグレーションの記述は入れない。
- **設計の変更（利用者の決定、12/03 夜）:** G → G は深さで 3 種類（Generator ＋1・Set 0・Flatten −1）。配置の Rotation は Set の `orbit`、Pick と Reassign は `pick` の Set、Each はゾーンをやめてグループ（表示名 Set Block）。v5 20.6 節とラック v2 の 3・5 節。文脈なしのレビューを 2 回通した（〜`b78f4e6`、`0b3d80d`）。計画 B の Task 7・8 と計画 C はこれに合わせて書き直し済み（`f072799`・`ac7fb09`・`0b3d80d`）。計画 C は 10 タスク（2 が Each のグループ化）。
  - **Merge のラック（利用者の判断をレビュー役に任せ、勧め B を採用。`47d039d`）:** Merge の後ろにユニットを置ける（v1 にあったものを v2 に戻す）。新しいユニット Set Layer（`set_source`、レイヤーを順番に・ランダムに割り当てる）。計画 C の Task 6〜8 に入っている。
  - 絵が変わる所（未リリースなので可）: 古い Turn は配置のすぐ後ろの Orbit に移る。count 2 以上の空のレイヤーの行だけの Layers は何も描かない。
  - 利用者に伝えること: スカラーの線は Vector の欄に 1 本でつながるようになった（Task 1f）。その線も「線の上に置くと挟み込む」の対象（避けるときは Alt）。名前の判断: Each の表示名 Set Block、`pick` の Set の表示名 Set Pick（計画 C で使う。気に入らなければ変える）。
- **触らないもの:** `spike/Macro3Probe/`（Task 1 の AE 実験。git の対象外のまま、commit しない）。

### 次の手（この順）

1. 利用者に試用してもらう（下の「利用者に伝えること」と、ラックの Layers の行・Merge のレーン・Selection の番号）。`rulings-ja.md` の確認。
   - 保留の「レーンの中にユニットを足す・替える」を作るかは利用者に聞く（作るなら小さな計画を書いて Subagent-driven、実装は Codex Bridge、見た目とレビューは Opus）。
2. 設計書の統合の残り: 手順 8 の残り（natural-japanese で添削 → 台帳の行と用語の出現の数）→ 手順 9（元の文書を消し、参照を直す）。#24（式の中の裸の名前付きの属性）を 05 に書く。
3. 計画に入っていない残り: Rotation Math の表示名、後の候補（パスと分割・Grid の数える順・Random の `id:`）、計画 B の Task M の Minor 3 つ、ラックから Set Block を足す。

### 利用者に伝えること・試してもらうこと

- Task 2 で、Expression の出力の順が変わったとき、要素の線（X / Y / Z）も正しい出力に付け替えるようになった。不具合の直しだが、該当する古いグラフでは結果が変わる。
- 次の操作は、AE の中では自動で確かめられない。利用者の試用の結果をまだ聞いていない。
  - G・Shift+A・Ctrl+C / Ctrl+V・Shift+D・Ctrl+Z。
  - AE のショートカットが反応してしまわないか。Alt を離したときに AE のメニューに入ってしまわないか。
- 新しいノードを線の上に落とすと、その線に挟み込まれるようになった（Alt を押しながらだと挟まない）。
- エディターを開いたままプロジェクトを閉じる・別のプロジェクトを開くと AE が落ちる不具合を直した（Task 6 の前からあった）。今はエディターが閉じる。
- 確かめていないこと: 同じレイヤーで DupliX のエフェクトを複製すると、元と複製が同じ origin を持つかもしれない。そのときエディターがどちらに書くかは、重ねた順で決まる（台帳の Ruling）。

### 気を付けること

- **アダプターの絵:** 手元の `docs/design/img/` にだけある。`.git/info/exclude` で除外している。commit しないこと。ファイル名も、どの文書にも書かないこと。
- **12/03 の履歴の書き換えで、12/02 夜以降の commit の番号が変わった。** 古い番号は、過去の節（`docs/handoff-history.md`）や `.superpowers/` の古い台帳に残っている。
- **Codex が使用量の上限で止まったら:** `send_task` の `continue_task_id` に同じタスクを渡して続ける。作業ツリーの commit していない変更は消さない。
- **利用枠の見張り:** 週間枠は「見ない」（利用者の指示）。5 時間枠は 90% で止める。
- **上限で止まるとき（利用者の指示、12/04）:** Claude・Codex どちらの上限でも、再開の予約（CronCreate）は立てない。この冒頭と台帳に止めた所を書き、commit・push して、`/clear` してよい状態で終える。
- **調べ残し:** `run_dx2_fast_match` が AE の警告「{no current context}」で止まることがある。dev-log `docs/experiments/2026-11-30-dev-log.md` の 6 節のトラブルの表にある。

## 読むもの

- **設計書:**
  - `docs/design/複製プラグイン設計案_v5.md`（設計書 v5。DupliX 2 の土台。コードのコメントの「design v5 N」はこの節番号）。G → G の案は同じフォルダーの `_v5_GG案.md` とそのレビュー
  - `docs/superpowers/specs/2026-12-02-rack-v2-design.md`（ラック v2。v5 の上に足した決定）
  - `docs/superpowers/specs/2026-12-02-node-ops-design.md`（ノードの操作。計画 D の元）
- **計画:** `docs/superpowers/plans/` の計画 B・C・D。
- **台帳:**
  - `.superpowers/sdd/2026-12-03-node-ops-d/` に、計画 D の台帳・要件・報告・レビューの差分がある。
  - Codex への共通の決まりは、同じフォルダーの `implementer-contract.md`。
- **試験の決まり:** 計画 D の Global Constraints（ビルド 3 つ、`dxg5_test`、エディターの台本）。AE の試験は `docs/ae-test-harness.md`。
- **トラブルの記録:** `docs/experiments/2026-11-30-dev-log.md`。
- **過去の引き継ぎの節:** `docs/handoff-history.md`。
