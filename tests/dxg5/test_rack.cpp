// The rack view's rows and operations (design v5 14, 20.4.1; dx5_rack.cpp).
#include <algorithm>
#include <cmath>
#include <string>
#include <vector>

#include "dxg5/edit.h"
#include "dxg5/eval.h"
#include "dxg5/lang.h"
#include "test.h"

using namespace dx5;

namespace {

EvalContext CtxS()
{
    EvalContext c;
    c.macro = [](int k, double) { return MacroDefault(k); };
    c.intMacro = [](int k, double) { return IntMacroDefault(k); };
    return c;
}

bool Code(Graph* g, const std::string& code)
{
    std::vector<Diag> errs, notes;
    if (ApplyCode(*g, code, &errs, &notes)) return true;
    std::printf("  cannot read: %s\n", errs.empty() ? "?" : errs[0].msg.c_str());
    return false;
}

// "key key ...", a branch's first row as "[key", a collapsed one as "(key)"
std::string Rows(const Graph& g)
{
    std::string s;
    for (const RackRow& r : RackRows(g)) {
        const Node* n = g.Find(r.node);
        std::string k = n ? n->key : "?";
        if (r.collapsedGraph) k = "(" + k + ")";
        if (r.branchOf) k = "[" + k;
        if (r.depth) k = std::to_string(r.depth) + k;
        s += (s.empty() ? "" : " ") + k;
    }
    return s;
}

const Node* OfType(const Graph& g, const std::string& type)
{
    for (const Node& n : g.nodes)
        if (n.type == type) return &n;
    return nullptr;
}

}  // namespace

TEST(rack_rows_default)
{
    const Graph g = DefaultPreset().graph;
    CHECK(Rows(g) == "g s output1" || Rows(g) == "g s out");
    std::printf("  rows: %s\n", Rows(g).c_str());
    CHECK(RackRows(Graph{}).empty());
}

TEST(rack_rows_branch_and_shared)
{
    Graph g;
    CHECK(Code(&g, "a = grid(count: vec(2, 2, 1), spacing: vec(10, 10, 100))\n"
        "b = circle(count: 3, radius: 20)\n"
        "m = merge(a, b)\n"
        "output(m)\n"));
    const std::vector<RackRow> rows = RackRows(g);
    CHECK(rows.size() == 4);
    if (rows.size() == 4) {
        CHECK(g.Find(rows[0].node)->key == "a" && rows[0].depth == 0);
        CHECK(g.Find(rows[1].node)->key == "m");
        CHECK(g.Find(rows[2].node)->key == "b" && rows[2].depth == 1 && rows[2].branchOf == rows[1].node && rows[2].branchInput == "b");
        CHECK(g.Find(rows[3].node)->type == "output");
    }
    // one output read twice: from there up is one row that opens the node view
    Graph h;
    CHECK(Code(&h, "h = grid(count: vec(2, 2, 1), spacing: vec(10, 10, 100))\n"
        "a = set_opacity(h, 0.5)\n"
        "b = set_opacity(h, 1)\n"
        "m = merge(a, b)\n"
        "output(m)\n"));
    std::printf("  shared: %s\n", Rows(h).c_str());
    const std::vector<RackRow> hr = RackRows(h);
    CHECK(hr.size() == 6);
    if (hr.size() == 6) {
        CHECK(hr[0].collapsedGraph && h.Find(hr[0].node)->key == "h");
        CHECK(h.Find(hr[1].node)->key == "a" && h.Find(hr[2].node)->key == "m");
        CHECK(hr[3].collapsedGraph && hr[3].depth == 1);
        CHECK(h.Find(hr[4].node)->key == "b" && hr[4].depth == 1);
    }
}

TEST(rack_insert_move_remove)
{
    Graph g = DefaultPreset().graph;
    const std::string code0 = GraphToCode(g);
    const size_t n0 = Evaluate(g, CtxS()).elements.size();
    const uint32_t s = g.FindKey("s")->id;
    std::string why;
    const uint32_t r = RackInsertAfter(g, s, "set_opacity", &why);
    CHECK(r != 0);
    CHECK(g.Find(r) && g.Find(r)->key == "s_set_opacity");
    std::printf("  inserted: %s\n", Rows(g).c_str());
    const std::vector<RackRow> rows = RackRows(g);
    CHECK(rows.size() == 4 && rows[2].node == r);
    CHECK(Evaluate(g, CtxS()).elements.size() == n0);
    // up: g, s_set_opacity, s
    CHECK(RackMove(g, r, -1, &why));
    const std::vector<RackRow> up = RackRows(g);
    CHECK(up.size() == 4 && up[1].node == r && up[2].node == s);
    CHECK(Evaluate(g, CtxS()).elements.size() == n0);
    // the grid has no row above it to swap with (a generator with nothing in its elm)
    CHECK(!RackMove(g, g.FindKey("g")->id, -1, &why));
    // down again, then out: the code is what it was
    CHECK(RackMove(g, r, +1, &why));
    CHECK(RackRows(g)[2].node == r);
    CHECK(RackRemove(g, r, &why));
    CHECK(GraphToCode(g) == code0);
    if (GraphToCode(g) != code0) std::printf("  before:\n%s  after:\n%s  rows: %s\n", code0.c_str(), GraphToCode(g).c_str(), Rows(g).c_str());
    CHECK(!RackRemove(g, g.OutputNode()->id, &why));
    // the Output's input: a row at the bottom
    const uint32_t b = RackInsertInto(g, g.OutputNode()->id, g.OutputNode()->inputs[0].name, "set_rotation", &why);
    CHECK(b != 0 && RackRows(g).size() == 4 && RackRows(g)[2].node == b);
    // the add menu holds rows only
    const std::vector<std::string> types = RackAddTypes(g);
    auto has = [&](const std::string& t) { return std::find(types.begin(), types.end(), t) != types.end(); };
    CHECK(has("set_position") && has("delete") && has("repeat") && has("grid"));
    CHECK(!has("output") && !has("each") && !has("math") && !has("position"));
    CHECK(RackInsertAfter(g, s, "math", &why) == 0);
}

