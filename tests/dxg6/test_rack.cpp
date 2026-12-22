// Plan F4a: the rack's units from the graph (design 08 "作り", "入れ子のラック", "グループ", "ユニットの一覧"): one rack, the
// lanes of a Merge, Map and Iterate nested, text units for the calls it cannot show.
#include <string>
#include <vector>

#include "dxg6/edit.h"
#include "dxg6/rack2.h"
#include "helpers.h"
#include "test.h"

using namespace dx5;

namespace {

using K = RackUnit::Kind;

uint32_t TypeId(const Graph& g, const std::string& type, int nth = 0)
{
    for (const Node& n : g.nodes)
        if (n.type == type && nth-- == 0) return n.id;
    return 0;
}

std::vector<K> Kinds(const std::vector<RackUnit>& units)
{
    std::vector<K> k;
    for (const RackUnit& u : units) k.push_back(u.kind);
    return k;
}

std::vector<std::string> Names(const std::vector<RackUnit>& units)
{
    std::vector<std::string> k;
    for (const RackUnit& u : units) k.push_back(u.name);
    return k;
}

const RackUnit* Named(const std::vector<RackUnit>& units, const std::string& name)
{
    for (const RackUnit& u : units)
        if (u.name == name) return &u;
    return nullptr;
}

}  // namespace

TEST(rack_body_units)
{
    const Graph g = Read("merge(layer[0], layer[1]) |> grid(count_x: 3, count_y: 1) |> rotate(rotation: vec(0, 0, 30));");
    const auto u = RackModel(g);
    CHECK((Kinds(u) == std::vector<K>{K::Merge, K::Placement, K::Call}));
    if (u.size() != 3) return;
    // the candidates are a Merge's lanes, a Layer each (D52)
    CHECK(u[0].node == TypeId(g, "merge") && u[0].name == "Merge" && u[0].lanes.size() == 2);
    for (const auto& lane : u[0].lanes) CHECK((Names(lane) == std::vector<std::string>{"Layer"}) && lane[0].kind == K::Layer);
    CHECK(u[1].name == "Grid" && u[1].depth == 1);
    CHECK(u[2].name == "Rotate" && u[2].depth == 0);
    const auto& gf = u[1].fields;
    CHECK(gf.size() == 4);
    if (gf.size() == 4) {
        CHECK(gf[0].input == "count_x" && gf[0].label == "Count X" && gf[0].axis == -1);
        CHECK(gf[1].input == "count_y" && gf[2].input == "spacing_x" && gf[3].input == "spacing_y");
    }
    const auto& rf = u[2].fields;
    CHECK(rf.size() == 5);
    if (rf.size() == 5) {
        CHECK(rf[0].input == "rotation" && rf[0].axis == 0 && rf[1].axis == 1 && rf[2].axis == 2);
        CHECK(rf[3].input == "local" && !rf[3].selection);
        CHECK(rf[4].input == "selection" && rf[4].selection);
    }
}

TEST(rack_this_layer_implicit)
{
    // nothing at the head: the current layer, implicitly, and no Layer unit (D51)
    const auto a = RackModel(Read("grid();"));
    CHECK((Kinds(a) == std::vector<K>{K::Placement}));
    const Graph t = Read("layer |> grid();");
    const auto c = RackModel(t);
    CHECK((Kinds(c) == std::vector<K>{K::Layer, K::Placement}));
    if (!c.empty()) CHECK(c[0].node == TypeId(t, "layer"));
    const Graph g = Read("layer[2] |> grid();");
    const auto b = RackModel(g);
    CHECK((Kinds(b) == std::vector<K>{K::Layer, K::Placement}));
    if (!b.empty()) CHECK(b[0].node == TypeId(g, "layer"));
}

TEST(rack_merge_lanes)
{
    const Graph g = Read("grid() |> merge(ident, circle(count: 3)) |> circle(count: 4);");
    const auto u = RackModel(g);
    CHECK((Kinds(u) == std::vector<K>{K::Placement, K::Merge, K::Placement}));
    if (u.size() != 3) return;
    CHECK(u[1].node == TypeId(g, "merge") && u[1].name == "Merge");
    CHECK(u[1].lanes.size() == 2);
    if (u[1].lanes.size() == 2) {
        CHECK((Names(u[1].lanes[0]) == std::vector<std::string>{"Ident"}));
        CHECK((Names(u[1].lanes[1]) == std::vector<std::string>{"Circle"}));
    }
    CHECK((Names(RackChainUnits(g, TypeId(g, "merge"), 1)) == std::vector<std::string>{"Circle"}));
}

