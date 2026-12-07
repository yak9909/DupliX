// The rack v2 model (design 08 "作り", "並べてつなぐ", "左の鎖の一覧と、Merge のラック"): units from the |> chains,
// one unit per step, kinds by depth.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

#include "dxg5/edit.h"
#include "dxg5/eval.h"
#include "dxg5/lang.h"
#include "dxg5/rack2.h"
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

const char* kGrid = "g = grid(count_x: 3, count_y: 2, spacing_x: 100, spacing_y: 100)\noutput(g)\n";

// Ignore nextid when checking that removing units restores the graph.
std::string Stored(const Graph& g)
{
    std::string s = Serialize(g);
    const size_t start = s.find("nextid ");
    return start == std::string::npos ? s : s.erase(start, s.find('\n', start) - start + 1);
}

bool Code(Graph* g, const std::string& code)
{
    std::vector<Diag> errs, notes;
    if (ApplyCode(*g, code, &errs, &notes)) return true;
    std::printf("  cannot read: %s\n", errs.empty() ? "?" : errs[0].msg.c_str());
    return false;
}

// "Layers Grid Rotate" ("Text(x)" for a text unit, lanes in brackets)
std::string Units(const std::vector<RackUnit>& units)
{
    std::string s;
    for (const RackUnit& u : units) {
        s += s.empty() ? "" : " ";
        if (u.kind == RackUnit::Text) s += "Text(" + u.text + ")";
        else s += u.name;
        if (u.kind == RackUnit::Merge) {
            s += "[";
            for (size_t i = 0; i < u.lanes.size(); i++) s += (i ? " | " : "") + Units(u.lanes[i]);
            s += "]";
        }
    }
    return s;
}
std::string Model(const Graph& g)
{
    std::string s;
    for (const RackChainV2& c : RackModel(g))
        s += (s.empty() ? "" : " / ") + (c.merge ? std::string("Merge:") : c.name + ":") + (c.units.empty() ? "" : " ") + Units(c.units);
    return s;
}
const RackUnit* UnitNamed(const std::vector<RackUnit>& units, const std::string& name)
{
    for (const RackUnit& u : units)
        if (u.name == name) return &u;
    return nullptr;
}
std::string Fields(const RackUnit& u)
{
    std::string s;
    for (const RackField& f : u.fields) s += (s.empty() ? "" : " ") + f.input + (f.axis >= 0 ? std::string(".") + "xyz"[f.axis] : "");
    return s;
}

}  // namespace

TEST(rack_model_default_preset)
{
    const Graph g = DefaultPreset().graph;
    const std::string m = Model(g);
    std::printf("  %s\n", m.c_str());
    const auto chains = RackModel(g);
    CHECK(chains.size() == 2 && chains.back().merge && !chains.front().merge);
    CHECK(!chains.empty() && !chains[0].units.empty() && chains[0].units[0].kind == RackUnit::Layers && chains[0].units[0].name == "Layers");
    CHECK(m.rfind("Grid of This Layer: Layers Grid", 0) == 0);
}

TEST(rack_model_depth_kinds)
{
    Graph g;
    CHECK(Code(&g, "group ring2(geometry: geometry, count: int structural = 3) {\n    return geometry |> circle(count: count, radius: 10)\n}\n"
                   "group lift(geometry: geometry) {\n    return geometry |> move(position: vec(0, 10, 0))\n}\n"
                   "p = points(2)\ng = p |> grid(count_x: 2, count_y: 1) |> ring2(count: 4) |> rotate(rotation: vec(0, 0, 30)) |> flatten() |> lift()\noutput(g)\n"));
    const auto chains = RackModel(g);
    CHECK(!chains.empty());
    if (chains.empty()) return;
    std::printf("  %s\n", Model(g).c_str());
    const auto& u = chains[0].units;
    CHECK(Units(u) == "Layers Points Grid ring2 Rotate Flatten lift" || Units(u).find("Grid ring2 Rotate Flatten lift") != std::string::npos);
    for (const RackUnit& x : u) {
        if (x.name == "Grid" || x.name == "ring2") CHECK(x.kind == RackUnit::Placement && x.depth >= 1);
        if (x.name == "Rotate") CHECK(x.kind == RackUnit::Call && x.depth == 0);
        if (x.name == "Flatten") CHECK(x.kind == RackUnit::Call && x.depth == -1);
        if (x.name == "lift") CHECK(x.kind == RackUnit::Group && x.depth == 0 && x.canOpen);
    }
    const RackUnit* lift = UnitNamed(u, "lift");
    CHECK(lift && Units(RackGroupBody(g, lift->node)) == "Move");
    const RackUnit* ring = UnitNamed(u, "ring2");
    CHECK(ring && Units(RackGroupBody(g, ring->node)) == "Circle");
}

TEST(rack_model_orbit_is_a_unit)
{
    Graph g;
    CHECK(Code(&g, "g = grid(count_x: 3, count_y: 1) |> orbit(rotation: vec(0, 0, 30))\noutput(g)\n"));
    const auto chains = RackModel(g);
    CHECK(!chains.empty() && Units(chains[0].units) == "Layers Grid Orbit");
    const RackUnit* grid = chains.empty() ? nullptr : UnitNamed(chains[0].units, "Grid");
    CHECK(grid && Fields(*grid).find("rotation") == std::string::npos);
    const RackUnit* orbit = chains.empty() ? nullptr : UnitNamed(chains[0].units, "Orbit");
    CHECK(orbit && Fields(*orbit) == "rotation.x rotation.y rotation.z selection");
}

TEST(rack_model_pick_layer_unit)
{
    Graph g;
    CHECK(Code(&g, "layers = merge(layer(1), layer(2))\ng = layers |> grid(count_x: 4, count_y: 1)\np = g |> pick(index_table(\"0 1\"), from: layers)\n"
                   "q = p |> pick(index % 2)\noutput(q)\n"));
    const auto chains = RackModel(g);
    std::printf("  %s\n", Model(g).c_str());
    CHECK(!chains.empty() && Units(chains[0].units) == "Layers Grid Pick Layer Text(q)");
    CHECK(!chains.empty() && chains[0].name == "Grid of Layers");
}

TEST(rack_model_merge_lanes)
{
    Graph g;
    CHECK(Code(&g, "x = grid(count_x: 2, count_y: 1)\na = x |> points(1)\nb = x |> circle(count: 3, radius: 10)\ny = merge(a, b)\n"
                   "z = y |> circle(count: 4, radius: 100)\noutput(z)\n"));
    std::printf("  %s\n", Model(g).c_str());
    const auto chains = RackModel(g);
    CHECK(!chains.empty() && Units(chains[0].units) == "Layers Grid Merge[Points | Circle] Circle");
    // the step before is used elsewhere too: the merge is text
    Graph h;
    CHECK(Code(&h, "x = grid(count_x: 2, count_y: 1)\na = x |> points(1)\nb = x |> circle(count: 3, radius: 10)\ny = merge(a, b)\n"
                   "w = x |> fade(opacity: 50)\nm = merge(y, w)\noutput(m)\n"));
    std::printf("  %s\n", Model(h).c_str());
    for (const RackChainV2& c : RackModel(h))
        for (const RackUnit& u : c.units) CHECK(u.kind != RackUnit::Merge);
}

TEST(rack_model_each_unit)
{
    Graph g;
    CHECK(Code(&g, "g = grid(count_x: 3, count_y: 1) |> each { scale *= 2 }\noutput(g)\n"));
    const auto chains = RackModel(g);
    const RackUnit* e = chains.empty() ? nullptr : UnitNamed(chains[0].units, "Set Block");
    CHECK(e && e->kind == RackUnit::Group && e->canOpen && e->text.find("scale") != std::string::npos);
}