TEST(rack_levels)
{
    Graph g;
    CHECK(Code(&g, "h = circle(count: 6, radius: 20) |> grid(count: vec(2, 2, 1), spacing: vec(100, 100, 100))\n"
        "s = set_opacity(h, 0.5)\n"
        "output(s)\n"));
    const Node* s = g.FindKey("s");
    CHECK(s && TakesLevel(g, *s));
    if (!s) return;
    const std::vector<RackLevel> lv = RackLevels(g, s->id);
    std::string all;
    for (const RackLevel& l : lv) all += "[" + l.ref + "=" + l.label + "]";
    std::printf("  levels: %s\n", all.c_str());
    CHECK(lv.size() == 4);
    if (lv.size() == 4) {
        CHECK(lv[0].ref.empty() && lv[0].label == "Auto (Grid)");
        CHECK(lv[1].label == "Grid" && lv[2].label == "Circle");
        CHECK(lv[3].ref == "leaves" && lv[3].label == "Each copy");
    }
    CHECK(RackLevelLabel(g, s->id) == "Auto (Grid)");
    std::string why;
    CHECK(SetLevel(g, s->id, "leaves", &why));
    CHECK(RackLevelLabel(g, s->id) == "Each copy");
    CHECK(GraphToCode(g).find("level: leaves") != std::string::npos);
    const size_t leaves = Evaluate(g, CtxS()).elements.size();
    CHECK(leaves == 24);
    CHECK(lv.size() == 4 && SetLevel(g, s->id, lv[2].ref, &why));
    CHECK(RackLevelLabel(g, s->id) == "Circle");
    CHECK(!SetLevel(g, s->id, "nowhere", &why));
    CHECK(!TakesLevel(g, *OfType(g, "grid")));
    // the code reads back the level the rack set
    Graph back;
    CHECK(Code(&back, GraphToCode(g)));
    CHECK(back.FindKey("s") && back.FindKey("s")->level == g.FindKey("s")->level);
}

// ---- the Rack's chains and parts (Rack design 2.1, 2.2, 3) ----
namespace {
std::string Kinds(const Graph& g, int chain)
{
    std::string s;
    for (const RackPart& p : RackParts(g, chain)) s += (s.empty() ? "" : " ") + p.kind;
    return s;
}
const char* kGrid = "g = grid(count: vec(3, 2, 1), spacing: vec(100, 100, 100))\noutput(g)\n";
// the stored text without nextid (ids are never given back)
std::string Stored(const Graph& g)
{
    std::string s = Serialize(g);
    const size_t a = s.find("nextid "), b = s.find('\n', a);
    return a == std::string::npos ? s : s.erase(a, b - a + 1);
}
}  // namespace

TEST(rack_parts_default)
{
    Graph g;
    CHECK(Code(&g, kGrid));
    CHECK(RackChains(g).size() == 1);
    CHECK(Kinds(g, 0) == "layer grid");
    CHECK(Kinds(g, -1).empty());
    CHECK(RackChains(g)[0].name == "Grid of This Layer" && !RackChains(g)[0].named);
}

TEST(rack_add_rotate)
{
    Graph g;
    CHECK(Code(&g, kGrid));
    std::string why;
    CHECK(RackAddPart(g, 0, -1, "rotate", &why));
    CHECK(Kinds(g, 0) == "layer grid rotate");
    const RackPart rot = RackParts(g, 0)[2];
    const Node* set = g.Find(rot.main);
    CHECK(set && set->type == "set_rotation" && set->level == "leaves");
    CHECK(rot.expr && g.Find(rot.expr) && g.Find(rot.expr)->type == "expr");
    CHECK(SetConst(g, rot.expr, "z", 30));
    const auto r = Evaluate(g, CtxS());
    CHECK(r.elements.size() == 6);
    if (!r.elements.empty()) {
        const Rot want = RotXYZ(0, 0, 30);
        for (int i = 0; i < 9; i++) CHECK_NEAR(r.elements[0].basis[i], want.m[i], 1e-9);
    }
    // still the rotate part with a value changed
    CHECK(Kinds(g, 0) == "layer grid rotate");
}

TEST(rack_add_parts_kinds)
{
    Graph g;
    CHECK(Code(&g, kGrid));
    std::string why;
    for (const char* k : {"scale", "move", "fade"}) CHECK(RackAddPart(g, 0, -1, k, &why));
    CHECK(Kinds(g, 0) == "layer grid scale move fade");
    // an arrangement put above the grid: a circle in each cell
    CHECK(RackAddPart(g, 0, 1, "circle", &why));
    CHECK(Kinds(g, 0) == "layer circle grid scale move fade");
    CHECK(Evaluate(g, CtxS()).elements.size() == 6 * 12);
    const std::vector<std::string> offered = RackAddKinds();
    CHECK(std::find(offered.begin(), offered.end(), "rotate") != offered.end());
    CHECK(std::find(offered.begin(), offered.end(), "nodes") == offered.end());
}

TEST(rack_chains_and_merge)
{
    Graph g;
    CHECK(Code(&g, kGrid));
    std::string why;
    CHECK(RackAddChain(g) == 1);
    CHECK(RackChains(g).size() == 2);
    CHECK(Kinds(g, 1) == "layer grid");
    CHECK(RackAddPart(g, -1, -1, "fade", &why));
    CHECK(Kinds(g, -1) == "fade");
    CHECK(RackAddChain(g) == 2);
    CHECK(RackChains(g).size() == 3);
    CHECK(Evaluate(g, CtxS()).elements.size() == 6 + 25 + 25);
    CHECK(RackSetChainName(g, 1, "Stars"));
    Graph back;
    std::string err;
    CHECK(Parse(Serialize(g), &back, &err));
    CHECK(RackChains(back).size() == 3 && RackChains(back)[1].name == "Stars" && RackChains(back)[1].named);
}

TEST(rack_nodes_part)
{
    // a Set Rotation that reads a formula of its own, one with no level, an output used twice: not parts
    Graph g;
    CHECK(Code(&g, "g = grid(count: vec(3, 2, 1))\nr = set_rotation(g, rot(0, 0, index * 10))\noutput(r)\n"));
    CHECK(Kinds(g, 0) == "layer grid nodes");
    std::string why;
    // a part added under the nodes leaves them as they were
    const std::string before = Stored(g);
    CHECK(RackAddPart(g, 0, -1, "fade", &why));
    CHECK(Kinds(g, 0) == "layer grid nodes fade");
    const Node* r = g.FindKey("r");
    CHECK(r && r->type == "set_rotation" && r->In("geometry")->link.from == g.FindKey("g")->id);
    CHECK(RackRemovePart(g, 0, 3, &why));
    CHECK(Stored(g) == before);
}

