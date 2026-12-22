# 引き継ぎメモ（最新: 2026-12-23、Layer ユニット（D52）を実装中）

## 再開の手順

### 12/23: Layer ユニット（D52）を実装中（ここから読む）

- 計画 `docs/superpowers/plans/2026-12-23-layer-unit.md`、台帳 `.superpowers/sdd/2026-12-23-layer-unit/progress.md`。
- **済み:** Task 1・2（核。`dxg6_test` 6075 件、失敗 0）。Task 3 のエディター本体と台本の直し（`build.ps1 -Target all` 誤りなし。`rack2_test.txt` 40 件・`layers_x_test.txt` 7 件 PASS）。
- **まだ:** `rack_test.txt` は直しただけで走らせていない。`run_editor.ps1 -All` も、撮影（`build/test/editor/shots/rack2_layer_pick.png`・`rack2_wrap.png`）を目で見ることもまだ。設計書 08・decisions は古い Layers のまま。AE の試験もまだ。
- **次の 1 手:** 上の「まだ」の `-All` と撮影 → Task 4（08・04 の残り・decisions を書き直す。筆者の判断は計画の「筆者の判断」の 5 つ。dev-log に下の時間の試験を足す。AE `run_dx2_graph.ps1 -Bpc 8`・`run_dx2_fast_match.ps1`。別の Opus の全体レビュー）→ 利用者に例つきで報告。
- 5 時間枠の上限で中断（リセット 12/23 05:10）。
- 気を付けること: `geo_cap_counted_before_expanding`（1 秒以内）は、機械の負荷が 99% のとき落ちた（dev-log に書く）。

### 12/21: 利用者の回答

- **利用者の指示:** 今回の承認は中身を理解した上での承認ではないので、**筆者の判断の印は外さない**（承認は decisions に書くだけ）。
- **回答:** D56 の 3 つのうち「属性を変えると定数は既定値」は取り下げ → 値はそのまま（他の 2 つは承認）。D54・D55 は承認。D52 の 31・32・30-b はおすすめどおり（31 `points(1)` は利用者が書く＋知らせとボタン、32 Set Layer はなくす、30-b Pick は自動で足さない）。デバッグ窓の設計書は承認。ラックのドラッグのゴーストは見出しの帯だけに。
- **済んだこと:** `SetAttrRowName`（`dx6_edit.cpp`）は定数を残す。型が変わるときは `Convert`（数→ベクトルは 3 要素に配る）、変換がなければ既定値（筆者の判断、08）。試験 `attr_row_rename`・`attr_row_rename_keeps_the_value`（直す前に落ちることを確かめた）。ゴースト（`dx2_editor_win.cpp` の `PaintRack`）は見出しの帯だけ（帯が画面の外なら無地の帯）、撮影で見た。設計書 08・decisions（D52・D54・D55・D56）・デバッグ窓の設計書を更新。`dxg6_test` 6113 件 ALL PASS、`build.ps1 -Target all` 誤りなし、EDITOR ALL PASS 24 本（`attr_rows_test.txt` の確かめを `@opacity = 0` に直した）。
- **次の 1 手:** Layer ユニット（D52）の計画を書いて実行する。31・32・30-b が決まったので待つものはない。設計書 08 はまだ Layers のまま（先に 08 を D52 に書き直す）。
- **まだ回答待ち:** Emitter・Path の詰め、macro3 をさらに追うか、Esc の後に AE の台本が止まらないかの試用（12/14 の行）。

### 12/18: Set Attributes の行の UI（D56）

- **利用者の決定（D56、設計は承認済み）:** 助言者の原文 302〜309 行の形をラックのユニットとノードの両方に出す。値は入力（線をつなげる）、`[✓]` は行のオン・オフ（外した行はコードで `@{ }` の中の `// @y = …`）。設計は 03・08（「Set Attributes の行」）・09（「Set Attributes のノード」）・06（`in <node> @<属性> row [off]`）・D56。
- **済んだこと（計画 `docs/superpowers/plans/2026-12-18-attr-rows.md` の 4 Task、`8d4a7c7..2b74af1`、push 済み）:** 核: 行はノードの入力 `@<属性>`（`InputSlot::off`、`InputDefOf` が型を返す、名前付きは Any）、読み取り（`SetRows`、`@{ }` の中の注記の行を外した行に）、書き出し、評価（`Input`）、保存、編集の操作（`AttrRowChoices`・`AddAttrRow`・`RemoveAttrRow`・`SetAttrRowOn`・`SetAttrRowName`）。ラック: `[値] ☑ 属性 ▾ … ×`、Rows ＋。ノード: 各行の名前に ☑ と ▾、「+ Add Row」、右クリックの Remove Row、外した行と線は暗く。台本 `attr_rows_test.txt`（ラックとノード）。`dxg6_test` 5961 件 ALL PASS、EDITOR ALL PASS 24 本、`build.ps1 -Target all` 誤りなし、AE `run_dx2_graph -Bpc 8` PASS、撮影で見た。台帳 `.superpowers/sdd/2026-12-18-attr-rows/progress.md`（Ruling 8 件。設計から変えたもの: 同じ属性の行は外した行も含めて 1 つだけ、属性を変えると定数は既定値、ラックの行は値の箱が先）。
- **全体レビュー（別の Opus、`final-review.md`）の直しは済み:** Critical 0。Important 3 件を直した（線のある行を Ctrl+G すると引数名が `@x` でコードが読めない、行で Connect Expression の名前が `set_attr_@x`・Expand into Nodes が必ず失敗、X だけ線のある Position の行を Opacity にすると値が float3 のまま）。Minor のうち 2 件も直した（書けない属性の外した行を読み取りで断る、外したベクトルの行もノード表示で暗く: 撮影で見た）。核の試験 4 件は直す前に落ちることを確かめた。行で選べる全部の属性で Ctrl+G・Connect Expression のコードが読み直せること、式の行の属性を別の型に変えても読めることも試験で確かめた。後回しの Minor 5 件は台帳の末尾。ついでに `dxg6_test` の出力をバッファーなしにした（落ちた試験の名前がログに残る）。試験: `dxg6_test` 6105 件 ALL PASS、EDITOR ALL PASS 24 本、`build.ps1 -Target all` 誤りなし。
- **次の 1 手:** 利用者の回答待ち（D56 の筆者の判断 3 つ: 同じ属性の行は外した行も含めて 1 つ、属性を変えると定数は既定値、ラックの行は値の箱が先。下の各項目も）。

### 12/18 未明: テンプレートを代入で書く（D55）

