// X / Y / Z inputs as one vector input, its components wired one by one (the adapter). Rack design 6.6.
#include <string>
#include <vector>

#include "dxg5/edit.h"
#include "dxg5/eval.h"
#include "dxg5/graph.h"
#include "dxg5/lang.h"
#include "test.h"

using namespace dx5;

namespace {

EvalContext CtxV()
{
    EvalContext c;
    c.macro = [](int k, double) { return k == 1 ? 40.0 : 0.0; };      // m2 = 40
    c.intMacro = [](int k, double) { return k == 0 ? (int64_t)3 : (int64_t)0; };  // i1 = 3
    return c;
}

bool ReadV(const std::string& code, Graph* g)
{
    std::vector<Diag> errs, notes;
    if (CodeToGraph(code, Graph(), g, &errs, &notes)) return true;
    std::printf("  cannot read: %s (line %d)\n", errs.empty() ? "?" : errs[0].msg.c_str(), errs.empty() ? 0 : errs[0].pos.line);
    return false;
}

const Node* Grid(const Graph& g)
{
    for (const Node& n : g.nodes)
        if (n.type == "grid") return &n;
    return nullptr;
}

}  // namespace

TEST(whole_scalar_vector_evaluates_all_components)
{
    Graph g;
    CHECK(ReadV("g = grid(count_x: 1, count_y: 1)\ns = g |> set_position()\noutput(s)\n", &g));
    const uint32_t position = g.FindKey("s")->id;
    const uint32_t f = AddNode(g, "macro", "f", 0, 0);
    const uint32_t i = AddNode(g, "int_macro", "i", 0, 0);
    g.Find(f)->setting = 2;
    g.Find(i)->setting = 1;
    const InputSlot& input = *g.Find(position)->In("position");
    for (const uint32_t from : {f, i}) {
        CHECK(Connect(g, from, 0, position, "position", nullptr));
        CHECK(input.link.from == from && input.link.output == 0 && !HasAdapter(input));
        const auto result = Evaluate(g, CtxV());
        CHECK(result.elements.size() == 1);
        if (result.elements.size() != 1) continue;
        for (int axis = 0; axis < 3; ++axis)
            CHECK_NEAR(result.elements[0].pos[axis], from == f ? 40.0 : 3.0, 1e-9);
    }

    const uint32_t length = AddNode(g, "vmath", "length", 0, 0);
    CHECK(SetMathOp(g, length, "len", nullptr));
    CHECK(Connect(g, f, 0, length, "a", nullptr));
    CHECK(Connect(g, length, 0, position, "position", nullptr));
    const auto result = Evaluate(g, CtxV());
    CHECK(result.elements.size() == 1);
    if (result.elements.size() == 1)
        CHECK_NEAR(result.elements[0].pos[0], 40.0 * std::sqrt(3.0), 1e-9);
}

TEST(vecin_components_from_code)
{
    Graph g;
    CHECK(ReadV("a = grid(3, 3)\ng = a |> set_position(vec(i1, m2, 1))\noutput(g)\n", &g));
    const Node* n = g.FindKey("g");
    CHECK(n != nullptr);
    if (!n) return;
    const InputSlot* c = n->In("position");
    CHECK(c && !c->link.from && c->part[0].from && c->part[1].from && !c->part[2].from);
    CHECK(c && g.Find(c->part[0].from) && g.Find(c->part[0].from)->type == "int_macro");
    CHECK(c && c->value.v.z == 1);
    CHECK(HasAdapter(*c));
    for (const Node& m : g.nodes) CHECK(m.type != "expr");  // the components are wires, not a formula
    const dxg::EvalResult r = Evaluate(g, CtxV());
    CHECK(r.elements.size() == 9);  // 3 x 3 x 1
    if (r.elements.size() == 9) {
        CHECK_NEAR(r.elements[1].pos[0], 3, 1e-9);
        CHECK_NEAR(r.elements[1].pos[1], 40, 1e-9);
    }
}

