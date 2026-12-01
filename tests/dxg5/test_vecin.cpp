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

TEST(vecin_components_from_code)
{
    Graph g;
    CHECK(ReadV("g = grid(count: vec(i1, i1, 1), spacing: vec(m2, m2, 100))\noutput(g)\n", &g));
    const Node* n = Grid(g);
    CHECK(n != nullptr);
    if (!n) return;
    const InputSlot* c = n->In("count");
    CHECK(c && !c->link.from && c->part[0].from && c->part[1].from && !c->part[2].from);
    CHECK(c && g.Find(c->part[0].from) && g.Find(c->part[0].from)->type == "int_macro");
    CHECK(c && c->value.v.z == 1);
    CHECK(HasAdapter(*c));
    for (const Node& m : g.nodes) CHECK(m.type != "expr");  // the components are wires, not a formula
    const dxg::EvalResult r = Evaluate(g, CtxV());
    CHECK(r.elements.size() == 9);  // 3 x 3 x 1
    if (r.elements.size() == 9) CHECK_NEAR(r.elements[1].pos[0] - r.elements[0].pos[0], 40, 1e-9);
}

TEST(vecin_code_round_trip)
{
    Graph g;
    CHECK(ReadV("g = grid(count: vec(i1, i1, 1), spacing: vec(m2, m2, 100))\noutput(g)\n", &g));
    const std::string code = GraphToCode(g);
    CHECK(code.find("count: vec(i1, i1, 1)") != std::string::npos);
    CHECK(code.find("spacing: vec(m2, m2, 100)") != std::string::npos);
    CHECK(code.find("expr") == std::string::npos);
    Graph h;
    CHECK(ReadV(code, &h));
    CHECK(GraphToCode(h) == code);
}

TEST(vecin_old_names_read)
{
    // the names before 12/01 (cx ... sz) are read as the components
    Graph g;
    CHECK(ReadV("g = grid(cx: 4, cy: i1, sx: 50)\noutput(g)\n", &g));
    const Node* n = Grid(g);
    CHECK(n && n->In("count") && n->In("count")->value.v.x == 4 && n->In("count")->part[1].from);
    CHECK(n && n->In("spacing") && n->In("spacing")->value.v.x == 50 && n->In("spacing")->value.v.y == 100);
}

TEST(vecin_whole_wire_takes_off_components)
{
    Graph g;
    CHECK(ReadV("g = grid(count: vec(i1, i1, 1))\nv = vec(2, 2, 1)\noutput(g)\n", &g));
    Node* n = const_cast<Node*>(Grid(g));
    const uint32_t gid = n ? n->id : 0;
    const uint32_t vm = AddNode(g, "vmath", "", 0, 0);
    g.Find(vm)->text = "vec";
    std::string why;
    CHECK(Connect(g, vm, 0, gid, "count", &why));
    const InputSlot* c = g.Find(gid)->In("count");
    CHECK(c && c->link.from == vm && !HasAdapter(*c));
}

TEST(vecin_component_edits)
{
    Graph g;
    CHECK(ReadV("g = grid()\noutput(g)\n", &g));
    const uint32_t gid = Grid(g)->id;
    CHECK(SetConst(g, gid, "count.y", 7));
    CHECK(g.Find(gid)->In("count")->value.v.y == 7);
    CHECK(LinkMacro(g, gid, "count.x", true, 0));
    CHECK(g.Find(gid)->In("count")->part[0].from != 0);
    CHECK(Disconnect(g, gid, "count.x"));
    CHECK(!HasAdapter(*g.Find(gid)->In("count")));
    // a structural component takes single values only
    const uint32_t ix = AddNode(g, "index", "", 0, 0);
    std::string why;
    CHECK(!Connect(g, ix, 0, gid, "count.x", &why));
    CHECK(!why.empty());
}

TEST(vecin_old_stored_graph)
{
    // version 3: Grid's cx / cy / sx stored one by one; cx wired to Int Macro 1
    const std::string v3 =
        "DupliX graph 3\nrevision 1\nnextid 4\n"
        "node 1 int_macro 0 0 i1 setting=1\n"
        "node 2 grid 200 0 g\n"
        "in 2 cx link 1 0\nin 2 cy const i:4\nin 2 cz const i:1\nin 2 sx const f:50\nin 2 sy const f:60\nin 2 sz const f:100\n"
        "node 3 output 400 0 out\nin 3 geometry link 2 0\n";
    Graph g;
    std::string err;
    CHECK(Parse(v3, &g, &err));
    const Node* n = Grid(g);
    CHECK(n && n->In("count") && n->In("count")->part[0].from == 1 && n->In("count")->value.v.y == 4);
    CHECK(n && n->In("spacing") && n->In("spacing")->value.v.x == 50 && n->In("spacing")->value.v.y == 60);
    CHECK(n && !n->In("cx"));
    const dxg::EvalResult r = Evaluate(g, CtxV());
    CHECK(r.elements.size() == 12);  // 3 x 4
    // the same elements and ids as the same grid written the new way
    Graph h;
    CHECK(ReadV("g = grid(count: vec(3, 4, 1), spacing: vec(50, 60, 100))\noutput(g)\n", &h));
    const dxg::EvalResult s = Evaluate(h, CtxV());
    CHECK(s.elements.size() == r.elements.size());
    for (size_t k = 0; k < r.elements.size() && k < s.elements.size(); k++) {
        CHECK(r.elements[k].id == s.elements[k].id);
        CHECK_NEAR(r.elements[k].pos[0], s.elements[k].pos[0], 1e-9);
        CHECK_NEAR(r.elements[k].pos[1], s.elements[k].pos[1], 1e-9);
    }
    // written back: the new names
    const std::string out = Serialize(g);
    CHECK(out.find(" count.x link 1 0") != std::string::npos);
    CHECK(out.find(" cx ") == std::string::npos);
}
