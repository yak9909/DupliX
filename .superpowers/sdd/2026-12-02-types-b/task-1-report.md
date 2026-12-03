# Task 1 の報告

初回の状態は **DONE_WITH_CONCERNS**。コミットは `3ecf188`（Experiment: AE parameters for Float3 / Int3 macros and nested macro groups）。

初回の[調査記録](../../../docs/experiments/2026-12-03-macro3-params.md)には、Float3 と Int3 を各 8 スロット設け、`Macros` 内で X・Y・Z を個別に編集できるようにする方針を記録した。新しい Disk ID は 108–191。[ヘッダー](../../../src/v2/dx2_params.h)には、Rendering が使用中の ID 0104–0107 を明記した。試験用のプラグイン、JSX、ランナーは Git の管理外に置き、各試験の終了時に `dev_plugins` から試験用 DLL を削除した。

## 実行コマンドと結果

DupliX の `feat/mvp` で実行した。AE の実験と通常のビルドで確認した。

```bat
git status --short --branch
git log -12 --oneline -- src/v2/dx2_params.h
where bash
git log -4 --oneline && git show --format=short 916abf7 -- src/v2/dx2_params.h && git show --format=short 60798f9 -- src/v2/dx2_params.h
pwsh -NoProfile -File tools/build.ps1 -Target dxg5 && build\dxg5\dxg5_test.exe && pwsh -NoProfile -File tools/build.ps1 -Target editor
pwsh -NoProfile -File tools/build.ps1 -Target v2
pwsh -NoProfile -File spike/Macro3Probe/build_macro3.ps1
pwsh -NoProfile -File spike/Macro3Probe/build_macro3.ps1 && pwsh -NoProfile -File tests/ae/run_macro3.ps1 -Phase original && pwsh -NoProfile -File tests/ae/run_macro3.ps1 -Phase nested
pwsh -NoProfile -File tests/ae/run_macro3.ps1 -Phase original && pwsh -NoProfile -File tests/ae/run_macro3.ps1 -Phase nested
git diff --check && git status --short --branch && if exist "C:\Program Files\Git\bin\bash.exe" echo Git-Bash-found
"C:\Program Files\Git\bin\bash.exe" -lc "git add -- docs/experiments/2026-12-03-macro3-params.md src/v2/dx2_params.h && git diff --cached --check -- docs/experiments/2026-12-03-macro3-params.md src/v2/dx2_params.h && git diff --cached --stat -- docs/experiments/2026-12-03-macro3-params.md src/v2/dx2_params.h && git commit -m 'Experiment: AE parameters for Float3 / Int3 macros and nested macro groups' -- docs/experiments/2026-12-03-macro3-params.md src/v2/dx2_params.h && git show -1 --format=oneline --stat && git diff HEAD^ HEAD --check && git status --short --branch"
git show --format=short 3ecf188 -- docs/experiments/2026-12-03-macro3-params.md src/v2/dx2_params.h
```

SDK ヘッダーは以下のコマンドで調べた。リポジトリの検索は `rg.exe` が PATH に無く、最初の 2 コマンドが失敗した。該当箇所はブリッジの ripgrep 検索で確認した。

```bat
rg -n "DiskId\(|PF_ADD_POINT_3D|P_RENDER_TOPIC_END|PF_Cmd_PARAMS_SETUP" src/v2
rg -n "Float3 Macros|Int3 Macros|Disk ID|Float3 Macro|Int3 Macro" docs/superpowers/specs/2026-12-02-rack-v2-design.md
findstr /n /i /c:"PF_PUI_" /c:"PF_ParamFlag_" /c:"point3d" "C:\AfterEffectsSDK\ae25.6_61.64bit.AfterEffectsSDK\Examples\Headers\AE_Effect.h"
findstr /n /i /c:"AEGP_GetNewEffectStreamByIndex" /c:"AEGP_GetStreamName" /c:"AEGP_GetMatchName" /c:"AEGP_GetStreamGroupingType" "C:\AfterEffectsSDK\ae25.6_61.64bit.AfterEffectsSDK\Examples\Headers\AE_GeneralPlug.h"
```