TEST(rack_remove_restores)
{
    Graph g;
    CHECK(Code(&g, kGrid));
    const std::string before = Stored(g);
    std::string why;
    CHECK(RackAddPart(g, 0, -1, "rotate", &why));
    CHECK(RackAddPart(g, 0, -1, "move", &why));
    CHECK(RackMovePart(g, 0, 3, -1, &why));
    CHECK(Kinds(g, 0) == "layer grid move rotate");
    CHECK(RackRemovePart(g, 0, 2, &why) && RackRemovePart(g, 0, 2, &why));
    CHECK(Kinds(g, 0) == "layer grid");
    CHECK(Stored(g) == before);
}

// ---- Turn and Pick (Rack design 2.4, 2.5) ----
namespace {
const char* kRings = "c = circle(count: 4, radius: 10)\ng = grid(count: vec(2, 1, 1), spacing: vec(100, 100, 100), elm: c)\noutput(g)\n";
}  // namespace

namespace {
// the folded orbit's rotation (0, 0, 0 when there is none)
Vec3 OrbitOf(const Graph& g, const std::string& placement)
{
    const uint32_t o = FoldedOrbit(g, g.FindKey(placement)->id);
    return o ? g.Find(o)->In("rotation")->value.v : Vec3{0, 0, 0};
}
}  // namespace

TEST(rack_v1_folds_orbit)
{
    Graph g;
    CHECK(Code(&g, kRings));
    const uint32_t grid = g.FindKey("g")->id;
    const auto before = Evaluate(g, CtxS());
    CHECK(FoldedOrbit(g, grid) == 0);
    CHECK(RackSetOrbit(g, grid, 2, 90));
    const uint32_t orbit = FoldedOrbit(g, grid);
    CHECK(orbit != 0 && g.Find(orbit)->type == "orbit" && OrbitOf(g, "g").z == 90);
    CHECK(Kinds(g, 0) == "layer circle grid");  // the orbit is the grid's own rows
    const auto after = Evaluate(g, CtxS());
    CHECK(after.elements.size() == 8 && before.elements.size() == 8);
    // the rings move about the origin: (x, y) -> (-y, x) for their centers; each copy's facing stays
    for (size_t k = 0; k < after.elements.size() && k < before.elements.size(); k++) {
        const double cx = before.elements[k].pos[0] < 0 ? -50 : 50;  // the ring's center
        CHECK_NEAR(after.elements[k].pos[0], before.elements[k].pos[0] - cx, 1e-9);
        CHECK_NEAR(after.elements[k].pos[1], before.elements[k].pos[1] + cx, 1e-9);
        for (int i = 0; i < 9; i++) CHECK_NEAR(after.elements[k].basis[i], before.elements[k].basis[i], 1e-9);
    }
    // another axis keeps the others; the stored graph reads back folded
    CHECK(RackSetOrbit(g, grid, 0, 15) && OrbitOf(g, "g").x == 15 && OrbitOf(g, "g").z == 90);
    Graph back;
    std::string err;
    CHECK(Parse(Serialize(g), &back, &err));
    CHECK(OrbitOf(back, "g").z == 90 && Kinds(back, 0) == "layer circle grid");
    // never removed here, also at 0
    CHECK(RackSetOrbit(g, grid, 2, 0) && RackSetOrbit(g, grid, 0, 0) && FoldedOrbit(g, grid) == orbit);
    // an orbit with a Selection is not folded
    g.Find(orbit)->In("selection")->value = Value::B(false);
    CHECK(FoldedOrbit(g, grid) == 0 && Kinds(g, 0) == "layer circle grid nodes");
    // grid |> orbit in code: one part
    Graph c;
    CHECK(Code(&c, "g = grid() |> orbit(rotation: vec(0, 0, 45))\noutput(g)\n"));
    CHECK(Kinds(c, 0) == "layer grid");
}

TEST(rack_pick_brackets)
{
    Graph g;
    CHECK(Code(&g, kRings));
    std::string why;
    CHECK(RackAddPart(g, 0, -1, "rotate", &why) && RackAddPart(g, 0, -1, "scale", &why));
    CHECK(RackAddPart(g, 0, 3, "pick", &why));
    auto brackets = [&] {
        std::string s;
        for (const RackPart& p : RackParts(g, 0)) s += std::to_string(p.bracket);
        return s;
    };
    CHECK(Kinds(g, 0) == "layer circle grid pick rotate scale" && brackets() == "000013");
    // an arrangement put inside the bracket closes it there
    CHECK(RackAddPart(g, 0, 5, "circle", &why));
    CHECK(Kinds(g, 0) == "layer circle grid pick rotate circle scale" && brackets() == "0000400");
    CHECK(RackRemovePart(g, 0, 5, &why));
    CHECK(Kinds(g, 0) == "layer circle grid pick rotate scale" && brackets() == "000040");
    // a part's place decides its bracket: the Scale moved up takes the Rotate's place in it
    CHECK(RackMovePart(g, 0, 5, -1, &why));
    CHECK(Kinds(g, 0) == "layer circle grid pick scale rotate" && brackets() == "000040");
    CHECK(RackMovePart(g, 0, 5, -1, &why));
    CHECK(Kinds(g, 0) == "layer circle grid pick rotate scale" && brackets() == "000040");
    // down across the Pick: in; up across it: out (the last one out: the Pick goes)
    CHECK(!RackMovePart(g, 0, 3, +1, &why));  // a Pick does not move
    CHECK(RackMovePart(g, 0, 4, -1, &why));
    CHECK(Kinds(g, 0) == "layer circle grid rotate scale" && brackets() == "00000");
    CHECK(!OfType(g, "index"));
    // a Pick after a Pick: a new bracket
    CHECK(RackAddPart(g, 0, 3, "pick", &why) && RackAddPart(g, 0, 5, "pick", &why));
    CHECK(Kinds(g, 0) == "layer circle grid pick rotate pick scale" && brackets() == "0000404");
    const std::vector<RackPart> ps = RackParts(g, 0);
    CHECK(ps[4].pick && ps[6].pick && ps[4].pick != ps[6].pick);
    CHECK(RackUnitNoun(g, 0, 5) == "ring");
    // the kinds: Every 2 from 1, Random 100 % / 0 %, read back
    CHECK(SetConst(g, ps[4].expr, "z", 90));
    RackPick pk;
    pk.mode = 0, pk.a = 2, pk.b = 1;
    CHECK(RackSetPick(g, 0, 3, pk));
    auto turned = [&](size_t k) {
        const auto r = Evaluate(g, CtxS());
        return k < r.elements.size() && std::fabs(r.elements[k].basis[0]) < 1e-9;
    };
    CHECK(!turned(0) && turned(4));
    RackPick back;
    CHECK(RackPickOf(g, 0, 3, &back) && back.mode == 0 && back.a == 2 && back.b == 1);
    pk.mode = 1, pk.a = 100, pk.seed = 7;
    CHECK(RackSetPick(g, 0, 3, pk));
    CHECK(turned(0) && turned(4));
    pk.a = 0;
    CHECK(RackSetPick(g, 0, 3, pk));
    CHECK(!turned(0) && !turned(4));
    CHECK(RackPickOf(g, 0, 3, &back) && back.mode == 1 && back.a == 0 && back.seed == 7);
    pk.mode = 3, pk.a = 1, pk.b = 1;
    CHECK(RackSetPick(g, 0, 3, pk));
    CHECK(!turned(0) && turned(4));
    CHECK(Kinds(g, 0) == "layer circle grid pick rotate pick scale");
    // the stored graph reads back as the same parts
    Graph stored;
    std::string err;
    CHECK(Parse(Serialize(g), &stored, &err));
    CHECK(Kinds(stored, 0) == "layer circle grid pick rotate pick scale");
    // ... and so does the code (the editor's code view), with an orbit on the grid
    CHECK(RackSetOrbit(stored, stored.FindKey("g")->id, 2, 30));
    Graph code;
    CHECK(Code(&code, GraphToCode(stored)));
    CHECK(Kinds(code, 0) == "layer circle grid pick rotate pick scale");
    CHECK(OrbitOf(code, "g").z == 30);
    if (Kinds(code, 0) != "layer circle grid pick rotate pick scale") std::printf("%s", GraphToCode(stored).c_str());
    // taking a Pick out frees its parts
    CHECK(RackRemovePart(g, 0, 5, &why));
    CHECK(Kinds(g, 0) == "layer circle grid pick rotate scale" && brackets() == "000040");
}