TEST(rack_lane_layers)
{
    const Graph g = Read("grid() |> merge(layer[0] |> points(2), ident);");
    const auto u = RackModel(g);
    CHECK((Kinds(u) == std::vector<K>{K::Placement, K::Merge}));
    if (u.size() != 2 || u[1].lanes.size() != 2) { CHECK(false); return; }
    CHECK((Kinds(u[1].lanes[0]) == std::vector<K>{K::Layer, K::Placement}));
    if (!u[1].lanes[0].empty()) CHECK(u[1].lanes[0][0].node == TypeId(g, "layer"));
    CHECK((Kinds(u[1].lanes[1]) == std::vector<K>{K::Placement}));
}

TEST(rack_candidate_merge_with_chains)
{
    const Graph g = Read("merge(layer[0] |> points(2), points(2));");
    const auto u = RackModel(g);
    CHECK((Kinds(u) == std::vector<K>{K::Merge}));
    if (u.size() != 1) return;
    CHECK(u[0].lanes.size() == 2);
    if (u[0].lanes.size() != 2) return;
    CHECK((Kinds(u[0].lanes[0]) == std::vector<K>{K::Layer, K::Placement}));
    CHECK((Kinds(u[0].lanes[1]) == std::vector<K>{K::Placement}));
}

TEST(rack_map_each_copy)
{
    const auto u = RackModel(Read("circle(count: 4) |> map(rotate(rotation: vec(0, 0, 30)) |> points(2));"));
    CHECK((Kinds(u) == std::vector<K>{K::Placement, K::Map}));
    if (u.size() != 2 || u[1].lanes.size() != 1) { CHECK(false); return; }
    const auto& in = u[1].lanes[0];
    CHECK((Names(in) == std::vector<std::string>{"Rotate", "Points"}));
    if (in.size() == 2) CHECK(in[0].eachCopy && !in[1].eachCopy);
    const auto& f = u[1].fields;
    CHECK(f.size() == 3);
    if (f.size() == 3) CHECK(f[0].input == "#level" && f[1].input == "order" && f[2].input == "selection" && f[2].selection);
}

TEST(rack_map_level_label)
{
    const Graph a = Read("grid() |> circle(count: 4) |> map(level: 2, rotate());");
    CHECK(RackLevelLabel(a, TypeId(a, "map")) == "Grid");
    const Graph b = Read("grid() |> circle(count: 4) |> map(rotate());");
    CHECK(RackLevelLabel(b, TypeId(b, "map")) == "Circle");
    const Graph c = Read("map(rotate());");
    CHECK(RackLevelLabel(c, TypeId(c, "map")) == "");
}

TEST(rack_iterate)
{
    const auto u = RackModel(Read("grid() |> iterate(count: 4, move(position: vec(10, 0, 0)));"));
    CHECK((Kinds(u) == std::vector<K>{K::Placement, K::Iterate}));
    if (u.size() != 2) return;
    CHECK(u[1].fields.size() == 1 && u[1].fields[0].input == "count");
    CHECK(u[1].lanes.size() == 1 && Names(u[1].lanes[0]) == std::vector<std::string>{"Move"});
}

TEST(rack_nested_containers)
{
    const auto u = RackModel(Read("grid() |> merge(ident, map(iterate(count: 2, move())));"));
    CHECK((Kinds(u) == std::vector<K>{K::Placement, K::Merge}));
    if (u.size() != 2 || u[1].lanes.size() != 2) { CHECK(false); return; }
    const auto& lane = u[1].lanes[1];
    CHECK((Kinds(lane) == std::vector<K>{K::Map}));
    if (lane.size() != 1 || lane[0].lanes.size() != 1) { CHECK(false); return; }
    CHECK((Kinds(lane[0].lanes[0]) == std::vector<K>{K::Iterate}));
    if (lane[0].lanes[0].size() != 1 || lane[0].lanes[0][0].lanes.size() != 1) { CHECK(false); return; }
    CHECK((Names(lane[0].lanes[0][0].lanes[0]) == std::vector<std::string>{"Move"}));
}

