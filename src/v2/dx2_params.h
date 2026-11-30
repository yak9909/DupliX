// DupliX 2 (design v4, 8.1): the Effect Controls. Everything else is in the graph data (the Graph parameter),
// edited in the editor; the macros are what After Effects keys and drives with expressions.
//
// A parameter's index (its place in the Effect Controls, and its AEGP effect stream index) and its Disk ID (uu.id)
// differ since 11/30 night: the Macros and the Int Macros each start with a legend row (the macros' names, the user),
// but the Disk IDs the parameters had before stay (DiskId below), and the legends take new ones at the end.
// AE matches saved values and keys by Disk ID, and names a parameter's match name after it ("DupliX2-0005" is
// Macro 1): saved projects and expressions naming "Macro 3" or "DupliX2-0007" keep working; an expression that names
// a parameter by its index does not. Never change a Disk ID; new parameters take new Disk IDs (the name rows of
// 11/30 evening, never released, had 0104..0167: not used again).
#pragma once

#include "dxg5/graph.h"

namespace dx2 {

constexpr int kMacros = dx5::kNumMacros;            // 32
constexpr int kIntMacros = dx5::kNumIntMacros;      // 32
constexpr int kColorMacros = 8;
constexpr int kPointMacros = 8;
constexpr int kLayers = dx5::kNumLayers;            // 8

enum Param {
    P_INPUT = 0,
    P_OVERVIEW = 1,        // custom UI: Open Editor, a picture of the layout, the macros in use, the presets
    P_RENDER_MODE = 2,     // 3D Layers / Fast (2D)
    P_SEED = 3,
    P_MACRO_TOPIC = 4,
    P_MACRO_LEGEND = 5,    // custom UI: the names of the macros in use
    P_MACRO = 6,           // Macro 1..32
    P_MACRO_TOPIC_END = P_MACRO + kMacros,                 // 38
    P_COLOR_TOPIC = P_MACRO_TOPIC_END + 1,                 // 39
    P_COLOR = P_COLOR_TOPIC + 1,                           // 40: Color Macro 1..8
    P_COLOR_TOPIC_END = P_COLOR + kColorMacros,            // 48
    P_POINT_TOPIC = P_COLOR_TOPIC_END + 1,                 // 49
    P_POINT = P_POINT_TOPIC + 1,                           // 50: Point Macro 1..8
    P_POINT_TOPIC_END = P_POINT + kPointMacros,            // 58
    P_LAYER_TOPIC = P_POINT_TOPIC_END + 1,                 // 59
    P_LAYER = P_LAYER_TOPIC + 1,                           // 60: Layer 1..8
    P_LAYER_TOPIC_END = P_LAYER + kLayers,                 // 68
    P_GRAPH = P_LAYER_TOPIC_END + 1,                       // 69: the graph data (Arbitrary Data)
    P_INT_TOPIC = P_GRAPH + 1,                             // 70 (design v5 4.4: appended)
    P_INT_LEGEND = P_INT_TOPIC + 1,                        // 71: custom UI, as P_MACRO_LEGEND
    P_INT = P_INT_LEGEND + 1,                              // 72: Int Macro 1..32
    P_INT_TOPIC_END = P_INT + kIntMacros,                  // 104
    // the graph's revision, never shown: written with every graph write, because AE does not take a change of the
    // Arbitrary Data written by an AEGP as a reason to draw the frame again (a number's change it does: 11/29,
    // tests/ae/run_dx2_live.ps1)
    P_REVISION = P_INT_TOPIC_END + 1,                      // 105
    P_NUM
};
constexpr int MacroParam(int k) { return P_MACRO + k; }
constexpr int IntParam(int k) { return P_INT + k; }

// The Disk ID of the parameter at `index`: the one it had before the legends (Macro 1..32 0005..0036, the topics and
// rows after them 0037..0069, Int Macro 1..32 0070..0101, the revision 0103), the legends 0168 (Macro) and 0169 (Int).
constexpr int DiskId(int index)
{
    return index < P_MACRO_LEGEND   ? index
           : index == P_MACRO_LEGEND ? 168
           : index <= P_INT_TOPIC    ? index - 1
           : index == P_INT_LEGEND   ? 169
           : index - 2;
}
static_assert(DiskId(MacroParam(0)) == 5 && DiskId(MacroParam(31)) == 36,
              "Macro 1..32 keep DupliX2-0005..0036 (design v4 8.1)");
static_assert(DiskId(P_MACRO_TOPIC_END) == 37 && DiskId(P_GRAPH) == 68 && DiskId(P_INT_TOPIC) == 69,
              "the parameter table of design v4 8.1");
static_assert(DiskId(IntParam(0)) == 70 && DiskId(IntParam(31)) == 101 && DiskId(P_INT_TOPIC_END) == 102 &&
                  DiskId(P_REVISION) == 103 && P_NUM == 106,
              "Int Macro 1..32 keep DupliX2-0070..0101 (design v5 4.4)");

enum RenderMode { RM_3D_LAYERS = 1, RM_FAST = 2 };
constexpr const char* kRenderModeItems = "3D Layers|Fast (2D)";

// The legend's look, while the user chooses (11/30 night): DUPLIX2_LEGEND_STYLE = a (one line in a title row),
// b (a list), c (two columns), d (chips); unset = a. Read at PARAMS_SETUP (the row's kind and height) and when drawing.
char LegendStyle();
int LegendHeight(char style);  // 0: a title row (PF_PUI_TOPIC)

}  // namespace dx2

#define DUPLIX2_MATCH_NAME "DupliX2"