- **利用者の決定（D55）:** 「変数代入＝ノードを繋ぐ」。欄に代入の名前だけを書くと（`count_x: count`）その Expression ノードからの線になる（読み込み `dx6_read.cpp` の `Arg`。前は欄の式のままだった）。テンプレート（Grid・Circle）は `count = i1; spacing = m2; copy_scale = m3;`（Circle は `radius`）の代入で書く。「Expand into Nodes」のマクロ 1 つは代入（`circle_count = i2`）にする（グループの中だけは Macro ノード）。どれもコードを適用し直しても残る（試験 `presets_macros_are_named_nodes`・`expand_field_macro_survives_the_code`）。
- **一緒に直した不具合:** 代入の並びがコードを読み直すたびに逆になっていた（`named_values_keep_their_order`）、新しい代入が鎖の上に重なって置かれていた・Macro ノードが Expression に重なっていた（1 列＝`kNodeColumnStep` ずつ左へ）。
- **台本の手直し:** `editor_test`・`keys_test` は前の既定の形のグラフ `tests/editor/fields_preset_graph.txt`（作り方 `fields_preset_graph_script.txt`）で回す。`old_format_test` は新しい既定に合わせた。AE の comp D の Circle を Grid の下へ（`tests/ae/dx2_graph_script.txt` の seed 3）。
- 試験: `dxg6_test` ALL PASS、EDITOR ALL PASS 23 本、`build.ps1 -Target all` 誤りなし。**AE の `run_dx2_graph -Bpc 8` は揺れる**（5 回中 4 回 FAIL、落ちる所が回ごとに違う。前の形のテンプレートでも 2 回中 1 回落ちたので今日の変更が原因ではない。AE がエディターの窓から前面を取り戻す。dev-log 6 節 12/18）。
- **次の 1 手:** 利用者の回答待ち（D54・D55 の承認、下の各項目）。AE の揺れを追うなら dev-log の「次に追うなら」。

### 12/18 未明: 欄の式の展開と Map の中の Expose（ここから読む）

- **Expose（不具合、`ff886d1`）:** Map・Iterate・Merge を開いた中で Expose to Macro が押せなかった（メニューが「開いた画面が 1 つもない」ときだけ押せた）。入れ物の画面だけなら同じグラフなので押せるようにした（`InEffectGraph`）。台本 `expose_map_test.txt`（直す前に落ちることを確かめた）、核の試験 `expose_inside_map`。
- **D54（利用者の決定、`6f5007e`・`62da203`）:** 欄の右クリック「Expand into Nodes」。マクロ 1 つ → Macro ノード、式 → 演算のノード（利用者が選んだ）、ノードにできない関数を含む式 → Expression ノード 1 つ。核 `ExpandFieldFormula`（`dx6_edit_expr.cpp`）、試験 `test_expand_field.cpp` 5 件（絵が変わらないこと、Map の中）、台本 `expand_field_test.txt`。筆者の判断: 展開したノードも自動の並べ方で置く。
- **D54 の全体レビュー（別の Opus）の直しは済み:** Critical 1（ユーザーのグループの中で、グループの引数を読む式を展開すると引数が 0 になり、保存で引数が消える）→ 引数は Group Input のノードからつなぐ。Important 1（グループの中で Expression ノードが残る）→ グループの中ではノードにできない式を断る。試験 `expand_field_in_group_body_*`（直す前に落ちることを確かめた）。後回しの Minor: 展開の前のグラフの写し、断られる式でもメニューが押せる（Map の中の `count: @index + 2` など）。
- 試験: `dxg6_test` 5813 件 ALL PASS、EDITOR ALL PASS 23 本、`build.ps1 -Target all` 誤りなし。
- **次の 1 手:** 利用者の回答待ち（下の 12/17 夕の 31・32・30-b、デバッグ窓の設計書の承認、Emitter・Path、ゴーストの濃さ）。

### 12/17 深夜: 自動の並べ方

- **全体レビュー（別の Opus）の直しは済み（`8991fd1`）:** Important 3 と、重要に上げた Minor 2 を直した（レーンの一番下に足すと画面の下へ飛ぶ、コードで 2 つ挟むと Frame に入らない、`Adopt` が別の鎖と組む、押しのけたノードが別の動いたノードに重なる、新しいグループの大きさを古いグラフで測る）。後回しの Minor 4 件は台帳の末尾（グループの本体の中のコードの適用は並べない、動かしたユニットの古い Frame、計算の量、適用の前のグラフの写し）。

- **利用者の決定（D53、設計書 09 の「自動の並べ方」、承認済み）:** ラック・コードで足したノードを並べる。間に挟むときは下流だけを同じ距離ずらす、ほかは「つながる先の左の空いた所」、重なったノードだけを一番短い距離で動かす、消した隙間は詰めない。
- **済んだこと（計画 `docs/superpowers/plans/2026-12-17-arrange.md` の 2 Task、`2085765`・`0a24592`、push 済み）:** 核 `src/dxg6/dx6_arrange.cpp`（`ArrangeAdded`・`NewNodes`、宣言は `viewparts.h`）、`Adopt` の 2 回目の対応付け（鎖の間に足しても下のノードの id・位置・Frame が残る。Ruling）、エディターは `RackCommit` と `ApplyCodeNow` の後に呼ぶ（取り消し 1 回）、台本の命令 `expect-no-overlap`・`expect-pos`・`code-apply`、台本 `arrange_test.txt`。`dxg6_test` 5739 件 ALL PASS、EDITOR ALL PASS 21 本、`build.ps1 -Target all` 誤りなし、撮影で見た（Grid と Scale の間に Rotate、下流がそろってずれる）。台帳 `.superpowers/sdd/2026-12-17-arrange/progress.md`（Ruling 5 件）。
- （全体レビューは済み。上の行）

### 12/17 夕: Layer ユニットとデバッグ窓

- **利用者の決定（12/17 夕）:** Layers のユニットをなくし、レイヤーは 1 つずつ「Layer」ユニットで鎖の先頭に置く（複数は Merge のレーンに 1 つずつ）。ラックの Pick の行は、すぐ上の Merge のレーンごとに 1 行（**筆者の判断の印を付ける**、30-a）。前提にした助言者の 3 点: merge はつなげるだけ（原文 107〜112 行）、鎖を丸ごと 1 候補にするのは `points(1)`（127〜137 行、まとめ 191 行）、pick は受け取ったコピーの中身から選ぶ。核で確かめた: `merge(A |> points(1), B |> points(1)) |> points(1) |> pick(index_table("1"))` は格子 B だけを描く。
- **回答待ち（HTML `.superpowers/design-merge/jogensha-decisions-2026-12-09.html` の 31・32、おまかせ 30-b）:** 31 鎖のレーンの `points(1)` を誰が書くか（おすすめ A 利用者が書く＋知らせとボタン）、32 Set Layer を残すか（おすすめ B なくす。pick で同じ絵を作れることは核で確かめた）、30-b Pick を自動で足さない。Layer ユニットの実装は、この回答の後（31・32 に関わらない部分から始めてよい）。設計書 08 はまだ Layers のまま。
- **デバッグ窓（利用者の依頼）:** 理由は「merge と pick のシグネチャが分からない。隠れている状態を全部出すため」。exe 版だけの別窓（利用者）。設計書 `docs/superpowers/specs/2026-12-17-debug-window-design.md`（利用者の承認は未。利用者が「ここからは反応できない、できることを全部やって最後に報告」と言ったので進めた）。計画 `docs/superpowers/plans/2026-12-17-debug-window.md` の 4 Task は済み（`152f586..4455134`、push 済み）: 核の `Inspect`（評価そのものに probe、map の行・iterate の回で指す）・`DescribeSummary`/`TreeRows`/`DescribeColumns`・`Signatures`（出どころ付き）、窓 `src/editor_app/debug_win.cpp`（F12、Inspect と Reference のタブ、Lock / Refresh、コピーの番号）、試験の口 `--debug-shot FILE --debug-node TYPE[:N] --debug-copy 1/0`。`build.ps1 -Target all` 誤りなし（AE のプラグインにも窓なし）、撮影で見た（merge・pick・map のコピー 2）。全体レビュー（別の Opus）は Critical なし。
  - **レビューの指摘（Important 5・Minor 9）は全部直した（12/17、`c24401e` と助言で足した直し、push 済み）。** `dxg6_test` 5670 件 ALL PASS（新しい試験 `inspect_value_node_inside_map`（直しを外すと落ちることを確かめた）・`inspect_iterate_no_rounds`、`describe_pick` を候補の行の形に）、EDITOR ALL PASS 20 本、`build.ps1 -Target all` 誤りなし。`--debug-shot` で見た: pick（候補の行が ▸ で開ける）、`flatten()` の後の `#basis` の列（回転と拡大の混じった行列がそのまま出る。窓を一時的に 2400 px に広げて撮った。980 px の窓では右へスクロールしないと見えない）。主な変更: 値の `readBy` は `ApplyUnit` が掛けているユニット（`applying_`）、グループの中では呼び出しを調べて注記を出す、木の pick のコピーの下に「candidates」「before the pick」の行（`TreeRow::tag`・`nested`）、窓は描くとき・撮るときだけ評価、共有をやめた probe のコピーは共有の結果と実行番号（いちばん外の評価の番号）に戻す、`InspectAt::output`（Output からは線の出力の番号、窓は出力の多い Expression で読まれた最初の出力を出す）、Lock を外すと最新を取る。
  - 確かめていないこと: Minor 6（実行番号）と Output の出力の番号は外から見える試験がない（幾何の出力を 2 つ以上持つノードは今はない）。「before the pick」の行が `pick=0` の列を持つのは核の写し方どおりか未確認（窓には「(no candidates here)」と出す）。
  - **次の 1 手:** 利用者の回答待ち（上の 31・32・30-b、デバッグ窓の設計書の承認、下の 12/16・12/17 の回答待ち）。回答が来るまでに進められるのは、Layer ユニットのうち 31・32 に関わらない部分。