TEST(rack_model_text_unit_in_middle)
{
    // an argument read from another chain's value: that step only is text
    Graph g;
    CHECK(Code(&g, "h = points(3)\ng = grid(count_x: 3, count_y: 1) |> fade(opacity: at(h, 0).position.x) |> rotate(rotation: vec(0, 0, 30))\noutput(g)\n"));
    const auto chains = RackModel(g);
    std::printf("  %s\n", Model(g).c_str());
    CHECK(!chains.empty() && Units(chains[0].units).rfind("Layers Grid Text(", 0) == 0);
    CHECK(!chains.empty() && Units(chains[0].units).find(") Rotate") != std::string::npos);
    // a macro and a formula of macros are fields
    Graph h;
    CHECK(Code(&h, "g = grid(count_x: i1, count_y: 1, spacing_x: m2 / 2)\noutput(g)\n"));
    CHECK(Units(RackModel(h)[0].units) == "Layers Grid");
}

TEST(rack_model_merge_rack)
{
    Graph g;
    CHECK(Code(&g, "a = points(2)\nb = points(3)\nm = merge(a, b)\nr = m |> rotate(rotation: vec(0, 0, 30)) |> set_source(index_table(\"0 1\"))\noutput(r)\n"));
    std::printf("  %s\n", Model(g).c_str());
    const auto chains = RackModel(g);
    CHECK(chains.size() == 3 && chains.back().merge && Units(chains.back().units) == "Rotate Set Layer");
    // one chain: an empty Merge rack
    Graph h;
    CHECK(Code(&h, "g = grid(count_x: 3, count_y: 1)\noutput(g)\n"));
    const auto one = RackModel(h);
    CHECK(one.size() == 2 && one.back().merge && one.back().units.empty());
}

TEST(rack_model_used_in)
{
    Graph g;
    CHECK(Code(&g, "b = grid(count_x: 2, count_y: 1)\nlayers = merge(layer(1), b |> points(1))\na = layers |> circle(count: 3, radius: 10)\n"
                   "m = merge(a, b)\noutput(m)\n"));
    const auto chains = RackModel(g);
    std::printf("  %s\n", Model(g).c_str());
    CHECK(chains.size() == 3);
    if (chains.size() == 3) CHECK(chains[1].usedIn == "used in " + chains[0].name && chains[0].usedIn.empty());
}

TEST(rack_model_flatten_levels)
{
    Graph g;
    CHECK(Code(&g, "c = circle(count: 3, radius: 10)\ng = c |> grid(count_x: 2, count_y: 1)\nf = g |> flatten(levels: g..c)\noutput(f)\n"));
    const auto chains = RackModel(g);
    const RackUnit* f = chains.empty() ? nullptr : UnitNamed(chains[0].units, "Flatten");
    CHECK(f && f->text == "g..c");
}

TEST(rack_model_shared_middle)
{
    // two chains read the same step (and a third comes from elsewhere: not lanes): each starts with a text unit
    // naming it
    Graph g;
    CHECK(Code(&g, "x = grid(count_x: 2, count_y: 1)\na = x |> fade(opacity: 50)\nb = x |> rotate(rotation: vec(0, 0, 30))\n"
                   "c = points(1)\nm = merge(a, b, c)\noutput(m)\n"));
    std::printf("  %s\n", Model(g).c_str());
    const auto chains = RackModel(g);
    CHECK(chains.size() == 4 && Units(chains[0].units) == "Text(x) Fade" && Units(chains[1].units) == "Text(x) Rotate");
    const std::string before = Serialize(g);
    CHECK(!RackRemoveUnit(g, 0, 0, nullptr));
    CHECK(!RackCanDrop(g, 0, 0, 2));
    CHECK(Serialize(g) == before);
    // the same two lanes straight into the Output: one chain with a Merge unit
    Graph h;
    CHECK(Code(&h, "x = grid(count_x: 2, count_y: 1)\na = x |> fade(opacity: 50)\nb = x |> rotate(rotation: vec(0, 0, 30))\nm = merge(a, b)\noutput(m)\n"));
    std::printf("  %s\n", Model(h).c_str());
    CHECK(Units(RackModel(h)[0].units) == "Layers Grid Merge[Fade | Rotate]");
}

TEST(rack_model_keeps_graph)
{
    for (const PresetInfo& p : Presets()) {
        Graph g = p.make().graph;
        const std::string before = Serialize(g);
        RackModel(g);
        CHECK(Serialize(g) == before);
        CHECK(!RackModel(g).empty());
    }
}

// ---- edits (Task 7) ----
namespace {
std::string Src(const Graph& g)
{
    EvalContext c;
    c.layersSet = 0xff;
    c.macro = [](int k, double) { return MacroDefault(k); };
    c.intMacro = [](int k, double) { return IntMacroDefault(k); };
    std::string s;
    for (const auto& e : Evaluate(g, c).elements) s += (s.empty() ? "" : " ") + std::to_string(e.source + 1);
    return s;
}
// the code written out reads back as the same graph (Review Focus 1)
bool RoundTrips(const Graph& g)
{
    const std::string code = GraphToCode(g);
    Graph back;
    std::vector<Diag> errs, notes;
    if (!ApplyCode(back, code, &errs, &notes)) {
        std::printf("  does not read back: %s\n%s", errs.empty() ? "?" : errs[0].msg.c_str(), code.c_str());
        return false;
    }
    std::string why;
    if (!SameGraph(g, back, &why)) {
        std::printf("  not the same: %s\n%s", why.c_str(), code.c_str());
        return false;
    }
    return GraphToCode(back) == code;
}
}  // namespace

TEST(rack_value_of)
{
    Graph g;
    CHECK(Code(&g, "s = m3 / 100\nf = (e) => e.index * 15\ng = grid(count_x: 5, count_y: i1, spacing_x: s, spacing_y: f)\noutput(g)\n"));
    if (!g.FindKey("g")) {
        std::printf("  no g:\n%s", GraphToCode(g).c_str());
        return;
    }
    g.macros[2].name = "Spread";
    EvalContext c = CtxS();
    c.macro = [](int k, double) { return k == 2 ? 50.0 : MacroDefault(k); };
    const uint32_t grid = g.FindKey("g")->id;
    // a constant
    RackValue v = RackValueOf(g, grid, "count_x", -1, c);
    CHECK(v.text == "5" && !v.macro && !v.formula && v.editable);
    // an Int Macro (I1, 5 by default): its value, its colour's number, its name (M-style when it has none)
    v = RackValueOf(g, grid, "count_y", -1, c);
    CHECK(v.text == "5" && v.macro == 101 && v.name == "I1" && !v.formula);
    // a formula of one macro: its value, the macro's colour, the formula with the macro's name
    v = RackValueOf(g, grid, "spacing_x", -1, c);
    CHECK(v.text == "0.5" && v.formula && !v.field && !v.editable && v.macro == 3 && v.name == "Spread");
    const Node* f = g.Find(g.FindKey("g")->In("spacing_x")->link.from);
    CHECK(f && f->type == "expr" && RackFormulaShown(g, f->id) == "Spread / 100");
    // a formula that differs per copy
    v = RackValueOf(g, grid, "spacing_y", -1, c);
    CHECK(v.field && v.text == "\xC6\x92 index * 15" && !v.macro);
    std::printf("  %s | %s\n", RackValueOf(g, grid, "spacing_x", -1, c).text.c_str(), v.text.c_str());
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
    CHECK(RackSetValueText(g, grid, "spacing_x", "360 / 12", &why));
    CHECK(g.Find(grid)->In("spacing_x")->value.f == 30 && !g.Find(grid)->In("spacing_x")->link.from);
    CHECK(RackSetValueText(g, grid, "spacing_x", "Spread / 100", &why));
    const Node* ex = g.Find(g.Find(grid)->In("spacing_x")->link.from);
    CHECK(ex && ex->type == "expr" && RackFormulaShown(g, ex->id) == "Spread / 100");
    EvalContext c = CtxS();
    c.macro = [](int k, double) { return k == 2 ? 5000.0 : MacroDefault(k); };
    CHECK(RackValueOf(g, grid, "spacing_x", -1, c).text == "50");
    CHECK(RackValueOf(g, grid, "spacing_x", -1, c).macro == 3);
    // a name that is no macro: refused, the graph as it was
    const std::string before = Stored(g);
    CHECK(!RackSetValueText(g, grid, "spacing_y", "Width * 2", &why) && why.find("Width") != std::string::npos);
    CHECK(Stored(g) == before);
    std::printf("  refused: %s\n", why.c_str());
}

