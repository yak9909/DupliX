// Plan E Task 3: the node table and the graph (containers and the wires allowed across them).
#include <string>

#include "dxg6/graph.h"
#include "dxg6/nodes.h"
#include "test.h"

using namespace dx5;

TEST(defs_cover_the_table)
{
    const char* names[] = {
        // geometry
        "points", "ident", "repeat", "place", "merge", "flatten", "map", "iterate", "set_attr", "delete", "pick",
        "set_layer", "output",
        // sources
        "layer", "layer_range",
        // values
        "expr", "attr", "time", "random_seed", "origin", "macro", "int_macro", "f3_macro", "random", "layer_set",
        "index_table", "weighted_random", "affine", "decompose", "math", "vmath", "compare", "boolmath", "rotmath",
        "xform", "combine_xyz", "separate_xyz", "at", "rank", "accumulate", "bounds", "reduce",
        // inside a group's body
        "param",
        // built-in groups
        "grid", "circle", "line", "polar", "fibonacci", "sphere", "point", "modify", "rotate", "scale", "move", "fade",
        "orbit", "align_outward"};
    for (const char* n : names) {
        const NodeDef* d = FindDef(n);
        if (!d) std::printf("  missing def: %s\n", n);
        CHECK(d != nullptr);
    }
    CHECK(FindDef("store") == nullptr);
    CHECK(FindDef("each") == nullptr);
    CHECK(FindDef("set_position") == nullptr);
    CHECK(FindDef("capture") == nullptr);

    // containers and the units that take seed:
    CHECK(FindDef("map")->container && FindDef("iterate")->container && FindDef("merge")->container);
    CHECK(!FindDef("points")->container);
    CHECK(FindDef("random")->usesSeed && FindDef("weighted_random")->usesSeed);
    CHECK(!FindDef("points")->usesSeed);
    CHECK(FindDef("random")->Input("seed") >= 0);
    // the layer sources give a Layer
    CHECK(FindDef("layer")->outputs.size() == 1 && FindDef("layer")->outputs[0].type == Type::Layer);
    CHECK(FindDef("layer_range")->outputs[0].type == Type::Layer);
    // Rotate and Scale lost their pivot (D45)
    CHECK(FindDef("rotate")->Input("pivot") < 0);
    CHECK(FindDef("scale")->Input("pivot") < 0);
    // the geometry input is named geometry
    CHECK(FindDef("set_attr")->Input("geometry") == 0);
}

TEST(link_value_into_container_only)
{
    Graph g;
    const uint32_t out = AddNode(g, "output", 0, 0);
    const uint32_t map = AddNode(g, "map", 0, 0);
    const uint32_t bodyExpr = AddNode(g, "expr", 0, 0);
    const uint32_t innerExpr = AddNode(g, "expr", 0, 0, map, 0);
    const uint32_t innerPoints = AddNode(g, "points", 0, 0, map, 0);
    CHECK(g.Find(innerPoints)->owner == map);
    CHECK(g.Find(innerPoints)->lane == 0);

    CHECK(LinkAllowed(g, bodyExpr, innerPoints));    // value: from outside into the map
    CHECK(!LinkAllowed(g, innerExpr, out));          // value: out of the map
    CHECK(!LinkAllowed(g, innerPoints, out));        // geometry: across containers
    CHECK(LinkAllowed(g, map, out));                 // geometry: in the same container
    CHECK(LinkAllowed(g, innerExpr, innerPoints));   // value: in the same container

    // merge lanes: a geometry wire stays in its lane, a value from the body reaches into any lane
    const uint32_t merge = AddNode(g, "merge", 0, 0);
    const uint32_t a = AddNode(g, "points", 0, 0, merge, 0);
    const uint32_t b = AddNode(g, "points", 0, 0, merge, 1);
    const uint32_t a2 = AddNode(g, "flatten", 0, 0, merge, 0);
    CHECK(LinkAllowed(g, a, a2));
    CHECK(!LinkAllowed(g, b, a2));
    CHECK(LinkAllowed(g, bodyExpr, b));
    // a value from inside lane 1 is not read in lane 0
    const uint32_t laneExpr = AddNode(g, "expr", 0, 0, merge, 1);
    CHECK(!LinkAllowed(g, laneExpr, a));
    // a value from the body into a map nested in a lane
    const uint32_t nested = AddNode(g, "map", 0, 0, merge, 1);
    const uint32_t deep = AddNode(g, "points", 0, 0, nested, 0);
    CHECK(LinkAllowed(g, bodyExpr, deep));
    CHECK(LinkAllowed(g, laneExpr, deep));
    CHECK(!LinkAllowed(g, laneExpr, a2));
}

TEST(candidate_merge_is_a_merge_not_fan)
{
    Node m;
    m.type = "merge";
    CHECK(IsCandidateMerge(m));
    m.fan = true;
    CHECK(!IsCandidateMerge(m));
    Node p;
    p.type = "points";
    CHECK(!IsCandidateMerge(p));
}
