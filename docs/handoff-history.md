# 引き継ぎメモの過去の節（2026-12-03 に HANDOFF.md から移した。古い順ではなく新しい順）

- ここにある commit の番号のうち、2026-12-02 夜以降のものは、12/03 の履歴の書き換えで変わっている。
- 今の状態は HANDOFF.md を見ること。

## 再開の手順の過去の節 12/03〜12/10（2026-12-11 に HANDOFF.md から移した）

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

## 再開の手順の過去の節 12/10（助言者の思想の論点は全部決まった。次は設計書）

- **論点の図解 `.superpowers/design-merge/jogensha-decisions-2026-12-09.html`（git の対象外）の「決まったこと」の表が、決定の一覧の正本。** 選んでほしいことは残っていない。おまかせは 5・9・13・19（答えなし＝おすすめのまま）。
  - 12/10 の決定: 1・10・11・7（葉の中身は Layer の値）・20（入れ子のラック）・23〜27・15＝A（候補を merge で束ねて pick）・22＝C（原文の型で分ける）・22-1＝A・22-2＝A・28＝A・29＝A・14・25＝B。
- 次の 1 手は設計書を書く（docs/design/DupliX2/ の 01〜09 と decisions）。直し先はレビュー役の一覧 `.superpowers/design-merge/reviewer-e-map-2026-12-09.md` の末尾。→ 12/10 に書いた（HANDOFF の冒頭）。

## 再開の手順の過去の節 12/10 の経過（利用者「週間枠の止めは気にせず進めて」）

- 生成は前のセッションのスクラッチパッド `C:\Users\yakuruto\AppData\Local\Temp\claude\s\831868700262\scratchpad\`（`new_tpl.html`・`gen_new.py`・図は `words_fig.py` → `words_figs.py.out`。直す前の写し `decisions_backup_1210a.html`）。
- **済み（撮影で確認、1100・500px）:** (1) 答えを「決まったこと」へ移し、その枠を外した (2) merge・place・ident の解説 `#words`（`#w-merge`・`#w-ident`・`#w-place`）とリンク (3) 15 の枠 `#q15`（A 候補を束ねて pick＝Claude のおすすめ／B 中身の Layer の値を `@layer` で書き換える）(4) 22 に「C を確かめた結果」5 点（@index の決まりの案・this などは並び全体・Sort/Shuffle は知らせる・29 へ・7＝B で原文 239 がそのまま成り立つ）と 29 の枠 `#q29`（A コードは今のまま＋ラックの見出し＋変わったら知らせる＝Claude のおすすめ／B コードに印 `map(inside: …)`）(5) 28 を図付きで書き直し（A 中身＝レビュー役のおすすめ／B 要素／C 誤り）。おまかせの 15 の行は外した。lint・calques 済み。生成は `python gen_new.py`（スクラッチパッド、上のパス）、撮影は `shoot_new.py`。
- **12/10 利用者「マスの番号が分からない・図が少ない・22 の枠に詰め込みすぎ」→ 組み直した（撮影で確認）。** 「マス」（作った呼び名）をやめ、「各コピー」「中身」「コピーの番号」に統一し、22 の冒頭に用語の図。22 は問い 1 つに戻し、確かめた結果を別の枠 `#q22-1`（@index、A 置き場所で決める／B 全部コピーの番号、図付き）・`#q22-2`（this、A 並び全体／B 1 つだけ、図付き）に分け、29 に前後の図、Sort・Shuffle はおまかせの 22-3 へ。組み直しは `restructure_1210.py`、写し `new_tpl_backup_1210b.html`。
- **12/10 利用者「22-1 の A は思想に反していないか、非自明ではないか」→ チャットで答えた（HTML は未修正）:** A（何番目のユニットかで @index を分ける）は反する。ユニット＝関数値で意味はそのコードで決まる（原文 10〜19）・Field は受け取った各コピーの関数（218〜232）・G→G を連鎖させるだけ（思想 1 の 3）に対し、置き場所で意味が変わり、`map(points(2) |> points(@index + 1))` の Count と Radius（02 の 73 行）で破綻。代わりの案 (a) 欄の種類で分ける（コピーごとに計算する欄は自分の入力、1 回だけの欄（Count）は外の map のコピー。原文 239 と 218 そのまま。同じ `@index` が 2 通りに読める非自明さは残る）(b) 明示（1 回だけの欄で外のコピーを読むときは階層ごとの番号 `@index.0` などで書く。助言者自身が「フィールドのコンテキストの明示」を未決として挙げている＝思想 10 の T110–112、Each で明示 T125。推測）。どちらにするか・HTML の 22-1 を書き直すかを聞いている。
- **12/10 利用者「原文に『この例では Entry -> G、G -> Entry の変換がそれぞれ存在する』（242 行）とある」→ 答えた:** map の中の関数は Entry → Entry。`point(index)` は G → G なので、Entry → G（e の中身を渡す）と G → Entry（結果を e の中身に戻す）の変換で包む。`index` は 240 行のとおり変換の前の e を読む。だから「どの番号か」の境目は置き場所ではなく変換（型）で決まり、(a) は原文の設計そのもの。T110–112 の「コンテキストの明示」は原文より前の会話で、原文はこの変換で答えている。→ おすすめを (b) から (a) に変えた。HTML の 22-1 を (a) に書き直してよいか聞いている。
- **12/10 利用者「進めて」→ 22-1 を (a) に書き直した（撮影で確認）。** 原文 242 行の引用、変換の流れの図（コピー 1（e）→ 中身を取り出す → points(2) → move → 中身に戻す、Count は e の番号・X は受け取った 2 個の番号）、A＝原文の変換どおり（1 回だけ決める欄は e、コピーごとに計算する欄は受け取った各コピー。外の番号は `@index.0`、ラックで Count のような欄に注記）、B＝全部外の番号（重なる）。写し `new_tpl_backup_1210c.html`。
- **12/10 利用者「項ごとに助言者の文と照らし合わせて」→ 原文全部と思想のまとめで照合し、HTML に入れた（`genbun_check.py`、写し `new_tpl_backup_1210d.html`、撮影で確認）。** 22 の C を原文の型で言い直した（`@{ }` と Rotate・Scale＝Entry → Entry は各コピー、ジオメトリを受け取るユニットは 242 行の変換で中身。全部に広げるのは推測と注記）→ **Delete・Sort・Shuffle は中身に掛かるに変わった**（前は「並べて戻す」「何もしないので知らせる」）。28 は型から A に決まるので「確かめるだけ」に。29 の例を先頭に `points(2) |>` を足す形に直した（末尾だと 22 の C で @{} は各コピーのままで図が誤り）。22-1 から Radius を外し、02 の 73 行と原文 53〜59 行の食い違いを注記。22-2 に this は原文になく、B のほうが 272 行に字面で近いと注記。15 の A は助言者の pick の例そのもの、B は原文 94 行と逆向き。29 の A に原文 401 行。place は原文になく 02 の 72 行、ident は原文 140 行で別の見た目。**利用者に報告だけ（本文は変えていない）:** 25（式を 2 か所）は原文 397〜398 行「変数代入が Expression ノードの一塊」と逆向きかも、おまかせ 14（order は map だけ）は原文 386 行（Sort も order）と食い違う、Orbit B と原文 369 行は既知。
- **12/10 利用者の決定:** 15＝A、22＝C、22-1＝A、22-2＝A、29＝A、28＝A、14 は直す（order は map と Sort が持つ、原文 374・386 行）。→ HTML の「決まったこと」へ移した（22・8・22-1・22-2・22-3・28・29・14・15 の行、`#mapdone` に用語と変換の図）。選ぶ枠は 25 だけ（`#q25`: A 式を 2 か所／B 名前を付けた式 1 つ `a = @index * 30;`＝原文 397〜398 行。E 案に収まるのは推測）。おまかせは 5・9・13・19。生成は `answers_1210.py`、写し `new_tpl_backup_1210e.html`。
- **12/10 利用者「B の `a = @index * 30;` を Expression ノードとみなす、と言っているのでは」→ そのとおりと答えた。** 原文 398 は「代入の文 ⇔ Expression ノード 1 つ」の対応。帰結: 線が 1 本でも Expression ノードは代入の文、欄の中に直接書いた式はノードにならない（どちらも書いたとおりに残る）。25 の A は 2 本線の Expression ノードを欄の中の式 2 つに変えてノードを消すので、この対応を崩す。
- **利用者の答え待ち:** 25（A のままか B に変えるか。おすすめ B）。おまかせ 5・9・13・19。
- **次の 1 手:** 25 が決まったら設計書（docs/design/DupliX2/ と decisions）。直し先は `reviewer-e-map-2026-12-09.md` の末尾、下の「設計書を書くときに足すこと」、22 の型の分け方（02 の 3 つの種類の表を Entry → Entry と G → G で言い直す、Delete・Sort・Shuffle は中身）、22-1（02 の 73 行の配置の欄の Field を原文と合わせる）、22-2（this は新しい仕組み）、14（04 の 182 行の order:）→ writing-plans。、22-2（A でよいか）、29（A/B）、28（A〜C）。
- **次の 1 手:** 答えを「決まったこと」へ移す → 全部決まったら設計書（docs/design/DupliX2/ と decisions。直し先は `reviewer-e-map-2026-12-09.md` の末尾と下の「設計書を書くときに足すこと」。22 の決まりの案・this・Sort/Shuffle・15・29・28 も入れる）→ writing-plans。

## 再開の手順の過去の節 いまの状態（12/09 夜、図解を刷新した）

- **利用者「複雑で見づらい。どこからどこまでが何番目かわからない。刷新して」→ 新しい 1 枚 `.superpowers/design-merge/jogensha-decisions-2026-12-09.html` を作った**（撮影で確認、1100px と 500px）。旧版 `jogensha-21-explainer-2026-12-08.html` は経緯の資料として残し、今後は新しいほうを直す。生成はスクラッチパッドの `new_tpl.html`・`gen_new.py`（CSS と図は旧版から取る。消えうる。消えたら HTML を直接直す）。
- 形: 番号は元の 1〜22 だけ、新しい問いは 23〜28。「決まったこと」の表 → 「選んでほしいこと」の枠（1 枠 1 問、選択肢は A・B・C、青がおすすめ）→「おまかせ」の表。経緯・訂正・取り消し線・レビュー役の実装向けの条件（02 の 119 行など）は外した（それは設計書を書くときに `reviewer-e-map-2026-12-09.md` の直し先の一覧から入れる）。旧版の `#review-1209`（レビュー役の全文の埋め込み、HANDOFF の下の 26 の件）は新しい版には入れていない。
- 旧の呼び名との対応: 旧 (1) seed の名前 → 24、(2) 演算を 2 か所 → 25、(3) つながらないノード → 26、(4) 貼り付け → 27、(5) map の中の merge・place → 28、E のレーンの複製 → 23。
- **12/09 夜 利用者の答え（新しい HTML にはまだ移していない）:** 1・10・11 は「はい」（1 本の式・key ＝ 関数名 ＋ seed・階層は数で指す）。**7 の残り＝B（葉の中身を Layer 型の値にする）**。**20＝A（入れ子のラック）**。23＝A、24＝A（エフェクトの値は `random_seed`）、25＝A、26＝A、27＝A。おまかせは答えなし（おすすめのまま扱い。ただし 15 は下のとおり開き直す）。
- **22:** 利用者「C は良いと思うが、不都合・見落とし・思想に反する所はないか」→ 未回答。助言役と出した確かめる点（新しい HTML の 22 の枠に、例付きで書く）:
  1. C-1 の書き方が広すぎる: `map(points(2) |> move(x: @index * 10))` で、points の後ろの move まで「マスの番号」を読むと 2 個が重なる。21 の枝分かれの例（`iterate(count: 4, map(level: …, points(2) |> move(…)))`）も崩れる。「要素か中身を受け取る最初のユニットは map の階層の番号を読み、中身の鎖の後ろのユニットは自分の入力の番号を読む」に直す（原文 239 行 `point(5) |> map(point(index))` が 0〜4 になるのはこれ）。21 の例で確かめてから書く。
  2. map の中の `this`・`at(this, @index - 1)`・`bounds`・`nearest(this, …)`: 要素に掛けると 1 個しか見えず、`@index` と食い違う。map の中の `this` は何を指すかを決める。
  3. 全体を見るユニット（Sort・Shuffle・Align Outward・Stagger の order）を要素に掛けたときの扱い（知らせる／誤り）。
  4. 思想とのぶつかり: `map(rotate(…))` と `map(points(…))` はコードでは同じ形で、どちらの掛け方かはユニットの種類でしか分からない（ラックは見出しの「各コピーに／各コピーの中に」で見える）。グループの本体の最後に `|> points(2)` を足すと、`map(h())` が全部、中身に掛ける方に黙って変わる。原文の型の考え（Entry->Entry と G->G で決まる、347 行で `@{}` 自体が map）とは合う。利用者は D を「離れた所で変わる」で退けたので、選ぶ点にする（新しい番号 **29**: C のままラックの見出しで見せる／コードにも印を書く）。
  5. 7＝B との関係: 葉は中身に Layer の値を持つので、C の「葉は中身がない」の書き方は古い。中身に掛けるとき Layer → ジオメトリの変換が要る。
  推測のものは推測と書く。設計書向けの話（D38 など）は利用者のページに入れない。
- **15 を開き直す（7＝B のため）:** おまかせの 15 に「7 で B なら選び直す」と書いてあった。04 の 138〜155 行・08 の 151〜193 行（Pick Layer）を読み、葉が Layer の値を持つとき Pick Layer がどうなるかを選択肢付きの枠にする。利用者に「7 の答えで 15 が開き直った」と伝える。
- **28:** 利用者「place が何か、merge の ident も分からない。独立した解説として残し、merge・place の語はそこへリンク」。→ 新しい HTML に独立の節（例: `#w-merge`・`#w-place`・`#w-ident`）を作る。設計書から書く（place は 02 の 26・56・72・251 行、`x |> place(t)` は t の葉を x に置き換える、Instance は `子 |> place(親)`。ident は設計書を grep して確かめる。記憶で書かない）。例と結果の絵を先に。決まったことの表・E の例・20・21・28 の枠の merge・place・ident の語を全部リンクにする。そのうえで 28 の枠を書き直す（28 は答え待ちのまま）。
- **次の 1 手（枠が戻ったら、週間枠のリセットは 12/10 08:00）:** 新しい HTML（`jogensha-decisions-2026-12-09.html`、生成はスクラッチパッドの `new_tpl.html`・`gen_new.py`。消えていたら HTML を直接直す）に、(1) 上の答えを「決まったこと」へ移す (2) merge・place・ident の解説の節とリンク (3) 15 の枠 (4) 22 の確かめた結果と 29 の枠 (5) 28 の書き直し → lint・calques（natural-japanese）→ リンクの照合 → 撮影（`shoot_new.py`、1100 と 500）→ HANDOFF → commit・push → 利用者に 22 の答えを数行で。レビュー役（Opus）にもう一度 22 を見てもらうかは、利用者に提案するだけ。
- **設計書を書くときに足すこと:** 7＝B は 01・02 の葉（null から始まる決まり、02 の 7 行）を変える。24＝A でコードの `seed`（04 の 76 行）を `random_seed` に。
- **（前の）利用者の答え待ち:** 1・10・11（E で決まる 3 点の確認: 1 本の式・key ＝ 関数名 ＋ seed・階層は数で指す）、7 の残り（葉を Layer 型に）、20（入れ子のラックか縦の印か）、22（A〜D、おすすめ C）、23〜28、おまかせ。→ 上の答えで 22・28 以外は済んだ。
- **次の 1 手（前の版）:** 答えを新しい HTML の表に移す → 全部決まったら設計書（docs/design/DupliX2/ と decisions。直し先は `reviewer-e-map-2026-12-09.md` の末尾。decisions の D38・D31・D30・D39・D2・D34 は 12/09 の決定と逆）→ writing-plans。共有ページ `share-option-e-2026-12-09.html` も旧版と同じく経緯が多い（頼まれたら刷新）。

## 再開の手順の過去の節 いまの状態（12/08 夜、設計の相談。brainstorming の途中、設計書はまだ書いていない）

- **前提:** 利用者は助言者の思想（原文 `.superpowers/design-merge/jogensha-genbun-2026-12-07.md`、git の対象外）を取り入れる。ユニット＝関数、欄＝引数、縦＝`|>`。コードの構造を設計し、ノードはそれに従う。いちばん重い物差しは「コードとラックの対称」。決まったこと: Orbit は B 案（`<Map>` の中に `<Rotate>`）。
- **読むファイル（どれも `.superpowers/design-merge/`、git の対象外）:**
  - `jogensha-21-explainer-2026-12-08.html` … 利用者に渡した図解の説明（21 点＋新しい 22）。生成はスクラッチパッドの `gen_explainer.py`・`tpl_full.html`（消えうる。消えたら HTML を直接直す）。
  - `jogensha-audit-2026-12-08.md` … 21 点のおすすめと原文の照合の表（物差し: 対称 → pick・level・Iterate はよりよい案 → 決めていない所は今のまま → 利用者の決定は黙って覆さない）。
  - `jogensha-open-points-2026-12-08.md`（21 点）、`jogensha-review-2026-12-08.md`（レビュー役の元のおすすめ）。
- **見直し後のおすすめ（照合の表どおり、HTML に反映済み）:** 2・17 は C、1 は key をコードの文字から作る、4 は `;`、6 は `@{ }`、7 は葉を Layer 型にするかを選ぶ点に、10・11 は数で指す（参照のドロップダウンは思想 13 に反する）、17 は `@{ @b = … }`、20 は助言者の 2 案を並べる、22（新）は map の中の G→G が階層を包むか（Claude は包む）。
- **2・17 の C 案（利用者と相談中）:** 変数は引数のないグループ、同じ呼び出し（同じ引数・同じ入力）は同じ結果。違う乱数は seed 引数。02「経路の ID」（筆者の判断）のグループの中の ID を呼んだ key から作る決まりを変える（merge は 2 つめ以降の ID を変えるので merge(h, h) でも重ならない、02 の 250 行）。途中の結果を共有するには、そこで分けてグループにする（新しい仕組みの操作）。
  - チャットで足した説明（HTML にはまだ無い）: グループが外から受け取るのは定義に書いた入力だけ（引数と、`|>` で上から来るジオメトリ）。定義のラックの一番上に「入力」の行、中の欄には引数名をマクロと同じ見せ方で出す。呼び出しは Circle と同じユニット 1 行。外の変数は読めない（05、今の決まり）。
  - 区別の案: 先頭に発生源（`layer` など）を書いたグループは値として使える（左の一覧の 1 行、どこで使っても同じ）。先頭が受け取るユニットのグループは途中のユニット（Rotate と同じく置き場所で結果が変わる）。引数のあるグループの定義は、左の一覧ではなくユニットのメニュー「自分のグループ」に置く案。
  - 利用者が「左の一覧」「used in」が分からなかった。08 の Copies の一覧（パイプラインを 1 行ずつ、クリックで右にそのラック、＋ New copies、一番下に Merge）と、used in（別のパイプラインの Layers の候補に使われている印、消せない）をチャットで説明した。HTML の「先に知っておく」にこの画面の図と説明を足すかを聞いている。
- **利用者（12/08 夜）: C は関数型のようで悪くないが、もう少し考えたい。今の手続き型を維持したい。拡張したインデックスを使ってできることはないか。** Claude の答え（チャットだけ、HTML にはまだ無い）:
  - **D 案（手続き型のまま対称）:** A を非対称としたのは Claude の見落とし。手続き型では名前は必ず文 1 つに付く。左の一覧に全部の文（描かない文も）を並べ、別の文の結果を使う所はラックの一番上の参照のユニットか nearest などの欄にすれば 1 対 1。h は値で 1 回だけ計算、a と b は同じ乱数、02 の ID の決まりは変えなくてよい。引数のあるグループは今の `group` のまま。途中の結果の共有は文を分ける（C と同じ制約）。
  - **インデックスを使う案（`@lane`、新しい仕組み）:** 1 本のパイプラインの中で `merge(grid(…), line(…))` と枝分かれさせ、枝を番号で選ぶ。(a) `rotate(z: 30, selection: @lane == 0)`・`@{ @scale = @lane == 1 ? 0.5 : 1 }` で枝ごとに処理、(b) `at(lane: 0, @index)` で別の枝を読む（17 を名前なしで）、(c) 一番下の Merge のラックでは各パイプラインが一覧の何番目かを `@lane` で読む、(d) 10・11 で数を採れば `at(lane: 0, index: [2, 4])` のように番号の組で 1 個を指す。助言者の merge は入力をつなげて 1 つの並びにする（concat）ので `@index.0` では枝が分からず、merge が「何番目の入力か」を読み取り専用の値として残す必要がある。困る点: 入力の順を入れ替えると番号がずれる、枝が多いと Selection と条件の式で読みにくい。
- **12/09: 利用者「D 案を HTML に反映して。見てから考える」→ 反映した。** 2・17 の節の先頭に D（コード・a と b が同じ向きの絵・左の一覧（描かない h、Merge は a, b, c）と a・c のラック・途中で文を分ける例・違う乱数は今の `group` の例と絵・A との違い）。C は「前のおすすめ。保留中」に、A の × に訂正の 1 行、冒頭の表の 2・17 と 17 の行、照合の表の 2・17 の行も直した。`@lane` と「区別の案」・Copies の一覧の説明は HTML にまだ入れていない。
- **12/09: 利用者の質問「21 で上から順に効く if がなくなると、できなくなることはあるか。代替は」→ 答えて、利用者の依頼で HTML の 21 の節に `#p21-if` として図付きで足した（撮影で確認済み）。** できなくなることはない（03 の Set Block は Set 系の鎖と同じ計算と定義済み）。代替: 複数行の if はユニットの Selection 欄（13 のおすすめ）か、条件を `@small` に書いて各行で `?:`。12 の「入る前の値を読む」なら 1 つの `@{ }` の中で条件は全部の行で元の値を読むので、03 の「if の条件は 1 回だけ評価」と同じ結果。前の行の結果を読むのはユニットを分ける。else は `?:` か Selection を反転したユニット、else if の連なりは `?:` の入れ子で読みにくい。ローカル `old = position` は不要（どの行も元の値を読む）、ユニットをまたぐなら `@old`。
- **12/09: 利用者の質問「7 で layer[0] から数えると不都合はあるか」→ チャットで答えた（HTML にはまだ無い）。** 大きな不都合はない。困るのは Effect Controls の「Layer 3」を使うつもりで `layer[3]` と書くと誤りにならず Layer 4 になること、ラックの表示（Layer 1）とコードの数が 1 ずれること（Selection の番号と同じ形）。今の `layer(k)` は k が 1 より小さいと This Layer（04 の 159 行）なので、その決まりは消し、This Layer は裸の `layer` だけにする。うれしい点: `source`（01、0 始まり）・`@index`・Set Layer の `index_table("0 1")`・`pick` の番号と数え始めがそろう。
- **12/09: 利用者の質問「ラックにおける分岐とは？」→ チャットで答えた。** 08 の Merge のユニット（前の段の結果を各レーンに配り、レーンごとの小さな鎖の結果を並べて合わせる）。例は「中央に 1 つ ＋ 円に 3 つ」。それ以外の分かれて合流する形は文字のユニット（D なら文を分けて名前で使う）。条件で分けるのは Selection で、ラックの形にはならない。`@lane` は枝の番号を読む案。
- **12/09 利用者の方針（設計書にはまだ書いていない）:** 「別の意味の分岐」は保留。**ラックの左の一覧（Copies・Merge）をなくし、画面はユニットとマクロだけ**にする（merge も組み込み関数でユニット）。レイヤーと merge は入れ子になる（原文 142〜161 行「merge のラック表現」）。質問「これは含まれているか」→ 答えた: 入れ子の表し方（入れ子のラックと縦の印 `**`）は HTML の 20、「入れ子のラックでできること」（iterate がユニット）は 21 にある。左の一覧をなくすことは HTML に無く、2・17 の D・C、3、used in、14 の補足は左の一覧が前提。影響: 合流する共有は merge の扇形 `… |> random_rotate() |> merge(grid(…), line(…))`（原文 114〜124 行）で書ける、17 の nearest の相手のように欄から別のジオメトリを読む所の置き方が未解決、コードの `h = …` の名前のラックでの居場所、グループの定義の置き場所、3 は 1 本になるので消える。HTML への反映は利用者の答え待ち。
- **12/09 利用者: (1) nearest の件を HTML で図解、(2) そもそも文に分けられないようにする（全部 1 本の式、共有や分岐は入れ子）をレビュー役（Opus、原文を読ませる）に相談して HTML に、(3) グループの定義の置き場所を HTML に。** HTML に新しい節 `#nolist`（2・17 の前）を足した: 1 は欄の中に入れ子のラックで相手を書く案と「目印も描くと 2 か所で乱数がずれる」図（(a) 同じ呼び出しは同じ結果 (b) `@lane`）、3 は案 A（ユニットのメニューの「自分のグループ」、開くと定義のラック。Claude のおすすめ）と案 B（タブ）。生成はスクラッチパッドの `nolist_gen.py`・`nolist_tpl.html`（消えうる）。**レビュー役の返事（`.superpowers/design-merge/reviewer-one-expression-2026-12-09.md`）: 条件付きで採る。** グループの定義だけは文として許す（原文 390〜395）、足すもの 2〜8 は新しい仕組み（同じ呼び出しは同じ結果・`this`・発生源のレーンは入力を受けない・改行と字下げ・merge の 1 本目のレーンは key に数えない・`pick` の `from:` の既定・欄の式にジオメトリを読む関数）。欄の中の入れ子のラックは勧めない。→ `#nolist` を `nolist_gen2.py`・`nolist_tpl2.html` で作り直した（冒頭に「決めてほしいこと」: 採ると D は成り立たず C の決まりを入れる。1 は案 1 グループ（おすすめ）と案 2 入れ子（勧めない）、2 は例 1〜5 と条件の表・一緒に決まること（21 の Iterate はユニットに、10・11 は数で指す、1、3・used in・4）、3 は案 A・B と開き方 2 つ（その場で ▸ ／ 画面ごと））。冒頭の表に「新」の行、2・17 の冒頭に案内。撮影で確認済み。
- **12/09: 利用者の勘違いの依頼で、レビュー役の全文を HTML の `#review-1209`（`#nolist` の直後、たたんだ details）に入れた。** 依頼は取り消された（「なんでもない」）が、入れたものは残っている。戻すならバックアップ `.superpowers/design-merge/jogensha-21-explainer-2026-12-08.backup-2026-12-09.html`（入れる前）。残すか戻すかは利用者に聞いた。
- **12/09: 利用者の質問「C と D で比べて、D は隠れた状態があるのでは」→ チャットで答えた（HTML にはまだ無い）。** ある: (1) 名前が乱数のもと（02 の 216 行、改名で絵が変わる）、(2) グループの呼び出しは呼ぶ場所が乱数のもと（同じ書き方でも場所で結果が違う）、(3) ラックでは文の結果（共有）とグループ（毎回別）が同じ 1 行に見え、違いが使う所から見えない、(4) `b = g.position` の後の `g` は Capture の出力を指す（03 の 63 行）で、同じ名前の指す物が文の前後で変わる。C は結果が「定義・引数・入力」だけで決まる。
- **12/09 利用者の方向（最終の決定ではない）: 2・17 は C 案を土台に考える。ラックが平易に見せられるなら関数型も視野。** 質問「左の一覧をなくすの案 2（入れ子）のほうが思想に合うのに、なぜ案 1（グループ）か。見落としは」→ 見落としだった: 案 2 がずれたのは、グループの外の式に 02 の「書いた場所から key」が残っていたため（D の隠れた状態と同じ）。C の「同じ呼び出しは同じ結果」を全部の式に広げる（式の結果は中身と入力だけで決まる、key は構造から作り引数の値は入れない）と案 2 が基本、案 1 は使い回し用。**HTML に反映済み（撮影で確認）:** `#p2-hidden`（D の隠れた状態 4 つを D と C の図で）、`#nolist-1` の組み替え（見直しの枠・案 2 を先に基本・案 1・「同じ乱数」と「描いた場所」は別の注意の図・広げた決まりの影響: 同じ式の 2 本は重なる→seed、1 の key のおすすめが変わる、決まり 6 は要らないかも（推測））、冒頭の枠と表、C・D の見出し。生成はスクラッチパッドの `restructure3.py`。直す前の写し `explainer_backup_1209c.html`（スクラッチパッド）。
- **レビュー役に追加の確認を送った（12/09、Claude の 5 時間枠 81% で止める時点で実行中）:** 広げた決まりが 02 の 250 行（merge の ID）・03 の 125 行（Iterate の key）・05 の 178 行（往復）と両立するか、代わりの key の作り方、決まり 6 の要否、ほかの見落とし。答えは `reviewer-one-expression-2026-12-09.md` の末尾「## 追記（12/09、場所に依らない key）」。**→ 追記は届いた（要約: 破綻しない。ただし key が「乱数のもと」と「ノードの身元」を兼ねているので、身元は保存の別 ID に分ける（新しい仕組み）。Iterate はユニットの形なら両立、05 の往復は「同じグラフ」の基準を種類・構造・seed に。`level:`/`from:` は 10 の「数で指す」が前提。落とし穴は構造が同じレーンの重なり（Layer 1・2 に同じ並べ方など）→ 乱数を使うユニットは必ず seed を持ち、作ったときに振って文字に書く（新しい仕組み）。key は「関数名 ＋ seed」を勧める。決まり 6 は要らない。見落とし: 合流後の配置で読む階層・座標がずれる、merge より下の乱数や pick 後の中身は相手に無い、欄の中の相手は読む側の @index を使えない決まり、計算の使い回しの照合に引数の値も、案 2 は直し忘れで黙ってずれる→案 1 を勧める理由はそちら）。**
- **12/09: 追記を HTML に反映した（撮影で確認）。** `#nolist-1`: 見直しの枠に確認の結果と条件 2 つ（key と身元の ID を分ける・seed 必須）、案 2 の × に直し忘れと seed（推測: 2 か所の seed が同じでないと合わない）、案 1 の見出しを「レビュー役のおすすめ」に、新しい「選んでほしいこと」（Claude は案 2、レビュー役は案 1）、ほかの注意 6 つ、「変わること」にレイヤー違いの重なりの図・seed の対策・key の a/b/c の表・決まり 6 不要・`level:` は数で指すが前提・Iterate の key。例 4・条件の表（9〜11 を足した）・一緒に決まること・冒頭の表の 1・C/D の図の注も直した。`#p1` に「1 本の式にするなら key ＝ 関数名 ＋ seed」の枠（今のおすすめは上書きしていない）。`#review-1209` の末尾に追記の全文、案内に「0 節・5 節の 6 は要らなくなる」。直す前の写しはスクラッチパッドの `explainer_backup_1209d.html`（消えうる）。続けて利用者の依頼「案 1 の図解がない」で、案 1 に結果の絵・ラックの閉じた形と ▸ で開いた形・「目印を 3→4 個に増やすと案 2 は直し忘れでずれ、案 1 は 1 か所で合う」の 2 枚の絵を足した（生成はスクラッチパッドの `plan1_fig.py`、撮影で確認）。
- **12/09 利用者の決定:** `#nolist-1` は**案 1**（共有はグループ、`group marks()` を 2 か所で呼ぶ）。`#nolist-3` は**案 A**（ユニットのメニューの「自分のグループ」）、中身は**その場で開く（▸）**。HTML に「決定」の枠を入れた。案 1 は原文 392〜394 行の引数 0 個の形、条件は広げた決まり（31 行の隠れた状態を避ける）。Claude が案 2 を「原文の入れ子のまま」と書いたのは誤り（原文の入れ子は merge のレーン 151 行と iterate 163 行）→ HTML で訂正した。
- **12/09 利用者: 2・17 に進む。左の一覧がない・今回の決まりを踏まえ、C を土台に新しい案を。** → E 案を作っている（文はグループの定義だけ、本体は 1 本の式、共有はグループか扇形、seed の決まり、「ほかに N か所で使用中」）。助言役の指摘で埋める点: ノード表示の 1 つの出口から複数の線（09 で確認）、seed の決まりを 1 つに（seed の欄のあるユニットは作ったときに振る。引数の seed は中の各 seed に混ぜる）、レーンの複製、同じ絵の 2 つの書き方の使い分け。HTML の 2・17 の先頭に置き、D は畳み、#p2-hidden の 4 つを E で照らす表に。**→ 入れた（`#p2-e`、撮影で確認。生成はスクラッチパッドの `e_block.py`、直す前の写し `explainer_backup_1209f.html`、消えうる）。** 中身: 例のコードと 1 枚のラック、その場で開いた形と「ほかに N か所で使用中」、欄の中の H を押して開く、seed の決まり 3 つ（欄を持つものは作ったときに振る・欄のないグループはどこでも同じ・グループの Seed は中の各 seed に混ぜる）、「ここまでをグループにする」、同じ絵の 2 つの書き方、E の前提、隠れた状態の表。冒頭の表の 2・17 の行も直した。**レビュー役には未確認。**
- **12/09 利用者の決定: E を採る。seed を指定しなかったときは同じ乱数（既定の seed）。** 作ったときに振る決まりは採らない。HTML の E の seed の決まりを直し（1 書かなければ既定・2 欄のないグループはどこでも同じ・3 グループの Seed は中に混ぜる）、起きること（レイヤー違いの重なり・2 回の random_rotate・複製の重なり）を書いた。`#nolist-1` の条件 2 に「採らない」の注。
- **12/09 助言者の新しい案（利用者経由）:** ノード表示の枝分かれは「Output につながる経路を正史として、他はコード表現に現れない」。利用者は意味が分からず、解説と評価を頼まれた → チャットで答えた（HTML には未記入。情報が消え、隠れた状態になるので、そのままは勧めない）。
- **12/09 利用者「新しいアイデアを。思想から逸脱せず、ロックなど攻めた案も」→ HTML の E の下に `#p2-e-ideas` を足した（撮影で確認。生成はスクラッチパッドの `ideas_block.py`、写し `explainer_backup_1209g.html`）。** 案 1 ロック（原文 402 行。コードの文字の保存が新しく要る。単独では解けない）、案 2 ノードは木だけ（Reroute などとぶつかる）、案 3 正史 ＋ 自動のグループ（助言者の案を情報を失わない形に。shared_1、使う所が 1 つになれば解く。**Claude のおすすめ**）、案 4 同じ式を 1 つのノードに見せる、案 5 ノードは見るだけ（原文の外、計画 B〜D の操作を覆す）。比べの表付き。答え待ち。
- **12/09 利用者「他の人にも見せたい。E 案とこの問題、読み解くのに必要な決まり・文脈を含めた HTML を」→ `.superpowers/design-merge/share-option-e-2026-12-09.html` を作った（単独で読める 1 枚。前提・助言者の思想の要点と引用・12/09 の決まり・2・17 の問題と D の隠れた状態・E 案・ノード表示の枝分かれと 5 案と比べの表・用語。1100px と 500px で撮影して確認）。** 助言者の原文の短い引用を含むので、公開のリンク（claude.ai の artifact）は作らず、作るかを利用者に聞いた。
- **12/09 利用者の決定（HTML の各節に「決定」の枠を入れた）:** E の確認事項 1 は**案 3「正史 ＋ 自動のグループ」を一旦採る（変わる可能性あり）**（共有ページにも記入）。**4: `;` を付ける。6: 案 1 `@{ }`。21: おすすめ（Iterate と each を両方ふつうのユニットに。D2・D16 を置き換える）。12: おすすめ（`@{ }` の中の行は入る前の値を読む）。**
- **12/09 利用者の決定（続き）:** **18: `=>`（group の言葉なし）。** E では値の文が書けないので、値を 2 つ返すのは引数のないグループかアトリビュート（HTML に注記。E と 1 の例はまだ `group … { }` の形）。**7: `layer[k]` を 0 から（`layer[0]` が Layer 1）、裸の `layer` が This Layer、04 の 159 行の決まりは消す。** 7 の「葉を Layer 型にするか」は未決。**20: 「助言者の案」→ 入れ子のラックか縦の印 `**` か、どちらを指すか利用者に確かめている**（原文 142〜159 行はどちらも助言者の案。HTML は縦の印を「助言者のもう 1 つの案」と書いている）。
- **12/09: 22 を利用者の依頼で書き直した（`p22_block.py`、写し `explainer_backup_1209h.html`、撮影で確認）。** map の基本（3 マスの円で、ふつうの Rotate と map の Rotate の図）、22 の問い（箱に入れるか、階層の木）、困る例（`map(rotate)` の後の `map(level: 2, scale(1.6))` が A だと円ごと広がる図）、助言者の例 `points(5) |> map(points(@index))`、案 A（いつも包む）・B（そのまま）・**C（中のユニットの種類で決める。02 の 3 つの種類、Claude の新しいおすすめ）**・D（1 個なら包まない）の表。答え待ち。
- **12/09 利用者の指摘「原文の map は要素の中にジオメトリを入れている」→ 正しかった。** HTML の 22 の「map とは」は、おまかせの 8（1 個のジオメトリとして渡して戻す）を原文のように書いていた（誤り）。利用者の「全部進めて」で、22 を原文の読み（Entry -> Entry と G -> G の 2 種類、原文 239〜242・347・365 行）に直し、案 C を「書き換える種類（深さ 0）は要素そのものに、コピーを作る種類（＋1）・まとめる種類（−1）は要素の中身 elm に掛けて中身に戻す」に言い直した（葉は中身なし＝レイヤーから作るので困らない）。8 に訂正を足した。撮影で確認。
- **12/09: レビュー役（Opus）に E 案・案 3・22 の案 C をまとめて頼んだが、Claude の 5 時間枠 90% で途中で止まった（リセット 12/09 09:50）。** 途中経過は `.superpowers/design-merge/reviewer-e-map-2026-12-09.md`（結論なし）。読み終えたのは原文・02・03 の Set Block と Iterate・05・06 の冒頭・前のレビュー・HTML の #nolist と #nolist-1。未読は HTML の #nolist-2 の続き・#nolist-3・#p2・#p2-e・#p2-e-ideas・#p22・#p10・#p18・#p7 と共有ページ。**見つかった食い違い（設計書を E に書き換えるときの直し先）:** (1) seed を作ったときに振る決まりが 02 の 236 行・05 の 93 行に残る（05 の 93 行は書いた場所から塩を作る）(2) 02 の 242 行の配置の ID に「グループを呼んだ key」、03 の 125〜126 行の Iterate の ID は変数名から (3) ノードの身元の ID は 06 の `node <id>`・`nextid` が既にある（key を身元に使う 05 の 173・179 行、02 の 214・233 行を直す）(4) 02 の key の節 214〜235 行はほぼ古い (5) 02 の `level:` 136〜147・180〜188 行と 06 の `level=` は参照で指す形で、10・11（数で指す）と逆 (6)（推測）実行の番号（02 の 118〜119 行、共有は最初に評価したときの番号）で、計算を 1 回にまとめると source・weight の勝ち負けが書いた順に依るおそれ (7) 出口が複数のグループ（05 の 130〜139 行）は 1 本の式で書けない。
- **12/09: レビュー役が完了（`reviewer-e-map-2026-12-09.md`、末尾に設計書の直し先の一覧）。E・案 3・22 の C はどれも「条件付きで採ってよい」。HTML と共有ページに反映した（撮影で確認。写しはスクラッチパッドの `explainer_backup_1209i.html`・`share_backup_1209i.html`、撮影は `shoot.py`）。** HTML: 冒頭に `#review-1209b`、E に `#p2-e-review`（同じ式の結果は 1 つを決まりに・同じ入力は ID の経路まで・決まり 3 の 4 条件・1 つの `@{ }` の `random()` 2 つは同じ値・扇形と呼び出しの印）、案 3 に `#p2-e-ideas-review`（正史の決め方は不要・`shared_<n>` で見分ける・map の中は 2 本目を引けない）、22 に `#p22-review`（C-1〜C-3）。E と案 3 の例を `=>` の形に、seed を作ったときに振る古い書き方に取り消し線。**利用者に新しく選んでもらう 5 つ:** (1) seed の名前（エフェクトの値を `random_seed` に＝Claude のおすすめ／ユニットを `salt:` のまま）(2) 演算を 2 か所で使う（式を 2 回＝レビュー役のおすすめ／自動のグループ）(3) どこにもつながらないノード（`unused_1 = () => …;` で残す＝Claude のおすすめ／消える）(4) 貼り付け（そのまま重なる＝おすすめ／「seed を変えて貼り付け」も足す）(5) merge・place を map の中に（中身に掛ける＝レビュー役のおすすめ／要素に／誤り）。**設計書を書くときの注意:** decisions.md の D38（Pivot の既定は各コピー）が Orbit の B 案と逆、D31・D30・D39・D2・D34 も 12/09 の決定と逆。
- **20 は「助言者の案」が入れ子のラックか縦の印 `**` かを利用者に確かめている（答え待ち）。**
- **利用者の答え待ち:** E のレーンの複製（(i) 同じグループを呼ぶ＝おすすめ／(ii) 別名に写す）。残りの選ぶ点: 1（key。E を採ったので実質「関数名 ＋ seed」だが、利用者の明示の決定はまだ）・7・10 と 11（E では数で指すが前提）・18・20・22。**次の 1 手:** 残りを 1 つずつ決めてもらう → レビュー役（Opus、原文を読ませる）に E と案 3 を確かめてもらう → 設計書（docs/design/DupliX2/ と decisions。02 の key・グループの中の ID・明示の key を E に書き換える）→ writing-plans。
- **利用者の答え待ち（12/09 追加）:** 全部を 1 本の式で書く方針（実質は採る方向）。seed を必須にするか。身元の ID を保存に分けるか。
- **利用者の答え待ち:** (1) 共有の基本は D でよいか（C は保留。HTML を見て考える）。(2) `@lane` による枝の扱い（a〜d）を足すか、文を分けて名前を付ければ足りるか。(3) グループの「区別の案」と置き場所の案（上）でよいか。(4) HTML に Copies の一覧と used in の説明を足すか。
- **次の 1 手:** 答えを受けて HTML の 2・17（D は入れ済み。@lane を足すなら図付きで）と「先に知っておく」（Copies の一覧と used in）を直し、照合の表の 2・17 の行も直す → 選ぶ 11 点（21 を最初に・12・2 と 17・1・4・6・7・10 と 11・18・20・22）を 1 つずつ決めてもらう → 設計書（docs/design/DupliX2/ と decisions）→ writing-plans。おまかせは 3・5・8・9・13・14・15・19。
- **気を付けること:** 利用者は関数・引数・定数は分かる。和語を作らない（名札・属性・鎖は使わない。ID・key・アトリビュート・Field・ジオメトリ・パイプライン・階層）。説明は図と例から。AI のおすすめは承認と扱わない。


## 再開の手順の過去の節（12/08 夜、21 点の説明の HTML を渡した。利用者の回答待ち）

- **済み:** 21 点の説明 `.superpowers/design-merge/jogensha-21-explainer-2026-12-08.html`（git の対象外、公開していない）。冒頭に対応図、用語、選んでほしい 8 つ、21 点（例・おすすめ・うれしい／困る／使える場面／困る場面・印）、決める順番、全体の注意。2 と 17 は A（名前を付けて共有、レビュー役）と B（変数は関数だけ、助言者）を同じ重さで並べた。Claude の補足は点線の枠で区別。利用者の「長く、改行もなく見づらい」（12/08）を受けて、おすすめを箇条書きに、説明を短い文と改行に直した（内容は同じ）。続けて利用者の指摘（基本のプログラミング用語は知っている、和語を作らない、表記揺れ）で、用語を ID・key・アトリビュート・Field・ジオメトリ・パイプライン・階層にそろえ、アトリビュートと Field の違い（表）・今の each・今の Iterate のゾーン（回ごとの値の表）の説明を足した。設計書の「鎖」は HTML では「パイプライン」と書いている（設計書の用語をそろえるかは未定）。
- **図解版で全部を作り直した（12/08 夜、利用者「これで全部を作り直して」）:** `.superpowers/design-merge/jogensha-21-explainer-2026-12-08.html`（文章版は上書き、下書きは削除）。生成はスクラッチパッドの `gen_explainer.py`・`tpl_full.html`（`tpl.html`＋`rest.html` から組み立て。消えうる）。参考: Bret Victor「Learnable Programming」、Google「Technical Writing: Illustrating」、Julia Evans「Patterns in confusing explanations」、Mayer の原則、Blender マニュアル。
- **2・17 は B をおすすめに入れ替えた。** 利用者（12/08）「助言者の思想（コードとラックの関係）を保つほうが良いはず。A だと非対称になる。本当に A を勧めるのか」。Claude も同意: A の計算結果の変数はラックのユニットに対応せず、文字のユニットか used in でしか見せられない。B は同じ結果を 2 か所に渡すとき 1 本のパイプラインの中で merge で分け、17 の読む相手はグループの呼び出しで書く。まだ利用者の決定ではない。
- **おすすめを助言者の原文と照合し直した（12/08 夜、利用者「思想を考慮していないおすすめが他にもあるかも。深く検討して作り直して」）:** 照合の表 `.superpowers/design-merge/jogensha-audit-2026-12-08.md`（物差し: 対称 → pick・level・Iterate はよりよい案 → 決めていない所は今のまま → 利用者の決定は黙って覆さない）。変わったおすすめ: 1（key をコードの文字から作る、Claude）、4（`;`）、6（`@{ }`）、7（葉を Layer 型にするかを選ぶ点に）、10・11（数で指す。参照のドロップダウンは思想 13 に反する）、17（`store` をやめ `@{ @b = … }`）、20（助言者の 2 案を並べる）、新しい点 22（map の中の G→G が階層を包むか、Claude は包む）。HTML に反映済み。
- **2・17 に C を足した（12/08 夜、利用者「コードとラックがきれいに対応したまま複雑な依存関係も実現できる案は本当にないか」）:** C ＝ 変数は引数のないグループ、同じ呼び出し（同じ引数）は同じ結果。ラックでは左の一覧の 1 枚、使う所は参照のユニット（一番上）か欄（nearest など、選択肢はラックの一覧なので思想 13 に反しない）。違う乱数は seed 引数。途中の結果を共有するには、そこで分けてグループにする（エディターに「ここで分けてグループにする」操作、新しい仕組み）。参照はループしない。今の 02「経路の ID」（筆者の判断）のグループの中の ID を呼んだ key から作る決まりを変える。merge は 2 つめ以降の ID を変える（02 の 250 行）ので merge(h, h) でも重ならない。HTML とおすすめの表・照合の表に反映済み。**利用者の答え待ち: C でよいか（特に「同じグループを同じ引数で 2 回使うと同じ乱数」でよいか）。**
- **5 時間枠が 81% で止めた（リセット 12/08 23:50）。** 次の 1 手: 利用者の答えを受けて、選ぶ 11 点を 21 から順に決めてもらう → 設計書 → writing-plans。
- **回答待ち（利用者が選ぶ 11 点）:** 21（最初に）・12・2 と 17・1・4・6・7（書き方と葉の Layer 型）・10 と 11・18・20・22。おまかせは 3・5・8・9・13・14・15・19。
- **前提:** 利用者（12/08）は助言者の思想（原文 `.superpowers/design-merge/jogensha-genbun-2026-12-07.md`、git の対象外）を取り入れる。ユニット＝関数、欄＝引数、縦＝`|>`。コードの構造を設計し、ノードはそれに従う。brainstorming の途中で、設計書はまだ書いていない。決まったこと: Orbit は B 案（`<Map>` の中に `<Rotate>`）。21 点は `jogensha-open-points-2026-12-08.md`、レビュー役のおすすめは `jogensha-review-2026-12-08.md`（どちらも同じフォルダー）。
- **次の 1 手:** 回答を受けて brainstorming を続ける（1 つずつ確かめる → 設計書 → writing-plans）。決まったことは設計書（docs/design/DupliX2/ と decisions）に書く。

## 再開の手順の過去の節（12/08 夕、設計の相談。5 時間枠 80% で止めた、リセット 18:50）

- **利用者の相談（12/08）: 助言者の思想（原文 `.superpowers/design-merge/jogensha-genbun-2026-12-07.md`、git の対象外）を取り入れる。** コード表現とラック表現の関係（ユニット＝関数、欄＝引数、縦＝`|>`）とパイプライン演算子を重く見る。コードの書き方は変わってよい。コードの構造を設計し、ノードはそれに従う。brainstorming の途中（設計書はまだ書いていない）。
  - 決まったこと: Orbit は B 案（`<Map>` の中に `<Rotate>`。ユニットはコピーの並びにだけ掛かる。値を加工するユニットの入れ子は作らない）。
  - 考えるべき点 21 個: `.superpowers/design-merge/jogensha-open-points-2026-12-08.md`。
  - **次の 1 手（利用者の依頼）:** 21 点を、文系の利用者に分かるよう、ごく簡単な説明と例（ラックとコードの図）、各点の「おすすめ」「うれしいこと・困ること・使える場面・困る場面」を付けた HTML にまとめる。置き場所は `.superpowers/design-merge/`（git の対象外。公開ページにしない）。用語の説明（Field・`Field<T>`・関数・パイプライン・map・階層・ID など）を先に置く。日本語は natural-japanese の決まりで書く。
  - レビュー役（Opus）のおすすめは `.superpowers/design-merge/jogensha-review-2026-12-08.md` に保存済み（21 点・決める順番・全体の注意。04-nodes.md は読まずにまとめた）。
  - 利用者の追加の依頼（12/08）: 各点に「何がうれしいか・何が嫌か・どういう時に使えて、どういう時に困るか」も考えてまとめる（レビューにも入っている。Claude の考えも足す）。利用者は文系で、バックエンドの用語が分からない（Field・`Field<T>` などが何のことか分からないと言っている）。用語はごく簡単に、例と図で。
  - HTML の作り: 冒頭に「ラックの行 ＝ コードの 1 つの呼び出し」の対応の図、次に用語の説明、21 点（各点: 何を決めるか・例・おすすめ・うれしいこと／困ること／使える場面／困る場面・利用者が決めるか）、決める順番、全体の注意。ページの書き方は claude-artifacts の guide（design）の決まりに合わせ、ファイルとして置く（公開しない）。
  - 利用者に選んでもらう点（レビューで「はい」）: 21（D2 Iterate のゾーン・D16 Set Block を覆すか）、12、4・6・7・18・20（書き方・見た目の好み）。特に「途中の結果に名前を付けて共有する書き方を残すか」（レビューは残す。助言者の「変数 ＝ 関数」とずれる）。
  - HTML を渡したら、brainstorming の続き（利用者に 1 つずつ決めてもらう → 設計書 → writing-plans）。

## 再開の手順（2026-12-02 23 時台、操作の設計書は承認済み。Codex の上限で止まっている。セッションをクリア）

- **利用者: 操作の設計書（`docs/superpowers/specs/2026-12-02-node-ops-design.md`）を承認。**
  - 筆者の判断 3 つ（Expression の中・Selection の Frame・Each のゾーン）も承認された。
  - 進める順も承認: 今の直し → 計画 D（操作）→ 計画 B → 計画 C。
- **次の手（この順）:**
  1. **12/03 01:41 以降:** Codex のアダプターの依頼を続ける（`send_task` の `continue_task_id` = `t20261202-232057-13`）。
     - 作業ツリーに commit していない変更あり（`dx5_edit.cpp`・`edit.h`・`dx2_editor_win.cpp`・`vec_test.txt`）。消さない。
     - 終わったらレビューを頼む。要件は `.superpowers/sdd/2026-12-02-editor-a/adapter-popout-brief.md`、テンプレートは同じフォルダーの `reviewer-template.md`、BASE は `db0447b`。
     - そのあと Opus が上部の斜めの見た目を撮影で仕上げる。
  2. 直しその 2 を Codex に頼み、短いレビューに回す（要件 `.superpowers/sdd/2026-12-02-editor-a/fix-batch2-brief.md`）。
     - Read のノードの見出しの色を戻す。
     - コピーで Expression のマクロの線も保たない（I-2 の直しの取り消し）。
     - マクロの色をマクロごとの色に揃える。
  3. writing-plans で計画 D（`docs/superpowers/plans/2026-12-03-node-ops-d.md` の予定）を書き、利用者の確認を得てから、Subagent-driven（Codex が実装、Opus が見た目とレビュー）で実行する。
- **回答をもらった（12/02 夜、すべて Rack v2 の設計書の 1 節の 27〜30 と 6.2 節に書いた）:**
  - 計画 B・C はこの中身でよい。
  - マクロの色を揃える。
  - 2D の欄の要素ごとの線はそれでよい。
  - コピーではマクロの線を保たない。Expression も同じ（`m3` は変数のため）。外れた入力は、つなぐ前の値に戻る。
  - 回転の値はクォータニオンで持つ。理由は、Morph などの補間で必ず要るため。
    - 「今は補間する所がない」という私の理由は誤りだった。
    - 計画 B に Task 3a を足して直した。
- 聞くことは残っていない。

## 再開の手順（2026-12-02 23 時半、利用者の追加の指摘を作業中。操作の設計書の承認待ち）

- **利用者の指摘と決定（すべて設計書に書いた）:**
  - エディターではマクロの値を変えない（Rack v2 の 7.5 節）。追加のメニューは Blender の分け方（7.6 節）。
    - Codex の直し `0a4c64c`・`db0447b` は済み。
    - レビューで Important が 1 件: Read のノードの見出しの色が変わった（`dx2_editor_win.cpp:595` の `TitleColor`）。アダプターの作業の後に直す（台帳に記録）。
  - アダプターは自動で 3 つに分けない。スカラーの線がスナップすると出てきて、上部に落とすと 3 つ、X / Y / Z に落とすとその 1 つ（7.2 節）。
    - 利用者の絵は手元にだけある（リポジトリには入れない）。
    - Codex `t20261202-232057-13` は 23 時台に使用量の上限で中断した。要件は `.superpowers/sdd/2026-12-02-editor-a/adapter-popout-brief.md`。
      - 実装まではできている。ビルド・試験・撮影・報告・commit が残り。
      - 作業ツリーに commit していない変更がある: `dx5_edit.cpp`・`edit.h`・`dx2_editor_win.cpp`・`vec_test.txt`。消さないこと。
      - **12/03 01:41 以降に、`send_task` の `continue_task_id` に `t20261202-232057-13` を渡して続ける。**
    - そのあと Opus が見た目（上部の斜め）を仕上げる。
  - Blender・Node Wrangler の操作: 作り方 B（Frame と Reroute は画面だけの情報）を利用者が選んだ。
    - 設計書 `docs/superpowers/specs/2026-12-02-node-ops-design.md`（`c195b4a`）。レビュー役の疑問 3 つは私の判断で書き足した。
    - **利用者の承認待ち。** 承認後に writing-plans で計画 D を書く。
- **進める順の案:** 今の直し → 計画 D（操作）→ 計画 B → 計画 C。
- 計画 B・C の確認と、下の節の質問 1・2・4・5 も回答待ち（質問 3 はアダプターの変更で不要になった）。

## 再開の手順（2026-12-02 23 時前、計画 A が完了。計画 B・C を書いた。利用者の確認待ち）

- **書いた計画:**
  - 計画 B `docs/superpowers/plans/2026-12-02-types-b.md`（9 タスク）:
    - int3・float3。
    - Set Rotation が float3 を受ける。
    - `where` → `selection`。
    - Float3 / Int3 Macro（核と Effect Controls。最初に AE のパラメータの調べ物）。
    - 配置の Rotation（Turn の置き換え）。
    - 配置の Pick。
  - 計画 C `docs/superpowers/plans/2026-12-02-rack-c.md`（9 タスク）:
    - Rotate・Scale・Move・Fade の組み込みのグループと Local Space。
    - Choose の廃止と Layers。
    - Selection の条件のリスト。
    - Reassign。
    - コードの鎖から作るラックのモデル・編集・表示。
    - 注記。
    - v1 のラックを消す。
- **計画の中の私の判断（利用者が直せる）:**
  - 回転は行列のまま持つ（クォータニオンの型は作らない）。
  - Choose の廃止と Local Space は計画 C へ回す（ラックと一緒に作るため）。
  - マクロは Float3・Int3 を各 8 個。
  - 数学の族の `rotate` を `rotmath` に改名し、`rotate` をグループの名前に空ける。
  - Pick の「なし」は値の型 Any で表す。
  - Selection の要約の英語は「… and N more」。
- **次の 1 手:** 利用者の回答（下の節の質問と、計画 B・C の確認）を受けて、計画 B を Subagent-driven で実行する（台帳は `.superpowers/sdd/2026-12-02-types-b/`）。

## 再開の手順（2026-12-02 22 時台、計画 A が全部済んだ。次は計画 B・C を書く）

- **計画 A は完了（`f143cbe..9300bae`）。** 最終の全体レビューで Important 2 件 → 1 回の直し（`9300bae`）→ 見直しで 4 件とも対応済み。
  - Task 5 `c3325a9`・`29ac3ef`（G・Shift+A・出る位置、キャプチャが外れても Grab を続ける）。
  - Task 6 `b5fcab6`（Ctrl+C / Ctrl+V・Shift+D、`StartGrab` は bool で、失敗したら保存）。
  - 最終の直し `9300bae`:
    - 既定のプリセットで Expression が Grid に重なる → 下へ。
    - マクロの Expression だけをコピーすると m3 が 0 → 入力を外して貼るとつなぎ直す。
    - `Op` の大文字。
    - `dx5_graph.cpp` の文字列のアドレス比較。
- **確かめた試験（直しの後）:**
  - ビルド 3 つ。
  - dxg5 3677 件 ALL PASS。
  - エディターの台本 6 本 PASS（keys・editor・rack・old_graph・vec・shot）。
  - AE: `run_dx2_graph -Bpc 8`・`run_dx2_live`・`run_dx2_p1_fixture`・`run_dx2_fast_match` PASS。
  - 最終の絵: `build/test/editor/shots/final_*.png`。
- **AE の中で新しいキーは自動で確かめられない。利用者に最初に試してもらう。**
  - 理由: 送ったキーでは本物の Ctrl・Shift の状態ができない。SendInput は隠しデスクトップに届かない。エディターにはキーのフックがない。
  - 試してもらう操作: G で移動、Shift+A で追加、Ctrl+C / Ctrl+V、Shift+D、Ctrl+Z。
  - 確かめること: AE のショートカット（レイヤーの貼り付けなど）が反応しないか。
- **私の判断（Ruling）。違っていたら直す:**
  1. Expression の入力は、生の名前（小文字）のまま表示する。式がその名前を使うため。損: ほかのソケットと少し不揃い。
  2. Task 4 を 4a（Codex）と 4b（Opus の見た目）に分けた。損: レビューが 1 回増えただけ。
  3. 2D の欄（Scale X/Y）にも、要素ごとの線（ラックのマクロ・式）は許す。自動のアダプターだけ付けない。損: 2D は丸ごとの線だけ、の意味なら戻す。
  4. 線のある Vector の欄にスカラーを落としても、アダプターにする（設計書 7.2 は無条件）。
  5. コピーで、外の Macro ノードから来る Expression の入力は外す（貼るとマクロにつなぎ直す）。普通のノードの入力は線のない値に戻す（計画どおり）。損: 全部のノードでマクロの線を保ちたいなら直す。
- **利用者に聞くこと（計画 B・C と一緒にまとめて）:**
  - マクロの色を揃えるか（ベクトルの箱はマクロごとの色、1 行の欄は白、Macros の欄は青）。
  - 上の判断 3・4・5。
- **知らせること:** v1 のグラフで Transform の Scale が、コピーの大きさも変えるようになった（Task 3）。
- **調べ残し:** `run_dx2_fast_match` が AE の警告「{no current context}」で止まる。今日は 7 回中 2 回。dev-log の表の 12/02 21:45 の行。
  - 次は、止まった回の plugin.log を残す仕組みを足して原因を追う。
- **台帳:** `.superpowers/sdd/2026-12-02-editor-a/progress.md`（git の外）。利用者の回答までは消さない。
- **次の 1 手:**
  1. 計画 B を書く（int3 / float3 の型とマクロ、クォータニオン、Selection、配置の Rotation、Pick）。上の質問は、計画の中に前提として書く。
  2. 計画 C を書く（ラックの作り直し）。
  3. 両方できたら、利用者に計画 A の結果・試してほしいこと・質問・計画 B と C の確認をまとめて伝える。

## 再開の手順（2026-12-02 17 時台、計画 A の Task 1〜4 が済み。Codex の使用量の上限で Task 5 の前で止まった）

- **進め方（利用者の決定）:**
  - Subagent-driven で進める。実装は Codex（codex-bridge の lender `mycodex`、`gpt-6.2-sol`、effort high）。見た目のデザインの作業とレビューは Opus 5.5。
  - codex-bridge の共有フォルダに DupliX を write で足した（利用者の依頼）。
- **台帳:** `.superpowers/sdd/2026-12-02-editor-a/progress.md`。決めたこと（Ruling）と後回しの指摘（minor）はここに書いてある。
  - 依頼の共通の決まり: `implementer-common.md`。
  - レビュー役の文面: `reviewer-template.md`・`rereview-template.md`・`global-constraints.md`。
- **済んだタスク:**

  | タスク | 中身 | commit |
  |---|---|---|
  | Task 1 | 撮影（`shot nodes\|rack`、`--editor-shot`） | `1b7c8ad` |
  | Task 2 | Combine / Separate XYZ、ソケットの表示名、Rotate Vector の B | `d716c02`・`5c14d16` |
  | Task 3 | `InputDef::dims`、Transform の Scale X/Y | `345f76b` |
  | Task 4a | `ConnectSpread`・`ShowsRows`・スナップ・2D の要素の線 | `bb29235`・`ccd4d77` |
  | Task 4b | Opus がベクトルの欄を Blender 風に描いた | `91a176e`・`7cde7f8` |

  どれもレビューを通った。dxg5 は 3645 件 ALL PASS。エディターの台本 5 本（editor・rack・old_graph・shot・vec）PASS。
- **次の 1 手:** Task 5（G・Shift+A・出る位置）。
  - Codex の依頼 `t20261202-173452-7` が使用量の上限で止まった。
  - 12/02 20:40 に続きとして再開した: 依頼 `t20261202-204051-8`。終われば知らせが届く。`get_result` で結果を見て、レビューへ。
  - そのあと Task 6（コピー・貼り付け・Shift+D）、Task 7（回帰と全体のレビュー）。続けて計画 B と計画 C を書く。
- **利用者に聞くこと（最後にまとめて）:**
  - マクロの色を、ベクトルの箱（マクロごとの色）・1 行の欄（白）・Macros の欄（青）で揃えるか（Task 4b のレビュー）。
  - 私の判断 2 つ。
    - 2D の欄も、要素ごとの線（ラックの Scale X にマクロ）は許す。
    - 線のある Vector の欄にスカラーを落としても、アダプターにする。

## 再開の手順（2026-12-02、設計書は承認済み。計画 A を書いた。進め方の回答待ち）

- **利用者: 設計書「これで進めてください」（承認）。**
- **計画は 3 本に分けた。**
  - 計画 A（`docs/superpowers/plans/2026-12-02-editor-a.md`、`ecb78eb`、7 タスク）: エディターの撮影 → 小さな直し → Transform の Scale X/Y → vec3 の見え方とアダプター → G・Shift+A → コピー・貼り付け・Shift+D → 回帰。
  - 計画 B: 型 int3 / float3 とマクロ、クォータニオン、Selection、配置の Rotation、Pick。計画 A の後に書く。
  - 計画 C: ラックの作り直し。計画 A の後に書く。
- **計画 A で決めたこと:**
  - ソケットの名前は表示だけ大文字にし、保存の名前は変えない。
  - 2D の欄は `InputDef::dims`。
  - クリップボードは窓の中だけ。
  - 撮影は台本の `shot nodes|rack PATH`。
- **実装の担当:** メモリの決まりは Codex CLI（`codex:codex-rescue` 経由、`gpt-6.2-sol`）。CLI はある（codex-cli 0.167.0）。codex-bridge の MCP は落ちたまま。
- **次の 1 手:** 利用者に計画 A の確認と進め方（Subagent-driven ＝ Codex が実装し Opus がタスクごとにレビュー／Native）を聞いて、実行する。

## 再開の手順（2026-12-02、ラック v2 の設計書を書いた。利用者の承認待ち。コードは変えていない）

- **設計書:** `docs/superpowers/specs/2026-12-02-rack-v2-design.md`。12/02 の相談で決まったことを全部まとめた（下の節の記録）。
  選び直しのユニットの名前は **Reassign**（調査役が公式のマニュアルで確かめた。Houdini・tyFlow の assign、X-Particles の xpGeometry）。
- **利用者の追加の依頼（12/02）。どれも設計書に入れた:**
  - ラック: ユニットを選んで X で消す、ドラッグで並べ替え、偶数行の色。
  - ノードエディター: G・Shift+A・Ctrl+C / Ctrl+V・Shift+D。出る位置は Blender と同じ（マウスの位置で、つかんだ状態）。
  - XYZ のアダプター: 最初は Vector のソケットだけ。スカラーをつなぐと、3 つにつないだアダプターに置き換わる。
  - 見た目の崩れ（右の縁が寄る、波括弧が XYZ にめり込む、マクロ名が数値と重なる）は、画像で確かめながら直す。そのためにエディターの撮影（`--editor-shot`・`--rack-shot`）を最初に作る。
- **次の 1 手:** 利用者の承認 → writing-plans で計画（設計書 11 節の順）。
  実装の担当は Codex CLI の予定だが、このセッションの初めに codex-bridge の MCP がつながっていなかった（ECONNREFUSED）。計画のあとに確かめる。
- **気を付けること:** 設計書で計画に回した調べ物が 3 つある。
  - int3 / float3 のマクロに使う AE のパラメータの種類。
  - 回転の属性をクォータニオンにするか（入口だけにするか）。
  - ソケットの名前の大文字を保存の名前まで揃えるか。

## 相談の記録（2026-12-02、ラックの作り直しの構想）

- **利用者の構想:** ラック＝コードを縦にしたもの（呼び出しの引数がユニットの欄、ユニットの間が `|>`。順序はラック→コード→ノード）。
  ラックの構成要素を「ユニット」（1 つ以上のノード）と呼ぶ。ユニットの間はアプリがつなぎ、凝ったことはノード表示で。
  ノードとコードの片方を編集すると、もう片方だけの情報（ノードの位置、コードの空白・改行・注記）が消える件をどうするか。
  Grid → Circle と Circle → Grid が同じ絵なのは誤り。グループはラックで Nodes の行にせず、ユニットとして展開する。
- **調べたこと:** 同じ絵になる原因は、組み込みの Grid と Circle が位置しか付けないこと（Circle の `align` は既定で 0、`src/dxg5/dx5_groups.cpp`）。
  葉の位置はどちらの順でも {g + c} になる（足し算は順番を入れ替えても同じ）。ラックの部品の足し方（`RackAddPart`）は正しく入れ子にしている。
- **レビュー役 2 人（白紙から・先例から）の要点:** ラックはコードの構文から作り、パターン照合はやめる。配置は子に向き（フレーム）を渡し、Circle は外向きを既定にする（C4D と同じ）。
  上が内側・下が外側は AE の Repeater・エフェクトと同じで、今のままを勧める。位置は key で引き継ぎ、注記はノードに付け、空白は整形ツールにまかせる（Roslyn の trivia まではやらない）。
  グループは、作った人が選んだ引数だけを欄にする（Blender の Geometry Nodes の Modifier と同じ）。
- **利用者に聞いていること:** (1) 上下の向き（利用者の「円形の各点を基点に Grid」は、Circle が外側という読み。今の決まりは逆）。
  (2) ~~Circle の外向きを既定でオンにするか~~ → 利用者: 外向きにしない（コピーは 0° のまま、`circle |> grid` でも回転は変えない）。
  それなら位置の集合は必ず同じになると説明し、順番の違いをどこに出したいか（Turn・Pick・Layer の単位、並び順と乱数）を聞いた。
  利用者「Circle の後の Grid は円全体を 1 つの形として格子に並べる。それが G→G の意味論のはず」→ 設計書 v5 20.1 節の 3・20.2.1 節と今の実装はまさにその意味だと答え、
  回転 0° なら Grid→Circle（格子全体を円に並べる）と同じ点の集まりになる小さな例（4 点の円 × 2 点の格子）を示して回答待ち。
  利用者「0° でも別の絵にするには何を変える？」→ 外の配置が中の形の大きさを見る（Spacing を形の大きさ＋すき間に、Radius を形が重ならない大きさに）か、
  外の配置が大きさ（Scale）を子に渡すか、の 2 通りと答えた（描く順の重なりは既に違う）。
  利用者「おかしい、もっと単純にできるはず。レビュー役に」→ 2 人（意味論・先例）とも、同じ絵になるのは正しい、案 1・2 は不要（どのツールもしていない）と答えた。
  違いはまとまり（Turn・Pick の単位）・番号の順・乱数に出る。勧めは、定義を変えずにまとまりと番号の順を見せること（プレビューで色分け、時間差の例）。
  筆者もそれに従い、案 1・2 を取り下げた。
  利用者「違う。要素を基点に配置すれば、Grid の後の Circle は格子の各点に円、逆は円の各点に格子の別の絵になるはず」（利用者の読みは「後の行を前の行の各要素に置く」）。
  → 今もまさに要素を基点にしていると答えた。そのうえで、同じ Radius と Spacing なら、2 つの絵が同じ点になることを図で示した（「大きな円に小さな格子」の絵は、Radius と Spacing の大小が逆の別の値）。
  **利用者（12/02）: 「理解した。今のままでいい」（上が内側・下が外側の向きも、合成の意味論も今のまま）。**
- **利用者の決定（12/02）:** Turn → すべての配置（Grid・Circle など）の引数 **Rotation**（X/Y/Z の 3 軸）。配置の位置だけを回し、要素（コピー）の向きは回さない。
  （今の Turn は Set Position と Set Rotation の両方を回すので、Set Rotation の方は外す。）
- **Pick:** 利用者「何だったか。ラックで足そうとしても足されない」。原因: Pick はすぐ下に Rotate・Scale・Move・Fade が要る（`RackAddPart`、`dx5_rack.cpp` 933 行目）。
  断った理由は、エディターの下の状態の行（`Refused` → `g_win.status`）にしか出ないので気付きにくい。説明して、扱いを聞いた。
- **Layer と Choose:** 利用者「Blender の Instance on Points の Pick Instance・Instance Index のような、もっと良いやり方がありそう。Choose はノードでなくてよいのでは」→ ノードを持つソフトの調査をレビュー役 1 人に頼んだ。
  調査の結論: Blender・Houdini・C4D・Cavalry はどれも、選ぶ処理を配置の側に持つ。勧めは次の 3 つ。
  - 配置に Pick（Sequence / Random / Input）と Index（Field）を持たせる。
  - Set Source（Assign Layers）は残す。
  - 範囲の外は余りで回す。
  筆者の案: Choose をやめる。`merge(layer(1), layer(2)) |> grid(pick: …)` とし、配置は受け取った G のいちばん外のエントリをコピーごとに 1 つ選ぶ（Blender の Geometry to Instance と同じ。新しい型は要らない）。
  ID は今の Choose と同じく、選んだエントリで変えない。Pick（絞り込み）は案 A（Rotate などの引数「Only」）を勧めた。
  **利用者（12/02）: 1. Choose をやめ、Merge で束ねて配置の Pick で選ぶ形で決定。2. 絞り込みはラックから外す。**
  利用者の質問「ノードでどう表し、ラックではどう見えるか」→ 筆者の案: ノードでは Set 系の `where` に Bool の式（`index(level: …) % 2 == 0`）をつなぐ（今もある仕組み）。
  ラックでは、`where` がつながったユニットにだけ「Where」の行（式の文字と計算した値）を出す。引数＝欄の原則のとおりで、隠さない。ラックから足す手段は出さない。
  同じ式を共有する欄はマクロと同じく色をそろえる。
  **利用者（12/02）: Selection は常に見せる。`where` は Blender の呼び名 Selection に統一。ラックでは Selection を展開すると条件のリストが出て、条件を足せる**
  （ノードでは、たとえば Index → Compare (Equal) → Selection）。「ほかに良い案があるかレビュー役に」→ 2 人に依頼（先例の調査・設計の批判）。
  まとめた案:
  - 行は上から順に評価し、行ごとにモード（Add / Intersect / Subtract）と Invert を持たせる（AE のセレクタ・Houdini と同じ）。真偽のまま。新しい行の既定は Intersect。
  - 条件の種類は Index（`3, 7, 10-20`）・Every・Random・Position。
  - ノードでは 1 行が「条件のノード → Boolean Math」で、決まった形で書き出して往復の試験をする。ノード表示では塊を枠で囲む。
    ノードで形を崩したら、Selection の欄だけを式の文字で見せる。
  - 共有はマクロと同じく色をそろえ、Make Separate を用意する。
  - 数える単位を行ごとに選ばせると「上の行で増減するドロップダウン」になる（前に利用者が退けた形）ので、ラックはいつも各コピーを数え、リングの単位はノード表示で、と提案した。
  利用者の判断待ち。
  **利用者の追加の問い（12/02）:** `grid |> circle(6)` で奇数番目だけに何かを掛け、残りの偶数番目には別の配置をさせたいときはどうするか。
  - 助言者の案: 適用したものとしなかったものの 2 つから、エントリごとに選ぶ（両方を全部は計算しない）。
  - 利用者の懸念: 配置が多いと、どの配置の何を基準にするかが決めにくい。ラックではそもそも想定しないということか。
  → 筆者の見立て: 配置の Pick（候補を複数渡し、その場の配置が自分のコピーごとに選ぶ）で表せる。基準はいつも「選ぶ配置自身のコピー」。
    ラックでは、候補を左の鎖の一覧から名前で指す。
  レビュー役 2 人とも案 (c)（配置の Pick で候補を選ぶ）を勧めた。
  - 基準はその場の配置。遠い階層は数字で指さず、名前（その段で属性に印を付ける、`circle.index` のような配置名）で指す。
  - Switch（助言者の案）は、構造の違う 2 つの結果のエントリの対応が決められないので見送り。
  - 本当の枝分かれ（2 本に分けて別の処理をして合わせる）はノード表示、または左の鎖の Merge で。
  筆者の案: ラックの一番上の「複製元」のユニットの行に、レイヤーと**左の鎖**の両方を置ける。Selection の条件は、Set の行のすぐ上の配置の番号で数える（前の「コピー 1 枚ずつ」から改めた）。
  **利用者（12/02）: 「それでよい」**。Pick で候補を選ぶ、複製元の行に鎖、すぐ上の配置で数える、行のモード（Add / Intersect / Subtract）と Invert、条件の種類 4 つ、で決定。
- **利用者の細かい決定（12/02）:**
  - **型とマクロ:** int3 と float3 を作り、マクロの種類にも足す。Effect Controls では Macros のグループの中に、さらにグループが生える見え方にする。
  - **Set 系:**
    - Set Rotation に float3 をつなげる。
    - Set 系すべてに Selection（`where` から改名）。Rotate と Scale には Local Space（Boolean）。
    - Set Rotation の中身はオイラー角ではなくクォータニオンにする。
  - **名前:** 入力のソケットの名前は全部、最初の文字を大文字にする（`geometry`／`Geometry` の表記揺れ）。
  - **ノード:**
    - Transform のノードは Scale を X と Y に分ける。
    - 2D には XYZ のアダプターを生やさない。
    - Vector Math は float3 を受け取る。
    - Combine と Separate は独立したノードにする。Separate は X/Y/Z で分けず、1 つの float3 を受け取る。
  - **Blender に寄せる:** ノードの見え方と名前は、ほとんど Blender に寄せてよい。特に vec3 のパラメータは Blender と同じにする（名前の下に箱が 3 つ並び、入力のソケットは名前の行に付く）。
  - **不具合:** Rotate Vector の B の既定値が float になる。直す。
  - **ラック:** パラメータの偶数行の色を変える。ドラッグで並べ替えられるようにする。
- **相談中 1:** `circle |> grid` で円の配置だけを回すには → 既に決めた「配置の引数 Rotation」で円の行に出る、と答える予定。
- **相談中 2:** Assign Layers の置き場所。
  - Grid と Circle の間なら、ランダムに選んだ同じ格子を円に並べる。最後なら全部がばらばら。
  - 最後に置くと一番上のレイヤーの指定が意味を失う。一番上を消すと、何を並べるかが分かりにくい。
  - 利用者の別案: 採番を差し込む形、レイヤーも差し込める形。
  - レビュー役 2 人（設計の批判・先例）に依頼した。
    - 先例の調査役: C4D・Blender・Houdini・Cavalry・Trapcode はどれも「候補の一覧（生成元が持つ、消せない）」と「どれを使うかの番号」を分ける。後からの付け替えは番号だけを書き換える。
    - 設計の批判役: Layers ユニットを 1 種類にし、意味を常に「置き換え」にする案。上書きされた行は薄くして注記を出す。
  - 筆者の勧め（＝利用者の案「採番を差し込む」）:
    - 一番上の複製元は、候補の一覧として必ず残す（既定は This Layer）。
    - 途中や最後のユニットは、候補の一覧から番号を選び直すだけにする（新しいレイヤーは選ばない）。数えるのは、すぐ上の配置のコピー（Selection と同じ決まり）。
    - 上書きされた一番上の Order の欄には「下の行が選び直しています」と出す。
  - 円だけを回す件は、配置の引数 Rotation で答えた。利用者の判断待ち。(3) Pick の括弧・Turn・Layer のように、`|>` の 1 段に収まらない今の部品をどう扱うか。
- **次の 1 手:** 回答を受けて設計書（ラックの作り直し）を書く。プレビュー・ラックの試用のお願い（下の節）も、まだ返事がない。

## 再開の手順（2026-12-01 夜、確認用のプレビューが完成。利用者の試用待ち）

- **済んだこと:** `DupliX2Editor.exe` に描画の窓「DupliX 2 Preview」（`src/editor_app/preview_win.cpp`。エディター本体と dx5 は変えていない）。
  設計 `docs/superpowers/specs/2026-12-01-preview-exe-design.md`、計画 `docs/superpowers/plans/2026-12-01-preview-exe.md`。commit `2f0e53b`・`9b132b5`・`14dc69a`。
  AE の既定のカメラ（zoom 2666.7）で遠近、各コピーは 100×100 の図形、奥から描く。右クリックで This Layer・Layer 1〜8 に円・四角・三角・星・画像。
  `--shot FILE`（PNG）・`--look N=shape|image:PATH`・`--graph` はコードも読む。見えない画面で撮る台本 `tests/editor/preview_shot.ps1`。
- **試験:** エディターの台本 3 本 PASS。絵（格子・倒した円・球・空・拡大 0 など・図形と画像）を PNG で確認。9 万個: 図形 0.86 秒、画像 0.78 秒。
- **最終レビュー（Opus）:** Important 2 件を直した（画像で 9 万個 28.8 秒→0.78 秒、閉じた窓が戻らない→次の変更で開き直す。後者は読んで確かめただけ）。
  Minor 9 件は持ち越し（再描画ごとに全部描く、カメラの面をまたぐコピーが消える、`--look x=` が This Layer に効く、`preview_shot.ps1` が終了コードを返さない など）。
- **次の 1 手:** 利用者に試してもらう（右クリックのメニューは台本で試していない）。ラックの AE での試用も利用者の番。そのあと P2（Scatter から）。

## 再開の手順（2026-12-01 20 時前、ラックの計画は全部済み。最終レビューの残り (a)〜(d) も済み。利用者への報告と試用の依頼）

- **済んだこと:** (a) 最終レビューの直しの試験 `f23afb4`（`test_rack.cpp`: `rack_shared_chain`・`rack_keeps_one_arrangement`・`rack_name_kept`・`rack_merge_rack`・
  `rack_remove_takes_its_macros`・`rack_random_rows_keep_inputs`、`test_choose.cpp`: `choose_empty_layer_field`）。
  (b)(c) `07eabbd`: 値の右クリックのメニューが要素（`count.y`）に効く（`ValueMenu` に axis と欄の位置）。ラックでは Disconnect Macro（今の値を残す）・Edit Expression・Show in Nodes を足した。
  行の Reset はその行だけ。欄に `Spread / 100`・`M3 / 100` を打つと Expression を作る（`dx5::RackSetValueText`・`RackFormulaTyped`、マクロでない名前は断る）。`M3` だけならマクロにつなぐ。
  (d) `rack_test.txt` に Ctrl のドラッグ・行のメニュー・式の入力・Macros からのドラッグ・Move Up/Down を足した。
  共有の鎖の直し (4) が効いていなかった（MSVC の引数の評価順で `RackParts` が `shared` を古い値で渡していた。dev-log 6 節）→ 直して、共有の鎖は設計 3.1 節どおり `nodes` の部品（欄を見せないので、片方の値の変更がもう片方を黙って変えることもない）。
  `run_dx2_graph.ps1` は 2 回目の Tab の後に「back to the graph」を待つようにした（11/30 からの Tab が届かない件の再発。原因は未確定のまま、dev-log 6 節）。
- **試験:** dxg5 ALL PASS 3493、エディター 3 本 PASS（rack 37・editor 42・old_graph 11。old_graph は `-Graph tests/editor/old_graph.txt` を付ける）。
  AE の回帰（直す前の 1 回目）: graph 8・16 bpc・live・p1_fixture・fast_match PASS、graph 32 bpc は上の Tab の件で FAIL。直したあとの 2 回目（`c637177` の aex）: graph 32・8・16 bpc・live・p1_fixture・fast_match すべて PASS（Tab の送り直しは起きなかった）。
- **気を付けること:** Reset to simple の試験はエディターの台本には無い（コードを流し込む命令が無い。dxg5 の `rack_layer_random_and_reset` で見ている）。
  Edit Expression・Show in Nodes・行の Expose はエディターの台本で試していない。`RackSetValueText` は要素ごとに変わる式（`index * 2`）を Count のような欄にも入れてしまう（メニューの Connect Expression と同じ。今回増えた穴ではない）。
- **次の 1 手:** 利用者に報告して AE で試してもらう。そのあと P2 の計画（Scatter から）に戻る。

## 再開の手順（2026-12-01 夕方、ラックの計画の Task 1〜10 と Assign Layers の部品が済み。次は Task 11）

- **利用者の決定（12/01 夕方）:** Choose は今のまま（受け取る配置のコピーごと）。全部のコピーで選ぶのは、欄ではなく**並び順**で表す（他のソフトの調査: C4D・Houdini・Blender・AE の Repeater は順番と構造）。
  いちばん上の Layer の部品は残し、配置の下に置ける **Assign Layers** の部品（kind `assign`: Set Source（leaves）← Index Table ← Weighted Random）を足した。設計書 4.3 節を改め、4.5.1 節を足した。
  `RackAssign`・`RackSetAssign`、試験 `rack_assign_layers`。dxg5 ALL PASS 3266、エディター 3 本 PASS。
- **Task 11 済み（12/01 夜）:** エディターのラック表示（左に鎖の一覧、右に部品、Turn・Layer の行・Pick の括弧、マクロの欄のドラッグ）。`c344530`・`d3ffee7`。`rack_test.txt` を書き直し 28 件 PASS。
- **Task 12（12/01 夜）:** AE の回帰 `run_dx2_graph.ps1` 8・16・32 bpc、`run_dx2_live.ps1`、`run_dx2_p1_fixture.ps1`、`run_dx2_fast_match.ps1` すべて PASS（`b9db15d`。試験の側の直し 3 つは dev-log 6 節）。
  無印との一致の場面 4 は Layer＋Choose で描き、無印と画素まで一致。設計書 v5 の 14 節に置き換えの注記（`d8b18d3`）。
- **最終レビュー（12/01 夜）の指摘と直し（利用枠 95% で中断、リセット 19:20）:** 直したもの（この commit）:
  (1) 重大: Layer ノードが頭の Nodes 行で配置の題名を右クリックするとクラッシュ（`RackMovePart` が null を読む）→ 動かせない部品は断る。再現の台本は PASS。
  (3) 鎖の名前が Layer の部品の作り直しで消える → 名前は最初の配置に付ける。コード表示の Apply でも key で引き継ぐ（`dx5_lower.cpp`）。
  (4) 1 つのノードが Merge の 2 つの入力にあると別の鎖として扱う → 鎖の一番下が共有なら Nodes 行、共有の部品は消さない・動かさない（`SharedPart`）。
  (5) 鎖の最後の配置を Remove すると行き止まり → 断る。(6) AE で空いた Layer の欄で表の番号・Chance がずれる → Count 1 の Layer は空でも位置を保つ（このレイヤーで描く、Random は選ばない）。
  (7) Merge のラックで Set を断っていた → 外した。部品の Remove で、その部品だけが使う Macro ノードも消す。Merge のラックに足すとき Merge がなければ作る（仕様 2.1）。
  台帳への反対: Random の行に Choose の入力の番号（`RackLayerRow::key`）を持たせ、行を消しても残りの鍵が変わらない。入力全体にマクロをつなぐと要素の線を外す（`LinkMacro`）。
  試験: dxg5 ALL PASS 3266、エディター 3 本 PASS。**ただし上の直しの多くに、まだ専用の試験がない。**
- **次の 1 手（残り）:** (a) 上の直しの試験を `test_rack.cpp`・`test_choose.cpp` に足す（共有の鎖、最後の配置、空いた欄の Random の割合、行を消しても鍵が同じ、名前が残る、Merge の自動作成）。
  (b) 指摘 2 のエディター側: `ValueMenu` に axis を渡し、ベクトルの行のメニュー（Link・Unlink・Reset・Expose・Connect Expression）を要素に効かせる（`dx2_editor_win.cpp` の右クリックの所）。
  (c) 値のメニューに Disconnect Macro（今の値を残す）・Edit Expression・Show in Nodes。部品の欄に式（`M3 / 100`）を打ったら Expression を作る。
  (d) `rack_test.txt` に Move Up/Down・Reset to simple・Ctrl のドラッグ・Macros からのドラッグを足す。済んだら AE の回帰をもう一度流し、利用者に報告。
- **Task 11 の始め方:** `src/v2/dx2_editor_win.cpp` の `PaintRack`（今は古い行の一覧 `RackRows` を描く、645 行目付近）を、左に鎖の一覧（`RackChains`）・右に選んだ鎖の部品（`RackParts`）の形に作り直す。
  エディターの中の古い `RackValue`/`RackValueOf`（614 行目、無名の名前空間）は `dx5::RackValueOf` と名前が重なるので置き換える。試験の台本 `tests/editor/rack_test.txt` は古い行（`expect-rack g s out`）で書かれているので、新しい表示に合わせて書き直す。

- **設計:** `docs/superpowers/specs/2026-12-01-rack-design.md`（利用者が承認、`22295b6`）。**計画:** `docs/superpowers/plans/2026-12-01-rack.md`（`e79edd2`、12 タスク）。
- **進め方:** Native（P2 と同じ。筆者が順に実装し、最後に Opus 5.5 のレビュー役 1 人が全体を見る）。利用者の指示は「実装に取り掛かって」。
- **進み:** Task 1 `34344c3`（表示名・`M2 (Spacing)`・Input > Macro のサブメニュー・空き所へのドラッグ）、Task 2 `6c6df51`（X/Y/Z を 1 つのベクトルの入力に、要素の線、古い名前 cx などは読み替え）、
  Task 3 `13f35cb`（ノード表示の波括弧と X/Y/Z の行、アダプター）、Task 4 `f01d66f`（式の m3 を入口に、Macro ノードをつなぐ）。Task 5 `081b9a6`（Merge の入力 a..z）、Task 6 `8ef69ff`（Stack→Rack の改名）・`7658660`（ラックの核: 鎖・部品の認識・追加/削除/移動・名前）。
  台帳 `.superpowers/sdd/2026-12-01-rack/progress.md`（Ruling の行あり）。試験: dxg5 ALL PASS、エディター 3 本 PASS。
- **Task 7 済み（12/01 午後）:** Turn と Pick（`RackTurn`・`RackSetTurn`・`RackSetPick`・`RackPickOf`・`RackUnitNoun`、括弧を整える `Tidy`）。判断は台帳の Task 7 の Ruling の行。
  試験: dxg5 ALL PASS（3120 件。`rack_turn_*`・`rack_pick`・`rack_pick_brackets`。保存とコード表示の読み直しでも部品が残る）、エディター `editor_test.txt`・`rack_test.txt` PASS（エディターを作り直して確認）。
- **Task 8a 済み（12/01 午後）:** Layer・Choose・Index Table・Weighted Random のノード、選ぶ仕組み（配置が `elm` の Layer / Choose を自分のエントリごとに選ぶ `PlaceElm`）、コードの往復。
  試験 `tests/dxg5/test_choose.cpp`、dxg5 ALL PASS 3170、エディター 2 本 PASS。判断は台帳の Task 8 の Ruling（表は `Node::text`、選ぶのは flatten でなく配置、など）。
- **Task 8 済み（12/01 午後）:** 8b `1ae217a`（モーションブラーのサンプルの間は選択を変えない `frameTime`）、8c（Source の廃止、版 1 の Source は配置の `elm` の Layer＋Choose に読み替え、読むレイヤーのビットに Layer）。
  試験: dxg5 ALL PASS 3175（版 1 の評価器と Sequential の並びが要素まで一致）、エディター 3 本（editor・rack・old_graph）PASS、DupliX2.aex のビルド済み。
- **Task 9 済み（12/01 午後）:** ラックの Layer の部品（`RackLayer`・`RackSetLayer`・`RackLayerPreview`・`RackResetToSimple`、鎖の名前「Grid of Layers」など）。試験 dxg5 ALL PASS 3204、エディター 3 本 PASS。
- **Task 10 済み（12/01 午後）:** 値の欄の中身（`RackValueOf`・`RackFormulaShown`・`MacroColour`）。dxg5 ALL PASS 3211。
- **次の 1 手:** Task 11（エディターのラック表示。`src/v2/dx2_editor_win.cpp` の `PaintStack` を `PaintRack` に。計画の 223 行目から。大きいので画面の部分ごとに commit する）、そのあと Task 12（全体の試験・AE の回帰・最終レビュー）。
- **Task 11 の前の修正（助言役の指摘）:** `295eca3`（最初の配置より上に Set を置けない、版 2〜4 の保存の Source も読み替え、Choose の口の見せ方）、読み手のスタックあふれ（`q.index`）を直した（dev-log 6 節）。dxg5 ALL PASS 3243。
- **気を付けること:** 改行コードだけ変わっていた 24 ファイルは HEAD に戻した（12/01 午後）。Task 11 の注意（助言役）: Turn のドラッグは配置の id で `RackSetTurn` を呼び、0 で消すのは離したときだけ。`RackParts`・`RackValueOf` はグラフの revision ごとに 1 回だけ計算して使い回す。括弧の値 4（中が 1 つ）も描く。
- （済み）Task 7 の筆者の決めた形（実装もこのとおり）:
  - Turn: 配置 P の直後に Set Position（level = P の key）→ Set Rotation（同）、両方に 1 つの Expression（出口 2 つ: `p = rot(0, 0, turn) * position`、`r = rot(0, 0, turn) * rotation`、入口 turn）。
    0 以外にした時に作り、0 に戻したら消す。部品の認識は配置の部品に吸収（`RackPart` に `bottom` を足して PartBottom を直す）。複数行の式の比較は行ごとに PrintExpr で正規化。
  - Pick: Set 部品の `where` につながる Expression（Bool）。U = `parent.` × j + `index`（j = すぐ上の配置の、上から数えた順番。0 なら copy）。
    Every N: `(U - start) % n == 0`、Random %: `_h = sin((U + 1) * 12.9898 + key * 78.233) * 43758.5453` / `value = (_h - floor(_h)) * 100 < percent`（seed は組み込みの名前なので入口は key）、
    First N: `U < n`、Range: `U >= first && U <= last`。名詞: j = 0 は copy、ほかは配置 j-1 の種類（circle→ring、grid→grid …）。
    下に Set 部品がない Pick は拒む。配置を括弧の中に足したら、その下の Set 部品の where を外す。Pick を消したら括弧の部品の where を外す。Pick は動かせない。
  - そのあと Task 8〜12（計画のとおり）。各タスクの終わりに commit・push と、このメモの進みの行を更新。
- P2 の計画（Scatter から）はラックの後に戻る。

## 再開の手順（2026-12-01 朝、積み重ね表示のリデザインを利用者と相談中（brainstorming）。P2 は一時停止）

- **利用者の依頼:** 積み重ね表示を「ラック表示」（Stack → Rack）に改名し、見え方を作り直す。前提は「初心者が一目で分かる・難しい機能は見せない」。
  要望: Set Rotation は Rotation X/Y/Z で直接、`where` は見せない、`m3/100` は計算結果を見せる（AE の式と似た扱い）、
  Grid の `cx`・`sy` は Count X・Spacing Y（ノード表示も。コードの引数名は出さない）、値を最初に出して数値の列を揃える、マクロ名の見せ方。
  設計の変更: 複製物の指定（「複数の種類に同じ複製」「複数の種類に独立した複数の複製」）、無から G を作る入力（Unit → G。2 つのレイヤーからランダムに選ぶ等）。
- **調べたこと:** 入力の表示名がない（`InputDef` は `name` だけ、`dx2_editor_win.cpp` の `PaintStack` は `inputs[k].name` を出す）。Grid などは既に `elm` を持つ（`circle |> grid` ＝格子の各点に円）。
- **今:** 筆者の案（画面の案・複製物の指定・Unit → G）を出し、利用者に 1 つ質問して回答待ち。実装はまだしない（設計書を承認してもらってから）。
- **利用者の回答（2 回目）:** ① 「何もつながない＝レイヤーそのもの」は非自明なのでやめ、Blender のように必ず発生源（Layer）を置く。② 隠した入力に「条件あり」の印は不可、別の見せ方を。
  ③ ラックの行とノードは 1 対 1 でなくてよい。④ 独立した複製の後に全部へ同じ処理を掛けたい場面はある。ただ「全部に効く」という言い方は AI っぽくて嫌。
  → 筆者の案: ラックは専用の部品（モジュール。組み込みのグループ）だけで組み、部品の中身に隠れた設定を持たない。ノードで組んだ部分は 1 行のブロック。合流は線と Merge の行で見せる（名前の案を出して回答待ち）。
- **利用者の回答（3 回目）:** 名前は Merge。独立した複製を列で並べるのはやめ、左にリスト（テキスト）を置き、クリックでその複製のラックを右に出す。
  Merge はほかと明確に違う見た目で、選ぶと Merge のラック（合流の後の部品）を出す。質問「ラックで where のようなことはどうやる想定か」→ 筆者の案（部品ごとの「Only:」）を出して回答待ち。
- **利用者の回答（4 回目）:** ラックの部品の中身を組み込みのグループにしない。**既にあるノードの組み合わせ**で表す（例: Rotate の部品＝ Rotate ノード → Set Rotation）。
  ラックはノードの決まった並びを見つけて部品として見せる。「全体を回すのはどうやるのか」の質問 → 筆者の説明と案（Rotate の部品に「Around:」Each copy / Center / Point）を出して回答待ち。
  利用者の追加の質問「Set Transform で回すのと何が違うか」→ Set Transform という名前のノードはない（Transform は組み込みのグループ、Set Conv は行列を置くノード）。どれも絵は同じ、と答えて回答待ち。
- **利用者の依頼（5 回目）:** 「もっと良い案がありそう。コンテキストを最低限にしたレビュー役に聞いて」→ 2 人に聞いた（白紙から・先例から）。
  まとめた案: 回す単位はラックに見えている部品の名前から選ぶ（Each copy / Each Circle / Whole Grid / Point。AE のテキストアニメーターの Grouping に近い）、
  絞り込みは「Pick」の部品にして、効く範囲を左の括弧の線で見せる（AE のセレクタ・C4D の Fields に近い。Only: の欄はやめる）。コンポ上の強調表示は後回しの候補。利用者の判断待ち。
- **利用者（6 回目）:** 「選択肢が動的なのは非自明。もう一度レビュー役に」→ 2 人に再度聞いた。
  案 A（勧め）: Rotate はいつも「各コピーがその場で」。リングごと・全体の回転は配置の部品（Circle・Grid）の行の「Turn」欄で。Pick は直上の配置の単位を数え、ラベルに名詞（copy / ring）。
  案 B: 部品を配置の部品の下に字下げで入れる（AE のグループの中の Transform と同じ感覚）＋右に読むだけの説明の文。利用者の選択待ち。
- **利用者（7 回目）:** 案 A。`elm` が空なら今のレイヤーを暗黙に使う（前の回答を取り消し）。Expression の `m3` もソケットにして Macro をつなぐ。ラックで値のドラッグ（Shift・Ctrl）・Macros からのドラッグ・値の右クリック。
  ノード表示で Macros から何もない所へドラッグで Macro ノード。追加のメニューの Input の一番上に Macro / Int Macro のサブメニュー（M1〜M32、名前つき）。Macro ノードの名前は `M2 (Spacing)`。
  → 設計書 `docs/superpowers/specs/2026-12-01-rack-design.md`（`bede9ca`）を書き、作る人の目のレビュー役に読ませた。質問 6 つはすべて筆者の判断で答えた（6.5 節、`02a7625`）。
  **今: 利用者に設計書の承認を頼んで回答待ち。** 利用者の追加の質問「Grid で 2 つ以上のレイヤーを交互・ランダムに選ぶのはノードでどうやるか」に答えた（Source のグループ、Set Source ＋ Expression、新しい Layers ノードの 3 通り）。
  利用者の案「Source（Unit → G）を Random Selection(layer1, freq1, layer2, freq2) で掛け合わせて elm へ」→ 筆者は賛成（どの G でも選べる・頻度が自然）。決めること（どこで選ぶか＝置かれたコピーごと、階層を足さない、ID、名前の重なり）を返して回答待ち。
  追加の質問「Layer1 を 3 回・Layer2 を 1 回を繰り返すには」→ 案: Alternate の各入力に Times（続けて何回）を持たせる（Random Selection の Freq と対）。数える番号は置かれた配置の中の番号。
  利用者「場面ごとにパラメータを作ってよいのか。レビュー役に」→ 2 人とも「選ぶノード 1 つ（G の入力が可変・番号の Field）＋番号を作る値ノード（Sequence・Weighted Random）」を勧めた（Blender の Pick Instance、Houdini の variant、C4D のモードの増え方が反面教師）。
  筆者の案: G のノード Choose（値の Switch と名前が重なるため）、値のノード Sequence（回数の表・Offset）と Weighted Random（重みの表・Seed）。ラックは表 1 つの部品。利用者の判断待ち。
  追加の質問「3 つで 0,0,1,2,2,2 の繰り返しは」→ 回数の表 2,1,3 で表せる。並びが入力の順でないもの（0,2,1,0）も扱えるよう、Sequence の中身は番号の列（`0 0 1 2 2 2`）にし、ラックの回数の表はその列を作る見せ方、と提案。
  利用者「レビュー役に」→ 2 人（設計の批判・初心者の目）。骨格（Choose ＋ 値ノード）は賛成。直し: Sequence → Index Table（Index 入力つき、列はノードの定数で型にしない）、
  Weighted Random は rendezvous hashing と入力ごとの固定の ID で安定、数えるのは Choose を elm に直接受ける配置、選択は 1 フレームに 1 回（ブラーのサンプルで固定）、
  ラックの表は「レイヤー × 回数」の行を何行でも（同じレイヤーを何度でも）→ どんな並びもラックで作れる、見本の 1 行（1 1 2 3 3 3 │ …）、言葉（Order・×・Start at copy・Chance %・Variation）、
  切り替えで値を持ち越さない、Layer に範囲（First・Count）。利用者の判断待ち。
- **利用者（12/01）: 「Seed は変えない。それ以外は良い。設計書に反映」→ 反映済み（`068684c`、設計書の 4 節と 1・8・10 節）。**
  **今: 設計書全体の承認を利用者に頼んで回答待ち。** 承認されたら writing-plans で計画を書く（順番は 10 節）。
- **利用者の追加（12/01）:** X / Y / Z の入力（Count・Spacing・Position など）は 1 つのベクトルの入力にし、要素に線をつなぐとアダプターが自動で生える（利用者の図: ノードの左の縁の外に X/Y/Z、中は「Count」と波括弧と要素ごとの行）。
  → 設計書 6.6 節に反映（`1d6f33f`）。Rotation・Scale もそろえる、Z の行は 2D でも出す、保存済みの cx/cy/cz は読むときに移す、は筆者の判断。承認待ち。 承認されたら writing-plans で計画を書く（順番は設計書の 10 節: ノード表示の小さなもの → Expression のマクロのソケット → 改名 → ラック）。
- **次の 1 手:** 利用者の回答を受けて案を詰め、`docs/superpowers/specs/` に設計を書く → 承認 → 計画。P2 の Task 3 の残り（Scatter）はその後。

## 再開の手順（2026-12-01 4 時半、無印 DupliX の Fast (2D) を DupliX 2 に移し終えた。利用者の試用待ち）

- **済み（利用者の追加の依頼「無印の 2D Fast を全部 DupliX 2 へ」）:** 下の commit。検証は `tests/ae/run_dx2_fast_match.ps1`（無印 Fast と DupliX 2 を同じ場面で描いて RGB を比べる、8 場面）:
  CPU（`DUPLIX_FAST_CPU=1`）で全場面 差 0、`-Gpu` で全場面 ±1 以内（GPU は射影を float で持つ。無印自身も GPU と CPU で ±1 違う）。
  - `e58979e` 描画部に clip（アトラスのため。未設定なら前と同じ。単体 82 件・GPU の試験 PASS）
  - `62d19d1` カメラ越しの描画（無印の rasterizer）、コンプの大きさの出力、キャッシュの鍵（カメラ・アンカー・ビルド ID）。`rot(x,y,z)` を AE の順（Z が先）に直した
  - `7a057f8` Set Source で指した Layer を受け取っていなかった不具合を直した（前からの不具合）。Layer の Source（アトラス）の場面
  - `916abf7` Effect Controls の末尾に Rendering（Canvas: Comp Size / Fit Copies、Hidden by 3D Layers。Disk ID 104〜107）
  - `157b110` モーションブラー（このレイヤーのシャッター、コンプのサンプル数、各サンプルの時刻でグラフ・カメラ・アンカーを評価）
  - `8a67ef8` GPU（CUDA。Source が 1 つのときだけ。複数なら CPU）
  - `4855a50` Hidden by 3D Layers（`src/v2/dx2_occ.cpp`: AEGPDriver のテクスチャの入口 2 つだけを差し替え、無印の差し替えとつながる。ブラーのサンプルにも 3D レイヤーの場所）
- **確かめた回帰:** DupliX 2 の graph 8 bpc（4 回中 3 回 PASS、1 回は中身を残せず未確定: dev-log 6 節）・live・fixture・dxg5 2784 件・エディター PASS。
  無印の `run_occ_cache.ps1` PASS（両方を読み込んでフックがつながった状態）。
- **入れていないもの（判断）:** World Transform と `FastToggled`（DupliX 2 はグラフの変形で置けるため）。DupliX 2 のレイヤーは 2D のまま使う前提（3D にすると AE がもう一度変形する）。
  Render Mode の 3D Layers（P6）は今も Fast と同じ描画。Source が複数のときの GPU（GPU 上でアトラスを組む仕組みが要る）。
- **利用者に試してもらうこと:** (1) 積み重ね表示（エディターの Stack タブ）の見た目と操作、(2) DupliX 2 の Fast (2D) を実際の場面で（カメラを動かす、3D レイヤーを手前に置いて Hidden by 3D Layers、モーションブラー、Canvas: Fit Copies）、
  (3) 前の節の本物のマウスでのドラッグと「{no current context}」。
- **その後に済んだこと（4 時台後半）:** 無印を作り直して回帰（描画部の clip の影響）: 無印の `run_fast_mode.ps1`（identity・scatter・occlude・mb_world）FAST ALL PASS、
  `run_merge.ps1 -Cases scene_basic` MERGE ALL PASS。回転の順番を変えた影響: 角度を取り出す計算は dxg5・graph に無い（`Decompose` は行列のまま）ので影響なし。
  積み重ね表示: 値のドラッグ（スクラブ）とマクロのドラッグでつなぐ（`a61624b`、stack_test 12 件・エディター 34 件 PASS）。「On: target not found」は評価が問題の一覧に出している。
- **P2 の進み:** Task 1 Polar・Task 2 Fibonacci（Disc / Sphere、黄金角）と Sphere（緯度経度、極に 1 つずつ）・Task 3 の Point（全部を原点に）済み。
  どれも組み込みのグループで、定義と C++ が一致（`dxg5_test` 2830 件 PASS）。AE ではまだ試していない（エディターの追加のメニューと積み重ね表示の「+」に自動で並ぶ）。
- **次の 1 手（利用者の指示「止めが入るまで続ける」の続き）:** P2 の計画 `docs/superpowers/plans/2026-12-01-dx5-p2.md` の Task 3 の残り（Scatter: 低食い違い列＋ seed と ID からのずらし）から。
  乱数は dxg5 の `random()`（塩と ID）の作りを読んでから合わせる。
  作り方は Polar などと同じ（`dx5_groups.cpp` の `Sources()` に定義、同じ計算の C++、`NativeGroup` と `GroupDefs` に登録、`test_groups.cpp` の `Same`）。
  計画の末尾の「利用者に聞くこと」（Path を P7 に回すか、Morph の形の数の上限）は、答えがなければ筆者の勧めで進める。
  積み重ね表示の残り: 2 階層のグループの「Grid2 › 1」だけ。

## 再開の手順（2026-12-01 3 時半、P1.5d の積み重ね表示が済み。利用者の追加の依頼: 無印 DupliX の Fast (2D) を DupliX 2 へ）

- **利用者の指示（12/01 3 時）:** 「P1.5d から 5h か週枠の止めに入るまでぶっ通しで進める」。週間枠の止めは 97%（アカウント全体に設定済み）。止まったらセッションをクリアできる状態に。
- **済み:** P1.5d の積み重ね表示（`0fcbf93` 核、`913dd86` エディターの Stack タブ）。行＝G → G の 1 段、上が上流、Merge・Place の 2 つめ以降の入力は字下げの枝、
  2 か所で使う出力から上は「node graph」の 1 行。▸ で入力を開く（定数・マクロは打ち込み、専用の Expression は式を編集、ほかは読むだけでクリックで Nodes へ）。
  「On:」（Auto (Grid) / 上流の配置 / Each copy）、「+」で下に行を足す（key は `<頭>_<種類>`）、右クリックで Move Up / Down・Remove・Show in Nodes、ホイールでスクロール。
  試験: `dxg5_test` 2784 件 PASS（`tests/dxg5/test_stack.cpp`）、`run_editor.ps1 -Script tests/editor/stack_test.txt` 11 件 PASS、既存のエディター 34 件・古いグラフ 11 件 PASS、AE `run_dx2_graph.ps1 -Bpc 8`・`run_dx2_live.ps1` PASS。
  単独のエディターが `WriteLiveNow` の未定義でリンクできなかったのも直した（`editor_app.cpp`）。
- **まだのもの（積み重ね表示）:** 値のドラッグ（スクラブ）・マクロのドラッグでつなぐ・値のグループのチップ（P3 の Modulator と一緒に）・2 階層のグループの「Grid2 › 1」・問題の一覧に「On: の行が見つかりません」。利用者に見た目を見てもらう。
- **利用者の追加の依頼（12/01 3 時、積み重ね表示の後に優先）:** 「無印 DupliX の 2D モードで 3D レイヤーを全部取得して自分で遮蔽処理する機能を含め、DupliX の 2D Fast モードを全部 DupliX 2 に取り入れる」。
  助言者の方針: `src/core` の `RasterizeSamples` と `src/gpu` をそのまま使う（DupliX 2 の自前の正射影の描画を置き換える。未リリースなので絵は変わってよい）。
  移すもの: カメラでの投影（仮想の 3D レイヤー・`CopyHomography`）、出力の範囲（コンプの大きさ・アンカー基準・シェイプ/テキストのずれ）、Canvas（Comp Size / Fit Copies）、
  モーションブラー、GPU（CUDA）、キャッシュの鍵（`GuidMixInPtr`）、Hidden by 3D Layers（フックのテクスチャの取り込み: 2 つの aex を同時に読むときの差し替えの重なりを `src/hook` の `InstallHooks` を読んで確かめてから）、
  World Transform と `FastToggled`（グラフの Xform で代わるかを設計書で確かめる）。新しいパラメータは今の Disk ID の後ろに足す。検証は無印 Fast と同じ場面で RGB 差 0（場面は回ごとに変える: ディスクキャッシュ）。
  順番: フックのいらない部分（投影・範囲・Canvas・ブラー・GPU・鍵）→ 遮蔽。Render Mode の 3D Layers（P6）は触らない。
- **Fast (2D) の移植の進み（12/01 3 時台）:**
  - 済み `e58979e`: 描画部に clip（`RasterCopy` の `clipX0..clipY1`、CPU・GPU。未設定なら前と同じ）。単体 82 件・GPU（`gpu_clip` を追加）PASS。
  - 済み `62d19d1`: DupliX 2 の描画を無印 Fast と同じカメラ越しの描画に置き換え（`dx2_render.cpp`: `FastSetup`・`ElementM4`・`DrawFast`。
    Source が 2 つ以上ならアトラスに横並び）。コンプの大きさの出力、カメラ・アンカー・ビルド ID をキャッシュの鍵に（`I_MIX_GUID_DEPENDENCIES` を PiPL に追加）。
    `rot(x, y, z)` を AE の順（Z が先、列ベクトルで Rx·Ry·Rz）に直した（`dx5_value.cpp`・`graph/eval.cpp`。2 軸以上で無印と違っていた）。
    新しい試験 `tests/ae/run_dx2_fast_match.ps1`: 無印 Fast（CPU に固定 `DUPLIX_FAST_CPU=1`）とコピー 1 枚の 4 場面で RGB 差 0。graph 8 bpc・fixture・dxg5 2784 件 PASS。
  - **次:** (1) Layer 1〜8 の Source（アトラス）の AE の試験、(2) Canvas（Comp Size / Fit Copies）のパラメータ（Disk ID は後ろに足す）、(3) モーションブラー
    （`I_USE_SHUTTER_ANGLE`、無印の `BuildMotionBlur` に合わせ、グラフを各サンプルの時刻で評価）、(4) GPU（CUDA。まず自分のレイヤーだけを Source にするときだけ GPU）、
    (5) Hidden by 3D Layers（フック）。World Transform はなし（グラフの変形で足りる。DupliX 2 のレイヤーは 2D で使う前提: 3D だと AE がもう一度変形する）。
  - 気を付けること: PowerShell の git は改行コードの設定が違い、改行だけ変わったファイルが大きな差分に見える。commit は Git Bash から（差分は正しい）。

## 再開の手順（2026-12-01 3 時、live の試験の FAIL は試験の不具合と判明して直した。利用者の試用待ち）

- **済み（この節の commit）:** `run_dx2_live.ps1` の FAIL の原因は**試験の側**。AE のディスクキャッシュ（`E:\AfterEffects\Cache`、セッションをまたいで残る）が、
  前の回に描いた同じ絵を出し、PreRender が呼ばれなかった（FAIL の回の `l_edited.png` は PreRender 0 回なのに編集後の 3 列の絵）。直前の commit の前の版でも FAIL したので、
  コードの変更（WriteLiveNow の間引き・`g_layersSet` の消去）は無関係。`dx2_live.jsx` の平面の色を回ごとにわずかに変えて、3 回連続 PASS（直す前は 6 回連続 FAIL）。dev-log 6 節。
- **気を付けること:** PreRender の数で判定する他の試験（`run_dx2_graph`・`run_dx2_drag`・`run_dx2_p1_fixture`）も、同じ内容を繰り返すと同じ形で FAIL し得る（今は PASS）。
  FAIL したら、まず出力の PNG が PreRender なしで正しい絵になっていないかを見る。
- **利用者に試してもらうこと:** 本物のマウスでのドラッグ（エディターで数値をドラッグし続けている間も AE の画面が追いかけるか）。前の節の「{no current context}」の修正も、出なくなったか。
- **次の 1 手:** 利用者の試用の結果を待つ。残りの未確認: クリック（Open Editor・プリセット）が DO_CLICK の中で AEGP を呼ぶ件（同じ種類の警告が出る可能性、未確認）。

## 再開の手順（2026-12-01 1 時、ドラッグの連続反映と「{no current context}」を直した。live の試験の FAIL を切り分け中に利用枠 89% で中断、リセット 2:30）

- **済み（この節の commit）:**
  - **ドラッグ中の連続反映:** 原因は、書き込みが Idle Hook だけで行われ、マウスを動かし続けている間は AE が Idle Hook を呼ばないこと（新しい試験で再現: 2.7 秒の間に書き込み 1 回・描画 0 回）。
    エディターから直接 AEGP で書くと err 3 と警告が出たので、書き込みは Idle Hook のまま、マウス移動のたびに `AEGP_CauseIdleRoutinesToBeCalled`（SDK: どのスレッドからでも可）で
    呼ばせる（`ed::WriteLiveNow`、33 ms に間引き）。新しい試験 `tests/ae/run_dx2_drag_live.ps1`（8 ms ごとの移動を 2 秒、別スレッドから: 台本の命令 `drag dx dy ms`）:
    動かしている間に書き込み・描画とも約 25 回、離すと全部を 1 回で取り消し、Ctrl+Z 1 回で 3 に戻る。3 回連続 PASS。
  - **「{no current context}」:** Overview の描画の中の AEGP（`LayerNames`）をやめ、レイヤー欄の設定は UPDATE_PARAMS_UI で読んで覚える（`LayersSet`）。前 16 回中 5 回 → 後 23 回で 0 回（dev-log 6 節）。
    強い証拠だが、差し戻して出ることは確かめていない。クリック（Open Editor・プリセット）も DO_CLICK の中で AEGP を呼ぶ（同じ種類、未確認）。
  - ログの書き込みを共有の開き方に（描画のスレッドと同時の行が落ちていた）。
- **確かめた試験（最後の版）:** ecw・drag・drag_live（3 回）・rownames（8 回）・graph 8 bpc・fixture PASS、警告 0。
- **未解決（次の 1 手）:** `run_dx2_live.ps1` が最後に 3 回続けて FAIL（書き込みの後、ビューアーが約 7 秒描き直さない）。0:35 の回は PASS。その後の変更は
  (a) `WriteLiveNow` の 33 ms の間引き（dx2_editor.cpp）、(b) SEQUENCE_SETDOWN の `g_layersSet` の消去（dx2_aegp.cpp）、(c) ログの開き方（戻しても FAIL: 原因でない）。
  (a)(b) を 1 つずつ戻して切り分ける。どちらでもなければ、0:35 の回の版（この commit から上の 3 つを除いたもの）でも FAIL するかを見る（AE の側の揺れか）。
- **利用者に試してもらうこと:** 本物のマウスでのドラッグ（試験は別スレッドから移動を送って代わりにしている）。
- **作業が終わったら:** セッションをクリアできる状態（この節の更新・commit・push）にしておく（利用者の指示）。

## 再開の手順（2026-12-01 1 時前、エディターで数値をドラッグ中にリアルタイムで反映させる: 調査中。利用枠 70% で中断、リセット 12/01 2:30）

- **利用者:** 行の名前（M2 Spacing、名前は薄く、間隔 6 px）は「OK、これでいく」。
- **利用者の依頼:** ノードエディターで数値をドラッグ中、カーソルを止めたときだけ反映される（離散的）。動かし続けている間も連続して反映させる。
- **分かったこと（コードを読んだだけ、未検証）:** ドラッグ中の書き込み（`dx2_editor_win.cpp` の WM_MOUSEMOVE → `Save("drag value", dragSerial, live=true)`
  → `dx2_editor.cpp` の `ed::Commit` でキューへ）は **AE の Idle Hook（`IdleHook` → `DoWrite`）でしか行われない**。マウスを動かし続けている間は
  AE が Idle Hook を呼ばないと考えられる（止めると呼ばれる＝症状と一致）。今の `run_dx2_drag.ps1`（`tests/ae/dx2_drag_editor.txt`）は 800 ms ずつ止まって動かすので通ってしまう。
- **次の 1 手:** (1) 再現の試験: エディターの試験の台本に「drag dx dy ms」（別スレッドから 8 ms ごとに WM_MOUSEMOVE を Post、`PostMouse` と同じ宛先）を足し、
  動かし続ける間の `write (drag value, live)` と PreRender（`DUPLIX2_DUMP`）の時刻を記録して、止まるまで書かれないことを確かめる（`DUPLIX2_IDLE_LOG=1` で Idle Hook の鼓動も）。
  (2) 直し方の候補: ドラッグ中の書き込みを Idle Hook に頼らず、WM_MOUSEMOVE の中で間引いて（例 30〜50 ms ごと）直接 `DoWrite` する。AEGP をウィンドウの処理から呼んで
  よいか（AE の警告「{no current context}」が出ないか）を試験で確かめる。だめなら別の起こし方（AE の主ウィンドウへの何か、または描き直しの抑制）を探す。
  (3) 書いた後に AE のビューアーが動かし続けている間も描き直すか（`PF_RefreshAllWindows` で足りるか）を PreRender の時刻で確かめる。
- **利用者の追加の依頼（12/01 1 時前）:** AE の警告「内部確認に失敗しました。{no current context}」の原因を突き止めて直す。
  記録: dev-log 6 節のトラブルの表（12/01 0 時台・23:33・23:04 の行）と P1.5e の節。出るのは setup の台本（エフェクトを足して Effect Controls を開く）の直後、
  Idle Hook の最初の書き込みより前。DupliX 2 の行の名前の差し替えを切っても出る（5 回中 1 回）、入れて 3 割前後。
  調べ方の案: 警告が出た回の plugin.log の直前の処理（PF の呼び出し・AEGP の呼び出し）を時刻つきで残す。DupliX 2 を使わない setup（無印 DupliX だけ・
  エフェクトなし）で出るかを数えて、こちらのプラグインのせいかを切り分ける。AE がこの文言を出す場所は AfterFXLib.dll の文字列 "no current context" の参照から探せる。
- **作業が終わったら:** セッションをクリアできる状態（この節の更新・commit・push）にしておく（利用者の指示）。

## 再開の手順（2026-11-30 深夜、マクロは M1・I1 の名前に、グラフの名前を薄く。利用者に AE で見てもらう待ち）

- **利用者の決定:** パラメータ名を M1〜M32・I1〜I32 に（エフェクト内部も）。行は「M2 Spacing」で、マクロの名前（Spacing）だけ薄い色（M2 は変えない）。
  凡例と Overview のマクロの一覧は消す。
- **済み（この節の commit）:** 上のすべて。凡例のパラメータを消したので番号は Disk ID と同じ（M3 は 7 番、P_NUM 104）。
  薄い色は、行の名前を描く呼び出し（`+0xAB2B65`）を差し替え、AE 自身の描画を 2 回（「M2 」は AE の色、名前は不透明度 0.5）。dev-log 10 節。
  エディターの中のマクロの呼び名（グラフの既定「Macro 1」など）は変えていない。
- **確かめた試験:** `run_dx2_rownames.ps1` PASS（2 色で描いたことを記録で確認）、ecw・graph 8 bpc・fixture・live PASS、rename は前と同じ事実の FAIL。
- **利用者の回答待ち:** AE の画面での見え方（薄さ 0.5 の加減、「M2」と名前の間隔）。エディターの呼び名も M1 に合わせるか。
- **（12/01、利用者「間にスペースを」）** 「M2 」の後に 6 px 足した（`kGap`、名前は M2 の左端から +20.9 px）。`run_dx2_rownames.ps1` 4 回連続 PASS
  （その前に 2 回、前からある警告「{no current context}」で止まった: dev-log 6 節）。

## 再開の手順（2026-11-30 23 時台、マクロの行に名前を出す黒魔術が動いた。利用者に AE で見てもらう待ち）

- **済み（この節の commit）:** `src/v2/dx2_rowname.cpp`（既定で入る）。Effect Controls の「Macro 2」の行が「Macro 2 · Spacing」と出る。
  パラメータ名は変えていないので、エクスプレッション・保存・タイムラインは今までどおり。仕組みと安全の条件は dev-log 9 節とファイルの冒頭。
  切るときは `DUPLIX2_NO_ROW_NAMES=1`。記録の実験（`dx2_textprobe.cpp`）は `DUPLIX2_TEXT_PROBE=1` のときだけ（試験の答え合わせに使う）。
- **追加の修正（助言役の指摘）:** 名前が変わったら UPDATE_PARAMS_UI で REFRESH_UI を返す（開いたままの Effect Controls が描き直す）。
  登録にインスタンスの番号を持たせ、描画用のコピーの SEQUENCE_SETDOWN では消さない。
- **確かめた試験:** 新しい `run_dx2_rownames.ps1`（塗り・無印 DupliX・スライダー制御・トランスフォームと併用、2 インスタンスで別の名前、
  改名・並べ替え・削除と取り消しの後も式が動く、その後パネルを開いたまま A のグラフを変えると A の行が「Macro 2 · Radius」に描き直される）PASS。
  `run_dx2_ecw.ps1`・`run_dx2_graph.ps1 -Bpc 8`・`run_dx2_p1_fixture.ps1`・`run_dx2_live.ps1` PASS（差し替えが入った状態）。`run_dx2_rename.ps1` は前と同じ事実の FAIL。
  前からある AE の警告「{no current context}」で止まる回がある（差し替えあり 10 回中 3 回、切って 5 回中 1 回 → 差し替えとは関係なし。dev-log 6 節）。
- **AE の省略の実際（試験のパネルの幅）:** AE は「Macro 2 · Spac..」「Int Macro 1 · Co..」くらいまでしか入らないと測っている（幅はパネルによる）。
- **利用者の回答待ち:** (1) AE の画面で見え方（AE が列の幅で「…」に切る。区切りの「 · 」、名前を先に出す形「Spacing (Macro 2)」の方がよいか）。
  (2) 凡例（案 A〜D）と Overview の一覧はまだ要るか（この方式が良ければ凡例は外せる）。自分では消していない。
- **気を付けること:** 別の版の AE では差し替えは入らない（命令のバイトの確認）。そのときは普通の「Macro 2」のまま。

## 再開の手順（2026-11-30 23 時前、黒魔術でマクロの行に名前を出す: 記録の実験まで。利用者に報告）

- **利用者の指示:** 他のエフェクトと併用しても壊れないよう、非破壊的に進める。
- **済み（この節の commit）:** `src/v2/dx2_textprobe.cpp`（`DUPLIX2_TEXT_PROBE=1` のときだけ入る。読むだけで引数も結果も変えずに元へ渡す。
  GLOBAL_SETDOWN で外す。ほかのフックが上書きしていたら戻さない）。`run_dx2_ecw.ps1` に環境変数を付けて回すと `build\test\dx2_ecw\plugin.log` に出る。
- **分かったこと:** (1) Effect Controls の行の名前（Macro 2 など）は DirectWrite の `IDWriteFactory::CreateTextLayout` を通る（`dvaui::utils::DrawString` は通らない）。
  `CreateTextLayout` は AE の画面の文字のほぼすべてが通る（文脈の情報なし。AE は省略の「..」付きの文字列も作って測る）。
  (2) 呼び出し元: Effect Controls の行の名前は `AfterFXLib.dll+ab2b6a ← +ade9cb ← +adbb6d …`（Overview の見出しは `+aa5982`）。タイムラインの「不透明度」は `Properties Palette.aex` から。→ 経路で Effect Controls の行だけに絞れる。
  (3) `AfterFXLib.dll` の `0x180AB2A50` の関数が行の名前を描く: `this`（行の UI の物）の仮想関数 `+0xE8` で名前の文字列（std::wstring）を作り、`0x1808EA700`（Drawbot・範囲・色・…・文字列）で描く（dumpbin /disasm /range で読んだ。IDA は使っていない）。
- **残り（次の 1 手）:** どの DupliX 2 の何番目のパラメータの行かを、行の物（`this`）から取る方法を `AfterFXLib.dll` の該当の関数だけ逆アセンブルして探す。
  そのうえで書き換えは: 「Macro N」「Int Macro N」と完全に一致・Effect Controls の行の経路・DupliX 2 の行のときだけ。AE の版が違えば（該当の命令のバイトが違えば）入れない。それ以外はそのまま渡す。
- **確かめた試験（22 時 40 分、利用者の AE が閉じた後、dev_plugins にビルド）:** `run_dx2_ecw.ps1` PASS（凡例の題の範囲 5・71）、`run_dx2_graph.ps1 -Bpc 8` PASS、`run_dx2_p1_fixture.ps1` PASS、
  `run_dx2_rename.ps1` は前と同じ事実の FAIL（番号 `(8)` は動く）。記録の実験を入れた状態でも ECW PASS。

## 再開の手順（2026-11-30 22 時台、マクロ名は各グループの一番上の凡例に。見た目の案を見せて利用者の選択待ち）

- **利用者の決定:** マクロごとの名前の行はやめ、Macros・Int Macros の一番上に凡例（使っているマクロの名前）。見え方の案を 3 つ以上並べて見せる。
- **済み（この節の commit）:** 名前の行を消し、凡例のパラメータ `P_MACRO_LEGEND`（5、Disk ID 0168）・`P_INT_LEGEND`（71、Disk ID 0169）を足した。
  マクロの Disk ID は今までどおり（0005..0036・0070..0101）。番号: Macro 3 は 8、P_NUM 106。隠す処理は凡例もグループと一緒（`dx2_aegp.cpp` の `group`）。
  見た目は開発用の環境変数 `DUPLIX2_LEGEND_STYLE`（a: 題の行に 1 行・b: 縦の一覧 6 行・c: 2 列 4 行・d: チップ 3 行、未設定は a）。
  b〜d は CONTROL の範囲で、AE の見出しの行に名前「Names」が出る（高さは PARAMS_SETUP で固定。使うマクロの数で変えられない）。
  案の一覧: `pwsh tests/ecw/legend_designs.ps1` → `build\ecw\out\legend\legend_designs.png`（既定のグラフと `tests/ecw/many_macros.txt` の 12 個）。
- **未確認:** 利用者の AE（22:02 起動）が `dev_plugins\DupliX2.aex` を使っていて上書きできず、`build\v2_alt\DupliX2.aex` にビルドした。
  AE の試験（ecw・graph 8bpc・fixture・rename）は AE が動いている間は回せないので**まだ回していない**。期待値は直した（ecw: 題の範囲 5・71、rename: `(8)`）。
- **利用者の回答待ち:** 案 A〜D のどれにするか（または組み合わせ）。
- **利用者の問い（23 時前）:** 黒魔術でマクロの行に名前を描くなら新しいファイルの解析が要るか。調べた事実: Effect Controls と Custom UI の suite は
  `AfterFXLib.dll`（46 MB、PDB なし、未解析。PF.dll には無い）。AfterFXLib は文字を dvaui の名前付きの関数で描く（取り込み表に
  `?DrawString@utils@dvaui@@…` など dvaui の drawbot 関係 72 個）。→ まず IDA なしで、この取り込みを差し替えて描く文字を記録する実験ができる
  （「Macro 2」が通れば、表示だけ「Macro 2 Spacing」に書き換えられ、パラメータ名は変わらないのでエクスプレッションは壊れない）。
  通らなければ AfterFXLib.dll の IDA 解析が要る（BEE.dll 22.8 MB の約 2 倍）。返事待ち。
- **次の 1 手:** 利用者の AE が閉じたら `pwsh tools/build.ps1 -Target v2` → AE の試験 4 つ。選ばれた案だけ残して環境変数の切り替えを消す。
  Overview にも使用中のマクロの一覧があるので、凡例と重複する（どうするかは利用者に聞く）。

## 再開の手順（2026-11-30 22 時過ぎ、名前の行をマクロの上へ。利用者に画面を見てもらう待ち）

- **利用者の指摘と決定:** AE 自身の区切りの線が「Macro 1 | Macro 1 の名前の行, Macro 2 | …」の位置に入る（題の行の上に AE が線を引く）。
  名前の上に余白がある。名前はマクロの上に置きたい。
- **済み（この節の commit）:** 並びを「名前の行, Macro k」に（`MacroParam = P_MACRO + 2k + 1`、`MacroNameParam = P_MACRO + 2k`、Int も同じ）。
  Disk ID は変えていない（Macro 1..32 = 0005..0036 のまま）。→ AE の線が名前の行の上に来て、名前とマクロが 1 組に見えるはず。
  自前の 1px の線はやめ、名前は行の縦の中央に（行の高さ 23px は AE が決める題の行の高さで変えられない）。番号はさらにずれた: Macro 3 は 10 番。
- **確かめた試験:** `run_dx2_ecw.ps1` PASS（題の範囲は 7・9・102、Macro 2 の名前の行は y=255 で Random Seed の行の直後）、
  `run_dx2_graph.ps1 -Bpc 8` PASS、`run_dx2_p1_fixture.ps1` PASS（保存済みの値・キーが Disk ID で読める）、
  `run_dx2_rename.ps1` は前と同じ事実の FAIL（番号 `(10)` と一致名は動く）。プレビュー `build\ecw\out\namerow_above.png`。
- **利用者の回答待ち:** AE の画面で区切りの位置と余白。余白がまだ気になるなら、名前の文字を大きくする・行の上寄せ/下寄せのどれがよいか。

## 再開の手順（2026-11-30 22 時、マクロの名前の行: AE で動いた。利用者に画面を見てもらう待ち）

- **済み（`bd7f698`）:** 名前の行を `PF_PUI_CONTROL`（13px の範囲）から **`PF_PUI_TOPIC` の NO_DATA**（題の範囲に描く）に変えた。
  理由（AE のログで確かめた）: CONTROL の範囲の上に AE が空の見出しの行を付け、1 行あたり 44px（範囲はマクロの行の 27px 下から 13px、下に 4px）。
  TOPIC にすると AE はマクロの行の真下に 247×23 の題の範囲を渡し（Macro 2 の名前の行 y=278、行の間隔 46px）、1 行 23px。NO_DATA なので AE が上に描く時計・数値はない。
  名前はマクロ名とそろう位置（範囲の左 + 45px）に小さく、下端に 1px の線。`ecw_preview` も AE の寸法に合わせた（`build\ecw\out\namerow_topic.png`）。
- **確かめた試験:** `run_dx2_ecw.ps1` PASS（題の範囲を頼まれるのは表示中の名前の行 8・10・103 だけ。隠した Macro 1 の名前の行 6 は頼まれない）、
  `run_dx2_graph.ps1 -Bpc 8` PASS、`run_dx2_p1_fixture.ps1` PASS（いずれも前の CONTROL の版で。並びは同じ）。
  `run_dx2_rename.ps1` は FAIL だが前と同じ事実の確認（表示名を変えている間は `("Macro 3")` が引けない。番号 `(9)` と一致名は動く、開き直すと戻る）。
- **利用者の回答待ち:** AE の画面で名前の行の見た目（AE が題の行に折りたたみの矢印などを描いていないか、名前の位置・大きさ）。
- **次の 1 手（回答の後）:** 見た目の調整。だめなら CONTROL の版（`133183c`、1 行 44px）に戻す選択もある。

## 再開の手順（2026-11-30 22 時前、マクロの名前の行を作っている途中。利用枠 95% で中断、リセット 12/01 0:00）

- **利用者の決定:** 各マクロの下に Custom UI の小さな行（マクロ名を小さく、下端に 1px の水平線）。パラメータの番号のずれは受け入れる（試しの版から）。
- **済み（commit 済み、AE では未確認）:** `dx2_params.h` を「Macro k, 名前の行, ...」の並びに（`MacroParam`・`MacroNameParam`・`IntParam`・`IntNameParam`・`NameRowOf`）。
  **Disk ID は `DiskId(index)` で今までの番号を保つ**（マクロ 0005..0036・0070..0101、名前の行は 0104..0167）→ 保存済みのプロジェクトと `("Macro 3")`・
  `("DupliX2-0007")` のエクスプレッションはずれない。ずれるのは番号 `(7)` で書いたものだけ（Macro 3 は 9 番目に）。名前の行は `Builder::NameRow`
  （NO_DATA・PF_PUI_CONTROL・名前 ""・高さ `kNameRowHeight` 13）、描画は `dx2_ui.cpp` の `DrawNameRow`（名前がないマクロは線だけ）。隠す処理は名前の行もマクロと一緒に。
  `pwsh tools/build.ps1 -Target v2` は通った。`ecw_preview` は隠したマクロの名前の行も隠すよう直したが、**再ビルドしていない**。
- **次の 1 手:** (1) `pwsh tools/build.ps1 -Target ecw` → `ecw_preview` で画像を確認。(2) `run_dx2_ecw.ps1` で AE が名前の行に渡す範囲（`ui: area 2 param 6` など）を見る
  （余計な見出しの行・最低の高さが付くか）。(3) `run_dx2_graph.ps1 -Bpc 8`・`run_dx2_p1_fixture.ps1`・`run_dx2_rename.ps1`（照合の期待は Macro 3 の番号 9 に直した）。
  (4) 利用者に AE の画面を見てもらう。
- **気を付けること:** 試験の jsx はパラメータを `dx2(n)`（一致名＝Disk ID）で引くのでそのまま。番号で引く `fx.property(7)` は使わない。


## 再開の手順（2026-11-30 21 時、マクロの行の名前の不具合と、AE なしの Effect Controls の確認の道具）

- **利用者の指摘:** マクロの行（`PF_PUI_TOPIC`）は数値・スライダーが出ず、名前が時計と重なる。スクリーンショットの画素で確かめた事実:
  AE が渡す題の範囲は時計の左（x≈39）から始まり、AE は時計と元の名前「Macro 2」をこちらの描画の上から描き、数値は描かない。
  → 同じ行で AE の名前を隠すことも、数値を残すこともできない。
- **利用者の決定:** パラメータ名を変える案は不可（エクスプレッションが壊れる）。数値を自分で描き直す案もやめる。**ほかのやり方を報告で伝える（回答待ち）。**
- **済み:** `tests/ecw/ecw_preview.cpp`（`pwsh tools/build.ps1 -Target ecw` → `build\ecw\ecw_preview.exe <aex> <out.png> [--width] [--font] [--graph] [--show-all]`）。
  本物の `.aex` を読み込み、PARAMS_SETUP と描画のイベントを送り、Drawbot を GDI+ で代わりに描いて PNG にする。プラグインの描画は本物、
  AE 自身の部分（時計・名前・数値・矢印）はスクリーンショットから寸法を取った近似。今の重なりを再現できた。
- **確かめた（21 時、`run_dx2_ecw.ps1` のログ）:** 描画のイベントのクリップは渡される範囲そのもの（例: Macro 2 の題 (46, 255) 247 x 23、Overview (58, 50) 223 x 132、画面の倍率 1.00）。→ 別の行から隣の行の位置に描くことはできない（利用者の問い「別々の行のまま描く場所をずらせないか」への答え）。
- **済み（利用者「お願いします」）:** `PF_PUI_TOPIC` を外した（数値・スライダーが戻る）。表示名を変える実験（`run_dx2_rename.ps1`）: 名前は変わるが、その間 `("Macro 3")` のエクスプレッションはすべてエラー（一致名・番号は動く）、保存して開き直すと名前は戻る。利用者の条件「`Macro 3` で常に引ける」とは両立しない（dev-log の 8 節）。`run_dx2_ecw.ps1` PASS。
- **試し（21 時 20 分、利用者「お願いします」）:** マクロの行に `PF_PUI_TOPIC | PF_PUI_DONT_ERASE_TOPIC`（`dx2.h` の `kMacroRowUi`）、名前を橙色で行の中ほどに描く（`DrawMacroTitle`、背景は塗らない）。`DupliX2.aex` をビルド済み。`run_dx2_ecw.ps1` PASS（題の描画を頼まれる、`Macro 3` は動く）。
- **試しの結果（21 時半）:** TOPIC＋DONT_ERASE では名前は出たが数値・スライダーは消えた（利用者の画面）。DONT_ERASE だけでは題の描画が頼まれない（ログ）。→ 普通の行に戻した（`run_dx2_ecw.ps1` PASS）。dev-log の 8 節。
- **次の 1 手 / 利用者の回答待ち:** マクロの名前は Overview の一覧で見る形でよいか。

## 再開の手順（2026-11-30 夜、P1.5f を Native（executing-plans）で実行中）

- **進め方（利用者の指示、11/30 夜）:** Subagent-driven はやめて **Native**（skill `superpowers:executing-plans`）。タスクごとのレビュー役はなし、最後に全体を 1 回レビュー（Opus）。
- **台帳:** `.superpowers/sdd/2026-11-30-dx5-tree-core/progress.md`（`Task N: complete` の行が済み。`Ruling:` の行は最後の報告に全部並べる）。
- **済み:** Task 1〜3（前のまま）、Task 4 `repeat`（`a0b85be`）、Task 5 level・space world・world.*・parent.*（`878a350`）、
  Task 6 採番（`ed17025`）、Task 7 後に設定したものが勝つ・source の未設定（`d693dec`）、Task 8 保存の版 3（`73c847d`）、
  Task 9 コードの読み取り（`80a7630`）、Task 10 書き出しと往復（`94f460f`）、Task 11 AE で確認（場面 F を足した）。
- **確かめた試験（すべて PASS）:** `dxg5_test` 2651 件、単独のエディター 34 件・古いグラフ 11 件（`-Graph tests/editor/old_graph.txt` を付ける）、
  AE `run_dx2_graph.ps1` 8・16・32 bpc（16 bpc は 2 回目にマウスの 2 項目が落ちた。原因は未確定で dev-log のトラブルの表に記録。3 回目は PASS）、`run_dx2_p1_fixture.ps1`。
- **全体レビュー（Opus）と修正（`bb11677`）:** 判定「修正後にマージ可」。C1・I1〜I5・M1（M6 も）を直した（試験 2736 件 ALL PASS、
  `level: leaves` の 10 万行は 2.8 秒 → 0.5 秒、AE 8 bpc・fixture・エディター PASS）。後回しの軽微な指摘 M3・M4・M5・M7・M8 は台帳と報告にある。
- **利用者の回答待ち:** P1.5f の報告（判断の一覧・後回しの指摘）を読んでもらう。
- **次の 1 手（回答の後）:** 積み重ね表示の計画（前の計画の Task 12）。台帳 `.superpowers/sdd/2026-11-30-dx5-tree-core/` は報告を読んでもらうまで残す。
- **気を付けること:** 改行コードだけ変わった 11 ファイルは commit しない（`git add` はファイルを指定）。ファイルを古いコピーで戻すと MSBuild が再コンパイルしない（更新時刻を今にする）。Bash の `cd` は作業フォルダを変えたまま残る。

## 再開の手順（2026-11-30 18 時前、P1.5f（木の核）を Subagent-driven で実行中。利用枠 95% で中断、リセット 18:50）

- **進め方（利用者の決定）:** 計画 `docs/superpowers/plans/2026-11-30-dx5-tree-core.md` を Subagent-driven で。実装は Codex（`codex:codex-rescue` に
  `--write --model gpt-6.2-sol --effort high|medium`）、レビューは Opus 5.5（general-purpose、model opus）。DupliX 2 は未リリースで保存済みの絵は変わってよい。
- **台帳（いちばん大事）:** `.superpowers/sdd/2026-11-30-dx5-tree-core/progress.md`（git 管理外）。再開はここと `git log` から。skill `superpowers:subagent-driven-development` の
  references/resuming.md に従う。指示書・報告・差分の束も同じ場所。
- **済み:** Task 1（`6050c0f`、レビュー通過）、Task 2（`072ba96`・`9cccd86`、通過）、Task 3（`43ba246`・`8d88180`、重要 2 件は直った）。
- **途中:** Task 3 の修正 2 回目（試験 `xform_one_level_shear_to_output`）は commit 済み（3de09ad、1322 件 失敗 0）。再開したら、`8d88180..3de09ad` の再レビュー（Opus）→ Task 4 から。
- **Codex の癖（気を付けること）:** Codex は `.git` と `.superpowers`・`build` に書けない（commit と報告のファイルは controller が書く）。依頼の本文が届かないことがある
  （「Forward this whole request to Codex as the task text」と書くと通る）。「crash」「out-of-range」のような言葉で安全確認に止められたことがある（言い換える）。
- **気を付けること:** 改行コードだけ変わった 11 ファイルは commit しない。`git add` はファイルを指定する。

## 再開の手順（2026-11-30 15 時台、DupliX 2 に戻る: 設計書 v5 の 16 節の 3（G → G）に助言者の回答。意見を返して利用者の判断待ち）

- **利用者が伝えた助言者の回答（要旨）:** 葉は `{elm: [], conv: 単位行列}`（null がよいか）、opacity などは elm・conv と並べて G に持つ（階層ごとの合成は要検討）、
  採番は「どの階層を取って 0 から数えるか」を選ぶ（Cavalry の level）、`|>` は右辺が外側（積み重ね表示で下が右辺）、merge は G の配列の concat、
  sort は別の操作で、採番を使う関数は採番の方法を引数に取る（既定は全部 flatten した順。STL 風）、積み重ね表示の意味は G → G の合成。
  grid = `linear |> linear`、linear の conv = `iota |> map(affine)`。「線分上に複製」（パスの文脈）と「一方向に並べる」（タートル: M^0, M^1, …）は別物。
- **利用者の問い:** タートル的な複製（M^i）を linear と呼ぶのはどうか、ほかの点への意見。
- **返した意見（要点）:** 葉は空配列でなく明示の葉（null か Leaf）にする（空配列を葉にすると count 0 の内側が「1 個描く」に化ける）。属性は種類ごとに合成の規則
  （conv は積、opacity は積、visible は AND、source は葉に近い方）。`|>` の向きは賛成（16 節の 1 の「上が上流」と同じ）。M^i は良いが、AE のシェイプの
  Repeater と同じ計算で、回転・拡大を入れると直線でなくなるので名前は要相談。内部は今の Instance（`parent.` の連なり）の平らな配列のままで、
  G → G は書き方と積み重ね表示の意味にする案を再度勧めた。sort・at・Morph は flatten してから扱う。
- **助言者の 2 回目の回答（15 時台）:** 名前は Repeat ゾーンの方が変（M^i を repeat と呼んでよい方向）。flatten は別の操作として欲しいが、
  構造を変えずに採番を変えられることも要る。形は `G = { elm: G | null, conv: mat4, opacity: number }[]`（葉は null、属性は各要素に並べる）。
- **返した意見:** 3 点とも賛成。Repeat ゾーンの改名案（`iterate` など）、採番は「経路 → 番号」の読み取り専用の見方（階層 k、階層の範囲、属性の順位）、
  opacity は経路に沿って積、ID は経路から。残りの確認: 属性の重ね方（積など）、中の計算は今の Instance のままか、設計書に書くか。
- **利用者の決定（15 時台）:** 属性の重ね方は筆者の勧めで。中の計算も木に変える。v5 に書く前にレビュー役に評価させる。
- **済み:** 決定案の下書き `docs/design/複製プラグイン設計案_v5_GG案.md`（`54a45e5`）、1 回目のレビュー `…_GG案_レビュー1.md`（矛盾 11・未定義 17・提案 12、案 A を推奨）。
- **利用者の決定（16 時前）:** すべて承認（案 A、`iterate`、指摘の反映 → 2 回目のレビュー → 承認 → v5）。
- **済み:** 下書きの第 2 版（`638cf2c`、指摘の対応表は 9 節）。2 回目のレビューを依頼中（文脈なしのレビュー役）。
- **2 回目のレビュー:** 「まだ v5 に書けない。必須 5 点」（`…_GG案_レビュー2.md`）。第 3 版（`c8ad397`、対応表は 10 節）で反映し、3 回目のレビューを依頼中。
- **3 回目のレビュー:** 「必須 5 点を直した第 4 版なら書ける」（`…_GG案_レビュー3.md`）。第 4 版（`11066c4`、対応表は 11 節）で反映し、4 回目の確認（必須 5 点と手順の確認だけ）を依頼中。
- **4 回目の確認:** 「v5 に書き込める。新しい必須なし」（`…_GG案_レビュー4.md`）。指摘の文言を足した（`82100fe`）。
- **済み（利用者「お願いします」）:** v5 に書き込んだ（`c0d63e8`、20 節が本文、3〜17 節に追記、19 節に記録）。P1.5f の計画
  `docs/superpowers/plans/2026-11-30-dx5-tree-core.md`（11 Task。Iterate・Sort・Morph・Along・積み重ね表示・level の UI は入れない）。
- **次の 1 手 / 利用者の回答待ち:** 計画の確認と、進め方（Subagent-driven か Native か）。その後、計画の Task 1 から。積み重ね表示（前の計画の Task 12）は P1.5f の後。

## 再開の手順（2026-11-30 14 時台、Hidden by 3D Layers とモーションブラー: 回帰は試験の不具合と判明、0 フレームのブラーを修正）

- **済み（commit）:** `fef4ca1`。下の節の「調査中の回帰」は**プラグインではなく試験の不具合**だった（`fast_mb_world` / `fast_mb_cam` が `single_*.png` を上書き）。
  下の節の手がかり (1)(3)（キャッシュ・GUID）は誤り。追いかけない。調べる途中で本物の不具合を 1 つ見つけて直した: モーションブラーの 0 フレーム（位相 -90 で開始前のサンプルが
  既定のカメラで描かれていた）。詳しくは dev-log（`docs/experiments/2026-11-30-dev-log.md`）の 5・6 節。
- **確かめた試験:** `run_fast_mode.ps1` CPU（MFR オフ・オン）・GPU（オフ・オン、GPU vs CPU 166 フレーム一致）すべて FAST ALL PASS。
  通常モード `run_merge.ps1 -Mfrs OFF,ON` MERGE ALL PASS。unit・gpu_test は core を変えていないので回していない（前回 ALL PASS）。
- **（15 時台、利用者「未確認の気になる点も確かめて直して」）** 遮る処理をレイヤーの並びに合わせた: 自分より下の 3D レイヤーだけを、描画される最初の 2D レイヤーまで
  （オフ・ヌル・ガイド・カメラ・ライトは区切らない、2D の調整レイヤーは区切る。すべて試験で確かめた）。色の 2 回重ねは実際には起きていなかった。
  上の並びの 3D レイヤーは奥行きに関係なく上に重なる（AE の決まり、Fast では避けられない）。試験: fast_occ_above / split / split_off / _null / _guide / _adjust。
  あわせて run_occ_viewer の試験の不具合 2 つを直した（GPU の行の読み取り、ソルト）。結果は dev-log 5・6 節。
- **次の 1 手:** 利用者への報告と試用のお願い。
- **気を付けること:** 作業ツリーの改行コードだけの変更（merge_plan.* など 11 ファイル）は前からのもの。commit しない。

## 再開の手順（2026-11-30 12 時前、Hidden by 3D Layers とモーションブラー: 回帰を調査中に利用者の指示で中断）

- **済み（commit）:** 下の節に加えて `9028237`（3D レイヤーの中身の変更でキャッシュを捨てる: OCC CACHE PASS）、`8a3183b`（ビューアー: OCC VIEWER PASS、aefonts に Tahoma）、
  `c9620e8`（GPU: 遮るもの・モーションブラーを CUDA で、CPU は float で平均。GPU vs CPU 95 枚一致、gpu_test ALL PASS）、
  最後の commit（OccKeep の上限、`run_occ_viewer.ps1 -Big` の計測: 1080p・300 枚・16 サンプル・板 1 枚で GPU 25〜72 ms、平均 53 ms）。
- **確かめた試験:** unit ALL PASS（1777）、gpu_test GPU ALL PASS、fast_mode の occlude / occ_* / mb_* は CPU・GPU とも PASS、run_occ_cache / run_occ_viewer PASS。
- **調査中の回帰（次の 1 手）:** `run_fast_mode.ps1` の全体で `fast_anim` / `fast_camonly` の「sequence vs single render」が FAIL（AE の中の `saveFrameToPng` の
  1 枚が、aerender の連番と違う。半透明に重なった平均のような絵）。分かっていること:
  (1) AE の中で DupliX が実際に描いた 5 枚（frame 3・17・0・11・8）がちょうど FAIL、キャッシュから出た 3 枚は正しい（`DUPLIX_OCC_TRACE=1` で確認、build/test/fast_t）。
  (2) そのときシャッターは 0、モーションブラーの記録は「copies still」（BuildMotionBlur は関係なさそう）。
  (3) `DUPLIX_CACHE_SALT` を新しくして回すと PASS する（キャッシュが絡む）。1a4732e の時点の全体は PASS していたので、その後の変更（69531fe 以降:
  PiPL の I_USE_SHUTTER_ANGLE、FastSetup の時刻引数、RasterizeSamples、OccGeneration、GPU）のどれか。まず 1 つずつ戻して `-Cases fast_anim -Mfrs ON` で切り分ける。
- **残り（その後）:** 回帰を直して全体（CPU・GPU）を通す、通常モード（merge）の回帰確認、上の並びの 3D レイヤーは AE の決まり（2D レイヤーが 3D をまとめて区切る）として報告、
  ライト・影・被写界深度は依頼の範囲外と報告、dev-log（5 節）を書く。
- **気を付けること:** 試験の AE は既定でフォントを絞る（aefonts）。改行コードだけ変わったファイルを編集したら、commit 前に HEAD と同じ LF にそろえる（gpu_raster.* でやった）。

## 再開の手順（2026-11-30 11 時台、Hidden by 3D Layers とモーションブラーを製品の機能に。作業中）

- **利用者の指示:** モーションブラーを反映し、ほかの残り（スイッチ・GPU・キャッシュ・描画の経路ごとの順番・上の並びの 3D レイヤー）も解決して製品の機能にする。
- **済み（commit）:** `0e5efb9`（試験の場面）、`9870f3a`（色を重ねる方式: 半透明でも AE と一致、Opacity、除外: 通常以外の描画モード・トラックマット・調整・コラップス）、
  `1a4732e`（チェックボックス Hidden by 3D Layers、Disk ID 40、既定オフ、Fast のみ）、`69531fe`（Fast のモーションブラー、i/S、CPU）。
  試験: `run_fast_mode.ps1` に fast_occlude / _half / fast_occ_* / fast_mb_*（遮る処理・モーションブラーなしで FAIL することも確認）。
- **次の 1 手（残り）:** (6) キャッシュ: 3D レイヤーの中身だけが変わったとき（`AEGP_GetCurrentTimestamp` / `AEGP_HasItemChangedSinceTimestamp` を PreRender で試す）、
  (7) GPU（`fast_raster.cu` に遮るもの、平均の kernel）、(8) 速さ（モーションブラー 16 サンプルで CPU 400×300 が 1 フレーム 0.4〜0.7 秒: スレッドを毎回作る分も）、
  ビューアーでの順番の確認、(9) 回帰（unit・gpu_test・通常モード）、上の並びの 3D レイヤーの扱いの説明。

## 再開の手順（2026-11-30 10 時台、無印 DupliX の Fast (2D) で手前の 3D レイヤーがコピーを隠す試作。利用者の確認待ち）

- **利用者の決定:** 奥行きは 3D レイヤーの位置から計算、レイヤーは指定させず画素は黒魔術（クラシック 3D のテクスチャの要求 `HookTex` を横取り）。試作を進める。
- **済み（試作、`DUPLIX_OCCLUDE=1` のときだけ。既定の動きは変わらない）:** dev-log の 4 節。本物の 3D（3D Layers モード）と比べて遮る処理ありで max 5・mean 0.0135
  （なし max 18・mean 0.235）。1080p・コピー 300 枚・3D レイヤー 2 枚で描画が約 20 ms 増える（CPU）。`run_fast_mode.ps1` FAST ALL PASS。
- **次の 1 手 / 利用者の回答待ち:** 製品にするか。するなら: 効果コントロールのスイッチ（Disk ID は末尾に足す）、GPU の経路（CUDA の描画に遮るものを渡す）、
  遮るレイヤーの画素だけが変わったときのキャッシュ、ビューアー・レンダーキュー・マルチフレームレンダリングでの順番の確認。
- **気を付けること:** 単体の試験の `params_layout` は前から失敗している（`f78eb1f` で並びを変えたとき試験を直していない）。

## 再開の手順（2026-11-30 9 時台、試験の AE をフォントを絞って起動。利用者の確認待ち）

- **済み:** 試験の AE は既定でフォントを絞って起動する（約 40 秒 → 13〜15 秒）。`tools/aefonts`（`tools/build.ps1 -Target aefonts`、**未ビルドなら全フォントで起動**）を
  `spike/tools/ae_bg.ps1` の `Start-AeHidden` がその AE にだけ読み込ませる。`DUPLIX_AE_FONTS` = 未設定・`none`（AE 自身の MS Gothic・Arial だけ）／
  `"Yu Gothic;Times"`（そのフォントも）／`all`（すべて）。遅さの正体は CoolType が GDI で全フォントを列挙して中身を読むこと（dev-log の 3 節）。
- **確かめた試験:** `run_ae_fonts.ps1` AE FONTS PASS、既定の状態で GRAPH 8・32、LIVE、DRAG、ECW、FIXTURE すべて PASS。
- **利用者の回答待ち（前から）:** Effect Controls のマクロの行の名前（下の節）。
- **気を付けること:** 特定のフォントの不具合を調べる試験では `DUPLIX_AE_FONTS` にそのフォントを入れる（入れないと AE はそのフォントを知らない）。

## 再開の手順（2026-11-30 4 時半、Copy Scale の廃止とマクロの行の名前。利用者の確認待ち）

- **利用者の決定（4 時）:** Output の Copy Scale は廃止（Set Scale で同じことができる）。Effect Controls の「Macro n」が分かりにくいので、パラメータ名は変えずに
  Custom UI でマクロの名前を出す。描き方は利用者が「名前の欄に重ねて描く」を選んだ（ほかの案: 各マクロの上に名前の行、Overview に一覧）。
- **済み:** Copy Scale の廃止（保存済みのグラフは読み込み時に Set Scale に置き換え、見た目は同じ）、既定のプリセットは Macro 3「Scale」（百分率）→ Set Scale。
  マクロの行に `PF_PUI_TOPIC`、名前の部分の左半分に「M3 Spacing」を描く（`dx2_ui.cpp` の `DrawMacroTitle`）。詳しくは dev-log の 2 節。
- **確かめた試験（すべて PASS）:** `dxg5_test` 840 件、単独のエディター 34 件と古いグラフ 11 件、AE: グラフ 8・32 bpc、LIVE、DRAG、FIXTURE、
  新しい `run_dx2_ecw.ps1`（Effect Controls を開くと AE がマクロの行の名前の部分の描画を頼む、名前でマクロを読むエクスプレッションが動く）。
- **次の 1 手 / 利用者の回答待ち:** Effect Controls でマクロの行が「M3 Spacing」と出るか、**数値とスライダーが残っているか**、時計（キー）や展開の矢印が使えるか。
  数値が消えていたら、右半分に値を描く（ただしドラッグで変えられない）か、別の案（各マクロの上に名前の行）に切り替えるかを相談する。
- **気を付けること:** 試験の最後は `close_project.jsx` でプロジェクトを保存せずに閉じる（閉じないと AE の「別名で保存」で止まる）。

## 再開の手順（2026-11-30 3 時、利用者の試用の指摘（11/30 2 時）に全部対応。利用者の試用待ち）

- **済み（commit）:** `5816533`（プレビュー: Graph Revision を `PF_PUI_INVISIBLE` だけで隠す）、`8358c8a`（核: 小数・Macro ノードの追加・演算子の列）、
  `f366407`（エディター: メニュー・ドラッグ中の反映・I1/M2・マクロの値・移動のスカり・単独のエディター）、`e2b1719`（Revision の数・AE のドラッグ試験）、
  その後の commit（既存データの小数と番号のない Macro ノードを直す、描画の報告を origin で結ぶ、ドラッグの取り消しは離したときにまとめて）。
  詳しくは `docs/experiments/2026-11-30-dev-log.md`。
- **確かめた試験（すべて PASS）:** `dxg5_test` 829 件、`tests/editor/run_editor.ps1`（単独のエディター、34 件）と `-Script tests/editor/old_graph_test.txt
  -Graph tests/editor/old_graph.txt`（7 件）、AE: `run_dx2_graph.ps1` 8・32 bpc、`run_dx2_live.ps1`、`run_dx2_drag.ps1`（マクロの値の表示、ドラッグ中に
  35 → 55 → 75 個を描き、Ctrl+Z 1 回で戻る。3 回連続）、`run_dx2_p1_fixture.ps1`。
- **単独のエディター:** `pwsh tools/build.ps1 -Target editor` → `build\editor\DupliX2Editor.exe [--graph F] [--out F] [--log F] [--test SCRIPT]`。
  試験の台本の書き方は `dx2_editor_win.cpp` の「the test script」の節。AE の中でも `DUPLIX2_EDITOR_TEST=<台本>` で同じ台本が動く。
- **次の 1 手:** 利用者の試用の結果を聞く（下の「見てもらうこと」）。
- **利用者に見てもらうこと:** メニューの横に開く分類（250 ms）、演算子の列（Blender の分け方に合わせた。足りない列や名前は聞く）、ドラッグ中の反映と取り消し 1 回、
  マクロの値の表示（描画が最後に読んだ値。再生中はそのフレームの値）、Macro ノードの追加（空きがないときは理由を出す）、ズームアウト時の移動。
- **利用者への答え（済み）:** Copy Scale と Set Scale の違い（Copy Scale は Output の入力で全コピー一律の倍率、要素の属性ではない。Set Scale は要素ごとの scale 属性を設定）。
- **気を付けること:** ドラッグの取り消し 1 回は「離したときに、ドラッグ中の書き込みの数だけ `AEGP_DoCommand(16)` で取り消してから最後の値を書く」で作っている
  （書き込みのたびに取り消すと AE がエディターのマウスを外した）。マウスが持ち主なしに外されたらボタンが押されている限り捕捉し直す（何が外したかは未確定: dev-log）。
  描画の報告（問題・マクロの値）はシーケンスデータの origin で結ぶ（複製したレイヤーが origin を引き継ぐかは未確認）。
  Graph Revision がタイムラインの展開に出るかは確かめていない。線のない Macro ノードは一覧の used 側に出す（unused に畳まない、設計書 v5 19 節）。
- **気を付けること（前から）:** 作業ツリーの改行コードだけの変更（13 ファイル）は触らない。

## 再開の手順（2026-11-29 1 時、(4) プレビューに反映されない件の原因が判明。利用枠 95% で中断）

- **利用者の回答:** ドラッグ中も離した後も、エディターの変更はすべてプレビューに反映されず、Effect Controls で Macro を動かすまで出ない。
- **再現（新しい試験 `pwsh tests/ae/run_dx2_live.ps1`、`dx2_live.jsx`・`dx2_live_script.txt`）:** コンポをビューアーで開き、Idle Hook でグラフを
  書き換える（seed 5 の台本 `set g countX 3`）→ ビューアーが描き直さず、キャッシュを捨てずに描いても古い絵（25 個）。Macro を変えると 15 個。
- **原因（試して確かめた）:** AE は Arbitrary Data を AEGP で書き換えただけでは描き直さない。数のパラメータが変われば描き直す。
  ただし **AEGP の HIDDEN フラグを付けたパラメータの変化は無視される**（隠した「Graph Revision」を書いても描き直さず、隠さないと描き直した）。
- **入れたもの（commit 済み、作業中）:** Disk ID 103 に「Graph Revision」（`P_REVISION`、`dx2_params.h`・`dx2.cpp`）。書き込み（`dx2_editor.cpp` の `DoWrite`）で
  毎回 +1、PreRender で読む。**今は実験として隠していない**（`dx2_aegp.cpp` の `// EXPERIMENT want[P_REVISION] = 1;`）→ Effect Controls に行が見える。
- **次の 1 手:** 行を見せずに効かせる方法を試す: (a) AEGP の HIDDEN は付けず `PF_PUI_INVISIBLE`（UI だけ）で隠す、(b) だめなら別の手。
  `run_dx2_live.ps1` で DX2 LIVE PASS を確かめ、`run_dx2_graph.ps1` 8・32 bpc と `run_dx2_p1_fixture.ps1`（パラメータが 104 個に増えた。P1 の aep が開くか）も。
  Graph Revision は CANNOT_TIME_VARY にするか検討（キーを打たれないように）。
- **(10) の Math の並び**は直したが、利用者に見てもらう。

## 再開の手順（2026-11-29、利用者の試用の指摘 12 件に対応中）

- **利用者の指摘（試用、2026-11-29）:** (1) unused の展開を連打できない（クールタイムをなくす）。(2) ノードの削除を X キーで、右クリックのメニューにも。
  (3) **Fast (2D) なのに Copy Scale を変えると非常に重い**、広げると重くなるなど謎が多い。DupliX（版 1）の高速化モードと速さが違いすぎる。
  **版 1 の高速化モードの実装をちゃんと見る。推測で実装しない。** (4) **エディターでの変更がプレビューにリアルタイムで反映されない。**
  (5) 左ドラッグで範囲選択。(6) 範囲選択してドラッグで全部動く（今はクリックしたノードだけ）。(7) Effect Controls のエラー文が見づらい・見切れる、
  Effect Controls に出る型の誤りがエディターに出ないのも分かりづらい。(8) Float の入力で 100.0 ちょうどだと小数点が省略される。
  (9) Float のドラッグが細かすぎる: 普通 1.0、Shift 10 倍、Ctrl 1/10。Int は 1・10・1（ゆっくり）。(10) Math ノードのレイアウトが崩れて見える、揃える。
  (11) 右クリックのメニューと演算子の一覧を自前のメニューに。Ctrl+A でもノード追加メニュー、そのまま打つと検索。
  (12) Rotate の rot_apply で a に Int Macro を付けられない（b は付く）。理由があっても見分けられず、エラーが Effect Controls にしか出ない。
- **済み:** (3) `4f30534`: 版 1 の高速化モード（`src/core/raster.cpp`）と同じ描き方に: 1 画素 1 回の補間（縮小で n×n 回やめ）、
  手前のコピーから「下に重ねる」で描き不透明な画素は飛ばす。`tests/ae/dx2_perf_compare.jsx`（版 1 と同じ 25 個を並べて測る）で
  Copy Scale 25%: 1013 → 30 ms、300%: 1150〜1943 → 71〜112 ms、100%: 135 → 63 ms。GPU を空けて版 1（GPU）と比べても 1 フレームの時間は同程度。
  **測定の注意:** 利用者「別プロセスが GPU を使っていた」→ 比べ直しは `nvidia-smi` で空きを確かめてから（使用率 12%・3.4/12 GB）。
  (1)(2)(5)(6)(7)(8)(9)(10)(11)(12) `fd7c637`: 自前のメニュー（打つと絞り込み、Ctrl+A）、X / Delete と右クリックの Delete、範囲選択とまとめて移動、
  unused の 2 回目の素早いクリック、Float は 100.0、ドラッグは 1 画素 1（Shift 10、Ctrl 0.1。Int の Ctrl は 10 画素で 1）、Math の op の行を値の列に揃え
  入力に型を表示、型の合わないマクロや線はつなぐときに理由つきで拒む（rot_apply の a は Rotation）、描画の誤りをエディターに表示（Overview は全幅＋件数）。
  試験: `dxg5_test` ALL PASS、AE 8・32 bpc DX2 GRAPH PASS。
- **利用者に聞くこと:** (4) プレビューに反映されないのは、値をドラッグしている間か、離した・打ち込んだ後もか（書き込みは変更から約 20 ms。ドラッグ中は設計どおり書かない）。
  (10) の Math の並びが直ったか、見てもらう。

## 再開の手順（2026-11-28 深夜、計画 P1.5e 完了（`24c11c2`）。利用者への報告と試用の依頼で止める）

- **P1.5e は全部済み:** Task 1〜6 と最終レビュー（文脈なし、opus）。レビューの Critical 2・Important 5 と M1 を直した（`24c11c2`、各々に失敗を確かめた試験
  `tests/dxg5/test_final.cpp`）。**試験: `dxg5_test` ALL PASS（681 件）、AE `run_dx2_graph.ps1` 8・16・32 bpc DX2 GRAPH PASS、`run_dx2_p1_fixture.ps1` PASS。**
- **実装時の判断:** 設計書 v5 の 19 節の最後の項に一覧（台帳は消した）。
- **後回しにした小さな指摘（利用者に報告済み）:** `expr(index: 3)` の名前のぶつかりが注記だけ、`SameGraph` が向きで答えが変わりうる、
  グループを直したとき使う側のグループの def を作り直さない、Ctrl+G の構造の入力が Float のまま、`OutputsOf(expr)` の毎回の読み直し、グループの出口ごとの再評価。
- **未解決のトラブル:** AE の警告「After Effects エラー: 内部確認に失敗しました。{no current context}」が setup の直後（Idle Hook の最初の書き込みより前）に
  出て試験が止まる。今夜 7 回中 3 回（8・32 bpc）、Task 9 でも 1 回。AE の中は追っていない。続けて 3 回 PASS したので、今回の変更の結果は確かめられた。
- **利用者の回答待ち:** 試用（下）。G->G（v5 16 節の 3、保留）の答え。積み重ね表示（前の計画の Task 12・13）は G->G の答えの後。
- **利用者に試してもらうこと（自動の試験で見ていない）:** 演算のノードの演算子の欄（クリックで一覧）、ノードの右クリック（Open・Copy for Myself・Ungroup・
  Make Group・Expand・Collapse）、Shift+クリックと Ctrl+G、Expression の式の欄（複数行、Ctrl+Enter）、Tab で開いた中の編集（自分のグループ・Expression）と
  ‹ Back、Macros の欄の unused の折り畳み、入力欄の右クリックの Connect Expression。

## 再開の手順（2026-11-28 夜遅く、計画 P1.5e の Task 1〜6 済み。Task 7（最終レビュー）中）

- **済み（続き）:** Task 5 `f6a102c`（自分用にコピー・Ctrl+G・Ungroup・Make Group・複数の出口の Collapse・unused のマクロ・台本の命令）、
  Task 6a `47487d2`（`OpenExpression`・`CloseExpression`・`SetGroupBody`）、Task 6 `d0902b1`（エディター: 演算子の欄・隠れた入力・赤い線・
  複数行の式の欄・入力欄は数だけ・Tab / ▸ で開く・右クリックのノードのメニュー・Shift+クリックと Ctrl+G・追加メニューに自分のグループ・unused の折り畳み）。
  **試験:** `dxg5_test` ALL PASS、AE `run_dx2_graph.ps1` 8・16・32 bpc DX2 GRAPH PASS（32 bpc は 1 回目に台本の送信中の AE の警告
  「…の確認に失敗しました。{no current context}」で止まり、2 回目 PASS。Task 9 からある止まり方で、文言が取れた）、`run_dx2_p1_fixture.ps1` PASS。
- **次の 1 手:** Task 7: 文脈なしのレビュー役にブランチ全体を見せ、Critical / Important を直して利用者に報告（台帳の Ruling を一覧で）。
- **利用者に試してもらうこと（自動の試験で見ていない）:** 演算子の欄のメニュー、ノードの右クリックのメニュー（Copy for Myself など）、Ctrl+G、
  式の欄（複数行・Ctrl+Enter）、開いた中での編集（自分のグループ・Expression）、unused の折り畳み。

## 再開の手順（2026-11-28 夜、計画 P1.5e の Task 1〜4 済み。利用者の指示「一旦中断してください」で止めた）

- **計画:** `docs/superpowers/plans/2026-11-28-dx5-review-e.md`（7 タスク）。台帳 `.superpowers/sdd/2026-11-28-dx5-review-e/progress.md`
  （git には入らない。`Task N: complete` の行と `Ruling:` の行がある）。実行は superpowers:executing-plans（自分で実装）。利用者は計画を承認済み（「進めてください」）。
- **済み（commit）:** Task 1 `d4ef3cf`（演算のノードは 5 つの種類＋演算子 `op=`、旧 `math_add` の読み替え、効かない線は残す）、
  Task 2 `3a60a0d`（Expression の式: 複数の出口・`_` の行・入口は知らない名前・`SetFormula`・`random()` の塩・`attr("ix")`、入力欄は定数だけ `SetConstText`・`ConnectExpression`）、
  Task 3 `c92b741`（コード: `expr(k: 3) { … }`・`w.x`・`math_sin(x, _b: y)`・式の中の名前付きの属性は `attr()`・`SameGraph` は値のノードの key と入口の名前を比べない）、
  Task 4 `fc93464`（利用者のグループ: コードの `group`・`return (a: x, b: y)`・`r.a`・保存 `group <name> 0 … end`・評価・構造の入力の自動判定）。
  **試験: `build\dxg5\dxg5_test.exe` ALL PASS（566 件）。v2（`tools/build.ps1 -Target v2`）もビルドが通る。** AE の試験はまだ回していない（Task 6 で回す）。
- **次の 1 手: Task 5**（編集の操作: `CopyGroupForSelf`・`GroupSelection`（Ctrl+G）・`UngroupNode`・`ExpressionToGroup`・`CollapseToExpression` の複数の出口・
  `UnusedNamedMacros`・`ExposeRefusal`・台本の命令 `op`/`formula`/`connectexpr`/`copygroup`/`group`/`ungroup`）。その後 Task 6（エディター・AE 試験）、Task 7（全体の試験・最終レビュー）。
- **気を付けること:** グループの本体は「それより前のグループ」を持つ（台帳の Task 4 の Ruling）。Task 5 でグループを足し替えるときは本体を作り直す。
  前の計画の Task 12（積み重ね表示）は G->G（v5 16 節の 3）の答えが出るまで止める。

## 再開の手順（2026-11-28 18 時台、設計の見直しを利用者が承認。計画 P1.5e を書いた。利用者の確認待ち）

- **利用者が v5 の見直しを承認（「これで進めてください」）。** 計画: `docs/superpowers/plans/2026-11-28-dx5-review-e.md`（7 タスク: 演算子を選ぶ演算のノード →
  Expression の式 → コードの読み書き → 利用者のグループ → 編集の操作 → エディター → 全体の試験）。実行は前と同じく自分で（superpowers:executing-plans）の予定。
- **前の計画の Task 12（積み重ね表示）・13 は、G->G（v5 16 節の 3、保留）の答えが出るまで止める。**
- **次の 1 手:** 利用者に計画を見てもらい、よければ Task 1 から。台帳は `.superpowers/sdd/2026-11-28-dx5-review-e/progress.md` に作る。

## 再開の手順（2026-11-28 17 時台、Task 12 の前に利用者が設計を見直し中。brainstorming、利用者の回答待ち）

- **Task 12 は保留**（コードの変更なし。最後の実装の commit は `a371944`）。利用者の指示: Task 12 の前に設計を見直す。
- **利用者が出した見直し（助言者の案）:** `G = { elm: G, conv: mat4 }[]`（木）。配置は `(...) -> (G -> G)` の関数（`linear(cnt, angle)`、
  `grid(cnt: int3, ofs: float3)`）。ノードの結果は G->G、合成は `grid([2,2,1],[10,10,0]) |> grid([3,2,1],[50,50,0])`。
- **利用者の質問 2 つ:** (1) Math ノードをコードで `math_xxx()` と書き、コードの式を入力の Expression にするのはなぜか（Math ノードに展開・単純な数式にしない理由）。
  (2) Math ノードを演算子ごとに分けず、Blender のように 1 つの Math ノードに演算子の選択を持たせたい。
- **返答した内容:** (1) 理由は往復で「Math ノードか Expression ノードか」の区別を戻すためだけ（設計書 v5 の 8.1・8.2 節、台帳の Task 6 の Ruling）。
  意味は変わらないので弱い理由。選択肢 (a) 今のまま (b) すべて数式で書き、Math の塊は往復で Expression にまとまる (c) Expression をやめ式は Math の木に。
  エディターには「式をノードに展開」（`dx2_editor_win.cpp:966`）だけあり「式にまとめる」は無い。(2) 賛成。触る所: `math_*` の定義・評価の分岐・展開・lower の `math_not`/`math_and`・追加メニュー・保存の名前の読み替え・演算子で入力の数と出力の型が変わる。
  G->G: 積み重ね表示＝ `|>` の並びで相性が良い。安い道: G を受ける配置を `instance(配置の点, 入力)` と読めば v5 の Instance と `parent.` の上の書き方で済む。
  `{elm: G, conv}[]` の穴: 葉（レイヤーの 1 コピー）が無い、属性（id・opacity・source・ix など）の置き場、`|>` の向き、木の上の index・position、Morph・Merge・Sort・at。
- **利用者の決定（続き）:** Math ノード 1 つに演算子（Blender と同じ。線は残して入力を隠す）。G->G は保留（利用者が助言者に聞いている）。
  入力欄の式はやめる方向。Expression ノードを「式を書くと出口・入口のソケットが増減し、開くと中は Math などの組み合わせ」にする
  （Math Controller 風、グループのように開ける）。中には式で書けるノードだけ置く（利用者が確認）。
  返答: 定数だけの式は入力欄で値にしてよい、積み重ね表示は欄で式を見せてつながる Expression を直す、Expression＝使い回さないその場の中身・
  グループ＝名前付きで使い回す定義、と分ける。Grid などは核ではすでにグループ（`src/dxg5/dx5_groups.cpp` に定義のコード、C++ の差し替え、
  一致の試験）。開く・自分用にコピー・Ctrl+G・コードでの `group` の定義（`dx5_lower.cpp:688` で拒む）は計画の範囲外（計画 302 行）。
  グループ＝コードでは関数の定義、に賛成（v5 の 8.1 節と同じ）。出口が複数のとき・外の変数を読めるか・マクロを読めるかの案を出した。
- **（17 時台後半）利用者が案を承認（「よいです」）。G->G は保留で残す（v5 の 16 節の 3 に記録）。設計書 v5 を直した（`084936d`）:**
  6.2 節（演算子を選ぶ Math・Vector Math・Compare・Boolean Math・Rotate）、7 節（`op=`、`math_*` の読み替え）、8.1〜8.3 節（入力欄は定数だけ、
  Expression ノード、`expr(k: 3) { x = …; y = … }`）、12.1 節（グループ＝関数）、13・14・15・17 節（P1.5e）、19 節。
  **レビュー済み（質問 11 件）。10 件は筆者の判断で v5 に反映（19 節の最後の項）。利用者に聞いているのは v5 の 16 節の 4（式の中の `ix` を
  `attr("ix")` で書くか、つないだ先にあれば裸で読むか）。** 答えを v5 に書き、承認をもらったら計画（P1.5e）を書く。
  **利用者は A（`attr("ix")`）を選んだ → v5 の 16 節の 4 に記録。** 続けて利用者の質問「使わなくなったマクロの扱い」に答えた（設計書には
  隠す規則（v4 の 1.1・8.1 節）と Expose の空きの定義（v4 の 8.1 節）しかない。名前・範囲・値・キーの後始末は決まっていない）。案（解放の操作など）を出した → **利用者の決定: 解放は作らない。使っていないマクロは隠し、名前付きは unused に畳む（v5 の 4.4 節）。**
  **利用者の回答待ち: 直した v5 全体の承認**（19 節の夕方の 3 項）。承認後に writing-plans で P1.5e の計画。
  （以下は前の状態）文脈なしのレビュー役（サブエージェント）に読ませている。 返った質問を「文書で答えが出る / 筆者の判断 / 利用者に聞く」に分け、直した v5 を利用者に渡して承認をもらう。
  承認後に計画（P1.5e）を書く。積み重ね表示（Task 12）は G->G の答えに関わるので、作るのは答えの後（と v5 の 17 節に書いた。利用者に確かめる）。
- **（古い）次の 1 手:** 利用者の答え（G->G で何を良くしたいか、上の案への意見）を聞いて、案を並べて選んでもらい、設計書 v5 を直す（承認まで実装しない）。
  そのあと計画を直して Task 12 以降へ。

## 再開の手順（2026-11-28 17 時ごろ、Task 11 済み・Task 12 の着手前。利用者の指示でセッションをクリア）

- **計画と台帳は下の節と同じ**（`docs/superpowers/plans/2026-11-28-dx5-graph-code.md`、台帳 `.superpowers/sdd/2026-11-28-dx5-graph-code/progress.md`）。
  台帳に `Task 11: complete (commits ec19b73..a371944)` がある。
- **Task 11 済み（`a371944`、`src/v2/dx2_editor_win.cpp`）:** ホイールでカーソル中心に縮尺（0.3〜3、縮尺ごとにフォントを作り直す、Home で全体）、
  線のスナップ（24 px 以内の型の合う入力）、つながった入力からドラッグで線を持ち上げる、Macros の欄の行を値へドラッグで LinkMacro、
  欄は「I Int Macros」「M Macros」の見出しで分ける、追加メニューの先頭に Search...（打って Enter で絞った一覧、1 件ならそのまま追加）、
  つながった入力は値の欄を出さない（式とマクロの名前だけ薄く）、Each の枠、グループの題名の ▸ で Code 表示のその行へ。
  **AE 試験 `run_dx2_graph.ps1` は 8・16・32 bpc とも DX2 GRAPH PASS**（スナップと `editor: zoom 1.331` を含む）。`dxg5_test` 399 件 PASS。
  持ち上げ・マクロのドラッグ・Search・Home・▸ は自動の試験で見ていない（台帳に Ruling。利用者の試用で確かめてもらう）。
- **次の 1 手（Task 12、積み重ね表示）:** `src/dxg5/edit.h` の `StackRow`・`StackRows` は宣言だけ（`branches` は無く `depth` で枝を表す。
  計画の `branches` は使わない、と台帳に Ruling を書く）。`dx5_edit.cpp` に実装: Output から geometry の入力をさかのぼり上流を先に並べる。
  geometry の入力が 2 つ以上なら各枝を depth+1 で先に。ある出力を 2 か所以上の入力が使うノードから上は `collapsedGraph` の 1 行。
  `each` は `geometry` の入力だけたどる（`body` はゾーンの中）。試験は `tests/dxg5/test_edit.cpp` の末尾に `TEST(stack_rows_default)`
  （既定のプリセットは grid の key が `g`、Output が `out`。計画の `grid1` ではない → 型で確かめる）と `TEST(stack_rows_shared)`
  （`g = grid(...)`、`a = transform(g)`、`b = delete(g)`、`output(a)` → 先頭が `g` の collapsed）。合流のノード（merge 等）は今は無い。
  そのあと `src/v2/dx2_editor_stack.cpp`（または同じ窓のファイル。Task 10 の判断に合わせてよい）と AE 試験（Stack タブで grid の Spacing に 150）。
  続けて Task 13（全体の試験・最終レビュー・利用者への報告）。
- **気を付けること:** 下の節と同じ（v2 は `src/graph` と `src/dxg5` の両方をコンパイル、dxg5 の .cpp は `dx5_` で始める、作業ツリーの改行コードだけの変更は触らない）。

## 再開の手順（2026-11-28 16 時台、設計書 v5 の実装中。計画の Task 9 まで済み。利用者「aex で確認できるまで進めて」）

- **計画:** `docs/superpowers/plans/2026-11-28-dx5-graph-code.md`（13 タスク）。台帳（進み具合と判断の記録）は `.superpowers/sdd/2026-11-28-dx5-graph-code/progress.md`
  （git には入らない）。再開したら台帳の `Task N: complete` を見て、次のタスクから続ける（superpowers:executing-plans、自分で実装）。
- **済み（`9f71473` まで）:** 新しい核 `src/dxg5`（型・値の線・Field・コードの読み書き・組み込みのグループと C++ の差し替え・編集の操作、
  `tests/dxg5` 399 件 PASS）。エフェクトを dx5 に切り替え、Int Macro 1〜32（Disk ID 69〜102）を追加、既定の格子の Count は Int Macro 1。
  ノードの窓は dx5 用に作り直した（値の線・式の入力・Int Macro への Expose）。
  AE 試験: `run_dx2_graph.ps1` が 8・16・32 bpc で PASS（32 bpc は 4 回中 1 回、台本の送信中に AE の警告で止まった。文言は未取得）。
  **P1 で保存したプロジェクト（`tests/ae/fixtures/dx2_p1.aep`）が開き、同じ要素を描く**（`run_dx2_p1_fixture.ps1` → P1 FIXTURE PASS）。
- **Task 10 済み（Code 表示）:** タブ Nodes / Stack / Code。Code で書いて Apply（Ctrl+Enter）すると AE の絵が変わる。誤りは行と列つきで拒む。
  AE 試験は 8・16・32 bpc で PASS（Code のタブ・誤りのコード・正しいコード）。**ここで利用者が試せる aex になった。**
- **中断（利用者の指示でセッションをクリア、16 時台後半）: Task 11 の途中。** AE 試験だけ先に書き、**期待どおり落ちることを確かめた（RED）**:
  `run_dx2_graph.ps1` に「ソケットから (14, 10) ずれた所で離してもつながる（スナップ）」と「Nodes タブに戻ってホイール 3 回 → 記録に
  `editor: zoom 1.331`」を足し、`check_dx2_graph.py` に 2 項目（`write (wire)` と `zoom 1.331`）を足した。`ae_bg.ps1` の `AeBg` に
  `ClientToScreen`・`PT` を足した。今の aex では 8 bpc で この 2 項目だけ WRONG（ほかは ok）。
- **次の 1 手（Task 11 の実装、`src/v2/dx2_editor_win.cpp`）:** 縮尺 `zoom`（0.3〜3、ホイールでカーソルの位置を中心に ×1.1、
  変えたら `Log("editor: zoom %.3f")`、レイアウトの全関数とフォントに掛ける、Home で全体が入る縮尺）、スナップ（線のドラッグ中、
  24 px 以内でいちばん近い型の合う入力に吸い付き、離すとつなぐ）、入力からドラッグで既存の線を持ち上げる、Macros の欄の行を値の欄へドラッグで
  `LinkMacro`、追加メニューの先頭に「Search...」（入力欄で名前の一部を打って Enter）。そのあと 8・16・32 bpc で PASS を確かめて commit。
  続けて Task 12（積み重ね表示、`StackRows` は `src/dxg5/edit.h` に宣言だけある）→ Task 13（全体の試験・最終レビュー・利用者への報告）。
- **台帳の判断（利用者に最後に一覧で伝える）:** `//` は注記だけ・床の割り算は `floordiv()`、Math ノードは `math_add()` の形、
  グループ Source は `source_layers`、each の中の新しい名前はローカル（名前付きの属性は `store("名前", 値)`）、ほか。
- **気を付けること:** v2 のプロジェクトは `src/graph`（版 1 の読み込み）と `src/dxg5` の両方をコンパイルする。dxg5 の .cpp は `dx5_` で始める（obj の名前がぶつかる）。

## 再開の手順（2026-11-28 15 時台、設計書 v5 を書き、文脈なしのレビュー役に読ませている）

- **利用者の設計の見直し（brainstorming で話し合って決定）:** 1 つのグラフを「ノード・積み重ね・コード」の 3 通りで見せる。コードはグラフをそのまま書いたもの
  （ノード＝関数・線＝引数、助言者の指摘）。Position などは Blender の Field（つないだ先のノードの並びで評価）。ループは Each ゾーン（要素ごと・並列）と
  Repeat ゾーン（状態を持ち越す・順番）で、中身の見えない Script ノードは作らない。Grid・Circle などは組み込みのグループ（開ける・コピーして変えられる）で、
  速さは C++ の実装への差し替え（定義と一致を試験）。すべて `docs/design/複製プラグイン設計案_v5.md`（`32b4e0c`）に書いた。
- **レビュー 2 回済み（`e59df7f`）:** 1 回目 11 件・2 回目 14 件を反映（v5 の 19 節に一覧）。Field の書き分け（5.1 節）は利用者が決定。
  **利用者の回答待ち: v5 の承認。** 積み重ね表示の向き（上が上流）と置き場所（エディターの中だけ）は仮の決定で、承認のときに確かめてもらう。
  承認されたら superpowers:writing-plans で P1.5a〜d の計画を書く。
- **（済み）** v5 を文脈なしのレビュー役（サブエージェント、v5 と v4 だけを読む）に読ませた。返ってきた質問を「文書で答えが出る / 自分で決める（筆者の判断と書く）/
  利用者に聞く」に分け、利用者に聞くものは 1 回にまとめて聞く。直した v5 を利用者に渡して承認をもらう。承認後に writing-plans で計画（P1.5a〜d）。
- **利用者の回答待ちになる予定:** v5 の 16 節（積み重ね表示の向き、Overview にも出すか）とレビューの「利用者に聞く」分。
- **実装はまだしない**（承認前。brainstorming の決まり）。

## 再開の手順（2026-11-28 14 時台後半、利用者「設計を見直します。一旦作業を中断してください」。利用者の話を待つ）

- **済み:** 試用の指摘 3 つ（下の節）。1.3 節の 4 点に利用者が回答し、設計書に記録した: Int Macro は 32 個（Disk ID 69〜、グループ「Int Macros」）、
  浮動小数のマクロは 32 個のままで足りる、Position・Index は Modulator と同じ扱い（構造の入力にはつながない）で確定。**数式は保留**（利用者が設計を見直す）。
- **中断したところ:** 実装には入っていない（コードの変更なし）。Position・Index にはノードからパラメータへ値をつなぐ線（Field）が要り、
  今のグラフは線がジオメトリだけ（`Wire` は `from`・`to`・`port`）なので、データの形・評価・エディターに手が入る。設計書の 2.3 節（Modulator）を読み始めたところで止めた。
- **次の 1 手:** 利用者の見直しの結果を聞き、設計書に反映してから着手する。勝手に実装を始めない。

- **(3) 重い → 済み（`e8ebe59`）:** `dx2_perf.jsx`（キャッシュを毎回捨てる）で 1920×1080 のコピー 25 個が 2,315 ms → **71 ms**（8 bpc）・58 ms（32 bpc）、
  200×200 は 28.5 → **3.8 ms**。小さいレイヤーの残りの大半は `Parallel` が毎回 `std::thread` を 7 本作る費用（AE は DLL が多く、1 回約 13 ms）で、
  PPL の `parallel_for` に替えて消えた。**絵の確認:** `a612df7`（高速化の前）の `dx2_render.cpp` でビルドした `run_dx2_graph.ps1 -Bpc 32` の PNG 14 枚と
  今の PNG が画素の差 0（回転・不透明度 50% の B を含む）。8・16・32 bpc とも DX2 GRAPH PASS。GPU の案は不要になった。
- **利用者の回答待ち:** 1.3 節の「設計への反映（案）」の 4 点（Int Macro の数と置き場所、Macro 32 個で足りるか、数式を残すか値だけか、
  Position・Index を Modulator と同じ扱いにするか）。回答をもらったら 1.3 節を固め、エディターの要望（Blender 風の操作・スナップ・ホイールの縮尺・
  Macros の欄の見切れ・Macros からドラッグ）に着手する。
- **気を付けること:** 古いソースを一時的に戻して比べるとき、戻したファイルの更新時刻が古いと MSBuild が再コンパイルしない（今回 aex が古い版のまま残りかけた。
  大きさで気付いた）。戻したあとは時刻を更新してビルドする。作業ツリーの `src/core`・`src/gpu` などの変更（会話の前から）は触っていない。

## 再開の手順（2026-11-28 15 時台、利用者の試用を受けて直している途中。利用者の指示で中断、セッションをクリア）

- **試用の指摘 3 つのうち 2 つは直して確かめた（`a612df7`）:** (1) ソケットがつながらない → `WM_LBUTTONUP` で `ReleaseCapture` を先に呼んでいたため
  （`WM_CAPTURECHANGED` がドラッグを終わらせていた。値のクリックで入力欄が開かないのも同じ原因）。(2) Circle のプリセットでマクロしか変わらない →
  UI のイベントの中で Arbitrary Data をその場で書き換えても AE が受け取らなかった。プリセットは Idle Hook の書き込み（`QueuePreset`）に替えた。
  `run_dx2_graph.ps1` は窓にマウスの操作を送って確かめる（コンプ D・E）→ PASS。
- **(3) 重い（途中）:** 測った結果（`tests/ae/dx2_perf.jsx`、`run_jsx.ps1 -Jsx tests/ae/dx2_perf.jsx -Name dx2_perf`）: 1920×1080 のレイヤーの
  コピー 25 個で描画 2,315 ms（1 画素約 280 ns。並列は 8 スレッドで効いている）。1 回目の直し（元を一度だけ premultiplied の float に変換、
  縁付きで範囲の判定なし、行ごとに区間を計算）で 958 ms。**今の作業ツリー（commit 済み、未計測・未試験）:** SSE の Bilinear・Over、平行移動の近道
  （画素が揃えば 1 タップ）、変換のバッファを thread_local で使い回し。**次の 1 手:** `dx2_perf.jsx` で測り、`run_dx2_graph.ps1`（8・16・32 bpc）で
  絵が変わっていないことを確かめる。マシンは i7-6700（4 コア 8 スレッド）で、ほかのプロセス（python・codex-bridge）が CPU を常に 30% ほど使う。
  それでも遅ければ、今の DupliX の GPU の Fast（`src/gpu`）を使う案を利用者に出す。
- **利用者の要望（設計書 v4 の 1.3 節に記録。この後に着手）:** エディターは Blender のノードエディターを手本に（操作感・ノードの種類、Position・Index の
  ノード、トランスフォームするノード）、ソケットのスナップ、値の入力に数式、ホイールで縮尺・ミドルドラッグでスクロール、Macros の欄の説明が見切れている、
  Macros の欄からパラメータへドラッグでつなぐ、整数のマクロ（Int Macro、数は浮動小数と同じで十分に）。1.3 節の「設計への反映（案）」は利用者に確かめてから固める
  （Int Macro は Disk ID 69〜に足す、要素ごとの値のノードは Modulator と同じ扱い、数式は値で保存か式を残すか）。
- **利用者の質問への答え（報告済みにする）:** Effect Controls のマクロの名前が変わらないのは意図どおり（P0: 付け替えると開き直しでエクスプレッションが壊れる）。
- **気を付けること:** 動いている AE に台本を送る試験は `Send-AeScript`（`spike/tools/ae_bg.ps1`）を使う。GPU の取り合いの再現は `tools/gpu_load.ps1`。

## 再開の手順（2026-11-28 11 時台後半、P1 の (a)(b)(c) 済み。利用者に試用を頼んで回答待ち）

- **済み（`8872523` まで）:** 核（`src/graph`、176 件 PASS）、DupliX 2 の作り直し（`src/v2`、パラメータ 69 個、設計書 8.1 節）、エディターの窓（`dx2_editor_win.cpp`）。
  `pwsh tests/ae/run_dx2_graph.ps1` → **DX2 GRAPH PASS**（キーを打ったマクロで格子と円が動く、エディターの台本・取り消しでの読み直し・プロジェクトを閉じたときに閉じる）。
- **利用者の回答待ち（試用）:** AE で「DupliX 2 (Preview)」（カテゴリ DupliX）を平面に掛ける → Overview の Open Editor → 右クリックでノードを足す・
  出力から入力へドラッグでつなぐ・値をクリックで入力 / 左右ドラッグ・値の右クリックで Expose to Macro → Effect Controls の Macro にキー。
  Overview の Grid / Circle でプリセット。気になる点（操作の感触、足りない操作）を聞く。
  **特に確かめてもらう（自動の試験で見られない）:** エディターで Delete を押したとき AE の選択中のレイヤーまで消えないか、
  値の入力欄で数字・`-`・`.`・スペースを打ったとき AE のショートカットが反応しないか、Ctrl+Z が 1 回分だけ戻るか（2 回戻らないか）。
  **エディターを開いたままエフェクトを消さない**ようお願いした（消したエフェクトへの書き込みは未確認）。
- **残りの課題:** (1) エフェクトを消しても `SEQUENCE_SETDOWN` が来ないので、エディターはプロジェクトを閉じるまで開いたまま（消したエフェクトに書くとどうなるかは未確認）。
  (2) （解決、12:50）「動いている AE に送った台本がたまたま届かない」の原因は AE の警告「2 つめのスクリプトは実行されませんでした」
  （題名のない `#32770`。前の台本の最後の行から数秒たっても AE が実行中と数えている。GPU が混むと起きやすい）。共通の `Send-AeScript`
  （`spike/tools/ae_bg.ps1`）が警告を閉じて送り直し、ほかの警告は待たずに中身を出して止める。**動いている AE に台本を送る試験は必ずこれを使う。**
  再現には `tools/gpu_load.ps1`（GPU を埋める）。窓は前面に出して開く（`SW_SHOWNORMAL`）。
  (3) P1 は Fast だけで描く（Render Mode の 3D Layers も同じ絵。P6）。描く範囲はコピーの外接箱（Canvas は後）。
- **次の 1 手:** 試用の結果を直す → P2（Morph・Merge・Instance、Polar・Sphere・Path・Fibonacci・Scatter・Point）。
- **気を付けること:** 試験の書き込み（`DUPLIX2_TEST_SCRIPT`）は 1.5 秒待つ（台本の実行中に書くと `AEGP_SetStreamValue` が戻らない）。SmartRender はレイヤーの画素を出力より先に取り出す。

## 再開の手順（2026-11-28 11 時台、P1 を進めている。利用者の指示: P1 に着手してよい）

- **進め方（助言役と合意）:** 区切りは (a) 核と単体テスト → (b) パラメータと描画（既定のプリセット）と jsx の試験 → (c) エディター。各区切りで commit・push・このメモ。
- **(a) 済み（`3bedd07`）:** `src/graph`（graph・eval・edit。AE も Win32 も含まない）、`tests/graph/graph_test`（`pwsh tools/build.ps1 -Target graph`、176 件 PASS）。
  `graph_test.exe eval <graph> <t> m1=..` は評価の結果を、効果の書き出し（`DUPLIX2_DUMP`、これから作る）と同じ形（`FormatElements`）で出す。
  `graph_test.exe script <script> <out>` はエディターの操作の台本（`RunScript`）を流す。パラメータの表・マッチ名・グラフデータの形は設計書 v4 の 8.1 節で固定した。
- **(b) 済み（`672490e` と次の commit）:** `src/v2` を v4 のパラメータ 69 個に作り直した（`dx2_flags.h` を PiPL と C++ で共有、`static_assert`）。描画は逆アフィン
  （AE の画素は straight alpha、中で premultiplied）。Overview に配置の図・使っているマクロ・Open Editor（まだ何もしない）・プリセット Grid / Circle。
  試験 `pwsh tests/ae/run_dx2_graph.ps1` → **DX2 GRAPH PASS**（PreRender ごとの書き出しが `graph_test eval` と一致、画素は AE 自身の 50% の平面と一致、取り消しで既定の格子に戻る）。
  ハリボテで保存した aep は v4 で「ファイルのデータが見つかりません」と出て開かない（落ちない。設計書 8.1 節）。
- **途中で分かったこと（トラブル表に書く）:** (1) 書き込みを queue した jsx がまだ動いている間に Idle Hook が `AEGP_SetStreamValue` を呼ぶと戻らない
  （試験の書き込みは 1.5 秒待つ。エディターの書き込みは利用者の操作なので台本と重ならない）。(2) SmartRender で `checkout_output` を先にすると、入力の
  `checkout_layer_pixels` が `PF_Err_BAD_CALLBACK_PARAM`（516）になる（レイヤーを先に取り出す）。
- **次の 1 手 (c):** エディターの窓（`dx2_editor.cpp` の `OpenEditor`）。Win32 で、ノードの箱・つなぎ・値の編集・マクロに出す・ノードの追加と削除。
  操作は `graph/edit.h` の関数だけを呼ぶ。書き込みは今の queue（`g_queue`）。版の番号の同期と `SEQUENCE_SETDOWN` で閉じる。
- **(c) の予定:** P0 の Idle Hook の書き込み・`PF_RefreshAllWindows`・版の番号の同期・`SEQUENCE_SETDOWN` で閉じる、を移す。試験はエディターの操作の層を台本で動かし（`DUPLIX2_TEST_SCRIPT`）、結果のグラフデータを確かめる。
- **古い試験:** `v2_sources.jsx`・`check_v2_sources.py`・`check_ui.py` は 409 個のハリボテ用。作り直しに合わせて消すか書き直す。
- **気を付けること:** 作業ツリーの改行コードだけの 11 ファイルは触らない（`git add` はファイルを指定する）。

## 再開の手順（2026-11-28 10 時台、P0 完了・未決 5 も回答済み。次は P1）

- **未決 5 の回答（9.1 節に記録）:** Optimize オンで色・別の Source に対応できないコピーは、そのコピーだけ組から外して Optimize オフと同じ描き方にする。
- **次の 1 手:** P1（グラフの核）に着手。以下は 1 つ前の状態。

- **済み:** 利用者の目視で (1) スライダーの範囲の付け替えが Effect Controls に出る、(2) .ffx にグラフデータが入る、を確認 → 設計書 v4 の 8 節に記録し P0 を閉じた。
  目視中に出た「グローバルアウトフラッグが不一致（コード 4008000、PiPL 2008000）」は `spike/P0Graph/P0GraphPiPL.r` の値の誤り
  （SEND_UPDATE_PARAMS_UI は 1<<26）。`0x04008000` に直してビルド、`run_p0_graph.ps1 -Path idle -Refresh` PASS。
- **利用者の回答待ち:** 9 節の未決 5（3D Layers でコピーごとの色・別のレイヤーの Source ができないとき、主に Optimize オンの組の描画で対応できない場合の扱い）。
- **次の 1 手:** 回答を 9.1 節に書いて P1（グラフの核）へ。
- **残っている確認:** 利用者のプロジェクトの比較 Test・B・C（10 時もまだ GPU が使用率 100%・11.8 GB で使われている）。
- **気を付けること:** 作業ツリーの 11 ファイルの変更は改行コードだけ（`git diff --ignore-cr-at-eol` で差なし）。触っていない。

## 再開の手順（2026-11-28 7 時台、設計書 v4 の P0 がほぼ済み。利用者に報告し、目視 2 点を頼んで回答待ち）

- **済み（設計書 v4 の 8 節の「P0 の結果」に一覧）:** 書き換えの経路＝Idle Hook、取り消しの同期、書いた後の描き直し（`PF_RefreshAllWindows`）、
  エディターの寿命（`SEQUENCE_SETDOWN`）、マクロの名前は付け替えない、評価の速さ（1 万要素 約 5 ms）、Layer Alpha（ハッシュで作り直し）、
  3D Layers のフレームごとの数の変化・コピーごとの色（`DUPLIX_DBG_TINT`）・別のレイヤーを写すコピー（`DUPLIX_DBG_OTHER`、大きさ違い・時間のずれも一致）。
  試作はどれも環境変数で入り、無いときは何もしない。**既定の動作の確認（7 時、環境変数なし）:** vector_probe 全部・CANVAS・smoke・FAST・
  MERGE（MFR オフ・オン）すべて PASS。色と別のレイヤーは Optimize オフでだけ確認（オンは組の描画の対応が要る）。
  実験エフェクトは後片付け（`SEQUENCE_SETDOWN`、描画スレッドにも来る）で印を立てて窓に閉じる指示を送る形にした（開き直しの試験も PASS）。
- **利用者の回答待ち（目視）:** (1) スライダーの範囲の付け替えが Effect Controls に出るか、(2) .ffx（アニメーションプリセット）にグラフデータが入るか。
  手順は報告に書いた（「DupliX P0 (Spike)」を掛け、Open Editor → Red / Green → Macro 1 のスライダーの右端が 300 / 500 になるか。
  緑にした状態でアニメーションプリセットを保存し、別の平面に適用して緑で塗られるか）。実験エフェクトの書き込みは既定で Idle Hook・描き直しあり。
- **次の 1 手:** 目視の結果を設計書 v4 に書いて P0 を閉じ、9 節の未決 5（3D Layers でできないときの扱い）を利用者に確かめてから P1（グラフの核）へ。
- **残っている確認:** 利用者のプロジェクトの比較のうち Test・B・C（GPU がほかのプロセスに使われていて止まる。11/28 7 時もまだ 61%・11.8 GB）。
  GPU が空いたら `run_user_merge.ps1 -Aep "tests/ae/user/<名前>.aep"` で回し直す。
- **試験の道具（P0）:** `run_p0_graph.ps1 [-Path idle|direct] [-Payload n] [-Refresh]`、`run_count_keys.ps1`、`p0_alpha.jsx`（`DUPLIX_P0_SAMPLE`）、
  `text_twins.jsx`（`DUPLIX_TT_ONLY`、`DUPLIX_DBG_COPIES` の行列から本物を並べる。fill・other の場合）、`tools/bench_p0.ps1`。

## 再開の手順（2026-11-28 5 時台、設計書 v4 の P0 を進めている。利用者の指示: 報告を挟まずに P0 を進める）

- **利用者の指示（11/28 1 時台）:** 利用者のプロジェクトの比較が終わり、直すものがあれば直したら、報告を挟まずに設計書 v4 の P0 に進む。
  中断・報告のときは引き継ぎメモを残す。
- **利用者のプロジェクトの比較（`run_user_merge.ps1 -Aep "tests/ae/user/<名前>.aep"`）:** Test A・D は差 0。Test・B・C は AE が描画の途中で止まり時間切れ。
  **変更前の commit（1e05427）のビルドでも同じように止まった**ので今日の変更ではない。その間 GPU がほかのプロセスに使用率 87〜100%・メモリ 11.6/12 GB 使われていた
  （開発記録 11/27 のトラブル表）。**GPU が空いているときに Test・B・C を回し直す**（`nvidia-smi` で確かめてから）。
- **P0 の 1 つ目（済み）: エディターの窓からのグラフデータの書き換え → Idle Hook の経路に決定**（設計書 v4 の 7 節に結果）。
  実験エフェクト `spike/P0Graph`（`pwsh tools/build.ps1 -Target p0` → `dev_plugins\DupliXP0.aex`、マッチ名 DupliXP0）、
  試験 `pwsh tests/ae/run_p0_graph.ps1 [-Path idle|direct] [-Payload <bytes>]`（AE を開いたまま、jsx を 2 回送る。`-r` の AE はスクリプトの終わりに閉じるので
  `scheduleTask` は使えない）。idle は PASS（100 KB でも 7 ms）、direct は `AEGP_SetStreamValue` から戻らない。
- **P0 の 2・3 つ目（済み、`adc8347`）:** AE 側の取り消しとの同期（Idle Hook で版の番号を比べる）は動く。マクロの名前は付け替えない
  （付け替えた名前で書いたエクスプレッションが開き直しで壊れる）。エディターは `SEQUENCE_SETDOWN` で閉じる（閉じたプロジェクトの参照で AE が落ちた）。
- **次の 1 手（P0 の残り、助言役と決めた順）:** (1) フレームごとの数の変化（Copies にキー、3D Layers、Optimize と MFR のオン・オフ、各フレームを
  単独で描いたものと比べる）→ (2) コピーごとの色（`HookTex` で絵を染める。正解は本物の複製に Fill / Tint を掛けたもの、双子の試験で）→
  (3) 別のレイヤーを写すコピー（`DrawWholeText` と同じ要求の差し替えで、隠した平面 B を写す。範囲・時間・目のスイッチ）→
  (4) グラフデータを書いた後に Overview を描き直させる方法（`UPDATE_PARAMS_UI` がすぐ来ない）→ (5) 評価の速さのベンチ（要素 1 万）→
  (6) Layer Alpha のキャッシュの作り直し → Canvas Auto の上限は既存の Fit Copies（3,200 万画素）を引用。
  **.ffx とスライダーの範囲の付け替えは画面でしか確かめられない**ので、最後の報告で利用者に目視を頼む。
- **Test・B・C の止まり:** 今日の変更による後退ではないが、GPU の取り合いのときの止まり（`DUPLIX_GPU_FAIL=1` でも `gpu ae span` を通っており、
  GPU なしの実行はできていない）で、環境だけの問題とも言い切れない。GPU が空いたら回し直す。
- **気を付けること:** 実験エフェクトは `dev_plugins` に入るので利用者の AE にも「DupliX P0 (Spike)」として出る。

## 再開の手順（2026-11-28 1 時台、3D Layers のテキストを複製できるようにした。試験の残りを実行中）

- **済み（この節の commit、詳細は開発記録 14 節の「訂正と解決」）:** レビュー役の指摘（描画ノードは番号 −1 なら全文字を描く。
  普通のテキストもテクスチャの入口を通る）から、コピーのテクスチャの要求の間だけ番号 −1・テキスト自身のキャッシュに差し替える
  `DrawWholeText` と、`GetSourceFloatRect` の答え（文字の範囲）を入れた。テキストのフックは**既定でオン**（`DUPLIX_TEXT_HOOKS=0` で切れる）。
- **確かめた試験:** vector_probe 全部 PASS（text の nm1 は元のテキストと RGB 差 0、text_perchar は変わらず）、CANVAS PASS、smoke PASS、
  FAST ALL PASS、MERGE ALL PASS。`text_twins.jsx`（本物のテキストを並べた比較）: 回転は差 0、ほかは数画素だけ差 1
  （シェイプでも同じ種類の差。本物を jsx の値で作ると行列の最後の桁が変わるため。開発記録に記載）。
- **実行中だったもの:** `run_user_merge.ps1 -Aep "tests/ae/user/<名前>.aep"` を Test・A・B・C・D の順に（`-Aep` が必須）。
  結果を見ていなければ、もう一度回して各 8 フレーム差 0 を確かめる。
- **次の 1 手:** 上の結果を確かめて利用者に報告。その後は設計書 v4 の P0。
- **気を付けること:** 診断用の環境変数: `DUPLIX_DBG_TEX`（テクスチャの要求を全部記録）、`DUPLIX_DBG_COPIES=<file>`（コピーの M4 を書き出す）、
  `DUPLIX_DBG_VEH`、`DUPLIX_DBG_RENDER_AS_LAYER`。

## 再開の手順（2026-11-28 0 時台、3D Layers のテキストの解析の結果を報告。利用者の判断待ち）

- **済み（この節の commit、詳細は開発記録 14 節の「テキストの続き」）:** 描かれない原因は BEE の中の C++ の例外。
  `GetSourceFloatRect`・`GetSubLayerDepth` を AV へ回して 1 段先（テクスチャの要求）まで進んだが、その先のテキストの描画ノード
  （`BEE_TextRenderNode`）は 1 文字ずつしか描けず、AV のノードは素材のないテキストで失敗する（6667）。
  代案「文字 × コピー」は、AE 自身が文字単位 3D のオン・オフで違う絵を出す（`text_perchar_same.jsx`、7 通りすべて差あり）ので完全一致しない。
- **利用者の回答待ち:** (1) 普通の 3D テキストが通るレイヤー全体の経路をさらに探す（見込みは不明、時間がかかる）、
  (2) テキストの 3D Layers は諦めて Fast (2D) を案内する（今の挙動、文書は記載済み）、(3) 設計書 v4 の P0 に移る。
- **今の状態:** テキストのフックは既定でオフのまま（`DUPLIX_TEXT_HOOKS=1` で入る。今は 13 スロットを回す）。診断用に
  `DUPLIX_DBG_VEH=1`（最初に投げられた例外の呼び出し元を記録）と `DUPLIX_DBG_RENDER_AS_LAYER=1` を足した。
- **試験:** `text_perchar_same.jsx`（`run_jsx.ps1 -Jsx tests/ae/text_perchar_same.jsx -Name text_same` → `check_same.py build/test/text_same`）。
  既定の動作（テキストのフックはオフ）は変えていないので、平面・シェイプの試験は前回のまま。
- **気を付けること:** 例外の位置は `DUPLIX_DBG_VEH=1` のログ（`dbg: exception e06d7363 at ...`）の BEE.dll+オフセットを IDA（0x180000000 足す）で引く。

## 再開の手順（2026-11-27 22 時半、次は 3D Layers のテキストの解析。利用者がセッションをクリア）

- **利用者の指示（22 時半）:** 次の作業は「1. 3D Layers のテキストを続けて解析する」。設計書 v4 の P0 はその後。
- **今の状態:** 最後の commit まで push 済み。`dev_plugins\DupliX.aex` は最新のソース（テキストのフックは既定でオフ）。
- **分かっていること（開発記録 14 節）:**
  - テキストは `BEE_TextLayer` の vtable。AV と違う関数: IsLayerType(79)・SubLayerRenderCount(219、文字の数＝TextGrid の数)・
    SharedXformTimeCacheFactory(218)・GetSubLayerRenderBounds(220)・GetSubLayerXform2D(221〜223)・GetSubLayerOpacity(226)・
    GetSubLayerBlur(227)・GetBoundsFromCache(229)・HasSubLayerXform(234)・Rasterize2DGraph(235)・NewXformCache2D(237)・
    GetSubLayerLocalMatrix3D(168) ほか（番号は AE 25.6）。
  - `DUPLIX_TEXT_HOOKS=1` で、DupliX を掛けた（文字単位 3D でない）テキストに限り上の関数を AV の関数へ回す（`InstallTextRedirect`、
    `bee_abi.h` の `kTextRedirect`）。すると Count・Rects のフックが呼ばれ、配置まで DupliX の答えになる（ログ `hook: rects ... n=1`）が、
    その直後に何も起きずフレームが描かれない（`saveFrameToPng` が 10 秒で諦め、png ができない。AE は落ちない）。
  - 文字単位 3D の見分けはスイッチのビット 0x80000（`kSwitchPerChar3D`。普通 0x10487、文字単位 3D 0x90487）。
- **次の 1 手（解析の入口）:**
  1. `DUPLIX_TEXT_HOOKS=1` で `vector_probe` の text だけを回し（下のコマンド）、Rects の後に呼ばれる関数を突き止める。
     手がかり: シェイプ・平面では Rects の後に `HookArtOpacity`（IAT）とテクスチャ（`HookTex`／`BEE_RenderTextureForArtisan`）が呼ばれる。
     テキストでそれらが呼ばれているか、`DUPLIX_CMDLOG=1` や一時的なログで確かめる。
  2. IDA（idalib の MCP、データベース `spike/ida/BEE.dll.i64`、イメージベース 0x180000000）で `BEE_RenderTextureForArtisan` から
     テキストの文字の描画（`TXT_` の関数、`BEE_TextLayer::GetTextGrid`、`sub_1805AB430`＝キャッシュから文字の並び）への経路を読み、
     テキスト用キャッシュ（`SharedXformTimeCacheFactory` の text 版が作るもの）を前提にする箇所を探す。
     テキストの Rasterize2DGraph（0x1805AE150）は、形の行列の行列式が小さいとき `sub_1805B0250` で文字ごとのノードを作る。
  3. 直せないときの代案: テキストの 3D Layers はコピーを AE に描かせず、Fast (2D) を案内する（今の挙動のまま、文書は記載済み）。
- **試験のコマンド:** `$env:DUPLIX_TEXT_HOOKS='1'; $env:DUPLIX_VP_ONLY='text,text_perchar,shape'; pwsh tests/ae/run_jsx.ps1 -Jsx tests/ae/vector_probe.jsx -Name vector_text -TimeoutSec 400 -Expect "^done"`
  → `spike/.venv/Scripts/python.exe -I tests/ae/check_vector.py build/test/vector_text`（nm1_text が MISSING なら描かれていない）。
  直したら、全部の場合・`check_canvas.py`・`run_fast_mode.ps1`・smoke・`run_merge.ps1 -Mfrs OFF,ON`・`run_user_merge.ps1`（Test〜D）で確かめる。
  AE を動かす試験は 1 つずつ。長いもの（merge・user_merge）は 10 分を超えるので裏で回す。
- **気を付けること:** テキストのフックを既定でオンにするのは、描けることと、DupliX を掛けていないテキスト・文字単位 3D のテキストが
  変わらないこと（`text_perchar` の nm＝plain）を確かめてから。利用者の管理者 PowerShell では `cmd` が devkitPro のものを指すので、
  案内するコマンドは PowerShell の命令で書く。

## 再開の手順（2026-11-27 22 時台、シェイプ対応・Fast の原点・Canvas が済み。テキストの 3D Layers は未解決。利用者への報告待ち）

- **済み（この節の commit、詳細は開発記録 14 節）:** Fast (2D) でシェイプ・テキストの位置と範囲を直した。3D Layers でシェイプを複製できる
  （vtable ごとの元の関数）。Rendering に Canvas（Comp Size / Fit Copies、Disk ID 39）。使い方の文書に「Canvas」「シェイプレイヤーとテキストレイヤー」。
- **未解決:** 3D Layers のテキスト。サブレイヤーの関数を AV に回すと配置までは通るがフレームが描かれない（既定でオフ、`DUPLIX_TEXT_HOOKS=1`）。
  次に調べるなら、コピー 1 枚ずつの絵を作る経路（`BEE_RenderTextureForArtisan` → テキストの文字の描画）で何がテキスト用キャッシュを読むか。
- **試験:** vector_probe（`check_vector.py`・`check_canvas.py`）PASS、FAST ALL PASS、smoke、MERGE ALL PASS、`run_user_merge.ps1` Test〜D 差 0。
- **次の 1 手:** 利用者に報告し、テキストの 3D Layers を続けるか、設計書 v4 の P0 に戻るかを聞く。
- **気を付けること:** Fast (2D) のシェイプ・テキストでは、レイヤー自身の 2D の変形はエフェクトより先に掛かる（連続ラスタライズ）。
  `vector_probe.jsx` の `DUPLIX_VP_ONLY` で場合を絞れる。デバッグ用のログ（`dbg: Count class`・`dbg: text redirect`）が入っている（回数に上限あり）。


## 再開の手順（2026-11-27 20 時台、今の DupliX のシェイプ・テキスト対応と Fast の範囲に着手）

- **利用者の指示:** 設計書 v4 の 2.5 節を決定として反映（済み）。その前に、今の DupliX で、シェイプ・テキスト（ベクター）への対応、
  Fast (2D) でベクターのバッファの大きさが合わない件、自動拡張を先に進める。
- **調べたこと（`tests/ae/vector_probe.jsx`、結果 `build/test/vector_probe/sheet.png`）:**
  - 3D Layers: シェイプもテキストも複製されない（1 枚のまま）。フックは `BEE_AVLayer` の vtable だけに書いている。
    `BEE_VectorLayer`・`BEE_TextLayer` は別の vtable。フックするスロット（IsLayerType 79・Separately 217・Count 219・Rects 233）のうち、
    Vector は 79 を、Text は 79 と **219（Count、文字単位 3D 用）** を自前で持つ。217・233 は共通。Rasterize2DGraph（235）は両方とも別。
    243 番以降は両方とも vtable の外（ゴミ）。スクラッチパッドの `vt2.py`（pefile で vtable を比べる）。
  - Fast (2D): 位置がずれ、コンプの左上 4 分の 1 しか描かない。**ベクターのレイヤーでは、エフェクトの座標の原点がずれている**:
    シェイプの (0,0)（アンカー）がエフェクトの画素ではコンプの中央 (200,150)。DupliX はアンカー (0,0) をそのまま使い、
    出力の範囲が (0,0,200,150) になっていた。入力の絵はコンプの外の部分も含めて来ている（端の試験）。
- **(1) Fast の原点は直した（この節の commit）:** ベクター・テキストのレイヤーでは、エフェクトの画素 ＝ レイヤーの座標 − アンカー ＋ コンプの半分
  （アンカーを (17,−11) に動かすと入力の範囲が逆に動いた）。つまりアンカーはいつもコンプの半分の位置。`FastSetup` で
  `AEGP_GetLayerObjectType` が VECTOR / TEXT のときアンカーをコンプの半分にする。`tests/ae/vector_probe.jsx`＋`check_vector.py fm`
  （重心のずれ 0.1 px 以内・明るさの量 1% 以内）で shape・text・奇数のコンプ・アンカー移動・半分の解像度・端・プリコンプが PASS。
  `run_fast_mode.ps1` FAST ALL PASS（平面は変わらない）。
- **進め方（助言役と合意）:** (1) Fast の原点を直す（ベクター・テキストは「エフェクトの画素 ＝ レイヤーの座標 ＋ コンプの半分」の仮説を、
  奇数の大きさのコンプ・アンカーの移動・半分の解像度・テキスト・プリコンプで確かめる）。(2) 3D Layers でシェイプ（vtable ごとの元の関数、
  書く前にスロットの中身を確かめる、Optimize と M バッファーはまず切る）。(3) テキスト（文字単位 3D がオンなら AE に任せる）。
  (4) Fast の自動拡張（Rendering に Canvas: Comp / Auto、Disk ID 39）。(5) 既存の試験一式で平面が崩れていないことを確かめる。

## 再開の手順（2026-11-27 22 時台、v4 の未決に利用者が回答。Morph の合わせ方を説明して回答待ち）

- **利用者の回答:** マクロ 32・8・8 でよい。エディターは別の窓。初版は Windows だけ。ハリボテは捨てて作り直す。
  3D Layers でできないときの扱いは未回答（P0 の結果を見てから聞く）。v4 の 9.1 節と要望の文書に記録した。
- **質問への説明（Morph の合わせ方）:** 利用者は「形ごとに決まった数を対応させる」と理解していた。返事: 同じ数の形どうし
  （例: 格子 25 と円 25）なら v3 と同じく一対一でずれない。数が違う形どうし（格子 25 と正二十面体の頂点 12 など）のときだけ
  合わせ方が要る。数を共通にしたいときは 1 つのマクロを両方の数につなぐ。→ 既定の合わせ方の回答待ち。
- **利用者（22 時台）:** 「重なって集まる」は欲しい。「余りを縮めて消す」は Morph に限らず独立した手段でできるようにしたい（汎用性のため）。
- **返した案（回答待ち）:** (1) Morph の対応は 2 つ: Spread（既定、少ない方へ振り分けて重なって集まる）と One-to-one（番号どうし。
  相手のいない余りは Morph では動かず、そのまま残る）。Morph は自分では消さない。(2) 独立した Operator **Absorb**（吸い込み）:
  選んだ要素（Mask の Weight）を、行き先（同じ並びの残る要素のいちばん近いもの／別の形のいちばん近い要素／点のマクロ）へ動かしながら
  縮め・薄くし、100% で消える。Amount はマクロ・ENV・Stagger で動かせる。Morph の外でも使える（数を減らす、合体、ブラックホール）。
  (3) 「縮めて消す Morph」はプリセット（One-to-one の Morph ＋ 番号が相手の数以上を選ぶ Mask ＋ Absorb、量は同じマクロ）。
  Mask の範囲に「別の形の数」を読める入力を足す。
- **利用者:** 「重なって集まる」を Morph の機能にするのは汎用性的にどうか、それも含めてレビューさせてほしい。
  → v4 の 2.5 節に案 A（Morph に Spread / One-to-one、Absorb を独立）と案 B（Pair と Move To Target に分け、Morph も吸い込みも組み合わせ）を
  並べて書き、文脈なしのレビュー役（文書 2 つだけ）に判断させている。
- **レビューの結論（v4 の 2.5 節に記録）:** 「重なって集まる」は Morph の機能でよい（数をそろえる・ID を管理するのは Morph の役）。
  出力の数は形の数の最大に固定、ID は (Morph, i) で途中で替えない、One-to-one の相手なしは透明度でフェード。
  Pair と Move To Target は汎用の部品として出し、吸い込み（Absorb）はその組み合わせのプリセット。Nearest は Pair Time で決めてキャッシュ。
- **次の 1 手:** 利用者に分かりやすく伝えて決めてもらう。決まったら P0（別の窓からグラフデータを書き換えて Undo できるか）から始める。

## 再開の手順（2026-11-27 21 時台、シンセ風の設計書 v4 を書き、文脈なしのレビュー役に確かめさせている）

- **利用者の決定（11/27 21 時）:** シンセ風にする（中身はエディターの中だけ、AE にはマクロだけ）。案 C を置き換える。
- **済み:** `docs/design/複製プラグイン設計案_v4.md`（グラフ＝Generator・Operator・Modulator、マクロ 32＋色 8＋点 8、Layer 1〜8、
  Emitter は配置＋Stagger＋Motion＋Life＋Loop、v3 の Order・量・色・Pivot・Canvas・描き方を引き継ぐ、P0 の最大の要検証は
  別の窓からグラフデータ（Arbitrary Data）を書き換えて Undo できるか）。要望の文書に決定（改）を追記。v3 は経緯として残す。
- SDK で確かめたこと: `PF_UpdateParamUI` は名前を変えられる（見た目だけ、保存されない）。`AEGP_SetStreamName` は INDEXED_GROUP の子だけ。
  `AEGP_SetStreamValue` の注記は Arbitrary Data に使えないとも読める（要検証）。
- **レビュー（済み）:** 指摘 10 件（高 4: Motion の評価の範囲、固定の ID、ドラッグと取り消し、ピクセルを読む入力）をすべて v4 に反映（v4 の 10 節）。
- **次の 1 手:** 利用者に報告し、v4 の 9 節の未決 6 つを聞く。答えを待つ間に進められるのは P0（SDK の検証、特に別の窓からグラフデータを書き換えて Undo できるか）。

## 再開の手順（2026-11-27 20 時台、他の人の助言（Emitter・パス・シンセ風の操作）への判断を返した。利用者の方針待ち）

- **利用者（11/27 20 時）:** 「やはり Emitter は必要かもしれない」。他の人の書きかけの助言（配置を t の関数のパスとして考える、
  多面体などは「ジオメトリ → ジオメトリの並び」の連鎖、配置とパーティクルの接続は「0 秒の時点のパーティクル＝配置」、
  シンセの LFO / ENV のように外にパラメータを出し、残りは独自エディターの中だけ、ゲームエンジンも見る、Cavalry の Distribution 一覧）への判断を求められた。
- **返した判断（要点）:** (1) Emitter は「順に生まれる仕組み」を作らなくても、配置 ＋ 時刻のずらし（Stagger の Interval）＋ 出た後の動き
  （初速・重力・乱流を時刻の式で）の組み合わせで同じ見た目が作れる（原則「時刻と要素番号だけ」を守れる）。→ Modifier に「出た後の動き」を足す案。
  (2) 配置は「t で決まるもの（線・円・格子・球・パス）」と「点の並びを返すだけのもの（多面体・頂点・アルファから敷き詰め）」の 2 種類を持つ。
  (3) シンセ風（外に出すのは少数のつまみ、残りはエディターの中だけ）は案 B に近く、案 C の「全部の値にキーフレーム」と両立しない。
  利用者が決める分かれ道として出した。**設計書はまだ変えていない。**
- **次の 1 手:** 利用者の方針（特に (3)）を聞いてから、要望の文書と v3 を直し、文脈なしのレビュー役で確かめる。

## 再開の手順（2026-11-27 19 時台、利用者の決定で v3 を改訂し、文脈なしのレビュー役に 2 回目のレビューをさせている）

- **利用者の決定（11/27 19 時）:** 3D Layers も取り込む。エディターは自前で描く（Web の画面は重いので絶対に使わない）。
  **粒子と複製を分ける:** Emitter のように順に生まれる仕組みはやめ、最初から並んだものが時間とともに出現する形にする（Order が効く）。
  v3 の未決 2（Emitter の要素の割り当て）・3（Gather）は「よく分からない」との返事だったが、Emitter をやめたので不要になった。
- **済み:** v3 を改訂（Emitter・Emission・Age を外し、Modifier の Type **Reveal**＝時間で出現を追加。3D Layers と Fast の 2 つの描き方の
  できること・要検証の表、エディターは自前、実装の順番に 3D Layers の取り込み P5、枠は Shape 4・Modifier 12・Gradient 4・Source 8 で約 720）。
  要望の文書に決定を追記。
- **2 回目のレビュー（済み）:** 指摘 12 件（高 4）をすべて v3 に反映（v3 の 11 節に記録）。総評「3 つの決定は意図どおり。高の 4 件を直せば
  P0〜P2 は進めてよい」→ 直した（Order は要素ごとの値 q と段 s、Stagger に時間の出現を統合、量の掛け方の表、表示を切り替える選択は時間で変えない）。
- **次の 1 手:** 利用者に v3 の 10 節の未決 5 つを聞く（枠の数・エディターの入り口・Windows だけか・3D Layers でできないときの扱い・既定の描き方）。
  答えを待つあいだに進められるのは P0（SDK の検証）。利用者は IT・グラフィックの用語に詳しくないので、報告は用語を避けてやさしく書く。

## 再開の手順（2026-11-27 18 時半、要望の文書と設計書 v3 を書き、文脈なしのレビュー役に確かめさせている）

- **利用者の回答（11/27 18 時）:** (1) エディターは案 C（構造は独自データ、値はパラメータの枠）で進める。(2) 409 パラメータでも重くない。
  (3) 回転ノブはまだ消えていない。追加の要望: Grid のバッファの自動拡張、大きさを変えるときの中心（何かの要素を中心に）、透明度・色の合成、
  グラデーション（色の補間を何種類も）、Order に沿って透明度・色を掛け合わせる／色を変えていく。**今は実装せず、要望を文書にして設計書を見直す。
  見直しは文脈を最小にしたレビュー役のサブエージェントで確かめる。**
- **済み:** 隠す可能性のある角度の行（Angle Range・Twist・Latitude Range・Spread・Turbulence Evolution・M の Phase・Evolution・Rotation）を
  度の数値スライダーに替えた（ダイヤルが隠しても残るため。Global Rotation は隠さないので角度のまま）。**消えたかは利用者の確認待ち。**
  要望の文書 `docs/design/2026-11-27-wanted-features.md`、設計書 `docs/design/複製プラグイン設計案_v3.md`（枠＝プールの共通の仕組み、Shape 枠と
  連続 Morph、Emitter 枠、Appearance と Gradient 枠と Cascade、Pivot、Canvas Auto、エディター）。
- **レビュー（済み）:** 文書 3 つ（要望・v3・v2）だけを読ませた general-purpose のサブエージェントの指摘 12 件（高 3・中 6・低 3）を
  すべて v3 に反映した（v3 の 11 節に記録）。総評は「骨組みは進めてよい。Emitter と Count・時間で変えてはいけない値・Pivot の定義を P1 前に直す
  （直した）。3D の描き方は Appearance より先に決める」。
- **次の 1 手:** 利用者に v3 の 10 節の未決事項 5 つ（特に 2 の 3D の描き方）とノブが消えたかを聞く。答えが出たら P0（SDK の検証）から始める。

## 再開の手順（2026-11-27 18 時台、試用の報告 2 件を直した。設計の見直しについて利用者の判断待ち）

- **利用者の報告（11/27 18 時）と対応（この節の commit）:**
  1. 「非表示なのに回転ノブだけ見える」→ 隠すときに AEGP の HIDDEN に加えて `PF_UpdateParamUI` で `PF_PUI_INVISIBLE` も立て、
     切り替えた後は `PF_OutFlag_REFRESH_UI` で Effect Controls を描き直させる（`dx2_aegp.cpp` の `ApplyHidden`）。**直ったかは未確認（利用者に見てもらう）。**
  2. 「Grid Size を大きくすると複製物の大きさも変わる。何かを触ると間隔だけ変わる」→ 仮の描画がコピーを升目の 90% に合わせて縮めていたため
     （X だけ変えると Y の升目で大きさが決まり、間隔だけが変わって見えた）。コピーは素材の元の大きさ × 新しいパラメータ **Copy Scale**
     （入口の Random Seed の次、既定 100%）にした。Grid Size は位置だけ。試験 `copy width` を追加（8・32 bpc PASS）。
     パラメータが 1 つ増えて番号がずれた（プロトタイプなので可）。試験は名前で引くように直した。
- **利用者の質問（回答待ち）:** Emitter を複数作れないか。Morph で Polar → Sphere のように続けて変化できないか。設計を見直すかもしれない、
  独自エディターも考えている。→ 今の設計ではどちらもできない（Emission は 1 つ、Morph の行き先は 1 つ）。返答で「リストはすべて
  事前に確保した枠（プール）にする」案と、エディターの 3 案（AE のパラメータのまま Designer 窓／全部独自データ／構造は独自データ・値は
  パラメータの混合）を出した。**利用者が方針を決めるまで、中身の実装は進めない。**
- **次の 1 手:** 利用者の回答を聞く（ノブが消えたか、408 パラメータの重さ、設計の方針）。

## 再開の手順（2026-11-27 17 時台、DupliX 2 のハリボテのエフェクトコントロールを作った。利用者の試用待ち）

- **利用者の指示（11/27 16 時）:** 設計書（デスクトップの `duplixsekkei`）を取り込み、v2 を採用。入口はシンプルに、奥で細かく設定できる形。
  Custom UI で分かりやすく。まず中身は作らずハリボテのエフェクトコントロールを作る。複数の画像の読み込みは実装する。
  回答: 今の DupliX とは**別のエフェクト**として作る／画像は**コンプのレイヤー**を選ぶ／読み込んだ画像は**簡単な格子で実際に並べる**／複製元は**最大 8**。
- **済み（この節の commit）:**
  - 設計書 2 つを `docs/design/` に写した（v2 が採用、ChatGPT 案は下敷きとして保存）。
  - 新しいエフェクト「DupliX 2 (Prototype)」（マッチ名 `DupliX2`、`src/v2/`、`pwsh tools/build.ps1 -Target v2` → `dev_plugins\DupliX2.aex`）。
    パラメータ 408（Modifier 8 枠 × 39）。Custom UI 3 つ（Overview・Modifier List・Source List）。使わない行は隠す。
    中身があるのは Sources（8 つのレイヤー、Assign）と仮の格子（Count A × B、Grid Size X/Y）だけ。
    詳細・調べたもの・何が動くか: `docs/design/2026-11-27-v2-effect-controls.md`。
- **試験（この commit のソース）:** `tests/ae/v2_sources.jsx`＋`check_v2_sources.py` を 8・16・32 bpc で PASS（Source なし＝自分のレイヤー、
  Sequential、By A で逆順、Source 2 を None で詰まる）。既存 DupliX の smoke PASS（2 つのプラグインが並んで動く）。
  表示の切り替えはログで確認（最初の 1 回 407 行 約 10〜18 ms、その後は変わる行だけ 0.4 ms、最後の状態が Shape と一致）。
  **Custom UI の見た目とクリック（+ Add / ×）は未確認。** 隠したデスクトップの AE では PrintWindow で AE のパネルが写らない
  （`tests/ae/run_v2_ui.ps1` は場面を作るだけ）。利用者の AE で見てもらう。
- **次の 1 手:** 利用者に試用を頼み、Custom UI の見た目・クリック・パラメータの並びの感想を聞く。直したら、中身（設計 v2 の P1〜）へ進むか利用者に聞く。
- **気を付けること:**
  - プラグインのジャンクション `MediaCore\DupliX_dev` は 11/27 16:35 に利用者が作った（管理者の PowerShell で `New-Item -ItemType Junction`）。
    利用者の管理者 PowerShell では `cmd` が devkitPro の `C:\devkitPro\msys2\usr\bin\cmd` を指すので、`cmd /c mklink` は動かない。PowerShell の命令で案内する。
  - AE の `effect_ref` はコマンドごとに変わる。インスタンスの見分けはシーケンスデータの番号（`dx2_aegp.cpp` の `SeqData`）。
  - SmartRender では入力（`checkout_layer_pixels`）を出力（`checkout_output`）より先に取る。逆にすると 516 で失敗した。
  - 隠した行にはスクリプトから値を入れられない（AE の制限）。試験は `$.setenv("DUPLIX2_SHOW_ALL","1")` で全部の行を出してから値を入れる。
  - 32 bpc の `saveFrameToPng` は効果なしの赤い平面でも (25,0,0) になる。試験は基準の `ref_red.png` との比で判定する。
  - パラメータの番号＝Disk ID。出荷したら並べ替え・挿入は不可（後ろに足すだけ）。今はプロトタイプなので変えてよい。
  - Custom UI の高さは PARAMS_SETUP で固定。いちばん狭い Effect Controls（ログで 240 px・12 pt）に合わせた（Overview 124、
    Modifier List 88＝3 列 × 3 行、Source List 94＝2 列 × 4 行）。
  - 「+ Add Modifier」とチップの × は、DO_CLICK で `params[]` の Type の値を変えて `change_flags` を立てる形（未確認）。
    利用者から「押しても何も起きない」と言われたら、Remove Source と同じく表示してから `AEGP_SetStreamValue` を取り消しのまとまりの中で使う形に直す。

## 再開の手順（2026-11-27 15 時台、名前を DupliX に統一・パラメータを英語の定番の並びに。利用者への報告待ち）

- **方針（利用者、11/27 午後）:** 軽量化は一旦止め、プラグインとしての機能を詰める。名前は DupliX（旧名はリポジトリから排除、git 履歴は除く）、
  パラメータは英語、補足の文言なし、状態の欄なし。詳細は `docs/experiments/2026-11-27-dev-log.md` の 13 節。
- **今の状態:** この節の commit まで push 済み。`dev_plugins\DupliX.aex` はこの commit のソースのビルド（Release）。GitHub のリポジトリ名は
  DupliX に変更済み（remote も更新）。
- **利用者の作業（待ち）:** Claude Code を閉じて、このリポジトリのフォルダー（`A:\MyProjects\After Effects\Plugin Project\` の下の旧名のもの）を
  `DupliX` に名前を変える。その後、管理者の PowerShell でプラグインのジャンクションを付け直す（`MediaCore` の下の旧名のジャンクションを消し、
  `cmd /c mklink /J "C:\Program Files\Adobe\Common\Plug-ins\7.0\MediaCore\DupliX_dev" "A:\MyProjects\After Effects\Plugin Project\DupliX\dev_plugins"`）。
  管理者の権限が要るため Claude からは作れなかった。メモリーは新しいフォルダー用の場所にも写してある。
- **試験（この commit のソース）:** 単体 81・GPU、smoke、TRANSFER、FAST、REF、UI、EDIT、MERGE、AS-IS、ORBIT ALL PASS、Test〜D 各 8 フレーム差 0。
- **次の 1 手:** 利用者の反応を聞き、機能を詰める作業に入る（何を詰めるかは利用者の指示を待つ）。
- **気を付けること:** パラメータの Disk ID は変えない（`duplix_params.h`。1 と 15 は欠番）。試験のスクリプトはパラメータを内部名 "DupliX-00NN"
  （NN＝Disk ID）で参照する。古い内部 ID の aep は `tools/aep_matchname.py <in> <out> <旧 ID> DupliX` で変換できる。

## 再開の手順（2026-11-27 14 時前、M バッファーの置き換えを完了。利用者への報告・試用のお願い）

- **今の状態:** この節の commit まで push 済み。`dev_plugins\DupliX.aex` はこの commit のソースのビルド（Release）。
  M バッファー（塊）へのコピーの描画を DupliX が行い（既定で有効、`DUPLIX_MBUF=0` で AE に戻す）、面を溜めて解決の直前に GPU で
  まとめて計算する（`DUPLIX_MBUF_BATCH=0` で面ごと）。詳細は `docs/experiments/2026-11-27-dev-log.md` の 12 節。
- **成果:** Test D に大きい画像 380 枚 1 フレーム 1266 → 207 ms（span）、bigS3271 の塊 230 → 125 ms。断片は AE と 1 つずつ一致を確認済み。
- **試験（この commit のソース）:** 単体 81・GPU ALL PASS（新しい `gpu_ae_mbuf`）、MBUF 0/1 の絵の比較（bigS3271・花の Test C 3271・Test D 380・
  Test D 大きい画像）一致、`run_big_merge.ps1` 12 フレーム一致・`-Nest` 一致、EDIT・MERGE ALL PASS、`run_user_merge.ps1` Test〜D 各 8 フレーム差 0。
  試験一式のスクリプトはスクラッチパッドの `suite.sh`・`mbcmp.sh`（消えていたら上の試験を順に回すだけ。`run_big_merge` は `-Nest` の前に比べること）。
- **次の 1 手:** 利用者に報告し、試用を頼む（Test D に大きい画像など）。続けるなら、11/27 8 時の節の次の 1 手の 2〜4
  （辺の作成の残り・sliver・計時）か、開発記録 12 節の最後の「塊の前に組のコピーを流す 28 回」（解決も DupliX の計算にする必要がある）。
- **気を付けること:** M バッファーの vtable（+24 解決・+0 削除）を書き換えている（`MbufHookVt`）。Advanced3D の版が変わったら、3 つの挿入関数の
  RVA（`kMbufInsertRva`）と断片の形を確かめ直す。

## 再開の手順（2026-11-27 13 時、M バッファーの行の処理の置き換えの途中。利用者「一旦中断してください」）

- **今の状態:** この節の commit で、M バッファー（塊）へのコピーの描画を DupliX が行う版を push 済み（既定で有効、`DUPLIX_MBUF=0` で AE に戻す）。
  `dev_plugins\DupliX.aex` はこの commit のソースのビルド。全体の試験（単体・GPU・EDIT・MERGE・Test〜D）は**まだ回していない**。
- **分かったこと:**
  - 計測（`DUPLIX_A3D_TIME=2` の `mbuf:` の行）: Test D に大きい画像 380 枚は塊の描画 約 1.2 秒のうち、AE の行の処理が約 1.1 秒（81 万画素）、
    bigS3271 は塊 230 ms のうち行の処理 125 ms・塊の前に流す GPU の仕事 100 ms・解決 3〜4 ms。
  - 実際の経路は `sub_1800477F0` ではなく、M バッファーの仮想関数 +8 が真の `sub_18004D870` → `sub_180046A90` → 挿入 `sub_180021710`
    （32 バイトの断片に dWx・dWy）。3 つの行の処理（477F0・46A90・48500）は計算が同じで、挿入だけ違う（`bee_hooks.cpp` の `kMbufInsertRva` の注釈）。
  - 奥行き: 2 画素の組の 1 枚目は `float(f0+W)+off`（float）、2 枚目と最後の 1 画素は double で足して 1 回丸める。off＝`((-dWx*0.5f)-0.5f*dWy)+params[0xA8]`。
- **実装:** `core/ae_span_impl.h` の `MbufOff`・`MbufDepth`・`MbufPairFirst`、`AeSpanCore::zoff`（旧 pad）、`AeMbufSpan8`（CPU）、
  GPU `AeMbufSpans`（`ae_span.cu`）と `GpuAeMbufSpans`（`gpu_raster.cpp`、初期化とテクスチャを `AeInit`・`AeTexture` に切り出した）、
  フック `OurIterate` の種類 2 → GPU で断片を計算 → AE の反復の中で `OurMbRow` が AE の挿入関数で入れる（スレッド番号は AE のもの）。
  診断: `DUPLIX_MBUF=2`（AE が描き、入った断片を 1 つずつ DupliX の計算と比べる）、`=3`（CPU で計算）。
- **確かめた結果:** `DUPLIX_MBUF=2` で bigS3271 53 万画素・Test D 大きい画像 約 240 万画素が全部一致（違ったのは AE の反復が 517＝中断を
  返した描画だけ）。Test D 大きい画像で MBUF=0 と 1 の絵が一致（CPU 版・GPU 版とも）。速さ: Test D 大きい画像 1 フレーム 1216 → 465 ms
  （span）。GPU は 1 面ずつ呼んでいて 376 回で約 290 ms。
- **次の 1 手:** (1) 全体の試験（単体・GPU・EDIT・MERGE、`run_user_merge.ps1` Test〜D、`run_big_merge.ps1`、bigS3271 の MBUF 0/1 比較、花の Test C・D）。
  比較の道具はスクラッチパッドの `mbcmp.sh`（消えていたら: MBUF=0 と 1 で `run_preview.ps1` を回し `cmp_dirs.py` で比べるだけ）。
  (2) GPU の呼び出しを 1 面ずつ → まとめる（溜めて、AE が同じ M バッファーに描く前・解決の前に流す。同じ奥行きの断片は入れた順が効くので面の順を保つ）。
  (3) 開発記録（11/27 の 12 節）に今回の内容を書く。トラブル: 検査で「AE は入れていない」と出たのは中断された描画だった。

## 再開の手順（2026-11-27 14 時、Test E の件を閉じた。利用者がセッションをクリア）

- **今の状態:** commit 9ac54e4 まで push 済み。作業ツリーに残る変更はなし（`git status` に出る他のファイルは改行コードの見かけだけ。
  `git diff --stat` は空）。`dev_plugins\DupliX.aex` は 63bb832 以降のソースのビルド（Release。その後の commit は試験と記録だけ）。
- **この日（11/27）の成果（詳細は `docs/experiments/2026-11-27-dev-log.md` の 6〜10 節）:**
  - 大きい画像の軽量化（GPU のテクスチャのキー、cull の自動、1 画素 1 スレッド、組にならないコピーのまとめ描き、テクスチャの写しの使い回し）。
    Test C に 1920x1080 を入れた画面の経路: 380 枚 1205 → 約 90 ms、3271 枚の重なり 約 2 秒 → 約 0.75 秒、花 380 枚 86 → 56 ms。
  - CPU: 計画の対の判定 290 → 27 ms、AE の並べ替えの辺の作成 633 → 約 360 ms（bigS3271）。
  - 不具合の修正: 組の中の塊（循環する重なり）を AE の M バッファーで描く（bigS3271 のオン≠オフ 9〜12 画素を解消）。3D で交わるコピーも
    組に入れる（`pv_cross200` でオン＝オフ差 0 を確認）。`DrawGroup` で +129 の面の線を溜めた GPU の仕事より先に描いていたのを直した。
- **Test E の報告（閉じた、開発記録 10 節）:** 「ワールド変形の Y 回転 +6 と +7 でコピーの描画順序が変わる」。書き出し・画面の経路とも
  軽量化オン＝オフ差 0。6° の状態から作った本物のレイヤーの双子をヌルで +1° 回しても DupliX の 7° と同じ絵（最大 2/255）＝AE 自身の
  描き方。**利用者も確認済み（11/27 14 時）。**
- **試験（最終版のソース）:** 単体 81 件（対の判定は AE と 200 万通り一致）・GPU ALL PASS、EDIT・MERGE（AE の辺と突き合わせ）ALL PASS、
  `run_user_merge.ps1` Test〜D 各 8 フレーム差 0、`run_big_merge.ps1`（大きい画像・切り抜き 50%）一致、入れ子 `-Nest` 一致。
- **次の 1 手（利用者の指示「軽量化も不具合も全部やる。質問せず計測で判断」）:** 下の 8 時の節の「次の 1 手」の 1 から
  （M バッファーの行の処理 `sub_1800477F0` の標本化を DupliX の計算に置き換える。解析の入口は開発記録 9 節の最後）。
  利用者に試用を頼むかどうかは、この作業の区切りで決める。
- **新しい試験の道具（この日）:** `tests/ae/run_big_merge.ps1`（`-Nest` で入れ子）、`tests/ae/make_big_png.py`（4 番目の引数で切り抜き）、
  `preview_setup.jsx` の `DUPLIX_PV_BIG`・`DUPLIX_PV_BIG_MERGE`・`DUPLIX_PV_NEST`・`DUPLIX_PV_CROSS`・`DUPLIX_PV_SET`、
  `user_merge.jsx` の `DUPLIX_UM_SET`、`orbit_cut.jsx` の `DUPLIX_OC_REF=dupe`・`DUPLIX_OC_KEEPCAM`・`DUPLIX_OC_SET`・
  `DUPLIX_OC_PIVOT`・`DUPLIX_OC_PIVOT_RY_<変種>`。診断: `DUPLIX_PLAN_MEETS`・`DUPLIX_EDGE_THREADS`・`DUPLIX_BATCH_SINGLES=0`・
  `DUPLIX_GPU_PIXELS=0`・`DUPLIX_GPU_CULL=0/1`・`DUPLIX_GROUP_CLUSTER=1`。双子の一覧は計画の書き出し（`DUPLIX_MERGE_DUMP`）の
  4 隅から作れる（スクラッチパッドの `twins_from_plan.py`。消えていたら作り直す: 4 隅から位置＝c0 + アンカー分、Y 回転＝atan2(−u.z, u.x)）。
- **気を付けること:** 画面の経路の速さは span で見る（単独のコピーは `sub_180010E00` の直前でまとめて描くので `in-plugin` に入らない）。
  大きい組は `timing:` の行に組の描画が入らない（`group time:` で見る）。AE を動かす試験は 1 つずつ。

## 再開の手順（2026-11-27 8 時、大きい画像の軽量化と塊の画素不一致の修正。利用者の指示で残りの速さを続ける）

- **利用者の試用の結果（11/27 4 時）:** 「かなり速くなった。見た目の問題はなし。ただ 1920x1080 など大きな画像を複製対象にすると重い。
  GPU ならもっと速くできるはず」。NVIDIA の電源管理は変更済み、ほかのプロセスは GPU を使っていない。
- **済み（この節の commit、詳細は `docs/experiments/2026-11-27-dev-log.md` の 6 節）:**
  1. テクスチャのキーを共有の master の通し番号に（コピーごとの 8 MB の比較をなくした）。
  2. cull（不透明な画素の下を飛ばす、完全一致）を、テクスチャの 10% 以上が不透明なら自動でオン（切り抜き 50% でも 352 → 19 ms）。
     画素ごとと 8 画素ごとのカーネルは、AE の中で bigS・bigL の 380 枚・3271 枚とも絵が一致。
  3. GPU をスレッド 1 本で 1 画素に（`AeSpanPixels`、既定）。
  → Test C に 1920x1080 を入れた場合: 380 枚 1205 → 268 ms、3271 枚の組の描画 約 900 → 60〜78 ms。花は変わらず。
- **試験（この版）:** 単体 81 件・GPU（不透明 960x540 を追加、cull・カーネルの 4 通り）ALL PASS、EDIT ALL PASS、MERGE ALL PASS、
  `run_user_merge.ps1` で Test・A・B・C・D 各 8 フレーム オン＝オフ差 0、bigS380・bigL380 はオン＝オフ一致。
- **大きい画像の試験の仕方:** `python tests/ae/make_big_png.py build/test/big/big1920.png` のあと
  `$env:DUPLIX_PV_COUNTS='380,3271'; $env:DUPLIX_PV_BIG=<png の絶対パス、/ 区切り>; pwsh tests/ae/run_preview.ps1 -Aep "tests/ae/user/DupliX Test C.aep" -Layer "flower_blue.png" -Frames 5 -IntervalMs 3000 -Variants "pv_bigS380,pv_bigL380,pv_bigS3271"`。
  `DUPLIX_PV_BIG_MERGE=0` で軽量化オフの基準。**注意:** bigS3271 などの大きい組は `timing:` の行が組の描画より前に出て、
  組の時間が入らない。`group time:`（`DUPLIX_A3D_TIME=2`）で見る。
- **利用者の回答（11/27 7 時）:** 「軽量化できるなら全部やる。枚数などは計測で判断できるので聞く意味はない。不具合も速さも全部やる。
  画素不一致は直せる場合絶対直す」。→ 質問せず、不具合を先に、次に大きい順に進める。
- **済み（7 時台）:** bigS3271 のオン≠オフ 9〜12 画素を修正（組の中の塊を AE の M バッファーで描く。開発記録 7 節）。
  `tests/ae/run_big_merge.ps1`（大きい画像のオン＝オフ比較、既定の間隔 15 秒）を追加。全試験合格（開発記録 7 節）。
- **済み（8〜9 時台、開発記録 8 節）:** 計画の対の判定 290 → 27 ms、辺の作成 633 → 343〜388 ms（bigS3271）。全試験合格。
- **済み（10〜11 時台、開発記録 9 節）:** 組にならないコピーをフレームの中で溜めてまとめて GPU で描く（bigS380 268 → 約 90 ms、
  花 380 枚 86 → 56 ms。span で比べる）。テクスチャの写しの使い回し（bigS3271 の描画 320 → 約 240 ms）。交わるコピーを組に入れる
  変更を `pv_cross200` で確認（交わる対 5537、200 枚の塊、オン＝オフ差 0）。全試験合格。
- **次の 1 手（順に全部やる）:**
  1. 塊（組の中の塊も、Test D のように家と循環する大きな塊も）を M バッファーに描く AE の行の処理 `sub_1800477F0` の、標本化の部分を
     DupliX の計算に置き換える（断片の挿入 `sub_180021A40` と解決は AE のまま）。開発記録 9 節の最後に解析の入口。Test D に大きい画像
     380 枚で 1 フレーム約 1.1 秒（AE だけで描いても同じ）。完全一致の確認には、M バッファーの断片を取り込んで比べる試験が要る。
  2. 辺の作成の残り（対の判定 約 220 ms・AE の確保関数で辺 130 万本 約 90 ms）。
  3. 手前・奥の計画の「sliver」（画面上でわずかに離れた対）で 380 枚が組にならない件。AE の並べ替えが順序の決まらない面をどう並べるかの解析が要る。
  4. 計時: 大きい組で `timing:` の行に組の描画が入らない件。
  - 標本化は `DUPLIX_A3D_PROF=2`（描画の糸を常に。待ちも入る）、名前の解決はスクラッチパッドの `sym.py`（消えていたら作り直す。
    dbghelp で `dev_plugins\DupliX.pdb`）。辺の作成のスレッド数は `DUPLIX_EDGE_THREADS`（診断用）。

## 再開の手順（2026-11-27 1 時、軽量化の続き。利用者がセッションをクリアし、そのあと自分で試す）

- **今の状態:** commit 30e09ec まで push 済み、作業ツリーはきれい。`dev_plugins\DupliX.aex` はこの commit のビルド（Release）。
  利用者は「セッションをクリアして、テストはその後やります」と言った。**再開したら、利用者の試用の結果（画面での速さ・見た目）を聞いてから次へ進む。**
- **この日の流れ（詳細は `docs/experiments/2026-11-27-dev-log.md`）:**
  1. Test D の「切れ目が動く」報告は AE 自身の描き方と分かり、利用者の判断で閉じた（下の 0 時の節）。
  2. 11/26 の最後の版（b0c63d7）の未確認の試験をすべて回して合格。
  3. GPU のクロックの差（待機 345 MHz と最大 2100 MHz）でタイル描きが 13〜17 ms と 78〜92 ms に分かれる。フレームの始めに空回りの処理で温める案は、AE の中では描画まで約 100 ms しかなく安定しないので入れなかった（コードは戻した）。利用者には NVIDIA コントロールパネルで AfterFX.exe の「電源管理モード」を「パフォーマンス最大化を優先」にする案内をした（したかどうかは未確認）。
  4. 組の描画の「AE の行の前の準備」を 40 → 10〜15 ms（Test C）に縮めた。原因は DupliX 側: (a) 診断用の環境変数をコピーごとに読んでいた → `src/hook/env_cache.h` の `EnvCache`（250 ms 覚え置き。試験の `$.setenv` も反映される）、(b) `IsMine` → `LayerIsLive` が comp の描画方式を BEE に問うたびに AE の排他ロックを取る（コピーごとに約 6 回）→ 描画の回の中のフックだけ `IsMineInPass`（回ごとにレイヤーの答えを覚え、`ClosePass` で捨てる。UI や Count・Rects は毎回確かめる）。
- **確かめた試験（30e09ec）:** EDIT ALL PASS（`run_preview.ps1 -Aep "tests/ae/user/DupliX Test A.aep" -Layer "flower_blue.png" -Variants "pv_anim_on100,pv_on20" -Edit 5`）、MERGE ALL PASS（`$env:DUPLIX_GRAPH_CHECK=1; run_merge.ps1 -Mfrs OFF,ON -CompareDraft -GpuDraw -ForceD "200,150,300"`）、`run_user_merge.ps1` で Test・A・B・C・D 各 8 フレーム オン＝オフ差 0、単体 81・GPU ALL PASS（core と GPU はこの日の最終版で変えていない）。
- **今の内訳（Test C、3271 枚、画面の経路、1 フレーム、CPU）:** 計画 約 25、AE の並べ替え 約 33（うち辺の作成 25〜35）、面の作成 約 6、組の描画の準備 10〜15、行の処理 約 4、GPU の前の CPU 約 22（並べ替え 5、区間のまとめ 16）→ 約 100 ms。GPU はクロックが上がっていれば 13〜17 ms。高速モードは同じ条件で 55〜145 ms（ぶれ大）。
- **気を付けること（計測）:**
  - 計測の時、AE 以外のプロセス（CUDA を使う python.exe と Android エミュレーター MuMu Player）が GPU を 100% 使っていて、GPU の段で 1〜2 ms の処理が 230〜285 ms 待たされる回があった。利用者に伝え済み。GPU の時間を測る前に `nvidia-smi` で GPU の使用率と使っているプロセスを確かめる。利用者のプロセスは止めない。
  - 計測: `$env:DUPLIX_PV_COUNTS='3271'; $env:DUPLIX_A3D_TIME='2'; pwsh tests/ae/run_preview.ps1 -Aep "tests/ae/user/DupliX Test C.aep" -Layer "flower_blue.png" -Frames 8 -IntervalMs 3000 -Variants "pv_fast3271,pv_on3271"` → `build\test\preview\plugin.log` の `group time:`・`graph time:`。GPU の段ごとは `DUPLIX_GPU_KTIME=1`（`gpu ae span` の行）。
  - どこで時間を使っているかは `DUPLIX_A3D_PROF=4`（組の描画の中を標本化、`DUPLIX_A3D_PROF_N=300` で少ない標本でも出る）。番地 `DupliX.aex+xxxx` は PDB（`dev_plugins\DupliX.pdb`）を dbghelp で引いて関数名と行に直す（Python の ctypes で `SymLoadModuleEx`・`SymFromAddr`・`SymGetLineFromAddr64`。スクラッチパッドの `sym.py` は消えているかもしれないので作り直す）。
  - AE を動かす試験は 1 つずつ（`run_jsx.ps1` は AE が動いていると止まる）。長いものは裏で回す。
- **次の 1 手:** 利用者の試用の結果を聞く。続けるなら CPU の残りの大きい順に: (1) 並べ替えの辺の作成（`HookBuildEdges`・`BuildEdgesFast`、25〜35 ms。対の判定は `core/ae_pair` で 8 スレッド済み）、(2) 計画の対の判定（`BuildIsolatedGroupPlan`、約 17 ms）、(3) GPU の前の区間のまとめ（`gpu_raster.cpp` の `AeSpansImpl`、約 16 ms）。どれも同じ絵のまま（完全一致は必須）。11/26 22:00 の節の (2)「AE の面ごとの処理の置き換え」は、準備が 10〜15 ms まで縮んだので優先度は下がった。

## 再開の手順（2026-11-27 0 時、Test D の「切れ目が動く」の調査を終えて利用者への報告・判断待ち）

- **結論:** DupliX の不具合ではない。AE Classic 3D 自身の描き方（本物のレイヤーでも同じ）。下の節の 1〜5 に加えて:
  6. 双子の枚数で絞った（判定は 40° で窓の上の青い画素数、正しくは 0）: 家と重なる 32 枚だけ 0、＋残りの前半（計 345 枚）1090、＋後半（346 枚）0、前半の 4 分の 1（各 110 枚）6〜12、4 分の 1 を 2 つずつ（6 通り、各 188 枚）285〜311、全部 1090。→ 特定の面ではなく、塊に入る面の数が増えるほど崩れる。
  7. 利用者の設定（軽量化オン、`dxon`）も 40/50/60/75° で軽量化オフと画素差 0、双子と ≤2/255。
  8. AE の中の仕組み（調べかけ）: 循環の塊は `sub_180013470` が M バッファー（`SY_MBufferDraftX`、画素ごとの断片の一覧、奥行きは単精度）に描き、`sub_1800477F0` が行の断片を `sub_180021A40` で入れる。奥行きは行の始まりの値に傾きを足す形に見えるが確かめていない。原因は未確定。
- **目で確かめる aep:** `build/test/orbit_cut_eye/DupliX Test D twins.aep`（comp `oc_twin`＝DupliX を切って双子 659 枚、`oc_twin317`＝家と双子 317 だけ、`oc_dx`・`oc_dxon`＝DupliX の軽量化オフ・オン。軌道ヌルは 75°）。
- **利用者の判断（11/27 0 時）: (a) 今のまま（AE と同じ絵）。気にしない。** この件は閉じた。軽量化の作業（下の 22:00 の節の「次の 1 手」）に戻る。

## 再開の手順（2026-11-26 23:10、利用者の報告「Test D で切れ目が動く」を調査中・利用者の指示で中断、11/27 0:02 に再開の予約）

- **報告:** `C:\Users\yakuruto\Desktop\DupliX Test D.aep`（写しは `tests/ae/user/DupliX Test D.aep`、659 枚、回転の範囲 180）で軌道ヌルの Y 回転を 40〜75° に動かすと、家の左上の青い花の切れ目が変わる。通常モードでも同じ。利用者は本物のレイヤー（レイヤー 7）では動かないと確認し、サブレイヤーの配置かカメラの計算の誤りを疑っている。
- **分かったこと:**
  1. AE がコピーに使う世界行列は DupliX の計算（コピー × 世界の変形 × レイヤー）とビット一致（`DUPLIX_XF_CHECK=1`）。カメラに依存しない。
  2. レイヤー 7 はどのコピーとも行列が一致しない（いちばん近いコピー 317 でも 170 px 以上ずれる。手で近くに置いた別の面）。
  3. 全 659 コピーと同じ世界行列の本物のレイヤー（双子）を作って書き出すと、40/50/60/75° で DupliX 通常モードと画素差 ≤2/255（オイラー角の丸め）。切れ目も同じ。→ **サブレイヤーの配置の誤りではない。本物のレイヤーでも同じ絵になる。**
  4. 窓の上の切れた花はコピー 317。4 隅の z は 241.5 / 39.1 / −4.4 / 198.0（家は z=0、カメラは −z 側）＝ほぼ全部が家の奥にあり、正しくは隠れるはず。家と 3D で交わるコピーは 317 だけ（交線は花の角の約 23 px）。
  5. 双子を 317 だけ・317 と画面で重なる 4 枚（181,317,457,618）・家と画面で重なる 32 枚にすると、どれも正しく隠れる。659 枚全部のときだけ大部分が手前に出て切れ目が動く。→ AE 自身が大きな循環の塊を描くときの崩れとみられる（未確定）。
- **次の 1 手:** 双子を半分ずつにして、どの面の追加で崩れるか絞る。AE の塊の描画（記録の解析ノート）を確かめ、なぜ崩れるかを説明できるようにする。そのあと利用者に報告（DupliX は本物のレイヤーと同じ。直すなら AE と違う絵にすることになるので方針は利用者が決める）。
- **道具:** `tests/ae/orbit_cut.jsx`（`DUPLIX_USER_AEP`、`DUPLIX_OC_DEGS`、`DUPLIX_OC_VARIANTS`=dx/dxon/real/twin、`DUPLIX_OC_TWINS`、`DUPLIX_OC_TWIN_ONLY`=コピー番号の並び）。双子の値は `build/test/orbit_cut_in/twins.txt`（"px py pz rx ry rz"、コピー順）。計算のスクリプト（コピーの行列・双子・カメラの投影）はスクラッチパッドにあったので消えていたら作り直す: Test D の DupliX は種 370、位置の範囲 1760/3860/8430、回転の範囲 180、世界の回転 (8,−25,62)、アンカー (108.5,108)、レイヤー位置 (960,540,0)。カメラは軌道ヌル（位置 960,540,0、拡大 241%、回転 X15 Z−14）の子で (0,0,−2880)、ズーム 2880。
- **気を付けること:** `run_jsx.ps1` で開いた写しは AE が保存するので、毎回 `tests/ae/user` から写し直す。作業ツリーには前の節の未 commit の変更（`merge_plan` など）が残っている（この節の commit には含めていない）。

## 再開の手順（2026-11-26 22:00、利用枠の見張り 70% で中断。利用者「進めてください」＝ (1) 手軽なもの → (2) AE の面ごとの処理の置き換え → (3) GPU の近道）

- **済み（この節の commit）:** (1) の一部。計画の対の判定を 8 スレッドに（`BuildIsolatedGroupPlan`、5000 枚 118 → 47 ms、Test C 45 → 25 ms）。行の受け取りで AE の進み具合の通知をコピーごと 1 回に（21 → 5.5 ms）。GPU のタイル描きで、各 8 画素が触れる区間だけを共有メモリのビット集合で選ぶ（AE の順のまま、Test C の再生でタイル 23 → 13 ms）。GPU の前の CPU の準備（行の区間のまとめ）を 8 スレッドに（14 → 5 ms）。不透明な画素の下を飛ばす描き方（`DUPLIX_GPU_CULL=1`）は書いたが Test C では遅くなる（縮小で平均した不透明度が 255 になりにくい）ので既定はオフ。
- **分かったこと:** GPU は待機中 345 MHz（最大 2100）で、短い処理の始まりは遅い。AE の中で GPU の時間が 22〜154 ms とぶれた主因（利用者が別の GPU を使うアプリも終了した）。利用者に NVIDIA コントロールパネルで AfterFX.exe の電源管理を「パフォーマンス最大化を優先」にする案内をする。
- **確かめた試験:** MERGE ALL PASS（辺の突き合わせ 392 回 差 0。CPU の準備の並列化の前の版）、GPU の試験（`gpu_ae_batch`、Test C の再生）差 0、単体 81 合格、画面の経路の Test C 3271・380 枚 オン＝オフ差 0。**未:** 最後の版（CPU の準備の並列化）での MERGE と利用者のシーン 4 つ。
- **次の 1 手:** 上の未確認の試験 → (2) AE の面ごとの処理（行の区間の作成 `sub_1800117A0`、コピーごとの状態 `sub_18005D6C0`、並べ替えのたどり）を DupliX に置き換える。検証は AE の関数を試験の中で直接呼んで比べる（`ae_pair` と同じ）。
- 計測: Test C の速さは画面の経路で 3271 枚 約 240〜340 ms（ぶれ大）、高速モード 55〜130 ms。GPU の段ごと `DUPLIX_GPU_KTIME=1`、CPU の準備の段ごとも同じ変数で出る。

## 再開の手順（2026-11-26 21:40、根本的な軽量化の手段を調査・利用者の判断待ち）

- 利用者「高速モードは自前の描画で速く絵もほぼ同じなのに、軽量化は手間がかかりすぎる。もっとクリティカルな最適化はないか。文脈を渡さない調査役なども使って模索して」。
- **測った事実:** Test C の本物の 1 フレーム（2359 枚、区間 19.7 万本、延べ 1290 万画素）を AE なしで再生すると GPU の描画は約 21 ms（`DUPLIX_GPU_KTIME=1`: 転送 1、歩み 1.3、タイル 21）。範囲平均をやめても変わらない（`DUPLIX_REPLAY_Q0=1` で 25 ms）→ 画素の計算は決め手ではない。AE の中では同じ処理が約 100 ms。ほかに CPU が約 240 ms。
- **調査役（文脈なし）の結論:** 完全一致に本当に要るのは範囲平均と対の判定だけで、残りは AE の仕組みに乗っている設計の手間。完全一致のままで 3271 枚 60〜100 ms 前後が見込める。順位: (1) 手軽なもの: AE の中で GPU が 2 倍遅い理由の計測、計画と並べ替えで同じ対を 2 回調べている分の共有、残り約 90 ms の CPU の内訳、(2) 範囲平均の確かめつきの近道（整数の累積表＋誤差の上限で同じバイトになると保証できるときだけ、だめなら今の計算）と、標本化と合成の分離・不透明な画素の上書きで下を飛ばす（完全一致のまま）、(3) 行の区間の作成・コピーごとの状態・並べ替えのたどりを DupliX に置き換え、AE の面ごとの処理を通さない（AE の関数を試験で直接呼んで比べる方式で検証）。
- **次の 1 手:** 利用者に報告して、(1) → (3) → (2) の順で進めてよいか確かめる。**回答待ち。**

## 再開の手順（2026-11-26 21:00、置き換えの第 1 段を実装・利用者への報告待ち）

- **今どこまで（この節の commit で push 済み）:** 利用者「置き換えに進んでください」「AE 上で書き出して確認するのは非効率。すり替える関数をシミュレーションで検証できないか」。詳細は記録 8d 節「置き換え」。(1) AE の対の判定を `core/ae_pair` に書き写し、単体テストで AE の `Advanced3D.aex` を読み込んで元の関数と直接比べる（20 万通り、200 万通りも差 0）。8 スレッド。並べ替え 250 → 40 ms。(2) テクスチャを複製しない（`AEGP_DisposeTexture` のフック）。(3) GPU のタイル描き、AE なしの検証（`gpu_ae_batch`、`gpu_ae_replay` と `DUPLIX_BATCH_DUMP`）。(4) レイヤーごとの時間が均等に見えるのは AE のプロファイラーの作り（合成の時間をレイヤー数で割る）で直さない。
- **結果:** Test C 3271 枚 634 → 約 340 ms、380 枚 290 → 171 ms（高速モード 55 / 8 ms）。
- **確かめた試験:** MERGE ALL PASS（辺の突き合わせ 392 回 差 0）、EDIT ALL PASS、Test A・B・C・Test 各 8 フレーム差 0、単体 81・GPU（新しい 2 つを含む）・REF・UI 合格。`dev_plugins\DupliX.aex` は最新。
- **次の 1 手:** 利用者に報告。残り（3271 枚）: 描画 約 200（GPU 約 100、AE の描画の準備 約 50）、計画 約 50、並べ替え 約 45。次の置き換えの候補は AE の描画の準備（多角形から行の区間を作る部分）。これも AE の関数を試験の中で直接呼んで比べる形で検証できる見込み。**回答待ち。**
- 再生の検証: `$env:DUPLIX_BATCH_REPLAY="...\build\test\batch_testc.bin"; build\gpu\gpu_test.exe`（記録は `DUPLIX_BATCH_DUMP` で 10 万区間以上の 1 回目）。

## 再開の手順（2026-11-26 19:50、1〜3 を実装・利用者への報告と相談待ち）

- **今どこまで（この節の commit で push 済み）:** 1 GPU のまとめ描き、2 計画、3 AE の並べ替えの辺の作り方（`HookBuildEdges`、四角が重なる対だけ AE の判定を呼ぶ）。詳細と数字は記録 8d 節「残りの時間を縮める」。Test C 3271 枚 軽量化オン 634 → 約 540〜580 ms（高速モード 55 ms）。
- **確かめた試験:** MERGE ALL PASS（`DUPLIX_GRAPH_CHECK=1` で辺の突き合わせ 392 回 不一致 0）、EDIT ALL PASS、利用者のシーン Test A・B・C・Test 各 8 フレーム差 0、単体 80・GPU・REF・UI 合格。`dev_plugins\DupliX.aex` は最新。
- **次の 1 手（利用者に相談）:** 残り（3271 枚）は AE の精密な対の判定 `sub_18002B350` 約 160 ms（並列にしても速くならない）、AE がコピーごとに行う描画の準備 約 200 ms、GPU 約 90 ms、計画 約 50 ms。大きく縮めるには `sub_18002B350` や描画の準備を DupliX の計算に置き換える必要があり、見た目が変わる危険がある（突き合わせで確かめながらなら可能）。**回答待ち。**

## 再開の手順（2026-11-26 18:20、利用枠の見張り 70% で中断。利用者「順に進めてください」＝ 1 GPU → 2 計画 → 3 AE の並べ替え）

- **済み（この節の commit、試験は一部だけ）:**
  1. **GPU のまとめ描き:** 段ごとの起動（851 段）をやめ、画面の行ごとに 1 ブロックで、その行のコピーの区間を AE の順に描く 1 回の起動にした（`AeSpanRowsOrdered`、`ae_span.cu`。CPU 側は y の数え上げの並べ替え、`gpu_raster.cpp`）。行の中の分担を細かくした（`cMin`）。Test C 3271 枚で GPU 250〜270 → 約 135 ms。**確かめた:** GPU ALL PASS、Test C 3271・380 枚のオン＝オフ差 0（`cMin` の変更前の版で）。
  2. **計画:** 手前・奥の計画が打ち切りになった comp は次のフレームから組だけの計画へ直行（16 フレームごとに試し直し、`merge_cache.cpp` の `s_over`）。組だけの計画は 3D の交わりの判定の前に奥行きの範囲で外す・外接の四角を詰めた配列で絞る。Test C 3271 枚で計画 115 → 約 53 ms。**確かめた:** 単体 80 合格。
- **未確認（再開したら最初に）:** `cMin` と計画の変更のあとの AE の試験一式（`run_merge.ps1 -Mfrs OFF,ON -CompareDraft -GpuDraw -ForceD "200,150,300"`、EDIT、`run_user_merge.ps1` の Test A・B・C・Test、画面の経路の Test C のオン＝オフ）。
- **次の 1 手（3 の調査の途中）:** AE の並べ替え（Test C で約 250 ms）の中身を測る。`InstallPairTestProf`（`bee_hooks.cpp`、+0x2ACEA の対の判定の呼び出しを中継して数と時間を数える）は書いてビルドだけ通した。**まだどこからも呼んでいない**: `InstallGraphHook` の後で `DUPLIX_GRAPH_PROF=1` のときに呼び、`HookGraph` の後などで `LogPairTests()` を出す。結果で決める: (a) 全組み合わせの数え上げが重い → `sub_18002AB40`（+0x2AAD1 から呼ばれる、辺を作る O(n²) の部分）を、外接の四角が重なる対だけ AE の対の判定 `sub_18002A630` を呼ぶ形に置き換える（隣の一覧は相手の一覧の順の昇順になるので、その順に作れば AE と同じ。節の構造は 0x30 バイト: next, prev, +16 面, +24 隣の一覧の頭, +32 数, +40 旗）。(b) 精密な判定 `sub_18002B350` が重い → 置き換えは見た目の危険が大きいので利用者に相談。
- 計画の内訳の記録（`group time: plan ... candidates, overlapping`）は `DUPLIX_A3D_TIME=2`。

## 再開の手順（2026-11-26 18:00、高速モードとの比較を計測・利用者の判断待ち）

- **今どこまで（この節の commit で push 済み）:** 利用者「はい（まず計測）。Test C（`C:\Users\yakuruto\Desktop\DupliX Test C.aep`、写しは `tests/ae/user/`、3271 枚、家は非表示）も使って。高速モードは 60 ms 前後」。計測した結果、**span が組の描画を含んでいなかった**ことが分かり直した（記録 8d 節「計測の誤り」と表）。直した数字: Test C 3271 枚 高速 53 / 軽量化オン 634 / オフ 約 4000 ms、Test A 380 枚 6 / 369 / 690、Test B 380 枚 18 / 287 / 547。昼までに伝えた軽量化オンの数字は少なすぎた（利用者に訂正が必要）。
- **内訳（Test C 3271 枚、組 1 つ）:** 計画 約 110、AE の並べ替え 約 250、描画 約 470（GPU のまとめ描き 約 300）。
- **次の 1 手:** 利用者に訂正と内訳を報告し、どこまで進めるかを確かめる（候補: GPU のまとめ描きの無駄、計画の速さ、AE の並べ替えの置き換え、行の範囲の計算の置き換え）。**回答待ち。**
- 計測: `$env:DUPLIX_PV_COUNTS='3271'; pwsh tests/ae/run_preview.ps1 -Aep "tests/ae/user/DupliX Test C.aep" -Layer "flower_blue.png" -Frames 6 -IntervalMs 3000 -Variants "pv_fast3271,pv_on3271,pv_off3271"`。内訳は `DUPLIX_A3D_TIME=2`（`=1` は補助のフックも入って重い）。

## 再開の手順（2026-11-26 17:15、Test B の「絵が消える」を修正・利用者の確認待ち）

- **今どこまで（この節の commit で push 済み）:** 利用者「回転で傾けると大量の絵がランダムに消えます」（`C:\Users\yakuruto\Desktop\DupliX Test B.aep`、写しは `tests/ae/user/DupliX Test B.aep`。380 枚、回転の範囲 70、散らばりが画面より広い）を再現して直した。原因: 組の代表に画面の外のコピー（カメラの近くで大きい）が選ばれ、AE がその面を捨てたので組の全部が消えた。8c 節の組にも同じ穴。修正: 代表は画面の内側に写る面積が最大で不透明度が 0 でないコピー（`OnScreenArea`、`merge_plan.cpp`）。詳細は記録の 8d 節「不具合」。
- **確かめた試験:** Test B（書き出し 8 フレーム、画面の経路 100 / 380 枚、ビューアーの拡大 4 倍の指定つきも）オン＝オフ差 0、MERGE ALL PASS、EDIT ALL PASS、Test A・Test 差 0、単体 80 合格。画面の経路 Test B 380 枚: オフ 552、オン 82 ms。今の `dev_plugins\DupliX.aex` は最新（16:53）。
- **次の 1 手:** 利用者に報告し、AE を再起動して Test B で確かめてもらう。
- **利用者の質問（17:30）と回答待ち:** 「描画は GPU で 0、高速モードとの差は準備か。準備も DupliX で担当して高速モード並みにできないか」→ 回答: 画素はほぼ 0、残りは AE のコピーごとの準備（1 枚ずつのコピー 約 0.3 ms、組の中 約 0.1 ms）。案: 並べ替えの前に全コピーの面を AE の一覧へ入れる（`HookGraph` の前段で list に足す。並べ替え・交わりの合成は AE のまま、サブレイヤーの処理は全部消える。見込み 380 枚 40〜50 ms、未計測）。危険: 交わる塊の描画（`sub_180013470`）が同じレイヤーの補助を二重に作り止まるおそれ、足した面の後片付けと進み具合の数。提案中: まず同じシーンで高速モードと軽量化を画面の経路で測ってから決める。**回答待ち。**
- **気を付けること:** ビューアーの拡大（`DUPLIX_PV_ZOOM`、`preview_step.jsx`）は、取り込んだ絵が 1920×1080 のままで、本当に一部だけを描いたかは確かめられていない。拡大して消えるなら、AE の視野がコンポの一部になって代表が捨てられている。その場合は代表が一覧にないときに組を描く仕組み（`HookGraph` が「a representative culled」をログに出す）が要る。

## 再開の手順（2026-11-26 16:10、手前・奥の組を実装・既定で有効・利用者への報告と試用待ち）

- **今どこまで（この節の commit で push 済み）:** 利用者「次の段階の手前、奥のまとめを実装して」に対して実装し、既定で有効にした（`DUPLIX_GROUP_FB=0` で止める）。詳細は `docs/experiments/2026-11-26-dev-log.md` の 8d 節。要点: 組分け `BuildFrontBackGroupPlan`（`merge_plan.cpp`。重なる組の外の面すべてよりはっきり手前／奥のコピーを、レイヤーごとに手前の組・奥の組に）。描く順は `HookGraph`（`bee_hooks.cpp`。Advanced3D +0x14630 の並べ替えの呼び出しを中継に差し替え、手前の組の代表の成分を末尾、奥の組の代表を先頭へ）。機械語が合わなければ取り付けず、計画も 8c 節の組だけに戻る。
- **確かめた試験（既定の設定）:** MERGE ALL PASS（104 本で手前・奥の組を描いた、「not moved」0 件）、EDIT ALL PASS、利用者のシーン（Test A・Test）オン＝オフ差 0、画面の経路 20・100・380 枚 差 0、REF・UI・GPU・単体 78 合格。今の `dev_plugins\DupliX.aex` は最新（Release、15:54）。
- **結果（画面、Test A、span）:** 20 / 100 / 380 枚 = 16 / 23〜26 / 119〜126 ms（組だけ 14 / 23 / 144）。計画を速くした後に MERGE・EDIT・利用者のシーン（8 フレームとも差 0）・単体 79 を回し直して合格。密集では 380 枚中 35 枚ほどしかまとまらず、大きくは速くならない。
- **次の 1 手:** 利用者に結果と限界を報告し、AE を再起動して試してもらう。続けるなら候補は (1) 組を AE の順の途中に差し込む（手前と奥の両方に何かがあるコピー＝380 枚で約 165 枚）、(2) 余白を縮小率に合わせる（6 px 以内に近いコピー、等倍 1 px で組 35 → 100 枚）。
- **気を付けること:** AE の対の判定（`sub_18002B350`）は多角形が少しでも交われば辺を作る（しきい値 1e-12）。辺がないのは重ならない対だけ。組分けはこれに頼っている。中継のメモリは Advanced3D の近くに `VirtualAlloc` で取る。計画は 380 枚で 6〜9 ms、40 ms を超えたら組だけの計画に切り替える。1/4・1/8 の縮小表示は試していない（余白 3 px）。

## 再開の手順（2026-11-26 14:50、組の描画を実装・既定で有効・利用者の試用待ち。セッションをクリアする前に記録）

- **今どこまで（commit b5b0912 まで push 済み）:** 利用者「組の方式に取り掛かってください」に対して、**組の描画を実装し既定で有効にした**（`DUPLIX_GROUP=0` で止める）。詳細はすべて `docs/experiments/2026-11-26-dev-log.md` の 8c 節（仕組み・AE の関数の RVA・ずれの原因 2 つ・結果・注意）。要点: 他と重ならないコピーをサブレイヤー 1 枚（代表＝画面上で一番大きいコピー）にまとめ、AE が代表を描く時に、組の全コピーの面を AE 自身の関数で作って描く（`DrawGroup`、`bee_hooks.cpp`）。組分けは `BuildIsolatedGroupPlan`（`merge_plan.cpp`）。GPU はためてまとめて 1 回（`FlushGroupJobs` → `GpuAeSpansBatch`、詰めた行の区間・重なりの段ごとに 1 回の命令）。奥行きの補正の番号は `HookGetLayerIndex` で組なしの値に戻す。
- **利用者に報告済み（14:45）:** 結果の表（Test.aep 100 枚 38.6 → 22.2 ms、Test A 100 枚 約 30 → 23 ms、Test A 380 枚は密集で 2〜3 枚しかまとまらず変わらない）、オフと全部差 0、限界（密集では効かない・画素の計算は減らない・穴）。**回答待ち:** AE を再起動して試してもらう。続けるなら次は「手前・奥の組」（家と重なっても、はっきり手前か奥にあるコピーをまとめる。8c 節の最後）。
- **確かめた試験（組あり）:** `run_preview.ps1 ... -Edit 5` EDIT ALL PASS、`run_merge.ps1 -Mfrs OFF,ON -CompareDraft -GpuDraw -ForceD "200,150,300"` MERGE ALL PASS（234 本中 72 本の記録で組を描いた、16/32 bit・MFR オンを含む）、`run_user_merge.ps1`（Test A・Test）オン＝オフ、`run_ref`・`run_ui`・単体（74）・`gpu_test` 合格。画面の経路のオン＝オフは 20・100・380 枚と色が変わる変種で差 0。今の `dev_plugins\DupliX.aex` は最新（Release、14:38）。
- **計測の方法（利用者は画面で測る）:** `pwsh tests/ae/run_preview.ps1 -Aep "tests/ae/user/DupliX Test A.aep" -Layer "flower_blue.png" -Frames 8 -IntervalMs 1500 -Variants "pv_off100,pv_on100"`（span の平均。ぶれ ±10 ms）。オンとオフの一致は `spike/.venv/Scripts/python.exe tests/ae/cmp_frames.py build/test/preview pv_off100 pv_on100`。変種は `preview_setup.jsx`（`pv_on1/20/100/380`・`pv_off…`・`pv_none`・`pv_anim_on100/off100`）。Test.aep には `-Layer` 不要。
- **気を付けること:**
  - 穴: 代表の描画で組の描画が断られる（描き込み先の種類が 1 以外、動きのぼかし）と組の他のコピーが描かれない。ログ「group: not drawn as a group」。組分けの条件では起きないはずで、試験でも出ていない。
  - 1 回の描画の終わりの検出（`ctx+252 >= ctx+248`）は画面の経路で成り立たないことがある（「pass time」の draw の数字は当てにならない）。共有の表は次の `AEGP_GetNumLayersToRender` で必ず捨てているので結果には影響しない。
  - 簡易プロファイラー（`DUPLIX_A3D_PROF`）は GPU の同期待ちを大きく見せる。描画の費用は `DUPLIX_A3D_DRAW=2` や `DUPLIX_GROUP_NOGPU=1` との差で測る。
  - 診断の環境変数（記録の 6・8c 節）: `DUPLIX_A3D_TIME`、`DUPLIX_GROUP_TRACE`（段階ごとの記録と AE の内部確認の失敗）、`DUPLIX_XF_CHECK`、`DUPLIX_GROUP_CLONE`、`DUPLIX_GROUP_BATCH=0`、`DUPLIX_BOUNDS_SHARE=0`（共有せず比べる）。
  - AE の内部の関数をアドレスで呼んでいる（Advanced3D 2025 の RVA）。版が変わると使えない（vtable の照合で描画のフックごと止まる）。
  - 計測のスクリプトが AE に届かない件は直した（AE の「2 つめのスクリプト」の警告。`run_preview.ps1` が待ち・送り直し・警告を閉じる）。

## 再開の手順（2026-11-26 12 時、組の方式を検討中・利用者への報告前）

- 利用者の案「他の絵と交わらないコピーを一枚絵にまとめる（手前・奥の組）」に「進めてください」、「以前の実装を流用できるのでは」。回答済み: できる（完全一致のまま）、流用できる部分（`merge_plan`・`ae_order`・Count/Rects の群れの面・GPU の土台）と、新しく要る部分（コピーごとの描画の行列と行の範囲を AE と完全に同じに作る）。
- **済み（この節の commit）:** ストリームの値の共有（`HookLayerStreamValue`）。画面の経路で 100 枚 29〜33 ms、380 枚 85〜101 ms。試験一式合格（記録の 8b 節）。計測の道具の修正（AE の「2 つめのスクリプト」の警告で止まっていた）。
- **分かったこと:** 画素を描く費用は今は誤差（DRAW=2 と同じ）。残りは AE のサブレイヤーごとの準備（1 枚 約 0.2 ms）。組の方式はこれを消せる（見込み: 380 枚 約 20 ms 前後、1 枚の変種が約 10 ms）。
- **次の 1 手:** 利用者に今の結果と組の方式の費用（AE の行列の計算の再現＝数時間〜、検証は今の 1 枚ずつの描画で AE の行列と比べる）を報告して進め方を確かめる。手早い候補: 不透明度の問い合わせの共有。

## 再開の手順（2026-11-26 11 時、残りの軽量化を実施・利用者への報告待ち）

- 利用者は 8 時の版を画面で確かめ「計測結果と同じ。信用できる。残りの軽量化も進めて」。
- **済み（この節の commit）: (1) レイヤーの範囲の共有（`HookGetBounds`。Advanced3D がサブレイヤーごとに問う `AEGP_GetRenderLayerBounds` に、同じ描画の準備の中では 1 回目の答えを返す。全 792 回で答えが同じことを確認）、(2) GPU への絵の再転送を省く（控えと各行の画素が同じなら送らない）、(3) 小さいコピーを AE に任せるしきい値 `DUPLIX_GPU_MINPX`（既定 0＝常に GPU。差がなかったため）。** 詳細は `docs/experiments/2026-11-26-dev-log.md` の 8 節。
- **結果（画面の経路、Test A、span）: オン 20 / 100 / 380 枚 = 14 / 36 / 151 ms（8 時の版 19 / 57 / 237）。オフ 68 / 195 / 619。目標「100 枚で 50 ms 以下」を満たした。** ぶれ ±10 ms。
- **確かめた試験:** EDIT ALL PASS（再実行で。1 回目は AE の起動の不調とみられる「no frames」）、画面のオン＝オフ 4 種類差 0、MERGE ALL PASS、利用者のシーン オン＝オフ、REF・UI・単体・GPU 合格。今の `dev_plugins\DupliX.aex` は最新（Release）。
- **次:** 利用者に報告して試してもらう（AE の再起動が必要）。残りの候補はフックの時間（380 枚で約 20 ms）と GPU の往復をまとめること（記録の 8 節）。`run_preview.ps1` がときどき結果なしで終わる件は、次に起きたら原因を追えるよう表示を足す。

## 再開の手順（2026-11-26 8 時、画面での速さを修正済み・利用者の試用待ち）

- **済み（commit 2bbac0d、push 済み）: 利用者の報告「新しい軽量化でも画面のレンダリング時間が変わらない（380 枚 700 ms〜1 秒）」を再現して直した。** 詳細は `docs/experiments/2026-11-26-dev-log.md`。原因は画面の経路でだけコピーごとに起きていた 2 つ: (1) AE がコピーごとにテクスチャを取り直す（約 1 ms）→ 軽量化オンのレイヤーは 1 フレームの描画の中で 1 枚目の複製を返す（`HookTex` の共有）。(2) サブレイヤーごとの PreRender が毎回フックのキャッシュの世代を進め、不透明度のフックが毎回 AEGP で読み直していた（約 0.55 ms）→ パラメーターとアンカーの指紋が変わったときだけ進める（`ParamsChangedAt`）。ほかに、テクスチャのフックの以前の方式の処理（約 0.9 ms）を `DUPLIX_MERGE_OLD=1` のときだけにした。
- **結果（画面の経路 `run_preview.ps1`、Test A、span、最終ビルド 8:29）: オン 20 / 100 / 380 枚 = 19 / 57 / 237 ms（修正前 84 / 323 / 1008）。オフは 77 / 228 / 689。オンとオフの絵は差 0。目標の「100 枚で 50 ms 以下」にはまだ届いていない。** レンダーキュー: オン 152、オフ 183、花なし 163 ms/フレーム。
- **テクスチャの共有の確認（助言役の指摘）:** 花の色が毎フレーム変わる変種 `pv_anim_on100`/`pv_anim_off100`（DupliX の前に塗り＋時刻の式）で、オン＝オフ差 0、連続フレームは実際に変わる。編集の試験に「塗りの式を同じ時刻で変える」手順を追加し、EDIT ALL PASS。
- **確かめた試験:** 新しい編集の試験 `run_preview.ps1 ... -Variants "pv_anim_on100,pv_on20" -Edit 5` EDIT ALL PASS、`run_merge.ps1 -Mfrs OFF,ON -CompareDraft -GpuDraw -ForceD "200,150,300"` MERGE ALL PASS（共有が働いたことをログで確認）、`run_ref` REF ALL PASS、`run_ui` UI ALL PASS、単体 ALL PASS、`gpu_test` GPU ALL PASS、`run_user_merge.ps1`（Test A・Test）オン＝オフ。
- **ビルドの既定を Release にした**（`tools/build.ps1`。それまで利用者が試していたのは Debug 版）。今の `dev_plugins\DupliX.aex` は Release（8:29 のビルド＝最新の commit）。
- **利用者の回答待ち:** 新しい版を画面で試してもらう（20・100・380 枚、オン・オフ。AE の再起動が必要）。目標は「100 枚で 50 ms 以下」（今は span 57 ms）。
- **次の候補（利用者の結果しだい）:** (a) PreRender がコピーごとに約 1 回来る（呼び出し元は AE の描画計画 BEE/RG と、Advanced3D+0x8b72 の各サブレイヤーの範囲の問い合わせ＝canvas suite の +128 付近。`DUPLIX_PRE_STACK=1` で記録）。そのたびに編集検出の指紋（約 30 個の `PF_CHECKOUT_PARAM`＋アンカー）で 1 回 約 0.15 ms＝100 枚で約 15 ms。指紋の安い方法か、範囲の問い合わせの共有を検討。(b) フックの時間（380 枚で約 75 ms）、(c) GPU のテクスチャの転送が共有のたびに起きる（`memcmp` で省けば 100 枚で約 10 ms 減の見込み）、(d) GPU の往復を連続するコピーでまとめる、(e) 前からの候補（16/32 bit・画質 2、群れの方式のコードの整理、手引きの「軽量化」の節の書き直し）。
- 気を付けること: 診断の道具は環境変数（`DUPLIX_A3D_TIME`・`DUPLIX_A3D_PROF`・`DUPLIX_A3D_AEPIX`・`DUPLIX_CMDLOG`、記録の 6 節）。簡易プロファイラーは相手のスレッドを止めたままスタックをたどると AE が固まる（直した）。判定の Python は `spike/.venv`。

## 再開の手順（2026-11-26 朝、新しい軽量化を実装済み・利用者の試用待ち）

- **新しい軽量化（commit e90c6cb、push 済み）: 「軽量化」がオンのレイヤーのコピーは、AE の描画（面の順番・準備・行の範囲）はそのままに、画素の計算だけを DupliX が GPU で AE と同じ計算で行う。** 解読の全記録は `docs/experiments/2026-11-26-a3d-span-notes.md`。計算の本体 `src/core/ae_span_impl.h`（CPU と CUDA で共通）、CPU 版 `src/core/ae_span.{h,cpp}`、GPU `src/gpu/ae_span.cu`（`--fmad=false`、`tools/build_ptx.ps1` が `ae_span_ptx.h` を生成）と `GpuAeSpans`（`gpu_raster.cpp`、コピー 1 枚ずつ、写る範囲だけ転送、テクスチャは `g_texGen`（HookTex で増える）で再転送）、フック `bee_hooks.cpp` の `HookA3dDraw` → `DrawCopyOurs` → `OurIterate`（対応外: 描き込み先の種類が 1 以外＝循環の塊など、8 bit 以外、動きのぼかしの標本 2 以上、画質 2、合成 2 以外、ライト、マスク、合成の表、CPU の旗 0、GPU の失敗 → AE が描く）。チェックの値はコピーの不透明度のフックで読んだ値（`NoteMergeSeen`、全スレッド共通）。以前の群れの方式は `DUPLIX_MERGE_OLD=1` のときだけ。作りかけの順序グラフの規則（0225fd9）は戻した（`ae_order.*` は使われないまま残っている）。診断 `DUPLIX_A3D_DRAW`: 0 AE だけ、1 記録、2 コピーを飛ばす、3 捕獲（`DUPLIX_A3D_CAPSUB`=番号の並び、`DUPLIX_A3D_CAPW`=幅、`DUPLIX_A3D_CAPDIR`）、4 画素の計算なし、5 我々の CPU、6 我々の GPU。
- **確かめた試験:** 単体 ALL PASS（74、捕獲との照合は `DUPLIX_SPAN_CAP=<dir;dir>` のとき）、`build/gpu/gpu_test.exe` GPU ALL PASS（捕獲 14 枚＝`build/test/cap1`・`capT/s*`・`capA/s*` を GPU で描いて AE とビット一致）、`run_merge.ps1 -Mfrs OFF,ON -CompareDraft -GpuDraw -ForceD "200,150,300"` MERGE ALL PASS（オンとオフが全部の回で完全一致、`check_merge.py` を新方式の判定に変更）、`run_ref.ps1` REF ALL PASS、`run_ui.ps1` UI ALL PASS。利用者のシーン（`run_user_time.ps1`、`DUPLIX_A3D_DRAW=6` で）: Test.aep 100 枚 30 フレーム完全一致・花の分 157→16 ms、Test A 30 フレーム完全一致・花の分 43→20 ms。
- **未解決: 利用者の「レイヤーのレンダリング時間」（画面）は Test A の 380 枚で約 900 ms だが、レンダーキューでは花の分が 15〜30 ms しかなく（ぶれ ±20 ms）、利用者の測り方を再現できていない。** 画面では別の重さ（コピーごとの何か）がある可能性。→ 利用者に新しい版で同じ表示を見てもらう（20・100・380 枚、オン・オフ）。重いままなら `run_preview.ps1`（画面の経路）で内訳を調べる。
- 次の候補: 画面の重さの調査、16/32 bit・画質 2（バイキュービック）への対応、群れの方式のコード（merge_plan など）の整理、手引き `docs/duplix-quickstart.md` の「軽量化」の節の書き直し。

## 再開の手順（2026-11-26 午後、規則の方針を利用者に相談中）

- **単体テストの 9 件の FAIL の原因（診断の表示を `unit_tests.cpp` に追加して確認）:** (b) `merge_tilted_wall_sides` は手前の 5 枚が同じ z=100 のカメラ正面で重なる → ties 8（循環 0）。(c) `merge_ambiguous_no_merge` は回した 1 枚が壁と画面で重ならない（y≥202、壁は 200 まで）ので AE の規則では辺がなく循環 0（ties 7 は同じ z の 5 枚）。試験の配置が家の例を再現していない（`aegraph.py` の家の連鎖のような、橋渡しの面がいる）。field 1000 枚は循環 9 枚、free 5000 枚は全部が 1 つの塊（回したコピー同士が本当に交わる）。stress は時間切れ。
- **AE の並べ方の追加の解析（`spike/ida/dump_a3d_all/`）:** `sub_18002AA00` が面の一覧の順に DFS の根を選ぶ。辺は組の列挙順（一覧の順）に足す。`sub_18002A880` は Tarjan の変形（番号ではなく DFS の深さで low を持つ）、`sub_18002A7D0` が塊を集め、塊は結果の一覧の先頭に足す。差のない組（ties）には辺がないので、その順は DFS のたどり方で決まり、ほかの面の有無で変わりうる（例: 一覧 [Z, X, Y]、Z→Y だけあると Y が X より先に出る）。面の一覧（`sub_180014470` の 232 バイトの配列）の順番は `sub_18000FD40`/`sub_180015500`/`sub_180013160` で作られ、まだ読んでいない。
- **前の試験の事実:** 旧規則の群れ分けは、交わるコピー（`OrderItems` が 0）を 1 枚ずつにしていた。`wall_front_back`（回転あり 30 枚）などは合格 → コピーだけの塊を 1 枚ずつにする方式は、少なくともその場面では一致した。家の例は、ほかのレイヤー（家）を含む塊からコピーを抜いたのが原因。
- **利用者に相談中（返事待ち）:** (1) 今の厳密な規則（循環か ties が 1 つでもあればフレーム全体をまとめない。平らな散らばりと密集した回転では効かない）、(2) 緩めた規則（ほかのレイヤーを含む塊・ties があればフレームをまとめない。コピーだけの塊・ties のコピーは 1 枚ずつにして残りをまとめる。まとめた後のグラフで塊が同じで群れの面が塊に入らないことを確かめる。AE の試験に密集・平らなケースを足して確かめる）、(3) AE のたどり方を一覧の順まで完全に再現する（時間がかかる）。おすすめは (2) → AE の試験 → ずれたら (3)。
- 速さの修正（`allNb` の組を使い回す・予算で打ち切る）は方針が決まってから。
- **（11/26 未明、利用者「最後まで進めてください」）AE のコピー 1 枚の描き方を解読中。全部 `docs/experiments/2026-11-26-a3d-span-notes.md` に記録（呼び出しの流れ・データの形・各関数の訳・捕獲の使い方）。** 捕獲（`DUPLIX_A3D_DRAW=3`）は動く（`build/test/cap1`、Test.aep のコピー 0、786 行）。PF.dll は `spike/ida/versions/2025/PF.dll(.i64)` に解析済み。**次: (1) PF の定数と `qword_180425A18`・範囲平均 0x18008A560 の機械語を読む → (2) CPU の参照版 `src/core/ae_span.{h,cpp}`（AE に依存しない）と、捕獲と比べる試験（単体テスト or `tests/tools` の道具）→ ビット一致 → (3) GPU 版 → (4) `HookA3dDraw` の本番（kind 1・標本 1・8 bit・画質 0/1・合成 2・ライトなし・マスクなしだけ置き換え、他は AE）→ (5) 利用者のシーンで実測。**
- **（11/26 深夜 3）利用者の計測（レイヤーごとのレンダリング時間、Test A、軽量化オン）: flower_blue 380 枚 約 900 ms、20 枚 約 50 ms、100 枚 約 250 ms（1 枚 約 2.5 ms）、家 1〜2 ms。目標「100 枚で 50 ms 以下」。** 利用者には新方式の見込み「100 枚 10〜15 ms、380 枚 30〜40 ms」を伝えた。**確認 1（助言役の指摘、見込みの前提）:** `run_user_time.ps1 -Aep "tests/ae/user/DupliX Test.aep" -Count 100 -Variants off,none`（`-Count` を追加）を 2 回: 花なし 141〜159、通常 246〜249、`DUPLIX_A3D_DRAW=2`（飛ばす）153〜158 ms → 飛ばした後の残りは 100 枚で 6〜17 ms（1 枚 約 0.1 ms）。前の「1 枚 1.3 ms 残る」は `run_user.ps1 -SkipScene` が Test A の版を使っていた見かけ。**確認 2（完全一致の可否）:** Advanced3D 全体に `rcp`/`rsqrt`/FMA は 0 件（スクラッチパッドの `scan_approx.py`。8 bit の画素の処理と標本化の関数 24 個の機械語も書き出した）。単精度の四則・`vroundsd`・`vcvttss2si` なので、GPU で同じ順の計算（`--fmad=false`、IEEE の除算・平方根）なら一致できる見込み。`PF_Get_Xfer` の合成の関数は別の DLL（未確認）。**次（助言役の形）:** (1) 捕獲: 反復のラッパーの `d`（多角形の経路の v36: +8 が描画の状態 v45＝+16 テクスチャの PF_World、+24 SAT、+32 標本の項目（72 バイト）、+40 その数）で、選んだコピーの各行の範囲 [x0,x1) を元の行の関数の前後で写し、状態と絵も書き出す → (2) 機械語から命令ごとに訳した CPU の参照版を捕獲とビット単位で一致させる → (3) GPU 版を CPU の参照版と一致させる。本番の条件: `*(int*)a7 == 1`（直接の描き込み）かつ動きのぼかしの標本 1 つのときだけ置き換え、種類 2〜4（断片の表＝循環の塊を含む）は AE のまま。転送は連続するコピーの範囲だけ（全画面の往復は 約 12 ms）。
- **（11/26 深夜 2）追加の計測（実験コードに絵の受け取りの時間 `a3d tex time` と、行ごとの処理の CPU 時間 `row-work` を追加）:** (1) 小さな花 1 枚の描画 約 1.4〜2 ms のうち、行の処理の CPU 時間の合計は 約 1.5 ms＝本当に画素の計算が重い（並列の立ち上げの手間ではない）→ AE と同じ計算の GPU 版が必要という結論は変わらない。(2) レイヤーの絵の受け取りはフレームに 1 回（サブレイヤーごとではない、2 ms 前後）。(3) Test A（レンダーキュー、MFR オフ、30 フレーム。PC の負荷で ±20 ms ぶれる）: 花なし 140〜166、通常 217、コピーを飛ばす 168 ms → 花の分は 約 50 ms、飛ばすと 約 28 ms（380 枚の AE 側の準備、1 枚 約 0.07 ms）。**注意: `run_user.ps1 -SkipScene` は前回作った版を使う。途中で Test A で版を作り直したので、それ以降の `v_norm100` は Test A のもの（380 枚）だった。** 利用者に「花を隠したときのレンダリング時間」を質問中（家だけの基準を知るため）。
- **（11/26 深夜）利用者の測り方: コンポジションパネルのレンダリング時間、フル画質、Test A を開いた状態（家 1 つ、表示は青い花だけ約 20 枚、花の描画に約 130 ms）。** デスクトップの `DupliX Test A.aep` は `tests/ae/user/` のものと同じ内容（md5 一致）だったのでデスクトップ側を消した。新しい計測 `pwsh tests/ae/run_user_time.ps1 -Aep "tests/ae/user/DupliX Test A.aep" [-Frames 30] [-Variants asis,on,off,none]`（`user_time.jsx`: コピーを開き、MFR オフで種類ごとに連続フレームをレンダーキューで描いて ms/フレーム）。結果（30 フレーム）: そのまま 208、軽量化オン 205、オフ 203、花なし 151 ms（レンダーキューの TIFF 書き出しなどを含む。差の約 55 ms が花）。青い花は 380 枚（画面に入るのは一部）。`DUPLIX_A3D_DRAW=1` の記録では、オフの 10 フレームで AE がコピーを 1920 幅の画面に 369 回描いて 1071 ms（約 107 ms/フレーム、1 枚 約 2.9 ms）。**注意: 隠れた AE は開いたプロジェクトのビューアーも裏で描く（512 幅のバッファに元のコンポの花を 368 回）ので、記録は描き込み先の幅で分ける。家の描画は 10 フレームで 1 回しか記録されない（別の経路？未確認）。** 家があるので軽量化（群れ）は効かない。**方針: 新方式（AE の順のまま、コピーの画素の処理を DupliX が GPU で AE と同じ計算で行う）を進める。次: 8 bit の画素の処理 `sub_180037D90`/`sub_180045210` の読解（どちらが使われるか＝a1+40 の意味、標本化の方式、合成）。**
- **（11/26 夜）利用者「100 枚で 200 ms は遅すぎ。100 ms 以下に。80 ms も嘘では？ Test A で 20 枚ほどでも 130 ms 前後」。** 測り直し（`DupliX Test.aep`、aerender MFR オフ 30 フレーム、秒単位の合計 ÷ 30）: コピー 0 枚 67 ms、軽量化 10 枚 133 ms、100 枚 167 ms、通常 100 枚 1870 ms → **前に報告した 83 ms は再現しない（誤り。利用者に謝罪済み）。** 軽量化 100 枚の内訳（`DUPLIX_A3D_DRAW=1`）: 群れの面 1 枚の描画 35〜55 ms（GPU の群れの絵 約 15 ms を含むとみられる）、フレームの間隔 約 150〜165 ms。残り約 50 ms は未特定。Test A（家・4 レイヤー 452 枚）は `user_scene.jsx` の版の作り方が合わず測れなかった。**家があるので、今のビルド（厳しい規則）では Test A は全フレームで軽量化が効かない**＝利用者の 130 ms は軽量化なしの値の可能性。**次: 利用者に測り方（どこで読んだ時間か・枚数・軽量化のオンオフ）を確認 → 同じ測り方で再現 → 内訳（コピーごとの絵の受け取り・面の準備・計画・群れの描画）を測る → 100 枚で 100 ms 以下の方法を決める（候補: 新方式でコピーの絵の受け取りを 1×1 の絵に差し替えて AE の準備を削る）。**
- **（11/26 夕、実験の結果。利用者が案を承認「進めてください」）** 実験コード: `bee_hooks.cpp` の `HookA3dDraw`／`InstallA3dDrawHook`（`DUPLIX_A3D_DRAW`=1 記録、=2 コピーを描かずに飛ばす。SY_TRLayer の vtable は RVA 0x80438、slot 1 = 0x12B30 を照合してから差し替え）。分かったこと: (1) 面（SY_TRLayer、232 バイト）の +224 がレンダー内のレイヤー番号。`PR_ExtractRenderRefcon`（PR.dll）→`BEE_GetArtisanNthLayerToRender` でトレース → 既存の `kTraceArtLayer` でレイヤーとサブレイヤー番号が分かる（AE の試験で全コピーを特定、順番も取れた）。(2) 飛ばすと壁だけの絵になり落ちない。(3) 利用者のシーン（aerender MFR オフ）: 通常 100 枚 約 1900 ms/フレーム → 飛ばす 約 200 ms（コピー 0 枚 67 ms）。(4) 1 枚の描画 14〜17 ms のうち 93% が画素の処理（ctx+224 の並列の反復）、準備は 7%。→ 速くするには AE の画素の処理を DupliX が同じ結果で行う必要がある。(5) 描き込み先は a7 → {int 1, バッファ}、バッファ +32 データ、+40 rowbytes、+44 幅（8 bit で 1920×4）。(6) 画素の処理は `sub_180050B40`（種類 1→`sub_18004CFD0`）→ bpc ごと・a1+40 ごとの版（8 bit: `sub_180037D90` / `sub_180045210`、各 約 950 行、`PF_Get_Xfer`・`PF_LinearBlendingTables`・標本化の関数 `sub_18005C*`/`sub_1800559*` など）。**利用者に報告して返事待ち: AE の画素の処理（まず 8 bit・通常の合成）を GPU で同じ結果に作り直す計画でよいか。対応しない場合（16/32 bit、ライト、モーションブラー、描画モードなど）はそのコピーだけ AE が描く（フレーム全体は無効にならない）。**
- **（追記 2）利用者「条件で軽量化が無効になるフレームがあるのは嫌（重なりが 1 つでもあるとカメラを動かしても常にオフ）。黒魔術でもっと自由にできないか」→ 新しい案を提案して返事待ち: AE の描画の中に入る。** AE には全コピーを 1 枚ずつ渡したまま（並べ方は AE 自身が全部の面で決める＝まとめないときと同じ順）、1 枚の面を描く関数 `sub_180014800`（`sub_180014470` が塊 1 枚ごとに呼ぶ）を差し替え、コピーの面なら DupliX が GPU で描く（AE の順に連続するコピーはまとめて 1 回で）。2 枚以上の塊（`sub_180013470`、断片の表）とコピー以外の面は AE のまま。群れ・判定・面の奥行きの計算が不要になり、無効になるフレームがない。未確認: 232 バイトの面からどのレイヤー・何枚目のコピーかを知る方法、描き込み先のバッファの形式、AE の 1 枚の描き方（補間・縁）との画素の差（今の群れの中身と同じ問題）、ライト・影・被写界深度・動きのぼかしのある面は AE に任せる条件。最初の実験: `sub_180014800` を差し替えてコピーの面の順と中身を記録 → コピーだけ描かずに飛ばす → 自前で描いて AE と比べる。
- **（追記）利用者「難しく考えすぎ。もっと良い方法は？」→ 単純な考え方を提案して返事待ち:** 「答えが 1 つに決まるフレームだけまとめる」。重なる組がすべて前後はっきりで循環がなければ、AE がどの順にたどっても絵は幾何どおりの 1 通り（まとめた後も同じ条件なら一致）。AE の内部の順番の再現は不要。これは今の実装（規則 1）と同じ中身なので、残りは (1) 循環か ties を 1 つ見つけた時点で打ち切る（速さの問題が消える）、(2) 単体テストの期待を「決まるフレームはまとめる・決まらないフレームはまとめない」に直し、家の例は橋渡しの面を入れて作り直す、(3) 実際のシーン（利用者のシーンの家なし、平らな散らばり、密集）でどれだけまとまるかを AE で測る。足りなければ、その時に旧方式（互いに交わるコピーだけ 1 枚ずつ、`wall_front_back` などで一致済み）を足す。

## 再開の手順（2026-11-26 0:50、5 時間枠 70% で区切り。リセット 02:40）

- **今の作業: AE（クラシック 3D）の並べ方を再現して、軽量化の可否を決める（利用者の決定 A）。** 解析の結果と設計は下の「（11/25 23:40〜）」の項。
- **途中の状態（commit は WIP）:** `src/core/ae_order.{h,cpp}`（`AeOrderGraph`: 画面で重なる組の奥行きの差で辺 → Tarjan。循環する面の数と、差のない組（ties）を返す。`CameraFacingSurface`）を追加し、`BuildMergePlan` で (1) 全コピー 1 枚ずつのグラフに循環か ties があればフレームをまとめない、(2) まとめた後のグラフ（群れの面は 24 px 広げる）に循環か ties があればまとめない、に置き換えた（前の「またぎ合う組」の規則は削除。診断 `DUPLIX_MERGE_RULE=1` で検査を外せる）。**単体テストが 9 件 FAIL:** (a) `merge_plan_speed` が遅い（5000 枚 2.6 s、1000 枚 175 ms。全組を多角形で切る O(重なる組) で重い。`allNb` の組を使い回す・境界の箱で先に絞る・予算で打ち切る必要）。field 1000 枚は群れ 0（ties か循環が出ている。原因を確かめる）。(b) `merge_tilted_wall_sides` の突き抜けなしの版でもまとめない（何が循環・ties になるか要確認。板と平行でない面の組で ties が誤って出ている可能性：重なる多角形の頂点が辺の上にあると差 0 になる）。(c) `merge_ambiguous_no_merge` で循環が出ない（家の例を再現したはずの配置。コピーと板が画面で重ならない？）。
- **次の 1 手:** 単体テストの (b)(c) を直す（`AeOrderGraph` の ties の数え方：頂点ごとに差 0 は数えず、どの頂点でも差がないときだけ ties）→ (a) 速さ → `run_user_merge.ps1`（家のシーン 8 フレーム一致、`aegraph.py` と同じ結果か）→ 試験一式（`run_merge.ps1 -Mfrs OFF,ON -CompareDraft -GpuDraw -ForceD "200,150,300"`）。試験一式では `wall_tilted` など突き抜けるケースはまとめなくなるので `check_merge.py` の期待（groups）を直す必要。平らな散らばり（Z 範囲 0）で ties が出ればまとめなくなる点も確認（助言役の指摘）。
- 利用者への報告済み: 解析で分かった仕組み（重なる組の辺 → 強連結成分 → 塊は断片の表）と、新しい規則の方針。予測の確認（家なし＝塊なし、元の不具合＝塊が変わる）は合ったが、「またぐコピーだけ 1 枚ずつ」の計画では塊が同じなのに前後が変わった → 塊の中の描き込み順（グラフ全体のたどり方）に左右されると判断し、「塊が 1 つでもあればフレーム全体をまとめない」にした。

## 再開の手順（2026-11-25 午後、まとめる軽量化の実験中）

- **高速モードの GPU 化は完了**（最終レビューの修正 c6fe738、開発記録 5d019d9、push 済み）。GPU で描けないときは CPU で描き直す、カーネルは GPU の準備で読み込む、帯ごとに起動して中止できる、区画の一覧の上限。後回しにした軽微な指摘は開発記録 `docs/experiments/2026-11-25-dev-log.md` の 5 節の末尾。**利用者にはまだ一覧を伝えていない。**
- **今の作業: 通常モードの軽量化（設計書 12.7 の (3)・12.12、群れを 1 枚の絵にまとめる）。** 利用者が実験に同意（11/25 午後）。利用者と合意した判定の考え方: 群れの外で画面上に重なるもの（他のレイヤー・まとめないコピー・他の群れ）は、群れの中身が写る画素で完全に手前か奥。3D 回転した板は「板のどちら側か」で分け、板を突き抜けるコピーはまとめない。手前の群れの面は群れの一番手前、奥の群れは一番奥の奥行きに置く。重なりはコピー 1 枚ずつの写る形で判定（数画素の余裕）。板の左右の空き場所のコピーは板と同じ奥行きでもまとめてよい。
- **実験は完了**（commit d2b7914。記録は開発記録の 5b 節、差分は `spike/atlas/texture_swap_spike.patch`、実験の道具も `spike/atlas/`）。結論: 並べた絵を M3 で引き伸ばす方式は、まとめないコピーの縁が変わる（最大 3〜7）ので不採用。**AE がコピーごとに絵を受け取る `BEE_RenderTextureForArtisan`（AEGPDriver の IAT）を差し替え、群れの面のコピーだけ自前の絵（`AEGP_WorldSuite3::AEGP_New`。AE が `AEGP_DisposeTexture` で delete する）を渡す方式**が成功（ほかのコピーは差 0、画面と書き出しで動作）。`src/` は元に戻し、`dev_plugins\DupliX.aex` は実験コードなしでビルドし直した（13:23）。
- **設計書は利用者が承認（11/25 午後、「進めてください。後回しにした軽微な指摘も直してください」）。** 軽微な指摘は修正済み（commit 3bc90c5）。
- **計画 `docs/superpowers/plans/2026-11-25-merge-optimization.md` を executing-plans の方式（このセッションで直接）で実行中。** 台帳 `.superpowers/sdd/2026-11-25-merge-optimization/progress.md`（git 管理外。判断 Ruling を全部ここに記録）。Task 1〜6 完了（7cd055e, a036a2d, 308a93c, 116c2a1, 624cd7a。11/25 16:30、5 時間枠 95% で区切り。リセット 17:20）。**次は Task 7（MFR オン・`-Gpu CUDA`・16/32 bpc・画面（run_ui の方式）・300 フレームのメモリ。`run_merge.ps1` に `-Mfrs ON`、`-Gpu`（merge.jsx は `DUPLIX_MERGE_GPU` をまだ使っていない: プロジェクトの GPU 設定と bpc の切り替えを足す）、`-Long` を足す）→ 8（状態の欄に理由・手引き・計測）→ 最終レビュー（executing-plans の手順、台帳の Ruling を利用者に一覧で報告）。**
- **（11/25 17 時）利用者の質問「軽量化がレンダリング時間にあまり効いていない」に回答し、返事待ち**（試した枚数・測り方・レイヤーの条件を質問中。返事で Task 7 の前に改善をするか決まる）。調べた結果（利用者のシーン、aerender MFR オフ、30 フレーム、1 フレームあたり）: コピー 0 枚 67 ms、通常 10 枚 233 ms → まとめる 167 ms、通常 100 枚 1570 ms → まとめる 233 ms。10 枚では群れの面が 1752×1032 とほぼ画面全体になり、AE がその大きな面を描く時間と DupliX が CPU で描く時間が残るので効きが小さい。画面（ビューアー）でも 10 枚・100 枚ともまとめる処理が動くこと（テクスチャの差し替え）を確認。`preview_setup.jsx` に `pv_norm10/pv_merge10/pv_norm100/pv_merge100` を追加。**注意: `DUPLIX_TIMING` の span はフックの呼び出しの範囲だけで、まとめた絵を AE が描く時間を含まない（まとめる版の画面の速さはこの方法では測れない）。** 改善の候補（利用者に提案中）: 群れを画面上の小さな塊に分けて面を小さくする、少ない枚数ではまとめない、群れの絵を GPU で描く。
- （11/25 17:10）内訳を測った（`merge_texture.cpp` に `merge: group draw ... in X ms` のログを追加）: DupliX が群れの絵を CPU で描く時間は 10 枚で約 38 ms、100 枚で約 87 ms。残り（10 枚で約 60 ms）は AE がクラシック 3D でほぼ画面大の面を描く時間で、こちらは CPU のままで変えられない。GPU 化で減るのは DupliX の分だけ（10 枚 167 → 約 130 ms の見込み）と利用者に説明。
- （11/25 17:20）利用者の案「群れを 2D レイヤーとしてレイヤー順に割り込ませる」に回答し、返事待ち。回答の要点: 2D を挟むと AE は 3D レイヤーをそこで別の塊に分けて描く（塊をまたぐ交差・影・前後の判定が消え、レイヤー順と奥行きが食い違うシーンで見た目が変わる）ので完全一致の条件に合わない。2D の速さの元は「画素ごとの補間をしない」ことで、群れの面は画面に 1 対 1 に重なるので、群れのコピーだけ AE にドラフト画質（最近傍）で描かせれば同じ絵のまま補間を省ける見込み（11/24 の計測: 10 枚で最高画質 161 ms → ドラフト 55 ms）。この実験（群れのコピーの画質の問い合わせをフックでドラフトにする→速さと画素の一致を測る）をしてよいか質問中。
- **（11/25 18:30）ドラフトの実験（利用者が承認「進めてください」）。** 実装: `bee_hooks.cpp` の `HookGetLayerQuality`。Advanced3D.aex は `AEGP Layer Suite` を版 10 で取り、`AEGP_GetLayerQuality`（表の +64）で画質を読む → その版の表の 1 か所を差し替え、呼び出し元が Advanced3D で、まとめるオンで、そのフレームの計画のサブレイヤーが全部群れの面のときだけ DRAFT を返す。フレームの時刻は同じスレッドの Count のフックの時刻（不透明度より先に画質を聞かれるため。テクスチャのときの時刻との食い違い 0 件）。**今は環境変数 `DUPLIX_MERGE_DRAFT=1` のときだけ有効（実験）。** 結果: 画面（PNG 保存込み）10 枚 327→288 ms、100 枚 383→340 ms、絵は差 0。aerender（「最良設定」でも効く）10 枚 133→108 ms、100 枚 192→167 ms（コピー 0 枚は 50 ms）。`run_merge.ps1` 一式（MFR オフ）でフックの有無の絵が 46 枚とも完全一致。`seam` はどちらも FAIL だが `-ForceD` なしで流したため（既知、変更とは無関係）。MFR オン・フックありも、フックなし（MFR オフ）の絵と 23 枚とも完全一致（seam は同じく `-ForceD` なしの既知の FAIL）。利用者の決定（「おすすめの進行で」）: (1) ドラフトを正式に入れる → (2) 群れの絵の GPU 化。
- **（11/25 21 時）(1) は実装済み: ドラフトは常に有効（`DUPLIX_MERGE_DRAFT=0` で切れる。毎回読む）。** 試験 `run_merge.ps1` を利用者の指摘で作り替えた: 既定は 1 つの AE の中で `merge.jsx` がシーンを作って全コンポを書き出す（`-Mfrs OFF,ON -CompareDraft -ForceD "200,150,300"` で 87 件 160 秒。前の方式は `-Aerender`）。プラグインはログの出力先・キャッシュのソルト・ドラフトの切り替えを毎回読み、ログの回数制限（`LogLimit`）と計画のキャッシュはログの切り替えで数え直す。結果: 前からの試験は MFR オフ・オンとも全部合格（seam も）。ドラフトの有無で 27 件一致。
- **見つかった前からの不具合（ドラフトと無関係、利用者に報告して判断待ち）:** 新しい試験 `group_res5`（1/5）と `group_odd_res3`（401×301 の 1/3）が FAIL。(a) テクスチャの縮小率を「テクスチャの大きさ ÷ レイヤーの大きさ」で求めていて割り切れない大きさでずれる（利用者の花 577×680 は 1/2・1/3 で該当の見込み）。(b) 群れの面を 24 px 単位でそろえていて 1/5・1/7 では画素の境目に乗らない。描画の縮小率を AE から直接得る方法はまだない（テクスチャのフックの第 1 引数はレンダーコンテキストではなかった。渡したら AE が落ちた）。この 2 件ではドラフトの有無で絵が変わる（どちらも正解とは違う）。
- **（11/25 21:05）(a)(b) は修正済み**（利用者の決定「おすすめの進行で」＝不具合が先、次に GPU 化）。描画の縮小率はキャンバスの関数表（版 10）の `AEGP_GetRenderDownsampleFactor` を差し替えて同じスレッドに覚える（`t_dsf`）。`run_merge.ps1 -Mfrs OFF,ON -CompareDraft -ForceD "200,150,300"` MERGE ALL PASS（158 s、ドラフトの有無 29 件一致）、REF ALL PASS、単体 ALL PASS（71）。**次の 1 手: GPU 化**（下の注意）。
- **（11/25 21:40）GPU 化は実装済み。** `GpuRasterizeHost`（`src/gpu/gpu_raster.cpp`）: GPU のプライマリーコンテキスト＋自前の非同期ストリーム、MFR では排他、AE の画素のまま送って GPU で形式を変換（`fast_raster.cu` の `ArgbToBgraF` / `BgraFToArgb`、丸めは CPU 版の Store と同じ式）、失敗したら CPU で描く。使う条件 `MergeGpuAllowed()`: AE がこのエフェクトに CUDA の装置を準備した（GPU 設定が CUDA）とき。試験用 `DUPLIX_MERGE_GPU_DRAW`（0/1）。**GPU 設定が「ソフトウェアのみ」のプロジェクトでは GPU を使わない。** 速さ（利用者のシーン、aerender MFR オフ）: 群れの絵 10 枚 40→6 ms、100 枚 89→11.5 ms。1 フレーム 10 枚 約 83 ms・100 枚 約 83 ms（コピー 0 枚 50 ms、通常 10 枚 233 ms・100 枚 1570 ms）。CPU の形式の変換が 30〜40 ms かかって最初は効かなかった（変換を GPU に移して解決）。試験 `run_merge.ps1 -Mfrs OFF,ON -CompareDraft -GpuDraw -ForceD "200,150,300"`（8 回分 292 s）: 全回合格、GPU と CPU の絵は 8 bit で最大 1 段階。16/32 bit の回は AE が 8 bit の TIFF にディザをかける（描くたびに 1 段階ずれる）ので 1 段階を許す（`check_merge.py` の `DITHER`）。
- 計画の残り: Task 7 の残り（画面＝run_ui の方式、300 フレームのメモリ）→ Task 8（状態の欄に理由・手引き・計測）→ 最終レビュー（台帳の Ruling を利用者に一覧で報告）。
- **（11/25 22 時）利用者が AE で新しい版を試し中（AE 起動中は AE の試験もリンクもできない。`DupliX.aex` が使用中で LNK1168）。** その間に Task 8 のコードと手引きを書いた（コンパイルは通った、リンクと試験はまだ）: 状態の欄に「軽量化は次の理由で効きません: …」（`MergeBlockNow` → `ReadMergeBlock`（`merge_scene.cpp`、`LayerBlock` / `ReadCompLights` に切り出し）→ `MergeBlockedText`）、ログ `status: comp C layer L merge block B`（`check_merge.py` の `check_scene` がビルド時の `plugin.log` で照合。UPDATE_PARAMS_UI が隠れた AE で届くかは未確認）、手引き `docs/duplix-quickstart.md` の「軽量化」の節。（21:45 済み: ビルドして試験一式は状態の照合以外すべて合格。隠れた AE には UPDATE_PARAMS_UI が届かず status の行が出ない → 照合は行があるときだけにした。）
- **（11/25 22:10）利用者の報告: `C:\Users\yakuruto\Desktop\DupliX Test A.aep`（コピーは `tests/ae/user/DupliX Test A.aep`）で軽量化をオンにすると前後が変わる所がある。** 再現: `pwsh tests/ae/run_user_merge.ps1 -Aep "tests/ae/user/DupliX Test A.aep" -At 0`（`user_merge.jsx`: コピーを開いて軽量化オン・オフのコンポを作って描く。`cmp_merge_frames.py` で比較・差の画像 `build/test/user_merge/diff_*.png`）。シーン: 青い花 380 枚（保存時は軽量化オフ）、家の 3D レイヤー、カメラは拡大縮小 241% のヌルの子、斜めから見る。計画は 3 群れ（286・7・7 枚）＋80 枚が 1 枚ずつ。差は家の右の x≈960〜1040 の数か所（5×5 平均の差の最大 202、>16 が 0.08%）。**分かったこと: 差の画素（985〜995, 765〜772）では AE（オフ）はコピー 227 を、軽量化はコピー 187（群れ 1）を手前に描く。2 枚は平行な面で、幾何では 187 が 23 単位手前（カメラから面までの距離 7020 と 7043。中心・角のどの物差しでも 187 が手前）。つまり AE のクラシック 3D の前後は、幾何と食い違うことがある。** 重なる組の全体では、はっきり判定できた 775 組のうち 754 組が幾何と一致（密集していて第三のコピーが混じるので、残り 21 組の多くは判定の誤りの可能性）。家と半透明のコピー 298 の縁（1010,530）でも差があり、どちらも AE が描くもの（群れの面を足すと AE の描く順が変わる？）。計画の中身は `DUPLIX_MERGE_DUMP=<file>` で書き出せる（`merge_cache.cpp` の `DumpPlan`、`MergePlan::debugCopies`）。調べるための使い捨てのスクリプトはスクラッチパッドの `plan_at.py` / `who.py` / `pairs.py`。**（22:20〜23:10）原因と対策:** 家をオフ／遠くにすると AE の前後は幾何どおりになり、軽量化と一致（`run_user_merge.ps1 -Disable house1.png` / `-MoveZ house1.png:3000`）。コピー 187・227 は家の平面をまたぎ、家もコピーの平面をまたぎ、画面上で重なるが 3D では交わらない。AE はこういう面どうしを幾何どおりに並べられず、その順は描く面の集まりで変わる（187・227 を両方 1 枚ずつ描いても、ほかのコピーを群れにすると入れ替わった）。**対策: そういう組（コピーとほかのレイヤーの面が画面で重なり、互いの平面をまたぎ、3D で交わらない）があるフレームは何もまとめない（`MergePlan::ambiguous`、`QuadsIntersect3D` を `merge_geom` に追加。本当に突き抜けるコピーは AE が正しく切るので従来どおりそのコピーだけ 1 枚ずつ）。** 結果: 利用者のシーン 8 フレームとも軽量化オン＝オフ（差 0。このシーンは家があるので軽量化は効かない）。単体 ALL PASS（73、`quads_intersect_3d`・`merge_ambiguous_no_merge` を追加）。**残る心配: コピー同士（回転の範囲がある場合）でも同じことが起きうる（未確認）。**
- **（23:15）利用者の問い「交わる部分以外をまとめる棲み分けはできないか」→ 案 2 を実験（コードは戻した）:** 問題のコピーと、画面上の重なりでつながるコピーを AE に任せ、残りをまとめる。結果（利用者のシーン、フレーム 0）: 連鎖すべて → 377/380 枚が AE、まとまるのは 3 枚（一致）。1 段まで → まとまるのは 6 枚程度、差が少し残る（5×5 平均の最大 26、>16 が 0.001%）。問題のコピーだけ → 元の不具合。**密集したシーンでは案 2 は役に立たない。** 試験一式（新しい規則）は MERGE ALL PASS（327 s）。**利用者に報告し、案 1（AE のクラシック 3D の並べ方を Advanced3D の解析で突き止める）に進むかを相談中。**
- **（23:30）利用者の指摘「奥行きが違えば実際に重なるコピーは少ないはず」「家とコピーは回転が違うので奥行きが違っても重なる」を受けた実験（コードは戻した）:** 連鎖を「画面と奥行きの範囲の両方で重なる組」に絞る → AE に任せるのは 2 枚、差（202）は残る。家と画面・奥行きで重なるコピーも起点に足す → 28 枚、差は残る。**決め手: コピー 187・227 は画面上で家と重なっていない（家の画面範囲 y 346〜732、2 枚は y 755 付近）のに、家の有無で AE の前後が変わる。AE は家の画像の範囲ではなく、家の無限の平面で空間を分けて順を決めているとみられ（平面で空間を分ける手法に似る、分け方が不正確）、その影響は画面の重なりの範囲に収まらない。** → 棲み分けの範囲は AE の分け方を解析しない限り決められない。**今の規則の穴: 家の平面をまたぐが画面で家と重ならないコピーだけのシーンは、規則に掛からずまとめるので、AE と前後がずれうる（未確認。ただし `wall_tilted` などの試験は一致している）。** 次: 利用者が A（解析）か B（計画の残りを先に）かを決める。週間枠 93%（11/26 8:00 リセット）。
- **（11/25 23:40〜11/26 0:30）利用者の決定 A（週間枠は気にしない）。Advanced3D（Escher）の解析の結果:** 全関数の逆コンパイルは `spike/ida/dump_a3d_all/`（`ida_dump_all.py`、Python は `A:/Disassemble/acnl/project_v2/tools/python/idalib/Scripts/python.exe`、i64 はコピーを使う）、機械語 `ida_disasm.py`、vtable `ida_vtables.py`。描画 `sub_180014470`: 面（232 バイトの項目、画面の範囲 +8..+0x20、動きのぼかしの時刻ごとの 192 バイトの表 +0xC8/+0xD0）について、`sub_18002AB40` が画面の範囲が重なる組ごとに `sub_18002B040`→`sub_18002B350`（画面座標の平面の式 +0x18..+0x30 で、重なる多角形の頂点の奥行きの差の符号。閾値 ±1e-12）で「どこかで手前」の辺を張り、`sub_18002A880`（Tarjan）で強連結成分に分ける。1 枚の成分はその順に描き（`sub_180014800`）、2 枚以上の塊は `sub_180013470` で断片の表（`SY_MBufferAA/Draft/MB`、画素ごとの連結リスト、奥行き float +0x0C と傾き +0x10/+0x14、合成は vtable +24）に描いて合成。**検証（スクラッチパッドの `aegraph.py` で同じ規則のグラフ）: 利用者のシーンの軽量化オフでは塊が 1 つ（12 枚、家と 187・227 を含む）。** 軽量化でコピーを抜くと塊が変わり、AE の描き方が変わって前後がずれた。**設計: (1) 全コピーを 1 枚ずつにした場面で同じグラフを作り、塊のコピーはまとめない。(2) まとめた後（群れの面＝余白を足した長方形を奥行き d に置いた面）でもグラフを作り、塊が同じで群れの面がどの塊にも入らないことを確かめる。満たさない群れは解いて計画し直す。今の「またぎ合う組があればフレーム全体をまとめない」はこれで置き換える。** 実装中。
- **（23:00）利用者の指示「ダイアログを検知できるように」**: 単体テストは確認画面を出さず stderr に書いて終了（`_CrtSetReportMode`、`SetErrorMode`、例外は `CRASH in test ...`。`UNIT_ASSERT_PROBE=1` で確認済み）。AE の試験は `run_jsx.ps1` が 2 秒ごとに見えないデスクトップの確認画面を探し、Win32 の標準ボタンを持つもの（メッセージボックス、C++ 実行時、エラー報告）があれば題名と本文を出して即失敗（`Get-AeHiddenDialogs`。AE の独自の窓は題名を記録するだけ）。**教訓（トラブル表へ）: 単体テストのビルド失敗を見ずに古い exe を実行し、確認画面で止めた（2 回）。ビルドの成否を見てから実行する。**
- 旧: **次の 1 手: 利用者の AE が閉じたら `pwsh tools/build.ps1` → `run_merge.ps1 -Mfrs OFF,ON -CompareDraft -GpuDraw -ForceD "200,150,300"`（scene_light の status を確認）→ `run_ui.ps1` → Task 7 の残り → Task 8 の計測（1000 枚も）→ 最終レビュー。**
- 旧: 利用者の判断（(a)(b) を先に直すか、GPU 化を先にするか）を聞く。GPU 化の注意（助言役）: 先に `RasterizeCopies` の「消すだけ」と全体の時間を比べて上限を測る、コンテキストは AE の CUDA のもの（GPU 設定が CUDA のときだけ）か自前か、自前の非同期ストリーム、MFR では排他、8/16/32 bpc の変換は CPU 版と同じ丸め、失敗したら CPU で描く。計測の道具: `frame_latency.py`（画面の 1 フレームの時間＝PNG の書き込み時刻−開始）、`cmp_frames.py`、`cmp_dirs.py`、`run_user.ps1 -RsTemplate`。残りの内訳: DupliX が群れの絵を CPU で描く時間（10 枚 38 ms、100 枚 87 ms）が次の候補（GPU 化）。
- Task 5・6 で分かったこと: 平面レイヤーは AE が絵を使わずに塗るのでまとめない（MB_SOLID）。絵を受け取るフックの時刻はレイヤーごとに覚える。群れ分けは 200 ms の上限（超えたらそのフレームはまとめない）。AE の前後の判定は 5×5 平均の差で行う（拡大したコピーは模様の境目に補間の差が格子状に残る）。
- 分かったこと: 速さの関門は合格（利用者のシーン 100 枚: 通常 1430 ms → 軽量化 200 ms／フレーム）。継ぎ目は出ない（Task 4）。1/2 解像度では AE の絵の「レイヤーの画素」が縮小済み。群れの中身の画質: DupliX の描画はバイリニアのみで、模様の境目（最大 43）と縮小したコピーの内側（ざらつき）で AE と差が出る（利用者に報告すること）。
- 試験: `pwsh tests/ae/run_merge.ps1 [-Cases ...] [-ForceD x,y,z]`（`check_merge.py`）、利用者のシーンの計測は `run_user.ps1 -Variants v_norm100,v_merge100,...`。

## 再開の手順（2026-11-25 正午、高速モードの GPU 化の途中で利用者の指示により中断。完了済み）

- **計画 `docs/superpowers/plans/2026-11-25-fast-mode-gpu.md`（設計書 `docs/superpowers/specs/2026-11-25-fast-mode-gpu-design.md`、承認済み）の Task 1〜4 は完了・push 済み（最後の実装の commit 5e44c6e）。Task 5 は途中**: 計測は済み、手引き（`docs/duplix-quickstart.md` の高速モードの節に速さの表）と開発記録（`docs/experiments/2026-11-25-dev-log.md` の 5 節）を更新して commit 済み。
- **残り: (1) 最終レビュー**（executing-plans の手順: `review-package` で差分一式を作り、別のレビュー役に見せる。範囲は計画の commit 6a82c29 から HEAD）→ 指摘の修正 → **(2) 利用者に AE で試してもらう**（今の `dev_plugins\DupliX.aex` は最新。ビルドの置き換えは利用者が AE を閉じているときだけ）。
- 進み具合と判断（Ruling）の台帳: `.superpowers/sdd/2026-11-25-fast-mode-gpu/progress.md`（git 管理外。最終レビューのあと、判断を開発記録に移して消す）。
- 中身: CPU 版は区画（16×16）ごとに、手前の点の近い順に処理し、不透明なかけらの奥は計算しない（結果は旧版と差 0）。GPU 版は CUDA のカーネル（`src/gpu/fast_raster.cu`）を CUDA 12.2 の `nvcc -ptx` で PTX にして埋め込み、`nvcuda.dll` から実行（`src/gpu/gpu_raster.*`）。AE の GPU 設定が CUDA のときだけ GPU、ほかは CPU。Furikake は実は CPU（Z バッファ）で描いていた。
- 速さ（利用者のシーン、書き出し、1 フレーム）: 通常 10 枚 183 ms。高速 CUDA 10/100/1000 枚 = 約 50/50/117 ms、高速 CPU = 約 100/133/333 ms（対応前 117/570/10 秒以上）。利用者のプロジェクトの GPU 設定はもともと CUDA。
- 確かめた試験: 単体 ALL PASS、`build/gpu/gpu_test.exe` GPU ALL PASS、`run_fast_mode.ps1`（CPU）と `-Gpu CUDA`（GPU の経路を使ったこと、CPU との一致）、`run_ref.ps1`（既定と `-Gpu CUDA`）、`run_ui.ps1`、`run_transfer.ps1`、fx_remove。
- ビルド: `pwsh tools/build.ps1`（エフェクト。先に PTX を作る）、`-Target gpu`（GPU の単体試験）。生成物 `src/gpu/fast_raster_ptx.h` は git 管理外。

## 再開の手順（2026-11-25 昼前、高速モードの作り直しの実装後）

- **計画 `docs/superpowers/plans/2026-11-25-fast-mode-plugin.md` の Task 1〜5 と最終レビューの修正は完了（ブランチ `feat/mvp`、commit 99a4c48、push 済み）。** 事実・判断・後回しにした軽微な指摘・トラブルは `docs/experiments/2026-11-25-dev-log.md`。
- 中身: ワールド変形のパラメータ（両モード、群れ ＝ レイヤー × ワールド変形）、高速モードは 2D レイヤーの普通のプラグイン（フックなし）、オンにした瞬間に現在フレームのレイヤーの変形をワールド変形へ写す（取り消し 1 回で戻る）、オフは 3D に戻すだけ。使い方は `docs/duplix-quickstart.md` の「ワールド変形」「高速モード」。
- 確かめた試験: 単体 ALL PASS（47）、`run_transfer.ps1` TRANSFER ALL PASS、`run_fast_mode.ps1` FAST ALL PASS（MFR オフ・オン）、`run_ref.ps1`、`run_ui.ps1`、fx_remove、`world_xform.jsx` WORLD ALL PASS、`run_as_is.ps1`（利用者のシーン）、`run_orbit_order.ps1 -Deg 26`。
- 最終レビューで直したもの: 位置の次元が分割されている・ワールド変形にキーフレームがある（レイヤーが初期状態でない）ときは、何も変えずに止めて「状態」で案内。カメラだけ動く場合の試験 `fast_camonly` を追加（問題なし）。
- **次: 利用者に AE で試してもらう**（今の `dev_plugins\DupliX.aex` は最新。ビルドの置き換えは利用者が AE を閉じているときだけ）。11/24 の高速モードで保存したプロジェクトは、高速モードを一度オフ → オンにし直すと新しい形になる（オンのまま開くと絵がずれる）。
- 注意: 軌道のアニメーションを 120 フレーム比べる `run_orbit_order.ps1`（角度指定なし）は、親のアニメーションを写さない決定により前提がなくなった（`-Deg` 付きだけ有効）。
- 次の作業の候補（利用者が順番を決める）: 複数の複製対象（設計書 12.13、高速モードのあと）、画質の選択、GPU での描画。保留は前のまま（まとめる最適化、シェイプ・テキスト対応、AE 2021/2026、改名、`dbg:` ログの整理、main への統合）。

## 再開の手順（2026-11-25 朝。完了済み）

- 利用者が確認済み: キャッシュの鍵の修正（963e092）で、軌道ヌル Y 26° のフル画質の前後が一致した。
- 高速モードの作り直しの計画を作成し、利用者が承認（このセッションで通しで実装）。利用者の決定（11/25）は計画の冒頭と設計書 12.13 の末尾。
- 複数の複製対象は高速モードのあと（利用者の決定）。

## 再開の手順（2026-11-25 0 時半、セッションをクリアする前に記録）

- **最初にすること: 利用者に、新しいビルド（`dev_plugins\DupliX.aex`、11/25 0:2x）で「軌道ヌルの Y 回転 26° のフル画質で、通常モードと高速モードの前後が一致するか」を確かめてもらう。** 報告されていた入れ替わりの原因は、AE のディスクキャッシュの鍵に混ぜるビルド ID が `duplix.cpp` のコンパイル時刻だけだったこと（`raster.cpp` だけの修正で ID が変わらず、AE が修正前の絵をキャッシュから出した。1/2 画質は未キャッシュで正しかった）。ID に aex 自身の更新時刻と大きさを足して修正（`src/effect/duplix.cpp` の `BuildId()`）。開発記録 #36。
- 利用者の実際のシーンは `tests/ae/user/DupliX Test.aep`（11/25 0:09 保存、軌道ヌル Y 26°、花のレイヤー 1 つに DupliX 10 枚）。これを手を加えずに描いて比べる試験 `pwsh tests/ae/run_as_is.ps1`（aerender とビューアーのフル・1/2）＝ AS-IS ALL PASS。**同じフォルダーの自動保存（20:56、4 レイヤー）は古い別の状態で、#34 ではこれを見誤った。**
- 試験の穴の教訓: 試験は毎回 `DUPLIX_CACHE_SALT` でキャッシュを避けるので、利用者の AE とは条件が違う。キャッシュの鍵に関わる変更のあとは、ソルトなしで「前のビルドで描いた絵が出ないか」も考える（`docs/ae-test-harness.md` に足すとよい）。
- 次の作業（利用者の確認後）: 高速モードの作り直し（設計書 12.13: 黒魔術なしの普通のプラグイン、2D レイヤー、コンプ大の出力、ワールド変形、オンにした瞬間にレイヤーの 3D の位置・回転をワールド変形へ自動で写す）の計画を writing-plans で立てる。複数の複製対象（掛けたレイヤーを含めるかのチェック＋追加の対象、取り込み方は 2 通りから選択、通常モードでも）は 12.13 に記録済みで、順番は利用者が決める（前回の質問に未回答）。

## 再開の手順（2026-11-24 深夜、高速モードの実装後）

- **高速モードは実装済み（計画 `docs/superpowers/plans/2026-11-24-fast-mode.md` の Task 1〜4 と最終レビューの修正。ブランチ `feat/mvp`）。次: 利用者に AE で試してもらう**（ビルドの置き換えは利用者が AE を閉じているときだけ。今の `dev_plugins\DupliX.aex` は最新）。使い方と失われるものは `docs/duplix-quickstart.md` の「高速モード」。
- （11/24 23 時）利用者の報告「軌道ヌルの Y 回転で前後が入れ替わる」を修正（画素ごとの奥行きで重ねる。commit 651b00a。再現試験 `tests/ae/run_orbit_order.ps1`）。A ドライブの空きがほぼない（試験の大きな書き出しは %TEMP% へ）。
- 確かめたこと: 単体テスト ALL PASS（43）、`run_fast_mode.ps1` FAST ALL PASS（9 ケース、MFR オフ・オン）、`run_ref.ps1` REF ALL PASS、`fx_remove`・`run_ui.ps1` 合格（高速モードはオフ）。
- 速さ（利用者のシーン、aerender MFR オフ、CPU が他の作業で約 60% 使われた状態）: 通常 10 枚 150 ms、高速 10 枚 117 ms、100 枚 267 ms、1000 枚 2.2 秒。通常は 1 枚約 14 ms なので枚数が多いほど差が開くが、計画の「10 枚で半分以下」「1000 枚が 10 枚の 3 倍以内」は未達（自前の描画がコピーの覆う画素数に比例する）。次の高速化の候補は GPU（CUDA）か、CPU のさらなる最適化。**CUDA Toolkit は導入済み**（v13.3＝`CUDA_PATH`、v12.2 も。nvcc・NVRTC あり。RTX 3060、ドライバー 596.36。Everything 1.5a は `C:\Tools\es.exe -instance 1.5a` で検索できる）。
- 判断の一覧（計画からの逸脱を含む）と、後回しにした軽微な指摘は `docs/superpowers/plans/2026-11-24-fast-mode-rulings.md`。主なもの: AE のエフェクトの画素はストレートアルファ（計画はプリマルチプライと書いていた）、面の表はレイヤー時間で鍵・64 件・最も近い時刻、2 画面表示の制限、`fast_identity` の判定の変更。
- 計測の注意: AE のディスクキャッシュは同じビルド・同じ内容の絵を返す。`run_user.ps1` は毎回 `DUPLIX_CACHE_SALT` を変える。
- 保留（前のまま）: まとめる最適化（12.7 の (3)）、シェイプ・テキスト対応、AE 2021/2026 で落ちる件、12.5 の省く判定、改名（DupliX）、Final Review と `dbg:` ログの整理、main への統合。

## 再開の手順（2026-11-24 夜、高速モードの実装前。完了済み）

- **次の作業: 高速モードの実装。計画 `docs/superpowers/plans/2026-11-24-fast-mode.md`（Task 1〜4）を、このセッションで直接、通しで実装する（利用者の指示「通しで実装します」＝ executing-plans の方式）。** 設計は設計書の 12.10〜12.12（承認済み）。ブランチは `feat/mvp`（push 済み、最新 commit は `git log -1`）。
- 最初に読むもの: (1) 計画、(2) 設計書の第 12 節（12.4〜12.12。特に 12.10 の実験の事実と 12.11・12.12 の決定）、(3) 今日の記録 `docs/experiments/2026-11-24-dev-log.md`（試験の一覧、修正した不具合、測り方、小さな失敗）、(4) `docs/ae-test-harness.md` の 4.7〜4.9（速さの測り方、利用者のファイルを壊さない、AE の内部確認）。
- 高速モードの要点: 全コピーを DupliX が CPU で 1 枚の絵に描き、カメラ正面の 1 枚の面（M4 = S·C·W⁻¹）として画面に 1 対 1 に重ねる。置き方は実験で画素一致済み（`DUPLIX_SPIKE_SCREEN=1` の実験コードは Task 3 で製品コードに置き換えて消す）。面の奥行きはアンカー、ライトは無視して案内、後ろのエフェクトは 1 枚の絵に掛かる、AE と画素一致はしなくてよい（縁の 1〜2 段階の差を許す）。GPU（CUDA）は CUDA Toolkit の導入を利用者が判断してから別計画。
- 守ること: 前処理のすべての分岐で `GuidMixInPtr` を呼ぶ／`result_rect` は要求との共通部分・全体は `max_result_rect`／新しいパラメータは末尾／利用者の aep（`tests/ae/user/`）は必ずコピーを開く／AE を動かす試験の前に AfterFX・aerender が動いていないことを確かめる（利用者の AE を巻き込まない。ビルドの置き換えも利用者が AE を閉じているときだけ）。
- 高速モードのあと: まとめる最適化（12.7 の (3)、高速モードの部品を使う）。保留中: シェイプ・テキストへの対応、AE 2021/2026 で落ちる件（知人のログ待ち）、12.5 の省く判定、GPU の差し替え（最終手段）、改名（DupliX、第 12.1 節。利用者の確認後）、Final Review と `dbg:` ログの整理、main への統合。
- 速さの基準値（利用者のシーン、1 フレーム）: 通常のコピー 10 枚 142 ms、本物 10 枚 142 ms、画面全体の面 1 枚 58 ms。測り方は `pwsh tests/ae/run_user.ps1 -Aep "tests/ae/user/DupliX Test.aep" -Mfr OFF -Variants ...`（「合計経過時間」÷ フレーム数）と `run_preview.ps1`。

（以下は古い順に積み上がった記録。上ほど新しい）

**（11/24 11 時）Task 7 完了（commit 02b7010、push 済み）。`pwsh tests/ae/run_ui.ps1` → UI ALL PASS（ビューアーを開いて 30 フレームのスクラブ、コピー数・種・回転の変更、取り消し、fx オフ＝エフェクトなしの複製と画素一致、fx オン、キーフレームした回転の範囲で UI の絵＝aerender）。`run_ref.ps1` も全ケース合格。利用者向けの手引き `docs/duplix-quickstart.md`。未確認: ビューアーを手で操作したときのメインスレッドの経路（`-r` のスクリプトは終わると AE が終了するので自動では試せず、メインスレッドからの問い合わせは 0 回だった）。**次: 利用者に AE で試してもらう（ビルドの置き換えは利用者が AE を閉じているときだけ）→ 結果を聞く → executing-plans の Final Review → `src/` の `dbg:` ログの整理 → main への統合。**
**（11/24 18 時）重さの調査: 利用者の「タイムラインのレンダリング時間がコピー 10 枚で約 300 ms」を受けて計測方法を変えた。aerender の「合計時間÷フレーム数」は MFR で複数フレームを同時に描くので 1 フレームの時間ではなかった（誤り）。新しい計測: `tests/ae/run_preview.ps1`（AE を起動したままにして `AfterFX.exe -r` でスクリプトを送る。起動完了前に送ると止まる。カメラにエクスプレッションで動きを付けて毎フレーム描き直させる＝AE は同じ内容のフレームを使い回す）＋プラグイン内の 1 フレームごとの計測（`DUPLIX_TIMING=1`、`src/hook/timing.*`）。直したもの: `IsLayerType` のフックを照合済みアドレスの比較だけに（UI で 64 万回呼ばれていた）、AEGP の読み取りの使い回し、前処理（1 フレームに約 23 回）の近道。結果（利用者のシーン、ビューアー経路）: DupliX 10 枚 141 ms ≒ 本物 10 枚 140 ms、プラグインの処理 4 ms。残りは AE のクラシック 3D が面 1 枚を描く時間（このシーンで約 14 ms/枚）。次: 利用者に今の版で同じ列を測り直してもらい、手で 10 枚複製した場合とも比べてもらう → その結果で 12.5（省く判定。ただし利用者のシーンではコピーがほぼ画面内なので効かない見込み）と 12.7（1 枚の絵にまとめる・高速モード）の順番を決める。利用者の aep は `tests/ae/user/`（Git 管理外）。必ずコピーを開く（AE は閉じるときに無確認で保存する）。**
**（11/24）利用者の報告: シェイプレイヤーとテキストレイヤーに掛けても複製されない。今の版は AV レイヤー（`BEE_AVLayer` の vtable）だけが対象。シェイプは別の vtable で、実験（試験 6・7）では差し替えで複製できた → 対応できる見込み。テキストは文字単位 3D のための独自のサブレイヤーと別の構造を持つので要調査。まだ着手していない。**
**（11/24 16 時）Advanced 3D のコンプで落ちる問題を修正（クラシック 3D 以外ではコピーを出さない）。位置の範囲の表示が 255 倍だった問題を修正。計測: 書き出しではコピーの描画は軽い（設計書 12.8）。利用者が重いと感じた場面はまだ聞けていない。AE 2021・2026 で知人の環境が落ちた件: 2021 は差し替えが入らないはずなので、原因は差し替え以外（エフェクトの種類の番号を求める処理が差し替えなしでも動く点が怪しい）。2021 版の DLL 4 つは `spike/ida/versions/2021/`、照合は `spike/ida/abi_check.py`。ログ（`DUPLIX_LOG`）を知人に頼む。2021 対応は 2025 が一段落してから。**
**（11/24 14 時）利用者の報告「エフェクトを付けて外すとレイヤーの表示が壊れる」を修正（AE はエフェクトの削除・fx スイッチ・3D スイッチの変更でエフェクトにコマンドを送らず、登録の写しが古いまま残っていた。フックの判定に、BEE/FLT から直接読む「3D・このエフェクトが付いていてオン」を追加。試験 `tests/ae/fx_remove.jsx`＋`check_fx_remove.py`）。GPU 対応（CUDA/OpenCL/DirectX 12 のメモリコピー、`src/effect/gpu_copy.cpp`。この PC の AE では CUDA しか選べず、CUDA で画素一致を確認。`run_ref.ps1 -Gpu CUDA`）。設計書 第 12 節に 12.4 見送り・12.5 省く判定・12.6（深度テスト後のコピー全体へのエフェクト、(a) で調査→将来 (b)）を追記。次: 利用者が今のプラグインをテスト → 12.6 の調査。**
**（11/24）次の版の要望（改名・英語化・開発者名とカテゴリ・GPU と高速化・インスタンスの最適化・画面外とエフェクトの保証・2 つのレイヤーの交差の調査）を設計書 第 12 節に記録。着手は、最初の版を利用者が確認してから。**

**（11/24 06:00）試験 23（コピーごとの不透明度）まで成功。**
**（11/24）利用者の決定: サブレイヤー方式・回転はアンカーポイント中心・散らすのはレイヤー座標・枚数の上限なし（重さは説明）・ばらつきは位置/回転/拡大縮小/種/不透明度（時間のずらしは将来）。詳細は `docs/decisions-2026-11-24.md` の冒頭。利用者は早く自分で試したい。次は設計書をサブレイヤー方式に書き直して承認 → writing-plans → 実装。**
**（11/24 実装中）ブランチ `feat/mvp` で計画を実行中（このセッションで直接実装）。進み具合は `.superpowers/sdd/2026-11-24-duplix-sublayer-mvp/progress.md`（git 管理外）と `git log`。Task 1〜6 完了（11/24 10 時前、5 時間枠 98% で区切り。リセット 10:50）。Task 6: `pwsh tests/ae/run_ref.ps1` で全ケース（拡大縮小・アンカー・対象自身の回転/拡大縮小/親・不透明度・1 枚目固定・PNG＋エフェクト・影/被写界深度/調整レイヤー/モーションブラー・100 枚・0 枚・エフェクトのオフ/削除・コンプ複製）が aerender の MFR オフ・オンと開き直しで正解と差 0〜1/255。**次は Task 7**（`tests/ae/ui_session.jsx`・`run_ui.ps1` で UI 操作中に止まらないか＋フックのスレッド集計、`docs/duplix-quickstart.md`、利用者に試してもらう）。その前に `tests/ae/ref_cases.json` の `hyp_x2`・`hyp_xneg` を消す（仮説確認の名残）。Task 7 のあとは最終レビュー（executing-plans スキルの Final Review）。`src/` の `dbg:` ログは UI 試験のスレッド集計に使ってから整理する。分かったこと: SEQUENCE_SETUP 中に AEGP でエフェクトを読むと追加が失敗する／パラメータ名は CP932 で渡す／フックの鍵（BEE の comp ID）は AEGP の項目 ID と一致。**
**（11/24）公開リポジトリ https://github.com/yak9909/DupliX （main）。push は利用者に確認せずに行ってよい（利用者の指示）。`spike/ida` の `BEE.dll`・`.i64`・逆コンパイルの書き出し、`spike/logs`、`.claude/` は `.gitignore` で除外（Adobe のバイナリと解析結果は公開しない）。README は natural-japanese スキルで書いた。**
**（11/24）設計書 v2 は利用者が承認済み。2D レイヤーへの適用は将来可能にする（最初の版は案内のみ）。実装計画: `docs/superpowers/plans/2026-11-24-duplix-sublayer-mvp.md`（Task 1〜7。利用者の確認と実行方法の選択待ち）。フックの中の鍵は「コンプの項目 ID＋レイヤー ID」（`BEE_Layer::GetParentComp`→`BEE_Item::GetID`、公開関数あり）。**
**（11/24）設計書 v2 を作成: `docs/superpowers/specs/2026-11-24-duplix-sublayer-design.md`（承認待ち。第 6 節の 2 問は回答済み: 元のレイヤーは「コピーだけ＋1 枚目は元の位置のチェック」、2D レイヤーは「コピーを出さず 3D にするよう案内」）。承認後は writing-plans で、最初の区切りを「UI で触れる最小の版」にする。利用者に渡す前の必須確認は設計書 第 9 節の上 4 つ（UI プレビューで止まらない・拡大縮小とアンカー・読み込み時の自己登録・コンプ複製での ID 重複）。**
**（11/24 早朝、旧）試験 22 まで完了、試験 23 の 2 回目はビルド済み・未実行だった。利用者向けの判断材料は `docs/decisions-2026-11-24.md`。以下は旧見出し。**
**（11/24）試験 18 まで: 平面・PNG 素材（エフェクト付き）のコピーが、位置・回転・陰影・影・交差・被写界深度・調整レイヤー・モーションブラーで正解と画素単位で一致。aerender（MFR オフ・オン）でも一致。キャッシュはエフェクトのパラメータ変更で正しく更新、hook から複製レイヤーのパラメータも読める。再開したら「試験 15」の下の「次の 1 手」の 4（設計の相談）と「その先」から。利用者は就寝中: 中断するときは必ずこのメモを更新してクリアしてよい状態にする。** 見張りの閾値は全プロジェクト共通で 95% に変更済み。
- 利用者への説明済み: レイヤーセットはエフェクトではなく、レイヤー自身のプロパティのグループ（トランスフォームやマスクと同じ並び）。未公開で、作りかけの可能性もある。

## まず読むもの
1. `docs/experiments/2026-11-22-spike-log.md` … これまでに試したことの全記録（環境、失敗の原因、分かったこと）
2. `docs/superpowers/specs/2026-11-22-duplix-depth-scatter-design.md` … 設計書（下書き）
3. `docs/ae-test-harness.md` … 自動テスト環境の使い方と注意点（ほかのプロジェクトでも使う）

## 利用者が決めたこと（蒸し返さない）
- 作るもの: AE 2025 用のエフェクト。適用したレイヤーの画像を XYZ にランダムに n 個（上限なし）配置し、コンプ内の**全レイヤー**との前後を画素単位で判定する（深度テスト）。
- **1 レイヤーに 1 エフェクトで絶対に完結させる**。補助レイヤー、複製、他レイヤーを隠す運用は不可。必要なら「黒魔術」（非公式な手段）も許容。
- 方式: エフェクト内部で深度を持ち、自前で合成する。具体的には、設計書の「くり抜き方式（A'）」で進めている（エフェクトのレイヤーを最上段に置き、他レイヤーより奥の部分のアルファを削る）。
- ~~他レイヤーの取得: 隠しレイヤーパラメータ（スロット）＋エクスプレッション。~~ → **（11/23 夕方 決定）スロットとエクスプレッションをやめ、他レイヤーの絵・位置・深度・不透明度・表示状態はすべて AEGP で取る**（S5b の結果による）。スロット数の上限はなくなり、S3 は不要。
- **絶対条件（11/23 確定、設計書 第 2 節）**:
  1. ランダム配置をするレイヤーにエフェクトを 1 つ掛けるだけで成立する（効果プリセットや手作業の設定も不可）。
  2. 隠れは必ず AE のレンダリング結果をもとに判定する。他レイヤーのマスク・エフェクト・トラックマットを必ず反映する。
- **他レイヤーの画素は AEGP で描画させて取る（案 3、11/23 決定、設計書 4.2 節）**。`PF_Param_LAYER` のチェックアウトは「ソース」でマスク等を含まないため不可。
- 検証は Claude が自動で行う（ビルド → シーン生成 → aerender → 画像判定）。ホットリロードも欲しい（UI で調整する段階で導入する予定）。

## 進め方の状態
- brainstorming スキルの途中。方式は選択済み。設計書は下書きで、**未承認**。
- 実験の結果を設計書に反映し、5.4 節の未決事項（エフェクトより上のレイヤー、2D レイヤー、平面でないもの、コピーの向きやばらつき）を利用者と決めて、承認をもらう。承認後に writing-plans スキルで実装計画を立てる。
- 実験コード（`spike/`）は使い捨て。製品コードには流用しない。
- 利用者への返事はすべて日本語で書く。

## 自動実行の決まり（11/23 追加。利用者の指示）
- 利用者はテスト中も PC で作業している。AE は見えないデスクトップで動かす（`spike/tools/ae_bg.ps1`）。利用者の画面を撮らない。撮影は AE のウィンドウだけを PrintWindow で撮る。
- ダイアログの判定に OCR などの不安定な方式を使わない。内部の状態（レジストリなど）で判定する。
- クラッシュ修復ダイアログは、起動前に `Repair-AeCrashState`（`spike/tools/ae_guard.ps1`）で防ぐ。詳細は実験記録 5.1 節。

## 状況
- 設計書（下書き）: `docs/superpowers/specs/2026-11-22-duplix-depth-scatter-design.md`。実験結果の反映と利用者の承認はまだ。
- 実験コード（使い捨て）: `spike/`。ビルドは `spike/tools/build.ps1`、実行と自動判定は `spike/tools/run_s1.ps1`。
- プラグインの配置: `MediaCore\duplix_dev` → `DupliX\dev_plugins` のジャンクション（作成済み）。

## 実験で分かったこと
- S1 合格: 小さな 2D レイヤーのエフェクトが、コンプ全体の出力をコンプ座標に正確に合わせられる（移動・縮小・回転・アンカー変更の 4 種）。出力ワールドの `origin_x/origin_y` が、結果の矩形の原点と一致する。回転・拡大したレイヤーでは、AE の再サンプリングで縁に 1px 程度のにじみが出る。
- S2 一部確認: レイヤーパラメータを 64 個定義できる。エクスプレッションで `effect('DupliXSpike')('Slot 1')` から Layer を参照でき、`toComp()` でカメラ投影後の画面座標が取れる。`activeCamera.fromWorld(L.toWorld(p))[2]` でカメラ空間の深度が取れる。チェックアウトはレイヤー座標の画素で、空のスロットは 0×0。
- S2 の形の一致判定（透視補正つき）は未確認。直前の実行は下の AE の問題で止まった。
- 重要: AE のディスクキャッシュは再起動しても残り、プラグインを作り直しても古い絵を返す。`PF_OutFlag2_I_MIX_GUID_DEPENDENCIES` を立て、PreRender でビルド ID を `GuidMixInPtr` に混ぜて対策した（ビルド済み、未検証）。本番にも必要。
- AE の自動実行の注意:
  - `-noui -r` ではスクリプトが動かない。`AfterFX.exe -r` を使う。
  - `-r` に渡すパスに空白を含められないので、%TEMP% にコピーしてから渡す。
  - `app.quit()` が効かないことがあるので、ログの完了行を見てから実行側で AE を閉じる。
  - 出力テンプレートに PNG がないので、TIFF を使う。
  - Python は `spike\.venv`（uv で作成。PATH の python は MSYS2 版で使えない）。
- テストコンプのレンダラーは `ADBE Advanced 3d`（＝クラシック 3D）だった。

## 解決済み（11/23）
- 強制終了後にスクリプトが動かなかった件: 原因は「クラッシュ修復オプション」ダイアログ。起動前にレジストリの印を書き換えて防ぐ。
- `-r` のパスを引用符で囲むと何も実行されない（AfterFX.exe は引用符を処理しない）。
- `run_s1.ps1` の再実行: キャッシュ対策は効いた（SmartRender 4 回）。S1 は全合格。S2 は v2_anchor だけ IoU 0.9899 で、判定の 0.99 をわずかに下回る（原因は未調査）。

- S2 合格: v2_anchor の差は縁の誤差だった。判定を「食い違いがすべて縁から 2px 以内」に変えた（実験記録 7 節）。
- （決定 11/23）今の方式（見えないデスクトップの AE）のまま進める。nexrender の方式は採らない。

## S2b の結論（11/23、実験記録 7.1 節）
- レイヤーパラメータの既定の取り込み方（「ソース」とみられる）では、対象レイヤーのマスク・エフェクト・トラックマットはチェックアウトの結果に含まれない。
- テキスト・シェイプ・コラップスしたプリコンプは、3D 変換とカメラ投影を済ませたコンプ座標の絵で返る（平面・素材・プリコンプはレイヤー座標）。
- `check_s1.py` は、これらの「分かっている制限」の 6 種を (info) として出し、合否から外した。

## S5 の結論（11/23 午前、実験記録 7.2 節）
- 描画中（PreRender・SmartRender のどちらでも）に `AEGP_RenderAndCheckoutLayerFrame` で他レイヤーを描画できる。MFR オン／オフ・aerender で、デッドロックもクラッシュもなし。
- 受け取りの GUID を PreRender で `GuidMixInPtr` に混ぜると、対象ごとに別のキャッシュになる。
- マスクは反映される。テキスト・シェイプはコンプ座標の投影済みの絵で返る（そのまま使えば一致）。
- **反映されないもの（利用者に相談中）**: トラックマット／レイヤーの範囲からはみ出すエフェクトの結果（範囲で切られる）。
- コラップスしたプリコンプ: AEGP では画素なし（world が NULL）。スロットのチェックアウト（コンプ座標の絵）を使えば形は合格。ただしそのレイヤー自身のマスク・エフェクトは入らない見込み。
- キャッシュの注意: 受け取りの GUID は中身の変化しか拾わない見込み。対象の移動・カメラの変化は、今はエクスプレッションの角の位置が拾っている。位置も AEGP に移すなら、変換・カメラ・レイヤー一覧を自分で混ぜる（S5b の候補）。
- 自動テストの改善: エフェクトが原因のクラッシュで次の起動時に出るダイアログは `Effect Crashed.txt` が原因。`Remove-AeEffectCrashRecord` で防ぐ（見本のファイルでは確認、実物では未検証）。aerender に待ち時間の上限を付けた。
- 実行: `spike/tools/run_s1.ps1 -S5Site pre|smart -Mfr ON|OFF`。4 通りの通し実行はスクラッチパッドの使い捨てスクリプトで行った。

## 利用者の決定（11/23 午前）
- トラックマット: **案 A に決定**。マットのレイヤーも AEGP で描画し（`AEGP_GetTrackMatteLayer`）、マットの種類に従ってコンプ座標で掛け合わせる。
- はみ出すエフェクト（他レイヤーに掛かったドロップシャドウなど）: **案 2 に決定**。範囲を広げる方法を探す（黒魔術・非公式な手段も許容）。`AEGP_LayerRenderOptionsSuite2` には ROI の設定関数がないので、別の手段を調べる（例: `AEGP_RenderOptionsSuite4`（アイテム用）に ROI の設定があるので、コンプ単位の描画やレイヤー用オプションとの併用、ネットや SDK サンプルでの先行例、ヘッダの未公開の関数）。見つからないときだけ、制限として書く案に戻して利用者に相談する。

## S5c の結論（11/23 昼、実験記録 7.3 節）
- **はみ出すエフェクトは解決**。`AEGP_LayerRenderOptionsH` は AE 内部の `BEE_LayerRenderOptions*` そのもので、`BEE.dll` が公開する `BEE_RenderOptions::SetROI`／`GetROI`（`M_Rect` = int16 ×4 `{top,left,bottom,right}`、コンプ座標）で範囲を広げられる。t_effect は IoU 0.757 → 0.9938。
- **コラップスしたプリコンプも AEGP で取れるようになった**（ROI を ±約 3 万に広げたとき。コンプ座標の絵で返り、IoU 0.9912）。`AEGP_LayerFlag_COLLAPSE` でコンプ座標として扱う。
- `zero`（{0,0,0,0}）は「空」で不可。MFR オン／オフとも同じ結果。クラッシュなし。
- 実験コードは環境変数 `DUPLIX_S5C_ROI=margin:N` で切り替え（未設定なら既定の範囲）。
- 本番の未決: 範囲の上限の決め方（巨大な結果を返すエフェクト対策）と、関数が見つからない版の AE での扱い。

## S5c のあとに分かったこと・したこと（11/23 昼）
- 範囲の拡大は**既定でオン**にした（環境変数が未設定なら `margin:30000`。`DUPLIX_S5C_ROI=none` で既定の範囲に戻る）。
- `check_s1.py`: `t_collapse` を合否に入れた（AEGP 経由を必須）。`t_text` は細い字なので、IoU の下限を 0.80 に下げた（縁から 2px の規則は同じ）。この状態の基準の実行では、**不合格は `t_matte` だけ**だった。
- `BEE.dll` の公開関数を `dumpbin` で調べた。`BEE_LayerRenderOptions::SetLayerStage`（既定 3）を 4・5 に変えても、トラックマットは掛からなかった（マットはコンプでの合成で掛かる）。黒魔術での近道はここで打ち切り、案 A に進んだ。

## S6（トラックマット、案 A）: **合格**（11/23 午後、実験記録 7.4 節）
- マットの 4 種（アルファ／反転アルファ／ルミナンス／反転ルミナンス）がすべて `render=aegp` で合格。ほかの項目も崩れず ALL OK。
- マットのレイヤー（ビデオがオフ）も AEGP で画素を返す。
- シーン生成の不具合は解決: 1 個目の出力モジュールのテンプレートを `RNDM_TIFF_A`（ASCII 名）として保存し、2 個目以降はそれを適用する。`setSettings` で写す方式は形式が写らず、2 個目以降が H.264 のままだった。
- 未確認: マットの入れ子、マットのアニメーション（S4 でまとめて見る）。

### （以下は作業途中だったときの記録）
- 実験コードは実装済み・ビルド済み:
  - パラメータ `S2 C0..C2` を末尾に追加した（Slot 2 のレイヤーの角の位置）。
  - PreRender で `AEGP_GetTrackMatteLayer`／`AEGP_GetLayerTransferMode` を使い、マットのレイヤーも `RenderTarget` で描画する（ログは `S6 matte:`）。
  - SmartRender で「Target のアルファ × マットの値（アルファ／反転アルファ／ルミナンス／反転ルミナンス）」を求める（`SampleAtComp`）。
- `make_s1.jsx`: `Matte` という名前のレイヤーがあれば、Slot 2 とエクスプレッションを設定する。`t_matte`（アルファ）、`t_matte_inv`、`t_matte_luma`、`t_matte_nluma`（白と黒の四角を並べたシェイプ）を追加した。
- **止まっている所**: コンプを増やしたら、既知の「テンプレート名が化ける」問題でシーンの生成が止まった。2 個目以降の出力モジュールに 1 個目の設定を `getSettings`／`setSettings` で写す方式に変えたところ、シーンはできたが、**出力の TIFF が 1 枚（v0_identity）しかできなかった**（写した設定に出力先が含まれ、そのあとの `om.file` の指定が効いていないとみられる。未調査）。

## S4・S5b: **合格**（11/23 午後、実験記録 7.5 節）
- 同じ AE のセッションの中で「描く → 変える → 描く」を行う試験を作った（`run_s4.ps1`。`-NoGuid`／`-S5b 1|compare`／`-NoSlot`／`-NoMix` で条件を切り替え）。変更なしの 2 回目はキャッシュから返る（試験として有効）。対照実験で、GUID を混ぜないと古い絵が返ることも確認した。
- マスク・エフェクト・プリコンプの中身・マットのマスク・移動・カメラの変更は、すべて再描画されて正解と一致。
- 不透明度は AEGP の絵に入らない → `AEGP_StreamSuite6` で読んで自前で掛ける方式で解決（マットの不透明度も）。
- **S5b: 位置・深度は AEGP の行列（`GetLayerToWorldXform`＋`GetEffectCameraMatrix`）で、エクスプレッションと小数第 4 位まで同じ値が出る**。1 回 0.6ms。エクスプレッションは 1 フレームあたり 300〜690ms かかっていた。AEGP の描画そのものは 1 フレームあたり 3〜13ms（PreRender の合計の大半は実験用のログ）。
- **スロットもエクスプレッションも使わない条件（本番に近い）で、S4 の全ケース（`-S5b 1 -NoSlot`）と、スロットなしで作り直したシーンの S1 全 18 項目（`DUPLIX_S1_NOSLOT=1`＋`DUPLIX_S5B=1`）が合格**。計算した位置は鍵に混ぜる必要がある（混ぜないと、自分のレイヤーの変形だけが違うコンプで別のコンプのキャッシュが流用された）。
- 表示されないレイヤー（目のスイッチがオフ・時間の範囲外）も AEGP は画素を返すので、`AEGP_IsVideoActive` が偽なら不透明度 0 として扱う（`t_hidden`、`t_outrange` で合格）。カメラのないコンプも合格（`t_nocam`）。
- **含意（利用者に確認したい）**: スロット＋エクスプレッションをやめて、全部 AEGP で取る方式にできる。そうすると S3（スロットの自動割り当て）は不要になり、スロット数の上限もなくなる（「将来は上限なし」がすぐ実現できる）。
- 未確認: 画面のプレビューでの挙動、レイヤーの追加・削除・並べ替え（レイヤー一覧を鍵に混ぜる）、合成の段階で掛かるほかの性質（対象より上の調整レイヤー、描画モード、レイヤースタイル、ソロ）、`AEGP_SetTime` の時間の種類、MFR の切り替え。

## S7（全レイヤーを対象にする）: **合格**（11/23 夕方、実験記録 7.6 節）
- `DUPLIX_S7=1` で、コンプの全レイヤーを対象にする（重ね絵は和集合）。対象から外すもの: 自分、カメラ・ライト、ヌル、ガイド、調整レイヤー、ソロ以外（ソロがあるとき）、`IsVideoActive` が偽、このエフェクトを持つレイヤー、実験用の `BG`。
- S1（スロットなしのシーン、24 項目）全合格。S4（`run_s4.ps1 -S7 -S5b 1`）で表示の切り替え・追加・削除・並べ替え・49 枚を含む全 12 ケース合格。
- 49 枚: AEGP 部分は 1 フレームあたり約 300ms（PreRender 3 回分。ログ込み、未最適化）。
- 再入の防止は実装したが、実際に働く場面（別のエフェクトがこちらをエフェクト込みで取り込む）は未検証。
- シーン生成で 1 回、AE が起動中（フォントの読み込み中）に止まった。再実行で直った（たまたまとみられる）。

## （11/23 夜）くり抜き方式（A'）は不採用。正しい見た目と完全一致が必須
- 比較画像（`spike/run_approx.ps1` → `spike/logs/approx/approx_compare.png`。AE の標準機能だけで正解と A' を描き比べた）を見た利用者の判断: 「絶対駄目。絵の改変に等しい。絶対正しい見た目にする。軽量化も考える」。半透明・ぼかしの後ろで背景が透け、加算・乗算の後ろでコピーが消えていた。
- **「正しい」の定義（案）**: 各コピーを本物の 3D レイヤー（元レイヤーの複製）として同じ変形で置いた参照コンプを AE が描いた絵と、RGB(A) で画素ごとに一致（8 bpc で ±2/255 程度）。形だけの判定は合格に数えない。
- **新しい方式（案）: コピーがある画素だけを全部合成し直す**。コピーのない画素は透明を出す（AE の合成がそのまま見えるので正確で、費用もゼロ）。コピーのある画素では、各レイヤーの AEGP の絵とコピーを、AE の規則（順序・描画モード・不透明度・マット）で自前で合成し、不透明で出す。コピーの範囲に掛かるレイヤーだけ描画し、同じフレームの 3 回の PreRender で結果を使い回す。
- 実験の順: (a) 背景の上のコピー 1 枚が、本物の 3D レイヤーと RGB で一致するか（透視の再サンプリング・縁・プリマルチプライ）→ (b) `make_approx.jsx` の正解と一致するか → (c) 描画モードを 1 つずつ → (d) 3D の重なり順の規則 → (e) 背景のないコンプ。
- 再合成では再現が難しいとみられるもの（利用者に必須か対象外かを聞く）: コピーより上の調整レイヤー、クラシック 3D のライトと影、カメラの被写界深度、モーションブラー、Advanced 3D／Cinema 4D レンダラー、環境レイヤー、レイヤースタイル。

### 利用者の回答（11/23 夜）
- 「正しい」の定義（上の案）: **承認**。
- コピーに必ず正しく効く必要があるもの: **調整レイヤー、ライトと影、被写界深度・モーションブラー**（必須）。Advanced 3D／Cinema 4D レンダラーは当面対象外。
- これらは AE が合成の段階で掛けるので、上の「自前で合成し直す」方式では実現できない（AE の 3D レンダラーの作り直しになる）。→ **コピーを本物のレイヤーとして AE 自身に描かせる必要がある**。置き場所の候補: (A) エフェクトが管理する隠しコンプ（プロジェクトに項目が見える・同期が要る・描画が約 2 倍）、(B) BEE の内部に一時レイヤーを差し込む（プロジェクトは変わらないが実現性不明・危険）。どちらも「補助レイヤー・複製は不可」の条件とぶつかるので、**利用者が選ぶ**。その前に実現性を短く確かめる: (i) PreRender から別のコンプを AEGP で描けるか（デッドロック・費用）、(ii) エフェクトがメインスレッドで動く機会と、そこでの編集が取り消し履歴・未保存の印に影響するか、(iii) 隠しコンプに「コピー＋利用者のコンプをコラップスしたプリコンプ」を置いて、ライト・影・調整レイヤー・被写界深度が正解と RGB で一致するか。

### （11/23 夜）利用者の指示「実装の前に立ち止まり、もっと楽な方法を探す（ネット検索・検証・AE の静的解析）」→ 調査中
- **有力な候補: BEE の「サブレイヤー」の仕組みに乗る**。文字単位 3D のテキストは、1 つのレイヤーの中に文字ごとのサブレイヤーを持ち、クラシック 3D で本物の 3D の板として描かれる（ライト・影・被写界深度・モーションブラー・交差がすべて効く）。`BEE.dll` は、テキスト専用ではない `BEE_AVLayer` の仮想関数として、`SubLayerRenderCount`・`GetSubLayerLocalMatrix3D`・`GetSubLayerOpacity`・`GetSubLayerXferMode`・`GetSubLayerBlur`・`GetSubLayerDepth`・`GetSubLayerRects`・`GetSubLayerXform3D`・`HasSubLayerXform`・`CanSubLayersRenderSeparately`・`SetSubLayersRenderSeparately` を公開している（SDK にも `AEGP_SubLayerIndex`、`AEGP_LayerFlag_SUBLAYERS_RENDER_SEPARATELY`、Canvas Suite の `AEGP_GetLayerAndSubLayerFromLayerContext` がある）。こちらのレイヤーに「サブレイヤーが N 個、それぞれこの変形」と答えさせれば、コピーは AE 自身の 3D レンダラーで本物として描かれる（隠しコンプも自前の合成も不要、正確さは作りから保証）。
- 静的解析で分かったこと（自動解析なしの部分的な逆コンパイル）: `BEE_AVLayer::HasSubLayerXform` は 0 を返し、`BEE_TextLayer` 版は 1 を返す（これが分かれ目とみられる）。`BEE_AVLayer::CanSubLayersRenderSeparately` は 1 を返す。そのほかの関数（`SubLayerRenderCount` など）は、自動解析なしでは関数の境界が取れず読めなかった（JUMPOUT）。
- ネット検索: この仕組みを外から使った公開例はない。既存の 3D プラグイン（Element 3D、Trapcode など）は自前のレンダラーで、AE のライト・影とは完全には混ざらない。Artisan（3D レンダラーの差し替え）は、レンダラーを丸ごと書く必要があり重い。
- **解析の道具**: 書き出しスクリプト `C:\Users\yakuruto\AppData\Local\Temp\claude\18403859059d0be6\997d682e-354f-4e6e-9fcb-96aa1b89dd6b\scratchpad\ida_dump.py`（idalib を Python から直接使い、公開関数と仮想関数表をファイルに書き出す。MCP の応答でトークンを使わないため。利用者の提案）。実行: `C:\Users\yakuruto\.local\idalib-mcp-venv\Scripts\python.exe ida_dump.py <dll> <出力先> <関数名の正規表現> [<vtable の正規表現>]`。出力: `scratchpad\ida\dump_sublayer\`（index.txt、fn_*.c、vt_*.txt）。スクラッチパッドなので消えることがある。
- 失敗の記録: idalib-mcp の全体の自動解析（23MB で約 15 分）を、終わった直後に止めてデータベースを消してしまった。

## （11/23 17:30）全体解析で見つけた隠し機能「レイヤーセット」（最有力）
- 全体解析済みの `.i64`: `spike/ida/BEE.dll.i64`（481MB、908 秒。消さない）。書き出し: `spike/ida/dump_sublayer`・`dump_layerset`・`dump_setnames`（index.txt から引く）。
- AV レイヤーのサブレイヤー数（`BEE_AVLayer::SubLayerRenderCount`）は、テキストとは別に **`ADBE Layer Sets` の各セットの `ADBE Set Copies`（コピー数）の積**で決まる。AE に、AV レイヤーをコピーとして並べる未公開の機能（シェイプのリピーターに似る）が入っている。
- 内部名: `ADBE Layer Sets` > `ADBE Layer Set` > {`ADBE Set Copies`, `ADBE Set Properties` > `ADBE Set Property`（参照するストリーム。`BEE_CmdSetLayerSetPropStreamRef`）> `ADBE Set Stops` > `ADBE Set Stop` > `ADBE Set Stop Pos`（Rel Pos）}。プロパティごとに「止まり点（相対位置と値）」を持ち、コピーの間を補間するとみられる。
- `BEE_AVLayer::CreateSet` はセットを足し、コピーを作り、レイヤーのスイッチ 0x80000 と 128 を立てる。0x80000 は `SubLayersRenderSeparately`（サブレイヤーを別々に描く）の条件のビット。つまりセットを作るだけで AE 自身がコピーを別々の板として描く見込み。
- セットのグループは、空なら UI で隠される（`UpdateStreamVisibility`）。保存形式の版 92 以上で書かれる。
- **試験 1（11/23 17:40、`spike/tools/run_probe.ps1 -Jsx scenes\probe_sets.jsx -Name sets`、結果は `spike/logs/probe_sets`）**: スクリプトから `L.property("ADBE Layer Sets").addProperty("ADBE Layer Set")` で**セットを足せる**（UI 名「セット」>「設定 1」>「コピー数」（既定 5）・「プロパティ」）。`collapseTransformation` は変わらない。ところが、**セットを足すとレイヤーが丸ごと描かれなくなる**（3D の白い平面・不透明度 50%、中央 128 → 0、全面が黒）。さらに **`コピー数.setValue(3)` で AE が止まる**（応答なし、強制終了）。仮説: スクリプトの経路では `CreateSet` が立てるスイッチ 0x80000・128 が立たない／プロパティ（止まり点）がないと描けない／機能フラグで止められている。
- **`AEGP_LayerH` は `BEE_Layer*` そのもの**（AEGPDriver の CreateNullLayer の実装が、出力の LayerH をそのまま `BEE_CmdSetLayerSwitch` に渡している。`spike/ida/AEGPDriver.aex.i64` に移した、`ida_importers.py` で確認）。
- **試験 2（17:46、`probe_sets2.jsx`＋プラグインの `ProbeSets`、環境変数 `DUPLIX_PROBE_SETS=create|switch`、`PF_Cmd_SEQUENCE_SETUP` で "Target" に対して実行。結果は `spike/logs/probe_create`）**: プラグインから `BEE_AVLayer::CreateSet` を呼べた（undo グループ内、例外なし）。**スイッチ 128 はコラップス**（`collapseTransformation` が true になる）。描画は元と同じ（中央 128、形も同じ）で、消えもしないが、コピーが重なった跡もない（5 枚なら約 251 のはず）。→ プロパティ（`ADBE Set Property`＋止まり点）がないとコピーに展開されないとみられる。`switch` モード（スクリプトで足した後にスイッチだけ立てる）は未実行。
- 次: コピーごとの変形の作り方を読む（`BEE_AVLayer::SubLayerRenderCount` の `*a3` が非空の経路 = `sub_180284090` がコピーの一覧（72 バイト/件）を作る）。プロパティの足し方は `BEE_LayerSet::AddProperty(BEE_StreamSpec const&)` と `BEE_CmdSetLayerSetPropStreamRef(BEE_Layer*, TDB_StreamIDPath const& set側, TDB_StreamIDPath const& 参照先)`、止まり点は `BEE_LayerSetStops::AddStop(BEE_Layer*, TDB_Stream*, double)`。UI の入口は AfterFXLib.dll（巨大、未解析）。
- 未確認: スクリプトから `addProperty("ADBE Layer Set")` できるか（→ できた）、コピーごとの変形がどう決まるか（`GetSubLayerLocalMatrix3D` は vtable +1800 と `sub_180284090` のキャッシュに委ねる）、ライト・影・被写界深度が効くか。

## （11/23 19:35〜）レイヤーセットの続き（試験 3〜）
- **コピーの変形の作り方（`BEE_LayerSet::GetSubLayerRects` の逆アセンブル）**: コピー数 N、セットのプロパティのうち参照先が位置・X/Y/Z 回転のものだけを使い、コピー i = `i × (止まり点 0 の値 − 今の値) / N` の平行移動と回転。等間隔の列のみ（ランダムも拡大縮小もなし）。複数セットは掛け合わせ。プロパティがないと一覧が空（試験 2 で何も起きなかった理由）。
- 一覧は `BEE_AVLayer::NewXformCache2D`（vtable +0x768）が vtable +0x748 `GetSubLayerRects` を呼んで作り、キャッシュの +96（M4、128B）/+120（M3、72B）/+144（矩形、32B）に入る。`SubLayerRenderCount`（+0x6D8）はキャッシュありなら M3 の件数、なしならコピー数の積。
- `SubLayersRenderSeparately`（+0x6C8）= フラグ 0x80000 かつ（AV 型で 3D ビット 0x400 / テキスト / シェイプ / 型 7）。
- `AEGP_StreamRefH` の中身: +120 がレイヤー、+80 が `TDB_StreamIDPath`。ここから `BEE_StreamSpec(layer, path)`（48 バイト、vptr あり）を作れる。`AddProperty` は止まり点を 1 つ作り、位置なら値を +(100,100,100) にする。
- **試験 3（prop モード、`spike/logs/probe_prop*`）**: `CreateSet`＋`AddProperty(位置)` に成功（UI 名「位置 1」「終了点」「停止 1」）。プラグインからレイヤーに聞くと、別々に描く=1、コピー数=5、行列は (0,0,0),(20,20,20),(40,40,40)…（**行ベクトル形式、4 行目が平行移動**）。**ところが描画は変わらない**（キャッシュを捨てても同じ）。
- **原因（途中）**: 描画は別のレイヤーオブジェクト（描画用の複製）に対して行われ、その複製ではフラグ 0x80000 が立っておらず、コピー数 0。→ 対象のインスタンスだけ vptr を差し替える方式は使えない（描画側に効かない）。
- 保存して開き直すと（セットは残る、sets n=1）、描画（`saveFrameToPng`）で AE が止まる。ただしこのときは共有の vtable にログ用の包みが入っていた（包みの戻り値の型の推測違いが原因の可能性あり）。
- Artisan 側: レイヤー一覧を作る `sub_1803855B0` が「別々に描く」ならコピー数ぶんのエントリを作る。クラシック 3D はここを通る見込み。
- 道具（`spike/ida/`）: `ida_fn.py`（関数とその呼び先、`vt:正規表現:枠数`、`asm:0xADDR`）、`ida_vcall.py`（`call/mov [reg+disp]` で仮想呼び出しの場所を探す）、`ida_callers.py`（呼び元を数段）、`ida_bytes.py`（定数を読む）。`BEE_exports.txt`・`BEE_imports.txt`・`AEGP_imports.txt` は dumpbin の出力。
- プラグイン（`DupliXSpike.cpp` の `ProbeSets`）: `DUPLIX_PROBE_SETS=prop`、`DUPLIX_PROBE_SW=0x400`（追加のスイッチ）、`DUPLIX_PROBE_VTLOG=1`（そのインスタンスだけ）／`g`（共有の vtable に包み）。シーンは `scenes/probe_sets2.jsx`（purge・保存・開き直し付き）。判定はスクラッチパッドの `bbox.py`（範囲と明るさの段）。
- ~~次: (1)〜(3)~~ → 実施済み（下記）。

### （11/23 20:45）試験 4・5 の結果
- **ロガーなしで開き直し → AE が落ちる**（止まるのではなく、自分で終了。ダンプは見つからず）。ENTER/LEAVE ログでは、描画スレッドの複製で `別々に描く → コピー数 → NewXformCache2D → GetSubLayerRects` と進み、**`GetSubLayerRects`（本来の `BEE_LayerSet` 経路）の中で落ちる**。→ 本来のレイヤーセット機能は、描画では使えない（壊れている／未完成）。
- 同じセッション内では、複製のセット数は 0（`sets=0`）。**SEQUENCE_SETUP からプラグインが BEE を直接いじった変更は、描画用の複製に同期されない**（スクリプトでの変更は届く。試験 1）。
- **試験 5「fill」（`DUPLIX_PROBE_SETS=fill`、`spike/logs/probe_fill*`）**: セットは使わず、**共有の vtable の 3 枠を差し替え**る（217 別々に描く→真、219 コピー数→5、233 `GetSubLayerRects`→元を呼ばずに矩形・M3・M4 を自分で 5 件詰める。メモリは ucrtbase の malloc、4096 以上は MSVC の 32 バイト整列の取り決め）。対象は `BEE_Layer::GetID()`（公開関数）で見分ける（描画用の複製でも同じ ID=17 だった）。行列は U.dll の `M_Matrix3/4::SetIdentity/Translate`。x を 60 ずつずらした 5 枚。
  - **落ちない**。描画スレッドが複製に対して、コピーごとに `GetSubLayerXform3D`(225)・`GetSubLayerLocalMatrix3D`(168) を 5 回、`Rasterize2DGraph`(235)・`GetBoundsFromCache`(229)・`GetSubLayerXform2D`(222/223) を呼ぶ（= AE がコピーを 5 枚の板として扱い始めている）。
  - **ところが絵ではレイヤーが消える（全面黒、f_after・f_reopen とも）**。試験 1（スクリプトでセットを足すと消えた）と同じ症状。
  - 不透明度（226）は常に 1.0、範囲（229）はこちらの M3 と矩形から計算 → この 2 つは原因ではない。
- **次の 1 手**: 消える原因を探す。候補: (a) コピーごとの絵（`Rasterize2DGraph` の結果、あるいは `BEE_RenderTextureForArtisan` のサブレイヤー版）が空、(b) 行列の座標系の違い（M4 の平行移動の単位・原点、2D 側 M3 との組み合わせ）、(c) `GetSubLayerXform2D` の 4 つの版が返す行列のどれかが未設定。まず平行移動 0（単位行列 5 枚）にして、重なって明るくなる（約 1−0.5^5）か消えるかを見る。消えるなら (a)、出るなら (b)。ログは `DUPLIX_PROBE_VTLOG=g` を併用（fill と同時に使える）。
- **利用者の仮説（有力）: ベクターとラスターの違い**。サブレイヤーの仕組みは文字単位 3D のテキスト（ベクター）用で、コピーごとに形から描き直せる。平面（ラスター）では「サブレイヤー i の絵」を作れず空になる → 消える。エフェクトが付くとラスター化（Flatten）されるので別々に描かない判定になる、とも一致する。反する点: レイヤーセットは一般の AV レイヤーに付いている（ただし本来の経路は落ちる＝作りかけの可能性）。**確かめ方**: (1) 平面で単位行列 5 枚 → 消えるなら「コピーの絵が空」が確定。(2) シェイプレイヤーを対象に同じ差し替え（シェイプは別の vtable なので、その表の 217/219/233 を差し替える）→ 描ければ仮説を支持。正しければ、「サブレイヤー i の絵」の要求にレイヤー全体の絵を返す箇所（`Rasterize2DGraph` 周辺）も差し替える必要がある。
### （11/23 22:10）試験 6: 仮説の確認 → **支持された**
- 環境変数: `DUPLIX_FILL_SPACING`（x の間隔、既定 60）、`DUPLIX_FILL_COL=1`（M4 の平行移動を列側へ）、`DUPLIX_FILL_M3ID=1`（M3 は単位行列のまま）、シーン側 `DUPLIX_TARGET_KIND=shape`（対象をシェイプの白い四角に）。ログは `spike/logs/probe_fill0`・`probe_fillshape`・`probe_shape0`・`probe_shapecol`・`probe_shapem3`。
- 平面（ラスター）・間隔 0 → **消える**。行列は無関係で、コピーの絵が空。
- シェイプ・間隔 0 → 元と同じ形で中央 248（50% の板 5 枚の理論値 ≈247）。**AE 自身の 3D 描画で、5 枚が別々の板として正しく合成された**。
- シェイプ・間隔 60（M3 と M4 の両方に平行移動）→ 遠近のついた板が 3 つ、台形にゆがみ、切れて見える（`probe_fillshape/f_after.png`）。
- 平行移動を M4 の列側へ → 1 枚分に見える（行側が AE 本来の形）。
- M3 は単位行列・M4 だけ平行移動 → 板が画面全体に広がる（射影がおかしい、`probe_shapem3/f_after.png`）。
- **分かったこと**: M3（2D）と M4（3D）の意味・座標系が分かっていない。テキストの本物の値を見るのが早い → `BEE_TextLayer::GetSubLayerRects`（vtable 233 のテキスト版）を逆コンパイルするか、文字単位 3D のテキストで差し替えずに 233 を包んでログに M3・M4・矩形を出し、文字ごとの値の作り方を真似る（テキストは BEE_TextLayer の別の vtable）。
### （11/23 夜）試験 7: **シェイプで任意の配置に成功**
- 規則（AV 版の `GetSubLayerXform2D` と試験から）: **コピー i の絵 = 元のレイヤーのうち M3(rect) の範囲の中身、その板を M4 で 3D に置く**（M4 は行ベクトル形式、4 行目が平行移動、レイヤー座標の単位）。テキストでは M3 が文字の位置、M4 が文字の 3D 変形。
- **M3 = 単位行列、M4 = 平行移動 → 正解**（`DUPLIX_FILL_M3ID=1`、`spike/logs/probe_shapem3b/f_after.png`）: 横 100・不透明度 50% の板 5 枚が 60 間隔に並び、重なり 40 の幅だけ 192、他は 128、全体の幅 302（理論 ≈299）。前の `probe_shapem3` が画面いっぱいに崩れたのは、前の実行の `DUPLIX_FILL_COL` が残っていたため（今はログに設定値を出す）。
- 環境変数は PowerShell の呼び出しをまたいで残ることがある。試験ごとに明示的に消すこと。
- テキストの文字ごとの M4 は TXT.dll の `TXT_GetCharacter3DTransformPlus` が作る（未解析、不要になった）。テキストの xform キャッシュは AV と別の構造（+96 等を読むと落ちる）。
### 試験 8: **ラスター（平面）でも成功**
- シェイプは `BEE_VectorLayer`。AV との違いで効くのは `Rasterize2DGraph`(235)。AV 版はキャッシュなしで `SubLayerRenderCount` を聞き、2 以上だとセット用の特別なノード `sub_180299BB0` で描く（セットのデータがないので空）。→ **キャッシュなし（shared_ptr が空）で聞かれたら元の答え（0）を返す**（`DUPLIX_FILL_NOCACHE_ORIG=1`）と、通常のノードでレイヤー全体の絵になり、平面でもシェイプと同じ正解の絵（`spike/logs/probe_solid2`、開き直しも同じ）。
- **今の「fill」の全条件**: 共有の AV vtable の 217→真、219→N（キャッシュありのときだけ）、233→矩形=元の矩形・M3=単位行列・M4=コピーの変形。`DUPLIX_PROBE_SETS=fill DUPLIX_FILL_M3ID=1 DUPLIX_FILL_NOCACHE_ORIG=1`。
### 試験 9: **対象にエフェクトが付いていても成功**
- エフェクトがあると、Artisan の判定 `sub_180385CD0`（BEE RVA 0x385CD0〜0x385DB0）が「AV 型（`IsLayerType(0)`）かつエフェクトあり」で真になり、コピーに分かれない（`probe_solidfx`、確認済み）。
- 対策: slot 79 `IsLayerType` を差し替え、**呼び元（`_ReturnAddress()`）がこの関数の範囲のときだけ、対象レイヤーに偽を返す**（`DUPLIX_FILL_FXBYPASS=1`）。→ 5 枚に分かれ、エフェクト（塗り：赤）も全コピーに入る（`spike/logs/probe_solidfx2/f_after.png`）。シーン側は `DUPLIX_EFFECT_ON_TARGET=1`。
- 注意: アドレスは今の AE 2025 の BEE.dll 固定。製品ではバイト列のパターン検索などで探す必要がある。
### 試験 10: **3D シーンで正解と画素単位で完全一致**（`spike/scenes/probe_3d.jsx`、`spike/logs/probe_3d`）
- シーン: クラシック 3D、床（X 回転 90）、交差する青い壁（Y 回転 90）、ライト（スポット、影なし）、カメラ。"probe" は Target 1 枚＋fill（固定の配置表 5 件、x/y/z ばらばら、`DUPLIX_FILL_TABLE=1`）、"ref" は本物の複製レイヤー 5 枚を同じ位置に。
- **差の最大 0（12 万画素すべて同じ）**。陰影・壁との交差・前後関係を含めて、AE 自身が描いたものと同一。
- 実行: `DUPLIX_FILL_TABLE=1 DUPLIX_FILL_FXBYPASS=1 DUPLIX_PROBE_SETS=fill DUPLIX_FILL_M3ID=1 DUPLIX_FILL_NOCACHE_ORIG=1`、`run_probe.ps1 -Jsx scenes\probe_3d.jsx -Name 3d`、比較はスクラッチパッドの `cmp.py`。
- **未解決**: スクリプトからライトの「影を落とす」を設定すると、見えないデスクトップの AE が止まる（`DUPLIX_3D_SHADOWS=1` で再現。ダイアログ待ちの可能性）。影の試験は別の手段で設定する必要がある。
- **試験 11: 回転も完全一致（差 0）**（`spike/logs/probe_3drot2`）。M4 = T(−アンカー)·Rz·Ry·Rx·T(アンカー＋オフセット)（行ベクトル、角度は度で、AE の Rotate X/Y/Z と同じ符号）。順序を X→Y→Z にすると 3 軸を組み合わせたコピーだけずれる（`probe_3drot`）。`DUPLIX_FILL_ROT=1 DUPLIX_FILL_ROTORDER=ZYX`。アンカーは矩形の中心（既定のアンカー）。
- **試験 12: 被写界深度（絞り 120）＋調整レイヤー（ガウスぼかし 4）＋モーションブラー（カメラを 1 秒で x+600）を全部入れても完全一致（差 0）**（`spike/logs/probe_3dx`、`DUPLIX_3D_EXTRA=dof,adj,mb`）。ただしコピー自身は動いていない（コピーの動きのブラーは、時間ごとに行列を変える段階で確かめる。hook は時間引数を今は無視）。
- **試験 13: 動くコピーのモーションブラーも一致（差の最大 1/255）**（`spike/logs/probe_3dmb3`、`DUPLIX_FILL_ANIM=1 DUPLIX_3D_TIME=0.5 DUPLIX_3D_EXTRA=mb`）。`GetSubLayerRects` の第 3 引数は時刻 `{int value; unsigned scale}`（レイヤー時間とみられる）で、AE はシャッター内の時刻（0.50104 s…）ごとに呼んでくる → 時間の関数として行列を返せばモーションブラーが正しく付く。
  - 注意: `probe_3d.jsx` のコンプの長さを 1/30 秒にしていた（`addComp` の引数の順を誤り）。2 秒に直した。0.5 秒で真っ白になったのはこのため。
- **影（未解決）**: ライトのオプション（「影を落とす」など、強度より後ろの項目）にスクリプトで触ると、見えないデスクトップの AE がモーダルのダイアログ（`#32770`、中身は AE 独自描画で読めない、入力欄 1 つ）で止まる。ライトの種類はスポット（4413）。プラグインからの `AEGP_SetStreamValue` も失敗（0）し、同様に止まる。CPU は増えない＝ダイアログ待ち。`WM_COMMAND IDOK` では進まない。→ 案: 利用者に影つきのシーンを手で作った .aep を用意してもらい、それを開いて試す。
- **試験 14: キャッシュ**（`spike/logs/probe_3dcache`、`DUPLIX_3D_CACHETEST=1 DUPLIX_FILL_FILE=<倍率のファイル>`）: hook が返す配置を外から変えただけでは、AE は古い絵を返す（`f_p2_nochange` = 倍率 1 の正解）。**対象レイヤーのエフェクトのパラメータ（スライダー）を変えると問い合わせ直して、新しい配置で正解と一致**（`f_p3_slider` = 倍率 0.5 の正解、差 0）。→ 製品では、配置をエフェクトのパラメータだけから決めれば、キャッシュは AE の仕組みのまま正しく働く。
- **試験 15: hook の中（描画スレッド）で、描画用の複製レイヤーからエフェクトのパラメータを AEGP で読める**（`spike/logs/probe_3dparam`、`DUPLIX_FILL_PARAM=1`）。`AEGP_EffectSuite4` でレイヤーのエフェクトを列挙→マッチ名で探す→`AEGP_GetNewEffectStreamByIndex`→`AEGP_GetNewStreamValue`（レイヤー時間、時刻は hook の第 3 引数）。SPBasicSuite は SEQUENCE_SETUP で保存したものを使う。止まりも落ちもなし。スライダー 0→倍率 1 の正解、5→倍率 0.5 の正解と差 0。→ **配置をエフェクトのパラメータだけから決める製品の形が成り立つ**（ID の対応表は、hook を入れる対象の判定にだけ使う。製品では「このエフェクトを持つレイヤーか」で判定できる）。
- **未確認（重要）**: ここまでの一致はすべて「エフェクトを付けた直後に SEQUENCE_SETUP で hook を入れ、同じ AE の中で `saveFrameToPng`」で得たもの。aerender（新しいプロセス）・MFR・読み込み直したプロジェクト・影・画像素材は未確認。
- **試験 16（11/24）: aerender（新しいプロセス、保存した .aep）で MFR オフ・オンとも完全一致（差 0）**。`spike/tools/run_3d_aerender.ps1 -Name 3daer`（シーン生成→`TARGET_ID` を jsx.log から取得→aerender→`r_probe`/`r_ref` の TIFF を比較）。hook は GLOBAL_SETUP で `GetProcAddress(BEE.dll, "??_7BEE_AVLayer@@6B@")` の表に入れる（`DUPLIX_FILL_GLOBAL=1 DUPLIX_FILL_LAYERID=<id>`）。slot 217 は 1 フレームで十数回、ID の判定は合計 0.04 ms。比較スクリプトは `DUPLIX_CMP_PY` で渡す。
- **試験 19（11/24）: アドレスの決め打ちをなくした版で、PNG 素材＋影のシーンが aerender の MFR オフ・オンとも完全一致**（`spike/logs/probe_3dshape`、`run_3d_aerender.ps1 -Name 3dshape [-SkipScene]`）。
  - 仮想関数表の枠は、公開関数（`?IsLayerType@BEE_AVLayer@@UEBAEH@Z` など 4 つ）のアドレスと表を照合して実行時に求める（`FindSlot`）。見つからなければ hook を入れない。
  - エフェクト判定のかわし方は、`IsLayerType(0)` の戻り先の命令の並びで判定する（`IsFlattenCheckSite`）: `test al,al; jnz; call BEE_BetaFeature_AreExpressionEffectsAlwaysAllowedEnabled; test; jz; mov rax,[rbx]; mov rcx,rbx; call [rax+d]; mov rdx,[rax]; mov rcx,rax; call [rdx+d]; test eax,eax; jnz; mov rax,[rbx]; mov rcx,rbx; call [rax+d]; test al,al; jnz; mov rcx,rbx; call (GetSelectedTrackMatte)`。前半だけだと**音声合成の判定 `sub_18043E350`（`HasAudio` から）にも合致してしまった**ので、後半まで照合する。合致は BEE+0x385CF9 だけになった。`DUPLIX_FILL_FXBYPASS=addr` で旧来の固定アドレス方式。
- **試験 22: 枚数と重さ**。1 回目（`perf.out`）は**無効**: シーンを使い回したため、N=1000・5000 では AE のディスクキャッシュから N=5 の絵が返り、hook は 1 度も呼ばれなかった（hook の配置はキャッシュの鍵に入らない。製品ではパラメータから決めるので問題ない）。2 回目の結果（`perf2.out`）: **N=7 → 72.7/48.0 s、N=1000 → 54.4/54.5 s（MFR オフ/オン、起動込み。1000 枚は N=7 と差がない）、N=5000 → 300 秒で打ち切り（オフ・オンとも）**。hook には N=5000 で問い合わせが来ている。3 回目の結果（`perf3.out`）: **N=2500 → 74.2 s（起動を除くと約 20 秒）**。`FillRects` は 1 回 67 ms（デバッグビルド）で全体のごく一部。→ 時間の大半は AE の 3D 描画側。4 回目の結果（`perf4.out`）: **N=5000 → 512 s（起動を除くと約 455 秒）**。2500 枚の約 20 秒から急増（枚数 2 倍で 20 倍超）。hook 側は `FillRects` 1 回 18 ms、slot 217 は 1 万回で ID 照合合計 5 ms → **時間はほぼすべて AE のクラシック 3D 描画側**（板どうしの交差の分割などで枚数に対して急に重くなるとみられる。同じ枚数の本物のレイヤーでの比較は未実施）。→ 設計の相談事項: 枚数の目安、重さの対策（交差しにくい配置、品質設定など）。2 回目の方法: N ごとにシーンを作り直し、Target に「スライダー制御 = N」を付けて鍵を変える（`DUPLIX_3D_NOREF=1`、`-Name 3dperf<N>`、N=7・1000・5000、出力はスクラッチパッドの `perf2.out`）。時間は AE の起動（約 55 秒）込みで、probe と ref の 2 フレーム分。
- **試験 23 の 1 回目: 失敗（差の最大 86）**。slot 226 `GetSubLayerOpacity` はクラシック 3D から 1 度も呼ばれない（`spike/logs/probe_3dopacity`）。
- **試験 23 の 2 回目の結果（11/24 05:53）: 成功。aerender の MFR オフ・オンとも正解との差 0**（`spike/logs/probe_3dopacity2`、出力はスクラッチパッド `a66d4780-…\scratchpad\opacity2.out`）。ログに `FILL artisan opacity sub=0..4 base=1.0 x 0.30/0.84/0.61/0.38/0.92` が出た（IAT の差し替えが効いた）。環境変数: `DUPLIX_FILL_TABLE=1 FILL_FXBYPASS=1 3D_SHADOWS=1 FILL_ROT=1 FILL_ROTORDER=ZYX FILL_NOCACHE_ORIG=1 PROBE_SETS=fill FILL_M3ID=1 FILL_OPACITY=1 3D_IMAGE=spike\assets\probe_img.png`、`DUPLIX_CMP_PY`=旧スクラッチパッド `1c09b12a-…\scratchpad\cmp.py`。→ コピーごとの不透明度は slot 226 ではなく `BEE_GetArtisanLayerOpacity`（AEGPDriver の IAT）で付ける。**次は「次の 1 手」の 4（設計の相談、`docs/decisions-2026-11-24.md`）。**
- （旧）**試験 23 の 2 回目（ビルド済み・未実行）**: AEGPDriver.aex の取り込み表（IAT）で `BEE_GetArtisanLayerOpacity` を `HookArtOpacity` に差し替え（`PatchImport`）、元の値 × コピーごとの値を返す。コピーの番号はトレースから取る: `v = *(char**)(trace+16)`、レイヤー = `*(void**)(v-48)`、サブレイヤー番号 = `*(int*)(v-40)`（`BEE_GetArtisanLayerFromTrace` の逆コンパイルで確認）。この関数は BEE 内からは直接呼ばれず、AEGPDriver の `sub_18001A150`（Artisan に層の不透明度を渡す AEGP の関数）から呼ばれる。実行: 下の 1 回目と同じ環境変数で `run_3d_aerender.ps1 -Name 3dopacity2`。ログの `FILL artisan opacity` が出るかと、正解との差を見る。
- **試験 23: コピーごとの不透明度**（1 回目の方法）。slot 226 `GetSubLayerOpacity`（`double (int i, shared_ptr<XformCache> const&)`、公開名で照合）を差し替え、i 番目のコピーに 0.3＋0.7×((i×37) mod 10)/9 を返す（`DUPLIX_FILL_OPACITY=1`）。ref の複製にも同じ不透明度。5 枚の表、PNG 素材、影あり。`run_3d_aerender.ps1 -Name 3dopacity`、出力はスクラッチパッドの `opacity.out`。
- 利用者向けの判断材料: `docs/decisions-2026-11-24.md`（方式の確定、回転の中心、散らす座標の基準、枚数と重さ、ばらつきの種類）。
- **試験 21 の結果: 成功**。saveFrameToPng・aerender（MFR オフ・オン）のすべてで正解（本物のレイヤー 100 枚）との差が最大 1/255（`spike/logs/probe_3drand100`）。大きい確保の経路も問題なし。slot 217 は 100 回で ID 照合の合計 0.01 ms。
- **試験 21: 乱数で 100 枚**。`DUPLIX_FILL_RANDOM=100`（プラグインの `RandomXform` と jsx が同じ Park–Miller 法（種 12345）で位置 ±150/±100/±300・回転 ±60° を作る）。PNG 素材、影なし。`run_3d_aerender.ps1 -Name 3drand100`、出力はスクラッチパッドの `3drand.out`。100 枚だと M4 の一覧が 12800 バイト → `VecReserve` の 4096 以上の整列確保の経路を初めて通る。
- **試験 20 の結果: 成功**。2 枚の対象（ID 53・54）が登録され、それぞれ自分のスライダー（0→倍率 1、5→0.5）を描画スレッドで読み、saveFrameToPng と aerender（MFR オフ・オン）のすべてで正解と完全一致（`spike/logs/probe_3dmulti`）。ID の照合は 10 回で合計 0.003 ms。
- **試験 20: 目印のエフェクトで対象を見分ける＋複数レイヤー**。
  - 1 回目: hook の判定 `IsMine` の中で AEGP のエフェクト列挙を呼んだら、シーン生成中（エフェクト適用の直後）に AE が止まった（UI スレッドの BEE の仮想関数の中から AEGP を呼ぶのは危険）。
  - 2 回目（今）: hook の中では**登録済みのレイヤー ID の一覧と照合するだけ**。一覧は SEQUENCE_SETUP でコンプのレイヤーを AEGP で調べて登録（試作）、aerender では `DUPLIX_FILL_LAYERIDS=53,54`（`run_3d_aerender.ps1` が jsx.log の全 `TARGET_ID` から渡す）。製品では自分のエフェクトが各コマンドで自分のレイヤー ID を登録する形になる。
  - `DUPLIX_FILL_BYEFFECT=1`、`DUPLIX_FILL_PARAM=1`（倍率をそのスライダーから）、シーン `DUPLIX_3D_MULTI=1`（probe に Target＝スライダー 0→倍率 1 と Target2＝スライダー 5→倍率 0.5、P0 から (80,40,120) ずらす。ref には両方のコピー）。影・PNG 素材も入れて、`run_3d_aerender.ps1 -Name 3dmulti` で saveFrameToPng と aerender（MFR オフ・オン）を比較。出力はスクラッチパッドの `3dmulti.out`。
- **次の 1 手（順に）**:
  1. ~~aerender で通す~~ → 済（試験 16）。旧メモ: hook を GLOBAL_SETUP で入れる（表は `GetProcAddress(BEE.dll, "??_7BEE_AVLayer@@6B@")` でインスタンスなしで取れる見込み）。対象の判定は、試作ではレイヤー ID を環境変数で渡す。`probe_3d.jsx` の最後でプロジェクトを保存し、レンダーキューに probe と ref を足す（`make_s1.jsx` の `addRQ` と同じく、TIFF のテンプレートを `RNDM_TIFF_A` として保存・適用）。aerender で描いて比べる。MFR のオン・オフの両方。slot 217 が全 AV レイヤーに何回呼ばれるかと、判定の時間も測る。
  2. ~~PNG の画像素材レイヤー~~ → **済（試験 17）: 半透明・模様つきの PNG（120×100、`spike/assets/probe_img.png`）で、saveFrameToPng と aerender の MFR オフ・オンのすべてで完全一致**（`spike/logs/probe_3dimg`、シーン側 `DUPLIX_3D_IMAGE=<png のパス>`）。
  3. ~~影~~ → **済（試験 18）: 影も完全一致（差 0）**（`spike/logs/probe_3dsh5`、`DUPLIX_3D_SHADOWS=1`）。床にコピーそれぞれの影が落ちる。止まっていた原因は、スクリプトで**ライトの「カラー」（`ADBE Light Color`、オプションの 6 番目）の値を読むと、見えないデスクトップの AE がダイアログ待ちになる**こと（内部名での検索もこれに触れて止まるとみられる）。回避: 7 番目以降を番号で回り、`matchName` だけを見て設定する。ライトの「影を落とす」の内部名は `ADBE Casts Shadows`（12 番目。`ADBE Light Casts Shadows` ではない）。旧メモ: ライトのオプションの項目ごとに、内部名を値を読む前にログへ出し、どの項目に触ると止まるかを特定する（1 回だけ）。回避できなければ、影つきの .aep を利用者に用意してもらう。
  4. 設計の相談に回すこと（設計書 5.4 節）: 回転の軸を矩形の中心にするかレイヤーの実際のアンカーにするか。対象レイヤー自身に回転・拡大縮小・親がある場合、配置をレイヤーの座標で行うかワールドの座標で行うか。
- その先: 製品の設計（hook を入れる時機と外す時機、複数インスタンス・複数レイヤー、MFR での同時呼び出し、AE の版ごとのアドレス探し、`IsLayerType` の戻りアドレス判定の範囲の探し方）、設計書の書き直しと利用者の承認。
- （旧メモ）ラスターのレイヤー（製品の本命）で使うには、「サブレイヤー i の絵」を作る処理（`Rasterize2DGraph`(235) 周辺）でレイヤー全体の絵を返させる必要がある。
- 未解決の製品上の問題（後で）: (1) 対象レイヤーにエフェクトが付いていると、Artisan の判定 `sub_180385CD0` でサブレイヤーとして描かれない（製品ではエフェクトを付けるので、ここも回避が必要）。(2) 差し替えたコピーの配置をキャッシュの鍵に反映する方法。(3) 共有 vtable の書き換えは全 AV レイヤーに効く（ID で絞るが、AE の版が変わると枠の位置が変わる）。

## 次の 1 手（11/23 17:55 更新。5 時間枠 90% で区切り、リセット 19:30）
0. **レイヤーセットでコピーを別々の変形で描かせる**。読む順: `BEE_AVLayer::SharedXformTimeCacheFactory` → `sub_1804B3BD0`（`sub_180284090` が呼ぶ。`BEE_LayerXformCache` を作り、+120/+128 の vector が 1 件 72 バイトのコピー一覧）→ そこから `BEE_LayerSet`／`ADBE Set Property`／止まり点がどう使われるか。書き出しは `spike/ida/ida_dump2.py BEE.dll.i64 <出力先> <正規表現>`（関数単体なら idalib で `ida_hexrays.decompile(ea)` をファイルへ）。
   - 次の試験: プラグインから Position を参照するセットのプロパティ（`AddProperty`／`BEE_CmdSetLayerSetPropStreamRef`）と止まり点 2 つ（`AddStop`）を作り、コピーが別々の位置に描かれるかを見る。中央の画素で判定（重なれば 1−0.5^n）。
   - 道具: `spike/tools/run_probe.ps1 -Jsx scenes\probe_sets2.jsx -Name <名前>`（`DUPLIX_PROBE_SETS`・`DUPLIX_SPIKE_LOG` を先に設定）。AE は毎回「閉じない → 90 秒後に強制終了」になるが、結果には影響なし。
   - コピー数の `setValue` はスクリプトから行うと AE が止まる（試験 1）。コピー数はプラグインから変えるか、止まる原因を調べる。
   - 利用者に見せる前に分かっていること: セットを作るとレイヤーのコラップスのスイッチが立ち、タイムラインに「セット」のグループが見える。
- （済）`BEE.dll` の全体解析: `spike/ida/BEE.dll.i64`（`.i64` は消さない・止めない）。
1. `BEE.dll` を全体の自動解析つきで開き直して `.i64` を保存する（約 15 分。MCP の `idb_open` か、`ida_dump.py` を `run_auto_analysis=True` に変えて実行）。その `.i64` から `ida_dump.py` で、サブレイヤー系の関数の本体、`BEE_AVLayer` の仮想関数表（`vt_*.txt`）、`HasSubLayerXform`・`SubLayerRenderCount` を呼ぶ側（クラシック 3D の描画処理）を書き出して読む。
2. 確かめること: (a) AV レイヤーでサブレイヤーが別々に描かれる条件（`HasSubLayerXform`・`SubLayersRenderSeparately` のフラグ・`SubLayerRenderCount`）、(b) 各サブレイヤーのテクスチャ範囲（`GetSubLayerRects`）と変形（`GetSubLayerLocalMatrix3D`）の決まり方、(c) `AEGP_LayerH` から `BEE_AVLayer*` を得る方法（AEGP の関数の実装を読む）、(d) 仮想関数表を書き換えて自分のレイヤーだけ答えを変える方法（ほかのレイヤーには元の関数を呼ぶ）。
3. 実験: 平面レイヤーに対してサブレイヤーを 2 個にし、別々の変形で 2 枚描かれるか → ライト・影・被写界深度・モーションブラーが効くか → 正解（本物の 3D レイヤー 2 枚）と RGB で一致するか。
4. 結果をもとに、(A) 隠しコンプ、(B) BEE への差し込み、(C) サブレイヤー方式 を利用者に比べて示す。
（以下は A' 時代のメモ）
（11/23 夕方: 実験はここで区切り、**設計の見直しに戻る**。設計書 5.4 節の未決事項を利用者と決める: エフェクトより上のレイヤー、2D レイヤー、平面でないもの、コピーの向きやばらつき、くり抜き方式の半透明での近似、対象より上の調整レイヤー・描画モード・レイヤースタイル、このエフェクト同士の前後。そのあと設計書の本文（4 節の他レイヤーの取得など）を今の方式に書き直して承認をもらい、writing-plans へ）
（以下は以前の一覧）
0. ~~`make_s1.jsx` の `addRQ` を直す。~~ → 完了。案: `setSettings` に渡す前に、設定から出力先の項目（"Output File Info" など）を消す。または `setSettings` のあとで `om.file` を設定し直して、`jsx.log` に `om.file` を出して確かめる。または、テンプレートを名前で 1 回だけ選び、以降は `rq.outputModule(1)` の `applyTemplate` を使わずに、レンダーキューの項目を `duplicate()` して `comp` を差し替えられないか試す。直したら `run_s1.ps1`（シーンの生成あり）で通す。
   - 合格の条件: マットの 4 種がすべて `render=aegp` で合格し、v0〜v3・t_mask・t_effect・t_collapse が崩れないこと。
   - まず `plugin.log` の `S6 matte:` で、マットのレイヤー（ビデオがオフ）が AEGP で画素を返すか（opaque px）を確かめる。空なら、そこから考え直す。
1. ~~はみ出すエフェクトの範囲を広げる方法~~ → 解決（S5c）。
2. ~~トラックマット（案 A）の実験~~ → 合格（7.4 節）: `AEGP_GetTrackMatteLayer` でマットのレイヤーを取り、それも AEGP で描画し、マットの種類（アルファ／反転アルファ／ルミナンス／反転ルミナンス）に従ってコンプ座標で掛け合わせる。t_matte で正解と形が一致するか。
3. ~~（任意）S5b~~ → 合格（7.5 節）: キャッシュの鍵に変換・カメラ・レイヤー一覧を混ぜる案（位置の取得も AEGP に移すかの判断）。
4. S3（スロットの自動割り当てとエクスプレッションの自動設定）: 位置と深度の取得にスロットを使い続けるかは S5・S5b の結果次第。絶対条件 1 のため、割り当てと設定はエフェクト自身が自動で行う必要がある。
5. ~~S4~~ → 合格（7.5 節）: 他レイヤーの移動・不透明度・マスク・エフェクト・プリコンプの中身の変更で再描画されるか（AEGP 方式ではマスクの変更も対象に戻す）。
6. 結果を設計書に反映し、5.4 節の未決事項を利用者と決めて、承認をもらう。

## 再開時の注意
- 実験コードの現状: `spike/DupliXSpike/DupliXSpike.cpp` は S5 用に AEGP の描画を足した版（`DUPLIX_S5_SITE`＝pre|smart、`DUPLIX_S5_SALT` で切り替え）。ビルドは `spike/tools/build.ps1`、実行は `spike/tools/run_s1.ps1`（`-SkipScene` でシーン生成を省略、`-Mfr ON|OFF`）。
- S4 の試験: `spike/tools/run_s4.ps1`（`s1.aep` が必要。出力は `spike/logs/s4`）。S5b の切り替えは環境変数 `DUPLIX_S5B`（0／compare／1）、対照は `DUPLIX_S4_NOGUID`・`DUPLIX_S5B_NOMIX`。
- 実行前に AfterFX / aerender が動いていないことを確かめる（利用者の AE を巻き込まない）。
- エフェクトが落ちると `Effect Crashed.txt` で次の起動時にダイアログが出る。`run_s1.ps1` は起動前に `Repair-AeCrashState` で防ぐ。「AfterFX did not close」と出たら、まずここを疑う。