TEST(rack_names_and_displays_macro3)
{
    Graph g;
    const uint32_t grid = AddNode(g, "set_position", "g", 0, 0);
    CHECK(LinkMacroK(g, grid, "position", MacroKind::Float3, 1));
    CHECK(RenameMacroK(g, MacroKind::Float3, 1, "Grid Spacing"));
    CHECK(RackFormulaTyped(g, "Grid Spacing.x + I3 + F3M2.z") == "f3m2.x + i3 + f3m2.z");
    EvalContext ctx = CtxS();
    ctx.macro3 = [](int k, double) -> Vec3 { return k == 1 ? Vec3{10, 20, 30} : Vec3{}; };
    const RackValue f = RackValueOf(g, grid, "position", 1, ctx);
    CHECK(f.name == "Grid Spacing" && f.text == "20" && f.macro == MacroColourCode(MacroKind::Float3, 2) && !f.formula);
}

TEST(rack_scale_takes_macro_and_formula)
{
    Graph g;
    const uint32_t t = AddNode(g, "set_scale", "t", 200, 0);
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
    CHECK(RackSetValueText(g, t, "scale.z", "10", &why));
    CHECK(RackValueOf(g, t, "scale", 2, c).text == "10");
}

TEST(rack_remove_unit_restores_graph)
{
    Graph g;
    if (!Code(&g, kGrid)) {
        CHECK(false);
        return;
    }
    const std::string before = Stored(g);
    CHECK(RackAddUnit(g, 0, 2, "rotate", nullptr));
    CHECK(RackAddUnit(g, 0, 3, "move", nullptr));
    CHECK(RackMoveUnit(g, 0, 3, 2, nullptr));
    CHECK(Units(RackModel(g)[0].units) == "Layers Grid Move Rotate");
    CHECK(RackRemoveUnit(g, 0, 2, nullptr));
    CHECK(RackRemoveUnit(g, 0, 2, nullptr));
    CHECK(Stored(g) == before);
}

TEST(rack_remove_unit_keeps_shared_macros_and_reclaims_unused_ones)
{
    Graph g;
    if (!Code(&g, kGrid)) {
        CHECK(false);
        return;
    }
    const std::string before = Stored(g);
    const uint32_t rotate = RackAddUnit(g, 0, 2, "rotate", nullptr);
    const uint32_t scale = RackAddUnit(g, 0, 3, "scale", nullptr);
    CHECK(rotate && scale);
    CHECK(LinkMacro(g, rotate, "rotation.z", false, 3));
    CHECK(LinkMacro(g, scale, "scale.x", false, 3));
    CHECK(LinkMacro(g, rotate, "rotation.x", false, 4));
    const uint32_t shared = g.Find(scale)->In("scale")->part[0].from;
    const uint32_t unused = g.Find(rotate)->In("rotation")->part[0].from;
    CHECK(shared && unused && g.Find(rotate)->In("rotation")->part[2].from == shared);
    CHECK(RackRemoveUnit(g, 0, 2, nullptr));
    CHECK(g.Find(shared) && !g.Find(unused));
    CHECK(RackRemoveUnit(g, 0, 2, nullptr));
    CHECK(!g.Find(shared) && Stored(g) == before);

    Graph h;
    if (!Code(&h, "a = circle()\no = a |> orbit(rotation: f3m1)\nb = o |> grid()\noutput(b)\n")) {
        CHECK(false);
        return;
    }
    CHECK(RackRemoveUnit(h, 0, 2, nullptr));
    CHECK(!h.FindKey("o") && !h.FindKey("f3m1"));
    const uint32_t target = AddNode(h, "set_position", "target", 0, 0);
    MacroWrite w;
    CHECK(Expose(h, target, "position", &w) && w.kind == MacroKind::Float3 && w.k == 0);
}

TEST(rack_remove_layers_refused)
{
    Graph g;
    CHECK(Code(&g, "g = grid(count_x: 3, count_y: 1)\noutput(g)\n"));
    const std::string before = Serialize(g);
    std::string why;
    CHECK(!RackRemoveUnit(g, 0, 0, &why) && !why.empty());
    CHECK(Serialize(g) == before);
}

TEST(rack_move_unit_down)
{
    Graph g;
    CHECK(Code(&g, "g = grid(count_x: 3, count_y: 1) |> scale(scale: vec(50, 50, 50)) |> fade(opacity: 40)\noutput(g)\n"));
    std::string why;
    CHECK(Units(RackModel(g)[0].units) == "Layers Grid Scale Fade");
    CHECK(RackCanDrop(g, 0, 2, 4) && !RackCanDrop(g, 0, 2, 2) && !RackCanDrop(g, 0, 2, 3));
    CHECK(RackMoveUnit(g, 0, 2, 4, &why));
    CHECK(Units(RackModel(g)[0].units) == "Layers Grid Fade Scale");
    const std::string code = GraphToCode(g);
    std::printf("%s", code.c_str());
    CHECK(code.find("scale: vec(50, 50, 50)") != std::string::npos && code.find("opacity: 40") != std::string::npos);
    CHECK(RoundTrips(g));
}

TEST(rack_cannot_drop_above_layers)
{
    Graph g;
    CHECK(Code(&g, "g = grid(count_x: 3, count_y: 1) |> fade(opacity: 40)\noutput(g)\n"));
    std::string why;
    CHECK(!RackCanDrop(g, 0, 2, 0) && !RackCanDrop(g, 0, 0, 3));
    CHECK(!RackMoveUnit(g, 0, 2, 0, &why));
    CHECK(RackAddUnit(g, 0, 0, "rotate", &why) == 0);
}

TEST(rack_add_unit_keys)
{
    Graph g;
    CHECK(Code(&g, "g = grid(count_x: 3, count_y: 1) |> fade(opacity: 40)\noutput(g)\n"));
    std::string why;
    const uint32_t r = RackAddUnit(g, 0, 3, "rotate", &why);
    CHECK(r && g.Find(r) && g.Find(r)->key == "g_rotate");
    CHECK(Units(RackModel(g)[0].units) == "Layers Grid Fade Rotate");
    const uint32_t s = RackAddUnit(g, 0, 2, "scale", &why);
    CHECK(s && Units(RackModel(g)[0].units) == "Layers Grid Scale Fade Rotate");
    // the kinds offered
    const auto kinds = RackAddKindsV2(g, 0);
    auto has = [&](const char* k) { return std::find(kinds.begin(), kinds.end(), k) != kinds.end(); };
    CHECK(has("grid") && has("circle") && has("rotate") && has("orbit") && has("flatten") && has("pick_layer") && !has("set_layer"));
    CHECK(RoundTrips(g));
}

