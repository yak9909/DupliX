# AE parameters for Float3 and Int3 macros

| Task 6 decision | Result |
| --- | --- |
| Float3 Macro | **(b)** Eight macros. Give each macro three independently keyable `PF_Param_FLOAT_SLIDER` components in a group. Each component defaults to 0 and has a valid range of −1000000 to 1000000. An AE expression can assemble `[x, y, z]` from the three streams. |
| Int3 Macro | Eight macros with three independently keyable `PF_Param_SLIDER` integer components each. Use the same default and valid range. AE supplies integer values to the effect, including when an expression evaluates to a fraction. |
| Nesting and migration | Register `Float3 Macros` and `Int3 Macros` inside `Macros` after M32. Use the physical parameter index for PF callbacks and AEGP stream lookup, and the stable Disk ID for `PF_ParamDef::uu.id`. A generated project reopened with its sampled values, keys, and match-name expression intact after the indices moved. |
| Count and Disk IDs | Register 84 new entries (48 component streams and 36 group markers) at Disk IDs 108–191. Keep the legacy Point Macros at Disk IDs 48–57 and Rendering at 104–107. Start new allocation after 107. |

## Registration for Task 6

Place `Float3 Macros` first and `Int3 Macros` second inside `Macros`. Use `F3M1` through `F3M8` and `I3M1` through `I3M8` as slot group labels. Register X, Y, and Z in order with distinct names such as `F3M1 X`. The probe used a slider UI range of −100 to 100 and a separately declared valid range of −1000000 to 1000000.

| Entry | Disk ID | Physical index |
| --- | ---: | ---: |
| `Macros` start and existing M1–M32 | 4–36 | 4–36 |
| `Float3 Macros` start | 108 | 37 |
| Float3 slot `k + 1`, with `k = 0…7` | `109 + 5k` through `113 + 5k` | `38 + 5k` through `42 + 5k` |
| `Float3 Macros` end | 149 | 78 |
| `Int3 Macros` start | 150 | 79 |
| Int3 slot `k + 1`, with `k = 0…7` | `151 + 5k` through `155 + 5k` | `80 + 5k` through `84 + 5k` |
| `Int3 Macros` end | 191 | 120 |
| `Macros` end through `Rendering` end | 37–107 | 121–191 |

Each slot uses five consecutive IDs for `PF_Param_GROUP_START`, X, Y, Z, and `PF_Param_GROUP_END`. The input stays at 0 and the resulting `P_NUM` is 192. With this layout, `DiskId(index)` returns `index` for 0–36, `index + 71` for 37–120 and `index - 84` for 121–191. Assign `uu.id` from that mapping at registration. Keep enum constants and calls to `PF_CHECKOUT_PARAM`, `PF_UpdateParamUI` and `AEGP_GetNewEffectStreamByIndex` in physical-index space. The arbitrary-data selector `u.arb_d.id` is a separate field. The probe retained its legacy value 68 while the Graph parameter moved to index 152.

For expressions, refer to the three named or match-name component streams. For example, on another three-dimensional property on the same layer:

```js
var fx = effect("DupliX2");
[fx("DupliX2-0110"), fx("DupliX2-0111"), fx("DupliX2-0112")]
```

JSX exposes these streams with flat property indices even when the registration uses nested start and end markers. A saved expression that addresses a moved property by its numeric index can change targets. The tested match-name expression survived.

## Observations in AE 25.6x101

| Check | Observation |
| --- | --- |
| Point 3D units | The existing 50% X/Y default produced `[100, 50, 0]` on a 200×100 layer and `[200, 150, 0]` on a 400×300 layer. A 0% default produced `[0, 0, 0]` on both. The same explicitly supplied expression evaluated to the same numbers on both layers. |
| Point 3D range and animation | A pair of vector keys at 0 and 1 seconds stored `[-1000000, 1000000, -1000000]` and `[1000000, -1000000, 1000000]`. The expression `[123.25 + time, -456.5, 789.75]` returned a vector and the effect received the evaluated values. |
| Composition controls | Adobe documents native effect points in the Composition panel and a view-wide way to hide them under **View > View Options > Effect Controls**. **Show Layer Controls** toggles layer controls together. The SDK’s `PF_PUI_NO_ECW_UI` and `PF_PUI_INVISIBLE` flags address parameter-row visibility. The hidden-desktop run verified selection of the native point and the registration of both flag variants. It did not measure handle drawing or establish a way to suppress one point’s handle while retaining its normal Effect Controls row. Scalar sliders provide no point to drag in the Composition panel. [Adobe View Options](https://helpx.adobe.com/after-effects/desktop/view-and-preview/preview-video-and-audio/modifying-using-views.html), [Adobe expression controls](https://helpx.adobe.com/after-effects/desktop/work-with-expressions/expression-controls/expression-controls.html) |
| Float sliders | Each X/Y/Z stream stored −1000000 and 1000000 as two independent keys. The composed expression returned `[1.25, -2.5, 3.75]` at 0 s and `[2.25, -1.5, 4.75]` at 1 s on both layer sizes. |
| Integer sliders | Each X/Y/Z stream stored both endpoints as keys. AE evaluated the component expressions `7.25`, `-9.75`, and `11 + time` to `[7, -10, 11]` at 0 s and `[7, -10, 12]` at 1 s in the plug-in. |
| Reopen after reordering | The same probe effect match name registered the original table, saved a fresh AEP, then registered the nested table in a second AE process and opened a copy. Point Macro 1, I1, and Canvas moved from indices 49, 70 and 105 to 133, 154 and 189 while keeping their IDs. M1, M32, Point Macro 1, I1, Canvas, Hidden by 3D Layers, and the M1 match-name expression retained the values checked in the fixture. |

Float3 represents general numerical components. Sliders give layer-independent defaults, independent axis animation, and Effect Controls without point controls in the Composition panel. Point 3D supported the tested range and vector expressions. Its layer-relative default convention and point controls make it less suitable for this role.

The old comment about IDs 0104–0169 came from the unreleased name-row and legend experiments removed in `60798f9`. Commit `916abf7` assigned 0104–0107 to Rendering and added the corresponding assertion. Those are live IDs. The new allocation follows section 6.1 of the rack v2 design. The probe-only Point controls at IDs 192–194 are diagnostics outside the Task 6 table.
