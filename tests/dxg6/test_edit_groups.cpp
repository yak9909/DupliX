// Plan F3a: the user's groups on the new core (copy for yourself, open, write back, Ctrl+G, ungroup).
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

#include "dxg6/edit.h"
#include "dxg6/eval.h"
#include "dxg6/lang.h"
#include "dxg6/viewparts.h"
#include "helpers.h"
#include "test.h"

using namespace dx5;

namespace {

uint32_t TypeId(const Graph& g, const std::string& type)
{
    for (const Node& n : g.nodes)
        if (n.type == type) return n.id;
    return 0;
}

// the same elements drawn (place, basis, scale, opacity, visible)
bool SameDraw(const dxg::EvalResult& a, const dxg::EvalResult& b, double eps = 1e-9)
{
    if (a.elements.size() != b.elements.size()) {
        std::printf("  %zu elements, then %zu\n", a.elements.size(), b.elements.size());
        return false;
    }
    for (size_t i = 0; i < a.elements.size(); i++) {
        const dxg::Element &x = a.elements[i], &y = b.elements[i];
        bool same = std::abs(x.opacity - y.opacity) <= eps && x.visible == y.visible;
        for (int k = 0; k < 3; k++) same = same && std::abs(x.pos[k] - y.pos[k]) <= eps && std::abs(x.scale[k] - y.scale[k]) <= eps;
        for (int k = 0; k < 9; k++) same = same && std::abs(x.basis[k] - y.basis[k]) <= eps;
        if (!same) {
            std::printf("  element %zu: (%g, %g, %g) then (%g, %g, %g)\n", i, x.pos[0], x.pos[1], x.pos[2], y.pos[0], y.pos[1], y.pos[2]);
            return false;
        }
    }
    return true;
}

bool RoundTrips(const Graph& g)
{
    Graph back;
    std::vector<Diag> errors, notes;
    const std::string code = GraphToCode(g);
    if (!CodeToGraph(code, Graph(), &back, &errors, &notes)) {
        std::printf("  %s\n%s\n", errors.empty() ? "" : errors[0].msg.c_str(), code.c_str());
        return false;
    }
    std::string why;
    if (!SameGraph(g, back, &why)) {
        std::printf("  %s\n%s\n", why.c_str(), code.c_str());
        return false;
    }
    return true;
}

}  // namespace

// ---- Task 1: copy for yourself, open, the body's frames ----

TEST(copy_group_same_draw)
{
    Graph g = DefaultPreset().graph;
    EvalContext ctx = TestCtx();
    ctx.macro = [](int k, double) { return k == 1 ? 120.0 : k == 2 ? 80.0 : 0.0; };
    ctx.intMacro = [](int k, double) { return k == 0 ? int64_t(3) : int64_t(0); };
    const auto before = Evaluate(g, ctx);
    const uint32_t grid = TypeId(g, "grid");
    std::string name;
    CHECK(CopyGroupForSelf(g, grid, &name));
    CHECK(name == "grid_copy" && g.Find(grid) && g.Find(grid)->type == "grid_copy" && FindUserGroup(g, "grid_copy"));
    CHECK(SameDraw(before, Evaluate(g, ctx)));
    const uint32_t other = AddNodeAt(g, "grid", 0, 0);
    CHECK(CopyGroupForSelf(g, other, &name) && name == "grid_copy_2");
    CHECK(!CopyGroupForSelf(g, other, &name));  // a user's group is no built-in one
    CHECK(RoundTrips(g));

    Graph h = Read("points(5) |> @{ @x = @index * 10 } |> scale(scale: vec(50, 50, 50)) |> rotate(rotation: vec(0, 0, 30));");
    const auto drawn = Evaluate(h, TestCtx());
    CHECK(CopyGroupForSelf(h, TypeId(h, "scale"), &name) && name == "scale_copy");
    CHECK(CopyGroupForSelf(h, TypeId(h, "rotate"), &name) && name == "rotate_copy");
    CHECK(SameDraw(drawn, Evaluate(h, TestCtx())));
    CHECK(RoundTrips(h));
}