TEST(rack_nothing_set_above_the_arrangement)
{
    // a Set part above the first arrangement would sit in its elm (between the Layer part and it): refused, also by
    // moving (This Layer too)
    Graph g;
    CHECK(Code(&g, kGrid));
    std::string why;
    RackLayerSpec s;
    s.rows = {{1, 1}, {2, 1}};
    CHECK(RackSetLayer(g, 0, s));
    CHECK(Kinds(g, 0) == "layer grid");
    CHECK(!RackAddPart(g, 0, 1, "rotate", &why) && !why.empty());
    CHECK(RackAddPart(g, 0, -1, "rotate", &why));
    CHECK(!RackMovePart(g, 0, 2, -1, &why));
    CHECK(Kinds(g, 0) == "layer grid rotate");
    // an arrangement may go above it (the Layer part then feeds the new top)
    CHECK(RackAddPart(g, 0, 1, "circle", &why));
    CHECK(Kinds(g, 0) == "layer circle grid rotate");
    CHECK(Evaluate(g, CtxS()).elements.size() == 6 * 12);
    Graph h;
    CHECK(Code(&h, kGrid));
    CHECK(RackAddPart(h, 0, -1, "fade", &why));
    CHECK(!RackMovePart(h, 0, 2, -1, &why) && Kinds(h, 0) == "layer grid fade");
    CHECK(Evaluate(h, CtxS()).elements.size() == 6);
}

// ---- the values' fields (Rack design 2.3) ----
TEST(rack_value_of)
{
    Graph g;
    CHECK(Code(&g, "s = m3 / 100\nf = (e) => e.index * 15\ng = grid(count: vec(5, i1, 1), spacing: vec(s, f, 100))\noutput(g)\n"));
    if (!g.FindKey("g")) {
        std::printf("  no g:\n%s", GraphToCode(g).c_str());
        return;
    }
    g.macros[2].name = "Spread";
    EvalContext c = CtxS();
    c.macro = [](int k, double) { return k == 2 ? 50.0 : MacroDefault(k); };
    const uint32_t grid = g.FindKey("g")->id;
    // a constant
    RackValue v = RackValueOf(g, grid, "count", 0, c);
    CHECK(v.text == "5" && !v.macro && !v.formula && v.editable);
    // an Int Macro (I1, 5 by default): its value, its colour's number, its name (M-style when it has none)
    v = RackValueOf(g, grid, "count", 1, c);
    CHECK(v.text == "5" && v.macro == 101 && v.name == "I1" && !v.formula);
    // a formula of one macro: its value, the macro's colour, the formula with the macro's name
    v = RackValueOf(g, grid, "spacing", 0, c);
    CHECK(v.text == "0.5" && v.formula && !v.field && !v.editable && v.macro == 3 && v.name == "Spread");
    const Node* f = g.Find(g.FindKey("g")->In("spacing")->part[0].from);
    CHECK(f && f->type == "expr" && RackFormulaShown(g, f->id) == "Spread / 100");
    // a formula that differs per copy
    v = RackValueOf(g, grid, "spacing", 1, c);
    CHECK(v.field && v.text == "\xC6\x92 index * 15" && !v.macro);
    std::printf("  %s | %s\n", RackValueOf(g, grid, "spacing", 0, c).text.c_str(), v.text.c_str());
    // the colours: fixed by number, 8 of them
    CHECK(MacroColour(1) == MacroColour(9) && MacroColour(1) != MacroColour(2) && MacroColour(101) == MacroColour(1));
}