TEST(rack_layers_require_a_first_placement)
{
    Graph original;
    if (!Code(&original, "g = grid() |> rotate()\noutput(g)\n")) {
        CHECK(false);
        return;
    }
    CHECK(Units(RackModel(original)[0].units) == "Layers Grid Rotate");
    const std::string before = Serialize(original);
    std::string why;
    Graph g = original;
    CHECK(!RackCanDrop(g, 0, 2, 1));
    CHECK(!RackMoveUnit(g, 0, 2, 1, &why) && !why.empty());
    CHECK(Serialize(g) == before);
    g = original;
    why.clear();
    CHECK(!RackCanDrop(g, 0, 1, 3));
    CHECK(!RackMoveUnit(g, 0, 1, 3, &why) && !why.empty());
    CHECK(Serialize(g) == before);
    g = original;
    why.clear();
    CHECK(!RackRemoveUnit(g, 0, 1, &why) && !why.empty());
    CHECK(Serialize(g) == before);
    g = original;
    why.clear();
    CHECK(!RackAddUnit(g, 0, 1, "rotate", &why) && !why.empty());
    CHECK(Serialize(g) == before);

    if (!Code(&g, kGrid)) {
        CHECK(false);
        return;
    }
    CHECK(!RackRemoveUnit(g, 0, 1, &why));
    CHECK(RackAddUnit(g, 0, 2, "circle", &why));
    CHECK(RackCanDrop(g, 0, 1, 3));
    CHECK(RackRemoveUnit(g, 0, 1, &why));
    CHECK(Units(RackModel(g)[0].units) == "Layers Circle");
}

TEST(rack_add_merge_unit_builds_two_lanes)
{
    Graph g;
    if (!Code(&g, "g = points(1)\nf = g |> fade(opacity: 60)\noutput(f)\n")) {
        CHECK(false);
        return;
    }
    const auto kinds = RackAddKindsV2(g, 0);
    CHECK(std::find(kinds.begin(), kinds.end(), "merge") != kinds.end());
    const uint32_t start = g.FindKey("g")->id;
    const uint32_t merge = RackAddUnit(g, 0, 2, "merge", nullptr);
    CHECK(merge && Units(RackModel(g)[0].units) == "Layers Points Merge[Points | Points] Fade");
    const Node* m = g.Find(merge);
    if (!m) return;
    const Node* center = g.Find(m->In("a")->link.from);
    const Node* other = g.Find(m->In("b")->link.from);
    CHECK(center && other && center->id != other->id);
    if (!center || !other) return;
    for (const Node* lane : {center, other}) {
        CHECK(lane->type == "points" && AsInt(lane->In("count")->value) == 1);
        CHECK(lane->In("geometry")->link.from == start);
    }
    // Create Circle in the rack and wire it in place of the second Points lane.
    const uint32_t second = other->id;
    const uint32_t ring = RackAddUnit(g, 0, 3, "circle", nullptr);
    CHECK(ring && Units(RackModel(g)[0].units) == "Layers Points Merge[Points | Points] Circle Fade");
    if (!ring) return;
    CHECK(RackSetValueText(g, ring, "count", "3", nullptr));
    CHECK(RackSetValueText(g, ring, "radius", "10", nullptr));
    g.Find(ring)->In("geometry")->link = {start, 0};
    g.Find(merge)->In("b")->link = {ring, 0};
    g.FindKey("f")->In("geometry")->link = {merge, 0};
    CHECK(RemoveNode(g, second));
    CHECK(Units(RackModel(g)[0].units) == "Layers Points Merge[Points | Circle] Fade");
    const auto copies = Evaluate(g, CtxS()).elements;
    CHECK(copies.size() == 4);
    size_t atCenter = 0, onRing = 0;
    for (const auto& copy : copies) {
        const double radius = std::hypot(copy.pos[0], copy.pos[1]);
        atCenter += radius < 1e-8;
        onRing += std::fabs(radius - 10) < 1e-8;
    }
    CHECK(atCenter == 1 && onRing == 3);
    CHECK(RoundTrips(g));
}

TEST(rack_merge_flatten_rotates_each_copy_in_place)
{
    Graph base;
    if (!Code(&base, "c = circle(count: 3, radius: 10)\ng = c |> grid(count_x: 2, count_y: 2, spacing_x: 100, spacing_y: 80)\noutput(g)\n")) {
        CHECK(false);
        return;
    }
    const int rack = (int)RackModel(base).size() - 1;
    const auto original = Evaluate(base, CtxS()).elements;
    double rotation[9];
    dxg::RotationXYZ(0, 0, 30, rotation);
    for (const bool flatten : {false, true}) {
        Graph g = base;
        if (flatten) CHECK(RackAddUnit(g, rack, 0, "flatten", nullptr));
        const uint32_t rotate = RackAddUnit(g, rack, flatten ? 1 : 0, "rotate", nullptr);
        CHECK(rotate && RackSetValueText(g, rotate, "rotation.z", "30", nullptr));
        CHECK(Units(RackModel(g).back().units) == (flatten ? "Flatten Rotate" : "Rotate"));
        const auto copies = Evaluate(g, CtxS()).elements;
        CHECK(copies.size() == 12 && original.size() == 12);
        if (copies.size() != 12 || original.size() != 12) continue;
        for (size_t first = 0; first < copies.size(); first += 3) {
            double cx = 0, cy = 0;
            for (size_t i = first; i < first + 3; ++i)
                cx += original[i].pos[0] / 3, cy += original[i].pos[1] / 3;
            for (size_t i = first; i < first + 3; ++i) {
                const double x = original[i].pos[0], y = original[i].pos[1];
                const double expectedX = flatten ? x : cx + rotation[0] * (x - cx) + rotation[1] * (y - cy);
                const double expectedY = flatten ? y : cy + rotation[3] * (x - cx) + rotation[4] * (y - cy);
                CHECK(std::fabs(copies[i].pos[0] - expectedX) < 1e-8);
                CHECK(std::fabs(copies[i].pos[1] - expectedY) < 1e-8);
                CHECK(std::fabs(copies[i].basis[0] - rotation[0]) < 1e-8);
                CHECK(std::fabs(copies[i].basis[3] - rotation[3]) < 1e-8);
            }
        }
    }
}

TEST(rack_add_placement_on_top)
{
    Graph g;
    CHECK(Code(&g, "layers = merge(layer(1), layer(2))\ng = layers |> grid(count_x: 2, count_y: 1)\noutput(g)\n"));
    std::string why;
    CHECK(RackAddUnit(g, 0, 1, "circle", &why) != 0);
    CHECK(Units(RackModel(g)[0].units) == "Layers Circle Grid");
    LayersSpec s;
    CHECK(ReadLayers(g, RackModel(g)[0].units[0].node, &s) && s.rows.size() == 2);
}

TEST(rack_layers_second_row_adds_pick_layer)
{
    Graph g;
    CHECK(Code(&g, "g = grid(count_x: 4, count_y: 1)\noutput(g)\n"));
    std::string why;
    LayersSpec s;
    s.rows = {{1, 1, ""}};
    CHECK(RackSetLayers(g, 0, s, {-1}, &why));
    CHECK(Units(RackModel(g)[0].units) == "Layers Grid" && Src(g) == "1 1 1 1");
    s.rows = {{1, 1, ""}, {2, 1, ""}};
    CHECK(RackSetLayers(g, 0, s, {0, -1}, &why));
    CHECK(Units(RackModel(g)[0].units) == "Layers Grid Pick Layer");
    CHECK(Src(g) == "1 2 1 2");
    CHECK(RoundTrips(g));
}