TEST(vecin_code_round_trip)
{
    Graph g;
    CHECK(ReadV("a = grid(3, 3)\ng = a |> set_position(vec(i1, m2, 1))\noutput(g)\n", &g));
    const std::string code = GraphToCode(g);
    CHECK(code.find("position: vec(i1, m2, 1)") != std::string::npos);
    CHECK(code.find("expr") == std::string::npos);
    Graph h;
    CHECK(ReadV(code, &h));
    CHECK(GraphToCode(h) == code);
}

TEST(vecin_whole_wire_takes_off_components)
{
    Graph g;
    CHECK(ReadV("a = grid(3, 3)\ng = a |> set_position(vec(i1, m2, 1))\nv = vec(2, 2, 1)\noutput(g)\n", &g));
    Node* n = const_cast<Node*>(g.FindKey("g"));
    const uint32_t gid = n ? n->id : 0;
    const uint32_t vm = AddNode(g, "vmath", "", 0, 0);
    g.Find(vm)->text = "vec";
    std::string why;
    CHECK(Connect(g, vm, 0, gid, "position", &why));
    const InputSlot* c = g.Find(gid)->In("position");
    CHECK(c && c->link.from == vm && !HasAdapter(*c));
}

TEST(vecin_component_edits)
{
    Graph g;
    CHECK(ReadV("g = grid()\noutput(g)\n", &g));
    const uint32_t gid = Grid(g)->id;
    CHECK(SetConst(g, gid, "count_y", 7));
    CHECK(g.Find(gid)->In("count_y")->value.i == 7);
    CHECK(LinkMacro(g, gid, "count_x", true, 0));
    CHECK(g.Find(gid)->In("count_x")->link.from != 0);
    CHECK(Disconnect(g, gid, "count_x"));
    CHECK(!g.Find(gid)->In("count_x")->link.from);
    // a structural component takes single values only
    const uint32_t ix = AddNode(g, "index", "", 0, 0);
    std::string why;
    CHECK(!Connect(g, ix, 0, gid, "count_x", &why));
    CHECK(!why.empty());
}

TEST(scalar_links_whole_vector)
{
    Graph g;
    const uint32_t m = AddNode(g, "math", "m", 0, 0);
    CHECK(SetMathOp(g, m, "add", nullptr));
    const uint32_t grid = AddNode(g, "set_position", "g", 200, 0);
    const uint32_t ix = AddNode(g, "index", "ix", 0, 0);
    std::string why;
    CHECK(Connect(g, m, 0, grid, "position", &why));
    const InputSlot& s = *g.Find(grid)->In("position");
    CHECK(s.link.from == m && s.link.output == 0 && !HasAdapter(s));

    const uint32_t counts = AddNode(g, "grid", "counts", 400, 0);
    CHECK(!Connect(g, ix, 0, counts, "count_x", &why));
    CHECK(!why.empty());
    CHECK(!Connect(g, m, 1, grid, "position", &why));
    CHECK(!why.empty());
    CHECK(s.link.from == m && s.link.output == 0 && !HasAdapter(s));
}

TEST(vector_links_whole)
{
    Graph g;
    const uint32_t v = AddNode(g, "combine_xyz", "v", 0, 0);
    const uint32_t grid = AddNode(g, "set_position", "g", 200, 0);
    CHECK(LinkMacro(g, grid, "position.x", true, 0));
    CHECK(Connect(g, v, 0, grid, "position", nullptr));
    const InputSlot& s = *g.Find(grid)->In("position");
    CHECK(s.link.from == v && s.link.output == 0 && !HasAdapter(s));

    const uint32_t math = AddNode(g, "math", "m", 0, 0);
    CHECK(SetMathOp(g, math, "add", nullptr));
    CHECK(Connect(g, v, 0, math, "a", nullptr));
    CHECK(Connect(g, math, 0, grid, "position", nullptr));
    const InputSlot& spacing = *g.Find(grid)->In("position");
    CHECK(spacing.link.from == math && !HasAdapter(spacing));
}