通常のビルドは 3 件とも成功し、コアの 4,279 チェックはすべて合格した。コアとエディターのソースには変更を加えていない。最後の AE 試験では、旧テーブルで 17 件、入れ子のテーブルで 113 件の JSX 比較が一致し、4 回のレンダーが完了した。既存のハーネスの `Start-AeHidden` と `Send-AeScript` を使った。最初の AE で `build/test/macro3-original/macro3-original.aep` を新しく保存し、次の AE で `build/test/macro3-nested/macro3-reopen-copy.aep` に作ったコピーを開いた。利用者の AEP は開かず、ログで判定した。

```text
4279 checks, 0 failed
ALL PASS
editor_app.vcxproj -> A:\MyProjects\After Effects\Plugin Project\DupliX\build\editor\DupliX2Editor.exe
duplix2.vcxproj -> A:\MyProjects\After Effects\Plugin Project\DupliX\dev_plugins\DupliX2.aex
macro3_probe.vcxproj -> A:\MyProjects\After Effects\Plugin Project\DupliX\build\test\macro3-bin\DupliX2Macro3Probe.aex
START original AE 25.6x101
render migration status=3019
done
START nested AE 25.6x101
render migration status=3019
render vectors-200 status=3019
render vectors-400 status=3019
done
```

## 調査記録の根拠

### Float3 と Int3 の値

2 種類のレイヤーサイズで、JSX が評価した値とレンダー時に受け取った値が一致した。以下は 200×100 のレイヤーで確認した各タイプの 1 スロット目のキーと式の結果。

```text
Float3 default F3M1 X got=0 expected=0
Int3 default I3M1 X got=0 expected=0
Float3 signed million F3M1 X key count DupliX2Macro3Probe-0110 got=2 expected=2
Float3 signed million F3M1 X key times got=0,1 expected=0,1
Float3 signed million F3M1 X key 1 got=-1000000 expected=-1000000
Float3 signed million F3M1 X key 2 got=1000000 expected=1000000
Int3 signed million I3M1 X key count DupliX2Macro3Probe-0152 got=2 expected=2
Int3 signed million I3M1 X key times got=0,1 expected=0,1
Int3 signed million I3M1 X key 1 got=-1000000 expected=-1000000
Int3 signed million I3M1 X key 2 got=1000000 expected=1000000
Int3 expression I3M1 X t=0 value=7 error=
Float3 default F3M1 Y got=0 expected=0
Int3 default I3M1 Y got=0 expected=0
Float3 signed million F3M1 Y key count DupliX2Macro3Probe-0111 got=2 expected=2
Float3 signed million F3M1 Y key times got=0,1 expected=0,1
Float3 signed million F3M1 Y key 1 got=-1000000 expected=-1000000
Float3 signed million F3M1 Y key 2 got=1000000 expected=1000000
Int3 signed million I3M1 Y key count DupliX2Macro3Probe-0153 got=2 expected=2
Int3 signed million I3M1 Y key times got=0,1 expected=0,1
Int3 signed million I3M1 Y key 1 got=-1000000 expected=-1000000
Int3 signed million I3M1 Y key 2 got=1000000 expected=1000000
Int3 expression I3M1 Y t=0 value=-10 error=
Float3 default F3M1 Z got=0 expected=0
Int3 default I3M1 Z got=0 expected=0
Float3 signed million F3M1 Z key count DupliX2Macro3Probe-0112 got=2 expected=2
Float3 signed million F3M1 Z key times got=0,1 expected=0,1
Float3 signed million F3M1 Z key 1 got=-1000000 expected=-1000000
Float3 signed million F3M1 Z key 2 got=1000000 expected=1000000
Int3 signed million I3M1 Z key count DupliX2Macro3Probe-0154 got=2 expected=2
Int3 signed million I3M1 Z key times got=0,1 expected=0,1
Int3 signed million I3M1 Z key 1 got=-1000000 expected=-1000000
Int3 signed million I3M1 Z key 2 got=1000000 expected=1000000
Int3 expression I3M1 Z t=0 value=11 error=
Float3 vector expression t=0 got=1.25,-2.5,3.75 expected=1.25,-2.5,3.75
Float3 vector expression t=1 got=2.25,-1.5,4.75 expected=2.25,-1.5,4.75
Float3 vector expression error got= expected=
```

