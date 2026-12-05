// DupliX 2 (design v4, 8.1): the Effect Controls. Everything else is in the graph data (the Graph parameter),
// edited in the editor; the macros are what After Effects keys and drives with expressions.
//
// Use the parameter index for PF and AEGP calls, and the fixed Disk ID (uu.id) for persistence.
// AE matches saved values and keys by Disk ID, and names a parameter's match name after it ("DupliX2-0005" is M1).
// The macros are named "M1".."M32" and "I1".."I32" (the user, 11/30 night; before: "Macro 1", "Int Macro 1"); the
// Effect Controls show the graph's name for each beside it (dx2_rowname.cpp). Never change a Disk ID; the next new
// parameter takes 0192 (0108..0191 are the Float3 / Int3 macros; 0192..0194 were used only by Task 1's test plug-in,
// never released).
#pragma once

#include "dxg5/graph.h"

namespace dx2 {

constexpr int kMacros = dx5::kNumMacros;            // 32
constexpr int kIntMacros = dx5::kNumIntMacros;      // 32
constexpr int kMacro3SlotSize = 5;  // group start, X, Y, Z, group end
constexpr dx5::MacroKind kMacro3Kinds[] = {dx5::MacroKind::Float3, dx5::MacroKind::Int3};
constexpr int kColorMacros = 8;
constexpr int kPointMacros = 8;
constexpr int kLayers = dx5::kNumLayers;            // 8

enum Param {
    P_INPUT = 0,
    P_OVERVIEW = 1,        // custom UI: Open Editor, a picture of the layout, the number of copies, the presets
    P_RENDER_MODE = 2,     // 3D Layers / Fast (2D)
    P_SEED = 3,
    P_MACRO_TOPIC = 4,
    P_MACRO = 5,           // M1..M32
    P_F3_TOPIC = P_MACRO + kMacros,
    P_F3 = P_F3_TOPIC + 1,
    P_F3_TOPIC_END = P_F3 + kMacro3SlotSize * dx5::kNumFloat3Macros,
    P_I3_TOPIC = P_F3_TOPIC_END + 1,
    P_I3 = P_I3_TOPIC + 1,
    P_I3_TOPIC_END = P_I3 + kMacro3SlotSize * dx5::kNumInt3Macros,
    P_MACRO_TOPIC_END = P_I3_TOPIC_END + 1,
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

constexpr int Macro3Topic(dx5::MacroKind kind) { return kind == dx5::MacroKind::Int3 ? P_I3_TOPIC : P_F3_TOPIC; }
constexpr int Macro3TopicEnd(dx5::MacroKind kind)
{
    return kind == dx5::MacroKind::Int3 ? P_I3_TOPIC_END : P_F3_TOPIC_END;
}
constexpr int Macro3Group(dx5::MacroKind kind, int k) { return Macro3Topic(kind) + 1 + kMacro3SlotSize * k; }
constexpr int MacroValueParam(dx5::MacroKind kind, int k, int axis = 0)
{
    switch (kind) {
    case dx5::MacroKind::Float: return MacroParam(k);
    case dx5::MacroKind::Int: return IntParam(k);
    case dx5::MacroKind::Float3:
    case dx5::MacroKind::Int3: return Macro3Group(kind, k) + 1 + axis;
    }
    return P_INPUT;
}

constexpr int DiskId(int index)
{
    return index < P_F3_TOPIC ? index : index <= P_I3_TOPIC_END ? index + 71 : index - 84;
}
static_assert(P_F3_TOPIC == 37 && P_F3_TOPIC_END == 78 && P_I3_TOPIC == 79 && P_I3_TOPIC_END == 120);
static_assert(DiskId(P_F3_TOPIC) == 108 && DiskId(P_F3_TOPIC_END) == 149 &&
              DiskId(P_I3_TOPIC) == 150 && DiskId(P_I3_TOPIC_END) == 191);
static_assert(DiskId(MacroValueParam(dx5::MacroKind::Float3, 0, 0)) == 110 &&
              DiskId(MacroValueParam(dx5::MacroKind::Float3, 7, 2)) == 147);
static_assert(DiskId(MacroValueParam(dx5::MacroKind::Int3, 0, 0)) == 152 &&
              DiskId(MacroValueParam(dx5::MacroKind::Int3, 7, 2)) == 189);
static_assert(DiskId(MacroParam(0)) == 5 && DiskId(MacroParam(31)) == 36, "M1..M32 keep DupliX2-0005..0036 (design v4 8.1)");
static_assert(DiskId(P_MACRO_TOPIC_END) == 37 && P_GRAPH == 152 && DiskId(P_GRAPH) == 68 && DiskId(P_INT_TOPIC) == 69,
              "the parameter table of design v4 8.1");
static_assert(DiskId(IntParam(0)) == 70 && DiskId(IntParam(31)) == 101 && DiskId(P_INT_TOPIC_END) == 102 &&
                  DiskId(P_REVISION) == 103,
              "I1..I32 keep DupliX2-0070..0101 (design v5 4.4)");
static_assert(DiskId(P_CANVAS) == 105 && DiskId(P_OCCLUDE) == 106 && P_NUM == 192, "Rendering: DupliX2-0104..0107");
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