TEST(scalar_replaces_whole_vector)
{
    Graph g;
    const uint32_t v = AddNode(g, "combine_xyz", "v", 0, 0);
    const uint32_t m = AddNode(g, "math", "m", 0, 0);
    CHECK(SetMathOp(g, m, "add", nullptr));
    const uint32_t grid = AddNode(g, "set_position", "g", 200, 0);
    CHECK(Connect(g, v, 0, grid, "position", nullptr));
    const InputSlot& s = *g.Find(grid)->In("position");
    CHECK(s.link.from == v && !HasAdapter(s));
    CHECK(Connect(g, m, 0, grid, "position", nullptr));
    CHECK(s.link.from == m && s.link.output == 0 && !HasAdapter(s));
}

TEST(scalar_2d_links_whole)
{
    Graph g;
    const uint32_t m = AddNode(g, "math", "m", 0, 0);
    CHECK(SetMathOp(g, m, "add", nullptr));
    const uint32_t t = AddNode(g, "transform", "t", 200, 0);
    CHECK(Connect(g, m, 0, t, "scale", nullptr));
    const InputSlot& s = *g.Find(t)->In("scale");
    CHECK(s.link.from == m && s.link.output == 0 && !HasAdapter(s));
}

TEST(unlink_last_part_drops_adapter)
{
    Graph g;
    const uint32_t m = AddNode(g, "math", "m", 0, 0);
    CHECK(SetMathOp(g, m, "add", nullptr));
    const uint32_t grid = AddNode(g, "set_position", "g", 200, 0);
    CHECK(SetConst(g, grid, "position.x", 12));
    CHECK(SetConst(g, grid, "position.y", 34));
    CHECK(SetConst(g, grid, "position.z", 56));
    for (const char* part : {"position.x", "position.y", "position.z"})
        CHECK(Connect(g, m, 0, grid, part, nullptr));
    const InputSlot& s = *g.Find(grid)->In("position");
    CHECK(Disconnect(g, grid, "position.x"));
    CHECK(HasAdapter(s));
    CHECK(Disconnect(g, grid, "position.y"));
    CHECK(HasAdapter(s));
    CHECK(Disconnect(g, grid, "position.z"));
    CHECK(!HasAdapter(s) && !s.link.from);
    CHECK(s.value.type == Type::Vector && s.value.v.x == 12 && s.value.v.y == 34 && s.value.v.z == 56);
}

TEST(vmath_vector_inputs_show_rows)
{
    Graph g;
    const uint32_t v = AddNode(g, "vmath", "v", 200, 0);
    const uint32_t m = AddNode(g, "math", "m", 0, 0);
    CHECK(SetMathOp(g, m, "add", nullptr));
    CHECK(SetMathOp(g, v, "add", nullptr));
    CHECK(ShowsRows(g, *g.Find(v), 0));
    CHECK(ShowsRows(g, *g.Find(v), 1));
    CHECK(SetMathOp(g, v, "len", nullptr));
    CHECK(SetConst(g, v, "a", 2));
    CHECK(SetConst(g, v, "a.x", 9));
    const Value& edited = g.Find(v)->In("a")->value;
    CHECK(edited.type == Type::Vector && edited.v.x == 9 && edited.v.y == 2 && edited.v.z == 2);
    CHECK(ShowsRows(g, *g.Find(v), 0));
    CHECK(!ShowsRows(g, *g.Find(v), 1));
    CHECK(!ShowsRows(g, *g.Find(m), 0));

    for (const char* part : {"a.x", "a.y", "a.z"})
        CHECK(Connect(g, m, 0, v, part, nullptr));
    CHECK(Disconnect(g, v, "a.x"));
    CHECK(SetConst(g, v, "a.x", 9));
    const InputSlot& s = *g.Find(v)->In("a");
    CHECK(s.value.v.x == 9 && s.part[1].from == m && s.part[2].from == m);
    CHECK(!Connect(g, v, 0, m, "a", nullptr));

    Graph loaded;
    CHECK(Parse(Serialize(g), &loaded, nullptr));
    const Node* node = loaded.Find(v);
    CHECK(node && node->In("a") && node->In("a")->part[1].from == m);
    CHECK(RemoveNode(g, m));
    CHECK(!HasAdapter(s));
}