プラグインが 0 秒と 1 秒に受け取った値を示す。登録時のタイプ 10 が `PF_Param_FLOAT_SLIDER`、タイプ 1 が `PF_Param_SLIDER`。

```text
[17:54:20.303][tid 31096] dx2: Macro3 components: size=200x100 t=0.0000 float=[1.25,-2.5,3.75] int=[7,-10,11]
[17:54:20.929][tid 19680] dx2: Macro3 components: size=200x100 t=1.0000 float=[2.25,-1.5,4.75] int=[7,-10,12]
[17:54:23.708][tid 5504] dx2: Macro3 components: size=400x300 t=0.0000 float=[1.25,-2.5,3.75] int=[7,-10,11]
[17:54:24.133][tid 24028] dx2: Macro3 components: size=400x300 t=1.0000 float=[2.25,-1.5,4.75] int=[7,-10,12]
```

### Point 3D の比較

```text
Point3 selected=true comp=vectors-200
Point3 50% default 200x100 got=100,50,0 expected=100,50,0
Point3 zero default 200x100 got=0,0,0 expected=0,0,0
Point3 signed million key count DupliX2Macro3Probe-0049 got=2 expected=2
Point3 signed million key times got=0,1 expected=0,1
Point3 signed million key 1 got=-1000000,1000000,-1000000 expected=-1000000,1000000,-1000000
Point3 signed million key 2 got=1000000,-1000000,1000000 expected=1000000,-1000000,1000000
Point3 expression t=0 got=123.25,-456.5,789.75 expected=123.25,-456.5,789.75
Point3 expression t=1 got=124.25,-456.5,789.75 expected=124.25,-456.5,789.75
Point3 expression error got= expected=
Point3 selected=true comp=vectors-400
Point3 50% default 400x300 got=200,150,0 expected=200,150,0
Point3 zero default 400x300 got=0,0,0 expected=0,0,0
Point3 signed million key count DupliX2Macro3Probe-0049 got=2 expected=2
Point3 signed million key times got=0,1 expected=0,1
Point3 signed million key 1 got=-1000000,1000000,-1000000 expected=-1000000,1000000,-1000000
Point3 signed million key 2 got=1000000,-1000000,1000000 expected=1000000,-1000000,1000000
Point3 expression t=0 got=123.25,-456.5,789.75 expected=123.25,-456.5,789.75
Point3 expression t=1 got=124.25,-456.5,789.75 expected=124.25,-456.5,789.75
Point3 expression error got= expected=
```

```text
[17:54:20.303][tid 31096] dx2: Macro3 sample: phase=nested size=200x100 t=0.0000 point=[123.25,-456.5,789.75] M32=0 I1=5 canvas=1
[17:54:20.928][tid 19680] dx2: Macro3 sample: phase=nested size=200x100 t=1.0000 point=[124.25,-456.5,789.75] M32=0 I1=5 canvas=1
[17:54:23.708][tid 5504] dx2: Macro3 sample: phase=nested size=400x300 t=0.0000 point=[123.25,-456.5,789.75] M32=0 I1=5 canvas=1
[17:54:24.133][tid 24028] dx2: Macro3 sample: phase=nested size=400x300 t=1.0000 point=[124.25,-456.5,789.75] M32=0 I1=5 canvas=1
```