### 12/17 午後: Layers を「置かなければ暗黙」に（済み）

- **利用者の決定（D51）:** 描く本体も、先頭に何も置かなければ Layers を出さない（助言者の原文 71〜74 行）。設計書 08 の「Layers」と decisions の D51。
- **済んだこと:** 核（`dx6_rack.cpp` の `Chain` から本体の暗黙の Layers を外した。本体の一番上にもユニット・Layers を置ける、本体の Layers も消せる（Pick Layer も一緒に消える）、This Layer 1 行でも `layer` のノードとして残る）。エディター: 本体に Layers がないときは一番上に「Steps ＋」の行（Map の中と同じ）、試験の命令 `point rack top`。試験: `dxg6_test` 5452 件 ALL PASS（新しい試験 `rack_body_layers_added_and_kept`）、EDITOR ALL PASS 20 本（`layers_x_test.txt` は D51 の確かめに書き直し、`rack2_test.txt` は「＋」から Layers を置いてから行を足す）、`run_dx2_graph.ps1 -Bpc 8` PASS。
- **トラブル（dev-log 6 節 12/17）:** `-All` の 1 回で `editor_test.txt` だけ FAIL（単独では通る。12/15 と同じ形）。12/15 に決めたとおり `run_editor.ps1` の `-All` が落ちた台本の FAIL の行を出し、log を `build/test/editor_failed/` に残すようにした。
- **利用者に伝えた（12/17）:** ラックの一番上の「Steps ＋」→ Change ▸ Layers で Layers を置く。行を全部消すか Remove で消える。置いても消しても絵は変わらない（`rack_body_layers_keep_the_picture`）。筆者の判断 2 つ（1 行でも残る、「Steps」の行。08・D51）の承諾は回答待ち。ゴーストの濃さ（下の 12/17 午前）も回答待ち。
- **次の 1 手:** 利用者の回答待ち（Emitter・Path の詰め。下の 12/16）。
- **12/17 のほかの決定:** マクロ 1 つだけの欄は Macro ノードを出さない（05 の筆者の判断、利用者が承諾、D45-25）。回転を軸ごとに書く書き方は作らない（今のまま、足す形で書く）。Rotate の質問は仕様どおりと答えた（Map の外は並び全体を回す）。

### 12/17 午前

- **済んだこと:** ラックのユニットとマクロのドラッグに半透明のゴーストを出す（利用者の依頼）。`src/v2/dx2_editor_win.cpp` の `PaintRack`（描いたユニットを写してカーソルに付ける。高さは 240 px まで、落とす線はゴーストの上）と `PaintMacroGhost`（両方の画面、パネルの上にも）。`build.ps1 -Target all` 誤りなし、EDITOR ALL PASS 20 本。ドラッグ途中の `shot` で見た目を確かめた（台本は試験に入れていない）。
- **利用者に試してもらう:** AE の中でラックのユニット・マクロをドラッグして、ゴーストの濃さ（ユニット 185/255、マクロ 190/255）でよいか。
- 作業ツリーの未 commit の変更（7 ファイル）は改行コードだけの差だったので戻した。

### 12/16 の続き

- **次の 1 手:** 利用者と Path の詰めを続ける。調べ `docs/design/2026-12-16-path-research.md` の 4 節（パスの持ち方・配り方・向き・曲げる部品・今の Line / Circle を残すか）を一つずつ決め、決まったら設計書 04（「Path」「Along」「後の候補」の「パスと分割」）を書き直す。
- **利用者の考え（12/16）:** Path は AE のマスクに限らない上位の概念（助言者 `.superpowers/design-merge/jogensha-shisou.md` 56〜70 行）。一方向・円形もパスで作れ、Sin 波でうねうね・ノイズでトゲトゲにもできるはず。
- **調べで分かった要点:** 他のソフトはパスを中では細かい点の列と道のりの表で持つ（等間隔には道のりが要る）。式は作るときに使う。曲げる（Wave・Noise）は点に分けて法線の向きに動かす。Cavalry・C4D は直線・円の並べ方もパスとは別に持つ。
- **回答待ち:** Emitter（下の 12/16 の行）、Path の 4 節の各項目。
- 利用枠: 12/16 の 5 時間枠 94% で止めた（リセット 11:30）。

### いまの状態（12/11 深夜）

- **済んだこと（どれも push 済み、`dxg6_test` 2882 件 ALL PASS）:**
  - 計画 E と E2（速さ）。台帳 `.superpowers/sdd/2026-12-10-core-e/`・`.superpowers/sdd/2026-12-11-speed/`。
  - **E2 Task 7: Rotate を速くした（`a7938e5`）。** 回転は速い道で行列のまま掛ける（ToQuat なし）、列を写さず move、全要素を書く列はそのまま入れる。直す前と交互に計って: Rotate(Field) 約 12 → 5 ms/個、Rotate(定数) 約 5.5 → 2 ms/個、混ぜた例 約 0.6 倍（負荷の低いときは中央値 47.5 ms。目安 10 ms には届かない）。回転した値の下の桁だけ変わる（最大 8.4e-15）。golden は遅い道でハッシュを固定し、速い道は `Close` で比べる。別の Opus のレビュー済み（Critical 0。Important 1 は Ruling で残した: 回転した値をちょうどの境で比べると visible などが変わりうる）。