TEST(open_group_inside)
{
    Graph g = Read("g = (n: 2) => grid(count_x: n) |> scale(scale: vec(50, 50, 50));\ng(n: 3);");
    const uint32_t call = TypeId(g, "g");
    Graph inside;
    bool readOnly = true;
    CHECK(OpenGroup(g, call, &inside, &readOnly) && !readOnly);
    const UserGroup* u = FindUserGroup(g, "g");
    const uint32_t out = TypeId(inside, "output");
    CHECK(out && inside.Find(out)->In("geometry")->link.from == u->result);
    const uint32_t param = TypeId(inside, "param");
    CHECK(param && inside.Find(param)->text == "n");

    Graph builtin = Read("grid(count_x: 2);");
    Graph gridInside;
    CHECK(OpenGroup(builtin, TypeId(builtin, "grid"), &gridInside, &readOnly) && readOnly);
    CHECK(TypeId(gridInside, "output") != 0);
    CHECK(!OpenGroup(builtin, TypeId(builtin, "output"), &gridInside, &readOnly));
}

TEST(group_body_view_parts_carried)
{
    Graph g = Read("g = (n: 2) => grid(count_x: n) |> scale(scale: vec(50, 50, 50));\ng(n: 3);");
    UserGroup& u = g.groups[0];
    auto body = std::make_shared<Graph>(*u.body);
    const uint32_t scale = TypeId(*body, "scale");
    Link& wire = body->Find(scale)->In("geometry")->link;
    const uint32_t via = NewViewId(*body);
    body->reroutes.push_back({via, 100, 50, wire.from, wire.output, 0});
    wire.via = via;
    Frame f;
    f.id = NewViewId(*body);
    f.nodes = {scale};
    f.reroutes = {via};
    body->frames.push_back(f);
    u.body = body;
    CHECK(ApplyCode(g, GraphToCode(g), nullptr, nullptr));
    const UserGroup* back = FindUserGroup(g, "g");
    CHECK(back && back->body->frames.size() == 1 && back->body->reroutes.size() == 1);
    if (back && back->body->frames.size() == 1) CHECK(back->body->frames[0].id == f.id);
}

// ---- Task 2: writing an opened body back ----

namespace {

Graph Opened(const Graph& g, const std::string& groupType, Graph* inside)
{
    bool readOnly = false;
    CHECK(OpenGroup(g, TypeId(g, groupType), inside, &readOnly));
    return g;
}

}  // namespace

TEST(set_group_body_round_trip)
{
    Graph g = Read("g = (n: 2) => grid(count_x: n) |> scale(scale: vec(50, 50, 50));\ng(n: 3);");
    const Graph before = g;
    Graph inside;
    Opened(g, "g", &inside);
    std::string why;
    CHECK(SetGroupBody(g, "g", inside, &why));
    CHECK(SameGraph(before, g, &why));
    if (!why.empty()) std::printf("  %s\n", why.c_str());
}

TEST(set_group_body_edits)
{
    Graph g = Read("g = (n: 2) => grid(count_x: n) |> scale(scale: vec(50, 50, 50));\ng(n: 3);");
    Graph inside;
    Opened(g, "g", &inside);
    CHECK(DeleteKeepingLinks(inside, {TypeId(inside, "scale")}));
    std::string why;
    CHECK(SetGroupBody(g, "g", inside, &why));
    CHECK(SameDraw(Evaluate(Read("g = (n: 2) => grid(count_x: n);\ng(n: 3);"), TestCtx()), Evaluate(g, TestCtx())));

    // a new Group Input wired in: a new parameter, and the calls get its input
    Graph h = Read("g = (n: 2) => grid(count_x: n) |> rotate(rotation: vec(0, 0, 0));\ng(n: 3);");
    Opened(h, "g", &inside);
    const uint32_t k = AddNode(inside, "param", -300, 300);
    inside.Find(k)->text = "k";
    CHECK(Connect(inside, k, 0, TypeId(inside, "rotate"), "rotation.z", &why));
    CHECK(SetGroupBody(h, "g", inside, &why));
    const UserGroup* u = FindUserGroup(h, "g");
    CHECK(u && u->def.Input("k") >= 0 && u->def.inputs[u->def.Input("k")].type == Type::Float);
    CHECK(h.Find(TypeId(h, "g"))->In("k") != nullptr);
}