TEST(rack_value_typed)
{
    // Rack design 2.6: a field takes a number, a macro, or a formula of macros (an Expression node)
    Graph g;
    CHECK(Code(&g, kGrid));
    g.macros[2].name = "Spread";
    g.macros[3].name = "Spread X";
    CHECK(RackFormulaTyped(g, "Spread / 100") == "m3 / 100");
    CHECK(RackFormulaTyped(g, "Spread X + Spread") == "m4 + m3");
    CHECK(RackFormulaTyped(g, "M3 * I2 + Spreads") == "m3 * i2 + Spreads");
    const uint32_t grid = g.FindKey("g")->id;
    std::string why;
    CHECK(RackSetValueText(g, grid, "spacing.x", "360 / 12", &why));
    CHECK(g.Find(grid)->In("spacing")->value.v.x == 30 && !g.Find(grid)->In("spacing")->part[0].from);
    CHECK(RackSetValueText(g, grid, "spacing.x", "Spread / 100", &why));
    const Node* ex = g.Find(g.Find(grid)->In("spacing")->part[0].from);
    CHECK(ex && ex->type == "expr" && RackFormulaShown(g, ex->id) == "Spread / 100");
    EvalContext c = CtxS();
    c.macro = [](int k, double) { return k == 2 ? 5000.0 : MacroDefault(k); };
    CHECK(RackValueOf(g, grid, "spacing", 0, c).text == "50");
    CHECK(RackValueOf(g, grid, "spacing", 0, c).macro == 3);
    // a name that is no macro: refused, the graph as it was
    const std::string before = Stored(g);
    CHECK(!RackSetValueText(g, grid, "spacing.y", "Width * 2", &why) && why.find("Width") != std::string::npos);
    CHECK(Stored(g) == before);
    std::printf("  refused: %s\n", why.c_str());
}

TEST(rack_names_and_displays_macro3)
{
    Graph g;
    const uint32_t grid = AddNode(g, "grid", "g", 0, 0);
    CHECK(LinkMacroK(g, grid, "spacing", MacroKind::Float3, 1));
    CHECK(LinkMacroK(g, grid, "count", MacroKind::Int3, 2));
    CHECK(RenameMacroK(g, MacroKind::Float3, 1, "Grid Spacing"));
    CHECK(RackFormulaTyped(g, "Grid Spacing.x + I3M3.y + F3M2.z") == "f3m2.x + i3m3.y + f3m2.z");
    EvalContext ctx = CtxS();
    ctx.macro3 = [](int k, double) -> Vec3 { return k == 1 ? Vec3{10, 20, 30} : Vec3{}; };
    ctx.intMacro3 = [](int k, double) -> Vec3 { return k == 2 ? Vec3{2, 3, 4} : Vec3{}; };
    const RackValue f = RackValueOf(g, grid, "spacing", 1, ctx);
    const RackValue i = RackValueOf(g, grid, "count", -1, ctx);
    CHECK(f.name == "Grid Spacing" && f.text == "20" && f.macro == MacroColourCode(MacroKind::Float3, 2) && !f.formula);
    CHECK(i.name == "I3M3" && i.text == "2, 3, 4" && i.macro == MacroColourCode(MacroKind::Int3, 3) && !i.formula);
}

TEST(rack_scale_xy_takes_macro_and_formula)
{
    Graph g;
    const uint32_t t = AddNode(g, "transform", "t", 200, 0);
    g.macros[1].name = "Spread";
    std::string why;
    CHECK(LinkMacro(g, t, "scale.x", false, 1));
    const Node* macro = g.Find(g.Find(t)->In("scale")->part[0].from);
    CHECK(macro && macro->type == "macro" && macro->setting == 2);

    CHECK(RackSetValueText(g, t, "scale.x", "m2", &why));
    CHECK(RackSetValueText(g, t, "scale.x", "Spread / 100", &why));
    const Node* ex = g.Find(g.Find(t)->In("scale")->part[0].from);
    CHECK(ex && ex->type == "expr" && RackFormulaShown(g, ex->id) == "Spread / 100");
    EvalContext c = CtxS();
    c.macro = [](int k, double) { return k == 1 ? 5000.0 : MacroDefault(k); };
    CHECK(RackValueOf(g, t, "scale", 0, c).text == "50");

    const uint32_t m = AddNode(g, "macro", "source", 0, 0);
    g.Find(m)->setting = 2;
    CHECK(Connect(g, m, 0, t, "scale.y", &why));
    CHECK(g.Find(t)->In("scale")->part[1].from == m);
    const std::string before = Stored(g);
    CHECK(!Connect(g, m, 0, t, "scale.z", &why));
    CHECK(!LinkMacro(g, t, "scale.z", false, 1));
    CHECK(!ConnectExpression(g, t, "scale.z"));
    CHECK(!RackSetValueText(g, t, "scale.z", "10", &why));
    CHECK(Stored(g) == before);
}

// ---- the Layer part (Rack design 4.5) ----
namespace {
EvalContext Ctx8()
{
    EvalContext c = CtxS();
    c.layersSet = 0xff;
    return c;
}
std::string Shown(const Graph& g)
{
    std::string s;
    for (const auto& e : Evaluate(g, Ctx8()).elements) s += (s.empty() ? "" : " ") + std::to_string(e.source + 1);
    return s;
}
std::string RowsOf(const RackLayerSpec& s)
{
    std::string r = s.random ? "random" : "seq";
    for (const RackLayerRow& x : s.rows) r += " " + std::to_string(x.layer) + "x" + std::to_string((int)x.n);
    return r;
}
}  // namespace

TEST(rack_layer_sequence)
{
    Graph g;
    CHECK(Code(&g, "g = grid(count: vec(8, 1, 1), spacing: vec(10, 10, 10))\noutput(g)\n"));
    const std::string before = Stored(g);
    RackLayerSpec s;
    CHECK(RackLayer(g, 0, &s) && RowsOf(s) == "seq -1x1");  // This Layer
    s.rows = {{1, 2}, {2, 1}, {3, 3}};
    CHECK(RackSetLayer(g, 0, s));
    CHECK(Kinds(g, 0) == "layer grid");
    CHECK(Shown(g) == "1 1 2 3 3 3 1 1");
    CHECK(RackLayerPreview(s, 9) == "1 1 2 3 3 3 \xE2\x94\x82 1 1 2 \xE2\x80\xA6");
    RackLayerSpec back;
    CHECK(RackLayer(g, 0, &back) && RowsOf(back) == "seq 1x2 2x1 3x3" && back.start == 1);
    CHECK(RackChains(g)[0].name == "Grid of Layers");
    // the same layer on two rows, and a start
    s.rows = {{1, 1}, {3, 1}, {2, 1}, {1, 1}};
    s.start = 2;
    CHECK(RackSetLayer(g, 0, s));
    const Node* c = OfType(g, "choose");
    int inputs = 0;
    for (const InputSlot& in : c->inputs) inputs += in.link.from && in.name != "index";
    CHECK(inputs == 3);
    CHECK(OfType(g, "index_table") && OfType(g, "index_table")->text == "0 1 2 0");
    CHECK(Shown(g) == "3 2 1 1 3 2 1 1");
    CHECK(RackLayer(g, 0, &back) && RowsOf(back) == "seq 1x1 3x1 2x1 1x1" && back.start == 2);
    // back to This Layer: the nodes go, the graph is what it was
    RackLayerSpec one;
    CHECK(RackSetLayer(g, 0, one));
    CHECK(Stored(g) == before);
}

