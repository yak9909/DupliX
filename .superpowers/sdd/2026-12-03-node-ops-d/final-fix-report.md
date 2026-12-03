# 計画 D 全体レビューの最終修正

実装修正は `073cdfeb33bc159a10e0dd87cbad988eda4e8a8f`。ブランチは `feat/mvp`。

## 8 項目の変更と確認

| 項目 | 変更したファイルと内容 | 確認 |
| --- | --- | --- |
| 1. Each 内の配線と切り取り | `src/dxg5/dx5_edit.cpp` の `Feeds` がノード ID と出力番号の組で上流をたどる。Each の `inner` は `geometry` だけに依存する。通常出力からは `body` とゾーン内のノードもたどる。 | `tests/dxg5/test_nodeops.cpp` でゾーン内への挿入、`inner` → 内部 → 内部 → `body` の接続、`geometry` への循環の拒否、中間ノード削除後の再接続を確認。`tests/editor/nodeops_each_test.txt` で G による挿入と Ctrl+X による再接続を確認。 |
| 2. Reroute から Vector への配線 | `src/dxg5/dx5_nodeops.cpp` の `ConnectVia` が `ConnectSpread` を使い、3 本の成分線に同じ `via` を付ける。`src/v2/dx2_editor_win.cpp` の `UpdateWireSnap` は Reroute からのドラッグにも同じアダプターを表示する。 | `tests/dxg5/test_nodeops.cpp` の `connect_via_reroute_spreads_to_vector_rows` で 3 成分すべての接続元、出力番号、`via` を確認。`tests/editor/nodeops_reroute_test.txt` でアダプターの表示と 3 成分の `via` を確認。 |
| 3. Shift+Alt+RMB メニュー | `src/dxg5/dx5_nodeops.cpp` の `CanConnect` がグラフのコピーに対して `ConnectSpread` を試す。 | `tests/dxg5/test_nodeops.cpp` の `can_connect_probes_vector_spread` で Bool から Vector への配線を候補にできることと、判定だけではグラフが変わらないことを確認。`tests/editor/nodeops_test.txt` のメニュー試験も通過。 |
| 4. ラック編集後に残る Reroute | `src/v2/dx2_editor_win.cpp` の `Save` で、現在のグラフを保存する前に `TidyViewParts` を 1 回呼ぶ。 | `tests/editor/rack_test.txt` のラック編集と、Reroute を含む既存のエディター台本が通過。ラック操作でだけ生じる孤立点を直接確かめる台本は追加していない。 |
| 5. Lazy Connect 規則 4 | `src/dxg5/dx5_nodeops.cpp` の `LazyConnect` が、同じノードの同じ出力につながっている入力を飛ばす。 | `tests/dxg5/test_nodeops.cpp` の `lazy_rule4_skips_existing_source` で次の候補をつなぎ、全候補が接続済みなら失敗を返してグラフが変わらないことを確認。 |
| 6. 入口・出口だけを Ctrl+X | `src/v2/dx2_editor_win.cpp` の `DeletePickedKeepingLinks` が、コピー結果が空の場合はクリップボードを保持する。 | `tests/editor/nodeops_test.txt` で式の Return だけを切り取ったあとに、直前にコピーしたノードを貼り付けられることを確認。 |
| 7. Ungroup 後の成分線 | `src/dxg5/dx5_edit_groups.cpp` の `UngroupNode` が `part[0..2]` にも配線元の変換を適用する。グループのパラメーターから来る成分は、元の配線または対応する成分の定数を引き継ぐ。 | `tests/dxg5/test_edit5.cpp` の `ungroup_remaps_vector_parts` で、3 本の成分線が展開後のノード ID を指し、出力番号を保つことを確認。 |
| 8. 既存試験の強化 | `tests/dxg5/test_nodeops.cpp` の切断の軌跡を共有の脚だけに通し、Frame を親、子の順に並べた。`tests/dxg5/test_edit.cpp` で Field の拒否理由を `(through …)` まで比較し、別の Macro が近いという試験の前提を距離で確認する。 | `cut_before_reroute_cuts_all`、`add_reroute_inside_frame`、`field_through_combine_refused`、`field_through_spread_refused`、`expr_macro_keeps_shared_rule` が通過。 |

## RED

実装の変更前に、以下のコマンドで回帰試験の失敗を確認した。