TEST(set_group_body_refusals)
{
    Graph g = Read("g = (n: 2) => grid(count_x: n) |> scale(scale: vec(50, 50, 50));\ng(n: 3);");
    const std::string before = Serialize(g);
    std::string why;
    Graph inside;
    Opened(g, "g", &inside);
    Graph noOutput = inside;
    CHECK(RemoveNode(noOutput, TypeId(noOutput, "output")));
    CHECK(!SetGroupBody(g, "g", noOutput, &why) && !why.empty());
    Graph withValue = inside;
    AddNode(withValue, "expr", 0, 300);
    why.clear();
    CHECK(!SetGroupBody(g, "g", withValue, &why) && !why.empty());
    Graph unknown = inside;
    unknown.Find(TypeId(unknown, "grid"))->In("count_y")->expr = "zz";
    why.clear();
    CHECK(!SetGroupBody(g, "g", unknown, &why) && !why.empty());
    why.clear();
    CHECK(!SetGroupBody(g, "grid", inside, &why) && !why.empty());
    CHECK(Serialize(g) == before);
}

TEST(set_group_body_drops_gone_param)
{
    Graph g = Read("g = (n: 2) => grid(count_x: n);\nh = () => g(n: 4);\nmerge(g(n: i1), h());");
    Graph inside;
    Opened(g, "g", &inside);
    std::string why;
    CHECK(SetConstText(inside, TypeId(inside, "grid"), "count_x", "3", &why));
    CHECK(SetGroupBody(g, "g", inside, &why));
    const UserGroup* u = FindUserGroup(g, "g");
    CHECK(u && u->def.Input("n") < 0);
    for (const Node& n : g.nodes)
        if (n.type == "g") CHECK(!n.In("n"));
    const UserGroup* h = FindUserGroup(g, "h");
    CHECK(h && h->body);
    if (h && h->body)
        for (const Node& n : h->body->nodes)
            if (n.type == "g") CHECK(!n.In("n"));
    CHECK(RoundTrips(g));
}

TEST(set_group_body_structural_param)
{
    Graph g = Read("g = (n: 2) => grid(count_x: n);\ng(n: 3);");
    Graph inside;
    Opened(g, "g", &inside);
    const uint32_t rows = AddNode(inside, "param", -300, 300);
    inside.Find(rows)->text = "rows";
    std::string why;
    CHECK(Connect(inside, rows, 0, TypeId(inside, "grid"), "count_y", &why));
    CHECK(SetGroupBody(g, "g", inside, &why));
    const UserGroup* u = FindUserGroup(g, "g");
    CHECK(u && u->def.Input("rows") >= 0 && u->def.inputs[u->def.Input("rows")].structural);

    // a parameter that becomes structural while a call gives it a field: refused
    Graph f = Read("g = (n: 2) => points(3) |> @{ @x = n };\ngrid(count_x: 2) |> map(g(n: @index));");
    const std::string before = Serialize(f);
    Opened(f, "g", &inside);
    uint32_t param = 0;
    for (const Node& n : inside.nodes)
        if (n.type == "param" && n.text == "n") param = n.id;
    CHECK(Connect(inside, param, 0, TypeId(inside, "points"), "count", &why));
    why.clear();
    CHECK(!SetGroupBody(f, "g", inside, &why) && why.find("cannot vary per element") != std::string::npos);
    CHECK(Serialize(f) == before);
}

