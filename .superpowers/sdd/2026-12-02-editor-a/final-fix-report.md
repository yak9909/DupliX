# 計画 A の最終レビュー修正

## 修正内容

- Grid と Circle のプリセットが共用する配置表で、Expression（`s.scale`）と M3 を y=290 に揃えた。Grid と Expression の間に 24 px の間隔ができ、Spacing Z と Element を操作できる。AE 回帰の comp D では、テスト用 Circle を y=330 から y=360 に移し、タイトル、出力、Count のクリック座標とドラッグ経路を調整した。
- Expression のコピー時に、選択範囲外の Macro ノードから来る線を切る場合は、対応するマクロ名の入力をコピーから外すようにした。貼り付けでグラフを読み込むと、式の名前から Macro ノードと接続を作り直す。通常の入力を切った場合は、従来どおり接続のない値に戻る。
- 演算子の行に `Op` と表示するようにした。v1 の Copy Scale を移行するときの名前の照合を `std::strcmp` に変更した。

## 試験

コマンドはリポジトリのルートで実行した。ログは `build/test/editor/shots/final-fix-*.log` に保存した。

### 回帰試験の RED と GREEN

`tests/dxg5/test_edit.cpp` に `paste_expression_restores_macro` を追加した。既定の `m3 / 100` の Expression だけをコピーして貼り付け、新しい Macro ノードに接続したことと、M3 が 50 のときにスケールが 0.5 になることを検査する。

| 段階 | コマンド | 出力 |
| --- | --- | --- |
| RED | `pwsh tools/build.ps1 -Target dxg5`、`build\dxg5\dxg5_test.exe` | ビルド成功。貼り付け先に Macro ノードが生成されず、`ids.size() == 2` で失敗。 `3671 checks, 1 failed`、終了コード 1 |
| GREEN | `pwsh tools/build.ps1 -Target dxg5`、`build\dxg5\dxg5_test.exe` | `ok   paste_expression_restores_macro`、`3677 checks, 0 failed`、`ALL PASS` |

### ビルドとエディターの回帰試験

| コマンド | 出力の要約 |
| --- | --- |
| `pwsh tools/build.ps1 -Target dxg5` | `build/dxg5/dxg5_test.exe` を生成 |
| `pwsh tools/build.ps1 -Target editor` | `build/editor/DupliX2Editor.exe` を生成 |
| `pwsh tools/build.ps1 -Target v2` | `dev_plugins/DupliX2.aex` を生成 |
| `pwsh tests/editor/run_editor.ps1 -Script tests/editor/keys_test.txt` | `EDITOR PASS`、45 チェック |
| `pwsh tests/editor/run_editor.ps1 -Script tests/editor/editor_test.txt` | `EDITOR PASS`、42 チェック |
| `pwsh tests/editor/run_editor.ps1 -Script tests/editor/rack_test.txt` | `EDITOR PASS`、37 チェック |
| `pwsh tests/editor/run_editor.ps1 -Script tests/editor/old_graph_test.txt -Graph tests/editor/old_graph.txt` | `EDITOR PASS`、11 チェック |
| `pwsh tests/editor/run_editor.ps1 -Script tests/editor/vec_test.txt -Graph tests/editor/vec_graph.txt` | `EDITOR PASS`、31 チェック |
| `pwsh tests/editor/run_editor.ps1 -Script tests/editor/shot_test.txt` | `EDITOR PASS`、4 チェック |
| `pwsh tests/editor/run_editor.ps1 -Script build/test/editor/shots/final-fix-shot.txt` | `EDITOR PASS`、2 チェック。既定の Nodes を `final_nodes.png` に撮影 |
| `pwsh tests/editor/run_editor.ps1 -Script build/test/editor/shots/final-fix-vec-shot.txt -Graph tests/editor/vec_graph.txt` | `EDITOR PASS`、2 チェック。演算子の表示を撮影 |

上のコマンドはすべて終了コード 0。3 ターゲットのビルドログに C4130 は出なかった。

### 撮影

`size 1200 800`、`fit` で撮影した。既定のグラフは修正前後の PNG を開いて比較し、Spacing Z の値と Element のソケットが見えることを確認した。vec の修正後画像では Math と Vector Math の両方が `Op` と表示されている。

| 内容 | 修正前 | 修正後 |
| --- | --- | --- |
| 既定のグラフ | `build/test/editor/shots/final_nodes_before_fix.png` | `build/test/editor/shots/final_nodes.png` |
| 演算子の表示 | `build/test/editor/shots/final_vec_nodes.png` | `build/test/editor/shots/final_vec_nodes_after_fix.png` |

## 変更ファイル

- `src/dxg5/dx5_edit.cpp`
- `src/dxg5/dx5_graph.cpp`
- `src/v2/dx2_editor_win.cpp`
- `tests/dxg5/test_edit.cpp`
- `tests/ae/dx2_graph_script.txt`
- `tests/ae/run_dx2_graph.ps1`
- `.superpowers/sdd/2026-12-02-editor-a/final-fix-report.md`

## 未確認事項

- AE 上でのクリックと描画は未確認。統括が `pwsh tests/ae/run_dx2_graph.ps1 -Bpc 8` を実行する。
- 保存済みのグラフは保存時の座標で開くため、修正前の配置で保存していた場合は重なりが残る。