TEST(rack_layers_rows_follow)
{
    Graph g;
    CHECK(Code(&g, "layers = merge(layer(1), layer(2))\ng = layers |> grid(count_x: 60, count_y: 1)\np = g |> pick(0, from: layers)\n"
                   "q = p |> pick(0, from: layers)\noutput(q)\n"));
    PickLayerSpec top;
    top.n = {1, 1};
    CHECK(WritePickLayer(g, g.FindKey("p")->id, top));
    PickLayerSpec low;
    low.random = true, low.seed = 3, low.n = {30, 70};
    CHECK(WritePickLayer(g, g.FindKey("q")->id, low));
    SelectionSpec sel;
    sel.rows = {SelRow{}};
    sel.rows[0].indices = "1-30";
    CHECK(WriteSelection(g, g.FindKey("q")->id, sel));
    const std::string before = Src(g);
    std::string why;
    LayersSpec s;
    s.rows = {{1, 1, ""}, {2, 1, ""}, {3, 1, ""}};
    CHECK(RackSetLayers(g, 0, s, {0, 1, -1}, &why));
    PickLayerSpec a, b;
    CHECK(ReadPickLayer(g, g.FindKey("p")->id, &a) && ReadPickLayer(g, g.FindKey("q")->id, &b));
    std::printf("  p: %g %g %g  q: %g %g %g\n", a.n[0], a.n[1], a.n[2], b.n[0], b.n[1], b.n[2]);
    CHECK(a.n == std::vector<double>({1, 1, 1}) && b.n == std::vector<double>({30, 70, 0}));
    // the random copies keep their layers (the new row takes no share in q)
    const std::string after = Src(g);
    CHECK(after.substr(0, 59) == before.substr(0, 59));
    // reordered: the rows' values and keys go with them
    s.rows = {{2, 1, ""}, {1, 1, ""}, {3, 1, ""}};
    CHECK(RackSetLayers(g, 0, s, {1, 0, 2}, &why));
    CHECK(ReadPickLayer(g, g.FindKey("q")->id, &b) && b.n == std::vector<double>({70, 30, 0}));
    CHECK(Src(g).substr(0, 59) == before.substr(0, 59));
    // removed: its values go
    s.rows = {{2, 1, ""}, {3, 1, ""}};
    CHECK(RackSetLayers(g, 0, s, {0, 2}, &why));
    CHECK(ReadPickLayer(g, g.FindKey("q")->id, &b) && b.n == std::vector<double>({70, 0}));
    CHECK(RoundTrips(g));
}

TEST(rack_merge_rack_add_unit)
{
    Graph g;
    CHECK(Code(&g, "g = grid(count_x: 3, count_y: 1)\noutput(g)\n"));
    std::string why;
    const int mr = (int)RackModel(g).size() - 1;
    const auto kinds = RackAddKindsV2(g, mr);
    auto has = [&](const char* k) { return std::find(kinds.begin(), kinds.end(), k) != kinds.end(); };
    CHECK(has("set_layer") && !has("pick_layer") && has("rotate"));
    CHECK(RackAddUnit(g, mr, 0, "rotate", &why) != 0);
    const auto chains = RackModel(g);
    std::printf("  %s\n%s", Model(g).c_str(), GraphToCode(g).c_str());
    CHECK(chains.size() == 2 && chains.back().merge && Units(chains.back().units) == "Rotate");
    CHECK(GraphToCode(g).find("merge(") != std::string::npos && GraphToCode(g).find("leaves") == std::string::npos);
    CHECK(RackAddUnit(g, mr, 1, "set_layer", &why) != 0);
    CHECK(Units(RackModel(g).back().units) == "Rotate Set Layer");
    CHECK(RoundTrips(g));
}

TEST(rack_merge_set_layer_is_left_of_output)
{
    Graph g;
    if (!Code(&g, "g = grid()\noutput(g)\n")) {
        CHECK(false);
        return;
    }
    const Node* initialOut = g.OutputNode();
    const uint32_t neighbor = AddNodeAt(g, "points", initialOut->x - kNodeColumnStep - kNodeRowHeight,
                                       initialOut->y - kNodeRowHeight);
    const int mr = (int)RackModel(g).size() - 1;
    const uint32_t id = RackAddUnit(g, mr, 0, "set_layer", nullptr);
    const Node* out = g.OutputNode();
    const Node* set = g.Find(id);
    CHECK(set && out && out->In("geometry")->link.from == id);
    CHECK(set && out && set->x < out->x);
    if (!set) return;
    const Node* merge = g.Find(set->In("geometry")->link.from);
    CHECK(merge && merge->type == "merge");
    CHECK(g.Find(neighbor) != nullptr);
    const int height = NodeCardHeight((int)set->inputs.size());
    for (const Node& n : g.nodes) {
        if (n.id == id || std::fabs(n.x - set->x) >= kNodeWidth) continue;
        CHECK(n.y - set->y >= height + kNodeRowHeight);
    }
}

TEST(rack_merge_set_layer_without_takers)
{
    Graph g;
    const uint32_t outId = AddNodeAt(g, "output", 0, 0);
    if (!outId) {
        CHECK(false);
        return;
    }
    // The Output's geometry can be found by name, while the taker scan sees
    // only the unconnected slot in the position of the defined input.
    auto& inputs = g.Find(outId)->inputs;
    inputs.insert(inputs.begin(), InputSlot{});
    const uint32_t id = RackAddUnit(g, 0, 0, "set_layer", nullptr);
    const Node* set = g.Find(id);
    CHECK(set && set->type == "set_source");
    if (!set) return;
    const Node* out = g.Find(outId);
    const Node* merge = g.Find(out->In("geometry")->link.from);
    CHECK(merge && merge->type == "merge");
    if (!merge) return;
    CHECK(set->In("geometry")->link.from == merge->id);
    CHECK(set->x == out->x - kNodeColumnStep);
    // Three rows, a 22 px title, 4 px bottom padding, and a one-row gap.
    CHECK(merge->y - set->y == 106);
}

TEST(rack_set_block_body_uses_code_statements)
{
    Graph g;
    if (!Code(&g, "g = grid()\nb = g |> each { scale *= 2 }\noutput(b)\n")) {
        CHECK(false);
        return;
    }
    const auto model = RackModel(g);
    CHECK(!model.empty());
    if (model.empty()) return;
    const RackUnit* block = UnitNamed(model.front().units, "Set Block");
    CHECK(block && block->canOpen && block->text == "  scale = scale * 2\n");
    CHECK(block && GraphToCode(g).find("{\n" + block->text + "}") != std::string::npos);
}

TEST(rack_lanes_add_remove)
{
    Graph g;
    CHECK(Code(&g, "x = grid(count_x: 2, count_y: 1)\na = x |> points(1)\nb = x |> circle(count: 3, radius: 10)\ny = merge(a, b)\n"
                   "z = y |> circle(count: 4, radius: 100)\noutput(z)\n"));
    std::string why;
    CHECK(RackAddLane(g, 0, 2, &why));
    CHECK(Units(RackModel(g)[0].units) == "Layers Grid Merge[Points | Circle | Points] Circle");
    CHECK(RackRemoveLane(g, 0, 2, 0, &why));
    CHECK(Units(RackModel(g)[0].units) == "Layers Grid Merge[Circle | Points] Circle");
    CHECK(!RackRemoveLane(g, 0, 2, 0, &why) && !why.empty());
    std::printf("%s", GraphToCode(g).c_str());
    CHECK(RoundTrips(g));
}

