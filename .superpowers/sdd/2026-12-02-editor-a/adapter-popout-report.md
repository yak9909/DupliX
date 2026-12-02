# XYZ アダプターのポップアウト

## 実装

- ノード表示で Float・Int・Bool の線が3成分入力の名前ソケットにスナップすると、その入力のアダプターが開く。開いた後は、アダプターの本体・斜めの上部・名前ソケットからの距離でスナップを維持する。
- 上部または名前ソケットへのドロップは3成分に接続する。成分ソケットへのドロップはその成分だけに接続する。要素の線が残っている間はアダプターを表示する。
- 丸ごとの線は入力の名前ソケットに接続する。ノードの既存の要素への値欄ドロップと、2D 入力の既存の配線操作を維持した。
- 候補の比較を終えてから表示を更新する。最初の回帰試験では、隣の Count が候補になった時点で行が展開され、カーソルの下にあった Spacing が移動していた。表示の更新を遅らせ、比較に使うソケット位置を固定した。

## 変更したファイル

| ファイル | 変更内容 |
| --- | --- |
| `src/dxg5/dx5_edit.cpp` | 既存の型判定とベクトル行の判定をエディターから再利用できるようにした。 |
| `src/dxg5/edit.h` | 判定関数の宣言を追加した。 |
| `src/v2/dx2_editor_win.cpp` | スナップ、当たり判定、ドロップ、描画と台本の命令を追加した。 |
| `tests/editor/vec_test.txt` | 表示と配線の試験、撮影を追加した。 |
| `.superpowers/sdd/2026-12-02-editor-a/adapter-popout-report.md` | この報告書を追加した。 |

## 更新した試験

- `vec_test.txt` の既存アダプターを float3 に置き換える手順で、名前ソケットへのドロップと丸ごとの線を確認するようにした。
- 未配線の Spacing では、値欄へのドロップを、名前ソケットで表示させてから斜めの上部へ落とす手順に置き換えた。隣の Count に丸ごとの線がある状態で実行するため、候補の比較中に行が移動する不具合も検出する。
- 既存の丸ごとの Count の線を Y だけに置き換えること、最後の成分線を外すと閉じること、名前ソケットでは3成分につながることを確認した。離れると閉じることと、float3 および Scale では一時表示が出ないことも確認した。
- `expect-popout KEY INPUT yes|no` でドラッグ中の一時表示を読む。`point KEY adapter-top INPUT` で斜めの上部を指し、`expect-part KEY INPUT AXIS none` で線がない成分を確認する。撮影には既存の `shot` を使った。

## RED

実装前に、既存のエディタービルドで次の台本を実行した。

```powershell
pwsh tests/editor/run_editor.ps1 -Script tests/editor/vec_test.txt -Graph tests/editor/vec_graph.txt
```

```text
unknown step: expect-popout g2 spacing yes
no such point: point g2 adapter-top spacing
editor test: 56 checks, 20 failed
EDITOR TEST FAIL
```

新しい命令に加え、丸ごとの Count の線を Y だけに置き換える検査も失敗した。出力は `build/popout_red.log` に保存した。

## GREEN

`pwsh -NoProfile -File build/popout_verify.ps1` を実行した。同スクリプトは `pwsh -NoProfile -File tools/build.ps1 -Target <対象>` で3対象をビルドし、`build/dxg5/dxg5_test.exe` と下記のエディター台本を実行する。After Effects は起動していない。

```text
build editor exit 0
build dxg5 exit 0
build v2 exit 0
dxg5_test exit 0
3677 checks, 0 failed
ALL PASS
```

エディター台本は `pwsh -NoProfile -File tests/editor/run_editor.ps1 -Script tests/editor/<台本>` で実行した。

| 台本 | 追加引数 | 結果 |
| --- | --- | --- |
| `vec_test.txt` | `-Graph tests/editor/vec_graph.txt` | 55件 PASS |
| `keys_test.txt` |  | 45件 PASS |
| `editor_test.txt` |  | 65件 PASS |
| `rack_test.txt` |  | 46件 PASS |
| `old_graph_test.txt` | `-Graph tests/editor/old_graph.txt` | 11件 PASS |
| `shot_test.txt` |  | 4件 PASS |

各台本の出力は `build/popout_green_<台本名の接頭辞>.log` に保存した。エディター台本は計226件、失敗0件。RED では座標を取れなかった `point` 自体が失敗1件として数えられるため、GREEN の件数は1件少ない。

## 撮影と目視確認

- `build/test/editor/shots/popout_before.png`（変更前。撮影専用の一時台本 `build/popout_before.txt` を手動で実行して取得）
- `build/test/editor/shots/popout_drag.png`（Spacing の斜めの上部へドラッグ中）
- `build/test/editor/shots/popout_connected.png`（ドロップ後）

ドラッグ中は斜めの上部が明るく、下に3つの成分ソケットが見える。ドロップ後は同じ形に3本の線が残ることを確認した。斜めの上部と強調色は後工程で調整する前提の仮仕上げ。

## 236bbbc のレビュー対応

- ポップアウトを保持している間も、現在の行配置で接続可能なソケットを探す。ポップアウト全体までの距離より近い候補を優先する。ドロップ時にポインターが動いていなければ、行の開閉でソケットが移動しても直前に表示した接続先を使う。
- 未配線の3成分入力では、値欄へのスカラーのドロップで3成分すべてにつなぐ動作を戻した。
- `XyzAdapter` に3成分アダプターの条件をまとめ、`PaintVecRows` の強調判定を1回にした。`SupportsVectorRows` と `IsScalarOutput` の宣言に説明を追加した。
- `vec_test.txt` で、Spacing の上にある Count と、下に配置した Math の A へのドロップを検査した。Grid の Element はジオメトリ用のため、下側の検査ではその高さにスカラーを受け付ける Math の A を配置した。未配線の Position の値欄へのドロップと、同じノードの Position を閉じたときに移動する Rotation へのドロップも検査した。

### RED

```powershell
pwsh tests/editor/run_editor.ps1 -Script tests/editor/vec_test.txt -Graph tests/editor/vec_graph.txt
```

```text
editor test FAIL line 179: expect-popout g2 spacing no (it is yes)
editor test FAIL line 212: expect-popout g2 spacing no (it is yes)
editor test FAIL line 225: expect-adapter t position yes (it is no)
editor test: 80 checks, 18 failed
EDITOR TEST FAIL
```

出力は `build/popout_review_red.log` に保存した。

### GREEN

`pwsh -NoProfile -File build/popout_verify.ps1` で、`tools/build.ps1` の editor・dxg5・v2 のビルド、`build/dxg5/dxg5_test.exe`、エディター台本6本を実行した。台本のコマンドとグラフ引数は上の GREEN と同じ。

```text
build editor exit 0
build dxg5 exit 0
build v2 exit 0
dxg5_test exit 0
3677 checks, 0 failed
ALL PASS
vec:       80 checks, 0 failed
keys:      45 checks, 0 failed
editor:    65 checks, 0 failed
rack:      46 checks, 0 failed
old_graph: 11 checks, 0 failed
shot:       4 checks, 0 failed
```

エディター台本は合計251件、失敗0件。エディター試験でドラッグ中と接続後の PNG も再撮影した。