Adobe の説明では、コンポパネルにエフェクトコントロールポイントがあり、ビュー単位で非表示にできる。下記の SDK のフラグはパラメータ行の表示を制御する。試験では JSX からの選択とフラグ付きの登録まで確認した。個々のハンドルの描画や非表示は未計測。 [Adobe のビュー設定](https://helpx.adobe.com/after-effects/desktop/view-and-preview/preview-video-and-audio/modifying-using-views.html)・[エクスプレッション制御](https://helpx.adobe.com/after-effects/desktop/work-with-expressions/expression-controls/expression-controls.html)

```text
2350:   PF_PUI_NO_ECW_UI = 1L << 3,   // stop param from appearing in Effect Controls (which in PPro also means you won't see a keyframe track there)
2363:   PF_PUI_INVISIBLE = 1L << 9,   // in AE as of CS6, this hides the parameter UI in both the Effect Controls and Timeline.
[17:54:09.280][tid 19236] dx2: Macro3 register: index=193 disk=193 type=18 name=Point No ECW
[17:54:09.280][tid 19236] dx2: Macro3 register: index=194 disk=194 type=18 name=Invisible Point
```

### グループの入れ子と並べ替え後の読み戻し

タイプ 13 がグループの開始、14 が終了を表す。入れ子の試験の `plugin.log` では、新しいグループの開始・終了が元の `Macros` の終了より前に並んでいる。両タイプを全スロット登録でき、JSX ではエフェクトのプロパティがフラットなインデックスで見えた。

```text
[17:54:09.170][tid 19236] dx2: Macro3 register: index=4 disk=4 type=13 name=Macros
[17:54:09.217][tid 19236] dx2: Macro3 register: index=36 disk=36 type=10 name=M32
[17:54:09.218][tid 19236] dx2: Macro3 register: index=37 disk=108 type=13 name=Float3 Macros
[17:54:09.218][tid 19236] dx2: Macro3 register: index=38 disk=109 type=13 name=F3M1
[17:54:09.218][tid 19236] dx2: Macro3 register: index=39 disk=110 type=10 name=F3M1 X
[17:54:09.219][tid 19236] dx2: Macro3 register: index=40 disk=111 type=10 name=F3M1 Y
[17:54:09.219][tid 19236] dx2: Macro3 register: index=41 disk=112 type=10 name=F3M1 Z
[17:54:09.219][tid 19236] dx2: Macro3 register: index=42 disk=113 type=14 name=
[17:54:09.233][tid 19236] dx2: Macro3 register: index=78 disk=149 type=14 name=
[17:54:09.233][tid 19236] dx2: Macro3 register: index=79 disk=150 type=13 name=Int3 Macros
[17:54:09.234][tid 19236] dx2: Macro3 register: index=80 disk=151 type=13 name=I3M1
[17:54:09.234][tid 19236] dx2: Macro3 register: index=81 disk=152 type=1 name=I3M1 X
[17:54:09.234][tid 19236] dx2: Macro3 register: index=82 disk=153 type=1 name=I3M1 Y
[17:54:09.235][tid 19236] dx2: Macro3 register: index=83 disk=154 type=1 name=I3M1 Z
[17:54:09.235][tid 19236] dx2: Macro3 register: index=84 disk=155 type=14 name=
[17:54:09.248][tid 19236] dx2: Macro3 register: index=120 disk=191 type=14 name=
[17:54:09.248][tid 19236] dx2: Macro3 register: index=121 disk=37 type=14 name=
[17:54:09.253][tid 19236] dx2: Macro3 register: index=133 disk=49 type=18 name=Point Macro 1
[17:54:09.263][tid 19236] dx2: Macro3 register: index=152 disk=68 type=11 name=Graph
[17:54:09.264][tid 19236] dx2: Macro3 register: index=154 disk=70 type=1 name=I1
[17:54:09.279][tid 19236] dx2: Macro3 register: index=189 disk=105 type=7 name=Canvas
[17:54:09.279][tid 19236] dx2: Macro3 register: index=191 disk=107 type=14 name=
```

次はコピーを開き直したときの JSX ログ。match name を使う式の参照先 M1 は移動していない。Point Macro 1、I1、Canvas は移動後のインデックスで読み戻した。

```text
saved M1 got=57.25 expected=57.25
saved M32 key count DupliX2Macro3Probe-0036 got=2 expected=2
saved M32 key times got=0,1 expected=0,1
saved M32 key 1 got=34.25 expected=34.25
saved M32 key 2 got=-76.5 expected=-76.5
saved Point Macro 1 key count DupliX2Macro3Probe-0049 got=2 expected=2
saved Point Macro 1 key times got=0,1 expected=0,1
saved Point Macro 1 key 1 got=11,22,33 expected=11,22,33
saved Point Macro 1 key 2 got=44,55,66 expected=44,55,66
saved I1 key count DupliX2Macro3Probe-0070 got=2 expected=2
saved I1 key times got=0,1 expected=0,1
saved I1 key 1 got=-47 expected=-47
saved I1 key 2 got=83 expected=83
saved Canvas got=2 expected=2
saved Hidden by 3D Layers got=1 expected=1
saved expression by M1 match name got=58.25 expected=58.25
saved expression error got= expected=
stream disk=49 name=Point Macro 1 match=DupliX2Macro3Probe-0049 index=133 depth=3 parent=Macro3 Parameter Probe selected=false
stream disk=70 name=I1 match=DupliX2Macro3Probe-0070 index=154 depth=3 parent=Macro3 Parameter Probe selected=false
stream disk=105 name=Canvas match=DupliX2Macro3Probe-0105 index=189 depth=3 parent=Macro3 Parameter Probe selected=false
```

旧テーブルと開き直したコピーの双方で、キーのある 2 つの時刻に同じ値を受け取った。

```text
[17:53:38.008][tid 34732] dx2: Macro3 sample: phase=original size=320x240 t=1.0000 point=[44,55,66] M32=-76.5 I1=83 canvas=2
[17:53:38.282][tid 27720] dx2: Macro3 sample: phase=original size=320x240 t=0.0000 point=[11,22,33] M32=34.25 I1=-47 canvas=2
[17:54:14.507][tid 30808] dx2: Macro3 sample: phase=nested size=320x240 t=1.0000 point=[44,55,66] M32=-76.5 I1=83 canvas=2
[17:54:14.628][tid 5504] dx2: Macro3 sample: phase=nested size=320x240 t=0.0000 point=[11,22,33] M32=34.25 I1=-47 canvas=2
```

### Disk ID の履歴

`60798f9` は未リリースの凡例 0168、0169 を削除し、インデックスと Disk ID をそろえた。コメントには未リリース時の 0104–0169 が残っていた。次の宣言と静的アサーションは `916abf7` の差分。新しい登録は Disk ID 108 から始まる。Disk ID 49 は開き直した試験でも同じ Point Macro 1 を指しており、48–57 を転用する技術上の理由は見つからなかった。

```diff
+    P_RENDER_TOPIC = P_REVISION + 1,                       // 104 "Rendering"
+    P_CANVAS = P_RENDER_TOPIC + 1,                         // 105: Comp Size / Fit Copies
+    P_OCCLUDE = P_CANVAS + 1,                              // 106: Hidden by 3D Layers
+    P_RENDER_TOPIC_END = P_OCCLUDE + 1,                    // 107
+static_assert(DiskId(P_CANVAS) == 105 && DiskId(P_OCCLUDE) == 106 && P_NUM == 108, "Rendering: DupliX2-0104..0107");
```

## 初回の再試行と差分確認

- 最初の実験ビルドは、実験用プロジェクトファイルに XML の代わりにスクリプトが入っていたため、1 行目で `MSB4025` が出た。Visual C++ プロジェクトを複製し直すとビルドに成功した。
- AE の初回は `START original AE 25.6x101` の直後に止まり、試験プロセスを強制終了した。AE の起動完了を待って再試行すると、`関数log.flushは未定義です` と表示された。該当箇所を直した後は、パラメータ登録と最初のキー確認まで進んだ。
- その次は M32 のキー数を比較した後に止まり、終了時に未保存プロジェクトの確認が出た。短いログに例外の内容が残らず、原因は特定できなかった。ベクトルを明示的に文字列へ変換し、完了通知の前にログ全体を保存するよう直した後は、両段階とも完了し、AE を終了できた。
- 初回のコミットは記録とヘッダーのコメント 2 行の変更。コミット後に差分と空白を確認した。Git は作業ツリーを更新する際の LF から CRLF への変換を通知した。試験用の match name で、サンプルのストリームが読み戻せた。ハンドルの描画と個別の非表示は未計測。push はしていない。

初回ログは `build/test/macro3-original/` と `build/test/macro3-nested/` にある。試験コードは `spike/Macro3Probe/`。初回の実行時は `tests/ae/run_macro3.ps1` を使った。

## 直し

- 空だった初回のログ欄に、`build/test/macro3-nested/plugin.log` の Float3、Int3、Point 3D の実測値を補った。元の AEP と開き直したコピーのレンダー値も掲載した。
- 同じ試験用プラグインで I3M1 X に `2.5`、`-2.5`、`0.5`、`-0.5`、`1.5` を順に渡した。負の 2 件で AE の整数スライダーとコアの `RoundHalfAway` の結果が異なった。Int3 は Float Slider で小数を受け、グラフに渡す前に `RoundHalfAway` を適用する方針へ更新した。
- Task 6 の記録に、`Builder::Graph` の `arb_d.id` に設定する値、インデックスの説明コメント 2 か所、Graph データの読み戻しと AEGP ストリーム番号を確認する既存の AE 試験を記載した。今回の Graph の証拠はパラメータ登録まで。
- 記録と報告書の本文を日本語にした。ランナーは `spike/Macro3Probe/run_macro3.ps1` に移し、既存の見えないデスクトップ用ハーネスから、新しいコンポで測定した。製品コードは初回のコミットから変更していない。

AE 25.6x101 で JSX の比較 6 件が一致し、5 フレームのレンダーが完了した。次のコマンドは終了コード 0。

```bat
pwsh -NoProfile -File spike/Macro3Probe/build_macro3.ps1 && pwsh -NoProfile -File spike/Macro3Probe/run_macro3.ps1 -Phase rounding
```

```text
START rounding AE 25.6x101
rounding raw frame 0 got=2.5 expected=2.5
rounding JSX frame=0 input=2.5 value=3
rounding raw frame 1 got=-2.5 expected=-2.5
rounding JSX frame=1 input=-2.5 value=-2
rounding raw frame 2 got=0.5 expected=0.5
rounding JSX frame=2 input=0.5 value=1
rounding raw frame 3 got=-0.5 expected=-0.5
rounding JSX frame=3 input=-0.5 value=0
rounding raw frame 4 got=1.5 expected=1.5
rounding JSX frame=4 input=1.5 value=2
rounding expression error got= expected=
render int3-half-steps status=3019
done
```

`build/test/macro3-rounding/plugin.log` の登録時とレンダー時の出力。Float3 X の `float` の先頭が入力どおりの値、Int3 X の `int` の先頭が AE の整数スライダーが渡した値。Graph の登録はインデックス 152、Disk ID 68、`arb_d.id` 68。

```text
[18:06:23.148][tid 35456] dx2: Macro3 graph registration: index=152 disk=68 arb_d.id=68
[18:06:28.785][tid 29612] dx2: Macro3 components: size=240x120 t=0.0000 float=[2.5,0,0] int=[3,0,0]
[18:06:28.782][tid 25540] dx2: Macro3 components: size=240x120 t=0.1000 float=[-2.5,0,0] int=[-2,0,0]
[18:06:28.779][tid 30404] dx2: Macro3 components: size=240x120 t=0.2000 float=[0.5,0,0] int=[1,0,0]
[18:06:28.776][tid 16452] dx2: Macro3 components: size=240x120 t=0.3000 float=[-0.5,0,0] int=[0,0,0]
[18:06:29.004][tid 19680] dx2: Macro3 components: size=240x120 t=0.4000 float=[1.5,0,0] int=[2,0,0]
```

## 直し 2

Int3 は I1–I32 と同じ `Builder::Slider` で登録し、`PF_Param_SLIDER` を使う。表示範囲は 0〜100、有効範囲は −1000000〜1000000。表示範囲の更新も既存の整数スライダー用の処理を使う。Disk ID 108–191 とパラメータの並びは維持する。

「直し」で記録した Float Slider 案を取り下げ、上の実測値を AE 側の丸めとして採用した。プラグインはすべての整数マクロで AE が返した整数をグラフにそのまま渡す。`RoundHalfAway` は、グラフ内で `int` または `int3` の入力に浮動小数点の値が入るときに使う。

`src/v2/dx2.cpp:65` と `src/v2/dx2.cpp:207` で型と登録時の範囲を確認し、`src/v2/dx2_aegp.cpp:340-353` で表示範囲の更新処理を確認した。今回は文書のみの更新で、AE の実測は「直し」のログを参照した。
