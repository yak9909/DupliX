// The inputs' display labels and the macros' titles (Rack design 6).
#include <string>

#include "dxg5/edit.h"
#include "dxg5/nodes.h"
#include "test.h"

using namespace dx5;

namespace {
std::string LabelOf(const char* type, const char* input)
{
    const NodeDef* d = FindDef(type);
    if (!d) return "?no def";
    const int k = d->Input(input);
    if (k < 0) return "?no input";
    return InputLabel(d->inputs[k]);
}
}  // namespace

TEST(labels_inputs)
{
    CHECK(LabelOf("grid", "count_x") == "Count X");
    CHECK(LabelOf("grid", "count_y") == "Count Y");
    CHECK(LabelOf("grid", "spacing_x") == "Spacing X");
    CHECK(LabelOf("grid", "spacing_y") == "Spacing Y");
    CHECK(LabelOf("set_rotation", "selection") == "Selection");
    CHECK(LabelOf("circle", "start_angle") == "Start Angle");
    CHECK(LabelOf("set_position", "position") == "Position");
    CHECK(LabelOf("transform", "rotation") == "Rotation");
}

// a macro dropped on the canvas or picked in Input > Macro > M3: a new node there, also when one exists
TEST(labels_place_macro_node)
{
    Graph g;
    const uint32_t a = PlaceMacroNode(g, false, 2, 10, 20);
    const uint32_t b = PlaceMacroNode(g, false, 2, 300, 40);
    const uint32_t c = PlaceMacroNode(g, true, 0, 0, 0);
    CHECK(a && b && c && a != b);
    CHECK(g.Find(a)->type == "macro" && g.Find(a)->setting == 3);
    CHECK(g.Find(b)->setting == 3 && g.Find(b)->x == 300 && g.Find(b)->y == 40);
    CHECK(g.Find(c)->type == "int_macro" && g.Find(c)->setting == 1);
    CHECK(g.Find(a)->key != g.Find(b)->key);
    CHECK(PlaceMacroNode(g, false, 32, 0, 0) == 0);  // no Macro 33
}

TEST(labels_macro_titles)
{
    CHECK(MacroTitle(false, 2, "Spacing") == "M2 (Spacing)");
    CHECK(MacroTitle(true, 2, "Rows") == "I2 (Rows)");
    CHECK(MacroTitle(true, 2, "") == "I2");
    CHECK(MacroTitle(false, 32, "") == "M32");
}
