# Task 6 実装報告

## 実装

- Ctrl+C は選択ノードと選択範囲内の配線をエディター窓内のクリップボードに保存する。Output と、Expression またはグループを開いたときに表示される入出力ノードは対象外。範囲外からの入力は配線を外し、保持している値に戻す。ベクトルの各成分の配線にも適用する。
- Ctrl+V と Shift+D は新しい ID と種類名に基づくキーを割り当て、内部の配線をつなぎ直す。カーネルではノード位置の外接矩形、エディターでは描画したノード全体の外接矩形をカーソルに合わせる。Shift+D は Ctrl+C で保存した内容を保持する。
- 貼り付けと複製の直後に追加したノードを選択し、Grab に入る。クリックで確定し、Esc や右クリックで開始位置に戻る。いずれも Ctrl+Z 1 回で追加を取り消せる。Shift+A を含め、Grab を開始できなかった場合は呼び出し側で保存する。

## 変更ファイル

| ファイル | 変更内容 |
| --- | --- |
| `src/dxg5/edit.h`、`src/dxg5/dx5_edit.cpp` | コピーと貼り付けの API |
| `src/dxg5/dx5_graph.cpp` | 空白だけの行を読み飛ばす |
| `src/v2/dx2_editor_win.cpp` | ショートカット、窓内クリップボード、Grab 開始時の保存処理 |
| `tests/dxg5/test_edit.cpp` | brief 指定の 5 試験 |
| `tests/editor/keys_test.txt` | 複製と配置、Undo、クリップボードの保持、貼り付け後の Esc とキャプチャの取り直し |

## 実装時の判断

- Each ゾーンとレベル参照は、参照先も選択した場合に新しい ID またはキーに追従させた。新しいノードの旧形式の要素 ID は初期化する。
- ユーザーグループのソケット定義は、入力を復元するためにクリップボードへ含めた。貼り付けたグループノードは貼り付け先にある定義を参照する。
- 貼り付けと複製はマウスドラッグが終わってから受け付ける。ドラッグの終了処理が追加を巻き戻すことを防ぐ。

## RED

試験を先に追加し、実装前に次のコマンドを実行した。

```bat
pwsh -NoProfile -File tools/build.ps1 -Target dxg5 > build\task-6-red-dxg5.log 2>&1
pwsh -NoProfile -File tests/editor/run_editor.ps1 -Script tests/editor/keys_test.txt > build\task-6-red-keys.log 2>&1
```

dxg5 は `CopyNodes` と `PasteNodes` が未定義で C3861 を出し、終了コードは 1。既存エディターは追加した件数とカーソル位置のチェックで 4 件失敗し、終了コードは 1。

```text
editor test FAIL line 126: expect-count 8 (it is 7)
editor test FAIL line 127: expect-at last
editor test FAIL line 144: expect-count 8 (it is 7)
editor test FAIL line 145: expect-at last
editor test: 39 checks, 4 failed
EDITOR TEST FAIL
```

## GREEN

```bat
pwsh -NoProfile -File tools/build.ps1 -Target dxg5
pwsh -NoProfile -File tools/build.ps1 -Target editor
pwsh -NoProfile -File tools/build.ps1 -Target v2
build\dxg5\dxg5_test.exe
pwsh -NoProfile -File tests/editor/run_editor.ps1 -Script tests/editor/keys_test.txt
pwsh -NoProfile -File tests/editor/run_editor.ps1 -Script tests/editor/editor_test.txt
pwsh -NoProfile -File tests/editor/run_editor.ps1 -Script tests/editor/rack_test.txt
pwsh -NoProfile -File tests/editor/run_editor.ps1 -Script tests/editor/old_graph_test.txt -Graph tests/editor/old_graph.txt
pwsh -NoProfile -File tests/editor/run_editor.ps1 -Script tests/editor/vec_test.txt -Graph tests/editor/vec_graph.txt
pwsh -NoProfile -File tests/editor/run_editor.ps1 -Script tests/editor/shot_test.txt
```

3 ターゲットすべてのビルドが成功した。出力は `build/task-6-*.log` に保存した。dxg5 のビルドでは、既存の行から C4130 と C4456 が出た。

```text
ok   copy_paste_keeps_inner_links
ok   paste_drops_outside_links
ok   paste_twice_unique_keys
ok   paste_centres_on_point
ok   copy_skips_output
3670 checks, 0 failed
ALL PASS
```

| エディター台本 | チェック数 | 結果 |
| --- | ---: | --- |
| `keys_test.txt` | 45 | PASS |
| `editor_test.txt` | 42 | PASS |
| `rack_test.txt` | 37 | PASS |
| `old_graph_test.txt` | 11 | PASS |
| `vec_test.txt` | 31 | PASS |
| `shot_test.txt` | 4 | PASS |

台本は PowerShell のループから順に実行し、各ログに `EDITOR TEST PASS` が出た。撮影台本の PNG は `build/test/editor/shots/nodes.png` と `build/test/editor/shots/rack.png`。

## 懸念

- ユーザーグループのインスタンスを別の編集階層に貼る場合、その階層にグループの定義が必要。
- キー操作は単体エディターで確認。After Effects 実機での操作は未確認。