TEST(open_group_formula_reads_param)
{
    Graph g = Read("g = (n: 2) => grid(count_x: n);\ng(n: 3);");
    Graph inside;
    Opened(g, "g", &inside);
    std::string why;
    CHECK(SetConstText(inside, TypeId(inside, "grid"), "count_x", "n * 2", &why));
    CHECK(SetGroupBody(g, "g", inside, &why));
    CHECK(Evaluate(g, TestCtx()).elements.size() == 30);
}

// ---- Task 3: Ctrl+G ----

namespace {

EvalContext MacroCtx()
{
    EvalContext ctx = TestCtx();
    ctx.macro = [](int k, double) { return k == 1 ? 7.0 : 0.0; };
    return ctx;
}

uint32_t Grouped(Graph& g, const std::vector<uint32_t>& nodes)
{
    uint32_t gn = 0;
    std::string why;
    CHECK(GroupSelection(g, nodes, "", &gn));
    return gn;
}

}  // namespace

TEST(group_selection_chain)
{
    Graph g = Read("grid(count_x: 3, count_y: 2) |> scale(scale: vec(50, 50, 50)) |> move(position: vec(m2, 0, 0));");
    const auto before = Evaluate(g, MacroCtx());
    // M2 is a Macro node wired into position.x (09; plan G3b1 Task 2): grouped with the chain
    const uint32_t m2 = g.Find(TypeId(g, "move"))->In("position")->part[0].from;
    CHECK(m2 != 0);
    const uint32_t gn = Grouped(g, {TypeId(g, "scale"), TypeId(g, "move"), m2});
    CHECK(gn && g.Find(gn)->type == "group1");
    const UserGroup* u = FindUserGroup(g, "group1");
    CHECK(u && u->params.size() == 1 && u->params[0].type == Type::Geometry);
    CHECK(!TypeId(g, "scale") && !TypeId(g, "move"));
    CHECK(g.Find(gn)->In("geometry")->link.from == TypeId(g, "grid"));
    CHECK(g.OutputNode()->In("geometry")->link.from == gn);
    CHECK(SameDraw(before, Evaluate(g, MacroCtx())));
    CHECK(GraphToCode(g).find("group1 = () =>") != std::string::npos);
    CHECK(RoundTrips(g));
}

TEST(group_selection_value_param)
{
    Graph g = Read("a = vec(5, 0, 0);\ngrid(count_x: 3, count_y: 2) |> scale(scale: vec(50, 50, 50)) |> move(position: vec(0, 0, 0));");
    const uint32_t a = TypeId(g, "expr"), scale = TypeId(g, "scale"), move = TypeId(g, "move");
    std::string why;
    CHECK(Connect(g, a, 0, move, "position", &why));
    CHECK(LinkMacro(g, scale, "scale.x", false, 1));
    const uint32_t macro = g.Find(scale)->In("scale")->part[0].from;
    const auto before = Evaluate(g, MacroCtx());
    const uint32_t gn = Grouped(g, {scale, move});
    const UserGroup* u = FindUserGroup(g, "group1");
    CHECK(u && u->def.Input("position") >= 0 && u->def.Input("scale") >= 0);
    CHECK(g.Find(gn)->In("position")->link.from == a && g.Find(gn)->In("scale")->link.from == macro);
    CHECK(SameDraw(before, Evaluate(g, MacroCtx())));
    CHECK(RoundTrips(g));
}

