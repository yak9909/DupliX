# 引き継ぎメモ（最新: 2026-12-03 9 時台）

## 再開の手順

### 今どこまで

- ブランチ `feat/mvp`（push 済み）。DupliX 2 のノードエディターに、Blender・Node Wrangler の操作を入れている（計画 D）。
- **計画 D:** 10 タスクすべて完了（〜`43d0a3c`）。途中で入れた不具合の直し 2 つ（要素ごとの値の伝わり、Expression の Macro ノードの重複 `ee4fdac`）も完了。全体レビューは「直せばマージ可」。最後の直し（Each のゾーンの中の線がループとして断られる件ほか 8 項目、`final-fix-brief.md`）を Codex `t20261203-135450-41` が作業中に**使用量の上限で中断（再開 12/03 16:44、16:46 に再開の予約あり）**。
  - 直しは作業ツリーにある（commit していない 10 ファイル: `src/dxg5`・`src/v2`・`tests`）。消さない。
  - 再開: `continue_task_id = t20261203-135450-41` で「試験を流し直し、全部 PASS なら commit、`final-fix-report.md`」。そのあと再レビュー 1 回（FIX_BASE `2dcc395`）。
  - エディターの台本は、今後 9 本を流す。従来の 7 本に、`tests/editor/nodeops_reroute_test.txt`（`-Graph tests/editor/nodeops_reroute_graph.txt`）と `tests/editor/nodeops_each_test.txt`（`-Graph tests/editor/nodeops_each_graph.txt`）を加える。
  - 進み具合・判断・後回しにした指摘は台帳 `.superpowers/sdd/2026-12-03-node-ops-d/progress.md` にある。再開はそこから。
- **割り込みの不具合の直し（利用者の報告）は完了（`deb2634`・`efb2077`）。** Math → count.x のあとに index → Math.a をつなぐと通ってしまう件。Math の演算子の変更で同じことが起きる道も塞いだ。
  - 要件と報告は同じフォルダーの `bugfix-field-propagation-brief.md`・`-report.md`。
- 過去の版からアダプターの絵のファイル名を消した（利用者の指示、12/03 10 時ごろ。強制 push 済み）。commit の番号が変わり、新旧の対応は台帳にある。

### 次の手（この順）

1. 全体レビューの指摘を、1 回の直し（Codex に全部まとめて）と 1 回の再レビューで片付ける（subagent-driven-development の `references/final-review.md`）。そのあと台帳の `Ruling:` を全部まとめて利用者に報告し、finishing-a-development-branch。
2. そのあと計画 B（`docs/superpowers/plans/2026-12-02-types-b.md`）、計画 C（`docs/superpowers/plans/2026-12-02-rack-c.md`）の順に進める。

### 利用者に伝えること・試してもらうこと

- Task 2 で、Expression の出力の順が変わったとき、要素の線（X / Y / Z）も正しい出力に付け替えるようになった。不具合の直しだが、該当する古いグラフでは結果が変わる。
- 次の操作は、AE の中では自動で確かめられない。利用者の試用の結果をまだ聞いていない。
  - G・Shift+A・Ctrl+C / Ctrl+V・Shift+D・Ctrl+Z。
  - AE のショートカットが反応してしまわないか。

### 気を付けること

- **アダプターの絵:** 手元の `docs/design/img/` にだけある。`.git/info/exclude` で除外している。commit しないこと。ファイル名も、どの文書にも書かないこと。
- **12/03 の履歴の書き換えで、12/02 夜以降の commit の番号が変わった。** 古い番号は、過去の節（`docs/handoff-history.md`）や `.superpowers/` の古い台帳に残っている。
- **Codex が使用量の上限で止まったら:** `send_task` の `continue_task_id` に同じタスクを渡して続ける。作業ツリーの commit していない変更は消さない。
- **利用枠の見張り:** 週間枠は「見ない」（利用者の指示）。5 時間枠は 90% で止める。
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