- **F1 の 6 Task は済み（`2349d69..744a2d6`、`dxg6_test` 3306 件 ALL PASS）。** `src/dxg6/edit.h`・`dx6_edit.cpp`。台帳 `.superpowers/sdd/2026-12-11-edit-f1/progress.md`（Ruling と気づきを含む）。
- **F1 の全体レビューの直しは済み（C1・I1〜I6、`dxg6_test` 3342 件 ALL PASS）。** Minor 5 件（M1〜M5）は台帳で後回し。I4 の直しで Expression ノードはいつも描く本体（owner 0）に置かれる（map の中の画面での見せ方は F3）。
- **F2 の 4 Task は済み（計画 `docs/superpowers/plans/2026-12-11-edit-f2.md`、`132bc0a..6d8f470`、`dxg6_test` 3916 件 ALL PASS）。** `src/dxg6/viewparts.h`・`dx6_viewparts.cpp`・`dx6_nodeops.cpp`。ビュー（入れ物の id）ごとに Frame・線の脚・Lazy Connect を分ける。台帳 `.superpowers/sdd/2026-12-11-edit-f2/progress.md`（Ruling）。設計書 09 に「開いた画面ごと」（筆者の判断）を足した。
- **F2 の全体レビューの直しは済み（`7615bfb`、Important 2 件: map の中の Reroute が本体の Frame に入る・Ctrl+X でレーンの結果のノードを消すと消えた id を指す。`dxg6_test` 3926 件 ALL PASS）。** Minor 6 件は台帳で後回し（M1 の「map の中の Ctrl+X が本体の値からつなぎ直す」は F3 で扱う）。
- **F3 は 3 つに分けた（Ruling）: F3a 利用者のグループ（計画 `docs/superpowers/plans/2026-12-12-edit-f3a.md`）、F3b Expression を開く・展開・まとめる、F3c Map などを開いた中の外からの線（下の「分け方」の必ず扱う項目と F2 の M1）。**
- **F3a の 4 Task は済み（`1c14a3b..d1f7d35`、`dxg6_test` 4091 件 ALL PASS）。** `src/dxg6/dx6_edit_groups.cpp`（自分用にコピー・OpenGroup・SetGroupBody・Ctrl+G・解く）。乱数を使う鎖も Ctrl+G・解くの前後で絵が同じと確かめた。台帳 `.superpowers/sdd/2026-12-12-edit-f3a/progress.md`。
- **F3a の全体レビューの直しは済み（`84dbe66`、Critical 2・Important 4 を直した。`dxg6_test` 4161 件 ALL PASS）。** Minor 2 件は台帳。保存に `gpui`・`gplabel` の行を足した（設計書 06）。
- **F3b は済み（`bf707bc..6877965`、計画 `docs/superpowers/plans/2026-12-12-edit-f3b.md`、台帳 `.superpowers/sdd/2026-12-12-edit-f3b/progress.md`）。** `src/dxg6/dx6_edit_expr.cpp`（ExpandExpression・CollapseToExpression・OpenExpression・CloseExpression）、新しいノードの種類 `expr_output`（開いた Expression の出口、Hidden）。全体レビューの Important 5 件を直した（Minor 7 件は台帳）。`dxg6_test` 4339 件、時間の試験 `geo_cap_counted_before_expanding` だけ全体を回すと PC の負荷で 1 秒を超えることがある（単独では 0.62 秒で通る。前の版も同じ）。
- **核の食い違い（G までに確かめる）:** 式の `origin` は map の中でコピーごと（`scope.origins`）、Origin ノードは 1 つ（`scope.origin`）。今は入れ物の中で origin を読む式の展開を拒んでいる。
- **F3c は実装済み（`bdf4123..edb220e`、計画 `docs/superpowers/plans/2026-12-11-edit-f3c.md`）。** `BuildLegs` が画面をまたぐ線も脚にする（`WireLeg::across`。中の画面では入口から、外の画面では入れ物へ。切れる、Reroute なし）。設計書 09 の「開いた画面ごと」を直した。`dxg6_test` 4361 件。
- **F3c のレビューは済み（Critical・Important なし、Minor 4 件は台帳 `.superpowers/sdd/2026-12-11-edit-f3c/progress.md`。M1 の「入れ子のときエディターが返す位置の約束」は G で決める）。これで F3（a・b・c）は全部済み。**
- **F4 は 5 つに分けた（Ruling、計画 `docs/superpowers/plans/2026-12-13-rack-f4a.md` の冒頭）: F4a モデル、F4b Layers と Pick Layer、F4c Selection、F4d Set Layer と編集、F4e 値の欄。** 新しい核では欄の式（`InputSlot::expr`）がノードにならないので、Selection・Pick Layer・Set Layer の値は欄の式に書く（決まった形を AST で読む）。
- **F4a は完了（`6c345d2`・レビューの直し `3ab10d6`、`src/dxg6/rack2.h`・`dx6_rack.cpp`、`dxg6_test` 4471 件 ALL PASS）。** 1 枚のラック、Merge・Map・Iterate の入れ子、文字のユニット、`RackLevelLabel`、「各コピーに」。別の Opus のレビューの Important 4 件を直した（Minor 4 件は台帳 `.superpowers/sdd/2026-12-13-rack-f4a/progress.md`）。
- **F4b は実装済み（`6cacdb8..8e29b59`、計画 `docs/superpowers/plans/2026-12-13-rack-f4b.md`、`src/dxg6/dx6_rack_layers.cpp`・`rack_internal.h`、`dxg6_test` 4609 件 ALL PASS）。** Layers の読み書き（`(owner, lane)` で鎖を指す）、Pick Layer の値の式 `index_table(…)`・`weighted_random(…)` ⇔ 行、見本の 1 行、上書きの注記、`RackSetLayers`。候補のたどり方 `PickCandidates` を評価と共通にした。台帳 `.superpowers/sdd/2026-12-13-rack-f4b/progress.md`。別の Opus のレビューの Critical 1・Important 1 を直した（`aba8464`。Minor 5 件は台帳）。
- **F4c は実装済み（`e8947f4..d999b5e`、`src/dxg6/dx6_rack_selection.cpp`、`dxg6_test` 4812 件 ALL PASS）。** Selection は `selection` の欄の式の決まった形 ⇔ 行（ノードで組んだものも読む）、要約、名詞、共有（名前を付けた値の式）と Make Separate。08 の「ノードとの往復」を「コードとの往復」に書き直した（筆者の判断）。台帳 `.superpowers/sdd/2026-12-13-rack-f4c/progress.md`。別の Opus のレビューの Important 4 件を直した（`78f68b8`。09 の「Selection の塊の Frame」も外した。Minor 7 件は台帳）。
- **F4d は実装済み（`caf3943..3e1e75f`、`src/dxg6/dx6_rack_edit.cpp`、`dxg6_test` 5041 件 ALL PASS）。** Set Layer（値の式 ⇔ 行）、ユニットを足す・消す・ドラッグで動かす（入れ物の中へ・外へも）、レーンを足す・消す・複製、ここまでをグループにする、Make Local Copy、`RackGroupUses`。台帳 `.superpowers/sdd/2026-12-13-rack-f4d/progress.md`。別の Opus のレビューの Critical 1・Important 2 を直した（`35fdfa6`。Minor 3 件は台帳）。
- **F4e は実装済み（`18a1055..02fa58f`、`src/dxg6/dx6_rack_values.cpp`、`dxg6_test` 5128 件 ALL PASS）。** `RackValueOf`（定数・マクロ・式・Field・名前を付けた値・ベクトルの行・`#level`）、`RackFormulaShown(g, node, input, axis)`、`RackFormulaTyped`、`RackSetValueText`（行は `vec(…)` 全体の式に）。台帳 `.superpowers/sdd/2026-12-14-rack-f4e/progress.md`。別の Opus の全体レビューは利用枠（5 時間枠 94%）で途中まで。指摘（Important 3、Minor 4）は台帳の末尾。
- **F4e のレビューの指摘の直しは済み（12/14、`dxg6_test` 5153 件 ALL PASS）。** I1: 定数の欄は全部の桁を出す（`Num`。マクロと式の値は 6 桁のまま）。I2: `p.y` も名前を付けた値として「ƒ p.y」。I3 は試験で確かめると不具合ではなかった（コードは `vec(m2 * 2, 0, m3)` で読み直しても同じ。つながりの切れた Macro ノードは残す: 欄全体の式と同じ扱い、Ruling）。「未確認」だった、全体を線でつないだベクトルの行に数を打つと何も変わらず true を返す不具合も直した（断る）。Minor 2 件も直した。残りの Minor は台帳。
- **F4e の残りの範囲のレビュー（別の Opus、12/14）の Important 4 件も直した（`dxg6_test` 5172 件 ALL PASS）。** グループの中で引数を読む欄が 0 と出ていた、`tilt=20` が名前を付けた値にならない、マクロ名の置き換えが `@index`・`seed:`・文字列の中にも及ぶ、行に Float3 マクロや `vec(…)` を打てた。Minor 7 件は台帳（`ExprName` の同じ欠点は G で）。**これで F（F1〜F4）は全部済み。**
- **`time` の見せ方は決まった（12/14、D49）:** `time` を使う式はラックで今の時刻の値を出す（コードのまま）。08 の表を直した。`time` は組み込みのまま残す。
- **G は 3 つに分けた（Ruling、計画 `docs/superpowers/plans/2026-12-14-switch-g1.md` の冒頭）: G1 ビルドの切り替えとエディターのラック以外、G2 エディターのラック、G3 AE の試験・古い核を消す・G に回した核の項目。** 12/14 の試し: 差し替えるとコンパイルが通らないのは `dx2_editor_win.cpp` だけ（100 件超で打ち切り）。
- **G1 の Task 1・2 は済み（`dcc12ac`・`c78b1dc`、push 済み）。** AE のプラグインとエディターだけのアプリは新しい核でビルドできる（誤り・警告 0）。ラックの画面は仮の 1 行。
- **G1 Task 3 は済み（`34fbfa0..d18b870`）:** エディターの台本 9 本が新しい核で通る（`pwsh tests/editor/run_editor.ps1 -All` → EDITOR ALL PASS）。エディターは開くときに全体を見せる（FitAll）、ノード表示で欄の式を見せる（`PaintFieldFormula`、試験の命令 `expect-field`・`view-default`）。座標に頼る台本は古い並びを新しい核で作った試験用グラフ（`tests/editor/*_graph_script.txt` → `*_graph.txt`）で開く。外した確かめ（Set Block・pick の From・Set Rotation の度数の行）と G3 に回した項目は台帳の Ruling。
- **G1 Task 4 は済み（`71370e2`）:** AE（`run_dx2_graph.ps1 -Bpc 8`）で既定のグラフの項目（A の要素・画素、b_undo、エディターの開閉）と B は新しい核で通った。古い言語の台本の項目（C・D・F、Code の画面、マウスの点）は G3（台帳）。
- **G1 の全体レビューの直しは済み（12/14、`dxg6_test` 5195 件 ALL PASS、`run_editor.ps1 -All` EDITOR ALL PASS、`-Target v2` のビルドも通る）。** I1・I2: 式のある欄（とその行）はドラッグしない（`Scrubbable`）。Focus 4: 原因は複数行の欄に前後の改行が入ること（`"\na = 3"` で名前が読めなかった）。核の `SetFormula` で前後の空白を除く。I6: ラックでのダブルクリックはノードの画面に届かない（`nodeops_reroute_test` に足した。直す前は RED を確かめた）。I3: コピーしたノードは `g_clip`（窓ごとの `Win` の外。読んで確かめただけ、Ruling）。I5（Map などを開けない）は G2 へ（Ruling）。Minor 7 件は台帳。
- **G2 は 2 つに分けた（Ruling、計画 `docs/superpowers/plans/2026-12-14-switch-g2a.md` の冒頭）: G2a ノード表示で Map・Iterate・Merge を開く（G1 の I5）、G2b エディターのラック。**
- **G2a の 3 Task は済み（`e742fe7..90e3443`、`dxg6_test` 5218 件 ALL PASS、`run_editor.ps1 -All` 10 本 EDITOR ALL PASS）。** 核に `SetLaneResult`・`PasteNodes(…, owner, lane)`。エディターの `Frame::container`（グラフを写さない画面）、`ViewId()` で描く・選ぶ・線の脚・Frame を絞る、出口とレーンの枠、`ShowInNodes` は入れ物を開いて届く。台本 `container_test.txt`。09 に「出口」「レーンの枠」（筆者の判断）を足した → 利用者に伝える。台帳 `.superpowers/sdd/2026-12-14-switch-g2a/progress.md`。
- **G2a の全体レビュー（別の Opus）の Important 4 件は直した（`9a928ec`、`dxg6_test` 5228 件、EDITOR ALL PASS）。** 貼った Expression は本体に残る、メニューから足した Map・Iterate はレーン 1 本、Merge は ident の 2 レーンで始まる、入れ物ごと貼ったときの位置と選択、入れ物の中で Expression を足すと断る。Minor 5 件は台帳。
- **G2b の 3 Task は済み（計画 `docs/superpowers/plans/2026-12-14-switch-g2b.md`、`7008814..db2aedf`、EDITOR ALL PASS 12 本、`dxg6_test` ALL PASS、`-Target v2` も通る）。** エディターのラックは 08 の 1 枚のラック（入れ子、値の欄、ユニットの操作、ドラッグ、レーン、Selection・Layers・Pick Layer・Set Layer）。台本 `rack_test.txt`・`rack2_test.txt`（試験の命令 `expect-rack`・`point rack …`・`rack-select`・`rack-drag`・`rack-scroll`）。決めたこと（台帳 `.superpowers/sdd/2026-12-14-switch-g2b/progress.md`）: ▸ で開いたグループの中はラックでは読むだけ（✎ Edit でノード表示へ）、画面の言葉は英語、08 のグループの Seed の添え書き・掛け方の知らせは G3。
- **G2b の全体レビュー（別の Opus）の Important 5 件は直した（`49e7a4b`、EDITOR ALL PASS 12 本）。** 選択はノードの id で追う、ドラッグ中の X は効かない、レーン・Map・Iterate の鎖の一番上の「+」、開いたグループの本体の当たりは `G()` に届かない、ドラッグ中もホイールで送れる。Minor 10 件は台帳（うち核の 2 件: Map の最後のユニットを断る文、Selection の Intersect ＋ Invert が Subtract と同じ式になる）。
- **G3 は 2 つに分けた（Ruling）: G3a（計画 `docs/superpowers/plans/2026-12-14-switch-g3a.md`）AE の試験を新しい核で通して古い核を消す、G3b 核と画面の残り。台帳 `.superpowers/sdd/2026-12-14-switch-g3a/progress.md`。**
- **G3a の Task 1〜4 は済み、Task 5 は途中（`f7c016a..e8633d2`、push は Task 4 まで）。** AE の台本を新しい言語に（`tests/ae/check_scripts.ps1` が全部読めるかを確かめる）、`run_dx2_graph` は 8・32 bpc で PASS（comp D はエディターの試験台本 `dx2_graph_editor.txt`、新しい試験用の口 `DUPLIX2_EDITOR_TEST_SEED`）、`run_dx2_fast_match` は 8 場面とも v1 と画素まで同じ（核の不具合を直した: Set Layer の層が取り出されていなかった `UsedLayers`）、ほかの AE の試験の結果は dev-log 11 節（occ のディスクキャッシュを直した、macro3 は AE の警告で 7 回中 5 回止まる → G3b で追う）。**古い核 `src/dxg5`・`tests/dxg5` とビルドの `dxg5` を消した**（`e8633d2`。`tools/build.ps1` の変更は commit 前なら次の手で入れる）。dxg6・v2・editor のビルドと `dxg6_test` は通る。
- **G3a の Task 5 は済み（`b80cbef`、push 済み）:** 今の動きを `dxg5` で説明していたコメントと設計書（DupliX2.md・09）を `dxg6` に直した。`build.ps1 -Target all` 誤りなし、`dxg6_test` 5239 件 ALL PASS、EDITOR ALL PASS 12 本、`run_dx2_graph.ps1 -Bpc 8` PASS。残したもの（Ruling）: 新しい核の「from src/dxg5/…」、古い設計案 `複製プラグイン設計案_v5*.md`、未追跡の `spike/Macro3Probe`（macro3 の調べの下書き。ビルドしない）。
- **G3a の全体レビュー（別の Opus）の直しは済み（`eb76779`）。これで G3a は完了（G の切り替えも完了）。** I1: drag の試験のマクロの確かめが既定値と同じで落ちえなかった → `dx2_live.jsx` で Spacing を 140 にし、描画から届いた 140 を確かめる（エディター単体では 100 で落ちる RED を確かめた）。M1: 線を受け口から 14 px 離して離す（吸い付きの確かめを戻した）。M3: `check_dx2_graph.py` は台本の誤りで止まる。M2 は Ruling（台帳）。
- **見つけたこと（dev-log 6 節 12/14 21:30）:** AE の中のエディターに台本が Esc を送ると、AE が次に走らせる台本が「Execution halted」で止まる（11 回中 4 回。Tab に替えて止まった回なし: 9 回 PASS、結果の残らない 4 回）。comp D の台本は Tab にした。**利用者が本当に Esc を押したときも同じか**は見えないデスクトップでは確かめられない → 利用者に試してもらう（下）、G3b で原因（AE が Esc をどこで覚えるか）を調べる。
- **G3b は 3 つに分けた（Ruling、計画 `docs/superpowers/plans/2026-12-14-core-g3b1.md` の冒頭）: G3b1 核、G3b2 エディター、G3b3 AE の調べと速さ。Minor の選び方もそこ。**
- **G3b1 の 5 Task は済み（`0060cdd..3766289`、push 済み、`dxg6_test` 5323 件 ALL PASS、EDITOR ALL PASS）。** `tilt=20` の名前、map の中の Origin ノードは各コピーの位置（式の `origin` と同じ）、コードの `vec(m2, m2, 100)`・`vec(t, 0, 100)` は要素の線として読む（09 の 49 行目）、Map・Iterate の最後のユニットの断りの文、`GroupSeedReaders`（Seed の届く先）、`MapApplyChanged`（掛け方の変化）。08 と D50 に筆者の判断 2 つ（Intersect ＋ Invert は Subtract に読み直す、Seed が「効く」は乱数の値が変わること）。台帳 `.superpowers/sdd/2026-12-14-core-g3b1/progress.md`（Ruling 4 件）。
- **G3b1 の全体レビュー（別の Opus）の直しは済み（`cd64c78`、`dxg6_test` ALL PASS、EDITOR ALL PASS）。これで G3b1 は完了。** I1: `tilt=20` は `tilt = 20` の形で保存（コードが読み直せる）。I2: ラックの「ここまでをグループにする」は、その単位にだけつながる Macro ノードも入れる（引数のないグループ）。M3 を重要に上げて直した: 「この Seed はどこにも効きません」は `GroupSeedChangesDraw`（Seed を 2 通りにして評価し、描く絵を比べる）で決める（08・D50 を書き直した）。Minor 3 件は台帳（**M2 は G3b2 で必ず扱う:** `MapApplyChanged` は描く本体の map だけを見る。開いたグループの本体の map にも呼ぶ）。
- **G3b2 の 6 Task は済み（`48a5ddf..68a65c2`、push 済み、`dxg6_test` ALL PASS、EDITOR ALL PASS 19 本、AE `run_dx2_graph -Bpc 8` PASS）。** ラックの Seed の添え書き（`+ call's Seed N`・`This Seed has no effect`）、Map の掛け方が変わったときの状態の行の知らせ（グループの本体の中の map も）、Add ▸ Geometry ▸ Read（16 項目、Attribute の名前の行で名前を直せる）、Rotation の欄の度数の行（Affine）、Flatten の levels の行、Minor（レーンの線のないノードが Code/Apply で消えない、ホイールの細かい量、変わらないラックの操作は保存しない）。台帳 `.superpowers/sdd/2026-12-15-editor-g3b2/progress.md`（Ruling 10 件）。
- **G3b2 の全体レビュー（別の Opus）の直しは済み（`c0ff910`・`a807f40`、push 済み、`dxg6_test` ALL PASS、EDITOR ALL PASS）。これで G3b2 は完了。** 直したもの: Code/Apply で線のない入れ物が増えていく（C1）、レーンの線のないユニットの値の式が書かれない（I1）、2 か所で使う Math ノードの名前が空になりコードが読めない（前からの不具合 P1）、空の Named Attribute で `@` だけが出る・読めない名前を通す（I3）、Seed の判定の鍵と負荷（I4）。I2（Y が 90° を越えると行の 3 つの角度が別の組に変わる）は Ruling で残した（利用者に伝える）。Minor 6 件は台帳。
- **G3b3 の計画を書いた（`docs/superpowers/plans/2026-12-15-ae-g3b3.md`、4 Task）。Task 1・2 は済み（`e7b937f`・`de55ee3`、push 済み）:** エディターは AE の時刻の針の時刻で評価する（D49・D50）。Esc の件は原因が確定（AE はメインループで見た Esc を次の台本の中断の合図にする。本物のキーでも起きうる）、エディターの Esc を AE のループの前で受けるフックで直した（8 回とも PASS）。Task 3 も済み（`b99377d`: macro3 の警告の主な引き金は 2D レイヤーの Effect Controls に出た 3D の点の行（Point Macros）。核が読むまでいつも隠す。残り 1 割強は未確定）。Task 4 も済み（`45a47f6`: 利用者の場面を新しい核で測れるようにした。カメラ 2000 枚は v1 と並んだ（v2 72.7 / v1 74.9 ms）。利用者の場面は 1 フレームの書き出しは v2 が速いが、2025 枚の描画（v2 172 / v1 79 ms）と PreRender 1 回（AE の Arbitrary Data の取り出しが大半）が重い → 次の速さの手として利用者に伝える）。G3b3 の全体レビューの直しも済み（`eb66760`）: マクロの値も時刻の針の時刻で読む（I1）、time を読まないグラフは時刻が動いても描き直さない（I2）、レイヤーの開始をずらした AE の試験（I3: 0.5 秒・Spacing 125）、利用者の場面の書き込みの確かめ（I4）。**これで G（G1〜G3）は完了。**
- **Seed の仕様を変える案（12/15）は、利用者が練り直すため取り下げ。** 調べで分かった「Seed の決め方を変えるときに確かめる点」は `docs/design/2026-12-15-seed-change-considerations.md`（次に案が来たら、先にこれと突き合わせる）。設計書とコードは変えていない。**前からある食い違いを 1 つ見つけた（直す候補）:** map の中で読む `@id` がコピーごとに同じで、格子の各コピーの中の乱数が同じ並びになる（02 の 121・247 行と違う）。
- **利用者は (a) 速さを選んだ（12/15）。計画 `docs/superpowers/plans/2026-12-15-speed-prerender.md` の Task 1・2 は済み（`922c9cc`・`8158801`、push 済み）:** Revision をグラフの番号にし、PreRender は番号で覚えたグラフを使う（Arbitrary Data を取り出さない。`revhit` 100%）、使うマクロの数え方とコピーの並びを使い回す。PreRender 1 回: 1.3〜1.5 ms → 段の合計 約 0.36 ms（v1 0.13〜0.38 ms）。AE の試験 5 本に番号の照らし合わせ（`DUPLIX2_VERIFY_REVISION`）。ついでに「Count の欄のクリックで編集の箱が開かない」の原因が確定（試験のクリックが窓を前面にしなかった）し、試験を直した。全体レビューの直しも済み（重要 2 件: 番号の書き込みが失敗したら覚えたグラフを忘れる、照らし合わせで覚えていない時の食い違いも数える）。負荷の低い時の計測（dev-log 11 節）: PreRender 1 回 v2 0.47〜0.52 ms（直す前 1.3〜1.5、v1 0.17〜0.22）、書き出し 1 フレーム 2025 枚 v2 163〜415 ms・v1 809〜861 ms。利用者に伝えた。**(c)(d) を進めた（12/15）:** (d) map の中の `@id` を直した（`e5ce060`: いちばん外からの経路。乱数もコピーごとに分かれる）。(c) 「編集の箱が開かない」は原因確定・直した（試験のクリック）。macro3 の警告は、12/15 04:00 の「Point Macros が引き金」が誤りと分かり、Point Macros を隠す直しを戻した。AE 自身の処理（メニューの更新が回転の型のストリームを読む）で、2D レイヤーで出やすいが原因は未確定（dev-log 6 節 12/15 12:00）。**次の 1 手: 利用者の回答待ち（macro3 をさらに追うか: AE の内部をフックしてストリームの名前を調べる / DupliX なしで出るか確かめる）。**
- （前の選択肢の一覧） 次に進む先の候補: (a) 速さの次の手（利用者の場面の 2025 枚の描画 v2 172 / v1 79 ms、PreRender 1 回 1.3 ms の大半は AE の Arbitrary Data の取り出し: 取り出しを省くにはエフェクトの複製でも取り違えない印の設計が要る）、(b) 計画 E で後に回した機能（Sort・Noise・Morph・Emitter・Stagger・Path・Color 型など。記憶 `next-version-gated`: 確認の後）、(c) 残っている未確定のトラブル（Count の欄のクリックで編集の箱が開かない 2 回、macro3 の残り 1 割強）、(d) map の中の `@id` の食い違い（上）。（台帳 `.superpowers/sdd/2026-12-15-ae-g3b3/progress.md`）。
- **後回しの機能を利用者と詰めている（12/16）:** LFO・ENV は Macro 案を説明したときの比喩で、機能の要望ではなかった → 全文書から消した（比喩の記録だけ残す）。Emitter は「今の核の式（`t_i`・`time`・`@visible`）で作れる部分がある。残るのは出た時点の値で軌跡を固定する仕組み（03 の Motion）」と伝えた。利用者の回答待ち。**Path も詰めている:** 助言者の「パスという概念」（一列も円形もパス、Wave・Noise で曲げる）に広げる。他のソフトの調べは `docs/design/2026-12-16-path-research.md`（4 節が決めることの案）。設計書はまだ変えていない。
- **利用枠:** 12/15 の 5 時間枠 94% で止めた（リセット 02:10）。
- **G3b に入れるもの:** エディターの Esc の後に AE の台本が止まる件の原因（上）、下の「G3 の範囲」のうち AE の試験以外、macro3 の警告の調べ（dev-log 6 節の 12/14 19:00 の行）、速さ（dev-log 11 節: カメラを動かして 2000 枚の描画 v1 約 73 ms・v2 約 106 ms）、`run_dx2_user_perf` のための新しい核での場面。
- G3 の範囲（元のメモ）: AE の試験（`run_dx2_graph.ps1 -Bpc 8`・`run_dx2_fast_match.ps1`）を新しい言語の台本で通す、古い核（`src/dxg5`・`tests/dxg5`・ビルドの `dxg5`）を消す、G1 の台帳で G3 に回した項目（`.superpowers/sdd/2026-12-14-switch-g1/progress.md`: Add メニューの Read の置き場所、Affine の Rotation の度数の行、古い台本の C・D・F など）、F の台帳で G に回した核の項目（`ExprName` の `tilt=20`、09 の「vec(…) の各要素の線」の読み取り、式の `origin` と Origin ノードの食い違い、F3c の M1）、08 のグループの Seed の添え書き・「この Seed はどこにも効きません」・掛け方が変わったときの知らせ（G2b の Ruling）、G2a・G2b の Minor から選ぶもの。 G2b で扱うこと（助言で決めた）: ユニットを (owner, lane, unit) で指す、左の一覧なし、`LayersRow::group`、Map の `#level` と `RackLevelLabel`、「各コピーに」の見出し、Iterate の回数、レーンの複製、ここまでをグループにする、Make Separate、「ほかに N か所で使用中」、▸ で開いた利用者のグループを直せるか（Ruling）、08 のグループの Seed の添え書きと掛け方が変わったときの知らせ（核にまだない: 核の関数と試験から）、`rack_test.txt`・`rack2_test.txt` の書き直しと `-All`。古いラックの描画は `git show f20c732:src/v2/dx2_editor_win.cpp` の 909〜1463 行・3305〜3848 行。Random の Seed は 0 から（D47、古いコードの `max(1, i)` は写さない）。
- G1 の後は、AE のプラグインのラックは G2b まで空で、古い核で保存した aep のグラフは読めない（何も描かない。D18）。
- 計画のファイル名の日付 `2026-12-12-…`（F3a・F3b）は書き間違い（実際は 12/11）。名前はそのままにする。
- F1 で残した気づき（台帳）: 新しい核の読み取りは `vec(i1, m2, 1)` を要素の線にしない（設計書 09 の決まりがまだない）。入れ物の中への貼り付けは F3。古い台本（`tests/editor/*.txt`）は key で書いてあり G で書き直す。 利用者の回答（12/11 夜）: 目安 10 ms に届かないまま F に進んでよい。数の報告は済み。
- **F の調べ（12/11 深夜）:** エディター（`src/v2/dx2_editor*.cpp`）と AE 側（`dx2_arb`・`dx2_render`）は、`edit.h`・`rack2.h`・`viewparts.h` のほぼ全部の関数を使う（使わないのは `AddPickLayer`・`CarryViewParts`・`CirclePreset`・`FrameAt`・`FreeMacro`・`InputLink`・`LinkMacro`・`MacroNodeBits`・`MainInput`・`MainOutput`・`MergeAddInput`・`MergeRemoveInput`・`NewViewId`・`PlaceMacroNode`・`RackFormulaShown`・`RackFormulaTyped`・`RenameMacro`・`SegmentHitsBox`・`SegmentsCross`・`SetMacroRange(K)`・`SetRotationParts`・`WireAllExprMacros`・`WireCurve`・`WireExprMacros`・`WriteLayers`。ただし中で使われているものもある）。古い核は `key`・`salt`・Set Block の `body`・`from`・`space` に頼る。新しい核は id と `owner`/`lane`、入力の `expr`。写すだけでは済まない。
  - 分け方（Ruling）: **F1** 編集の操作（`edit.h` の基本・プリセット・`RunScript`）、**F2** Frame・Reroute・線の操作（`viewparts.h`・`dx5_nodeops.cpp`）、**F3** グループと中を開く編集（`dx5_edit_groups.cpp`、Map・Iterate・Merge を開く。**必ず扱う:** F1 の I4 の直しで Expression はいつも本体に置かれるので、map の中の入力につないだ Expression の線は画面をまたぐ線になり、F2 の決まりではどの画面にも描かれず、切れない。中を開いた画面での外からの線の見せ方と切り方を決める）、**F4** ラックのモデル（`rack2.h`、設計書 08）。どれも計画を別に書く。
  - **F1 で核も変わる:** 新しい核の Expression ノードは入口を持たず、式の名前を直接読む（`dx6_field.cpp` の `EvalExpr` の Name）。設計書 05 の「知らない名前とマクロは入口のソケット、確定で Macro ノードをつなぐ」と、書き出しで入口のノードを式の名前に畳む決まりは、まだない。