TEST(rack_assign_layers)
{
    // Rack design 4.5.1: the place decides: under the Grid every copy picks; between Circle and Grid each ring alike
    Graph g;
    CHECK(Code(&g, "c = circle(count: 6, radius: 10)\ng = grid(count: vec(3, 3, 1), elm: c)\noutput(g)\n"));
    const std::string before = Stored(g);
    std::string why;
    CHECK(RackAddPart(g, 0, -1, "assign", &why));
    CHECK(Kinds(g, 0) == "layer circle grid assign");
    RackLayerSpec s;
    CHECK(RackAssign(g, 0, 3, &s) && RowsOf(s) == "seq 1x1");
    CHECK(Shown(g).find_first_not_of("1 ") == std::string::npos);
    // In sequence over all 54 copies
    s.rows = {{1, 1}, {2, 1}};
    CHECK(RackSetAssign(g, 0, 3, s));
    std::string alt;
    for (int k = 0; k < 54; k++) alt += (k ? " " : "") + std::to_string(k % 2 + 1);
    CHECK(Shown(g) == alt);
    // Random: the rings differ
    s.random = true, s.seed = 4, s.rows = {{1, 70}, {3, 30}};
    CHECK(RackSetAssign(g, 0, 3, s));
    RackLayerSpec back;
    CHECK(RackAssign(g, 0, 3, &back) && RowsOf(back) == "random 1x70 3x30" && back.seed == 4);
    auto ringsAlike = [&] {
        const std::string all = Shown(g);
        bool same = all.size() == 107;
        for (int r = 1; r < 9 && same; r++) same &= all.substr(r * 12, 11) == all.substr(0, 11);
        return same;
    };
    const std::string all = Shown(g);
    CHECK(!ringsAlike() && all.find('2') == std::string::npos);
    std::printf("  under the grid: %s\n", all.substr(0, 35).c_str());
    // moved up between Circle and Grid: each ring alike
    CHECK(RackMovePart(g, 0, 3, -1, &why));
    CHECK(Kinds(g, 0) == "layer circle assign grid");
    CHECK(ringsAlike());
    // in a Pick's bracket: only the picked copies are assigned anew
    CHECK(RackMovePart(g, 0, 2, +1, &why) && Kinds(g, 0) == "layer circle grid assign");
    CHECK(RackAddPart(g, 0, 3, "pick", &why) && Kinds(g, 0) == "layer circle grid pick assign");
    // taken out: the graph is what it was
    CHECK(RackRemovePart(g, 0, 3, &why) && RackRemovePart(g, 0, 3, &why));
    CHECK(Stored(g) == before);
    // above the first arrangement: refused
    CHECK(!RackAddPart(g, 0, 1, "assign", &why));
}

TEST(rack_layer_random_and_reset)
{
    Graph g;
    CHECK(Code(&g, "g = grid(count: vec(40, 1, 1))\noutput(g)\n"));
    RackLayerSpec s;
    s.random = true, s.seed = 3;
    s.rows = {{1, 70}, {2, 30}};
    CHECK(RackSetLayer(g, 0, s));
    CHECK(OfType(g, "weighted_random") && OfType(g, "weighted_random")->text == "70 30");
    RackLayerSpec back;
    CHECK(RackLayer(g, 0, &back) && RowsOf(back) == "random 1x70 2x30" && back.seed == 3);
    const std::string shown = Shown(g);
    CHECK(shown.find('1') != std::string::npos && shown.find('2') != std::string::npos);
    CHECK(RackChains(g)[0].name == "Grid of Layers");
    // a formula on the Index Table's index: not a Layer part any more (nodes); Reset to simple makes one again
    Graph h;
    CHECK(Code(&h, "c = choose(layer(1), layer(2), index: index_table(\"0 1\", index: index * 2))\n"
                   "g = grid(count: vec(4, 1, 1), elm: c)\noutput(g)\n"));
    CHECK(Kinds(h, 0) == "nodes grid");
    CHECK(!RackLayer(h, 0, &back));
    CHECK(RackResetToSimple(h, 0));
    CHECK(Kinds(h, 0) == "layer grid");
    CHECK(RackLayer(h, 0, &back) && RowsOf(back) == "seq 1x1 2x1");
    CHECK(Shown(h) == "1 2 1 2");
    CHECK(!OfType(h, "expr"));
}

// ---- the fixes from the final review (12/01) ----
TEST(rack_shared_chain)
{
    // one node into two Merge inputs: no duplication of its own, a Nodes part (Rack design 3.1: its fields are not
    // shown, so a change in one duplication cannot change the other); it is not taken out or moved
    Graph g;
    CHECK(Code(&g, "g = grid(count: vec(2, 1, 1))\nm = merge(g, g)\noutput(m)\n"));
    const std::string before = Stored(g);
    std::string why;
    CHECK(RackChains(g).size() == 2);
    CHECK(Kinds(g, 0) == "nodes" && Kinds(g, 1) == "nodes");
    CHECK(RackChains(g)[0].name == "Grid of Nodes");
    for (int c = 0; c < 2; c++) {
        const int n = (int)RackParts(g, c).size();
        for (int p = 0; p < n; p++) {
            CHECK(!RackRemovePart(g, c, p, &why));
            CHECK(!RackMovePart(g, c, p, -1, &why) && !RackMovePart(g, c, p, +1, &why));
        }
    }
    CHECK(Stored(g) == before);
    CHECK(Evaluate(g, CtxS()).elements.size() == 4);
    // a node above two Set Opacities: the part holding it stays, the others do not change it
    Graph h;
    CHECK(Code(&h, "h = grid(count: vec(2, 1, 1))\na = set_opacity(h, 0.5)\nb = set_opacity(h, 1)\nm = merge(a, b)\noutput(m)\n"));
    std::printf("  above: [%s] [%s]\n", Kinds(h, 0).c_str(), Kinds(h, 1).c_str());
    CHECK(Kinds(h, 0).rfind("nodes", 0) == 0 && Kinds(h, 1).rfind("nodes", 0) == 0);
    const std::vector<RackPart> ps = RackParts(h, 0);
    const uint32_t hid = h.FindKey("h")->id;
    for (int p = 0; p < (int)ps.size(); p++)
        if (std::find(ps[p].nodes.begin(), ps[p].nodes.end(), hid) != ps[p].nodes.end()) {
            CHECK(!RackRemovePart(h, 0, p, &why) && !why.empty());
            CHECK(!RackMovePart(h, 0, p, +1, &why));
        }
    CHECK(h.FindKey("h") && h.FindKey("b") && h.FindKey("b")->In("geometry")->link.from == hid);
}