TEST(make_local_copy)
{
    Graph g;
    CHECK(Code(&g, "group lift(geometry: geometry) {\n    return geometry |> move(position: vec(0, 10, 0))\n}\n"
                   "a = grid(count_x: 2, count_y: 1) |> lift()\nb = points(1) |> lift()\nm = merge(a, b)\noutput(m)\n"));
    std::string name;
    const Node* call = nullptr;
    for (const Node& n : g.nodes)
        if (n.type == "lift" && !call) call = &n;
    CHECK(call && MakeLocalCopy(g, call->id, &name));
    std::printf("  %s\n", name.c_str());
    int lift = 0, copy = 0;
    for (const Node& n : g.nodes) lift += n.type == "lift", copy += n.type == name;
    CHECK(!name.empty() && name != "lift" && lift == 1 && copy == 1 && FindUserGroup(g, name));
    Graph back;
    CHECK(Code(&back, GraphToCode(g)));
}

TEST(rack_model_formula_fields)
{
    // a formula that reads element values in place (weight, a named attribute) is not a field: that step is text
    for (const char* f : {"weight * 100", "pick * 50", "attr(\"ix\") * 10", "index * 2"}) {
        Graph g;
        CHECK(Code(&g, std::string("g = grid(count_x: 3, count_y: 1) |> fade(opacity: ") + f + ")\noutput(g)\n"));
        const std::string u = Units(RackModel(g)[0].units);
        CHECK(u.find("Text(") != std::string::npos);
        if (u.find("Text(") == std::string::npos) std::printf("  field: %s\n", f);
    }
    // macros and numbers only: a field (names that only contain "id" or "count" too)
    Graph h;
    CHECK(Code(&h, "g = grid(count_x: 3, count_y: 1, spacing_x: m2 / 2, spacing_y: max(m3, 10) + i1)\noutput(g)\n"));
    CHECK(Units(RackModel(h)[0].units) == "Layers Grid");
}

TEST(rack_step_code)
{
    // a text unit shows the statement the code view writes for its step
    Graph g;
    CHECK(Code(&g, "h = points(3)\ng = grid(count_x: 3, count_y: 1) |> fade(opacity: at(h, 0).position.x) |> rotate(rotation: vec(0, 0, 30))\noutput(g)\n"));
    const auto units = RackModel(g)[0].units;
    const RackUnit* t = nullptr;
    for (const RackUnit& u : units)
        if (u.kind == RackUnit::Text) t = &u;
    CHECK(t != nullptr);
    if (!t) return;
    const std::string s = RackStepCode(g, t->node);
    std::printf("  %s\n", s.c_str());
    CHECK(s.find("fade(") != std::string::npos && s.find("at(") != std::string::npos && s.find('\n') == std::string::npos);
    Graph h;
    CHECK(Code(&h, "x = grid(count_x: 2, count_y: 1)\na = x |> fade(opacity: 50)\nb = x |> rotate(rotation: vec(0, 0, 30))\nc = points(1)\nm = merge(a, b, c)\noutput(m)\n"));
    CHECK(RackStepCode(h, h.FindKey("x")->id) == "x = grid(count_x: 2, count_y: 1)");
}

TEST(rack_add_chain_v2_preserves_layers_and_reuses_output_merge)
{
    Graph g;
    const bool parsed = Code(&g, "layers = merge(layer(1), layer(2))\ng = layers |> grid(count_x: 2, count_y: 1)\noutput(g)\n");
    CHECK(parsed);
    if (!parsed) return;
    const uint32_t original = g.FindKey("g")->id, layersId = g.FindKey("layers")->id;
    CHECK(RackAddChainV2(g) == 1);
    const Node* merge = g.Find(g.OutputNode()->In("geometry")->link.from);
    CHECK(merge && merge->type == "merge" && merge->id != layersId);
    if (!merge) return;
    const uint32_t mergeId = merge->id;
    CHECK(merge->In("a")->link.from == original);
    CHECK(g.Find(original)->In("geometry")->link.from == layersId);
    CHECK(RackAddChainV2(g) == 2);
    CHECK(g.OutputNode()->In("geometry")->link.from == mergeId);
    const auto model = RackModel(g);
    CHECK(model.size() == 4);
    if (model.size() != 4) return;
    CHECK(Units(model[0].units) == "Layers Grid");
    CHECK(Units(model[1].units) == "Layers Grid" && model[1].name == "Grid of This Layer");
    CHECK(Units(model[2].units) == "Layers Grid" && model[3].merge && model[3].units.empty());
    CHECK(RoundTrips(g));
}

TEST(rack_set_chain_name_v2_renames_and_restores_default)
{
    Graph g;
    const bool parsed = Code(&g, "g = grid() |> rotate()\nh = circle(count: 3)\nm = merge(g, h)\noutput(m)\n");
    CHECK(parsed);
    if (!parsed) return;
    const auto before = RackModel(g);
    if (before.size() != 3) {
        CHECK(before.size() == 3);
        return;
    }
    CHECK(RackSetChainNameV2(g, 0, "Stars"));
    CHECK(RackModel(g)[0].name == "Stars" && RackModel(g)[1].name == before[1].name);
    CHECK(g.Find(before[0].units.back().node)->label == "Stars");
    const std::string code = GraphToCode(g);
    CHECK(code.find("// Stars\ng = grid() |> rotate()\n") != std::string::npos);
    const std::string renamed = Serialize(g);
    Graph saved;
    CHECK(Parse(renamed, &saved) && RackModel(saved)[0].name == "Stars");
    CHECK(Code(&saved, GraphToCode(g)) && RackModel(saved)[0].name == "Stars");
    CHECK(!RackSetChainNameV2(g, 2, "Result") && !RackSetChainNameV2(g, -1, "Missing"));
    CHECK(Serialize(g) == renamed);
    CHECK(RackSetChainNameV2(g, 0, ""));
    CHECK(RackModel(g)[0].name == before[0].name);
}

TEST(rack_remove_chain_v2_takes_its_nodes_and_keeps_shared_ones)
{
    Graph g;
    const bool parsed = Code(&g,
        "x = grid(count_x: 2, count_y: 1)\n"
        "a = x |> fade(opacity: 50)\n"
        "layers = merge(layer(1), layer(2))\n"
        "b = layers |> circle(count: i1 * 2) |> pick(index_table(\"0 1\"), from: layers)\n"
        "c = x |> rotate(rotation: vec(0, 0, 30))\n"
        "d = points(1)\n"
        "m = merge(a, b, c, d)\n"
        "output(m)\n");
    CHECK(parsed);
    if (!parsed) return;
    const auto before = RackModel(g);
    CHECK(before.size() == 5);
    if (before.size() != 5) return;
    const uint32_t mergeId = g.FindKey("m")->id;
    std::string why;
    CHECK(RackRemoveChainV2(g, 1, &why));
    // b's nodes and its value nodes go; the macro node too, since nothing else reads it
    CHECK(!g.FindKey("layers") && !g.FindKey("b"));
    for (const Node& n : g.nodes) CHECK(n.type != "circle" && n.type != "layer" && n.type != "pick" && n.type != "index_table");
    // the others stay; b's Merge input is unwired and the others keep their letters
    CHECK(g.FindKey("x") && g.FindKey("a") && g.FindKey("c") && g.FindKey("m"));
    CHECK(!g.Find(mergeId)->In("b")->link.from && g.Find(mergeId)->In("c")->link.from == g.FindKey("c")->id);
    const auto after = RackModel(g);
    CHECK(after.size() == 4 && Units(after[0].units) == Units(before[0].units) &&
          Units(after[1].units) == Units(before[2].units) && Units(after[2].units) == Units(before[3].units) && after[3].merge);
    {
        // the code reads back as the same graph (a read writes the statements in its own order)
        Graph back;
        std::vector<Diag> errs, notes;
        std::string why;
        CHECK(ApplyCode(back, GraphToCode(g), &errs, &notes) && SameGraph(g, back, &why));
        CHECK(GraphToCode(g).find("m = merge(a, c: c, d: d)") != std::string::npos);
    }
    // the shared x stays while c reads it, and goes with the last chain that reads it
    CHECK(RackRemoveChainV2(g, 0, &why));
    CHECK(g.FindKey("x") && !g.FindKey("a"));
    CHECK(RackRemoveChainV2(g, 0, &why));
    CHECK(!g.FindKey("x") && !g.FindKey("c") && g.FindKey("d") && g.FindKey("m"));
    CHECK(RackModel(g).size() == 2 && RackModel(g)[1].merge);
    // a new chain takes the first free input
    CHECK(RackAddChainV2(g) == 0 && g.Find(mergeId)->In("a")->link.from);
}