TEST(rack_text_units)
{
    Graph g = Read("grid() |> fade(opacity: 50);");
    const uint32_t fade = TypeId(g, "fade");
    const uint32_t m = AddNodeAt(g, "math", -300, 0);
    std::string why;
    CHECK(Connect(g, m, 0, fade, "opacity", &why));
    auto u = RackModel(g);
    CHECK((Kinds(u) == std::vector<K>{K::Placement, K::Text}));
    if (u.size() == 2) {
        CHECK(u[1].node == fade && u[1].text == RackStepCode(g, fade));
        CHECK(u[1].text.rfind("fade(", 0) == 0);
    }
    // a named value, or a macro, is a field
    CHECK((Kinds(RackModel(Read("a = 50;\ngrid() |> fade(opacity: a);"))) == std::vector<K>{K::Placement, K::Call}));
    Graph h = Read("grid() |> fade(opacity: 50);");
    CHECK(LinkMacro(h, TypeId(h, "fade"), "opacity", false, 2));
    CHECK((Kinds(RackModel(h)) == std::vector<K>{K::Placement, K::Call}));
    // two geometry inputs
    const auto p = RackModel(Read("grid() |> place(template: circle(count: 3));"));
    CHECK(!p.empty() && p.back().kind == K::Text);
}

TEST(rack_shared_step_is_text)
{
    Graph g = Read("grid() |> rotate();");
    const uint32_t grid = TypeId(g, "grid");
    const uint32_t mv = AddNodeAt(g, "move", 0, 300);
    std::string why;
    CHECK(Connect(g, grid, 0, mv, "geometry", &why));
    const auto u = RackModel(g);
    CHECK((Kinds(u) == std::vector<K>{K::Text, K::Call}));
    if (!u.empty()) CHECK(u[0].node == grid);
}

TEST(rack_pick_formula_and_layer_range_are_text)
{
    const auto u = RackModel(Read("merge(layer[0], layer[1]) |> grid() |> pick(@index % 2);"));
    CHECK((Kinds(u) == std::vector<K>{K::Merge, K::Placement, K::Text}));
    // layer_range is written in the code only (D52)
    const auto s = RackModel(Read("layer_range(0, count: 2) |> grid();"));
    CHECK((Kinds(s) == std::vector<K>{K::Text, K::Placement}));
}

TEST(rack_set_attributes)
{
    const Graph g = Read("grid() |> @{ @x = @index * 10 };");
    const auto u = RackModel(g);
    CHECK((Kinds(u) == std::vector<K>{K::Placement, K::Call}));
    if (u.size() != 2) return;
    // the rows are the node's inputs "@<attribute>" (D56)
    const Node* s = g.Find(u[1].node);
    CHECK(u[1].name == "Set Attributes" && s && s->In("@x") && s->In("@x")->expr == "@index * 10");
    CHECK(u[1].fields.size() == 1 && u[1].fields[0].selection);
}

TEST(rack_flatten)
{
    const Graph g = Read("grid() |> circle(count: 2) |> flatten(levels: 1..2);");
    const auto u = RackModel(g);
    CHECK((Kinds(u) == std::vector<K>{K::Placement, K::Placement, K::Call}));
    if (u.size() != 3) return;
    CHECK(u[2].name == "Flatten" && u[2].depth == -1 && u[2].text == g.Find(TypeId(g, "flatten"))->level);
    CHECK(!u[2].text.empty());
}

TEST(rack_group_units)
{
    const Graph g = Read("ring = (count: 6) => circle(count: count) |> rotate(rotation: vec(0, 0, 15));\nring(count: 6);");
    const auto u = RackModel(g);
    CHECK((Kinds(u) == std::vector<K>{K::Placement}));
    if (u.size() != 1) return;
    CHECK(u[0].name == "ring" && u[0].depth == 1 && u[0].canOpen);
    Graph body;
    bool readOnly = true;
    const auto b = RackGroupBody(g, u[0].node, &body, &readOnly);
    CHECK((Names(b) == std::vector<std::string>{"Circle", "Rotate"}));
    CHECK(!readOnly);
    const Graph r = Read("grid() |> rotate();");
    const auto rb = RackGroupBody(r, TypeId(r, "rotate"), nullptr, &readOnly);
    CHECK(readOnly && !rb.empty());
}

TEST(rack_group_depth)
{
    const Graph g = Read("tilt = () => rotate();\na = () => circle();\nb = () => a() |> grid();\nb() |> tilt();");
    const auto u = RackModel(g);
    const RackUnit* b = Named(u, "b");
    const RackUnit* t = Named(u, "tilt");
    CHECK(b && b->kind == K::Placement && b->depth == 1);
    CHECK(t && t->kind == K::Group && t->depth == 0 && t->canOpen);
}