TEST(group_selection_statement_name)
{
    Graph g = Read("a = 2;\ngrid(count_x: a, count_y: 2) |> scale(scale: vec(50, 50, 50));");
    const auto before = Evaluate(g, TestCtx());
    const uint32_t gn = Grouped(g, {TypeId(g, "grid"), TypeId(g, "scale")});
    const UserGroup* u = FindUserGroup(g, "group1");
    // `count_x: a` is a wire from the statement's node (12/18): the parameter is named after the input, as any wire
    CHECK(u && u->def.Input("count_x") >= 0);
    CHECK(g.Find(gn)->In("count_x") && g.Find(gn)->In("count_x")->link.from == TypeId(g, "expr"));
    CHECK(SameDraw(before, Evaluate(g, TestCtx())));
    CHECK(RoundTrips(g));
}

TEST(group_selection_refusals)
{
    std::string why;
    uint32_t gn = 0;
    {
        // a value output used outside
        Graph g = Read("grid(count_x: 3) |> scale(scale: vec(50, 50, 50)) |> move(position: vec(0, 0, 0));");
        const uint32_t math = AddNodeAt(g, "math", 0, 300);
        CHECK(Connect(g, math, 0, TypeId(g, "move"), "position.x", &why));
        const std::string before = Serialize(g);
        CHECK(!GroupSelection(g, {TypeId(g, "scale"), math}, "", &gn) && Serialize(g) == before);
    }
    {
        // two results
        Graph g = Read("grid(count_x: 3) |> scale(scale: vec(50, 50, 50));");
        const uint32_t other = AddNodeAt(g, "move", 300, 300);
        CHECK(Connect(g, TypeId(g, "grid"), 0, other, "geometry", &why));
        const std::string before = Serialize(g);
        CHECK(!GroupSelection(g, {TypeId(g, "scale"), other}, "", &gn) && Serialize(g) == before);
    }
    {
        // two views, the Output, a statement's member
        Graph g = Read("grid(count_x: 2) |> map(rotate(rotation: vec(0, 0, 30)));");
        const std::string before = Serialize(g);
        CHECK(!GroupSelection(g, {TypeId(g, "grid"), TypeId(g, "rotate")}, "", &gn) && Serialize(g) == before);
        CHECK(!GroupSelection(g, {TypeId(g, "map"), TypeId(g, "output")}, "", &gn) && Serialize(g) == before);
        Graph h = Read("p = (x: 1, y: 2);\ngrid(count_x: p.x) |> scale(scale: vec(50, 50, 50));");
        const std::string hb = Serialize(h);
        CHECK(!GroupSelection(h, {TypeId(h, "grid"), TypeId(h, "scale")}, "", &gn) && Serialize(h) == hb);
    }
}

TEST(group_selection_random)
{
    Graph g = Read("points(5) |> @{ @x = random() * 100 } |> scale(scale: vec(50, 50, 50));");
    const auto before = Evaluate(g, TestCtx());
    Grouped(g, {TypeId(g, "set_attr"), TypeId(g, "scale")});
    CHECK(SameDraw(before, Evaluate(g, TestCtx())));
}

TEST(group_selection_inside_map)
{
    Graph g = Read("grid(count_x: 2, count_y: 2) |> map(rotate(rotation: vec(0, 0, 30)) |> scale(scale: vec(50, 50, 50)) "
                   "|> move(position: vec(1, 0, 0)));");
    const uint32_t map = TypeId(g, "map"), move = TypeId(g, "move");
    const uint32_t e = AddNodeAt(g, "expr", -300, 0);
    std::string why;
    CHECK(SetFormula(g, e, "e = vec(3, 0, 0)", &why));
    CHECK(Connect(g, e, 0, move, "position", &why));
    const auto before = Evaluate(g, TestCtx());
    const uint32_t gn = Grouped(g, {TypeId(g, "scale"), move});
    CHECK(gn && g.Find(gn)->owner == map && g.Find(map)->results[0] == gn);
    CHECK(g.Find(gn)->In("geometry")->link.from == TypeId(g, "rotate"));
    CHECK(SameDraw(before, Evaluate(g, TestCtx())));
}

// ---- Task 4: ungroup ----