```powershell
pwsh -NoProfile -File tools/build.ps1 -Target dxg5
& 'build/dxg5/dxg5_test.exe'
pwsh -NoProfile -File tests/editor/run_editor.ps1 -Script tests/editor/nodeops_each_test.txt -Graph tests/editor/nodeops_each_graph.txt
pwsh -NoProfile -File tests/editor/run_editor.ps1 -Script tests/editor/nodeops_test.txt
```

- 項目 1。核試験は `FAIL insert_on_each_inner_wire`、`FAIL connect_each_body_checks_output_dependencies`、`FAIL dissolve_middle_of_each_body`。Each の台本は `expect-link scale geometry from probe` と `expect-link probe geometry from each` が失敗し、`17 checks, 2 failed`。挿入後の配線が作られず、中間ノードの削除でも後続の入力がつなぎ直されなかった。
- 項目 2。核試験は `FAIL connect_via_reroute_spreads_to_vector_rows`。丸ごとの線ができ、3 成分の配線が期待と異なった。
- 項目 5。核試験は `FAIL lazy_rule4_skips_existing_source`。すでにつながっている入力で成功を返したため、次の候補は更新されなかった。
- 項目 6。nodeops の台本は `expect-count 8 (it is 7)`、`145 checks, 1 failed`。Return の Ctrl+X 後、貼り付けでノードが増えなかった。
- 項目 7。核試験は `FAIL ungroup_remaps_vector_parts`。3 本の成分線で、展開後の ID を参照するという期待が外れた。
- 核試験の RED は計 `4274 checks, 17 failed`。項目 3・4 の個別の RED ログは採取していない。項目 8 は既存試験の検査条件を強化した。

## GREEN

再開後に 3 ターゲットの Release/x64 のビルド成果物を MSBuild の `Clean` で消去し、下のコマンドでビルドと試験をやり直した。After Effects は起動していない。

```powershell
pwsh -NoProfile -File tools/build.ps1 -Target dxg5
pwsh -NoProfile -File tools/build.ps1 -Target editor
pwsh -NoProfile -File tools/build.ps1 -Target v2
& 'build/dxg5/dxg5_test.exe'
```

3 ターゲットともビルド成功。変更範囲外の `dx5_parse.cpp`、`dx5_print.cpp`、`dx5_rack.cpp`、`merge_plan.cpp` でコンパイラー警告が出た。核試験は **4,279 checks, 0 failed**、`ALL PASS`。

エディター台本は `pwsh -NoProfile -File tests/editor/run_editor.ps1 -Script tests/editor/<台本>` で実行した。`-Graph` に指定したファイルも表に示す。

| 台本 | `-Graph` | 成功 | 失敗 | 結果 |
| --- | --- | ---: | ---: | --- |
| `keys_test.txt` | ― | 45 | 0 | `EDITOR PASS` |
| `editor_test.txt` | ― | 71 | 0 | `EDITOR PASS` |
| `rack_test.txt` | ― | 46 | 0 | `EDITOR PASS` |
| `old_graph_test.txt` | `tests/editor/old_graph.txt` | 11 | 0 | `EDITOR PASS` |
| `vec_test.txt` | `tests/editor/vec_graph.txt` | 80 | 0 | `EDITOR PASS` |
| `shot_test.txt` | ― | 9 | 0 | `EDITOR PASS` |
| `nodeops_test.txt` | ― | 145 | 0 | `EDITOR PASS` |
| `nodeops_reroute_test.txt` | `tests/editor/nodeops_reroute_graph.txt` | 61 | 0 | `EDITOR PASS` |
| `nodeops_each_test.txt` | `tests/editor/nodeops_each_graph.txt` | 17 | 0 | `EDITOR PASS` |

## 差分の確認と気になる点

- 通常の出力と `inner` を区別してループを調べること、Reroute の成分線すべてに `via` を入れてから整理すること、保存時の整理と Ctrl+X の変更がそれぞれの入口で行われることを差分で確認した。
- `src/v2/dx2_editor_win.cpp` は既存の CRLF を保持した。差分チェックには `core.whitespace=cr-at-eol` を指定した。
- ラックで孤立点が残る操作と、グループのパラメーターから成分へ入る配線は、専用の回帰試験を追加していない。
- 今回の範囲外の項目は brief の記載どおり。式の出力順を変えた場合の Reroute、Group／Ungroup 時の Frame と Reroute、AE 上の Alt キー操作は今回の修正と試験の対象外。