TEST(rack_remove_chain_v2_refusals)
{
    Graph g;
    const bool parsed = Code(&g,
        "a = grid(count_x: 2, count_y: 1)\n"
        "layers = merge(layer(1), a |> points(1))\n"
        "b = layers |> circle(count: 3) |> pick(index_table(\"0 1\"), from: layers)\n"
        "m = merge(a, b)\n"
        "output(m)\n");
    CHECK(parsed);
    if (!parsed) return;
    const std::string saved = Serialize(g);
    std::string why;
    // a is a row of b's Layers; the Merge rack and missing chains are refused
    CHECK(!RackRemoveChainV2(g, 0, &why) && !why.empty());
    CHECK(!RackRemoveChainV2(g, 2, &why) && !RackRemoveChainV2(g, 3, &why) && !RackRemoveChainV2(g, -1, &why));
    CHECK(Serialize(g) == saved);
    // b goes; a, which b's Layers read, stays in the Merge
    CHECK(RackRemoveChainV2(g, 1, &why));
    CHECK(g.FindKey("a") && !g.FindKey("layers") && !g.FindKey("b"));
    for (const Node& n : g.nodes) CHECK(n.type != "points");
    CHECK(RackModel(g).size() == 2 && RackModel(g)[0].usedIn.empty());
}

TEST(rack_remove_chain_v2_without_a_merge_unwires_the_output)
{
    Graph g;
    const bool parsed = Code(&g, "g = grid(count_x: i1) |> rotate()\noutput(g)\n");
    CHECK(parsed);
    if (!parsed) return;
    std::string why;
    CHECK(RackRemoveChainV2(g, 0, &why));
    CHECK(g.OutputNode() && !g.OutputNode()->In("geometry")->link.from);
    CHECK(g.nodes.size() == 1);
    CHECK(RackModel(g).size() == 1 && RackModel(g)[0].merge);
    CHECK(RackAddChainV2(g) == 0);
}

TEST(rack_set_chain_name_v2_preserves_other_labels)
{
    Graph g;
    if (!Code(&g, "g = grid()\nr = g |> rotate()\nf = r |> fade()\noutput(f)\n")) {
        CHECK(false);
        return;
    }
    const std::string defaultName = RackModel(g)[0].name;
    g.FindKey("r")->label = "intermediate note";
    CHECK(RackModel(g)[0].name == defaultName);
    g.FindKey("f")->label = "last label";
    CHECK(RackModel(g)[0].name == "last label");
    CHECK(RackSetChainNameV2(g, 0, "Stars"));
    CHECK(RackModel(g)[0].name == "Stars");
    CHECK(g.FindKey("g")->label.empty());
    CHECK(g.FindKey("r")->label == "intermediate note");
    CHECK(g.FindKey("f")->label == "Stars");
    CHECK(RackSetChainNameV2(g, 0, ""));
    CHECK(RackModel(g)[0].name == defaultName);
    CHECK(g.FindKey("r")->label == "intermediate note");
}

TEST(rack_field_preserves_author_label)
{
    Graph g;
    if (!Code(&g, "group lift(geometry: geometry, offset = 10, z_offset = 0) {\n"
                  "  return geometry |> move(position: vec(offset, 0, z_offset))\n}\n"
                  "g = points(1) |> lift()\noutput(g)\n")) {
        CHECK(false);
        return;
    }
    g.groups.front().def.inputs[1].label = "x offset";
    const auto model = RackModel(g);
    const RackUnit* lift = UnitNamed(model[0].units, "lift");
    CHECK(lift && lift->fields.size() == 2 && lift->fields[0].label == "x offset" && lift->fields[1].label == "Z Offset");
}

TEST(rack_pick_layer_candidates_keep_layer_spans_and_chain_keys)
{
    Graph g;
    const bool parsed = Code(&g, "a = circle(count: 3)\nlayers = merge(layer(3, count: 2), a |> points(1), layer(-1))\n"
                  "g = layers |> grid(count_x: 4, count_y: 1)\np = g |> pick(index_table(\"0 1 2 3\"), from: layers)\noutput(p)\n");
    CHECK(parsed);
    if (!parsed) return;
    LayersSpec spec;
    CHECK(ReadPickLayerCandidates(g, g.FindKey("p")->id, &spec));
    CHECK(spec.rows.size() == 3);
    if (spec.rows.size() != 3) return;
    CHECK(spec.rows[0].layer == 3 && spec.rows[0].count == 2 && spec.rows[0].chain.empty());
    CHECK(spec.rows[1].chain == "a");
    CHECK(spec.rows[2].layer == -1 && spec.rows[2].chain.empty());
    CHECK(!ReadPickLayerCandidates(g, g.FindKey("g")->id, &spec));
    CHECK(!ReadPickLayerCandidates(g, 0, &spec));
}

TEST(rack_pick_from_choices)
{
    Graph g;
    if (!Code(&g, "layers = merge(layer(1), layer(2))\ng = layers |> grid()\np = g |> pick(0, from: layers)\noutput(p)\n")) {
        CHECK(false);
        return;
    }
    const uint32_t pick = g.FindKey("p")->id;
    const auto levels = RackLevels(g, pick, true);
    CHECK(levels.size() == 2);
    if (levels.size() == 2) {
        CHECK(levels[0].ref.empty() && levels[0].label == "Auto");
        CHECK(levels[1].ref == "layers" && levels[1].label == "Merge");
    }
    CHECK(RackLevelLabel(g, pick, true) == "Merge");
}