TEST(ungroup_restores)
{
    {
        Graph g = Read("grid(count_x: 3, count_y: 2) |> scale(scale: vec(50, 50, 50)) |> move(position: vec(m2, 0, 0));");
        const Graph orig = g;
        const uint32_t gn = Grouped(g, {TypeId(g, "scale"), TypeId(g, "move")});
        CHECK(UngroupNode(g, gn));
        CHECK(g.groups.empty());
        std::string why;
        CHECK(SameGraph(orig, g, &why));
        if (!why.empty()) std::printf("  %s\n", why.c_str());
    }
    {
        Graph g = Read("a = vec(5, 0, 0);\nb = 2;\ngrid(count_x: b, count_y: 2) |> scale(scale: vec(50, 50, 50)) |> move(position: vec(0, 0, 0));");
        uint32_t a = 0;
        for (const Node& n : g.nodes)
            if (n.type == "expr" && n.text.rfind("a =", 0) == 0) a = n.id;
        std::string why;
        CHECK(Connect(g, a, 0, TypeId(g, "move"), "position", &why));
        CHECK(LinkMacro(g, TypeId(g, "scale"), "scale.x", false, 1));
        const Graph orig = g;
        const uint32_t gn = Grouped(g, {TypeId(g, "grid"), TypeId(g, "scale"), TypeId(g, "move")});
        CHECK(UngroupNode(g, gn));
        CHECK(g.groups.empty());
        CHECK(SameGraph(orig, g, &why));
        if (!why.empty()) std::printf("  %s\n", why.c_str());
        CHECK(SameDraw(Evaluate(orig, MacroCtx()), Evaluate(g, MacroCtx())));
    }
}

TEST(ungroup_param_in_formula)
{
    auto countX = [](const Graph& g) { return g.Find(TypeId(g, "grid"))->In("count_x")->expr; };
    Graph g = Read("g = (n: 2) => grid(count_x: n * 2);\ng(n: 3);");
    CHECK(UngroupNode(g, TypeId(g, "g")));
    CHECK(Evaluate(g, TestCtx()).elements.size() == 30);
    Graph m = Read("g = (n: 2) => grid(count_x: n * 2);\ng(n: m4);");
    CHECK(UngroupNode(m, TypeId(m, "g")));
    CHECK(countX(m) == "m4 * 2");
    Graph a = Read("a = 5;\ng = (n: 2) => grid(count_x: n * 2);\ng(n: a);");
    CHECK(UngroupNode(a, TypeId(a, "g")));
    CHECK(countX(a) == "a * 2");
    Graph w = Read("g = (n: 2) => grid(count_x: n * 2);\ng(n: 3);");
    CHECK(LinkMacroK(w, TypeId(w, "g"), "n", MacroKind::Int, 3));
    CHECK(UngroupNode(w, TypeId(w, "g")));
    CHECK(countX(w) == "i4 * 2");
    Graph s = Read("g = (n: 2) => grid(count_x: 2, count_y: n + 1);\ng(n: 3 + m1);");
    CHECK(UngroupNode(s, TypeId(s, "g")));
    CHECK(s.Find(TypeId(s, "grid"))->In("count_y")->expr == "(3 + m1) + 1" ||
          s.Find(TypeId(s, "grid"))->In("count_y")->expr == "3 + m1 + 1");
}

TEST(ungroup_refuses_unnamed_source)
{
    Graph g = Read("g = (n: 2) => grid(count_x: n * 2);\ng(n: 3);");
    const uint32_t math = AddNodeAt(g, "math", -300, 0);
    std::string why;
    CHECK(Connect(g, math, 0, TypeId(g, "g"), "n", &why));
    const std::string before = Serialize(g);
    CHECK(!UngroupNode(g, TypeId(g, "g")));
    CHECK(Serialize(g) == before);
}