- 利用枠の見張り: 5 時間枠では止めない（利用者 12/23。アカウント全体の設定を外した）。
- **この後の計画（計画 E の冒頭の分け方）:**
  - **F:** 核の中の編集のモデル（`edit.h`・`rack2.h`・`viewparts.h`・プリセット）を新しい核 `src/dxg6` の上に作り直す。画面（UI）なしの試験で確かめる。設計書 07〜09 を読む範囲。
  - **G:** AE（render・arb）とエディターの描画を新しい核に一度に切り替え（`#include "dxg5/…"` を `dxg6/…` に）、AE の試験を回して、古い核 `src/dxg5` を消す。
  - その後: E に入れなかった機能（Sort・Noise・Morph・Emitter・Stagger・Path・Color 型など。計画 E の Global Constraints の「E に入れないもの」）。次の版の要望は利用者の確認の後（記憶 `next-version-gated`）。
- 気を付けること: 遅い道（`g_slowPathsOnly`）の回転は今も ToQuat・ToRot を通る。速い道とは下の桁が違う（golden の `Close`）。Bash の `$TEMP` と PowerShell の `$env:TEMP` は別の場所。計測は他のアプリの負荷で 2 倍以上揺れる。比べるときは前の版を別の作業ツリーでビルドして交互に走らせる（`test_speed` の閾値は 150 ms）。
- 実行の仕方: Native（executing-plans、Claude が実装）。サブエージェントは最後の全体レビュー（別の Opus）だけ。台帳のフォルダーは消さない。

