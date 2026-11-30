# G → G の決定案（`複製プラグイン設計案_v5_GG案.md`）の 1 回目のレビュー（2026-11-30、文脈なしのレビュー役）

レビュー役は v5 と下書きを全部読み、主張を src/dxg5・src/v2・src/graph と突き合わせた（ファイルは変えていない）。

## 実装で確かめた事実
- ノードは points・store・capture・delete・output・each・expr・at・accumulate・bounds・reduce・layer_set・param・param_geo・group_output（Instance・Merge・Sort・Repeat はない。版 2 はすべて 1 階層）。
- 要素の ID は `MixId(HashStr("<グループを呼んだ key>/<中の key>"), i)`、版 1 から来たノードは `MixId(legacyId, i)`（`dx5_eval.cpp` 52〜61 行）。
- Output は位置・回転（basis）・大きさを別々に渡す（`graph/eval.h` の Element）。2D の描き方は `basis × scale` を 2×2 として使う（`dx2_render.cpp` 211 行）。

## A. 矛盾
1. 5.1 節: 末尾に段を足すと、それまでの最後の段の key が `g` から `g_linear` に変わり、全部の葉の ID が変わる。
2. 5.1 節と v5 11 節: `grid(circle(…))` は circle が `g_elm`、`circle(…) |> grid(…)` は `g_circle`。書き方だけで ID が変わる。
3. 8 節の 14 節: `place(t)`・Morph・Pair もジオメトリの入力が 2 つで枝が要る。
4. 4.1 節: Blender の Geometry Nodes の既定はいちばん外のインスタンス（案 A）。案 B を「Blender と同じ」としたのは逆。
5. 4.1・4.2 節: 案 B でも `position` を親の座標で読むので、今の平らな計算と同じ意味にはならない。
6. 負の階層が 2 つの意味（`index(level: -1)` は自分、Set の `level: -1` は葉）。
7. Sort は兄弟の中、`rank` は範囲が不明で合わない。
8. `at`・`bounds` は葉・世界の座標、Field の `position` は親の座標で、`at(h, index - 1).position` が食い違う。
9. 「描き方は変えない」: 入れ子の積や `repeat` のせん断は、今の Element（`basis × diag(scale)`）で表せない。3D Layers・Fast の経路が正規直交の basis を前提にしていないか要確認。
10. 組み込みの Grid の定義が変わるのに、版（`grid@1`）の扱いがない。
11. v5 8.1・10・11・13・17 節の `repeat n (…) { }`（ゾーン）と新しい `repeat(count, step:)` の名前の重なりを、直す節に挙げていない。

## B. 未定義・曖昧
1. 経路の ID の畳み方（外から・内から）。ハッシュは結合則を満たさないので、「flatten は ID を変えない」が保証されない。
2. 1 階層での ID の式（`null` は ID に加わらない）、版 1 の legacyId の経路。
3. `level:` を番号で持つか、行（ノード）への参照で持つか。番号だと上流に行を足すと黙って別の階層を指す。
4. 深さが揃わない木で `level: k` の階層がない経路の扱い。
5. `rank`・`accumulate`・Shuffle の範囲と順。`index` の既定（階層全体）と `index(level: -1)`（兄弟の中）の違いの説明。
6. 案 A でいちばん外を扱うときの `parent.x`。
7. Output が渡す `weight`・`q`・`s` の階層、既定の q・s の採番。
8. `source` の未設定の表し方（−1 と区別する値）。
9. 内側に置いた名前付きの属性・Capture を外から読んだとき。v5 4.2 節の ⑤ の判定の階層。
10. 行列の分け方（Gram–Schmidt か極分解か）、負の拡大・大きさ 0・せん断のとき。
11. `affine` の式（pivot、回転の順 Rz·Ry·Rx）、Xform の演算のノード。
12. `|>` の読み方（最初のジオメトリ入力に入る、位置の引数の 1 つめ）、merge・each・Capture・place を `|>` に置けるか。
13. グループの本体の `return x |> …` には変数名がなく key が作れない。
14. Morph・Pair の出力の構造と ID、`place(t)` の ID。
15. 木の持ち方（階層ごとの列と子の範囲か、構造体の配列か）。
16. 上限 10 万を展開の前に積で確かめるか（共有した木は巨大な数を安く表せる）。
17. `repeat` の不透明度・端数・オフセットを AE の Repeater にどこまで合わせるか。

## C. 失敗の基準に触れるおそれ
1. (b) A の 1・2。
2. (b) 同じ関数が 2 回のとき、1 つめを消すと `g_grid_2` が `g_grid` に変わる。
3. (a)(c) 積み重ね表示で作ったノードの key（`grid1`）は規則に合わず、コードで `|>` にならない。
4. 互換: 行列だけで持つと `set_scale(…, 0)` で回転が失われ、負の拡大で `scale` の符号が変わる（版 2 の絵が変わる道）。
5. (b) せん断があると `set_rotation(g, rotation)` が何もしない操作にならない。
6. (c) 案 A では入れ子のプリセットの「散らす」行が外に効く。プリセットは `level` を明示して作る決まりが要る。
7. (a) `level:` を番号で保存すると、上流の編集で意味が黙って変わる。

## D. 案 A / 案 B
推奨は案 A（Geometry Nodes の既定とも同じ）。あわせて ① `at`・`nearest`・`bounds`・`reduce`・`accumulate` の既定を呼ぶ側と同じ階層・座標系に、② 葉を「Each copy」として「On:」に常に出す、③ `level` は階層を作った行への参照で保存する。

## E. 提案
1. 高: 段の key は末尾も含めて「変数名 + 関数名」。文の変数名は別名で ID に使わない（または読み取りで前の key と照合）。同じ関数 2 回は `grid#b(…)` のような明示の名前。
2. 高: 入れ子の呼び出しと `|>` で同じ key になるよう、v5 11 節の規則を合わせる。
3. 高: 経路の ID は自分の ID の列を外から畳む。flatten 後も元の経路の列を持つ。1 階層では自分の ID のまま、を試験に。
4. 高: エントリは位置・回転・大きさ（今の列）を正とし、必要なときだけ残りの行列（せん断・`set_conv`・`repeat`）を持つ。積は描くときに作る。
5. 高: Output が葉の世界の行列を Element に入れる規則（せん断は basis へ、scale は 1）。3D Layers・Fast が正規直交でない basis を受け付けるかを試験。
6. 中: 負の階層を 1 つの意味にそろえ、もう一方は別の名前（`depth:`）。
7. 中: `rank` と Sort の範囲を同じに（既定は兄弟の中、階層全体は `across: true`）。
8. 中: `source` の未設定（−2 など）を保存とコードに。
9. 中: 組み込みのグループの版を上げる（`grid@2` で `elm`）規則を 7 節に。
10. 中: 葉の数の上限を展開前に積で確かめる。
11. 低: 案 B の「Geometry Nodes と同じ」を直す。
12. 低: `repeat` が Repeater と同じなのは行列の累乗の部分だけ、と書き添える。
