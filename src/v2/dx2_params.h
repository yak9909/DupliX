// DupliX 2 (design v4, 8.1): the Effect Controls. Everything else is in the graph data (the Graph parameter),
// edited in the editor; the macros are what After Effects keys and drives with expressions.
//
// A parameter's index (its place in the Effect Controls, and its AEGP effect stream index) and its Disk ID (uu.id)
// differ since 11/30 evening: each macro has a small row with its name above it (the user), inserted between the
// macros, but the Disk IDs the parameters had before stay (DiskId below), and the name rows take new ones at the end.
// AE matches saved values and keys by Disk ID, and names a parameter's match name after it ("DupliX2-0005" is
// Macro 1): saved projects and expressions naming "Macro 3" or "DupliX2-0007" keep working; an expression that names
// a parameter by its index does not. Never change a Disk ID; new parameters take new Disk IDs.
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
    P_MACRO = 5,           // Macro 1's name row, Macro 1, Macro 2's name row, Macro 2, ... (MacroParam, MacroNameParam)
    P_MACRO_TOPIC_END = P_MACRO + 2 * kMacros,             // 69
    P_COLOR_TOPIC = P_MACRO_TOPIC_END + 1,                 // 70
    P_COLOR = P_COLOR_TOPIC + 1,                           // 71: Color Macro 1..8
    P_COLOR_TOPIC_END = P_COLOR + kColorMacros,            // 79
    P_POINT_TOPIC = P_COLOR_TOPIC_END + 1,                 // 80
    P_POINT = P_POINT_TOPIC + 1,                           // 81: Point Macro 1..8
    P_POINT_TOPIC_END = P_POINT + kPointMacros,            // 89
    P_LAYER_TOPIC = P_POINT_TOPIC_END + 1,                 // 90
    P_LAYER = P_LAYER_TOPIC + 1,                           // 91: Layer 1..8
    P_LAYER_TOPIC_END = P_LAYER + kLayers,                 // 99
    P_GRAPH = P_LAYER_TOPIC_END + 1,                       // 100: the graph data (Arbitrary Data)
    P_INT_TOPIC = P_GRAPH + 1,                             // 101 (design v5 4.4: appended)
    P_INT = P_INT_TOPIC + 1,                               // 102: Int Macro 1's name row, Int Macro 1, ... (IntParam, IntNameParam)
    P_INT_TOPIC_END = P_INT + 2 * kIntMacros,              // 166
    // the graph's revision, never shown: written with every graph write, because AE does not take a change of the
    // Arbitrary Data written by an AEGP as a reason to draw the frame again (a number's change it does: 11/29,
    // tests/ae/run_dx2_live.ps1)
    P_REVISION = P_INT_TOPIC_END + 1,                      // 167
    P_NUM
};
constexpr int MacroParam(int k) { return P_MACRO + 2 * k + 1; }
constexpr int MacroNameParam(int k) { return P_MACRO + 2 * k; }
constexpr int IntParam(int k) { return P_INT + 2 * k + 1; }
constexpr int IntNameParam(int k) { return P_INT + 2 * k; }
// the name row a parameter is (Macro / Int Macro k+1's), or false
inline bool NameRowOf(int index, bool* isInt, int* k)
{
    if (index > P_MACRO_TOPIC && index < P_MACRO_TOPIC_END && (index - P_MACRO) % 2 == 0)
        return *isInt = false, *k = (index - P_MACRO) / 2, true;
    if (index > P_INT_TOPIC && index < P_INT_TOPIC_END && (index - P_INT) % 2 == 0)
        return *isInt = true, *k = (index - P_INT) / 2, true;
    return false;
}

// The Disk ID of the parameter at `index`: the one it had before the name rows (Macro 1..32 0005..0036, the topics and
// rows after them 0037..0068, Int Macro 1..32 0070..0101, the revision 0103), the name rows 0104..0135 (Macro) and
// 0136..0167 (Int Macro).
constexpr int DiskId(int index)
{
    return index < P_MACRO                ? index
           : index < P_MACRO_TOPIC_END    ? ((index - P_MACRO) % 2 ? 5 : 104) + (index - P_MACRO) / 2
           : index <= P_INT_TOPIC          ? index - kMacros
           : index < P_INT_TOPIC_END      ? ((index - P_INT) % 2 ? 70 : 136) + (index - P_INT) / 2
           : index - kMacros - kIntMacros;
}
static_assert(DiskId(MacroParam(0)) == 5 && DiskId(MacroParam(31)) == 36 && DiskId(MacroNameParam(0)) == 104 &&
                  DiskId(MacroNameParam(31)) == 135, "Macro 1..32 keep DupliX2-0005..0036 (design v4 8.1)");
static_assert(DiskId(P_MACRO_TOPIC_END) == 37 && DiskId(P_GRAPH) == 68 && DiskId(P_INT_TOPIC) == 69,
              "the parameter table of design v4 8.1");
static_assert(DiskId(IntParam(0)) == 70 && DiskId(IntParam(31)) == 101 && DiskId(IntNameParam(31)) == 167 &&
                  DiskId(P_INT_TOPIC_END) == 102 && DiskId(P_REVISION) == 103 && P_NUM == 168,
              "Int Macro 1..32 keep DupliX2-0070..0101 (design v5 4.4)");

enum RenderMode { RM_3D_LAYERS = 1, RM_FAST = 2 };
constexpr const char* kRenderModeItems = "3D Layers|Fast (2D)";

}  // namespace dx2

#define DUPLIX2_MATCH_NAME "DupliX2"