### 利用者に伝えること・試してもらうこと

- **G3b1 の後（12/14 夜に伝えた）:** 08・D50 の筆者の判断 2 つ（Intersect ＋ Invert は読み直すと Subtract、「この Seed はどこにも効きません」は Seed を変えても絵が変わらないとき）は 12/15 に承諾（印は残す。判定は今のフレームで 1 回、も承諾）。map の中の Origin ノードが各コピーの位置になった。コードの `vec(m2, m2, 100)` は X・Y の線として読む。
- **G3a の後（12/14 夜に伝えた）:** 古い核を消した（AE の試験は新しい核で通る）。試してほしいこと: AE の中でエディターを開いて Esc を押し、そのあと AE のスクリプト（ファイル → スクリプト、または拡張パネルの操作）を走らせると「Execution halted」で止まるか（回答待ち）。

- **G2 の後（12/14 に伝えた）:** ラックが AE の中で使えるようになった（試してもらう）。ノード表示で Map・Iterate・Merge を Tab で開ける。09 に「出口」「レーンの枠」を筆者の判断として足した（承諾の回答待ち）。▸ で開いたグループの中はラックでは読むだけ（✎ Edit でノード表示へ）。
- **G1 のビルドの後（12/14 に伝えた）:** `dev_plugins\DupliX2.aex` が新しい核になり、ラックは G2 まで空、古い核で保存した aep のグラフは読めない（開いてエディターで直すと既定のグラフで上書きされる）。下の試用（G・Shift+A など）は今の版か G2 の後に。