TEST(rack_keeps_one_arrangement)
{
    Graph g;
    CHECK(Code(&g, kGrid));
    const std::string before = Stored(g);
    std::string why;
    CHECK(!RackRemovePart(g, 0, 1, &why) && !why.empty());
    CHECK(Stored(g) == before);
    // with two, either may go
    CHECK(RackAddPart(g, 0, 1, "circle", &why) && Kinds(g, 0) == "layer circle grid");
    CHECK(RackRemovePart(g, 0, 2, &why) && Kinds(g, 0) == "layer circle");
    CHECK(!RackRemovePart(g, 0, 1, &why));
    CHECK(Evaluate(g, CtxS()).elements.size() == 12);
}

TEST(rack_name_kept)
{
    // the name sits on the first arrangement: the Layer part made anew and a code Apply keep it
    Graph g;
    CHECK(Code(&g, kGrid));
    CHECK(RackSetChainName(g, 0, "Stars"));
    RackLayerSpec s;
    s.rows = {{1, 1}, {2, 1}};
    CHECK(RackSetLayer(g, 0, s));
    CHECK(RackChains(g)[0].name == "Stars" && RackChains(g)[0].named);
    s.random = true, s.rows = {{1, 50}, {3, 50}};
    CHECK(RackSetLayer(g, 0, s));
    CHECK(RackChains(g)[0].name == "Stars");
    CHECK(Code(&g, GraphToCode(g)));
    CHECK(RackChains(g)[0].name == "Stars" && RackChains(g)[0].named);
    // renamed: one label only
    CHECK(RackSetChainName(g, 0, "Moons"));
    int labels = 0;
    for (const Node& n : g.nodes) labels += !n.label.empty();
    CHECK(labels == 1 && RackChains(g)[0].name == "Moons");
}

TEST(rack_merge_rack)
{
    // the Merge's rack with no Merge: one is made; Set parts may sit above an arrangement there
    Graph g;
    CHECK(Code(&g, kGrid));
    std::string why;
    CHECK(RackAddPart(g, -1, -1, "fade", &why));
    CHECK(OfType(g, "merge") && RackChains(g).size() == 1);
    CHECK(Kinds(g, 0) == "layer grid" && Kinds(g, -1) == "fade");
    CHECK(Evaluate(g, CtxS()).elements.size() == 6);
    CHECK(RackAddPart(g, -1, -1, "circle", &why));
    CHECK(RackAddPart(g, -1, 0, "rotate", &why));
    CHECK(Kinds(g, -1) == "rotate fade circle");
    CHECK(RackMovePart(g, -1, 1, +1, &why) && Kinds(g, -1) == "rotate circle fade");
    CHECK(RackMovePart(g, -1, 2, -1, &why) && Kinds(g, -1) == "rotate fade circle");
    CHECK(Evaluate(g, CtxS()).elements.size() == 6 * 12);
}

TEST(rack_remove_takes_its_macros)
{
    Graph g;
    CHECK(Code(&g, kGrid));
    const std::string before = Stored(g);
    std::string why;
    CHECK(RackAddPart(g, 0, -1, "rotate", &why) && RackAddPart(g, 0, -1, "scale", &why));
    const std::vector<RackPart> ps = RackParts(g, 0);
    // M3 read by both, M4 by the Rotate only
    CHECK(LinkMacro(g, ps[2].expr, "z", false, 3) && LinkMacro(g, ps[3].expr, "percent", false, 3));
    CHECK(LinkMacro(g, ps[2].expr, "x", false, 4));
    auto macros = [&] {
        int n = 0;
        for (const Node& x : g.nodes) n += x.type == "macro";
        return n;
    };
    CHECK(macros() == 2);
    CHECK(RackRemovePart(g, 0, 2, &why));
    CHECK(macros() == 1 && Kinds(g, 0) == "layer grid scale");
    CHECK(RackRemovePart(g, 0, 2, &why));
    CHECK(macros() == 0 && Stored(g) == before);
    // a whole macro wire takes the rows' wires off
    Graph h;
    CHECK(Code(&h, "g = grid(count: vec(3, 2, 1), spacing: vec(m3, 100, 100))\noutput(g)\n"));
    const uint32_t grid = h.FindKey("g")->id;
    CHECK(h.Find(grid)->In("spacing")->part[0].from != 0);
    CHECK(LinkMacro(h, grid, "spacing", false, 4));
    const InputSlot* sp = h.Find(grid)->In("spacing");
    CHECK(sp->link.from && !sp->part[0].from && !sp->part[1].from && !sp->part[2].from);
}

TEST(rack_remove_reclaims_macro3_slots)
{
    for (const char* count : {"i3m1", "f3m1"}) {
        Graph g;
        const bool read = Code(&g, "a = grid(count: " + std::string(count) + ", spacing: f3m1)\n"
                                  "b = grid(elm: a)\noutput(b)\n");
        CHECK(read);
        if (!read) continue;
        const uint32_t a = g.FindKey("a")->id, b = g.FindKey("b")->id;
        const auto parts = RackParts(g, 0);
        const auto part = std::find_if(parts.begin(), parts.end(), [&](const RackPart& p) { return p.main == a; });
        CHECK(part != parts.end());
        if (part == parts.end()) continue;
        CHECK(RackRemovePart(g, 0, (int)(part - parts.begin()), nullptr));
        CHECK(!g.Find(a) && !OfType(g, "f3_macro") && !OfType(g, "i3_macro"));

        MacroWrite w;
        CHECK(Expose(g, b, "spacing", &w) && w.kind == MacroKind::Float3 && w.k == 0);
        CHECK(Expose(g, b, "count", &w) && w.kind == MacroKind::Int3 && w.k == 0);
    }
}