// ---- final review of plan F4a ----

TEST(rack_map_each_copy_counts_the_head)
{
    // I1: a Layer value at the head of a map's chain works inside each copy, so everything below it does too
    const auto u = RackModel(Read("circle(count: 4) |> map(layer[0] |> rotate());"));
    CHECK(u.size() == 2 && u[1].lanes.size() == 1 && u[1].lanes[0].size() == 2);
    if (u.size() == 2 && u[1].lanes.size() == 1 && u[1].lanes[0].size() == 2) CHECK(!u[1].lanes[0][1].eachCopy);
}

TEST(rack_group_depth_through_containers)
{
    // I2: a map's depth is its chain's, a merge's its lanes'
    const RackUnit* a = Named(RackModel(Read("g = () => map(points(2));\ncircle() |> g();")), "g");
    CHECK(a && a->kind == K::Placement && a->depth == 1);
    const auto mu = RackModel(Read("g = () => merge(points(2), circle());\ngrid() |> g();"));
    const RackUnit* b = Named(mu, "g");
    CHECK(b && b->kind == K::Placement && b->depth == 1);
}

TEST(rack_level_label_past_containers)
{
    // I3: a map or iterate that adds levels upstream: no name rather than a wrong one
    const Graph a = Read("grid() |> iterate(count: 2, circle()) |> map(rotate());");
    CHECK(RackLevelLabel(a, TypeId(a, "map")) == "");
    const Graph b = Read("grid() |> map(circle()) |> map(level: 2, rotate());");
    CHECK(RackLevelLabel(b, TypeId(b, "map", 1)) == "" || RackLevelLabel(b, TypeId(b, "map", 1)) == "Circle");
    CHECK(RackLevelLabel(b, TypeId(b, "map", 1)) != "Grid");
}

TEST(rack_lane_from_source_group)
{
    // a user's group whose body starts from a source, as a lane (the reader puts the call before the merge)
    const Graph g = Read("two = () => merge(layer[0], layer[1]);\nmerge(two(), layer[2]) |> grid();");
    const auto u = RackModel(g);
    CHECK((Kinds(u) == std::vector<K>{K::Merge, K::Placement}));
    if (u.empty() || u[0].lanes.size() != 2) { CHECK(false); return; }
    CHECK((Names(u[0].lanes[0]) == std::vector<std::string>{"two"}));
    CHECK((Names(u[0].lanes[1]) == std::vector<std::string>{"Layer"}));
}

// ---- plan G3b1 Task 4: where a group call's Seed reaches (08 "Seed") ----
namespace {
uint32_t CallOf(const Graph& g, const std::string& type)
{
    for (const Node& n : g.nodes)
        if (n.type == type) return n.id;
    return 0;
}
// the types of the body's nodes the call's Seed reaches
std::vector<std::string> ReaderTypes(const Graph& g, uint32_t call)
{
    Graph body;
    RackGroupBody(g, call, &body);
    std::vector<std::string> out;
    for (uint32_t id : GroupSeedReaders(g, call))
        if (const Node* n = body.Find(id)) out.push_back(n->type);
    return out;
}
}  // namespace

TEST(group_seed_readers_random_node)
{
    const Graph g = Read("g = (seed: 0) => grid() |> @{ @opacity = random(seed: 3) * 100 };\ng(seed: 5);");
    CHECK((ReaderTypes(g, CallOf(g, "g")) == std::vector<std::string>{"set_attr"}));
}

TEST(group_seed_readers_nested)
{
    const Graph g = Read("inner = (seed: 0) => grid() |> @{ @opacity = random() * 100 };\n"
                         "outer = (seed: 0) => inner() |> move(position: vec(10, 0, 0));\nouter(seed: 2);");
    CHECK((ReaderTypes(g, CallOf(g, "outer")) == std::vector<std::string>{"inner"}));
}

TEST(group_seed_readers_none)
{
    const Graph g = Read("g = (seed: 0) => grid() |> move(position: vec(10, 0, 0));\ng(seed: 5);");
    CHECK(GroupSeedReaders(g, CallOf(g, "g")).empty());
    // a group without a Seed, and a node that is not a call: nothing
    const Graph h = Read("h = () => grid() |> @{ @opacity = random() * 100 };\nh();");
    CHECK(GroupSeedReaders(h, CallOf(h, "h")).empty());
    CHECK(GroupSeedReaders(h, h.OutputNode()->id).empty());
}