- **グループの Seed（F3a、12/12）:** Seed の引数を持つグループ（`g = (seed: 0) => …`）は、Seed を中の乱数に混ぜる。そのため、既定でない Seed で呼んでいるグループは「グループを解く」ができない（解くと乱数の絵が変わるため断る）。同じ理由で、Seed を持つグループを開いた中で Ctrl+G や「自分用にコピー」をして書き戻すことも断る。Seed のないグループと、既定の Seed のままの呼び出しは、解いても Ctrl+G しても絵は変わらない（試験で確かめた）。

- Rotate の高速化で、回転した値を「ちょうど 0 か」のような境で比べる式（例: `@visible = @x > 0`）では、前と違う結果になることがある（下の桁の差のため）。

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

- **設計書:** `docs/design/DupliX2.md` と `docs/design/DupliX2/01〜09`・`decisions.md`（D1〜D49）。
- **計画:** `docs/superpowers/plans/2026-12-10-core-e.md`（新しい核。F・G の分け方は冒頭）、`2026-12-11-speed.md`（速さ）。
- **台帳:** `.superpowers/sdd/2026-12-10-core-e/`（E と直し、`final-review.md`）、`.superpowers/sdd/2026-12-11-speed/`（E2、`final-review.md`）。
- **試験:** `tools/build.ps1 -Target dxg6` → `build/dxg6/dxg6_test.exe`（`only <名前の一部>` で絞れる）。AE の試験は `docs/ae-test-harness.md`（G から）。
- **トラブルの記録:** `docs/experiments/2026-11-30-dev-log.md`。
- **過去の引き継ぎの節:** `docs/handoff-history.md`。