TEST(rack_random_rows_keep_inputs)
{
    // Rack design 4.4: a Random row keeps its Choose input; the other rows' copies stay when one goes or comes
    Graph g;
    CHECK(Code(&g, "g = grid(count: vec(60, 1, 1))\noutput(g)\n"));
    RackLayerSpec s;
    s.random = true, s.seed = 5;
    s.rows = {{1, 40}, {2, 30}, {3, 30}};
    CHECK(RackSetLayer(g, 0, s));
    RackLayerSpec back;
    CHECK(RackLayer(g, 0, &back) && back.rows.size() == 3);
    CHECK(back.rows[0].key == 0 && back.rows[1].key == 1 && back.rows[2].key == 2);
    const std::string was = Shown(g);
    CHECK(was.find('2') != std::string::npos);
    // the middle row out: in1 empty, the others where they were
    RackLayerSpec less = back;
    less.rows.erase(less.rows.begin() + 1);
    CHECK(RackSetLayer(g, 0, less));
    const Node* c = OfType(g, "choose");
    CHECK(c && c->In("in0")->link.from && !c->In("in1")->link.from && c->In("in2")->link.from);
    CHECK(RackLayer(g, 0, &back) && RowsOf(back) == "random 1x40 3x30");
    CHECK(back.rows.size() == 2 && back.rows[0].key == 0 && back.rows[1].key == 2);
    const std::string now = Shown(g);
    CHECK(now.size() == was.size() && now.find('2') == std::string::npos);
    for (size_t k = 0; k < was.size() && k < now.size(); k += 2)
        if (was[k] != '2') CHECK(now[k] == was[k]);
    // a new row takes the free input
    back.rows.push_back({4, 20});
    CHECK(RackSetLayer(g, 0, back));
    RackLayerSpec more;
    CHECK(RackLayer(g, 0, &more) && more.rows.size() == 3);
    bool four = false;
    for (const RackLayerRow& r : more.rows) four |= r.layer == 4 && r.key == 1;
    CHECK(four);
    const std::string after = Shown(g);
    for (size_t k = 0; k < now.size() && k < after.size(); k += 2)
        if (after[k] != '4') CHECK(after[k] == now[k]);
    // the stored graph reads back with the same inputs
    Graph stored;
    std::string err;
    CHECK(Parse(Serialize(g), &stored, &err) && Shown(stored) == after);
}

TEST(rack_orbit_circle)
{
    Graph g;
    CHECK(Code(&g, kRings));
    const uint32_t circle = g.FindKey("c")->id;
    const auto before = Evaluate(g, CtxS());
    CHECK(RackSetOrbit(g, circle, 2, 90));
    CHECK(Kinds(g, 0) == "layer circle grid");
    const auto after = Evaluate(g, CtxS());
    // each ring turns about its own grid point: the cell centre stays
    for (int cell = 0; cell < 2; cell++) {
        double cb[2] = {0, 0}, ca[2] = {0, 0};
        for (int k = 0; k < 4; k++)
            for (int a = 0; a < 2; a++) cb[a] += before.elements[cell * 4 + k].pos[a] / 4, ca[a] += after.elements[cell * 4 + k].pos[a] / 4;
        CHECK_NEAR(ca[0], cb[0], 1e-9);
        CHECK_NEAR(ca[1], cb[1], 1e-9);
    }
    // a copy moved a quarter round its ring
    const double rx = before.elements[0].pos[0] - (-50), ry = before.elements[0].pos[1];
    CHECK_NEAR(after.elements[0].pos[0] - (-50), -ry, 1e-9);
    CHECK_NEAR(after.elements[0].pos[1], rx, 1e-9);
}

TEST(rack_pick)
{
    Graph g;
    CHECK(Code(&g, kRings));
    std::string why;
    CHECK(RackAddPart(g, 0, -1, "rotate", &why));
    // Pick above the Rotate: it counts what the Grid made (rings), every 2nd
    CHECK(RackAddPart(g, 0, 3, "pick", &why));
    CHECK(Kinds(g, 0) == "layer circle grid pick rotate");
    CHECK(RackUnitNoun(g, 0, 3) == "ring");
    const std::vector<RackPart> parts = RackParts(g, 0);
    CHECK(parts[4].bracket != 0 && parts[3].bracket == 0);
    CHECK(SetConst(g, parts[4].expr, "z", 90));
    const auto r = Evaluate(g, CtxS());
    CHECK(r.elements.size() == 8);
    // ring 0 turned (every 2nd from the first), ring 1 not
    if (r.elements.size() == 8) {
        CHECK(std::fabs(r.elements[0].basis[0]) < 1e-9);       // cos 90
        CHECK(std::fabs(r.elements[4].basis[0] - 1) < 1e-9);   // untouched
    }
    // counting copies instead: a Pick under the Circle
    Graph h;
    CHECK(Code(&h, "g = grid(count: vec(4, 1, 1))\noutput(g)\n"));
    CHECK(RackAddPart(h, 0, -1, "fade", &why));
    CHECK(RackAddPart(h, 0, 2, "pick", &why));
    CHECK(RackUnitNoun(h, 0, 2) == "copy");
    RackPick pk;
    pk.mode = 2, pk.a = 1;  // First 1
    CHECK(RackSetPick(h, 0, 2, pk));
    CHECK(SetConst(h, RackParts(h, 0)[3].expr, "percent", 0));
    const auto s = Evaluate(h, CtxS());
    CHECK(s.elements.size() == 4);
    if (s.elements.size() == 4) CHECK(s.elements[0].opacity == 0 && s.elements[1].opacity == 1 && s.elements[3].opacity == 1);
    // an arrangement put inside the bracket closes it; a Pick with nothing under it is refused
    CHECK(!RackAddPart(h, 0, -1, "pick", &why) && !why.empty());
    CHECK(RackRemovePart(h, 0, 2, &why));
    CHECK(Kinds(h, 0) == "layer grid fade");
    CHECK(Evaluate(h, CtxS()).elements[0].opacity == 0);  // the Fade now acts on every copy
}