TEST(ungroup_inside_map)
{
    Graph g = Read("g = () => scale(scale: vec(50, 50, 50)) |> move(position: vec(1, 0, 0));\n"
                   "grid(count_x: 2, count_y: 2) |> map(rotate(rotation: vec(0, 0, 30)) |> g());");
    const uint32_t map = TypeId(g, "map");
    const auto before = Evaluate(g, TestCtx());
    CHECK(UngroupNode(g, TypeId(g, "g")));
    const uint32_t move = TypeId(g, "move"), scale = TypeId(g, "scale");
    CHECK(move && scale && g.Find(move)->owner == map && g.Find(scale)->owner == map);
    CHECK(g.Find(map)->results[0] == move);
    CHECK(g.Find(scale)->In("geometry")->link.from == TypeId(g, "rotate"));
    CHECK(SameDraw(before, Evaluate(g, TestCtx())));
}

TEST(ungroup_keeps_definition_in_use)
{
    // two calls with other arguments (the same call twice reads as one node: 05)
    Graph g = Read("g = (k: 1) => points(k);\nmerge(g(k: 2), g(k: 2 + 0 * m1));");
    std::vector<uint32_t> calls;
    for (const Node& n : g.nodes)
        if (n.type == "g") calls.push_back(n.id);
    CHECK(calls.size() == 2);
    if (calls.size() != 2) return;
    CHECK(UngroupNode(g, calls[0]));
    CHECK(FindUserGroup(g, "g") != nullptr);
    CHECK(UngroupNode(g, calls[1]));
    CHECK(FindUserGroup(g, "g") == nullptr);
    CHECK(Evaluate(g, TestCtx()).elements.size() == 4);
}

TEST(ungroup_random)
{
    Graph g = Read("g = () => points(5) |> @{ @x = random() * 100 };\ng();");
    const auto before = Evaluate(g, TestCtx());
    CHECK(UngroupNode(g, TypeId(g, "g")));
    CHECK(SameDraw(before, Evaluate(g, TestCtx())));
}

// ---- plan F3a final review ----

// C1: a group with a Seed mixes it into the units inside: ungroup (and Ctrl+G inside its body) would lose it
TEST(final_ungroup_refuses_mixed_seed)
{
    Graph g = Read("g = (seed: 0) => points(5) |> @{ @x = random() * 100 };\ng(seed: 7);");
    const std::string before = Serialize(g);
    CHECK(!UngroupNode(g, TypeId(g, "g")));
    CHECK(Serialize(g) == before);
    Graph d = Read("g = (seed: 0) => points(5) |> @{ @x = random() * 100 };\ng();");  // the default seed mixes nothing
    const auto drawn = Evaluate(d, TestCtx());
    CHECK(UngroupNode(d, TypeId(d, "g")));
    CHECK(SameDraw(drawn, Evaluate(d, TestCtx())));

    Graph s = Read("g = (seed: 0) => points(5) |> @{ @x = random() * 100 };\ng(seed: 7);");
    const std::string sb = Serialize(s);
    Graph inside;
    Opened(s, "g", &inside);
    uint32_t gn = 0;
    CHECK(GroupSelection(inside, {TypeId(inside, "set_attr")}, "", &gn));
    std::string why;
    CHECK(!SetGroupBody(s, "g", inside, &why) && !why.empty());
    CHECK(Serialize(s) == sb);
}

// C2: Ctrl+G inside an opened body: a parameter read by name becomes the new group's parameter
TEST(final_group_in_body_keeps_param)
{
    Graph g = Read("g = (n: 2) => grid(count_x: n) |> scale(scale: vec(50, 50, 50));\ng(n: 3);");
    const auto before = Evaluate(g, TestCtx());
    Graph inside;
    Opened(g, "g", &inside);
    uint32_t gn = 0;
    CHECK(GroupSelection(inside, {TypeId(inside, "grid"), TypeId(inside, "scale")}, "", &gn));
    std::string why;
    CHECK(SetGroupBody(g, "g", inside, &why));
    const UserGroup* u = FindUserGroup(g, "g");
    CHECK(u && u->def.Input("n") >= 0);
    CHECK(SameDraw(before, Evaluate(g, TestCtx())));
    CHECK(RoundTrips(g));
}

