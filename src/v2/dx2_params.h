// DupliX 2 (design v4, 8.1): the Effect Controls. Everything else is in the graph data (the Graph parameter),
// edited in the editor; the macros are what After Effects keys and drives with expressions.
//
// Use the parameter index for PF and AEGP calls, and the fixed Disk ID (uu.id) for persistence.
// AE matches saved values and keys by Disk ID, and names a parameter's match name after it ("DupliX2-0005" is M1).
// The macros are named "M1".."M32" and "I1".."I32" (the user, 11/30 night; before: "Macro 1", "Int Macro 1"); the
// Effect Controls show the graph's name for each beside it (dx2_rowname.cpp). Never change a Disk ID.
// Disk IDs 150..191 belonged to the removed macro family and stay reserved; Show Copy Count is 192.
#pragma once

#include "dxg5/graph.h"

namespace dx2 {

constexpr int kMacros = dx5::kNumMacros;            // 32
constexpr int kIntMacros = dx5::kNumIntMacros;      // 32
constexpr int kMacro3SlotSize = 5;  // group start, X, Y, Z, group end
constexpr int kColorMacros = 8;
constexpr int kPointMacros = 8;
constexpr int kLayers = dx5::kNumLayers;            // 8

enum Param {
    P_INPUT = 0,
    P_OVERVIEW = 1,        // custom UI: Open Editor, one fixed picture (the logo), the number of copies when asked, the presets
    // "Show Copy Count" (12/08, the user's 12/07: the Overview shows the number of copies and the problem line only
    // when this is on; off, the Overview never evaluates the graph). Shown under the Overview, Disk ID 192 (DiskId)
    P_SHOW_COUNT = 2,
    P_RENDER_MODE = 3,     // 3D Layers / Fast (2D)
    P_SEED = 4,
    P_MACRO_TOPIC = 5,
    P_MACRO = 6,           // M1..M32
    P_F3_TOPIC = P_MACRO + kMacros,
    P_F3 = P_F3_TOPIC + 1,
    P_F3_TOPIC_END = P_F3 + kMacro3SlotSize * dx5::kNumFloat3Macros,
    P_MACRO_TOPIC_END = P_F3_TOPIC_END + 1,
    P_COLOR_TOPIC = P_MACRO_TOPIC_END + 1,
    P_COLOR = P_COLOR_TOPIC + 1,
    P_COLOR_TOPIC_END = P_COLOR + kColorMacros,
    P_POINT_TOPIC = P_COLOR_TOPIC_END + 1,
    P_POINT = P_POINT_TOPIC + 1,
    P_POINT_TOPIC_END = P_POINT + kPointMacros,
    P_LAYER_TOPIC = P_POINT_TOPIC_END + 1,
    P_LAYER = P_LAYER_TOPIC + 1,
    P_LAYER_TOPIC_END = P_LAYER + kLayers,
    P_GRAPH = P_LAYER_TOPIC_END + 1,  // Arbitrary Data
    P_INT_TOPIC = P_GRAPH + 1,
    P_INT = P_INT_TOPIC + 1,         // I1..I32
    P_INT_TOPIC_END = P_INT + kIntMacros,
    // the graph's revision, never shown: written with every graph write, because AE does not take a change of the
    // Arbitrary Data written by an AEGP as a reason to draw the frame again (a number's change it does: 11/29,
    // tests/ae/run_dx2_live.ps1)
    P_REVISION = P_INT_TOPIC_END + 1,
    // DupliX's Fast (2D) settings (the user, 12/01: all of DupliX's Fast (2D) in DupliX 2), appended
    P_RENDER_TOPIC = P_REVISION + 1,
    P_CANVAS = P_RENDER_TOPIC + 1,
    P_OCCLUDE = P_CANVAS + 1,
    P_RENDER_TOPIC_END = P_OCCLUDE + 1,
    P_NUM
};
constexpr int MacroParam(int k) { return P_MACRO + k; }
constexpr int IntParam(int k) { return P_INT + k; }

constexpr int Float3Group(int k) { return P_F3 + kMacro3SlotSize * k; }
constexpr int MacroValueParam(dx5::MacroKind kind, int k, int axis = 0)
{
    switch (kind) {
    case dx5::MacroKind::Float: return MacroParam(k);
    case dx5::MacroKind::Int: return IntParam(k);
    case dx5::MacroKind::Float3: return Float3Group(k) + 1 + axis;
    }
    return P_INPUT;
}

constexpr int kShowCountDiskId = 192;  // after the reserved 150..191
constexpr int DiskId(int index)
{
    if (index == P_SHOW_COUNT) return kShowCountDiskId;
    const int j = index > P_SHOW_COUNT ? index - 1 : index;  // the index before Show Copy Count was put in
    return j < P_F3_TOPIC - 1 ? j : j <= P_F3_TOPIC_END - 1 ? j + 71 : j - 42;
}
// every parameter its own Disk ID, none in the reserved 150..191
constexpr bool DiskIdsDistinct()
{
    for (int a = 0; a < P_NUM; a++) {
        if (DiskId(a) >= 150 && DiskId(a) <= 191) return false;
        for (int b = a + 1; b < P_NUM; b++)
            if (DiskId(a) == DiskId(b)) return false;
    }
    return true;
}
static_assert(DiskIdsDistinct());
static_assert(DiskId(P_OVERVIEW) == 1 && DiskId(P_SHOW_COUNT) == 192 && DiskId(P_RENDER_MODE) == 2 && DiskId(P_SEED) == 3 &&
              DiskId(P_MACRO_TOPIC) == 4);
static_assert(P_F3_TOPIC == 38 && P_F3_TOPIC_END == 79);
static_assert(DiskId(P_F3_TOPIC) == 108 && DiskId(P_F3_TOPIC_END) == 149);
static_assert(DiskId(MacroValueParam(dx5::MacroKind::Float3, 0, 0)) == 110 &&
              DiskId(MacroValueParam(dx5::MacroKind::Float3, 7, 2)) == 147);
static_assert(DiskId(MacroParam(0)) == 5 && DiskId(MacroParam(31)) == 36, "M1..M32 keep DupliX2-0005..0036 (design v4 8.1)");
static_assert(DiskId(P_MACRO_TOPIC_END) == 37 && P_GRAPH == 111 && DiskId(P_GRAPH) == 68 && DiskId(P_INT_TOPIC) == 69,
              "the parameter table of design v4 8.1");
static_assert(DiskId(IntParam(0)) == 70 && DiskId(IntParam(31)) == 101 && DiskId(P_INT_TOPIC_END) == 102 &&
                  DiskId(P_REVISION) == 103,
              "I1..I32 keep DupliX2-0070..0101 (design v5 4.4)");
static_assert(DiskId(P_CANVAS) == 105 && DiskId(P_OCCLUDE) == 106 && P_NUM == 151,"Rendering: DupliX2-0104..0107");
static_assert(DiskId(P_RENDER_TOPIC) == 104 && DiskId(P_RENDER_TOPIC_END) == 107, "Rendering: DupliX2-0104..0107");
static_assert(DiskId(P_COLOR_TOPIC) == 38 && DiskId(P_COLOR_TOPIC_END) == 47, "Color: DupliX2-0038..0047");
static_assert(DiskId(P_POINT_TOPIC) == 48 && DiskId(P_POINT_TOPIC_END) == 57, "Point: DupliX2-0048..0057");
static_assert(DiskId(P_LAYER_TOPIC) == 58 && DiskId(P_LAYER_TOPIC_END) == 67, "Layer: DupliX2-0058..0067");

enum RenderMode { RM_3D_LAYERS = 1, RM_FAST = 2 };
constexpr const char* kRenderModeItems = "3D Layers|Fast (2D)";
// Canvas (DupliX's): the drawing's extent, the comp-sized frame or grown to hold every copy
enum Canvas { CV_COMP = 1, CV_FIT = 2 };
constexpr const char* kCanvasItems = "Comp Size|Fit Copies";

}  // namespace dx2

#define DUPLIX2_MATCH_NAME "DupliX2"
