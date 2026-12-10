# 引き継ぎメモ（最新: 2026-12-11 夜、計画 E の直しと速さ（E2）が完了。次は Rotate を速くする）

## 再開の手順

### いまの状態（12/11 夜）

- **済んだこと（どれも push 済み、`dxg6_test` 2854 件 ALL PASS）:**
  - 計画 E の全体レビューの 13 件を全部直した（`c5b9775..b4b5923`。台帳 `.superpowers/sdd/2026-12-10-core-e/progress.md` の `Final:` の行）。
  - 速さの作業 計画 E2（`docs/superpowers/plans/2026-12-11-speed.md`、台帳 `.superpowers/sdd/2026-12-11-speed/progress.md`）。混ぜた例（1 万要素＋ユニット 20）767 → 約 71〜86 ms（目安 10 ms には届かない）。絵はビット単位で同じ（`tests/dxg6/test_golden.cpp`）。E2 の全体レビューの Critical 1・Important 1 も直した（`2a209e4`）。
- **利用者の回答（12/11 夜）:** 数字の 16 桁目あたり（画面では見えない差）が変わるのを**許す**。→ Rotate を速くしてよい。
- **次の 1 手: Rotate（と Scale など回転を扱う所）を速くする。** 計画 E2 にタスクを足して台帳に Ruling（「golden の回転の値は数 ulp の差を許す。id・レイヤー・visible・数は今までどおり一致」）を書いてから。案: 回転の列を四元数のまま扱い、ToQuat・ToRot の往復を減らす（床の計測: Rotate 1 個 4.2 ms → 1.7 ms）。golden は、緩めた比べ方（浮動小数は相対 1e-12 程度、それ以外は一致）に作り直し、緩めた理由を試験のコメントと台帳に書く。速い道と遅い道のビット比較（`g_slowPathsOnly`）は、回転の所だけ同じ緩め方にする。終わったら `test_speed` の閾値を見直し、利用者に数を報告。
- **利用者の回答（12/11 夜）:** 目安 10 ms に届かないまま計画 F に進んでよい。**ただし Rotate を速くしてから**。新しいセッションでやる。→ Rotate が終わったら、数を報告して計画 F を書き、確認を待たずに実行。
- 利用枠の見張り: 5 時間枠は **80%** で止める（利用者 12/11 夜。アカウント全体）。週間枠は 95%。
- **この後の計画（計画 E の冒頭の分け方）:**
  - **F:** 核の中の編集のモデル（`edit.h`・`rack2.h`・`viewparts.h`・プリセット）を新しい核 `src/dxg6` の上に作り直す。画面（UI）なしの試験で確かめる。設計書 07〜09 を読む範囲。
  - **G:** AE（render・arb）とエディターの描画を新しい核に一度に切り替え（`#include "dxg5/…"` を `dxg6/…` に）、AE の試験を回して、古い核 `src/dxg5` を消す。
  - その後: E に入れなかった機能（Sort・Noise・Morph・Emitter・LFO・ENV・Stagger・Path・Color 型など。計画 E の Global Constraints の「E に入れないもの」）。次の版の要望は利用者の確認の後（記憶 `next-version-gated`）。
- 気を付けること: 回転の値は Value を通るたびに ToQuat・ToRot の往復で下の桁が変わる（台帳 E2 の Task 3）。Bash の `$TEMP` と PowerShell の `$env:TEMP` は別の場所。計測は同じ例でも最大 2 倍揺れる（`test_speed` の閾値は 150 ms）。
- 実行の仕方: Native（executing-plans、Claude が実装）。サブエージェントは最後の全体レビュー（別の Opus）だけ。台帳のフォルダーは消さない。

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
- **上限で止まるとき（利用者の指示、12/04）:** Claude・Codex どちらの上限でも、再開の予約（CronCreate）は立てない。この冒頭と台帳に止めた所を書き、commit・push して、`/clear` してよい状態で終える。
- **調べ残し:** `run_dx2_fast_match` が AE の警告「{no current context}」で止まることがある。dev-log `docs/experiments/2026-11-30-dev-log.md` の 6 節のトラブルの表にある。

## 読むもの

- **設計書:** `docs/design/DupliX2.md` と `docs/design/DupliX2/01〜09`・`decisions.md`（D1〜D48）。
- **計画:** `docs/superpowers/plans/2026-12-10-core-e.md`（新しい核。F・G の分け方は冒頭）、`2026-12-11-speed.md`（速さ）。
- **台帳:** `.superpowers/sdd/2026-12-10-core-e/`（E と直し、`final-review.md`）、`.superpowers/sdd/2026-12-11-speed/`（E2、`final-review.md`）。
- **試験:** `tools/build.ps1 -Target dxg6` → `build/dxg6/dxg6_test.exe`（`only <名前の一部>` で絞れる）。AE の試験は `docs/ae-test-harness.md`（G から）。
- **トラブルの記録:** `docs/experiments/2026-11-30-dev-log.md`。
- **過去の引き継ぎの節:** `docs/handoff-history.md`。