TEST(rack_layer_sequence_shows_one_cycle_and_its_next_head)
{
    Graph g;
    const bool parsed = Code(&g, "layers = merge(layer(1), layer(2), layer(3))\ng = layers |> grid(count_x: 6, count_y: 1)\n"
                  "p = g |> pick(index_table(\"0 0 1 2 2 2\"), from: layers)\noutput(p)\n");
    CHECK(parsed);
    if (!parsed) return;
    const uint32_t pick = g.FindKey("p")->id;
    CHECK(RackLayerSequence(g, pick) == "1 1 2 3 3 3 │ 1 1 2 …   (row by row →)");
    PickLayerSpec spec;
    CHECK(ReadPickLayer(g, pick, &spec));
    spec.start = 3;
    CHECK(WritePickLayer(g, pick, spec));
    CHECK(RackLayerSequence(g, pick) == "2 3 3 3 1 1 │ 2 3 3 …   (row by row →)");
    spec.random = true;
    CHECK(WritePickLayer(g, pick, spec));
    CHECK(RackLayerSequence(g, pick).empty());

    Graph h;
    const bool secondParsed = Code(&h, "g = points(6)\nm = merge(g)\ns = m |> set_source(index_table(\"2 2 4 4 4\"))\noutput(s)\n");
    CHECK(secondParsed);
    if (!secondParsed) return;
    const uint32_t set = h.FindKey("s")->id;
    CHECK(RackLayerSequence(h, set) == "3 3 5 5 5 │ 3 3 5 …   (copy by copy →)");
    SetLayerSpec allocation;
    CHECK(ReadSetLayer(h, set, &allocation));
    allocation.random = true;
    CHECK(WriteSetLayer(h, set, allocation));
    CHECK(RackLayerSequence(h, set).empty());
}

TEST(rack_lanes_addressed_by_node_remove_nested_units)
{
    Graph g;
    const bool parsed = Code(&g, "g = grid()\na = g |> points(1)\nb = g |> circle(count: 3)\nc = g |> points(2)\n"
                  "d = a |> points(3)\ne = a |> circle(count: 4)\ninner = merge(d, e)\n"
                  "outer = merge(inner, b, c)\noutput(outer)\n");
    CHECK(parsed);
    if (!parsed) return;
    const uint32_t inner = g.FindKey("inner")->id, outer = g.FindKey("outer")->id;
    const uint32_t a = g.FindKey("a")->id;
    CHECK(LinkMacro(g, a, "count", true, 1));
    const uint32_t value = g.Find(a)->In("count")->link.from;
    CHECK(value != 0);
    std::string why;
    CHECK(RackAddLane(g, inner, &why));
    CHECK(g.FindKey("inner_c") && g.Find(inner)->In("c")->link.from == g.FindKey("inner_c")->id);
    CHECK(Units(RackModel(g)[0].units) == "Layers Grid Merge[Points Merge[Points | Circle | Points] | Circle | Points]");
    Graph withoutMerge = g;
    CHECK(RackRemoveUnit(withoutMerge, 0, 2, &why));
    CHECK(!withoutMerge.Find(inner) && !withoutMerge.Find(outer) && !withoutMerge.FindKey("d") && !withoutMerge.FindKey("e"));
    CHECK(!withoutMerge.Find(value));
    CHECK(Units(RackModel(withoutMerge)[0].units) == "Layers Grid");
    CHECK(RackRemoveLane(g, outer, 0, &why));
    CHECK(!g.FindKey("a") && !g.FindKey("inner") && !g.FindKey("inner_c") && !g.FindKey("d") && !g.FindKey("e"));
    CHECK(!g.Find(value));
    CHECK(g.FindKey("g") && g.FindKey("b") && g.FindKey("c"));
    CHECK(Units(RackModel(g)[0].units) == "Layers Grid Merge[Circle | Points]");
    const std::string before = Serialize(g);
    CHECK(!RackRemoveLane(g, outer, 0, &why) && !why.empty());
    CHECK(Serialize(g) == before);
    CHECK(RoundTrips(g));
}

TEST(rack_move_unit_preserves_arguments_and_leaves_refused_graph_untouched)
{
    Graph g;
    const bool parsed = Code(&g, "g = grid(count_x: 4, count_y: 1)\nr = g |> rotate(rotation: vec(0, 0, 30))\n"
                  "s = r |> fade(opacity: 45)\noutput(s)\n");
    CHECK(parsed);
    if (!parsed) return;
    std::string why;
    const std::string before = Serialize(g);
    CHECK(!RackMoveUnit(g, 0, 3, 0, &why) && !why.empty());
    CHECK(Serialize(g) == before);
    CHECK(RackMoveUnit(g, 0, 3, 2, &why));
    CHECK(Units(RackModel(g)[0].units) == "Layers Grid Fade Rotate");
    CHECK(AsFloat(g.FindKey("s")->In("opacity")->value) == 45);
    CHECK(GraphToCode(g).find("rotate(rotation: vec(0, 0, 30)") != std::string::npos);
    const std::string moved = Serialize(g);
    CHECK(!RackMoveUnit(g, 0, 2, 3, &why) && Serialize(g) == moved);
    CHECK(RoundTrips(g));

    Graph h;
    const bool secondParsed = Code(&h, "g = grid()\nm = merge(g)\nr = m |> rotate()\ns = r |> fade(opacity: 45)\noutput(s)\n");
    CHECK(secondParsed);
    if (!secondParsed) return;
    CHECK(RackMoveUnit(h, 1, 1, 0, &why));
    CHECK(Units(RackModel(h).back().units) == "Fade Rotate");
    CHECK(h.FindKey("s")->In("geometry")->link.from == h.FindKey("m")->id);
    CHECK(RoundTrips(h));
}

TEST(rack_set_layers_removes_all_picks_when_this_layer_is_implicit)
{
    Graph g;
    const bool parsed = Code(&g, "layers = merge(layer(-1), layer(2), layer(3))\ng = layers |> grid(count_x: 4, count_y: 1)\n"
                  "p = g |> pick(index_table(\"0 1 2\"), from: layers)\na = p |> points(1)\n"
                  "b = g |> circle(count: 3)\nm = merge(a, b)\n"
                  "q = m |> pick(index_table(\"0 1 2\"), from: layers)\noutput(q)\n");
    CHECK(parsed);
    if (!parsed) return;
    const uint32_t p = g.FindKey("p")->id, q = g.FindKey("q")->id;
    const uint32_t top = g.FindKey("g")->id, merge = g.FindKey("m")->id;
    const uint32_t innerTable = g.Find(p)->In("value")->link.from, outerTable = g.Find(q)->In("value")->link.from;
    LayersSpec spec;
    spec.rows = {{-1, 1, ""}, {3, 1, ""}};
    std::string why;
    const std::string before = Serialize(g);
    CHECK(!RackSetLayers(g, 0, spec, {0}, &why) && Serialize(g) == before);
    CHECK(RackSetLayers(g, 0, spec, {0, 2}, &why));
    for (uint32_t id : {p, q}) {
        PickLayerSpec pick;
        CHECK(ReadPickLayer(g, id, &pick) && (pick.n == std::vector<double>{1, 1}));
    }
    const Node* innerPick = g.Find(p);
    const Node* outerPick = g.Find(q);
    CHECK(innerPick && outerPick);
    if (!innerPick || !outerPick) return;
    const uint32_t editedInnerTable = innerPick->In("value")->link.from;
    const uint32_t editedOuterTable = outerPick->In("value")->link.from;
    CHECK(!g.Find(innerTable) && !g.Find(outerTable));
    const Graph twoRows = g;
    for (const std::vector<int>& origin : {std::vector<int>{0}, std::vector<int>{}}) {
        g = twoRows;
        spec.rows = origin.empty() ? std::vector<LayersRow>{} : std::vector<LayersRow>{{-1, 1, ""}};
        CHECK(RackSetLayers(g, 0, spec, origin, &why));
        CHECK(!g.FindKey("layers") && !g.Find(p) && !g.Find(q));
        CHECK(!g.Find(editedInnerTable) && !g.Find(editedOuterTable));
        CHECK(g.FindKey("a")->In("geometry")->link.from == top);
        CHECK(g.OutputNode()->In("geometry")->link.from == merge);
        CHECK(Units(RackModel(g)[0].units) == "Layers Grid Merge[Points | Circle]");
        CHECK(RoundTrips(g));
    }
}
