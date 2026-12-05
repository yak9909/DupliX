# 引き継ぎメモ（最新: 2026-12-05 0 時台）

## 再開の手順

### 今どこまで

- ブランチ `feat/mvp`（push 済み、`efa66e6` 以降）。計画 D（ノードの操作）は完了（`e75f610..79ed856`）。台帳 `.superpowers/sdd/2026-12-03-node-ops-d/progress.md`（git の対象外）に判断と後回しの指摘。消さない。利用者の回答（12/03 17 時）: `feat/mvp` はマージせず残し、計画 B・C を続ける。
- エディターの台本は 9 本: keys・editor・rack・shot・nodeops、old_graph（`-Graph tests/editor/old_graph.txt`）、vec（`-Graph tests/editor/vec_graph.txt`）、nodeops_reroute（`-Graph tests/editor/nodeops_reroute_graph.txt`）、nodeops_each（`-Graph tests/editor/nodeops_each_graph.txt`）。
- 計画 B の進め方: 台帳 `.superpowers/sdd/2026-12-02-types-b/progress.md` の最後の行から再開する（subagent-driven-development。要件は `scripts/task-brief` で切り出し、Codex に `implementer-contract.md` と一緒に渡す。レビューは Opus。設計書の commit が間に入ったら、レビューの差分は `-- src tests` に絞って作る）。
- **計画 B（`docs/superpowers/plans/2026-12-02-types-b.md`）を実行中。** 台帳 `.superpowers/sdd/2026-12-02-types-b/progress.md`、Codex への決まり `implementer-contract.md`（同じフォルダー）。利用者の要望で Task 1b〜1f を足した（順: 1 → 1b → 1f → 1c → 1d → 1e → 2 …）。Task 1・1b・1f・1c は完了（〜`7ceadf9`）。**Task 1d（Frame の色・範囲選択・Frame に入れる）は実装済み `2db375e`。** `nodeops_test.txt` が 1 回だけ失敗した件は Codex `t20261203-225011-51` が直した（`4a104d6`）。原因: 台本が Windows 側の Shift を拾い、Frame のクリックが選択解除になっていた。Shift の注入で 82 件の失敗を再現し、台本の実行中は台本の入力状態だけを見るように直した。Codex の報告: 3 ビルド成功、核 4,358 件・エディター 9 本 608 件成功、`nodeops_test.txt` 216 件で 20 回連続 PASS。報告書 `.superpowers/sdd/2026-12-02-types-b/task-1d-report.md` の「直し」、dev-log のトラブルの表（85 行目付近）に記録済み。**Claude はまだ get_result と差分を確かめていない。**
  - **12/04 02 時: Task 1d は完了（`7ceadf9..2b495de`、レビュー済み）。** レビューの指摘（F で Frame から出しても確定で入れ直される）を直した: F はその移動の間だけ「確定で Frame に入れる」を切り替える（Blender 4.x と同じ）。
  - **Task 1e（線を空いた所で離すと検索メニュー）は完了（`2b495de..605ad07`、レビュー済み）。** エディターの台本は `link_search_test.txt` を足して 10 本。
  - **Task 2（型 int3・float3）は完了（`605ad07..ec694df`、レビュー済み）。** 判断 2 つを台帳に Ruling として記録した（マクロを数学以外の Bool 入力につなげなくなったのを採る。int3 の演算は後回し）。
  - **Task 3a は完了（`ec694df..f60cd8f`）。** 12/04 の利用者の指示「マイグレーションを勝手に足さない。あるものは全部消す」（記憶 `no-migrations`、`implementer-contract.md`、計画 B・C に反映）で、古い保存の扱いは取りやめた。
  - **Task M（マイグレーションを全部消す）は実装済み `0ebbdb3`**（3,102 行削除、成果物 −598KB、核 4,809・台本 9 本・fast_match RGB 0・graph 8 bpc PASS）。**レビューは Needs fixes（Critical なし）。** 指摘: コードの言語がまだ古い XYZ の名前（`vmath_vec`・`vmath_sep_x` など）を読む。中身と直し方は台帳 `.superpowers/sdd/2026-12-02-types-b/progress.md` の Task M の行。
  - **12/05: Task M は完了（`f60cd8f..f11c416`、再レビュー Approved）。** 残りの Minor 3 つ（graph.h の版の履歴のコメント、sep_x/y/z の展開の試験、旧名の拒否の試験で文言を確かめる）は台帳の Task M の行。Task 3 が終わったら、その Codex の続き（`continue_task_id`）で頼む。「{no current context}」は dev-log の表に足した（`de1fa91`）。
  - **12/05: Task 3・Task 1g は完了（〜`86f1d25`、レビュー Approved）。Task 4（`task-4-brief.md`、1g の Minor の試験 2 件も）は Codex `t20261205-022835-66` が Codex の使用量の上限で中断（03:22 から再開できる）。**
    - 状態: 改名と試験 2 件は作業ツリーにあり、commit はまだ。ビルドと試験（ジョブ j441）の結果は未確認。
    - **Task 4 は完了（`86f1d25..62dc059`、レビュー Approved）。** 設計書に残っていた `where` は Claude が直した（`c10e304`）。
    - **Task 5（Float3 / Int3 Macro の核、`task-5-brief.md`。Task 4 の Minor 1・2 も）は実装済み `9fb6397`（核 5,290・台本 9 本 715 件 PASS）。レビューは Needs fixes（`task-5-review.md`、Critical なし）。Task 5 は完了（`c10e304..7db4c32`、再レビュー Approved）。**
    - **Task 6（Float3 / Int3 Macro を Effect Controls とエディターに出す、`task-6-brief.md`）は Codex `t20261205-071955-71` が使用量の上限で中断（11:01 から再開できる）。**
      - 状態: 試験だけ書いた（commit 前: `tests/editor/editor_test.txt`、`tests/ae/dx2_macro3.jsx`、`tests/ae/run_dx2_macro3.ps1`。消さない）。エディターの RED は確認済み。AE の RED（ジョブ j463）と、古い並びの保存用プロジェクトの生成は未確認。実装は未着手。
      - **実装済み `896f01a`（核 5,336・台本 9 本 735 件・AE 3 本 PASS）。懸念: 保存直後に同じ AE で aep を開き直すと AE が終了（`ucrtbase.dll`、`0xc0000409`）。試験は別の AE で開く手順に変えてある。** dev-log の表に記録。
      - 原因の調べ（再現の回数、Task 6 の前の版との比較、WER のダンプのスタック）は Codex `t20261205-135102-74`（前の `-134314-73` は理由なく failed）、結果は `task-6-report.md` の「AE の終了の原因」。並行して Opus のレビュー（`task-6-review.md`）。次の 1 手: 両方を読んで、直しを Codex に頼む → Task 7。Codex の週間枠は 82%（13:40 時点）。 Minor 5・8 は計画 B の Task 6 に、Minor 7 は 06-save.md に入れた（`fb8c50a`）。次の 1 手: 直しが届いたら差分を確かめ、範囲を絞って Opus で再レビュー → Task 6。 Task 4 の Minor は `57df1b0`。Codex の問い（既存の経路からの 3 つの数の Expose）には「Task 6 まで明示的に拒む」と答えた（台帳の Ruling）。 次の 1 手: 終わったら get_result → 差分を確かめ → Opus でレビュー → Task 6。
    -  その後 5 → … → 9。1g の残り: Alt を離したとき AE のメニューに入らないかは AE の上での試用で確かめる。
  - （古い記録）**Task 3 は実装済み `29c26a0`**（3 ビルド・核 4,916・台本 9 本 683 件 PASS）。**レビューは Needs fixes**（`task-3-review.md`: 線のある軸がある Rotation の入力で別の軸を打つと回転がずれる、ほか Minor 6）。**直しは Codex `t20261205-004909-63` が作業中**（全部直す。Task M の残りの Minor 3 つも別の commit で同じ依頼に入れた）。終わったら: 差分を確かめ → 範囲を絞って Opus で再レビュー → Task 4 → … → 9、続けて計画 C。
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

1. 計画 B を台帳から続ける（subagent-driven-development。Codex が実装、Opus がレビュー）。
2. そのあと計画 C（`docs/superpowers/plans/2026-12-02-rack-c.md`）。

### 利用者に伝えること・試してもらうこと

- Task 2 で、Expression の出力の順が変わったとき、要素の線（X / Y / Z）も正しい出力に付け替えるようになった。不具合の直しだが、該当する古いグラフでは結果が変わる。
- 次の操作は、AE の中では自動で確かめられない。利用者の試用の結果をまだ聞いていない。
  - G・Shift+A・Ctrl+C / Ctrl+V・Shift+D・Ctrl+Z。
  - AE のショートカットが反応してしまわないか。Alt を離したときに AE のメニューに入ってしまわないか。
- 新しいノードを線の上に落とすと、その線に挟み込まれるようになった（Alt を押しながらだと挟まない）。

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