// I1: an unwired geometry input off the chain's head receives the call's geometry inside a body
TEST(final_group_off_head_geometry)
{
    Graph g = Read("grid(count_x: 3) |> place(circle(count: 4, radius: 10));");
    const std::string before = Serialize(g);
    uint32_t gn = 0;
    CHECK(!GroupSelection(g, {TypeId(g, "place"), TypeId(g, "circle")}, "", &gn));
    CHECK(Serialize(g) == before);

    Graph u = Read("g = () => place(circle(count: 4, radius: 10));\ngrid(count_x: 3) |> g();");
    const auto drawn = Evaluate(u, TestCtx());
    CHECK(UngroupNode(u, TypeId(u, "g")));
    CHECK(SameDraw(drawn, Evaluate(u, TestCtx())));
}

// I2: a call's formula put into a Group Input's place is not renamed again
TEST(final_ungroup_substitutes_once)
{
    Graph g = Read("k = 4;\ng = (n: 1, k: 1) => grid(count_x: n, count_y: k);\ng(n: k, k: 5);");
    Graph inside;
    Opened(g, "g", &inside);
    const uint32_t grid = TypeId(inside, "grid");
    std::string why;
    for (const Node& n : std::vector<Node>(inside.nodes))
        if (n.type == "param") CHECK(Connect(inside, n.id, 0, grid, n.text == "n" ? "count_x" : "count_y", &why));
    CHECK(SetGroupBody(g, "g", inside, &why));
    const auto drawn = Evaluate(g, TestCtx());
    CHECK(drawn.elements.size() == 20);
    CHECK(UngroupNode(g, TypeId(g, "g")));
    CHECK(SameDraw(drawn, Evaluate(g, TestCtx())));
}

// I3: a Group Input named seed (or a built-in's name) is refused
TEST(final_group_input_name_refused)
{
    Graph g = Read("g = (n: 2) => points(n);\ng(n: 3);");
    const std::string before = Serialize(g);
    for (const char* bad : {"seed", "time", "m3", "grid", "a b"}) {
        Graph inside;
        Opened(g, "g", &inside);
        const uint32_t p = AddNode(inside, "param", -300, 300);
        inside.Find(p)->text = bad;
        std::string why;
        CHECK(Connect(inside, p, 0, TypeId(inside, "points"), "count", &why));
        why.clear();
        CHECK(!SetGroupBody(g, "g", inside, &why) && !why.empty());
        CHECK(Serialize(g) == before);
    }
}

// I4: a copied group's parameters keep their choices, labels, ranges and structure through code and saving
TEST(final_copied_params_keep_settings)
{
    Graph g = Read("fibonacci(count: 10) |> rotate(rotation: vec(0, 0, 30));");
    std::string name;
    CHECK(CopyGroupForSelf(g, TypeId(g, "fibonacci"), &name));
    CHECK(CopyGroupForSelf(g, TypeId(g, "rotate"), &name));
    auto check = [](const Graph& x) {
        const UserGroup* f = FindUserGroup(x, "fibonacci_copy");
        const UserGroup* r = FindUserGroup(x, "rotate_copy");
        CHECK(f && r);
        if (!f || !r) return;
        const InputDef& shape = f->def.inputs[f->def.Input("shape")];
        CHECK(shape.choices == "Disc|Sphere" && shape.structural);
        const InputDef& count = f->def.inputs[f->def.Input("count")];
        CHECK(count.softMin == 1 && count.softMax == 1000);
        CHECK(r->def.inputs[r->def.Input("local")].label == "Local Space");
    };
    check(g);
    CHECK(ApplyCode(g, GraphToCode(g), nullptr, nullptr));
    check(g);
    Graph back;
    CHECK(Parse(Serialize(g), &back));
    check(back);
}
