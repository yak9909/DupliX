// The rack v2 model (design 08 "作り", "並べてつなぐ", "左の鎖の一覧と、Merge のラック"): units from the |> chains,
// one unit per step, kinds by depth.
#include <cstdio>
#include <string>
#include <vector>

#include "dxg5/edit.h"
#include "dxg5/lang.h"
#include "dxg5/rack2.h"
#include "test.h"

using namespace dx5;

namespace {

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