TEST(group_seed_readers_in_map)
{
    const Graph g = Read("g = (seed: 0) => grid() |> map(@{ @opacity = random() * 100 });\ng(seed: 5);");
    CHECK((ReaderTypes(g, CallOf(g, "g")) == std::vector<std::string>{"set_attr"}));
}

// ---- plan G3b1 Task 5: a group edit that changes how a map applies its units (08 "掛け方が変わったとき") ----
TEST(map_apply_changed_by_group_edit)
{
    Graph g = Read("g = () => rotate(rotation: vec(0, 0, 30));\ncircle(count: 4) |> map(g());");
    const uint32_t call = CallOf(g, "g");
    const std::vector<RackUnit> top = RackModel(g);
    CHECK(top.size() >= 2 && top.back().kind == RackUnit::Map && top.back().lanes.size() == 1 &&
          !top.back().lanes[0].empty() && top.back().lanes[0].back().eachCopy);
    // the body takes a unit that adds a level: the call now writes inside each copy
    const Graph other = Read("g = () => points(2) |> rotate(rotation: vec(0, 0, 30));\ncircle(count: 4) |> map(g());");
    Graph body;
    bool readOnly = false;
    CHECK(OpenGroup(other, CallOf(other, "g"), &body, &readOnly));
    const Graph before = g;
    std::string why;
    CHECK(SetGroupBody(g, "g", body, &why));
    const auto changed = MapApplyChanged(before, g);
    CHECK(changed.size() == 1 && changed[0].group.empty() && changed[0].node == call && !changed[0].eachCopy);
    CHECK(MapApplyChanged(g, g).empty());
}

TEST(map_apply_unchanged)
{
    Graph g = Read("g = () => rotate(rotation: vec(0, 0, 30));\ncircle(count: 4) |> map(g());");
    const Graph other = Read("g = () => rotate(rotation: vec(0, 0, 45));\ncircle(count: 4) |> map(g());");
    Graph body;
    bool readOnly = false;
    CHECK(OpenGroup(other, CallOf(other, "g"), &body, &readOnly));
    const Graph before = g;
    std::string why;
    CHECK(SetGroupBody(g, "g", body, &why));
    CHECK(MapApplyChanged(before, g).empty());
}

// G3b1 final review M3: whether a group call's Seed changes what is drawn (08 "この Seed はどこにも効きません"), by
// evaluating with two Seeds: copy ids a random value reads after the call count too
TEST(group_seed_changes_draw)
{
    const Graph after = Read("h = (seed: 0) => grid(count_x: 3, count_y: 1);\nh(seed: 3) |> @{ @opacity = random() };");
    CHECK(GroupSeedChangesDraw(after, CallOf(after, "h"), TestCtx()));
    const Graph none = Read("h = (seed: 0) => grid(count_x: 3, count_y: 1);\nh(seed: 3);");
    CHECK(!GroupSeedChangesDraw(none, CallOf(none, "h"), TestCtx()));
    const Graph inside = Read("g = (seed: 0) => grid() |> @{ @opacity = random(seed: 3) };\ng(seed: 5);");
    CHECK(GroupSeedChangesDraw(inside, CallOf(inside, "g"), TestCtx()));
    CHECK(!GroupSeedChangesDraw(inside, inside.OutputNode()->id, TestCtx()));  // not a call with a Seed
}

// G3b1 final review M2: a map in another group's body counts too (G3b2 Task 2)
TEST(map_apply_changed_in_group_body)
{
    Graph g = Read("g = () => rotate(rotation: vec(0, 0, 30));\nk = () => circle(count: 4) |> map(g());\nk();");
    const Graph other = Read("g = () => points(2) |> rotate(rotation: vec(0, 0, 30));\nk = () => circle(count: 4) |> map(g());\nk();");
    bool readOnly = false;
    // g's body from `other`: open k's body there and the g call in it
    Graph kBody;
    CHECK(OpenGroup(other, CallOf(other, "k"), &kBody, &readOnly));
    Graph gBody;
    CHECK(OpenGroup(kBody, CallOf(kBody, "g"), &gBody, &readOnly));
    const Graph before = g;
    std::string why;
    CHECK(SetGroupBody(g, "g", gBody, &why));
    const auto changed = MapApplyChanged(before, g);
    Graph kNow;
    CHECK(OpenGroup(g, CallOf(g, "k"), &kNow, &readOnly));
    CHECK(changed.size() == 1 && changed[0].group == "k" && changed[0].node == CallOf(kNow, "g") &&
          !changed[0].eachCopy);
}
