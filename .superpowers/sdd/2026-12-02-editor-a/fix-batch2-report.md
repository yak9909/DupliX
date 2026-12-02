# 追加の直し その2

## 変更したこと

1. **Read ノードの見出し色** — `Geometry › Read` の見出しを値ノードと同じ色に戻した。撮影台本で Position と Math を置き、`expect-title-color` で描画に使う色を比較した。
2. **Expression のコピー** — `CopyNodes` で選択範囲の外から来るマクロ線を通常の線と同様に切る。Expression に `m3` 入力と接続前の定数が残るため、貼り付け時にマクロノードは増えない。`paste_expression_cuts_macro` は `m3 / 100` の Expression だけをコピーし、配線前に設定した値 `37.5` が貼り付け先に残ることを確認する。
3. **マクロの色** — ノードの1行入力の名前と値、Macro ノードの出力行の値、Macros 欄の名前を、ベクトルの値欄とラックの色見本が使うパレットに揃えた。ラックとエディターでマクロ番号から色コードを求める処理を共用した。

## RED

`pwsh -NoProfile -File build/batch2_red.ps1` で dxg5 と editor をビルドし、`build/dxg5/dxg5_test.exe` と `pwsh tests/editor/run_editor.ps1 -Script build/batch2_before.txt` を実行した。

```text
FAIL paste_expression_cuts_macro: ids.size() == 1
FAIL paste_expression_cuts_macro: g.nodes.size() == before + 1
FAIL paste_expression_cuts_macro: m3 && !m3->link.from
FAIL paste_expression_cuts_macro: m3 && m3->value.type == Type::Float && m3->value.f == 37.5
3678 checks, 4 failed

editor test FAIL line 37: unknown step: expect-title-color position1 math1
editor test: 9 checks, 1 failed
EDITOR TEST FAIL
```

修正前の画像では Position の見出しは青、Math の見出しは紫だった。マクロはベクトルの値欄とラックの色見本に個別色があり、Macro ノードの値は白、Macros 欄の名前と1行入力の名前は青系だった。ログは `build/batch2_red_dxg5.log` と `build/batch2_red_shot.log` に保存した。

## GREEN

`pwsh -NoProfile -File build/batch2_verify.ps1` を実行した。`tools/build.ps1` の editor・dxg5・v2 が成功し、`build/dxg5/dxg5_test.exe` は3,678件、失敗0件で `ALL PASS`。After Effects は起動していない。

エディター台本は `pwsh tests/editor/run_editor.ps1 -Script tests/editor/<台本>` で実行した。

| 台本 | 追加引数 | 結果 |
| --- | --- | --- |
| `keys_test.txt` |  | 45件 PASS |
| `editor_test.txt` |  | 65件 PASS |
| `rack_test.txt` |  | 46件 PASS |
| `old_graph_test.txt` | `-Graph tests/editor/old_graph.txt` | 11件 PASS |
| `vec_test.txt` | `-Graph tests/editor/vec_graph.txt` | 80件 PASS |
| `shot_test.txt` |  | 9件 PASS |

エディター台本は計256件、失敗0件。ログは `build/batch2_dxg5.log` と `build/batch2_green_*.log` に保存した。補足のラック撮影台本は前後それぞれ3件、失敗0件。

## 撮影

| 確認した画面 | 変更前 | 変更後 |
| --- | --- | --- |
| Position と Math の見出し | `build/test/editor/shots/batch2_position_before.png` | `build/test/editor/shots/batch2_position_after.png` |
| 既定グラフのノード | `build/test/editor/shots/batch2_macros_nodes_before.png` | `build/test/editor/shots/nodes.png` |
| 既定グラフのラック | `build/test/editor/shots/batch2_macros_rack_before.png` | `build/test/editor/shots/rack.png` |
| I1・M2・M3 の色見本を並べたラック | `build/test/editor/shots/batch2_palette_rack_before.png` | `build/test/editor/shots/batch2_palette_rack_after.png` |

変更後の Position と Math は同じ紫。I1 は橙系、M2 は黄系、M3 は緑系で、ノードの値、Macros 欄の名前、ラックの色見本を目視で照合した。既定ラックで M3 を使う式は「Nodes」に含まれるため、補足撮影では同じ既定グラフから始めて M3 を Grid の Spacing Z に接続し、ラックの3色を並べた。

## 気になる点

今回の試験と画像確認で残った懸念はない。
